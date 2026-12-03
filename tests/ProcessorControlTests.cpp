/*  This file is part of UKNCBTL.
    UKNCBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    UKNCBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
UKNCBTL. If not, see <http://www.gnu.org/licenses/>. */

// ProcessorControlTests.cpp : addressing modes, branches, jumps, subroutines, traps and
// the arithmetic extensions of the KM1801VM2 (CPU, USER mode)
//
// Expected values come from the PDP-11 / KM1801VM2 instruction descriptions, not from the
// emulator output. Programs are placed at PROG, data at DATA; the stack is at STACK.

#include <gtest/gtest.h>
#include <cwchar>
#include <iterator>
#include "TestHelpers.h"
#include <cstdint>

namespace
{

const uint16_t PROG = 01000;
const uint16_t DATA = 0200;
const uint16_t STACK = 0400;

// A board with the program at PROG, the registers R0..R5 zero and SP = STACK
void Prepare(TestBoard& tb, const uint16_t* program, size_t count)
{
    uint16_t regs[8] = { 0, 0, 0, 0, 0, 0, STACK, 0 };
    tb.SetRegs(regs);
    tb.LoadProgram(PROG, program, count);
}

// One MOV with the source addressed in the given mode
struct SourceModeCase
{
    const wchar_t* name;
    uint16_t program[2];
    uint16_t words;         // length of the instruction in words
    uint16_t r1;            // initial R1
    uint16_t r1Out;         // R1 after the instruction
    uint16_t expected;      // R0 after the instruction
};

}

// Addressing modes

TEST(ProcessorControlTests, Processor_AddressingModes_Source)
{
    // Memory: 0200 = 0x1111, 0202 = 0x2222, 0210 = 0x3333, 0300 = 0x4444, 0302 = 0x5555
    static const SourceModeCase CASES[] =
        {
            {.name = L"(R1)", .program = {0011100}, .words = 1, .r1 = 0200, .r1Out = 0200, .expected = 0x1111},
            {.name = L"(R1)+", .program = {0012100}, .words = 1, .r1 = 0200, .r1Out = 0202, .expected = 0x1111},
            {.name = L"@(R1)+", .program = {0013100}, .words = 1, .r1 = 0204, .r1Out = 0206, .expected = 0x4444}, // 0204 holds 0300
            {.name = L"-(R1)", .program = {0014100}, .words = 1, .r1 = 0204, .r1Out = 0202, .expected = 0x2222},
            {.name = L"@-(R1)", .program = {0015100}, .words = 1, .r1 = 0206, .r1Out = 0204, .expected = 0x4444},
            {.name = L"10(R1)", .program = {0016100, 000010}, .words = 2, .r1 = 0200, .r1Out = 0200, .expected = 0x3333},
            {.name = L"-10(R1)", .program = {0016100, 0177770}, .words = 2, .r1 = 0220, .r1Out = 0220, .expected = 0x3333}, // 0220 - 10 = 0210
            {.name = L"@12(R1)", .program = {0017100, 000012}, .words = 2, .r1 = 0200, .r1Out = 0200, .expected = 0x4444},  // 0212 holds 0300
    };
    for (const auto& c : CASES)
    {
        TestBoard tb;
        Prepare(tb, c.program, c.words);
        tb.SetWord(0200, 0x1111);
        tb.SetWord(0202, 0x2222);
        tb.SetWord(0204, 0300);
        tb.SetWord(0210, 0x3333);
        tb.SetWord(0212, 0300);
        tb.SetWord(0300, 0x4444);
        tb.SetWord(0302, 0x5555);
        tb.CPU()->SetReg(1, c.r1);

        tb.Run();

        wchar_t msg[60];
        std::swprintf(msg, std::size(msg), L"MOV %ls,R0", c.name);
        ASSERT_EQ(c.expected, tb.CPU()->GetReg(0)) << msg;
        ASSERT_EQ(c.r1Out, tb.CPU()->GetReg(1)) << msg;
        ASSERT_EQ(PROG + c.words * 2, tb.CPU()->GetPC()) << msg;
    }
}

