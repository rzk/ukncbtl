/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include <gtest/gtest.h>
#include "util/ScreenScale.h"
#include <algorithm>
#include <array>
#include <vector>
#include <cstddef>
#include <cstdint>
#include <utility>
namespace {
constexpr uint32_t sentinel=0xdeadbeef;
constexpr std::array<std::pair<int,int>,8> sizes{{{640,288},{640,432},{640,576},{640,576},{960,576},{960,720},{1120,864},{1280,864}}};
uint32_t Average(uint32_t a,uint32_t b) {
    return ((a & 0xfefefeffU) + (b & 0xfefefeffU)) >> 1;
}
std::vector<uint32_t> Source() {
    std::vector<uint32_t> source(640*288);
    for (int y = 0; y < 288; ++y)
    {
        for (int x = 0; x < 640; ++x)
        {
            source[(y * 640) + x] = 0x010000U | (static_cast<uint32_t>(y) << 8) | (x & 255);
        }
    }
    return source;
}
}
TEST(ScreenScaleTests, ModeCatalogAndDefaultDimensions)
{
    const auto MODES=screen_scale::Modes(); ASSERT_EQ(sizes.size(),MODES.size());
    for(size_t i=0;i<MODES.size();++i) { EXPECT_EQ(sizes[i].first,MODES[i].width); EXPECT_EQ(sizes[i].second,MODES[i].height); }
    EXPECT_EQ(432,screen_scale::GetMode(-1).height);
}
TEST(ScreenScaleTests, ShortBuffersDoNotWriteDestination)
{
    const auto SOURCE=Source(); std::array<uint32_t,1> short_buffer{sentinel}; std::vector<uint32_t> full(SOURCE.size(),sentinel);
    EXPECT_FALSE(screen_scale::Apply(0,short_buffer,short_buffer)); EXPECT_FALSE(screen_scale::Apply(0,SOURCE,short_buffer));
    EXPECT_FALSE(screen_scale::Apply(0,short_buffer,full)); EXPECT_EQ(sentinel,short_buffer[0]);
    EXPECT_TRUE(std::ranges::all_of(full,[](auto pixel){return pixel==sentinel;}));
}
class ScreenScaleModes : public testing::TestWithParam<int> {};
TEST_P(ScreenScaleModes, OrientationEdgesInterpolationAndScanlines)
{
    const int MODE=GetParam(); const auto SOURCE=Source(); const auto INFO=screen_scale::GetMode(MODE);
    const size_t COUNT=static_cast<size_t>(INFO.width)*INFO.height; std::vector<uint32_t> guarded(COUNT+2,sentinel);
    auto pixels=std::span(guarded).subspan(1,COUNT); ASSERT_TRUE(screen_scale::Apply(MODE,SOURCE,pixels));
    EXPECT_EQ(sentinel,guarded.front()); EXPECT_EQ(sentinel,guarded.back()); EXPECT_EQ(SOURCE[287*640],pixels.front());
    if (MODE == 0)
    {
        for (int y = 0; y < 288; ++y)
        {
            EXPECT_EQ(SOURCE[(287 - y) * 640 + 639], pixels[y * 640 + 639]);
        }
    }
    else if (MODE == 1)
    {
        EXPECT_EQ(Average(SOURCE[287 * 640], SOURCE[286 * 640]), pixels[640]);
    }
    else if (MODE == 2 || MODE == 4 || MODE == 6 || MODE == 7)
    {
        const int FACTOR=MODE==6 || MODE==7?3:2;
        for(int y=0;y<288;++y) {
            const size_t ROW=static_cast<size_t>(y)*FACTOR*INFO.width;
            auto black = pixels.subspan(ROW + ((FACTOR - 1) * INFO.width), INFO.width);
            EXPECT_TRUE(std::ranges::all_of(black,[](auto pixel){return pixel==0;}));
            EXPECT_EQ(SOURCE[(287-y)*640+639],pixels[ROW+INFO.width-1]);
        }
    }
    else if (MODE == 3)
    {
        EXPECT_TRUE(std::equal(pixels.begin(), pixels.begin() + 640, pixels.begin() + 640));
    }
    else if (MODE == 5)
    {
        EXPECT_EQ(pixels[0], pixels[960]);
        EXPECT_EQ(Average(SOURCE[287 * 640], SOURCE[286 * 640]), pixels[1920]);
    }
}
INSTANTIATE_TEST_SUITE_P(AllModes,ScreenScaleModes,testing::Range(0,8));
