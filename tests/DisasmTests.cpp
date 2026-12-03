/*  This file is part of UKNCBTL.
    UKNCBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    UKNCBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
UKNCBTL. If not, see <http://www.gnu.org/licenses/>. */

// DisasmTests.cpp : tests for the KM1801VM2 disassembler
//
// Expected values come from the PDP-11 / KM1801VM2 instruction encoding, not from the
// emulator output. Cases marked "characterization" only pin the current behavior.

#include <gtest/gtest.h>
#include <cwchar>
#include <iterator>
#include "emubase/Emubase.h"
#include <cstdint>

namespace
{

struct DisasmCase
{
    uint16_t addr;          // address of the instruction
    uint16_t words[3];      // instruction words, zero padded
    const wchar_t* instr;     // expected mnemonic
    const wchar_t* arg;       // expected arguments
    unsigned int length;    // expected length in words
};

void CheckCases(const DisasmCase* cases, size_t count)
{
    for (size_t i = 0; i < count; i++)
    {
        const DisasmCase& c = cases[i];

        wchar_t msg[80];
        std::swprintf(msg, std::size(msg), L"opcode %06o at %06o", static_cast<unsigned int>(c.words[0]), static_cast<unsigned int>(c.addr));

        const auto DECODED = DisassembleInstruction(c.words, c.addr);
        ASSERT_TRUE(DECODED.has_value()) << msg;
        ASSERT_STREQ(c.instr, DECODED->mnemonic.c_str()) << msg;
        ASSERT_STREQ(c.arg, DECODED->argument.c_str()) << msg;
        ASSERT_EQ(c.length, static_cast<unsigned int>(DECODED->length)) << msg;
    }
}

struct JumpCase
{
    uint16_t words[2];
    int delta;
};

void CheckJumpCases(const JumpCase* cases, size_t count)
{
    for (size_t i = 0; i < count; i++)
    {
        wchar_t msg[40];
        std::swprintf(msg, std::size(msg), L"opcode %06o", static_cast<unsigned int>(cases[i].words[0]));
        const auto DELTA = Disasm_CheckForJump(cases[i].words, 01000);  // address does not matter here
        ASSERT_TRUE(DELTA.has_value()) << msg;
        ASSERT_EQ(cases[i].delta, *DELTA) << msg;
    }
}

struct AbsoluteJumpCase
{
    uint16_t addr;          // address of the instruction
    uint16_t words[2];
    int delta;              // the distance in words from the instruction to the target
};

void CheckAbsoluteJumpCases(const AbsoluteJumpCase* cases, size_t count)
{
    for (size_t i = 0; i < count; i++)
    {
        wchar_t msg[60];
        std::swprintf(msg, std::size(msg), L"opcode %06o at %06o", static_cast<unsigned int>(cases[i].words[0]), static_cast<unsigned int>(cases[i].addr));
        const auto DELTA = Disasm_CheckForJump(cases[i].words, cases[i].addr);
        ASSERT_TRUE(DELTA.has_value()) << msg;
        ASSERT_EQ(cases[i].delta, *DELTA) << msg;
    }
}

}

