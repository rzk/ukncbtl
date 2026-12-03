/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "MediaSlots.h"
#include "AsyncDiskMount.h"
#include "FloppyReadTestHooks.h"
#include "FrameWorker.h"
#include "PreviewMediaRestore.h"
#include "PreviewRoms.h"
#include "PreviewTape.h"
#include "Snapshot.h"
#include "emubase/Emubase.h"
#include <gtest/gtest.h>
#include <chrono>
#include <array>
#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>
#include <cstddef>
#include <cstdint>
#include <ios>
#include <stop_token>
#include <system_error>
#include <utility>

void DebugLog(const wchar_t* /*unused*/)
{
}

namespace
{
class MediaSlotsTest : public testing::Test
{
protected:
    std::filesystem::path directory, floppy, hard;
    void SetUp() override
    {
        directory = std::filesystem::temp_directory_path() /
            ("ukncbtl-media-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        ASSERT_TRUE(std::filesystem::create_directory(directory));
        floppy = directory / std::filesystem::path(u8"\u65e5\u672c.dsk");
        hard = directory / std::filesystem::path(u8"\u65e5\u672c.img");
        std::vector<std::uint8_t> data(64 * 512, 0);
        data[0] = 8; data[1] = 2;
        for (const auto& path : {floppy, hard})
        {
            std::ofstream output(path, std::ios::binary);
            ASSERT_TRUE(output.write(reinterpret_cast<const char*>(data.data()), data.size()));
        }
    }
    void TearDown() override
    {
        std::error_code error;
        std::filesystem::remove(floppy, error);
        std::filesystem::remove(hard, error);
        std::filesystem::remove(directory / "alias.img", error);
        std::filesystem::remove(directory / "startup.rom", error);
        std::filesystem::remove(directory / "startup.uknc", error);
        std::filesystem::remove(directory / "startup.wav", error);
        std::filesystem::remove(directory, error);
    }
};

TEST_F(MediaSlotsTest, AttachesAndEjectsAllDriveSlots)
{
    CMotherboard board;
    board.Reset();
    media_slots::Slots media(board);
    for (int slot = 0; slot < 4; ++slot)
    {
        ASSERT_TRUE(media.Attach(media_slots::Kind::floppy, slot, floppy));
        EXPECT_TRUE(board.IsFloppyImageAttached(slot));
        ASSERT_NE(media.Path(media_slots::Kind::floppy, slot), nullptr);
        EXPECT_EQ(*media.Path(media_slots::Kind::floppy, slot), floppy);
        EXPECT_EQ(media.ReadOnly(media_slots::Kind::floppy, slot), board.IsFloppyReadOnly(slot));
        ASSERT_TRUE(media.Eject(media_slots::Kind::floppy, slot));
        EXPECT_FALSE(board.IsFloppyImageAttached(slot));
        EXPECT_EQ(media.Path(media_slots::Kind::floppy, slot), nullptr);
    }
    for (int slot = 0; slot < 2; ++slot)
    {
        const std::array<std::uint8_t, 24 * 1024> CARTRIDGE{};
        board.LoadROMCartridge(slot + 1, CARTRIDGE);
        ASSERT_TRUE(media.Attach(media_slots::Kind::hardDisk, slot, hard));
        EXPECT_TRUE(board.IsHardImageAttached(slot + 1));
        ASSERT_NE(media.Path(media_slots::Kind::hardDisk, slot), nullptr);
        EXPECT_EQ(*media.Path(media_slots::Kind::hardDisk, slot), hard);
        EXPECT_EQ(media.ReadOnly(media_slots::Kind::hardDisk, slot), board.IsHardImageReadOnly(slot + 1));
        ASSERT_TRUE(media.Eject(media_slots::Kind::hardDisk, slot));
        EXPECT_FALSE(board.IsHardImageAttached(slot + 1));
    }
}

TEST_F(MediaSlotsTest, PreparedFloppyMountEnablesReadAheadOnTheBoard)
{
    std::promise<long> first_read;
    auto offset = first_read.get_future();
    const floppy_testing::ReadObserver OBSERVER{.context = &first_read, .read = [](void* context, long offset, bool speculative) {
                                                    if (speculative)
                                                    {
                                                        static_cast<std::promise<long>*>(context)->set_value(offset);
                                                    }
                                                    return true;
                                                }};
    struct ResetObserver { ~ResetObserver() { floppy_testing::ObserveReadAhead(nullptr); } } reset_observer;
    floppy_testing::ObserveReadAhead(&OBSERVER);
    CMotherboard board;
    media_slots::Slots media(board);
    media_slots::AsyncDiskMount mount;
    ASSERT_TRUE(mount.Start(media_slots::Kind::floppy, floppy, 0, true));
    const auto MOUNTED = mount.Finish(media);
    ASSERT_TRUE(MOUNTED && *MOUNTED);
    ASSERT_EQ(offset.wait_for(std::chrono::seconds(2)), std::future_status::ready);
    EXPECT_EQ(offset.get(), 5120);
    board.DrainFloppyReadAhead();
    EXPECT_TRUE(media.Eject(media_slots::Kind::floppy, 0));
}

TEST_F(MediaSlotsTest, WorkerFramesKeepReadOnlyFloppyIntactThroughFlushAndEject)
{
    const auto READ_IMAGE = [&] {
        std::ifstream input(floppy, std::ios::binary);
        return std::vector<char>(std::istreambuf_iterator<char>(input), {});
    };
    const auto ORIGINAL = READ_IMAGE();
    ASSERT_FALSE(ORIGINAL.empty());
    CMotherboard board;
    board.Reset();
    board.GetCPU()->SetDCLOPin(true);
    board.GetPPU()->SetDCLOPin(true);
    media_slots::Slots media(board);
    media_slots::AsyncDiskMount mount;
    ASSERT_TRUE(mount.Start(media_slots::Kind::floppy, floppy, 0, true));
    FrameWorker worker([&] { return board.SystemFrame(); });
    ASSERT_TRUE(worker.Start());
    ASSERT_TRUE(worker.Wait());
    EXPECT_FALSE(media.Attached(media_slots::Kind::floppy, 0));
    ASSERT_TRUE(worker.Start([&] {
        const auto MOUNTED = mount.Finish(media);
        return MOUNTED && MOUNTED->has_value();
    }));
    ASSERT_TRUE(worker.Wait());
    EXPECT_FALSE(mount.Ready());
    EXPECT_TRUE(media.RequestedReadOnly(media_slots::Kind::floppy, 0));
    board.SetFloppyState(02003 | FLOPPY_CMD_ENGINESTART);
    ASSERT_TRUE(board.IsFloppyEngineOn());
    board.SetFloppyData(0x1234);
    for (int frame = 0; frame < 5; ++frame)
    {
        ASSERT_TRUE(worker.Start());
        ASSERT_TRUE(worker.Wait());
    }
    EXPECT_TRUE(media.ReadOnly(media_slots::Kind::floppy, 0));
    ASSERT_TRUE(worker.Start([&] { return media.FlushFloppy(); }));
    EXPECT_TRUE(worker.Wait());
    EXPECT_FALSE(board.TakeFloppyFailure());
    ASSERT_TRUE(worker.Start([&] { return media.Eject(media_slots::Kind::floppy, 0).has_value(); }));
    ASSERT_TRUE(worker.Wait());
    EXPECT_FALSE(media.Attached(media_slots::Kind::floppy, 0));
    EXPECT_EQ(READ_IMAGE(), ORIGINAL);
}

TEST_F(MediaSlotsTest, WorkerFrameCommitsHardDiskWriteBeforeEject)
{
    CMotherboard board;
    board.Reset();
    board.GetCPU()->SetDCLOPin(true);
    board.GetPPU()->SetDCLOPin(true);
    const std::array<std::uint8_t, 24 * 1024> CARTRIDGE{};
    board.LoadROMCartridge(1, CARTRIDGE);
    media_slots::Slots media(board);
    media_slots::AsyncDiskMount mount;
    ASSERT_TRUE(mount.Start(media_slots::Kind::hardDisk, hard, 0, false));
    EXPECT_EQ(mount.Path(), hard);
    EXPECT_FALSE(mount.Start(media_slots::Kind::floppy, floppy, 1, true));
    FrameWorker worker([&] { return board.SystemFrame(); });
    ASSERT_TRUE(worker.Start());
    ASSERT_TRUE(worker.Wait());
    EXPECT_FALSE(media.Attached(media_slots::Kind::hardDisk, 0));
    ASSERT_TRUE(worker.Start([&] {
        const auto MOUNTED = mount.Finish(media);
        return MOUNTED && MOUNTED->has_value();
    }));
    ASSERT_TRUE(worker.Wait());
    EXPECT_FALSE(media.ReadOnly(media_slots::Kind::hardDisk, 0));
    ASSERT_TRUE(worker.Start());
    ASSERT_TRUE(worker.Wait()); // Complete the drive's reset delay.

    // The board maps and inverts the guest QBUS address and data bits.
    const auto WRITE_PORT = [&](std::uint16_t ataPort, std::uint16_t value) {
        const auto QBUS_PORT = static_cast<std::uint16_t>((~ataPort & 7) << 1);
        board.SetHardPortWord(1, QBUS_PORT, static_cast<std::uint16_t>(~value));
    };
    WRITE_PORT(0x1f4, 0); WRITE_PORT(0x1f5, 0); WRITE_PORT(0x1f6, 0);
    WRITE_PORT(0x1f3, 2); WRITE_PORT(0x1f2, 1); WRITE_PORT(0x1f7, 0x30);
    for (int i = 0; i < 256; ++i)
    {
        WRITE_PORT(0x1f0, 0x1234);
    }
    ASSERT_TRUE(worker.Start());
    ASSERT_TRUE(worker.Wait()); // Periodic drive ticks commit the sector.
    const auto STATUS = static_cast<std::uint16_t>(~board.GetHardPortWord(1, 0));
    EXPECT_EQ(STATUS & 0x89, 0);
    EXPECT_FALSE(board.TakeHardDiskFailure());
    ASSERT_TRUE(worker.Start([&] { return media.Eject(media_slots::Kind::hardDisk, 0).has_value(); }));
    ASSERT_TRUE(worker.Wait());
    EXPECT_FALSE(media.Attached(media_slots::Kind::hardDisk, 0));
    std::ifstream input(hard, std::ios::binary);
    input.seekg(512);
    std::array<unsigned char, 512> sector{};
    ASSERT_TRUE(input.read(reinterpret_cast<char*>(sector.data()), sector.size()));
    for (std::size_t i = 0; i < sector.size(); i += 2)
    { EXPECT_EQ(sector[i], 0xcb); EXPECT_EQ(sector[i + 1], 0xed); }
}

TEST_F(MediaSlotsTest, AsyncHardMountRechecksCartridgeAndConflicts)
{
    using media_slots::Error;
    using media_slots::Kind;
    CMotherboard board;
    board.Reset();
    const std::array<std::uint8_t, 24 * 1024> CARTRIDGE{};
    media_slots::Slots media(board);
    media_slots::AsyncDiskMount mount;
    board.LoadROMCartridge(1, CARTRIDGE);
    ASSERT_TRUE(media.CheckAttach(Kind::hardDisk, 0, hard, true));
    ASSERT_TRUE(mount.Start(Kind::hardDisk, hard, 0, true));
    board.UnloadROMCartridge(1);
    auto result = mount.Finish(media);
    ASSERT_TRUE(result && !*result);
    EXPECT_EQ(result->error(), Error::missing_cartridge);

    board.LoadROMCartridge(1, CARTRIDGE);
    ASSERT_TRUE(mount.Start(Kind::hardDisk, hard, 0, true));
    ASSERT_TRUE(media.Attach(Kind::floppy, 0, hard));
    result = mount.Finish(media);
    ASSERT_TRUE(result && !*result);
    EXPECT_EQ(result->error(), Error::already_mounted);
    EXPECT_FALSE(media.Attached(Kind::hardDisk, 0));
    ASSERT_TRUE(media.Eject(Kind::floppy, 0));

    ASSERT_TRUE(mount.Start(Kind::hardDisk, directory / "missing.img", 0, true));
    result = mount.Finish(media);
    ASSERT_TRUE(result && !*result);
    EXPECT_EQ(result->error(), Error::attach_failed);
    ASSERT_TRUE(mount.Start(Kind::hardDisk, hard, 0, true));
    result = mount.Finish(media);
    ASSERT_TRUE(result && *result);
    EXPECT_TRUE(media.RequestedReadOnly(Kind::hardDisk, 0));
    EXPECT_TRUE(media.ReadOnly(Kind::hardDisk, 0));
    EXPECT_FALSE(mount.Pending());
}

TEST_F(MediaSlotsTest, AsyncFloppyMountRechecksOccupancyAndCanRetry)
{
    using media_slots::Kind;
    CMotherboard board;
    board.Reset();
    media_slots::Slots media(board);
    media_slots::AsyncDiskMount mount;
    ASSERT_TRUE(mount.Start(Kind::floppy, floppy, 3, false));
    ASSERT_TRUE(media.Attach(Kind::floppy, 3, hard, true));
    auto result = mount.Finish(media);
    ASSERT_TRUE(result && !*result);
    EXPECT_EQ(result->error(), media_slots::Error::occupied);
    ASSERT_NE(media.Path(Kind::floppy, 3), nullptr);
    EXPECT_EQ(*media.Path(Kind::floppy, 3), hard);
    ASSERT_TRUE(media.Eject(Kind::floppy, 3));

    ASSERT_TRUE(mount.Start(Kind::floppy, directory / "missing.dsk", 3, false));
    result = mount.Finish(media);
    ASSERT_TRUE(result && !*result);
    EXPECT_EQ(result->error(), media_slots::Error::attach_failed);
    ASSERT_TRUE(mount.Start(Kind::floppy, floppy, 3, false));
    result = mount.Finish(media);
    ASSERT_TRUE(result && *result);
    EXPECT_FALSE(media.ReadOnly(Kind::floppy, 3));
}

TEST_F(MediaSlotsTest, DiscardJoinsPreparedMountWithoutInstallingIt)
{
    using media_slots::Kind;
    CMotherboard board;
    board.Reset();
    media_slots::Slots media(board);
    media_slots::AsyncDiskMount mount;
    ASSERT_TRUE(mount.Start(Kind::floppy, floppy, 0, false));
    mount.Discard();
    EXPECT_FALSE(mount.Pending());
    EXPECT_TRUE(mount.Path().empty());
    EXPECT_EQ(mount.Slot(), -1);
    EXPECT_FALSE(media.Attached(Kind::floppy, 0));
    ASSERT_TRUE(mount.Start(Kind::floppy, floppy, 0, true));
    const auto RESULT = mount.Finish(media);
    ASSERT_TRUE(RESULT && *RESULT);
    EXPECT_TRUE(media.ReadOnly(Kind::floppy, 0));
}

TEST_F(MediaSlotsTest, StartupPreparationInstallsMediaInOrderAndLeavesStateForCaller)
{
    CMotherboard board;
    board.Reset();
    preview_roms::Roms roms(board);
    media_slots::Slots media(board);
    preview_tape::Session tape(board);
    const auto STATE = directory / "startup.uknc";
    board.GetCPU()->SetReg(0, 012345);
    ASSERT_TRUE(snapshot::Save(STATE, board, 0));
    board.GetCPU()->SetReg(0, 0777);

    const auto CARTRIDGE = directory / "startup.rom";
    {
        const std::array<char, 24 * 1024> BYTES{};
        std::ofstream file(CARTRIDGE, std::ios::binary);
        ASSERT_TRUE(file.write(BYTES.data(), BYTES.size()));
    }
    preview_settings::Settings settings;
    settings.restoreMedia = true;
    settings.cartridges[0] = CARTRIDGE;
    settings.floppies[1] = directory / "missing.dsk";
    preview_options::Options options;
    options.state = STATE;
    options.hardDisks[0] = hard;
    options.hardDiskReadOnly[0] = true;
    const auto RESULT = preview_media_restore::PrepareStartup(settings, options, roms, media, tape, {});
    ASSERT_TRUE(RESULT) << RESULT.error();
    EXPECT_EQ(RESULT->restoreErrors, (std::vector<std::string>{"Floppy 2"}));
    EXPECT_FALSE(RESULT->stateImage.empty());
    EXPECT_EQ(board.GetCPU()->GetReg(0), 0777);
    EXPECT_TRUE(roms.Inserted(0));
    EXPECT_TRUE(media.ReadOnly(media_slots::Kind::hardDisk, 0));
    EXPECT_EQ(settings.floppies[1], directory / "missing.dsk");
}

TEST_F(MediaSlotsTest, StartupReadsIndependentFilesTogetherAndBoundsWorkInFlight)
{
    const auto CARTRIDGE = directory / "startup.rom";
    {
        const std::array<char, 24 * 1024> BYTES{};
        std::ofstream output(CARTRIDGE, std::ios::binary);
        ASSERT_TRUE(output.write(BYTES.data(), BYTES.size()));
    }
    CMotherboard board;
    preview_roms::Roms roms(board);
    media_slots::Slots media(board);
    preview_tape::Session tape(board);
    const auto STATE = directory / "startup.uknc";
    ASSERT_TRUE(snapshot::Save(STATE, board, 0));
    const auto WAVE_PATH = directory / "startup.wav";
    auto wave = WavPcmFile::Create(WAVE_PATH, 44100);
    ASSERT_TRUE(wave);
    ASSERT_TRUE(wave->WriteOne(0x80000000));
    ASSERT_TRUE(wave->Close());
    preview_options::Options options;
    options.cartridges[0] = CARTRIDGE;
    options.floppies[0] = floppy;
    options.hardDisks[0] = hard;
    options.hardDiskReadOnly[0] = true;
    options.tape = WAVE_PATH;
    options.state = STATE;

    struct Gate
    {
        std::mutex mutex;
        std::condition_variable changed;
        std::vector<std::filesystem::path> reads;
        bool release = false;
    } gate;
    using namespace preview_media_restore::testing;
    const ReadObserver OBSERVER{.context = &gate, .notify = [](void* context, const std::filesystem::path& path) {
                                    auto& gate = *static_cast<Gate*>(context);
                                    std::unique_lock lock(gate.mutex);
                                    gate.reads.push_back(path);
                                    gate.changed.notify_all();
                                    (void)gate.changed.wait_for(lock, std::chrono::seconds(5), [&] { return gate.release; });
                                }};
    struct RemoveObserver { ~RemoveObserver() { ObserveReads(nullptr); } } remove_observer;
    ObserveReads(&OBSERVER);
    auto work = std::async(std::launch::async, [&] {
        return preview_media_restore::PrepareStartup({}, options, roms, media, tape, {});
    });
    {
        std::unique_lock lock(gate.mutex);
        EXPECT_TRUE(gate.changed.wait_for(lock, std::chrono::seconds(2), [&] { return gate.reads.size() >= 3; }));
        EXPECT_FALSE(gate.changed.wait_for(lock, std::chrono::milliseconds(75), [&] { return gate.reads.size() > 3; }));
        EXPECT_EQ(gate.reads.size(), 3U);
        gate.release = true;
    }
    gate.changed.notify_all();
    const auto LOADED = work.get();
    ASSERT_TRUE(LOADED) << LOADED.error();
    EXPECT_TRUE(LOADED->restoreErrors.empty());
    EXPECT_FALSE(LOADED->stateImage.empty());
    EXPECT_TRUE(roms.Inserted(0));
    EXPECT_TRUE(media.Attached(media_slots::Kind::floppy, 0));
    EXPECT_TRUE(media.ReadOnly(media_slots::Kind::hardDisk, 0));
    EXPECT_TRUE(tape.Inserted());
    EXPECT_FALSE(tape.Playing());
    EXPECT_EQ(tape.Length(), 1U);
    ASSERT_EQ(gate.reads.size(), 5U);
}

TEST_F(MediaSlotsTest, StartupRechecksAliasedDisksAfterTheEarlierMount)
{
    using Kind = media_slots::Kind;
    preview_options::Options options;
    options.floppies[0] = floppy;
    options.floppies[1] = directory / "." / floppy.filename();
    options.floppyReadOnly[1] = true;
    for (const bool FIRST_READ_ONLY : {false, true})
    {
        CMotherboard board;
        preview_roms::Roms roms(board);
        media_slots::Slots media(board);
        preview_tape::Session tape(board);
        options.floppyReadOnly[0] = FIRST_READ_ONLY;
        const auto RESULT = preview_media_restore::PrepareStartup({}, options, roms, media, tape, {});
        EXPECT_EQ(RESULT.has_value(), FIRST_READ_ONLY);
        if (!RESULT)
        {
            EXPECT_EQ(RESULT.error(), "Could not attach requested floppy 1.");
        }
        EXPECT_TRUE(media.Attached(Kind::floppy, 0));
        EXPECT_EQ(media.Attached(Kind::floppy, 1), FIRST_READ_ONLY);
    }
}

TEST_F(MediaSlotsTest, StartupFailureLeavesLaterPreparedMediaDetached)
{
    const auto INVALID_CARTRIDGE = directory / "startup.rom";
    { std::ofstream output(INVALID_CARTRIDGE, std::ios::binary); output << "short ROM"; }
    CMotherboard board;
    preview_roms::Roms roms(board);
    media_slots::Slots media(board);
    preview_tape::Session tape(board);
    preview_options::Options options;
    options.cartridges[0] = INVALID_CARTRIDGE;
    options.floppies[0] = floppy;
    const auto RESULT = preview_media_restore::PrepareStartup({}, options, roms, media, tape, {});
    ASSERT_FALSE(RESULT);
    EXPECT_EQ(RESULT.error(), "Could not load requested cartridge 1.");
    EXPECT_FALSE(roms.Inserted(0));
    EXPECT_FALSE(media.Attached(media_slots::Kind::floppy, 0));
    EXPECT_TRUE(media.Attach(media_slots::Kind::floppy, 0, floppy));
}

TEST_F(MediaSlotsTest, CancelingStartupDuringAReadDiscardsThePreparedMedia)
{
    CMotherboard board;
    preview_roms::Roms roms(board);
    media_slots::Slots media(board);
    preview_tape::Session tape(board);
    preview_options::Options options;
    options.floppies[0] = floppy;
    options.floppies[1] = hard;
    std::stop_source stop;
    using namespace preview_media_restore::testing;
    const ReadObserver OBSERVER{.context = &stop, .notify = [](void* context, const std::filesystem::path&) {
                                    static_cast<std::stop_source*>(context)->request_stop();
                                }};
    struct RemoveObserver { ~RemoveObserver() { ObserveReads(nullptr); } } remove_observer;
    ObserveReads(&OBSERVER);
    const auto RESULT = preview_media_restore::PrepareStartup({}, options, roms, media, tape, {}, stop.get_token());
    ASSERT_FALSE(RESULT);
    EXPECT_EQ(RESULT.error(), "Startup media loading was canceled.");
    EXPECT_FALSE(media.Attached(media_slots::Kind::floppy, 0));
    EXPECT_FALSE(media.Attached(media_slots::Kind::floppy, 1));
    EXPECT_TRUE(media.Attach(media_slots::Kind::floppy, 0, floppy));
}

TEST_F(MediaSlotsTest, StartupRejectsMissingCartridgeBeforeUsingThePreparedDisk)
{
    CMotherboard board;
    preview_roms::Roms roms(board);
    media_slots::Slots media(board);
    preview_tape::Session tape(board);
    preview_options::Options options;
    options.floppies[0] = floppy;
    options.hardDisks[0] = hard;
    struct FailingRead
    {
        std::filesystem::path path;
        std::atomic<bool> attempted{false};
    } failure{.path = hard};
    using namespace preview_media_restore::testing;
    const ReadObserver OBSERVER{.context = &failure, .notify = [](void* context, const std::filesystem::path& path) {
                                    auto& failure = *static_cast<FailingRead*>(context);
                                    if (path != failure.path)
                                    {
                                        return;
                                    }
                                    failure.attempted = true;
                                    throw std::runtime_error("Disk read failed");
                                }};
    struct RemoveObserver { ~RemoveObserver() { ObserveReads(nullptr); } } remove_observer;
    ObserveReads(&OBSERVER);
    const auto RESULT = preview_media_restore::PrepareStartup({}, options, roms, media, tape, {});
    ASSERT_FALSE(RESULT);
    EXPECT_TRUE(failure.attempted.load());
    EXPECT_EQ(RESULT.error(), "Could not attach requested hard disk 1; check its ROM cartridge and image.");
    EXPECT_TRUE(media.Attached(media_slots::Kind::floppy, 0));
    EXPECT_FALSE(media.Attached(media_slots::Kind::hardDisk, 0));
}

TEST_F(MediaSlotsTest, RestoresMediaInDependencyOrderAndPreservesFailedPaths)
{
    const auto CARTRIDGE = directory / "cartridge.rom";
    struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code ec; std::filesystem::remove(path, ec); } } cleanup{CARTRIDGE};
    { std::ofstream file(CARTRIDGE, std::ios::binary); const std::vector<char> BYTES(24 * 1024); ASSERT_TRUE(file.write(BYTES.data(), BYTES.size())); }
    CMotherboard board;
    preview_roms::Roms roms(board);
    media_slots::Slots media(board);
    preview_settings::Settings settings;
    settings.restoreMedia = true;
    settings.cartridges[0] = CARTRIDGE;
    settings.floppies[0] = floppy;
    settings.floppyReadOnly[0] = true;
    settings.floppies[1] = directory / "missing.dsk";
    settings.hardDisks[0] = hard;
    settings.hardDiskReadOnly[0] = true;
    const auto ERRORS = preview_media_restore::Restore(settings, {}, roms, media);
    ASSERT_EQ(ERRORS.size(), 1U);
    EXPECT_EQ(ERRORS[0], "Floppy 2");
    EXPECT_TRUE(roms.Inserted(0));
    EXPECT_TRUE(media.Attached(media_slots::Kind::floppy, 0));
    EXPECT_TRUE(media.Attached(media_slots::Kind::hardDisk, 0));
    EXPECT_TRUE(media.ReadOnly(media_slots::Kind::floppy, 0));
    EXPECT_TRUE(media.RequestedReadOnly(media_slots::Kind::floppy, 0));
    EXPECT_TRUE(media.ReadOnly(media_slots::Kind::hardDisk, 0));
    EXPECT_TRUE(media.RequestedReadOnly(media_slots::Kind::hardDisk, 0));
    EXPECT_EQ(settings.floppies[1], directory / "missing.dsk");
}

