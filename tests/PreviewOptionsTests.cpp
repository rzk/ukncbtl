/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "PreviewOptions.h"
#include "AutoBoot.h"
#include <gtest/gtest.h>
#include <array>
#include <string_view>
#include <vector>
#include <cstdint>
#include <utility>

TEST(PreviewOptions, ParsesStartupMediaAndLastBooleanOption)
{
    using namespace std::string_view_literals;
    constexpr std::array ARGS{"--rom"sv, "rom.bin"sv, "--floppy"sv, "0"sv, "disk.dsk"sv,
        "--cartridge"sv, "2"sv, "cart.rom"sv, "--hard-disk"sv, "2"sv, "hard.img"sv,
        "--boot"sv, "7"sv, "--no-sound"sv, "--sound"sv, "--fullscreen"sv, "--windowed"sv};
    const auto OPTIONS = preview_options::Parse(ARGS);
    ASSERT_TRUE(OPTIONS) << OPTIONS.error();
    const auto& FLOPPY = OPTIONS->floppies[0];
    const auto& CARTRIDGE = OPTIONS->cartridges[1];
    const auto& HARD_DISK = OPTIONS->hardDisks[1];
    ASSERT_TRUE(OPTIONS->rom);
    ASSERT_TRUE(FLOPPY);
    ASSERT_TRUE(CARTRIDGE);
    ASSERT_TRUE(HARD_DISK);
    EXPECT_EQ(OPTIONS->rom->generic_string(), "rom.bin");
    EXPECT_EQ(FLOPPY->generic_string(), "disk.dsk");
    EXPECT_EQ(CARTRIDGE->generic_string(), "cart.rom");
    EXPECT_EQ(HARD_DISK->generic_string(), "hard.img");
    EXPECT_EQ(OPTIONS->boot, 7); EXPECT_EQ(OPTIONS->sound, true); EXPECT_EQ(OPTIONS->fullscreen, false);
}

TEST(PreviewOptions, PreservesUtf8PathsAndRejectsMalformedOptions)
{
    using namespace std::string_view_literals;
    const std::array PATH_ARGS{"--floppy"sv, "3"sv, "\xe6\x97\xa5\xe6\x9c\xac.dsk"sv,
        "--settings"sv, "\xe6\x97\xa5\xe6\x9c\xac.ini"sv, "--tape"sv, "\xe6\x97\xa5\xe6\x9c\xac.wav"sv,
        "--state"sv, "\xe6\x97\xa5\xe6\x9c\xac.uknc"sv};
    const auto OPTIONS = preview_options::Parse(PATH_ARGS);
    ASSERT_TRUE(OPTIONS);
    const auto& FLOPPY = OPTIONS->floppies[3];
    ASSERT_TRUE(FLOPPY);
    ASSERT_TRUE(OPTIONS->settingsFile);
    ASSERT_TRUE(OPTIONS->tape);
    ASSERT_TRUE(OPTIONS->state);
    EXPECT_EQ(FLOPPY->u8string(), u8"\u65e5\u672c.dsk");
    EXPECT_EQ(OPTIONS->settingsFile->u8string(), u8"\u65e5\u672c.ini");
    EXPECT_EQ(OPTIONS->tape->u8string(), u8"\u65e5\u672c.wav");
    EXPECT_EQ(OPTIONS->state->u8string(), u8"\u65e5\u672c.uknc");
    for (const std::vector<std::string_view>& args : {
             std::vector{"--boot"sv}, {"--boot"sv, "0"sv}, {"--boot"sv, "8"sv},
             {"--boot"sv, "1"sv, "--paused"sv}, {"--floppy"sv, "4"sv, "disk"sv},
             {"--hard-disk"sv, "0"sv, "disk"sv}, {"--cartridge"sv, "2"sv},
             {"--rom"sv, "--run"sv}, {"--settings"sv}, {"--settings"sv, "--run"sv}, {"--tape"sv}, {"--state"sv},
             {"--state"sv, "state.uknc"sv, "--rom"sv, "rom.bin"sv}, {"--state"sv, "state.uknc"sv, "--boot"sv, "1"sv}, {"--unknown"sv}})
    {
        EXPECT_FALSE(preview_options::Parse(args));
    }
}

TEST(PreviewOptions, ReplayModesUseTheFixedMachineProfile)
{
    using namespace std::string_view_literals;
    const auto record = preview_options::Parse(std::array{"--record-replay"sv, "session.ukr"sv, "--boot"sv, "1"sv});
    ASSERT_TRUE(record);
    ASSERT_TRUE(record->recordReplay);
    EXPECT_TRUE(preview_options::StartRunning(*record, false, false));
    EXPECT_TRUE(preview_options::Parse(std::array{"--verify-replay"sv, "session.ukr"sv}));
    for (const std::vector<std::string_view>& args : {
             std::vector{"--record-replay"sv}, {"--verify-replay"sv},
             {"--verify-replay"sv, "replay"sv, "--record-replay"sv, "other"sv},
             {"--record-replay"sv, "replay"sv, "--floppy"sv, "0"sv, "disk"sv},
             {"--record-replay"sv, "replay"sv, "--paused"sv},
             {"--verify-replay"sv, "replay"sv, "--rom"sv, "rom"sv}})
    {
        EXPECT_FALSE(preview_options::Parse(args));
    }
}

