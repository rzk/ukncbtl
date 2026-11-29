/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "PreviewDebuggerTest.h"
#include "FrameWorker.h"
#ifdef UKNCBTL_TRACE_TEST_HOOKS
#include "TraceTestHooks.h"
#endif

#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <stdexcept>
#include <thread>

namespace
{
unsigned legacyInstructions = 0;
void LegacyInstruction(const CProcessor*, std::uint16_t, std::uint16_t) { ++legacyInstructions; }

TEST_F(PreviewDebuggerTest, HistoryCapturesInstructionsAndCanBeDisabledAndCleared)
{
    preview_debugger::Session debugger(*board);
    EXPECT_FALSE(debugger.HistoryEnabled());
    debugger.SetHistoryEnabled(true);
    debugger.Step();
    const auto& history = debugger.History();
    ASSERT_EQ(history.Length(true), 1);
    EXPECT_EQ(history.Length(false), 0);
    const auto record = history.Get(true, 0);
    EXPECT_FALSE(record.interrupt);
    EXPECT_EQ(record.pc, 01000);
    EXPECT_EQ(record.words[0], 0005200);
    EXPECT_EQ(record.words[1], 0000240);
    EXPECT_EQ(record.psw, 0200);
    board->GetCPU()->GetMemoryController()->SetWord(01002, false, 0005200);
    EXPECT_EQ(history.Get(true, 0).words[1], 0000240);
    debugger.SetHistoryEnabled(false);
    debugger.Step();
    EXPECT_EQ(history.Length(true), 1);
    debugger.ClearHistory();
    EXPECT_EQ(history.Length(true), 0);
}

TEST_F(PreviewDebuggerTest, TraceAndHistoryCanBeEnabledAndDisabledIndependently)
{
    const auto path = std::filesystem::temp_directory_path() /
        ("ukncbtl-trace-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".log");
    struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code ec; std::filesystem::remove(path, ec); } } cleanup{path};
    const auto read = [&] {
        std::ifstream file(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    };
    preview_debugger::Session debugger(*board);
    EXPECT_FALSE(debugger.StartTrace(path, 0));
    EXPECT_FALSE(debugger.StartTrace(path, 0040));
    EXPECT_FALSE(debugger.StartTrace(path / "missing", preview_debugger::TraceAll));
    ASSERT_TRUE(debugger.StartTrace(path, preview_debugger::TraceInstructionsCpu));
    EXPECT_TRUE(debugger.TraceConflicts(path));
    EXPECT_FALSE(debugger.StartTrace(path, preview_debugger::TraceAll));
    debugger.SetHistoryEnabled(true);
    debugger.Step();
    EXPECT_EQ(debugger.History().Length(true), 1);
    EXPECT_NE(read().find("CPU\t001000\tINC"), std::string::npos);
    debugger.SetHistoryEnabled(false);
    board->GetCPU()->SetPC(01000);
    debugger.Step();
    EXPECT_EQ(debugger.History().Length(true), 1);
    EXPECT_NE(read().find("CPU\t001000\tINC", read().find("CPU\t001000\tINC") + 1), std::string::npos);
    ASSERT_TRUE(debugger.ClearTrace());
    EXPECT_TRUE(read().empty());
    ASSERT_TRUE(debugger.SetTraceMask(preview_debugger::TraceInstructionsPpu));
    board->GetCPU()->SetPC(01000); debugger.Step();
    EXPECT_TRUE(read().empty());
    debugger.SetHistoryEnabled(true);
    debugger.StopTrace();
    board->GetCPU()->SetPC(01000); debugger.Step();
    EXPECT_EQ(debugger.History().Length(true), 2);
    EXPECT_FALSE(debugger.TraceConflicts(path));
    EXPECT_FALSE(debugger.TakeTraceError());
}

TEST_F(PreviewDebuggerTest, WorkerFramesFlushLargeTraceInOrderOnStop)
{
    const auto path = std::filesystem::temp_directory_path() /
        ("ukncbtl-worker-trace-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".log");
    struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code error; std::filesystem::remove(path, error); } } cleanup{path};
    auto* cpu = board->GetCPU();
    cpu->SetPSW(0340);
    cpu->SetPC(01000);
    cpu->GetMemoryController()->SetWord(01000, false, 0000777); // BR to itself.
    std::vector<std::uint8_t> image(UKNCIMAGE_SIZE);
    board->SaveToImage(std::span<std::uint8_t, UKNCIMAGE_SIZE>(image.data(), image.size()));
    CMotherboard reference;
    reference.Reset();
    reference.LoadFromImage(std::span<const std::uint8_t, UKNCIMAGE_SIZE>(image.data(), image.size()));
    struct Count { const CProcessor* cpu; std::size_t instructions = 0; } count{reference.GetCPU()};
    reference.SetInstructionCallbackWithContext([](void* context, const CProcessor* processor, std::uint16_t, std::uint16_t) {
        auto& state = *static_cast<Count*>(context);
        if (processor == state.cpu) ++state.instructions;
    }, &count);
    for (int i = 0; i < 3; ++i) ASSERT_TRUE(reference.SystemFrame());
    preview_debugger::Session debugger(*board);
    ASSERT_TRUE(debugger.StartTrace(path, preview_debugger::TraceInstructionsCpu));
    FrameWorker worker([&] { return debugger.RunFrame(); });
    for (int i = 0; i < 3; ++i)
    {
        ASSERT_TRUE(worker.Start());
        ASSERT_TRUE(worker.Wait());
    }
    debugger.StopTrace();
    EXPECT_FALSE(debugger.TakeTraceError());
    std::ifstream file(path, std::ios::binary);
    ASSERT_TRUE(file);
    const std::string contents{std::istreambuf_iterator<char>(file), {}};
    EXPECT_GT(contents.size(), 256u * 1024u);
    ASSERT_FALSE(contents.empty());
    EXPECT_EQ(contents.back(), '\n');
    std::size_t lines = 0;
    for (std::size_t start = 0; start < contents.size();)
    {
        ASSERT_EQ(contents.compare(start, 11, "CPU\t001000\t"), 0);
        const auto end = contents.find('\n', start);
        ASSERT_NE(end, std::string::npos);
        start = end + 1;
        ++lines;
    }
    EXPECT_GT(lines, 1000u);
    EXPECT_EQ(lines, count.instructions);
}

