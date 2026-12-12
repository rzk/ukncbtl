/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "PreviewDebugger.h"
#include "util/Profiler.h"
#include "DebugStep.h"
#include "FrameControl.h"
#include "MemoryDump.h"
#include "emubase/Board.h"
#include "emubase/Processor.h"
#include "util/IniEncoding.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <utility>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

std::optional<std::uint16_t> preview_debugger::ParseWord(std::string_view text)
{
    if (text.empty())
    {
        return std::nullopt;
    }
    unsigned value = 0;
    const auto [END, ERROR] = std::from_chars(text.data(), text.data() + text.size(), value, 8);
    if (ERROR != std::errc{} || END != text.data() + text.size() || value > 0177777)
    {
        return std::nullopt;
    }
    return static_cast<std::uint16_t>(value);
}

std::optional<std::uint16_t> preview_debugger::ParseAddress(std::string_view text)
{
    const auto VALUE = ParseWord(text);
    return VALUE && ((*VALUE & 1) == 0) ? VALUE : std::nullopt;
}

std::optional<std::uint16_t> preview_debugger::ParseMemoryValue(std::string_view text, bool hex, bool byteMode)
{
    if (text.empty())
    {
        return std::nullopt;
    }
    unsigned value = 0;
    const auto [END, ERROR] = std::from_chars(text.data(), text.data() + text.size(), value, hex ? 16 : 8);
    if (ERROR != std::errc{} || END != text.data() + text.size() || value > (byteMode ? 0xffU : 0xffffU))
    {
        return std::nullopt;
    }
    return static_cast<std::uint16_t>(value);
}

std::string preview_debugger::FormatValue(std::uint16_t value, bool hex, bool byteMode)
{
    if (byteMode)
    {
        value &= 0xff;
    }
    if (hex)
    {
        return byteMode ? std::format("{:02X}", value) : std::format("{:04X}", value);
    }
    return byteMode ? std::format("{:03o}", value) : std::format("{:06o}", value);
}

std::optional<std::string> preview_debugger::ToUtf8(std::wstring_view text)
{
    const auto BYTES = ini_encoding::Encode(text, ini_encoding::Encoding::utf8);
    if (!BYTES)
    {
        return std::nullopt;
    }
    return std::string(BYTES->begin(), BYTES->end());
}

struct preview_debugger::Session::Comparison
{
    std::array<std::array<std::uint16_t, 11>, 2> registers{};
    // One view each for CPU, PPU, the three raw RAM planes, and ROM.
    std::array<std::unique_ptr<const MemoryView>, 6> memory;
};

preview_debugger::Session::Session(CMotherboard& board) : board_(board) {}

preview_debugger::Session::~Session()
{
    StopTrace();
    SetHistoryEnabled(false);
    board_.SetCPUBreakpoints({}); board_.SetPPUBreakpoints({});
}
CProcessor& preview_debugger::Session::GetProcessor(Processor which) const
{ return *(which == Processor::cpu ? board_.GetCPU() : board_.GetPPU()); }
BreakpointSet& preview_debugger::Session::Breakpoints(Processor which)
{ return which == Processor::cpu ? cpu_ : ppu_; }
std::uint16_t preview_debugger::Session::ReadWord(Processor which, std::uint16_t address, bool instruction) const
{
    auto& processor = GetProcessor(which);
    return processor.GetMemoryController()->GetWordView(address, processor.IsHaltMode(), instruction).value;
}
std::uint16_t preview_debugger::Session::ReadPort(Processor which, std::uint16_t address) const
{ return GetProcessor(which).GetMemoryControllerConst()->GetPortView(address); }

