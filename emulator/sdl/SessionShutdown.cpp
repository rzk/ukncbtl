/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"
#include "util/Profiler.h"

#include "emubase/Board.h"
#include <stdexcept>
#include <system_error>
#include <atomic>
#include <chrono>
#include <exception>
#include <optional>
#include <thread>
#include <utility>

namespace sdl_frontend
{
int Session::Finish()
{
    UKNC_PROFILE_SCOPE("SDL shutdown");
    // The last frame has returned the board. Capture everything that still
    // needs the window or ImGui before handing the board to shutdown.
    if (resources.settingsPath)
    {
        auto current_layout = resources.settings;
        if (CaptureUiLayout(current_layout))
        {
            if (resources.settings.uiLayout != current_layout.uiLayout)
            {
                resources.settings.uiLayout = std::move(current_layout.uiLayout);
                settingsDirty = true;
            }
        }
        else
        {
            SDL_Log("Could not save the tool window layout; existing layout retained.");
        }
        const auto CPU_BREAKPOINTS =
            resources.debugger.Breakpoints(preview_debugger::Processor::cpu).PermanentAddresses();
        const auto PPU_BREAKPOINTS =
            resources.debugger.Breakpoints(preview_debugger::Processor::ppu).PermanentAddresses();
        const bool DEBUGGER_PPU = debugProcessor == preview_debugger::Processor::ppu;
        if (resources.settings.cpuBreakpoints != CPU_BREAKPOINTS ||
            resources.settings.ppuBreakpoints != PPU_BREAKPOINTS || resources.settings.debuggerVisible != showDebugger ||
            resources.settings.consoleVisible != showConsole || resources.settings.debuggerPpu != DEBUGGER_PPU)
        {
            resources.settings.cpuBreakpoints = CPU_BREAKPOINTS;
            resources.settings.ppuBreakpoints = PPU_BREAKPOINTS;
            resources.settings.debuggerVisible = showDebugger;
            resources.settings.consoleVisible = showConsole;
            resources.settings.debuggerPpu = DEBUGGER_PPU;
            settingsDirty = true;
        }
        int width = 0, height = 0;
        const auto FLAGS = SDL_GetWindowFlags(resources.window);
        if (((FLAGS & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_FULLSCREEN)) == 0U) &&
            SDL_GetWindowSize(resources.window, &width, &height) && preview_settings::ValidWindowSize(width, height) &&
            (width != resources.settings.windowWidth || height != resources.settings.windowHeight))
        {
            resources.settings.windowWidth = width;
            resources.settings.windowHeight = height;
            settingsDirty = true;
        }
    }

#ifdef UKNCBTL_TEST_HOOKS
    if (smoke.tapeCreateExit && resources.tape.Inserted())
    {
        return 1;
    }
    const Uint32 SHUTDOWN_TEST_EVENT = smoke.shutdownPump ? SDL_RegisterEvents(1) : 0;
    if (smoke.shutdownPump && (SHUTDOWN_TEST_EVENT == 0U))
    {
        return 1;
    }
    std::atomic<bool> observed_shutdown_event{false};
#endif
    struct ShutdownResult
    {
        bool screenshotFailed = false;
        bool snapshotFailed = false;
        bool diskFailed = false;
        bool exportFailed = false;
        bool traceFailed = false;
        bool tapeFailed = false;
        bool printerFailed = false;
        std::optional<bool> tapeCreated;
        bool settingsFailed = false;
        std::optional<replay::Error> replayError;
    };
    const auto FINISH_SHUTDOWN = [&] {
        UKNC_PROFILE_SCOPE("Drain shutdown work");
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.shutdownPump)
        {
            SDL_Event event{};
            event.type = SHUTDOWN_TEST_EVENT;
            if (!SDL_PushEvent(&event))
            {
                throw std::runtime_error("Could not queue the shutdown test event");
            }
            const auto DEADLINE = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while (!observed_shutdown_event.load() && std::chrono::steady_clock::now() < DEADLINE)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            if (!observed_shutdown_event.load())
            {
                throw std::runtime_error("Shutdown did not pump events");
            }
        }
#endif
        ShutdownResult result;
        (void)resources.audioOpen.Finish();
        if (audioDeviceScan.Pending())
        {
            (void)audioDeviceScan.Take();
        }
        resources.audio.Close();
        const auto finish_failed = [](auto& operation) {
            const auto completed = operation.Finish();
            return completed && !*completed;
        };
        result.screenshotFailed = finish_failed(screenshotSave);
        result.snapshotFailed = finish_failed(snapshotSave);
        result.diskFailed = finish_failed(diskCreate);
        result.exportFailed = finish_failed(debuggerExport);
        resources.debugger.StopTrace();
        result.traceFailed = resources.debugger.TakeTraceError();
        if (auto pending = tapePrepare.Finish(); pending && pending->Mode() == preview_tape::FileMode::recording)
        {
            result.tapeCreated = pending->Close();
        }
        result.tapeFailed = !resources.tape.Close();
        result.printerFailed = !resources.printer.Stop();

