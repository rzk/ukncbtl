/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "PreviewConsole.h"
#include "DebuggerCommands.h"
#include "util/Profiler.h"
#include "emubase/Processor.h"
#include <algorithm>
#include <format>
#include <fstream>
#include <sstream>
#include <utility>
#include <vector>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <ios>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace
{
constexpr std::size_t maxLogBytes = 65536, maxCommands = 32;
using preview_debugger::ParseAddress;
using preview_debugger::ParseWord;
using preview_console::Action;

std::vector<std::string> Tokens(std::string_view input)
{
    std::string normalized;
    for (const char CH : input)
    {
        normalized.push_back(CH == '=' ? ' ' : CH);
    }
    std::istringstream stream(normalized);
    std::vector<std::string> result;
    for (std::string token; stream >> token;)
    {
        result.push_back(std::move(token));
    }
    if (!result.empty())
    {
        auto& first = result[0];
        std::size_t prefix = 0;
        if (first.size() > 2 && (first.starts_with("bc") || first.starts_with("fc")) &&
            first[2] >= '0' && first[2] <= '9')
        {
            prefix = 2;
        }
        else if (first.size() > 1 && (first[0] == 'b' || first[0] == 'd' || first[0] == 'D' || first[0] == 'm' || first[0] == 'g' || first[0] == 'u' || first[0] == 't') &&
                 first[1] >= '0' && first[1] <= '9')
        {
            prefix = 1;
        }
        if (prefix != 0U)
        {
            auto tail = first.substr(prefix);
            first.resize(prefix);
            result.insert(result.begin() + 1, std::move(tail));
        }
    }
    return result;
}
}

void preview_console::Console::Append(std::string_view text)
{
    log_.append(text);
    while (log_.size() > maxLogBytes)
    {
        const auto NEWLINE = log_.find('\n');
        if (NEWLINE == std::string::npos)
        {
            auto cut = log_.size() - maxLogBytes;
            while (cut < log_.size() && (static_cast<unsigned char>(log_[cut]) & 0xc0) == 0x80)
            {
                ++cut;
            }
            log_.erase(0, cut);
            break;
        }
        log_.erase(0, NEWLINE + 1);
    }
}

std::string_view preview_console::Console::Navigate(int direction)
{
    if (direction < 0 && navigation_ + 1 < static_cast<int>(commands_.size()))
    {
        ++navigation_;
    }
    else if (direction > 0 && navigation_ >= 0)
    {
        --navigation_;
    }
    return navigation_ < 0 ? std::string_view{} : std::string_view(commands_[commands_.size() - 1 - navigation_]);
}

bool preview_console::Console::Save(const std::filesystem::path& path) const
{
    UKNC_PROFILE_SCOPE("Save debugger console");
    if (path.empty())
    {
        return false;
    }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file)
    {
        return false;
    }
    file.write(log_.data(), static_cast<std::streamsize>(log_.size()));
    file.flush();
    const bool WRITTEN = static_cast<bool>(file);
    file.close();
    return WRITTEN && static_cast<bool>(file);
}

std::optional<preview_console::MemoryRange> preview_console::Console::TakeMemoryRange()
{
    return std::exchange(memoryRange_, std::nullopt);
}

std::optional<std::uint16_t> preview_console::Console::TakeTraceMask()
{
    return std::exchange(traceMask_, std::nullopt);
}