TEST_F(MediaSlotsTest, RestoreHonorsDisabledOptionAndCommandLineOverrides)
{
    CMotherboard board;
    preview_roms::Roms roms(board);
    media_slots::Slots media(board);
    preview_settings::Settings settings;
    settings.floppies[0] = directory / "missing.dsk";
    EXPECT_TRUE(preview_media_restore::Restore(settings, {}, roms, media).empty());
    settings.restoreMedia = true;
    preview_options::Options options;
    options.floppies[0] = floppy;
    ASSERT_TRUE(media.Attach(media_slots::Kind::floppy, 0, floppy));
    EXPECT_TRUE(preview_media_restore::Restore(settings, options, roms, media).empty());
    EXPECT_EQ(*media.Path(media_slots::Kind::floppy, 0), floppy);
    EXPECT_EQ(settings.floppies[0], directory / "missing.dsk");
    options.floppies[0].reset(); options.smokeTest = true;
    EXPECT_TRUE(preview_media_restore::Restore(settings, options, roms, media).empty());
}

TEST_F(MediaSlotsTest, MissingCartridgeReportsBothDependentDevices)
{
    CMotherboard board;
    preview_roms::Roms roms(board);
    media_slots::Slots media(board);
    preview_settings::Settings settings;
    settings.restoreMedia = true;
    settings.cartridges[1] = directory / "missing.rom";
    settings.hardDisks[1] = hard;
    const auto ERRORS = preview_media_restore::Restore(settings, {}, roms, media);
    ASSERT_EQ(ERRORS.size(), 2U);
    EXPECT_EQ(ERRORS[0], "Cartridge 2");
    EXPECT_EQ(ERRORS[1], "Hard disk 2");
    EXPECT_EQ(settings.hardDisks[1], hard);
    EXPECT_FALSE(media.Attached(media_slots::Kind::hardDisk, 1));
}

