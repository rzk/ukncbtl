/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include "emubase/Board.h"
#include "emubase/Memory.h"
#include "emubase/Processor.h"
#include "util/Utf8Path.h"
#include <string_view>
#ifdef UKNCBTL_TEST_HOOKS
#include "TraceTestHooks.h"
#include "PrinterTestHooks.h"
#endif

namespace sdl_frontend
{
#ifdef UKNCBTL_TEST_HOOKS
bool Session::PrepareSmokeTest()
{
    if (smoke.staticVideo)
    {
        running = false;
    }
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
    if (smoke.slowFrame && (smoke.slowEventType == 0U))
    {
        return false;
    }
    smoke.boardOperationTestEvent = smoke.boardOperations ? SDL_RegisterEvents(1) : 0;
    if (smoke.boardOperations &&
        ((smoke.boardOperationTestEvent == 0U) ||
            !((smoke.diskMountPath != nullptr) || (smoke.snapshotPath != nullptr) || (smoke.snapshotLoadPath != nullptr) || (smoke.tapePath != nullptr) || (smoke.printerPath != nullptr) ||
                (smoke.tracePath != nullptr) || (smoke.exportPath != nullptr) || smoke.audioOverlap || smoke.debuggerInspection)))
    {
        return false;
    }
    if (smoke.audioOverlap && (!smoke.boardOperations || !soundEnabled))
    {
        return false;
    }
    if (smoke.screenshotConflict && (smoke.screenshotPath == nullptr))
    {
        return false;
    }
    if (smoke.saveDuringFrame && !((smoke.screenshotPath != nullptr) || (smoke.snapshotPath != nullptr) || (smoke.diskPath != nullptr) || (smoke.exportPath != nullptr)))
    {
        return false;
    }
    if ((smoke.traceFailure || smoke.traceFailureExit || smoke.traceRecordFailure) && (smoke.tracePath == nullptr))
    {
        return false;
    }
    if (smoke.printerFailureExit && (smoke.printerPath == nullptr))
    {
        return false;
    }
    if (smoke.snapshotLoadCancel && (smoke.snapshotLoadPath == nullptr))
    {
        return false;
    }
    if ((smoke.exportPath == nullptr) != (smoke.exportKind == nullptr))
    {
        return false;
    }
    if ((smoke.subtitleCancel || smoke.subtitleFailure) && (smoke.subtitlePath == nullptr))
    {
        return false;
    }
    if ((smoke.romCancel || smoke.romFailure || smoke.romCartridge) && (smoke.romPath == nullptr))
    {
        return false;
    }
    if ((smoke.screenshotFailureExit || smoke.screenshotErrorMerge) &&
        !screenshotSave.Start({}, screenshot_image::Image{.width = 0, .height = 0, .pixels = {}}))
    {
        return false;
    }
    if (smoke.snapshotFailureExit && (smoke.snapshotPath == nullptr) && !snapshotSave.Start({}, {}))
    {
        return false;
    }
    namespace command = sdl_file_dialog::command;
    using sdl_file_dialog::Command;
    using sdl_file_dialog::Status;
    const auto SELECT = [&](const char* path, Command command) {
        if (!fileDialog->Begin())
        {
            return false;
        }
        fileDialog->Complete({.status = Status::selected, .path = path, .command = command});
        return true;
    };
    if ((smoke.snapshotPath != nullptr) && !SELECT(smoke.snapshotPath, command::SaveSnapshot{}))
    {
        return false;
    }
    if ((smoke.snapshotLoadPath != nullptr) && !SELECT(smoke.snapshotLoadPath, command::LoadSnapshot{}))
    {
        return false;
    }
    if ((smoke.diskPath != nullptr) && !SELECT(smoke.diskPath, command::CreateDisk{80}))
    {
        return false;
    }
    if (smoke.exportPath != nullptr)
    {
        const std::string_view KIND(smoke.exportKind);
        if (KIND != "memory" && KIND != "display" && KIND != "console")
        {
            return false;
        }
        const Command COMMAND = KIND == "memory"    ? Command{command::DumpMemory{.source = preview_debugger::MemorySource::selected, .start = 0, .end = 0100}}
                                : KIND == "display" ? Command{command::DumpDisplayList{}}
                                                    : Command{command::SaveConsoleLog{}};
        if (!SELECT(smoke.exportPath, COMMAND))
        {
            return false;
        }
    }
    if ((smoke.subtitlePath != nullptr) && !SELECT(smoke.subtitlePath, command::LoadSubtitles{}))
    {
        return false;
    }
    if ((smoke.romPath != nullptr) && !SELECT(smoke.romPath, smoke.romCartridge ? Command{command::LoadCartridge{0}}
                                                                                : Command{command::LoadSystemRom{}}))
    {
        return false;
    }
    if ((smoke.tapePath != nullptr) && !SELECT(smoke.tapePath, smoke.tapeCreate ? Command{command::CreateTape{}}
                                                                                : Command{command::OpenTape{}}))
    {
        return false;
    }
    if (smoke.diskMountPath != nullptr)
    {
        const auto KIND = (smoke.floppyMountPath != nullptr) ? media_slots::Kind::floppy : media_slots::Kind::hardDisk;
        if (!SELECT(smoke.diskMountPath, command::MountDisk{.kind = KIND, .slot = 0, .readOnly = true}))
        {
            return false;
        }
    }
    return true;
}

bool Session::StartSmokeOutputs()
{
    if (smoke.tracePath != nullptr)
    {
        if (!StartTrace(PathFromUtf8(smoke.tracePath), SmokeTest::traceMask))
        {
            return false;
        }
        if (smoke.traceFailure || smoke.traceFailureExit)
        {
            preview_debugger::testing::FailWorkerTraceWrites(true);
        }
        if (smoke.traceRecordFailure)
        {
            preview_debugger::testing::ThrowOnTraceRecord(2);
        }
    }
    if (smoke.printerPath != nullptr)
    {
        if (!StartPrinter(PathFromUtf8(smoke.printerPath)))
        {
            return false;
        }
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
    if (smoke.screenTextExit && !smoke.requestedTestClipboardText)
    {
        ui.copyScreenText = true;
    }
    if (smoke.clipboardSupersede && frames >= 2 && !smoke.requestedTestClipboardText)
    {
        if (smoke.imGuiClipboard)
        {
            if (!clipboardCopy.ImagePending())
            {
                return false;
            }
            ImGui::SetClipboardText(SmokeTest::clipboardTestText);
            smoke.requestedTestClipboardText = true;
        }
        else
        {
            ui.copyScreenText = true;
        }
    }
    if ((smoke.screenshotPath != nullptr) && !smoke.requestedTestScreenshot && (!smoke.shutdownPump || frames >= 2))
    {
        ui.screenshotPath = PathFromUtf8(smoke.screenshotPath);
        screenshotMode = 3;
        if (SDL_getenv("UKNCBTL_TEST_SCREENSHOT_MATCH_DISPLAY") != nullptr)
        {
            displayMode = screenshotMode;
        }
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
    if (smoke.boardOperations && (smoke.diskMountPath != nullptr) && smoke.verifiedDiskMount && !smoke.verifiedDiskEject)
    {
        EjectDisk(diskKind, 0);
        if (resources.media.Attached(diskKind, 0) || (resources.media.Path(diskKind, 0) != nullptr))
        {
            return false;
        }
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
        ((smoke.snapshotLoadPath == nullptr) || smoke.verifiedSnapshotLoad) &&
        ((smoke.subtitlePath == nullptr) || smoke.verifiedSubtitleLoad) && ((smoke.romPath == nullptr) || smoke.verifiedRomLoad) &&
        ((smoke.tapePath == nullptr) || smoke.verifiedTapeOpen) && !smoke.printerFailureExit &&
        (!smoke.copyScreenshot || smoke.verifiedTestClipboard) && ((smoke.diskMountPath == nullptr) || smoke.verifiedDiskMount) &&
        (!(smoke.audioOverlap || smokeOptions.audioStartupOverlap) || !resources.audioOpen.Pending()) &&
        (!smokeOptions.audioStartupOverlap || !audioDeviceScan.Pending())
#endif
    )
    {
#ifdef UKNCBTL_TEST_HOOKS
        if ((smoke.frameFailure || smoke.traceRecordFailure) && !smoke.verifiedFrameRecovery)
        {
            return false;
        }
        if ((smoke.screenshotPath != nullptr) && !smoke.screenshotConflict && !smoke.verifiedScreenshotReservation)
        {
            return false;
        }
        if (smoke.screenshotConflict && !smoke.verifiedScreenshotConflict)
        {
            return false;
        }
        if (smoke.debuggerInspection && !smoke.verifiedDebuggerSearch)
        {
            return false;
        }
        if (smoke.saveDuringFrame && !smoke.verifiedSaveDuringFrame)
        {
            return false;
        }
        if (smoke.slowFrame && (!smoke.pumpedDuringSlowFrame || smoke.receivedSlowEvents != 2))
        {
            return false;
        }
        if (smoke.audioOverlap && (!smoke.verifiedAudioOverlap || !smoke.verifiedAudioReplacement))
        {
            SDL_Log("Audio overlap or replacement was not verified: submission=%d replacement=%d pending=%d lost=%d",
                static_cast<int>(smoke.verifiedAudioOverlap), static_cast<int>(smoke.verifiedAudioReplacement), static_cast<int>(resources.audioOpen.Pending()),
                static_cast<int>(audioDeviceLost));
            return false;
        }
        if (smokeOptions.audioStartupOverlap && (!smoke.verifiedAudioStartup || audioDevices.empty()))
        {
            SDL_Log("Startup audio or output enumeration did not complete during emulation");
            return false;
        }
        if ((smoke.snapshotPath != nullptr) && !smoke.verifiedSnapshotReservation)
        {
            return false;
        }
        if ((smoke.diskPath != nullptr) && !smoke.verifiedDiskReservation)
        {
            return false;
        }
        if ((smoke.exportPath != nullptr) && !smoke.verifiedExportReservation)
        {
            return false;
        }
        if (smoke.boardOperations && (smoke.printerPath != nullptr))
        {
            PauseMachine();
            if (!StopPrinter() || resources.printer.Active() || smoke.pumpedBoardOperations != 3)
            {
                return false;
            }
        }
        if (smoke.boardOperations && (smoke.tracePath != nullptr))
        {
            PauseMachine();
            if (!ClearTrace() || SubmitConsoleCommand("s") != preview_console::Action::none ||
                !console.Log().contains("Stepped both processors."))
            {
                return false;
            }
            StepMachine(false, started);
            if (frameFailure.Failed() || !StopTrace() || (resources.debugger.TracePath() != nullptr) ||
                smoke.pumpedBoardOperations != 5)
            {
                return false;
            }
        }
#endif
        done = true;
    }
    return true;
}

#endif
} // namespace sdl_frontend
