/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include "ScreenshotFile.h"
#include "VideoPalette.h"
#include "util/Utf8Path.h"
#ifdef UKNCBTL_TEST_HOOKS
#include "ClipboardTestHooks.h"
#include "TraceTestHooks.h"
#endif
#include "emubase/Board.h"
#include "emubase/Memory.h"
#include "emubase/Processor.h"
#include "util/Profiler.h"
#include "util/ScreenScale.h"
#include <imgui_impl_sdlrenderer3.h>

namespace sdl_frontend
{
void Session::FinalizeGui()
{
    UKNC_PROFILE_SCOPE("ImGui draw data");
    ImGui::Render();
}

bool Session::RenderFrame(UiFrame& ui, frame_pacing::Clock::time_point started)
{
    if (ui.toggleFullscreen && !sdl_display::ToggleFullscreen(*resources.window))
    {
        actionError = "Could not change fullscreen mode.";
        showActionError = true;
    }
    (void)UpdateAudio(running && soundEnabled, ui.speedChanged, ui.volumeChanged);
#ifdef UKNCBTL_TEST_HOOKS
    if (smoke.staticVideo)
    {
        if (smoke.staticVideoPhase == 2) paletteMode = (paletteMode + 1) % 3;
        if (smoke.staticVideoPhase == 3)
            displayMode = (displayMode + 1) % static_cast<int>(screen_scale::Modes().size());
        if (smoke.staticVideoPhase == 4) resources.board.SetRAMByte(0, 0, resources.board.GetRAMByte(0, 0) ^ 0xff);
    }
#endif
    const auto& dimensions = screen_scale::GetMode(displayMode);
    int width = 0, height = 0;
    if (!SDL_GetRenderOutputSize(resources.renderer, &width, &height)) return false;
    const auto scale = ImGui::GetIO().DisplayFramebufferScale;
    const auto destination =
        sdl_display::Viewport(static_cast<float>(width), static_cast<float>(height), scale.y,
                              ui.menuHeight + ui.toolbarHeight, ui.statusHeight, dimensions.width, dimensions.height);
    if (!resources.settings.mouse || !running || ui.focusLost || ImGui::GetIO().WantCaptureMouse ||
        !(SDL_GetWindowFlags(resources.window) & SDL_WINDOW_INPUT_FOCUS) || SDL_GetMouseFocus() != resources.window ||
        scale.x <= 0 || scale.y <= 0 || destination.w <= 0 || destination.h <= 0)
        ReleaseMouse();
    else
    {
        const mouse_input::Rect viewport{destination.x / scale.x, destination.y / scale.y, dimensions.width / scale.x,
                                         dimensions.height / scale.y};
        const float visibleRight = (destination.x + destination.w) / scale.x;
        const float visibleBottom = (destination.y + destination.h) / scale.y;
        for (const auto& input : ui.mouseEvents)
        {
            const bool motion = input.type == SDL_EVENT_MOUSE_MOTION;
            const float x = motion ? input.motion.x : input.button.x;
            const float y = motion ? input.motion.y : input.button.y;
            if (x >= visibleRight || y >= visibleBottom)
            {
                mouse.Reset();
                continue;
            }
            mouse.Move(x, y, viewport);
            if (!motion && (input.button.button == SDL_BUTTON_LEFT || input.button.button == SDL_BUTTON_RIGHT))
                mouse.Button(input.button.button == SDL_BUTTON_LEFT, input.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
        }
    }
    if (resources.tape.TakeError())
    {
        actionError = "Tape I/O failed and playback or recording was stopped.";
        showActionError = true;
    }
    const auto palette = video_palette::Get(static_cast<video_palette::Mode>(paletteMode));
    if (ui.copyScreenText)
    {
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.clipboardSupersede && !clipboardCopy.ImagePending()) return false;
#endif
        const bool startedText = !clipboardCopy.TextPending() && StartScreenTextCopy();
        if (!startedText) ReportActionError(screenTextError);
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.clipboardSupersede || smoke.screenTextExit)
        {
            if (!startedText || !clipboardCopy.TextPending()) return false;
            smoke.requestedTestClipboardText = true;
            if (smoke.screenTextExit) done = true;
        }
#endif
    }
    const bool frameStarted = !done && running && scheduler.Due(started);
#ifdef UKNCBTL_TEST_HOOKS
    if (smokeOptions.audioStartupOverlap && frameStarted && frames == 0 &&
        (!resources.audioOpen.Pending() || resources.audio.IsOpen()))
        return false;
    if (smoke.debuggerInspection && frameStarted && !smoke.requestedDebuggerSearch)
    {
        using enum preview_debugger::MemorySource;
        const auto before = smoke.pumpedBoardOperations;
        resources.board.SetRAMByte(1, SmokeTest::memoryAddress, 0x33);
        if (!CaptureComparison()) return false;
        resources.board.SetRAMByte(1, SmokeTest::memoryAddress, 0xac);
        if (!resources.debugger.MemoryChanged(ram1, debugProcessor, SmokeTest::memoryAddress, true)) return false;
        resources.settings.memorySource = static_cast<int>(ram1);
        resources.settings.memoryBytes = true;
        WriteOctalAddress(memoryAddress, SmokeTest::memoryAddress - 1);
        if (!StartMemorySearch(SmokeTest::memoryAddress - 1, 0xac, preview_debugger::SearchDirection::forward) ||
            (smoke.boardOperations && smoke.pumpedBoardOperations - before != 2))
            return false;
        resources.board.SetRAMByte(1, SmokeTest::memoryAddress, 0x33);
        if (smoke.debuggerSearchDiscard) WriteOctalAddress(memoryAddress, SmokeTest::memoryAddress + 1);
        smoke.requestedDebuggerSearch = true;
    }
#endif
    const bool screenshotConflict = ui.screenshotPath && Conflicts(*ui.screenshotPath);
#ifdef UKNCBTL_TEST_HOOKS
    if (smoke.screenshotConflict && ui.screenshotPath)
    {
        if (!screenshotConflict || screenshotSave.Pending()) return false;
        smoke.verifiedScreenshotConflict = true;
    }
#endif
    if (frameStarted)
    {
        scheduler.FrameStarted(started, resources.settings.speed, FRAMERATE);
        if (const auto key = keyDelivery.Next()) resources.board.KeyboardEvent(key->scan, key->pressed);
        if (resources.settings.mouse)
        {
            const auto sample = mouse.Next();
            resources.board.MouseMove(sample.dx, sample.dy, sample.left, sample.right);
        }
    }
    const bool memoryChanged = video::UpdateMemorySnapshot(resources.board, videoMemory);
    if (frameStarted && !frameWorker->Start()) return false;