TEST(ProcessorControlTests, Processor_AddressingModes_PC)
{
    TestBoard tb;
    // MOV #1234,R0
    const uint16_t IMMEDIATE[] = { 0012700, 01234 };
    Prepare(tb, IMMEDIATE, 2);
    tb.Run();
    ASSERT_EQ(01234, tb.CPU()->GetReg(0)) << L"MOV #n,R0";
    ASSERT_EQ(PROG + 4, tb.CPU()->GetPC()) << L"PC after MOV #n,R0";

    // MOV @#DATA,R0
    TestBoard tb2;
    const uint16_t ABSOLUTE[] = { 0013700, DATA };
    Prepare(tb2, ABSOLUTE, 2);
    tb2.SetWord(DATA, 0x5A5A);
    tb2.Run();
    ASSERT_EQ(0x5A5A, tb2.CPU()->GetReg(0)) << L"MOV @#addr,R0";
    ASSERT_EQ(PROG + 4, tb2.CPU()->GetPC()) << L"PC after MOV @#addr,R0";

    // MOV rel,R0: the offset is counted from the PC after the offset word
    TestBoard tb3;
    const uint16_t RELATIVE[] = {0016700, static_cast<uint16_t>(DATA - (PROG + 4))};
    Prepare(tb3, RELATIVE, 2);
    tb3.SetWord(DATA, 0x6B6B);
    tb3.Run();
    ASSERT_EQ(0x6B6B, tb3.CPU()->GetReg(0)) << L"MOV rel,R0";
    ASSERT_EQ(PROG + 4, tb3.CPU()->GetPC()) << L"PC after MOV rel,R0";

    // MOV @rel,R0
    TestBoard tb4;
    const uint16_t RELATIVE_DEFERRED[] = {0017700, static_cast<uint16_t>(DATA - (PROG + 4))};
    Prepare(tb4, RELATIVE_DEFERRED, 2);
    tb4.SetWord(DATA, 0300);
    tb4.SetWord(0300, 0x7C7C);
    tb4.Run();
    ASSERT_EQ(0x7C7C, tb4.CPU()->GetReg(0)) << L"MOV @rel,R0";
}

TEST(ProcessorControlTests, Processor_AddressingModes_Destination)
{
    // MOV R0,dst with R0 = 0xABCD
    struct DestinationCase
    {
        const wchar_t* name;
        uint16_t program[2];
        uint16_t words;
        uint16_t r1;
        uint16_t r1Out;
        uint16_t address;   // where the word has to appear
    };
    static const DestinationCase CASES[] =
        {
            {.name = L"(R1)", .program = {0010011}, .words = 1, .r1 = 0220, .r1Out = 0220, .address = 0220},
            {.name = L"(R1)+", .program = {0010021}, .words = 1, .r1 = 0220, .r1Out = 0222, .address = 0220},
            {.name = L"@(R1)+", .program = {0010031}, .words = 1, .r1 = 0230, .r1Out = 0232, .address = 0300}, // 0230 holds 0300
            {.name = L"-(R1)", .program = {0010041}, .words = 1, .r1 = 0222, .r1Out = 0220, .address = 0220},
            {.name = L"@-(R1)", .program = {0010051}, .words = 1, .r1 = 0232, .r1Out = 0230, .address = 0300},
            {.name = L"10(R1)", .program = {0010061, 000010}, .words = 2, .r1 = 0220, .r1Out = 0220, .address = 0230},
            {.name = L"@10(R1)", .program = {0010071, 000010}, .words = 2, .r1 = 0220, .r1Out = 0220, .address = 0300}, // 0230 holds 0300
            {.name = L"@#addr", .program = {0010037, 0240}, .words = 2, .r1 = 0220, .r1Out = 0220, .address = 0240},
    };
    for (const auto& c : CASES)
    {
        TestBoard tb;
        Prepare(tb, c.program, c.words);
        tb.SetWord(0230, 0300);
        tb.CPU()->SetReg(0, 0xABCD);
        tb.CPU()->SetReg(1, c.r1);

        tb.Run();

        wchar_t msg[60];
        std::swprintf(msg, std::size(msg), L"MOV R0,%ls", c.name);
        ASSERT_EQ(0xABCD, tb.GetWord(c.address)) << msg;
        ASSERT_EQ(c.r1Out, tb.CPU()->GetReg(1)) << msg;
        ASSERT_EQ(PROG + c.words * 2, tb.CPU()->GetPC()) << msg;
    }
}

TEST(ProcessorControlTests, Processor_AddressingModes_ByteIncrements)
{
    // The byte instructions step the register by 1, except SP and PC which step by 2
    struct StepCase
    {
        const wchar_t* name;
        uint16_t opcode;
        uint16_t reg;       // register number
        uint16_t before;
        uint16_t after;
    };
    static const StepCase CASES[] =
        {
            {.name = L"MOVB (R1)+,R0", .opcode = 0112100, .reg = 1, .before = 0200, .after = 0201},
            {.name = L"MOVB (R2)+,R0", .opcode = 0112200, .reg = 2, .before = 0201, .after = 0202},
            {.name = L"MOVB (SP)+,R0", .opcode = 0112600, .reg = 6, .before = 0200, .after = 0202},
            {.name = L"MOVB -(R1),R0", .opcode = 0114100, .reg = 1, .before = 0201, .after = 0200},
            {.name = L"MOVB -(SP),R0", .opcode = 0114600, .reg = 6, .before = 0202, .after = 0200},
            {.name = L"MOV (R1)+,R0", .opcode = 0012100, .reg = 1, .before = 0200, .after = 0202},
            {.name = L"MOV -(R1),R0", .opcode = 0014100, .reg = 1, .before = 0202, .after = 0200},
    };
    for (const auto& c : CASES)
    {
        TestBoard tb;
        Prepare(tb, &c.opcode, 1);
        tb.CPU()->SetReg(c.reg, c.before);

        tb.Run();

        ASSERT_EQ(c.after, tb.CPU()->GetReg(c.reg)) << c.name;
    }
}