TEST(DisasmTests, Disasm_NoOperandInstructions)
{
    static const DisasmCase CASES[] =
        {
            {.addr = 01000, .words = {0000000}, .instr = L"HALT", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000001}, .instr = L"WAIT", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000002}, .instr = L"RTI", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000003}, .instr = L"BPT", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000004}, .instr = L"IOT", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000005}, .instr = L"RESET", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000006}, .instr = L"RTT", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000240}, .instr = L"NOP", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000241}, .instr = L"CLC", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000242}, .instr = L"CLV", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000243}, .instr = L"CLVC", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000244}, .instr = L"CLZ", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000250}, .instr = L"CLN", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000257}, .instr = L"CCC", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000261}, .instr = L"SEC", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000262}, .instr = L"SEV", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000264}, .instr = L"SEZ", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000270}, .instr = L"SEN", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000277}, .instr = L"SCC", .arg = L"", .length = 1},
    };
    CheckCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_AllConditionCodeInstructions)
{
    // CLx / SEx: bit 4 = set/clear, bits 3..0 = N, Z, V, C; the mnemonic lists the flags as NZVC
    for (int set = 0; set < 2; set++)
    {
        for (int flags = 1; flags < 16; flags++)
        {
            uint16_t memory[2] = {static_cast<uint16_t>(0000240 | ((set != 0) ? 020 : 0) | flags), 0};

            std::wstring expected;
            expected = (set != 0) ? L"SE" : L"CL";
            if ((flags & 010) != 0)
            {
                expected += L'N';
            }
            if ((flags & 004) != 0)
            {
                expected += L'Z';
            }
            if ((flags & 002) != 0)
            {
                expected += L'V';
            }
            if ((flags & 001) != 0)
            {
                expected += L'C';
            }
            if (flags == 017)
            {
                expected = (set != 0) ? L"SCC" : L"CCC"; // all four flags
            }

            wchar_t msg[40];
            std::swprintf(msg, std::size(msg), L"opcode %06o", static_cast<unsigned int>(memory[0]));
            const auto DECODED = DisassembleInstruction(memory, 01000);
            ASSERT_TRUE(DECODED.has_value()) << msg;
            ASSERT_STREQ(expected.c_str(), DECODED->mnemonic.c_str()) << msg;
        }
    }
}

