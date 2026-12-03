/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "VideoPalette.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace
{
constexpr std::array<std::uint32_t, 128> MakeColor(bool swapRedGreen)
{
    std::array<std::uint32_t, 128> colors{};
    for (int brightness = 0; brightness < 8; ++brightness)
    {
        for (int color = 0; color < 16; ++color)
        {
            const int LEVEL = ((color & 8) != 0) ? 255 : 128;
            int red = ((color & 4) != 0) ? LEVEL - (((brightness & 4) != 0) ? 32 : 0) : 0;
            int green = ((color & 2) != 0) ? LEVEL - (((brightness & 2) != 0) ? 32 : 0) : 0;
            const int BLUE = ((color & 1) != 0) ? LEVEL - (((brightness & 1) != 0) ? 32 : 0) : 0;
            if (swapRedGreen) { const int TEMP = red; red = green; green = TEMP; }
            colors[(brightness * 16) + color] = static_cast<std::uint32_t>((red << 16) | (green << 8) | BLUE);
        }
    }
    return colors;
}

constexpr std::array<std::uint32_t, 128> MakeGray()
{
    constexpr std::array<std::uint32_t, 8> LEVELS{0, 36, 72, 108, 144, 180, 216, 255};
    std::array<std::uint32_t, 128> colors{};
    for (std::size_t i = 0; i < colors.size(); ++i)
    {
        colors[i] = LEVELS[i % LEVELS.size()] * 0x010101;
    }
    return colors;
}

constexpr auto rgb = MakeColor(false);
constexpr auto grb = MakeColor(true);
constexpr auto gray = MakeGray();
}

std::span<const std::uint32_t, 128> video_palette::Get(Mode mode)
{
    switch (mode)
    {
    case Mode::grb: return grb;
    case Mode::gray: return gray;
    default: return rgb;
    }
}