TEST(ProcessorControlTests, Processor_MOVB_ReadsHighByteAtOddAddress)
{
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0112100 };  // MOVB (R1)+,R0
    Prepare(tb, PROGRAM, 1);
    tb.SetWord(0200, 0x7F12);
    tb.CPU()->SetReg(1, 0201);
    tb.Run();
    ASSERT_EQ(0x007F, tb.CPU()->GetReg(0)) << L"high byte";
    ASSERT_EQ(0202, tb.CPU()->GetReg(1)) << L"R1";
}

TEST(ProcessorControlTests, Processor_MOVB_ToMemoryKeepsTheOtherByte)
{
    {
        TestBoard tb;
        const uint16_t PROGRAM[] = { 0110011 };  // MOVB R0,(R1)
        Prepare(tb, PROGRAM, 1);
        tb.SetWord(0200, 0x1234);
        tb.CPU()->SetReg(0, 0x00AB);
        tb.CPU()->SetReg(1, 0200);
        tb.Run();
        ASSERT_EQ(0x12AB, tb.GetWord(0200)) << L"even address: low byte";
    }
    {
        TestBoard tb;
        const uint16_t PROGRAM[] = { 0110011 };  // MOVB R0,(R1)
        Prepare(tb, PROGRAM, 1);
        tb.SetWord(0200, 0x1234);
        tb.CPU()->SetReg(0, 0x00AB);
        tb.CPU()->SetReg(1, 0201);
        tb.Run();
        ASSERT_EQ(0xAB34, tb.GetWord(0200)) << L"odd address: high byte";
    }
}

TEST(ProcessorControlTests, Processor_PushAndPop)
{
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0010046, 0012601 };  // MOV R0,-(SP); MOV (SP)+,R1
    Prepare(tb, PROGRAM, 2);
    tb.CPU()->SetReg(0, 0x1357);

    tb.Run();
    ASSERT_EQ(STACK - 2, tb.CPU()->GetSP()) << L"SP after push";
    ASSERT_EQ(0x1357, tb.GetWord(STACK - 2)) << L"pushed word";

    tb.Run();
    ASSERT_EQ(STACK, tb.CPU()->GetSP()) << L"SP after pop";
    ASSERT_EQ(0x1357, tb.CPU()->GetReg(1)) << L"popped word";
}

// Condition codes

TEST(ProcessorControlTests, Processor_ConditionCodeInstructions)
{
    // 0240..0277: bit 4 = set, bits 3..0 select N, Z, V, C; 0240 and 0260 select nothing
    for (uint16_t opcode = 0240; opcode <= 0277; opcode++)
    {
        for (uint16_t flags = 0; flags <= TF_ALL; flags++)
        {
            TestBoard tb;
            Prepare(tb, &opcode, 1);
            tb.SetFlags(flags);

            tb.Run();

            uint16_t mask = opcode & 017;
            uint16_t expected = ((opcode & 020) != 0) ? (flags | mask) : (flags & ~mask);
            wchar_t fin[8], fexp[8], msg[80];
            FlagsText(flags, fin);
            FlagsText(expected, fexp);
            std::swprintf(msg, std::size(msg), L"opcode %06o flags %ls expected %ls", static_cast<unsigned int>(opcode), fin, fexp);
            ASSERT_EQ(expected, tb.GetFlags()) << msg;
            ASSERT_EQ(PROG + 2, tb.CPU()->GetPC()) << msg;
        }
    }
}

// Branches

