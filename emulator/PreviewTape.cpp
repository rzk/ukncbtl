/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "PreviewTape.h"
#include "util/PathIdentity.h"
#include "FrameWorker.h"
#include "emubase/Board.h"
#include "util/Profiler.h"
#include <chrono>
#include <utility>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <variant>
#ifdef UKNCBTL_TAPE_TEST_HOOKS
#include "TapeTestHooks.h"
#include <atomic>

namespace
{
std::atomic<bool> failRecordingWrites{false};
std::atomic<int> failPlaybackAt{-1};
}

void preview_tape::testing::FailRecordingWrites(bool fail)
{
    failRecordingWrites.store(fail);
}

void preview_tape::testing::FailPlaybackAt(int position)
{
    failPlaybackAt.store(position);
}
#endif

class preview_tape::Session::PlaybackReader
{
public:
    explicit PlaybackReader(WavPcmFile file)
        : file_(std::move(file)), LENGTH(file_.Length()), FREQUENCY(file_.Frequency()),
          reader_([this] { return ReadBlock(); }, {}, "Tape playback") {}

    void Prefetch()
    {
        const auto& block = blocks_[reading_];
        if (pending_ || block.failed || position_ + block.size - offset_ >= LENGTH)
        {
            return;
        }
        pending_ = reader_.Start();
        if (!pending_)
        {
            blocks_[reading_].failed = true;
        }
    }

    [[nodiscard]] std::expected<std::uint32_t, WavError> ReadOne()
    {
        if (offset_ == blocks_[reading_].size)
        {
            if (blocks_[reading_].failed)
            {
                return std::unexpected(WavError::io_error);
            }
            if (position_ == LENGTH)
            {
                return std::unexpected(WavError::end_of_data);
            }
            Prefetch();
            if (!pending_)
            {
                return std::unexpected(WavError::io_error);
            }
            Collect();
            std::swap(reading_, filling_);
            offset_ = 0;
            const auto& block = blocks_[reading_];
            if (block.size == 0)
            {
                return std::unexpected(block.failed ? WavError::io_error : WavError::end_of_data);
            }
            Prefetch();
        }
        ++position_;
        return blocks_[reading_].samples[offset_++];
    }

    [[nodiscard]] bool Seek(std::uint32_t position)
    {
        if (position > LENGTH)
        {
            return false;
        }
        Collect();
        const bool MOVED = file_.SetPosition(position).has_value();
        blocks_[reading_].size = offset_ = 0;
        blocks_[reading_].failed = !MOVED;
        if (MOVED)
        {
            position_ = position;
        }
        return MOVED;
    }

    [[nodiscard]] bool Close()
    {
        Collect();
        return file_.Close().has_value();
    }

    [[nodiscard]] std::uint32_t Position() const { return position_; }
    [[nodiscard]] std::uint32_t Length() const { return LENGTH; }
    [[nodiscard]] int Frequency() const { return FREQUENCY; }

private:
    struct Block
    {
        std::array<std::uint32_t, 4096> samples{};
        std::size_t size = 0;
        bool failed = false;
    };

    bool ReadBlock()
    {
        auto& block = blocks_[filling_];
        block.size = 0;
        block.failed = false;
        auto count = (std::min)(block.samples.size(), static_cast<std::size_t>(LENGTH - file_.Position()));
        bool injected_failure = false;
#ifdef UKNCBTL_TAPE_TEST_HOOKS
        const int FAILURE_POSITION = failPlaybackAt.load();
        const auto POSITION = file_.Position();
        if (FAILURE_POSITION >= 0 && static_cast<std::uint32_t>(FAILURE_POSITION) >= POSITION &&
            static_cast<std::uint32_t>(FAILURE_POSITION) - POSITION < count)
        {
            count = static_cast<std::uint32_t>(FAILURE_POSITION) - POSITION;
            injected_failure = true;
        }
#endif
        const auto RESULT = file_.ReadSamples(std::span{block.samples}.first(count));
        block.size = RESULT.samples;
        return !RESULT.error && !injected_failure;
    }

