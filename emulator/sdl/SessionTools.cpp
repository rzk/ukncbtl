/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include "DiskImageFile.h"
#include "VideoPalette.h"
#include "SpriteDecoder.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#ifdef UKNCBTL_TRACE_TEST_HOOKS
#include "TraceTestHooks.h"
#endif
#include "emubase/Board.h"
#include "util/ScreenScale.h"
#include "util/Utf8Path.h"
#include <format>

namespace sdl_frontend
{
void Session::DrawMedia()
{
    if (resources.settings.mediaVisible)
    {
        ImGui::SetNextWindowSize(ImVec2(760, 460), ImGuiCond_FirstUseEver);
        const bool WAS_OPEN = resources.settings.mediaVisible;
        if (ImGui::Begin("Media manager", &resources.settings.mediaVisible))
        {
            ImGui::TextDisabled(resources.settings.restoreMedia ? "Media restoration is enabled."
                                                                : "Media restoration is disabled.");
            if (ImGui::BeginTable("media-slots", 3,
                                  ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
            {
                ImGui::TableSetupColumn("Slot", ImGuiTableColumnFlags_WidthFixed,
                    100.0F * ImGui::GetStyle().FontScaleMain);
                ImGui::TableSetupColumn("Image", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed,
                    190.0F * ImGui::GetStyle().FontScaleMain);
                ImGui::TableHeadersRow();
                const auto SHOW_PATH = [](const std::filesystem::path* path) {
                    if (!path)
                    {
                        ImGui::TextDisabled("Empty");
                        return;
                    }
                    const auto TEXT = path->u8string();
                    ImGui::TextWrapped("%s", reinterpret_cast<const char*>(TEXT.c_str()));
                };
                for (int slot = 0; slot < 2; ++slot)
                {
                    ImGui::PushID("cartridge");
                    ImGui::PushID(slot);
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::Text("Cartridge %d", slot + 1);
                    ImGui::TableSetColumnIndex(1);
                    SHOW_PATH(resources.roms.CartridgePath(slot));
                    ImGui::TableSetColumnIndex(2);
                    if (resources.roms.Inserted(slot))
                    {
                        if (ImGui::Button("Eject"))
                        {
                            EjectCartridge(slot);
                        }
                    }
                    else
                    {
                        ImGui::BeginDisabled(fileDialog->Pending());
                        if (ImGui::Button("Insert..."))
                        {
                            OpenCartridge(slot);
                        }
                        ImGui::EndDisabled();
                    }
                    ImGui::PopID();
                    ImGui::PopID();
                }
                for (const auto KIND : {media_slots::Kind::floppy, media_slots::Kind::hardDisk})
                {
                    ImGui::PushID(static_cast<int>(KIND));
                    const int COUNT = KIND == media_slots::Kind::floppy ? 4 : 2;
                    for (int slot = 0; slot < COUNT; ++slot)
                    {
                        ImGui::PushID(slot);
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        ImGui::Text(KIND == media_slots::Kind::floppy ? "Floppy %d" : "Hard disk %d", slot + 1);
                        ImGui::TableSetColumnIndex(1);
                        SHOW_PATH(resources.media.Path(KIND, slot));
                        if (resources.media.ReadOnly(KIND, slot))
                        {
                            ImGui::TextDisabled("Read-only");
                        }
                        ImGui::TableSetColumnIndex(2);
                        if (resources.media.Attached(KIND, slot))
                        {
                            if (ImGui::Button("Eject"))
                            {
                                EjectDisk(KIND, slot);
                            }
                        }
                        else
                        {
                            const auto INDEX =
                                static_cast<std::size_t>(slot) + (KIND == media_slots::Kind::floppy ? 0U : 4U);
                            ImGui::Checkbox("Read-only", &mediaReadOnly[INDEX]);
                            ImGui::SameLine();
                            ImGui::BeginDisabled(fileDialog->Pending() || diskMount.Pending());
                            if (ImGui::Button("Attach..."))
                            {
                                OpenDisk(KIND, slot, mediaReadOnly[INDEX]);
                            }
                            ImGui::EndDisabled();
                        }
                        ImGui::PopID();
                    }
                    ImGui::PopID();
                }
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Tape");
                ImGui::TableSetColumnIndex(1);
                SHOW_PATH(resources.tape.Inserted() ? &resources.tape.Path() : nullptr);
                ImGui::TableSetColumnIndex(2);
                if (ImGui::Button("Tape controls"))
                {
                    resources.settings.tapeVisible = true;
                    settingsDirty = true;
                }
                ImGui::EndTable();
            }
        }
        ImGui::End();
        if (WAS_OPEN != resources.settings.mediaVisible)
        {
            settingsDirty = true;
        }
    }
}

void Session::DrawKeyboard(bool focusLost)
{
    if (resources.settings.keyboard)
    {
        ImGui::SetNextWindowSize(ImVec2(950, 360), ImGuiCond_FirstUseEver);
        const bool WAS_OPEN = resources.settings.keyboard;
        if (ImGui::Begin("UKNC Keyboard", &resources.settings.keyboard, ImGuiWindowFlags_HorizontalScrollbar))
        {
            const bool LATIN = (resources.board.GetKeyboardRegister() & KEYB_LAT) != 0;
            ImGui::Text("UKNC mode: %s. Shift and Ctrl latch; click again to release.", LATIN ? "LAT" : "RUS");
            constexpr std::array LEGENDS{"Latin", "Cyrillic", "Both", "Follow UKNC"};
            ImGui::SetNextItemWidth(150);
            if (ImGui::Combo("Legend", &resources.settings.keyboardLegend, LEGENDS.data(),
                    static_cast<int>(LEGENDS.size())))
            {
                settingsDirty = true;
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(150);
            if (ImGui::SliderInt("Key size", &resources.settings.keyboardScale, 75, 175, "%d%%"))
            {
                settingsDirty = true;
            }
            const auto LEGEND = resources.settings.keyboardLegend == 3
                                    ? (LATIN ? virtual_keyboard::Legend::latin : virtual_keyboard::Legend::cyrillic)
                                    : static_cast<virtual_keyboard::Legend>(resources.settings.keyboardLegend);
            const float KEY_SCALE =
                static_cast<float>(resources.settings.keyboardScale * resources.settings.uiScale) / 10000.0F;
            const float TEXT_HEIGHT =
                (ImGui::GetTextLineHeight() * (LEGEND == virtual_keyboard::Legend::both ? 2.0F : 1.0F)) +
                (2.0F * ImGui::GetStyle().FramePadding.y);
            const float KEY_HEIGHT = std::max(30.0F * KEY_SCALE, TEXT_HEIGHT);
            ImGui::BeginDisabled(!running || focusLost ||
                                 ((SDL_GetWindowFlags(resources.window) & SDL_WINDOW_INPUT_FOCUS) == 0U));
            unsigned previous_row = 0;
            int index = 0;
            for (const auto& key : virtual_keyboard::Keys())
            {
                if ((index != 0) && key.row == previous_row)
                {
                    ImGui::SameLine();
                }
                previous_row = key.row;
                ImGui::PushID(index++);
                const bool DOWN = virtualKeys.Down(key.scan);
                if (DOWN)
                {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
                }
                const auto LABEL = virtual_keyboard::Label(key, LEGEND);
                ImGui::Button(LABEL.c_str(), ImVec2(38.0F * key.width * KEY_SCALE, KEY_HEIGHT));
                if (ImGui::IsItemActivated())
                {
                    if (const auto EVENT = virtualKeys.Press(key))
                    {
                        QueueKey(sdl_keyboard::Source::virtualKey, {.scan = EVENT->scan, .pressed = EVENT->pressed});
                    }
                }
                if (DOWN)
                {
                    ImGui::PopStyleColor();
                }
                ImGui::PopID();
            }
            ImGui::EndDisabled();
        }
        ImGui::End();
        if (WAS_OPEN != resources.settings.keyboard)
        {
            ReleaseVirtualKeys();
            settingsDirty = true;
        }
    }
}

void Session::DrawTape()
{
    if (resources.settings.tapeVisible)
    {
        ImGui::SetNextWindowSize(ImVec2(520, 260), ImGuiCond_FirstUseEver);
        const bool WAS_OPEN = resources.settings.tapeVisible;
        if (ImGui::Begin("Tape controls", &resources.settings.tapeVisible))
        {
            if (resources.tape.Inserted())
            {
                const auto PATH = resources.tape.Path().u8string();
                ImGui::TextWrapped("%s", reinterpret_cast<const char*>(PATH.c_str()));
                ImGui::Text("%s - %s", resources.tape.Recording() ? "Recording file" : "Playback file",
                            resources.tape.Playing() ? "playing" : "stopped");
                const auto POSITION = tape::Centiseconds(resources.tape.Position(), resources.tape.Frequency());
                const auto LENGTH = tape::Centiseconds(resources.tape.Length(), resources.tape.Frequency());
                ImGui::Text("%llu:%02llu.%02llu / %llu:%02llu.%02llu  (%d Hz)",
                            static_cast<unsigned long long>(POSITION / 6000),
                            static_cast<unsigned long long>(POSITION / 100 % 60),
                            static_cast<unsigned long long>(POSITION % 100),
                            static_cast<unsigned long long>(LENGTH / 6000),
                            static_cast<unsigned long long>(LENGTH / 100 % 60),
                            static_cast<unsigned long long>(LENGTH % 100), resources.tape.Frequency());
                std::uint32_t at = resources.tape.Position(), low = 0, high = resources.tape.Length();
                ImGui::BeginDisabled(resources.tape.Playing() || resources.tape.Recording() || high == 0);
                ImGui::SetNextItemWidth(-1);
                if (ImGui::SliderScalar("##tape-position", ImGuiDataType_U32, &at, &low, &high, ""))
                {
                    (void)SeekTape(at);
                }
                ImGui::EndDisabled();
                if (resources.tape.Recording())
                {
                    ImGui::TextDisabled("Seeking is unavailable for recordings.");
                }
                else if (resources.tape.Playing())
                {
                    ImGui::TextDisabled("Stop playback to seek.");
                }
                std::array<float, 256> graph{};
                const auto WAVEFORM = resources.tape.Waveform();
                std::ranges::transform(WAVEFORM, graph.begin(),
                                       [](std::uint8_t sample) { return static_cast<float>(sample); });
                ImGui::PlotLines("##tape-signal", graph.data(), static_cast<int>(graph.size()), 0, "Signal", 0.0F,
                    255.0F, ImVec2(-1, 60));
                if (ImGui::Button(resources.tape.Playing() ? "Stop" : resources.tape.Recording() ? "Record"
                                                                                                 : "Play"))
                {
                    (void)ToggleTape();
                }
                ImGui::SameLine();
                if (ImGui::Button("Rewind"))
                {
                    (void)RewindTape();
                }
                ImGui::SameLine();
                if (ImGui::Button("Eject"))
                {
                    (void)CloseTape();
                }
            }
            else
            {
                ImGui::TextUnformatted(tapePrepare.Pending() ? (tapePrepare.Mode() == preview_tape::FileMode::recording
                                                                    ? "Creating WAV..."
                                                                    : "Opening WAV...")
                                                             : "No tape inserted.");
                ImGui::BeginDisabled(fileDialog->Pending() || tapePrepare.Pending());
                if (ImGui::Button("Open WAV...") && !sdl_file_dialog::OpenTape(fileDialog, *resources.window))
                {
                    actionError = "Could not open the file dialog.";
                    showActionError = true;
                }
                ImGui::SameLine();
                if (ImGui::Button("Create WAV...") && !sdl_file_dialog::SaveTape(fileDialog, *resources.window))
                {
                    actionError = "Could not open the file dialog.";
                    showActionError = true;
                }
                ImGui::EndDisabled();
            }
        }
        ImGui::End();
        if (WAS_OPEN != resources.settings.tapeVisible)
        {
            settingsDirty = true;
        }
    }
}

bool Session::DrawSprite(frame_pacing::Clock::time_point started)
{
    if (resources.settings.spriteViewer)
    {
        ImGui::SetNextWindowSize(ImVec2(570, 690), ImGuiCond_FirstUseEver);
        const bool WAS_OPEN = resources.settings.spriteViewer;
        if (ImGui::Begin("Sprite viewer", &resources.settings.spriteViewer))
        {
            ImGui::SetNextItemWidth(110);
            if (ImGui::InputText("Address (octal)", spriteAddress.data(), spriteAddress.size(),
                                 ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_EnterReturnsTrue))
            {
                const auto PARSED = preview_debugger::ParseWord(spriteAddress.data());
                if (!PARSED)
                {
                    spriteError = "Enter an octal address from 000000 to 177777.";
                }
                else
                {
                    resources.settings.spriteAddress = *PARSED;
                    settingsDirty = true;
                    spriteError.clear();
                }
            }
            if (!spriteError.empty())
            {
                ImGui::TextWrapped("%s", spriteError.c_str());
            }
            if (ImGui::SliderInt("Width (bytes)", &resources.settings.spriteWidth, 1, 32))
            {
                settingsDirty = true;
            }
            constexpr std::array MODES{"Black and white", "Green/red on black", "Cyan/magenta on blue",
                                       "Red/green on black", "Magenta/cyan on blue"};
            if (ImGui::Combo("Colors", &resources.settings.spriteMode, MODES.data(), static_cast<int>(MODES.size())))
            {
                settingsDirty = true;
            }
            const auto PAGE = sprite::PageBytes(resources.settings.spriteWidth, resources.settings.spriteMode);
            const auto MOVE_PAGE = [&](int direction) {
                resources.settings.spriteAddress =
                    static_cast<std::uint16_t>(resources.settings.spriteAddress + (direction * PAGE));
                WriteOctalAddress(spriteAddress, resources.settings.spriteAddress);
                spriteError.clear();
                settingsDirty = true;
            };
            if (ImGui::Button("Previous page"))
            {
                MOVE_PAGE(-1);
            }
            ImGui::SameLine();
            if (ImGui::Button("Next page"))
            {
                MOVE_PAGE(1);
            }
            ImGui::TextDisabled("CPU memory, current CPU mode; page: %d bytes", PAGE);
            const preview_sprite::Selection SELECTION{.address = resources.settings.spriteAddress, .width = resources.settings.spriteWidth, .mode = resources.settings.spriteMode};
            const bool PREPARED = spriteImage.Update(resources.board, SELECTION);
            const auto IMAGE = spriteImage.Get(SELECTION);
            const bool UPLOAD = IMAGE && ((spriteTexture.Get() == nullptr) || IMAGE->revision != uploadedSpriteRevision);
            if (!PREPARED || (UPLOAD && !spriteTexture.Update(IMAGE->pixels)))
            {
                actionError = "Could not prepare the sprite image.";
                showActionError = true;
                resources.settings.spriteViewer = false;
                settingsDirty = true;
            }
            else if (IMAGE)
            {
                if (UPLOAD)
                {
                    uploadedSpriteRevision = IMAGE->revision;
                }
                const auto ID = static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(spriteTexture.Get()));
                ImGui::Image(ImTextureRef(ID), ImVec2(sprite::Width * 2.0F, sprite::Height * 2.0F));
            }
            else
            {
                ImGui::Dummy(ImVec2(sprite::Width * 2.0F, sprite::Height * 2.0F));
            }
#ifdef UKNCBTL_TEST_HOOKS
            if (smoke.spriteImage && smoke.spriteTestPhase < 4)
            {
                if (!PREPARED || !resources.settings.spriteViewer)
                {
                    return false;
                }
                if (smoke.spriteTestPhase == 0 && IMAGE)
                {
                    if (!UPLOAD || IMAGE->pixels.front() != 0xffffffffU)
                    {
                        return false;
                    }
                    ++smoke.spriteTestPhase;
                }
                else if (smoke.spriteTestPhase == 1)
                {
                    if (!IMAGE || UPLOAD)
                    {
                        return false;
                    }
                    resources.settings.spriteMode = 1;
                    ++smoke.spriteTestPhase;
                }
                else if (smoke.spriteTestPhase == 2 && IMAGE)
                {
                    if (!UPLOAD || IMAGE->pixels.front() != 0xff00ff00U)
                    {
                        return false;
                    }
                    SDL_Event reset{};
                    reset.type = SDL_EVENT_RENDER_DEVICE_RESET;
                    if (!SDL_PushEvent(&reset))
                    {
                        return false;
                    }
                    ++smoke.spriteTestPhase;
                }
                else if (smoke.spriteTestPhase == 3)
                {
                    if (!IMAGE || !UPLOAD || IMAGE->pixels.front() != 0xff00ff00U)
                    {
                        return false;
                    }
                    ++smoke.spriteTestPhase;
                    StartMachine(started);
                }
            }
#endif
        }
        ImGui::End();
        if (WAS_OPEN != resources.settings.spriteViewer)
        {
            settingsDirty = true;
        }
    }
    return true;
}

bool Session::ReportDeviceFailures()
{
    if (const auto FAILURE = resources.board.TakeFloppyFailure())
    {
        PauseMachine();
        if (showActionError && !actionError.empty())
        {
            actionError += '\n';
        }
        else
        {
            actionError.clear();
        }
        actionError += std::format("Floppy {}: ", FAILURE->slot + 1);
        if (FAILURE->error == FloppyError::readFailed)
        {
            actionError += "Image read failed; the drive is now write-protected.";
        }
        else if (FAILURE->error == FloppyError::writeFailed)
        {
            actionError += "Image write failed; track changes remain in memory.";
        }
        else
        {
            actionError += "The changed track cannot be represented in this image; changes remain in memory.";
        }
        actionError += " Emulation was paused.";
        showActionError = true;
    }
    if (const auto FAILURE = resources.board.TakeHardDiskFailure())
    {
        PauseMachine();
        if (showActionError && !actionError.empty())
        {
            actionError += '\n';
        }
        else
        {
            actionError.clear();
        }
        actionError += std::format("Hard disk {}: image {} failed. Emulation was paused.", FAILURE->slot + 1,
                                   FAILURE->error == HardDiskError::readFailed ? "read" : "write");
        if (FAILURE->error == HardDiskError::writeFailed)
        {
            actionError += " The affected sector may not have been saved.";
        }
        showActionError = true;
    }
    if (resources.debugger.PollTraceError() && RunBoardOperation([&] { return resources.debugger.TakeTraceError(); }))
    {
        traceErrorUnacknowledged = true;
        if (showActionError && !actionError.empty())
        {
            actionError += '\n';
        }
        else
        {
            actionError.clear();
        }
        actionError += "Trace output failed and tracing was stopped.";
        showActionError = true;
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.traceFailure)
        {
            if (smoke.verifiedTraceRecovery || (resources.debugger.TracePath() != nullptr) || (resources.debugger.TraceMask() != 0U))
            {
                return false;
            }
            preview_debugger::testing::FailWorkerTraceWrites(false);
            if (!StartTrace(PathFromUtf8(smoke.tracePath), SmokeTest::traceMask))
            {
                return false;
            }
            smoke.verifiedTraceRecovery = true;
            traceErrorUnacknowledged = false; // Simulate acknowledging the test dialog.
        }
        if (smoke.traceFailureExit)
        {
            done = true;
        }
#endif
    }
    return true;
}

bool Session::DrawPopups()
{
    if (showDropChooser)
    {
        ImGui::OpenPopup("Open dropped file");
        showDropChooser = false;
    }
    if (ImGui::BeginPopupModal("Open dropped file", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        if (droppedFile)
        {
            ImGui::TextWrapped("%s", droppedFile->c_str());
            ImGui::TextUnformatted("Choose how to use this file:");
            ImGui::Checkbox("Mount disk read-only", &dropReadOnly);
            ImGui::TextDisabled("Eject media first; hard disks also require a cartridge.");
            const auto CHOOSE = [&](const char* label, sdl_file_dialog::Command command, bool enabled) {
                ImGui::BeginDisabled(!enabled);
                if (ImGui::Button(label))
                {
                    if (fileDialog->Begin())
                    {
                        fileDialog->Complete({.status = sdl_file_dialog::Status::selected, .path = *droppedFile, .command = command});
                        droppedFile.reset();
                        ImGui::CloseCurrentPopup();
                    }
                    else
                    {
                        actionError = "Finish the current file selection and try again.";
                        showActionError = true;
                    }
                }
                ImGui::EndDisabled();
            };
            for (int slot = 0; slot < 4; ++slot)
            {
                if (slot != 0)
                {
                    ImGui::SameLine();
                }
                const auto LABEL = std::format("Floppy {}", slot);
                CHOOSE(LABEL.c_str(), sdl_file_dialog::command::MountDisk{.kind = media_slots::Kind::floppy, .slot = slot, .readOnly = dropReadOnly},
                    !resources.media.Attached(media_slots::Kind::floppy, slot) && !diskMount.Pending());
            }
            for (int slot = 0; slot < 2; ++slot)
            {
                if (slot != 0)
                {
                    ImGui::SameLine();
                }
                const auto LABEL = std::format("Hard disk {}", slot + 1);
                CHOOSE(LABEL.c_str(), sdl_file_dialog::command::MountDisk{.kind = media_slots::Kind::hardDisk, .slot = slot, .readOnly = dropReadOnly},
                    resources.roms.Inserted(slot) && !resources.media.Attached(media_slots::Kind::hardDisk, slot) &&
                        !diskMount.Pending());
            }
            for (int slot = 0; slot < 2; ++slot)
            {
                if (slot != 0)
                {
                    ImGui::SameLine();
                }
                const auto LABEL = std::format("Cartridge {}", slot + 1);
                CHOOSE(LABEL.c_str(), sdl_file_dialog::command::LoadCartridge{slot},
                       !resources.roms.Inserted(slot));
            }
            CHOOSE("System ROM and reset", sdl_file_dialog::command::LoadSystemRom{}, true);
            CHOOSE("Load state", sdl_file_dialog::command::LoadSnapshot{}, true);
            CHOOSE("Open tape", sdl_file_dialog::command::OpenTape{},
                   !resources.tape.Inserted() && !tapePrepare.Pending());
            CHOOSE("Load disassembly subtitles", sdl_file_dialog::command::LoadSubtitles{},
                   true);
            if (ImGui::Button("Cancel"))
            {
                droppedFile.reset();
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
    if (showFloppyQuit)
    {
        ImGui::OpenPopup("Unsaved floppy changes");
        showFloppyQuit = false;
    }
    if (ImGui::BeginPopupModal("Unsaved floppy changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextWrapped(
            "The floppy image could not be updated. Track changes are still in memory.\n"
            "Retry after correcting the problem, cancel exit, or exit anyway and risk losing the changes.");
        if (ImGui::Button("Retry and exit"))
        {
            if (FlushFloppy())
            {
                (void)resources.board.TakeFloppyFailure();
                done = true;
                ImGui::CloseCurrentPopup();
            }
            else
            {
                (void)resources.board.TakeFloppyFailure();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Exit anyway"))
        {
            forceQuit = true;
            done = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (showActionError)
    {
        constexpr std::string_view SCREENSHOT_ERROR = "Could not save the screenshot image.";
        constexpr std::string_view SNAPSHOT_ERROR = "Could not save the state image.";
        constexpr std::string_view TRACE_ERROR = "Trace output failed and tracing was stopped.";
        constexpr std::string_view DISK_ERROR = "Could not create the disk image.";
        constexpr std::string_view EXPORT_ERROR = "Could not save the debugger export. The file may be incomplete.";
        if (screenshotErrorUnacknowledged && !actionError.contains(SCREENSHOT_ERROR))
        {
            if (!actionError.empty())
            {
                actionError += '\n';
            }
            actionError += SCREENSHOT_ERROR;
        }
        if (snapshotErrorUnacknowledged && !actionError.contains(SNAPSHOT_ERROR))
        {
            if (!actionError.empty())
            {
                actionError += '\n';
            }
            actionError += SNAPSHOT_ERROR;
        }
        if (traceErrorUnacknowledged && !actionError.contains(TRACE_ERROR))
        {
            if (!actionError.empty())
            {
                actionError += '\n';
            }
            actionError += TRACE_ERROR;
        }
        if (diskErrorUnacknowledged && !actionError.contains(DISK_ERROR))
        {
            if (!actionError.empty())
            {
                actionError += '\n';
            }
            actionError += DISK_ERROR;
        }
        if (exportErrorUnacknowledged && !actionError.contains(EXPORT_ERROR))
        {
            if (!actionError.empty())
            {
                actionError += '\n';
            }
            actionError += EXPORT_ERROR;
        }
        if (printerErrorUnacknowledged && !actionError.contains(printerError))
        {
            if (!actionError.empty())
            {
                actionError += '\n';
            }
            actionError += printerError;
        }
        if (tapeCreateErrorUnacknowledged && !actionError.contains(tapeCreateError))
        {
            if (!actionError.empty())
            {
                actionError += '\n';
            }
            actionError += tapeCreateError;
        }
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.screenshotErrorMerge && screenshotErrorUnacknowledged)
        {
            if (!actionError.contains("Another operation failed.") ||
                !actionError.contains(SCREENSHOT_ERROR))
            {
                return false;
            }
            smoke.verifiedScreenshotErrorMerge = true;
            screenshotErrorUnacknowledged = false; // Simulate acknowledging the test dialog.
        }
#endif
        ImGui::OpenPopup("Error");
        showActionError = false;
    }
    if (ImGui::BeginPopupModal("Error", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextWrapped("%s", actionError.c_str());
        if (ImGui::Button("OK"))
        {
            if (actionError.contains("Could not save the screenshot image."))
            {
                screenshotErrorUnacknowledged = false;
            }
            if (actionError.contains("Could not save the state image."))
            {
                snapshotErrorUnacknowledged = false;
            }
            if (actionError.contains("Trace output failed and tracing was stopped."))
            {
                traceErrorUnacknowledged = false;
            }
            if (actionError.contains("Could not create the disk image."))
            {
                diskErrorUnacknowledged = false;
            }
            if (actionError.contains("Could not save the debugger export. The file may be incomplete."))
            {
                exportErrorUnacknowledged = false;
            }
            if (actionError.contains(printerError))
            {
                printerErrorUnacknowledged = false;
            }
            if (actionError.contains(tapeCreateError))
            {
                tapeCreateErrorUnacknowledged = false;
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    return true;
}
} // namespace sdl_frontend
