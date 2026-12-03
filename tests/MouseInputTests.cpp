/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "MouseInput.h"
#include <gtest/gtest.h>
#include <limits>

TEST(MouseInput, ScalesMotionAndRetainsFractionalDeltas)
{
    mouse_input::Tracker mouse;
    const mouse_input::Rect VIEWPORT{.x = 100, .y = 50, .width = 1280, .height = 576};
    mouse.Move(200, 100, VIEWPORT);
    mouse.Move(201, 101, VIEWPORT);
    auto sample = mouse.Next();
    EXPECT_EQ(sample.dx, 0);
    EXPECT_EQ(sample.dy, 0);
    mouse.Move(202, 102, VIEWPORT);
    sample = mouse.Next();
    EXPECT_EQ(sample.dx, 1);
    EXPECT_EQ(sample.dy, 1);
}

TEST(MouseInput, QueuesShortButtonTransitionsAcrossFrames)
{
    mouse_input::Tracker mouse;
    mouse.Move(10, 10, {.x = 0, .y = 0, .width = 640, .height = 288});
    mouse.Button(true, true);
    mouse.Button(false, true);
    mouse.Button(true, false);
    mouse.Button(false, false);
    auto sample = mouse.Next();
    EXPECT_TRUE(sample.left); EXPECT_FALSE(sample.right);
    sample = mouse.Next();
    EXPECT_TRUE(sample.left); EXPECT_TRUE(sample.right);
    sample = mouse.Next();
    EXPECT_FALSE(sample.left); EXPECT_TRUE(sample.right);
    sample = mouse.Next();
    EXPECT_FALSE(sample.left); EXPECT_FALSE(sample.right);
}

TEST(MouseInput, LeavingViewportAndResetReleaseButtonsAndDiscardMotion)
{
    mouse_input::Tracker mouse;
    const mouse_input::Rect VIEWPORT{.x = 10, .y = 10, .width = 640, .height = 288};
    mouse.Move(20, 20, VIEWPORT);
    mouse.Button(true, true);
    EXPECT_TRUE(mouse.Next().left);
    mouse.Move(30, 30, VIEWPORT);
    mouse.Move(0, 0, VIEWPORT);
    auto sample = mouse.Next();
    EXPECT_FALSE(sample.left); EXPECT_EQ(sample.dx, 0);
    mouse.Move(500, 200, VIEWPORT);
    sample = mouse.Next();
    EXPECT_EQ(sample.dx, 0); EXPECT_EQ(sample.dy, 0);
    mouse.Button(false, true);
    mouse.Reset();
    EXPECT_FALSE(mouse.Next().right);
}

TEST(MouseInput, ResizingReanchorsAndMotionIsBounded)
{
    mouse_input::Tracker mouse;
    mouse.Move(1, 1, {.x = 0, .y = 0, .width = 640, .height = 288});
    mouse.Move(100, 100, {.x = 0, .y = 0, .width = 1280, .height = 576});
    EXPECT_EQ(mouse.Next().dx, 0);
    mouse.Move(1200, 500, {.x = 0, .y = 0, .width = 1280, .height = 576});
    const auto SAMPLE = mouse.Next();
    EXPECT_EQ(SAMPLE.dx, 256);
    EXPECT_EQ(SAMPLE.dy, 200);
    mouse.Move(std::numeric_limits<float>::quiet_NaN(), 0, {.x = 0, .y = 0, .width = 1, .height = 1});
    EXPECT_EQ(mouse.Next().dx, 0);
}

TEST(MouseInput, ScalesLargeFiniteViewportsWithoutOverflow)
{
    mouse_input::Tracker mouse;
    constexpr auto SIZE = std::numeric_limits<float>::max();
    const mouse_input::Rect VIEWPORT{.x = 0, .y = 0, .width = SIZE, .height = SIZE};
    mouse.Move(0, 0, VIEWPORT);
    mouse.Move(SIZE / 8, SIZE / 8, VIEWPORT);
    const auto SAMPLE = mouse.Next();
    EXPECT_EQ(SAMPLE.dx, 80);
    EXPECT_EQ(SAMPLE.dy, 36);
}
