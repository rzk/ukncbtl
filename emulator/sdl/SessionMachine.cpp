/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include "emubase/Board.h"
#include "emubase/Memory.h"
#include "emubase/Processor.h"
#include "util/Profiler.h"
#include <stdexcept>

namespace sdl_frontend
{
void Session::StartMachine(frame_pacing::Clock::time_point now)
{
    if (frameFailure.Failed())
    {
        resources.debugger.Stop();
        actionError = "Emulation stopped after a frame error. Reset the machine before running again.";
        showActionError = true;
        return;
    }
    resources.debugger.PrepareRun();
    running = true;
    scheduler.Restart(now);
}

bool Session::RunFrame()
{
    UKNC_PROFILE_SCOPE("Emulator frame");
    printerOkAfterFrame = true;
#ifdef UKNCBTL_TEST_HOOKS
    if (smoke.frameFailure && !smoke.injectedFrameFailure)
    {
        smoke.injectedFrameFailure = true;
        throw std::runtime_error("Injected frame failure");
    }
    if (smoke.printerPath && smoke.printerTestFrames < 2)
    {
        auto* ports = resources.board.GetPPUMemoryController();
        if (smoke.printerTestFrames++ == 0)
            ports->SetWord(0177102, false, 0x80);
        else
        {
            ports->SetWord(0177100, false, 0x42);
            ports->SetWord(0177102, false, 0);
        }
    }
    if (smoke.slowFrame && !smoke.injectedSlowFrame)
    {
        smoke.injectedSlowFrame = true;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (!smoke.releaseSlowFrame.load() && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
#endif
    const bool completed = resources.debugger.RunFrame();
    if (completed)
    {
        if (!audioDeviceLost && resources.audio.IsOpen() && resources.audio.Active())
        {
            [[maybe_unused]] const bool submitted = resources.audio.SubmitFrame();
#ifdef UKNCBTL_TEST_HOOKS
            if (smoke.audioOverlap && !smoke.audioSubmittedBeforePresent)
                smoke.audioSubmittedBeforePresent = submitted && resources.audio.DrainSubmission();
#endif
        }
        printerOkAfterFrame = resources.printer.Check();
    }
    return completed;
}

bool Session::RunBoardOperation(std::function<bool()> operation, [[maybe_unused]] bool gateForTest)
{
    UKNC_PROFILE_SCOPE("SDL board operation wait");
#ifdef UKNCBTL_TEST_HOOKS
    const bool verifyPump = smoke.boardOperations && gateForTest;
    std::atomic<bool> pumped{false};
    auto task = [&] {
        if (verifyPump)
        {
            SDL_Event event{};
            event.type = smoke.boardOperationTestEvent;
            if (!SDL_PushEvent(&event)) return false;
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
            while (!pumped.load() && std::chrono::steady_clock::now() < deadline)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            if (!pumped.load()) return false;
        }
        return operation();
    };
    if (!frameWorker->Start(task)) return false;
#else
    if (!frameWorker->Start(std::move(operation))) return false;
#endif
    return sdl_display::WaitForWorker(*frameWorker, boardWake, [&] {
#ifdef UKNCBTL_TEST_HOOKS
               if (verifyPump && !pumped.load())
               {
                   SDL_Event event{};
                   if (SDL_PeepEvents(&event, 1, SDL_GETEVENT, smoke.boardOperationTestEvent,
                                      smoke.boardOperationTestEvent) == 1)
                   {
                       ++smoke.pumpedBoardOperations;
                       pumped.store(true);
                   }
               }
#endif
           }) == FrameWorker::Outcome::completed;
}

void Session::PauseMachine()
{
    running = false;
    ReleaseKeys();
    ReleaseMouse();
    resources.debugger.Stop();
    bool printerOk = !resources.printer.Active() || RunBoardOperation([&] { return resources.printer.Flush(); });
#ifdef UKNCBTL_TEST_HOOKS
    if (smokeOptions.frameAndPrinterFailure) printerOk = false;
#endif
    if (!printerOk) ReportPrinterError();
}

bool Session::ResetMachine()
{
    if (!FlushFloppy())
    {
        actionError = "Could not flush floppy changes; reset was canceled.";
        showActionError = true;
        return false;
    }
    snapshotLoad.Cancel();
    pendingSearch.reset();
    if (romLoad.Pending() && romLoad.Slot() == -1) romLoad.Cancel();
    ReleaseKeys();
    ReleaseMouse();
    resources.debugger.Stop();
    bool audioReset = true;
    const bool reset = RunBoardOperation([&] {
        resources.board.Reset();
        resources.debugger.ClearHistory();
        resources.board.SetMouse(resources.settings.mouse);
        resources.printer.Synchronize();
        resources.snapshots.ResetTracking();
        if (!audioDeviceLost && resources.audio.IsOpen() && !resources.audio.Reset())
            audioReset = CloseFailedAudio("Audio reset failed");
        return true;
    });
    if (!audioReset) ReportAudioError();
    if (!reset)
    {
        frameFailure.Observe(FrameWorker::Outcome::failed);
        running = false;
        ReportActionError("Could not reset the emulator.");
        return false;
    }
    frameFailure.Recovered();
    return true;
}

bool Session::StartPrinter(const std::filesystem::path& path)
{
    return RunBoardOperation([&] { return resources.printer.Start(path); });
}

bool Session::StopPrinter()
{
    const bool stopped = RunBoardOperation([&] { return resources.printer.Stop(); });
    if (!stopped) ReportPrinterError();
    return stopped;
}

void Session::ReportPrinterError()
{
    printerErrorUnacknowledged = true;
    ReportActionError(printerError);
}

bool Session::ToggleTape()
{
    return RunBoardOperation([&] {
        if (!resources.tape.Playing()) return resources.tape.Play();
        resources.tape.Stop();
        return true;
    });
}

bool Session::RewindTape()
{
    const bool rewound = RunBoardOperation([&] { return resources.tape.Rewind(); });
    if (!rewound) ReportActionError("Could not rewind the WAV file.");
    return rewound;
}

bool Session::SeekTape(std::uint32_t position)
{
    const bool moved = RunBoardOperation([&] { return resources.tape.Seek(position); });
    if (!moved) ReportActionError("Could not seek in the WAV file.");
    return moved;
}

bool Session::CloseTape()
{
    const bool closed = RunBoardOperation([&] { return resources.tape.Close(); });
    if (!resources.tape.Inserted())
    {
        commandTape = false;
        if (resources.settings.restoreMedia)
        {
            resources.settings.tapePath.clear();
            settingsDirty = true;
        }
    }
    if (!closed) ReportActionError("Could not finish the WAV file.");
    return closed;
}
} // namespace sdl_frontend
