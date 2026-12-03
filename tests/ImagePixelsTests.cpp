/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "util/ImagePixels.h"
#include <gtest/gtest.h>
#include <array>
#include <climits>
#include <cstdint>
#include <span>
#include <utility>

TEST(ImagePixels, ConvertsBottomUpRowsToTopDownBgrAndPreservesGuards)
{
    const std::array<std::uint32_t, 4> INPUT{0xa0ff0000, 0xb000ff00, 0xc00000ff, 0xd0ffffff};
    std::array<std::uint8_t, 14> output;
    output.fill(0xaa);
    ASSERT_TRUE(image_pixels::ToTopDownBgr24(INPUT, std::span{output}.subspan<1, 12>(), 2, 2));
    const std::array<std::uint8_t, 14> EXPECTED{
        0xaa, 0xff, 0, 0, 0xff, 0xff, 0xff, 0, 0, 0xff, 0, 0xff, 0, 0xaa};
    EXPECT_EQ(output, EXPECTED);
}

TEST(ImagePixels, HandlesOddWidthAndOneRowWithoutPadding)
{
    const std::array<std::uint32_t, 3> INPUT{0x00123456, 0x00abcdef, 0x00010203};
    std::array<std::uint8_t, 11> output;
    output.fill(0xcc);
    ASSERT_TRUE(image_pixels::ToTopDownBgr24(INPUT, output, 3, 1));
    EXPECT_EQ(output, (std::array<std::uint8_t, 11>{0x56,0x34,0x12, 0xef,0xcd,0xab, 3,2,1, 0xcc,0xcc}));
}

TEST(ImagePixels, InvalidArgumentsNeverModifyOutput)
{
    const std::array<std::uint32_t, 4> INPUT{};
    std::array<std::uint8_t, 12> output;
    output.fill(0xaa);
    for (const auto [WIDTH, HEIGHT] : {std::pair{0, 2}, std::pair{2, 0}, std::pair{-1, 2},
                                     std::pair{2, -1}, std::pair{3, 2}, std::pair{INT_MAX, INT_MAX}})
    {
        EXPECT_FALSE(image_pixels::ToTopDownBgr24(INPUT, output, WIDTH, HEIGHT));
        EXPECT_EQ(output, (std::array<std::uint8_t, 12>{0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa}));
    }
    EXPECT_FALSE(image_pixels::ToTopDownBgr24(INPUT, std::span{output}.first<11>(), 2, 2));
    EXPECT_EQ(output, (std::array<std::uint8_t, 12>{0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa}));
}
