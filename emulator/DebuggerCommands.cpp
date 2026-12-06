/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "DebuggerCommands.h"

#include "emubase/Processor.h"
#include "util/Profiler.h"
#include <utility>

namespace debugger_commands
{
namespace
{
using preview_debugger::MemorySource;
using preview_debugger::Processor;

bool IsProcessor(Processor processor)
{
    return processor == Processor::cpu || processor == Processor::ppu;
}

bool IsValid(const ReadMemoryPage& page)
{
    return IsProcessor(page.selected) && page.source >= MemorySource::selected && page.source <= MemorySource::rom &&
           (page.byteMode || (page.address & 1) == 0);
}

RegisterSnapshot ReadRegisters(const preview_debugger::Session& debugger, Processor processor)
{
    RegisterSnapshot result;
    result.haltMode = debugger.GetProcessor(processor).IsHaltMode();
    result.values = debugger.CaptureRegisters(processor);
    for (int index = 0; index < static_cast<int>(result.values.size()); ++index)
    {
        result.changed[index] = debugger.RegisterChanged(processor, index);
    }
    return result;
}

MemoryPageSnapshot ReadPage(const preview_debugger::Session& debugger, const ReadMemoryPage& page)
{
    MemoryPageSnapshot result{.request = page};
    const std::size_t stride = page.byteMode ? 1 : 2;
    for (std::size_t offset = 0; offset < result.cells.size(); offset += stride)
    {
        const auto address = static_cast<std::uint16_t>(page.address + offset);
        result.cells[offset] = {
            .value = debugger.InspectMemory(page.source, page.selected, address, page.byteMode),
            .changed = debugger.MemoryChanged(page.source, page.selected, address, page.byteMode),
        };
    }
    return result;
}
}

const RegisterSnapshot& Inspection::Registers(Processor processor) const
{
    return registers[processor == Processor::ppu ? 1 : 0];
}

const MemoryPageSnapshot* Inspection::PageFor(const ReadMemoryPage& request) const
{
    return page && page->request == request ? &*page : nullptr;
}

Result Execute(preview_debugger::Session& debugger, const Command& command)
{
    if (const auto* inspect = std::get_if<Inspect>(&command))
    {
        UKNC_PROFILE_SCOPE("Capture debugger inspection");
        if (inspect->page && !IsValid(*inspect->page))
        {
            return std::unexpected(Error::invalid_page);
        }
        Inspection inspection{
            .generation = inspect->generation,
            .registers = {ReadRegisters(debugger, Processor::cpu), ReadRegisters(debugger, Processor::ppu)},
        };
        if (inspect->page)
        {
            inspection.page = ReadPage(debugger, *inspect->page);
        }
        return inspection;
    }

    const auto& step = std::get<Step>(command);
    if (!IsProcessor(step.selected))
    {
        return std::unexpected(Error::invalid_step);
    }
    switch (step.mode)
    {
    case StepMode::single:
        debugger.Step();
        return StepResult::stepped;
    case StepMode::over:
        return debugger.StepOver(step.selected) ? StepResult::resume : StepResult::stepped;
    }
    return std::unexpected(Error::invalid_step);
}

Inspect InspectionCache::Request(std::optional<ReadMemoryPage> page) const
{
    return {.generation = generation_, .page = page};
}

bool InspectionCache::Publish(Inspection inspection)
{
    if (inspection.generation != generation_ || latest_ == inspection)
    {
        return false;
    }
    latest_ = std::move(inspection);
    return true;
}

void InspectionCache::Invalidate()
{
    ++generation_;
    latest_.reset();
}
}
