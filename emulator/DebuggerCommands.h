/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_DEBUGGERCOMMANDS_H_INCLUDED
#define UKNCBTL_EMULATOR_DEBUGGERCOMMANDS_H_INCLUDED

#include "PreviewDebugger.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <variant>

namespace debugger_commands
{
using Generation = std::uint64_t;

struct ReadMemoryPage
{
    preview_debugger::MemorySource source;
    preview_debugger::Processor selected;
    std::uint16_t address;
    bool byteMode;
    bool operator==(const ReadMemoryPage&) const = default;
};

struct Inspect
{
    Generation generation;
    std::optional<ReadMemoryPage> page;
};

enum class StepMode { single, over };

struct Step
{
    preview_debugger::Processor selected;
    StepMode mode;
};

using Command = std::variant<Inspect, Step>;

struct RegisterSnapshot
{
    std::array<std::uint16_t, 11> values{};
    std::array<bool, 11> changed{};
    bool haltMode = false;
    bool operator==(const RegisterSnapshot&) const = default;
};

struct MemoryCell
{
    std::optional<std::uint16_t> value;
    bool changed = false;
    bool operator==(const MemoryCell&) const = default;
};

struct MemoryPageSnapshot
{
    static constexpr std::size_t size = 64;
    ReadMemoryPage request;
    // Indexed by byte offset. Only even offsets are populated in word mode.
    std::array<MemoryCell, size> cells{};
    bool operator==(const MemoryPageSnapshot&) const = default;
};

// A value copy of one board state. It has no references into guest memory.
struct Inspection
{
    Generation generation;
    std::array<RegisterSnapshot, 2> registers{};
    std::optional<MemoryPageSnapshot> page;
    [[nodiscard]] const RegisterSnapshot& Registers(preview_debugger::Processor processor) const;
    [[nodiscard]] const MemoryPageSnapshot* PageFor(const ReadMemoryPage& request) const;
    bool operator==(const Inspection&) const = default;
};

enum class StepResult { stepped, resume };
enum class Error { invalid_page, invalid_step, worker_failed };
using Result = std::expected<std::variant<Inspection, StepResult>, Error>;

// Execute only while the caller owns the board. The result can cross threads.
[[nodiscard]] Result Execute(preview_debugger::Session& debugger, const Command& command);

// The UI owns the accepted snapshot and advances its generation on machine replacement.
class InspectionCache
{
public:
    [[nodiscard]] Inspect Request(std::optional<ReadMemoryPage> page) const;
    [[nodiscard]] bool Publish(Inspection inspection);
    [[nodiscard]] const Inspection* Latest() const { return latest_ ? &*latest_ : nullptr; }
    void Invalidate();

private:
    Generation generation_ = 0;
    std::optional<Inspection> latest_;
};
}

#endif // UKNCBTL_EMULATOR_DEBUGGERCOMMANDS_H_INCLUDED
