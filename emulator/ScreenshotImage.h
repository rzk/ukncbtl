/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_SCREENSHOTIMAGE_H_INCLUDED
#define UKNCBTL_EMULATOR_SCREENSHOTIMAGE_H_INCLUDED

#include <cstdint>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace screenshot_image
{
struct Image
{
    int width;
    int height;
    std::vector<std::uint32_t> pixels;
};

// Scale a decoded screen using the same mode and pixel layout as ScreenScale.
// Invalid mode numbers select ScreenScale's default mode; short input fails.
[[nodiscard]] std::optional<Image> Prepare(std::span<const std::uint32_t> source, int mode);

// Copy bottom-up pixel rows into top-down native 32-bit rows. A zero pitch
// selects tightly packed rows. Keep the input and output in separate buffers.
// Invalid dimensions or short buffers leave output untouched.
[[nodiscard]] bool CopyTopDown(const Image& image, std::span<std::byte> output, std::size_t pitch = 0);
}

#endif // UKNCBTL_EMULATOR_SCREENSHOTIMAGE_H_INCLUDED
