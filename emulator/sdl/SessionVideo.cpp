/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include "ScreenshotFile.h"
#include "VideoPalette.h"
#include "util/Utf8Path.h"
#include <chrono>
#include <cstddef>
#include <utility>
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
        if (smoke.staticVideoPhase == 2)
        {
            paletteMode = (paletteMode + 1) % 3;
        }
        if (smoke.staticVideoPhase == 3)
        {
            displayMode = (displayMode + 1) % static_cast<int>(screen_scale::Modes().size());
        }
        if (smoke.staticVideoPhase == 4)
        {
            resources.board.SetRAMByte(0, 0, resources.board.GetRAMByte(0, 0) ^ 0xff);
        }
    }
#endif
    const auto& dimensions = screen_scale::GetMode(displayMode);
    int width = 0, height = 0;
    if (!SDL_GetRenderOutputSize(resources.renderer, &width, &height))
    {
        return false;
    }
    const auto SCALE = ImGui::GetIO().DisplayFramebufferScale;
    const auto DESTINATION =
        sdl_display::Viewport(static_cast<float>(width), static_cast<float>(height), SCALE.y,
                              ui.menuHeight + ui.toolbarHeight, ui.statusHeight, dimensions.width, dimensions.height);
    if (!resources.settings.mouse || !running || ui.focusLost || ImGui::GetIO().WantCaptureMouse ||
        ((SDL_GetWindowFlags(resources.window) & SDL_WINDOW_INPUT_FOCUS) == 0U) || SDL_GetMouseFocus() != resources.window ||
        SCALE.x <= 0 || SCALE.y <= 0 || DESTINATION.w <= 0 || DESTINATION.h <= 0)
    {
        ReleaseMouse();
    }
    else
    {
        const mouse_input::Rect VIEWPORT{.x = DESTINATION.x / SCALE.x, .y = DESTINATION.y / SCALE.y, .width = dimensions.width / SCALE.x, .height = dimensions.height / SCALE.y};
        const float VISIBLE_RIGHT = (DESTINATION.x + DESTINATION.w) / SCALE.x;
        const float VISIBLE_BOTTOM = (DESTINATION.y + DESTINATION.h) / SCALE.y;
        for (const auto& input : ui.mouseEvents)
        {
            const bool MOTION = input.type == SDL_EVENT_MOUSE_MOTION;
            const float X = MOTION ? input.motion.x : input.button.x;
            const float Y = MOTION ? input.motion.y : input.button.y;
            if (X >= VISIBLE_RIGHT || Y >= VISIBLE_BOTTOM)
            {
                mouse.Reset();
                continue;
            }
            mouse.Move(X, Y, VIEWPORT);
            if (!MOTION && (input.button.button == SDL_BUTTON_LEFT || input.button.button == SDL_BUTTON_RIGHT))
            {
                mouse.Button(input.button.button == SDL_BUTTON_LEFT, input.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
            }
        }
    }
    if (resources.tape.TakeError())
    {
        actionError = "Tape I/O failed and playback or recording was stopped.";
        showActionError = true;
    }
    const auto PALETTE = video_palette::Get(static_cast<video_palette::Mode>(paletteMode));
    if (ui.copyScreenText)
    {
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.clipboardSupersede && !clipboardCopy.ImagePending())
        {
            return false;
        }
#endif
        const bool STARTED_TEXT = !clipboardCopy.TextPending() && StartScreenTextCopy();
        if (!STARTED_TEXT)
        {
            ReportActionError(screenTextError);
        }
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.clipboardSupersede || smoke.screenTextExit)
        {
            if (!STARTED_TEXT || !clipboardCopy.TextPending())
            {
                return false;
            }
            smoke.requestedTestClipboardText = true;
            if (smoke.screenTextExit)
            {
                done = true;
            }
        }
#endif
    }
    const bool FRAME_STARTED = !done && running && scheduler.Due(started);
