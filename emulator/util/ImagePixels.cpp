/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "ImagePixels.h"
#include <cstddef>
#include <limits>
#include <cstdint>
#include <span>

bool image_pixels::ToTopDownBgr24(std::span<const std::uint32_t> input,
    std::span<std::uint8_t> output, int width, int height)
{
    if (width <= 0 || height <= 0)
    {
        return false;
    }
    const auto COUNT = static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height);
    if (COUNT > input.size() || COUNT > std::numeric_limits<std::uint32_t>::max() / 4 ||
        COUNT * 3 > output.size())
    {
        return false;
    }
    const auto ROW_WIDTH = static_cast<std::size_t>(width);
    for (int y = 0; y < height; ++y)
    {
        const auto SOURCE = static_cast<std::size_t>(height - y - 1) * ROW_WIDTH;
        const auto DESTINATION = static_cast<std::size_t>(y) * ROW_WIDTH * 3;
        for (std::size_t x = 0; x < ROW_WIDTH; ++x)
        {
            const auto PIXEL = input[SOURCE + x];
            output[DESTINATION + (x * 3)] = static_cast<std::uint8_t>(PIXEL);
            output[DESTINATION + (x * 3) + 1] = static_cast<std::uint8_t>(PIXEL >> 8);
            output[DESTINATION + (x * 3) + 2] = static_cast<std::uint8_t>(PIXEL >> 16);
        }
    }
    return true;
}
