/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include "util/Profiler.h"
#include <array>
#include <cstdint>
#include <exception>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace sdl_frontend
{
Session::MemoryPanel::SearchContext Session::MemoryPanel::CurrentSearch(const Session& session) const
{
    using enum preview_debugger::MemorySource;
    const auto SOURCE = static_cast<preview_debugger::MemorySource>(session.resources.settings.memorySource);
    const auto RESOLVED =
        SOURCE == selected ? (session.debugProcessor == preview_debugger::Processor::cpu ? cpu : ppu) : SOURCE;
    return SearchContext{.source = RESOLVED, .bytes = session.resources.settings.memoryBytes, .hex = session.resources.settings.memoryHex, .address = address_, .value = searchValue_};
}

bool Session::MemoryPanel::StartSearch(Session& session, std::uint16_t address, std::uint16_t value,
                                       preview_debugger::SearchDirection direction)
{
    if (search_.Pending())
    {
        return false;
    }
    const auto CONTEXT = CurrentSearch(session);
    std::unique_ptr<const preview_debugger::MemoryView> captured;
    if (!session.RunBoardOperation([&] {
            captured = session.resources.debugger.CaptureMemoryView(CONTEXT.source, session.debugProcessor);
            return true;
        }))
    {
        return false;
    }
    try
    {
        search_.Start([captured = std::move(captured), address, value, bytes = CONTEXT.bytes, direction] {
            return captured->Find(address, value, bytes, direction);
        });
        pendingSearch_ = CONTEXT;
        error_.clear();
        return true;
    }
    catch (const std::exception&)
    {
        return false;
    }
}

bool Session::MemoryPanel::CollectSearch(const Session& session)
{
    if (pendingSearch_ && (!session.showDebugger || *pendingSearch_ != CurrentSearch(session)))
    {
        pendingSearch_.reset();
    }
    if (!search_.Ready())
    {
        return false;
    }
    const bool APPLY = std::exchange(pendingSearch_, std::nullopt).has_value();
    try
    {
        const auto FOUND = search_.Take();
        if (APPLY)
        {
            if (FOUND)
            {
                WriteOctalAddress(address_, *FOUND);
                error_.clear();
            }
            else
            {
                error_ = "Value not found in the captured memory.";
            }
        }
    }
    catch (const std::exception&)
    {
        if (APPLY)
        {
            error_ = "Could not search memory.";
        }
    }
    return true;
}

void Session::MemoryPanel::ShowAddress(Session& session, std::uint16_t address)
{
    WriteOctalAddress(address_, address);
    if (session.resources.settings.memorySource != static_cast<int>(preview_debugger::MemorySource::selected))
    {
        session.resources.settings.memorySource = static_cast<int>(preview_debugger::MemorySource::selected);
        session.settingsDirty = true;
    }
    if (((address & 1) != 0) && !session.resources.settings.memoryBytes)
    {
        session.resources.settings.memoryBytes = true;
        session.settingsDirty = true;
    }
    open_ = true;
}

std::optional<debugger_commands::ReadMemoryPage> Session::MemoryPanel::Draw(Session& session)
{
    std::optional<debugger_commands::ReadMemoryPage> request;
    const auto* inspection = session.debuggerInspection.Latest();
    auto& settings = session.resources.settings;
    auto& debugger = session.resources.debugger;
    if (session.smokeOptions.enabled || open_)
    {
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
        open_ = false;
    }
    if (ImGui::CollapsingHeader("Memory"))
    {
        UKNC_PROFILE_SCOPE("Draw debugger memory");
        constexpr std::array MEMORY_SOURCES{"Selected processor", "CPU", "PPU", "RAM 0", "RAM 1", "RAM 2", "ROM"};
        ImGui::SetNextItemWidth(180);
        if (ImGui::Combo("Source", &settings.memorySource, MEMORY_SOURCES.data(),
                static_cast<int>(MEMORY_SOURCES.size())))
        {
            session.settingsDirty = true;
        }
        ImGui::SameLine();
        if (ImGui::Checkbox("Bytes", &settings.memoryBytes))
        {
            session.settingsDirty = true;
        }
        ImGui::SameLine();
        if (ImGui::Checkbox("Hex values", &settings.memoryHex))
        {
            session.settingsDirty = true;
        }
        ImGui::SetNextItemWidth(110);
        ImGui::InputText("Address (octal)", address_.data(), address_.size(),
                         ImGuiInputTextFlags_CharsDecimal);
        const auto MEMORY_SOURCE = static_cast<preview_debugger::MemorySource>(settings.memorySource);
        const auto MEMORY_PROCESSOR =
            MEMORY_SOURCE == preview_debugger::MemorySource::cpu   ? preview_debugger::Processor::cpu
            : MEMORY_SOURCE == preview_debugger::MemorySource::ppu ? preview_debugger::Processor::ppu
                                                                  : session.debugProcessor;
        ImGui::BeginDisabled(!inspection);
        if (ImGui::Button("Use PC") && inspection)
        {
            WriteOctalAddress(address_, inspection->Registers(MEMORY_PROCESSOR).values[7]);
        }
        ImGui::SameLine();
        if (ImGui::Button("Use SP") && inspection)
        {
            WriteOctalAddress(address_, inspection->Registers(MEMORY_PROCESSOR).values[6]);
        }
        ImGui::EndDisabled();
        const auto OLD_BASE = settings.memoryBytes ? preview_debugger::ParseWord(address_.data())
                                                            : preview_debugger::ParseAddress(address_.data());
        ImGui::SameLine();
        ImGui::BeginDisabled(!OLD_BASE);
        if (ImGui::Button("Previous page") && OLD_BASE)
        {
            WriteOctalAddress(address_, static_cast<std::uint16_t>(*OLD_BASE - 64));
        }
        ImGui::SameLine();
        if (ImGui::Button("Next page") && OLD_BASE)
        {
            WriteOctalAddress(address_, static_cast<std::uint16_t>(*OLD_BASE + 64));
        }
        ImGui::EndDisabled();
        const auto BASE = settings.memoryBytes ? preview_debugger::ParseWord(address_.data())
                                                         : preview_debugger::ParseAddress(address_.data());
        if (!BASE)
        {
            ImGui::TextDisabled(settings.memoryBytes ? "Enter an octal address."
                                                               : "Enter an even octal address.");
        }
        if (BASE)
        {
            request.emplace(MEMORY_SOURCE, session.debugProcessor, *BASE, settings.memoryBytes);
        }
        const auto* page = request && inspection ? inspection->PageFor(*request) : nullptr;
        if (request && !page)
        {
            ImGui::TextDisabled("Reading memory...");
        }
        if (page)
        {
            for (unsigned row = 0; row < 8; ++row)
            {
                const auto ADDRESS = static_cast<std::uint16_t>(page->request.address + (row * 8));
                ImGui::Text("%06o  ", static_cast<unsigned>(ADDRESS));
                const unsigned STRIDE = settings.memoryBytes ? 1 : 2;
                for (unsigned offset = 0; offset < 8; offset += STRIDE)
                {
                    const auto CELL_ADDRESS = static_cast<std::uint16_t>(ADDRESS + offset);
                    const auto& [cell, changed] = page->cells[row * 8 + offset];
                    std::string text;
                    if (!cell)
                    {
                        text += settings.memoryBytes ? (settings.memoryHex ? "-- " : "--- ")
                                                               : (settings.memoryHex ? "---- " : "------ ");
                    }
                    else if (settings.memoryHex)
                    {
                        text += settings.memoryBytes ? std::format("{:02X} ", *cell)
                                                     : std::format("{:04X} ", *cell);
                    }
                    else
                    {
                        text += settings.memoryBytes ? std::format("{:03o} ", *cell)
                                                     : std::format("{:06o} ", *cell);
                    }
                    ImGui::SameLine(0, 0);
                    if (changed)
                    {
                        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram));
                    }
                    ImGui::TextUnformatted(text.c_str());
                    if (changed)
                    {
                        ImGui::PopStyleColor();
                    }
                    ImGui::PushID(static_cast<int>(CELL_ADDRESS));
                    if (ImGui::BeginPopupContextItem("memory-context"))
                    {
                        session.CopyAddressMenu(CELL_ADDRESS);
                        if (cell)
                        {
                            session.CopyValueMenu(*cell, settings.memoryBytes);
                        }
                        const bool MAPPED = MEMORY_SOURCE == preview_debugger::MemorySource::selected ||
                                            MEMORY_SOURCE == preview_debugger::MemorySource::cpu ||
                                            MEMORY_SOURCE == preview_debugger::MemorySource::ppu;
                        if (ImGui::MenuItem("Show in disassembly", nullptr, false, MAPPED && ((CELL_ADDRESS & 1) == 0)))
                        {
                            session.debugProcessor = MEMORY_PROCESSOR;
                            session.disasmBase = CELL_ADDRESS;
                            session.followPc = false;
                        }
                        ImGui::EndPopup();
                    }
                    ImGui::PopID();
                }
            }
        }
        ImGui::SetNextItemWidth(110);
        ImGui::InputText("##memory-search", searchValue_.data(), searchValue_.size(),
                         settings.memoryHex ? ImGuiInputTextFlags_CharsHexadecimal
                                                      : ImGuiInputTextFlags_CharsDecimal);
        ImGui::SameLine();
        ImGui::BeginDisabled(search_.Pending());
        const bool FIND_PREVIOUS = ImGui::Button("Find previous");
        ImGui::SameLine();
        const bool FIND_NEXT = ImGui::Button("Find next");
        ImGui::EndDisabled();
        if (FIND_PREVIOUS || FIND_NEXT)
        {
            const auto VALUE = preview_debugger::ParseMemoryValue(
                searchValue_.data(), settings.memoryHex, settings.memoryBytes);
            if (!BASE || !VALUE)
            {
                error_ = "Enter a valid address and search value.";
            }
            else
            {
                const auto DIRECTION =
                    FIND_NEXT ? preview_debugger::SearchDirection::forward : preview_debugger::SearchDirection::backward;
                if (!StartSearch(session, *BASE, *VALUE, DIRECTION))
                {
                    error_ = "Could not search memory.";
                }
            }
        }
        if (pendingSearch_)
        {
            ImGui::TextDisabled("Searching captured memory...");
        }
        ImGui::TextDisabled("Search wraps around; values use the selected byte/word and radix settings.");
        const auto EXPORT_SOURCE =
            MEMORY_SOURCE == preview_debugger::MemorySource::selected
                ? (session.debugProcessor == preview_debugger::Processor::cpu ? preview_debugger::MemorySource::cpu
                                                                      : preview_debugger::MemorySource::ppu)
                : MEMORY_SOURCE;
        ImGui::BeginDisabled(session.running || MEMORY_SOURCE == preview_debugger::MemorySource::rom);
        ImGui::SetNextItemWidth(110);
        ImGui::InputText("##memory-value", writeValue_.data(), writeValue_.size(),
                         settings.memoryHex ? ImGuiInputTextFlags_CharsHexadecimal
                                                      : ImGuiInputTextFlags_CharsDecimal);
        ImGui::SameLine();
        if (ImGui::Button("Write RAM at address"))
        {
            const auto VALUE = preview_debugger::ParseMemoryValue(writeValue_.data(), settings.memoryHex,
                                                                  settings.memoryBytes);
            if (!BASE || !VALUE ||
                !debugger.WriteMemory(MEMORY_SOURCE, session.debugProcessor, *BASE, *VALUE,
                    settings.memoryBytes))
            {
                error_ = "Enter a valid value and writable RAM address.";
            }
            else
            {
                error_.clear();
            }
        }
        ImGui::EndDisabled();
        ImGui::TextDisabled("Dump uses the selected memory source; inaccessible words are zero.");
        ImGui::TextDisabled("Range is octal, start inclusive, end exclusive, rounded to whole words.");
        ImGui::SetNextItemWidth(100);
        ImGui::InputText("Start", dumpStart_.data(), dumpStart_.size(), ImGuiInputTextFlags_CharsDecimal);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(100);
        ImGui::InputText("End", dumpEnd_.data(), dumpEnd_.size(), ImGuiInputTextFlags_CharsDecimal);
        ImGui::BeginDisabled(session.fileDialog->Pending());
        if (ImGui::Button("Save memory..."))
        {
            const auto START = preview_debugger::ParseWord(dumpStart_.data());
            const auto END = preview_debugger::ParseWord(dumpEnd_.data());
            if (!START || !END || *END <= *START)
            {
                error_ = "Enter a valid non-empty octal memory range.";
            }
            else if (!sdl_file_dialog::SaveMemoryDump(session.fileDialog, *session.resources.window, EXPORT_SOURCE, *START, *END))
            {
                session.actionError = "Could not open the file dialog.";
                session.showActionError = true;
            }
            else
            {
                error_.clear();
            }
        }
        ImGui::EndDisabled();
        if (!error_.empty())
        {
            ImGui::TextWrapped("%s", error_.c_str());
        }
    }
    return request;
}

#ifdef UKNCBTL_TEST_HOOKS
bool Session::MemoryPanel::IsAtAddress(std::uint16_t address) const
{
    return error_.empty() && preview_debugger::ParseWord(address_.data()) == address;
}
#endif

} // namespace sdl_frontend
