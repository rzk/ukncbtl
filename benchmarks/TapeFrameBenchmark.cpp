/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Workloads.h"
#include "FrameWorker.h"
#include "PreviewTape.h"
#include "util/WavPcmFile.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <cstdint>
#include <ios>
#include <optional>
#include <ratio>
#include <span>
#include <string>
#include <system_error>
#include <utility>

void DebugLog(const wchar_t* /*unused*/)
{
}

namespace
{
constexpr int Frames = 200;
constexpr int Repetitions = 5;
using Clock = std::chrono::steady_clock;
enum class Mode { noTape, direct, buffered };

struct DirectRecording
{
    std::optional<WavPcmFile> file;
    std::array<std::uint8_t, 256> waveform{};
    bool failed = false;

    static void Write(void* context, int value, unsigned samples)
    {
        auto& recording = *static_cast<DirectRecording*>(context);
        if (!recording.file)
        {
            recording.failed = true;
            return;
        }
        const auto RESULT = tape::Write(*recording.file, static_cast<std::uint32_t>(value), samples, recording.waveform);
        recording.failed |= RESULT.error.has_value();
    }
};

double Measure(const std::filesystem::path& path, Mode mode)
{
    CMotherboard board;
    workloads::Prepare(board);
    preview_tape::Session tape(board);
    DirectRecording direct;
    if (mode == Mode::direct)
    {
        auto file = WavPcmFile::Create(path, 44100);
        if (!file)
        {
            return -1;
        }
        direct.file.emplace(std::move(*file));
        board.SetTapeWriteCallbackWithContext(DirectRecording::Write, &direct, 44100);
    }
    if (mode == Mode::buffered && (!tape.Create(path) || !tape.Play()))
    {
        return -1;
    }
    FrameWorker worker([&] { return board.SystemFrame(); });
    const auto START = Clock::now();
    for (int frame = 0; frame < Frames; ++frame)
    {
        if (!worker.Start() || !worker.Wait())
        {
            return -1;
        }
    }
    if (mode == Mode::buffered)
    {
        tape.Stop();
        if (tape.TakeError() || !tape.Close())
        {
            return -1;
        }
    }
    if (mode == Mode::direct)
    {
        board.SetTapeWriteCallbackWithContext(nullptr, nullptr, 0);
        if (direct.failed || !direct.file || !direct.file->Sync() || !direct.file->Close())
        {
            return -1;
        }
    }
    const auto ELAPSED = std::chrono::duration<double, std::milli>(Clock::now() - START).count();
    if (mode != Mode::noTape)
    {
        auto file = WavPcmFile::Open(path);
        if (!file || file->Frequency() != 44100 || file->Length() != Frames * 44100 / FRAMERATE)
        {
            return -1;
        }
    }
    return ELAPSED / Frames;
}

bool SameRecording(const std::filesystem::path& first, const std::filesystem::path& second)
{
    std::ifstream a(first, std::ios::binary), b(second, std::ios::binary);
    if (!a || !b)
    {
        return false;
    }
    using It = std::istreambuf_iterator<char>;
    return std::equal(It(a), It(), It(b), It());
}

struct DirectPlayback
{
    CMotherboard& board;
    WavPcmFile& file;
    std::array<std::uint8_t, 256> waveform{};
    bool failed = false;

    static bool Read(void* context, unsigned samples)
    {
        auto& playback = *static_cast<DirectPlayback*>(context);
        const auto RESULT = tape::Read(playback.file, samples, playback.waveform);
        playback.failed |= RESULT.error.has_value();
        if (RESULT.stop)
        {
            playback.board.SetTapeReadCallbackWithContext(nullptr, nullptr, 0);
        }
        return RESULT.bit;
    }
};

double MeasurePlayback(const std::filesystem::path& path, bool buffered)
{
    CMotherboard board;
    workloads::Prepare(board);
    auto* ports = board.GetPPUMemoryController();
    ports->SetWord(0177716, false, 0100004);
    preview_tape::Session tape(board);
    auto file = WavPcmFile::Open(path);
    if (!file)
    {
        return -1;
    }
    DirectPlayback direct{.board = board, .file = *file};
    if (buffered)
    {
        if (!tape.Open(path) || !tape.Play())
        {
            return -1;
        }
    }
    else
    {
        board.SetTapeReadCallbackWithContext(DirectPlayback::Read, &direct, file->Frequency());
    }

    FrameWorker worker([&] { return board.SystemFrame(); });
    const auto START = Clock::now();
    for (int frame = 0; frame < Frames; ++frame)
    {
        if (!worker.Start() || !worker.Wait())
        {
            return -1;
        }
        const auto WAVEFORM = buffered ? tape.Waveform() : std::span<const std::uint8_t>{direct.waveform};
        const auto EXPECTED = frame % 2 == 0 ? 0 : 255;
        if (WAVEFORM.back() != EXPECTED || (ports->GetWord(0177716, false, false) & 1) != static_cast<int>(EXPECTED == 0))
        {
            return -1;
        }
    }
    if (buffered)
    {
        if (tape.Playing() || tape.Position() != tape.Length() || tape.TakeError() || !tape.Close())
        {
            return -1;
        }
    }
    else if (direct.failed || file->Position() != file->Length() || !file->Close())
    {
        return -1;
    }
    const auto ELAPSED = std::chrono::duration<double, std::milli>(Clock::now() - START).count();
    return ELAPSED / Frames;
}

bool MakePlaybackFixture(const std::filesystem::path& path)
{
    auto file = WavPcmFile::Create(path, 44100);
    if (!file)
    {
        return false;
    }
    std::array<std::uint8_t, 44100 / FRAMERATE> samples;
    for (int frame = 0; frame < Frames; ++frame)
    {
        samples.fill(frame % 2 == 0 ? 0 : 255);
        if (!file->WriteSamples(samples))
        {
            return false;
        }
    }
    return file->Close().has_value();
}
}

