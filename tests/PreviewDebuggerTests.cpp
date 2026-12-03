/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "PreviewDebuggerTest.h"
#include "FrameWorker.h"
#include "util/IniEncoding.h"

#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <thread>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <ios>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

void DebugLog(const wchar_t* /*unused*/)
{
}

namespace
{
TEST(PreviewDebugger, ParsesOnlyEvenOctalAddresses)
{
    EXPECT_EQ(preview_debugger::ParseAddress("0"), 0);
    EXPECT_EQ(preview_debugger::ParseAddress("177776"), 0177776);
    EXPECT_EQ(preview_debugger::ParseWord("177777"), 0177777);
    EXPECT_EQ(preview_debugger::ParseWord("3"), 3);
    for (const auto* const TEXT : {"", "8", "-1", "3", "177777", "200000", "10x", " 10"})
    {
        EXPECT_FALSE(preview_debugger::ParseAddress(TEXT));
    }
}

TEST(PreviewDebugger, ParsesMemoryValuesInSelectedRadixAndWidth)
{
    using preview_debugger::ParseMemoryValue;
    EXPECT_EQ(ParseMemoryValue("377", false, true), 255);
    EXPECT_EQ(ParseMemoryValue("ff", true, true), 255);
    EXPECT_EQ(ParseMemoryValue("FFFF", true, false), 65535);
    for (const auto* const TEXT : {"", "100", "-1", "ffx", "0xff"})
    {
        EXPECT_FALSE(ParseMemoryValue(TEXT, true, true));
    }
    EXPECT_FALSE(ParseMemoryValue("400", false, true));
    EXPECT_FALSE(ParseMemoryValue("200000", false, false));
}

TEST(PreviewDebugger, FormatsClipboardValuesInOctalAndHexadecimal)
{
    using preview_debugger::FormatValue;
    EXPECT_EQ(FormatValue(0, false), "000000");
    EXPECT_EQ(FormatValue(0xffff, false), "177777");
    EXPECT_EQ(FormatValue(0xabcd, true), "ABCD");
    EXPECT_EQ(FormatValue(0xabcd, false, true), "315");
    EXPECT_EQ(FormatValue(0xabcd, true, true), "CD");
}

TEST_F(PreviewDebuggerTest, DisassemblyAndStepUseSelectedProcessorState)
{
    preview_debugger::Session debugger(*board);
    using preview_debugger::Processor;
    EXPECT_EQ(&debugger.GetProcessor(Processor::cpu), board->GetCPU());
    EXPECT_EQ(&debugger.GetProcessor(Processor::ppu), board->GetPPU());
    const auto LINES = debugger.Disassemble(Processor::cpu, 01000, 2);
    ASSERT_EQ(LINES.size(), 2U);
    EXPECT_EQ(LINES[0].word, 0005200); EXPECT_EQ(LINES[0].instruction.mnemonic, L"INC");
    EXPECT_EQ(LINES[1].address, 01002);
    EXPECT_EQ(debugger.ReadWord(Processor::cpu, 01000, false), 0005200);
    EXPECT_EQ(debugger.ReadPort(Processor::cpu, 0176640),
        board->GetCPU()->GetMemoryController()->GetPortView(0176640));
    EXPECT_EQ(debugger.ReadPort(Processor::ppu, 0177700),
        board->GetPPU()->GetMemoryController()->GetPortView(0177700));
    debugger.Step();
    EXPECT_EQ(board->GetCPU()->GetReg(0), 1);
    EXPECT_EQ(board->GetCPU()->GetPC(), 01002);
}

TEST_F(PreviewDebuggerTest, EditsRegistersAndOnlyWritableAlignedRam)
{
    preview_debugger::Session debugger(*board);
    using preview_debugger::Processor;
    ASSERT_TRUE(debugger.WriteRegister(Processor::cpu, 0, 012345));
    EXPECT_EQ(board->GetCPU()->GetReg(0), 012345);
    ASSERT_TRUE(debugger.WriteRegister(Processor::ppu, 8, 00011));
    EXPECT_EQ(board->GetPPU()->GetPSW(), 00011);
    EXPECT_FALSE(debugger.WriteRegister(Processor::cpu, -1, 0));
    EXPECT_FALSE(debugger.WriteRegister(Processor::cpu, 9, 0));
    ASSERT_TRUE(debugger.WriteMemory(Processor::cpu, 01000, 012345));
    EXPECT_EQ(debugger.ReadWord(Processor::cpu, 01000, false), 012345);
    EXPECT_FALSE(debugger.WriteMemory(Processor::cpu, 01001, 0));
    const auto BEFORE = debugger.ReadPort(Processor::ppu, 0177700);
    EXPECT_FALSE(debugger.WriteMemory(Processor::ppu, 0177700, 0));
    EXPECT_EQ(debugger.ReadPort(Processor::ppu, 0177700), BEFORE);
}

TEST_F(PreviewDebuggerTest, InspectsRawPlanesRomAndProcessorMemoryWithoutDeviceReads)
{
    preview_debugger::Session debugger(*board);
    using preview_debugger::MemorySource;
    using preview_debugger::Processor;
    board->SetRAMWord(0, 01000, 0x1234);
    board->SetRAMWord(1, 01000, 0x5678);
    board->SetRAMWord(2, 01000, 0x9abc);
    EXPECT_EQ(debugger.InspectMemory(MemorySource::ram0, Processor::cpu, 01000, false), 0x1234);
    EXPECT_EQ(debugger.InspectMemory(MemorySource::ram1, Processor::cpu, 01000, false), 0x5678);
    EXPECT_EQ(debugger.InspectMemory(MemorySource::ram2, Processor::cpu, 01000, false), 0x9abc);
    EXPECT_EQ(debugger.InspectMemory(MemorySource::ram0, Processor::cpu, 01000, true), 0x34);
    EXPECT_EQ(debugger.InspectMemory(MemorySource::ram0, Processor::cpu, 01001, true), 0x12);
    EXPECT_FALSE(debugger.InspectMemory(MemorySource::ram0, Processor::cpu, 01001, false));
    EXPECT_FALSE(debugger.InspectMemory(MemorySource::rom, Processor::cpu, 077777, true));
    EXPECT_EQ(debugger.InspectMemory(MemorySource::rom, Processor::cpu, 0100000, false), board->GetROMWord(0));
    EXPECT_EQ(debugger.InspectMemory(MemorySource::rom, Processor::cpu, 0177777, true), board->GetROMByte(32767));
    EXPECT_EQ(debugger.InspectMemory(MemorySource::selected, Processor::cpu, 01000, false),
        debugger.InspectMemory(MemorySource::cpu, Processor::ppu, 01000, false));
    EXPECT_FALSE(debugger.InspectMemory(MemorySource::ppu, Processor::cpu, 0177700, false));
}

TEST_F(PreviewDebuggerTest, WritesBytesAndWordsOnlyToSelectedWritableRam)
{
    preview_debugger::Session debugger(*board);
    using preview_debugger::MemorySource;
    using preview_debugger::Processor;
    board->SetRAMWord(1, 01000, 0x1234);
    ASSERT_TRUE(debugger.WriteMemory(MemorySource::ram1, Processor::cpu, 01001, 0xab, true));
    EXPECT_EQ(board->GetRAMWord(1, 01000), 0xab34);
    ASSERT_TRUE(debugger.WriteMemory(MemorySource::ram2, Processor::cpu, 01000, 0x5678, false));
    EXPECT_EQ(board->GetRAMWord(2, 01000), 0x5678);
    EXPECT_FALSE(debugger.WriteMemory(MemorySource::ram1, Processor::cpu, 01001, 0, false));
    EXPECT_FALSE(debugger.WriteMemory(MemorySource::ram1, Processor::cpu, 01000, 0x100, true));
    EXPECT_EQ(board->GetRAMWord(1, 01000), 0xab34);
    const auto rom = board->GetROMWord(0);
    EXPECT_FALSE(debugger.WriteMemory(MemorySource::rom, Processor::cpu, 0100000, 0, false));
    EXPECT_EQ(board->GetROMWord(0), rom);
    const auto PORT = debugger.ReadPort(Processor::ppu, 0177700);
    EXPECT_FALSE(debugger.WriteMemory(MemorySource::ppu, Processor::cpu, 0177701, 1, true));
    EXPECT_EQ(debugger.ReadPort(Processor::ppu, 0177700), PORT);
    ASSERT_TRUE(debugger.WriteMemory(MemorySource::cpu, Processor::ppu, 01000, 0x12, true));
    ASSERT_TRUE(debugger.WriteMemory(MemorySource::cpu, Processor::ppu, 01001, 0x34, true));
    EXPECT_EQ(debugger.ReadWord(Processor::cpu, 01000, false), 0x3412);
}

TEST_F(PreviewDebuggerTest, SearchesMemoryInBothDirectionsAndWraps)
{
    preview_debugger::Session debugger(*board);
    using enum preview_debugger::SearchDirection;
    using preview_debugger::MemorySource;
    using preview_debugger::Processor;
    board->SetRAMWord(1, 01000, 0xabcd);
    board->SetRAMWord(1, 02000, 0xabcd);
    board->SetRAMWord(1, 0177776, 0xabcd);
    const auto FIND = [&](std::uint16_t start, auto direction) {
        return debugger.FindMemory(MemorySource::ram1, Processor::cpu, start, 0xabcd, false, direction);
    };
    EXPECT_EQ(FIND(01000, forward), 02000);
    EXPECT_EQ(FIND(01000, backward), 0177776);
    EXPECT_EQ(FIND(0177776, forward), 01000);
    EXPECT_FALSE(FIND(01001, forward));
    EXPECT_FALSE(debugger.FindMemory(MemorySource::ram0, Processor::cpu, 0, 0xabcd, false, forward));
    board->SetRAMWord(2, 01000, 0xabcd);
    EXPECT_EQ(debugger.FindMemory(MemorySource::ram2, Processor::cpu, 01000, 0xabcd, false, forward), 01000);
}

TEST_F(PreviewDebuggerTest, ComparesRegistersAndMemoryAgainstExplicitBaseline)
{
    preview_debugger::Session debugger(*board);
    using preview_debugger::MemorySource;
    using preview_debugger::Processor;
    board->SetRAMWord(0, 01000, 0x1234);
    board->SetRAMWord(1, 01000, 0x5678);
    EXPECT_FALSE(debugger.HasComparison());
    EXPECT_FALSE(debugger.RegisterChanged(Processor::cpu, 0));
    debugger.CaptureComparison();
    ASSERT_TRUE(debugger.HasComparison());
    EXPECT_FALSE(debugger.MemoryChanged(MemorySource::ram0, Processor::cpu, 01000, false));
    board->SetRAMByte(0, 01001, 0xab);
    EXPECT_TRUE(debugger.MemoryChanged(MemorySource::ram0, Processor::cpu, 01000, false));
    EXPECT_FALSE(debugger.MemoryChanged(MemorySource::ram0, Processor::cpu, 01000, true));
    EXPECT_TRUE(debugger.MemoryChanged(MemorySource::ram0, Processor::cpu, 01001, true));
    EXPECT_FALSE(debugger.MemoryChanged(MemorySource::ram0, Processor::cpu, 01001, false));
    EXPECT_FALSE(debugger.MemoryChanged(MemorySource::ram1, Processor::cpu, 01000, false));
    EXPECT_FALSE(debugger.MemoryChanged(MemorySource::rom, Processor::cpu, 01000, false));
    EXPECT_FALSE(debugger.MemoryChanged(MemorySource::ppu, Processor::ppu, 0177700, false));
    ASSERT_TRUE(debugger.WriteMemory(MemorySource::cpu, Processor::cpu, 01000, 0x4321, false));
    EXPECT_TRUE(debugger.MemoryChanged(MemorySource::selected, Processor::cpu, 01000, false));
    ASSERT_TRUE(debugger.WriteRegister(Processor::cpu, 0, 123));
    EXPECT_TRUE(debugger.RegisterChanged(Processor::cpu, 0));
    EXPECT_FALSE(debugger.RegisterChanged(Processor::ppu, 0));
    ASSERT_TRUE(debugger.WriteRegister(Processor::ppu, 8, 017));
    EXPECT_TRUE(debugger.RegisterChanged(Processor::ppu, 8));
    EXPECT_FALSE(debugger.RegisterChanged(Processor::cpu, 8));
    EXPECT_FALSE(debugger.RegisterChanged(Processor::cpu, -1));
    EXPECT_FALSE(debugger.RegisterChanged(Processor::cpu, 11));
    debugger.CaptureComparison();
    EXPECT_FALSE(debugger.RegisterChanged(Processor::cpu, 0));
    EXPECT_FALSE(debugger.MemoryChanged(MemorySource::ram0, Processor::cpu, 01000, false));
    debugger.ClearComparison();
    EXPECT_FALSE(debugger.HasComparison());
    EXPECT_FALSE(debugger.MemoryChanged(MemorySource::ram0, Processor::cpu, 01000, false));
}

TEST_F(PreviewDebuggerTest, SearchesBytesAndSkipsInaccessibleMemory)
{
    preview_debugger::Session debugger(*board);
    using enum preview_debugger::SearchDirection;
    using preview_debugger::MemorySource;
    using preview_debugger::Processor;
    board->SetRAMWord(2, 01000, 0xabcd);
    EXPECT_EQ(debugger.FindMemory(MemorySource::ram2, Processor::cpu, 01000, 0xab, true, forward), 01001);
    EXPECT_EQ(debugger.FindMemory(MemorySource::ram2, Processor::cpu, 01001, 0xcd, true, backward), 01000);
    EXPECT_FALSE(debugger.FindMemory(MemorySource::ram2, Processor::cpu, 0, 0x100, true, forward));
    // The lower half is outside the ROM view and must not match as zero.
    const auto FIRST_ROM_BYTE = board->GetROMByte(0);
    EXPECT_EQ(debugger.FindMemory(MemorySource::rom, Processor::cpu, 0, FIRST_ROM_BYTE, true, backward),
        debugger.FindMemory(MemorySource::rom, Processor::cpu, 0100000, FIRST_ROM_BYTE, true, backward));
    EXPECT_EQ(debugger.FindMemory(MemorySource::rom, Processor::cpu, 077777, FIRST_ROM_BYTE, true, forward), 0100000);
    const auto PORT = debugger.ReadPort(Processor::ppu, 0177700);
    (void)debugger.FindMemory(MemorySource::ppu, Processor::ppu, 0177676, 0, false, forward);
    EXPECT_EQ(debugger.ReadPort(Processor::ppu, 0177700), PORT);
}

TEST_F(PreviewDebuggerTest, CapturedMemoryMatchesLiveViewsAcrossAllAddresses)
{
    using Source = preview_debugger::MemorySource;
    using Processor = preview_debugger::Processor;
    preview_debugger::Session debugger(*board);
    for (unsigned address = 0; address < 65536; ++address)
    {
        for (int plane = 0; plane < 3; ++plane)
        {
            board->SetRAMByte(plane, static_cast<std::uint16_t>(address),
                static_cast<std::uint8_t>((address * 29) + (address >> 8) + (plane * 51)));
        }
    }
    std::array<std::uint8_t, 32768> system_rom;
    std::array<std::uint8_t, 24 * 1024> cartridge;
    for (std::size_t i = 0; i < system_rom.size(); ++i)
    {
        system_rom[i] = static_cast<std::uint8_t>((i * 3) + 5);
    }
    for (std::size_t i = 0; i < cartridge.size(); ++i)
    {
        cartridge[i] = static_cast<std::uint8_t>((i * 5) + 7);
    }
    board->LoadROM(system_rom);
    board->LoadROMCartridge(1, cartridge);

    const auto CHECK = [&](Source source, Processor processor) {
        const auto CAPTURE = debugger.CaptureMemoryView(source, processor);
        ASSERT_TRUE(CAPTURE);
        for (unsigned offset = 0; offset < 65536; ++offset)
        {
            const auto ADDRESS = static_cast<std::uint16_t>(offset);
            ASSERT_EQ(CAPTURE->Inspect(ADDRESS, true), debugger.InspectMemory(source, processor, ADDRESS, true))
                << "byte address " << offset;
            ASSERT_EQ(CAPTURE->Inspect(ADDRESS, false), debugger.InspectMemory(source, processor, ADDRESS, false))
                << "word address " << offset;
        }
    };
    for (const auto SOURCE : {Source::selected, Source::cpu, Source::ppu, Source::ram0, Source::ram1, Source::ram2, Source::rom})
    {
        CHECK(SOURCE, Processor::cpu);
    }
    board->GetCPU()->SetPSW(0400);
    CHECK(Source::selected, Processor::cpu);
    auto& ppu_memory = *board->GetPPU()->GetMemoryController();
    const std::array<std::pair<std::uint16_t, std::optional<std::uint16_t>>, 6> MAPPINGS{{
        {0, std::nullopt}, {1, board->GetROMWord(0)}, {2, board->GetROMCartWord(1, 0)},
        {6, board->GetROMCartWord(1, 16384)}, {8, std::nullopt}, {0xf0, board->GetRAMWord(0, 0100000)},
    }};
    for (const auto& [MAPPING, word] : MAPPINGS)
    {
        ppu_memory.SetWord(0177054, false, MAPPING);
        EXPECT_EQ(debugger.InspectMemory(Source::ppu, Processor::ppu, 0100000, false), word);
        CHECK(Source::selected, Processor::ppu);
    }
}

TEST_F(PreviewDebuggerTest, SearchesCapturedMemoryAcrossThreadsAfterTheBoardChanges)
{
    using enum preview_debugger::MemorySource;
    using enum preview_debugger::SearchDirection;
    constexpr auto PROCESSOR = preview_debugger::Processor::cpu;
    preview_debugger::Session debugger(*board);
    board->SetRAMWord(2, 0xfffe, 0xabcd);
    board->SetRAMWord(2, 01000, 0x1122);
    auto capture = debugger.CaptureMemoryView(ram2, PROCESSOR);
    std::promise<void> changed;
    auto search = std::async(std::launch::async, [capture = std::move(capture), ready = changed.get_future()] {
        ready.wait();
        return std::array{
            capture->Find(0, 0xab, true, backward),
            capture->Find(0xfffe, 0x1122, false, forward),
            capture->Find(0, 0x2244, false, forward),
            capture->Find(1, 0x1122, false, forward),
            capture->Find(0, 0x1ab, true, backward),
        };
    });
    board->SetRAMWord(2, 0xfffe, 0);
    board->SetRAMWord(2, 01000, 0x2244);
    changed.set_value();
    const auto FOUND = search.get();
    EXPECT_EQ(FOUND[0], 0xffff);
    EXPECT_EQ(FOUND[1], 01000);
    EXPECT_FALSE(FOUND[2]);
    EXPECT_FALSE(FOUND[3]);
    EXPECT_FALSE(FOUND[4]);
    EXPECT_EQ(debugger.FindMemory(ram2, PROCESSOR, 0, 0x2244, false, forward), 01000);
}

TEST_F(PreviewDebuggerTest, CurrentHintUsesCurrentProcessorAndFlags)
{
    preview_debugger::Session debugger(*board);
    auto* cpu = board->GetCPU();
    cpu->GetMemoryController()->SetWord(01000, false, 0001002); // BNE
    cpu->SetPSW(0004); // Z set: branch not taken.
    auto hint = debugger.CurrentHint(preview_debugger::Processor::cpu);
    EXPECT_TRUE(hint.isJump);
    EXPECT_FALSE(hint.jumpPredict);
    ASSERT_GT(hint.count, 0);
    EXPECT_EQ(hint.lines[0], L"Z=1");
    cpu->SetPSW(0);
    hint = debugger.CurrentHint(preview_debugger::Processor::cpu);
    EXPECT_TRUE(hint.jumpPredict);
    EXPECT_EQ(hint.lines[0], L"Z=0");
}

TEST_F(PreviewDebuggerTest, SavesMemoryViewAsLittleEndianAndRejectsBadRanges)
{
    const auto PATH = std::filesystem::temp_directory_path() /
        ("ukncbtl-debug-dump-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
    struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code ec; std::filesystem::remove(path, ec); } } cleanup{PATH};
    preview_debugger::Session debugger(*board);
    using preview_debugger::Processor;
    ASSERT_TRUE(debugger.SaveMemory(PATH, Processor::cpu, 01000, 01004));
    std::ifstream file(PATH, std::ios::binary);
    const std::string BYTES{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    EXPECT_EQ(BYTES, std::string("\x80\x0a\xa0\x00", 4));
    EXPECT_EQ(debugger.SaveMemory(PATH, Processor::cpu, 01000, 01000).error(), preview_debugger::DumpError::invalid_range);
    EXPECT_EQ(debugger.SaveMemory(PATH / "missing", Processor::cpu, 01000, 01002).error(), preview_debugger::DumpError::file_error);
    file.close();
    ASSERT_TRUE(debugger.SaveMemory(PATH, Processor::cpu, 0, 0177777));
    EXPECT_EQ(std::filesystem::file_size(PATH), 65536U);
    board->SetRAMWord(1, 01000, 0x1234); board->SetRAMWord(1, 01002, 0xabcd);
    ASSERT_TRUE(debugger.SaveMemory(PATH, preview_debugger::MemorySource::ram1, Processor::cpu, 01001, 01004));
    std::ifstream raw(PATH, std::ios::binary);
    const std::string RAW_BYTES{std::istreambuf_iterator<char>(raw), std::istreambuf_iterator<char>()};
    EXPECT_EQ(RAW_BYTES, std::string("\x34\x12\xcd\xab", 4));
    raw.close();
    ASSERT_TRUE(debugger.SaveMemory(PATH, preview_debugger::MemorySource::rom, Processor::cpu, 077776, 0100002));
    std::ifstream rom_dump(PATH, std::ios::binary);
    const std::string ROM_BYTES{std::istreambuf_iterator<char>(rom_dump), std::istreambuf_iterator<char>()};
    ASSERT_EQ(ROM_BYTES.size(), 4U);
    EXPECT_EQ(ROM_BYTES.substr(0, 2), std::string("\0\0", 2));
}

TEST_F(PreviewDebuggerTest, BreakpointStopsFrameAndPreservesPermanentEntry)
{
    preview_debugger::Session debugger(*board);
    using preview_debugger::Processor;
    ASSERT_TRUE(debugger.Breakpoints(Processor::cpu).Add(01002));
    debugger.PrepareRun();
    EXPECT_FALSE(debugger.RunFrame());
    EXPECT_EQ(board->GetCPU()->GetPC(), 01002);
    EXPECT_EQ(board->GetCPU()->GetReg(0), 1);
    EXPECT_TRUE(debugger.Breakpoints(Processor::cpu).Contains(01002));
    EXPECT_TRUE(debugger.Breakpoints(Processor::cpu).Remove(01002));
}

TEST_F(PreviewDebuggerTest, StepOverUsesTemporaryBreakpointAndRetainsPermanentTarget)
{
    preview_debugger::Session debugger(*board);
    using preview_debugger::Processor;
    ASSERT_TRUE(debugger.Breakpoints(Processor::cpu).Add(01002));
    ASSERT_TRUE(debugger.StepOver(Processor::cpu));
    EXPECT_FALSE(debugger.RunFrame());
    EXPECT_EQ(board->GetCPU()->GetPC(), 01002);
    EXPECT_TRUE(debugger.Breakpoints(Processor::cpu).Contains(01002));
    ASSERT_TRUE(debugger.StepOver(Processor::cpu));
    EXPECT_FALSE(debugger.RunFrame());
    EXPECT_EQ(board->GetCPU()->GetPC(), 01004);
    EXPECT_FALSE(debugger.Breakpoints(Processor::cpu).Contains(01004));
    EXPECT_TRUE(debugger.Breakpoints(Processor::cpu).Contains(01002));
}

TEST_F(PreviewDebuggerTest, StepOverBranchFallsBackToDebugTick)
{
    preview_debugger::Session debugger(*board);
    board->GetCPU()->GetMemoryController()->SetWord(01000, false, 0000401); // BR +1
    EXPECT_FALSE(debugger.StepOver(preview_debugger::Processor::cpu));
    EXPECT_EQ(board->GetCPU()->GetPC(), 01004);
}

TEST_F(PreviewDebuggerTest, PpuBreakpointStopsTheSelectedProcessor)
{
    board->GetCPU()->SetDCLOPin(true);
    auto* ppu = board->GetPPU();
    ppu->SetACLOPin(true); ppu->SetDCLOPin(false); ppu->SetACLOPin(false); ppu->InterruptProcessing();
    ppu->SetPSW(0200); ppu->SetPC(01000); ppu->SetSP(0400); ppu->ClearInternalTick();
    ppu->GetMemoryController()->SetWord(01000, false, 0005200);
    preview_debugger::Session debugger(*board);
    ASSERT_TRUE(debugger.Breakpoints(preview_debugger::Processor::ppu).Add(01002));
    debugger.PrepareRun();
    EXPECT_FALSE(debugger.RunFrame());
    EXPECT_EQ(ppu->GetPC(), 01002);
    EXPECT_EQ(ppu->GetReg(0), 1);
}

TEST_F(PreviewDebuggerTest, WorkerFrameStopsAtPpuBreakpoint)
{
    board->GetCPU()->SetDCLOPin(true);
    auto* ppu = board->GetPPU();
    ppu->SetACLOPin(true); ppu->SetDCLOPin(false); ppu->SetACLOPin(false); ppu->InterruptProcessing();
    ppu->SetPSW(0200); ppu->SetPC(01000); ppu->SetSP(0400); ppu->ClearInternalTick();
    ppu->GetMemoryController()->SetWord(01000, false, 0005200);
    preview_debugger::Session debugger(*board);
    ASSERT_TRUE(debugger.Breakpoints(preview_debugger::Processor::ppu).Add(01002));
    debugger.PrepareRun();
    FrameWorker worker([&] { return debugger.RunFrame(); });
    ASSERT_TRUE(worker.Start());
    EXPECT_FALSE(worker.Wait());
    EXPECT_EQ(ppu->GetPC(), 01002);
    EXPECT_EQ(ppu->GetReg(0), 1);
}

TEST_F(PreviewDebuggerTest, WorkerFramePublishesHistoryAtBreakpoint)
{
    preview_debugger::Session debugger(*board);
    debugger.SetHistoryEnabled(true);
    ASSERT_TRUE(debugger.Breakpoints(preview_debugger::Processor::cpu).Add(01002));
    debugger.PrepareRun();
    FrameWorker worker([&] { return debugger.RunFrame(); });
    ASSERT_TRUE(worker.Start());
    ASSERT_FALSE(worker.Wait());
    const auto& history = debugger.History();
    ASSERT_EQ(history.Length(true), 1);
    EXPECT_EQ(history.Get(true, 0).pc, 01000);
    EXPECT_EQ(history.Get(true, 0).words[0], 0005200);
    debugger.SetHistoryEnabled(false);
}

TEST_F(PreviewDebuggerTest, WorkerFramesMatchSynchronousExecution)
{
    std::vector<std::uint8_t> initial(UKNCIMAGE_SIZE), expected(UKNCIMAGE_SIZE), actual(UKNCIMAGE_SIZE);
    board->SaveToImage(std::span<std::uint8_t, UKNCIMAGE_SIZE>(initial.data(), initial.size()));
    CMotherboard other;
    other.Reset();
    other.LoadFromImage(std::span<const std::uint8_t, UKNCIMAGE_SIZE>(initial.data(), initial.size()));
    preview_debugger::Session direct(*board), threaded(other);
    FrameWorker worker([&] { return threaded.RunFrame(); });
    for (int i = 0; i < 8; ++i)
    {
        const bool DIRECT_RESULT = direct.RunFrame();
        ASSERT_TRUE(worker.Start());
        ASSERT_EQ(worker.Wait(), DIRECT_RESULT);
    }
    board->SaveToImage(std::span<std::uint8_t, UKNCIMAGE_SIZE>(expected.data(), expected.size()));
    other.SaveToImage(std::span<std::uint8_t, UKNCIMAGE_SIZE>(actual.data(), actual.size()));
    EXPECT_EQ(actual, expected);
}

TEST_F(PreviewDebuggerTest, StoppingStepOverCancelsOnlyTemporaryBreakpoint)
{
    preview_debugger::Session debugger(*board);
    using preview_debugger::Processor;
    ASSERT_TRUE(debugger.Breakpoints(Processor::cpu).Add(01004));
    ASSERT_TRUE(debugger.StepOver(Processor::cpu));
    EXPECT_TRUE(debugger.Breakpoints(Processor::cpu).Contains(01002));
    debugger.Stop();
    EXPECT_FALSE(debugger.Breakpoints(Processor::cpu).Contains(01002));
    EXPECT_TRUE(debugger.Breakpoints(Processor::cpu).Contains(01004));
}

TEST_F(PreviewDebuggerTest, RunToUsesAndCancelsTemporaryTargets)
{
    preview_debugger::Session debugger(*board);
    using preview_debugger::Processor;
    EXPECT_FALSE(debugger.RunTo(Processor::cpu, 01001));
    ASSERT_TRUE(debugger.RunTo(Processor::cpu, 01002));
    EXPECT_FALSE(debugger.RunFrame());
    EXPECT_EQ(board->GetCPU()->GetPC(), 01002);
    EXPECT_FALSE(debugger.Breakpoints(Processor::cpu).Contains(01002));
}

TEST_F(PreviewDebuggerTest, LoadsUnicodeSubtitlesAndKeepsInstructionDecodingIndependent)
{
    const auto PATH = std::filesystem::temp_directory_path() /
        ("ukncbtl-debug-subtitles-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".lst");
    struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code ec; std::filesystem::remove(path, ec); } } cleanup{PATH};
    const auto BYTES = ini_encoding::Encode(L";\u041f\u0440\u0438\u0432\u0435\u0442\r\n001000 .WORD ;\u0414\u0430\u043d\u043d\u044b\u0435\r\n001002 ;next\r\n",
        ini_encoding::Encoding::utf16_le);
    ASSERT_TRUE(BYTES);
    {
        std::ofstream file(PATH, std::ios::binary);
        ASSERT_TRUE(file.write(reinterpret_cast<const char*>(BYTES->data()), static_cast<std::streamsize>(BYTES->size())));
    }
    preview_debugger::Session debugger(*board);
    ASSERT_TRUE(debugger.LoadSubtitles(PATH));
    ASSERT_NE(debugger.SubtitlePath(), nullptr);
    const auto LINES = debugger.Disassemble(preview_debugger::Processor::cpu, 01000, 2, true);
    ASSERT_EQ(LINES.size(), 2U);
    EXPECT_TRUE(LINES[0].data);
    EXPECT_EQ(LINES[0].instruction.mnemonic, L".WORD");
    EXPECT_EQ(LINES[0].blockComment, ";\xd0\x9f\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82");
    EXPECT_EQ(LINES[0].comment, ";\xd0\x94\xd0\xb0\xd0\xbd\xd0\xbd\xd1\x8b\xd0\xb5");
    EXPECT_EQ(LINES[1].address, 01002);
    EXPECT_EQ(LINES[1].comment, ";next");
    EXPECT_EQ(debugger.Disassemble(preview_debugger::Processor::cpu, 01000, 1)[0].instruction.mnemonic, L"INC");
    EXPECT_FALSE(debugger.LoadSubtitles(PATH / "missing"));
    EXPECT_EQ(*debugger.SubtitlePath(), PATH);
    debugger.UnloadSubtitles();
    EXPECT_EQ(debugger.SubtitlePath(), nullptr);
    EXPECT_FALSE(debugger.Disassemble(preview_debugger::Processor::cpu, 01000, 1, true)[0].data);
}
}