TEST_F(MediaSlotsTest, ExplicitStateTakesPriorityOverRememberedRomAndConflictingMedia)
{
    CMotherboard board;
    preview_roms::Roms roms(board);
    media_slots::Slots media(board);
    preview_settings::Settings settings;
    settings.restoreMedia = true;
    settings.systemRom = directory / "missing.rom";
    settings.floppies[0] = floppy;
    settings.cartridges[1] = floppy;
    preview_options::Options options;
    options.state = floppy;
    const auto ERRORS = preview_media_restore::Restore(settings, options, roms, media);
    ASSERT_EQ(ERRORS.size(), 2U);
    EXPECT_EQ(ERRORS[0], "Cartridge 2");
    EXPECT_EQ(ERRORS[1], "Floppy 1");
    EXPECT_FALSE(roms.Inserted(1));
    EXPECT_FALSE(media.Attached(media_slots::Kind::floppy, 0));
    EXPECT_EQ(settings.systemRom, directory / "missing.rom");
    EXPECT_EQ(settings.floppies[0], floppy);
}

TEST_F(MediaSlotsTest, MountedHardDiskPreventsEjectingItsCartridge)
{
    const auto CARTRIDGE = directory / "controller.rom";
    struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code ec; std::filesystem::remove(path, ec); } } cleanup{CARTRIDGE};
    { std::ofstream file(CARTRIDGE, std::ios::binary); const std::vector<char> BYTES(24 * 1024); ASSERT_TRUE(file.write(BYTES.data(), BYTES.size())); }
    for (int slot = 0; slot < 2; ++slot)
    {
        for (const bool READ_ONLY : {false, true})
        {
            CMotherboard board;
            preview_roms::Roms roms(board);
            media_slots::Slots media(board);
            preview_settings::Settings settings;
            settings.restoreMedia = true;
            settings.cartridges[slot] = CARTRIDGE;
            settings.hardDisks[slot] = hard;
            settings.hardDiskReadOnly[slot] = READ_ONLY;
            ASSERT_TRUE(preview_media_restore::Restore(settings, {}, roms, media).empty());
            ASSERT_TRUE(roms.Insert(1 - slot, CARTRIDGE));
            const auto BLOCKED = roms.Eject(slot);
            ASSERT_FALSE(BLOCKED);
            EXPECT_EQ(BLOCKED.error(), preview_roms::Error::hard_disk_attached);
            EXPECT_TRUE(roms.Inserted(slot));
            EXPECT_EQ(*roms.CartridgePath(slot), CARTRIDGE);
            EXPECT_TRUE(media.Attached(media_slots::Kind::hardDisk, slot));
            EXPECT_EQ(*media.Path(media_slots::Kind::hardDisk, slot), hard);
            EXPECT_EQ(media.RequestedReadOnly(media_slots::Kind::hardDisk, slot), READ_ONLY);
            EXPECT_EQ(settings.cartridges[slot], CARTRIDGE);
            EXPECT_EQ(settings.hardDisks[slot], hard);
            ASSERT_TRUE(roms.Eject(1 - slot));
            EXPECT_TRUE(roms.Inserted(slot));
            ASSERT_TRUE(media.Eject(media_slots::Kind::hardDisk, slot));
            ASSERT_TRUE(roms.Eject(slot));
            EXPECT_FALSE(roms.Inserted(slot));
        }
    }
}

