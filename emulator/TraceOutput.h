/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_TRACEOUTPUT_H_INCLUDED
#define UKNCBTL_EMULATOR_TRACEOUTPUT_H_INCLUDED

#include "FrameWorker.h"
#include "util/DebugLogFile.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace preview_debugger
{
// Frame records are batched and written by the worker. Other records append
// synchronously after the preceding batch has finished.
class TraceOutput
{
public:
    ~TraceOutput();
    [[nodiscard]] bool Start(const std::filesystem::path& path, std::uint16_t mask);
    [[nodiscard]] bool SetMask(std::uint16_t mask);
    void Stop();
    [[nodiscard]] bool Clear();
    [[nodiscard]] bool Conflicts(const std::filesystem::path& path) const;
    [[nodiscard]] bool Active() const { return file_.has_value(); }
    [[nodiscard]] std::uint16_t Mask() const { return mask_; }
    [[nodiscard]] const std::filesystem::path* Path() const { return Active() ? &path_ : nullptr; }

    void BeginFrame() { inFrame_ = true; }
    void EndFrame();
    void Record(std::string_view text);
    void ReportError() { failed_ = true; mask_ = 0; }
    [[nodiscard]] bool PollError();
    [[nodiscard]] bool TakeError();

private:
    [[nodiscard]] bool FinishBatch(bool wait);
    void SubmitBatch();
    std::optional<DebugLogFile> file_;
    std::filesystem::path path_;
    std::uint16_t mask_ = 0;
    bool failed_ = false;
    bool inFrame_ = false;
    bool pending_ = false;
    std::string batch_;
    std::string writing_;
    std::unique_ptr<FrameWorker> worker_;
};
}

#endif // UKNCBTL_EMULATOR_TRACEOUTPUT_H_INCLUDED
