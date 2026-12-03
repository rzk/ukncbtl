/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "PreviewSnapshot.h"
#include "AsyncSnapshot.h"
#include "FrameWorker.h"
#include "emubase/Emubase.h"
#include <gtest/gtest.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <cstdint>
#include <ios>
#include <optional>
#include <system_error>

void DebugLog(const wchar_t* /*unused*/)
{
}

namespace
{
class PreviewSnapshotTest : public testing::Test
{
protected:
    std::filesystem::path directory, path, invalid;
    std::unique_ptr<CMotherboard> board;
    void SetUp() override
    {
        board = std::make_unique<CMotherboard>();
        board->Reset();
        directory = std::filesystem::temp_directory_path() /
            ("ukncbtl-preview-state-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        ASSERT_TRUE(std::filesystem::create_directory(directory));
        path = directory / std::filesystem::path(u8"\u65e5\u672c.uknc");
        invalid = directory / "invalid.uknc";
    }
    void TearDown() override
    {
        board.reset();
        std::error_code error;
        std::filesystem::remove(path, error);
        std::filesystem::remove(invalid, error);
        std::filesystem::remove(directory, error);
    }
};

TEST(PreviewSnapshot, AddsDefaultExtensionOnlyWhenMissing)
{
    EXPECT_EQ(preview_snapshot::WithDefaultExtension("state"), std::filesystem::path("state.uknc"));
    EXPECT_EQ(preview_snapshot::WithDefaultExtension("state.other"), std::filesystem::path("state.other"));
    EXPECT_EQ(preview_snapshot::WithDefaultExtension(".UKNC"), std::filesystem::path(".UKNC"));
    EXPECT_TRUE(preview_snapshot::WithDefaultExtension({}).empty());
    EXPECT_EQ(preview_snapshot::WithDefaultExtension(std::filesystem::path(u8"\u65e5\u672c")),
        std::filesystem::path(u8"\u65e5\u672c.uknc"));
}

TEST_F(PreviewSnapshotTest, RestoresBoardAndUptimeAfterStopping)
{
    preview_snapshot::Session session(*board);
    board->GetCPU()->SetReg(0, 012345);
    for (int i = 0; i < 75; ++i)
    {
        session.FrameCompleted();
    }
    ASSERT_EQ(session.Uptime(), 1U);
    ASSERT_TRUE(session.Save(path));
    board->GetCPU()->SetReg(0, 0);
    for (int i = 0; i < 38; ++i)
    {
        session.FrameCompleted();
    }
    ASSERT_EQ(session.Uptime(), 2U);
    int stops = 0;
    ASSERT_TRUE(session.Load(path, [&] { ++stops; EXPECT_EQ(board->GetCPU()->GetReg(0), 0); }));
    EXPECT_EQ(stops, 1);
    EXPECT_EQ(board->GetCPU()->GetReg(0), 012345);
    EXPECT_EQ(session.Uptime(), 1U);
    for (int i = 0; i < 49; ++i)
    {
        session.FrameCompleted();
    }
    EXPECT_EQ(session.Uptime(), 1U);
    session.FrameCompleted();
    EXPECT_EQ(session.Uptime(), 2U);
    session.ResetTracking();
    EXPECT_EQ(session.Uptime(), 0U);
}

TEST_F(PreviewSnapshotTest, WorkerCanResumeAfterStateLoadBetweenFrames)
{
    board->GetCPU()->SetDCLOPin(true);
    board->GetPPU()->SetDCLOPin(true);
    board->GetCPU()->SetReg(0, 012345);
    preview_snapshot::Session session(*board);
    ASSERT_TRUE(session.Save(path));
    FrameWorker worker([&] { return board->SystemFrame(); });
    ASSERT_TRUE(worker.Start());
    ASSERT_TRUE(worker.Wait());
    session.FrameCompleted();
    board->GetCPU()->SetReg(0, 0777);
    int stops = 0;
    EXPECT_FALSE(session.Load(invalid, [&] { ++stops; }));
    EXPECT_EQ(stops, 0);
    ASSERT_TRUE(session.Load(path, [&] { ++stops; }));
    EXPECT_EQ(stops, 1);
    EXPECT_EQ(board->GetCPU()->GetReg(0), 012345);
    ASSERT_TRUE(worker.Start());
    ASSERT_TRUE(worker.Wait());
    session.FrameCompleted();
    EXPECT_TRUE(session.Save(path));
}

TEST_F(PreviewSnapshotTest, AsyncSaveOwnsCapturedStateWhileWorkerAdvances)
{
    board->GetCPU()->SetDCLOPin(true);
    board->GetPPU()->SetDCLOPin(true);
    board->GetCPU()->SetReg(0, 012345);
    preview_snapshot::Session session(*board);
    preview_snapshot::AsyncSave save;
    std::vector<std::uint8_t> image;
    FrameWorker worker([&] { return board->SystemFrame(); });
    ASSERT_TRUE(worker.Start([&] {
        image = session.Capture();
        return true;
    }));
    ASSERT_TRUE(worker.Wait());
    ASSERT_TRUE(save.Start(path, std::move(image)));
    EXPECT_TRUE(save.Pending());
    EXPECT_EQ(save.Path(), path);
    EXPECT_FALSE(save.Start(path, session.Capture()));
    board->GetCPU()->SetReg(0, 0777);
    ASSERT_TRUE(worker.Start());
    ASSERT_TRUE(worker.Wait());
    ASSERT_EQ(save.Finish(), std::optional<bool>(true));
    EXPECT_FALSE(save.Pending());
    ASSERT_TRUE(session.Load(path, [] {}));
    EXPECT_EQ(board->GetCPU()->GetReg(0), 012345);
}

TEST_F(PreviewSnapshotTest, AsyncSaveFailurePreservesExistingStateAndAllowsRetry)
{
    preview_snapshot::Session session(*board);
    board->GetCPU()->SetReg(0, 0111);
    ASSERT_TRUE(session.Save(path));
    preview_snapshot::AsyncSave save;
    ASSERT_TRUE(save.Start(path, {}));
    ASSERT_EQ(save.Finish(), std::optional<bool>(false));
    board->GetCPU()->SetReg(0, 0222);
    ASSERT_TRUE(session.Load(path, [] {}));
    EXPECT_EQ(board->GetCPU()->GetReg(0), 0111);
    board->GetCPU()->SetReg(0, 0333);
    ASSERT_TRUE(save.Start(path, session.Capture()));
    ASSERT_EQ(save.Finish(), std::optional<bool>(true));
    ASSERT_TRUE(session.Load(path, [] {}));
    EXPECT_EQ(board->GetCPU()->GetReg(0), 0333);
}

TEST_F(PreviewSnapshotTest, AsyncSaveDestructorCompletesOutstandingWrite)
{
    preview_snapshot::Session session(*board);
    board->GetCPU()->SetReg(0, 012345);
    { preview_snapshot::AsyncSave save; ASSERT_TRUE(save.Start(path, session.Capture())); }
    board->GetCPU()->SetReg(0, 0);
    ASSERT_TRUE(session.Load(path, [] {}));
    EXPECT_EQ(board->GetCPU()->GetReg(0), 012345);
}

TEST_F(PreviewSnapshotTest, AsyncLoadReadsOwnedImageWhileFrameWorkerRuns)
{
    board->GetCPU()->SetDCLOPin(true);
    board->GetPPU()->SetDCLOPin(true);
    board->GetCPU()->SetReg(0, 012345);
    preview_snapshot::Session session(*board);
    ASSERT_TRUE(session.Save(path));
    preview_snapshot::AsyncLoad load;
    ASSERT_TRUE(load.Start(path));
    EXPECT_TRUE(load.Pending());
    EXPECT_EQ(load.Path(), path);
    EXPECT_FALSE(load.Start(path));
    FrameWorker worker([&] { return board->SystemFrame(); });
    ASSERT_TRUE(worker.Start());
    auto loaded = load.Finish();
    ASSERT_TRUE(worker.Wait());
    ASSERT_TRUE(loaded);
    ASSERT_FALSE(loaded->cancelled);
    ASSERT_TRUE(loaded->image);
    EXPECT_FALSE(load.Pending());
    board->GetCPU()->SetReg(0, 0777);
    ASSERT_TRUE(session.Save(path)); // The collected bytes do not depend on the file anymore.
    ASSERT_TRUE(worker.Start([&, image = std::move(*loaded->image)] { return session.Restore(image, [] {}); }));
    ASSERT_TRUE(worker.Wait());
    EXPECT_EQ(board->GetCPU()->GetReg(0), 012345);
    ASSERT_TRUE(worker.Start());
    ASSERT_TRUE(worker.Wait());
}

TEST_F(PreviewSnapshotTest, AsyncLoadRejectsInvalidImageAndCanRetry)
{
    preview_snapshot::Session session(*board);
    board->GetCPU()->SetReg(0, 0777);
    { std::ofstream output(invalid, std::ios::binary); output << "bad"; }
    preview_snapshot::AsyncLoad load;
    EXPECT_FALSE(load.Start({}));
    ASSERT_TRUE(load.Start(invalid));
    auto invalid_result = load.Finish();
    ASSERT_TRUE(invalid_result);
    EXPECT_FALSE(invalid_result->cancelled);
    EXPECT_FALSE(invalid_result->image);
    EXPECT_EQ(board->GetCPU()->GetReg(0), 0777);
    ASSERT_TRUE(session.Save(path));
    ASSERT_TRUE(load.Start(path));
    auto valid_result = load.Finish();
    ASSERT_TRUE(valid_result);
    ASSERT_FALSE(valid_result->cancelled);
    ASSERT_TRUE(valid_result->image);
    int stops = 0;
    ASSERT_TRUE(session.Restore(*valid_result->image, [&] { ++stops; }));
    EXPECT_EQ(stops, 1);
}

TEST_F(PreviewSnapshotTest, CancelledAsyncLoadDiscardsResultAndRetainsReservationUntilCollected)
{
    preview_snapshot::Session session(*board);
    board->GetCPU()->SetReg(0, 012345);
    ASSERT_TRUE(session.Save(path));
    preview_snapshot::AsyncLoad load;
    load.Cancel();
    EXPECT_FALSE(load.Cancelled());
    ASSERT_TRUE(load.Start(path));
    load.Cancel();
    EXPECT_TRUE(load.Pending());
    EXPECT_TRUE(load.Cancelled());
    EXPECT_EQ(load.Path(), path);
    EXPECT_FALSE(load.Start(path));
    const auto CANCELLED = load.Finish();
    ASSERT_TRUE(CANCELLED);
    EXPECT_TRUE(CANCELLED->cancelled);
    EXPECT_FALSE(CANCELLED->image);
    EXPECT_FALSE(load.Pending());
    EXPECT_FALSE(load.Cancelled());
    EXPECT_TRUE(load.Path().empty());
    ASSERT_TRUE(load.Start(path));
    const auto RETRY = load.Finish();
    ASSERT_TRUE(RETRY);
    EXPECT_FALSE(RETRY->cancelled);
    ASSERT_TRUE(RETRY->image);
    board->GetCPU()->SetReg(0, 0777);
    ASSERT_TRUE(session.Restore(*RETRY->image, [] {}));
    EXPECT_EQ(board->GetCPU()->GetReg(0), 012345);
}

TEST_F(PreviewSnapshotTest, InvalidLoadDoesNotStopOrChangeMachine)
{
    preview_snapshot::Session session(*board);
    board->GetCPU()->SetReg(0, 0777);
    for (int i = 0; i < 50; ++i)
    {
        session.FrameCompleted();
    }
    { std::ofstream output(invalid, std::ios::binary); output << "bad"; }
    int stops = 0;
    EXPECT_FALSE(session.Load(invalid, [&] { ++stops; }));
    EXPECT_FALSE(session.Load(directory / "missing.uknc", [&] { ++stops; }));
    EXPECT_FALSE(session.Save(directory / "missing" / "state.uknc"));
    EXPECT_EQ(stops, 0);
    EXPECT_EQ(board->GetCPU()->GetReg(0), 0777);
    EXPECT_EQ(session.Uptime(), 1U);
}

TEST_F(PreviewSnapshotTest, ReplacesSavedStateAndPreservesOccupiedDirectoryOnFailure)
{
    preview_snapshot::Session session(*board);
    board->GetCPU()->SetReg(0, 0111);
    ASSERT_TRUE(session.Save(path));
    board->GetCPU()->SetReg(0, 0222);
    ASSERT_TRUE(session.Save(path));
    board->GetCPU()->SetReg(0, 0333);
    ASSERT_TRUE(session.Load(path, [] {}));
    EXPECT_EQ(board->GetCPU()->GetReg(0), 0222);
    const auto OCCUPIED = directory / "occupied";
    ASSERT_TRUE(std::filesystem::create_directory(OCCUPIED));
    { std::ofstream marker(OCCUPIED / "keep"); marker << "safe"; }
    EXPECT_FALSE(session.Save(OCCUPIED));
    EXPECT_TRUE(std::filesystem::exists(OCCUPIED / "keep"));
    std::error_code error;
    std::filesystem::remove(OCCUPIED / "keep", error);
    std::filesystem::remove(OCCUPIED, error);
}
}
