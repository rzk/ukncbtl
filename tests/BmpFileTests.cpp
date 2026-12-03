/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "util/BmpFile.h"
#include "util/LittleEndian.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <climits>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <streambuf>
#include <string>
#include <vector>
#include <ios>
#include <ostream>
#include <system_error>
#include <utility>

namespace
{
const std::array<std::uint32_t, 4> pixels{0x00ff0000, 0x0000ff00, 0x000000ff, 0x00ffffff};

TEST(BmpFile, WritesExpectedHeaderBottomUpPixelsAndPadding)
{
    std::ostringstream output(std::ios::binary);
    ASSERT_TRUE(bmp_file::Write(output, pixels, 2, 2));
    const auto ENCODED = output.str();
    ASSERT_EQ(ENCODED.size(), 70U);
    const auto BYTES = std::span{reinterpret_cast<const std::uint8_t*>(ENCODED.data()), ENCODED.size()};
    EXPECT_EQ(ENCODED.substr(0, 2), "BM");
    EXPECT_EQ(little_endian::read<std::uint32_t>(BYTES.subspan<2, 4>()), 70U);
    EXPECT_EQ(little_endian::read<std::uint32_t>(BYTES.subspan<10, 4>()), 54U);
    EXPECT_EQ(little_endian::read<std::uint32_t>(BYTES.subspan<14, 4>()), 40U);
    EXPECT_EQ(little_endian::read<std::uint32_t>(BYTES.subspan<18, 4>()), 2U);
    EXPECT_EQ(little_endian::read<std::uint32_t>(BYTES.subspan<22, 4>()), 2U);
    EXPECT_EQ(little_endian::read<std::uint16_t>(BYTES.subspan<26, 2>()), 1U);
    EXPECT_EQ(little_endian::read<std::uint16_t>(BYTES.subspan<28, 2>()), 24U);
    EXPECT_EQ(little_endian::read<std::uint32_t>(BYTES.subspan<34, 4>()), 16U);
    const std::array<std::uint8_t, 16> EXPECTED{0,0,0xff, 0,0xff,0, 0,0, 0xff,0,0, 0xff,0xff,0xff, 0,0};
    EXPECT_TRUE(std::equal(EXPECTED.begin(), EXPECTED.end(), BYTES.begin() + 54));
}

TEST(BmpFile, RejectsInvalidDimensionsWithoutWriting)
{
    for (const auto [WIDTH, HEIGHT] : {std::pair{0, 2}, std::pair{2, 0}, std::pair{-1, 2},
                                    std::pair{3, 2}, std::pair{INT_MAX, INT_MAX}})
    {
        std::ostringstream output;
        output << "existing";
        EXPECT_FALSE(bmp_file::Write(output, pixels, WIDTH, HEIGHT));
        EXPECT_EQ(output.str(), "existing");
    }
}

TEST(BmpFile, ReportsShortStreamWrites)
{
    class ShortBuffer final : public std::streambuf
    {
        std::streamsize xsputn(const char* /*_Ptr*/, std::streamsize size) override
        {
            return size - 1;
        }
    } buffer;
    std::ostream output(&buffer);
    EXPECT_FALSE(bmp_file::Write(output, pixels, 2, 2));
}

class BmpFileTest : public testing::Test
{
protected:
    std::filesystem::path directory, path;
    void SetUp() override
    {
        const auto SUFFIX = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        directory = std::filesystem::temp_directory_path() / ("ukncbtl-bmp-" + SUFFIX);
        ASSERT_TRUE(std::filesystem::create_directory(directory));
        path = directory / std::filesystem::path(u8"\u65e5\u672c.bmp");
    }
    void TearDown() override
    {
        std::error_code error;
        std::filesystem::remove(path, error);
        std::filesystem::remove(directory, error);
    }
    std::string Read()
    {
        std::ifstream file(path, std::ios::binary);
        EXPECT_TRUE(file);
        return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    }
};

TEST_F(BmpFileTest, SavesAtUnicodePathAndInvalidInputPreservesExistingFile)
{
    ASSERT_TRUE(bmp_file::Save(path, pixels, 2, 2));
    std::ostringstream expected(std::ios::binary);
    ASSERT_TRUE(bmp_file::Write(expected, pixels, 2, 2));
    EXPECT_EQ(Read(), expected.str());
    const auto INVALID = bmp_file::Save(path, std::span{pixels}.first(3), 2, 2);
    ASSERT_FALSE(INVALID);
    EXPECT_EQ(INVALID.error(), bmp_file::Error::invalid_input);
    EXPECT_EQ(Read(), expected.str());
    const auto MISSING = bmp_file::Save(directory / "missing" / "image.bmp", pixels, 2, 2);
    ASSERT_FALSE(MISSING);
    EXPECT_EQ(MISSING.error(), bmp_file::Error::open_failed);
}
}
