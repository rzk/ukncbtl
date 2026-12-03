/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "FramePacing.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>

bool frame_pacing::IsSupportedSpeed(std::uint16_t speed)
{
    return speed <= 3 || speed == 0x7fff || speed == 0x7ffe || speed == 0x7ffd;
}

float frame_pacing::AudioRatio(std::uint16_t speed)
{
    switch (speed)
    {
    case 0:
        return 5.0F;
    case 2:
        return 2.0F;
    case 3:
        return 4.0F;
    case 0x7fff:
        return 0.5F;
    case 0x7ffe:
        return 0.25F;
    case 0x7ffd:
        return 0.1F;
    default:
        return 1.0F;
    }
}

std::optional<frame_pacing::Duration> frame_pacing::Target(std::uint16_t speed, unsigned framesPerSecond)
{
    if (speed == 0 || framesPerSecond == 0)
    {
        return std::nullopt;
    }
    const auto DURATION = Duration{std::chrono::seconds(1)} / static_cast<Duration::rep>(framesPerSecond);
    switch (speed)
    {
    case 0x7ffd: return DURATION * 10;
    case 0x7ffe: return DURATION * 4;
    case 0x7fff: return DURATION * 2;
    case 2: return DURATION / 2;
    case 3: return DURATION / 4;
    default: return DURATION;
    }
}

std::optional<frame_pacing::Duration> frame_pacing::Remaining(Duration target, Duration elapsed)
{
    if (target <= Duration::zero())
    {
        return std::nullopt;
    }
    if (elapsed < Duration::zero())
    {
        elapsed = Duration::zero();
    }
    if (elapsed >= target)
    {
        return std::nullopt;
    }
    return target - elapsed;
}

void frame_pacing::Scheduler::FrameStarted(Clock::time_point now, std::uint16_t speed, unsigned framesPerSecond)
{
    const auto TARGET = Target(speed, framesPerSecond);
    if (!TARGET) { next_ = now; return; }
    const auto INTERVAL = std::chrono::duration_cast<Clock::duration>(*TARGET);
    // Preserve the schedule across late wakeups, but do not replay an
    // unbounded backlog after a long stall or debugger interruption.
    next_ = std::max(next_, now - INTERVAL * 3) + INTERVAL;
}

frame_pacing::Duration frame_pacing::Scheduler::Delay(Clock::time_point now, std::uint16_t speed, bool running) const
{
    constexpr Duration UI_INTERVAL = std::chrono::milliseconds(20);
    if (!running)
    {
        return UI_INTERVAL;
    }
    if (speed == 0 || now >= next_)
    {
        return Duration::zero();
    }
    return std::min(UI_INTERVAL, std::chrono::duration_cast<Duration>(next_ - now));
}