std::optional<std::uint16_t> preview_debugger::Session::InspectMemory(
    MemorySource source, Processor selected, std::uint16_t address, bool byteMode) const
{
    const auto ALIGNED = static_cast<std::uint16_t>(address & 0xfffe);
    if (!byteMode && address != ALIGNED)
    {
        return std::nullopt;
    }
    std::uint16_t word = 0;
    if (source == MemorySource::ram0 || source == MemorySource::ram1 || source == MemorySource::ram2)
    {
        word = board_.GetRAMWord(static_cast<int>(source) - static_cast<int>(MemorySource::ram0), ALIGNED);
    }
    else if (source == MemorySource::rom)
    {
        if (ALIGNED < 0100000)
        {
            return std::nullopt;
        }
        word = board_.GetROMWord(static_cast<std::uint16_t>(ALIGNED - 0100000));
    }
    else if (source == MemorySource::selected || source == MemorySource::cpu || source == MemorySource::ppu)
    {
        const auto WHICH = source == MemorySource::selected ? selected :
            source == MemorySource::cpu ? Processor::cpu : Processor::ppu;
        const auto& processor = GetProcessor(WHICH);
        const auto VIEW = processor.GetMemoryControllerConst()->GetWordView(ALIGNED, processor.IsHaltMode(), false);
        if (VIEW.addressType >= ADDRTYPE_IO)
        {
            return std::nullopt;
        }
        word = VIEW.value;
    }
    else
    {
        return std::nullopt;
    }
    return byteMode ? static_cast<std::uint16_t>((word >> ((address & 1) * 8)) & 0xff) : word;
}

namespace
{
template<class Read>
std::optional<std::uint16_t> FindValue(std::uint16_t start, std::uint16_t value,
    bool byteMode, preview_debugger::SearchDirection direction, Read read)
{
    UKNC_PROFILE_SCOPE("Debugger memory search");
    if ((!byteMode && (start & 1)) || (byteMode && value > 0xff))
    {
        return std::nullopt;
    }
    const int STRIDE = byteMode ? 1 : 2;
    const int DELTA = direction == preview_debugger::SearchDirection::forward ? STRIDE : -STRIDE;
    auto address = start;
    for (unsigned index = 0; index < 65536U / STRIDE; ++index)
    {
        address = static_cast<std::uint16_t>(address + DELTA);
        if (const auto CELL = read(address); CELL && *CELL == value)
        {
            return address;
        }
    }
    return std::nullopt;
}
}

std::optional<std::uint16_t> preview_debugger::Session::FindMemory(MemorySource source, Processor selected,
    std::uint16_t start, std::uint16_t value, bool byteMode, SearchDirection direction) const
{
    return FindValue(start, value, byteMode, direction,
        [&](auto address) { return InspectMemory(source, selected, address, byteMode); });
}

std::optional<std::uint16_t> preview_debugger::MemoryView::Inspect(std::uint16_t address, bool byteMode) const
{
    if ((!byteMode && ((address & 1) != 0)) || !readable_[address / 2])
    {
        return std::nullopt;
    }
    if (byteMode)
    {
        return bytes_[address];
    }
    return static_cast<std::uint16_t>(bytes_[address] | (bytes_[address + 1] << 8));
}

std::optional<std::uint16_t> preview_debugger::MemoryView::Find(
    std::uint16_t start, std::uint16_t value, bool byteMode, SearchDirection direction) const
{
    return FindValue(start, value, byteMode, direction, [&](auto address) { return Inspect(address, byteMode); });
}