    void Collect()
    {
        if (!pending_)
        {
            return;
        }
        UKNC_PROFILE_SCOPE("Tape playback handoff");
        blocks_[filling_].failed = reader_.WaitOutcome() != FrameWorker::Outcome::completed;
        pending_ = false;
    }

    WavPcmFile file_;
    const std::uint32_t LENGTH;
    const int FREQUENCY;
    std::array<Block, 2> blocks_;
    std::size_t reading_ = 0, filling_ = 1, offset_ = 0;
    std::uint32_t position_ = 0;
    bool pending_ = false;
    FrameWorker reader_;
};

class preview_tape::Session::RecordingWriter
{
public:
    explicit RecordingWriter(WavPcmFile file)
        : file_(std::move(file)), LIMIT(file_.RecordingLimit()), FREQUENCY(file_.Frequency()),
          writer_([this] {
              UKNC_PROFILE_SCOPE("Write tape sample block");
#ifdef UKNCBTL_TAPE_TEST_HOOKS
              if (failRecordingWrites.load())
              {
                  return false;
              }
#endif
              const auto& block = blocks_[writing_];
              UKNC_PROFILE_VALUE(block.size);
              return file_.WriteSamples(std::span{block.samples}.first(block.size)).has_value();
          }, {}, "Tape recording") {}

    [[nodiscard]] std::expected<void, WavError> WriteOne(std::uint32_t value)
    {
        if (failed_)
        {
            return std::unexpected(WavError::io_error);
        }
        if (position_ >= LIMIT)
        {
            return std::unexpected(WavError::invalid_position);
        }
        if (blocks_[filling_].size == BLOCK_SIZE)
        {
            Collect(true);
            Submit();
        }
        if (failed_)
        {
            return std::unexpected(WavError::io_error);
        }
        auto& block = blocks_[filling_];
        block.samples[block.size++] = static_cast<std::uint8_t>(value >> 24);
        ++position_;
        length_ = (std::max)(length_, position_);
        return {};
    }

    [[nodiscard]] bool Check()
    {
        Collect(false);
        return !failed_;
    }

    [[nodiscard]] bool Sync()
    {
        Drain();
        if (!file_.Sync())
        {
            failed_ = true;
        }
        return !failed_;
    }

    [[nodiscard]] bool Rewind()
    {
        Drain();
        if (failed_ || !file_.SetPosition(0))
        {
            return false;
        }
        position_ = 0;
        return true;
    }

    [[nodiscard]] bool Close()
    {
        Drain();
        const bool CLOSED = file_.Close().has_value();
        return CLOSED && !failed_;
    }

    [[nodiscard]] bool Failed() const { return failed_; }
    [[nodiscard]] std::uint32_t Position() const { return position_; }
    [[nodiscard]] std::uint32_t Length() const { return length_; }
    [[nodiscard]] int Frequency() const { return FREQUENCY; }

private:
    static constexpr std::size_t BLOCK_SIZE = 4096;
    struct Block
    {
        std::array<std::uint8_t, BLOCK_SIZE> samples{};
        std::size_t size = 0;
    };
    void Submit()
    {
        if (pending_ || failed_ || blocks_[filling_].size == 0)
        {
            return;
        }
        // The writer owns the submitted block and file until collection.
        std::swap(filling_, writing_);
        pending_ = writer_.Start();
        if (!pending_)
        {
            MarkFailed();
        }
    }
    void Collect(bool wait)
    {
        if (!pending_ || (!wait && !writer_.WaitFor(std::chrono::milliseconds(0))))
        {
            return;
        }
        UKNC_PROFILE_SCOPE("Tape recording handoff");
        const auto OUTCOME = writer_.WaitOutcome();
        pending_ = false;
        blocks_[writing_].size = 0;
        if (OUTCOME != FrameWorker::Outcome::completed)
        {
            MarkFailed();
        }
    }
    void MarkFailed()
    {
        failed_ = true;
        blocks_[filling_].size = 0;
        position_ = file_.Position();
        length_ = file_.Length();
    }
    void Drain()
    {
        Collect(true);
        Submit();
        Collect(true);
    }