TEST_F(PreviewDebuggerTest, ClearTraceWaitsForWorkerFrameBeforeTruncating)
{
    const auto path = std::filesystem::temp_directory_path() /
        ("ukncbtl-worker-clear-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".log");
    struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code ec; std::filesystem::remove(path, ec); } } cleanup{path};
    preview_debugger::Session debugger(*board);
    ASSERT_TRUE(debugger.StartTrace(path, preview_debugger::TraceInstructionsCpu));
    ASSERT_TRUE(debugger.Breakpoints(preview_debugger::Processor::cpu).Add(01002));
    debugger.PrepareRun();
    FrameWorker worker([&] { return debugger.RunFrame(); });
    ASSERT_TRUE(worker.Start());
    ASSERT_FALSE(worker.Wait());
    ASSERT_TRUE(worker.Start([&] { return debugger.ClearTrace(); }));
    ASSERT_TRUE(worker.Wait());
    EXPECT_EQ(std::filesystem::file_size(path), 0u);
    board->GetCPU()->SetPC(01000);
    ASSERT_TRUE(worker.Start([&] { debugger.Step(); debugger.StopTrace(); return true; }));
    ASSERT_TRUE(worker.Wait());
    std::ifstream file(path, std::ios::binary);
    const std::string contents{std::istreambuf_iterator<char>(file), {}};
    const auto first = contents.find("CPU\t001000\tINC");
    ASSERT_NE(first, std::string::npos);
    EXPECT_EQ(contents.find("CPU\t001000\tINC", first + 1), std::string::npos);
}

TEST_F(PreviewDebuggerTest, DestructionDrainsOutstandingWorkerTrace)
{
    const auto path = std::filesystem::temp_directory_path() /
        ("ukncbtl-worker-close-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".log");
    struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code ec; std::filesystem::remove(path, ec); } } cleanup{path};
    {
        preview_debugger::Session debugger(*board);
        ASSERT_TRUE(debugger.StartTrace(path, preview_debugger::TraceInstructionsCpu));
        ASSERT_TRUE(debugger.Breakpoints(preview_debugger::Processor::cpu).Add(01002));
        debugger.PrepareRun();
        FrameWorker worker([&] { return debugger.RunFrame(); });
        ASSERT_TRUE(worker.Start());
        ASSERT_FALSE(worker.Wait());
    }
    std::ifstream file(path, std::ios::binary);
    const std::string contents{std::istreambuf_iterator<char>(file), {}};
    EXPECT_NE(contents.find("CPU\t001000\tINC"), std::string::npos);
}