std::unique_ptr<const preview_debugger::MemoryView> preview_debugger::Session::CaptureMemoryView(
    MemorySource source, Processor selected) const
{
    UKNC_PROFILE_SCOPE("Debugger memory capture");
    auto capture = std::make_unique<MemoryView>();
    const auto STORE = [&](unsigned address, std::uint16_t value) {
        capture->bytes_[address] = static_cast<std::uint8_t>(value);
        capture->bytes_[address + 1] = static_cast<std::uint8_t>(value >> 8);
        capture->readable_.set(address / 2);
    };
    if (source == MemorySource::ram0 || source == MemorySource::ram1 || source == MemorySource::ram2)
    {
        const int PLANE = static_cast<int>(source) - static_cast<int>(MemorySource::ram0);
        std::ranges::copy(board_.RAMPlane(PLANE), capture->bytes_.begin());
        capture->readable_.set();
    }
    else if (source == MemorySource::rom)
    {
        for (unsigned address = 0100000; address < capture->bytes_.size(); address += 2)
        {
            STORE(address, board_.GetROMWord(static_cast<std::uint16_t>(address - 0100000)));
        }
    }
    else if (source == MemorySource::selected || source == MemorySource::cpu || source == MemorySource::ppu)
    {
        const auto WHICH = source == MemorySource::selected ? selected :
            source == MemorySource::cpu ? Processor::cpu : Processor::ppu;
        const auto& processor = GetProcessor(WHICH);
        const auto& memory = *processor.GetMemoryControllerConst();
        const bool HALT = processor.IsHaltMode();
        for (unsigned address = 0; address < capture->bytes_.size(); address += 2)
        {
            const auto CELL = memory.GetWordView(static_cast<std::uint16_t>(address), HALT, false);
            if (CELL.addressType < ADDRTYPE_IO)
            {
                STORE(address, CELL.value);
            }
        }
    }
    return capture;
}

namespace
{
constexpr std::array comparisonSources{preview_debugger::MemorySource::cpu, preview_debugger::MemorySource::ppu,
    preview_debugger::MemorySource::ram0, preview_debugger::MemorySource::ram1,
    preview_debugger::MemorySource::ram2, preview_debugger::MemorySource::rom};

std::uint16_t RegisterValue(const CProcessor& processor, int index)
{
    if (index < 8)
    {
        return processor.GetReg(index);
    }
    if (index == 8)
    {
        return processor.GetPSW();
    }
    if (index == 9)
    {
        return processor.GetCPC();
    }
    return processor.GetCPSW();
}
}

void preview_debugger::Session::CaptureComparison()
{
    auto capture = std::make_unique<Comparison>();
    for (int processor = 0; processor < 2; ++processor)
    {
        capture->registers[processor] = CaptureRegisters((processor != 0) ? Processor::ppu : Processor::cpu);
    }
    for (std::size_t view = 0; view < comparisonSources.size(); ++view)
    {
        capture->memory[view] = CaptureMemoryView(comparisonSources[view], Processor::cpu);
    }
    comparison_ = std::move(capture);
}

void preview_debugger::Session::ClearComparison() { comparison_.reset(); }
bool preview_debugger::Session::HasComparison() const { return static_cast<bool>(comparison_); }

std::array<std::uint16_t, 11> preview_debugger::Session::CaptureRegisters(Processor which) const
{
    const auto& processor = GetProcessor(which);
    std::array<std::uint16_t, 11> values{};
    for (int index = 0; index < static_cast<int>(values.size()); ++index)
    {
        values[index] = RegisterValue(processor, index);
    }
    return values;
}

bool preview_debugger::Session::RegisterChanged(Processor which, int index) const
{
    if (!comparison_ || index < 0 || index >= 11)
    {
        return false;
    }
    const auto PROCESSOR = which == Processor::cpu ? 0 : 1;
    return comparison_->registers[PROCESSOR][index] != RegisterValue(GetProcessor(which), index);
}

bool preview_debugger::Session::MemoryChanged(MemorySource source, Processor selected,
    std::uint16_t address, bool byteMode) const
{
    if (!comparison_ || (!byteMode && ((address & 1) != 0)))
    {
        return false;
    }
    if (source == MemorySource::selected)
    {
        source = selected == Processor::cpu ? MemorySource::cpu : MemorySource::ppu;
    }
    const auto IT = std::find(comparisonSources.begin(), comparisonSources.end(), source);
    if (IT == comparisonSources.end())
    {
        return false;
    }
    const auto VIEW = static_cast<std::size_t>(IT - comparisonSources.begin());
    const auto PREVIOUS = comparison_->memory[VIEW]->Inspect(address, byteMode);
    const auto CURRENT = InspectMemory(source, selected, address, byteMode);
    return PREVIOUS && CURRENT && *PREVIOUS != *CURRENT;
}

