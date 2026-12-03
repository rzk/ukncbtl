/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "VideoPalette.h"
#include <gtest/gtest.h>
#include <cstdint>
#include <span>

namespace
{
std::uint32_t Hash(std::span<const std::uint32_t, 128> palette)
{
    std::uint32_t hash = 2166136261U;
    for (const auto COLOR : palette)
    {
        hash = (hash ^ COLOR) * 16777619U;
    }
    return hash;
}
}

TEST(VideoPalette, MatchesLegacyPaletteChecksums)
{
    // Hashes are calculated from the original 128-entry Windows tables.
    EXPECT_EQ(Hash(video_palette::Get(video_palette::Mode::rgb)), 0x0068b145U);
    EXPECT_EQ(Hash(video_palette::Get(video_palette::Mode::grb)), 0xec00d945U);
    EXPECT_EQ(Hash(video_palette::Get(video_palette::Mode::gray)), 0x1395d0c5U);
}

TEST(VideoPalette, UsesExpectedChannelOrderAndDefaultsToRgb)
{
    const auto RGB = video_palette::Get(video_palette::Mode::rgb);
    const auto GRB = video_palette::Get(video_palette::Mode::grb);
    const auto GRAY = video_palette::Get(video_palette::Mode::gray);
    EXPECT_EQ(RGB[4], 0x800000U);
    EXPECT_EQ(GRB[4], 0x008000U);
    EXPECT_EQ(GRAY[7], 0xffffffU);
    EXPECT_EQ(GRAY[15], 0xffffffU);
    // This intentionally exercises the fallback for an unnamed Mode value.
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
    EXPECT_EQ(video_palette::Get(static_cast<video_palette::Mode>(99)).data(), RGB.data());
}