TEST(PreviewOptions, BatchReplayPreservesPathsAndValidatesTheWorkerCount)
{
    using namespace std::string_view_literals;
    const auto batch = preview_options::Parse(
        std::array{"--verify-replay"sv, "first.ukr"sv, "second.ukr"sv, "--jobs"sv, "2"sv});
    ASSERT_TRUE(batch);
    ASSERT_EQ(batch->verifyReplays.size(), 2U);
    EXPECT_EQ(batch->verifyReplays[0], "first.ukr");
    EXPECT_EQ(batch->verifyReplays[1], "second.ukr");
    EXPECT_EQ(batch->replayJobs, 2U);
    for (const std::vector<std::string_view>& args : {
             std::vector{"--jobs"sv, "2"sv},
             {"--verify-replay"sv, "--jobs"sv, "2"sv},
             {"--verify-replay"sv, "one"sv, "--jobs"sv},
             {"--verify-replay"sv, "one"sv, "--jobs"sv, "0"sv},
             {"--verify-replay"sv, "one"sv, "--jobs"sv, "33"sv},
             {"--verify-replay"sv, "one"sv, "--jobs"sv, "2x"sv},
             {"--verify-replay"sv, "one"sv, "--jobs"sv, "2"sv, "--jobs"sv, "3"sv}})
    {
        EXPECT_FALSE(preview_options::Parse(args));
    }
}

TEST(PreviewOptions, StateAcceptsExplicitRunAndPause)
{
    using namespace std::string_view_literals;
    for (const auto [FLAG, RUNNING] : {std::pair{"--run"sv, true}, std::pair{"--paused"sv, false}})
    {
        const std::array ARGS{"--state"sv, "state.uknc"sv, FLAG};
        const auto OPTIONS = preview_options::Parse(ARGS);
        ASSERT_TRUE(OPTIONS);
        EXPECT_EQ(OPTIONS->run, RUNNING);
    }
}

TEST(PreviewOptions, StartupRunPolicyRespectsStateRestoreAndOverrides)
{
    preview_options::Options options;
    EXPECT_TRUE(preview_options::StartRunning(options, true, false));
    EXPECT_FALSE(preview_options::StartRunning(options, true, true));
    options.state = "state.uknc";
    EXPECT_FALSE(preview_options::StartRunning(options, true, false));
    options.run = true;
    EXPECT_TRUE(preview_options::StartRunning(options, false, true));
    options.run = false;
    EXPECT_FALSE(preview_options::StartRunning(options, true, false));
    options.smokeTest = true;
    EXPECT_TRUE(preview_options::StartRunning(options, false, true));
    options.smokeTest = false;
    options.state.reset(); options.run.reset(); options.boot = 1;
    EXPECT_TRUE(preview_options::StartRunning(options, false, true));
}

TEST(PreviewOptions, ParsesReadOnlyMediaAndLastMountChoice)
{
    using namespace std::string_view_literals;
    const std::array ARGS{"--floppy-read-only"sv, "3"sv, "disk.dsk"sv, "--hard-disk-read-only"sv, "1"sv, "hard.img"sv,
        "--floppy"sv, "3"sv, "replacement.dsk"sv};
    const auto OPTIONS = preview_options::Parse(ARGS);
    ASSERT_TRUE(OPTIONS);
    const auto& FLOPPY = OPTIONS->floppies[3];
    const auto& HARD_DISK = OPTIONS->hardDisks[0];
    EXPECT_FALSE(OPTIONS->floppyReadOnly[3]);
    ASSERT_TRUE(FLOPPY);
    EXPECT_EQ(FLOPPY->generic_string(), "replacement.dsk");
    EXPECT_TRUE(OPTIONS->hardDiskReadOnly[0]);
    ASSERT_TRUE(HARD_DISK);
    EXPECT_EQ(HARD_DISK->generic_string(), "hard.img");
    const std::array BAD{"--floppy-read-only"sv, "4"sv, "disk.dsk"sv};
    EXPECT_FALSE(preview_options::Parse(BAD));
}

TEST(AutoBoot, EmitsLegacyKeySequenceAtCompletedFrameBoundaries)
{
    constexpr std::array<std::uint8_t, 7> DIGITS{0030,0031,0032,0013,0034,0035,0016};
    for (int selection = 1; selection <= 7; ++selection)
    {
        auto_boot::Sequence boot;
        ASSERT_TRUE(boot.Start(selection));
        for (int frame = 1; frame <= 120; ++frame)
        {
            const auto EVENT = boot.FrameCompleted();
            if (frame == 106 || frame == 110 || frame == 116 || frame == 120)
            {
                ASSERT_TRUE(EVENT);
                EXPECT_EQ(EVENT->scan, frame < 116 ? DIGITS[selection - 1] : 0153);
                EXPECT_EQ(EVENT->pressed, frame == 106 || frame == 116);
            }
            else
            {
                EXPECT_FALSE(EVENT);
            }
        }
        EXPECT_FALSE(boot.Active()); EXPECT_FALSE(boot.FrameCompleted());
    }
}

TEST(AutoBoot, InvalidStartAndCancelDoNotEmitKeys)
{
    auto_boot::Sequence boot;
    EXPECT_FALSE(boot.Start(0)); EXPECT_FALSE(boot.Start(8));
    ASSERT_TRUE(boot.Start(2));
    for (int i = 0; i < 109; ++i)
    {
        (void)boot.FrameCompleted();
    }
    boot.Cancel(); EXPECT_FALSE(boot.Active()); EXPECT_FALSE(boot.FrameCompleted());
}
