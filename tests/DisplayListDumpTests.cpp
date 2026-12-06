/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "DisplayListDump.h"
#include "AsyncDebuggerExport.h"
#include "emubase/Emubase.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <streambuf>
#include <string>
#include <cstdint>
#include <ios>
#include <optional>
#include <ostream>
#include <system_error>
#include <utility>
#include <vector>

void DebugLog(const wchar_t* /*unused*/)
{
}

TEST(DisplayListDump, FormatsShortPaletteAndParameterTags)
{
    const video::DisplayTag SHORT_TAG{.address = 0000270, .kind = video::TagKind::Short, .tag1 = 0, .tag2 = 0, .pixels = 0012345, .link = 0014000};
    EXPECT_EQ(display_list_dump::FormatLine(0, SHORT_TAG), "   0  000270  ------ ------ 012345 014000  \n");
    const video::DisplayTag PALETTE{.address = 0001000, .kind = video::TagKind::Palette, .tag1 = 0012345, .tag2 = 0076543, .pixels = 0000200, .link = 0001006};
    EXPECT_EQ(display_list_dump::FormatLine(2, PALETTE), "   2  001000  012345 076543 000200 001006  palette; next: 4-word at 001000\n");
    const video::DisplayTag PARAMETERS{.address = 0001234, .kind = video::TagKind::Parameters, .tag1 = 1, .tag2 = 0x20, .pixels = 2, .link = 0002002};
    EXPECT_EQ(display_list_dump::FormatLine(19, PARAMETERS), "  19  001234  000001 000040 000002 002002  scale 4; next: 4-word at 002000\n");
}

namespace
{
class DisplayListDumpTest : public testing::Test
{
protected:
    std::unique_ptr<CMotherboard> board;
    std::filesystem::path directory, path;
    void SetUp() override
    {
        board = std::make_unique<CMotherboard>();
        board->SetRAMWord(0, 0000270, 0012345);
        board->SetRAMWord(0, 0000272, 0014000);
        const auto SUFFIX = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        directory = std::filesystem::temp_directory_path() / ("ukncbtl-display-list-" + SUFFIX);
        ASSERT_TRUE(std::filesystem::create_directory(directory));
        path = directory / std::filesystem::path(u8"\u65e5\u672c.txt");
    }
    void TearDown() override
    {
        board.reset();
        std::error_code error;
        std::filesystem::remove(path, error);
        std::filesystem::remove(directory, error);
    }
};

TEST_F(DisplayListDumpTest, WritesEveryLineFromTheBoard)
{
    std::ostringstream output;
    ASSERT_TRUE(display_list_dump::Write(output, *board));
    const auto TEXT = output.str();
    EXPECT_TRUE(TEXT.starts_with("line address  tag 1  tag 2  addr   next   \n   0  000270  ------ ------ 012345 014000  \n"));
    EXPECT_EQ(std::ranges::count(TEXT, '\n'), video::TotalLines + 1);
}

TEST_F(DisplayListDumpTest, ReportsStreamFailure)
{
    class FailingBuffer final : public std::streambuf
    {
        std::streamsize xsputn(const char* /*_Ptr*/, std::streamsize /*_Count*/) override
        {
            return 0;
        }
    } buffer;
    std::ostream output(&buffer);
    EXPECT_FALSE(display_list_dump::Write(output, *board));
}

TEST_F(DisplayListDumpTest, SavesToUnicodePathAndReportsOpenFailure)
{
    ASSERT_TRUE(display_list_dump::Save(path, *board));
    std::ifstream file(path);
    ASSERT_TRUE(file);
    const std::string ACTUAL{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    std::ostringstream expected;
    ASSERT_TRUE(display_list_dump::Write(expected, *board));
    EXPECT_EQ(ACTUAL, expected.str());
    file.close();
    const auto FAILED = display_list_dump::Save(directory / "missing" / "list.txt", *board);
    ASSERT_FALSE(FAILED);
    EXPECT_EQ(FAILED.error(), display_list_dump::FileError::open_failed);
}

TEST_F(DisplayListDumpTest, AsyncDisplayExportOwnsCapturedTags)
{
    std::ostringstream expected;
    ASSERT_TRUE(display_list_dump::Write(expected, *board));
    auto snapshot = std::make_unique<video::MemorySnapshot>();
    video::CaptureMemory(*board, *snapshot);
    std::ostringstream from_snapshot;
    ASSERT_TRUE(display_list_dump::Write(from_snapshot, *snapshot));
    EXPECT_EQ(from_snapshot.str(), expected.str());
    auto tags = std::make_unique<const video::DisplayList>(video::CaptureDisplayList(*board));
    debugger_export::AsyncSave save;
    ASSERT_TRUE(save.Start(path, std::move(tags)));
    EXPECT_TRUE(save.Pending());
    EXPECT_EQ(save.Path(), path);
    EXPECT_FALSE(save.Start(path, std::string("replacement")));
    board->SetRAMWord(0, 0000270, 0);
    EXPECT_EQ(save.Finish(), std::optional<bool>(true));
    EXPECT_FALSE(save.Pending());
    std::ifstream file(path);
    const std::string ACTUAL{std::istreambuf_iterator<char>(file), {}};
    EXPECT_EQ(ACTUAL, expected.str());
}

TEST_F(DisplayListDumpTest, AsyncMemoryAndConsoleExportsAndFailureRecovery)
{
    debugger_export::AsyncSave save;
    std::vector<std::uint16_t> words{012345, 067012};
    ASSERT_TRUE(save.Start(path, words));
    words[0] = 0;
    EXPECT_EQ(save.Finish(), std::optional<bool>(true));
    std::ifstream memory(path, std::ios::binary);
    const std::string BYTES{std::istreambuf_iterator<char>(memory), {}};
    EXPECT_EQ(BYTES, std::string("\xe5\x14\x0a\x6e", 4));
    memory.close();
    ASSERT_TRUE(save.Start(directory / "missing" / "log.txt", std::string("log")));
    EXPECT_EQ(save.Finish(), std::optional<bool>(false));
    ASSERT_TRUE(save.Start(path, std::string("console\n")));
    EXPECT_EQ(save.Finish(), std::optional<bool>(true));
    std::ifstream log(path, std::ios::binary);
    const std::string TEXT{std::istreambuf_iterator<char>(log), {}};
    EXPECT_EQ(TEXT, "console\n");
}

TEST_F(DisplayListDumpTest, AsyncExportDestructorWaitsForWriter)
{
    { debugger_export::AsyncSave save; ASSERT_TRUE(save.Start(path, std::string("complete"))); }
    std::ifstream file(path, std::ios::binary);
    const std::string TEXT{std::istreambuf_iterator<char>(file), {}};
    EXPECT_EQ(TEXT, "complete");
}
}
