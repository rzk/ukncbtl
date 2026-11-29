/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include "DiskImageFile.h"
#include "VideoPalette.h"
#include "SpriteDecoder.h"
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
        const bool wasOpen = resources.settings.mediaVisible;
        if (ImGui::Begin("Media manager", &resources.settings.mediaVisible))
        {
            ImGui::TextDisabled(resources.settings.restoreMedia ? "Media restoration is enabled."
                                                                : "Media restoration is disabled.");
            if (ImGui::BeginTable("media-slots", 3,
                                  ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
            {
                ImGui::TableSetupColumn("Slot", ImGuiTableColumnFlags_WidthFixed,
                                        100.0f * ImGui::GetStyle().FontScaleMain);
                ImGui::TableSetupColumn("Image", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed,
                                        190.0f * ImGui::GetStyle().FontScaleMain);
                ImGui::TableHeadersRow();
                const auto showPath = [](const std::filesystem::path* path) {
                    if (!path)
                    {
                        ImGui::TextDisabled("Empty");
                        return;
                    }
                    const auto text = path->u8string();
                    ImGui::TextWrapped("%s", reinterpret_cast<const char*>(text.c_str()));
                };
                for (int slot = 0; slot < 2; ++slot)
                {
                    ImGui::PushID("cartridge");
                    ImGui::PushID(slot);
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::Text("Cartridge %d", slot + 1);
                    ImGui::TableSetColumnIndex(1);
                    showPath(resources.roms.CartridgePath(slot));
                    ImGui::TableSetColumnIndex(2);
                    if (resources.roms.Inserted(slot))
                    {
                        if (ImGui::Button("Eject")) EjectCartridge(slot);
                    }
                    else
                    {
                        ImGui::BeginDisabled(fileDialog->Pending());
                        if (ImGui::Button("Insert...")) OpenCartridge(slot);
                        ImGui::EndDisabled();
                    }
                    ImGui::PopID();
                    ImGui::PopID();
                }
                for (const auto kind : {media_slots::Kind::floppy, media_slots::Kind::hardDisk})
                {
                    ImGui::PushID(static_cast<int>(kind));
                    const int count = kind == media_slots::Kind::floppy ? 4 : 2;
                    for (int slot = 0; slot < count; ++slot)
                    {
                        ImGui::PushID(slot);
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        ImGui::Text(kind == media_slots::Kind::floppy ? "Floppy %d" : "Hard disk %d", slot + 1);
                        ImGui::TableSetColumnIndex(1);
                        showPath(resources.media.Path(kind, slot));
                        if (resources.media.ReadOnly(kind, slot)) ImGui::TextDisabled("Read-only");
                        ImGui::TableSetColumnIndex(2);
                        if (resources.media.Attached(kind, slot))
                        {
                            if (ImGui::Button("Eject")) EjectDisk(kind, slot);
                        }
                        else
                        {
                            const auto index =
                                static_cast<std::size_t>(slot + (kind == media_slots::Kind::floppy ? 0 : 4));
                            ImGui::Checkbox("Read-only", &mediaReadOnly[index]);
                            ImGui::SameLine();
                            ImGui::BeginDisabled(fileDialog->Pending() || diskMount.Pending());
                            if (ImGui::Button("Attach...")) OpenDisk(kind, slot, mediaReadOnly[index]);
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
                showPath(resources.tape.Inserted() ? &resources.tape.Path() : nullptr);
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
        if (wasOpen != resources.settings.mediaVisible) settingsDirty = true;
    }
}

void Session::DrawKeyboard(bool focusLost)
{
    if (resources.settings.keyboard)
    {
        ImGui::SetNextWindowSize(ImVec2(950, 360), ImGuiCond_FirstUseEver);
        const bool wasOpen = resources.settings.keyboard;
        if (ImGui::Begin("UKNC Keyboard", &resources.settings.keyboard, ImGuiWindowFlags_HorizontalScrollbar))
        {
            const bool latin = (resources.board.GetKeyboardRegister() & KEYB_LAT) != 0;
            ImGui::Text("UKNC mode: %s. Shift and Ctrl latch; click again to release.", latin ? "LAT" : "RUS");
            constexpr std::array legends{"Latin", "Cyrillic", "Both", "Follow UKNC"};
            ImGui::SetNextItemWidth(150);
            if (ImGui::Combo("Legend", &resources.settings.keyboardLegend, legends.data(),
                             static_cast<int>(legends.size())))
                settingsDirty = true;
            ImGui::SameLine();
            ImGui::SetNextItemWidth(150);
            if (ImGui::SliderInt("Key size", &resources.settings.keyboardScale, 75, 175, "%d%%")) settingsDirty = true;
            const auto legend = resources.settings.keyboardLegend == 3
                                    ? (latin ? virtual_keyboard::Legend::latin : virtual_keyboard::Legend::cyrillic)
                                    : static_cast<virtual_keyboard::Legend>(resources.settings.keyboardLegend);
            const float keyScale =
                static_cast<float>(resources.settings.keyboardScale * resources.settings.uiScale) / 10000.0f;
            const float textHeight =
                ImGui::GetTextLineHeight() * (legend == virtual_keyboard::Legend::both ? 2.0f : 1.0f) +
                2.0f * ImGui::GetStyle().FramePadding.y;
            const float keyHeight = std::max(30.0f * keyScale, textHeight);
            ImGui::BeginDisabled(!running || focusLost ||
                                 !(SDL_GetWindowFlags(resources.window) & SDL_WINDOW_INPUT_FOCUS));
            unsigned previousRow = 0;
            int index = 0;
            for (const auto& key : virtual_keyboard::Keys())
            {
                if (index && key.row == previousRow) ImGui::SameLine();
                previousRow = key.row;
                ImGui::PushID(index++);
                const bool down = virtualKeys.Down(key.scan);
                if (down) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
                const auto label = virtual_keyboard::Label(key, legend);
                ImGui::Button(label.c_str(), ImVec2(38.0f * key.width * keyScale, keyHeight));
                if (ImGui::IsItemActivated())
                    if (const auto event = virtualKeys.Press(key))
                        QueueKey(sdl_keyboard::Source::virtualKey, {event->scan, event->pressed});
                if (down) ImGui::PopStyleColor();
                ImGui::PopID();
            }
            ImGui::EndDisabled();
        }
        ImGui::End();
        if (wasOpen != resources.settings.keyboard)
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
        const bool wasOpen = resources.settings.tapeVisible;
        if (ImGui::Begin("Tape controls", &resources.settings.tapeVisible))
        {
            if (resources.tape.Inserted())
            {
                const auto path = resources.tape.Path().u8string();
                ImGui::TextWrapped("%s", reinterpret_cast<const char*>(path.c_str()));
                ImGui::Text("%s - %s", resources.tape.Recording() ? "Recording file" : "Playback file",
                            resources.tape.Playing() ? "playing" : "stopped");
                const auto position = tape::Centiseconds(resources.tape.Position(), resources.tape.Frequency());
                const auto length = tape::Centiseconds(resources.tape.Length(), resources.tape.Frequency());
                ImGui::Text("%llu:%02llu.%02llu / %llu:%02llu.%02llu  (%d Hz)",
                            static_cast<unsigned long long>(position / 6000),
                            static_cast<unsigned long long>(position / 100 % 60),
                            static_cast<unsigned long long>(position % 100),
                            static_cast<unsigned long long>(length / 6000),
                            static_cast<unsigned long long>(length / 100 % 60),
                            static_cast<unsigned long long>(length % 100), resources.tape.Frequency());
                std::uint32_t at = resources.tape.Position(), low = 0, high = resources.tape.Length();
                ImGui::BeginDisabled(resources.tape.Playing() || resources.tape.Recording() || high == 0);
                ImGui::SetNextItemWidth(-1);
                if (ImGui::SliderScalar("##tape-position", ImGuiDataType_U32, &at, &low, &high, "")) (void)SeekTape(at);
                ImGui::EndDisabled();
                if (resources.tape.Recording())
                    ImGui::TextDisabled("Seeking is unavailable for recordings.");
                else if (resources.tape.Playing())
                    ImGui::TextDisabled("Stop playback to seek.");
                std::array<float, 256> graph{};
                const auto waveform = resources.tape.Waveform();
                std::ranges::transform(waveform, graph.begin(),
                                       [](std::uint8_t sample) { return static_cast<float>(sample); });
                ImGui::PlotLines("##tape-signal", graph.data(), static_cast<int>(graph.size()), 0, "Signal", 0.0f,
                                 255.0f, ImVec2(-1, 60));
                if (ImGui::Button(resources.tape.Playing() ? "Stop" : resources.tape.Recording() ? "Record" : "Play"))
                    (void)ToggleTape();
                ImGui::SameLine();
                if (ImGui::Button("Rewind")) (void)RewindTape();
                ImGui::SameLine();
                if (ImGui::Button("Eject")) (void)CloseTape();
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
        if (wasOpen != resources.settings.tapeVisible) settingsDirty = true;
    }
}

bool Session::DrawSprite(frame_pacing::Clock::time_point started)
{
    if (resources.settings.spriteViewer)
    {
        ImGui::SetNextWindowSize(ImVec2(570, 690), ImGuiCond_FirstUseEver);
        const bool wasOpen = resources.settings.spriteViewer;
        if (ImGui::Begin("Sprite viewer", &resources.settings.spriteViewer))
        {
            ImGui::SetNextItemWidth(110);
            if (ImGui::InputText("Address (octal)", spriteAddress.data(), spriteAddress.size(),
                                 ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_EnterReturnsTrue))
            {
                const auto parsed = preview_debugger::ParseWord(spriteAddress.data());
                if (!parsed)
                    spriteError = "Enter an octal address from 000000 to 177777.";
                else
                {
                    resources.settings.spriteAddress = *parsed;
                    settingsDirty = true;
                    spriteError.clear();
                }
            }
            if (!spriteError.empty()) ImGui::TextWrapped("%s", spriteError.c_str());
            if (ImGui::SliderInt("Width (bytes)", &resources.settings.spriteWidth, 1, 32)) settingsDirty = true;
            constexpr std::array modes{"Black and white", "Green/red on black", "Cyan/magenta on blue",
                                       "Red/green on black", "Magenta/cyan on blue"};
            if (ImGui::Combo("Colors", &resources.settings.spriteMode, modes.data(), static_cast<int>(modes.size())))
                settingsDirty = true;
            const auto page = sprite::PageBytes(resources.settings.spriteWidth, resources.settings.spriteMode);
            const auto movePage = [&](int direction) {
                resources.settings.spriteAddress =
                    static_cast<std::uint16_t>(resources.settings.spriteAddress + direction * page);
                WriteOctalAddress(spriteAddress, resources.settings.spriteAddress);
                spriteError.clear();
                settingsDirty = true;
            };
            if (ImGui::Button("Previous page")) movePage(-1);
            ImGui::SameLine();
            if (ImGui::Button("Next page")) movePage(1);
            ImGui::TextDisabled("CPU memory, current CPU mode; page: %d bytes", page);
            const preview_sprite::Selection selection{resources.settings.spriteAddress, resources.settings.spriteWidth,
                                                      resources.settings.spriteMode};
            const bool prepared = spriteImage.Update(resources.board, selection);
            const auto image = spriteImage.Get(selection);
            const bool upload = image && (!spriteTexture.Get() || image->revision != uploadedSpriteRevision);
            if (!prepared || (upload && !spriteTexture.Update(image->pixels)))
            {
                actionError = "Could not prepare the sprite image.";
                showActionError = true;
                resources.settings.spriteViewer = false;
                settingsDirty = true;
            }
            else if (image)
            {
                if (upload) uploadedSpriteRevision = image->revision;
                const auto id = static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(spriteTexture.Get()));
                ImGui::Image(ImTextureRef(id), ImVec2(sprite::Width * 2.0f, sprite::Height * 2.0f));
            }
            else
                ImGui::Dummy(ImVec2(sprite::Width * 2.0f, sprite::Height * 2.0f));
#ifdef UKNCBTL_TEST_HOOKS
            if (smoke.spriteImage && smoke.spriteTestPhase < 4)
            {
                if (!prepared || !resources.settings.spriteViewer) return false;
                if (smoke.spriteTestPhase == 0 && image)
                {
                    if (!upload || image->pixels.front() != 0xffffffffu) return false;
                    ++smoke.spriteTestPhase;
                }
                else if (smoke.spriteTestPhase == 1)
                {
                    if (!image || upload) return false;
                    resources.settings.spriteMode = 1;
                    ++smoke.spriteTestPhase;
                }
                else if (smoke.spriteTestPhase == 2 && image)
                {
                    if (!upload || image->pixels.front() != 0xff00ff00u) return false;
                    SDL_Event reset{};
                    reset.type = SDL_EVENT_RENDER_DEVICE_RESET;
                    if (!SDL_PushEvent(&reset)) return false;
                    ++smoke.spriteTestPhase;
                }
                else if (smoke.spriteTestPhase == 3)
                {
                    if (!image || !upload || image->pixels.front() != 0xff00ff00u) return false;
                    ++smoke.spriteTestPhase;
                    StartMachine(started);
                }
            }
#endif
        }
        ImGui::End();
        if (wasOpen != resources.settings.spriteViewer) settingsDirty = true;
    }
    return true;
}

bool Session::ReportDeviceFailures()
{
    if (const auto failure = resources.board.TakeFloppyFailure())
    {
        PauseMachine();
        if (showActionError && !actionError.empty())
            actionError += "\n";
        else
            actionError.clear();
        actionError += std::format("Floppy {}: ", failure->slot + 1);
        if (failure->error == FloppyError::readFailed)
            actionError += "Image read failed; the drive is now write-protected.";
        else if (failure->error == FloppyError::writeFailed)
            actionError += "Image write failed; track changes remain in memory.";
        else
            actionError += "The changed track cannot be represented in this image; changes remain in memory.";
        actionError += " Emulation was paused.";
        showActionError = true;
    }
    if (const auto failure = resources.board.TakeHardDiskFailure())
    {
        PauseMachine();
        if (showActionError && !actionError.empty())
            actionError += "\n";
        else
            actionError.clear();
        actionError += std::format("Hard disk {}: image {} failed. Emulation was paused.", failure->slot + 1,
                                   failure->error == HardDiskError::readFailed ? "read" : "write");
        if (failure->error == HardDiskError::writeFailed)
            actionError += " The affected sector may not have been saved.";
        showActionError = true;
    }
    if (resources.debugger.PollTraceError() && RunBoardOperation([&] { return resources.debugger.TakeTraceError(); }))
    {
        traceErrorUnacknowledged = true;
        if (showActionError && !actionError.empty())
            actionError += "\n";
        else
            actionError.clear();
        actionError += "Trace output failed and tracing was stopped.";
        showActionError = true;
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.traceFailure)
        {
            if (smoke.verifiedTraceRecovery || resources.debugger.TracePath() || resources.debugger.TraceMask())
                return false;
            preview_debugger::testing::FailWorkerTraceWrites(false);
            if (!StartTrace(PathFromUtf8(smoke.tracePath), SmokeTest::traceMask)) return false;
            smoke.verifiedTraceRecovery = true;
            traceErrorUnacknowledged = false; // Simulate acknowledging the test dialog.
        }
        if (smoke.traceFailureExit) done = true;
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
            const auto choose = [&](const char* label, sdl_file_dialog::Purpose purpose, media_slots::Kind kind,
                                    int slot, bool enabled) {
                ImGui::BeginDisabled(!enabled);
                if (ImGui::Button(label))
                {
                    if (fileDialog->Begin())
                    {
                        fileDialog->Complete({kind, slot, sdl_file_dialog::Status::selected, *droppedFile, purpose, -1,
                                              0, 0, dropReadOnly});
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
                if (slot) ImGui::SameLine();
                const auto label = std::format("Floppy {}", slot);
                choose(label.c_str(), sdl_file_dialog::Purpose::disk, media_slots::Kind::floppy, slot,
                       !resources.media.Attached(media_slots::Kind::floppy, slot) && !diskMount.Pending());
            }
            for (int slot = 0; slot < 2; ++slot)
            {
                if (slot) ImGui::SameLine();
                const auto label = std::format("Hard disk {}", slot + 1);
                choose(label.c_str(), sdl_file_dialog::Purpose::disk, media_slots::Kind::hardDisk, slot,
                       resources.roms.Inserted(slot) && !resources.media.Attached(media_slots::Kind::hardDisk, slot) &&
                           !diskMount.Pending());
            }
            for (int slot = 0; slot < 2; ++slot)
            {
                if (slot) ImGui::SameLine();
                const auto label = std::format("Cartridge {}", slot + 1);
                choose(label.c_str(), sdl_file_dialog::Purpose::cartridge, media_slots::Kind::floppy, slot,
                       !resources.roms.Inserted(slot));
            }
            choose("System ROM and reset", sdl_file_dialog::Purpose::systemRom, media_slots::Kind::floppy, -1, true);
            choose("Load state", sdl_file_dialog::Purpose::snapshotLoad, media_slots::Kind::floppy, -1, true);
            choose("Open tape", sdl_file_dialog::Purpose::tapeOpen, media_slots::Kind::floppy, -1,
                   !resources.tape.Inserted() && !tapePrepare.Pending());
            choose("Load disassembly subtitles", sdl_file_dialog::Purpose::subtitles, media_slots::Kind::floppy, -1,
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
                (void)resources.board.TakeFloppyFailure();
        }
        ImGui::SameLine();
        if (ImGui::Button("Exit anyway"))
        {
            forceQuit = true;
            done = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (showActionError)
    {
        constexpr std::string_view screenshotError = "Could not save the screenshot image.";
        constexpr std::string_view snapshotError = "Could not save the state image.";
        constexpr std::string_view traceError = "Trace output failed and tracing was stopped.";
        constexpr std::string_view diskError = "Could not create the disk image.";
        constexpr std::string_view exportError = "Could not save the debugger export. The file may be incomplete.";
        if (screenshotErrorUnacknowledged && actionError.find(screenshotError) == std::string::npos)
        {
            if (!actionError.empty()) actionError += "\n";
            actionError += screenshotError;
        }
        if (snapshotErrorUnacknowledged && actionError.find(snapshotError) == std::string::npos)
        {
            if (!actionError.empty()) actionError += "\n";
            actionError += snapshotError;
        }
        if (traceErrorUnacknowledged && actionError.find(traceError) == std::string::npos)
        {
            if (!actionError.empty()) actionError += "\n";
            actionError += traceError;
        }
        if (diskErrorUnacknowledged && actionError.find(diskError) == std::string::npos)
        {
            if (!actionError.empty()) actionError += "\n";
            actionError += diskError;
        }
        if (exportErrorUnacknowledged && actionError.find(exportError) == std::string::npos)
        {
            if (!actionError.empty()) actionError += "\n";
            actionError += exportError;
        }
        if (printerErrorUnacknowledged && actionError.find(printerError) == std::string::npos)
        {
            if (!actionError.empty()) actionError += "\n";
            actionError += printerError;
        }
        if (tapeCreateErrorUnacknowledged && actionError.find(tapeCreateError) == std::string::npos)
        {
            if (!actionError.empty()) actionError += "\n";
            actionError += tapeCreateError;
        }
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.screenshotErrorMerge && screenshotErrorUnacknowledged)
        {
            if (actionError.find("Another operation failed.") == std::string::npos ||
                actionError.find(screenshotError) == std::string::npos)
                return false;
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
            if (actionError.find("Could not save the screenshot image.") != std::string::npos)
                screenshotErrorUnacknowledged = false;
            if (actionError.find("Could not save the state image.") != std::string::npos)
                snapshotErrorUnacknowledged = false;
            if (actionError.find("Trace output failed and tracing was stopped.") != std::string::npos)
                traceErrorUnacknowledged = false;
            if (actionError.find("Could not create the disk image.") != std::string::npos)
                diskErrorUnacknowledged = false;
            if (actionError.find("Could not save the debugger export. The file may be incomplete.") !=
                std::string::npos)
                exportErrorUnacknowledged = false;
            if (actionError.find(printerError) != std::string::npos) printerErrorUnacknowledged = false;
            if (actionError.find(tapeCreateError) != std::string::npos) tapeCreateErrorUnacknowledged = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    return true;
}
} // namespace sdl_frontend