TEST(ProcessorControlTests, Processor_ConditionalBranches)
{
    struct BranchDef
    {
        const wchar_t* name;
        uint16_t opcode;
        bool (*condition)(bool n, bool z, bool v, bool c);
    };
    static const BranchDef BRANCHES[] =
        {
            {.name = L"BR", .opcode = 0000400, .condition = [](bool, bool, bool, bool) { return true; }},
            {.name = L"BNE", .opcode = 0001000, .condition = [](bool, bool z, bool, bool) { return !z; }},
            {.name = L"BEQ", .opcode = 0001400, .condition = [](bool, bool z, bool, bool) { return z; }},
            {.name = L"BGE", .opcode = 0002000, .condition = [](bool n, bool, bool v, bool) { return n == v; }},
            {.name = L"BLT", .opcode = 0002400, .condition = [](bool n, bool, bool v, bool) { return n != v; }},
            {.name = L"BGT", .opcode = 0003000, .condition = [](bool n, bool z, bool v, bool) { return !z && n == v; }},
            {.name = L"BLE", .opcode = 0003400, .condition = [](bool n, bool z, bool v, bool) { return z || n != v; }},
            {.name = L"BPL", .opcode = 0100000, .condition = [](bool n, bool, bool, bool) { return !n; }},
            {.name = L"BMI", .opcode = 0100400, .condition = [](bool n, bool, bool, bool) { return n; }},
            {.name = L"BHI", .opcode = 0101000, .condition = [](bool, bool z, bool, bool c) { return !c && !z; }},
            {.name = L"BLOS", .opcode = 0101400, .condition = [](bool, bool z, bool, bool c) { return c || z; }},
            {.name = L"BVC", .opcode = 0102000, .condition = [](bool, bool, bool v, bool) { return !v; }},
            {.name = L"BVS", .opcode = 0102400, .condition = [](bool, bool, bool v, bool) { return v; }},
            {.name = L"BCC", .opcode = 0103000, .condition = [](bool, bool, bool, bool c) { return !c; }},
            {.name = L"BCS", .opcode = 0103400, .condition = [](bool, bool, bool, bool c) { return c; }},
    };
    for (const auto& def : BRANCHES)
    {
        for (uint16_t flags = 0; flags <= TF_ALL; flags++)
        {
            TestBoard tb;
            uint16_t program = def.opcode | 3;  // offset +3 words
            Prepare(tb, &program, 1);
            tb.SetFlags(flags);

            tb.Run();

            bool taken = def.condition((flags & TF_N) != 0, (flags & TF_Z) != 0, (flags & TF_V) != 0, (flags & TF_C) != 0);
            wchar_t fin[8], msg[60];
            FlagsText(flags, fin);
            std::swprintf(msg, std::size(msg), L"%ls with flags %ls, %ls expected", def.name, fin, taken ? L"taken" : L"not taken");
            ASSERT_EQ(taken ? PROG + 2 + 6 : PROG + 2, tb.CPU()->GetPC()) << msg;
            ASSERT_EQ(flags, tb.GetFlags()) << msg;
        }
    }
}

TEST(ProcessorControlTests, Processor_BranchBackwards)
{
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0000775 };  // BR -3
    Prepare(tb, PROGRAM, 1);
    tb.Run();
    ASSERT_EQ(PROG + 2 - 6, tb.CPU()->GetPC()) << L"BR -3";
}

TEST(ProcessorControlTests, Processor_BranchOffsetExtremes)
{
    {
        TestBoard tb;
        const uint16_t PROGRAM[] = { 0000577 };  // BR +127
        Prepare(tb, PROGRAM, 1);
        tb.Run();
        ASSERT_EQ(PROG + 2 + 254, tb.CPU()->GetPC()) << L"BR +127";
    }
    {
        TestBoard tb;
        const uint16_t PROGRAM[] = { 0000600 };  // BR -128
        Prepare(tb, PROGRAM, 1);
        tb.Run();
        ASSERT_EQ(PROG + 2 - 256, tb.CPU()->GetPC()) << L"BR -128";
    }
}

TEST(ProcessorControlTests, Processor_NOP)
{
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0000240 };
    Prepare(tb, PROGRAM, 1);
    tb.SetFlags(TF_N | TF_C);
    tb.Run();
    ASSERT_EQ(PROG + 2, tb.CPU()->GetPC()) << L"PC";
    ASSERT_EQ(TF_N | TF_C, tb.GetFlags()) << L"flags";
}

TEST(ProcessorControlTests, Processor_SOB)
{
    // R0 = 3: SOB R0,1 jumps to itself while R0 != 0
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0077001 };
    Prepare(tb, PROGRAM, 1);
    tb.CPU()->SetReg(0, 3);
    tb.SetFlags(TF_N | TF_V);

    tb.Run();
    ASSERT_EQ(2, tb.CPU()->GetReg(0)) << L"R0 after 1st";
    ASSERT_EQ(PROG, tb.CPU()->GetPC()) << L"PC after 1st";
    tb.Run();
    ASSERT_EQ(1, tb.CPU()->GetReg(0)) << L"R0 after 2nd";
    ASSERT_EQ(PROG, tb.CPU()->GetPC()) << L"PC after 2nd";
    tb.Run();
    ASSERT_EQ(0, tb.CPU()->GetReg(0)) << L"R0 after 3rd";
    ASSERT_EQ(PROG + 2, tb.CPU()->GetPC()) << L"PC after 3rd: falls through";
    ASSERT_EQ(TF_N | TF_V, tb.GetFlags()) << L"flags are not affected";
}

TEST(ProcessorControlTests, Processor_SOB_JumpsBackByNWords)
{
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0077003 };  // SOB R0,3
    Prepare(tb, PROGRAM, 1);
    tb.CPU()->SetReg(0, 2);
    tb.Run();
    ASSERT_EQ(1, tb.CPU()->GetReg(0)) << L"R0";
    ASSERT_EQ(PROG + 2 - 6, tb.CPU()->GetPC()) << L"PC";
}

// Jumps and subroutines