TEST_F(PreviewDebuggerTest, RepeatedTraceSessionsDrainAndRestartCleanly)
{
    const auto path = std::filesystem::temp_directory_path() /
        ("ukncbtl-worker-restart-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".log");
    struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code ec; std::filesystem::remove(path, ec); } } cleanup{path};
    preview_debugger::Session debugger(*board);
    ASSERT_TRUE(debugger.Breakpoints(preview_debugger::Processor::cpu).Add(01002));
    FrameWorker worker([&] { return debugger.RunFrame(); });
    for (int i = 0; i < 10; ++i)
    {
        board->GetCPU()->SetPC(01000);
        debugger.PrepareRun();
        ASSERT_TRUE(debugger.StartTrace(path, preview_debugger::TraceInstructionsCpu));
        ASSERT_TRUE(worker.Start());
        ASSERT_FALSE(worker.Wait());
        debugger.StopTrace();
        EXPECT_FALSE(debugger.TakeTraceError());
        std::ifstream file(path, std::ios::binary);
        const std::string contents{std::istreambuf_iterator<char>(file), {}};
        const auto first = contents.find("CPU\t001000\tINC");
        ASSERT_NE(first, std::string::npos);
        EXPECT_EQ(contents.find("CPU\t001000\tINC", first + 1), std::string::npos);
    }
}

#ifdef UKNCBTL_TRACE_TEST_HOOKS
TEST_F(PreviewDebuggerTest, StoppingFailedTracePreservesErrorBeforeRestart)
{
    const auto path = std::filesystem::temp_directory_path() /
        ("ukncbtl-worker-stop-failure-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".log");
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            preview_debugger::testing::FailWorkerTraceWrites(false);
            std::error_code ec; std::filesystem::remove(path, ec);
        }
    } cleanup{path};
    preview_debugger::Session debugger(*board);
    ASSERT_TRUE(debugger.Breakpoints(preview_debugger::Processor::cpu).Add(01002));
    debugger.PrepareRun();
    ASSERT_TRUE(debugger.StartTrace(path, preview_debugger::TraceInstructionsCpu));
    preview_debugger::testing::FailWorkerTraceWrites(true);
    FrameWorker worker([&] { return debugger.RunFrame(); });
    ASSERT_TRUE(worker.Start());
    ASSERT_FALSE(worker.Wait());
    debugger.StopTrace();
    preview_debugger::testing::FailWorkerTraceWrites(false);
    EXPECT_FALSE(debugger.StartTrace(path, preview_debugger::TraceInstructionsCpu));
    EXPECT_TRUE(debugger.TakeTraceError());
    EXPECT_FALSE(debugger.TakeTraceError());
    ASSERT_TRUE(debugger.StartTrace(path, preview_debugger::TraceInstructionsCpu));
    debugger.StopTrace();
    EXPECT_FALSE(debugger.TakeTraceError());
}

TEST_F(PreviewDebuggerTest, WorkerTraceFailureIsReportedOnceAndCanBeRetried)
{
    const auto path = std::filesystem::temp_directory_path() /
        ("ukncbtl-worker-failure-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".log");
    struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code ec; std::filesystem::remove(path, ec); } } cleanup{path};
    preview_debugger::Session debugger(*board);
    debugger.SetHistoryEnabled(true);
    ASSERT_TRUE(debugger.Breakpoints(preview_debugger::Processor::cpu).Add(01002));
    debugger.PrepareRun();
    ASSERT_TRUE(debugger.StartTrace(path, preview_debugger::TraceInstructionsCpu));
    preview_debugger::testing::FailWorkerTraceWrites(true);
    FrameWorker worker([&] { return debugger.RunFrame(); });
    ASSERT_TRUE(worker.Start());
    ASSERT_FALSE(worker.Wait());
    bool reported = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!(reported = debugger.PollTraceError()) && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    ASSERT_TRUE(reported);
    EXPECT_EQ(debugger.TraceMask(), 0);
    EXPECT_TRUE(debugger.TraceConflicts(path));
    ASSERT_TRUE(worker.Start([&] { return debugger.TakeTraceError(); }));
    ASSERT_TRUE(worker.Wait());
    EXPECT_EQ(debugger.TracePath(), nullptr);
    EXPECT_FALSE(debugger.PollTraceError());
    EXPECT_FALSE(debugger.TakeTraceError());
    EXPECT_EQ(debugger.History().Length(true), 1);

    preview_debugger::testing::FailWorkerTraceWrites(false);
    board->GetCPU()->SetPC(01000);
    debugger.PrepareRun();
    ASSERT_TRUE(debugger.StartTrace(path, preview_debugger::TraceInstructionsCpu));
    ASSERT_TRUE(worker.Start());
    ASSERT_FALSE(worker.Wait());
    debugger.StopTrace();
    EXPECT_FALSE(debugger.TakeTraceError());
    std::ifstream file(path, std::ios::binary);
    const std::string contents{std::istreambuf_iterator<char>(file), {}};
    EXPECT_NE(contents.find("CPU\t001000\tINC"), std::string::npos);
}

