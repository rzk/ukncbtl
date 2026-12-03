/*  This file is part of UKNCBTL.
    UKNCBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    UKNCBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
UKNCBTL. If not, see <http://www.gnu.org/licenses/>. */

#include "HintTestCases.h"
#include <cstddef>
#include <cstdint>
#include <cwchar>
#include <iterator>

namespace hint_tests
{
TEST(HintTests, Hint_CallAndJmpDestinations)
{
    // CALL is JSR PC,dst. The jump hint does not cover it (its range stops at JSR SP), so the instruction hint
    // shows the destination, except for the relative and the absolute addressing, which have the arrow.
    static const HintCase CASES[] =
        {
            {.name = L"CALL (R1)", .words = {0004711}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"R1=000200", .line2 = L""},
            {.name = L"JMP (R1)+", .words = {0000121}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"R1=000200", .line2 = L""},
            {.name = L"JMP -(R1)", .words = {0000141}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0176, .value = 0111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200", .line2 = L"R1-2=000176"},
            {.name = L"JMP 4(R1)", .words = {0000161, 4}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0204, .value = 0111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200", .line2 = L"R1+4=000204"},
            {.name = L"CALL @(R1)+", .words = {0004731}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0300}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200", .line2 = L"(R1)=000300"},
            {.name = L"JMP @(R1)+", .words = {0000131}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0300}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200", .line2 = L"(R1)=000300"},
            // the pointer is the jump target; the word at the target is the next instruction, no third line
            {.name = L"JMP @2(R0)", .words = {0000170, 2}, .regs = {0200, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0202, .value = 0300}, {.addr = 0300, .value = 0222}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 3, .line1 = L"R0=000200", .line2 = L"R0+2=000202", .line3 = L"(000202)=000300"},
            {.name = L"JMP @-(R0)", .words = {0000150}, .regs = {0200, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0176, .value = 0300}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 3, .line1 = L"R0=000200", .line2 = L"R0-2=000176", .line3 = L"(000176)=000300"},
            {.name = L"CALL @#200", .words = {0004737, 0200}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 0, .line1 = L"", .line2 = L""},
            {.name = L"CALL 10(PC)", .words = {0004767, 010}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 0, .line1 = L"", .line2 = L""},
    };
    CheckHints(CASES);
}

TEST(HintTests, Hint_HaltModeCommands)
{
    // The cases use the HALT mode, where the commands work
    static const HintCase CASES[] =
        {
            // MFUS reads (R5), MTUS overwrites (R5-2), both in the USER mode map; RAM here, the values are put there
            {.name = L"MFUS", .words = {0000021}, .regs = {045, 0, 0, 0, 0, 0124, STACK}, .mem = {{.addr = 0124, .value = 07777}}, .psw = 0400, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R5=000124, R0=000045", .line2 = L"(R5)=007777"},
            {.name = L"MTUS", .words = {0000031}, .regs = {045, 0, 0, 0, 0, 0124, STACK}, .mem = {{.addr = 0122, .value = 05252}}, .psw = 0400, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R0=000045, R5=000124", .line2 = L"(R5-2)=005252"},
            {.name = L"RCPC", .words = {0000022}, .regs = {045, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0400, .cpc = 01234, .cpsw = 0, .lines = 1, .line1 = L"PC'=001234, R0=000045", .line2 = L""},
            {.name = L"RCPS", .words = {0000024}, .regs = {045, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0400, .cpc = 0, .cpsw = 0340, .lines = 1, .line1 = L"PS'=000340, R0=000045", .line2 = L""},
            {.name = L"RUN", .words = {0000010}, .regs = {045, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0400, .cpc = 01234, .cpsw = 0340, .lines = 1, .line1 = L"PC'=001234, PS'=000340", .line2 = L""},
            {.name = L"STEP", .words = {0000014}, .regs = {045, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0400, .cpc = 01234, .cpsw = 0340, .lines = 1, .line1 = L"PC'=001234, PS'=000340", .line2 = L""},
            {.name = L"WCPC", .words = {0000032}, .regs = {045, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0400, .cpc = 01234, .cpsw = 0340, .lines = 1, .line1 = L"R0=000045, PC'=001234", .line2 = L""},
            {.name = L"WCPS", .words = {0000034}, .regs = {045, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0400, .cpc = 01234, .cpsw = 0340, .lines = 1, .line1 = L"R0=000045, PS'=000340", .line2 = L""},
    };
    CheckHints(CASES);
}

TEST(HintTests, Hint_HaltModeCommandsInUserModeShowTheMode)
{
    // In USER mode every command 000010..000037 traps as a reserved instruction: the hint is the mode only
    for (uint16_t instr = 0000010; instr <= 0000037; instr++)
    {
        const HintCase CASES[] =
            {
                {.name = L"HALT-mode command", .words = {instr}, .regs = {045, 0, 0, 0, 0, 0123, STACK}, .mem = {}, .psw = 0, .cpc = 01234, .cpsw = 0340, .lines = 1, .line1 = L"USER mode", .line2 = L""},
        };
        CheckHint(CASES[0]);
    }
}

TEST(HintTests, Hint_Jsr)
{
    // JSR shows the link register, and the destination except the relative and the absolute addressing
    // (they have the arrow); CALL (JSR PC) has no link register to show
    static const HintCase3 CASES[] =
        {
            {.name = L"JSR R5,(R1)", .words = {0004511}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0111}}, .psw = 0, .lines = 1, .line1 = L"R5=000010, R1=000200", .line2 = L"", .line3 = L""},
            {.name = L"JSR R5,@(R1)+", .words = {0004531}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0300, .value = 0222}}, .psw = 0, .lines = 2, .line1 = L"R5=000010, R1=000200", .line2 = L"           (R1)=000300", .line3 = L""},
            {.name = L"JSR R5,@4(R1)", .words = {0004571, 4}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0204, .value = 0300}}, .psw = 0, .lines = 3, .line1 = L"R5=000010, R1=000200", .line2 = L"           R1+4=000204", .line3 = L"           (000204)=000300"},
            {.name = L"JSR R3,@#200", .words = {0004337, 0200}, .regs = {0, 0, 0, 3, 0, 0, STACK}, .mem = {}, .psw = 0, .lines = 1, .line1 = L"R3=000003", .line2 = L"", .line3 = L""},
            {.name = L"JSR R5,10(PC)", .words = {0004567, 010}, .regs = {0, 0, 0, 0, 0, 010, STACK}, .mem = {}, .psw = 0, .lines = 1, .line1 = L"R5=000010", .line2 = L"", .line3 = L""},
            {.name = L"JSR SP,(R1)", .words = {0004611}, .regs = {0, 0200, 0, 0, 0, 0, 0400}, .mem = {{.addr = 0200, .value = 0111}}, .psw = 0, .lines = 1, .line1 = L"SP=000400, R1=000200", .line2 = L"", .line3 = L""},
            {.name = L"CALL (R1)", .words = {0004711}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0111}}, .psw = 0, .lines = 1, .line1 = L"R1=000200", .line2 = L"", .line3 = L""},
            {.name = L"CALL @#200", .words = {0004737, 0200}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .lines = 0, .line1 = L"", .line2 = L"", .line3 = L""},
    };
    CheckHints3(CASES);
}

TEST(HintTests, Hint_JumpDestinationsAllModes)
{
    // JMP, CALL (JSR PC) and JSR R5: every addressing mode of the destination, on R1 and on PC.
    // The word at the target is the next instruction and is never shown; an address calculated from a register
    // is "expression=address", a deferred mode adds the pointer; the relative and the absolute modes have the arrow.
    // R1 = 0200, R5 = 010; 0200 = 0300 (a pointer), 0176 = 0301, 0204 = 0302, 01014 = 0300 (a PC-relative pointer)
    static const HintCase3 CASES[] =
        {
            {.name = L"JMP R1", .words = {0101}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 1, .line1 = L"R1=000200", .line2 = L"", .line3 = L""},
            {.name = L"JMP (R1)", .words = {0111}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 1, .line1 = L"R1=000200", .line2 = L"", .line3 = L""},
            {.name = L"JMP (R1)+", .words = {0121}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 1, .line1 = L"R1=000200", .line2 = L"", .line3 = L""},
            {.name = L"JMP @(R1)+", .words = {0131}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 2, .line1 = L"R1=000200", .line2 = L"(R1)=000300", .line3 = L""},
            {.name = L"JMP -(R1)", .words = {0141}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 2, .line1 = L"R1=000200", .line2 = L"R1-2=000176", .line3 = L""},
            {.name = L"JMP @-(R1)", .words = {0151}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 3, .line1 = L"R1=000200", .line2 = L"R1-2=000176", .line3 = L"(000176)=000301"},
            {.name = L"JMP 4(R1)", .words = {0161, 04}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 2, .line1 = L"R1=000200", .line2 = L"R1+4=000204", .line3 = L""},
            {.name = L"JMP @4(R1)", .words = {0171, 04}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 3, .line1 = L"R1=000200", .line2 = L"R1+4=000204", .line3 = L"(000204)=000302"},
            {.name = L"JMP #300", .words = {0127, 0300}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 0, .line1 = L"", .line2 = L"", .line3 = L""},
            {.name = L"JMP @#200", .words = {0137, 0200}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 0, .line1 = L"", .line2 = L"", .line3 = L""},
            {.name = L"JMP (PC)", .words = {0117}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 0, .line1 = L"", .line2 = L"", .line3 = L""},
            {.name = L"JMP -(PC)", .words = {0147}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 0, .line1 = L"", .line2 = L"", .line3 = L""},
            {.name = L"JMP @-(PC)", .words = {0157}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 0, .line1 = L"", .line2 = L"", .line3 = L""},
            {.name = L"JMP 10(PC)", .words = {0167, 010}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 0, .line1 = L"", .line2 = L"", .line3 = L""},
            {.name = L"JMP @10(PC)", .words = {0177, 010}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 1, .line1 = L"(001014)=000300", .line2 = L"", .line3 = L""},
            {.name = L"CALL R1", .words = {04701}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 1, .line1 = L"R1=000200", .line2 = L"", .line3 = L""},
            {.name = L"CALL (R1)", .words = {04711}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 1, .line1 = L"R1=000200", .line2 = L"", .line3 = L""},
            {.name = L"CALL (R1)+", .words = {04721}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 1, .line1 = L"R1=000200", .line2 = L"", .line3 = L""},
            {.name = L"CALL @(R1)+", .words = {04731}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 2, .line1 = L"R1=000200", .line2 = L"(R1)=000300", .line3 = L""},
            {.name = L"CALL -(R1)", .words = {04741}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 2, .line1 = L"R1=000200", .line2 = L"R1-2=000176", .line3 = L""},
            {.name = L"CALL @-(R1)", .words = {04751}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 3, .line1 = L"R1=000200", .line2 = L"R1-2=000176", .line3 = L"(000176)=000301"},
            {.name = L"CALL 4(R1)", .words = {04761, 04}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 2, .line1 = L"R1=000200", .line2 = L"R1+4=000204", .line3 = L""},
            {.name = L"CALL @4(R1)", .words = {04771, 04}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 3, .line1 = L"R1=000200", .line2 = L"R1+4=000204", .line3 = L"(000204)=000302"},
            {.name = L"CALL #300", .words = {04727, 0300}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 0, .line1 = L"", .line2 = L"", .line3 = L""},
            {.name = L"CALL @#200", .words = {04737, 0200}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 0, .line1 = L"", .line2 = L"", .line3 = L""},
            {.name = L"CALL (PC)", .words = {04717}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 0, .line1 = L"", .line2 = L"", .line3 = L""},
            {.name = L"CALL -(PC)", .words = {04747}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 0, .line1 = L"", .line2 = L"", .line3 = L""},
            {.name = L"CALL @-(PC)", .words = {04757}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 0, .line1 = L"", .line2 = L"", .line3 = L""},
            {.name = L"CALL 10(PC)", .words = {04767, 010}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 0, .line1 = L"", .line2 = L"", .line3 = L""},
            {.name = L"CALL @10(PC)", .words = {04777, 010}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 1, .line1 = L"(001014)=000300", .line2 = L"", .line3 = L""},
            {.name = L"JSR R5,R1", .words = {04501}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 1, .line1 = L"R5=000010, R1=000200", .line2 = L"", .line3 = L""},
            {.name = L"JSR R5,(R1)", .words = {04511}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 1, .line1 = L"R5=000010, R1=000200", .line2 = L"", .line3 = L""},
            {.name = L"JSR R5,(R1)+", .words = {04521}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 1, .line1 = L"R5=000010, R1=000200", .line2 = L"", .line3 = L""},
            {.name = L"JSR R5,@(R1)+", .words = {04531}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 2, .line1 = L"R5=000010, R1=000200", .line2 = L"           (R1)=000300", .line3 = L""},
            {.name = L"JSR R5,-(R1)", .words = {04541}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 2, .line1 = L"R5=000010, R1=000200", .line2 = L"           R1-2=000176", .line3 = L""},
            {.name = L"JSR R5,@-(R1)", .words = {04551}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 3, .line1 = L"R5=000010, R1=000200", .line2 = L"           R1-2=000176", .line3 = L"           (000176)=000301"},
            {.name = L"JSR R5,4(R1)", .words = {04561, 04}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 2, .line1 = L"R5=000010, R1=000200", .line2 = L"           R1+4=000204", .line3 = L""},
            {.name = L"JSR R5,@4(R1)", .words = {04571, 04}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 3, .line1 = L"R5=000010, R1=000200", .line2 = L"           R1+4=000204", .line3 = L"           (000204)=000302"},
            {.name = L"JSR R5,#300", .words = {04527, 0300}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 1, .line1 = L"R5=000010", .line2 = L"", .line3 = L""},
            {.name = L"JSR R5,@#200", .words = {04537, 0200}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 1, .line1 = L"R5=000010", .line2 = L"", .line3 = L""},
            {.name = L"JSR R5,(PC)", .words = {04517}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 1, .line1 = L"R5=000010", .line2 = L"", .line3 = L""},
            {.name = L"JSR R5,-(PC)", .words = {04547}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 1, .line1 = L"R5=000010", .line2 = L"", .line3 = L""},
            {.name = L"JSR R5,@-(PC)", .words = {04557}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 1, .line1 = L"R5=000010", .line2 = L"", .line3 = L""},
            {.name = L"JSR R5,10(PC)", .words = {04567, 010}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 1, .line1 = L"R5=000010", .line2 = L"", .line3 = L""},
            {.name = L"JSR R5,@10(PC)", .words = {04577, 010}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0176, .value = 0301}, {.addr = 0204, .value = 0302}, {.addr = 01014, .value = 0300}}, .psw = 0, .lines = 1, .line1 = L"R5=000010, (001014)=000300", .line2 = L"", .line3 = L""},
    };
    CheckHints3(CASES);
}

TEST(HintTests, Hint_ReturnsAndTrapsHaveTheNewPsw)
{
    // RTI and RTT pop the PC and the PSW; a trap takes the new PC and PSW from its vector, in USER mode
    static const HintCase3 CASES[] =
        {
            {.name = L"RTI", .words = {0000002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = STACK, .value = 01234}, {.addr = STACK + 2, .value = 0340}}, .psw = 0, .lines = 2, .line1 = L"(SP)=001234", .line2 = L"(SP+2)=000340", .line3 = L""},
            {.name = L"RTT", .words = {0000006}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = STACK, .value = 01234}, {.addr = STACK + 2, .value = 0340}}, .psw = 0, .lines = 2, .line1 = L"(SP)=001234", .line2 = L"(SP+2)=000340", .line3 = L""},
            {.name = L"BPT", .words = {0000003}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = 014, .value = 0300}, {.addr = 016, .value = 0340}}, .psw = 0, .lines = 2, .line1 = L"(000014)=000300", .line2 = L"(000016)=000340", .line3 = L""},
            {.name = L"IOT", .words = {0000004}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = 020, .value = 0301}, {.addr = 022, .value = 0341}}, .psw = 0, .lines = 2, .line1 = L"(000020)=000301", .line2 = L"(000022)=000341", .line3 = L""},
            {.name = L"EMT 5", .words = {0104005}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = 030, .value = 0302}, {.addr = 032, .value = 0342}}, .psw = 0, .lines = 2, .line1 = L"(000030)=000302", .line2 = L"(000032)=000342", .line3 = L""},
            {.name = L"TRAP 5", .words = {0104405}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = 034, .value = 0303}, {.addr = 036, .value = 0343}}, .psw = 0, .lines = 2, .line1 = L"(000034)=000303", .line2 = L"(000036)=000343", .line3 = L""},
            // RETURN and RTS have one line
            {.name = L"RETURN", .words = {0000207}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = STACK, .value = 01234}}, .psw = 0, .lines = 1, .line1 = L"(SP)=001234", .line2 = L"", .line3 = L""},
    };
    CheckHints3(CASES);
}