TEST(ProcessorControlTests, Processor_JMP)
{
    {
        TestBoard tb;
        const uint16_t PROGRAM[] = { 0000111 };  // JMP (R1)
        Prepare(tb, PROGRAM, 1);
        tb.CPU()->SetReg(1, 02000);
        tb.Run();
        ASSERT_EQ(02000, tb.CPU()->GetPC()) << L"JMP (R1)";
    }
    {
        TestBoard tb;
        const uint16_t PROGRAM[] = { 0000137, 03000 };  // JMP @#3000
        Prepare(tb, PROGRAM, 2);
        tb.Run();
        ASSERT_EQ(03000, tb.CPU()->GetPC()) << L"JMP @#addr";
    }
    {
        TestBoard tb;
        const uint16_t PROGRAM[] = { 0000167, 000100 };  // JMP rel
        Prepare(tb, PROGRAM, 2);
        tb.Run();
        ASSERT_EQ(PROG + 4 + 0100, tb.CPU()->GetPC()) << L"JMP rel";
    }
}

TEST(ProcessorControlTests, Processor_JSR)
{
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0004511 };  // JSR R5,(R1)
    Prepare(tb, PROGRAM, 1);
    tb.CPU()->SetReg(5, 0x5555);
    tb.CPU()->SetReg(1, 02000);

    tb.Run();

    ASSERT_EQ(02000, tb.CPU()->GetPC()) << L"PC = target";
    ASSERT_EQ(PROG + 2, tb.CPU()->GetReg(5)) << L"R5 = return address";
    ASSERT_EQ(STACK - 2, tb.CPU()->GetSP()) << L"SP";
    ASSERT_EQ(0x5555, tb.GetWord(STACK - 2)) << L"old R5 is pushed";
}

TEST(ProcessorControlTests, Processor_CallAndReturn)
{
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0004737, 03000 };  // CALL @#3000
    Prepare(tb, PROGRAM, 2);
    const uint16_t SUB[] = { 0000207 };             // RETURN
    tb.SetWord(03000, SUB[0]);

    tb.Run();
    ASSERT_EQ(03000, tb.CPU()->GetPC()) << L"PC = target";
    ASSERT_EQ(STACK - 2, tb.CPU()->GetSP()) << L"SP after CALL";
    ASSERT_EQ(PROG + 4, tb.GetWord(STACK - 2)) << L"return address is pushed";

    tb.Run();
    ASSERT_EQ(PROG + 4, tb.CPU()->GetPC()) << L"PC after RETURN";
    ASSERT_EQ(STACK, tb.CPU()->GetSP()) << L"SP after RETURN";
}

TEST(ProcessorControlTests, Processor_RTS)
{
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0000205 };  // RTS R5
    Prepare(tb, PROGRAM, 1);
    tb.CPU()->SetReg(5, 02000);
    tb.CPU()->SetSP(STACK - 2);
    tb.SetWord(STACK - 2, 0x4321);

    tb.Run();

    ASSERT_EQ(02000, tb.CPU()->GetPC()) << L"PC = R5";
    ASSERT_EQ(0x4321, tb.CPU()->GetReg(5)) << L"R5 is popped";
    ASSERT_EQ(STACK, tb.CPU()->GetSP()) << L"SP";
}

// Traps and interrupts

TEST(ProcessorControlTests, Processor_TrapInstructions)
{
    struct TrapCase
    {
        const wchar_t* name;
        uint16_t opcode;
        uint16_t vector;
    };
    static const TrapCase CASES[] =
        {
            {.name = L"BPT", .opcode = 0000003, .vector = 014},
            {.name = L"IOT", .opcode = 0000004, .vector = 020},
            {.name = L"EMT", .opcode = 0104001, .vector = 030},
            {.name = L"TRAP", .opcode = 0104401, .vector = 034},
    };
    for (const auto& c : CASES)
    {
        TestBoard tb;
        Prepare(tb, &c.opcode, 1);
        tb.SetWord(c.vector, 02000);        // new PC
        tb.SetWord(c.vector + 2, TF_Z);     // new PSW
        tb.SetFlags(TF_N | TF_C);

        tb.Run();

        ASSERT_EQ(02000, tb.CPU()->GetPC()) << c.name;
        ASSERT_EQ(TF_Z, tb.GetFlags()) << c.name;
        ASSERT_EQ(STACK - 4, tb.CPU()->GetSP()) << c.name;
        ASSERT_EQ(PROG + 2, tb.GetWord(STACK - 4)) << c.name;        // the old PC is on the top
        ASSERT_EQ(TF_N | TF_C, tb.GetWord(STACK - 2)) << c.name;     // the old PSW is below
    }
}

TEST(ProcessorControlTests, Processor_RTI)
{
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0000002 };
    Prepare(tb, PROGRAM, 1);
    tb.CPU()->SetSP(STACK - 4);
    tb.SetWord(STACK - 4, 02000);
    tb.SetWord(STACK - 2, TF_V | TF_C);

    tb.Run();

    ASSERT_EQ(02000, tb.CPU()->GetPC()) << L"PC";
    ASSERT_EQ(TF_V | TF_C, tb.GetFlags()) << L"flags";
    ASSERT_EQ(STACK, tb.CPU()->GetSP()) << L"SP";
}