TEST_F(MediaSlotsTest, ExplicitReadOnlyMountsCanShareButWritableAliasesCannot)
{
    CMotherboard board;
    board.Reset();
    media_slots::Slots media(board);
    using media_slots::Kind;
    ASSERT_TRUE(media.Attach(Kind::floppy, 0, floppy, true));
    EXPECT_TRUE(media.ReadOnly(Kind::floppy, 0));
    EXPECT_TRUE(media.RequestedReadOnly(Kind::floppy, 0));
    ASSERT_TRUE(media.Attach(Kind::floppy, 1, directory / "." / floppy.filename(), true));
    EXPECT_TRUE(media.ReadOnly(Kind::floppy, 1));
    auto writable = media.Attach(Kind::floppy, 2, floppy);
    ASSERT_FALSE(writable);
    EXPECT_EQ(writable.error(), media_slots::Error::already_mounted);
    ASSERT_TRUE(media.Eject(Kind::floppy, 1));
    ASSERT_TRUE(media.Eject(Kind::floppy, 0));
    EXPECT_FALSE(media.RequestedReadOnly(Kind::floppy, 0));
    ASSERT_TRUE(media.Attach(Kind::floppy, 0, floppy));
    const auto SHARED = media.Attach(Kind::floppy, 1, floppy, true);
    ASSERT_FALSE(SHARED);
    EXPECT_EQ(SHARED.error(), media_slots::Error::already_mounted);
    const std::array<std::uint8_t, 24 * 1024> CARTRIDGE{};
    board.LoadROMCartridge(1, CARTRIDGE);
    ASSERT_TRUE(media.Attach(Kind::hardDisk, 0, hard, true));
    EXPECT_TRUE(media.ReadOnly(Kind::hardDisk, 0));
    EXPECT_TRUE(media.RequestedReadOnly(Kind::hardDisk, 0));
}

