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
#include <filesystem>
#include <optional>
#include <span>
#include <string>

namespace sdl_frontend
{
void Session::DrawDebugger(UiFrame& ui, frame_pacing::Clock::time_point started)
{
    if (showDebugger)
    {
        UKNC_PROFILE_SCOPE("Draw debugger");
        ImGui::SetNextWindowSize(ImVec2(520, 540), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Debugger", &showDebugger))
        {
            DrawDebuggerControls(started);
            const auto& processor = resources.debugger.GetProcessor(debugProcessor);
            DrawRegisters();
            DrawBreakpoints(started);
            DrawDisassembly(processor, started);
            DrawStack(processor);
            ui.debuggerInspection = debuggerInspection.Request(memoryPanel.Draw(*this));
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

void Session::DrawRegisters()
{
    const auto* inspection = debuggerInspection.Latest();
    if (!inspection)
    {
        ImGui::TextDisabled("Reading registers...");
        return;
    }
    const auto& registers = inspection->Registers(debugProcessor);
    constexpr std::array REGISTER_NAMES{"R0", "R1", "R2", "R3", "R4", "R5", "SP", "PC"};
    for (int reg = 0; reg < 8; ++reg)
    {
        ImGui::PushID(reg);
        if ((reg % 4) != 0)
        {
            ImGui::SameLine();
        }
        const bool CHANGED = registers.changed[reg];
        const auto VALUE = registers.values[reg];
        if (CHANGED)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram));
        }
        ImGui::Text("%s: %06o", REGISTER_NAMES[reg], static_cast<unsigned>(VALUE));
        if (CHANGED)
        {
            ImGui::PopStyleColor();
        }
        if (ImGui::BeginPopupContextItem("register-context"))
        {
            CopyValueMenu(VALUE);
            if (ImGui::MenuItem("Show address in memory"))
            {
                memoryPanel.ShowAddress(*this, VALUE);
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    constexpr std::array STATUS_NAMES{"PSW", "CPC", "CPSW"};
    for (int index = 0; index < 3; ++index)
    {
        ImGui::PushID(index);
        if (index != 0)
        {
            ImGui::SameLine();
        }
        const bool CHANGED = registers.changed[index + 8];
        const auto VALUE = registers.values[index + 8];
        if (CHANGED)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram));
        }
        ImGui::Text("%s: %06o", STATUS_NAMES[index], static_cast<unsigned>(VALUE));
        if (CHANGED)
        {
            ImGui::PopStyleColor();
        }
        if (ImGui::BeginPopupContextItem("status-context"))
        {
            CopyValueMenu(VALUE);
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(registers.haltMode ? "HALT" : "USER");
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
                memoryPanel.ShowAddress(*this, line.address);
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
                    memoryPanel.ShowAddress(*this, ADDRESS);
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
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
        const auto tags = video::CaptureDisplayList(resources.board);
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
