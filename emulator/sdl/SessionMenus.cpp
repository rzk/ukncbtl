/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include "DiskImageFile.h"
#include "emubase/Board.h"
#include "UiAppearance.h"
#include "VideoPalette.h"
#include "util/Profiler.h"
#include "util/ScreenScale.h"
#include "util/Utf8Path.h"
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <format>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

namespace sdl_frontend
{
void Session::BeginGui(UiFrame& ui, frame_pacing::Clock::time_point started)
{
    if (appliedTheme != resources.settings.uiTheme || appliedScale != resources.settings.uiScale)
    {
        if (ui_appearance::Apply(resources.settings.uiTheme, resources.settings.uiScale))
        {
            appliedTheme = resources.settings.uiTheme;
            appliedScale = resources.settings.uiScale;
        }
    }
    {
        UKNC_PROFILE_SCOPE("ImGui new frame");
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
    }
    if ((resources.debugger.TraceMask() != 0U) && resources.settings.traceMask != resources.debugger.TraceMask())
    {
        resources.settings.traceMask = resources.debugger.TraceMask();
        settingsDirty = true;
    }
    for (const auto SHORTCUT : ui.shortcuts)
    {
        if (!sdl_shortcuts::Allowed(SHORTCUT, running, ui.focusLost || ImGui::GetIO().WantCaptureKeyboard,
                fileDialog->Pending() || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)))
        {
            continue;
        }
        switch (SHORTCUT)
        {
        case sdl_shortcuts::Action::fullscreen:
            ui.toggleFullscreen = true;
            break;
        case sdl_shortcuts::Action::toggleRun:
            if (running)
            {
                PauseMachine();
            }
            else
            {
                StartMachine(started);
            }
            break;
        case sdl_shortcuts::Action::reset:
            if (ResetMachine())
            {
                scheduler.Restart(started);
            }
            break;
        case sdl_shortcuts::Action::step:
            StepMachine(false, started);
            showDebugger = true;
            break;
        case sdl_shortcuts::Action::stepOver:
            showDebugger = true;
            StepMachine(true, started);
            break;
        }
    }
    if (ImGui::GetIO().WantCaptureKeyboard)
    {
        ReleasePhysicalKeys();
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        if (const auto EVENT = virtualKeys.ReleasePointer())
        {
            QueueKey(sdl_keyboard::Source::virtualKey, {.scan = EVENT->scan, .pressed = EVENT->pressed});
        }
    }
}

void Session::SelectScaleMode(int& mode, int& setting)
{
    const auto MODES = screen_scale::Modes();
    for (std::size_t index = 0; index < MODES.size(); ++index)
    {
        std::string label;
        for (const wchar_t* ch = MODES[index].description; (*ch) != 0U; ++ch)
        {
            label.push_back(static_cast<char>(*ch));
        }
        if (ImGui::MenuItem(label.c_str(), nullptr, mode == static_cast<int>(index)))
        {
            mode = static_cast<int>(index);
            setting = mode;
            settingsDirty = true;
        }
    }
}

void Session::DrawRecordingControls(UiFrame& ui)
{
    if (ImGui::BeginMainMenuBar())
    {
        ui.menuHeight = ImGui::GetWindowHeight();
        ImGui::TextUnformatted("Recording replay");
        ImGui::SameLine();
        if (ImGui::Button("Save and close"))
        {
            done = true;
        }
        ImGui::EndMainMenuBar();
    }
}

void Session::DrawMenu(UiFrame& ui, frame_pacing::Clock::time_point started)
{
    if (ImGui::BeginMainMenuBar())
    {
        ui.menuHeight = ImGui::GetWindowHeight();
        DrawEmulatorMenu(ui, started);
        DrawDisplayMenu(ui);
        DrawDebugMenu();
        DrawScreenshotMenu(ui);
        DrawCartridgesMenu();
        DrawDisksMenu();
        DrawTapeMenu();
        ImGui::EndMainMenuBar();
    }
}