TEST_F(PreviewDebuggerTest, FrameExceptionDrainsBufferedTraceAndAllowsRetry)
{
    const auto path = std::filesystem::temp_directory_path() /
        ("ukncbtl-trace-frame-error-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".log");
    struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code ec; std::filesystem::remove(path, ec); } } cleanup{path};
    const auto read = [&] {
        std::ifstream file(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(file), {});
    };
    preview_debugger::Session debugger(*board);
    ASSERT_TRUE(debugger.Breakpoints(preview_debugger::Processor::cpu).Add(01004));
    debugger.PrepareRun();
    ASSERT_TRUE(debugger.StartTrace(path, preview_debugger::TraceInstructionsCpu));
    preview_debugger::testing::ThrowOnTraceRecord(2);
    FrameWorker worker([&] { return debugger.RunFrame(); });
    ASSERT_TRUE(worker.Start());
    EXPECT_EQ(worker.WaitOutcome(), FrameWorker::Outcome::failed);
    preview_debugger::testing::ThrowOnTraceRecord(0);
    debugger.StopTrace();
    EXPECT_FALSE(debugger.TakeTraceError());
    const auto partial = read();
    EXPECT_NE(partial.find("CPU\t001000\tINC"), std::string::npos);
    EXPECT_EQ(partial.find("CPU\t001002\t"), std::string::npos);

    board->GetCPU()->SetPC(01000);
    debugger.PrepareRun();
    ASSERT_TRUE(debugger.StartTrace(path, preview_debugger::TraceInstructionsCpu));
    ASSERT_TRUE(worker.Start());
    EXPECT_EQ(worker.WaitOutcome(), FrameWorker::Outcome::stopped);
    debugger.StopTrace();
    const auto complete = read();
    EXPECT_NE(complete.find("CPU\t001000\tINC"), std::string::npos);
    EXPECT_NE(complete.find("CPU\t001002\t"), std::string::npos);
}
#endif

TEST_F(PreviewDebuggerTest, TraceCapturesFloppyAndRespectsMaskChanges)
{
    const auto path = std::filesystem::temp_directory_path() /
        ("ukncbtl-floppy-trace-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".log");
    struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code ec; std::filesystem::remove(path, ec); } } cleanup{path};
    const auto read = [&] {
        std::ifstream file(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    };
    {
        preview_debugger::Session debugger(*board);
        ASSERT_TRUE(debugger.StartTrace(path, preview_debugger::TraceFloppy | preview_debugger::TraceInstructionsCpu));
        debugger.SetHistoryEnabled(true);
        board->SetFloppyState(FLOPPY_CMD_DIR | FLOPPY_CMD_STEP);
        debugger.Step();
        const auto first = read();
        EXPECT_NE(first.find("Floppy COMMAND"), std::string::npos);
        EXPECT_NE(first.find("Floppy STEP"), std::string::npos);
        EXPECT_NE(first.find("CPU\t001000\tINC"), std::string::npos);
        EXPECT_EQ(debugger.History().Length(true), 1);
        ASSERT_TRUE(debugger.SetTraceMask(preview_debugger::TraceInstructionsCpu));
        board->SetFloppyState(FLOPPY_CMD_DIR | FLOPPY_CMD_STEP);
        EXPECT_EQ(read(), first);
        ASSERT_TRUE(debugger.SetTraceMask(preview_debugger::TraceFloppy));
        board->SetFloppyState(FLOPPY_CMD_DIR | FLOPPY_CMD_STEP);
        EXPECT_GT(read().size(), first.size());
        debugger.StopTrace();
        const auto stopped = read();
        board->SetFloppyState(FLOPPY_CMD_DIR | FLOPPY_CMD_STEP);
        EXPECT_EQ(read(), stopped);
    }
    board->SetFloppyState(FLOPPY_CMD_DIR | FLOPPY_CMD_STEP); // no callback to destroyed session
}