#ifdef UKNCBTL_TEST_HOOKS
    if (smokeOptions.audioStartupOverlap && FRAME_STARTED && frames == 0 &&
        (!resources.audioOpen.Pending() || resources.audio.IsOpen()))
    {
        return false;
    }
    if (smoke.debuggerInspection && FRAME_STARTED && !smoke.requestedDebuggerSearch)
    {
        using enum preview_debugger::MemorySource;
        const auto BEFORE = smoke.pumpedBoardOperations;
        resources.board.SetRAMByte(1, SmokeTest::memoryAddress, 0x33);
        if (!CaptureComparison())
        {
            return false;
        }
        resources.board.SetRAMByte(1, SmokeTest::memoryAddress, 0xac);
        if (!resources.debugger.MemoryChanged(ram1, debugProcessor, SmokeTest::memoryAddress, true))
        {
            return false;
        }
        resources.settings.memorySource = static_cast<int>(ram1);
        resources.settings.memoryBytes = true;
        memoryPanel.SetAddress(SmokeTest::memoryAddress - 1);
        if (!memoryPanel.StartSearch(*this, SmokeTest::memoryAddress - 1, 0xac, preview_debugger::SearchDirection::forward) ||
            (smoke.boardOperations && smoke.pumpedBoardOperations - BEFORE != 2))
        {
            return false;
        }
        resources.board.SetRAMByte(1, SmokeTest::memoryAddress, 0x33);
        ui.debuggerInspection = debuggerInspection.Request(
            debugger_commands::ReadMemoryPage{ram1, debugProcessor, SmokeTest::memoryAddress, true});
        if (smoke.debuggerSearchDiscard)
        {
            memoryPanel.SetAddress(SmokeTest::memoryAddress + 1);
        }
        smoke.requestedDebuggerSearch = true;
    }
#endif
    const bool SCREENSHOT_CONFLICT = ui.screenshotPath && Conflicts(*ui.screenshotPath);
#ifdef UKNCBTL_TEST_HOOKS
    if (smoke.screenshotConflict && ui.screenshotPath)
    {
        if (!SCREENSHOT_CONFLICT || screenshotSave.Pending())
        {
            return false;
        }
        smoke.verifiedScreenshotConflict = true;
    }
#endif
    if (FRAME_STARTED)
    {
        scheduler.FrameStarted(started, resources.settings.speed, FRAMERATE);
        if (const auto KEY = keyDelivery.Next())
        {
            DeliverInput(replay::KeyTransition{KEY->scan, KEY->pressed});
        }
        if (resources.settings.mouse)
        {
            DeliverInput(mouse.Next());
        }
    }
    const bool MEMORY_CHANGED = video::UpdateMemorySnapshot(resources.board, videoMemory);
    if (FRAME_STARTED && !boardExecution->SubmitFrame(ui.debuggerInspection))
    {
        return false;
    }

    const auto VIDEO_MODES = std::pair{displayMode, paletteMode};
    const bool PREPARE_VIDEO = MEMORY_CHANGED || preparedVideoModes != VIDEO_MODES;
    if (PREPARE_VIDEO)
    {
        displayPixels.resize(static_cast<std::size_t>(dimensions.width) * dimensions.height);
        if (!videoDecoder.RenderScaled(videoMemory, pixels, PALETTE, displayMode, displayPixels, FinalizeGui,
                screen_scale::RowOrder::topDown))
        {
            return false;
        }
        preparedVideoModes = VIDEO_MODES;
        screenNeedsUpload = true;
    }
    else
    {
        FinalizeGui();
    }