TEST(DisasmTests, Disasm_HaltModeInstructions)
{
    // Special instructions of the KM1801VM2 HALT mode
    static const DisasmCase CASES[] =
        {
            {.addr = 01000, .words = {0000012}, .instr = L"START", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000016}, .instr = L"STEP", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000020}, .instr = L"RSEL", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000021}, .instr = L"MFUS", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000022}, .instr = L"RCPC", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000024}, .instr = L"RCPS", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000031}, .instr = L"MTUS", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000032}, .instr = L"WCPC", .arg = L"", .length = 1},
            {.addr = 01000, .words = {0000034}, .instr = L"WCPS", .arg = L"", .length = 1},
    };
    CheckCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_RtsAndFis)
{
    static const DisasmCase CASES[] =
        {
            {.addr = 01000, .words = {0000200}, .instr = L"RTS", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0000205}, .instr = L"RTS", .arg = L"R5", .length = 1},
            {.addr = 01000, .words = {0000206}, .instr = L"RTS", .arg = L"SP", .length = 1},
            {.addr = 01000, .words = {0000207}, .instr = L"RETURN", .arg = L"", .length = 1}, // RTS PC
            {.addr = 01000, .words = {0075000}, .instr = L"FADD", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0075015}, .instr = L"FSUB", .arg = L"R5", .length = 1},
            {.addr = 01000, .words = {0075022}, .instr = L"FMUL", .arg = L"R2", .length = 1},
            {.addr = 01000, .words = {0075033}, .instr = L"FDIV", .arg = L"R3", .length = 1},
    };
    CheckCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_AddressingModes)
{
    // Every mode of the destination operand, using CLR
    static const DisasmCase CASES[] =
        {
            {.addr = 01000, .words = {0005000}, .instr = L"CLR", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0005011}, .instr = L"CLR", .arg = L"(R1)", .length = 1},
            {.addr = 01000, .words = {0005022}, .instr = L"CLR", .arg = L"(R2)+", .length = 1},
            {.addr = 01000, .words = {0005033}, .instr = L"CLR", .arg = L"@(R3)+", .length = 1},
            {.addr = 01000, .words = {0005044}, .instr = L"CLR", .arg = L"-(R4)", .length = 1},
            {.addr = 01000, .words = {0005055}, .instr = L"CLR", .arg = L"@-(R5)", .length = 1},
            {.addr = 01000, .words = {0005061, 0001000}, .instr = L"CLR", .arg = L"001000(R1)", .length = 2},
            {.addr = 01000, .words = {0005072, 0001000}, .instr = L"CLR", .arg = L"@001000(R2)", .length = 2},
            {.addr = 01000, .words = {0005026}, .instr = L"CLR", .arg = L"(SP)+", .length = 1},
            {.addr = 01000, .words = {0005046}, .instr = L"CLR", .arg = L"-(SP)", .length = 1},
    };
    CheckCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_AddressingModesOfPC)
{
    static const DisasmCase CASES[] =
        {
            {.addr = 01000, .words = {0005007}, .instr = L"CLR", .arg = L"PC", .length = 1},
            {.addr = 01000, .words = {0005017}, .instr = L"CLR", .arg = L"(PC)", .length = 1},
            {.addr = 01000, .words = {0005027, 0000123}, .instr = L"CLR", .arg = L"#000123", .length = 2},  // immediate
            {.addr = 01000, .words = {0005037, 0177564}, .instr = L"CLR", .arg = L"@#177564", .length = 2}, // absolute
            {.addr = 01000, .words = {0005047}, .instr = L"CLR", .arg = L"-(PC)", .length = 1},
            {.addr = 01000, .words = {0005057}, .instr = L"CLR", .arg = L"@-(PC)", .length = 1},
            // relative: PC after fetching the offset word is 001004, plus offset 10
            {.addr = 01000, .words = {0005067, 0000010}, .instr = L"CLR", .arg = L"001014", .length = 2},
            {.addr = 01000, .words = {0005077, 0000010}, .instr = L"CLR", .arg = L"@001014", .length = 2},
            // negative offset
            {.addr = 01000, .words = {0005067, 0177770}, .instr = L"CLR", .arg = L"000774", .length = 2},
    };
    CheckCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_SingleOperandInstructions)
{
    static const DisasmCase CASES[] =
        {
            {.addr = 01000, .words = {0000111}, .instr = L"JMP", .arg = L"(R1)", .length = 1},
            {.addr = 01000, .words = {0000302}, .instr = L"SWAB", .arg = L"R2", .length = 1},
            {.addr = 01000, .words = {0005000}, .instr = L"CLR", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0005100}, .instr = L"COM", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0005200}, .instr = L"INC", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0005300}, .instr = L"DEC", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0005400}, .instr = L"NEG", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0005500}, .instr = L"ADC", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0005600}, .instr = L"SBC", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0005700}, .instr = L"TST", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0006000}, .instr = L"ROR", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0006100}, .instr = L"ROL", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0006200}, .instr = L"ASR", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0006300}, .instr = L"ASL", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0006700}, .instr = L"SXT", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0106400}, .instr = L"MTPS", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0106700}, .instr = L"MFPS", .arg = L"R0", .length = 1},
            // byte variants
            {.addr = 01000, .words = {0105000}, .instr = L"CLRB", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0105100}, .instr = L"COMB", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0105200}, .instr = L"INCB", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0105300}, .instr = L"DECB", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0105400}, .instr = L"NEGB", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0105500}, .instr = L"ADCB", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0105600}, .instr = L"SBCB", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0105700}, .instr = L"TSTB", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0106000}, .instr = L"RORB", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0106100}, .instr = L"ROLB", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0106200}, .instr = L"ASRB", .arg = L"R0", .length = 1},
            {.addr = 01000, .words = {0106300}, .instr = L"ASLB", .arg = L"R0", .length = 1},
    };
    CheckCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_TwoOperandInstructions)
{
    static const DisasmCase CASES[] =
        {
            {.addr = 01000, .words = {0010001}, .instr = L"MOV", .arg = L"R0, R1", .length = 1},
            {.addr = 01000, .words = {0020001}, .instr = L"CMP", .arg = L"R0, R1", .length = 1},
            {.addr = 01000, .words = {0030001}, .instr = L"BIT", .arg = L"R0, R1", .length = 1},
            {.addr = 01000, .words = {0040001}, .instr = L"BIC", .arg = L"R0, R1", .length = 1},
            {.addr = 01000, .words = {0050001}, .instr = L"BIS", .arg = L"R0, R1", .length = 1},
            {.addr = 01000, .words = {0060001}, .instr = L"ADD", .arg = L"R0, R1", .length = 1},
            {.addr = 01000, .words = {0160001}, .instr = L"SUB", .arg = L"R0, R1", .length = 1},
            {.addr = 01000, .words = {0110001}, .instr = L"MOVB", .arg = L"R0, R1", .length = 1},
            {.addr = 01000, .words = {0120001}, .instr = L"CMPB", .arg = L"R0, R1", .length = 1},
            {.addr = 01000, .words = {0130001}, .instr = L"BITB", .arg = L"R0, R1", .length = 1},
            {.addr = 01000, .words = {0140001}, .instr = L"BICB", .arg = L"R0, R1", .length = 1},
            {.addr = 01000, .words = {0150001}, .instr = L"BISB", .arg = L"R0, R1", .length = 1},
            {.addr = 01000, .words = {0012243}, .instr = L"MOV", .arg = L"(R2)+, -(R3)", .length = 1},
    };
    CheckCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_TwoOperandInstructionsWithExtraWords)
{
    static const DisasmCase CASES[] =
        {
            // source immediate
            {.addr = 01000, .words = {0012700, 0000123}, .instr = L"MOV", .arg = L"#000123, R0", .length = 2},
            // destination absolute
            {.addr = 01000, .words = {0010037, 0177564}, .instr = L"MOV", .arg = L"R0, @#177564", .length = 2},
            // both operands take a word
            {.addr = 01000, .words = {0016162, 0000010, 0000020}, .instr = L"MOV", .arg = L"000010(R1), 000020(R2)", .length = 3},
            {.addr = 01000, .words = {0012761, 0000001, 0000002}, .instr = L"MOV", .arg = L"#000001, 000002(R1)", .length = 3},
            // both operands relative: PC is 001004 for the source and 001006 for the destination
            {.addr = 01000, .words = {0016767, 0000010, 0000020}, .instr = L"MOV", .arg = L"001014, 001026", .length = 3},
            {.addr = 01000, .words = {0066767, 0000010, 0000020}, .instr = L"ADD", .arg = L"001014, 001026", .length = 3},
    };
    CheckCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_PushAndPopAreShownAsMov)
{
    static const DisasmCase CASES[] =
        {
            {.addr = 01000, .words = {0010046}, .instr = L"MOV", .arg = L"R0, -(SP)", .length = 1}, // PUSH is shown as a regular MOV
            {.addr = 01000, .words = {0012600}, .instr = L"MOV", .arg = L"(SP)+, R0", .length = 1}, // POP is shown as a regular MOV
            {.addr = 01000, .words = {0110046}, .instr = L"MOVB", .arg = L"R0, -(SP)", .length = 1},
            {.addr = 01000, .words = {0112600}, .instr = L"MOVB", .arg = L"(SP)+, R0", .length = 1},
    };
    CheckCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_Branches)
{
    // Offset +1 word from the address 001000: target = 001000 + 2 + 2 = 001004
    static const DisasmCase CASES[] =
        {
            {.addr = 01000, .words = {0000401}, .instr = L"BR", .arg = L"001004", .length = 1},
            {.addr = 01000, .words = {0001001}, .instr = L"BNE", .arg = L"001004", .length = 1},
            {.addr = 01000, .words = {0001401}, .instr = L"BEQ", .arg = L"001004", .length = 1},
            {.addr = 01000, .words = {0002001}, .instr = L"BGE", .arg = L"001004", .length = 1},
            {.addr = 01000, .words = {0002401}, .instr = L"BLT", .arg = L"001004", .length = 1},
            {.addr = 01000, .words = {0003001}, .instr = L"BGT", .arg = L"001004", .length = 1},
            {.addr = 01000, .words = {0003401}, .instr = L"BLE", .arg = L"001004", .length = 1},
            {.addr = 01000, .words = {0100001}, .instr = L"BPL", .arg = L"001004", .length = 1},
            {.addr = 01000, .words = {0100401}, .instr = L"BMI", .arg = L"001004", .length = 1},
            {.addr = 01000, .words = {0101001}, .instr = L"BHI", .arg = L"001004", .length = 1},
            {.addr = 01000, .words = {0101401}, .instr = L"BLOS", .arg = L"001004", .length = 1},
            {.addr = 01000, .words = {0102001}, .instr = L"BVC", .arg = L"001004", .length = 1},
            {.addr = 01000, .words = {0102401}, .instr = L"BVS", .arg = L"001004", .length = 1},
            {.addr = 01000, .words = {0103001}, .instr = L"BHIS", .arg = L"001004", .length = 1}, // same opcode as BCC
            {.addr = 01000, .words = {0103401}, .instr = L"BLO", .arg = L"001004", .length = 1},  // same opcode as BCS
    };
    CheckCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_BranchOffsets)
{
    static const DisasmCase CASES[] =
        {
            {.addr = 01000, .words = {0000400}, .instr = L"BR", .arg = L"001002", .length = 1}, // offset 0: next instruction
            {.addr = 01000, .words = {0000777}, .instr = L"BR", .arg = L"001000", .length = 1}, // offset -1: itself
            {.addr = 01000, .words = {0000776}, .instr = L"BR", .arg = L"000776", .length = 1}, // offset -2
            {.addr = 01000, .words = {0000577}, .instr = L"BR", .arg = L"001400", .length = 1}, // offset +127, the maximum
            {.addr = 01000, .words = {0000600}, .instr = L"BR", .arg = L"000402", .length = 1}, // offset -128, the minimum
            {.addr = 00100, .words = {0000403}, .instr = L"BR", .arg = L"000110", .length = 1}, // other base address
    };
    CheckCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_EmtAndTrap)
{
    static const DisasmCase CASES[] =
        {
            {.addr = 01000, .words = {0104000}, .instr = L"EMT", .arg = L"000", .length = 1},
            {.addr = 01000, .words = {0104012}, .instr = L"EMT", .arg = L"012", .length = 1},
            {.addr = 01000, .words = {0104377}, .instr = L"EMT", .arg = L"377", .length = 1},
            {.addr = 01000, .words = {0104400}, .instr = L"TRAP", .arg = L"000", .length = 1},
            {.addr = 01000, .words = {0104412}, .instr = L"TRAP", .arg = L"012", .length = 1},
            {.addr = 01000, .words = {0104777}, .instr = L"TRAP", .arg = L"377", .length = 1},
    };
    CheckCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_JsrAndCall)
{
    static const DisasmCase CASES[] =
        {
            {.addr = 01000, .words = {0004310}, .instr = L"JSR", .arg = L"R3, (R0)", .length = 1},
            {.addr = 01000, .words = {0004537, 0100000}, .instr = L"JSR", .arg = L"R5, @#100000", .length = 2},
            {.addr = 01000, .words = {0004711}, .instr = L"CALL", .arg = L"(R1)", .length = 1}, // JSR PC,(R1)
            {.addr = 01000, .words = {0004737, 0123456}, .instr = L"CALL", .arg = L"@#123456", .length = 2},
            {.addr = 01000, .words = {0004767, 0000010}, .instr = L"CALL", .arg = L"001014", .length = 2},
    };
    CheckCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_ArithmeticExtensions)
{
    // The register is in bits 8..6, the operand in bits 5..0; the text is "operand, register"
    static const DisasmCase CASES[] =
        {
            {.addr = 01000, .words = {0070102}, .instr = L"MUL", .arg = L"R2, R1", .length = 1},
            {.addr = 01000, .words = {0071102}, .instr = L"DIV", .arg = L"R2, R1", .length = 1},
            {.addr = 01000, .words = {0072102}, .instr = L"ASH", .arg = L"R2, R1", .length = 1},
            {.addr = 01000, .words = {0073102}, .instr = L"ASHC", .arg = L"R2, R1", .length = 1},
            {.addr = 01000, .words = {0070127, 0000005}, .instr = L"MUL", .arg = L"#000005, R1", .length = 2},
            // XOR is the other way around: "register, operand"
            {.addr = 01000, .words = {0074102}, .instr = L"XOR", .arg = L"R1, R2", .length = 1},
    };
    CheckCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_Sob)
{
    // SOB jumps back by nn words: target = address + 2 - 2 * nn
    static const DisasmCase CASES[] =
        {
            {.addr = 01000, .words = {0077103}, .instr = L"SOB", .arg = L"R1, 000774", .length = 1},
            {.addr = 01000, .words = {0077501}, .instr = L"SOB", .arg = L"R5, 001000", .length = 1},
            {.addr = 01000, .words = {0077177}, .instr = L"SOB", .arg = L"R1, 000604", .length = 1}, // maximum nn = 077
    };
    CheckCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_SobTargetBelowZeroWrapsTo16Bits)
{
    // The address is 16-bit: 000000 + 2 - 2 * 3 = -4 = 177774
    static const DisasmCase CASES[] =
        {
            {.addr = 00000, .words = {0077103}, .instr = L"SOB", .arg = L"R1, 177774", .length = 1},
            {.addr = 00002, .words = {0077177}, .instr = L"SOB", .arg = L"R1, 177606", .length = 1}, // 2 + 2 - 126 = -122
    };
    CheckCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_Mark)
{
    // MARK nn: the 6-bit constant nn, not an operand; the instruction is one word long
    static const DisasmCase CASES[] =
        {
            {.addr = 01000, .words = {0006400}, .instr = L"MARK", .arg = L"0", .length = 1},
            {.addr = 01000, .words = {0006405}, .instr = L"MARK", .arg = L"5", .length = 1},
            {.addr = 01000, .words = {0006412}, .instr = L"MARK", .arg = L"12", .length = 1},
            {.addr = 01000, .words = {0006477}, .instr = L"MARK", .arg = L"77", .length = 1},
            // low bits that look like an operand with an extra word: still one word
            {.addr = 01000, .words = {0006427, 0123456}, .instr = L"MARK", .arg = L"27", .length = 1},
            {.addr = 01000, .words = {0006467, 0123456}, .instr = L"MARK", .arg = L"67", .length = 1},
    };
    CheckCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_UnknownInstructions)
{
    // Characterization: the opcodes below have no mnemonic in the disassembler
    static const DisasmCase CASES[] =
        {
            {.addr = 01000, .words = {0000007}, .instr = L"unknown", .arg = L"000007", .length = 1},
            {.addr = 01000, .words = {0170000}, .instr = L"unknown", .arg = L"170000", .length = 1},
    };
    CheckCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_CheckForJumpBranches)
{
    // Delta is the distance in words from the instruction to the jump target
    static const JumpCase CASES[] =
        {
            {.words = {0000401}, .delta = 2},    // BR +1
            {.words = {0000400}, .delta = 1},    // BR 0
            {.words = {0000777}, .delta = 0},    // BR -1: itself
            {.words = {0000600}, .delta = -127}, // BR -128
            {.words = {0000577}, .delta = 128},  // BR +127
            {.words = {0001003}, .delta = 4},    // BNE
            {.words = {0003777}, .delta = 0},    // BLE -1
            {.words = {0100001}, .delta = 2},    // BPL
            {.words = {0103401}, .delta = 2},    // BLO
    };
    CheckJumpCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_CheckForJumpSobJmpCall)
{
    static const JumpCase CASES[] =
        {
            {.words = {0077103}, .delta = -2},          // SOB nn=3
            {.words = {0077100}, .delta = 1},           // SOB nn=0
            {.words = {0000167, 0000010}, .delta = 6},  // JMP 001014: (8 + 4) / 2
            {.words = {0004767, 0177770}, .delta = -2}, // CALL back by 8 bytes
    };
    CheckJumpCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_CheckForJumpAllBranches)
{
    // Every conditional branch and BR with the offset +3 words: the target is 4 words ahead
    static const uint16_t OPCODES[] =
    {
        0000403,  // BR
        0001003,  // BNE
        0001403,  // BEQ
        0002003,  // BGE
        0002403,  // BLT
        0003003,  // BGT
        0003403,  // BLE
        0100003,  // BPL
        0100403,  // BMI
        0101003,  // BHI
        0101403,  // BLOS
        0102003,  // BVC
        0102403,  // BVS
        0103003,  // BHIS / BCC
        0103403,  // BLO / BCS
    };
    for (const uint16_t OPCODE : OPCODES)
    {
        wchar_t msg[40];
        std::swprintf(msg, std::size(msg), L"opcode %06o", static_cast<unsigned int>(OPCODE));
        uint16_t memory[2] = { OPCODE, 0 };
        const auto DELTA = Disasm_CheckForJump(memory, 01000);
        ASSERT_TRUE(DELTA.has_value()) << msg;
        ASSERT_EQ(4, *DELTA) << msg;
    }
}

