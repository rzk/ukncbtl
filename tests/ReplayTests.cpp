/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Replay.h"
#include "PreviewRoms.h"
#include "emubase/Board.h"
#include <gtest/gtest.h>
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <string>
#include <system_error>

namespace
{
class ReplayTest : public testing::Test
{
protected:
    void SetUp() override
    {
        const auto suffix = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        directory = std::filesystem::temp_directory_path() / ("ukncbtl-replay-" + suffix);
        ASSERT_TRUE(std::filesystem::create_directory(directory));
        path = directory / std::filesystem::path(u8"recording-日本.ukr");
    }

    void TearDown() override
    {
        replay::testing::FailFrameWrites(false);
        std::error_code error;
        std::filesystem::remove(path, error);
        std::filesystem::remove(directory, error);
    }

    void RecordEmptyFrames(unsigned count)
    {
        CMotherboard board;
        const preview_roms::Roms roms(board);
        replay::ConfigureBoard(board);
        auto recorder = replay::Recorder::Start(path, board);
        ASSERT_TRUE(recorder);
        for (unsigned frame = 0; frame < count; ++frame)
        {
            ASSERT_TRUE(board.SystemFrame());
            ASSERT_TRUE(recorder->CompleteFrame(board));
        }
        ASSERT_TRUE(recorder->Finish());
    }

    std::filesystem::path directory, path;
};

TEST_F(ReplayTest, OrderedKeyboardAndMouseFramesReplayTwice)
{
    CMotherboard board;
    const preview_roms::Roms roms(board);
    replay::ConfigureBoard(board);
    auto recorder = replay::Recorder::Start(path, board);
    ASSERT_TRUE(recorder);
    const auto deliver = [&](replay::Input input) {
        replay::ApplyInput(board, input);
        recorder->RecordInput(input);
    };

    deliver(replay::KeyTransition{072, true});
    deliver(mouse_input::Sample{-17, 9, true, false});
    ASSERT_TRUE(board.SystemFrame());
    ASSERT_TRUE(recorder->CompleteFrame(board));
    deliver(mouse_input::Sample{8, -3, false, true});
    deliver(replay::KeyTransition{072, false});
    ASSERT_TRUE(board.SystemFrame());
    ASSERT_TRUE(recorder->CompleteFrame(board));
    deliver(replay::KeyTransition{072, true}); // No third frame was completed.
    ASSERT_TRUE(recorder->Finish());

    for (int run = 0; run < 2; ++run)
    {
        const auto verified = replay::Verify(path);
        ASSERT_TRUE(verified);
        EXPECT_EQ(*verified, 2U);
    }
}

TEST_F(ReplayTest, ReportsFirstDivergentFrameWithProcessorAddresses)
{
    ASSERT_NO_FATAL_FAILURE(RecordEmptyFrames(3));
    constexpr std::streamoff header_size = 16;
    constexpr std::streamoff empty_frame_size = 30;
    constexpr std::streamoff input_count_size = 2;
    const auto offset = header_size + empty_frame_size + input_count_size;
    std::fstream file(path, std::ios::in | std::ios::out | std::ios::binary);
    file.seekg(offset);
    const auto byte = file.get();
    ASSERT_NE(byte, std::char_traits<char>::eof());
    file.seekp(offset);
    file.put(static_cast<char>(byte ^ 1));
    file.close();
    ASSERT_TRUE(file);

    const auto result = replay::Verify(path);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().error, replay::Error::diverged);
    EXPECT_EQ(result.error().frame, 2U);
    const auto& difference = result.error().divergence;
    ASSERT_TRUE(difference);
    EXPECT_NE(difference->expected.cpu, difference->actual.cpu);
    EXPECT_EQ(difference->expected.cpuPc, difference->actual.cpuPc);
    EXPECT_EQ(difference->expected.ppuPc, difference->actual.ppuPc);
}

TEST_F(ReplayTest, RejectsReplayWithADifferentRom)
{
    CMotherboard board;
    const std::array<std::uint8_t, 32768> rom{};
    board.LoadROM(rom);
    auto recorder = replay::Recorder::Start(path, board);
    ASSERT_TRUE(recorder);
    ASSERT_TRUE(recorder->Finish());
    const auto result = replay::Verify(path);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().error, replay::Error::rom);
    EXPECT_EQ(result.error().frame, 0U);
}