TEST_F(MediaSlotsTest, ExplicitHardDiskTakesPriorityOverConflictingRememberedFloppy)
{
    CMotherboard board;
    preview_roms::Roms roms(board);
    media_slots::Slots media(board);
    preview_settings::Settings settings;
    settings.restoreMedia = true;
    settings.floppies[0] = hard;
    preview_options::Options options;
    options.hardDisks[0] = hard;
    const auto ERRORS = preview_media_restore::Restore(settings, options, roms, media);
    ASSERT_EQ(ERRORS.size(), 1U);
    EXPECT_EQ(ERRORS[0], "Floppy 1");
    EXPECT_FALSE(media.Attached(media_slots::Kind::floppy, 0));
}

TEST_F(MediaSlotsTest, ExplicitTapeTakesPriorityOverRememberedDiskAndRom)
{
    CMotherboard board;
    preview_roms::Roms roms(board);
    media_slots::Slots media(board);
    preview_settings::Settings settings;
    settings.restoreMedia = true;
    settings.systemRom = hard;
    settings.floppies[0] = hard;
    preview_options::Options options;
    options.tape = hard;
    const auto ERRORS = preview_media_restore::Restore(settings, options, roms, media);
    ASSERT_EQ(ERRORS.size(), 2U);
    EXPECT_EQ(ERRORS[0], "System ROM");
    EXPECT_EQ(ERRORS[1], "Floppy 1");
    EXPECT_FALSE(media.Attached(media_slots::Kind::floppy, 0));
}

