/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "DiskImageData.h"
#include "DiskImageFile.h"
#include "AsyncDiskImage.h"
#include <gtest/gtest.h>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>
#include <cstddef>
#include <ios>
#include <optional>
#include <span>
#include <string>
#include <system_error>

namespace
{
class PortableDiskImageFile : public testing::Test
{
protected:
    std::filesystem::path directory, path;
    void SetUp() override
    {
        const auto SUFFIX = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        directory = std::filesystem::temp_directory_path() / ("ukncbtl-disk-image-" + SUFFIX);
        ASSERT_TRUE(std::filesystem::create_directory(directory));
        path = directory / std::filesystem::path(u8"\u65e5\u672c.dsk");
    }
    void TearDown() override
    {
        std::error_code error;
        std::filesystem::remove(path, error);
        std::filesystem::remove(directory, error);
    }
    std::vector<std::uint8_t> Read()
    {
        std::ifstream file(path, std::ios::binary);
        EXPECT_TRUE(file);
        return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    }
};

TEST_F(PortableDiskImageFile, WritesExactImagesAtUnicodePathAndTruncatesOnOverwrite)
{
    for (const auto TRACKS : {80, 40, 80})
    {
        ASSERT_TRUE(disk_image::CreatePortable(path, TRACKS));
        std::vector<std::uint8_t> expected(disk_image::Size(TRACKS));
        ASSERT_TRUE(disk_image::Build(TRACKS, expected));
        EXPECT_EQ(Read(), expected);
    }
}

TEST_F(PortableDiskImageFile, AsyncCreateReservesPathAndFinishesWithExactImage)
{
    disk_image::AsyncCreate create;
    EXPECT_FALSE(create.Start({}, 80));
    ASSERT_TRUE(create.Start(path, 80));
    EXPECT_TRUE(create.Pending());
    EXPECT_EQ(create.Path(), path);
    EXPECT_FALSE(create.Start(path, 40));
    EXPECT_EQ(create.Finish(), disk_image::AsyncCreate::Result{});
    EXPECT_FALSE(create.Pending());
    EXPECT_TRUE(create.Path().empty());
    std::vector<std::uint8_t> expected(disk_image::Size(80));
    ASSERT_TRUE(disk_image::Build(80, expected));
    EXPECT_EQ(Read(), expected);
}

TEST_F(PortableDiskImageFile, AsyncCreateFailurePreservesFileAndAllowsRetry)
{
    ASSERT_TRUE(disk_image::CreatePortable(path, 40));
    const auto BEFORE = Read();
    disk_image::AsyncCreate create;
    ASSERT_TRUE(create.Start(path, 41));
    EXPECT_EQ(create.Finish(), disk_image::AsyncCreate::Result{std::unexpected(disk_image::FileError::invalid_argument)});
    EXPECT_EQ(Read(), BEFORE);
    ASSERT_TRUE(create.Start(directory / "missing" / "disk.dsk", 80));
    EXPECT_EQ(create.Finish(), disk_image::AsyncCreate::Result{std::unexpected(disk_image::FileError::open_failed)});
    ASSERT_TRUE(create.Start(path, 80));
    EXPECT_EQ(create.Finish(), disk_image::AsyncCreate::Result{});
    EXPECT_EQ(Read().size(), disk_image::Size(80));
}

TEST_F(PortableDiskImageFile, AsyncCreateDestructorCompletesOutstandingWrite)
{
    { disk_image::AsyncCreate create; ASSERT_TRUE(create.Start(path, 40)); }
    EXPECT_EQ(Read().size(), disk_image::Size(40));
}

TEST_F(PortableDiskImageFile, InvalidArgumentsDoNotAlterExistingFile)
{
    ASSERT_TRUE(disk_image::CreatePortable(path, 40));
    const auto BEFORE = Read();
    for (const auto TRACKS : {-1, 0, 39, 41, 81})
    {
        const auto RESULT = disk_image::CreatePortable(path, TRACKS);
        ASSERT_FALSE(RESULT);
        EXPECT_EQ(RESULT.error(), disk_image::FileError::invalid_argument);
    }
    const auto EMPTY = disk_image::CreatePortable({}, 40);
    ASSERT_FALSE(EMPTY);
    EXPECT_EQ(EMPTY.error(), disk_image::FileError::invalid_argument);
    EXPECT_EQ(Read(), BEFORE);
}

TEST_F(PortableDiskImageFile, InvalidDestinationReportsOpenFailure)
{
    const auto RESULT = disk_image::CreatePortable(directory / "missing" / "image.dsk", 40);
    ASSERT_FALSE(RESULT);
    EXPECT_EQ(RESULT.error(), disk_image::FileError::open_failed);
    EXPECT_FALSE(std::filesystem::exists(path));
}

TEST_F(PortableDiskImageFile, FailedReplacementPreservesExistingDirectory)
{
    const auto OCCUPIED = directory / "occupied";
    ASSERT_TRUE(std::filesystem::create_directory(OCCUPIED));
    { std::ofstream file(OCCUPIED / "keep"); file << "safe"; }
    const auto RESULT = disk_image::CreatePortable(OCCUPIED, 40);
    ASSERT_FALSE(RESULT);
    EXPECT_EQ(RESULT.error(), disk_image::FileError::replace_failed);
    EXPECT_TRUE(std::filesystem::exists(OCCUPIED / "keep"));
    std::error_code error;
    std::filesystem::remove(OCCUPIED / "keep", error);
    std::filesystem::remove(OCCUPIED, error);
}

class FakeWriter final : public disk_image::FileWriter
{
public:
    bool openSucceeds = true, closeSucceeds = true, shortWrite = false;
    int opens = 0, writes = 0, closes = 0;
    std::filesystem::path openedPath;
    std::vector<std::uint8_t> bytes;