TEST(DisasmTests, Disasm_CheckForJumpSobAndRelativeEdges)
{
    static const JumpCase CASES[] =
        {
            {.words = {0077177}, .delta = -62},             // SOB nn=63, the longest jump back
            {.words = {0000167, 0177774}, .delta = 0},      // JMP to itself: X = -4
            {.words = {0000167, 0177772}, .delta = -1},     // X = -6
            {.words = {0000167, 0100000}, .delta = -16382}, // X = -32768
            {.words = {0004767, 0000000}, .delta = 2},      // CALL to the next instruction
    };
    CheckJumpCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_CheckForJumpJsrOtherRegisters)
{
    // JSR with a link register other than PC and the relative addressing is a static jump like CALL
    static const JumpCase CASES[] =
        {
            {.words = {0004067, 0000000}, .delta = 2},  // JSR R0, next
            {.words = {0004367, 0000000}, .delta = 2},  // JSR R3, next
            {.words = {0004567, 0000010}, .delta = 6},  // JSR R5, +8 bytes: (8 + 4) / 2
            {.words = {0004567, 0177770}, .delta = -2}, // JSR R5, back by 8 bytes
    };
    CheckJumpCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_CheckForJumpAbsolute)
{
    // JMP and CALL with an absolute address: the distance is computed from the address of the instruction
    static const AbsoluteJumpCase CASES[] =
        {
            {.addr = 01000, .words = {0000137, 01100}, .delta = 32},  // JMP @#1100: (01100 - 01000) / 2
            {.addr = 01000, .words = {0004737, 01100}, .delta = 32},  // CALL @#1100
            {.addr = 01000, .words = {0004537, 00500}, .delta = -96}, // JSR R5,@#500: (0500 - 01000) / 2
            {.addr = 01000, .words = {0000137, 00776}, .delta = -1},  // JMP @#776: the previous word
            {.addr = 01000, .words = {0000137, 01002}, .delta = 1},   // JMP @#1002: the next word
    };
    CheckAbsoluteJumpCases(CASES, sizeof(CASES) / sizeof(CASES[0]));
}