    WavPcmFile file_;
    const std::uint32_t LIMIT;
    const int FREQUENCY;
    std::array<Block, 2> blocks_;
    std::size_t filling_ = 0, writing_ = 1;
    std::uint32_t position_ = 0, length_ = 0;
    bool pending_ = false, failed_ = false;
    FrameWorker writer_;
};

preview_tape::Session::Session(CMotherboard& board) : board_(board) {}
preview_tape::Session::~Session() { (void)Close(); }

bool preview_tape::Session::Open(const std::filesystem::path& path)
{
    if (Inserted() || path.empty())
    {
        return false;
    }
    auto saved = path;
    auto file = WavPcmFile::Open(path);
    if (!file)
    {
        return false;
    }
    return Insert(std::move(saved), std::move(*file), FileMode::playback);
}

bool preview_tape::Session::Insert(std::filesystem::path path, WavPcmFile file, FileMode mode)
{
    if (Inserted())
    {
        return false;
    }
    try
    {
        if (mode == FileMode::recording)
        {
            medium_ = std::make_unique<RecordingWriter>(std::move(file));
        }
        else
        {
            medium_ = std::make_unique<PlaybackReader>(std::move(file));
        }
    }
    catch (...) { return false; }
    path_ = std::move(path);
    waveform_.fill(128);
    return true;
}

preview_tape::Session::PlaybackReader* preview_tape::Session::Playback() const
{
    const auto* stream = std::get_if<std::unique_ptr<PlaybackReader>>(&medium_);
    return (stream != nullptr) ? stream->get() : nullptr;
}

preview_tape::Session::RecordingWriter* preview_tape::Session::Recorder() const
{
    const auto* stream = std::get_if<std::unique_ptr<RecordingWriter>>(&medium_);
    return (stream != nullptr) ? stream->get() : nullptr;
}

preview_tape::AsyncPrepare::Result::Result(
    std::filesystem::path source, std::expected<WavPcmFile, WavError> file, FileMode fileMode)
    : path(std::move(source)), mode(fileMode)
{
    if (file)
    {
        stream.emplace(std::move(*file));
    }
}

bool preview_tape::AsyncPrepare::Result::InsertInto(Session& session) &&
{
    if (!stream || session.Inserted())
    {
        return false;
    }
    const bool INSERTED = session.Insert(std::move(path), std::move(*stream), mode);
    stream.reset();
    return INSERTED;
}

bool preview_tape::AsyncPrepare::Result::Close()
{
    if (!stream)
    {
        return false;
    }
    const bool CLOSED = static_cast<bool>(stream->Close());
    stream.reset();
    return CLOSED;
}

preview_tape::AsyncPrepare::Result preview_tape::AsyncPrepare::Prepare(std::filesystem::path path, FileMode mode)
{
    const auto OPEN = [&]() -> std::expected<WavPcmFile, WavError> {
        try
        {
            if (mode == FileMode::playback)
            {
                return WavPcmFile::Open(path);
            }
            auto file = WavPcmFile::Create(path, 44100);
            if (file && !file->Sync())
            {
                return std::unexpected(WavError::io_error);
            }
            return file;
        }
        catch (...) { return std::unexpected(WavError::io_error); }
    };
    auto file = OPEN();
    return Result(std::move(path), std::move(file), mode);
}

bool preview_tape::AsyncPrepare::Start(std::filesystem::path path, FileMode mode)
{
    if (Pending() || path.empty())
    {
        return false;
    }
    try
    {
        path_ = std::move(path);
        result_.Start([source = path_, mode]() mutable { return Prepare(std::move(source), mode); });
        mode_ = mode;
        return true;
    }
    catch (...) { path_.clear(); return false; }
}

std::optional<preview_tape::AsyncPrepare::Result> preview_tape::AsyncPrepare::Poll()
{
    if (!result_.Ready())
    {
        return std::nullopt;
    }
    return Finish();
}

std::optional<preview_tape::AsyncPrepare::Result> preview_tape::AsyncPrepare::Finish()
{
    if (!Pending())
    {
        return std::nullopt;
    }
    auto result = result_.Take();
    path_.clear();
    return result;
}

