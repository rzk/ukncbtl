/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_TRACEOUTPUT_H_INCLUDED
#define UKNCBTL_EMULATOR_TRACEOUTPUT_H_INCLUDED

#include "FrameWorker.h"
#include "util/DebugLogFile.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace preview_debugger
{
// Frame records are formatted and written by the worker using owned data.
// Other records append synchronously after the preceding batch has finished.
class TraceOutput
{
public:
    struct Instruction
    {
        bool cpu;
        std::uint16_t address;
        std::array<std::uint16_t, 3> words;
    };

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
    void Record(Instruction instruction);
    void Record(std::string text);
    void ReportError() { failed_ = true; mask_ = 0; }
    [[nodiscard]] bool PollError();
    [[nodiscard]] bool TakeError();

private:
    using Entry = std::variant<Instruction, std::string>;
    static void AppendFormatted(std::string& text, const Entry& entry);
    void RecordEntry(Entry entry);
    [[nodiscard]] bool FinishBatch(bool wait);
    void SubmitBatch();
    std::optional<DebugLogFile> file_;
    std::filesystem::path path_;
    std::uint16_t mask_ = 0;
    bool failed_ = false;
    bool inFrame_ = false;
    bool pending_ = false;
    std::size_t batchBytes_ = 0;
    std::vector<Entry> batch_;
    std::vector<Entry> writing_;
    std::string formatted_;
    std::unique_ptr<FrameWorker> worker_;
};
}

#endif // UKNCBTL_EMULATOR_TRACEOUTPUT_H_INCLUDED
