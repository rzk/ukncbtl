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

namespace hint_tests
{
TEST(HintTests, Hint_CallAndJmpDestinations)
{
    // CALL is JSR PC,dst. The jump hint does not cover it (its range stops at JSR SP), so the instruction hint
    // shows the destination, except for the relative and the absolute addressing, which have the arrow.
    static const HintCase cases[] =
    {
        { L"CALL (R1)",     { 0004711 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0111 } }, 0, 0, 0,
            1, L"R1=000200", L"" },
        { L"JMP (R1)+",     { 0000121 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0111 } }, 0, 0, 0,
            1, L"R1=000200", L"" },
        { L"JMP -(R1)",     { 0000141 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0176, 0111 } }, 0, 0, 0,
            2, L"R1=000200", L"R1-2=000176" },
        { L"JMP 4(R1)",     { 0000161, 4 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0204, 0111 } }, 0, 0, 0,
            2, L"R1=000200", L"R1+4=000204" },
        { L"CALL @(R1)+",   { 0004731 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0300 } }, 0, 0, 0,
            2, L"R1=000200", L"(R1)=000300" },
        { L"JMP @(R1)+",    { 0000131 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0300 } }, 0, 0, 0,
            2, L"R1=000200", L"(R1)=000300" },
        // the pointer is the jump target; the word at the target is the next instruction, no third line
        { L"JMP @2(R0)",    { 0000170, 2 }, { 0200, 0, 0, 0, 0, 0, STACK }, { { 0202, 0300 }, { 0300, 0222 } }, 0, 0, 0,
            3, L"R0=000200", L"R0+2=000202", L"(000202)=000300" },
        { L"JMP @-(R0)",    { 0000150 }, { 0200, 0, 0, 0, 0, 0, STACK }, { { 0176, 0300 } }, 0, 0, 0,
            3, L"R0=000200", L"R0-2=000176", L"(000176)=000300" },
        { L"CALL @#200",    { 0004737, 0200 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0, 0, 0, 0, L"", L"" },
        { L"CALL 10(PC)",   { 0004767, 010 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0, 0, 0, 0, L"", L"" },
    };
    CheckHints(cases);
}

TEST(HintTests, Hint_HaltModeCommands)
{
    // The cases use the HALT mode, where the commands work
    static const HintCase cases[] =
    {
        // MFUS reads (R5), MTUS overwrites (R5-2), both in the USER mode map; RAM here, the values are put there
        { L"MFUS", { 0000021 }, { 045, 0, 0, 0, 0, 0124, STACK }, { { 0124, 07777 } }, 0400, 0, 0,
            2, L"R5=000124, R0=000045", L"(R5)=007777" },
        { L"MTUS", { 0000031 }, { 045, 0, 0, 0, 0, 0124, STACK }, { { 0122, 05252 } }, 0400, 0, 0,
            2, L"R0=000045, R5=000124", L"(R5-2)=005252" },
        { L"RCPC", { 0000022 }, { 045, 0, 0, 0, 0, 0, STACK }, {}, 0400, 01234, 0,
            1, L"PC'=001234, R0=000045", L"" },
        { L"RCPS", { 0000024 }, { 045, 0, 0, 0, 0, 0, STACK }, {}, 0400, 0, 0340,
            1, L"PS'=000340, R0=000045", L"" },
        { L"RUN",  { 0000010 }, { 045, 0, 0, 0, 0, 0, STACK }, {}, 0400, 01234, 0340,
            1, L"PC'=001234, PS'=000340", L"" },
        { L"STEP", { 0000014 }, { 045, 0, 0, 0, 0, 0, STACK }, {}, 0400, 01234, 0340,
            1, L"PC'=001234, PS'=000340", L"" },
        { L"WCPC", { 0000032 }, { 045, 0, 0, 0, 0, 0, STACK }, {}, 0400, 01234, 0340,
            1, L"R0=000045, PC'=001234", L"" },
        { L"WCPS", { 0000034 }, { 045, 0, 0, 0, 0, 0, STACK }, {}, 0400, 01234, 0340,
            1, L"R0=000045, PS'=000340", L"" },
    };
    CheckHints(cases);
}

TEST(HintTests, Hint_HaltModeCommandsInUserModeShowTheMode)
{
    // In USER mode every command 000010..000037 traps as a reserved instruction: the hint is the mode only
    for (uint16_t instr = 0000010; instr <= 0000037; instr++)
    {
        const HintCase cases[] =
        {
            { L"HALT-mode command", { instr }, { 045, 0, 0, 0, 0, 0123, STACK }, {}, 0, 01234, 0340,
                1, L"USER mode", L"" },
        };
        CheckHint(cases[0]);
    }
}