TEST(HintTests, Hint_GetHint_JumpInstructionsHaveTheJumpFlag)
{
    // isJump is set for every jump and return, also when the hint is empty or comes from the instruction hint
    static const uint16_t JUMPS[] =
    {
        0000402, 0001002, 0003402, 0100002, 0103402,   // BR, BNE, BLE, BPL, BLO
        0077102,                                        // SOB
        0000111, 0000137, 0000167,                      // JMP (R1), JMP @#, JMP X(PC)
        0004511, 0004711, 0004737,                      // JSR R5,(R1), CALL (R1), CALL @#
        0000207, 0000205, 0000002, 0000006,             // RETURN, RTS R5, RTI, RTT
        0000003, 0000004, 0104005, 0104405,             // BPT, IOT, EMT, TRAP
    };
    static const uint16_t OTHERS[] =
    {
        0010102, 0005001, 0006403, 0000240, 0000001, 0000000, 0000005, 0070112,  // MOV, CLR, MARK, NOP, WAIT, HALT, RESET, MUL
    };
    for (int kind = 0; kind < 2; kind++)
    {
        const uint16_t* list = kind == 0 ? JUMPS : OTHERS;
        size_t count = kind == 0 ? sizeof(JUMPS) / sizeof(JUMPS[0]) : sizeof(OTHERS) / sizeof(OTHERS[0]);
        for (size_t i = 0; i < count; i++)
        {
            TestBoard tb;
            const uint16_t WORDS[3] = { list[i], 0, 0 };
            const uint16_t REGS[7] = { 0, 0200, 0, 0, 0, 010, STACK };
            Prepare(tb, WORDS, REGS, NO_MEM_ARRAY, 0, 0, 0);
            const auto HINT = Disasm_GetHint(WORDS, *tb.CPU(), *tb.CPU()->GetMemoryControllerConst());
            wchar_t msg[40];
            std::swprintf(msg, std::size(msg), L"opcode %06o", static_cast<unsigned int>(list[i]));
            ASSERT_EQ(kind == 0, HINT.isJump) << msg;
        }
    }
}
// The third line: the operand of a deferred addressing mode

