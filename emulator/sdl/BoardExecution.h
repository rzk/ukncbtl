/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_SDL_BOARDEXECUTION_H_INCLUDED
#define UKNCBTL_EMULATOR_SDL_BOARDEXECUTION_H_INCLUDED

#include "FrameWorker.h"
#include "SdlDisplay.h"

#include <chrono>
#include <functional>
#include <utility>

namespace sdl_frontend
{
// The SDL thread can prepare and present a frame while the worker owns the board.
// It must collect that frame before submitting an exclusive board operation.
class BoardExecution
{
public:
    explicit BoardExecution(std::function<bool()> frame)
        : worker_(std::move(frame), wake_.Notifier(), "Emulation") {}

    [[nodiscard]] bool SubmitFrame() { return worker_.Start(); }

    [[nodiscard]] FrameWorker::Outcome CollectFrame(const std::function<void()>& afterPump)
    {
        return sdl_display::WaitForWorker(worker_, wake_, afterPump);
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
    sdl_display::CompletionWake wake_{false};
    FrameWorker worker_;
};
}

#endif // UKNCBTL_EMULATOR_SDL_BOARDEXECUTION_H_INCLUDED
