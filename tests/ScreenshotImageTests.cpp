/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "ScreenshotImage.h"
#include "VideoDecoder.h"
#include <gtest/gtest.h>
#include <array>
#include <climits>
#include <cstddef>
#include <vector>
#include <cstdint>
#include <span>
#include <utility>

TEST(ScreenshotImage, CopiesScreenInExpectedRowOrder)
{
    std::vector<std::uint32_t> source(video::Width * video::Height);
    source.front() = 0x112233;
    source.back() = 0xabcdef;
    const auto IMAGE = screenshot_image::Prepare(source, 0);
    ASSERT_TRUE(IMAGE);
    EXPECT_EQ(IMAGE->width, video::Width);
    EXPECT_EQ(IMAGE->height, video::Height);
    ASSERT_EQ(IMAGE->pixels.size(), source.size());
    EXPECT_EQ(IMAGE->pixels[video::Width - 1], 0xabcdefU);
    EXPECT_EQ(IMAGE->pixels[IMAGE->pixels.size() - video::Width], 0x112233U);
}

TEST(ScreenshotImage, SelectsRequestedModeAndDefaultsInvalidModes)
{
    const std::vector<std::uint32_t> SOURCE(video::Width * video::Height, 0x123456);
    const auto DOUBLED = screenshot_image::Prepare(SOURCE, 3);
    ASSERT_TRUE(DOUBLED);
    EXPECT_EQ(DOUBLED->width, 640);
    EXPECT_EQ(DOUBLED->height, 576);
    EXPECT_EQ(DOUBLED->pixels.size(), 640U * 576);
    const auto FALLBACK = screenshot_image::Prepare(SOURCE, -1);
    const auto DEFAULT_MODE = screenshot_image::Prepare(SOURCE, 1);
    ASSERT_TRUE(FALLBACK);
    ASSERT_TRUE(DEFAULT_MODE);
    EXPECT_EQ(FALLBACK->width, DEFAULT_MODE->width);
    EXPECT_EQ(FALLBACK->height, DEFAULT_MODE->height);
    EXPECT_EQ(FALLBACK->pixels, DEFAULT_MODE->pixels);
}

TEST(ScreenshotImage, RejectsShortInput)
{
    const std::array<std::uint32_t, 1> SOURCE{};
    EXPECT_FALSE(screenshot_image::Prepare(SOURCE, 0));
    EXPECT_FALSE(screenshot_image::Prepare({}, 3));
}

TEST(ScreenshotImage, CopiesTopDownPixelsAndPreservesExtraOutput)
{
    const screenshot_image::Image IMAGE{.width = 2, .height = 2, .pixels = {0x11ff0000, 0x2200ff00, 0x330000ff, 0x44ffffff}};
    std::array<std::uint32_t, 6> output{1, 1, 1, 1, 1, 1};
    ASSERT_TRUE(screenshot_image::CopyTopDown(IMAGE, std::as_writable_bytes(std::span{output}.subspan<1, 4>())));
    EXPECT_EQ(output, (std::array<std::uint32_t, 6>{1, 0x330000ff, 0x44ffffff, 0x11ff0000, 0x2200ff00, 1}));
}

TEST(ScreenshotImage, RejectsInvalidTopDownCopiesWithoutWriting)
{
    std::array<std::uint32_t, 4> output{1, 2, 3, 4};
    const auto UNCHANGED = output;
    for (const auto [WIDTH, HEIGHT] : {std::pair{0, 2}, std::pair{-1, 2}, std::pair{3, 2}, std::pair{INT_MAX, INT_MAX}})
    {
        const screenshot_image::Image IMAGE{.width = WIDTH, .height = HEIGHT, .pixels = {1, 2, 3, 4}};
        EXPECT_FALSE(screenshot_image::CopyTopDown(IMAGE, std::as_writable_bytes(std::span{output})));
        EXPECT_EQ(output, UNCHANGED);
    }
    const screenshot_image::Image IMAGE{.width = 2, .height = 2, .pixels = {1, 2, 3, 4}};
    EXPECT_FALSE(screenshot_image::CopyTopDown(IMAGE, std::as_writable_bytes(std::span{output}.first<3>())));
    EXPECT_EQ(output, UNCHANGED);
}

TEST(ScreenshotImage, CopiesPitchedRowsAndLeavesPaddingUntouched)
{
    const screenshot_image::Image IMAGE{.width = 2, .height = 2, .pixels = {1, 2, 3, 4}};
    std::array<std::uint32_t, 7> output{9, 9, 9, 9, 9, 9, 9};
    const auto UNCHANGED = output;
    const auto BYTES = std::as_writable_bytes(std::span{output});
    EXPECT_FALSE(screenshot_image::CopyTopDown(IMAGE, BYTES, sizeof(std::uint32_t)));
    EXPECT_FALSE(screenshot_image::CopyTopDown(IMAGE, BYTES.first<23>(), 16));
    EXPECT_EQ(output, UNCHANGED);
    ASSERT_TRUE(screenshot_image::CopyTopDown(IMAGE, BYTES, 16));
    EXPECT_EQ(output, (std::array<std::uint32_t, 7>{3, 4, 9, 9, 1, 2, 9}));
}