        if (resources.settingsPath && settingsDirty)
        {
            result.settingsFailed = !preview_settings::Save(*resources.settingsPath, resources.settings);
        }

        // Readers may finish after quit. Release their results without
        // applying state or installing media on a board that is closing.
        (void)snapshotLoad.Finish();
        (void)romLoad.Finish();
        (void)subtitleLoad.Finish();
        diskMount.Discard();
        resources.board.DrainFloppyReadAhead();
        for (int slot = 0; slot < 2; ++slot)
        {
            if (resources.media.Attached(media_slots::Kind::hardDisk, slot) &&
                !resources.media.Eject(media_slots::Kind::hardDisk, slot))
            {
                SDL_Log("Could not detach hard disk %d during shutdown.", slot + 1);
            }
        }
        if (replayRecorder)
        {
            if (const auto saved = replayRecorder->Finish(); !saved)
            {
                result.replayError = saved.error();
            }
        }
        return result;
    };

    ShutdownResult shutdown;
    background::Job<ShutdownResult> shutdown_work(notifyUi);
    std::optional<ClipboardCopy::Outcome> final_clipboard_image, final_clipboard_text;
    try
    {
        try
        {
            shutdown_work.Start(FINISH_SHUTDOWN);
        }
        catch (const std::system_error&)
        {
            shutdown = FINISH_SHUTDOWN();
        }

        const auto COLLECT_SHUTDOWN_CLIPBOARD = [&] {
            while (const auto COPIED = clipboardCopy.Poll())
            {
                (COPIED->kind == ClipboardCopy::Kind::image ? final_clipboard_image : final_clipboard_text) =
                    COPIED->outcome;
            }
#ifdef UKNCBTL_TEST_HOOKS
            if (smoke.shutdownPump && SDL_HasEvent(SHUTDOWN_TEST_EVENT))
            {
                observed_shutdown_event.store(true);
            }
#endif
        };
        resources.completionWake.Clear();
        COLLECT_SHUTDOWN_CLIPBOARD();
        if ((shutdown_work.Pending() && !shutdown_work.Ready()) || clipboardCopy.Pending())
        {
            (void)SDL_SetWindowTitle(resources.window, "UKNCBTL - Finishing background work...");
            sdl_display::WaitForCompletion(
                resources.completionWake,
                [&](auto timeout) {
                    if (shutdown_work.Pending() && !shutdown_work.WaitFor(timeout))
                    {
                        return false;
                    }
                    if (!clipboardCopy.Pending())
                    {
                        return true;
                    }
                    if (timeout.count() != 0)
                    {
                        std::this_thread::sleep_for(timeout);
                    }
                    return false;
                },
                COLLECT_SHUTDOWN_CLIPBOARD);
        }
        if (shutdown_work.Pending())
        {
            shutdown = shutdown_work.Take();
        }
    }
    catch (const std::exception& error)
    {
        SDL_Log("Could not finish shutdown: %s", error.what());
        return 1;
    }
#ifdef UKNCBTL_TEST_HOOKS
    if (smoke.audioOpenExit &&
        (!smoke.verifiedAudioOpenExit || resources.audioOpen.Pending() || resources.audio.IsOpen()))
    {
        return 1;
    }
    if (smoke.clipboardExit && (final_clipboard_image != ClipboardCopy::Outcome::copied || !ImageOnClipboard()))
    {
        return 1;
    }
    if (smoke.screenTextExit && (final_clipboard_text != ClipboardCopy::Outcome::copied || !ScreenTextOnClipboard()))
    {
        return 1;
    }