TEST(ProcessorControlTests, Processor_TrapAndReturn)
{
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0104001, 0005200 };  // EMT 1; INC R0
    Prepare(tb, PROGRAM, 2);
    tb.SetWord(030, 02000);
    tb.SetWord(032, 0);
    tb.SetWord(02000, 0000002);  // RTI
    tb.SetFlags(TF_C);

    tb.Run(2);  // EMT, then RTI of the handler
    ASSERT_EQ(PROG + 2, tb.CPU()->GetPC()) << L"back after EMT";
    ASSERT_EQ(TF_C, tb.GetFlags()) << L"flags are restored";
    ASSERT_EQ(STACK, tb.CPU()->GetSP()) << L"SP";
}

TEST(ProcessorControlTests, Processor_ReservedInstructionTraps)
{
    // Vector 010; the opcode 000007 does not exist in the KM1801VM2
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0000007 };
    Prepare(tb, PROGRAM, 1);
    tb.SetWord(010, 02000);
    tb.SetWord(012, 0);

    tb.Run();
    ASSERT_TRUE(tb.TakeInterrupt()) << L"interrupt is pending";

    ASSERT_EQ(02000, tb.CPU()->GetPC()) << L"PC";
    ASSERT_EQ(STACK - 4, tb.CPU()->GetSP()) << L"SP";
    ASSERT_EQ(PROG + 2, tb.GetWord(STACK - 4)) << L"return address";
}

TEST(ProcessorControlTests, Processor_JMPWithRegisterOperandTraps)
{
    // JMP R1 has an invalid addressing mode; the trap goes to vector 004
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0000101 };
    Prepare(tb, PROGRAM, 1);
    tb.SetWord(004, 02000);
    tb.SetWord(006, 0);

    tb.Run();
    ASSERT_TRUE(tb.TakeInterrupt()) << L"interrupt is pending";

    ASSERT_EQ(02000, tb.CPU()->GetPC()) << L"PC";
    ASSERT_EQ(STACK - 4, tb.CPU()->GetSP()) << L"SP";
}

// MUL, DIV, ASH, ASHC

TEST(ProcessorControlTests, Processor_MUL)
{
    struct MulCase
    {
        uint16_t r2;
        uint16_t factor;
        uint16_t hi;
        uint16_t lo;
        uint16_t flags;
    };
    static const MulCase CASES[] =
        {
            {.r2 = 5, .factor = 3, .hi = 0, .lo = 15, .flags = 0},
            {.r2 = 0, .factor = 3, .hi = 0, .lo = 0, .flags = TF_Z},
            {.r2 = 0xFFFE, .factor = 3, .hi = 0xFFFF, .lo = 0xFFFA, .flags = TF_N},        // -2 * 3 = -6
            {.r2 = 0x8000, .factor = 2, .hi = 0xFFFF, .lo = 0x0000, .flags = TF_N | TF_C}, // -65536 does not fit in 16 bits
            {.r2 = 0x4000, .factor = 4, .hi = 0x0001, .lo = 0x0000, .flags = TF_C},        // 65536 does not fit in 16 bits
            {.r2 = 0x7FFF, .factor = 1, .hi = 0x0000, .lo = 0x7FFF, .flags = 0},
    };
    for (const auto& c : CASES)
    {
        TestBoard tb;
        const uint16_t PROGRAM[] = { 0070227, c.factor };  // MUL #n,R2
        Prepare(tb, PROGRAM, 2);
        tb.CPU()->SetReg(2, c.r2);

        tb.Run();

        wchar_t msg[60];
        std::swprintf(msg, std::size(msg), L"MUL #%o,R2 with R2=%o", static_cast<unsigned int>(c.factor), static_cast<unsigned int>(c.r2));
        ASSERT_EQ(c.hi, tb.CPU()->GetReg(2)) << msg;
        ASSERT_EQ(c.lo, tb.CPU()->GetReg(3)) << msg;
        ASSERT_EQ(c.flags, tb.GetFlags()) << msg;
    }
}

TEST(ProcessorControlTests, Processor_DIV)
{
    // The dividend is R2:R3
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0071227, 3 };  // DIV #3,R2
    Prepare(tb, PROGRAM, 2);
    tb.CPU()->SetReg(2, 0);
    tb.CPU()->SetReg(3, 20);

    tb.Run();

    ASSERT_EQ(6, tb.CPU()->GetReg(2)) << L"quotient";
    ASSERT_EQ(2, tb.CPU()->GetReg(3)) << L"remainder";
    ASSERT_EQ(0, tb.GetFlags()) << L"flags";
}

TEST(ProcessorControlTests, Processor_DIV_Negative)
{
    // -20 / 3 = -6, remainder -2
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0071227, 3 };
    Prepare(tb, PROGRAM, 2);
    tb.CPU()->SetReg(2, 0xFFFF);
    tb.CPU()->SetReg(3, 0xFFEC);

    tb.Run();

    ASSERT_EQ(0xFFFA, tb.CPU()->GetReg(2)) << L"quotient";
    ASSERT_EQ(0xFFFE, tb.CPU()->GetReg(3)) << L"remainder";
    ASSERT_EQ(TF_N, tb.GetFlags()) << L"flags";
}

