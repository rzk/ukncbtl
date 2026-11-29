/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include "emubase/Board.h"
#include "emubase/Memory.h"
#include "emubase/Processor.h"
#include "util/Utf8Path.h"
#ifdef UKNCBTL_TEST_HOOKS
#include "TraceTestHooks.h"
#include "PrinterTestHooks.h"
#endif

namespace sdl_frontend
{
#ifdef UKNCBTL_TEST_HOOKS
bool Session::PrepareSmokeTest()
{
    if (smoke.staticVideo) running = false;
    if (smoke.spriteImage)
    {
        running = false;
        resources.settings.spriteViewer = true;
        resources.settings.spriteAddress = 01000;
        resources.settings.spriteWidth = 1;
        resources.settings.spriteMode = 0;
        resources.board.GetCPU()->SetPSW(0);
        resources.board.GetCPU()->GetMemoryController()->SetWord(01000, false, 0x0201);
    }
    smoke.slowEventType = smoke.slowFrame ? SDL_RegisterEvents(1) : 0;
    if (smoke.slowFrame && !smoke.slowEventType) return false;
    smoke.boardOperationTestEvent = smoke.boardOperations ? SDL_RegisterEvents(1) : 0;
    if (smoke.boardOperations &&
        (!smoke.boardOperationTestEvent ||
         !(smoke.diskMountPath || smoke.snapshotPath || smoke.snapshotLoadPath || smoke.tapePath || smoke.printerPath ||
           smoke.tracePath || smoke.exportPath || smoke.audioOverlap || smoke.debuggerInspection)))
        return false;
    if (smoke.audioOverlap && (!smoke.boardOperations || !soundEnabled)) return false;
    if (smoke.screenshotConflict && !smoke.screenshotPath) return false;
    if (smoke.saveDuringFrame && !(smoke.screenshotPath || smoke.snapshotPath || smoke.diskPath || smoke.exportPath))
        return false;
    if ((smoke.traceFailure || smoke.traceFailureExit || smoke.traceRecordFailure) && !smoke.tracePath) return false;
    if (smoke.printerFailureExit && !smoke.printerPath) return false;
    if (smoke.snapshotLoadCancel && !smoke.snapshotLoadPath) return false;
    if ((smoke.exportPath == nullptr) != (smoke.exportKind == nullptr)) return false;
    if ((smoke.subtitleCancel || smoke.subtitleFailure) && !smoke.subtitlePath) return false;
    if ((smoke.romCancel || smoke.romFailure || smoke.romCartridge) && !smoke.romPath) return false;
    if ((smoke.screenshotFailureExit || smoke.screenshotErrorMerge) &&
        !screenshotSave.Start({}, screenshot_image::Image{0, 0, {}}))
        return false;
    if (smoke.snapshotFailureExit && !smoke.snapshotPath && !snapshotSave.Start({}, {})) return false;
    if (smoke.snapshotPath)
    {
        if (!fileDialog->Begin()) return false;
        fileDialog->Complete({media_slots::Kind::floppy, -1, sdl_file_dialog::Status::selected, smoke.snapshotPath,
                              sdl_file_dialog::Purpose::snapshotSave});
    }
    if (smoke.snapshotLoadPath)
    {
        if (!fileDialog->Begin()) return false;
        fileDialog->Complete({media_slots::Kind::floppy, -1, sdl_file_dialog::Status::selected, smoke.snapshotLoadPath,
                              sdl_file_dialog::Purpose::snapshotLoad});
    }
    if (smoke.diskPath)
    {
        if (!fileDialog->Begin()) return false;
        fileDialog->Complete({media_slots::Kind::floppy, 80, sdl_file_dialog::Status::selected, smoke.diskPath,
                              sdl_file_dialog::Purpose::createDisk});
    }
    if (smoke.exportPath)
    {
        const std::string_view kind(smoke.exportKind);
        if (kind != "memory" && kind != "display" && kind != "console") return false;
        const auto purpose = kind == "memory"    ? sdl_file_dialog::Purpose::memoryDump
                             : kind == "display" ? sdl_file_dialog::Purpose::displayListDump
                                                 : sdl_file_dialog::Purpose::consoleLog;
        if (!fileDialog->Begin()) return false;
        fileDialog->Complete(
            {media_slots::Kind::floppy, 0, sdl_file_dialog::Status::selected, smoke.exportPath, purpose, -1, 0, 0100});
    }
    if (smoke.subtitlePath)
    {
        if (!fileDialog->Begin()) return false;
        fileDialog->Complete({media_slots::Kind::floppy, -1, sdl_file_dialog::Status::selected, smoke.subtitlePath,
                              sdl_file_dialog::Purpose::subtitles});
    }
    if (smoke.romPath)
    {
        if (!fileDialog->Begin()) return false;
        fileDialog->Complete(
            {media_slots::Kind::floppy, smoke.romCartridge ? 0 : -1, sdl_file_dialog::Status::selected, smoke.romPath,
             smoke.romCartridge ? sdl_file_dialog::Purpose::cartridge : sdl_file_dialog::Purpose::systemRom});
    }
    if (smoke.tapePath)
    {
        if (!fileDialog->Begin()) return false;
        fileDialog->Complete(
            {media_slots::Kind::floppy, -1, sdl_file_dialog::Status::selected, smoke.tapePath,
             smoke.tapeCreate ? sdl_file_dialog::Purpose::tapeCreate : sdl_file_dialog::Purpose::tapeOpen});
    }
    if (smoke.diskMountPath)
    {
        if (!fileDialog->Begin()) return false;
        const auto kind = smoke.floppyMountPath ? media_slots::Kind::floppy : media_slots::Kind::hardDisk;
        fileDialog->Complete({kind, 0, sdl_file_dialog::Status::selected, smoke.diskMountPath,
                              sdl_file_dialog::Purpose::disk, -1, 0, 0, true});
    }
    return true;
}

bool Session::StartSmokeOutputs()
{
    if (smoke.tracePath)
    {
        if (!StartTrace(PathFromUtf8(smoke.tracePath), SmokeTest::traceMask)) return false;
        if (smoke.traceFailure || smoke.traceFailureExit) preview_debugger::testing::FailWorkerTraceWrites(true);
        if (smoke.traceRecordFailure) preview_debugger::testing::ThrowOnTraceRecord(2);
    }
    if (smoke.printerPath)
    {
        if (!StartPrinter(PathFromUtf8(smoke.printerPath))) return false;
        resources.board.GetCPU()->SetDCLOPin(true);
        resources.board.GetPPU()->SetDCLOPin(true);
        preview_printer::testing::FailWorkerWrites(smoke.printerFailureExit);
    }
    return true;
}

bool Session::PrepareSmokeFrame(UiFrame& ui)
{
    if (smoke.copyScreenshot && !smoke.requestedTestClipboard)
    {
        ui.copyScreenshot = true;
        screenshotMode = 3;
        smoke.requestedTestClipboard = true;
    }
    if (smoke.screenTextExit && !smoke.requestedTestClipboardText) ui.copyScreenText = true;
    if (smoke.clipboardSupersede && frames >= 2 && !smoke.requestedTestClipboardText)
    {
        if (smoke.imGuiClipboard)
        {
            if (!clipboardCopy.ImagePending()) return false;
            ImGui::SetClipboardText(SmokeTest::clipboardTestText);
            smoke.requestedTestClipboardText = true;
        }
        else
            ui.copyScreenText = true;
    }
    if (smoke.screenshotPath && !smoke.requestedTestScreenshot && (!smoke.shutdownPump || frames >= 2))
    {
        ui.screenshotPath = PathFromUtf8(smoke.screenshotPath);
        screenshotMode = 3;
        if (SDL_getenv("UKNCBTL_TEST_SCREENSHOT_MATCH_DISPLAY")) displayMode = screenshotMode;
        smoke.requestedTestScreenshot = true;
    }
    return true;
}

bool Session::FileOutputPending()
{
    return screenshotSave.Pending() || snapshotSave.Pending() || diskCreate.Pending() || debuggerExport.Pending();
}

bool Session::CheckSmokeDiskEject(media_slots::Kind diskKind)
{
    if (smoke.boardOperations && smoke.diskMountPath && smoke.verifiedDiskMount && !smoke.verifiedDiskEject)
    {
        EjectDisk(diskKind, 0);
        if (resources.media.Attached(diskKind, 0) || resources.media.Path(diskKind, 0)) return false;
        smoke.verifiedDiskEject = true;
    }
    return true;
}

bool Session::CheckSmokeCompletion(frame_pacing::Clock::time_point started)
{
    if (smokeOptions.enabled && frames >= 3
#ifdef UKNCBTL_TEST_HOOKS
        && !smoke.screenshotFailureExit && !smoke.snapshotFailureExit && !smoke.traceFailureExit &&
        !smoke.diskFailureExit && !smoke.exportFailureExit &&
        (!smoke.screenshotErrorMerge || smoke.verifiedScreenshotErrorMerge) &&
        (!smoke.traceFailure || (smoke.verifiedTraceRecovery && smoke.framesAfterTraceRecovery > 0)) &&
        (!smoke.snapshotLoadPath || smoke.verifiedSnapshotLoad) &&
        (!smoke.subtitlePath || smoke.verifiedSubtitleLoad) && (!smoke.romPath || smoke.verifiedRomLoad) &&
        (!smoke.tapePath || smoke.verifiedTapeOpen) && !smoke.printerFailureExit &&
        (!smoke.copyScreenshot || smoke.verifiedTestClipboard) && (!smoke.diskMountPath || smoke.verifiedDiskMount) &&
        (!(smoke.audioOverlap || smokeOptions.audioStartupOverlap) || !resources.audioOpen.Pending()) &&
        (!smokeOptions.audioStartupOverlap || !audioDeviceScan.Pending())
#endif
    )
    {
#ifdef UKNCBTL_TEST_HOOKS
        if ((smoke.frameFailure || smoke.traceRecordFailure) && !smoke.verifiedFrameRecovery) return false;
        if (smoke.screenshotPath && !smoke.screenshotConflict && !smoke.verifiedScreenshotReservation) return false;
        if (smoke.screenshotConflict && !smoke.verifiedScreenshotConflict) return false;
        if (smoke.debuggerInspection && !smoke.verifiedDebuggerSearch) return false;
        if (smoke.saveDuringFrame && !smoke.verifiedSaveDuringFrame) return false;
        if (smoke.slowFrame && (!smoke.pumpedDuringSlowFrame || smoke.receivedSlowEvents != 2)) return false;
        if (smoke.audioOverlap && (!smoke.verifiedAudioOverlap || !smoke.verifiedAudioReplacement))
        {
            SDL_Log("Audio overlap or replacement was not verified: submission=%d replacement=%d pending=%d lost=%d",
                    smoke.verifiedAudioOverlap, smoke.verifiedAudioReplacement, resources.audioOpen.Pending(),
                    audioDeviceLost);
            return false;
        }
        if (smokeOptions.audioStartupOverlap && (!smoke.verifiedAudioStartup || audioDevices.empty()))
        {
            SDL_Log("Startup audio or output enumeration did not complete during emulation");
            return false;
        }
        if (smoke.snapshotPath && !smoke.verifiedSnapshotReservation) return false;
        if (smoke.diskPath && !smoke.verifiedDiskReservation) return false;
        if (smoke.exportPath && !smoke.verifiedExportReservation) return false;
        if (smoke.boardOperations && smoke.printerPath)
        {
            PauseMachine();
            if (!StopPrinter() || resources.printer.Active() || smoke.pumpedBoardOperations != 3) return false;
        }
        if (smoke.boardOperations && smoke.tracePath)
        {
            PauseMachine();
            if (!ClearTrace() || SubmitConsoleCommand("s") != preview_console::Action::none ||
                console.Log().find("Stepped both processors.") == std::string::npos)
                return false;
            StepMachine(false, started);
            if (frameFailure.Failed() || !StopTrace() || resources.debugger.TracePath() ||
                smoke.pumpedBoardOperations != 5)
                return false;
        }
#endif
        done = true;
    }
    return true;
}

#endif
} // namespace sdl_frontend
