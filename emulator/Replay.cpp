/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Replay.h"

#include "FrameWorker.h"
#include "PreviewRoms.h"
#include "emubase/Board.h"
#include "emubase/Processor.h"
#include "util/LittleEndian.h"
#include "util/Profiler.h"
#include "util/StagedFile.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <concepts>
#include <exception>
#include <fstream>
#include <functional>
#include <ios>
#include <span>
#include <system_error>
#include <thread>
#include <utility>

namespace replay
{
namespace
{
constexpr std::array<std::uint8_t, 8> signature{'U', 'K', 'N', 'C', 'R', 'P', 'L', 1};
constexpr std::uint16_t footer = 0xffff;
constexpr std::size_t romSize = 32768;
constexpr std::uint64_t hashOffset = 14695981039346656037ULL;
constexpr std::uint64_t hashPrime = 1099511628211ULL;

#ifdef UKNCBTL_REPLAY_TEST_HOOKS
std::atomic<bool> failFrameWrites{false};
#endif

std::uint64_t Hash(std::span<const std::uint8_t> bytes, std::uint64_t value = hashOffset)
{
    for (const auto byte : bytes)
    {
        value = (value ^ byte) * hashPrime;
    }
    return value;
}

std::uint64_t RomFingerprint(const CMotherboard& board)
{
    auto value = hashOffset;
    for (std::size_t offset = 0; offset < romSize; ++offset)
    {
        value = (value ^ board.GetROMByte(static_cast<std::uint16_t>(offset))) * hashPrime;
    }
    return value;
}

struct ProcessorState
{
    std::array<std::uint8_t, 64> cpu{}, ppu{};
    std::uint16_t cpuPc = 0, ppuPc = 0;
};

ProcessorState CaptureProcessors(CMotherboard& board)
{
    const auto& cpu = *board.GetCPU();
    const auto& ppu = *board.GetPPU();
    ProcessorState state{.cpuPc = cpu.GetPC(), .ppuPc = ppu.GetPC()};
    cpu.SaveToImage(state.cpu);
    ppu.SaveToImage(state.ppu);
    return state;
}

using RamView = std::array<std::span<const std::uint8_t, 65536>, 3>;

RamView ViewRam(const CMotherboard& board)
{
    return {board.RAMPlane(0), board.RAMPlane(1), board.RAMPlane(2)};
}

Checkpoint Checksum(const ProcessorState& processors, const RamView& planes)
{
    auto ram = hashOffset;
    for (const auto plane : planes)
    {
        ram = Hash(plane, ram);
    }
    return {Hash(processors.cpu), Hash(processors.ppu), ram, processors.cpuPc, processors.ppuPc};
}

bool WriteBytes(std::ostream& output, std::span<const std::uint8_t> bytes)
{
    return static_cast<bool>(output.write(reinterpret_cast<const char*>(bytes.data()),
                                          static_cast<std::streamsize>(bytes.size())));
}

bool ReadBytes(std::istream& input, std::span<std::uint8_t> bytes)
{
    return static_cast<bool>(input.read(reinterpret_cast<char*>(bytes.data()),
                                      static_cast<std::streamsize>(bytes.size())));
}

template<std::unsigned_integral T>
bool WriteNumber(std::ostream& output, T value)
{
    std::array<std::uint8_t, sizeof(T)> bytes{};
    little_endian::write<T>(bytes, value);
    return WriteBytes(output, bytes);
}

template<std::unsigned_integral T>
bool ReadNumber(std::istream& input, T& value)
{
    std::array<std::uint8_t, sizeof(T)> bytes{};
    if (!ReadBytes(input, bytes))
    {
        return false;
    }
    value = little_endian::read<T>(bytes);
    return true;
}

// Each event is six bytes. Mouse deltas have a signed 16-bit representation.
using EncodedInput = std::array<std::uint8_t, 6>;
enum class EventCode : std::uint8_t { key, mouse };

EncodedInput EncodeInput(const Input& input)
{
    if (const auto* key = std::get_if<KeyTransition>(&input))
    {
        return {std::to_underlying(EventCode::key), key->scan, static_cast<std::uint8_t>(key->pressed), 0, 0, 0};
    }
    const auto& mouse = std::get<mouse_input::Sample>(input);
    EncodedInput event{};
    event[0] = std::to_underlying(EventCode::mouse);
    little_endian::write<std::uint16_t>(std::span{event}.subspan<1, 2>(), std::bit_cast<std::uint16_t>(mouse.dx));
    little_endian::write<std::uint16_t>(std::span{event}.subspan<3, 2>(), std::bit_cast<std::uint16_t>(mouse.dy));
    event[5] = static_cast<std::uint8_t>((mouse.left ? 1 : 0) | (mouse.right ? 2 : 0));
    return event;
}

std::optional<Input> DecodeInput(std::span<const std::uint8_t, 6> event)
{
    switch (static_cast<EventCode>(event[0]))
    {
    case EventCode::key:
        if (event[1] < 128 && event[2] <= 1 && event[3] == 0 && event[4] == 0 && event[5] == 0)
        {
            return KeyTransition{event[1], event[2] != 0};
        }
        break;
    case EventCode::mouse:
        if (event[5] <= 3)
        {
            const auto dx = little_endian::read<std::uint16_t>(event.subspan<1, 2>());
            const auto dy = little_endian::read<std::uint16_t>(event.subspan<3, 2>());
            return mouse_input::Sample{std::bit_cast<std::int16_t>(dx), std::bit_cast<std::int16_t>(dy),
                                       (event[5] & 1) != 0, (event[5] & 2) != 0};
        }
        break;
    }
    return std::nullopt;
}

struct FrameSnapshot
{
    ProcessorState processors;
    std::array<std::array<std::uint8_t, RamView::value_type::extent>, 3> ram{};
    std::array<Input, maxInputsPerFrame> inputs{};
    std::size_t inputCount = 0;
};

bool WriteFrame(std::ostream& file, const FrameSnapshot& frame)
{
    UKNC_PROFILE_SCOPE("Write replay checkpoint");
#ifdef UKNCBTL_REPLAY_TEST_HOOKS
    if (failFrameWrites.load())
    {
        return false;
    }
#endif
    if (!WriteNumber(file, static_cast<std::uint16_t>(frame.inputCount)))
    {
        return false;
    }
    for (const auto& event : std::span{frame.inputs}.first(frame.inputCount))
    {
        if (!WriteBytes(file, EncodeInput(event)))
        {
            return false;
        }
    }
    const auto checkpoint = Checksum(frame.processors, {frame.ram[0], frame.ram[1], frame.ram[2]});
    return WriteNumber(file, checkpoint.cpu) && WriteNumber(file, checkpoint.ppu) &&
           WriteNumber(file, checkpoint.ram) && WriteNumber(file, checkpoint.cpuPc) &&
           WriteNumber(file, checkpoint.ppuPc);
}
}

#ifdef UKNCBTL_REPLAY_TEST_HOOKS
void testing::FailFrameWrites(bool fail)
{
    failFrameWrites.store(fail);
}
#endif

void ConfigureBoard(CMotherboard& board)
{
    board.Reset();
    board.SetMouse(mouseEnabled);
    board.SetSoundAY(false);
    board.SetSoundCovox(false);
    board.SetNetStation(0);
}

void ApplyInput(CMotherboard& board, const Input& input)
{
    if (const auto* key = std::get_if<KeyTransition>(&input))
    {
        board.KeyboardEvent(key->scan, key->pressed);
    }
    else
    {
        const auto& mouse = std::get<mouse_input::Sample>(input);
        board.MouseMove(mouse.dx, mouse.dy, mouse.left, mouse.right);
    }
}

std::string_view Describe(Error error)
{
    switch (error)
    {
    case Error::open: return "could not open the replay file";
    case Error::writer: return "could not start the replay writer";
    case Error::write: return "could not write the replay file";
    case Error::replace: return "could not replace the replay destination";
    case Error::format: return "invalid, truncated, or unsupported replay file";
    case Error::rom: return "the embedded ROM differs from the recording";
    case Error::input: return "invalid input or too many input events in one frame";
    case Error::stopped: return "the guest frame stopped before completion";
    case Error::diverged: return "guest state differs from the recording";
    case Error::verify: return "could not run replay verification";
    }
    return "unknown replay error";
}

class Recorder::Writer
{
public:
    Writer(staged_file::File staged, std::ofstream file)
        : staged_(std::move(staged)), file_(std::move(file)),
          worker_([this] { return WriteFrame(file_, *writing_); }, std::function<void()>{}, "Replay writer") {}