TEST(HintTests, Hint_GetHint_JumpFlagAndPrediction)
{
    // Disasm_GetHint gives the jump hint if the instruction has one, the instruction hint otherwise
    {
        TestBoard tb;
        const uint16_t WORDS[3] = { 0001002, 0, 0 };  // BNE
        const uint16_t REGS[7] = { 0, 0, 0, 0, 0, 0, STACK };
        Prepare(tb, WORDS, REGS, NO_MEM_ARRAY, TF_Z, 0, 0);
        const auto HINT = Disasm_GetHint(WORDS, *tb.CPU(), *tb.CPU()->GetMemoryControllerConst());
        ASSERT_EQ(1, HINT.count) << L"BNE: lines";
        ASSERT_TRUE(HINT.isJump) << L"BNE: isJump";
        ASSERT_FALSE(HINT.jumpPredict) << L"BNE with Z set: the jump is not taken";
        ASSERT_STREQ(L"Z=1", HINT.lines[0].c_str()) << L"BNE: text";
    }
    {
        TestBoard tb;
        const uint16_t WORDS[3] = { 0010102, 0, 0 };  // MOV R1,R2
        const uint16_t REGS[7] = { 0, 1, 2, 0, 0, 0, STACK };
        Prepare(tb, WORDS, REGS, NO_MEM_ARRAY, 0, 0, 0);
        const auto HINT = Disasm_GetHint(WORDS, *tb.CPU(), *tb.CPU()->GetMemoryControllerConst());
        ASSERT_EQ(1, HINT.count) << L"MOV: lines";
        ASSERT_FALSE(HINT.isJump) << L"MOV: isJump";
        ASSERT_STREQ(L"R1=000001, R2=000002", HINT.lines[0].c_str()) << L"MOV: text";
        ASSERT_STREQ(L"", HINT.lines[1].c_str()) << L"MOV: the unused line is empty";
    }
    {
        TestBoard tb;
        const uint16_t WORDS[3] = { 0000240, 0, 0 };  // NOP
        const uint16_t REGS[7] = { 0, 0, 0, 0, 0, 0, STACK };
        Prepare(tb, WORDS, REGS, NO_MEM_ARRAY, 0, 0, 0);
        const auto HINT = Disasm_GetHint(WORDS, *tb.CPU(), *tb.CPU()->GetMemoryControllerConst());
        ASSERT_EQ(0, HINT.count) << L"NOP: no hint";
    }
}

