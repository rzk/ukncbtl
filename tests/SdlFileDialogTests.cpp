/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "SdlFileDialog.h"
#include <gtest/gtest.h>
#include <memory>
#include <thread>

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
        state->Complete({Status::selected, "disk.img", command::MountDisk{media_slots::Kind::hardDisk, 1}});
    });
    worker.join();
    EXPECT_EQ(notifications, 1);
    EXPECT_FALSE(state->Pending());
    EXPECT_FALSE(state->Begin()); // An unread result cannot be overwritten.
    const auto result = state->Take();
    ASSERT_TRUE(result);
    const auto* mount = std::get_if<command::MountDisk>(&result->command);
    ASSERT_NE(mount, nullptr);
    EXPECT_EQ(mount->kind, media_slots::Kind::hardDisk);
    EXPECT_EQ(mount->slot, 1);
    EXPECT_EQ(result->status, Status::selected);
    EXPECT_EQ(result->path, "disk.img");
    EXPECT_FALSE(state->Take());
    EXPECT_TRUE(state->Begin());
    state->Complete({Status::canceled, {}, command::MountDisk{media_slots::Kind::floppy, 0}});
    ASSERT_TRUE(state->Take());
    EXPECT_EQ(notifications, 2);
    state->Complete({Status::failed, {}, command::MountDisk{media_slots::Kind::floppy, 0}});
    EXPECT_EQ(notifications, 2);
}

TEST(SdlFileDialog, PendingCallbackCanOutliveOwner)
{
    auto owner = std::make_shared<sdl_file_dialog::State>();
    std::weak_ptr<sdl_file_dialog::State> weak = owner;
    ASSERT_TRUE(owner->Begin());
    auto callbackState = owner;
    owner.reset();
    ASSERT_FALSE(weak.expired());
    callbackState->Complete({Status::failed, {}, command::MountDisk{media_slots::Kind::floppy, 3}});
    callbackState.reset();
    EXPECT_TRUE(weak.expired());
}

TEST(SdlFileDialog, PreservesScreenshotFilterAcrossCallback)
{
    sdl_file_dialog::State state;
    ASSERT_TRUE(state.Begin());
    state.Complete({Status::selected, "image", command::SaveScreenshot{}, 1});
    const auto result = state.Take();
    ASSERT_TRUE(result);
    EXPECT_TRUE(std::holds_alternative<command::SaveScreenshot>(result->command));
    EXPECT_EQ(result->filter, 1);
    EXPECT_EQ(result->path, "image");
}

TEST(SdlFileDialog, PreservesSnapshotPurposeAcrossCallback)
{
    sdl_file_dialog::State state;
    for (const auto& request : {Command{command::LoadSnapshot{}}, Command{command::SaveSnapshot{}}})
    {
        ASSERT_TRUE(state.Begin());
        state.Complete({Status::selected, "state.uknc", request});
        const auto result = state.Take();
        ASSERT_TRUE(result);
        EXPECT_EQ(result->command.index(), request.index());
        EXPECT_EQ(result->path, "state.uknc");
    }
}

TEST(SdlFileDialog, PreservesRomPurposeAndCartridgeSlot)
{
    sdl_file_dialog::State state;
    for (const auto& request : {Command{command::LoadSystemRom{}}, Command{command::LoadCartridge{1}}})
    {
        ASSERT_TRUE(state.Begin());
        state.Complete({Status::selected, "rom.bin", request});
        const auto result = state.Take();
        ASSERT_TRUE(result);
        EXPECT_EQ(result->command.index(), request.index());
        if (const auto* cartridge = std::get_if<command::LoadCartridge>(&result->command))
            EXPECT_EQ(cartridge->slot, 1);
        EXPECT_EQ(result->path, "rom.bin");
    }
}

TEST(SdlFileDialog, PreservesDiskGeometryAndPrinterPurpose)
{
    sdl_file_dialog::State state;
    for (int tracks : {40, 80})
    {
        ASSERT_TRUE(state.Begin());
        state.Complete({Status::selected, "disk.dsk", command::CreateDisk{tracks}});
        const auto result = state.Take();
        ASSERT_TRUE(result);
        EXPECT_TRUE(std::holds_alternative<command::CreateDisk>(result->command));
        EXPECT_EQ(std::get<command::CreateDisk>(result->command).tracks, tracks);
    }
    ASSERT_TRUE(state.Begin());
    state.Complete({Status::selected, "printer.log", command::SavePrinter{}});
    EXPECT_TRUE(std::holds_alternative<command::SavePrinter>(state.Take()->command));
}

TEST(SdlFileDialog, PreservesReadOnlyMountChoiceAcrossCallback)
{
    sdl_file_dialog::State state;
    ASSERT_TRUE(state.Begin());
    state.Complete({Status::selected, "disk.dsk", command::MountDisk{media_slots::Kind::floppy, 2, true}});
    const auto result = state.Take();
    ASSERT_TRUE(result);
    const auto* mount = std::get_if<command::MountDisk>(&result->command);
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
        state.Complete({Status::selected, "tape.wav", request});
        const auto result = state.Take();
        ASSERT_TRUE(result);
        EXPECT_EQ(result->command.index(), request.index());
    }
}

TEST(SdlFileDialog, PreservesSubtitlePurpose)
{
    sdl_file_dialog::State state;
    ASSERT_TRUE(state.Begin());
    state.Complete({Status::selected, "listing.lst", command::LoadSubtitles{}});
    const auto result = state.Take();
    ASSERT_TRUE(result);
    EXPECT_TRUE(std::holds_alternative<command::LoadSubtitles>(result->command));
    EXPECT_EQ(result->path, "listing.lst");
}

TEST(SdlFileDialog, PreservesMemoryDumpSelectionAcrossCallback)
{
    sdl_file_dialog::State state;
    ASSERT_TRUE(state.Begin());
    state.Complete({Status::selected, "memory.bin", command::DumpMemory{preview_debugger::MemorySource::ram2, 01001, 02000}});
    const auto result = state.Take();
    ASSERT_TRUE(result);
    const auto* dump = std::get_if<command::DumpMemory>(&result->command);
    ASSERT_NE(dump, nullptr);
    EXPECT_EQ(dump->source, preview_debugger::MemorySource::ram2);
    EXPECT_EQ(dump->start, 01001);
    EXPECT_EQ(dump->end, 02000);
    ASSERT_TRUE(state.Begin());
    state.Complete({Status::selected, "display.txt", command::DumpDisplayList{}});
    EXPECT_TRUE(std::holds_alternative<command::DumpDisplayList>(state.Take()->command));
}

TEST(SdlFileDialog, PreservesConsoleLogPurpose)
{
    sdl_file_dialog::State state;
    ASSERT_TRUE(state.Begin());
    state.Complete({Status::selected, "console.txt", command::SaveConsoleLog{}});
    const auto result = state.Take();
    ASSERT_TRUE(result);
    EXPECT_TRUE(std::holds_alternative<command::SaveConsoleLog>(result->command));
}

TEST(SdlFileDialog, PreservesTraceMaskAcrossCallback)
{
    sdl_file_dialog::State state;
    constexpr auto mask = preview_debugger::TraceInstructionsCpu | preview_debugger::TraceInterruptsPpu;
    ASSERT_TRUE(state.Begin());
    state.Complete({Status::selected, "trace.log", command::StartTrace{mask}});
    const auto result = state.Take();
    ASSERT_TRUE(result);
    const auto* trace = std::get_if<command::StartTrace>(&result->command);
    ASSERT_NE(trace, nullptr);
    EXPECT_EQ(trace->mask, mask);
}
