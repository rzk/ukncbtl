/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "ScreenshotImage.h"
#include "VideoDecoder.h"
#include "util/ScreenScale.h"
#include <algorithm>
#include <limits>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

std::optional<screenshot_image::Image> screenshot_image::Prepare(std::span<const std::uint32_t> source, int mode)
{
    if (source.size() < static_cast<std::size_t>(video::Width) * video::Height)
    {
        return std::nullopt;
    }
    const auto& dimensions = screen_scale::GetMode(mode);
    Image image{.width = dimensions.width, .height = dimensions.height, .pixels = std::vector<std::uint32_t>(static_cast<std::size_t>(dimensions.width) * dimensions.height)};
    if (!screen_scale::Apply(mode, source, image.pixels))
    {
        return std::nullopt;
    }
    return image;
}

bool screenshot_image::CopyTopDown(const Image& image, std::span<std::byte> output, std::size_t pitch)
{
    if (image.width <= 0 || image.height <= 0)
    {
        return false;
    }
    const auto COUNT = static_cast<std::uint64_t>(image.width) * static_cast<std::uint64_t>(image.height);
    if (COUNT > image.pixels.size() || COUNT > std::numeric_limits<std::uint32_t>::max() / 4 ||
        COUNT * 4 > output.size())
    {
        return false;
    }

    const auto WIDTH = static_cast<std::size_t>(image.width);
    const auto STRIDE = WIDTH * sizeof(std::uint32_t);
    if (pitch == 0)
    {
        pitch = STRIDE;
    }
    if (pitch < STRIDE || static_cast<std::size_t>(image.height - 1) > (output.size() - STRIDE) / pitch)
    {
        return false;
    }
    const auto PIXELS = std::span(image.pixels);
    for (int row = 0; row < image.height; ++row)
    {
        const auto SOURCE = static_cast<std::size_t>(image.height - row - 1) * WIDTH;
        std::ranges::copy(std::as_bytes(PIXELS.subspan(SOURCE, WIDTH)),
            output.subspan(static_cast<std::size_t>(row) * pitch, STRIDE).begin());
    }
    return true;
}