TEST(HintTests, Hint_Jsr)
{
    // JSR shows the link register, and the destination except the relative and the absolute addressing
    // (they have the arrow); CALL (JSR PC) has no link register to show
    static const HintCase3 cases[] =
    {
        { L"JSR R5,(R1)",    { 0004511 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0111 } }, 0,
            1, L"R5=000010, R1=000200", L"", L"" },
        { L"JSR R5,@(R1)+",  { 0004531 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0300, 0222 } }, 0,
            2, L"R5=000010, R1=000200", L"           (R1)=000300", L"" },
        { L"JSR R5,@4(R1)",  { 0004571, 4 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0204, 0300 } }, 0,
            3, L"R5=000010, R1=000200", L"           R1+4=000204", L"           (000204)=000300" },
        { L"JSR R3,@#200",   { 0004337, 0200 }, { 0, 0, 0, 3, 0, 0, STACK }, {}, 0,
            1, L"R3=000003", L"", L"" },
        { L"JSR R5,10(PC)",  { 0004567, 010 }, { 0, 0, 0, 0, 0, 010, STACK }, {}, 0,
            1, L"R5=000010", L"", L"" },
        { L"JSR SP,(R1)",    { 0004611 }, { 0, 0200, 0, 0, 0, 0, 0400 }, { { 0200, 0111 } }, 0,
            1, L"SP=000400, R1=000200", L"", L"" },
        { L"CALL (R1)",      { 0004711 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0111 } }, 0,
            1, L"R1=000200", L"", L"" },
        { L"CALL @#200",     { 0004737, 0200 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0, 0, L"", L"", L"" },
    };
    CheckHints3(cases);
}