TEST(ProcessorControlTests, Processor_DIV_ByZero)
{
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0071227, 0 };
    Prepare(tb, PROGRAM, 2);
    tb.CPU()->SetReg(2, 0);
    tb.CPU()->SetReg(3, 20);

    tb.Run();

    ASSERT_EQ(0, tb.CPU()->GetReg(2)) << L"R2 is unchanged";
    ASSERT_EQ(20, tb.CPU()->GetReg(3)) << L"R3 is unchanged";
    ASSERT_EQ(TF_V | TF_C, tb.GetFlags()) << L"flags";
}

TEST(ProcessorControlTests, Processor_DIV_Overflow)
{
    // 0x00010000 / 1 = 65536 does not fit in 16 bits: V is set, the registers stay
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0071227, 1 };
    Prepare(tb, PROGRAM, 2);
    tb.CPU()->SetReg(2, 1);
    tb.CPU()->SetReg(3, 0);

    tb.Run();

    ASSERT_EQ(1, tb.CPU()->GetReg(2)) << L"R2 is unchanged";
    ASSERT_EQ(0, tb.CPU()->GetReg(3)) << L"R3 is unchanged";
    ASSERT_EQ(TF_V, tb.GetFlags() & TF_V) << L"V";
}

TEST(ProcessorControlTests, Processor_ASH)
{
    // The shift count is the low 6 bits of the source, signed: positive = left
    struct AshCase
    {
        uint16_t count;
        uint16_t in;
        uint16_t out;
        uint16_t flags;
    };
    static const AshCase CASES[] =
        {
            {.count = 2, .in = 0x0001, .out = 0x0004, .flags = 0},
            {.count = 0177777, .in = 0x0004, .out = 0x0002, .flags = 0},            // -1: right by one
            {.count = 1, .in = 0x8000, .out = 0x0000, .flags = TF_Z | TF_V | TF_C}, // the sign changes, the bit goes to C
            {.count = 1, .in = 0x4000, .out = 0x8000, .flags = TF_N | TF_V},        // the sign changes
            {.count = 0177777, .in = 0x8000, .out = 0xC000, .flags = TF_N},         // arithmetic shift keeps the sign
            {.count = 0177777, .in = 0x0001, .out = 0x0000, .flags = TF_Z | TF_C},  // the shifted out bit goes to C
            {.count = 0, .in = 0x1234, .out = 0x1234, .flags = 0},
    };
    for (const auto& c : CASES)
    {
        TestBoard tb;
        const uint16_t PROGRAM[] = { 0072027, c.count };  // ASH #n,R0
        Prepare(tb, PROGRAM, 2);
        tb.CPU()->SetReg(0, c.in);

        tb.Run();

        wchar_t msg[60];
        std::swprintf(msg, std::size(msg), L"ASH #%o,R0 with R0=%o", static_cast<unsigned int>(c.count), static_cast<unsigned int>(c.in));
        ASSERT_EQ(c.out, tb.CPU()->GetReg(0)) << msg;
        ASSERT_EQ(c.flags, tb.GetFlags()) << msg;
    }
}

TEST(ProcessorControlTests, Processor_ASHC)
{
    // The register pair R0:R1 is shifted as one 32-bit value
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0073027, 4 };  // ASHC #4,R0
    Prepare(tb, PROGRAM, 2);
    tb.CPU()->SetReg(0, 0x0000);
    tb.CPU()->SetReg(1, 0xF001);

    tb.Run();

    ASSERT_EQ(0x000F, tb.CPU()->GetReg(0)) << L"high part";
    ASSERT_EQ(0x0010, tb.CPU()->GetReg(1)) << L"low part";
    ASSERT_EQ(0, tb.GetFlags()) << L"flags";
}

// Instructions with a memory operand: read-modify-write

