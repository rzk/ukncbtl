/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Workloads.h"
#include "FrameWorker.h"
#include "util/Profiler.h"
#include "VideoDecoder.h"
#include "util/ScreenScale.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>
#include <ratio>

void DebugLog(const wchar_t* /*unused*/)
{
}

namespace
{
constexpr int Frames = 200;
constexpr int Repetitions = 5;
using Clock = std::chrono::steady_clock;
enum class Mode { serial, overlap, parallelRows };

struct Result
{
    double frameMs = -1;
    double prepareMs = 0;
    std::uint32_t checksum = 0;
};

void PrepareVideo(CMotherboard& board)
{
    board.SetRAMWord(0, 0000270, 0x8000);
    board.SetRAMWord(0, 0000272, 0x7006);
    board.SetRAMWord(0, 0x7000, 0x3210);
    board.SetRAMWord(0, 0x7002, 0x7654);
    board.SetRAMWord(0, 0x7004, 0x8000);
    board.SetRAMWord(0, 0x7006, 0x7008);
    board.SetRAMWord(0, 0x7008, 0x8000);
    board.SetRAMWord(0, 0x700a, 0x7008);
    for (int offset = 0; offset < 80; ++offset)
    {
        for (int plane = 0; plane < 3; ++plane)
        {
            board.SetRAMByte(plane, static_cast<uint16_t>(0x8000 + offset),
                static_cast<uint8_t>(((offset * 37) + (plane * 71)) & 0xff));
        }
    }
}

Result Measure(Mode mode, int displayMode)
{
    CMotherboard board;
    workloads::Prepare(board);
    PrepareVideo(board);
    video::MemorySnapshot snapshot;
    std::vector<uint32_t> pixels(video::Width * video::Height);
    const auto& size = screen_scale::GetMode(displayMode);
    std::vector<uint32_t> scaled(static_cast<std::size_t>(size.width) * size.height);
    std::array<uint32_t, 128> colors{};
    for (unsigned i = 0; i < colors.size(); ++i)
    {
        colors[i] = i * 0x10101;
    }
    FrameWorker worker([&] { return board.SystemFrame(); });
    video::ParallelDecoder video_worker(mode == Mode::parallelRows);
    const bool OVERLAP = mode != Mode::serial;
    std::uint32_t checksum = 2166136261U;
    Clock::duration preparation_time{};
    const auto START = Clock::now();
    for (int frame = 0; frame < Frames; ++frame)
    {
        UKNC_PROFILE_SCOPE("Frame overlap benchmark iteration");
        if (OVERLAP)
        {
            video::CaptureMemory(board, snapshot);
            if (!worker.Start())
            {
                return {};
            }
        }
        const auto PREPARE_STARTED = Clock::now();
        bool prepared = false;
        if (mode == Mode::parallelRows)
        {
            prepared = video_worker.RenderScaled(snapshot, pixels, colors, displayMode, scaled);
        }
        else
        {
            prepared = (OVERLAP ? video::RenderRgb(snapshot, pixels, colors) : video::RenderRgb(board, pixels, colors)) &&
                       screen_scale::Apply(displayMode, pixels, scaled);
        }
        preparation_time += Clock::now() - PREPARE_STARTED;
        if (!prepared)
        {
            return {};
        }
        checksum = (checksum * 16777619U) ^ scaled[(static_cast<std::size_t>(frame) * 3433) % scaled.size()];
        if (OVERLAP ? !worker.Wait() : !board.SystemFrame())
        {
            return {};
        }
    }
    const auto ELAPSED = std::chrono::duration<double, std::milli>(Clock::now() - START).count();
    return {.frameMs = ELAPSED / Frames, .prepareMs = std::chrono::duration<double, std::milli>(preparation_time).count() / Frames, .checksum = checksum};
}

bool BenchmarkMode(int displayMode)
{
    std::array<std::array<double, Repetitions>, 3> timings{};
    auto prepare_timings = timings;
    constexpr std::array MODES{Mode::serial, Mode::overlap, Mode::parallelRows};
    for (int i = 0; i < Repetitions; ++i)
    {
        std::array<std::uint32_t, MODES.size()> checksums{};
        for (std::size_t offset = 0; offset < MODES.size(); ++offset)
        {
            const auto INDEX = (i + offset) % MODES.size();
            const auto RESULT = Measure(MODES[INDEX], displayMode);
            if (RESULT.frameMs < 0)
            { std::fprintf(stderr, "Frame workload failed.\n"); return false; }
            timings[INDEX][i] = RESULT.frameMs;
            prepare_timings[INDEX][i] = RESULT.prepareMs;
            checksums[INDEX] = RESULT.checksum;
        }
        if (checksums[0] != checksums[1] || checksums[0] != checksums[2])
        { std::fprintf(stderr, "Frame workload produced different video output.\n"); return false; }
    }
    for (auto& times : timings)
    {
        std::ranges::sort(times);
    }
    for (auto& times : prepare_timings)
    {
        std::ranges::sort(times);
    }
    std::printf("Mode %d median ms per synthetic frame: serial %.3f, overlap %.3f, parallel bands %.3f\n",
        displayMode, timings[0][Repetitions / 2], timings[1][Repetitions / 2], timings[2][Repetitions / 2]);
    std::printf("Mode %d median ms preparing video: serial %.3f, overlap %.3f, parallel bands %.3f\n",
        displayMode, prepare_timings[0][Repetitions / 2], prepare_timings[1][Repetitions / 2], prepare_timings[2][Repetitions / 2]);
    return true;
}

bool BenchmarkIdle(int displayMode)
{
    CMotherboard board;
    PrepareVideo(board);
    const auto& size = screen_scale::GetMode(displayMode);
    std::vector<uint32_t> raw(video::Width * video::Height);
    std::vector<uint32_t> expected(static_cast<std::size_t>(size.width) * size.height), scaled(expected.size());
    std::array<uint32_t, 128> colors{};
    for (unsigned i = 0; i < colors.size(); ++i)
    {
        colors[i] = i * 0x10101;
    }

    video::MemorySnapshot snapshot;
    video::ParallelDecoder decoder;
    if (!video::UpdateMemorySnapshot(board, snapshot) || !decoder.RenderScaled(snapshot, raw, colors, displayMode, scaled))
    {
        return false;
    }
    std::array<double, Repetitions> redraw_times{}, reuse_times{};
    for (int i = 0; i < Repetitions; ++i)
    {
        auto start = Clock::now();
        for (int frame = 0; frame < Frames; ++frame)
        {
            if (!video::RenderRgb(board, raw, colors) || !screen_scale::Apply(displayMode, raw, expected))
            {
                return false;
            }
        }
        redraw_times[i] = std::chrono::duration<double, std::milli>(Clock::now() - start).count() / Frames;

        start = Clock::now();
        for (int frame = 0; frame < Frames; ++frame)
        {
            if (video::UpdateMemorySnapshot(board, snapshot))
            {
                return false;
            }
        }
        reuse_times[i] = std::chrono::duration<double, std::milli>(Clock::now() - start).count() / Frames;
        if (expected != scaled)
        {
            return false;
        }
    }
    std::ranges::sort(redraw_times);
    std::ranges::sort(reuse_times);
    std::printf("Mode %d median ms preparing unchanged video: redraw %.3f, reused %.3f\n",
        displayMode, redraw_times[Repetitions / 2], reuse_times[Repetitions / 2]);
    return true;
}

bool BenchmarkUploadLayout(int displayMode)
{
    const auto& size = screen_scale::GetMode(displayMode);
    const auto WIDTH = static_cast<std::size_t>(size.width);
    const auto BYTES_PER_ROW = WIDTH * sizeof(uint32_t);
    std::vector<uint32_t> raw(video::Width * video::Height), scaled(WIDTH * size.height);
    std::vector<uint32_t> reversed_copy(scaled.size()), direct_copy(scaled.size());
    for (std::size_t i = 0; i < raw.size(); ++i)
    {
        raw[i] = (static_cast<uint32_t>(i) * 3266489917U) & 0xffffffU;
    }

    std::array<std::array<double, Repetitions>, 2> timings{};
    for (int i = 0; i < Repetitions; ++i)
    {
        for (int offset = 0; offset < 2; ++offset)
        {
            const int PATH = (i + offset) % 2;
            const auto ORDER = PATH == 0 ? screen_scale::RowOrder::bottomUp : screen_scale::RowOrder::topDown;
            const auto START = Clock::now();
            for (int frame = 0; frame < Frames; ++frame)
            {
                if (!screen_scale::Apply(displayMode, raw, scaled, ORDER))
                {
                    return false;
                }
                if (ORDER == screen_scale::RowOrder::topDown)
                {
                    std::memcpy(direct_copy.data(), scaled.data(), BYTES_PER_ROW * size.height);
                }
                else
                {
                    for (int row = 0; row < size.height; ++row)
                    {
                        std::memcpy(reversed_copy.data() + (row * WIDTH),
                            scaled.data() + ((size.height - 1 - row) * WIDTH), BYTES_PER_ROW);
                    }
                }
            }
            timings[PATH][i] = std::chrono::duration<double, std::milli>(Clock::now() - START).count() / Frames;
        }
        if (direct_copy != reversed_copy)
        {
            return false;
        }
    }
    for (auto& times : timings)
    {
        std::ranges::sort(times);
    }
    std::printf("Mode %d median ms scaling and copying video: reverse rows %.3f, top-down %.3f\n",
        displayMode, timings[0][Repetitions / 2], timings[1][Repetitions / 2]);
    return true;
}
}

int main()
{
    const bool SUCCESS = BenchmarkMode(1) && BenchmarkMode(6) && BenchmarkIdle(1) && BenchmarkIdle(6) &&
        BenchmarkUploadLayout(1) && BenchmarkUploadLayout(6);
    return SUCCESS ? 0 : 1;
}