DisasmHint preview_debugger::Session::CurrentHint(Processor which) const
{
    const auto& processor = GetProcessor(which);
    const auto* memory = processor.GetMemoryControllerConst();
    const auto PC = processor.GetPC();
    const std::array<std::uint16_t, 3> WORDS{
        ReadWord(which, PC, true), ReadWord(which, static_cast<std::uint16_t>(PC + 2), true),
        ReadWord(which, static_cast<std::uint16_t>(PC + 4), true)};
    return Disasm_GetHint(WORDS, processor, *memory);
}

bool preview_debugger::Session::WriteRegister(Processor which, int index, std::uint16_t value)
{
    auto& processor = GetProcessor(which);
    if (index == 8)
    {
        processor.SetPSW(value);
    }
    else if (index >= 0 && index < 8)
    {
        processor.SetReg(index, value);
    }
    else
    {
        return false;
    }
    return true;
}
bool preview_debugger::Session::WriteMemory(Processor which, std::uint16_t address, std::uint16_t value)
{
    return WriteMemory(MemorySource::selected, which, address, value, false);
}
bool preview_debugger::Session::WriteMemory(MemorySource source, Processor selected,
    std::uint16_t address, std::uint16_t value, bool byteMode)
{
    if ((!byteMode && ((address & 1) != 0)) || (byteMode && value > 0xff))
    {
        return false;
    }
    if (source == MemorySource::ram0 || source == MemorySource::ram1 || source == MemorySource::ram2)
    {
        const int PLANE = static_cast<int>(source) - static_cast<int>(MemorySource::ram0);
        if (byteMode)
        {
            board_.SetRAMByte(PLANE, address, static_cast<std::uint8_t>(value));
        }
        else
        {
            board_.SetRAMWord(PLANE, address, value);
        }
        return true;
    }
    if (source != MemorySource::selected && source != MemorySource::cpu && source != MemorySource::ppu)
    {
        return false;
    }
    const auto WHICH = source == MemorySource::selected ? selected : source == MemorySource::cpu ? Processor::cpu : Processor::ppu;
    auto& processor = GetProcessor(WHICH);
    auto* memory = processor.GetMemoryController();
    const auto TYPE = memory->GetWordView(static_cast<std::uint16_t>(address & 0xfffe), processor.IsHaltMode(), false).addressType;
    if (TYPE != ADDRTYPE_RAM0 && TYPE != ADDRTYPE_RAM1 && TYPE != ADDRTYPE_RAM2 && TYPE != ADDRTYPE_RAM12)
    {
        return false;
    }
    if (byteMode)
    {
        memory->SetByte(address, processor.IsHaltMode(), static_cast<std::uint8_t>(value));
    }
    else
    {
        memory->SetWord(address, processor.IsHaltMode(), value);
    }
    return true;
}
std::expected<void, preview_debugger::DumpError> preview_debugger::Session::SaveMemory(
    const std::filesystem::path& path, Processor which, std::uint16_t start, std::uint16_t end) const
{
    return SaveMemory(path, MemorySource::selected, which, start, end);
}
std::expected<void, preview_debugger::DumpError> preview_debugger::Session::SaveMemory(
    const std::filesystem::path& path, MemorySource source, Processor selected, std::uint16_t start, std::uint16_t end) const
{
    auto words = CaptureMemory(source, selected, start, end);
    if (!words)
    {
        return std::unexpected(words.error());
    }
    if (!memory_dump::Save(path, *words))
    {
        return std::unexpected(DumpError::file_error);
    }
    return {};
}

