/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "TraceOutput.h"

#include "PreviewDebugger.h"
#include "util/PathIdentity.h"
#include "util/Profiler.h"

#include <chrono>
#include <utility>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string_view>

#ifdef UKNCBTL_TRACE_TEST_HOOKS
#include "TraceTestHooks.h"
#include <atomic>
#include <stdexcept>
namespace { std::atomic<bool> failWorkerTraceWrites{false}; std::atomic<unsigned> traceRecordCountdown{0}; }
void preview_debugger::testing::FailWorkerTraceWrites(bool fail) { failWorkerTraceWrites.store(fail); }
void preview_debugger::testing::ThrowOnTraceRecord(unsigned count) { traceRecordCountdown.store(count); }
#endif

preview_debugger::TraceOutput::~TraceOutput()
{
    Stop();
}

void preview_debugger::TraceOutput::EndFrame()
{
    inFrame_ = false;
    SubmitBatch();
}

bool preview_debugger::TraceOutput::Start(const std::filesystem::path& path, std::uint16_t mask)
{
    if (file_ || failed_ || path.empty() || (mask == 0U) || ((mask & ~TraceAll) != 0))
    {
        return false;
    }
    auto saved_path = path;
    file_.emplace(path);
    if (!file_->Open()) { file_.reset(); return false; }
    try
    {
        worker_ = std::make_unique<FrameWorker>([this] {
            UKNC_PROFILE_SCOPE("Write trace batch");
            UKNC_PROFILE_VALUE(writing_.size());
#ifdef UKNCBTL_TRACE_TEST_HOOKS
            if (failWorkerTraceWrites.load())
            {
                return false;
            }
#endif
            return file_->Append(writing_);
        }, std::function<void()>{}, "Trace output");
    }
    catch (...) { file_.reset(); return false; }
    path_ = std::move(saved_path);
    mask_ = mask;
    failed_ = false;
    return true;
}

bool preview_debugger::TraceOutput::SetMask(std::uint16_t mask)
{
    if (!file_ || (mask == 0U) || ((mask & ~TraceAll) != 0))
    {
        return false;
    }
    mask_ = mask;
    return true;
}

void preview_debugger::TraceOutput::Stop()
{
    mask_ = 0;
    (void)FinishBatch(true);
    worker_.reset();
    writing_.clear();
    batch_.clear();
    file_.reset();
    path_.clear();
}

bool preview_debugger::TraceOutput::Clear()
{
    if (!file_ || (mask_ == 0U))
    {
        return false;
    }
    if (!FinishBatch(true) || !file_)
    {
        return false;
    }
    if (file_->Clear())
    {
        return true;
    }
    ReportError();
    return false;
}

bool preview_debugger::TraceOutput::Conflicts(const std::filesystem::path& path) const
{
    if (!file_ || path.empty())
    {
        return false;
    }
    return path_identity::SameFile(path_, path);
}

bool preview_debugger::TraceOutput::PollError()
{
    return !FinishBatch(false);
}

bool preview_debugger::TraceOutput::TakeError()
{
    if (!PollError())
    {
        return false;
    }
    Stop();
    failed_ = false;
    return true;
}

void preview_debugger::TraceOutput::Record(std::string_view text)
{
    if (!file_ || (mask_ == 0U))
    {
        return;
    }
#ifdef UKNCBTL_TRACE_TEST_HOOKS
    if (traceRecordCountdown.load() > 0 && traceRecordCountdown.fetch_sub(1) == 1)
    {
        throw std::runtime_error("Injected trace record failure");
    }
#endif
    if (inFrame_)
    {
        batch_.append(text);
        if (batch_.size() >= 256 * 1024)
        {
            SubmitBatch();
        }
        return;
    }
    if (!FinishBatch(true) || !file_)
    {
        return;
    }
    if (!file_->Append(text)) { ReportError(); }
}

bool preview_debugger::TraceOutput::FinishBatch(bool wait)
{
    if (pending_)
    {
        if (!wait && !worker_->WaitFor(std::chrono::milliseconds(0)))
        {
            return !failed_;
        }
        UKNC_PROFILE_SCOPE("Trace batch handoff");
        const auto OUTCOME = worker_->WaitOutcome();
        pending_ = false;
        writing_.clear();
        if (OUTCOME != FrameWorker::Outcome::completed) { ReportError(); }
    }
    return !failed_;
}

void preview_debugger::TraceOutput::SubmitBatch()
{
    if (batch_.empty())
    {
        return;
    }
    UKNC_PROFILE_SCOPE("Submit trace batch");
    if (!file_ || !FinishBatch(true)) { batch_.clear(); return; }
    try
    {
        writing_ = std::move(batch_);
        batch_.clear();
        if (!worker_->Start()) { writing_.clear(); ReportError(); return; }
        pending_ = true;
    }
    catch (...) { batch_.clear(); writing_.clear(); ReportError(); }
}