TEST(HintTests, Hint_JumpDestinationsAllModes)
{
    // JMP, CALL (JSR PC) and JSR R5: every addressing mode of the destination, on R1 and on PC.
    // The word at the target is the next instruction and is never shown; an address calculated from a register
    // is "expression=address", a deferred mode adds the pointer; the relative and the absolute modes have the arrow.
    // R1 = 0200, R5 = 010; 0200 = 0300 (a pointer), 0176 = 0301, 0204 = 0302, 01014 = 0300 (a PC-relative pointer)
    static const HintCase3 cases[] =
    {
        { L"JMP R1", { 0101 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            1, L"R1=000200", L"", L"" },
        { L"JMP (R1)", { 0111 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            1, L"R1=000200", L"", L"" },
        { L"JMP (R1)+", { 0121 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            1, L"R1=000200", L"", L"" },
        { L"JMP @(R1)+", { 0131 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            2, L"R1=000200", L"(R1)=000300", L"" },
        { L"JMP -(R1)", { 0141 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            2, L"R1=000200", L"R1-2=000176", L"" },
        { L"JMP @-(R1)", { 0151 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            3, L"R1=000200", L"R1-2=000176", L"(000176)=000301" },
        { L"JMP 4(R1)", { 0161, 04 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            2, L"R1=000200", L"R1+4=000204", L"" },
        { L"JMP @4(R1)", { 0171, 04 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            3, L"R1=000200", L"R1+4=000204", L"(000204)=000302" },
        { L"JMP #300", { 0127, 0300 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            0, L"", L"", L"" },
        { L"JMP @#200", { 0137, 0200 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            0, L"", L"", L"" },
        { L"JMP (PC)", { 0117 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            0, L"", L"", L"" },
        { L"JMP -(PC)", { 0147 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            0, L"", L"", L"" },
        { L"JMP @-(PC)", { 0157 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            0, L"", L"", L"" },
        { L"JMP 10(PC)", { 0167, 010 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            0, L"", L"", L"" },
        { L"JMP @10(PC)", { 0177, 010 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            1, L"(001014)=000300", L"", L"" },
        { L"CALL R1", { 04701 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            1, L"R1=000200", L"", L"" },
        { L"CALL (R1)", { 04711 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            1, L"R1=000200", L"", L"" },
        { L"CALL (R1)+", { 04721 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            1, L"R1=000200", L"", L"" },
        { L"CALL @(R1)+", { 04731 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            2, L"R1=000200", L"(R1)=000300", L"" },
        { L"CALL -(R1)", { 04741 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            2, L"R1=000200", L"R1-2=000176", L"" },
        { L"CALL @-(R1)", { 04751 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            3, L"R1=000200", L"R1-2=000176", L"(000176)=000301" },
        { L"CALL 4(R1)", { 04761, 04 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            2, L"R1=000200", L"R1+4=000204", L"" },
        { L"CALL @4(R1)", { 04771, 04 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            3, L"R1=000200", L"R1+4=000204", L"(000204)=000302" },
        { L"CALL #300", { 04727, 0300 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            0, L"", L"", L"" },
        { L"CALL @#200", { 04737, 0200 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            0, L"", L"", L"" },
        { L"CALL (PC)", { 04717 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            0, L"", L"", L"" },
        { L"CALL -(PC)", { 04747 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            0, L"", L"", L"" },
        { L"CALL @-(PC)", { 04757 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            0, L"", L"", L"" },
        { L"CALL 10(PC)", { 04767, 010 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            0, L"", L"", L"" },
        { L"CALL @10(PC)", { 04777, 010 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            1, L"(001014)=000300", L"", L"" },
        { L"JSR R5,R1", { 04501 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            1, L"R5=000010, R1=000200", L"", L"" },
        { L"JSR R5,(R1)", { 04511 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            1, L"R5=000010, R1=000200", L"", L"" },
        { L"JSR R5,(R1)+", { 04521 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            1, L"R5=000010, R1=000200", L"", L"" },
        { L"JSR R5,@(R1)+", { 04531 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            2, L"R5=000010, R1=000200", L"           (R1)=000300", L"" },
        { L"JSR R5,-(R1)", { 04541 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            2, L"R5=000010, R1=000200", L"           R1-2=000176", L"" },
        { L"JSR R5,@-(R1)", { 04551 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            3, L"R5=000010, R1=000200", L"           R1-2=000176", L"           (000176)=000301" },
        { L"JSR R5,4(R1)", { 04561, 04 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            2, L"R5=000010, R1=000200", L"           R1+4=000204", L"" },
        { L"JSR R5,@4(R1)", { 04571, 04 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            3, L"R5=000010, R1=000200", L"           R1+4=000204", L"           (000204)=000302" },
        { L"JSR R5,#300", { 04527, 0300 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            1, L"R5=000010", L"", L"" },
        { L"JSR R5,@#200", { 04537, 0200 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            1, L"R5=000010", L"", L"" },
        { L"JSR R5,(PC)", { 04517 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            1, L"R5=000010", L"", L"" },
        { L"JSR R5,-(PC)", { 04547 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            1, L"R5=000010", L"", L"" },
        { L"JSR R5,@-(PC)", { 04557 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            1, L"R5=000010", L"", L"" },
        { L"JSR R5,10(PC)", { 04567, 010 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            1, L"R5=000010", L"", L"" },
        { L"JSR R5,@10(PC)", { 04577, 010 }, { 0, 0200, 0, 0, 0, 010, STACK }, { { 0200, 0300 }, { 0176, 0301 }, { 0204, 0302 }, { 01014, 0300 } }, 0,
            1, L"R5=000010, (001014)=000300", L"", L"" },
    };
    CheckHints3(cases);
}

TEST(HintTests, Hint_ReturnsAndTrapsHaveTheNewPsw)
{
    // RTI and RTT pop the PC and the PSW; a trap takes the new PC and PSW from its vector, in USER mode
    static const HintCase3 cases[] =
    {
        { L"RTI",     { 0000002 }, { 0, 0, 0, 0, 0, 0, STACK }, { { STACK, 01234 }, { STACK + 2, 0340 } }, 0,
            2, L"(SP)=001234", L"(SP+2)=000340", L"" },
        { L"RTT",     { 0000006 }, { 0, 0, 0, 0, 0, 0, STACK }, { { STACK, 01234 }, { STACK + 2, 0340 } }, 0,
            2, L"(SP)=001234", L"(SP+2)=000340", L"" },
        { L"BPT",     { 0000003 }, { 0, 0, 0, 0, 0, 0, STACK }, { { 014, 0300 }, { 016, 0340 } }, 0,
            2, L"(000014)=000300", L"(000016)=000340", L"" },
        { L"IOT",     { 0000004 }, { 0, 0, 0, 0, 0, 0, STACK }, { { 020, 0301 }, { 022, 0341 } }, 0,
            2, L"(000020)=000301", L"(000022)=000341", L"" },
        { L"EMT 5",   { 0104005 }, { 0, 0, 0, 0, 0, 0, STACK }, { { 030, 0302 }, { 032, 0342 } }, 0,
            2, L"(000030)=000302", L"(000032)=000342", L"" },
        { L"TRAP 5",  { 0104405 }, { 0, 0, 0, 0, 0, 0, STACK }, { { 034, 0303 }, { 036, 0343 } }, 0,
            2, L"(000034)=000303", L"(000036)=000343", L"" },
        // RETURN and RTS have one line
        { L"RETURN",  { 0000207 }, { 0, 0, 0, 0, 0, 0, STACK }, { { STACK, 01234 } }, 0,
            1, L"(SP)=001234", L"", L"" },
    };
    CheckHints3(cases);
}

TEST(HintTests, Hint_GetHint_JumpInstructionsHaveTheJumpFlag)
{
    // isJump is set for every jump and return, also when the hint is empty or comes from the instruction hint
    static const uint16_t jumps[] =
    {
        0000402, 0001002, 0003402, 0100002, 0103402,   // BR, BNE, BLE, BPL, BLO
        0077102,                                        // SOB
        0000111, 0000137, 0000167,                      // JMP (R1), JMP @#, JMP X(PC)
        0004511, 0004711, 0004737,                      // JSR R5,(R1), CALL (R1), CALL @#
        0000207, 0000205, 0000002, 0000006,             // RETURN, RTS R5, RTI, RTT
        0000003, 0000004, 0104005, 0104405,             // BPT, IOT, EMT, TRAP
    };
    static const uint16_t others[] =
    {
        0010102, 0005001, 0006403, 0000240, 0000001, 0000000, 0000005, 0070112,  // MOV, CLR, MARK, NOP, WAIT, HALT, RESET, MUL
    };
    for (int kind = 0; kind < 2; kind++)
    {
        const uint16_t* list = kind == 0 ? jumps : others;
        size_t count = kind == 0 ? sizeof(jumps) / sizeof(jumps[0]) : sizeof(others) / sizeof(others[0]);
        for (size_t i = 0; i < count; i++)
        {
            TestBoard tb;
            const uint16_t words[3] = { list[i], 0, 0 };
            const uint16_t regs[7] = { 0, 0200, 0, 0, 0, 010, STACK };
            Prepare(tb, words, regs, NO_MEM_ARRAY, 0, 0, 0);
            const auto hint = Disasm_GetHint(words, *tb.CPU(), *tb.CPU()->GetMemoryControllerConst());
            wchar_t msg[40];
            std::swprintf(msg, std::size(msg), L"opcode %06o", (unsigned int) list[i]);
            ASSERT_EQ(kind == 0, hint.isJump) << msg;
        }
    }
}
// The third line: the operand of a deferred addressing mode

TEST(HintTests, Hint_GetHint_JumpFlagAndPrediction)
{
    // Disasm_GetHint gives the jump hint if the instruction has one, the instruction hint otherwise
    {
        TestBoard tb;
        const uint16_t words[3] = { 0001002, 0, 0 };  // BNE
        const uint16_t regs[7] = { 0, 0, 0, 0, 0, 0, STACK };
        Prepare(tb, words, regs, NO_MEM_ARRAY, TF_Z, 0, 0);
        const auto hint = Disasm_GetHint(words, *tb.CPU(), *tb.CPU()->GetMemoryControllerConst());
        ASSERT_EQ(1, hint.count) << L"BNE: lines";
        ASSERT_TRUE(hint.isJump) << L"BNE: isJump";
        ASSERT_FALSE(hint.jumpPredict) << L"BNE with Z set: the jump is not taken";
        ASSERT_STREQ(L"Z=1", hint.lines[0].c_str()) << L"BNE: text";
    }
    {
        TestBoard tb;
        const uint16_t words[3] = { 0010102, 0, 0 };  // MOV R1,R2
        const uint16_t regs[7] = { 0, 1, 2, 0, 0, 0, STACK };
        Prepare(tb, words, regs, NO_MEM_ARRAY, 0, 0, 0);
        const auto hint = Disasm_GetHint(words, *tb.CPU(), *tb.CPU()->GetMemoryControllerConst());
        ASSERT_EQ(1, hint.count) << L"MOV: lines";
        ASSERT_FALSE(hint.isJump) << L"MOV: isJump";
        ASSERT_STREQ(L"R1=000001, R2=000002", hint.lines[0].c_str()) << L"MOV: text";
        ASSERT_STREQ(L"", hint.lines[1].c_str()) << L"MOV: the unused line is empty";
    }
    {
        TestBoard tb;
        const uint16_t words[3] = { 0000240, 0, 0 };  // NOP
        const uint16_t regs[7] = { 0, 0, 0, 0, 0, 0, STACK };
        Prepare(tb, words, regs, NO_MEM_ARRAY, 0, 0, 0);
        const auto hint = Disasm_GetHint(words, *tb.CPU(), *tb.CPU()->GetMemoryControllerConst());
        ASSERT_EQ(0, hint.count) << L"NOP: no hint";
    }
}

// The jump hints

TEST(HintTests, Hint_Jump_NoHint)
{
    static const JumpHintCase cases[] =
    {
        { L"MOV R1,R2", { 0010102 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0, L"", true },
        { L"BR",        { 0000402 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0, L"", true },   // always jumps
        { L"JMP (R1)",  { 0000111 }, { 0, 0200, 0, 0, 0, 0, STACK }, {}, 0, L"", true },
    };
    CheckJumpHints(cases);
}

TEST(HintTests, Hint_Jump_ConditionalBranches)
{
    // The text shows the flags the condition uses, the prediction follows the condition
    static const JumpHintCase cases[] =
    {
        { L"BNE, Z=0",  { 0001002 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0,    L"Z=0", true },
        { L"BNE, Z=1",  { 0001002 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_Z, L"Z=1", false },
        { L"BEQ, Z=0",  { 0001402 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0,    L"Z=0", false },
        { L"BEQ, Z=1",  { 0001402 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_Z, L"Z=1", true },

        { L"BGE, N=0 V=0", { 0002002 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0,           L"N=0, V=0", true },
        { L"BGE, N=1 V=0", { 0002002 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_N,        L"N=1, V=0", false },
        { L"BGE, N=1 V=1", { 0002002 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_N | TF_V, L"N=1, V=1", true },
        { L"BLT, N=0 V=0", { 0002402 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0,           L"N=0, V=0", false },
        { L"BLT, N=0 V=1", { 0002402 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_V,        L"N=0, V=1", true },
        { L"BLT, N=1 V=1", { 0002402 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_N | TF_V, L"N=1, V=1", false },

        { L"BGT, all 0",   { 0003002 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0,           L"N=0, V=0, Z=0", true },
        { L"BGT, Z=1",     { 0003002 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_Z,        L"N=0, V=0, Z=1", false },
        { L"BGT, N=1",     { 0003002 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_N,        L"N=1, V=0, Z=0", false },
        { L"BLE, all 0",   { 0003402 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0,           L"N=0, V=0, Z=0", false },
        { L"BLE, Z=1",     { 0003402 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_Z,        L"N=0, V=0, Z=1", true },
        { L"BLE, N=1 V=1, Z=0", { 0003402 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_N | TF_V, L"N=1, V=1, Z=0", false },

        { L"BPL, N=0",  { 0100002 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0,    L"N=0", true },
        { L"BPL, N=1",  { 0100002 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_N, L"N=1", false },
        { L"BMI, N=0",  { 0100402 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0,    L"N=0", false },
        { L"BMI, N=1",  { 0100402 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_N, L"N=1", true },

        { L"BHI, C=0 Z=0", { 0101002 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0,    L"C=0, Z=0", true },
        { L"BHI, C=1 Z=0", { 0101002 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_C, L"C=1, Z=0", false },
        { L"BHI, C=0 Z=1", { 0101002 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_Z, L"C=0, Z=1", false },
        { L"BLOS, C=0 Z=0", { 0101402 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0,    L"C=0, Z=0", false },
        { L"BLOS, C=1 Z=0", { 0101402 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_C, L"C=1, Z=0", true },

        { L"BVC, V=0",  { 0102002 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0,    L"V=0", true },
        { L"BVC, V=1",  { 0102002 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_V, L"V=1", false },
        { L"BVS, V=0",  { 0102402 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0,    L"V=0", false },
        { L"BVS, V=1",  { 0102402 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_V, L"V=1", true },

        { L"BCC, C=0",  { 0103002 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0,    L"C=0", true },
        { L"BCC, C=1",  { 0103002 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_C, L"C=1", false },
        { L"BCS, C=0",  { 0103402 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0,    L"C=0", false },
        { L"BCS, C=1",  { 0103402 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_C, L"C=1", true },
    };
    CheckJumpHints(cases);
}

TEST(HintTests, Hint_Jump_Sob)
{
    // SOB decrements the register and jumps unless the result is zero
    static const JumpHintCase cases[] =
    {
        { L"SOB R1, R1=5", { 0077102 }, { 0, 5, 0, 0, 0, 0, STACK }, {}, 0, L"R1=000005", true },
        { L"SOB R1, R1=1", { 0077102 }, { 0, 1, 0, 0, 0, 0, STACK }, {}, 0, L"R1=000001", false },
        { L"SOB R1, R1=0", { 0077102 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0, L"R1=000000", true },  // 0 - 1 = 177777
        { L"SOB R5, R5=2", { 0077502 }, { 0, 0, 0, 0, 0, 2, STACK }, {}, 0, L"R5=000002", true },
    };
    CheckJumpHints(cases);
}

TEST(HintTests, Hint_Jump_Subroutines)
{
    static const JumpHintCase cases[] =
    {
        // JSR and CALL have no jump hint: the instruction hint shows the link register and the destination (Hint_Jsr)
        { L"JSR R5,(R1)", { 0004511 }, { 0, 0200, 0, 0, 0, 010, STACK }, {}, 0, L"", true },
        { L"CALL @#200", { 0004737, 0200 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0, L"", true },
        // RETURN is RTS PC: the new PC is the word at (SP); RTS Rn takes it from Rn, and then pops Rn
        { L"RETURN", { 0000207 }, { 0, 0, 0, 0, 0, 0, STACK }, { { STACK, 01234 } }, 0, L"(SP)=001234", true },
        { L"RTS R5", { 0000205 }, { 0, 0, 0, 0, 0, 02000, STACK }, { { STACK, 01234 } }, 0,
            L"R5=002000, (SP)=001234", true },
        { L"RTI",    { 0000002 }, { 0, 0, 0, 0, 0, 0, STACK }, { { STACK, 01234 } }, 0, L"(SP)=001234", true },
        { L"RTT",    { 0000006 }, { 0, 0, 0, 0, 0, 0, STACK }, { { STACK, 01234 } }, 0, L"(SP)=001234", true },
    };
    CheckJumpHints(cases);
}

TEST(HintTests, Hint_Jump_Traps)
{
    // The hint shows the new PC taken from the vector: BPT 014, IOT 020, EMT 030, TRAP 034
    static const JumpHintCase cases[] =
    {
        { L"BPT",    { 0000003 },  { 0, 0, 0, 0, 0, 0, STACK }, { { 014, 0300 } }, 0, L"(000014)=000300", true },
        { L"IOT",    { 0000004 },  { 0, 0, 0, 0, 0, 0, STACK }, { { 020, 0301 } }, 0, L"(000020)=000301", true },
        { L"EMT 5",  { 0104005 },  { 0, 0, 0, 0, 0, 0, STACK }, { { 030, 0302 } }, 0, L"(000030)=000302", true },
        { L"TRAP 5", { 0104405 },  { 0, 0, 0, 0, 0, 0, STACK }, { { 034, 0303 } }, 0, L"(000034)=000303", true },
    };
    CheckJumpHints(cases);
}

// The former known bugs of the hints, fixed in Phase 3 of docs/hints-improvements.md (1.2, 1.3, 1.4, 1.5, 1.7),
// and the one still open (1.6 the name of SP). The expected text is what the processor does.

// 1.1 (fixed in Phase 5): MARK nn: SP = PC + 2*nn, where PC is the address after MARK; PC = R5; R5 = (SP)+.
// The hint must show the new PC (R5) and the word that becomes R5, at PROG + 2 + 2 * 3 = 01010.
TEST(HintTests, Hint_MarkShowsTheWordThatBecomesR5)
{
    static const HintCase cases[] =
    {
        { L"MARK 3", { 0006403 }, { 0, 0, 0, 0, 0, 0300, STACK }, { { 01010, 05252 } }, 0, 0, 0,
            2, L"R5=000300", L"(001010)=005252" },
    };
    CheckHints(cases);
}

// 1.2: the destination is evaluated after the autoincrement / autodecrement of the source

TEST(HintTests, Hint_Jump_StackPointerIsNamedSp)
{
    // The stack pointer is named SP, as in the operand hints and in the disassembler (JSR SP is in Hint_Jsr)
    static const JumpHintCase cases[] =
    {
        { L"RTS SP",      { 0000206 }, { 0, 0, 0, 0, 0, 0, 0400 }, { { 0400, 01234 } }, 0, L"SP=000400, (SP)=001234", true },
        { L"SOB SP,",     { 0077602 }, { 0, 0, 0, 0, 0, 0, 0400 }, {}, 0, L"SP=000400", true },
    };
    CheckJumpHints(cases);
}
}