std::expected<std::vector<std::uint16_t>, preview_debugger::DumpError> preview_debugger::Session::CaptureMemory(
    MemorySource source, Processor selected, std::uint16_t start, std::uint16_t end) const
{
    UKNC_PROFILE_SCOPE("Capture debugger memory dump");
    const auto RANGE = memory_dump::Range(start, end);
    if (!RANGE || static_cast<int>(source) < static_cast<int>(MemorySource::selected) ||
        static_cast<int>(source) > static_cast<int>(MemorySource::rom))
    {
        return std::unexpected(DumpError::invalid_range);
    }
    std::vector<std::uint16_t> words(RANGE->Count());
    for (std::size_t index = 0; index < words.size(); ++index)
    {
        words[index] = InspectMemory(source, selected, static_cast<std::uint16_t>((RANGE->first + index) * 2), false).value_or(0);
    }
    return words;
}
std::vector<preview_debugger::Line> preview_debugger::Session::Disassemble(Processor which, std::uint16_t address,
    unsigned count, bool useSubtitles) const
{
    std::vector<Line> lines;
    lines.reserve(count);
    for (unsigned index = 0; index < count; ++index)
    {
        std::array<std::uint16_t, 3> words{};
        for (unsigned word = 0; word < words.size(); ++word)
        {
            words[word] = ReadWord(which, static_cast<std::uint16_t>(address + (word * 2)), true);
        }
        const auto* block = useSubtitles ? subtitles::Find(subtitles_, address, DisasmSubtitleType::blockComment) : nullptr;
        const auto* subtitle = useSubtitles ? subtitles::Find(subtitles_, address,
            DisasmSubtitleType::comment | DisasmSubtitleType::data) : nullptr;
        const bool DATA = (subtitle != nullptr) && MatchesSubtitleType(subtitle->type, DisasmSubtitleType::data);
        auto decoded = DATA ? std::optional{DisassembledInstruction{.mnemonic = L".WORD", .argument = std::format(L"{:06o}", words[0]), .length = 1}} : DisassembleInstruction(words, address);
        if (!decoded)
        {
            break;
        }
        const auto LENGTH = decoded->length;
        lines.push_back({.address = address, .word = words[0], .instruction = std::move(*decoded), .blockComment = block ? ToUtf8(block->comment).value_or("?") : "", .comment = subtitle ? ToUtf8(subtitle->comment).value_or("?") : "", .data = DATA});
        address = static_cast<std::uint16_t>(address + (LENGTH * 2));
    }
    return lines;
}
std::expected<void, subtitles::FileError> preview_debugger::Session::LoadSubtitles(const std::filesystem::path& path)
{
    auto loaded = subtitles::LoadFile(path);
    if (!loaded)
    {
        return std::unexpected(loaded.error());
    }
    SetSubtitles(path, std::move(*loaded));
    return {};
}
void preview_debugger::Session::SetSubtitles(std::filesystem::path path, std::vector<DisasmSubtitleItem> items)
{
    subtitles_ = std::move(items); subtitlePath_ = std::move(path); subtitlesLoaded_ = true;
}
void preview_debugger::Session::UnloadSubtitles()
{ subtitles_.clear(); subtitlePath_.clear(); subtitlesLoaded_ = false; }
void preview_debugger::Session::PrepareRun() { frame_control::PrepareRun(board_, cpu_, ppu_); }
void preview_debugger::Session::Stop() { frame_control::CancelTemporaryBreakpoints(cpu_, ppu_); }
void preview_debugger::Session::Step() { Stop(); board_.DebugTicks(); }
bool preview_debugger::Session::StepOver(Processor which)
{
    Stop();
    const auto PC = GetProcessor(which).GetPC();
    const auto LINES = Disassemble(which, PC, 1);
    const auto TARGET = LINES.empty() ? std::nullopt : debug_step::StepOverTarget(LINES[0].word, PC, LINES[0].instruction.length);
    if (!TARGET || *TARGET == BreakpointSet::NoBreakpoint) { Step(); return false; }
    Breakpoints(which).SetTemporary(*TARGET);
    PrepareRun();
    return true;
}
bool preview_debugger::Session::RunFrame()
{
    trace_.BeginFrame();
    try
    {
        const bool COMPLETED = frame_control::RunFrame(board_, cpu_, ppu_);
        trace_.EndFrame();
        return COMPLETED;
    }
    catch (...)
    {
        trace_.EndFrame();
        throw;
    }
}
bool preview_debugger::Session::RunTo(Processor which, std::uint16_t address)
{
    if (((address & 1) != 0) || address == BreakpointSet::NoBreakpoint)
    {
        return false;
    }
    Stop(); Breakpoints(which).SetTemporary(address); PrepareRun();
    return true;
}

