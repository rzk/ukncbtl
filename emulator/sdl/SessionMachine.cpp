/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include "emubase/Board.h"
#include "emubase/Memory.h"
#include "emubase/Processor.h"
#include "util/Profiler.h"
#include <stdexcept>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <thread>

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
    if ((smoke.printerPath != nullptr) && smoke.printerTestFrames < 2)
    {
        auto* ports = resources.board.GetPPUMemoryController();
        if (smoke.printerTestFrames++ == 0)
        {
            ports->SetWord(0177102, false, 0x80);
        }
        else
        {
            ports->SetWord(0177100, false, 0x42);
            ports->SetWord(0177102, false, 0);
        }
    }
    if (smoke.slowFrame && !smoke.injectedSlowFrame)
    {
        smoke.injectedSlowFrame = true;
        const auto DEADLINE = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (!smoke.releaseSlowFrame.load() && std::chrono::steady_clock::now() < DEADLINE)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
#endif
    const bool COMPLETED = resources.debugger.RunFrame();
    if (COMPLETED)
    {
        if (!audioDeviceLost && resources.audio.IsOpen() && resources.audio.Active())
        {
            [[maybe_unused]] const bool SUBMITTED = resources.audio.SubmitFrame();
#ifdef UKNCBTL_TEST_HOOKS
            if (smoke.audioOverlap && !smoke.audioSubmittedBeforePresent)
            {
                smoke.audioSubmittedBeforePresent = SUBMITTED && resources.audio.DrainSubmission();
            }
#endif
        }
        printerOkAfterFrame = resources.printer.Check();
    }
    return COMPLETED;
}

bool Session::RunBoardOperation(std::function<bool()> operation, [[maybe_unused]] bool gateForTest)
{
    UKNC_PROFILE_SCOPE("SDL board operation wait");
    if (!boardExecution)
    {
        return false;
    }
#ifdef UKNCBTL_TEST_HOOKS
    const bool VERIFY_PUMP = smoke.boardOperations && gateForTest;
    std::atomic<bool> pumped{false};
    auto task = [&] {
        if (VERIFY_PUMP)
        {
            SDL_Event event{};
            event.type = smoke.boardOperationTestEvent;
            if (!SDL_PushEvent(&event))
            {
                return false;
            }
            const auto DEADLINE = std::chrono::steady_clock::now() + std::chrono::seconds(2);
            while (!pumped.load() && std::chrono::steady_clock::now() < DEADLINE)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            if (!pumped.load())
            {
                return false;
            }
        }
        return operation();
    };
    return boardExecution->RunExclusive(task, [&] {
        if (VERIFY_PUMP && !pumped.load())
        {
            SDL_Event event{};
            if (SDL_PeepEvents(&event, 1, SDL_GETEVENT, smoke.boardOperationTestEvent,
                               smoke.boardOperationTestEvent) == 1)
            {
                ++smoke.pumpedBoardOperations;
                pumped.store(true);
            }
        }
    });
#else
    return boardExecution->RunExclusive(std::move(operation));
#endif
}

void Session::PauseMachine()
{
    running = false;
    ReleaseKeys();
    ReleaseMouse();
    resources.debugger.Stop();
    bool printer_ok = !resources.printer.Active() || RunBoardOperation([&] { return resources.printer.Flush(); });
#ifdef UKNCBTL_TEST_HOOKS
    if (smokeOptions.frameAndPrinterFailure)
    {
        printer_ok = false;
    }
#endif
    if (!printer_ok)
    {
        ReportPrinterError();
    }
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
    debuggerInspection.Invalidate();
    memoryPanel.DiscardSearch();
    if (romLoad.Pending() && romLoad.Slot() == -1)
    {
        romLoad.Cancel();
    }
    ReleaseKeys();
    ReleaseMouse();
    resources.debugger.Stop();
    bool audio_reset = true;
    const bool RESET = RunBoardOperation([&] {
        resources.board.Reset();
        resources.debugger.ClearHistory();
        resources.board.SetMouse(resources.settings.mouse);
        resources.printer.Synchronize();
        resources.snapshots.ResetTracking();
        if (!audioDeviceLost && resources.audio.IsOpen() && !resources.audio.Reset())
        {
            audio_reset = CloseFailedAudio("Audio reset failed");
        }
        return true;
    });
    if (!audio_reset)
    {
        ReportAudioError();
    }
    if (!RESET)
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
    const bool STOPPED = RunBoardOperation([&] { return resources.printer.Stop(); });
    if (!STOPPED)
    {
        ReportPrinterError();
    }
    return STOPPED;
}

void Session::ReportPrinterError()
{
    printerErrorUnacknowledged = true;
    ReportActionError(printerError);
}

bool Session::ToggleTape()
{
    return RunBoardOperation([&] {
        if (!resources.tape.Playing())
        {
            return resources.tape.Play();
        }
        resources.tape.Stop();
        return true;
    });
}

bool Session::RewindTape()
{
    const bool REWOUND = RunBoardOperation([&] { return resources.tape.Rewind(); });
    if (!REWOUND)
    {
        ReportActionError("Could not rewind the WAV file.");
    }
    return REWOUND;
}

bool Session::SeekTape(std::uint32_t position)
{
    const bool MOVED = RunBoardOperation([&] { return resources.tape.Seek(position); });
    if (!MOVED)
    {
        ReportActionError("Could not seek in the WAV file.");
    }
    return MOVED;
}

bool Session::CloseTape()
{
    const bool CLOSED = RunBoardOperation([&] { return resources.tape.Close(); });
    if (!resources.tape.Inserted())
    {
        commandTape = false;
        if (resources.settings.restoreMedia)
        {
            resources.settings.tapePath.clear();
            settingsDirty = true;
        }
    }
    if (!CLOSED)
    {
        ReportActionError("Could not finish the WAV file.");
    }
    return CLOSED;
}
} // namespace sdl_frontend
