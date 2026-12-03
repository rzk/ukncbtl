/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "FrameWorker.h"

#include <gtest/gtest.h>
#include <chrono>
#include <future>
#include <stdexcept>
#include <thread>

namespace
{
TEST(FrameWorker, SerializesFramesAndReturnsResults)
{
    std::promise<void> entered, release;
    auto signal = release.get_future().share();
    int calls = 0;
    const auto OWNER = std::this_thread::get_id();
    std::thread::id executing;
    FrameWorker worker([&] {
        executing = std::this_thread::get_id();
        if (++calls == 1) { entered.set_value(); signal.wait(); }
        return calls == 1;
    });
    ASSERT_TRUE(worker.Start());
    entered.get_future().wait();
    EXPECT_FALSE(worker.Start());
    EXPECT_FALSE(worker.WaitFor(std::chrono::milliseconds(0)));
    release.set_value();
    EXPECT_TRUE(worker.WaitFor(std::chrono::seconds(5)));
    EXPECT_TRUE(worker.Wait());
    EXPECT_NE(executing, OWNER);
    ASSERT_TRUE(worker.Start());
    EXPECT_FALSE(worker.Wait());
    EXPECT_EQ(calls, 2);
    EXPECT_THROW((void)worker.Wait(), std::logic_error);
    EXPECT_THROW((void)worker.WaitFor(std::chrono::milliseconds(0)), std::logic_error);
}

TEST(FrameWorker, PropagatesFailureAndAllowsAnotherFrame)
{
    int calls = 0;
    FrameWorker worker([&]() -> bool {
        if (++calls == 1)
        {
            throw std::runtime_error("frame");
        }
        return true;
    });
    ASSERT_TRUE(worker.Start());
    EXPECT_THROW((void)worker.Wait(), std::runtime_error);
    ASSERT_TRUE(worker.Start());
    EXPECT_TRUE(worker.Wait());
}

TEST(FrameWorker, ConvertsFrameFailuresAndStopsToDistinctOutcomes)
{
    int calls = 0;
    FrameWorker worker([&]() -> bool {
        if (++calls == 1)
        {
            throw std::runtime_error("frame");
        }
        return calls == 3;
    });
    ASSERT_TRUE(worker.Start());
    EXPECT_EQ(worker.WaitOutcome(), FrameWorker::Outcome::failed);
    ASSERT_TRUE(worker.Start());
    EXPECT_EQ(worker.WaitOutcome(), FrameWorker::Outcome::stopped);
    ASSERT_TRUE(worker.Start());
    EXPECT_EQ(worker.WaitOutcome(), FrameWorker::Outcome::completed);
}

TEST(FrameWorker, FrameFailureRequiresExplicitRecovery)
{
    FrameFailureLatch latch;
    EXPECT_FALSE(latch.Failed());
    latch.Observe(FrameWorker::Outcome::stopped);
    EXPECT_FALSE(latch.Failed());
    latch.Observe(FrameWorker::Outcome::failed);
    EXPECT_TRUE(latch.Failed());
    latch.Observe(FrameWorker::Outcome::completed);
    latch.Observe(FrameWorker::Outcome::stopped);
    EXPECT_TRUE(latch.Failed());
    latch.Recovered();
    EXPECT_FALSE(latch.Failed());
}

TEST(FrameWorker, DestructorCompletesOutstandingFrame)
{
    int calls = 0;
    { FrameWorker worker([&] { ++calls; return true; }); ASSERT_TRUE(worker.Start()); }
    EXPECT_EQ(calls, 1);
}

TEST(FrameWorker, OneShotOperationsShareTheFrameThreadAndReleaseTheNextFrame)
{
    std::thread::id frame_thread, operation_thread;
    int calls = 0, board_state = 0;
    FrameWorker worker([&] {
        frame_thread = std::this_thread::get_id();
        ++calls;
        ++board_state;
        return true;
    });
    EXPECT_FALSE(worker.Start({}));
    ASSERT_TRUE(worker.Start());
    ASSERT_TRUE(worker.Wait());

    ASSERT_TRUE(worker.Start([&] {
        operation_thread = std::this_thread::get_id();
        board_state *= 3;
        return false;
    }));
    ASSERT_TRUE(worker.WaitFor(std::chrono::seconds(5)));
    EXPECT_FALSE(worker.Start());
    EXPECT_FALSE(worker.Start([] { return true; }));
    EXPECT_EQ(worker.WaitOutcome(), FrameWorker::Outcome::stopped);
    EXPECT_EQ(operation_thread, frame_thread);
    EXPECT_NE(operation_thread, std::this_thread::get_id());
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(board_state, 3);

    ASSERT_TRUE(worker.Start([]() -> bool { throw std::runtime_error("disk operation"); }));
    EXPECT_EQ(worker.WaitOutcome(), FrameWorker::Outcome::failed);
    ASSERT_TRUE(worker.Start());
    EXPECT_TRUE(worker.Wait());
    EXPECT_EQ(calls, 2);
    EXPECT_EQ(board_state, 4);
}

TEST(FrameWorker, DestructorCompletesOutstandingOneShotOperation)
{
    int calls = 0;
    {
        FrameWorker worker([&] { calls += 100; return true; });
        ASSERT_TRUE(worker.Start([&] { ++calls; return true; }));
    }
    EXPECT_EQ(calls, 1);
}

TEST(FrameWorker, RepeatedHandoffsPublishStateInBothDirections)
{
    int input = 0, output = 0;
    FrameWorker worker([&] { output = input * 2; return true; });
    for (int i = 1; i <= 1000; ++i)
    {
        input = i;
        ASSERT_TRUE(worker.Start());
        ASSERT_TRUE(worker.Wait());
        ASSERT_EQ(output, i * 2);
    }
}
}