    const auto videoModes = std::pair{displayMode, paletteMode};
    const bool prepareVideo = memoryChanged || preparedVideoModes != videoModes;
    if (prepareVideo)
    {
        displayPixels.resize(static_cast<std::size_t>(dimensions.width) * dimensions.height);
        if (!videoDecoder.RenderScaled(videoMemory, pixels, palette, displayMode, displayPixels, FinalizeGui,
                                       screen_scale::RowOrder::topDown))
            return false;
        preparedVideoModes = videoModes;
        screenNeedsUpload = true;
    }
    else
        FinalizeGui();
#ifdef UKNCBTL_TEST_HOOKS
    // A reset queued after SDL's poll sentinel may be delivered on the following iteration.
    const bool staticVideoResetPending = smoke.staticVideo && smoke.staticVideoPhase == 5 && !screenNeedsUpload &&
                                         SDL_HasEvent(SDL_EVENT_RENDER_DEVICE_RESET);
    if (smoke.staticVideo && smoke.staticVideoPhase < 6)
    {
        const bool expectPreparation = smoke.staticVideoPhase != 1 && smoke.staticVideoPhase != 5;
        const bool expectUpload = smoke.staticVideoPhase != 1 && !staticVideoResetPending;
        if (frameStarted || prepareVideo != expectPreparation || screenNeedsUpload != expectUpload ||
            destination.w != dimensions.width || destination.h != dimensions.height)
        {
            SDL_Log("Static video phase %u: frame started=%d, prepared video=%d, needs upload=%d, viewport=%gx%g",
                    smoke.staticVideoPhase, frameStarted, prepareVideo, screenNeedsUpload, destination.w,
                    destination.h);
            return false;
        }
    }
#endif
    if (ui.copyScreenshot || ui.screenshotPath)
    {
        if (ui.copyScreenshot)
        {
#ifdef UKNCBTL_TEST_HOOKS
            if (smoke.copyScreenshot && !smoke.clipboardExit && !smoke.clipboardDuringFrame)
                screenshot_clipboard::testing::HoldEncoding(true);
#endif
            if (clipboardCopy.ImagePending())
                ReportActionError("A screenshot is already being copied to the clipboard.");
            else if (!clipboardCopy.StartScaled(pixels, screenshotMode))
                ReportActionError(clipboardError);
#ifdef UKNCBTL_TEST_HOOKS
            if (smoke.copyScreenshot && !clipboardCopy.ImagePending()) return false;
            if (smoke.clipboardExit) done = true;
#endif
        }
        if (screenshotConflict)
        {
            if (showActionError)
                actionError += "\n";
            else
                actionError.clear();
            actionError += "The selected file is used by the emulator. Choose another file.";
            showActionError = true;
        }
        else if (ui.screenshotPath)
        {
            const bool saveStarted = screenshotSave.StartScaled(*ui.screenshotPath, pixels, screenshotMode);
            if (!saveStarted)
            {
                if (showActionError)
                    actionError += "\n";
                else
                    actionError.clear();
                actionError += screenshotSave.Pending() ? "A screenshot is already being saved."
                                                        : "Could not start saving the screenshot image.";
                showActionError = true;
            }
        }
    }
#ifdef UKNCBTL_TEST_HOOKS
    // Exercise the same cleanup as a renderer error while a frame and an
    // optional screenshot are outstanding.
    if (smoke.earlyFrameExit && frameStarted) return false;
    if (smoke.audioOverlap && frameStarted && !smoke.verifiedAudioOverlap)
    {
        if (!frameWorker->WaitFor(std::chrono::seconds(2)) || !smoke.audioSubmittedBeforePresent)
        {
            SDL_Log("Audio submission did not complete before presentation");
            return false;
        }
        smoke.verifiedAudioOverlap = true;
    }
#endif
    {
        UKNC_PROFILE_SCOPE("SDL render");
        if (!SDL_SetRenderDrawColor(resources.renderer, 0, 0, 0, 255) || !SDL_RenderClear(resources.renderer))
            return false;
        if (destination.w > 0 && destination.h > 0)
        {
            if (screenNeedsUpload)
            {
                if (!screen.UploadTopDown(dimensions.width, dimensions.height, displayPixels))
                {
                    SDL_Log("Screen upload failed: %s", SDL_GetError());
                    return false;
                }
                screenNeedsUpload = false;
            }
            const SDL_FRect source{0, 0, destination.w, destination.h};
            if (!screen.Draw(destination, &source))
            {
                SDL_Log("Screen draw failed: %s", SDL_GetError());
                return false;
            }
        }
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), resources.renderer);
        {
            UKNC_PROFILE_SCOPE("SDL present");
            if (!SDL_RenderPresent(resources.renderer)) return false;
        }
    }