int main() try
{
    const auto DIRECTORY = std::filesystem::temp_directory_path() /
        ("ukncbtl-tape-benchmark-" + std::to_string(Clock::now().time_since_epoch().count()));
    std::error_code error;
    if (!std::filesystem::create_directory(DIRECTORY, error))
    {
        return 1;
    }
    const auto DIRECT_PATH = DIRECTORY / "direct.wav";
    const auto BUFFERED_PATH = DIRECTORY / "buffered.wav";
    const auto PLAYBACK_PATH = DIRECTORY / "playback.wav";
    struct Cleanup
    {
        std::filesystem::path directory, direct, buffered, playback;
        ~Cleanup()
        {
            std::error_code ec;
            std::filesystem::remove(direct, ec);
            std::filesystem::remove(buffered, ec);
            std::filesystem::remove(playback, ec);
            std::filesystem::remove(directory, ec);
        }
    } cleanup{.directory = DIRECTORY, .direct = DIRECT_PATH, .buffered = BUFFERED_PATH, .playback = PLAYBACK_PATH};
    if (!MakePlaybackFixture(PLAYBACK_PATH))
    {
        return 1;
    }
    std::array<double, Repetitions> baseline{}, direct{}, buffered{};
    std::array<double, Repetitions> direct_playback{}, buffered_playback{};
    bool success = true;
    for (int i = 0; i < Repetitions; ++i)
    {
        baseline[i] = Measure({}, Mode::noTape);
        if (i % 2 == 0)
        {
            direct[i] = Measure(DIRECT_PATH, Mode::direct);
            buffered[i] = Measure(BUFFERED_PATH, Mode::buffered);
            direct_playback[i] = MeasurePlayback(PLAYBACK_PATH, false);
            buffered_playback[i] = MeasurePlayback(PLAYBACK_PATH, true);
        }
        else
        {
            buffered[i] = Measure(BUFFERED_PATH, Mode::buffered);
            direct[i] = Measure(DIRECT_PATH, Mode::direct);
            buffered_playback[i] = MeasurePlayback(PLAYBACK_PATH, true);
            direct_playback[i] = MeasurePlayback(PLAYBACK_PATH, false);
        }
        if (baseline[i] < 0 || direct[i] < 0 || buffered[i] < 0 || direct_playback[i] < 0 ||
            buffered_playback[i] < 0 || !SameRecording(DIRECT_PATH, BUFFERED_PATH))
        { success = false; break; }
    }
    if (!success) { std::fprintf(stderr, "Tape workload failed or produced different WAV output.\n"); return 1; }
    std::ranges::sort(baseline);
    std::ranges::sort(direct);
    std::ranges::sort(buffered);
    std::ranges::sort(direct_playback);
    std::ranges::sort(buffered_playback);
    std::printf("Median milliseconds per synthetic frame: no tape %.3f, direct recording %.3f, buffered recording %.3f\n",
        baseline[Repetitions / 2], direct[Repetitions / 2], buffered[Repetitions / 2]);
    std::printf("Median milliseconds per synthetic frame: direct playback %.3f, read-ahead playback %.3f\n",
        direct_playback[Repetitions / 2], buffered_playback[Repetitions / 2]);
}
catch (const std::exception& error)
{
    std::fprintf(stderr, "Tape benchmark failed: %s\n", error.what());
    return 1;
}
catch (...)
{
    std::fputs("Tape benchmark failed with an unknown error.\n", stderr);
    return 1;
}