void Session::DrawEmulatorMenu(UiFrame& ui, frame_pacing::Clock::time_point started)
{
    if (ImGui::BeginMenu("Emulator"))
    {
        if (ImGui::MenuItem(running ? "Pause" : "Run"))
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
        if (ImGui::MenuItem("Reset") && ResetMachine())
        {
            scheduler.Restart(started);
        }
        if (ImGui::MenuItem("Start automatically", nullptr, &resources.settings.autostart))
        {
            settingsDirty = true;
        }
        if (ImGui::MenuItem("Restore media on startup", nullptr, &resources.settings.restoreMedia))
        {
            settingsDirty = true;
            if (!resources.settings.restoreMedia)
            {
                resources.settings.systemRom.clear();
                resources.settings.floppies = {};
                resources.settings.cartridges = {};
                resources.settings.hardDisks = {};
                resources.settings.floppyReadOnly = {};
                resources.settings.hardDiskReadOnly = {};
                resources.settings.tapePath.clear();
            }
            else
            {
                if (!commandSystem)
                {
                    if (const auto* path = resources.roms.SystemPath())
                    {
                        resources.settings.systemRom = *path;
                    }
                }
                if (!commandTape && resources.tape.Inserted() && !resources.tape.Recording())
                {
                    resources.settings.tapePath = resources.tape.Path();
                }
                for (int slot = 0; slot < 4; ++slot)
                {
                    if (!commandFloppies[slot])
                    {
                        if (const auto* path = resources.media.Path(media_slots::Kind::floppy, slot))
                        {
                            resources.settings.floppies[slot] = *path;
                            resources.settings.floppyReadOnly[slot] =
                                resources.media.RequestedReadOnly(media_slots::Kind::floppy, slot);
                        }
                    }
                }
                for (int slot = 0; slot < 2; ++slot)
                {
                    if (!commandCartridges[slot])
                    {
                        if (const auto* path = resources.roms.CartridgePath(slot))
                        {
                            resources.settings.cartridges[slot] = *path;
                        }
                    }
                    if (!commandHardDisks[slot])
                    {
                        if (const auto* path = resources.media.Path(media_slots::Kind::hardDisk, slot))
                        {
                            resources.settings.hardDisks[slot] = *path;
                            resources.settings.hardDiskReadOnly[slot] =
                                resources.media.RequestedReadOnly(media_slots::Kind::hardDisk, slot);
                        }
                    }
                }
            }
        }
        if (ImGui::BeginMenu("Network station"))
        {
            ImGui::SetNextItemWidth(120);
            ImGui::InputInt("Station number", &networkStationDraft);
            if (ImGui::Button("Apply"))
            {
                if (networkStationDraft < 0 || networkStationDraft > 65535)
                {
                    networkStationError = "Enter a station number from 0 to 65535.";
                }
                else
                {
                    resources.settings.networkStation = static_cast<std::uint16_t>(networkStationDraft);
                    resources.board.SetNetStation(resources.settings.networkStation);
                    settingsDirty = true;
                    networkStationError.clear();
                }
            }
            if (!networkStationError.empty())
            {
                ImGui::TextWrapped("%s", networkStationError.c_str());
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Reset and boot"))
        {
            for (int selection = 1; selection <= 7; ++selection)
            {
                const auto LABEL = "Boot menu " + std::to_string(selection);
                if (ImGui::MenuItem(LABEL.c_str()))
                {
                    if (ResetMachine())
                    {
                        (void)autoBoot.Start(selection);
                        StartMachine(started);
                    }
                }
            }
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("Mouse", nullptr, &resources.settings.mouse))
        {
            ReleaseMouse();
            resources.board.SetMouse(resources.settings.mouse);
            settingsDirty = true;
        }
        if (ImGui::BeginMenu("System ROM"))
        {
            if (const auto* path = resources.roms.SystemPath())
            {
                const auto TEXT = path->u8string();
                ImGui::TextUnformatted(reinterpret_cast<const char*>(TEXT.c_str()));
            }
            else
            {
                ImGui::TextDisabled(resources.roms.Source() == preview_roms::SystemSource::embedded
                                        ? "Embedded ROM"
                                        : "Restored from state");
            }
            if (ImGui::MenuItem("Load ROM and reset...", nullptr, false,
                                !fileDialog->Pending() && !romLoad.Pending()) &&
                !sdl_file_dialog::OpenRom(fileDialog, *resources.window, sdl_file_dialog::command::LoadSystemRom{}))
            {
                actionError = "Could not open the file dialog.";
                showActionError = true;
            }
            if (ImGui::MenuItem("Use embedded ROM and reset", nullptr, false,
                                resources.roms.Source() != preview_roms::SystemSource::embedded))
            {
                if (!FlushFloppy())
                {
                    actionError = "Could not flush floppy changes; ROM change was canceled.";
                    showActionError = true;
                }
                else
                {
                    resources.roms.UseEmbedded();
                    commandSystem = false;
                    if (resources.settings.restoreMedia)
                    {
                        resources.settings.systemRom.clear();
                        settingsDirty = true;
                    }
                    if (ResetMachine())
                    {
                        scheduler.Restart(started);
                    }
                }
            }
            ImGui::EndMenu();
        }
        if (romLoad.Pending())
        {
            if (romLoad.Cancelled())
            {
                ImGui::TextDisabled("Canceling ROM load...");
            }
            else if (ImGui::MenuItem("Cancel ROM load"))
            {
                romLoad.Cancel();
            }
        }
        if (ImGui::MenuItem("Load state...", nullptr, false, !fileDialog->Pending() && !snapshotLoad.Pending()) &&
            !sdl_file_dialog::OpenSnapshot(fileDialog, *resources.window))
        {
            actionError = "Could not open the file dialog.";
            showActionError = true;
        }
        if (snapshotLoad.Pending())
        {
            if (snapshotLoad.Cancelled())
            {
                ImGui::TextDisabled("Canceling state load...");
            }
            else if (ImGui::MenuItem("Cancel state load"))
            {
                snapshotLoad.Cancel();
            }
        }
        if (ImGui::MenuItem("Save state...", nullptr, false, !fileDialog->Pending()) &&
            !sdl_file_dialog::SaveSnapshot(fileDialog, *resources.window))
        {
            actionError = "Could not open the file dialog.";
            showActionError = true;
        }
        if (ImGui::MenuItem("Sound", nullptr, &soundEnabled))
        {
            resources.settings.sound = soundEnabled;
            settingsDirty = true;
        }
        if (ImGui::BeginMenu("Speed"))
        {
            constexpr std::array CHOICES{
                std::pair{"10%", std::uint16_t{0x7ffd}}, std::pair{"25%", std::uint16_t{0x7ffe}},
                std::pair{"50%", std::uint16_t{0x7fff}}, std::pair{"100%", std::uint16_t{1}},
                std::pair{"200%", std::uint16_t{2}},     std::pair{"400%", std::uint16_t{3}},
                std::pair{"Maximum", std::uint16_t{0}}};
            for (const auto& [LABEL, SPEED] : CHOICES)
            {
                if (ImGui::MenuItem(LABEL, nullptr, resources.settings.speed == SPEED))
                {
                    resources.settings.speed = SPEED;
                    settingsDirty = ui.speedChanged = true;
                    scheduler.Restart(started);
                }
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Audio"))
        {
            if (ImGui::BeginMenu("Output"))
            {
                RefreshAudioDevices();
                if (resources.audioOpen.Pending())
                {
                    ImGui::TextDisabled("Opening audio output...");
                }
                else if (!resources.audio.IsOpen())
                {
                    ImGui::TextDisabled("Audio output unavailable");
                }
                const auto CHOOSE_DEVICE = [&](SDL_AudioDeviceID device) {
                    if (!RequestAudioOpen(device, AudioOpenPurpose::selection))
                    {
                        ReportActionError("Could not open the selected audio device.");
                    }
                };
                ImGui::BeginDisabled(resources.audioOpen.Pending());
                if (ImGui::MenuItem("System default", nullptr,
                        resources.audio.IsOpen() &&
                            resources.audio.Device() == SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK))
                {
                    CHOOSE_DEVICE(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK);
                }
                for (const auto& device : audioDevices)
                {
                    ImGui::PushID(static_cast<int>(device.id));
                    if (ImGui::MenuItem(device.name.c_str(), nullptr,
                            resources.audio.IsOpen() && resources.audio.Device() == device.id))
                    {
                        CHOOSE_DEVICE(device.id);
                    }
                    ImGui::PopID();
                }
                ImGui::EndDisabled();
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem("AY sound", nullptr, &resources.settings.soundAY))
            {
                resources.board.SetSoundAY(resources.settings.soundAY);
                settingsDirty = true;
            }
            if (ImGui::MenuItem("Covox sound", nullptr, &resources.settings.soundCovox))
            {
                resources.board.SetSoundCovox(resources.settings.soundCovox);
                settingsDirty = true;
            }
            if (ImGui::SliderInt("Volume", &resources.settings.volume, 0, 100, "%d%%"))
            {
                settingsDirty = ui.volumeChanged = true;
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Printer"))
        {
            if (resources.printer.Active())
            {
                const auto PATH = resources.printer.Path().u8string();
                ImGui::TextUnformatted(reinterpret_cast<const char*>(PATH.c_str()));
                if (resources.settings.soundCovox)
                {
                    ImGui::TextDisabled("Output paused while Covox is enabled");
                }
                if (ImGui::MenuItem("Stop output"))
                {
                    (void)StopPrinter();
                }
            }
            else if (ImGui::MenuItem("Start output...", nullptr, false, !fileDialog->Pending()) &&
                     !sdl_file_dialog::SavePrinter(fileDialog, *resources.window))
            {
                actionError = "Could not open the file dialog.";
                showActionError = true;
            }
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("Quit"))
        {
            done = true;
        }
        ImGui::EndMenu();
    }
}

void Session::DrawDisplayMenu(UiFrame& ui)
{
    if (ImGui::BeginMenu("Display"))
    {
        if (ImGui::BeginMenu("Appearance"))
        {
            constexpr std::array THEMES{"Dark", "Light", "Classic"};
            for (int index = 0; index < static_cast<int>(THEMES.size()); ++index)
            {
                if (ImGui::MenuItem(THEMES[index], nullptr, resources.settings.uiTheme == index))
                {
                    resources.settings.uiTheme = index;
                    settingsDirty = true;
                }
            }
            ImGui::SetNextItemWidth(160);
            if (ImGui::SliderInt("UI size", &resources.settings.uiScale, 75, 200, "%d%%"))
            {
                settingsDirty = true;
            }
            if (ImGui::MenuItem("Reset tool layout on next launch", nullptr, &resetUiLayout))
            {
                settingsDirty = true;
            }
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("Toolbar", nullptr, &resources.settings.toolbar))
        {
            settingsDirty = true;
        }
        if (ImGui::MenuItem("Status bar", nullptr, &resources.settings.statusBar))
        {
            settingsDirty = true;
        }
        if (ImGui::MenuItem("On-screen keyboard", nullptr, &resources.settings.keyboard))
        {
            if (!resources.settings.keyboard)
            {
                ReleaseVirtualKeys();
            }
            settingsDirty = true;
        }
        if (ImGui::MenuItem("Fullscreen", "F10", (SDL_GetWindowFlags(resources.window) & SDL_WINDOW_FULLSCREEN) != 0))
        {
            ui.toggleFullscreen = true;
        }
        ImGui::Separator();
        if (ImGui::BeginMenu("Color"))
        {
            constexpr std::array LABELS{"RGB", "GRB", "Grayscale"};
            for (std::size_t index = 0; index < LABELS.size(); ++index)
            {
                if (ImGui::MenuItem(LABELS[index], nullptr, paletteMode == static_cast<int>(index)))
                {
                    paletteMode = static_cast<int>(index);
                    resources.settings.paletteMode = paletteMode;
                    settingsDirty = true;
                }
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Scaling"))
        {
            SelectScaleMode(displayMode, resources.settings.displayMode);
            ImGui::EndMenu();
        }
        ImGui::EndMenu();
    }
}

void Session::DrawDebugMenu()
{
    if (ImGui::BeginMenu("Debug"))
    {
        ImGui::MenuItem("Debugger", nullptr, &showDebugger);
        ImGui::MenuItem("Console", nullptr, &showConsole);
        if (ImGui::MenuItem("Sprite viewer", nullptr, &resources.settings.spriteViewer))
        {
            settingsDirty = true;
        }
        if (ImGui::BeginMenu("Trace events"))
        {
            constexpr std::array TRACE_EVENTS{std::pair{"Floppy controller", preview_debugger::TraceFloppy},
                                             std::pair{"CPU instructions", preview_debugger::TraceInstructionsCpu},
                                             std::pair{"PPU instructions", preview_debugger::TraceInstructionsPpu},
                                             std::pair{"CPU interrupts", preview_debugger::TraceInterruptsCpu},
                                             std::pair{"PPU interrupts", preview_debugger::TraceInterruptsPpu}};
            for (const auto& [LABEL, FLAG] : TRACE_EVENTS)
            {
                const bool CHECKED = (resources.settings.traceMask & FLAG) != 0;
                if (ImGui::MenuItem(LABEL, nullptr, CHECKED, !CHECKED || resources.settings.traceMask != FLAG))
                {
                    resources.settings.traceMask ^= FLAG;
                    if (resources.debugger.TracePath() != nullptr)
                    {
                        (void)resources.debugger.SetTraceMask(resources.settings.traceMask);
                    }
                    settingsDirty = true;
                }
            }
            ImGui::EndMenu();
        }
        if (resources.debugger.TracePath() != nullptr)
        {
            if (ImGui::MenuItem("Clear trace"))
            {
                (void)ClearTrace();
            }
            if (ImGui::MenuItem("Stop trace"))
            {
                (void)StopTrace();
            }
        }
        else if (ImGui::MenuItem("Start trace...", nullptr, false, !fileDialog->Pending()) &&
                 !sdl_file_dialog::SaveTrace(fileDialog, *resources.window, resources.settings.traceMask))
        {
            actionError = "Could not open the file dialog.";
            showActionError = true;
        }
        ImGui::EndMenu();
    }
}

void Session::DrawScreenshotMenu(UiFrame& ui)
{
    if (ImGui::BeginMenu("Screenshot"))
    {
        if (ImGui::MenuItem("Copy to clipboard", nullptr, false, !clipboardCopy.ImagePending()))
        {
            ui.copyScreenshot = true;
        }
        if (ImGui::MenuItem("Copy screen text", nullptr, false, !clipboardCopy.TextPending()))
        {
            ui.copyScreenText = true;
        }
        if (ImGui::MenuItem("Save as...", nullptr, false, !fileDialog->Pending()))
        {
            if (!sdl_file_dialog::SaveScreenshot(fileDialog, *resources.window))
            {
                actionError = "Could not open the file dialog.";
                showActionError = true;
            }
        }
        if (ImGui::BeginMenu("Size"))
        {
            SelectScaleMode(screenshotMode, resources.settings.screenshotMode);
            ImGui::EndMenu();
        }
        ImGui::EndMenu();
    }
}

void Session::DrawCartridgesMenu()
{
    if (ImGui::BeginMenu("Cartridges"))
    {
        for (int slot = 0; slot < 2; ++slot)
        {
            const auto LABEL = "Cartridge " + std::to_string(slot + 1);
            if (!ImGui::BeginMenu(LABEL.c_str()))
            {
                continue;
            }
            if (resources.roms.Inserted(slot))
            {
                const auto TEXT = resources.roms.CartridgePath(slot)->u8string();
                ImGui::TextUnformatted(reinterpret_cast<const char*>(TEXT.c_str()));
                if (ImGui::MenuItem("Eject"))
                {
                    EjectCartridge(slot);
                }
            }
            else if (ImGui::MenuItem("Insert...", nullptr, false, !fileDialog->Pending()))
            {
                OpenCartridge(slot);
            }
            ImGui::EndMenu();
        }
        ImGui::EndMenu();
    }
}

void Session::DrawDisksMenu()
{
    if (ImGui::BeginMenu("Disks"))
    {
        if (ImGui::MenuItem("Media manager", nullptr, &resources.settings.mediaVisible))
        {
            settingsDirty = true;
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Flush floppy changes") && !FlushFloppy())
        {
            actionError = "Could not flush floppy changes.";
            showActionError = true;
        }
        if (ImGui::BeginMenu("Create floppy image"))
        {
            for (const int TRACKS : {40, 80})
            {
                const auto LABEL = std::to_string(TRACKS) + " tracks...";
                if (ImGui::MenuItem(LABEL.c_str(), nullptr, false, !fileDialog->Pending()) &&
                    !sdl_file_dialog::SaveDisk(fileDialog, *resources.window, TRACKS))
                {
                    actionError = "Could not open the file dialog.";
                    showActionError = true;
                }
            }
            ImGui::EndMenu();
        }
        ImGui::Separator();
        const auto DRIVE_MENU = [&](media_slots::Kind kind, int slot, const std::string& label) {
            if (!ImGui::BeginMenu(label.c_str()))
            {
                return;
            }
            if (resources.media.Attached(kind, slot))
            {
                const auto PATH = resources.media.Path(kind, slot)->u8string();
                ImGui::TextUnformatted(reinterpret_cast<const char*>(PATH.c_str()));
                if (resources.media.ReadOnly(kind, slot))
                {
                    ImGui::TextDisabled("Read-only");
                }
                if (ImGui::MenuItem("Eject"))
                {
                    EjectDisk(kind, slot);
                }
            }
            else if (diskMount.Pending())
            {
                ImGui::TextDisabled("Opening disk image...");
            }
            else
            {
                for (const bool READ_ONLY : {false, true})
                {
                    if (ImGui::MenuItem(READ_ONLY ? "Attach read-only..." : "Attach read/write...", nullptr, false,
                            !fileDialog->Pending()))
                    {
                        OpenDisk(kind, slot, READ_ONLY);
                    }
                }
            }
            ImGui::EndMenu();
        };
        for (int slot = 0; slot < 4; ++slot)
        {
            DRIVE_MENU(media_slots::Kind::floppy, slot, "Floppy " + std::to_string(slot + 1));
        }
        ImGui::Separator();
        for (int slot = 0; slot < 2; ++slot)
        {
            DRIVE_MENU(media_slots::Kind::hardDisk, slot, "Hard disk " + std::to_string(slot + 1));
        }
        ImGui::EndMenu();
    }
}

void Session::DrawTapeMenu()
{
    if (ImGui::BeginMenu("Tape"))
    {
        if (ImGui::MenuItem("Tape controls", nullptr, &resources.settings.tapeVisible))
        {
            settingsDirty = true;
        }
        ImGui::Separator();
        if (resources.tape.Inserted())
        {
            const auto PATH = resources.tape.Path().u8string();
            ImGui::TextUnformatted(reinterpret_cast<const char*>(PATH.c_str()));
            const auto POSITION = tape::Centiseconds(resources.tape.Position(), resources.tape.Frequency());
            const auto LENGTH = tape::Centiseconds(resources.tape.Length(), resources.tape.Frequency());
            ImGui::Text(
                "%llu:%02llu.%02llu / %llu:%02llu.%02llu  (%d Hz)", static_cast<unsigned long long>(POSITION / 6000),
                static_cast<unsigned long long>(POSITION / 100 % 60), static_cast<unsigned long long>(POSITION % 100),
                static_cast<unsigned long long>(LENGTH / 6000), static_cast<unsigned long long>(LENGTH / 100 % 60),
                static_cast<unsigned long long>(LENGTH % 100), resources.tape.Frequency());
            if (ImGui::MenuItem(resources.tape.Playing() ? "Stop" : resources.tape.Recording() ? "Record"
                                                                                               : "Play"))
            {
                (void)ToggleTape();
            }
            if (ImGui::MenuItem("Rewind"))
            {
                (void)RewindTape();
            }
            if (ImGui::MenuItem("Eject"))
            {
                (void)CloseTape();
            }
        }
        else
        {
            if (tapePrepare.Pending())
            {
                ImGui::TextDisabled(tapePrepare.Mode() == preview_tape::FileMode::recording ? "Creating WAV..."
                                                                                            : "Opening WAV...");
            }
            if (ImGui::MenuItem("Open WAV...", nullptr, false, !fileDialog->Pending() && !tapePrepare.Pending()) &&
                !sdl_file_dialog::OpenTape(fileDialog, *resources.window))
            {
                actionError = "Could not open the file dialog.";
                showActionError = true;
            }
            if (ImGui::MenuItem("Create WAV...", nullptr, false, !fileDialog->Pending() && !tapePrepare.Pending()) &&
                !sdl_file_dialog::SaveTape(fileDialog, *resources.window))
            {
                actionError = "Could not open the file dialog.";
                showActionError = true;
            }
        }
        ImGui::EndMenu();
    }
}

void Session::DrawBars(UiFrame& ui, frame_pacing::Clock::time_point started)
{
    const float BAR_HEIGHT = ImGui::GetFrameHeight() + (2 * ImGui::GetStyle().WindowPadding.y);
    ui.toolbarHeight = resources.settings.toolbar ? BAR_HEIGHT : 0.0F;
    ui.statusHeight = resources.settings.statusBar ? BAR_HEIGHT : 0.0F;
    constexpr ImGuiWindowFlags BAR_FLAGS = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                          ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav |
                                          ImGuiWindowFlags_NoFocusOnAppearing;
    if (resources.settings.toolbar)
    {
        ImGui::SetNextWindowPos(ImVec2(0, ui.menuHeight));
        ImGui::SetNextWindowSize(ImVec2(ImGui::GetIO().DisplaySize.x, ui.toolbarHeight));
        if (ImGui::Begin("##toolbar", nullptr, BAR_FLAGS))
        {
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
            if (ImGui::Button("Reset") && ResetMachine())
            {
                scheduler.Restart(started);
            }
            ImGui::SameLine();
            if (ImGui::Button("Debugger"))
            {
                showDebugger = !showDebugger;
            }
            ImGui::SameLine();
            if (ImGui::Button("Fullscreen"))
            {
                ui.toggleFullscreen = true;
            }
        }
        ImGui::End();
    }
    if (resources.settings.statusBar)
    {
        ImGui::SetNextWindowPos(
            ImVec2(0, std::max(ui.menuHeight + ui.toolbarHeight, ImGui::GetIO().DisplaySize.y - ui.statusHeight)));
        ImGui::SetNextWindowSize(ImVec2(ImGui::GetIO().DisplaySize.x, ui.statusHeight));
        if (ImGui::Begin("##status", nullptr, BAR_FLAGS))
        {
            const auto UPTIME = resources.snapshots.Uptime();
            ImGui::Text("%s  |  Uptime %02u:%02u:%02u  |  %s  |  %s", running ? "Running" : "Paused", UPTIME / 3600,
                        UPTIME / 60 % 60, UPTIME % 60,
                        debugProcessor == preview_debugger::Processor::cpu ? "CPU" : "PPU",
                        resources.audioOpen.Pending() ? "Opening audio output"
                        : !resources.audio.IsOpen()   ? "Audio unavailable"
                        : soundEnabled                ? "Sound on"
                                                      : "Sound off");
        }
        ImGui::End();
    }
}
} // namespace sdl_frontend