    [[nodiscard]] bool RecordInput(const Input& input)
    {
        const auto* key = std::get_if<KeyTransition>(&input);
        if (filling_->inputCount == filling_->inputs.size() || (key && key->scan >= 128))
        {
            return false;
        }
        filling_->inputs[filling_->inputCount++] = input;
        return true;
    }

    [[nodiscard]] bool Submit(CMotherboard& board)
    {
        {
            UKNC_PROFILE_SCOPE("Capture replay checkpoint");
            filling_->processors = CaptureProcessors(board);
            const auto planes = ViewRam(board);
            for (std::size_t plane = 0; plane < planes.size(); ++plane)
            {
                std::ranges::copy(planes[plane], filling_->ram[plane].begin());
            }
        }
        if (!Drain())
        {
            return false;
        }
        std::swap(filling_, writing_);
        filling_->inputCount = 0;
        pending_ = worker_.Start();
        return pending_;
    }

    [[nodiscard]] std::expected<void, Error> Finish(std::uint64_t frames)
    {
        if (!Drain() || !WriteNumber(file_, footer) || !WriteNumber(file_, frames))
        {
            return std::unexpected(Error::write);
        }
        file_.close();
        if (!file_)
        {
            return std::unexpected(Error::write);
        }
        if (!staged_.Commit())
        {
            return std::unexpected(Error::replace);
        }
        return {};
    }

private:
    [[nodiscard]] bool Drain()
    {
        if (!std::exchange(pending_, false))
        {
            return true;
        }
        UKNC_PROFILE_SCOPE("Replay writer handoff");
        return worker_.WaitOutcome() == FrameWorker::Outcome::completed;
    }

