/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "FramePacing.h"
#include <gtest/gtest.h>
#include <chrono>
#include <utility>
#include <cstdint>
#include <optional>

using namespace std::chrono_literals;

TEST(FramePacing, ExistingSpeedsProduceExpectedFrameDurations)
{
    EXPECT_EQ(frame_pacing::Target(0, 50), std::nullopt);
    EXPECT_EQ(frame_pacing::Target(1, 50), 20ms);
    EXPECT_EQ(frame_pacing::Target(2, 50), 10ms);
    EXPECT_EQ(frame_pacing::Target(3, 50), 5ms);
    EXPECT_EQ(frame_pacing::Target(0x7fff, 50), 40ms);
    EXPECT_EQ(frame_pacing::Target(0x7ffe, 50), 80ms);
    EXPECT_EQ(frame_pacing::Target(0x7ffd, 50), 200ms);
    EXPECT_EQ(frame_pacing::Target(42, 50), 20ms);
    EXPECT_EQ(frame_pacing::Target(1, 0), std::nullopt);
}

TEST(FramePacing, SupportsSubmillisecondPrecision)
{
    EXPECT_EQ(frame_pacing::Target(1, 60), 16666666ns);
    EXPECT_EQ(frame_pacing::Target(3, 60), 4166666ns);
}

TEST(FramePacing, RemainingDelayClampsNegativeElapsedAndStopsAtDeadline)
{
    EXPECT_EQ(frame_pacing::Remaining(20ms, -1ms), 20ms);
    EXPECT_EQ(frame_pacing::Remaining(20ms, 0ms), 20ms);
    EXPECT_EQ(frame_pacing::Remaining(20ms, 5ms), 15ms);
    EXPECT_EQ(frame_pacing::Remaining(20ms, 20ms), std::nullopt);
    EXPECT_EQ(frame_pacing::Remaining(20ms, 21ms), std::nullopt);
    EXPECT_EQ(frame_pacing::Remaining(0ms, 0ms), std::nullopt);
    EXPECT_EQ(frame_pacing::Remaining(-1ms, 0ms), std::nullopt);
}

TEST(FramePacing, SupportedSpeedsAndAudioRatiosMatchLegacyBehavior)
{
    for (const auto [SPEED, RATIO] : {std::pair{0, 5.0F}, std::pair{1, 1.0F}, std::pair{2, 2.0F},
             std::pair{3, 4.0F}, std::pair{0x7fff, 0.5F}, std::pair{0x7ffe, 0.25F}, std::pair{0x7ffd, 0.1F}})
    {
        EXPECT_TRUE(frame_pacing::IsSupportedSpeed(static_cast<std::uint16_t>(SPEED)));
        EXPECT_FLOAT_EQ(frame_pacing::AudioRatio(static_cast<std::uint16_t>(SPEED)), RATIO);
    }
    EXPECT_FALSE(frame_pacing::IsSupportedSpeed(4));
    EXPECT_FLOAT_EQ(frame_pacing::AudioRatio(4), 1.0F);
}

TEST(FramePacing, SchedulerKeepsUiResponsiveAndRunsFramesAtSelectedRate)
{
    const frame_pacing::Clock::time_point START{};
    frame_pacing::Scheduler scheduler(START);
    ASSERT_TRUE(scheduler.Due(START));
    scheduler.FrameStarted(START, 0x7ffd, 50);
    EXPECT_FALSE(scheduler.Due(START + 199ms));
    EXPECT_EQ(scheduler.Delay(START, 0x7ffd, true), 20ms);
    EXPECT_EQ(scheduler.Delay(START + 195ms, 0x7ffd, true), 5ms);
    EXPECT_TRUE(scheduler.Due(START + 200ms));
    EXPECT_EQ(scheduler.Delay(START + 200ms, 0x7ffd, true), 0ms);
    scheduler.Restart(START + 300ms);
    EXPECT_TRUE(scheduler.Due(START + 300ms));
    scheduler.FrameStarted(START + 300ms, 3, 50);
    EXPECT_EQ(scheduler.Delay(START + 300ms, 3, true), 5ms);
    EXPECT_EQ(scheduler.Delay(START + 300ms, 3, false), 20ms);
    scheduler.FrameStarted(START + 400ms, 0, 50);
    EXPECT_EQ(scheduler.Delay(START + 400ms, 0, true), 0ms);
}

TEST(FramePacing, LateWakeupsDoNotAccumulateAndLongStallsHaveBoundedCatchup)
{
    const frame_pacing::Clock::time_point START{};
    frame_pacing::Scheduler scheduler(START);
    scheduler.FrameStarted(START, 1, 50);
    scheduler.FrameStarted(START + 22ms, 1, 50);
    EXPECT_TRUE(scheduler.Due(START + 40ms));
    scheduler.FrameStarted(START + 1s, 1, 50);
    EXPECT_TRUE(scheduler.Due(START + 1s));
    scheduler.FrameStarted(START + 1s, 1, 50);
    scheduler.FrameStarted(START + 1s, 1, 50);
    scheduler.FrameStarted(START + 1s, 1, 50);
    EXPECT_FALSE(scheduler.Due(START + 1s));
}
