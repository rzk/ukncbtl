/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include "util/Profiler.h"
#include "emubase/Board.h"
#include <format>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace sdl_frontend
{
Session::Session(SessionResources resources, SmokeOptions smokeOptions, bool initialSound, std::string startupError)
    : resources(resources), smokeOptions(smokeOptions), initialSound(initialSound),
      actionError(std::move(startupError)), soundEnabled(initialSound)
{
}

int Session::Run(const preview_options::Options& options, preview_media_restore::StartupMedia& startup)
{
    if (options.recordReplay)
    {
        auto started = replay::Recorder::Start(*options.recordReplay, resources.board);
        if (!started)
        {
            SDL_Log("Could not start replay recording: %s.", replay::Describe(started.error()).data());
            return 1;
        }
        replayRecorder.emplace(std::move(*started));
    }
    commandSystem = options.rom.has_value();
    commandTape = options.tape.has_value();
    for (std::size_t index = 0; index < commandFloppies.size(); ++index)
    {
        commandFloppies[index] = options.floppies[index].has_value();
    }
    for (std::size_t index = 0; index < commandCartridges.size(); ++index)
    {
        commandCartridges[index] = options.cartridges[index].has_value();
        commandHardDisks[index] = options.hardDisks[index].has_value();
    }
    if (options.state)
    {
        if (Conflicts(*options.state) || !resources.snapshots.Restore(startup.stateImage, [] {}))
        {
            SDL_Log("Could not load the requested state; check the file and whether it is already in use.");
            return 1;
        }
        startup.stateImage = std::vector<std::uint8_t>{};
        resources.roms.MarkRestoredFromSnapshot();
        resources.printer.Synchronize();
        resources.debugger.ClearHistory();
    }
    running = preview_options::StartRunning(options, resources.settings.autostart, !startup.restoreErrors.empty());
    if (options.boot != 0)
    {
        (void)autoBoot.Start(options.boot);
    }
    scheduler.Restart(frame_pacing::Clock::now());
    if (smokeOptions.enabled)
    {
        (void)console.Submit("h", resources.debugger, debugProcessor, running);
    }
    WriteOctalAddress(spriteAddress, resources.settings.spriteAddress);
    if (smokeOptions.enabled)
    {
        droppedFile = "smoke-test.dsk";
        showDropChooser = true;
    }

#ifdef UKNCBTL_TEST_HOOKS
    if (!PrepareSmokeTest())
    {
        return 1;
    }
#endif
    boardExecution.emplace(resources.debugger, [this] { return RunFrame(); });
#ifdef UKNCBTL_TEST_HOOKS
    const bool REPLAY_TEST = replayRecorder && SDL_getenv("UKNCBTL_TEST_REPLAY_RECORD") != nullptr;
    const auto queue_replay_key = [&](bool pressed) {
        SDL_Event event{};
        event.type = pressed ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.windowID = SDL_GetWindowID(resources.window);
        event.key.scancode = SDL_SCANCODE_A;
        event.key.key = SDLK_A;
        event.key.down = pressed;
        return SDL_PushEvent(&event);
    };
    bool replay_key_released = false;
    if (REPLAY_TEST && !queue_replay_key(true))
    {
        return 1;
    }
    if (!StartSmokeOutputs())
    {
        return 1;
    }
#endif

    while (true)
    {
        UKNC_PROFILE_FRAME();
        UKNC_PROFILE_SCOPE("SDL main loop");
        resources.completionWake.Clear();
        CollectFileOutputs();
        if (done)
        {
            const bool CAN_QUIT = forceQuit || FlushFloppy();
#ifdef UKNCBTL_TEST_HOOKS
            if (smoke.boardOperations && (smoke.diskMountPath != nullptr) &&
                (!CAN_QUIT || !smoke.verifiedDiskEject || smoke.pumpedBoardOperations != 3))
            {
                return 1;
            }
#endif
            if (CAN_QUIT)
            {
                break;
            }
            (void)resources.board.TakeFloppyFailure();
            done = false;
            PauseMachine();
            showFloppyQuit = true;
        }
        if (!CollectClipboard())
        {
            return 1;
        }
        const auto DISK_KIND = diskMount.DiskKind();
        if (!CollectMedia(DISK_KIND))
        {
            return 1;
        }

        UiFrame ui;
#ifdef UKNCBTL_TEST_HOOKS
        if (!PrepareSmokeFrame(ui))
        {
            return 1;
        }
#endif
        const auto STARTED = std::chrono::steady_clock::now();
        if (!PollEvents(ui))
        {
            return 1;
        }
        if (done)
        {
            continue;
        }
        if (!CollectAudio() || !HandleFileSelection(ui))
        {
            return 1;
        }
        if (done)
        {
            continue;
        }

        BeginGui(ui, STARTED);
#ifdef UKNCBTL_TEST_HOOKS
        if (!CheckSmokeDiskEject(DISK_KIND))
        {
            return 1;
        }
#endif
        if (replayRecorder)
        {
            DrawRecordingControls(ui);
        }
        else
        {
            UKNC_PROFILE_SCOPE("ImGui interface");
            DrawMenu(ui, STARTED);
            DrawBars(ui, STARTED);
            DrawMedia();
            DrawKeyboard(ui.focusLost);
            DrawTape();
            DrawDebugger(ui, STARTED);
            if (!DrawSprite(STARTED))
            {
                return 1;
            }
            DrawConsole(STARTED);
            if (!ReportDeviceFailures() || !DrawPopups())
            {
                return 1;
            }
        }
        if (!RenderFrame(ui, STARTED))
        {
            return 1;
        }
#ifdef UKNCBTL_TEST_HOOKS
        if (REPLAY_TEST && replayRecorder->Frames() != 0 && !replay_key_released)
        {
            if (!queue_replay_key(false))
            {
                return 1;
            }
            replay_key_released = true;
        }
        if (REPLAY_TEST && replayRecorder->Frames() >= 3)
        {
            done = true;
        }
        if (!CheckSmokeCompletion(STARTED))
        {
            return 1;
        }
#else
        if (smokeOptions.enabled && frames >= 3) done = true;
#endif
        {
            UKNC_PROFILE_SCOPE("Frame pacing wait");
            if (!done && memoryPanel.CollectSearch(*this))
            {
                ui.backgroundCompletedDuringEvents = true;
            }
            if (!done && !ui.backgroundCompletedDuringEvents)
            {
                (void)sdl_display::WaitForEvents(
                    scheduler.Delay(frame_pacing::Clock::now(), resources.settings.speed, running));
            }
        }
    }
    return Finish();
}

void Session::WriteOctalAddress(std::span<char, 16> text, std::uint16_t address)
{
    const auto RESULT = std::format_to_n(text.data(), text.size() - 1, "{:06o}", address);
    *RESULT.out = '\0';
}

int Session::ConsoleHistoryCallback(ImGuiInputTextCallbackData* data)
{
    auto& console = *static_cast<preview_console::Console*>(data->UserData);
    const auto TEXT = console.Navigate(data->EventKey == ImGuiKey_UpArrow ? -1 : 1);
    data->DeleteChars(0, data->BufTextLen);
    if (!TEXT.empty())
    {
        data->InsertChars(0, TEXT.data(), TEXT.data() + TEXT.size());
    }
    return 0;
}

void Session::ReportActionError(std::string_view message)
{
    if (showActionError && !actionError.empty())
    {
        actionError += '\n';
    }
    else
    {
        actionError.clear();
    }
    actionError += message;
    showActionError = true;
}

bool Session::CaptureUiLayout(preview_settings::Settings& destination)
{
    if (resetUiLayout)
    {
        destination.uiLayout.clear();
        return true;
    }
    std::size_t size = 0;
    const char* data = ImGui::SaveIniSettingsToMemory(&size);
    if ((data == nullptr) || size > preview_settings::MaxUiLayoutBytes)
    {
        return false;
    }
    destination.uiLayout.assign(data, size);
    return true;
}
} // namespace sdl_frontend
