/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_UTIL_SCREENSHOTFORMAT_H_INCLUDED
#define UKNCBTL_EMULATOR_UTIL_SCREENSHOTFORMAT_H_INCLUDED

#include <filesystem>

namespace screenshot_format
{
enum class Format { png, bmp };

// A case-insensitive .bmp suffix selects BMP; all other paths select PNG.
[[nodiscard]] Format FromPath(const std::filesystem::path& path) noexcept;
}

#endif // UKNCBTL_EMULATOR_UTIL_SCREENSHOTFORMAT_H_INCLUDED