bool preview_tape::Session::Create(const std::filesystem::path& path)
{
    if (Inserted() || path.empty())
    {
        return false;
    }
    auto saved = path;
    auto file = WavPcmFile::Create(path, 44100);
    if (!file)
    {
        return false;
    }
    return Insert(std::move(saved), std::move(*file), FileMode::recording);
}

std::uint32_t preview_tape::Session::Position() const
{
    if (const auto* recorder = Recorder())
    {
        return recorder->Position();
    }
    if (const auto* playback = Playback())
    {
        return playback->Position();
    }
    return 0;
}

std::uint32_t preview_tape::Session::Length() const
{
    if (const auto* recorder = Recorder())
    {
        return recorder->Length();
    }
    if (const auto* playback = Playback())
    {
        return playback->Length();
    }
    return 0;
}

int preview_tape::Session::Frequency() const
{
    if (const auto* recorder = Recorder())
    {
        return recorder->Frequency();
    }
    if (const auto* playback = Playback())
    {
        return playback->Frequency();
    }
    return 0;
}

bool preview_tape::Session::Close()
{
    Stop();
    bool closed = true;
    if (auto* recorder = Recorder())
    {
        closed = recorder->Close();
    }
    else if (auto* playback = Playback())
    {
        closed = playback->Close();
    }
    medium_.emplace<std::monostate>();
    path_.clear();
    waveform_.fill(128);
    const bool FAILED = std::exchange(error_, false);
    return closed && !FAILED;
}

bool preview_tape::Session::Play()
{
    auto* recorder = Recorder();
    if (((recorder != nullptr) && recorder->Failed()) || !transport_.Play(Inserted()))
    {
        return false;
    }
    if (recorder != nullptr)
    {
        board_.SetTapeWriteCallbackWithContext(Write, this, recorder->Frequency());
    }
    else
    {
        auto& playback = *Playback();
        playback.Prefetch();
        board_.SetTapeReadCallbackWithContext(Read, this, playback.Frequency());
    }
    return true;
}

void preview_tape::Session::Stop()
{
    if (!transport_.Stop())
    {
        return;
    }
    if (auto* recorder = Recorder())
    {
        board_.SetTapeWriteCallbackWithContext(nullptr, nullptr, 0);
        if (!recorder->Sync())
        {
            error_ = true;
        }
    }
    else
    {
        board_.SetTapeReadCallbackWithContext(nullptr, nullptr, 0);
    }
}

bool preview_tape::Session::Rewind()
{
    auto* playback = Playback();
    auto* recorder = Recorder();
    const bool REWOUND = (recorder != nullptr) ? recorder->Rewind() : (playback != nullptr) && playback->Seek(0);
    if (!REWOUND) { Stop(); return false; }
    if ((playback != nullptr) && Playing())
    {
        playback->Prefetch();
    }
    waveform_.fill(128);
    return true;
}

bool preview_tape::Session::Seek(std::uint32_t position)
{
    auto* playback = Playback();
    if ((playback == nullptr) || Playing() || !playback->Seek(position))
    {
        return false;
    }
    waveform_.fill(128);
    return true;
}

bool preview_tape::Session::Read(void* context, unsigned samples)
{
    auto& self = *static_cast<Session*>(context);
    const auto RESULT = tape::Read(*self.Playback(), samples, self.waveform_);
    if (RESULT.stop)
    {
        self.Stop();
    }
    self.error_ |= RESULT.error.has_value();
    return RESULT.bit;
}

void preview_tape::Session::Write(void* context, int value, unsigned samples)
{
    auto& self = *static_cast<Session*>(context);
    const auto RESULT = tape::Write(*self.Recorder(), static_cast<std::uint32_t>(value), samples, self.waveform_);
    if (RESULT.stop)
    {
        self.Stop();
    }
    self.error_ |= RESULT.error.has_value();
}

bool preview_tape::Session::Conflicts(const std::filesystem::path& path) const
{
    if (!Inserted() || path.empty())
    {
        return false;
    }
    return path_identity::SameFile(path_, path);
}

bool preview_tape::Session::TakeError()
{
    if (auto* recorder = Recorder(); (recorder != nullptr) && Playing() && !recorder->Check())
    {
        Stop();
    }
    return std::exchange(error_, false);
}
