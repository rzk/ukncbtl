/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_FRAMEWORKER_H_INCLUDED
#define UKNCBTL_EMULATOR_FRAMEWORKER_H_INCLUDED
#include <condition_variable>
#include <chrono>
#include <exception>
#include <functional>
#include <mutex>
#include <stop_token>
#include <thread>

// One task at a time, with externally serialized calls to the control methods.
// The caller must not access objects used by the task between Start and Wait.
// Objects referenced by a task must remain alive until Wait or destruction.
class FrameWorker
{
public:
    enum class Outcome { completed, stopped, failed };
    // notify runs on the worker after publishing the result.
    // threadName must remain valid until the worker starts.
    explicit FrameWorker(std::function<bool()> task, std::function<void()> notify = {},
                         const char* threadName = "Frame worker");
    ~FrameWorker();
    FrameWorker(const FrameWorker&) = delete;
    FrameWorker& operator=(const FrameWorker&) = delete;
    [[nodiscard]] bool Start();
    // Run a one-shot board operation in place of the next frame.
    [[nodiscard]] bool Start(std::function<bool()> operation);
    // Wait without consuming the result, so a host UI can pump events while
    // the board is owned by the worker. Requires an outstanding task.
    [[nodiscard]] bool WaitFor(std::chrono::milliseconds timeout);
    [[nodiscard]] bool Wait();
    // Converts task exceptions to a failure result for frontend error handling.
    [[nodiscard]] Outcome WaitOutcome() noexcept;
private:
    bool Request(std::function<bool()> operation);
    void Run(std::stop_token stop, const char* threadName);
    std::function<bool()> task_;
    std::function<bool()> operation_;
    std::function<void()> notify_;
    std::mutex mutex_;
    std::condition_variable_any changed_;
    bool outstanding_ = false;
    bool requested_ = false;
    bool completed_ = false;
    bool result_ = false;
    std::exception_ptr error_;
    // Destroy first so the worker stops and joins while its state is still alive.
    std::jthread worker_;
};

// A failed frame may leave partially advanced state. A breakpoint is a normal
// stop, and must not clear a previous failure. Only an explicit recovery does.
class FrameFailureLatch
{
public:
    void Observe(FrameWorker::Outcome outcome) noexcept
    {
        if (outcome == FrameWorker::Outcome::failed)
        {
            failed_ = true;
        }
    }
    void Recovered() noexcept { failed_ = false; }
    [[nodiscard]] bool Failed() const noexcept { return failed_; }
private:
    bool failed_ = false;
};

#endif // UKNCBTL_EMULATOR_FRAMEWORKER_H_INCLUDED
