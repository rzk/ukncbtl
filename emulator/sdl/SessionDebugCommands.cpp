/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string_view>
#include <utility>
#include <variant>

namespace sdl_frontend
{
bool Session::CaptureComparison()
{
    const bool CAPTURED = RunBoardOperation([&] {
        resources.debugger.CaptureComparison();
        return true;
    });
    if (!CAPTURED)
    {
        ReportActionError("Could not capture the debugger comparison baseline.");
    }
    return CAPTURED;
}

debugger_commands::Result Session::RunDebuggerRequest(debugger_commands::Command command, bool gateForTest)
{
    debugger_commands::Result result = std::unexpected(debugger_commands::Error::worker_failed);
    if (!RunBoardOperation([this, command = std::move(command), &result] {
            result = debugger_commands::Execute(resources.debugger, command);
            return true;
        }, gateForTest))
    {
        return std::unexpected(debugger_commands::Error::worker_failed);
    }
    return result;
}

bool Session::PublishDebuggerInspection(debugger_commands::Result result)
{
    if (result)
    {
        if (auto* inspection = std::get_if<debugger_commands::Inspection>(&*result))
        {
            return debuggerInspection.Publish(std::move(*inspection));
        }
    }
    return false;
}

void Session::ReportDebuggerCommandFailure()
{
    debuggerInspection.Invalidate();
    frameFailure.Observe(FrameWorker::Outcome::failed);
    PauseMachine();
    ReportActionError("Debugger command failed. Reset the machine before running again.");
}

void Session::StepMachine(bool over, frame_pacing::Clock::time_point now)
{
    if (frameFailure.Failed())
    {
        return;
    }
    using namespace debugger_commands;
    const auto result = RunDebuggerRequest(Step{debugProcessor, over ? StepMode::over : StepMode::single});
    if (!result)
    {
        ReportDebuggerCommandFailure();
    }
    else if (std::get<StepResult>(*result) == StepResult::resume)
    {
        StartMachine(now);
    }
}

preview_console::Action Session::SubmitConsoleCommand(std::string_view command)
{
    auto action = preview_console::Action::none;
    (void)RunDebuggerCommand([&] { action = console.Submit(command, resources.debugger, debugProcessor, running); });
    return action;
}

bool Session::StartTrace(const std::filesystem::path& path, std::uint16_t mask)
{
    return RunBoardOperation([&] { return resources.debugger.StartTrace(path, mask); });
}

bool Session::ClearTrace()
{
    const bool CLEARED = RunBoardOperation([&] { return resources.debugger.ClearTrace(); });
    if (!CLEARED)
    {
        ReportActionError("Could not clear the trace.");
    }
    return CLEARED;
}

bool Session::StopTrace()
{
    const bool STOPPED = RunBoardOperation([&] {
        resources.debugger.StopTrace();
        return true;
    });
    if (!STOPPED)
    {
        ReportActionError("Could not stop the trace.");
    }
    return STOPPED;
}

} // namespace sdl_frontend