#ifdef UKNCBTL_TEST_HOOKS
    if (smoke.staticVideo && smoke.staticVideoPhase < 6 && !staticVideoResetPending)
    {
        if (++smoke.staticVideoPhase == 5)
        {
            SDL_Event reset{};
            reset.type = SDL_EVENT_RENDER_DEVICE_RESET;
            if (!SDL_PushEvent(&reset)) return false;
        }
        if (smoke.staticVideoPhase == 6) StartMachine(started);
    }
#endif
    if (frameStarted)
    {
        UKNC_PROFILE_SCOPE("Frame worker wait");
        bool clipboardOk = true;
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.saveDuringFrame && frames == 0 && !FileOutputPending()) return false;
        if (smoke.screenshotPath && !smoke.screenshotConflict && smoke.requestedTestScreenshot &&
            !smoke.verifiedScreenshotReservation)
        {
            const auto path = PathFromUtf8(smoke.screenshotPath);
            if (!ReservesPath(screenshotSave, path.parent_path() / "." / path.filename())) return false;
            smoke.verifiedScreenshotReservation = true;
        }
#endif
        const auto outcome = sdl_display::WaitForWorker(*frameWorker, boardWake, [&] {
            if (!done)
            {
                resources.completionWake.Clear();
                CollectFileOutputs();
                if (clipboardOk) clipboardOk = CollectClipboard(true);
                if (CollectMemorySearch())
                {
                    ui.backgroundCompletedDuringEvents = true;
#ifdef UKNCBTL_TEST_HOOKS
                    if (smoke.debuggerInspection && frames == 0)
                    {
                        const auto expected =
                            smoke.debuggerSearchDiscard ? SmokeTest::memoryAddress + 1 : SmokeTest::memoryAddress;
                        smoke.verifiedDebuggerSearch =
                            memoryError.empty() && preview_debugger::ParseWord(memoryAddress.data()) == expected;
                    }
#endif
                }
            }
#ifdef UKNCBTL_TEST_HOOKS
            if (smoke.saveDuringFrame && frames == 0 && !FileOutputPending())
                smoke.verifiedSaveDuringFrame = !screenshotErrorUnacknowledged && !snapshotErrorUnacknowledged &&
                                                !diskErrorUnacknowledged && !exportErrorUnacknowledged;
            if (smoke.slowFrame && !smoke.pumpedDuringSlowFrame)
            {
                SDL_Event event{};
                event.type = smoke.slowEventType;
                event.user.code = 1;
                const bool firstQueued = SDL_PushEvent(&event);
                event.user.code = 2;
                smoke.pumpedDuringSlowFrame = firstQueued && SDL_PushEvent(&event);
            }
            if (smoke.slowFrame && smoke.pumpedDuringSlowFrame &&
                (!smoke.clipboardDuringFrame || smoke.verifiedTestClipboard) &&
                (!smoke.saveDuringFrame || smoke.verifiedSaveDuringFrame) &&
                (!smoke.debuggerInspection || smoke.verifiedDebuggerSearch))
                smoke.releaseSlowFrame.store(true);
#endif
        });
        if (!clipboardOk) return false;
        frameFailure.Observe(outcome);
        const bool completed = outcome == FrameWorker::Outcome::completed;
        if (!completed)
        {
            PauseMachine();
            showDebugger = true;
            if (outcome == FrameWorker::Outcome::failed)
            {
                SDL_Log("Emulation frame failed; reset is required.");
                ReportActionError("Emulation stopped after a frame error. Reset the machine before running again.");
            }
        }
        if (!printerOkAfterFrame)
        {
            ReportPrinterError();
#ifdef UKNCBTL_TEST_HOOKS
            if (smoke.printerFailureExit) done = true;
#endif
        }
        if (completed)
        {
            if (const auto event = autoBoot.FrameCompleted())
                QueueKey(sdl_keyboard::Source::automatic, {event->scan, event->pressed});
            resources.snapshots.FrameCompleted();
            if (smokeOptions.enabled) ++frames;
#ifdef UKNCBTL_TEST_HOOKS
            if (smoke.traceFailure && smoke.verifiedTraceRecovery) ++smoke.framesAfterTraceRecovery;
            if (smoke.copyScreenshot && frames == 3)
            {
                screenshot_clipboard::testing::HoldEncoding(false);
                smoke.releaseScreenText.store(true);
            }
            if (smoke.audioOverlap && frames == 1)
            {
                const auto before = smoke.pumpedBoardOperations;
                if (!UpdateAudio(false, false, false) || resources.audio.Active() || !UpdateAudio(true, false, true) ||
                    !resources.audio.Active() || smoke.pumpedBoardOperations - before != 2)
                {
                    SDL_Log("Audio pause and resume did not return through the board worker");
                    return false;
                }
                smoke.removedAudioDevice = resources.audio.LogicalDevice();
                if (!smoke.removedAudioDevice) return false;
                SDL_Event removed{};
                removed.type = SDL_EVENT_AUDIO_DEVICE_REMOVED;
                removed.adevice.which = smoke.removedAudioDevice;
                if (!SDL_PushEvent(&removed)) return false;
            }
#endif
        }
#ifdef UKNCBTL_TEST_HOOKS
        if ((smoke.frameFailure || smoke.traceRecordFailure) && outcome == FrameWorker::Outcome::failed)
        {
            if (!frameFailure.Failed() || running) return false;
            if (smokeOptions.frameAndPrinterFailure &&
                (actionError.find("Printer output failed") == std::string::npos ||
                 actionError.find("Emulation stopped after a frame error") == std::string::npos))
                return false;
            StartMachine(started);
            if (running || !frameFailure.Failed()) return false;
            if (smoke.traceRecordFailure) preview_debugger::testing::ThrowOnTraceRecord(0);
            if (!ResetMachine() || frameFailure.Failed()) return false;
            StartMachine(started);
            if (!running) return false;
            smoke.verifiedFrameRecovery = true;
            if (smokeOptions.frameAndPrinterFailure) printerErrorUnacknowledged = false;
            actionError.clear();
            showActionError = false;
        }
#endif
    }
    return true;
}
} // namespace sdl_frontend
