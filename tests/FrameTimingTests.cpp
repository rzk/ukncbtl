/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "FrameTiming.h"
#include <gtest/gtest.h>
#include <chrono>
#include <stdexcept>

using namespace std::chrono_literals;

TEST(FrameTiming, RejectsZeroFrameRate)
{
    EXPECT_THROW(frame_timing::Tracker{0}, std::invalid_argument);
}

TEST(FrameTiming, CountsOnlyCompletedFramesAndReportsSpeed)
{
    frame_timing::Tracker timing(50);
    const frame_timing::Clock::time_point START{};
    timing.Start(START);
    for (int i = 1; i < 50; ++i)
    {
        const auto UPDATE = timing.OnFrame(START + i * 20ms);
        EXPECT_FALSE(UPDATE.uptimeAdvanced);
        EXPECT_FALSE(UPDATE.speedPercent);
    }
    const auto UPDATE = timing.OnFrame(START + 1s);
    ASSERT_TRUE(UPDATE.speedPercent);
    EXPECT_DOUBLE_EQ(*UPDATE.speedPercent, 100.0);
    EXPECT_TRUE(UPDATE.uptimeAdvanced);
    EXPECT_EQ(timing.Uptime(), 1U);
    EXPECT_EQ(timing.FramesWithinSecond(), 0U);
}

TEST(FrameTiming, RestartResetsSpeedWindowButNotUptime)
{
    frame_timing::Tracker timing(50);
    const frame_timing::Clock::time_point START{};
    timing.Start(START);
    for (int i = 1; i <= 55; ++i)
    {
        (void)timing.OnFrame(START + i * 20ms);
    }
    timing.Start(START + 30s);
    EXPECT_EQ(timing.Uptime(), 1U);
    EXPECT_EQ(timing.FramesWithinSecond(), 5U);
    const auto UPDATE = timing.OnFrame(START + 31s);
    ASSERT_TRUE(UPDATE.speedPercent);
    EXPECT_DOUBLE_EQ(*UPDATE.speedPercent, 2.0);
    EXPECT_EQ(timing.FramesWithinSecond(), 6U);
}

TEST(FrameTiming, SnapshotUptimeAndResetPreserveFrameSemantics)
{
    frame_timing::Tracker timing(50);
    const frame_timing::Clock::time_point START{};
    timing.Start(START);
    for (int i = 0; i < 49; ++i)
    {
        (void)timing.OnFrame(START);
    }
    timing.SetUptime(99);
    EXPECT_EQ(timing.FramesWithinSecond(), 49U);
    EXPECT_TRUE(timing.OnFrame(START).uptimeAdvanced);
    EXPECT_EQ(timing.Uptime(), 100U);
    timing.ResetUptime();
    EXPECT_EQ(timing.Uptime(), 0U);
    EXPECT_EQ(timing.FramesWithinSecond(), 0U);
}
