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
#include <cstdint>

namespace hint_tests
{
// Registers and the memory modes of the operands

TEST(HintTests, Hint_NoHint)
{
    static const HintCase CASES[] =
        {
            {.name = L"NOP", .words = {0000240}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 0, .line1 = L"", .line2 = L""},
            {.name = L"WAIT", .words = {0000001}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 0, .line1 = L"", .line2 = L""},
            {.name = L"RESET", .words = {0000005}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 0, .line1 = L"", .line2 = L""},
    };
    CheckHints(CASES);
}

TEST(HintTests, Hint_RegisterAndMemoryModes)
{
    // The word at 0200 is 0123456, so its low byte is 056 and its high byte is 0247
    static const HintCase CASES[] =
        {
            {.name = L"MOV R1,R2", .words = {0010102}, .regs = {0, 0123, 045, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"R1=000123, R2=000045", .line2 = L""},
            {.name = L"MOV R1,R1", .words = {0010101}, .regs = {0, 0123, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"R1=000123", .line2 = L""}, // equal hints are shown once
            {.name = L"CLR (R1)", .words = {0005011}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200", .line2 = L"(R1)=123456"},
            {.name = L"CLR (R1)+", .words = {0005021}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200", .line2 = L"(R1)=123456"},
            {.name = L"CLR -(R1)", .words = {0005041}, .regs = {0, 0202, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000202", .line2 = L"(R1-2)=123456"},
            {.name = L"CLR @(R1)+", .words = {0005031}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0300}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 3, .line1 = L"R1=000200", .line2 = L"(R1)=000300", .line3 = L"(000300)=000000"}, // the pointer is at 0200, the operand at 0300 is 0
            {.name = L"CLR @-(R1)", .words = {0005051}, .regs = {0, 0202, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0300}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 3, .line1 = L"R1=000202", .line2 = L"(R1-2)=000300", .line3 = L"(000300)=000000"},
            {.name = L"CLR 4(R1)", .words = {0005061, 4}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0204, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200", .line2 = L"(R1+000004)=123456"},
            {.name = L"CLR @4(R1)", .words = {0005071, 4}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0204, .value = 0300}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 3, .line1 = L"R1=000200", .line2 = L"(R1+000004)=000300", .line3 = L"(000300)=000000"},
            {.name = L"CLR 177774(R1)", .words = {0005061, 0177774}, .regs = {0, 0210, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0204, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000210", .line2 = L"(R1+177774)=123456"}, // the index is negative: 0210 - 4 = 0204
    };
    CheckHints(CASES);
}

TEST(HintTests, Hint_ByteOperations)
{
    static const HintCase CASES[] =
        {
            {.name = L"CLRB (R1)", .words = {0105011}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200", .line2 = L"(R1)=056"},         // even address: the low byte
            {.name = L"CLRB (R1) odd", .words = {0105011}, .regs = {0, 0201, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000201", .line2 = L"(R1)=247"},     // odd address: the high byte
            {.name = L"CLRB -(R1)", .words = {0105041}, .regs = {0, 0201, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000201", .line2 = L"(R1-1)=056"},      // R1 is decremented by 1: the byte at 0200
            {.name = L"CLRB -(R1) even", .words = {0105041}, .regs = {0, 0202, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000202", .line2 = L"(R1-1)=247"}, // the byte at 0201: the high byte of 0200
            {.name = L"CLRB 1(R1)", .words = {0105061, 1}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200", .line2 = L"(R1+000001)=247"},
            {.name = L"CLRB @(R1)+", .words = {0105031}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0300}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 3, .line1 = L"R1=000200", .line2 = L"(R1)=000300", .line3 = L"(000300)=000"}, // the pointer is a word even for a byte operation; the operand is a byte
            {.name = L"MOVB (R1)+,R2", .words = {0112102}, .regs = {0, 0200, 5, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200, R2=000005", .line2 = L"(R1)=056"},
    };
    CheckHints(CASES);
}

TEST(HintTests, Hint_TwoOperands)
{
    static const HintCase CASES[] =
        {
            // Both operands have an index word: the second word belongs to the source, the third to the destination
            {.name = L"MOV 4(R1),6(R2)", .words = {0016162, 4, 6}, .regs = {0, 0200, 0300, 0, 0, 0, STACK}, .mem = {{.addr = 0204, .value = 0111}, {.addr = 0306, .value = 0222}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200, R2=000300", .line2 = L"(R1+000004)=000111, (R2+000006)=000222"},
            {.name = L"ADD (R1),R2", .words = {0061102}, .regs = {0, 0200, 7, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200, R2=000007", .line2 = L"(R1)=123456"},
            {.name = L"MOV R1,(R2)", .words = {0010112}, .regs = {0, 0123, 0200, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000123, R2=000200", .line2 = L"           (R2)=000111"}, // line 2 is aligned under the destination hint
            {.name = L"MOV (R1),R2", .words = {0011102}, .regs = {0, 0200, 7, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200, R2=000007", .line2 = L"(R1)=000111"},
            {.name = L"MOV (R1),(R2)", .words = {0011112}, .regs = {0, 0200, 0300, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0111}, {.addr = 0300, .value = 0222}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200, R2=000300", .line2 = L"(R1)=000111, (R2)=000222"},
    };
    CheckHints(CASES);
}

TEST(HintTests, Hint_PcModes)
{
    // PC-relative: the address is computed from the PC after the index word, 01004 for the source
    static const HintCase CASES[] =
        {
            {.name = L"MOV #1234,R1", .words = {0012701, 01234}, .regs = {0, 5, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"R1=000005", .line2 = L""}, // the immediate value is in the instruction text, no hint
            {.name = L"MOV @#200,R1", .words = {0013701, 0200}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"(000200)=123456, R1=000000", .line2 = L""},
            {.name = L"MOV 177174(PC),R1", .words = {0016701, 0177174}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"(000200)=123456, R1=000000", .line2 = L""}, // 01004 + 0177174 = 0200 (16 bits)
            {.name = L"CLR @#200", .words = {0005037, 0200}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"(000200)=123456", .line2 = L""},
            {.name = L"CLRB @#201", .words = {0105037, 0201}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"(000201)=247", .line2 = L""},
    };
    CheckHints(CASES);
}

TEST(HintTests, Hint_AddressEdges)
{
    // The index is added in 16 bits; SP has the same word hints as the other registers; PC-relative
    // operands count the extra words of the operands before them (the PC is read after the index word)
    static const HintCase CASES[] =
        {
            {.name = L"CLR 4(R1), 16-bit wrap", .words = {0005061, 4}, .regs = {0, 0177776, 0, 0, 0, 0, STACK}, .mem = {{.addr = 02, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=177776", .line2 = L"(R1+000004)=123456"}, // 0177776 + 4 = 0200002 = 000002
            {.name = L"CLR @4(R1), 16-bit wrap", .words = {0005071, 4}, .regs = {0, 0177776, 0, 0, 0, 0, STACK}, .mem = {{.addr = 02, .value = 0300}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 3, .line1 = L"R1=177776", .line2 = L"(R1+000004)=000300", .line3 = L"(000300)=000000"},
            {.name = L"CLR -(SP)", .words = {0005046}, .regs = {0, 0, 0, 0, 0, 0, 0402}, .mem = {{.addr = 0400, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"SP=000402", .line2 = L"(SP-2)=123456"},
            {.name = L"CLR (SP)+", .words = {0005026}, .regs = {0, 0, 0, 0, 0, 0, 0400}, .mem = {{.addr = 0400, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"SP=000400", .line2 = L"(SP)=123456"},
            {.name = L"CLRB (SP)+", .words = {0105026}, .regs = {0, 0, 0, 0, 0, 0, 0400}, .mem = {{.addr = 0400, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"SP=000400", .line2 = L"(SP)=056"}, // the autoincrement of a byte operation is 2, the operand is at SP
            // The source has an extra word, so the PC-relative destination is read after two extra words:
            // the PC is 01006 and 01006 + 0177172 = 0200 (16 bits)
            {.name = L"MOV #1234,200(PC)", .words = {0012767, 01234, 0177172}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"(000200)=123456", .line2 = L""},
            {.name = L"MOV 4(R1),200(PC)", .words = {0016167, 4, 0177172}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}, {.addr = 0204, .value = 0111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200, (000200)=123456", .line2 = L"(R1+000004)=000111"},
    };
    CheckHints(CASES);
}

TEST(HintTests, Hint_RegisterAndOperand)
{
    // MUL, DIV, ASH, ASHC, XOR: the register in bits 8..6 and the operand; the hint follows the notation:
    // "operand, register" for MUL, ASH (and DIV, ASHC), "register, operand" for XOR
    static const HintCase CASES[] =
        {
            {.name = L"MUL (R2),R1", .words = {0070112}, .regs = {0, 3, 0200, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R2=000200, R1=000003", .line2 = L"(R2)=123456"},
            {.name = L"XOR R1,(R2)", .words = {0074112}, .regs = {0, 7, 0200, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000007, R2=000200", .line2 = L"           (R2)=123456"}, // aligned under R2
            {.name = L"ASH R2,R1", .words = {0072102}, .regs = {0, 3, 2, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"R2=000002, R1=000003", .line2 = L""},
    };
    CheckHints(CASES);
}

TEST(HintTests, Hint_SingleOperandInstructions)
{
    static const HintCase CASES[] =
        {
            {.name = L"SWAB R1", .words = {0000301}, .regs = {0, 0123, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"R1=000123", .line2 = L""},
            {.name = L"TST (R1)", .words = {0005711}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200", .line2 = L"(R1)=000111"},
            {.name = L"ASL (R1)", .words = {0006311}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200", .line2 = L"(R1)=000111"},
            {.name = L"JMP (R1)", .words = {0000111}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"R1=000200", .line2 = L""},
            // JMP with the relative and the absolute addressing is shown by the jump arrow, not by a hint
            {.name = L"JMP 10(PC)", .words = {0000167, 010}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 0, .line1 = L"", .line2 = L""},
            {.name = L"JMP @#200", .words = {0000137, 0200}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 0, .line1 = L"", .line2 = L""},
    };
    CheckHints(CASES);
}

TEST(HintTests, Hint_CompareAndLogicInstructions)
{
    // CMP, BIT, BIC, BIS: source and destination like MOV. The word at 0200 is 0123456 (low byte 056,
    // high byte 0247), the word at 0300 is 0111111 (low byte 0111, high byte 0222).
    // When only the destination has the second line, it is aligned under the destination hint.
    static const HintCase CASES[] =
        {
            {.name = L"CMP (R1),(R2)", .words = {0021112}, .regs = {0, 0200, 0300, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0111}, {.addr = 0300, .value = 0222}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200, R2=000300", .line2 = L"(R1)=000111, (R2)=000222"},
            {.name = L"BIT (R1),R2", .words = {0031102}, .regs = {0, 0200, 7, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200, R2=000007", .line2 = L"(R1)=000111"},
            {.name = L"BIC R1,(R2)", .words = {0040112}, .regs = {0, 7, 0200, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000007, R2=000200", .line2 = L"           (R2)=000111"},
            {.name = L"BIS (R1)+,R2", .words = {0052102}, .regs = {0, 0200, 7, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200, R2=000007", .line2 = L"(R1)=000111"},
            {.name = L"CMPB (R1),(R2)", .words = {0121112}, .regs = {0, 0200, 0300, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}, {.addr = 0300, .value = 0111111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200, R2=000300", .line2 = L"(R1)=056, (R2)=111"},
            {.name = L"BITB (R1),R2", .words = {0131102}, .regs = {0, 0200, 7, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200, R2=000007", .line2 = L"(R1)=056"},
            {.name = L"BICB R1,(R2)", .words = {0140112}, .regs = {0, 7, 0301, 0, 0, 0, STACK}, .mem = {{.addr = 0300, .value = 0111111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000007, R2=000301", .line2 = L"           (R2)=222"}, // the odd address: the high byte
            {.name = L"BISB (R1)+,R2", .words = {0152102}, .regs = {0, 0201, 7, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000201, R2=000007", .line2 = L"(R1)=247"},
    };
    CheckHints(CASES);
}

TEST(HintTests, Hint_StatusWordAndSignExtension)
{
    // MTPS and MFPS are byte operations (the bit 15 of the opcode is set), SXT is a word operation
    static const HintCase CASES[] =
        {
            // MTPS and MFPS show the low byte of the PSW, SXT shows N
            {.name = L"MTPS R1", .words = {0106401}, .regs = {0, 0123, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"R1=000123, PS=000", .line2 = L""},
            {.name = L"MTPS (R1)", .words = {0106411}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200, PS=000", .line2 = L"(R1)=056"},
            {.name = L"MFPS (R1)+", .words = {0106721}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 013, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200, PS=013", .line2 = L"(R1)=056"},
            {.name = L"SXT R1", .words = {0006701}, .regs = {0, 0123, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"R1=000123, N=0", .line2 = L""},
            {.name = L"SXT (R1)", .words = {0006711}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 010, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200, N=1", .line2 = L"(R1)=123456"},
            {.name = L"SXT 2(R1)", .words = {0006761, 2}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0202, .value = 0111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200, N=0", .line2 = L"(R1+000002)=000111"},
    };
    CheckHints(CASES);
}

TEST(HintTests, Hint_DivAndAshc)
{
    // DIV and ASHC use the register pair Rn:Rn|1; the hint shows the operand first, then the pair
    // (for an odd register Rn|1 is the register itself). The registers already shown are not repeated.
    // MUL reads only Rn: the operand, then the register.
    static const HintCase CASES[] =
        {
            {.name = L"DIV (R2),R0", .words = {0071012}, .regs = {1, 2, 0200, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R2=000200, R0=000001, R1=000002", .line2 = L"(R2)=000111"},
            {.name = L"ASHC R2,R0", .words = {0073002}, .regs = {1, 2, 3, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"R2=000003, R0=000001, R1=000002", .line2 = L""},
            {.name = L"DIV (R2),R3", .words = {0071312}, .regs = {0, 0, 0200, 5, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R2=000200, R3=000005", .line2 = L"(R2)=000111"},
            {.name = L"ASHC R1,R0", .words = {0073001}, .regs = {1, 2, 3, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"R1=000002, R0=000001", .line2 = L""},
            {.name = L"MUL R2,R0", .words = {0070002}, .regs = {1, 2, 3, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"R2=000003, R0=000001", .line2 = L""},
    };
    CheckHints(CASES);
}

TEST(HintTests, Hint_StandaloneHintFunctions)
{
    // The standalone functions return the regular and jump hints by value.
    {
        TestBoard tb;
        const uint16_t WORDS[3] = { 0012122, 0, 0 };  // MOV (R1)+,(R2)+
        const uint16_t REGS[7] = { 0, 0200, 0300, 0, 0, 0, STACK };
        const MemWord MEM[MAX_MEM] = {{.addr = 0200, .value = 0111}, {.addr = 0300, .value = 0222}};
        Prepare(tb, WORDS, REGS, MEM, 0, 0, 0);
        const auto HINT = Disasm_GetInstructionHint(WORDS, *tb.CPU(), *tb.CPU()->GetMemoryControllerConst());
        ASSERT_EQ(2, HINT.count);
        ASSERT_STREQ(L"R1=000200, R2=000300", HINT.lines[0].c_str());
        ASSERT_STREQ(L"(R1)=000111, (R2)=000222", HINT.lines[1].c_str());
    }
    {
        TestBoard tb;
        const uint16_t WORDS[3] = { 0001002, 0, 0 };  // BNE
        const uint16_t REGS[7] = { 0, 0, 0, 0, 0, 0, STACK };
        Prepare(tb, WORDS, REGS, NO_MEM_ARRAY, 0, 0, 0);
        const auto HINT = Disasm_GetJumpConditionHint(WORDS, *tb.CPU(), *tb.CPU()->GetMemoryControllerConst());
        ASSERT_TRUE(HINT.predict);  // Z=0: BNE jumps
        ASSERT_STREQ(L"Z=0", HINT.text.c_str());
    }
}

TEST(HintTests, Hint_Fis)
{
    // FADD, FSUB, FMUL, FDIV: the register points at two 32-bit values, (Rn) and (Rn+4), shown as word pairs HIGH:LOW and the decoded value, in lines 2 and 3
    static const HintCase CASES[] =
        {
            {.name = L"FADD R1", .words = {0075001}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 040200}, {.addr = 0202, .value = 0}, {.addr = 0204, .value = 040000}, {.addr = 0206, .value = 01}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 3, .line1 = L"R1=000200", .line2 = L"(R1)=040200:000000 = 1", .line3 = L"(R1+4)=040000:000001 = 0.50000006"},
            {.name = L"FSUB R1", .words = {0075011}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 040200}, {.addr = 0202, .value = 0}, {.addr = 0204, .value = 040000}, {.addr = 0206, .value = 01}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 3, .line1 = L"R1=000200", .line2 = L"(R1)=040200:000000 = 1", .line3 = L"(R1+4)=040000:000001 = 0.50000006"},
            {.name = L"FMUL R1", .words = {0075021}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 040200}, {.addr = 0202, .value = 0}, {.addr = 0204, .value = 040000}, {.addr = 0206, .value = 01}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 3, .line1 = L"R1=000200", .line2 = L"(R1)=040200:000000 = 1", .line3 = L"(R1+4)=040000:000001 = 0.50000006"},
            {.name = L"FDIV R1", .words = {0075031}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 040200}, {.addr = 0202, .value = 0}, {.addr = 0204, .value = 040000}, {.addr = 0206, .value = 01}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 3, .line1 = L"R1=000200", .line2 = L"(R1)=040200:000000 = 1", .line3 = L"(R1+4)=040000:000001 = 0.50000006"},
            {.name = L"FADD SP", .words = {0075006}, .regs = {0, 0, 0, 0, 0, 0, 0200}, .mem = {{.addr = 0200, .value = 040200}, {.addr = 0202, .value = 0}, {.addr = 0204, .value = 040000}, {.addr = 0206, .value = 0}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 3, .line1 = L"SP=000200", .line2 = L"(SP)=040200:000000 = 1", .line3 = L"(SP+4)=040000:000000 = 0.5"},
            // an odd register cannot address a word
            {.name = L"FADD R1, odd", .words = {0075001}, .regs = {0, 0201, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 3, .line1 = L"R1=000201", .line2 = L"(R1)=N/A", .line3 = L"(R1+4)=N/A"},
    };
    CheckHints(CASES);
}

TEST(HintTests, Hint_CarryInstructions)
{
    // ADC, SBC, ROR, ROL: the destination hint and the carry flag
    static const HintCase CASES[] =
        {
            {.name = L"ADC R1, C=1", .words = {0005501}, .regs = {0, 010, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_C, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"R1=000010, C=1", .line2 = L""},
            {.name = L"ADC R1, C=0", .words = {0005501}, .regs = {0, 010, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"R1=000010, C=0", .line2 = L""},
            {.name = L"ADC (R1)", .words = {0005511}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = TF_C, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200, C=1", .line2 = L"(R1)=123456"},
            {.name = L"SBC R1", .words = {0005601}, .regs = {0, 010, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_C, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"R1=000010, C=1", .line2 = L""},
            {.name = L"ROR R1", .words = {0006001}, .regs = {0, 010, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"R1=000010, C=0", .line2 = L""},
            {.name = L"ROL R1", .words = {0006101}, .regs = {0, 010, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_C, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"R1=000010, C=1", .line2 = L""},
            // the PC destination: the carry alone, or after the destination hint if it has one
            {.name = L"ADC PC", .words = {0005507}, .regs = {0, 010, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_C, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"C=1", .line2 = L""},
            {.name = L"ADC @#300", .words = {0005537, 0300}, .regs = {0, 010, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0300, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"(000300)=123456, C=0", .line2 = L""},
    };
    CheckHints(CASES);
}

TEST(HintTests, Hint_ConditionCodeInstructions)
{
    static const HintCase CASES[] =
        {
            {.name = L"CLC", .words = {0000241}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_C | TF_N, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"C=1, V=0, Z=0, N=1", .line2 = L""},
            {.name = L"SEC", .words = {0000261}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_V | TF_Z, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"C=0, V=1, Z=1, N=0", .line2 = L""},
            {.name = L"CCC", .words = {0000257}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = TF_ALL, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"C=1, V=1, Z=1, N=1", .line2 = L""},
    };
    CheckHints(CASES);
}

TEST(HintTests, Hint_ThirdLine_DeferredModes)
{
    // Line 2 is the pointer, line 3 is the operand at the pointer. The word at 0300 is 0123456
    // (low byte 056, high byte 0247), the word at 0300 for the byte case is 0111111 (high byte 0222).
    static const HintCase3 CASES[] =
        {
            {.name = L"CLR @(R1)+", .words = {0005031}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0300, .value = 0123456}}, .psw = 0, .lines = 3, .line1 = L"R1=000200", .line2 = L"(R1)=000300", .line3 = L"(000300)=123456"},
            {.name = L"CLR @-(R1)", .words = {0005051}, .regs = {0, 0202, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0300, .value = 0123456}}, .psw = 0, .lines = 3, .line1 = L"R1=000202", .line2 = L"(R1-2)=000300", .line3 = L"(000300)=123456"},
            {.name = L"CLR @4(R1)", .words = {0005071, 4}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0204, .value = 0300}, {.addr = 0300, .value = 0123456}}, .psw = 0, .lines = 3, .line1 = L"R1=000200", .line2 = L"(R1+000004)=000300", .line3 = L"(000300)=123456"},
            {.name = L"CLRB @(R1)+", .words = {0105031}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0301}, {.addr = 0300, .value = 0111111}}, .psw = 0, .lines = 3, .line1 = L"R1=000200", .line2 = L"(R1)=000301", .line3 = L"(000301)=222"}, // the pointer is odd: the high byte
            {.name = L"MOV @(R1)+,R2", .words = {0013102}, .regs = {0, 0200, 7, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0300, .value = 0123456}}, .psw = 0, .lines = 3, .line1 = L"R1=000200, R2=000007", .line2 = L"(R1)=000300", .line3 = L"(000300)=123456"},
            {.name = L"ADC @(R1)+", .words = {0005531}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0300, .value = 0123456}}, .psw = 0, .lines = 3, .line1 = L"R1=000200, C=0", .line2 = L"(R1)=000300", .line3 = L"(000300)=123456"},
    };
    CheckHints3(CASES);
}

TEST(HintTests, Hint_ThirdLine_PcDeferred)
{
    // @X(PC): the pointer is at the PC-relative address (01004 + 0177174 = 0200), it goes to line 1,
    // and the operand to line 2
    static const HintCase3 CASES[] =
        {
            {.name = L"MOV @X(PC),R1", .words = {0017701, 0177174}, .regs = {0, 5, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0300, .value = 0123456}}, .psw = 0, .lines = 2, .line1 = L"(000200)=000300, R1=000005", .line2 = L"(000300)=123456", .line3 = L""},
    };
    CheckHints3(CASES);
}

TEST(HintTests, Hint_ThirdLine_SourceAndDestination)
{
    static const HintCase3 CASES[] =
        {
            // Both operands are deferred: every line joins two pieces
            {.name = L"MOV @(R1)+,@(R2)+", .words = {0013132}, .regs = {0, 0200, 0210, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0300}, {.addr = 0210, .value = 0310}, {.addr = 0300, .value = 0111}, {.addr = 0310, .value = 0222}}, .psw = 0, .lines = 3, .line1 = L"R1=000200, R2=000210", .line2 = L"(R1)=000300, (R2)=000310", .line3 = L"(000300)=000111, (000310)=000222"},
            // Only the destination is deferred: the pieces of the lines 2 and 3 are aligned under the destination piece
            {.name = L"MOV R1,@(R2)+", .words = {0010132}, .regs = {0, 7, 0210, 0, 0, 0, STACK}, .mem = {{.addr = 0210, .value = 0310}, {.addr = 0310, .value = 0222}}, .psw = 0, .lines = 3, .line1 = L"R1=000007, R2=000210", .line2 = L"           (R2)=000310", .line3 = L"           (000310)=000222"},
    };
    CheckHints3(CASES);
}

TEST(HintTests, Hint_ThirdLine_IoAndUnknownPointers)
{
    // "I/O" is not a value: when the pointer is an I/O port there is no third line;
    // when the operand is in the I/O range, the third line shows it as "I/O"
    static const HintCase3 CASES[] =
        {
            {.name = L"CLR @(R1)+, the pointer is I/O", .words = {0005031}, .regs = {0, 0177560, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .lines = 2, .line1 = L"R1=177560", .line2 = L"(R1)=I/O", .line3 = L""},
            {.name = L"CLR @(R1)+, the operand is I/O", .words = {0005031}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0177560}}, .psw = 0, .lines = 3, .line1 = L"R1=000200", .line2 = L"(R1)=177560", .line3 = L"(177560)=I/O"},
    };
    CheckHints3(CASES);
}

TEST(HintTests, Hint_DestinationSeesTheAutoincrementOfTheSource)
{
    static const HintCase CASES[] =
        {
            // The source is at 0200, R0 becomes 0202, the destination is at 0202
            {.name = L"MOV (R0)+,(R0)+", .words = {0012020}, .regs = {0200, 0, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0111}, {.addr = 0202, .value = 0222}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R0=000200, R0=000202", .line2 = L"(R0)=000111, (R0)=000222"},
            // R1 becomes 0202, the destination is at 0202 + 2 = 0204
            {.name = L"MOV (R1)+,2(R1)", .words = {0012161, 2}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0111}, {.addr = 0202, .value = 0222}, {.addr = 0204, .value = 0333}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200, R1=000202", .line2 = L"(R1)=000111, (R1+000002)=000333"},
            // R2 becomes 0204 after the source, the destination is at 0204 - 2 = 0202
            {.name = L"MOV -(R2),-(R2)", .words = {0014242}, .regs = {0, 0, 0206, 0, 0, 0, STACK}, .mem = {{.addr = 0202, .value = 0222}, {.addr = 0204, .value = 0111}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R2=000206, R2=000204", .line2 = L"(R2-2)=000111, (R2-2)=000222"},
    };
    CheckHints(CASES);
}

// 1.3: PC as a register has an extra word only in the modes 2, 3, 6 and 7. MOV PC,2(R1) has one
// extra word (the index of the destination), and the hint takes it for the word of the source.
TEST(HintTests, Hint_PcRegisterWithoutAnExtraWord)
{
    static const HintCase CASES[] =
        {
            // The third word (05252) is not a part of the instruction
            {.name = L"MOV PC,2(R1)", .words = {0010761, 2, 05252}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0111}, {.addr = 0202, .value = 0777}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200", .line2 = L"(R1+000002)=000777"},
    };
    CheckHints(CASES);
}

// 1.4: a byte operation with -(SP) steps by 2, so the operand is the low byte of the word at SP-2
TEST(HintTests, Hint_ByteDecrementOfSpSteps2)
{
    static const HintCase CASES[] =
        {
            {.name = L"CLRB -(SP)", .words = {0105046}, .regs = {0, 0, 0, 0, 0, 0, 0402}, .mem = {{.addr = 0400, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"SP=000402", .line2 = L"(SP-2)=056"},
    };
    CheckHints(CASES);
}

// 1.7: SUB has the bit 15 set, but it is a word operation: the operand is a word
TEST(HintTests, Hint_SubIsAWordOperation)
{
    static const HintCase CASES[] =
        {
            {.name = L"SUB (R1),R0", .words = {0161100}, .regs = {0, 0200, 0, 0, 0, 0, STACK}, .mem = {{.addr = 0200, .value = 0123456}}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=000200, R0=000000", .line2 = L"(R1)=123456"},
    };
    CheckHints(CASES);
}

// 1.5: an I/O port is not memory: reading it from the view gives 0, and the hint must not show it as a value.
// The CPU in USER mode sees 0160000-0177777 as I/O.
TEST(HintTests, Hint_IoPortIsNotShownAsAValue)
{
    static const HintCase CASES[] =
        {
            {.name = L"MOV @#177560,R0", .words = {0013700, 0177560}, .regs = {0, 0, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 1, .line1 = L"(177560)=I/O, R0=000000", .line2 = L""},
            {.name = L"MOV (R1),R2", .words = {0011102}, .regs = {0, 0177560, 0, 0, 0, 0, STACK}, .mem = {}, .psw = 0, .cpc = 0, .cpsw = 0, .lines = 2, .line1 = L"R1=177560, R2=000000", .line2 = L"(R1)=I/O"},
    };
    CheckHints(CASES);
}
}
