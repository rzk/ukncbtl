/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "ScreenshotFile.h"
#include "util/Profiler.h"
#include "util/ScreenshotFormat.h"
#include <expected>
#include <filesystem>

std::filesystem::path screenshot_file::WithDefaultExtension(std::filesystem::path path,
    screenshot_format::Format format)
{
    const auto NAME = path.filename().native();
    const auto IS_PNG_NAME = NAME.size() == 4 && NAME[0] == '.' &&
        (NAME[1] == 'p' || NAME[1] == 'P') && (NAME[2] == 'n' || NAME[2] == 'N') &&
        (NAME[3] == 'g' || NAME[3] == 'G');
    if (!path.empty() && path.has_filename() && !path.has_extension() &&
        !IS_PNG_NAME && screenshot_format::FromPath(path) != screenshot_format::Format::bmp)
    {
        path += format == screenshot_format::Format::bmp ? ".bmp" : ".png";
    }
    return path;
}

std::expected<void, screenshot_file::Error> screenshot_file::Save(
    const std::filesystem::path& path, const screenshot_image::Image& image)
{
    UKNC_PROFILE_SCOPE("Save screenshot");
    auto staged = staged_file::File::Create(path);
    if (!staged)
    {
        return std::unexpected(Error{staged.error()});
    }
    if (screenshot_format::FromPath(path) == screenshot_format::Format::bmp)
    {
        const auto RESULT = bmp_file::Save(staged->Path(), image.pixels, image.width, image.height);
        if (!RESULT)
        {
            return std::unexpected(Error{RESULT.error()});
        }
    }
    else
    {
        const auto RESULT = png_file::Save(staged->Path(), image.pixels, image.width, image.height);
        if (!RESULT)
        {
            return std::unexpected(Error{RESULT.error()});
        }
    }
    if (const auto RESULT = staged->Commit(); !RESULT)
    {
        return std::unexpected(Error{RESULT.error()});
    }
    return {};
}
