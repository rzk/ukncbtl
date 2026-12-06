/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Workloads.h"
#include "FrameWorker.h"
#include "PreviewDebugger.h"
#include "util/DebugLogFile.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <cstdint>
#include <ios>
#include <ratio>
#include <system_error>

void DebugLog(const wchar_t* /*unused*/)
{
}

namespace
{
constexpr int Frames = 3;
constexpr int Repetitions = 3;
using Clock = std::chrono::steady_clock;

struct SynchronousTrace
{
    CMotherboard& board;
    DebugLogFile log;
    bool failed = false;
    // Keep decoding and formatting aligned with Session::OnInstruction; the
    // intended difference is flushing each record instead of batching writes.
    static void Record(void* context, const CProcessor* processor, std::uint16_t address, std::uint16_t opcode)
    {
        auto& self = *static_cast<SynchronousTrace*>(context);
        const auto* memory = processor->GetMemoryControllerConst();
        const bool HALT = processor->IsHaltMode();
        const std::array<std::uint16_t, 3> WORDS{opcode,
            memory->GetWordView(static_cast<std::uint16_t>(address + 2), HALT, true).value,
            memory->GetWordView(static_cast<std::uint16_t>(address + 4), HALT, true).value};
        if (processor != self.board.GetCPU() || self.failed)
        {
            return;
        }
        const auto DECODED = DisassembleInstruction(WORDS, address);
        if (!DECODED)
        {
            return;
        }
        const auto LINE = std::format("CPU\t{:06o}\t{}\t{}\n", address,
            preview_debugger::ToUtf8(DECODED->mnemonic).value_or("?"),
            preview_debugger::ToUtf8(DECODED->argument).value_or("?"));
        if (!self.log.Append(LINE))
        {
            self.failed = true;
        }
    }
};

struct Measurement
{
    double frameTime = -1;
    double totalTime = -1;
};

Measurement Measure(const std::filesystem::path& path, bool batched)
{
    CMotherboard board;
    workloads::Prepare(board);
    if (batched)
    {
        preview_debugger::Session debugger(board);
        if (!debugger.StartTrace(path, preview_debugger::TraceInstructionsCpu))
        {
            return {};
        }
        FrameWorker worker([&] { return debugger.RunFrame(); });
        const auto START = Clock::now();
        for (int i = 0; i < Frames; ++i)
        {
            if (!worker.Start() || !worker.Wait())
            {
                return {};
            }
        }
        const auto FRAMES_DONE = Clock::now();
        debugger.StopTrace();
        if (debugger.TakeTraceError())
        {
            return {};
        }
        return {std::chrono::duration<double, std::milli>(FRAMES_DONE - START).count() / Frames,
                std::chrono::duration<double, std::milli>(Clock::now() - START).count() / Frames};
    }
    SynchronousTrace trace{.board = board, .log = DebugLogFile(path)};
    if (!trace.log.Open())
    {
        return {};
    }
    board.SetInstructionCallbackWithContext(SynchronousTrace::Record, &trace);
    FrameWorker worker([&] { return board.SystemFrame(); });
    const auto START = Clock::now();
    for (int i = 0; i < Frames; ++i)
    {
        if (!worker.Start() || !worker.Wait())
        {
            return {};
        }
    }
    const auto FRAMES_DONE = Clock::now();
    board.SetInstructionCallbackWithContext(nullptr, nullptr);
    trace.log.Close();
    if (trace.failed)
    {
        return {};
    }
    return {std::chrono::duration<double, std::milli>(FRAMES_DONE - START).count() / Frames,
            std::chrono::duration<double, std::milli>(Clock::now() - START).count() / Frames};
}

std::string Read(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
}

int main()
{
    const auto DIRECTORY = std::filesystem::temp_directory_path() /
        ("ukncbtl-trace-benchmark-" + std::to_string(Clock::now().time_since_epoch().count()));
    std::error_code error;
    if (!std::filesystem::create_directory(DIRECTORY, error))
    {
        return 1;
    }
    const auto SYNCHRONOUS = DIRECTORY / "synchronous.log";
    const auto BATCHED = DIRECTORY / "batched.log";
    struct Cleanup
    {
        std::filesystem::path directory, synchronous, batched;
        ~Cleanup() { std::error_code ec; std::filesystem::remove(synchronous, ec); std::filesystem::remove(batched, ec); std::filesystem::remove(directory, ec); }
    } cleanup{.directory = DIRECTORY, .synchronous = SYNCHRONOUS, .batched = BATCHED};
    std::array<Measurement, Repetitions> serial_times{}, batched_times{};
    bool success = true;
    for (int i = 0; i < Repetitions; ++i)
    {
        if (i % 2 == 0) { serial_times[i] = Measure(SYNCHRONOUS, false); batched_times[i] = Measure(BATCHED, true); }
        else { batched_times[i] = Measure(BATCHED, true); serial_times[i] = Measure(SYNCHRONOUS, false); }
        const auto EXPECTED = Read(SYNCHRONOUS);
        if (serial_times[i].totalTime < 0 || batched_times[i].totalTime < 0 || EXPECTED.empty() || EXPECTED != Read(BATCHED))
        { success = false; break; }
    }
    if (!success) { std::fprintf(stderr, "Trace workload failed or output differed.\n"); return 1; }
    const auto report = [&](const char* label, auto metric) {
        std::ranges::sort(serial_times, std::less<>{}, metric);
        std::ranges::sort(batched_times, std::less<>{}, metric);
        std::printf("Median milliseconds per synthetic traced frame (%s): per-record %.3f, batched %.3f\n",
            label, serial_times[Repetitions / 2].*metric, batched_times[Repetitions / 2].*metric);
    };
    report("frame completion", &Measurement::frameTime);
    report("including trace drain", &Measurement::totalTime);
}