TEST(DisasmTests, Disasm_CheckForJumpAbsoluteOddTargetHasNoArrow)
{
    // An odd address is not a valid target of a jump: no arrow
    static const uint16_t CASES[][2] =
    {
        { 0000137, 01001 },  // JMP @#1001
        { 0004737, 01001 },  // CALL @#1001
    };
    for (const auto& words : CASES)
    {
        wchar_t msg[40];
        std::swprintf(msg, std::size(msg), L"opcode %06o", static_cast<unsigned int>(words[0]));
        ASSERT_FALSE(Disasm_CheckForJump(words, 01000).has_value()) << msg;
    }
}

TEST(DisasmTests, Disasm_CheckForJumpRelativeOddTargetHasNoArrow)
{
    // The instruction address is even, so an odd offset gives an odd target: no arrow, as for the absolute form
    static const uint16_t CASES[][2] =
    {
        { 0000167, 0000001 },  // JMP 1(PC)
        { 0004767, 0000003 },  // CALL 3(PC)
        { 0004567, 0177777 },  // JSR R5,-1(PC)
    };
    for (const auto& words : CASES)
    {
        wchar_t msg[40];
        std::swprintf(msg, std::size(msg), L"opcode %06o", static_cast<unsigned int>(words[0]));
        ASSERT_FALSE(Disasm_CheckForJump(words, 01000).has_value()) << msg;
    }
}