TEST_F(MediaSlotsTest, RestoreRefusesToMountTheSettingsFile)
{
    CMotherboard board;
    preview_roms::Roms roms(board);
    media_slots::Slots media(board);
    preview_settings::Settings settings;
    settings.restoreMedia = true;
    settings.floppies[0] = floppy;
    const auto ERRORS = preview_media_restore::Restore(settings, {}, roms, media, directory / "." / floppy.filename());
    ASSERT_EQ(ERRORS.size(), 1U);
    EXPECT_EQ(ERRORS[0], "Floppy 1");
    EXPECT_FALSE(media.Attached(media_slots::Kind::floppy, 0));
}

TEST_F(MediaSlotsTest, RejectsInvalidOrOccupiedSlotsWithoutDetachingExistingDisk)
{
    CMotherboard board;
    board.Reset();
    media_slots::Slots media(board);
    using Kind = media_slots::Kind;
    const auto MISSING_CARTRIDGE = media.Attach(Kind::hardDisk, 0, hard);
    ASSERT_FALSE(MISSING_CARTRIDGE);
    EXPECT_EQ(MISSING_CARTRIDGE.error(), media_slots::Error::missing_cartridge);
    EXPECT_FALSE(board.IsHardImageAttached(1));
    const std::array<std::uint8_t, 24 * 1024> CARTRIDGE{};
    board.LoadROMCartridge(1, CARTRIDGE);
    board.LoadROMCartridge(2, CARTRIDGE);
    for (const auto [KIND, SLOT] : {std::pair{Kind::floppy, -1}, std::pair{Kind::floppy, 4},
                                   std::pair{Kind::hardDisk, -1}, std::pair{Kind::hardDisk, 2}})
    {
        const auto RESULT = media.Attach(KIND, SLOT, hard);
        ASSERT_FALSE(RESULT);
        EXPECT_EQ(RESULT.error(), media_slots::Error::invalid_slot);
        EXPECT_FALSE(media.Attached(KIND, SLOT));
        EXPECT_FALSE(media.Eject(KIND, SLOT));
    }
    for (const auto KIND : {Kind::floppy, Kind::hardDisk})
    {
        const auto EMPTY = media.Attach(KIND, 0, {});
        ASSERT_FALSE(EMPTY); EXPECT_EQ(EMPTY.error(), media_slots::Error::empty_path);
        const auto MISSING = media.Attach(KIND, 0, directory / "missing.img");
        ASSERT_FALSE(MISSING); EXPECT_EQ(MISSING.error(), media_slots::Error::attach_failed);
        const auto& path = KIND == Kind::floppy ? floppy : hard;
        ASSERT_TRUE(media.Attach(KIND, 0, path));
        EXPECT_TRUE(media.Conflicts(path));
        EXPECT_TRUE(media.Conflicts(path.parent_path() / "." / path.filename()));
        EXPECT_FALSE(media.Conflicts(directory / "missing.img"));
        const auto OCCUPIED = media.Attach(KIND, 0, directory / "missing.img");
        ASSERT_FALSE(OCCUPIED); EXPECT_EQ(OCCUPIED.error(), media_slots::Error::occupied);
        ASSERT_TRUE(media.Attached(KIND, 0));
        EXPECT_EQ(*media.Path(KIND, 0), path);
        ASSERT_TRUE(media.Eject(KIND, 0));
        EXPECT_FALSE(media.Conflicts(path));
    }
}

TEST_F(MediaSlotsTest, DetectsHardLinkToMountedDisk)
{
    const auto ALIAS = directory / "alias.img";
    std::error_code error;
    std::filesystem::create_hard_link(hard, ALIAS, error);
    if (error)
    {
        GTEST_SKIP() << "Hard links unavailable: " << error.message();
    }
    CMotherboard board;
    board.Reset();
    const std::array<std::uint8_t, 24 * 1024> CARTRIDGE{};
    board.LoadROMCartridge(1, CARTRIDGE);
    media_slots::Slots media(board);
    ASSERT_TRUE(media.Attach(media_slots::Kind::hardDisk, 0, hard));
    EXPECT_TRUE(media.Conflicts(ALIAS));
    const auto SHARED = media.Attach(media_slots::Kind::floppy, 0, ALIAS, true);
    ASSERT_FALSE(SHARED);
    EXPECT_EQ(SHARED.error(), media_slots::Error::already_mounted);
    ASSERT_TRUE(media.Eject(media_slots::Kind::hardDisk, 0));
    EXPECT_FALSE(media.Conflicts(ALIAS));
}
}
