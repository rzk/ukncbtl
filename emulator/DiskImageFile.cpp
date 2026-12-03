/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "DiskImageFile.h"
#include "util/Profiler.h"
#include "DiskImageData.h"
#include "util/StagedFile.h"
#include <cstdint>
#include <fstream>
#include <vector>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <ios>
#include <span>

namespace
{
class StreamFileWriter final : public disk_image::FileWriter
{
public:
    bool Open(const std::filesystem::path& path) override
    {
        file_.open(path, std::ios::binary | std::ios::trunc);
        return static_cast<bool>(file_);
    }
    std::size_t Write(std::span<const std::uint8_t> bytes) override
    {
        file_.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        file_.flush();
        return file_ ? bytes.size() : 0;
    }
    bool Close() override
    {
        file_.close();
        return static_cast<bool>(file_);
    }
private:
    std::ofstream file_;
};
}

std::expected<void, disk_image::FileError> disk_image::CreatePortable(const std::filesystem::path& path, int tracks)
{
    UKNC_PROFILE_SCOPE("Create disk image");
    if (path.empty() || (Size(tracks) == 0U))
    {
        return std::unexpected(FileError::invalid_argument);
    }
    auto staged = staged_file::File::Create(path);
    if (!staged)
    {
        return std::unexpected(FileError::open_failed);
    }
    StreamFileWriter writer;
    const auto RESULT = CreatePortable(staged->Path(), tracks, writer);
    if (!RESULT)
    {
        return RESULT;
    }
    if (!staged->Commit())
    {
        return std::unexpected(FileError::replace_failed);
    }
    return {};
}

std::expected<void, disk_image::FileError> disk_image::CreatePortable(
    const std::filesystem::path& path, int tracks, FileWriter& writer)
{
    const auto SIZE = Size(tracks);
    if (path.empty() || (SIZE == 0U))
    {
        return std::unexpected(FileError::invalid_argument);
    }
    std::vector<std::uint8_t> image(SIZE);
    if (!Build(tracks, image))
    {
        return std::unexpected(FileError::invalid_argument);
    }
    UKNC_PROFILE_SCOPE("Write disk image");
    if (!writer.Open(path))
    {
        return std::unexpected(FileError::open_failed);
    }
    const auto WRITTEN = writer.Write(image);
    const auto CLOSED = writer.Close();
    if (WRITTEN != image.size())
    {
        return std::unexpected(FileError::write_failed);
    }
    if (!CLOSED)
    {
        return std::unexpected(FileError::close_failed);
    }
    return {};
}