TEST_F(PreviewDebuggerTest, TraceRecordsSelectedInterrupts)
{
    const auto path = std::filesystem::temp_directory_path() /
        ("ukncbtl-trace-interrupt-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".log");
    struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code ec; std::filesystem::remove(path, ec); } } cleanup{path};
    preview_debugger::Session debugger(*board);
    ASSERT_TRUE(debugger.StartTrace(path, preview_debugger::TraceInterruptsCpu));
    auto* cpu = board->GetCPU();
    auto* memory = cpu->GetMemoryController();
    memory->SetWord(0100, false, 02000); memory->SetWord(0102, false, 00011);
    cpu->SetPSW(0); cpu->SetPC(01000); cpu->SetSP(0400); cpu->TickEVNT();
    ASSERT_TRUE(cpu->InterruptProcessing());
    std::ifstream file(path, std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    EXPECT_NE(bytes.find("CPU\t001000\tINT\t000100\tEVNT\t002000"), std::string::npos);
}

TEST_F(PreviewDebuggerTest, HistoryCapturesInterruptsAfterNewStateIsLoaded)
{
    preview_debugger::Session debugger(*board);
    debugger.SetHistoryEnabled(true);
    auto* cpu = board->GetCPU();
    auto* memory = cpu->GetMemoryController();
    memory->SetWord(0100, false, 02000);
    memory->SetWord(0102, false, 00011);
    cpu->SetPSW(0); cpu->SetPC(01000); cpu->SetSP(0400);
    cpu->TickEVNT();
    ASSERT_TRUE(cpu->InterruptProcessing());
    const auto& history = debugger.History();
    ASSERT_EQ(history.Length(true), 1);
    const auto& record = history.Get(true, 0);
    EXPECT_TRUE(record.interrupt);
    EXPECT_EQ(record.pc, 01000);
    EXPECT_EQ(record.words[0], 0100);
    EXPECT_EQ(record.words[1], 02000);
    EXPECT_EQ(record.words[2], 00011);
}

TEST_F(PreviewDebuggerTest, HistorySeparatesProcessorsAndDetachesOnDestruction)
{
    {
        preview_debugger::Session debugger(*board);
        debugger.SetHistoryEnabled(true);
        for (auto* processor : {board->GetCPU(), board->GetPPU()})
        {
            processor->SetPSW(0200); processor->SetPC(01000);
            processor->GetMemoryController()->SetWord(01000, false, 0005200);
            processor->CommandExecution();
        }
        EXPECT_EQ(debugger.History().Length(true), 1);
        EXPECT_EQ(debugger.History().Length(false), 1);
        EXPECT_EQ(debugger.History().Get(false, 0).pc, 01000);
    }
    // Both board callbacks must be detached before the session is destroyed.
    board->GetCPU()->SetPC(01000);
    board->GetCPU()->CommandExecution();
    board->GetPPU()->SetPC(01000);
    board->GetPPU()->CommandExecution();
}

TEST_F(PreviewDebuggerTest, LegacyAndContextCallbacksReplaceEachOther)
{
    legacyInstructions = 0;
    auto* cpu = board->GetCPU();
    board->SetInstructionCallback(LegacyInstruction);
    cpu->CommandExecution();
    EXPECT_EQ(legacyInstructions, 1);
    preview_debugger::Session debugger(*board);
    debugger.SetHistoryEnabled(true);
    cpu->SetPC(01000); cpu->CommandExecution();
    EXPECT_EQ(legacyInstructions, 1);
    EXPECT_EQ(debugger.History().Length(true), 1);
    board->SetInstructionCallback(LegacyInstruction);
    cpu->SetPC(01000); cpu->CommandExecution();
    EXPECT_EQ(legacyInstructions, 2);
    EXPECT_EQ(debugger.History().Length(true), 1);
    debugger.SetHistoryEnabled(false);
    cpu->SetPC(01000); cpu->CommandExecution();
    EXPECT_EQ(legacyInstructions, 2);
}
}
