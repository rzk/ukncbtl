/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "SdlFileDialog.h"
#include <gtest/gtest.h>
#include <memory>
#include <thread>
#include <variant>

namespace command = sdl_file_dialog::command;
using sdl_file_dialog::Command;
using sdl_file_dialog::Status;

TEST(SdlFileDialog, DropBatchCopiesOnePathAndRejectsMultipleFiles)
{
    sdl_file_dialog::DropBatch batch;
    std::string path = "disk-日本.dsk";
    batch.Begin();
    batch.Add(path.c_str());
    path.clear();
    EXPECT_EQ(batch.Finish(), "disk-日本.dsk");
    EXPECT_FALSE(batch.Rejected());
    batch.Begin();
    batch.Add("first.dsk");
    batch.Add("second.dsk");
    EXPECT_FALSE(batch.Finish());
    EXPECT_TRUE(batch.Rejected());
    batch.Begin();
    batch.Add(nullptr);
    EXPECT_TRUE(batch.Rejected());
    EXPECT_FALSE(batch.Finish());
    batch.Begin();
    EXPECT_FALSE(batch.Finish());
    EXPECT_FALSE(batch.Rejected());
}

TEST(SdlFileDialog, HandsWorkerThreadResultToMainThread)
{
    int notifications = 0;
    std::shared_ptr<sdl_file_dialog::State> state;
    state = std::make_shared<sdl_file_dialog::State>([&] {
        EXPECT_FALSE(state->Pending());
        ++notifications;
    });
    ASSERT_TRUE(state->Begin());
    EXPECT_TRUE(state->Pending());
    EXPECT_FALSE(state->Begin());
    std::thread worker([state] {
        state->Complete({.status = Status::selected, .path = "disk.img", .command = command::MountDisk{.kind = media_slots::Kind::hardDisk, .slot = 1}});
    });
    worker.join();
    EXPECT_EQ(notifications, 1);
    EXPECT_FALSE(state->Pending());
    EXPECT_FALSE(state->Begin()); // An unread result cannot be overwritten.
    const auto RESULT = state->Take();
    ASSERT_TRUE(RESULT);
    const auto* mount = std::get_if<command::MountDisk>(&RESULT->command);
    ASSERT_NE(mount, nullptr);
    EXPECT_EQ(mount->kind, media_slots::Kind::hardDisk);
    EXPECT_EQ(mount->slot, 1);
    EXPECT_EQ(RESULT->status, Status::selected);
    EXPECT_EQ(RESULT->path, "disk.img");
    EXPECT_FALSE(state->Take());
    EXPECT_TRUE(state->Begin());
    state->Complete({.status = Status::canceled, .path = {}, .command = command::MountDisk{.kind = media_slots::Kind::floppy, .slot = 0}});
    ASSERT_TRUE(state->Take());
    EXPECT_EQ(notifications, 2);
    state->Complete({.status = Status::failed, .path = {}, .command = command::MountDisk{.kind = media_slots::Kind::floppy, .slot = 0}});
    EXPECT_EQ(notifications, 2);
}

TEST(SdlFileDialog, PendingCallbackCanOutliveOwner)
{
    auto owner = std::make_shared<sdl_file_dialog::State>();
    std::weak_ptr<sdl_file_dialog::State> weak = owner;
    ASSERT_TRUE(owner->Begin());
    auto callback_state = owner;
    owner.reset();
    ASSERT_FALSE(weak.expired());
    callback_state->Complete({.status = Status::failed, .path = {}, .command = command::MountDisk{.kind = media_slots::Kind::floppy, .slot = 3}});
    callback_state.reset();
    EXPECT_TRUE(weak.expired());
}

TEST(SdlFileDialog, PreservesScreenshotFilterAcrossCallback)
{
    sdl_file_dialog::State state;
    ASSERT_TRUE(state.Begin());
    state.Complete({.status = Status::selected, .path = "image", .command = command::SaveScreenshot{}, .filter = 1});
    const auto RESULT = state.Take();
    ASSERT_TRUE(RESULT);
    EXPECT_TRUE(std::holds_alternative<command::SaveScreenshot>(RESULT->command));
    EXPECT_EQ(RESULT->filter, 1);
    EXPECT_EQ(RESULT->path, "image");
}

TEST(SdlFileDialog, PreservesSnapshotPurposeAcrossCallback)
{
    sdl_file_dialog::State state;
    for (const auto& request : {Command{command::LoadSnapshot{}}, Command{command::SaveSnapshot{}}})
    {
        ASSERT_TRUE(state.Begin());
        state.Complete({.status = Status::selected, .path = "state.uknc", .command = request});
        const auto RESULT = state.Take();
        ASSERT_TRUE(RESULT);
        EXPECT_EQ(RESULT->command.index(), request.index());
        EXPECT_EQ(RESULT->path, "state.uknc");
    }
}

TEST(SdlFileDialog, PreservesRomPurposeAndCartridgeSlot)
{
    sdl_file_dialog::State state;
    for (const auto& request : {Command{command::LoadSystemRom{}}, Command{command::LoadCartridge{1}}})
    {
        ASSERT_TRUE(state.Begin());
        state.Complete({.status = Status::selected, .path = "rom.bin", .command = request});
        const auto RESULT = state.Take();
        ASSERT_TRUE(RESULT);
        EXPECT_EQ(RESULT->command.index(), request.index());
        if (const auto* cartridge = std::get_if<command::LoadCartridge>(&RESULT->command))
        {
            EXPECT_EQ(cartridge->slot, 1);
        }
        EXPECT_EQ(RESULT->path, "rom.bin");
    }
}

