/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "ScreenshotFormat.h"
#include <string_view>
#include <filesystem>

screenshot_format::Format screenshot_format::FromPath(const std::filesystem::path& path) noexcept
{
    using Char = std::filesystem::path::value_type;
    const std::basic_string_view<Char> NAME(path.native());
    if (NAME.size() < 4)
    {
        return Format::png;
    }
    const auto SUFFIX = NAME.substr(NAME.size() - 4);
    const auto IS_LETTER = [](Char value, char lower) {
        return value == static_cast<Char>(lower) || value == static_cast<Char>(lower - 'a' + 'A');
    };
    return SUFFIX[0] == static_cast<Char>('.') && IS_LETTER(SUFFIX[1], 'b') &&
        IS_LETTER(SUFFIX[2], 'm') && IS_LETTER(SUFFIX[3], 'p') ? Format::bmp : Format::png;
}
