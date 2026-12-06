/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_SDL_BOARDEXECUTION_H_INCLUDED
#define UKNCBTL_EMULATOR_SDL_BOARDEXECUTION_H_INCLUDED

#include "DebuggerCommands.h"
#include "FrameWorker.h"
#include "SdlDisplay.h"

#include <chrono>
#include <functional>
#include <optional>
#include <utility>

namespace sdl_frontend
{
// The SDL thread can prepare and present a frame while the worker owns the board.
// It must collect that frame before submitting an exclusive board operation.
class BoardExecution
{
public:
    struct FrameResult
    {
        FrameWorker::Outcome outcome;
        std::optional<debugger_commands::Result> inspection;
    };

    BoardExecution(preview_debugger::Session& debugger, std::function<bool()> frame)
        : debugger_(debugger), frame_(std::move(frame)), worker_([this] { return frame_(); }, wake_.Notifier(), "Emulation") {}

    [[nodiscard]] bool SubmitFrame(std::optional<debugger_commands::Inspect> inspection)
    {
        if (!inspection)
        {
            return worker_.Start();
        }
        return worker_.Start([this, request = *inspection] {
            const bool completed = frame_();
            inspection_ = debugger_commands::Execute(debugger_, request);
            return completed;
        });
    }

    [[nodiscard]] FrameResult CollectFrame(const std::function<void()>& afterPump)
    {
        const auto outcome = sdl_display::WaitForWorker(worker_, wake_, afterPump);
        return {.outcome = outcome, .inspection = std::exchange(inspection_, std::nullopt)};
    }

    [[nodiscard]] bool WaitForFrame(std::chrono::milliseconds timeout)
    {
        return worker_.WaitFor(timeout);
    }

    [[nodiscard]] bool RunExclusive(std::function<bool()> operation, const std::function<void()>& afterPump = {})
    {
        return worker_.Start(std::move(operation)) &&
               sdl_display::WaitForWorker(worker_, wake_, afterPump) == FrameWorker::Outcome::completed;
    }

private:
    preview_debugger::Session& debugger_;
    std::function<bool()> frame_;
    // The frame worker writes this before returning the board to the caller.
    std::optional<debugger_commands::Result> inspection_;
    sdl_display::CompletionWake wake_{false};
    FrameWorker worker_;
};
}

#endif // UKNCBTL_EMULATOR_SDL_BOARDEXECUTION_H_INCLUDED