TEST(SdlFileDialog, PreservesDiskGeometryAndPrinterPurpose)
{
    sdl_file_dialog::State state;
    for (int tracks : {40, 80})
    {
        ASSERT_TRUE(state.Begin());
        state.Complete({.status = Status::selected, .path = "disk.dsk", .command = command::CreateDisk{tracks}});
        const auto RESULT = state.Take();
        ASSERT_TRUE(RESULT);
        EXPECT_TRUE(std::holds_alternative<command::CreateDisk>(RESULT->command));
        EXPECT_EQ(std::get<command::CreateDisk>(RESULT->command).tracks, tracks);
    }
    ASSERT_TRUE(state.Begin());
    state.Complete({.status = Status::selected, .path = "printer.log", .command = command::SavePrinter{}});
    const auto PRINTER = state.Take();
    ASSERT_TRUE(PRINTER);
    EXPECT_TRUE(std::holds_alternative<command::SavePrinter>(PRINTER->command));
}

TEST(SdlFileDialog, PreservesReadOnlyMountChoiceAcrossCallback)
{
    sdl_file_dialog::State state;
    ASSERT_TRUE(state.Begin());
    state.Complete({.status = Status::selected, .path = "disk.dsk", .command = command::MountDisk{.kind = media_slots::Kind::floppy, .slot = 2, .readOnly = true}});
    const auto RESULT = state.Take();
    ASSERT_TRUE(RESULT);
    const auto* mount = std::get_if<command::MountDisk>(&RESULT->command);
    ASSERT_NE(mount, nullptr);
    EXPECT_TRUE(mount->readOnly);
    EXPECT_EQ(mount->slot, 2);
}

TEST(SdlFileDialog, PreservesTapePurpose)
{
    sdl_file_dialog::State state;
    for (const auto& request : {Command{command::OpenTape{}}, Command{command::CreateTape{}}})
    {
        ASSERT_TRUE(state.Begin());
        state.Complete({.status = Status::selected, .path = "tape.wav", .command = request});
        const auto RESULT = state.Take();
        ASSERT_TRUE(RESULT);
        EXPECT_EQ(RESULT->command.index(), request.index());
    }
}

TEST(SdlFileDialog, PreservesSubtitlePurpose)
{
    sdl_file_dialog::State state;
    ASSERT_TRUE(state.Begin());
    state.Complete({.status = Status::selected, .path = "listing.lst", .command = command::LoadSubtitles{}});
    const auto RESULT = state.Take();
    ASSERT_TRUE(RESULT);
    EXPECT_TRUE(std::holds_alternative<command::LoadSubtitles>(RESULT->command));
    EXPECT_EQ(RESULT->path, "listing.lst");
}

TEST(SdlFileDialog, PreservesMemoryDumpSelectionAcrossCallback)
{
    sdl_file_dialog::State state;
    ASSERT_TRUE(state.Begin());
    state.Complete({.status = Status::selected, .path = "memory.bin", .command = command::DumpMemory{.source = preview_debugger::MemorySource::ram2, .start = 01001, .end = 02000}});
    const auto RESULT = state.Take();
    ASSERT_TRUE(RESULT);
    const auto* dump = std::get_if<command::DumpMemory>(&RESULT->command);
    ASSERT_NE(dump, nullptr);
    EXPECT_EQ(dump->source, preview_debugger::MemorySource::ram2);
    EXPECT_EQ(dump->start, 01001);
    EXPECT_EQ(dump->end, 02000);
    ASSERT_TRUE(state.Begin());
    state.Complete({.status = Status::selected, .path = "display.txt", .command = command::DumpDisplayList{}});
    const auto DISPLAY_LIST = state.Take();
    ASSERT_TRUE(DISPLAY_LIST);
    EXPECT_TRUE(std::holds_alternative<command::DumpDisplayList>(DISPLAY_LIST->command));
}

TEST(SdlFileDialog, PreservesConsoleLogPurpose)
{
    sdl_file_dialog::State state;
    ASSERT_TRUE(state.Begin());
    state.Complete({.status = Status::selected, .path = "console.txt", .command = command::SaveConsoleLog{}});
    const auto RESULT = state.Take();
    ASSERT_TRUE(RESULT);
    EXPECT_TRUE(std::holds_alternative<command::SaveConsoleLog>(RESULT->command));
}

TEST(SdlFileDialog, PreservesTraceMaskAcrossCallback)
{
    sdl_file_dialog::State state;
    constexpr auto MASK = preview_debugger::TraceInstructionsCpu | preview_debugger::TraceInterruptsPpu;
    ASSERT_TRUE(state.Begin());
    state.Complete({.status = Status::selected, .path = "trace.log", .command = command::StartTrace{MASK}});
    const auto RESULT = state.Take();
    ASSERT_TRUE(RESULT);
    const auto* trace = std::get_if<command::StartTrace>(&RESULT->command);
    ASSERT_NE(trace, nullptr);
    EXPECT_EQ(trace->mask, MASK);
}
