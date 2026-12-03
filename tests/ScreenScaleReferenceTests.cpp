/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include <gtest/gtest.h>
#include "util/ScreenScale.h"
#include <climits>
#include <cstdint>
#include <span>
#include <vector>
#include <algorithm>
#include <cstddef>
namespace {
uint32_t Mix(uint32_t a,uint32_t b) {
    const auto BLUE=((a&255)+(b&255))/2;
    const auto GREEN = ((((a >> 8) & 255) / 2) + (((b >> 8) & 255) / 2)) << 8;
    const auto RED = ((((a >> 16) & 255) / 2) + (((b >> 16) & 255) / 2)) << 16;
    return RED|GREEN|BLUE;
}
std::vector<uint32_t> Source() {
    std::vector<uint32_t> pixels(640*288);
    for (int y = 0; y < 288; ++y)
    {
        for (int x = 0; x < 640; ++x)
        {
            pixels[(y * 640) + x] = (((x * 37) + (y * 13)) & 255) | ((((x * 11) + (y * 29)) & 255) << 8) | ((((x * 53) + (y * 7)) & 255) << 16);
        }
    }
    return pixels;
}
uint32_t Expected(int mode,int x,int y,const std::vector<uint32_t>& source) {
    const auto PIXEL = [&](int sx, int sy) { return source[((287 - sy) * 640) + sx]; };
    if (mode == 0)
    {
        return PIXEL(x, y);
    }
    if (mode == 1)
    {
        return y % 3 == 1 ? Mix(PIXEL(x, y / 3 * 2), PIXEL(x, (y / 3 * 2) + 1)) : PIXEL(x, (y / 3 * 2) + static_cast<int>(y % 3 == 2));
    }
    if (mode == 2 || mode == 3)
    {
        return mode == 2 && ((y % 2) != 0) ? 0 : PIXEL(x, y / 2);
    }
    if (mode == 7)
    {
        return y % 3 == 2 ? 0 : PIXEL(x / 2, y / 3);
    }
    if(mode==6) {
        if (y % 3 == 2)
        {
            return 0;
        }
        const int SX = (x / 7 * 4) + (x % 7 / 2);
        return ((x % 7 % 2) != 0) ? Mix(PIXEL(SX, y / 3), PIXEL(SX + 1, y / 3)) : PIXEL(SX, y / 3);
    }
    if (mode == 4 && ((y % 2) != 0))
    {
        return 0;
    }
    const int SX=x/3*2; const int SY=mode==4?y/2:y/5*2;
    const auto VERTICAL = [&](int xx) {
        if (mode == 4 || y % 5 < 2)
        {
            return PIXEL(xx, SY);
        }
        if (y % 5 == 2)
        {
            return Mix(PIXEL(xx, SY), PIXEL(xx, SY + 1));
        }
        return PIXEL(xx,SY+1);
    };
    return x % 3 == 1 ? Mix(VERTICAL(SX), VERTICAL(SX + 1)) : VERTICAL(SX + static_cast<int>(x % 3 == 2));
}
}
class ScalePixels : public testing::TestWithParam<int> {};
TEST_P(ScalePixels, EveryPixelMatchesScalarReferenceAndPreservesBuffers) {
    auto source=Source(); const auto ORIGINAL=source; const int MODE=GetParam(); const auto INFO=screen_scale::GetMode(MODE);
    const size_t COUNT=INFO.width*INFO.height; std::vector<uint32_t> dest(COUNT+3,0xdeadbeef);
    ASSERT_TRUE(screen_scale::Apply(MODE,source,std::span(dest).subspan(1,COUNT+1)));
    EXPECT_EQ(source,ORIGINAL); EXPECT_EQ(0xdeadbeef,dest[0]); EXPECT_EQ(0xdeadbeef,dest[COUNT+1]); EXPECT_EQ(0xdeadbeef,dest[COUNT+2]);
    for (int y = 0; y < INFO.height; ++y)
    {
        for (int x = 0; x < INFO.width; ++x)
        {
            ASSERT_EQ(Expected(MODE, x, y, source), dest[1 + y * INFO.width + x]) << "x=" << x << " y=" << y;
        }
    }
}
TEST_P(ScalePixels, ShortInputsAreRejectedBeforeWriting) {
    auto source=Source(); const auto INFO=screen_scale::GetMode(GetParam()); std::vector<uint32_t> dest(INFO.width*INFO.height,0xdeadbeef);
    EXPECT_FALSE(screen_scale::Apply(GetParam(),std::span(source).first(source.size()-1),dest));
    EXPECT_FALSE(screen_scale::Apply(GetParam(),source,std::span(dest).first(dest.size()-1)));
    EXPECT_TRUE(std::ranges::all_of(dest,[](auto value){return value==0xdeadbeef;}));
}
TEST_P(ScalePixels, PartialBandWritesOnlyItsDestinationRows)
{
    const auto SOURCE = Source();
    const int MODE = GetParam();
    const auto INFO = screen_scale::GetMode(MODE);
    std::vector<uint32_t> destination(INFO.width * INFO.height, 0xdeadbeef);
    EXPECT_FALSE(screen_scale::ApplyBand(MODE, SOURCE, destination, 1, 144));
    EXPECT_FALSE(screen_scale::ApplyBand(MODE, SOURCE, destination, 144, 142));
    EXPECT_FALSE(screen_scale::ApplyBand(MODE, SOURCE, destination, 144, 290));
    EXPECT_TRUE(std::ranges::all_of(destination, [](auto pixel) { return pixel == 0xdeadbeef; }));
    ASSERT_TRUE(screen_scale::ApplyBand(MODE, SOURCE, destination, 144, 216));
    for (int y = 0; y < INFO.height; ++y)
    {
        for (int x = 0; x < INFO.width; ++x)
        {
            const auto EXPECTED = y >= INFO.height / 2 && y < INFO.height * 3 / 4
                                      ? Expected(MODE, x, y, SOURCE)
                                      : 0xdeadbeefU;
            ASSERT_EQ(EXPECTED, destination[y * INFO.width + x]) << "x=" << x << " y=" << y;
        }
    }
}
TEST_P(ScalePixels, TopDownBandsWriteTheirOwnRowsAndMatchTheReference)
{
    const auto SOURCE = Source();
    const int MODE = GetParam();
    const auto [WIDTH, HEIGHT, DESCRIPTION] = screen_scale::GetMode(MODE);
    constexpr auto ORDER = screen_scale::RowOrder::topDown;
    constexpr uint32_t UNTOUCHED = 0xdeadbeef;
    std::vector<uint32_t> destination(WIDTH * HEIGHT, UNTOUCHED);
    EXPECT_FALSE(screen_scale::ApplyBand(MODE, SOURCE, destination, 1, 96, ORDER));
    EXPECT_TRUE(screen_scale::ApplyBand(MODE, SOURCE, destination, 0, 0, ORDER));
    EXPECT_TRUE(screen_scale::ApplyBand(MODE, SOURCE, destination, 288, 288, ORDER));
    EXPECT_TRUE(std::ranges::all_of(destination, [](auto pixel) { return pixel == UNTOUCHED; }));

    // Begin with the middle third so either adjoining band's rows can detect a stray write.
    ASSERT_TRUE(screen_scale::ApplyBand(MODE, SOURCE, destination, 96, 192, ORDER));
    for (int row = 0; row < HEIGHT; ++row)
    {
        for (int x = 0; x < WIDTH; ++x)
        {
            const auto EXPECTED = row >= HEIGHT / 3 && row < HEIGHT * 2 / 3
                ? Expected(MODE, x, HEIGHT - 1 - row, SOURCE) : UNTOUCHED;
            ASSERT_EQ(destination[row * WIDTH + x], EXPECTED) << "x=" << x << " row=" << row;
        }
    }
    ASSERT_TRUE(screen_scale::ApplyBand(MODE, SOURCE, destination, 192, 288, ORDER));
    ASSERT_TRUE(screen_scale::ApplyBand(MODE, SOURCE, destination, 0, 96, ORDER));
    for (int row = 0; row < HEIGHT; ++row)
    {
        for (int x = 0; x < WIDTH; ++x)
        {
            ASSERT_EQ(destination[row * WIDTH + x], Expected(MODE, x, HEIGHT - 1 - row, SOURCE))
                << "x=" << x << " row=" << row;
        }
    }
}
INSTANTIATE_TEST_SUITE_P(AllModes,ScalePixels,testing::Range(0,8));
TEST(ScaleEdges, InvalidModesUseDefaultDimensionsAndPixels) {
    const auto SOURCE=Source(); const auto INFO=screen_scale::GetMode(1); std::vector<uint32_t> expected(INFO.width*INFO.height),actual(expected.size());
    ASSERT_TRUE(screen_scale::Apply(1,SOURCE,expected));
    for(int mode : {-1,8,INT_MIN,INT_MAX}) {
        EXPECT_EQ(INFO.width,screen_scale::GetMode(mode).width); EXPECT_EQ(INFO.height,screen_scale::GetMode(mode).height);
        ASSERT_TRUE(screen_scale::Apply(mode,SOURCE,actual)); EXPECT_EQ(expected,actual);
    }
}
TEST(ScaleEdges, AllChannelPairsPreserveLegacyRoundingWithoutCrossChannelCarry) {
    std::vector<uint32_t> source(640*288),output(640*432);
    for(int shift : {0,8,16}) {
        for (int a = 0; a < 256; ++a)
        {
            for (int b = 0; b < 256; ++b)
            {
                const int N = a * 256 + b, X = N % 640, Y = N / 640;
                source[((287 - (Y * 2)) * 640) + X] = static_cast<uint32_t>(a) << shift;
                source[((286 - (Y * 2)) * 640) + X] = static_cast<uint32_t>(b) << shift;
            }
        }
        ASSERT_TRUE(screen_scale::Apply(1,source,output));
        for (int a = 0; a < 256; ++a)
        {
            for (int b = 0; b < 256; ++b)
            {
                const int N = a * 256 + b, X = N % 640, Y = N / 640;
                EXPECT_EQ(static_cast<uint32_t>(shift == 0 ? (a + b) / 2 : a / 2 + b / 2) << shift, output[(Y * 3 + 1) * 640 + X]);
            }
        }
        std::fill(source.begin(),source.end(),0);
    }
}