#ifdef UKNCBTL_TEST_HOOKS
    // A reset queued after SDL's poll sentinel may be delivered on the following iteration.
    const bool STATIC_VIDEO_RESET_PENDING = smoke.staticVideo && smoke.staticVideoPhase == 5 && !screenNeedsUpload &&
                                         SDL_HasEvent(SDL_EVENT_RENDER_DEVICE_RESET);
    if (smoke.staticVideo && smoke.staticVideoPhase < 6)
    {
        const bool EXPECT_PREPARATION = smoke.staticVideoPhase != 1 && smoke.staticVideoPhase != 5;
        const bool EXPECT_UPLOAD = smoke.staticVideoPhase != 1 && !STATIC_VIDEO_RESET_PENDING;
        if (FRAME_STARTED || PREPARE_VIDEO != EXPECT_PREPARATION || screenNeedsUpload != EXPECT_UPLOAD ||
            DESTINATION.w != dimensions.width || DESTINATION.h != dimensions.height)
        {
            SDL_Log("Static video phase %u: frame started=%d, prepared video=%d, needs upload=%d, viewport=%gx%g",
                smoke.staticVideoPhase, static_cast<int>(FRAME_STARTED), static_cast<int>(PREPARE_VIDEO), static_cast<int>(screenNeedsUpload), DESTINATION.w,
                DESTINATION.h);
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
            {
                screenshot_clipboard::testing::HoldEncoding(true);
            }
#endif
            if (clipboardCopy.ImagePending())
            {
                ReportActionError("A screenshot is already being copied to the clipboard.");
            }
            else if (!clipboardCopy.StartScaled(pixels, screenshotMode))
            {
                ReportActionError(clipboardError);
            }
#ifdef UKNCBTL_TEST_HOOKS
            if (smoke.copyScreenshot && !clipboardCopy.ImagePending())
            {
                return false;
            }
            if (smoke.clipboardExit)
            {
                done = true;
            }
#endif
        }
        if (SCREENSHOT_CONFLICT)
        {
            if (showActionError)
            {
                actionError += '\n';
            }
            else
            {
                actionError.clear();
            }
            actionError += "The selected file is used by the emulator. Choose another file.";
            showActionError = true;
        }
        else if (ui.screenshotPath)
        {
            const bool SAVE_STARTED = screenshotSave.StartScaled(*ui.screenshotPath, pixels, screenshotMode);
            if (!SAVE_STARTED)
            {
                if (showActionError)
                {
                    actionError += '\n';
                }
                else
                {
                    actionError.clear();
                }
                actionError += screenshotSave.Pending() ? "A screenshot is already being saved."
                                                        : "Could not start saving the screenshot image.";
                showActionError = true;
            }
        }
    }
#ifdef UKNCBTL_TEST_HOOKS
    // Exercise the same cleanup as a renderer error while a frame and an
    // optional screenshot are outstanding.
    if (smoke.earlyFrameExit && FRAME_STARTED)
    {
        return false;
    }
    if (smoke.audioOverlap && FRAME_STARTED && !smoke.verifiedAudioOverlap)
    {
        if (!boardExecution->WaitForFrame(std::chrono::seconds(2)) || !smoke.audioSubmittedBeforePresent)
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
        {
            return false;
        }
        if (DESTINATION.w > 0 && DESTINATION.h > 0)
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
            const SDL_FRect SOURCE{.x = 0, .y = 0, .w = DESTINATION.w, .h = DESTINATION.h};
            if (!screen.Draw(DESTINATION, &SOURCE))
            {
                SDL_Log("Screen draw failed: %s", SDL_GetError());
                return false;
            }
        }
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), resources.renderer);
        {
            UKNC_PROFILE_SCOPE("SDL present");
            if (!SDL_RenderPresent(resources.renderer))
            {
                return false;
            }
        }
    }
#ifdef UKNCBTL_TEST_HOOKS
    if (smoke.staticVideo && smoke.staticVideoPhase < 6 && !STATIC_VIDEO_RESET_PENDING)
    {
        if (++smoke.staticVideoPhase == 5)
        {
            SDL_Event reset{};
            reset.type = SDL_EVENT_RENDER_DEVICE_RESET;
            if (!SDL_PushEvent(&reset))
            {
                return false;
            }
        }
        if (smoke.staticVideoPhase == 6)
        {
            StartMachine(started);
        }
    }
