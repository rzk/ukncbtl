/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include "DisplayListDump.h"
#include "emubase/Board.h"
#include "emubase/Processor.h"
#include "util/Profiler.h"
#include <format>

namespace sdl_frontend
{
Session::MemorySearchContext Session::SearchContext()
{
    using enum preview_debugger::MemorySource;
    const auto source = static_cast<preview_debugger::MemorySource>(resources.settings.memorySource);
    const auto resolved =
        source == selected ? (debugProcessor == preview_debugger::Processor::cpu ? cpu : ppu) : source;
    return MemorySearchContext{resolved, resources.settings.memoryBytes, resources.settings.memoryHex, memoryAddress,
                               memorySearchValue};
}

bool Session::CaptureComparison()
{
    const bool captured = RunBoardOperation([&] {
        resources.debugger.CaptureComparison();
        return true;
    });
    if (!captured) ReportActionError("Could not capture the debugger comparison baseline.");
    return captured;
}

bool Session::StartMemorySearch(std::uint16_t address, std::uint16_t value, preview_debugger::SearchDirection direction)
{
    if (memorySearch.Pending()) return false;
    const auto context = SearchContext();
    std::unique_ptr<const preview_debugger::MemoryView> captured;
    if (!RunBoardOperation([&] {
            captured = resources.debugger.CaptureMemoryView(context.source, debugProcessor);
            return true;
        }))
        return false;
    try
    {
        memorySearch.Start([captured = std::move(captured), address, value, bytes = context.bytes, direction] {
            return captured->Find(address, value, bytes, direction);
        });
        pendingSearch = context;
        memoryError.clear();
        return true;
    }
    catch (const std::exception&)
    {
        return false;
    }
}

bool Session::CollectMemorySearch()
{
    if (pendingSearch && (!showDebugger || *pendingSearch != SearchContext())) pendingSearch.reset();
    if (!memorySearch.Ready()) return false;
    const bool apply = std::exchange(pendingSearch, std::nullopt).has_value();
    try
    {
        const auto found = memorySearch.Take();
        if (apply)
        {
            if (found)
            {
                WriteOctalAddress(memoryAddress, *found);
                memoryError.clear();
            }
            else
                memoryError = "Value not found in the captured memory.";
        }
    }
    catch (const std::exception&)
    {
        if (apply) memoryError = "Could not search memory.";
    }
    return true;
}

void Session::StepMachine(bool over, frame_pacing::Clock::time_point now)
{
    if (frameFailure.Failed()) return;
    bool resume = false;
    if (RunDebuggerCommand([&] {
            if (over)
                resume = resources.debugger.StepOver(debugProcessor);
            else
                resources.debugger.Step();
        }) &&
        resume)
        StartMachine(now);
}

preview_console::Action Session::SubmitConsoleCommand(std::string_view command)
{
    auto action = preview_console::Action::none;
    (void)RunDebuggerCommand([&] { action = console.Submit(command, resources.debugger, debugProcessor, running); });
    return action;
}

bool Session::StartTrace(const std::filesystem::path& path, std::uint16_t mask)
{
    return RunBoardOperation([&] { return resources.debugger.StartTrace(path, mask); });
}

bool Session::ClearTrace()
{
    const bool cleared = RunBoardOperation([&] { return resources.debugger.ClearTrace(); });
    if (!cleared) ReportActionError("Could not clear the trace.");
    return cleared;
}

bool Session::StopTrace()
{
    const bool stopped = RunBoardOperation([&] {
        resources.debugger.StopTrace();
        return true;
    });
    if (!stopped) ReportActionError("Could not stop the trace.");
    return stopped;
}

void Session::DrawDebugger(frame_pacing::Clock::time_point started)
{
    if (showDebugger)
    {
        UKNC_PROFILE_SCOPE("Draw debugger");
        ImGui::SetNextWindowSize(ImVec2(520, 540), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Debugger", &showDebugger))
        {
            DrawDebuggerControls(started);
            const auto& processor = resources.debugger.GetProcessor(debugProcessor);
            DrawRegisters(processor);
            DrawBreakpoints(started);
            DrawDisassembly(processor, started);
            DrawStack(processor);
            DrawMemory();
            DrawPorts();
            DrawInstructionHistory();
            DrawDisplayList();
        }
        ImGui::End();
    }
}

void Session::CopyValueMenu(std::uint16_t value, bool byteMode)
{
    for (const bool hex : {false, true})
    {
        if (ImGui::MenuItem(hex ? "Copy value (hex)" : "Copy value (octal)"))
        {
            const auto text = preview_debugger::FormatValue(value, hex, byteMode);
            if (!clipboardCopy.SetText(text.c_str()))
            {
                actionError = "Could not copy the debugger value to the clipboard.";
                showActionError = true;
            }
        }
    }
}

void Session::CopyAddressMenu(std::uint16_t address)
{
    for (const bool hex : {false, true})
    {
        if (ImGui::MenuItem(hex ? "Copy address (hex)" : "Copy address (octal)"))
        {
            const auto text = preview_debugger::FormatValue(address, hex);
            if (!clipboardCopy.SetText(text.c_str()))
            {
                actionError = "Could not copy the debugger address to the clipboard.";
                showActionError = true;
            }
        }
    }
}

void Session::ShowMemoryAddress(std::uint16_t address)
{
    WriteOctalAddress(memoryAddress, address);
    if (resources.settings.memorySource != static_cast<int>(preview_debugger::MemorySource::selected))
    {
        resources.settings.memorySource = static_cast<int>(preview_debugger::MemorySource::selected);
        settingsDirty = true;
    }
    if ((address & 1) && !resources.settings.memoryBytes)
    {
        resources.settings.memoryBytes = true;
        settingsDirty = true;
    }
    openMemory = true;
}

void Session::DrawDebuggerControls(frame_pacing::Clock::time_point started)
{
    if (ImGui::RadioButton("CPU", debugProcessor == preview_debugger::Processor::cpu))
        debugProcessor = preview_debugger::Processor::cpu;
    ImGui::SameLine();
    if (ImGui::RadioButton("PPU", debugProcessor == preview_debugger::Processor::ppu))
        debugProcessor = preview_debugger::Processor::ppu;
    ImGui::SameLine();
    if (ImGui::Button(running ? "Pause" : "Run"))
    {
        if (running)
            PauseMachine();
        else
            StartMachine(started);
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(running || frameFailure.Failed());
    if (ImGui::Button("Step")) StepMachine(false, started);
    ImGui::SameLine();
    if (ImGui::Button("Step over")) StepMachine(true, started);
    ImGui::EndDisabled();
    ImGui::TextDisabled("Step advances both processors.");
    ImGui::BeginDisabled(running);
    if (ImGui::Button("Capture comparison baseline")) (void)CaptureComparison();
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!resources.debugger.HasComparison());
    if (ImGui::Button("Clear comparison")) resources.debugger.ClearComparison();
    ImGui::EndDisabled();
    ImGui::TextDisabled(resources.debugger.HasComparison()
                            ? "Highlighted values differ from the captured baseline."
                            : "Pause and capture a baseline to compare registers and memory.");
}

void Session::DrawRegisters(const CProcessor& processor)
{
    constexpr std::array registerNames{"R0", "R1", "R2", "R3", "R4", "R5", "SP", "PC"};
    for (int reg = 0; reg < 8; ++reg)
    {
        ImGui::PushID(reg);
        if (reg % 4) ImGui::SameLine();
        const bool changed = resources.debugger.RegisterChanged(debugProcessor, reg);
        if (changed) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram));
        ImGui::Text("%s: %06o", registerNames[reg], static_cast<unsigned>(processor.GetReg(reg)));
        if (changed) ImGui::PopStyleColor();
        if (ImGui::BeginPopupContextItem("register-context"))
        {
            CopyValueMenu(processor.GetReg(reg));
            if (ImGui::MenuItem("Show address in memory")) ShowMemoryAddress(processor.GetReg(reg));
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    const std::array statusValues{processor.GetPSW(), processor.GetCPC(), processor.GetCPSW()};
    constexpr std::array statusNames{"PSW", "CPC", "CPSW"};
    for (int index = 0; index < 3; ++index)
    {
        ImGui::PushID(index);
        if (index) ImGui::SameLine();
        const bool changed = resources.debugger.RegisterChanged(debugProcessor, index + 8);
        if (changed) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram));
        ImGui::Text("%s: %06o", statusNames[index], static_cast<unsigned>(statusValues[index]));
        if (changed) ImGui::PopStyleColor();
        if (ImGui::BeginPopupContextItem("status-context"))
        {
            CopyValueMenu(statusValues[index]);
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(processor.IsHaltMode() ? "HALT" : "USER");
    if (smokeOptions.enabled) ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    if (ImGui::CollapsingHeader("Edit registers (octal; paused)"))
    {
        constexpr std::array names{"R0", "R1", "R2", "R3", "R4", "R5", "SP", "PC", "PSW"};
        ImGui::BeginDisabled(running);
        ImGui::SetNextItemWidth(90);
        ImGui::Combo("##register", &registerIndex, names.data(), static_cast<int>(names.size()));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(110);
        ImGui::InputText("##register-value", registerValue.data(), registerValue.size(),
                         ImGuiInputTextFlags_CharsDecimal);
        ImGui::SameLine();
        if (ImGui::Button("Set register"))
        {
            const auto value = preview_debugger::ParseWord(registerValue.data());
            if (!value || !resources.debugger.WriteRegister(debugProcessor, registerIndex, *value))
                registerError = "Enter an octal value from 000000 to 177777.";
            else
                registerError.clear();
        }
        ImGui::EndDisabled();
        if (!registerError.empty()) ImGui::TextWrapped("%s", registerError.c_str());
    }
}

void Session::DrawBreakpoints(frame_pacing::Clock::time_point started)
{
    ImGui::SeparatorText("Breakpoints (octal; pause to edit)");
    ImGui::BeginDisabled(running);
    ImGui::SetNextItemWidth(110);
    ImGui::InputText("##breakpoint", breakpointAddress.data(), breakpointAddress.size(),
                     ImGuiInputTextFlags_CharsDecimal);
    ImGui::SameLine();
    if (ImGui::Button("Add"))
    {
        const auto address = preview_debugger::ParseAddress(breakpointAddress.data());
        if (!address || !resources.debugger.Breakpoints(debugProcessor).Add(*address))
            debuggerError = "Enter an even octal address; duplicates and full lists are rejected.";
        else
            debuggerError.clear();
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear all"))
    {
        resources.debugger.Breakpoints(debugProcessor).Clear();
        debuggerError.clear();
    }
    ImGui::SameLine();
    if (ImGui::Button("Run to"))
    {
        const auto address = preview_debugger::ParseAddress(breakpointAddress.data());
        if (!address || !resources.debugger.RunTo(debugProcessor, *address))
            debuggerError = "Enter an even octal address.";
        else
        {
            debuggerError.clear();
            StartMachine(started);
        }
    }
    if (!debuggerError.empty()) ImGui::TextWrapped("%s", debuggerError.c_str());
    const auto addresses = resources.debugger.Breakpoints(debugProcessor).Addresses();
    std::optional<std::uint16_t> remove;
    for (const auto address : addresses)
    {
        ImGui::PushID(static_cast<int>(address));
        ImGui::Text("%06o", static_cast<unsigned>(address));
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove")) remove = address;
        ImGui::PopID();
    }
    if (remove) (void)resources.debugger.Breakpoints(debugProcessor).Remove(*remove);
    ImGui::EndDisabled();
}

void Session::DrawDisassembly(const CProcessor& processor, frame_pacing::Clock::time_point started)
{
    UKNC_PROFILE_SCOPE("Draw debugger disassembly");
    ImGui::SeparatorText("Disassembly");
    ImGui::Checkbox("Follow PC", &followPc);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(100);
    ImGui::InputText("##disasm-address", disasmAddress.data(), disasmAddress.size(), ImGuiInputTextFlags_CharsDecimal);
    ImGui::SameLine();
    if (ImGui::Button("Go"))
    {
        const auto address = preview_debugger::ParseAddress(disasmAddress.data());
        if (!address)
            disasmError = "Enter an even octal address.";
        else
        {
            disasmBase = *address;
            followPc = false;
            disasmError.clear();
        }
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(fileDialog->Pending() || subtitleLoad.Pending());
    if (ImGui::Button("Load subtitles..."))
        if (!sdl_file_dialog::OpenSubtitles(fileDialog, *resources.window))
        {
            actionError = "Could not open the file dialog.";
            showActionError = true;
        }
    ImGui::EndDisabled();
    if (const auto* path = resources.debugger.SubtitlePath())
    {
        const auto text = path->u8string();
        ImGui::TextUnformatted(reinterpret_cast<const char*>(text.c_str()));
        ImGui::SameLine();
        if (ImGui::SmallButton("Unload subtitles"))
        {
            subtitleLoad.Cancel();
            resources.debugger.UnloadSubtitles();
        }
    }
    if (subtitleLoad.Pending())
    {
        if (subtitleLoad.Cancelled())
            ImGui::TextDisabled("Canceling subtitle load...");
        else if (ImGui::SmallButton("Cancel subtitle load"))
            subtitleLoad.Cancel();
    }
    if (!disasmError.empty()) ImGui::TextWrapped("%s", disasmError.c_str());
    const auto hint = resources.debugger.CurrentHint(debugProcessor);
    for (int index = 0; index < hint.count; ++index)
    {
        const auto text = preview_debugger::ToUtf8(hint.lines[index]).value_or("?");
        ImGui::TextWrapped("%s", text.c_str());
    }
    const auto baseAddress = followPc ? processor.GetPC() : disasmBase;
    for (const auto& line : resources.debugger.Disassemble(debugProcessor, baseAddress, 12, true))
    {
        ImGui::PushID(static_cast<int>(line.address));
        const auto ascii = [](const std::wstring& text) {
            std::string result;
            for (const auto ch : text)
                result.push_back(ch >= 0 && ch < 128 ? static_cast<char>(ch) : '?');
            return result;
        };
        const auto mnemonic = ascii(line.instruction.mnemonic);
        const auto argument = ascii(line.instruction.argument);
        if (!line.blockComment.empty()) ImGui::TextUnformatted(line.blockComment.c_str());
        ImGui::Text("%06o  %06o  %-8s %s %s", static_cast<unsigned>(line.address), static_cast<unsigned>(line.word),
                    mnemonic.c_str(), argument.c_str(), line.comment.c_str());
        if (ImGui::BeginPopupContextItem("disassembly-context"))
        {
            CopyAddressMenu(line.address);
            CopyValueMenu(line.word);
            if (ImGui::MenuItem("Show address in memory")) ShowMemoryAddress(line.address);
            ImGui::Separator();
            auto& breakpoints = resources.debugger.Breakpoints(debugProcessor);
            const bool present = breakpoints.Contains(line.address);
            if (ImGui::MenuItem(present ? "Remove breakpoint" : "Add breakpoint", nullptr, false,
                                !running && !(line.address & 1)))
            {
                const bool changed = present ? breakpoints.Remove(line.address) : breakpoints.Add(line.address);
                if (!changed)
                    debuggerError = "Could not change the breakpoint; the list may be full.";
                else
                    debuggerError.clear();
            }
            if (ImGui::MenuItem("Run to address", nullptr, false, !running && !(line.address & 1)))
            {
                if (resources.debugger.RunTo(debugProcessor, line.address))
                    StartMachine(started);
                else
                    debuggerError = "Could not run to this address.";
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    if (!followPc)
    {
        if (ImGui::Button("Previous word")) disasmBase = static_cast<std::uint16_t>(disasmBase - 2);
        ImGui::SameLine();
        if (ImGui::Button("Next word")) disasmBase = static_cast<std::uint16_t>(disasmBase + 2);
    }
}

void Session::DrawStack(const CProcessor& processor)
{
    if (smokeOptions.enabled) ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    if (ImGui::CollapsingHeader("Stack (octal)"))
    {
        const auto sp = static_cast<std::uint16_t>(processor.GetSP() & 0xfffe);
        for (int offset = -8; offset < 8; ++offset)
        {
            const auto address = static_cast<std::uint16_t>(sp + offset * 2);
            const auto value = resources.debugger.InspectMemory(preview_debugger::MemorySource::selected,
                                                                debugProcessor, address, false);
            ImGui::PushID(offset);
            const auto text = value ? preview_debugger::FormatValue(*value, false) : "------";
            ImGui::Text("%s %06o  %s", offset == 0 ? ">" : " ", static_cast<unsigned>(address), text.c_str());
            if (ImGui::BeginPopupContextItem("stack-context"))
            {
                CopyAddressMenu(address);
                if (value) CopyValueMenu(*value);
                if (ImGui::MenuItem("Show address in memory")) ShowMemoryAddress(address);
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
    }
}

void Session::DrawMemory()
{
    if (smokeOptions.enabled || openMemory)
    {
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
        openMemory = false;
    }
    if (ImGui::CollapsingHeader("Memory"))
    {
        UKNC_PROFILE_SCOPE("Draw debugger memory");
        constexpr std::array memorySources{"Selected processor", "CPU", "PPU", "RAM 0", "RAM 1", "RAM 2", "ROM"};
        ImGui::SetNextItemWidth(180);
        if (ImGui::Combo("Source", &resources.settings.memorySource, memorySources.data(),
                         static_cast<int>(memorySources.size())))
            settingsDirty = true;
        ImGui::SameLine();
        if (ImGui::Checkbox("Bytes", &resources.settings.memoryBytes)) settingsDirty = true;
        ImGui::SameLine();
        if (ImGui::Checkbox("Hex values", &resources.settings.memoryHex)) settingsDirty = true;
        ImGui::SetNextItemWidth(110);
        ImGui::InputText("Address (octal)", memoryAddress.data(), memoryAddress.size(),
                         ImGuiInputTextFlags_CharsDecimal);
        const auto memorySource = static_cast<preview_debugger::MemorySource>(resources.settings.memorySource);
        const auto memoryProcessor =
            memorySource == preview_debugger::MemorySource::cpu   ? preview_debugger::Processor::cpu
            : memorySource == preview_debugger::MemorySource::ppu ? preview_debugger::Processor::ppu
                                                                  : debugProcessor;
        const auto& addressProcessor = resources.debugger.GetProcessor(memoryProcessor);
        if (ImGui::Button("Use PC")) WriteOctalAddress(memoryAddress, addressProcessor.GetPC());
        ImGui::SameLine();
        if (ImGui::Button("Use SP")) WriteOctalAddress(memoryAddress, addressProcessor.GetSP());
        const auto oldBase = resources.settings.memoryBytes ? preview_debugger::ParseWord(memoryAddress.data())
                                                            : preview_debugger::ParseAddress(memoryAddress.data());
        ImGui::SameLine();
        ImGui::BeginDisabled(!oldBase);
        if (ImGui::Button("Previous page") && oldBase)
            WriteOctalAddress(memoryAddress, static_cast<std::uint16_t>(*oldBase - 64));
        ImGui::SameLine();
        if (ImGui::Button("Next page") && oldBase)
            WriteOctalAddress(memoryAddress, static_cast<std::uint16_t>(*oldBase + 64));
        ImGui::EndDisabled();
        const auto base = resources.settings.memoryBytes ? preview_debugger::ParseWord(memoryAddress.data())
                                                         : preview_debugger::ParseAddress(memoryAddress.data());
        if (!base)
            ImGui::TextDisabled(resources.settings.memoryBytes ? "Enter an octal address."
                                                               : "Enter an even octal address.");
        else
            for (unsigned row = 0; row < 8; ++row)
            {
                const auto address = static_cast<std::uint16_t>(*base + row * 8);
                ImGui::Text("%06o  ", static_cast<unsigned>(address));
                const unsigned stride = resources.settings.memoryBytes ? 1 : 2;
                for (unsigned offset = 0; offset < 8; offset += stride)
                {
                    const auto cellAddress = static_cast<std::uint16_t>(address + offset);
                    const auto cell = resources.debugger.InspectMemory(
                        static_cast<preview_debugger::MemorySource>(resources.settings.memorySource), debugProcessor,
                        cellAddress, resources.settings.memoryBytes);
                    std::string text;
                    if (!cell)
                        text += resources.settings.memoryBytes ? (resources.settings.memoryHex ? "-- " : "--- ")
                                                               : (resources.settings.memoryHex ? "---- " : "------ ");
                    else if (resources.settings.memoryHex)
                        text += resources.settings.memoryBytes ? std::format("{:02X} ", *cell)
                                                               : std::format("{:04X} ", *cell);
                    else
                        text += resources.settings.memoryBytes ? std::format("{:03o} ", *cell)
                                                               : std::format("{:06o} ", *cell);
                    const bool changed = resources.debugger.MemoryChanged(memorySource, debugProcessor, cellAddress,
                                                                          resources.settings.memoryBytes);
                    ImGui::SameLine(0, 0);
                    if (changed) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram));
                    ImGui::TextUnformatted(text.c_str());
                    if (changed) ImGui::PopStyleColor();
                    ImGui::PushID(static_cast<int>(cellAddress));
                    if (ImGui::BeginPopupContextItem("memory-context"))
                    {
                        CopyAddressMenu(cellAddress);
                        if (cell) CopyValueMenu(*cell, resources.settings.memoryBytes);
                        const bool mapped = memorySource == preview_debugger::MemorySource::selected ||
                                            memorySource == preview_debugger::MemorySource::cpu ||
                                            memorySource == preview_debugger::MemorySource::ppu;
                        if (ImGui::MenuItem("Show in disassembly", nullptr, false, mapped && !(cellAddress & 1)))
                        {
                            debugProcessor = memoryProcessor;
                            disasmBase = cellAddress;
                            followPc = false;
                        }
                        ImGui::EndPopup();
                    }
                    ImGui::PopID();
                }
            }
        ImGui::SetNextItemWidth(110);
        ImGui::InputText("##memory-search", memorySearchValue.data(), memorySearchValue.size(),
                         resources.settings.memoryHex ? ImGuiInputTextFlags_CharsHexadecimal
                                                      : ImGuiInputTextFlags_CharsDecimal);
        ImGui::SameLine();
        ImGui::BeginDisabled(memorySearch.Pending());
        const bool findPrevious = ImGui::Button("Find previous");
        ImGui::SameLine();
        const bool findNext = ImGui::Button("Find next");
        ImGui::EndDisabled();
        if (findPrevious || findNext)
        {
            const auto value = preview_debugger::ParseMemoryValue(
                memorySearchValue.data(), resources.settings.memoryHex, resources.settings.memoryBytes);
            if (!base || !value)
                memoryError = "Enter a valid address and search value.";
            else
            {
                const auto direction =
                    findNext ? preview_debugger::SearchDirection::forward : preview_debugger::SearchDirection::backward;
                if (!StartMemorySearch(*base, *value, direction)) memoryError = "Could not search memory.";
            }
        }
        if (pendingSearch) ImGui::TextDisabled("Searching captured memory...");
        ImGui::TextDisabled("Search wraps around; values use the selected byte/word and radix settings.");
        const auto exportSource =
            memorySource == preview_debugger::MemorySource::selected
                ? (debugProcessor == preview_debugger::Processor::cpu ? preview_debugger::MemorySource::cpu
                                                                      : preview_debugger::MemorySource::ppu)
                : memorySource;
        ImGui::BeginDisabled(running || memorySource == preview_debugger::MemorySource::rom);
        ImGui::SetNextItemWidth(110);
        ImGui::InputText("##memory-value", memoryValue.data(), memoryValue.size(),
                         resources.settings.memoryHex ? ImGuiInputTextFlags_CharsHexadecimal
                                                      : ImGuiInputTextFlags_CharsDecimal);
        ImGui::SameLine();
        if (ImGui::Button("Write RAM at address"))
        {
            const auto value = preview_debugger::ParseMemoryValue(memoryValue.data(), resources.settings.memoryHex,
                                                                  resources.settings.memoryBytes);
            if (!base || !value ||
                !resources.debugger.WriteMemory(memorySource, debugProcessor, *base, *value,
                                                resources.settings.memoryBytes))
                memoryError = "Enter a valid value and writable RAM address.";
            else
                memoryError.clear();
        }
        ImGui::EndDisabled();
        ImGui::TextDisabled("Dump uses the selected memory source; inaccessible words are zero.");
        ImGui::TextDisabled("Range is octal, start inclusive, end exclusive, rounded to whole words.");
        ImGui::SetNextItemWidth(100);
        ImGui::InputText("Start", dumpStart.data(), dumpStart.size(), ImGuiInputTextFlags_CharsDecimal);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(100);
        ImGui::InputText("End", dumpEnd.data(), dumpEnd.size(), ImGuiInputTextFlags_CharsDecimal);
        ImGui::BeginDisabled(fileDialog->Pending());
        if (ImGui::Button("Save memory..."))
        {
            const auto start = preview_debugger::ParseWord(dumpStart.data());
            const auto end = preview_debugger::ParseWord(dumpEnd.data());
            if (!start || !end || *end <= *start)
                memoryError = "Enter a valid non-empty octal memory range.";
            else if (!sdl_file_dialog::SaveMemoryDump(fileDialog, *resources.window, exportSource, *start, *end))
            {
                actionError = "Could not open the file dialog.";
                showActionError = true;
            }
            else
                memoryError.clear();
        }
        ImGui::EndDisabled();
        if (!memoryError.empty()) ImGui::TextWrapped("%s", memoryError.c_str());
    }
}

void Session::DrawPorts()
{
    if (ImGui::CollapsingHeader("Ports (octal)"))
    {
        constexpr std::array<std::uint16_t, 2> cpuPorts{0176640, 0176642};
        constexpr std::array<std::uint16_t, 11> ppuPorts{0177010, 0177012, 0177014, 0177016, 0177020, 0177022,
                                                         0177024, 0177026, 0177054, 0177700, 0177716};
        const std::span<const std::uint16_t> ports = debugProcessor == preview_debugger::Processor::cpu
                                                         ? std::span<const std::uint16_t>(cpuPorts)
                                                         : std::span<const std::uint16_t>(ppuPorts);
        for (const auto port : ports)
        {
            const auto value = resources.debugger.ReadPort(debugProcessor, port);
            ImGui::PushID(static_cast<int>(port));
            ImGui::Text("%06o  %06o", static_cast<unsigned>(port), static_cast<unsigned>(value));
            if (ImGui::BeginPopupContextItem("port-context"))
            {
                CopyAddressMenu(port);
                CopyValueMenu(value);
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        if (debugProcessor == preview_debugger::Processor::ppu)
        {
            ImGui::Text("177710  %06o", static_cast<unsigned>(resources.board.GetTimerStateView()));
            ImGui::Text("177712  %06o", static_cast<unsigned>(resources.board.GetTimerReloadView()));
            ImGui::Text("177714  %06o", static_cast<unsigned>(resources.board.GetTimerValueView()));
        }
    }
}

void Session::DrawInstructionHistory()
{
    if (smokeOptions.enabled) ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    if (ImGui::CollapsingHeader("Instruction history"))
    {
        UKNC_PROFILE_SCOPE("Draw instruction history");
        bool enabled = resources.debugger.HistoryEnabled();
        if (ImGui::Checkbox("Record instructions and interrupts", &enabled))
            resources.debugger.SetHistoryEnabled(enabled);
        ImGui::SameLine();
        if (ImGui::Button("Clear history")) resources.debugger.ClearHistory();
        ImGui::TextDisabled("Recording can reduce emulation speed; newest entries appear first.");
        const bool cpu = debugProcessor == preview_debugger::Processor::cpu;
        const auto& history = resources.debugger.History();
        if (ImGui::BeginChild("##history", ImVec2(0, 180), ImGuiChildFlags_Borders))
        {
            ImGuiListClipper clipper;
            clipper.Begin(history.Length(cpu));
            while (clipper.Step())
                for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; ++index)
                {
                    const auto& record = history.Get(cpu, index);
                    if (record.interrupt)
                        ImGui::Text("%06o  INT %06o -> %06o  PSW %06o", static_cast<unsigned>(record.pc),
                                    static_cast<unsigned>(record.words[0]), static_cast<unsigned>(record.words[1]),
                                    static_cast<unsigned>(record.words[2]));
                    else
                    {
                        const auto instruction = DisassembleInstruction(record.words, record.pc);
                        std::string text;
                        if (instruction)
                        {
                            for (const auto ch : instruction->mnemonic)
                                text.push_back(ch >= 0 && ch < 128 ? static_cast<char>(ch) : '?');
                            text.push_back(' ');
                            for (const auto ch : instruction->argument)
                                text.push_back(ch >= 0 && ch < 128 ? static_cast<char>(ch) : '?');
                        }
                        ImGui::Text("%06o  %06o  %-20s PSW %06o", static_cast<unsigned>(record.pc),
                                    static_cast<unsigned>(record.words[0]), text.c_str(),
                                    static_cast<unsigned>(record.psw));
                    }
                }
        }
        ImGui::EndChild();
    }
}

void Session::DrawDisplayList()
{
    if (smokeOptions.enabled) ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    if (ImGui::CollapsingHeader("Display list"))
    {
        UKNC_PROFILE_SCOPE("Draw debugger display list");
        ImGui::BeginDisabled(fileDialog->Pending());
        if (ImGui::Button("Save display list...") && !sdl_file_dialog::SaveDisplayList(fileDialog, *resources.window))
        {
            actionError = "Could not open the file dialog.";
            showActionError = true;
        }
        ImGui::EndDisabled();
        std::array<video::DisplayTag, video::TotalLines> tags{};
        video::DisplayListCursor cursor;
        for (auto& tag : tags)
            tag = cursor.Next(resources.board);
        if (ImGui::BeginChild("##display-list", ImVec2(0, 180), ImGuiChildFlags_Borders,
                              ImGuiWindowFlags_HorizontalScrollbar))
        {
            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(tags.size()));
            while (clipper.Step())
                for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; ++index)
                {
                    const auto line = display_list_dump::FormatLine(index, tags[static_cast<std::size_t>(index)]);
                    ImGui::TextUnformatted(line.data(), line.data() + line.size() - 1);
                }
        }
        ImGui::EndChild();
    }
}

void Session::DrawConsole(frame_pacing::Clock::time_point started)
{
    if (showConsole)
    {
        UKNC_PROFILE_SCOPE("Draw debugger console");
        ImGui::SetNextWindowSize(ImVec2(610, 320), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Debugger console", &showConsole))
        {
            ImGui::TextDisabled("%s selected. Enter h for help; values are octal.",
                                debugProcessor == preview_debugger::Processor::cpu ? "CPU" : "PPU");
            ImGui::SameLine();
            ImGui::BeginDisabled(fileDialog->Pending());
            if (ImGui::SmallButton("Save log...") && !sdl_file_dialog::SaveConsoleLog(fileDialog, *resources.window))
            {
                actionError = "Could not open the file dialog.";
                showActionError = true;
            }
            ImGui::EndDisabled();
            if (ImGui::BeginChild("##console-log", ImVec2(0, -ImGui::GetFrameHeightWithSpacing()),
                                  ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar))
            {
                ImGui::TextUnformatted(console.Log().c_str());
                if (consoleScroll)
                {
                    ImGui::SetScrollHereY(1.0f);
                    consoleScroll = false;
                }
            }
            ImGui::EndChild();
            ImGui::SetNextItemWidth(-1);
            ImGui::BeginDisabled(frameFailure.Failed());
            if (ImGui::InputText("##console-input", consoleInput.data(), consoleInput.size(),
                                 ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory,
                                 ConsoleHistoryCallback, &console))
            {
                const auto action = SubmitConsoleCommand(consoleInput.data());
                consoleInput.fill(0);
                consoleScroll = true;
                if (action == preview_console::Action::run)
                    StartMachine(started);
                else if (action == preview_console::Action::pause)
                    PauseMachine();
                else if (action == preview_console::Action::saveMemory)
                {
                    const auto range = console.TakeMemoryRange();
                    if (!range || !sdl_file_dialog::SaveMemoryDump(fileDialog, *resources.window,
                                                                   debugProcessor == preview_debugger::Processor::cpu
                                                                       ? preview_debugger::MemorySource::cpu
                                                                       : preview_debugger::MemorySource::ppu,
                                                                   range->start, range->end))
                    {
                        actionError = "Could not open the file dialog.";
                        showActionError = true;
                    }
                }
                else if (action == preview_console::Action::saveDisplayList &&
                         !sdl_file_dialog::SaveDisplayList(fileDialog, *resources.window))
                {
                    actionError = "Could not open the file dialog.";
                    showActionError = true;
                }
                else if (action == preview_console::Action::startTrace)
                {
                    const auto mask = console.TakeTraceMask();
                    if (!mask || !sdl_file_dialog::SaveTrace(fileDialog, *resources.window, *mask))
                    {
                        actionError = "Could not open the file dialog.";
                        showActionError = true;
                    }
                }
                ImGui::SetKeyboardFocusHere(-1);
            }
            ImGui::EndDisabled();
        }
        ImGui::End();
    }
}
} // namespace sdl_frontend
