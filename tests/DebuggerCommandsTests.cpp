/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "DebuggerCommands.h"
#include "FrameWorker.h"
#include "PreviewDebuggerTest.h"
#include <optional>
#include <variant>

namespace
{
using namespace debugger_commands;
using preview_debugger::MemorySource;
using preview_debugger::Processor;

class DebuggerCommandsTest : public PreviewDebuggerTest {};

TEST_F(DebuggerCommandsTest, CapturesOwnedRegistersAndWrappedMemoryInOneInspection)
{
    preview_debugger::Session debugger(*board);
    debugger.CaptureComparison();
    board->GetCPU()->SetReg(0, 5);
    board->GetPPU()->SetReg(0, 7);
    board->SetRAMWord(0, 0177776, 012345);
    board->SetRAMWord(0, 0, 065432);

    const ReadMemoryPage page{MemorySource::ram0, Processor::cpu, 0177776, false};
    const auto result = Execute(debugger, Inspect{.generation = 42, .page = page});
    ASSERT_TRUE(result);
    const auto& snapshot = std::get<Inspection>(*result);
    ASSERT_TRUE(snapshot.page);
    EXPECT_EQ(snapshot.generation, 42U);
    EXPECT_EQ(snapshot.PageFor(page), &*snapshot.page);
    EXPECT_EQ(snapshot.PageFor({.source = MemorySource::ram0, .selected = Processor::cpu, .address = 0}), nullptr);

    board->GetCPU()->SetReg(0, 1);
    board->SetRAMWord(0, 0, 0);
    EXPECT_EQ(snapshot.Registers(Processor::cpu).values[0], 5);
    EXPECT_TRUE(snapshot.Registers(Processor::cpu).changed[0]);
    EXPECT_EQ(snapshot.Registers(Processor::ppu).values[0], 7);
    EXPECT_TRUE(snapshot.Registers(Processor::ppu).changed[0]);
    EXPECT_EQ(snapshot.page->cells[0].value, 012345);
    EXPECT_TRUE(snapshot.page->cells[0].changed);
    EXPECT_FALSE(snapshot.page->cells[1].value);
    EXPECT_EQ(snapshot.page->cells[2].value, 065432);
    EXPECT_TRUE(snapshot.page->cells[2].changed);
}

TEST_F(DebuggerCommandsTest, BytePagesKeepOddAddressesAndExcludeIo)
{
    preview_debugger::Session debugger(*board);
    board->SetRAMWord(0, 0, 0x1234);
    const auto bytes = Execute(debugger, Inspect{
        .generation = 0, .page = ReadMemoryPage{MemorySource::ram0, Processor::cpu, 1, true}});
    ASSERT_TRUE(bytes);
    const auto& page = std::get<Inspection>(*bytes).page;
    ASSERT_TRUE(page);
    EXPECT_EQ(page->cells.front().value, 0x12);

    const auto io = Execute(debugger, Inspect{
        .generation = 0, .page = ReadMemoryPage{MemorySource::ppu, Processor::ppu, 0177700, false}});
    ASSERT_TRUE(io);
    const auto& io_page = std::get<Inspection>(*io).page;
    ASSERT_TRUE(io_page);
    EXPECT_FALSE(io_page->cells[0].value);
    EXPECT_FALSE(io_page->cells[0].changed);

    const auto invalid = Execute(debugger, Inspect{
        .generation = 0, .page = ReadMemoryPage{MemorySource::ram0, Processor::cpu, 1, false}});
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error(), Error::invalid_page);
}

TEST_F(DebuggerCommandsTest, OrdersStepBeforeWorkerInspection)
{
    preview_debugger::Session debugger(*board);
    std::optional<Result> step;
    std::optional<Result> read;
    FrameWorker worker([&] { return debugger.RunFrame(); });

    ASSERT_TRUE(worker.Start([&] {
        step = Execute(debugger, Step{Processor::cpu, StepMode::single});
        return true;
    }));
    ASSERT_TRUE(worker.Wait());
    ASSERT_TRUE(step && *step);
    EXPECT_EQ(std::get<StepResult>(**step), StepResult::stepped);

    ASSERT_TRUE(worker.Start([&] {
        read = Execute(debugger, Inspect{.generation = 0});
        return true;
    }));
    ASSERT_TRUE(worker.Wait());
    ASSERT_TRUE(read && *read);
    const auto& inspection = std::get<Inspection>(**read);
    EXPECT_EQ(inspection.Registers(Processor::cpu).values[0], 1);
    EXPECT_EQ(inspection.Registers(Processor::cpu).values[7], 01002);
    EXPECT_FALSE(inspection.page);
}

TEST_F(DebuggerCommandsTest, StepOverReportsResumeAndRejectsInvalidStep)
{
    preview_debugger::Session debugger(*board);
    const auto invalid = Execute(debugger, Step{static_cast<Processor>(99), StepMode::single});
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error(), Error::invalid_step);
    EXPECT_EQ(board->GetCPU()->GetPC(), 01000);

    const auto result = Execute(debugger, Step{Processor::cpu, StepMode::over});
    ASSERT_TRUE(result);
    EXPECT_EQ(std::get<StepResult>(*result), StepResult::resume);
    EXPECT_FALSE(debugger.RunFrame());
    EXPECT_EQ(board->GetCPU()->GetPC(), 01002);
}

TEST_F(DebuggerCommandsTest, IgnoresUnchangedAndEarlierGenerationInspections)
{
    preview_debugger::Session debugger(*board);
    InspectionCache cache;
    const auto before_reset = Execute(debugger, cache.Request(std::nullopt));
    ASSERT_TRUE(before_reset);
    const auto& old_snapshot = std::get<Inspection>(*before_reset);
    EXPECT_TRUE(cache.Publish(old_snapshot));
    EXPECT_FALSE(cache.Publish(old_snapshot));

    cache.Invalidate();
    board->Reset();
    EXPECT_EQ(cache.Latest(), nullptr);
    EXPECT_FALSE(cache.Publish(old_snapshot));
    EXPECT_EQ(cache.Latest(), nullptr);

    const auto after_reset = Execute(debugger, cache.Request(std::nullopt));
    ASSERT_TRUE(after_reset);
    EXPECT_TRUE(cache.Publish(std::get<Inspection>(*after_reset)));
    ASSERT_NE(cache.Latest(), nullptr);
    EXPECT_NE(cache.Latest()->generation, old_snapshot.generation);
    EXPECT_FALSE(cache.Publish(old_snapshot));
}
}