#endif
    if (FRAME_STARTED)
    {
        UKNC_PROFILE_SCOPE("Frame worker wait");
        bool clipboard_ok = true;
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.saveDuringFrame && frames == 0 && !FileOutputPending())
        {
            return false;
        }
        if ((smoke.screenshotPath != nullptr) && !smoke.screenshotConflict && smoke.requestedTestScreenshot &&
            !smoke.verifiedScreenshotReservation)
        {
            const auto PATH = PathFromUtf8(smoke.screenshotPath);
            if (!ReservesPath(screenshotSave, PATH.parent_path() / "." / PATH.filename()))
            {
                return false;
            }
            smoke.verifiedScreenshotReservation = true;
        }
#endif
        auto frame_result = boardExecution->CollectFrame([&] {
            if (!done)
            {
                resources.completionWake.Clear();
                CollectFileOutputs();
                if (clipboard_ok)
                {
                    clipboard_ok = CollectClipboard(true);
                }
                if (memoryPanel.CollectSearch(*this))
                {
                    ui.backgroundCompletedDuringEvents = true;
#ifdef UKNCBTL_TEST_HOOKS
                    if (smoke.debuggerInspection && frames == 0)
                    {
                        const auto EXPECTED =
                            smoke.debuggerSearchDiscard ? SmokeTest::memoryAddress + 1 : SmokeTest::memoryAddress;
                        smoke.verifiedDebuggerSearch =
                            memoryPanel.IsAtAddress(EXPECTED);
                    }
#endif
                }
            }
#ifdef UKNCBTL_TEST_HOOKS
            if (smoke.saveDuringFrame && frames == 0 && !FileOutputPending())
            {
                smoke.verifiedSaveDuringFrame = !screenshotErrorUnacknowledged && !snapshotErrorUnacknowledged &&
                                                !diskErrorUnacknowledged && !exportErrorUnacknowledged;
            }
            if (smoke.slowFrame && !smoke.pumpedDuringSlowFrame)
            {
                SDL_Event event{};
                event.type = smoke.slowEventType;
                event.user.code = 1;
                const bool FIRST_QUEUED = SDL_PushEvent(&event);
                event.user.code = 2;
                smoke.pumpedDuringSlowFrame = FIRST_QUEUED && SDL_PushEvent(&event);
            }
            if (smoke.slowFrame && smoke.pumpedDuringSlowFrame &&
                (!smoke.clipboardDuringFrame || smoke.verifiedTestClipboard) &&
                (!smoke.saveDuringFrame || smoke.verifiedSaveDuringFrame) &&
                (!smoke.debuggerInspection || smoke.verifiedDebuggerSearch))
            {
                smoke.releaseSlowFrame.store(true);
            }
#endif
        });
        if (!clipboard_ok)
        {
            return false;
        }
        const auto OUTCOME = frame_result.outcome;
        const bool INSPECTION_CHANGED = frame_result.inspection &&
            PublishDebuggerInspection(std::move(*frame_result.inspection));
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.debuggerInspection && frames == 0)
        {
            const auto* inspection = debuggerInspection.Latest();
            if (!INSPECTION_CHANGED || !inspection || !inspection->page ||
                inspection->page->request.address != SmokeTest::memoryAddress ||
                inspection->page->cells[0].value != resources.board.GetRAMByte(1, SmokeTest::memoryAddress) ||
                inspection->Registers(debugProcessor).values[7] != resources.debugger.GetProcessor(debugProcessor).GetPC())
            {
                return false;
            }
        }