TEST(DisasmTests, Disasm_CheckForJumpNotAJump)
{
    static const uint16_t CASES[] =
    {
        0000000,  // HALT
        0004000,  // JSR R0,R0: a register is not a target
        0004511,  // JSR R5,(R1): the target depends on a register
        0000111,  // JMP (R1)
        0000121,  // JMP (R1)+
        0000177,  // JMP @X(PC): the target is in memory
        0010001,  // MOV
        0104000,  // EMT
        0104400,  // TRAP
        0005000,  // CLR
    };
    for (const uint16_t I : CASES)
    {
        wchar_t msg[40];
        std::swprintf(msg, std::size(msg), L"opcode %06o", static_cast<unsigned int>(I));
        uint16_t memory[2] = { I, 0 };
        ASSERT_FALSE(Disasm_CheckForJump(memory, 01000).has_value()) << msg;
    }
}

TEST(DisasmTests, Disasm_FloatToStringNumbers)
{
    struct FloatCase { uint16_t high; uint16_t low; const wchar_t* expected; };
    static const FloatCase CASES[] =
        {
            {.high = 0000000, .low = 0000000, .expected = L"0"},
            {.high = 0040200, .low = 0000000, .expected = L"1"},
            {.high = 0040400, .low = 0000000, .expected = L"2"},
            {.high = 0040500, .low = 0000000, .expected = L"3"},
            {.high = 0040600, .low = 0000000, .expected = L"4"},
            {.high = 0040640, .low = 0000000, .expected = L"5"},
            {.high = 0041040, .low = 0000000, .expected = L"10"},
            {.high = 0041310, .low = 0000000, .expected = L"25"},
            {.high = 0040511, .low = 0007733, .expected = L"3.1415927"}, // PI
            {.high = 0040311, .low = 0007733, .expected = L"1.5707964"}, // PI/2
            {.high = 0040206, .low = 0005222, .expected = L"1.0471976"}, // PI/3
            {.high = 0040111, .low = 0007733, .expected = L"0.7853982"}, // PI/4
            {.high = 0040006, .low = 0005222, .expected = L"0.5235988"}, // PI/6
            {.high = 0040265, .low = 0002363, .expected = L"1.4142135"}, // sqrt(2)
            {.high = 0040455, .low = 0174124, .expected = L"2.7182817"}, // E
            {.high = 0040317, .low = 0015675, .expected = L"1.618034"},  // the golden ratio
            {.high = 0041034, .low = 0164012, .expected = L"9.80665"},   // G, the standard gravity
    };
    for (const auto& i : CASES)
    {
        wchar_t msg[40];
        std::swprintf(msg, std::size(msg), L"float %06o %06o", static_cast<unsigned int>(i.high), static_cast<unsigned int>(i.low));
        const auto VALUE = Disasm_FloatToString(i.high, i.low);
        ASSERT_STREQ(i.expected, VALUE.c_str()) << msg;
    }
}