#endif
    if (final_clipboard_image == ClipboardCopy::Outcome::failed)
    {
        SDL_Log("%.*s", static_cast<int>(clipboardError.size()), clipboardError.data());
    }
    if (final_clipboard_text == ClipboardCopy::Outcome::failed)
    {
        SDL_Log("%.*s", static_cast<int>(screenTextError.size()), screenTextError.data());
    }
    const bool REPORT_SCREENSHOT_ERROR = screenshotErrorUnacknowledged || shutdown.screenshotFailed;
#ifdef UKNCBTL_TEST_HOOKS
    if (smoke.screenshotFailureExit && !screenshotErrorUnacknowledged)
    {
        return 1;
    }
#endif
    if (REPORT_SCREENSHOT_ERROR)
    {
        SDL_Log("Could not save the screenshot image.");
#ifdef UKNCBTL_TEST_HOOKS
        if (!smoke.screenshotFailureExit)
#endif
        {
            (void)SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Screenshot", "Could not save the screenshot image.",
                resources.window);
        }
    }
#ifdef UKNCBTL_TEST_HOOKS
    if (smoke.snapshotFailureExit && !snapshotErrorUnacknowledged)
    {
        return 1;
    }
#endif
    if (snapshotErrorUnacknowledged || shutdown.snapshotFailed)
    {
        SDL_Log("Could not save the state image.");
#ifdef UKNCBTL_TEST_HOOKS
        if (!smoke.snapshotFailureExit)
#endif
        {
            (void)SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "State image", "Could not save the state image.",
                resources.window);
        }
    }
#ifdef UKNCBTL_TEST_HOOKS
    if (smoke.diskFailureExit && !diskErrorUnacknowledged)
    {
        return 1;
    }
#endif
    if (diskErrorUnacknowledged || shutdown.diskFailed)
    {
        SDL_Log("Could not create the disk image.");
#ifdef UKNCBTL_TEST_HOOKS
        if (!smoke.diskFailureExit)
#endif
        {
            (void)SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Disk image", "Could not create the disk image.",
                resources.window);
        }
    }
#ifdef UKNCBTL_TEST_HOOKS
    if (smoke.exportFailureExit && !exportErrorUnacknowledged)
    {
        return 1;
    }
#endif
    if (exportErrorUnacknowledged || shutdown.exportFailed)
    {
        SDL_Log("Could not save the debugger export. The file may be incomplete.");
#ifdef UKNCBTL_TEST_HOOKS
        if (!smoke.exportFailureExit)
#endif
        {
            (void)SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Debugger export",
                "Could not save the debugger export. The file may be incomplete.",
                resources.window);
        }
    }
#ifdef UKNCBTL_TEST_HOOKS
    if (smoke.traceFailureExit && !traceErrorUnacknowledged)
    {
        return 1;
    }
#endif
    if (traceErrorUnacknowledged || shutdown.traceFailed)
    {
        SDL_Log("Could not finish the trace output.");
#ifdef UKNCBTL_TEST_HOOKS
        if (!smoke.traceFailureExit)
#endif
        {
            (void)SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Trace", "Could not finish the trace output.",
                resources.window);
        }
    }
#ifdef UKNCBTL_TEST_HOOKS
    if (smoke.tapeCreateExit && (!shutdown.tapeCreated || *shutdown.tapeCreated == smoke.tapeOpenFailure))
    {
        return 1;
    }
#endif
    if (tapeCreateErrorUnacknowledged || !shutdown.tapeCreated.value_or(true))
    {
        SDL_Log("Could not finish creating the WAV file.");
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.tapePath == nullptr)
#endif
        {
            (void)SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Tape", "Could not finish creating the WAV file.",
                resources.window);
        }
    }
    if (shutdown.tapeFailed)
    {
        SDL_Log("Could not finish the WAV file.");
        (void)SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Tape", "Could not finish the WAV file.",
                                       resources.window);
    }
    if (shutdown.printerFailed || printerErrorUnacknowledged)
    {
        SDL_Log("Could not finish the printer output file.");
#ifdef UKNCBTL_TEST_HOOKS
        if (!smoke.printerFailureExit)
#endif
        {
            (void)SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Printer", "Could not finish the printer output file.",
                resources.window);
        }
    }
    if (shutdown.settingsFailed)
    {
        SDL_Log("Could not save application settings.");
        (void)SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Settings", "Could not save application settings.",
                                       resources.window);
    }
    if (shutdown.replayError)
    {
        SDL_Log("Could not save replay: %s.", replay::Describe(*shutdown.replayError).data());
        return 1;
    }
    return 0;
}
} // namespace sdl_frontend