void preview_debugger::Session::SetHistoryEnabled(bool enabled)
{
    if (historyEnabled_ == enabled)
    {
        return;
    }
    historyEnabled_ = enabled;
    UpdateCallbacks();
}

void preview_debugger::Session::UpdateCallbacks()
{
    const bool ENABLED = historyEnabled_ || trace_.Active();
    board_.SetInstructionCallbackWithContext(ENABLED ? OnInstruction : nullptr, ENABLED ? this : nullptr);
    board_.SetInterruptCallbackWithContext(ENABLED ? OnInterrupt : nullptr, ENABLED ? this : nullptr);
    const bool FLOPPY = (trace_.Mask() & TraceFloppy) != 0;
    board_.SetFloppyTraceCallback(FLOPPY ? OnFloppyTrace : nullptr, FLOPPY ? this : nullptr);
}

bool preview_debugger::Session::StartTrace(const std::filesystem::path& path, std::uint16_t mask)
{
    if (!trace_.Start(path, mask))
    {
        return false;
    }
    UpdateCallbacks();
    return true;
}

bool preview_debugger::Session::SetTraceMask(std::uint16_t mask)
{
    if (!trace_.SetMask(mask))
    {
        return false;
    }
    UpdateCallbacks();
    return true;
}

void preview_debugger::Session::StopTrace()
{
    trace_.Stop();
    UpdateCallbacks();
}

bool preview_debugger::Session::TakeTraceError()
{
    if (!trace_.TakeError())
    {
        return false;
    }
    UpdateCallbacks();
    return true;
}

void preview_debugger::Session::OnFloppyTrace(void* context, std::wstring_view text)
{
    auto& session = *static_cast<Session*>(context);
    if ((session.trace_.Mask() & TraceFloppy) == 0)
    {
        return;
    }
    auto utf8 = ToUtf8(text);
    if (utf8)
    {
        session.trace_.Record(std::move(*utf8));
    }
    else
    {
        session.trace_.ReportError();
    }
}

void preview_debugger::Session::OnInstruction(void* context, const CProcessor* processor, std::uint16_t address, std::uint16_t opcode)
{
    auto& session = *static_cast<Session*>(context);
    const bool cpu = processor == session.board_.GetCPU();
    const bool tracing = (session.trace_.Mask() & (cpu ? TraceInstructionsCpu : TraceInstructionsPpu)) != 0;
    if (!session.historyEnabled_ && !tracing)
    {
        return;
    }
    const auto* memory = processor->GetMemoryControllerConst();
    const bool HALT = processor->IsHaltMode();
    const std::array<std::uint16_t, 3> WORDS{opcode,
        memory->GetWordView(static_cast<std::uint16_t>(address + 2), HALT, true).value,
        memory->GetWordView(static_cast<std::uint16_t>(address + 4), HALT, true).value};
    if (session.historyEnabled_)
    {
        session.history_.RecordInstruction(cpu, address, WORDS, processor->GetPSW());
    }
    if (tracing)
    {
        session.trace_.Record(TraceOutput::Instruction{.cpu = cpu, .address = address, .words = WORDS});
    }
}

void preview_debugger::Session::OnInterrupt(void* context, const CProcessor* processor, std::uint16_t oldPc, std::uint16_t vector)
{
    auto& session = *static_cast<Session*>(context);
    const bool cpu = processor == session.board_.GetCPU();
    if (session.historyEnabled_)
    {
        session.history_.RecordInterrupt(cpu, oldPc, vector, processor->GetPC(), processor->GetPSW());
    }
    if ((session.trace_.Mask() & (cpu ? TraceInterruptsCpu : TraceInterruptsPpu)) != 0)
    {
        session.trace_.Record(std::format("{}\t{:06o}\tINT\t{:06o}\t{}\t{:06o}\n", cpu ? "CPU" : "PPU", oldPc,
            vector, ToUtf8(InstructionHistory::InterruptName(vector)).value_or("?"), processor->GetPC()));
    }
}