TEST(ProcessorControlTests, Processor_ReadModifyWriteInMemory)
{
    struct MemoryCase
    {
        const wchar_t* name;
        uint16_t opcode;    // the operand is (R1)
        uint16_t before;
        uint16_t after;
        uint16_t flags;
    };
    static const MemoryCase CASES[] =
        {
            {.name = L"INC (R1)", .opcode = 0005211, .before = 0x0005, .after = 0x0006, .flags = 0},
            {.name = L"DEC (R1)", .opcode = 0005311, .before = 0x0000, .after = 0xFFFF, .flags = TF_N},
            {.name = L"CLR (R1)", .opcode = 0005011, .before = 0x1234, .after = 0x0000, .flags = TF_Z},
            {.name = L"COM (R1)", .opcode = 0005111, .before = 0x00FF, .after = 0xFF00, .flags = TF_N | TF_C},
            {.name = L"NEG (R1)", .opcode = 0005411, .before = 0x0001, .after = 0xFFFF, .flags = TF_N | TF_C},
            {.name = L"TST (R1)", .opcode = 0005711, .before = 0x8000, .after = 0x8000, .flags = TF_N},
            {.name = L"ASL (R1)", .opcode = 0006311, .before = 0x4000, .after = 0x8000, .flags = TF_N | TF_V},
            {.name = L"ASR (R1)", .opcode = 0006211, .before = 0x0001, .after = 0x0000, .flags = TF_Z | TF_C | TF_V},
            {.name = L"SWAB (R1)", .opcode = 0000311, .before = 0x1234, .after = 0x3412, .flags = 0},
            {.name = L"INCB (R1)", .opcode = 0105211, .before = 0x12FF, .after = 0x1200, .flags = TF_Z}, // only the low byte changes
            {.name = L"DECB (R1)", .opcode = 0105311, .before = 0x1200, .after = 0x12FF, .flags = TF_N},
            {.name = L"CLRB (R1)", .opcode = 0105011, .before = 0x1234, .after = 0x1200, .flags = TF_Z},
    };
    for (const auto& c : CASES)
    {
        TestBoard tb;
        Prepare(tb, &c.opcode, 1);
        tb.SetWord(DATA, c.before);
        tb.CPU()->SetReg(1, DATA);

        tb.Run();

        wchar_t fexp[8], msg[60];
        FlagsText(c.flags, fexp);
        std::swprintf(msg, std::size(msg), L"%ls, expected flags %ls", c.name, fexp);
        ASSERT_EQ(c.after, tb.GetWord(DATA)) << msg;
        ASSERT_EQ(c.flags, tb.GetFlags()) << msg;
        ASSERT_EQ(DATA, tb.CPU()->GetReg(1)) << msg;
    }
}

TEST(ProcessorControlTests, Processor_ReadModifyWriteWithAutoModes)
{
    {
        TestBoard tb;
        const uint16_t PROGRAM[] = { 0005221 };  // INC (R1)+
        Prepare(tb, PROGRAM, 1);
        tb.SetWord(DATA, 5);
        tb.CPU()->SetReg(1, DATA);
        tb.Run();
        ASSERT_EQ(6, tb.GetWord(DATA)) << L"INC (R1)+: word";
        ASSERT_EQ(DATA + 2, tb.CPU()->GetReg(1)) << L"INC (R1)+: R1";
    }
    {
        TestBoard tb;
        const uint16_t PROGRAM[] = { 0005241 };  // INC -(R1)
        Prepare(tb, PROGRAM, 1);
        tb.SetWord(DATA, 5);
        tb.CPU()->SetReg(1, DATA + 2);
        tb.Run();
        ASSERT_EQ(6, tb.GetWord(DATA)) << L"INC -(R1): word";
        ASSERT_EQ(DATA, tb.CPU()->GetReg(1)) << L"INC -(R1): R1";
    }
}

TEST(ProcessorControlTests, Processor_ADD_MemoryToMemory)
{
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0061112 };  // ADD (R1),(R2)
    Prepare(tb, PROGRAM, 1);
    tb.SetWord(0200, 0x0100);
    tb.SetWord(0210, 0x0023);
    tb.CPU()->SetReg(1, 0200);
    tb.CPU()->SetReg(2, 0210);
    tb.Run();
    ASSERT_EQ(0x0123, tb.GetWord(0210)) << L"destination";
    ASSERT_EQ(0x0100, tb.GetWord(0200)) << L"source is unchanged";
    ASSERT_EQ(0, tb.GetFlags()) << L"flags";
}

// MARK, MFPS, MTPS

TEST(ProcessorControlTests, Processor_MARK)
{
    // MARK nn: SP = PC + 2 * nn; PC = R5; R5 = pop
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0006402 };  // MARK 2
    Prepare(tb, PROGRAM, 1);
    tb.CPU()->SetReg(5, 02000);
    tb.SetWord(PROG + 2 + 4, 0x1234);

    tb.Run();

    ASSERT_EQ(02000, tb.CPU()->GetPC()) << L"PC = old R5";
    ASSERT_EQ(0x1234, tb.CPU()->GetReg(5)) << L"R5 is popped";
    ASSERT_EQ(PROG + 2 + 4 + 2, tb.CPU()->GetSP()) << L"SP";
}

TEST(ProcessorControlTests, Processor_MFPS)
{
    // R0 = PSW low byte, sign extended; N and Z are set from the byte, V is cleared, C is kept
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0106700 };  // MFPS R0
    Prepare(tb, PROGRAM, 1);
    tb.SetFlags(TF_N | TF_C);  // PSW low byte = 011

    tb.Run();

    ASSERT_EQ(011, tb.CPU()->GetReg(0)) << L"R0";
    ASSERT_EQ(TF_C, tb.GetFlags()) << L"flags";
}

TEST(ProcessorControlTests, Processor_MTPS)
{
    // The low byte of the PSW is loaded from the low byte of the operand
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0106400 };  // MTPS R0
    Prepare(tb, PROGRAM, 1);
    tb.CPU()->SetReg(0, 0xFF05);

    tb.Run();

    ASSERT_EQ(TF_Z | TF_C, tb.GetFlags()) << L"flags = 05";
}
