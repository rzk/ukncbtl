/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "AsyncScreenshot.h"
#include "util/SdlThreadCleanup.h"

#include <utility>

namespace
{
screenshot_file::AsyncSave::Result Write(const std::filesystem::path& path, const screenshot_image::Image& image)
{
    thread_local const SdlThreadCleanup cleanup;
    auto saved = screenshot_file::Save(path, image);
    if (!saved)
    {
        return std::unexpected(screenshot_file::AsyncSave::SaveError{std::move(saved.error())});
    }
    return {};
}
}

bool screenshot_file::AsyncSave::Start(std::filesystem::path path, screenshot_image::Image image)
{
    return result_.Start(std::move(path), [image = std::move(image)](const auto& destination) {
        return Write(destination, image);
    }, std::unexpected(SaveError{PreparationError::unexpected_failure}));
}

bool screenshot_file::AsyncSave::StartScaled(std::filesystem::path path, std::vector<std::uint32_t> pixels, int mode)
{
    return result_.Start(std::move(path), [pixels = std::move(pixels), mode](const auto& destination) -> Result {
        const auto image = screenshot_image::Prepare(pixels, mode);
        if (!image)
        {
            return std::unexpected(SaveError{PreparationError::invalid_pixels});
        }
        return Write(destination, *image);
    }, std::unexpected(SaveError{PreparationError::unexpected_failure}));
}