TEST(DisasmTests, Disasm_FloatToStringLimits)
{
    struct FloatCase { uint16_t high; uint16_t low; const wchar_t* expected; };
    static const FloatCase CASES[] =
        {
            {.high = 0041020, .low = 0000000, .expected = L"9"},  // the example from the manual
            {.high = 0141020, .low = 0000000, .expected = L"-9"}, // sign bit
            {.high = 0100000, .low = 0000000, .expected = L"0"},  // zero exponent is real zero whatever the sign and mantissa
            {.high = 0000177, .low = 0177777, .expected = L"0"},
            {.high = 0000200, .low = 0000000, .expected = L"2.938736e-39"}, // the smallest number
            {.high = 0100200, .low = 0000000, .expected = L"-2.938736e-39"},
            {.high = 0000600, .low = 0000000, .expected = L"1.1754944e-38"}, // exponent 3, the smallest one the bit trick handles
            {.high = 0000400, .low = 0000000, .expected = L"5.877472e-39"},  // exponent 2, IEEE denormal
            {.high = 0077777, .low = 0177777, .expected = L"1.7014117e+38"}, // the largest number
            {.high = 0177777, .low = 0177777, .expected = L"-1.7014117e+38"},
    };
    for (const auto& i : CASES)
    {
        wchar_t msg[40];
        std::swprintf(msg, std::size(msg), L"float %06o %06o", static_cast<unsigned int>(i.high), static_cast<unsigned int>(i.low));
        const auto VALUE = Disasm_FloatToString(i.high, i.low);
        ASSERT_STREQ(i.expected, VALUE.c_str()) << msg;
    }
}