preview_console::Action preview_console::Console::Submit(std::string_view command,
    preview_debugger::Session& debugger, preview_debugger::Processor& processor, bool running)
{
    memoryRange_.reset();
    traceMask_.reset();
    if (command.size() > 4096) { Append("Command is too long.\n"); return Action::none; }
    const auto TOKENS = Tokens(command);
    if (TOKENS.empty())
    {
        return Action::none;
    }
    std::erase(commands_, std::string(command));
    commands_.emplace_back(command);
    if (commands_.size() > maxCommands)
    {
        commands_.erase(commands_.begin());
    }
    navigation_ = -1;
    Append(std::format("> {}\n", command));
    const auto& op = TOKENS[0];
    const auto SAY = [&](std::string_view message) { Append(message); Append("\n"); };
    const auto FAIL = [&] { SAY("Invalid command or octal argument. Enter h for help."); return Action::none; };
    const auto PAUSED = [&] { if (running) { SAY("Pause the machine first."); return false; } return true; };
    auto& cpu = debugger.GetProcessor(processor);
    if ((op == "h" || op == "help") && TOKENS.size() == 1)
    {
        SAY("p: CPU/PPU  r: registers  r0 [value] / rps [value]: register\n"
            "m [address [value]]: memory  mr0..mr7: memory at register\n"
            "d [address]: disassemble  D [address]: short disassembly\n"
            "b [address]: list/add breakpoint  bc [address]: clear breakpoint(s)\n"
            "s: step  so: step over  g [address]: run/run to  pause: pause  c: clear log\n"
            "u [start end]: save memory  udl: save display list\n"
            "t [mask]: start/stop trace or set octal mask  tc: clear trace\n"
            "Trace masks: floppy 100, PPU 200, CPU 400, PPU interrupt 1000, CPU interrupt 2000\n"
            "fc high low: convert two octal FIS floating-point words");
    }
    else if (op == "c" && TOKENS.size() == 1)
    {
        log_.clear();
    }
    else if (op == "tc" && TOKENS.size() == 1)
    { SAY(debugger.ClearTrace() ? "Trace cleared." : "Trace is not active or could not be cleared."); }
    else if (op == "t" && TOKENS.size() <= 2)
    {
        if (TOKENS.size() == 1 && (debugger.TracePath() != nullptr))
        { debugger.StopTrace(); SAY("Trace stopped."); }
        else
        {
            auto mask = TOKENS.size() == 1 ? std::optional<std::uint16_t>{preview_debugger::TraceAll} : ParseWord(TOKENS[1]);
            if (mask && *mask == 0177777)
            {
                *mask = preview_debugger::TraceAll;
            }
            if (!mask || ((*mask & ~preview_debugger::TraceAll) != 0))
            {
                return FAIL();
            }
            if (*mask == 0) { debugger.StopTrace(); SAY("Trace stopped."); }
            else if (debugger.TracePath() != nullptr)
            { (void)debugger.SetTraceMask(*mask); SAY("Trace mask updated."); }
            else
            { traceMask_ = *mask; SAY("Choose a trace file."); return Action::startTrace; }
        }
    }
    else if (op == "udl" && TOKENS.size() == 1)
    { SAY("Choose a file for the display list."); return Action::saveDisplayList; }
    else if (op == "u" && (TOKENS.size() == 1 || TOKENS.size() == 3))
    {
        const auto START = TOKENS.size() == 1 ? std::optional<std::uint16_t>{0} : ParseWord(TOKENS[1]);
        const auto END = TOKENS.size() == 1 ? std::optional<std::uint16_t>{0xffff} : ParseWord(TOKENS[2]);
        if (!START || !END || *END <= *START)
        {
            return FAIL();
        }
        memoryRange_ = MemoryRange{.start = *START, .end = *END};
        SAY("Choose a file for the memory dump.");
        return Action::saveMemory;
    }
    else if (op == "p" && TOKENS.size() == 1)
    {
        processor = processor == preview_debugger::Processor::cpu ? preview_debugger::Processor::ppu : preview_debugger::Processor::cpu;
        SAY(processor == preview_debugger::Processor::cpu ? "CPU selected." : "PPU selected.");
    }
    else if (op == "r" && TOKENS.size() == 1)
    {
        for (int index = 0; index < 8; ++index)
        {
            Append(std::format("R{}={:06o}{}", index,
                cpu.GetReg(index), index == 7 ? "\n" : "  "));
        }
        Append(std::format("PSW={:06o}  PC'={:06o}  PSW'={:06o}\n", cpu.GetPSW(), cpu.GetCPC(), cpu.GetCPSW()));
    }
    else if ((op == "rps" || (op.size() == 2 && op[0] == 'r' && op[1] >= '0' && op[1] <= '7')) && TOKENS.size() <= 2)
    {
        const int INDEX = op == "rps" ? 8 : op[1] - '0';
        if (TOKENS.size() == 1)
        {
            Append(std::format("{}={:06o}\n", op, INDEX == 8 ? cpu.GetPSW() : cpu.GetReg(INDEX)));
        }
        else
        {
            const auto VALUE = ParseWord(TOKENS[1]);
            if (!VALUE)
            {
                return FAIL();
            }
            if (!PAUSED())
            {
                return Action::none;
            }
            (void)debugger.WriteRegister(processor, INDEX, *VALUE);
            SAY("Register updated.");
        }
    }
    else if (op == "fc" && TOKENS.size() == 3)
    {
        const auto HIGH = ParseWord(TOKENS[1]);
        const auto LOW = ParseWord(TOKENS[2]);
        if (!HIGH || !LOW)
        {
            return FAIL();
        }
        const auto MANTISSA = ((static_cast<std::uint32_t>(*HIGH) << 16 | *LOW) & 0x7fffffU) | 0x800000U;
        const int EXPONENT = (*HIGH >> 7) & 0xff;
        const auto VALUE = preview_debugger::ToUtf8(Disasm_FloatToString(*HIGH, *LOW)).value_or("?");
        Append(std::format("exp: {}, mant: 0x{:x}\n{}\n", EXPONENT == 0 ? 0 : EXPONENT - 128, MANTISSA, VALUE));
    }
    else if ((op == "m" || op == "d" || op == "D" || op.starts_with("mr")) &&
             TOKENS.size() <= (op == "m" ? 3U : op.starts_with("mr") ? 1U
                                                                     : 2U))
    {
        const bool REGISTER_MEMORY = op.starts_with("mr");
        if (REGISTER_MEMORY && (op.size() != 3 || op[2] < '0' || op[2] > '7'))
        {
            return FAIL();
        }
        const auto ADDRESS = REGISTER_MEMORY ? std::optional{cpu.GetReg(op[2] - '0')} :
            TOKENS.size() >= 2 ? ParseAddress(TOKENS[1]) : std::optional{cpu.GetPC()};
        if (!ADDRESS || ((*ADDRESS & 1) != 0))
        {
            return FAIL();
        }
        if (op == "m" && TOKENS.size() == 3)
        {
            const auto VALUE = ParseWord(TOKENS[2]);
            if (!VALUE)
            {
                return FAIL();
            }
            if (!PAUSED())
            {
                return Action::none;
            }
            SAY(debugger.WriteMemory(processor, *ADDRESS, *VALUE) ? "RAM updated." : "Address is not writable RAM.");
        }
        else if (op == "m" || REGISTER_MEMORY)
        {
            for (int row = 0; row < 8; ++row)
            {
                const auto AT = static_cast<std::uint16_t>(*ADDRESS + (row * 2));
                Append(std::format("{:06o}  {:06o}\n", AT, debugger.ReadWord(processor, AT, false)));
            }
        }
        else
        {
            for (const auto& line : debugger.Disassemble(processor, *ADDRESS, 8, true))
            {
                if (!line.blockComment.empty())
                {
                    Append(line.blockComment);
                    Append("\n");
                }
                const auto MNEMONIC = preview_debugger::ToUtf8(line.instruction.mnemonic).value_or("?");
                const auto ARGUMENT = preview_debugger::ToUtf8(line.instruction.argument).value_or("?");
                if (op == "D")
                {
                    Append(std::format("{:06o}  {} {}\n", line.address, MNEMONIC, ARGUMENT));
                }
                else
                {
                    Append(std::format("{:06o}  {:06o}  {} {} {}\n", line.address, line.word, MNEMONIC, ARGUMENT, line.comment));
                }
            }
        }
    }
    else if ((op == "b" || op == "bc") && TOKENS.size() <= 2)
    {
        auto& points = debugger.Breakpoints(processor);
        if (TOKENS.size() == 1 && op == "b")
        {
            if (points.Addresses().empty())
            {
                SAY("No breakpoints.");
            }
            for (const auto ADDRESS : points.Addresses())
            {
                Append(std::format("{:06o}\n", ADDRESS));
            }
        }
        else
        {
            if (!PAUSED())
            {
                return Action::none;
            }
            if (TOKENS.size() == 1) { points.Clear(); SAY("Breakpoints cleared."); }
            else
            {
                const auto ADDRESS = ParseAddress(TOKENS[1]);
                if (!ADDRESS)
                {
                    return FAIL();
                }
                const bool CHANGED = op == "b" ? points.Add(*ADDRESS) : points.Remove(*ADDRESS);
                SAY(CHANGED ? "Breakpoint updated." : "Breakpoint could not be updated.");
            }
        }
    }
    else if ((op == "s" || op == "so") && TOKENS.size() == 1)
    {
        if (!PAUSED())
        {
            return Action::none;
        }
        using namespace debugger_commands;
        const auto result = Execute(debugger, Step{processor, op == "so" ? StepMode::over : StepMode::single});
        if (!result)
        {
            return FAIL();
        }
        if (std::get<StepResult>(*result) == StepResult::resume)
        {
            SAY("Running to next instruction.");
            return Action::run;
        }
        SAY("Stepped both processors.");
    }
    else if (op == "g" && TOKENS.size() <= 2)
    {
        if (!PAUSED())
        {
            return Action::none;
        }
        if (TOKENS.size() == 2)
        {
            const auto ADDRESS = ParseAddress(TOKENS[1]);
            if (!ADDRESS || !debugger.RunTo(processor, *ADDRESS))
            {
                return FAIL();
            }
        }
        SAY("Running."); return Action::run;
    }
    else if (op == "pause" && TOKENS.size() == 1)
    { if (running) { SAY("Paused."); return Action::pause; } SAY("Already paused."); }
    else
    {
        return FAIL();
    }
    return Action::none;
}
