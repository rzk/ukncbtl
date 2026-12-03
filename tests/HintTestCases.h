/*  This file is part of UKNCBTL.
    UKNCBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    UKNCBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
UKNCBTL. If not, see <http://www.gnu.org/licenses/>. */

#ifndef UKNCBTL_TESTS_HINTTESTCASES_H_INCLUDED
#define UKNCBTL_TESTS_HINTTESTCASES_H_INCLUDED

#include "TestHelpers.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <cwchar>
#include <span>

namespace hint_tests
{
// Expected text follows the processor's operand and interrupt behavior.
// Each test loads the instruction into RAM and starts with its PC at PROG.
constexpr uint16_t PROG = 01000;
constexpr uint16_t STACK = 0400;

struct MemWord
{
    uint16_t addr;      // 0 ends the list
    uint16_t value;
};

inline constexpr std::size_t MAX_MEM = 4;

inline constexpr std::array<MemWord, MAX_MEM> NO_MEM_ARRAY{};

struct HintCase
{
    const wchar_t* name;
    uint16_t words[3];  // the instruction and the two words after it
    uint16_t regs[7];   // R0..R5, SP
    MemWord mem[MAX_MEM];
    uint16_t psw;       // PSW before the instruction, 0400 = HALT mode, otherwise the flags TF_*
    uint16_t cpc;       // CPC and CPSW, for the HALT mode commands
    uint16_t cpsw;
    int lines;          // the expected number of hint lines
    const wchar_t* line1;
    const wchar_t* line2;
    const wchar_t* line3;  // the third line; omitted = empty
};

struct JumpHintCase
{
    const wchar_t* name;
    uint16_t words[2];
    uint16_t regs[7];
    MemWord mem[MAX_MEM];
    uint16_t psw;
    const wchar_t* text;  // the expected hint, empty = no hint
    bool predict;       // the expected jump prediction
};

// Registers, memory, then the program counter and the PSW, the way the processor would have them
inline void Prepare(TestBoard& tb, std::span<const uint16_t> words, std::span<const uint16_t, 7> regs,
                    std::span<const MemWord, MAX_MEM> mem, uint16_t psw, uint16_t cpc, uint16_t cpsw)
{
    std::array<uint16_t, 8> allRegs{};
    std::ranges::copy(regs, allRegs.begin());
    tb.SetRegs(allRegs.data());
    tb.LoadProgram(PROG, words.data(), words.size());
    for (const auto& word : mem)
    {
        if (word.addr == 0)
        {
            break;
        }
        tb.SetWord(word.addr, word.value);
    }
    tb.CPU()->SetPSW(psw);
    tb.CPU()->SetCPC(cpc);
    tb.CPU()->SetCPSW(cpsw);
}

// Compare the hint with the expected lines; a null expected line is the empty line
inline void CompareHint(const DisasmHint& hint, const wchar_t* name, uint16_t opcode, int lines,
                 const wchar_t* line1, const wchar_t* line2, const wchar_t* line3)
{
    const std::array expected{line1, line2, line3};
    std::array<wchar_t, 100> msg{};
    std::swprintf(msg.data(), msg.size(), L"%ls, opcode %06o: lines", name, static_cast<unsigned int>(opcode));
    ASSERT_EQ(lines, hint.count) << msg.data();
    for (int i = 0; i < 3; i++)
    {
        std::swprintf(msg.data(), msg.size(), L"%ls, opcode %06o: line %d", name, static_cast<unsigned int>(opcode), i + 1);
        ASSERT_STREQ(expected[i] != nullptr ? expected[i] : L"", hint.lines[i].c_str()) << msg.data();
    }
}

inline void CheckHint(const HintCase& c)
{
    TestBoard tb;
    Prepare(tb, c.words, c.regs, c.mem, c.psw, c.cpc, c.cpsw);

    const auto hint = Disasm_GetHint(c.words, *tb.CPU(), *tb.CPU()->GetMemoryControllerConst());
    CompareHint(hint, c.name, c.words[0], c.lines, c.line1, c.line2, c.line3);
}
inline void CheckHints(std::span<const HintCase> cases)
{
    for (const auto& testCase : cases)
    {
        CheckHint(testCase);
    }
}

inline void CheckJumpHint(const JumpHintCase& c)
{
    TestBoard tb;
    Prepare(tb, c.words, c.regs, c.mem, c.psw, 0, 0);

    const auto hint = Disasm_GetJumpConditionHint(c.words, *tb.CPU(), *tb.CPU()->GetMemoryControllerConst());

    std::array<wchar_t, 100> msg{};
    std::swprintf(msg.data(), msg.size(), L"%ls, opcode %06o: text", c.name, static_cast<unsigned int>(c.words[0]));
    ASSERT_STREQ(c.text, hint.text.c_str()) << msg.data();
    std::swprintf(msg.data(), msg.size(), L"%ls, opcode %06o: prediction", c.name, static_cast<unsigned int>(c.words[0]));
    ASSERT_EQ(c.predict, hint.predict) << msg.data();
}

inline void CheckJumpHints(std::span<const JumpHintCase> cases)
{
    for (const auto& testCase : cases)
    {
        CheckJumpHint(testCase);
    }
}

// The cases of Disasm_GetHint: up to three lines
struct HintCase3
{
    const wchar_t* name;
    uint16_t words[3];
    uint16_t regs[7];
    MemWord mem[MAX_MEM];
    uint16_t psw;
    int lines;
    const wchar_t* line1;
    const wchar_t* line2;
    const wchar_t* line3;
};

inline void CheckHint3(const HintCase3& c)
{
    TestBoard tb;
    Prepare(tb, c.words, c.regs, c.mem, c.psw, 0, 0);

    const auto hint = Disasm_GetHint(c.words, *tb.CPU(), *tb.CPU()->GetMemoryControllerConst());
    CompareHint(hint, c.name, c.words[0], c.lines, c.line1, c.line2, c.line3);
}
inline void CheckHints3(std::span<const HintCase3> cases)
{
    for (const auto& testCase : cases)
    {
        CheckHint3(testCase);
    }
}
}

#endif // UKNCBTL_TESTS_HINTTESTCASES_H_INCLUDED