    bool Open(const std::filesystem::path& path) override
    {
        ++opens;
        openedPath = path;
        return openSucceeds;
    }
    std::size_t Write(std::span<const std::uint8_t> data) override
    {
        ++writes;
        bytes.assign(data.begin(), data.end());
        return data.size() - (shortWrite ? 1 : 0);
    }
    bool Close() override { ++closes; return closeSucceeds; }
};

TEST(PortableDiskImageErrors, InvalidArgumentsDoNotOpenWriter)
{
    FakeWriter writer;
    const auto EMPTY = disk_image::CreatePortable({}, 40, writer);
    const auto INVALID = disk_image::CreatePortable("disk.dsk", 41, writer);
    ASSERT_FALSE(EMPTY);
    ASSERT_FALSE(INVALID);
    EXPECT_EQ(EMPTY.error(), disk_image::FileError::invalid_argument);
    EXPECT_EQ(INVALID.error(), disk_image::FileError::invalid_argument);
    EXPECT_EQ(writer.opens, 0);
}

TEST(PortableDiskImageErrors, OpenFailureDoesNotWriteOrClose)
{
    FakeWriter writer;
    writer.openSucceeds = false;
    const auto RESULT = disk_image::CreatePortable("disk.dsk", 40, writer);
    ASSERT_FALSE(RESULT);
    EXPECT_EQ(RESULT.error(), disk_image::FileError::open_failed);
    EXPECT_EQ(writer.opens, 1);
    EXPECT_EQ(writer.writes, 0);
    EXPECT_EQ(writer.closes, 0);
}

TEST(PortableDiskImageErrors, ShortWriteClosesAndTakesPrecedenceOverCloseFailure)
{
    FakeWriter writer;
    writer.shortWrite = true;
    writer.closeSucceeds = false;
    const auto RESULT = disk_image::CreatePortable("disk.dsk", 40, writer);
    ASSERT_FALSE(RESULT);
    EXPECT_EQ(RESULT.error(), disk_image::FileError::write_failed);
    EXPECT_EQ(writer.writes, 1);
    EXPECT_EQ(writer.closes, 1);
}

TEST(PortableDiskImageErrors, CloseFailureIsReported)
{
    FakeWriter writer;
    writer.closeSucceeds = false;
    const auto RESULT = disk_image::CreatePortable("disk.dsk", 80, writer);
    ASSERT_FALSE(RESULT);
    EXPECT_EQ(RESULT.error(), disk_image::FileError::close_failed);
    EXPECT_EQ(writer.writes, 1);
    EXPECT_EQ(writer.closes, 1);
}

TEST(PortableDiskImageErrors, SuccessfulWriteReceivesTheCompleteImage)
{
    FakeWriter writer;
    ASSERT_TRUE(disk_image::CreatePortable("disk.dsk", 80, writer));
    std::vector<std::uint8_t> expected(disk_image::Size(80));
    ASSERT_TRUE(disk_image::Build(80, expected));
    EXPECT_EQ(writer.openedPath, std::filesystem::path("disk.dsk"));
    EXPECT_EQ(writer.bytes, expected);
    EXPECT_EQ(writer.opens, 1);
    EXPECT_EQ(writer.writes, 1);
    EXPECT_EQ(writer.closes, 1);
}
}
