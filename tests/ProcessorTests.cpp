/*  This file is part of UKNCBTL.
    UKNCBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    UKNCBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
UKNCBTL. If not, see <http://www.gnu.org/licenses/>. */

// ProcessorTests.cpp : tests for the KM1801VM2 instruction execution (CPU, USER mode)
//
// Expected values come from the PDP-11 / KM1801VM2 instruction descriptions, not from the
// emulator output. Cases marked "characterization" only pin the current behavior.
// Programs are placed at PROG, data at DATA; the stack is at STACK.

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

// Two-operand instruction on registers: opcode uses R0 as the source and R1 as the destination
struct BinaryCase
{
    uint16_t opcode;
    uint16_t src;       // R0
    uint16_t dst;       // R1
    uint16_t flagsIn;
    uint16_t dstOut;    // R1 after the instruction
    uint16_t flagsOut;
};

void CheckBinaryCases(const BinaryCase* cases, size_t count)
{
    for (size_t i = 0; i < count; i++)
    {
        const BinaryCase& c = cases[i];
        TestBoard tb;
        uint16_t regs[8] = { c.src, c.dst, 0, 0, 0, 0, STACK, 0 };
        tb.SetRegs(regs);
        tb.SetFlags(c.flagsIn);
        tb.LoadProgram(PROG, &c.opcode, 1);

        tb.Run();

        wchar_t fin[8], fexp[8], msg[100];
        FlagsText(c.flagsIn, fin);
        FlagsText(c.flagsOut, fexp);
        std::swprintf(msg, std::size(msg), L"opcode %06o src %06o dst %06o flags %ls, expected flags %ls", static_cast<unsigned int>(c.opcode), static_cast<unsigned int>(c.src), static_cast<unsigned int>(c.dst), fin, fexp);
        ASSERT_EQ(c.dstOut, tb.CPU()->GetReg(1)) << msg;
        ASSERT_EQ(c.src, tb.CPU()->GetReg(0)) << msg;
        ASSERT_EQ(c.flagsOut, tb.GetFlags()) << msg;
        ASSERT_EQ(PROG + 2, tb.CPU()->GetPC()) << msg;
    }
}

// Single-operand instruction on R0
struct UnaryCase
{
    uint16_t opcode;
    uint16_t in;        // R0
    uint16_t flagsIn;
    uint16_t out;       // R0 after the instruction
    uint16_t flagsOut;
};

void CheckUnaryCases(const UnaryCase* cases, size_t count)
{
    for (size_t i = 0; i < count; i++)
    {
        const UnaryCase& c = cases[i];
        TestBoard tb;
        uint16_t regs[8] = { c.in, 0, 0, 0, 0, 0, STACK, 0 };
        tb.SetRegs(regs);
        tb.SetFlags(c.flagsIn);
        tb.LoadProgram(PROG, &c.opcode, 1);

        tb.Run();

        wchar_t fin[8], fexp[8], msg[100];
        FlagsText(c.flagsIn, fin);
        FlagsText(c.flagsOut, fexp);
        std::swprintf(msg, std::size(msg), L"opcode %06o in %06o flags %ls, expected flags %ls", static_cast<unsigned int>(c.opcode), static_cast<unsigned int>(c.in), fin, fexp);
        ASSERT_EQ(c.out, tb.CPU()->GetReg(0)) << msg;
        ASSERT_EQ(c.flagsOut, tb.GetFlags()) << msg;
        ASSERT_EQ(PROG + 2, tb.CPU()->GetPC()) << msg;
    }
}

}

// Harness checks

TEST(ProcessorTests, Processor_HarnessMemory)
{
    TestBoard tb;
    tb.SetWord(0200, 0x1234);
    tb.SetByte(0203, 0xAB);
    ASSERT_EQ(0xAB00, tb.GetWord(0202)) << L"odd byte is the high byte";
    ASSERT_EQ(0x1234, tb.GetWord(0200)) << L"word";
    ASSERT_EQ(0x34, tb.GetByte(0200)) << L"low byte";
    ASSERT_EQ(0x12, tb.GetByte(0201)) << L"high byte";
    ASSERT_EQ(0xAB, tb.GetByte(0203)) << L"byte at the odd address";
}

TEST(ProcessorTests, Processor_HarnessRunsProgram)
{
    TestBoard tb;
    const uint16_t PROGRAM[] = { 0005200 };  // INC R0
    tb.LoadProgram(PROG, PROGRAM, 1);
    tb.Run();
    ASSERT_EQ(1, tb.CPU()->GetReg(0)) << L"R0";
    ASSERT_EQ(PROG + 2, tb.CPU()->GetPC()) << L"PC";
}

