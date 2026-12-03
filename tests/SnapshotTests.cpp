/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Snapshot.h"
#include "InstructionHistory.h"
#include "emubase/Emubase.h"
#include "TestHelpers.h"
#include "util/LittleEndian.h"
#include <gtest/gtest.h>
#include <array>
#include <cstdlib>
#include <memory>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <span>
#include <system_error>


namespace {
class SnapshotTests : public testing::Test
{
protected:
    TempFile file{L".uknc"};
    std::unique_ptr<CMotherboard> board;
    InstructionHistory history;
    uint32_t uptime = 123;
    int stops = 0;

    void SetUp() override
    {
        board = std::make_unique<CMotherboard>();
        board->Reset();
        board->GetCPU()->SetReg(0, 012345);
        board->GetPPU()->SetReg(1, 065432);
        for (int plane = 0; plane < 3; ++plane)
        {
            for (uint32_t address = 0; address < 65536; ++address)
            {
                board->SetRAMByte(plane, static_cast<uint16_t>(address),
                    static_cast<uint8_t>((address * 17) + plane));
            }
        }
        history.RecordInstruction(true, 01000, {1, 2, 3}, 0400);
        history.RecordInterrupt(false, 02000, 0004, 03000, 0417);
    }

    void TearDown() override
    {
        board.reset();
    }

    std::vector<uint8_t> State()
    {
        std::vector<uint8_t> bytes(UKNCIMAGE_SIZE, 0);
        board->SaveToImage(std::span<uint8_t, UKNCIMAGE_SIZE>{bytes});
        return bytes;
    }

    bool Load(const std::filesystem::path& filename)
    {
        return snapshot::Load(filename, *board, uptime, history, [&] { ++stops; });
    }

