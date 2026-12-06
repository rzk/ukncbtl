/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "TraceOutput.h"

#include "PreviewDebugger.h"
#include "emubase/Disasm.h"
#include "util/PathIdentity.h"
#include "util/Profiler.h"

#include <chrono>
#include <utility>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <iterator>
#include <memory>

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
            formatted_.clear();
            for (const auto& entry : writing_)
            {
                AppendFormatted(formatted_, entry);
            }
            return file_->Append(formatted_);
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
    batchBytes_ = 0;
    formatted_.clear();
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

void preview_debugger::TraceOutput::AppendFormatted(std::string& text, const Entry& entry)
{
    if (const auto* instruction = std::get_if<Instruction>(&entry))
    {
        const auto decoded = DisassembleInstruction(instruction->words, instruction->address);
        if (decoded)
        {
            std::format_to(std::back_inserter(text), "{}\t{:06o}\t{}\t{}\n", instruction->cpu ? "CPU" : "PPU",
                instruction->address, ToUtf8(decoded->mnemonic).value_or("?"), ToUtf8(decoded->argument).value_or("?"));
        }
    }
    else
    {
        text.append(std::get<std::string>(entry));
    }
}

void preview_debugger::TraceOutput::Record(Instruction instruction) { RecordEntry(instruction); }
void preview_debugger::TraceOutput::Record(std::string text) { RecordEntry(std::move(text)); }

void preview_debugger::TraceOutput::RecordEntry(Entry entry)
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
        const auto* text = std::get_if<std::string>(&entry);
        const auto bytes = sizeof(Entry) + (text ? text->size() : 0);
        batch_.push_back(std::move(entry));
        batchBytes_ += bytes;
        if (batchBytes_ >= 256 * 1024)
        {
            SubmitBatch();
        }
        return;
    }
    if (!FinishBatch(true) || !file_)
    {
        return;
    }
    std::string formatted;
    AppendFormatted(formatted, entry);
    if (!file_->Append(formatted)) { ReportError(); }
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
    batchBytes_ = 0;
    if (!file_ || !FinishBatch(true)) { batch_.clear(); return; }
    try
    {
        writing_.swap(batch_);
        if (!worker_->Start()) { writing_.clear(); ReportError(); return; }
        pending_ = true;
    }
    catch (...) { batch_.clear(); writing_.clear(); ReportError(); }
}