    staged_file::File staged_;
    std::ofstream file_;
    std::array<FrameSnapshot, 2> frames_{};
    // These pointers change only after the worker has released the writing buffer.
    FrameSnapshot* filling_ = &frames_[0];
    FrameSnapshot* writing_ = &frames_[1];
    bool pending_ = false;
    FrameWorker worker_; // Joins before the stream and frame buffers are destroyed.
};

Recorder::Recorder(std::unique_ptr<Writer> writer) : writer_(std::move(writer)) {}
Recorder::Recorder(Recorder&&) noexcept = default;
Recorder::~Recorder() = default;

std::expected<Recorder, Error> Recorder::Start(const std::filesystem::path& path, const CMotherboard& board)
{
    auto staged = staged_file::File::Create(path);
    if (!staged)
    {
        return std::unexpected(Error::open);
    }
    std::ofstream file(staged->Path(), std::ios::binary | std::ios::trunc);
    if (!file)
    {
        return std::unexpected(Error::open);
    }
    if (!WriteBytes(file, signature) || !WriteNumber(file, RomFingerprint(board)))
    {
        return std::unexpected(Error::write);
    }
    try
    {
        return Recorder(std::make_unique<Writer>(std::move(*staged), std::move(file)));
    }
    catch (const std::system_error&)
    {
        return std::unexpected(Error::writer);
    }
}

void Recorder::RecordInput(const Input& input)
{
    if (!finished_ && !error_ && !writer_->RecordInput(input))
    {
        error_ = Error::input;
    }
}

std::expected<void, Error> Recorder::CompleteFrame(CMotherboard& board)
{
    if (error_)
    {
        return std::unexpected(*error_);
    }
    if (finished_ || !writer_->Submit(board))
    {
        error_ = Error::write;
        return std::unexpected(*error_);
    }
    ++frames_;
    return {};
}

std::expected<void, Error> Recorder::Finish()
{
    if (error_)
    {
        return std::unexpected(*error_);
    }
    if (finished_)
    {
        return {};
    }
    const auto result = writer_->Finish(frames_);
    if (result)
    {
        finished_ = true;
    }
    else
    {
        error_ = result.error();
    }
    return result;
}

Verification Verify(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        return std::unexpected(Failure{.error = Error::open});
    }
    std::array<std::uint8_t, signature.size()> header{};
    std::uint64_t rom = 0;
    if (!ReadBytes(file, header) || header != signature || !ReadNumber(file, rom))
    {
        return std::unexpected(Failure{.error = Error::format});
    }

