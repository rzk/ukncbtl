/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "AsyncDiskImage.h"

#include <utility>

bool disk_image::AsyncCreate::Start(std::filesystem::path path, int tracks)
{
    if (path.empty())
    {
        return false;
    }
    return result_.Start(std::move(path), [tracks](const auto& destination) {
        return disk_image::CreatePortable(destination, tracks);
    }, std::unexpected(FileError::unexpected_failure));
}
