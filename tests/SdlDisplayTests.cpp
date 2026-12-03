/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "SdlDisplay.h"
#include "BackgroundJob.h"
#include "FrameWorker.h"
#include "ScreenText.h"
#include <SDL3/SDL.h>
#include <gtest/gtest.h>
#include <array>
#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <stdexcept>
#include <thread>
#include <cstdint>
#include <utility>

namespace
{
TEST(SdlDisplay, CentersSelectedDimensionsInFramebufferPixels)
{
    const auto STANDARD = sdl_display::Viewport(1280, 960, 2, 30, 20, 640, 288);
    EXPECT_FLOAT_EQ(STANDARD.x, 320);
    EXPECT_FLOAT_EQ(STANDARD.y, 346);
    EXPECT_FLOAT_EQ(STANDARD.w, 640);
    EXPECT_FLOAT_EQ(STANDARD.h, 288);

    const auto INTERLACED = sdl_display::Viewport(1281, 960, 2, 30, 20, 960, 576);
    EXPECT_FLOAT_EQ(INTERLACED.x, 160);
    EXPECT_FLOAT_EQ(INTERLACED.y, 202);
    EXPECT_FLOAT_EQ(INTERLACED.w, 960);
    EXPECT_FLOAT_EQ(INTERLACED.h, 576);
}

TEST(SdlDisplay, ClipsOversizedScreenToAvailableSpace)
{
    const auto CLIPPED = sdl_display::Viewport(800, 600, 1.5F, 31, 21, 960, 720);
    EXPECT_FLOAT_EQ(CLIPPED.x, 0);
    EXPECT_FLOAT_EQ(CLIPPED.y, 47);
    EXPECT_FLOAT_EQ(CLIPPED.w, 800);
    EXPECT_FLOAT_EQ(CLIPPED.h, 521);

    const auto TINY = sdl_display::Viewport(200, 20, 1, 40, 20, 640, 288);
    EXPECT_FLOAT_EQ(TINY.y, 20);
    EXPECT_FLOAT_EQ(TINY.h, 0);
}

class SdlDisplayTest : public testing::Test
{
protected:
    void SetUp() override
    {
        ASSERT_TRUE(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
        ASSERT_TRUE(SDL_Init(SDL_INIT_VIDEO)) << SDL_GetError();
    }
    void TearDown() override { SDL_Quit(); }
};

TEST_F(SdlDisplayTest, TogglesFullscreenAndRestoresWindow)
{
    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> WINDOW(
        SDL_CreateWindow("test", 640, 480, SDL_WINDOW_HIDDEN), SDL_DestroyWindow);
    ASSERT_TRUE(WINDOW) << SDL_GetError();
    ASSERT_TRUE(sdl_display::ToggleFullscreen(*WINDOW)) << SDL_GetError();
    ASSERT_TRUE(SDL_SyncWindow(WINDOW.get())) << SDL_GetError();
    EXPECT_NE(SDL_GetWindowFlags(WINDOW.get()) & SDL_WINDOW_FULLSCREEN, 0U);
    ASSERT_TRUE(sdl_display::ToggleFullscreen(*WINDOW)) << SDL_GetError();
    ASSERT_TRUE(SDL_SyncWindow(WINDOW.get())) << SDL_GetError();
    EXPECT_EQ(SDL_GetWindowFlags(WINDOW.get()) & SDL_WINDOW_FULLSCREEN, 0U);
}

TEST_F(SdlDisplayTest, ClipboardAcceptsConvertedCyrillicAndSymbols)
{
    const std::array<std::uint8_t, 4> BYTES{0xe1, 0xc1, 0x80, 0};
    const auto TEXT = screen_text::ToUtf8(BYTES);
    ASSERT_TRUE(SDL_SetClipboardText(TEXT.c_str())) << SDL_GetError();
    const std::unique_ptr<char, decltype(&SDL_free)> COPY(SDL_GetClipboardText(), SDL_free);
    ASSERT_TRUE(COPY);
    EXPECT_EQ(std::string(COPY.get()), "\xd0\x90\xd0\xb0\xe2\x86\x91");
}

TEST_F(SdlDisplayTest, WakesForEventsAndLeavesThemQueuedInOrder)
{
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    const Uint32 TYPE = SDL_RegisterEvents(1);
    ASSERT_NE(TYPE, 0U);
    std::atomic<bool> pushed{false};
    std::jthread producer([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        SDL_Event event{};
        event.type = TYPE;
        event.user.code = 7;
        if (!SDL_PushEvent(&event))
        {
            return;
        }
        event.user.code = 9;
        pushed.store(SDL_PushEvent(&event));
    });
    EXPECT_TRUE(sdl_display::WaitForEvents(std::chrono::seconds(1)));
    producer.join();
    ASSERT_TRUE(pushed.load());
    // Both events are queued, but SDL_PollEvent can return false at the end
    // of an earlier pump cycle before it reaches a later producer event.
    std::array<SDL_Event, 2> events{};
    ASSERT_EQ(SDL_PeepEvents(events.data(), static_cast<int>(events.size()), SDL_GETEVENT, TYPE, TYPE), 2);
    EXPECT_EQ(events[0].user.code, 7);
    EXPECT_EQ(events[1].user.code, 9);
    EXPECT_FALSE(SDL_HasEvent(TYPE));
    EXPECT_FALSE(sdl_display::WaitForEvents(std::chrono::nanoseconds::zero()));
}

TEST_F(SdlDisplayTest, BackgroundResultAndExceptionAreReadyWhenTheirWakeArrives)
{
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    sdl_display::CompletionWake wake;
    background::Job<std::unique_ptr<int>> job(wake.Notifier());
    auto source = std::make_shared<int>(42);
    const std::weak_ptr<int> INPUT_LIFETIME = source;
    job.Start([input = std::move(source)] { return std::make_unique<int>(*input); });
    ASSERT_TRUE(sdl_display::WaitForEvents(std::chrono::seconds(1)));
    SDL_Event event{};
    ASSERT_TRUE(SDL_PollEvent(&event));
    ASSERT_TRUE(wake.Consume(event.type));
    ASSERT_TRUE(job.Ready());
    EXPECT_TRUE(INPUT_LIFETIME.expired());
    EXPECT_EQ(*job.Take(), 42);
    EXPECT_FALSE(job.Pending());

    job.Start([]() -> std::unique_ptr<int> { throw std::runtime_error("read failed"); });
    ASSERT_TRUE(SDL_WaitEventTimeout(&event, 1000));
    ASSERT_TRUE(wake.Consume(event.type));
    ASSERT_TRUE(job.Ready());
    EXPECT_THROW((void)job.Take(), std::runtime_error);
    EXPECT_FALSE(job.Pending());
}

TEST_F(SdlDisplayTest, WaitsForBackgroundWorkAndLeavesStartupEventsQueued)
{
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> WINDOW(
        SDL_CreateWindow("startup", 640, 480, SDL_WINDOW_HIDDEN), SDL_DestroyWindow);
    ASSERT_TRUE(WINDOW);
    SDL_Event input{}, close{};
    input.type = SDL_EVENT_TEXT_INPUT;
    input.text.text = "startup input";
    close.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    close.window.windowID = SDL_GetWindowID(WINDOW.get());
    ASSERT_TRUE(SDL_PushEvent(&input));
    ASSERT_TRUE(SDL_PushEvent(&close));

    // Exercise timed polling with an already queued event and no worker wake.
    sdl_display::CompletionWake wake;
    background::Job<bool> job;
    std::promise<void> release;
    job.Start([ready = release.get_future().share()] {
        return ready.wait_for(std::chrono::seconds(2)) == std::future_status::ready;
    });
    bool observed = false;
    sdl_display::WaitForCompletion(wake, [&](auto timeout) { return job.WaitFor(timeout); }, [&] {
        if (!observed && sdl_display::CloseRequested(*WINDOW))
        {
            observed = true;
            release.set_value();
        }
    });
    EXPECT_TRUE(observed);
    EXPECT_TRUE(job.Take());
    std::array<SDL_Event, 2> events{};
    ASSERT_EQ(SDL_PeepEvents(events.data(), static_cast<int>(events.size()), SDL_GETEVENT,
        SDL_EVENT_WINDOW_CLOSE_REQUESTED, SDL_EVENT_TEXT_INPUT), 2);
    EXPECT_EQ(events[0].type, SDL_EVENT_TEXT_INPUT);
    EXPECT_EQ(events[1].type, SDL_EVENT_WINDOW_CLOSE_REQUESTED);
}

TEST_F(SdlDisplayTest, CoalescesConcurrentWakesAndPreservesUnrelatedEvents)
{
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    sdl_display::CompletionWake wake;
    const auto NOTIFY = wake.Notifier();
    ASSERT_TRUE(NOTIFY);
    {
        std::array<std::jthread, 4> producers;
        for (auto& producer : producers)
        {
            producer = std::jthread([&] {
                for (int i = 0; i < 8; ++i)
                {
                    NOTIFY();
                }
            });
        }
    }
    SDL_Event event{};
    ASSERT_TRUE(SDL_WaitEventTimeout(&event, 1000));
    ASSERT_TRUE(wake.Consume(event.type));
    EXPECT_FALSE(SDL_HasEvent(event.type));

    NOTIFY();
    ASSERT_TRUE(SDL_HasEvent(event.type));
    SDL_Event other{};
    other.type = SDL_RegisterEvents(1);
    ASSERT_NE(other.type, 0U);
    ASSERT_TRUE(SDL_PushEvent(&other));
    wake.Clear();
    EXPECT_FALSE(SDL_HasEvent(event.type));
    EXPECT_TRUE(SDL_HasEvent(other.type));
    NOTIFY();
    EXPECT_TRUE(SDL_HasEvent(event.type));
}

TEST_F(SdlDisplayTest, PersistentWorkerWakesTheWindowForEachCollectedResult)
{
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    sdl_display::CompletionWake wake;
    int calls = 0;
    FrameWorker worker([&] { return ++calls == 1; }, wake.Notifier());
    constexpr std::array RESULTS{FrameWorker::Outcome::completed, FrameWorker::Outcome::stopped};
    for (const auto EXPECTED : RESULTS)
    {
        ASSERT_TRUE(worker.Start());
        SDL_Event event{};
        ASSERT_TRUE(SDL_WaitEventTimeout(&event, 1000));
        ASSERT_TRUE(wake.Consume(event.type));
        ASSERT_TRUE(worker.WaitFor(std::chrono::milliseconds(0)));
        EXPECT_EQ(worker.WaitOutcome(), EXPECTED);
    }
}

TEST_F(SdlDisplayTest, SlowWorkerArmsWakeAndDisarmsAfterHandoff)
{
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    sdl_display::CompletionWake wake(false);
    const auto NOTIFY = wake.Notifier();
    ASSERT_TRUE(NOTIFY);
    NOTIFY();
    EXPECT_FALSE(SDL_HasEvents(SDL_EVENT_USER, SDL_EVENT_LAST));

    std::promise<void> release;
    FrameWorker worker([ready = release.get_future().share()] {
        return ready.wait_for(std::chrono::seconds(2)) == std::future_status::ready;
    }, NOTIFY);
    ASSERT_TRUE(worker.Start());
    bool pumped = false;
    sdl_display::WaitUntilWorkerReady(worker, wake, [&] {
        if (pumped)
        {
            return;
        }
        pumped = true;
        release.set_value();
        EXPECT_TRUE(sdl_display::WaitForEvents(std::chrono::seconds(1)));
    });
    EXPECT_TRUE(pumped);
    EXPECT_TRUE(worker.WaitFor(std::chrono::milliseconds(0)));
    EXPECT_EQ(worker.WaitOutcome(), FrameWorker::Outcome::completed);
    NOTIFY();
    EXPECT_FALSE(SDL_HasEvents(SDL_EVENT_USER, SDL_EVENT_LAST));
}

TEST_F(SdlDisplayTest, BoardWaitPreservesInputAndDropPayloadsInQueueOrder)
{
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    sdl_display::CompletionWake wake(false);
    std::promise<void> release;
    FrameWorker worker([ready = release.get_future().share()] {
        return ready.wait_for(std::chrono::seconds(2)) == std::future_status::ready;
    }, wake.Notifier());
    ASSERT_TRUE(worker.Start());
    bool pumped = false;
    const auto OUTCOME = sdl_display::WaitForWorker(worker, wake, [&] {
        if (pumped)
        {
            return;
        }
        pumped = true;
        SDL_Event text{}, drop{};
        text.type = SDL_EVENT_TEXT_INPUT;
        text.text.text = "command";
        drop.type = SDL_EVENT_DROP_FILE;
        drop.drop.data = "disk.dsk";
        EXPECT_TRUE(SDL_PushEvent(&text));
        EXPECT_TRUE(SDL_PushEvent(&drop));
        release.set_value();
    });
    EXPECT_TRUE(pumped);
    EXPECT_EQ(OUTCOME, FrameWorker::Outcome::completed);
    std::array<SDL_Event, 2> events{};
    ASSERT_EQ(SDL_PeepEvents(events.data(), static_cast<int>(events.size()), SDL_GETEVENT,
        SDL_EVENT_TEXT_INPUT, SDL_EVENT_DROP_FILE), 2);
    ASSERT_EQ(events[0].type, SDL_EVENT_TEXT_INPUT);
    EXPECT_STREQ(events[0].text.text, "command");
    ASSERT_EQ(events[1].type, SDL_EVENT_DROP_FILE);
    EXPECT_STREQ(events[1].drop.data, "disk.dsk");
    EXPECT_FALSE(SDL_HasEvents(SDL_EVENT_USER, SDL_EVENT_LAST));
}

TEST_F(SdlDisplayTest, BoardWaitCollectsWorkerFailureWithoutACompletionEvent)
{
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    sdl_display::CompletionWake wake(false);
    std::promise<void> release;
    FrameWorker worker([ready = release.get_future().share()]() -> bool {
        if (ready.wait_for(std::chrono::seconds(2)) != std::future_status::ready)
        {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
        throw std::runtime_error("guest I/O failed");
    });
    ASSERT_TRUE(worker.Start());
    bool pumped = false;
    const auto RESULT = sdl_display::WaitForWorker(worker, wake, [&] {
        if (pumped)
        {
            return;
        }
        pumped = true;
        release.set_value();
    });
    EXPECT_TRUE(pumped);
    EXPECT_EQ(RESULT, FrameWorker::Outcome::failed);
}

TEST_F(SdlDisplayTest, CompletionCallbackCanOutliveItsOwner)
{
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    background::Notify notify;
    Uint32 type = 0;
    {
        sdl_display::CompletionWake wake;
        notify = wake.Notifier();
        ASSERT_TRUE(notify);
        notify();
        SDL_Event event{};
        ASSERT_TRUE(SDL_WaitEventTimeout(&event, 1000));
        ASSERT_TRUE(wake.Consume(event.type));
        type = event.type;
        notify();
        ASSERT_TRUE(SDL_HasEvent(type));
    }
    EXPECT_FALSE(SDL_HasEvent(type));
    std::jthread late(notify);
    late.join();
    EXPECT_FALSE(SDL_HasEvent(type));
}
}