    CMotherboard board;
    const preview_roms::Roms roms(board);
    if (RomFingerprint(board) != rom)
    {
        return std::unexpected(Failure{.error = Error::rom});
    }
    ConfigureBoard(board);

    for (std::uint64_t frame = 1;; ++frame)
    {
        const auto invalid = std::unexpected(Failure{.error = Error::format, .frame = frame});
        std::uint16_t count = 0;
        if (!ReadNumber(file, count))
        {
            return invalid;
        }
        if (count == footer)
        {
            std::uint64_t frames = 0;
            if (ReadNumber(file, frames) && frames == frame - 1 &&
                file.peek() == std::char_traits<char>::eof() && file.eof() && !file.bad())
            {
                return frames;
            }
            return invalid;
        }
        if (count > maxInputsPerFrame)
        {
            return invalid;
        }
        for (std::uint16_t index = 0; index < count; ++index)
        {
            EncodedInput bytes{};
            if (!ReadBytes(file, bytes))
            {
                return invalid;
            }
            const auto input = DecodeInput(bytes);
            if (!input)
            {
                return invalid;
            }
            ApplyInput(board, *input);
        }
        Checkpoint expected{};
        if (!ReadNumber(file, expected.cpu) || !ReadNumber(file, expected.ppu) ||
            !ReadNumber(file, expected.ram) || !ReadNumber(file, expected.cpuPc) || !ReadNumber(file, expected.ppuPc))
        {
            return invalid;
        }
        if (!board.SystemFrame())
        {
            return std::unexpected(Failure{.error = Error::stopped, .frame = frame});
        }
        const auto actual = Checksum(CaptureProcessors(board), ViewRam(board));
        if (actual != expected)
        {
            return std::unexpected(Failure{Error::diverged, frame, Divergence{expected, actual}});
        }
    }
}

std::vector<Verification> VerifyBatch(std::span<const std::filesystem::path> paths, std::size_t jobs)
{
    std::vector<Verification> results(paths.size());
    std::atomic<std::size_t> next{0};
    const auto verify_next = [&] {
        for (auto index = next.fetch_add(1, std::memory_order_relaxed); index < paths.size();
             index = next.fetch_add(1, std::memory_order_relaxed))
        {
            try
            {
                results[index] = Verify(paths[index]);
            }
            catch (const std::exception&)
            {
                results[index] = std::unexpected(Failure{.error = Error::verify});
            }
        }
    };
    const auto worker_count = std::min(paths.size(), std::clamp(jobs, std::size_t{1}, maxVerifyJobs));
    {
        std::vector<std::jthread> workers;
        for (std::size_t worker = 1; worker < worker_count; ++worker)
        {
            try
            {
                workers.emplace_back(verify_next);
            }
            catch (const std::system_error&)
            {
                break; // The caller and already-started workers finish the queue.
            }
        }
        verify_next();
    } // Every worker has joined before results can move.
    return results;
}
}
