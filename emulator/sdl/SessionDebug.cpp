/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include "DisplayListDump.h"
#include "emubase/Board.h"
#include "emubase/Processor.h"
#include "util/Profiler.h"
#include <format>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>

namespace sdl_frontend
{
Session::MemorySearchContext Session::SearchContext()
{
    using enum preview_debugger::MemorySource;
    const auto SOURCE = static_cast<preview_debugger::MemorySource>(resources.settings.memorySource);
    const auto RESOLVED =
        SOURCE == selected ? (debugProcessor == preview_debugger::Processor::cpu ? cpu : ppu) : SOURCE;
    return MemorySearchContext{.source = RESOLVED, .bytes = resources.settings.memoryBytes, .hex = resources.settings.memoryHex, .address = memoryAddress, .value = memorySearchValue};
}

bool Session::CaptureComparison()
{
    const bool CAPTURED = RunBoardOperation([&] {
        resources.debugger.CaptureComparison();
        return true;
    });
    if (!CAPTURED)
    {
        ReportActionError("Could not capture the debugger comparison baseline.");
    }
    return CAPTURED;
}

bool Session::StartMemorySearch(std::uint16_t address, std::uint16_t value, preview_debugger::SearchDirection direction)
{
    if (memorySearch.Pending())
    {
        return false;
    }
    const auto CONTEXT = SearchContext();
    std::unique_ptr<const preview_debugger::MemoryView> captured;
    if (!RunBoardOperation([&] {
            captured = resources.debugger.CaptureMemoryView(CONTEXT.source, debugProcessor);
            return true;
        }))
    {
        return false;
    }
    try
    {
        memorySearch.Start([captured = std::move(captured), address, value, bytes = CONTEXT.bytes, direction] {
            return captured->Find(address, value, bytes, direction);
        });
        pendingSearch = CONTEXT;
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
    if (pendingSearch && (!showDebugger || *pendingSearch != SearchContext()))
    {
        pendingSearch.reset();
    }
    if (!memorySearch.Ready())
    {
        return false;
    }
    const bool APPLY = std::exchange(pendingSearch, std::nullopt).has_value();
    try
    {
        const auto FOUND = memorySearch.Take();
        if (APPLY)
        {
            if (FOUND)
            {
                WriteOctalAddress(memoryAddress, *FOUND);
                memoryError.clear();
            }
            else
            {
                memoryError = "Value not found in the captured memory.";
            }
        }
    }
    catch (const std::exception&)
    {
        if (APPLY)
        {
            memoryError = "Could not search memory.";
        }
    }
    return true;
}

void Session::StepMachine(bool over, frame_pacing::Clock::time_point now)
{
    if (frameFailure.Failed())
    {
        return;
    }
    bool resume = false;
    if (RunDebuggerCommand([&] {
            if (over)
            {
                resume = resources.debugger.StepOver(debugProcessor);
            }
            else
            {
                resources.debugger.Step();
            }
        }) &&
        resume)
    {
        StartMachine(now);
    }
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
    const bool CLEARED = RunBoardOperation([&] { return resources.debugger.ClearTrace(); });
    if (!CLEARED)
    {
        ReportActionError("Could not clear the trace.");
    }
    return CLEARED;
}

bool Session::StopTrace()
{
    const bool STOPPED = RunBoardOperation([&] {
        resources.debugger.StopTrace();
        return true;
    });
    if (!STOPPED)
    {
        ReportActionError("Could not stop the trace.");
    }
    return STOPPED;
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
    for (const bool HEX : {false, true})
    {
        if (ImGui::MenuItem(HEX ? "Copy value (hex)" : "Copy value (octal)"))
        {
            const auto TEXT = preview_debugger::FormatValue(value, HEX, byteMode);
            if (!clipboardCopy.SetText(TEXT.c_str()))
            {
                actionError = "Could not copy the debugger value to the clipboard.";
                showActionError = true;
            }
        }
    }
}

void Session::CopyAddressMenu(std::uint16_t address)
{
    for (const bool HEX : {false, true})
    {
        if (ImGui::MenuItem(HEX ? "Copy address (hex)" : "Copy address (octal)"))
        {
            const auto TEXT = preview_debugger::FormatValue(address, HEX);
            if (!clipboardCopy.SetText(TEXT.c_str()))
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
    if (((address & 1) != 0) && !resources.settings.memoryBytes)
    {
        resources.settings.memoryBytes = true;
        settingsDirty = true;
    }
    openMemory = true;
}

void Session::DrawDebuggerControls(frame_pacing::Clock::time_point started)
{
    if (ImGui::RadioButton("CPU", debugProcessor == preview_debugger::Processor::cpu))
    {
        debugProcessor = preview_debugger::Processor::cpu;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("PPU", debugProcessor == preview_debugger::Processor::ppu))
    {
        debugProcessor = preview_debugger::Processor::ppu;
    }
    ImGui::SameLine();
    if (ImGui::Button(running ? "Pause" : "Run"))
    {
        if (running)
        {
            PauseMachine();
        }
        else
        {
            StartMachine(started);
        }
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(running || frameFailure.Failed());
    if (ImGui::Button("Step"))
    {
        StepMachine(false, started);
    }
    ImGui::SameLine();
    if (ImGui::Button("Step over"))
    {
        StepMachine(true, started);
    }
    ImGui::EndDisabled();
    ImGui::TextDisabled("Step advances both processors.");
    ImGui::BeginDisabled(running);
    if (ImGui::Button("Capture comparison baseline"))
    {
        (void)CaptureComparison();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!resources.debugger.HasComparison());
    if (ImGui::Button("Clear comparison"))
    {
        resources.debugger.ClearComparison();
    }
    ImGui::EndDisabled();
    ImGui::TextDisabled(resources.debugger.HasComparison()
                            ? "Highlighted values differ from the captured baseline."
                            : "Pause and capture a baseline to compare registers and memory.");
}

void Session::DrawRegisters(const CProcessor& processor)
{
    constexpr std::array REGISTER_NAMES{"R0", "R1", "R2", "R3", "R4", "R5", "SP", "PC"};
    for (int reg = 0; reg < 8; ++reg)
    {
        ImGui::PushID(reg);
        if ((reg % 4) != 0)
        {
            ImGui::SameLine();
        }
        const bool CHANGED = resources.debugger.RegisterChanged(debugProcessor, reg);
        if (CHANGED)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram));
        }
        ImGui::Text("%s: %06o", REGISTER_NAMES[reg], static_cast<unsigned>(processor.GetReg(reg)));
        if (CHANGED)
        {
            ImGui::PopStyleColor();
        }
        if (ImGui::BeginPopupContextItem("register-context"))
        {
            CopyValueMenu(processor.GetReg(reg));
            if (ImGui::MenuItem("Show address in memory"))
            {
                ShowMemoryAddress(processor.GetReg(reg));
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    const std::array STATUS_VALUES{processor.GetPSW(), processor.GetCPC(), processor.GetCPSW()};
    constexpr std::array STATUS_NAMES{"PSW", "CPC", "CPSW"};
    for (int index = 0; index < 3; ++index)
    {
        ImGui::PushID(index);
        if (index != 0)
        {
            ImGui::SameLine();
        }
        const bool CHANGED = resources.debugger.RegisterChanged(debugProcessor, index + 8);
        if (CHANGED)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram));
        }
        ImGui::Text("%s: %06o", STATUS_NAMES[index], static_cast<unsigned>(STATUS_VALUES[index]));
        if (CHANGED)
        {
            ImGui::PopStyleColor();
        }
        if (ImGui::BeginPopupContextItem("status-context"))
        {
            CopyValueMenu(STATUS_VALUES[index]);
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(processor.IsHaltMode() ? "HALT" : "USER");
    if (smokeOptions.enabled)
    {
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    }
    if (ImGui::CollapsingHeader("Edit registers (octal; paused)"))
    {
        constexpr std::array NAMES{"R0", "R1", "R2", "R3", "R4", "R5", "SP", "PC", "PSW"};
        ImGui::BeginDisabled(running);
        ImGui::SetNextItemWidth(90);
        ImGui::Combo("##register", &registerIndex, NAMES.data(), static_cast<int>(NAMES.size()));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(110);
        ImGui::InputText("##register-value", registerValue.data(), registerValue.size(),
                         ImGuiInputTextFlags_CharsDecimal);
        ImGui::SameLine();
        if (ImGui::Button("Set register"))
        {
            const auto VALUE = preview_debugger::ParseWord(registerValue.data());
            if (!VALUE || !resources.debugger.WriteRegister(debugProcessor, registerIndex, *VALUE))
            {
                registerError = "Enter an octal value from 000000 to 177777.";
            }
            else
            {
                registerError.clear();
            }
        }
        ImGui::EndDisabled();
        if (!registerError.empty())
        {
            ImGui::TextWrapped("%s", registerError.c_str());
        }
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
        const auto ADDRESS = preview_debugger::ParseAddress(breakpointAddress.data());
        if (!ADDRESS || !resources.debugger.Breakpoints(debugProcessor).Add(*ADDRESS))
        {
            debuggerError = "Enter an even octal address; duplicates and full lists are rejected.";
        }
        else
        {
            debuggerError.clear();
        }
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
        const auto ADDRESS = preview_debugger::ParseAddress(breakpointAddress.data());
        if (!ADDRESS || !resources.debugger.RunTo(debugProcessor, *ADDRESS))
        {
            debuggerError = "Enter an even octal address.";
        }
        else
        {
            debuggerError.clear();
            StartMachine(started);
        }
    }
    if (!debuggerError.empty())
    {
        ImGui::TextWrapped("%s", debuggerError.c_str());
    }
    const auto ADDRESSES = resources.debugger.Breakpoints(debugProcessor).Addresses();
    std::optional<std::uint16_t> remove;
    for (const auto ADDRESS : ADDRESSES)
    {
        ImGui::PushID(static_cast<int>(ADDRESS));
        ImGui::Text("%06o", static_cast<unsigned>(ADDRESS));
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove"))
        {
            remove = ADDRESS;
        }
        ImGui::PopID();
    }
    if (remove)
    {
        (void)resources.debugger.Breakpoints(debugProcessor).Remove(*remove);
    }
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
        const auto ADDRESS = preview_debugger::ParseAddress(disasmAddress.data());
        if (!ADDRESS)
        {
            disasmError = "Enter an even octal address.";
        }
        else
        {
            disasmBase = *ADDRESS;
            followPc = false;
            disasmError.clear();
        }
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(fileDialog->Pending() || subtitleLoad.Pending());
    if (ImGui::Button("Load subtitles..."))
    {
        if (!sdl_file_dialog::OpenSubtitles(fileDialog, *resources.window))
        {
            actionError = "Could not open the file dialog.";
            showActionError = true;
        }
    }
    ImGui::EndDisabled();
    if (const auto* path = resources.debugger.SubtitlePath())
    {
        const auto TEXT = path->u8string();
        ImGui::TextUnformatted(reinterpret_cast<const char*>(TEXT.c_str()));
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
        {
            ImGui::TextDisabled("Canceling subtitle load...");
        }
        else if (ImGui::SmallButton("Cancel subtitle load"))
        {
            subtitleLoad.Cancel();
        }
    }
    if (!disasmError.empty())
    {
        ImGui::TextWrapped("%s", disasmError.c_str());
    }
    const auto HINT = resources.debugger.CurrentHint(debugProcessor);
    for (int index = 0; index < HINT.count; ++index)
    {
        const auto TEXT = preview_debugger::ToUtf8(HINT.lines[index]).value_or("?");
        ImGui::TextWrapped("%s", TEXT.c_str());
    }
    const auto BASE_ADDRESS = followPc ? processor.GetPC() : disasmBase;
    for (const auto& line : resources.debugger.Disassemble(debugProcessor, BASE_ADDRESS, 12, true))
    {
        ImGui::PushID(static_cast<int>(line.address));
        const auto ASCII = [](const std::wstring& text) {
            std::string result;
            for (const auto CH : text)
            {
                result.push_back(CH >= 0 && CH < 128 ? static_cast<char>(CH) : '?');
            }
            return result;
        };
        const auto MNEMONIC = ASCII(line.instruction.mnemonic);
        const auto ARGUMENT = ASCII(line.instruction.argument);
        if (!line.blockComment.empty())
        {
            ImGui::TextUnformatted(line.blockComment.c_str());
        }
        ImGui::Text("%06o  %06o  %-8s %s %s", static_cast<unsigned>(line.address), static_cast<unsigned>(line.word),
                    MNEMONIC.c_str(), ARGUMENT.c_str(), line.comment.c_str());
        if (ImGui::BeginPopupContextItem("disassembly-context"))
        {
            CopyAddressMenu(line.address);
            CopyValueMenu(line.word);
            if (ImGui::MenuItem("Show address in memory"))
            {
                ShowMemoryAddress(line.address);
            }
            ImGui::Separator();
            auto& breakpoints = resources.debugger.Breakpoints(debugProcessor);
            const bool PRESENT = breakpoints.Contains(line.address);
            if (ImGui::MenuItem(PRESENT ? "Remove breakpoint" : "Add breakpoint", nullptr, false,
                    !running && ((line.address & 1) == 0)))
            {
                const bool CHANGED = PRESENT ? breakpoints.Remove(line.address) : breakpoints.Add(line.address);
                if (!CHANGED)
                {
                    debuggerError = "Could not change the breakpoint; the list may be full.";
                }
                else
                {
                    debuggerError.clear();
                }
            }
            if (ImGui::MenuItem("Run to address", nullptr, false, !running && ((line.address & 1) == 0)))
            {
                if (resources.debugger.RunTo(debugProcessor, line.address))
                {
                    StartMachine(started);
                }
                else
                {
                    debuggerError = "Could not run to this address.";
                }
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    if (!followPc)
    {
        if (ImGui::Button("Previous word"))
        {
            disasmBase = static_cast<std::uint16_t>(disasmBase - 2);
        }
        ImGui::SameLine();
        if (ImGui::Button("Next word"))
        {
            disasmBase = static_cast<std::uint16_t>(disasmBase + 2);
        }
    }
}

void Session::DrawStack(const CProcessor& processor)
{
    if (smokeOptions.enabled)
    {
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    }
    if (ImGui::CollapsingHeader("Stack (octal)"))
    {
        const auto sp = static_cast<std::uint16_t>(processor.GetSP() & 0xfffe);
        for (int offset = -8; offset < 8; ++offset)
        {
            const auto ADDRESS = static_cast<std::uint16_t>(sp + (offset * 2));
            const auto VALUE = resources.debugger.InspectMemory(preview_debugger::MemorySource::selected,
                                                                debugProcessor, ADDRESS, false);
            ImGui::PushID(offset);
            const auto TEXT = VALUE ? preview_debugger::FormatValue(*VALUE, false) : "------";
            ImGui::Text("%s %06o  %s", offset == 0 ? ">" : " ", static_cast<unsigned>(ADDRESS), TEXT.c_str());
            if (ImGui::BeginPopupContextItem("stack-context"))
            {
                CopyAddressMenu(ADDRESS);
                if (VALUE)
                {
                    CopyValueMenu(*VALUE);
                }
                if (ImGui::MenuItem("Show address in memory"))
                {
                    ShowMemoryAddress(ADDRESS);
                }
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
        constexpr std::array MEMORY_SOURCES{"Selected processor", "CPU", "PPU", "RAM 0", "RAM 1", "RAM 2", "ROM"};
        ImGui::SetNextItemWidth(180);
        if (ImGui::Combo("Source", &resources.settings.memorySource, MEMORY_SOURCES.data(),
                static_cast<int>(MEMORY_SOURCES.size())))
        {
            settingsDirty = true;
        }
        ImGui::SameLine();
        if (ImGui::Checkbox("Bytes", &resources.settings.memoryBytes))
        {
            settingsDirty = true;
        }
        ImGui::SameLine();
        if (ImGui::Checkbox("Hex values", &resources.settings.memoryHex))
        {
            settingsDirty = true;
        }
        ImGui::SetNextItemWidth(110);
        ImGui::InputText("Address (octal)", memoryAddress.data(), memoryAddress.size(),
                         ImGuiInputTextFlags_CharsDecimal);
        const auto MEMORY_SOURCE = static_cast<preview_debugger::MemorySource>(resources.settings.memorySource);
        const auto MEMORY_PROCESSOR =
            MEMORY_SOURCE == preview_debugger::MemorySource::cpu   ? preview_debugger::Processor::cpu
            : MEMORY_SOURCE == preview_debugger::MemorySource::ppu ? preview_debugger::Processor::ppu
                                                                  : debugProcessor;
        const auto& address_processor = resources.debugger.GetProcessor(MEMORY_PROCESSOR);
        if (ImGui::Button("Use PC"))
        {
            WriteOctalAddress(memoryAddress, address_processor.GetPC());
        }
        ImGui::SameLine();
        if (ImGui::Button("Use SP"))
        {
            WriteOctalAddress(memoryAddress, address_processor.GetSP());
        }
        const auto OLD_BASE = resources.settings.memoryBytes ? preview_debugger::ParseWord(memoryAddress.data())
                                                            : preview_debugger::ParseAddress(memoryAddress.data());
        ImGui::SameLine();
        ImGui::BeginDisabled(!OLD_BASE);
        if (ImGui::Button("Previous page") && OLD_BASE)
        {
            WriteOctalAddress(memoryAddress, static_cast<std::uint16_t>(*OLD_BASE - 64));
        }
        ImGui::SameLine();
        if (ImGui::Button("Next page") && OLD_BASE)
        {
            WriteOctalAddress(memoryAddress, static_cast<std::uint16_t>(*OLD_BASE + 64));
        }
        ImGui::EndDisabled();
        const auto BASE = resources.settings.memoryBytes ? preview_debugger::ParseWord(memoryAddress.data())
                                                         : preview_debugger::ParseAddress(memoryAddress.data());
        if (!BASE)
        {
            ImGui::TextDisabled(resources.settings.memoryBytes ? "Enter an octal address."
                                                               : "Enter an even octal address.");
        }
        else
        {
            for (unsigned row = 0; row < 8; ++row)
            {
                const auto ADDRESS = static_cast<std::uint16_t>(*BASE + (row * 8));
                ImGui::Text("%06o  ", static_cast<unsigned>(ADDRESS));
                const unsigned STRIDE = resources.settings.memoryBytes ? 1 : 2;
                for (unsigned offset = 0; offset < 8; offset += STRIDE)
                {
                    const auto CELL_ADDRESS = static_cast<std::uint16_t>(ADDRESS + offset);
                    const auto CELL = resources.debugger.InspectMemory(
                        static_cast<preview_debugger::MemorySource>(resources.settings.memorySource), debugProcessor,
                        CELL_ADDRESS, resources.settings.memoryBytes);
                    std::string text;
                    if (!CELL)
                    {
                        text += resources.settings.memoryBytes ? (resources.settings.memoryHex ? "-- " : "--- ")
                                                               : (resources.settings.memoryHex ? "---- " : "------ ");
                    }
                    else if (resources.settings.memoryHex)
                    {
                        text += resources.settings.memoryBytes ? std::format("{:02X} ", *CELL)
                                                               : std::format("{:04X} ", *CELL);
                    }
                    else
                    {
                        text += resources.settings.memoryBytes ? std::format("{:03o} ", *CELL)
                                                               : std::format("{:06o} ", *CELL);
                    }
                    const bool CHANGED = resources.debugger.MemoryChanged(MEMORY_SOURCE, debugProcessor, CELL_ADDRESS,
                                                                          resources.settings.memoryBytes);
                    ImGui::SameLine(0, 0);
                    if (CHANGED)
                    {
                        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram));
                    }
                    ImGui::TextUnformatted(text.c_str());
                    if (CHANGED)
                    {
                        ImGui::PopStyleColor();
                    }
                    ImGui::PushID(static_cast<int>(CELL_ADDRESS));
                    if (ImGui::BeginPopupContextItem("memory-context"))
                    {
                        CopyAddressMenu(CELL_ADDRESS);
                        if (CELL)
                        {
                            CopyValueMenu(*CELL, resources.settings.memoryBytes);
                        }
                        const bool MAPPED = MEMORY_SOURCE == preview_debugger::MemorySource::selected ||
                                            MEMORY_SOURCE == preview_debugger::MemorySource::cpu ||
                                            MEMORY_SOURCE == preview_debugger::MemorySource::ppu;
                        if (ImGui::MenuItem("Show in disassembly", nullptr, false, MAPPED && ((CELL_ADDRESS & 1) == 0)))
                        {
                            debugProcessor = MEMORY_PROCESSOR;
                            disasmBase = CELL_ADDRESS;
                            followPc = false;
                        }
                        ImGui::EndPopup();
                    }
                    ImGui::PopID();
                }
            }
        }
        ImGui::SetNextItemWidth(110);
        ImGui::InputText("##memory-search", memorySearchValue.data(), memorySearchValue.size(),
                         resources.settings.memoryHex ? ImGuiInputTextFlags_CharsHexadecimal
                                                      : ImGuiInputTextFlags_CharsDecimal);
        ImGui::SameLine();
        ImGui::BeginDisabled(memorySearch.Pending());
        const bool FIND_PREVIOUS = ImGui::Button("Find previous");
        ImGui::SameLine();
        const bool FIND_NEXT = ImGui::Button("Find next");
        ImGui::EndDisabled();
        if (FIND_PREVIOUS || FIND_NEXT)
        {
            const auto VALUE = preview_debugger::ParseMemoryValue(
                memorySearchValue.data(), resources.settings.memoryHex, resources.settings.memoryBytes);
            if (!BASE || !VALUE)
            {
                memoryError = "Enter a valid address and search value.";
            }
            else
            {
                const auto DIRECTION =
                    FIND_NEXT ? preview_debugger::SearchDirection::forward : preview_debugger::SearchDirection::backward;
                if (!StartMemorySearch(*BASE, *VALUE, DIRECTION))
                {
                    memoryError = "Could not search memory.";
                }
            }
        }
        if (pendingSearch)
        {
            ImGui::TextDisabled("Searching captured memory...");
        }
        ImGui::TextDisabled("Search wraps around; values use the selected byte/word and radix settings.");
        const auto EXPORT_SOURCE =
            MEMORY_SOURCE == preview_debugger::MemorySource::selected
                ? (debugProcessor == preview_debugger::Processor::cpu ? preview_debugger::MemorySource::cpu
                                                                      : preview_debugger::MemorySource::ppu)
                : MEMORY_SOURCE;
        ImGui::BeginDisabled(running || MEMORY_SOURCE == preview_debugger::MemorySource::rom);
        ImGui::SetNextItemWidth(110);
        ImGui::InputText("##memory-value", memoryValue.data(), memoryValue.size(),
                         resources.settings.memoryHex ? ImGuiInputTextFlags_CharsHexadecimal
                                                      : ImGuiInputTextFlags_CharsDecimal);
        ImGui::SameLine();
        if (ImGui::Button("Write RAM at address"))
        {
            const auto VALUE = preview_debugger::ParseMemoryValue(memoryValue.data(), resources.settings.memoryHex,
                                                                  resources.settings.memoryBytes);
            if (!BASE || !VALUE ||
                !resources.debugger.WriteMemory(MEMORY_SOURCE, debugProcessor, *BASE, *VALUE,
                    resources.settings.memoryBytes))
            {
                memoryError = "Enter a valid value and writable RAM address.";
            }
            else
            {
                memoryError.clear();
            }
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
            const auto START = preview_debugger::ParseWord(dumpStart.data());
            const auto END = preview_debugger::ParseWord(dumpEnd.data());
            if (!START || !END || *END <= *START)
            {
                memoryError = "Enter a valid non-empty octal memory range.";
            }
            else if (!sdl_file_dialog::SaveMemoryDump(fileDialog, *resources.window, EXPORT_SOURCE, *START, *END))
            {
                actionError = "Could not open the file dialog.";
                showActionError = true;
            }
            else
            {
                memoryError.clear();
            }
        }
        ImGui::EndDisabled();
        if (!memoryError.empty())
        {
            ImGui::TextWrapped("%s", memoryError.c_str());
        }
    }
}

void Session::DrawPorts()
{
    if (ImGui::CollapsingHeader("Ports (octal)"))
    {
        constexpr std::array<std::uint16_t, 2> CPU_PORTS{0176640, 0176642};
        constexpr std::array<std::uint16_t, 11> PPU_PORTS{0177010, 0177012, 0177014, 0177016, 0177020, 0177022,
                                                         0177024, 0177026, 0177054, 0177700, 0177716};
        const std::span<const std::uint16_t> PORTS = debugProcessor == preview_debugger::Processor::cpu
                                                         ? std::span<const std::uint16_t>(CPU_PORTS)
                                                         : std::span<const std::uint16_t>(PPU_PORTS);
        for (const auto PORT : PORTS)
        {
            const auto VALUE = resources.debugger.ReadPort(debugProcessor, PORT);
            ImGui::PushID(static_cast<int>(PORT));
            ImGui::Text("%06o  %06o", static_cast<unsigned>(PORT), static_cast<unsigned>(VALUE));
            if (ImGui::BeginPopupContextItem("port-context"))
            {
                CopyAddressMenu(PORT);
                CopyValueMenu(VALUE);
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
    if (smokeOptions.enabled)
    {
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    }
    if (ImGui::CollapsingHeader("Instruction history"))
    {
        UKNC_PROFILE_SCOPE("Draw instruction history");
        bool enabled = resources.debugger.HistoryEnabled();
        if (ImGui::Checkbox("Record instructions and interrupts", &enabled))
        {
            resources.debugger.SetHistoryEnabled(enabled);
        }
        ImGui::SameLine();
        if (ImGui::Button("Clear history"))
        {
            resources.debugger.ClearHistory();
        }
        ImGui::TextDisabled("Recording can reduce emulation speed; newest entries appear first.");
        const bool cpu = debugProcessor == preview_debugger::Processor::cpu;
        const auto& history = resources.debugger.History();
        if (ImGui::BeginChild("##history", ImVec2(0, 180), ImGuiChildFlags_Borders))
        {
            ImGuiListClipper clipper;
            clipper.Begin(history.Length(cpu));
            while (clipper.Step())
            {
                for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; ++index)
                {
                    const auto& record = history.Get(cpu, index);
                    if (record.interrupt)
                    {
                        ImGui::Text("%06o  INT %06o -> %06o  PSW %06o", static_cast<unsigned>(record.pc),
                                    static_cast<unsigned>(record.words[0]), static_cast<unsigned>(record.words[1]),
                                    static_cast<unsigned>(record.words[2]));
                    }
                    else
                    {
                        const auto INSTRUCTION = DisassembleInstruction(record.words, record.pc);
                        std::string text;
                        if (INSTRUCTION)
                        {
                            for (const auto CH : INSTRUCTION->mnemonic)
                            {
                                text.push_back(CH >= 0 && CH < 128 ? static_cast<char>(CH) : '?');
                            }
                            text.push_back(' ');
                            for (const auto CH : INSTRUCTION->argument)
                            {
                                text.push_back(CH >= 0 && CH < 128 ? static_cast<char>(CH) : '?');
                            }
                        }
                        ImGui::Text("%06o  %06o  %-20s PSW %06o", static_cast<unsigned>(record.pc),
                                    static_cast<unsigned>(record.words[0]), text.c_str(),
                                    static_cast<unsigned>(record.psw));
                    }
                }
            }
        }
        ImGui::EndChild();
    }
}

void Session::DrawDisplayList()
{
    if (smokeOptions.enabled)
    {
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    }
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
        {
            tag = cursor.Next(resources.board);
        }
        if (ImGui::BeginChild("##display-list", ImVec2(0, 180), ImGuiChildFlags_Borders,
                              ImGuiWindowFlags_HorizontalScrollbar))
        {
            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(tags.size()));
            while (clipper.Step())
            {
                for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; ++index)
                {
                    const auto LINE = display_list_dump::FormatLine(index, tags[static_cast<std::size_t>(index)]);
                    ImGui::TextUnformatted(LINE.data(), LINE.data() + LINE.size() - 1);
                }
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
                    ImGui::SetScrollHereY(1.0F);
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
                const auto ACTION = SubmitConsoleCommand(consoleInput.data());
                consoleInput.fill(0);
                consoleScroll = true;
                if (ACTION == preview_console::Action::run)
                {
                    StartMachine(started);
                }
                else if (ACTION == preview_console::Action::pause)
                {
                    PauseMachine();
                }
                else if (ACTION == preview_console::Action::saveMemory)
                {
                    const auto RANGE = console.TakeMemoryRange();
                    if (!RANGE || !sdl_file_dialog::SaveMemoryDump(fileDialog, *resources.window,
                                                                   debugProcessor == preview_debugger::Processor::cpu
                                                                       ? preview_debugger::MemorySource::cpu
                                                                       : preview_debugger::MemorySource::ppu,
                                                                   RANGE->start, RANGE->end))
                    {
                        actionError = "Could not open the file dialog.";
                        showActionError = true;
                    }
                }
                else if (ACTION == preview_console::Action::saveDisplayList &&
                         !sdl_file_dialog::SaveDisplayList(fileDialog, *resources.window))
                {
                    actionError = "Could not open the file dialog.";
                    showActionError = true;
                }
                else if (ACTION == preview_console::Action::startTrace)
                {
                    const auto MASK = console.TakeTraceMask();
                    if (!MASK || !sdl_file_dialog::SaveTrace(fileDialog, *resources.window, *MASK))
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