// The jump hints

TEST(HintTests, Hint_Jump_NoHint)
{
    static const JumpHintCase CASES[] =
        {
            {.name = L"MOV R1,R2", .words = {0010102}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"", .predict = true},
            {.name = L"BR", .words = {0000402}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"", .predict = true}, // always jumps
            {.name = L"JMP (R1)", .words = {0000111}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"", .predict = true},
    };
    CheckJumpHints(CASES);
}

TEST(HintTests, Hint_Jump_ConditionalBranches)
{
    // The text shows the flags the condition uses, the prediction follows the condition
    static const JumpHintCase CASES[] =
        {
            {.name = L"BNE, Z=0", .words = {0001002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"Z=0", .predict = true},
            {.name = L"BNE, Z=1", .words = {0001002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_Z, .text = L"Z=1", .predict = false},
            {.name = L"BEQ, Z=0", .words = {0001402}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"Z=0", .predict = false},
            {.name = L"BEQ, Z=1", .words = {0001402}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_Z, .text = L"Z=1", .predict = true},

            {.name = L"BGE, N=0 V=0", .words = {0002002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"N=0, V=0", .predict = true},
            {.name = L"BGE, N=1 V=0", .words = {0002002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_N, .text = L"N=1, V=0", .predict = false},
            {.name = L"BGE, N=1 V=1", .words = {0002002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_N | TF_V, .text = L"N=1, V=1", .predict = true},
            {.name = L"BLT, N=0 V=0", .words = {0002402}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"N=0, V=0", .predict = false},
            {.name = L"BLT, N=0 V=1", .words = {0002402}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_V, .text = L"N=0, V=1", .predict = true},
            {.name = L"BLT, N=1 V=1", .words = {0002402}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_N | TF_V, .text = L"N=1, V=1", .predict = false},

            {.name = L"BGT, all 0", .words = {0003002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"N=0, V=0, Z=0", .predict = true},
            {.name = L"BGT, Z=1", .words = {0003002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_Z, .text = L"N=0, V=0, Z=1", .predict = false},
            {.name = L"BGT, N=1", .words = {0003002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_N, .text = L"N=1, V=0, Z=0", .predict = false},
            {.name = L"BLE, all 0", .words = {0003402}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"N=0, V=0, Z=0", .predict = false},
            {.name = L"BLE, Z=1", .words = {0003402}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_Z, .text = L"N=0, V=0, Z=1", .predict = true},
            {.name = L"BLE, N=1 V=1, Z=0", .words = {0003402}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_N | TF_V, .text = L"N=1, V=1, Z=0", .predict = false},

            {.name = L"BPL, N=0", .words = {0100002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"N=0", .predict = true},
            {.name = L"BPL, N=1", .words = {0100002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_N, .text = L"N=1", .predict = false},
            {.name = L"BMI, N=0", .words = {0100402}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"N=0", .predict = false},
            {.name = L"BMI, N=1", .words = {0100402}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_N, .text = L"N=1", .predict = true},

            {.name = L"BHI, C=0 Z=0", .words = {0101002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"C=0, Z=0", .predict = true},
            {.name = L"BHI, C=1 Z=0", .words = {0101002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_C, .text = L"C=1, Z=0", .predict = false},
            {.name = L"BHI, C=0 Z=1", .words = {0101002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_Z, .text = L"C=0, Z=1", .predict = false},
            {.name = L"BLOS, C=0 Z=0", .words = {0101402}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"C=0, Z=0", .predict = false},
            {.name = L"BLOS, C=1 Z=0", .words = {0101402}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_C, .text = L"C=1, Z=0", .predict = true},

            {.name = L"BVC, V=0", .words = {0102002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"V=0", .predict = true},
            {.name = L"BVC, V=1", .words = {0102002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_V, .text = L"V=1", .predict = false},
            {.name = L"BVS, V=0", .words = {0102402}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"V=0", .predict = false},
            {.name = L"BVS, V=1", .words = {0102402}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_V, .text = L"V=1", .predict = true},

            {.name = L"BCC, C=0", .words = {0103002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"C=0", .predict = true},
            {.name = L"BCC, C=1", .words = {0103002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_C, .text = L"C=1", .predict = false},
            {.name = L"BCS, C=0", .words = {0103402}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"C=0", .predict = false},
            {.name = L"BCS, C=1", .words = {0103402}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_C, .text = L"C=1", .predict = true},
    };
    CheckJumpHints(CASES);
}

TEST(HintTests, Hint_Jump_Sob)
{
    // SOB decrements the register and jumps unless the result is zero
    static const JumpHintCase CASES[] =
        {
            {.name = L"SOB R1, R1=5", .words = {0077102}, .regs = {0, 5, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"R1=000005", .predict = true},
            {.name = L"SOB R1, R1=1", .words = {0077102}, .regs = {0, 1, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"R1=000001", .predict = false},
            {.name = L"SOB R1, R1=0", .words = {0077102}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"R1=000000", .predict = true}, // 0 - 1 = 177777
            {.name = L"SOB R5, R5=2", .words = {0077502}, .regs = {0, 0, 0, 0, 0, 2, STACK}, .mem = {}, .psw = 0, .text = L"R5=000002", .predict = true},
    };
    CheckJumpHints(CASES);
}

TEST(HintTests, Hint_Jump_Subroutines)
{
    static const JumpHintCase CASES[] =
        {
            // JSR and CALL have no jump hint: the instruction hint shows the link register and the destination (Hint_Jsr)
            {.name = L"JSR R5,(R1)", .words = {0004511}, .regs = {0, 0200, 0, 0, 0, 010, STACK}, .mem = {}, .psw = 0, .text = L"", .predict = true},
            {.name = L"CALL @#200", .words = {0004737, 0200}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .text = L"", .predict = true},
            // RETURN is RTS PC: the new PC is the word at (SP); RTS Rn takes it from Rn, and then pops Rn
            {.name = L"RETURN", .words = {0000207}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = STACK, .value = 01234}}, .psw = 0, .text = L"(SP)=001234", .predict = true},
            {.name = L"RTS R5", .words = {0000205}, .regs = {0, 0, 0, 0, 0, 02000, STACK}, .mem = {{.addr = STACK, .value = 01234}}, .psw = 0, .text = L"R5=002000, (SP)=001234", .predict = true},
            {.name = L"RTI", .words = {0000002}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = STACK, .value = 01234}}, .psw = 0, .text = L"(SP)=001234", .predict = true},
            {.name = L"RTT", .words = {0000006}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = STACK, .value = 01234}}, .psw = 0, .text = L"(SP)=001234", .predict = true},
    };
    CheckJumpHints(CASES);
}

TEST(HintTests, Hint_Jump_Traps)
{
    // The hint shows the new PC taken from the vector: BPT 014, IOT 020, EMT 030, TRAP 034
    static const JumpHintCase CASES[] =
        {
            {.name = L"BPT", .words = {0000003}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = 014, .value = 0300}}, .psw = 0, .text = L"(000014)=000300", .predict = true},
            {.name = L"IOT", .words = {0000004}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = 020, .value = 0301}}, .psw = 0, .text = L"(000020)=000301", .predict = true},
            {.name = L"EMT 5", .words = {0104005}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = 030, .value = 0302}}, .psw = 0, .text = L"(000030)=000302", .predict = true},
            {.name = L"TRAP 5", .words = {0104405}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = 034, .value = 0303}}, .psw = 0, .text = L"(000034)=000303", .predict = true},
    };
    CheckJumpHints(CASES);
}

// The former known bugs of the hints, fixed in Phase 3 of docs/hints-improvements.md (1.2, 1.3, 1.4, 1.5, 1.7),
// and the one still open (1.6 the name of SP). The expected text is what the processor does.

// 1.1 (fixed in Phase 5): MARK nn: SP = PC + 2*nn, where PC is the address after MARK; PC = R5; R5 = (SP)+.
// The hint must show the new PC (R5) and the word that becomes R5, at PROG + 2 + 2 * 3 = 01010.
TEST(HintTests, Hint_MarkShowsTheWordThatBecomesR5)
{
    static const HintCase CASES[] =
        {
            {.name = L"MARK 3", .words = {0006403}, .regs = {0, 0, 0, 0, 0, 0300, STACK}, .mem = {{.addr = 01010, .value = 05252}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R5=000300", .line2 = L"(001010)=005252"},
    };
    CheckHints(CASES);
}

// 1.2: the destination is evaluated after the autoincrement / autodecrement of the source

TEST(HintTests, Hint_Jump_StackPointerIsNamedSp)
{
    // The stack pointer is named SP, as in the operand hints and in the disassembler (JSR SP is in Hint_Jsr)
    static const JumpHintCase CASES[] =
        {
            {.name = L"RTS SP", .words = {0000206}, .regs = {0, 0, 0, 0, 0, 0, 0400}, .mem = {{.addr = 0400, .value = 01234}}, .psw = 0, .text = L"SP=000400, (SP)=001234", .predict = true},
            {.name = L"SOB SP,", .words = {0077602}, .regs = {0, 0, 0, 0, 0, 0, 0400}, .mem = {}, .psw = 0, .text = L"SP=000400", .predict = true},
    };
    CheckJumpHints(CASES);
}
}