    void ExpectRejected(const std::filesystem::path& filename)
    {
        const auto BEFORE = State();
        const auto OLD_UPTIME = uptime;
        EXPECT_FALSE(Load(filename));
        EXPECT_EQ(stops, 0);
        EXPECT_EQ(uptime, OLD_UPTIME);
        EXPECT_EQ(State(), BEFORE);
        ASSERT_EQ(history.Length(true), 1);
        ASSERT_EQ(history.Length(false), 1);
        EXPECT_EQ(history.Get(true, 0).pc, 01000);
        EXPECT_EQ(history.Get(true, 0).words, (std::array<uint16_t, 3>{1, 2, 3}));
        EXPECT_EQ(history.Get(false, 0).words, (std::array<uint16_t, 3>{0004, 03000, 0417}));
    }
};

TEST_F(SnapshotTests, SavesExpectedHeaderAndExactFileSize)
{
    const auto BEFORE = State();
    ASSERT_TRUE(snapshot::Save(file.Path(), *board, 0x78563412));
    const auto BYTES = file.Read();
    ASSERT_EQ(BYTES.size(), UKNCIMAGE_SIZE);
    const std::array<uint8_t, 12> PREFIX{'U','K','N','C','B','T','L','!',1,0,1,0};
    EXPECT_TRUE(std::equal(PREFIX.begin(), PREFIX.end(), BYTES.begin()));
    EXPECT_EQ(little_endian::read<uint32_t>(std::span{BYTES}.subspan<12, 4>()), UKNCIMAGE_SIZE);
    EXPECT_EQ(BYTES[16], 0x12);
    EXPECT_EQ(BYTES[19], 0x78);
    for (size_t i = 20; i < 32; ++i)
    {
        EXPECT_EQ(BYTES[i], 0);
    }
    EXPECT_EQ(State(), BEFORE);
    EXPECT_EQ(history.Length(true), 1);
}

TEST_F(SnapshotTests, ValidLoadRestoresBoardAndUptimeAndClearsBothHistories)
{
    const auto SAVED = State();
    ASSERT_TRUE(snapshot::Save(file.Path(), *board, UINT32_MAX));
    board->GetCPU()->SetReg(0, 0);
    board->GetPPU()->SetReg(1, 0);
    board->SetRAMWord(0, 0, 0);
    board->SetRAMWord(1, 65534, 0);
    board->SetRAMWord(2, 32768, 0);
    EXPECT_TRUE(Load(file.Path()));
    EXPECT_EQ(stops, 1);
    EXPECT_EQ(uptime, UINT32_MAX);
    EXPECT_EQ(State(), SAVED);
    EXPECT_EQ(history.Length(true), 0);
    EXPECT_EQ(history.Length(false), 0);
}

TEST_F(SnapshotTests, StopRunsOnceBeforeStateIsRestored)
{
    ASSERT_TRUE(snapshot::Save(file.Path(), *board, 0));
    board->GetCPU()->SetReg(0, 07654);
    ASSERT_TRUE(snapshot::Load(file.Path(), *board, uptime, history, [&] {
        ++stops;
        EXPECT_EQ(board->GetCPU()->GetReg(0), 07654);
        EXPECT_EQ(uptime, 123U);
        EXPECT_EQ(history.Length(true), 1);
    }));
    EXPECT_EQ(stops, 1);
    EXPECT_EQ(board->GetCPU()->GetReg(0), 012345);
    EXPECT_EQ(uptime, 0U);
}

TEST_F(SnapshotTests, SaveLoadSaveProducesIdenticalFile)
{
    ASSERT_TRUE(snapshot::Save(file.Path(), *board, uptime));
    const auto ORIGINAL = file.Read();
    ASSERT_TRUE(Load(file.Path()));
    ASSERT_TRUE(snapshot::Save(file.Path(), *board, uptime));
    EXPECT_EQ(file.Read(), ORIGINAL);
}

TEST_F(SnapshotTests, EmptyAndMissingPathsAreRejectedWithoutStateChanges)
{
    ExpectRejected({});
    ExpectRejected(file.Path().parent_path() / "missing.uknc");
    EXPECT_FALSE(snapshot::Save(std::filesystem::path{}, *board, uptime));
}

TEST_F(SnapshotTests, FilesystemPathRoundTripsUnicodeFilename)
{
    auto unicode_path = std::filesystem::path(file.Path());
    unicode_path += u8"-\u0414\u0438\u0441\u043a-\u65e5\u672c.uknc";
    struct RemoveFile {
        std::filesystem::path path;
        ~RemoveFile() { std::error_code error; std::filesystem::remove(path, error); }
    } cleanup{unicode_path};
    const auto BEFORE = State();
    ASSERT_TRUE(snapshot::Save(unicode_path, *board, uptime));
    board->GetCPU()->SetReg(0, 0);
    ASSERT_TRUE(snapshot::Load(unicode_path, *board, uptime, history, [&] { ++stops; }));
    EXPECT_EQ(State(), BEFORE);
    EXPECT_EQ(stops, 1);
}

TEST_F(SnapshotTests, TrailingDataRemainsAcceptedForCompatibility)
{
    ASSERT_TRUE(snapshot::Save(file.Path(), *board, uptime));
    auto bytes = file.Read();
    bytes.insert(bytes.end(), {0xde, 0xad, 0xbe, 0xef});
    file.Write(bytes);
    EXPECT_TRUE(Load(file.Path()));
    EXPECT_EQ(stops, 1);
}

TEST_F(SnapshotTests, ReservedHeaderBytesAreIgnored)
{
    ASSERT_TRUE(snapshot::Save(file.Path(), *board, uptime));
    auto bytes = file.Read();
    std::fill(bytes.begin() + 20, bytes.begin() + 32, 0xff);
    file.Write(bytes);
    EXPECT_TRUE(Load(file.Path()));
}

class TruncatedSnapshots : public SnapshotTests, public testing::WithParamInterface<size_t> {};
TEST_P(TruncatedSnapshots, RejectsWithoutChangingState)
{
    ASSERT_TRUE(snapshot::Save(file.Path(), *board, uptime));
    auto bytes = file.Read();
    bytes.resize(GetParam());
    file.Write(bytes);
    ExpectRejected(file.Path());
}
INSTANTIATE_TEST_SUITE_P(FileLengths, TruncatedSnapshots,
    testing::Values(size_t{0}, size_t{1}, size_t{19}, size_t{20}, size_t{31}, size_t{32},
                    size_t{511}, size_t{512}, size_t{UKNCIMAGE_SIZE - 1}));

class InvalidSnapshotHeaders : public SnapshotTests, public testing::WithParamInterface<size_t> {};
TEST_P(InvalidSnapshotHeaders, RejectsWithoutChangingState)
{
    ASSERT_TRUE(snapshot::Save(file.Path(), *board, uptime));
    const auto ORIGINAL = file.Read();
    for (const uint32_t BAD : {0U, UINT32_MAX, 2U})
    {
        auto bytes = ORIGINAL;
        little_endian::write<uint32_t>(std::span<uint8_t, 4>{bytes.data() + GetParam(), 4}, BAD);
        file.Write(bytes);
        ExpectRejected(file.Path());
    }
}
INSTANTIATE_TEST_SUITE_P(HeaderOffsets, InvalidSnapshotHeaders,
    testing::Values(size_t{0}, size_t{4}, size_t{8}, size_t{12}));
}