// Two-operand instructions

TEST(ProcessorTests, Processor_MOV)
{
    static const BinaryCase CASES[] =
        {
            {.opcode = 0010001, .src = 0x1234, .dst = 0xFFFF, .flagsIn = 0, .dstOut = 0x1234, .flagsOut = 0},
            {.opcode = 0010001, .src = 0x0000, .dst = 0x1234, .flagsIn = 0, .dstOut = 0x0000, .flagsOut = TF_Z},
            {.opcode = 0010001, .src = 0x8000, .dst = 0x0000, .flagsIn = 0, .dstOut = 0x8000, .flagsOut = TF_N},
            {.opcode = 0010001, .src = 0x1234, .dst = 0x0000, .flagsIn = TF_C, .dstOut = 0x1234, .flagsOut = TF_C}, // C is not affected
            {.opcode = 0010001, .src = 0x1234, .dst = 0x0000, .flagsIn = TF_V, .dstOut = 0x1234, .flagsOut = 0},    // V is cleared
            {.opcode = 0010001, .src = 0x0000, .dst = 0x0000, .flagsIn = TF_N | TF_V, .dstOut = 0x0000, .flagsOut = TF_Z},
    };
    CheckBinaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_ADD)
{
    static const BinaryCase CASES[] =
        {
            {.opcode = 0060001, .src = 0000001, .dst = 0000001, .flagsIn = 0, .dstOut = 0000002, .flagsOut = 0},
            {.opcode = 0060001, .src = 0000001, .dst = 0077777, .flagsIn = 0, .dstOut = 0100000, .flagsOut = TF_N | TF_V},
            {.opcode = 0060001, .src = 0000001, .dst = 0177777, .flagsIn = 0, .dstOut = 0000000, .flagsOut = TF_Z | TF_C},
            {.opcode = 0060001, .src = 0100000, .dst = 0100000, .flagsIn = 0, .dstOut = 0000000, .flagsOut = TF_Z | TF_V | TF_C},
            {.opcode = 0060001, .src = 0000000, .dst = 0000000, .flagsIn = 0, .dstOut = 0000000, .flagsOut = TF_Z},
            {.opcode = 0060001, .src = 0177777, .dst = 0177777, .flagsIn = 0, .dstOut = 0177776, .flagsOut = TF_N | TF_C},
            {.opcode = 0060001, .src = 0000002, .dst = 0000003, .flagsIn = TF_C | TF_V | TF_N | TF_Z, .dstOut = 0000005, .flagsOut = 0}, // all flags are recalculated
    };
    CheckBinaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_SUB)
{
    // dst = dst - src; C is set on borrow
    static const BinaryCase CASES[] =
        {
            {.opcode = 0160001, .src = 0000003, .dst = 0000005, .flagsIn = 0, .dstOut = 0000002, .flagsOut = 0},
            {.opcode = 0160001, .src = 0000005, .dst = 0000003, .flagsIn = 0, .dstOut = 0177776, .flagsOut = TF_N | TF_C},
            {.opcode = 0160001, .src = 0000001, .dst = 0100000, .flagsIn = 0, .dstOut = 0077777, .flagsOut = TF_V},
            {.opcode = 0160001, .src = 0177777, .dst = 0077777, .flagsIn = 0, .dstOut = 0100000, .flagsOut = TF_N | TF_V | TF_C},
            {.opcode = 0160001, .src = 0000007, .dst = 0000007, .flagsIn = 0, .dstOut = 0000000, .flagsOut = TF_Z},
            {.opcode = 0160001, .src = 0100000, .dst = 0000000, .flagsIn = 0, .dstOut = 0100000, .flagsOut = TF_N | TF_V | TF_C},
    };
    CheckBinaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_CMP)
{
    // flags of src - dst, nothing is stored
    static const BinaryCase CASES[] =
        {
            {.opcode = 0020001, .src = 0000005, .dst = 0000003, .flagsIn = 0, .dstOut = 0000003, .flagsOut = 0},
            {.opcode = 0020001, .src = 0000003, .dst = 0000005, .flagsIn = 0, .dstOut = 0000005, .flagsOut = TF_N | TF_C},
            {.opcode = 0020001, .src = 0000007, .dst = 0000007, .flagsIn = 0, .dstOut = 0000007, .flagsOut = TF_Z},
            {.opcode = 0020001, .src = 0100000, .dst = 0000001, .flagsIn = 0, .dstOut = 0000001, .flagsOut = TF_V},
            {.opcode = 0020001, .src = 0077777, .dst = 0177777, .flagsIn = 0, .dstOut = 0177777, .flagsOut = TF_N | TF_V | TF_C},
    };
    CheckBinaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_BIT)
{
    static const BinaryCase CASES[] =
        {
            {.opcode = 0030001, .src = 0170360, .dst = 0007417, .flagsIn = 0, .dstOut = 0007417, .flagsOut = TF_Z},
            {.opcode = 0030001, .src = 0100000, .dst = 0100001, .flagsIn = 0, .dstOut = 0100001, .flagsOut = TF_N},
            {.opcode = 0030001, .src = 0000001, .dst = 0000003, .flagsIn = TF_C, .dstOut = 0000003, .flagsOut = TF_C}, // C is not affected
            {.opcode = 0030001, .src = 0000001, .dst = 0000003, .flagsIn = TF_V, .dstOut = 0000003, .flagsOut = 0},    // V is cleared
    };
    CheckBinaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_BIC)
{
    static const BinaryCase CASES[] =
        {
            {.opcode = 0040001, .src = 0xFF00, .dst = 0x1234, .flagsIn = 0, .dstOut = 0x0034, .flagsOut = 0},
            {.opcode = 0040001, .src = 0xFFFF, .dst = 0x1234, .flagsIn = 0, .dstOut = 0x0000, .flagsOut = TF_Z},
            {.opcode = 0040001, .src = 0x0001, .dst = 0x8001, .flagsIn = TF_C, .dstOut = 0x8000, .flagsOut = TF_N | TF_C},
            {.opcode = 0040001, .src = 0x0000, .dst = 0x1234, .flagsIn = TF_V, .dstOut = 0x1234, .flagsOut = 0},
    };
    CheckBinaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_BIS)
{
    static const BinaryCase CASES[] =
        {
            {.opcode = 0050001, .src = 0x00FF, .dst = 0x1200, .flagsIn = 0, .dstOut = 0x12FF, .flagsOut = 0},
            {.opcode = 0050001, .src = 0x0000, .dst = 0x0000, .flagsIn = 0, .dstOut = 0x0000, .flagsOut = TF_Z},
            {.opcode = 0050001, .src = 0x8000, .dst = 0x0001, .flagsIn = TF_C, .dstOut = 0x8001, .flagsOut = TF_N | TF_C},
            {.opcode = 0050001, .src = 0x0001, .dst = 0x0000, .flagsIn = TF_V, .dstOut = 0x0001, .flagsOut = 0},
    };
    CheckBinaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_XOR)
{
    // XOR R0,R1: R1 = R1 ^ R0
    static const BinaryCase CASES[] =
        {
            {.opcode = 0074001, .src = 0x00FF, .dst = 0x0FF0, .flagsIn = 0, .dstOut = 0x0F0F, .flagsOut = 0},
            {.opcode = 0074001, .src = 0x1234, .dst = 0x1234, .flagsIn = 0, .dstOut = 0x0000, .flagsOut = TF_Z},
            {.opcode = 0074001, .src = 0x8000, .dst = 0x0001, .flagsIn = TF_C, .dstOut = 0x8001, .flagsOut = TF_N | TF_C},
            {.opcode = 0074001, .src = 0x0001, .dst = 0x0000, .flagsIn = TF_V, .dstOut = 0x0001, .flagsOut = 0},
    };
    CheckBinaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

// Single-operand instructions

TEST(ProcessorTests, Processor_CLR)
{
    static const UnaryCase CASES[] =
        {
            {.opcode = 0005000, .in = 0x1234, .flagsIn = 0, .out = 0, .flagsOut = TF_Z},
            {.opcode = 0005000, .in = 0xFFFF, .flagsIn = TF_ALL, .out = 0, .flagsOut = TF_Z},
    };
    CheckUnaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_COM)
{
    static const UnaryCase CASES[] =
        {
            {.opcode = 0005100, .in = 0x0000, .flagsIn = 0, .out = 0xFFFF, .flagsOut = TF_N | TF_C},
            {.opcode = 0005100, .in = 0xFFFF, .flagsIn = 0, .out = 0x0000, .flagsOut = TF_Z | TF_C},
            {.opcode = 0005100, .in = 0x00FF, .flagsIn = TF_V, .out = 0xFF00, .flagsOut = TF_N | TF_C},
    };
    CheckUnaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_INC)
{
    // C is not affected
    static const UnaryCase CASES[] =
        {
            {.opcode = 0005200, .in = 0x0000, .flagsIn = 0, .out = 0x0001, .flagsOut = 0},
            {.opcode = 0005200, .in = 0x0000, .flagsIn = TF_C, .out = 0x0001, .flagsOut = TF_C},
            {.opcode = 0005200, .in = 0x7FFF, .flagsIn = 0, .out = 0x8000, .flagsOut = TF_N | TF_V},
            {.opcode = 0005200, .in = 0xFFFF, .flagsIn = 0, .out = 0x0000, .flagsOut = TF_Z},
            {.opcode = 0005200, .in = 0xFFFF, .flagsIn = TF_C, .out = 0x0000, .flagsOut = TF_Z | TF_C},
    };
    CheckUnaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_DEC)
{
    // C is not affected
    static const UnaryCase CASES[] =
        {
            {.opcode = 0005300, .in = 0x0001, .flagsIn = 0, .out = 0x0000, .flagsOut = TF_Z},
            {.opcode = 0005300, .in = 0x0000, .flagsIn = 0, .out = 0xFFFF, .flagsOut = TF_N},
            {.opcode = 0005300, .in = 0x0000, .flagsIn = TF_C, .out = 0xFFFF, .flagsOut = TF_N | TF_C},
            {.opcode = 0005300, .in = 0x8000, .flagsIn = 0, .out = 0x7FFF, .flagsOut = TF_V},
            {.opcode = 0005300, .in = 0x0005, .flagsIn = 0, .out = 0x0004, .flagsOut = 0},
    };
    CheckUnaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_NEG)
{
    static const UnaryCase CASES[] =
        {
            {.opcode = 0005400, .in = 0x0001, .flagsIn = 0, .out = 0xFFFF, .flagsOut = TF_N | TF_C},
            {.opcode = 0005400, .in = 0x0000, .flagsIn = 0, .out = 0x0000, .flagsOut = TF_Z},
            {.opcode = 0005400, .in = 0x8000, .flagsIn = 0, .out = 0x8000, .flagsOut = TF_N | TF_V | TF_C},
            {.opcode = 0005400, .in = 0x0005, .flagsIn = 0, .out = 0xFFFB, .flagsOut = TF_N | TF_C},
            {.opcode = 0005400, .in = 0xFFFF, .flagsIn = 0, .out = 0x0001, .flagsOut = TF_C},
    };
    CheckUnaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_ADC)
{
    static const UnaryCase CASES[] =
        {
            {.opcode = 0005500, .in = 0x0000, .flagsIn = TF_C, .out = 0x0001, .flagsOut = 0},
            {.opcode = 0005500, .in = 0x7FFF, .flagsIn = TF_C, .out = 0x8000, .flagsOut = TF_N | TF_V},
            {.opcode = 0005500, .in = 0xFFFF, .flagsIn = TF_C, .out = 0x0000, .flagsOut = TF_Z | TF_C},
            {.opcode = 0005500, .in = 0xFFFF, .flagsIn = 0, .out = 0xFFFF, .flagsOut = TF_N},
            {.opcode = 0005500, .in = 0x0005, .flagsIn = 0, .out = 0x0005, .flagsOut = 0},
    };
    CheckUnaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_SBC)
{
    static const UnaryCase CASES[] =
        {
            {.opcode = 0005600, .in = 0x0001, .flagsIn = TF_C, .out = 0x0000, .flagsOut = TF_Z},
            {.opcode = 0005600, .in = 0x0000, .flagsIn = TF_C, .out = 0xFFFF, .flagsOut = TF_N | TF_C},
            {.opcode = 0005600, .in = 0x8000, .flagsIn = TF_C, .out = 0x7FFF, .flagsOut = TF_V},
            {.opcode = 0005600, .in = 0x0005, .flagsIn = 0, .out = 0x0005, .flagsOut = 0},
            {.opcode = 0005600, .in = 0x0000, .flagsIn = 0, .out = 0x0000, .flagsOut = TF_Z},
    };
    CheckUnaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_TST)
{
    static const UnaryCase CASES[] =
        {
            {.opcode = 0005700, .in = 0x0000, .flagsIn = 0, .out = 0x0000, .flagsOut = TF_Z},
            {.opcode = 0005700, .in = 0x8000, .flagsIn = 0, .out = 0x8000, .flagsOut = TF_N},
            {.opcode = 0005700, .in = 0x1234, .flagsIn = TF_V | TF_C, .out = 0x1234, .flagsOut = 0}, // V and C are cleared
    };
    CheckUnaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_ROR)
{
    // V = N xor C after the shift
    static const UnaryCase CASES[] =
        {
            {.opcode = 0006000, .in = 0x0001, .flagsIn = 0, .out = 0x0000, .flagsOut = TF_Z | TF_C | TF_V},
            {.opcode = 0006000, .in = 0x0000, .flagsIn = TF_C, .out = 0x8000, .flagsOut = TF_N | TF_V},
            {.opcode = 0006000, .in = 0x0002, .flagsIn = 0, .out = 0x0001, .flagsOut = 0},
            {.opcode = 0006000, .in = 0x0003, .flagsIn = TF_C, .out = 0x8001, .flagsOut = TF_N | TF_C},
    };
    CheckUnaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_ROL)
{
    static const UnaryCase CASES[] =
        {
            {.opcode = 0006100, .in = 0x8000, .flagsIn = 0, .out = 0x0000, .flagsOut = TF_Z | TF_C | TF_V},
            {.opcode = 0006100, .in = 0x0000, .flagsIn = TF_C, .out = 0x0001, .flagsOut = 0},
            {.opcode = 0006100, .in = 0x4000, .flagsIn = 0, .out = 0x8000, .flagsOut = TF_N | TF_V},
            {.opcode = 0006100, .in = 0x8000, .flagsIn = TF_C, .out = 0x0001, .flagsOut = TF_C | TF_V},
    };
    CheckUnaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_ASR)
{
    // the sign bit is kept
    static const UnaryCase CASES[] =
        {
            {.opcode = 0006200, .in = 0x0001, .flagsIn = 0, .out = 0x0000, .flagsOut = TF_Z | TF_C | TF_V},
            {.opcode = 0006200, .in = 0x8000, .flagsIn = 0, .out = 0xC000, .flagsOut = TF_N | TF_V},
            {.opcode = 0006200, .in = 0x8001, .flagsIn = 0, .out = 0xC000, .flagsOut = TF_N | TF_C},
            {.opcode = 0006200, .in = 0x0004, .flagsIn = 0, .out = 0x0002, .flagsOut = 0},
    };
    CheckUnaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_ASL)
{
    static const UnaryCase CASES[] =
        {
            {.opcode = 0006300, .in = 0x8000, .flagsIn = 0, .out = 0x0000, .flagsOut = TF_Z | TF_C | TF_V},
            {.opcode = 0006300, .in = 0x4000, .flagsIn = 0, .out = 0x8000, .flagsOut = TF_N | TF_V},
            {.opcode = 0006300, .in = 0x0001, .flagsIn = 0, .out = 0x0002, .flagsOut = 0},
            {.opcode = 0006300, .in = 0xC000, .flagsIn = 0, .out = 0x8000, .flagsOut = TF_N | TF_C},
    };
    CheckUnaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_SWAB)
{
    // N and Z are calculated from the low byte of the result
    static const UnaryCase CASES[] =
        {
            {.opcode = 0000300, .in = 0x1234, .flagsIn = 0, .out = 0x3412, .flagsOut = 0},
            {.opcode = 0000300, .in = 0x0080, .flagsIn = 0, .out = 0x8000, .flagsOut = TF_Z},
            {.opcode = 0000300, .in = 0x8000, .flagsIn = 0, .out = 0x0080, .flagsOut = TF_N},
            {.opcode = 0000300, .in = 0x1234, .flagsIn = TF_V | TF_C, .out = 0x3412, .flagsOut = 0},
    };
    CheckUnaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_SXT)
{
    // R0 = N ? 177777 : 0; Z = !N; V = 0; C is not affected
    static const UnaryCase CASES[] =
        {
            {.opcode = 0006700, .in = 0x1234, .flagsIn = TF_N, .out = 0xFFFF, .flagsOut = TF_N},
            {.opcode = 0006700, .in = 0x1234, .flagsIn = 0, .out = 0x0000, .flagsOut = TF_Z},
            {.opcode = 0006700, .in = 0x1234, .flagsIn = TF_C, .out = 0x0000, .flagsOut = TF_Z | TF_C},
            {.opcode = 0006700, .in = 0x1234, .flagsIn = TF_N | TF_V, .out = 0xFFFF, .flagsOut = TF_N},
    };
    CheckUnaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

// Byte instructions on registers: only the low byte is affected

TEST(ProcessorTests, Processor_ByteInstructionsOnRegisters)
{
    static const UnaryCase CASES[] =
        {
            {.opcode = 0105000, .in = 0x1234, .flagsIn = 0, .out = 0x1200, .flagsOut = TF_Z},        // CLRB
            {.opcode = 0105100, .in = 0x1200, .flagsIn = 0, .out = 0x12FF, .flagsOut = TF_N | TF_C}, // COMB
            {.opcode = 0105200, .in = 0x12FF, .flagsIn = 0, .out = 0x1200, .flagsOut = TF_Z},        // INCB
            {.opcode = 0105200, .in = 0x127F, .flagsIn = 0, .out = 0x1280, .flagsOut = TF_N | TF_V},
            {.opcode = 0105300, .in = 0x1280, .flagsIn = 0, .out = 0x127F, .flagsOut = TF_V}, // DECB
            {.opcode = 0105300, .in = 0x1200, .flagsIn = 0, .out = 0x12FF, .flagsOut = TF_N},
            {.opcode = 0105400, .in = 0x1201, .flagsIn = 0, .out = 0x12FF, .flagsOut = TF_N | TF_C}, // NEGB
            {.opcode = 0105700, .in = 0x1280, .flagsIn = 0, .out = 0x1280, .flagsOut = TF_N},        // TSTB
            {.opcode = 0105700, .in = 0x1200, .flagsIn = 0, .out = 0x1200, .flagsOut = TF_Z},
            {.opcode = 0106300, .in = 0x1280, .flagsIn = 0, .out = 0x1200, .flagsOut = TF_Z | TF_C | TF_V}, // ASLB
            {.opcode = 0106200, .in = 0x1281, .flagsIn = 0, .out = 0x12C0, .flagsOut = TF_N | TF_C},        // ASRB
            {.opcode = 0106000, .in = 0x1201, .flagsIn = 0, .out = 0x1200, .flagsOut = TF_Z | TF_C | TF_V}, // RORB
            {.opcode = 0106100, .in = 0x1280, .flagsIn = 0, .out = 0x1200, .flagsOut = TF_Z | TF_C | TF_V}, // ROLB
    };
    CheckUnaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_MOVB_ToRegisterExtendsSign)
{
    static const BinaryCase CASES[] =
        {
            {.opcode = 0110001, .src = 0x0080, .dst = 0x0000, .flagsIn = 0, .dstOut = 0xFF80, .flagsOut = TF_N},
            {.opcode = 0110001, .src = 0x1234, .dst = 0xFFFF, .flagsIn = 0, .dstOut = 0x0034, .flagsOut = 0},
            {.opcode = 0110001, .src = 0x1200, .dst = 0xFFFF, .flagsIn = 0, .dstOut = 0x0000, .flagsOut = TF_Z},
    };
    CheckBinaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(ProcessorTests, Processor_CMPB_BITB_BICB_BISB)
{
    static const BinaryCase CASES[] =
        {
            {.opcode = 0120001, .src = 0x1205, .dst = 0x9903, .flagsIn = 0, .dstOut = 0x9903, .flagsOut = 0}, // CMPB 5 - 3
            {.opcode = 0120001, .src = 0x1203, .dst = 0x9905, .flagsIn = 0, .dstOut = 0x9905, .flagsOut = TF_N | TF_C},
            {.opcode = 0120001, .src = 0x1280, .dst = 0x9901, .flagsIn = 0, .dstOut = 0x9901, .flagsOut = TF_V}, // 0200 - 1 overflows
            {.opcode = 0130001, .src = 0x1280, .dst = 0x9980, .flagsIn = 0, .dstOut = 0x9980, .flagsOut = TF_N}, // BITB
            {.opcode = 0130001, .src = 0x1201, .dst = 0x9902, .flagsIn = 0, .dstOut = 0x9902, .flagsOut = TF_Z},
            {.opcode = 0140001, .src = 0x120F, .dst = 0x99FF, .flagsIn = 0, .dstOut = 0x99F0, .flagsOut = TF_N}, // BICB: the high byte stays
            {.opcode = 0150001, .src = 0x120F, .dst = 0x99F0, .flagsIn = 0, .dstOut = 0x99FF, .flagsOut = TF_N}, // BISB
    };
    CheckBinaryCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}
