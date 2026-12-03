/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "emubase/Emubase.h"
#include "BreakpointSet.h"
#include "FrameControl.h"
#include "FrameWorker.h"
#include "InstructionHistory.h"
#include "Snapshot.h"
#include "VideoDecoder.h"
#include "util/ScreenScale.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <thread>
#include <vector>
#include <cstddef>
#include <cstdint>
#include <ios>
#include <string>
#include <system_error>

// A frontend supplies the logging sink; this test runs the core headlessly.
void DebugLog(const wchar_t* /*unused*/)
{
}

namespace {
struct TempImage {
    std::filesystem::path path;
    explicit TempImage(const char* prefix)
    {
        const auto SUFFIX = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        path = std::filesystem::temp_directory_path() / (std::string(prefix) + SUFFIX);
        path += std::filesystem::path(u8"-\u65e5\u672c.img");
    }
    ~TempImage() { std::error_code error; std::filesystem::remove(path, error); }
};

class PortableCore : public testing::Test {
protected:
};

TEST_F(PortableCore, VideoSnapshotMatchesBoardAndSurvivesConcurrentFrame)
{
    CMotherboard board;
    board.Reset();
    board.GetCPU()->SetDCLOPin(true);
    board.GetPPU()->SetDCLOPin(true);
    for (unsigned address = 0; address < 65536; ++address)
    {
        for (int plane = 0; plane < 3; ++plane)
        {
            board.SetRAMByte(plane, static_cast<uint16_t>(address), static_cast<uint8_t>(((address * 17) + (plane * 31)) >> 3));
        }
    }
    video::MemorySnapshot snapshot;
    video::CaptureMemory(board, snapshot);
    std::array<uint32_t, 128> palette{};
    for (unsigned i = 0; i < palette.size(); ++i)
    {
        palette[i] = i * 0x10101;
    }
    std::vector<uint32_t> expected(video::Width * video::Height), actual(expected.size());
    ASSERT_TRUE(video::RenderRgb(board, expected, palette));
    video::ParallelDecoder video_worker;
    FrameWorker worker([&] {
        for (unsigned address = 0; address < 65536; ++address)
        {
            board.SetRAMByte(0, static_cast<uint16_t>(address), 0xff);
        }
        return board.SystemFrame();
    });
    ASSERT_TRUE(worker.Start());
    ASSERT_TRUE(video_worker.Render(snapshot, actual, palette));
    ASSERT_TRUE(worker.Wait());
    EXPECT_EQ(actual, expected);
}

TEST_F(PortableCore, VideoSnapshotPreservesTagsCursorAndAllScales)
{
    CMotherboard board;
    board.Reset();
    board.SetRAMWord(0, 0000270, 0x4000);
    board.SetRAMWord(0, 0000272, 0x1006); // Palette tag.
    board.SetRAMWord(0, 0x1000, 0x3210);
    board.SetRAMWord(0, 0x1002, 0x7654);
    board.SetRAMWord(0, 0x1004, 0x4000);
    board.SetRAMWord(0, 0x1006, 0x1012); // Parameter tag.
    board.SetRAMWord(0, 0x1010, 0x001f); // Graphical cursor.
    board.SetRAMWord(0, 0x1014, 0x4000);
    board.SetRAMWord(0, 0x1016, 0x1019); // Enable cursor and loop over short tags.
    board.SetRAMWord(0, 0x1018, 0x4000);
    board.SetRAMWord(0, 0x101a, 0x2000);
    for (int i = 0; i < video::TotalLines; ++i)
    {
        const auto ADDRESS = static_cast<uint16_t>(0x2000 + (i * 4));
        board.SetRAMWord(0, ADDRESS, ((i % 2) != 0) ? 0x4000 : 0x4100);
        // Toggle the cursor on the first row decoded by the worker.
        const auto TOGGLE = i == video::HiddenLines + (video::Height / 2) - 4 ? 1 : 0;
        board.SetRAMWord(0, ADDRESS + 2, static_cast<uint16_t>((ADDRESS + 4) | TOGGLE));
    }
    for (unsigned i = 0; i < 80; ++i)
    {
        board.SetRAMByte(0, static_cast<uint16_t>(0x4000 + i), 0xaa);
        board.SetRAMByte(1, static_cast<uint16_t>(0x4000 + i), 0xcc);
        board.SetRAMByte(2, static_cast<uint16_t>(0x4000 + i), 0xf0);
    }
    std::array<uint32_t, 128> palette{};
    for (unsigned i = 0; i < palette.size(); ++i)
    {
        palette[i] = i + 1;
    }
    std::vector<uint32_t> expected(video::Width * video::Height), actual(expected.size() + 1, 0xdeadbeef);
    video::MemorySnapshot snapshot;
    video::ParallelDecoder video_worker;
    for (int shift = 0; shift < 4; ++shift)
    {
        board.SetRAMWord(0, 0x1012, static_cast<uint16_t>((shift << 4) | 7));
        video::CaptureMemory(board, snapshot);
        ASSERT_TRUE(video::RenderRgb(board, expected, palette));
        ASSERT_TRUE(video_worker.Render(snapshot, actual, palette));
        EXPECT_TRUE(std::ranges::equal(std::span{actual}.first(expected.size()), expected)) << "scale " << shift;
        EXPECT_EQ(actual.back(), 0xdeadbeef);
        EXPECT_EQ(actual.front(), palette[15]);
        EXPECT_EQ(actual[video::Width * (video::Height / 2 - 1)], palette[15]);
        EXPECT_EQ(actual[video::Width * (video::Height / 2)], palette[0]);
    }
    board.SetRAMWord(0, 0xfffe, 0x1234);
    video::CaptureMemory(board, snapshot);
    EXPECT_EQ(snapshot.GetRAMWord(0, 0xffff), board.GetRAMWord(0, 0xffff));
    std::ranges::fill(actual, 0xdeadbeef);
    EXPECT_FALSE(video_worker.Render(snapshot, std::span{actual}.first(expected.size() - 1), palette));
    EXPECT_FALSE(video_worker.Render(snapshot, actual, std::span{palette}.first(palette.size() - 1)));
    EXPECT_TRUE(std::ranges::all_of(actual, [](uint32_t value) { return value == 0xdeadbeef; }));
}

TEST_F(PortableCore, VideoSnapshotRefreshDetectsChangesAcrossAllRamPlanes)
{
    CMotherboard board;
    video::MemorySnapshot snapshot;
    EXPECT_FALSE(video::UpdateMemorySnapshot(board, snapshot));
    for (int plane = 0; plane < 3; ++plane)
    {
        board.SetRAMByte(plane, 0, 0xa1);
        board.SetRAMByte(plane, 0xffff, 0xb2);
        EXPECT_TRUE(video::UpdateMemorySnapshot(board, snapshot)) << "RAM plane " << plane;
        EXPECT_EQ(snapshot.GetRAMByte(plane, 0), 0xa1);
        EXPECT_EQ(snapshot.GetRAMByte(plane, 0xffff), 0xb2);
        EXPECT_FALSE(video::UpdateMemorySnapshot(board, snapshot));
    }
    video::MemorySnapshot fresh;
    video::CaptureMemory(board, fresh);
    EXPECT_EQ(snapshot.planes, fresh.planes);
}

TEST_F(PortableCore, ParallelVideoPreparationMatchesSerialInEveryDisplayMode)
{
    CMotherboard board;
    board.Reset();
    board.SetRAMWord(0, 0000270, 0x8000);
    board.SetRAMWord(0, 0000272, 0x7006);
    board.SetRAMWord(0, 0x7000, 0x3210);
    board.SetRAMWord(0, 0x7002, 0x7654);
    board.SetRAMWord(0, 0x7004, 0x8050);
    board.SetRAMWord(0, 0x7006, 0x7008);
    board.SetRAMWord(0, 0x7008, 0x8000);
    board.SetRAMWord(0, 0x700a, 0x7004);
    for (int plane = 0; plane < 3; ++plane)
    {
        for (unsigned i = 0; i < 160; ++i)
        {
            board.SetRAMByte(plane, static_cast<uint16_t>(0x8000 + i), static_cast<uint8_t>(i * (plane + 3)));
        }
    }
    std::array<uint32_t, 128> palette{};
    for (unsigned i = 0; i < palette.size(); ++i)
    {
        palette[i] = i * 0x010307;
    }
    video::MemorySnapshot snapshot;
    video::CaptureMemory(board, snapshot);
    video::ParallelDecoder parallel;
    video::ParallelDecoder fallback(false);
    const auto OWNER = std::this_thread::get_id();
    std::vector<uint32_t> expected_raw(video::Width * video::Height), raw(expected_raw.size());
    ASSERT_TRUE(video::RenderRgb(snapshot, expected_raw, palette));
    for (int mode = -1; mode < static_cast<int>(screen_scale::Modes().size()); ++mode)
    {
        const auto& size = screen_scale::GetMode(mode);
        std::vector<uint32_t> expected(static_cast<std::size_t>(size.width) * size.height);
        std::vector<uint32_t> actual(expected.size() + 1, 0xdeadbeef);
        for (const auto ORDER : {screen_scale::RowOrder::bottomUp, screen_scale::RowOrder::topDown})
        {
            ASSERT_TRUE(screen_scale::Apply(mode, expected_raw, expected, ORDER));
            for (const auto& decoder : {std::ref(parallel), std::ref(fallback)})
            {
                int ui_calls = 0;
                const auto PREPARE_UI = [&] {
                    EXPECT_EQ(std::this_thread::get_id(), OWNER);
                    ++ui_calls;
                };
                std::ranges::fill(raw, 0xdeadbeef);
                std::ranges::fill(actual, 0xdeadbeef);
                EXPECT_FALSE(decoder.get().RenderScaled(snapshot, raw, palette, mode,
                    std::span{actual}.first(expected.size() - 1), PREPARE_UI, ORDER));
                EXPECT_EQ(ui_calls, 0);
                EXPECT_EQ(raw.front(), 0xdeadbeef);
                EXPECT_EQ(actual.front(), 0xdeadbeef);
                ASSERT_TRUE(decoder.get().RenderScaled(snapshot, raw, palette, mode, actual, PREPARE_UI, ORDER));
                EXPECT_EQ(ui_calls, 1);
                EXPECT_EQ(raw, expected_raw);
                EXPECT_TRUE(std::ranges::equal(std::span{actual}.first(expected.size()), expected)) << "mode " << mode;
                EXPECT_EQ(actual.back(), 0xdeadbeef);
            }
        }
    }
}

TEST_F(PortableCore, VideoDecoderCanRunAgainAfterGuiPreparationThrows)
{
    const video::MemorySnapshot SNAPSHOT;
    const std::array<uint32_t, 128> PALETTE{};
    std::vector<uint32_t> raw(video::Width * video::Height), scaled(raw.size());
    video::ParallelDecoder decoder;
    EXPECT_THROW((void)decoder.RenderScaled(SNAPSHOT, raw, PALETTE, 0, scaled,
        [] { throw std::runtime_error("GUI preparation"); }), std::runtime_error);
    EXPECT_TRUE(decoder.RenderScaled(SNAPSHOT, raw, PALETTE, 0, scaled));
}

TEST_F(PortableCore, VideoDecoderCollectsItsBandWhenTheHostWaitReturnsOrThrows)
{
    const video::MemorySnapshot SNAPSHOT;
    const std::array<uint32_t, 128> PALETTE{};
    std::vector<uint32_t> raw(video::Width * video::Height), scaled(raw.size());
    std::vector<uint32_t> expected(raw.size());
    ASSERT_TRUE(video::RenderRgb(SNAPSHOT, expected, PALETTE));
    const auto OWNER = std::this_thread::get_id();
    int waits = 0;
    video::ParallelDecoder decoder(true, {
        .waitUntilReady = [&](FrameWorker&) {
            EXPECT_EQ(std::this_thread::get_id(), OWNER);
            if (++waits == 1)
            {
                throw std::runtime_error("Host wait");
            }
        },
    });
    constexpr auto ORDER = screen_scale::RowOrder::topDown;
    EXPECT_THROW((void)decoder.RenderScaled(SNAPSHOT, raw, PALETTE, 0, scaled, {}, ORDER), std::runtime_error);
    std::ranges::fill(raw, 0xdeadbeef);
    std::ranges::fill(scaled, 0xdeadbeef);
    ASSERT_TRUE(decoder.RenderScaled(SNAPSHOT, raw, PALETTE, 0, scaled, {}, ORDER));
    EXPECT_EQ(waits, 2);
    EXPECT_EQ(raw, expected);
    EXPECT_EQ(scaled, expected);
}

TEST_F(PortableCore, BoardDecoderAndSnapshotRoundTrip)
{
    TempImage file("ukncbtl-state-");
    CMotherboard board;
    board.Reset();
    board.GetCPU()->SetReg(0, 012345);
    board.SetRAMWord(1, 02000, 065432);

    const std::array<uint16_t, 3> INSTRUCTION{0012761, 1, 2};
    const auto DECODED = DisassembleInstruction(INSTRUCTION, 01000);
    ASSERT_TRUE(DECODED);
    EXPECT_EQ(DECODED->mnemonic, L"MOV");
    EXPECT_EQ(DECODED->argument, L"#000001, 000002(R1)");

    std::array<uint32_t, 128> palette{};
    std::vector<uint32_t> pixels(video::Width * video::Height);
    EXPECT_TRUE(video::RenderRgb(board, pixels, palette));
    ASSERT_TRUE(snapshot::Save(file.path, board, 123));
    board.GetCPU()->SetReg(0, 0);
    board.SetRAMWord(1, 02000, 0);
    InstructionHistory history;
    history.RecordInstruction(true, 01000, {1, 2, 3}, 0);
    uint32_t uptime = 0;
    int stops = 0;
    ASSERT_TRUE(snapshot::Load(file.path, board, uptime, history, [&] { ++stops; }));
    EXPECT_EQ(stops, 1);
    EXPECT_EQ(uptime, 123U);
    EXPECT_EQ(history.Length(true), 0);
    EXPECT_EQ(board.GetCPU()->GetReg(0), 012345);
    EXPECT_EQ(board.GetRAMWord(1, 02000), 065432);
}

TEST_F(PortableCore, BoardAttachesImagesUsingFilesystemPaths)
{
    TempImage file("ukncbtl-disk-");
    std::vector<uint8_t> bytes(64 * 512, 0);
    bytes[0] = 8; bytes[1] = 2;
    std::ofstream output(file.path, std::ios::binary);
    ASSERT_TRUE(output.write(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
    output.close();
    ASSERT_TRUE(output);

    CMotherboard board;
    board.Reset();
    ASSERT_TRUE(board.AttachHardImage(1, file.path));
    EXPECT_TRUE(board.IsHardImageAttached(1));
    board.DetachHardImage(1);
    ASSERT_TRUE(board.AttachFloppyImage(0, file.path));
    EXPECT_TRUE(board.IsFloppyImageAttached(0));
    board.DetachFloppyImage(0);
}

TEST_F(PortableCore, FrameStopsAtBreakpointAndPreservesPermanentTargets)
{
    BreakpointSet cpu, ppu;
    CMotherboard board;
    board.Reset();
    board.GetCPU()->SetDCLOPin(true);
    board.GetPPU()->SetDCLOPin(true);
    const auto START = [](CProcessor* processor) {
        processor->SetACLOPin(true);
        processor->SetDCLOPin(false);
        processor->SetACLOPin(false);
        processor->InterruptProcessing();
        processor->SetPSW(0200);
        processor->SetPC(01000);
        processor->SetSP(0400);
        processor->ClearInternalTick();
        processor->GetMemoryController()->SetWord(01000, false, 0005200); // INC R0
    };
    START(board.GetCPU());
    START(board.GetPPU());
    ASSERT_TRUE(cpu.Add(01002));
    cpu.SetTemporary(04000);
    ppu.SetTemporary(05000);
    frame_control::PrepareRun(board, cpu, ppu);

    EXPECT_FALSE(frame_control::RunFrame(board, cpu, ppu));
    EXPECT_EQ(board.GetCPU()->GetReg(0), 1);
    EXPECT_EQ(board.GetPPU()->GetReg(0), 0);
    EXPECT_TRUE(cpu.Contains(01002));
    EXPECT_FALSE(cpu.Contains(04000));
    EXPECT_FALSE(ppu.Contains(05000));
}

TEST_F(PortableCore, FrameWithoutBreakpointsCompletes)
{
    BreakpointSet cpu, ppu;
    CMotherboard board;
    board.Reset();
    frame_control::PrepareRun(board, cpu, ppu);
    EXPECT_TRUE(frame_control::RunFrame(board, cpu, ppu));
}
}