#endif
        frameFailure.Observe(OUTCOME);
        const bool COMPLETED = OUTCOME == FrameWorker::Outcome::completed;
        if (replayRecorder)
        {
            if (!COMPLETED)
            {
                SDL_Log("Could not record replay: %s.", replay::Describe(replay::Error::stopped).data());
                return false;
            }
            if (const auto recorded = replayRecorder->CompleteFrame(resources.board); !recorded)
            {
                SDL_Log("Could not record replay: %s.", replay::Describe(recorded.error()).data());
                return false;
            }
        }
        if (!COMPLETED)
        {
            PauseMachine();
            showDebugger = true;
            if (OUTCOME == FrameWorker::Outcome::failed)
            {
                debuggerInspection.Invalidate();
                SDL_Log("Emulation frame failed; reset is required.");
                ReportActionError("Emulation stopped after a frame error. Reset the machine before running again.");
            }
        }
        if (!running && INSPECTION_CHANGED)
        {
            ui.backgroundCompletedDuringEvents = true;
        }
        if (!printerOkAfterFrame)
        {
            ReportPrinterError();
#ifdef UKNCBTL_TEST_HOOKS
            if (smoke.printerFailureExit)
            {
                done = true;
            }
#endif
        }
        if (COMPLETED)
        {
            if (const auto EVENT = autoBoot.FrameCompleted())
            {
                QueueKey(sdl_keyboard::Source::automatic, {.scan = EVENT->scan, .pressed = EVENT->pressed});
            }
            resources.snapshots.FrameCompleted();
            if (smokeOptions.enabled)
            {
                ++frames;
            }
#ifdef UKNCBTL_TEST_HOOKS
            if (smoke.traceFailure && smoke.verifiedTraceRecovery)
            {
                ++smoke.framesAfterTraceRecovery;
            }
            if (smoke.copyScreenshot && frames == 3)
            {
                screenshot_clipboard::testing::HoldEncoding(false);
                smoke.releaseScreenText.store(true);
            }
            if (smoke.audioOverlap && frames == 1)
            {
                const auto BEFORE = smoke.pumpedBoardOperations;
                if (!UpdateAudio(false, false, false) || resources.audio.Active() || !UpdateAudio(true, false, true) ||
                    !resources.audio.Active() || smoke.pumpedBoardOperations - BEFORE != 2)
                {
                    SDL_Log("Audio pause and resume did not return through the board worker");
                    return false;
                }
                smoke.removedAudioDevice = resources.audio.LogicalDevice();
                if (smoke.removedAudioDevice == 0U)
                {
                    return false;
                }
                SDL_Event removed{};
                removed.type = SDL_EVENT_AUDIO_DEVICE_REMOVED;
                removed.adevice.which = smoke.removedAudioDevice;
                if (!SDL_PushEvent(&removed))
                {
                    return false;
                }
            }
#endif
        }
#ifdef UKNCBTL_TEST_HOOKS
        if ((smoke.frameFailure || smoke.traceRecordFailure) && OUTCOME == FrameWorker::Outcome::failed)
        {
            if (!frameFailure.Failed() || running)
            {
                return false;
            }
            if (smokeOptions.frameAndPrinterFailure &&
                (!actionError.contains("Printer output failed") ||
                    !actionError.contains("Emulation stopped after a frame error")))
            {
                return false;
            }
            StartMachine(started);
            if (running || !frameFailure.Failed())
            {
                return false;
            }
            if (smoke.traceRecordFailure)
            {
                preview_debugger::testing::ThrowOnTraceRecord(0);
            }
            if (!ResetMachine() || frameFailure.Failed())
            {
                return false;
            }
            StartMachine(started);
            if (!running)
            {
                return false;
            }
            smoke.verifiedFrameRecovery = true;
            if (smokeOptions.frameAndPrinterFailure)
            {
                printerErrorUnacknowledged = false;
            }
            actionError.clear();
            showActionError = false;
        }
#endif
    }
    else if (!done && !running && ui.debuggerInspection)
    {
        if (PublishDebuggerInspection(RunDebuggerRequest(*ui.debuggerInspection, false)))
        {
            ui.backgroundCompletedDuringEvents = true;
        }
    }
    return true;
}
} // namespace sdl_frontend