TEST_F(ReplayTest, RejectsMissingFooterAndTrailingBytes)
{
    ASSERT_NO_FATAL_FAILURE(RecordEmptyFrames(1));
    const auto length = std::filesystem::file_size(path);
    std::filesystem::resize_file(path, length - 1);
    const auto truncated = replay::Verify(path);
    ASSERT_FALSE(truncated);
    EXPECT_EQ(truncated.error().error, replay::Error::format);

    ASSERT_NO_FATAL_FAILURE(RecordEmptyFrames(1));
    std::ofstream file(path, std::ios::app | std::ios::binary);
    file.put('x');
    file.close();
    const auto trailing = replay::Verify(path);
    ASSERT_FALSE(trailing);
    EXPECT_EQ(trailing.error().error, replay::Error::format);
}

TEST_F(ReplayTest, AbandonedRecordingPreservesAnExistingReplay)
{
    ASSERT_NO_FATAL_FAILURE(RecordEmptyFrames(1));
    {
        CMotherboard board;
        const preview_roms::Roms roms(board);
        replay::ConfigureBoard(board);
        auto recorder = replay::Recorder::Start(path, board);
        ASSERT_TRUE(recorder);
        for (std::size_t index = 0; index <= replay::maxInputsPerFrame; ++index)
        {
            recorder->RecordInput(replay::KeyTransition{072, true});
        }
        ASSERT_TRUE(board.SystemFrame());
        const auto result = recorder->CompleteFrame(board);
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error(), replay::Error::input);
        EXPECT_FALSE(recorder->Finish());
    }
    const auto original = replay::Verify(path);
    ASSERT_TRUE(original);
    EXPECT_EQ(*original, 1U);
}

TEST_F(ReplayTest, ReusesBuffersAndDrainsTheLastAcceptedFrame)
{
    constexpr unsigned frame_count = 24;
    {
        CMotherboard board;
        const preview_roms::Roms roms(board);
        replay::ConfigureBoard(board);
        auto recorder = replay::Recorder::Start(path, board);
        ASSERT_TRUE(recorder);
        for (unsigned frame = 0; frame < frame_count; ++frame)
        {
            const replay::Input key = replay::KeyTransition{072, frame % 2 == 0};
            replay::ApplyInput(board, key);
            recorder->RecordInput(key);
            const replay::Input mouse = mouse_input::Sample{static_cast<std::int16_t>(frame), -1, false, true};
            replay::ApplyInput(board, mouse);
            recorder->RecordInput(mouse);
            ASSERT_TRUE(board.SystemFrame());
            ASSERT_TRUE(recorder->CompleteFrame(board));
        }
        EXPECT_EQ(recorder->Frames(), frame_count);
        // The last checkpoint must survive board changes before the writer drains.
        board.Reset();
        board.SetRAMByte(1, 01234, 0xff);
        ASSERT_TRUE(recorder->Finish());
    }
    const auto verified = replay::Verify(path);
    ASSERT_TRUE(verified);
    EXPECT_EQ(*verified, frame_count);
}

TEST_F(ReplayTest, FailedWorkerCannotCommitOverAnExistingReplay)
{
    ASSERT_NO_FATAL_FAILURE(RecordEmptyFrames(1));
    {
        CMotherboard board;
        const preview_roms::Roms roms(board);
        replay::ConfigureBoard(board);
        auto recorder = replay::Recorder::Start(path, board);
        ASSERT_TRUE(recorder);
        replay::testing::FailFrameWrites(true);
        ASSERT_TRUE(board.SystemFrame());
        ASSERT_TRUE(recorder->CompleteFrame(board));
        const auto finished = recorder->Finish();
        ASSERT_FALSE(finished);
        EXPECT_EQ(finished.error(), replay::Error::write);
    }
    const auto original = replay::Verify(path);
    ASSERT_TRUE(original);
    EXPECT_EQ(*original, 1U);
}

TEST_F(ReplayTest, BatchReturnsSuccessesAndFailuresInPathOrder)
{
    ASSERT_NO_FATAL_FAILURE(RecordEmptyFrames(3));
    const std::array paths{path, directory / "missing.ukr", path};
    const auto results = replay::VerifyBatch(paths, paths.size());
    ASSERT_EQ(results.size(), paths.size());
    ASSERT_TRUE(results[0]);
    ASSERT_FALSE(results[1]);
    ASSERT_TRUE(results[2]);
    EXPECT_EQ(*results[0], 3U);
    EXPECT_EQ(results[1].error().error, replay::Error::open);
    EXPECT_EQ(*results[2], 3U);
}
}
