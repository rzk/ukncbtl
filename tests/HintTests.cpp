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
// Registers and the memory modes of the operands

TEST(HintTests, Hint_NoHint)
{
    static const HintCase cases[] =
    {
        { L"NOP",   { 0000240 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0, 0, 0, 0, L"", L"" },
        { L"WAIT",  { 0000001 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0, 0, 0, 0, L"", L"" },
        { L"RESET", { 0000005 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0, 0, 0, 0, L"", L"" },
    };
    CheckHints(cases);
}

TEST(HintTests, Hint_RegisterAndMemoryModes)
{
    // The word at 0200 is 0123456, so its low byte is 056 and its high byte is 0247
    static const HintCase cases[] =
    {
        { L"MOV R1,R2",    { 0010102 }, { 0, 0123, 045, 0, 0, 0, STACK }, {}, 0, 0, 0,
            1, L"R1=000123, R2=000045", L"" },
        { L"MOV R1,R1",    { 0010101 }, { 0, 0123, 0, 0, 0, 0, STACK }, {}, 0, 0, 0,
            1, L"R1=000123", L"" },  // equal hints are shown once
        { L"CLR (R1)",     { 0005011 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            2, L"R1=000200", L"(R1)=123456" },
        { L"CLR (R1)+",    { 0005021 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            2, L"R1=000200", L"(R1)=123456" },
        { L"CLR -(R1)",    { 0005041 }, { 0, 0202, 0, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            2, L"R1=000202", L"(R1-2)=123456" },
        { L"CLR @(R1)+",   { 0005031 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0300 } }, 0, 0, 0,
            3, L"R1=000200", L"(R1)=000300", L"(000300)=000000" },  // the pointer is at 0200, the operand at 0300 is 0
        { L"CLR @-(R1)",   { 0005051 }, { 0, 0202, 0, 0, 0, 0, STACK }, { { 0200, 0300 } }, 0, 0, 0,
            3, L"R1=000202", L"(R1-2)=000300", L"(000300)=000000" },
        { L"CLR 4(R1)",    { 0005061, 4 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0204, 0123456 } }, 0, 0, 0,
            2, L"R1=000200", L"(R1+000004)=123456" },
        { L"CLR @4(R1)",   { 0005071, 4 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0204, 0300 } }, 0, 0, 0,
            3, L"R1=000200", L"(R1+000004)=000300", L"(000300)=000000" },
        { L"CLR 177774(R1)", { 0005061, 0177774 }, { 0, 0210, 0, 0, 0, 0, STACK }, { { 0204, 0123456 } }, 0, 0, 0,
            2, L"R1=000210", L"(R1+177774)=123456" },  // the index is negative: 0210 - 4 = 0204
    };
    CheckHints(cases);
}

TEST(HintTests, Hint_ByteOperations)
{
    static const HintCase cases[] =
    {
        { L"CLRB (R1)",     { 0105011 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            2, L"R1=000200", L"(R1)=056" },   // even address: the low byte
        { L"CLRB (R1) odd", { 0105011 }, { 0, 0201, 0, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            2, L"R1=000201", L"(R1)=247" },   // odd address: the high byte
        { L"CLRB -(R1)",    { 0105041 }, { 0, 0201, 0, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            2, L"R1=000201", L"(R1-1)=056" },   // R1 is decremented by 1: the byte at 0200
        { L"CLRB -(R1) even", { 0105041 }, { 0, 0202, 0, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            2, L"R1=000202", L"(R1-1)=247" },   // the byte at 0201: the high byte of 0200
        { L"CLRB 1(R1)",    { 0105061, 1 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            2, L"R1=000200", L"(R1+000001)=247" },
        { L"CLRB @(R1)+",   { 0105031 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0300 } }, 0, 0, 0,
            3, L"R1=000200", L"(R1)=000300", L"(000300)=000" },  // the pointer is a word even for a byte operation; the operand is a byte
        { L"MOVB (R1)+,R2", { 0112102 }, { 0, 0200, 5, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            2, L"R1=000200, R2=000005", L"(R1)=056" },
    };
    CheckHints(cases);
}

TEST(HintTests, Hint_TwoOperands)
{
    static const HintCase cases[] =
    {
        // Both operands have an index word: the second word belongs to the source, the third to the destination
        { L"MOV 4(R1),6(R2)", { 0016162, 4, 6 }, { 0, 0200, 0300, 0, 0, 0, STACK },
            { { 0204, 0111 }, { 0306, 0222 } }, 0, 0, 0,
            2, L"R1=000200, R2=000300", L"(R1+000004)=000111, (R2+000006)=000222" },
        { L"ADD (R1),R2",     { 0061102 }, { 0, 0200, 7, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            2, L"R1=000200, R2=000007", L"(R1)=123456" },
        { L"MOV R1,(R2)",     { 0010112 }, { 0, 0123, 0200, 0, 0, 0, STACK }, { { 0200, 0111 } }, 0, 0, 0,
            2, L"R1=000123, R2=000200", L"           (R2)=000111" },  // line 2 is aligned under the destination hint
        { L"MOV (R1),R2",     { 0011102 }, { 0, 0200, 7, 0, 0, 0, STACK }, { { 0200, 0111 } }, 0, 0, 0,
            2, L"R1=000200, R2=000007", L"(R1)=000111" },
        { L"MOV (R1),(R2)",   { 0011112 }, { 0, 0200, 0300, 0, 0, 0, STACK }, { { 0200, 0111 }, { 0300, 0222 } }, 0, 0, 0,
            2, L"R1=000200, R2=000300", L"(R1)=000111, (R2)=000222" },
    };
    CheckHints(cases);
}

TEST(HintTests, Hint_PcModes)
{
    // PC-relative: the address is computed from the PC after the index word, 01004 for the source
    static const HintCase cases[] =
    {
        { L"MOV #1234,R1",     { 0012701, 01234 }, { 0, 5, 0, 0, 0, 0, STACK }, {}, 0, 0, 0,
            1, L"R1=000005", L"" },   // the immediate value is in the instruction text, no hint
        { L"MOV @#200,R1",     { 0013701, 0200 }, { 0, 0, 0, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            1, L"(000200)=123456, R1=000000", L"" },
        { L"MOV 177174(PC),R1", { 0016701, 0177174 }, { 0, 0, 0, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            1, L"(000200)=123456, R1=000000", L"" },  // 01004 + 0177174 = 0200 (16 bits)
        { L"CLR @#200",        { 0005037, 0200 }, { 0, 0, 0, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            1, L"(000200)=123456", L"" },
        { L"CLRB @#201",       { 0105037, 0201 }, { 0, 0, 0, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            1, L"(000201)=247", L"" },
    };
    CheckHints(cases);
}

TEST(HintTests, Hint_AddressEdges)
{
    // The index is added in 16 bits; SP has the same word hints as the other registers; PC-relative
    // operands count the extra words of the operands before them (the PC is read after the index word)
    static const HintCase cases[] =
    {
        { L"CLR 4(R1), 16-bit wrap",  { 0005061, 4 }, { 0, 0177776, 0, 0, 0, 0, STACK }, { { 02, 0123456 } }, 0, 0, 0,
            2, L"R1=177776", L"(R1+000004)=123456" },   // 0177776 + 4 = 0200002 = 000002
        { L"CLR @4(R1), 16-bit wrap", { 0005071, 4 }, { 0, 0177776, 0, 0, 0, 0, STACK }, { { 02, 0300 } }, 0, 0, 0,
            3, L"R1=177776", L"(R1+000004)=000300", L"(000300)=000000" },
        { L"CLR -(SP)",   { 0005046 }, { 0, 0, 0, 0, 0, 0, 0402 }, { { 0400, 0123456 } }, 0, 0, 0,
            2, L"SP=000402", L"(SP-2)=123456" },
        { L"CLR (SP)+",   { 0005026 }, { 0, 0, 0, 0, 0, 0, 0400 }, { { 0400, 0123456 } }, 0, 0, 0,
            2, L"SP=000400", L"(SP)=123456" },
        { L"CLRB (SP)+",  { 0105026 }, { 0, 0, 0, 0, 0, 0, 0400 }, { { 0400, 0123456 } }, 0, 0, 0,
            2, L"SP=000400", L"(SP)=056" },   // the autoincrement of a byte operation is 2, the operand is at SP
        // The source has an extra word, so the PC-relative destination is read after two extra words:
        // the PC is 01006 and 01006 + 0177172 = 0200 (16 bits)
        { L"MOV #1234,200(PC)",    { 0012767, 01234, 0177172 }, { 0, 0, 0, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            1, L"(000200)=123456", L"" },
        { L"MOV 4(R1),200(PC)",    { 0016167, 4, 0177172 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0123456 }, { 0204, 0111 } }, 0, 0, 0,
            2, L"R1=000200, (000200)=123456", L"(R1+000004)=000111" },
    };
    CheckHints(cases);
}

TEST(HintTests, Hint_RegisterAndOperand)
{
    // MUL, DIV, ASH, ASHC, XOR: the register in bits 8..6 and the operand; the hint follows the notation:
    // "operand, register" for MUL, ASH (and DIV, ASHC), "register, operand" for XOR
    static const HintCase cases[] =
    {
        { L"MUL (R2),R1",  { 0070112 }, { 0, 3, 0200, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            2, L"R2=000200, R1=000003", L"(R2)=123456" },
        { L"XOR R1,(R2)",  { 0074112 }, { 0, 7, 0200, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            2, L"R1=000007, R2=000200", L"           (R2)=123456" },  // aligned under R2
        { L"ASH R2,R1",    { 0072102 }, { 0, 3, 2, 0, 0, 0, STACK }, {}, 0, 0, 0,
            1, L"R2=000002, R1=000003", L"" },
    };
    CheckHints(cases);
}

TEST(HintTests, Hint_SingleOperandInstructions)
{
    static const HintCase cases[] =
    {
        { L"SWAB R1",  { 0000301 }, { 0, 0123, 0, 0, 0, 0, STACK }, {}, 0, 0, 0, 1, L"R1=000123", L"" },
        { L"TST (R1)", { 0005711 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0111 } }, 0, 0, 0,
            2, L"R1=000200", L"(R1)=000111" },
        { L"ASL (R1)", { 0006311 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0111 } }, 0, 0, 0,
            2, L"R1=000200", L"(R1)=000111" },
        { L"JMP (R1)", { 0000111 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0111 } }, 0, 0, 0,
            1, L"R1=000200", L"" },
        // JMP with the relative and the absolute addressing is shown by the jump arrow, not by a hint
        { L"JMP 10(PC)", { 0000167, 010 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0, 0, 0, 0, L"", L"" },
        { L"JMP @#200",  { 0000137, 0200 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0, 0, 0, 0, L"", L"" },
    };
    CheckHints(cases);
}

TEST(HintTests, Hint_CompareAndLogicInstructions)
{
    // CMP, BIT, BIC, BIS: source and destination like MOV. The word at 0200 is 0123456 (low byte 056,
    // high byte 0247), the word at 0300 is 0111111 (low byte 0111, high byte 0222).
    // When only the destination has the second line, it is aligned under the destination hint.
    static const HintCase cases[] =
    {
        { L"CMP (R1),(R2)",  { 0021112 }, { 0, 0200, 0300, 0, 0, 0, STACK }, { { 0200, 0111 }, { 0300, 0222 } }, 0, 0, 0,
            2, L"R1=000200, R2=000300", L"(R1)=000111, (R2)=000222" },
        { L"BIT (R1),R2",    { 0031102 }, { 0, 0200, 7, 0, 0, 0, STACK }, { { 0200, 0111 } }, 0, 0, 0,
            2, L"R1=000200, R2=000007", L"(R1)=000111" },
        { L"BIC R1,(R2)",    { 0040112 }, { 0, 7, 0200, 0, 0, 0, STACK }, { { 0200, 0111 } }, 0, 0, 0,
            2, L"R1=000007, R2=000200", L"           (R2)=000111" },
        { L"BIS (R1)+,R2",   { 0052102 }, { 0, 0200, 7, 0, 0, 0, STACK }, { { 0200, 0111 } }, 0, 0, 0,
            2, L"R1=000200, R2=000007", L"(R1)=000111" },
        { L"CMPB (R1),(R2)", { 0121112 }, { 0, 0200, 0300, 0, 0, 0, STACK }, { { 0200, 0123456 }, { 0300, 0111111 } }, 0, 0, 0,
            2, L"R1=000200, R2=000300", L"(R1)=056, (R2)=111" },
        { L"BITB (R1),R2",   { 0131102 }, { 0, 0200, 7, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            2, L"R1=000200, R2=000007", L"(R1)=056" },
        { L"BICB R1,(R2)",   { 0140112 }, { 0, 7, 0301, 0, 0, 0, STACK }, { { 0300, 0111111 } }, 0, 0, 0,
            2, L"R1=000007, R2=000301", L"           (R2)=222" },  // the odd address: the high byte
        { L"BISB (R1)+,R2",  { 0152102 }, { 0, 0201, 7, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            2, L"R1=000201, R2=000007", L"(R1)=247" },
    };
    CheckHints(cases);
}

TEST(HintTests, Hint_StatusWordAndSignExtension)
{
    // MTPS and MFPS are byte operations (the bit 15 of the opcode is set), SXT is a word operation
    static const HintCase cases[] =
    {
        // MTPS and MFPS show the low byte of the PSW, SXT shows N
        { L"MTPS R1",    { 0106401 }, { 0, 0123, 0, 0, 0, 0, STACK }, {}, 0, 0, 0,
            1, L"R1=000123, PS=000", L"" },
        { L"MTPS (R1)",  { 0106411 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            2, L"R1=000200, PS=000", L"(R1)=056" },
        { L"MFPS (R1)+", { 0106721 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 013, 0, 0,
            2, L"R1=000200, PS=013", L"(R1)=056" },
        { L"SXT R1",     { 0006701 }, { 0, 0123, 0, 0, 0, 0, STACK }, {}, 0, 0, 0,
            1, L"R1=000123, N=0", L"" },
        { L"SXT (R1)",   { 0006711 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 010, 0, 0,
            2, L"R1=000200, N=1", L"(R1)=123456" },
        { L"SXT 2(R1)",  { 0006761, 2 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0202, 0111 } }, 0, 0, 0,
            2, L"R1=000200, N=0", L"(R1+000002)=000111" },
    };
    CheckHints(cases);
}

TEST(HintTests, Hint_DivAndAshc)
{
    // DIV and ASHC use the register pair Rn:Rn|1; the hint shows the operand first, then the pair
    // (for an odd register Rn|1 is the register itself). The registers already shown are not repeated.
    // MUL reads only Rn: the operand, then the register.
    static const HintCase cases[] =
    {
        { L"DIV (R2),R0", { 0071012 }, { 1, 2, 0200, 0, 0, 0, STACK }, { { 0200, 0111 } }, 0, 0, 0,
            2, L"R2=000200, R0=000001, R1=000002", L"(R2)=000111" },
        { L"ASHC R2,R0",  { 0073002 }, { 1, 2, 3, 0, 0, 0, STACK }, {}, 0, 0, 0,
            1, L"R2=000003, R0=000001, R1=000002", L"" },
        { L"DIV (R2),R3", { 0071312 }, { 0, 0, 0200, 5, 0, 0, STACK }, { { 0200, 0111 } }, 0, 0, 0,
            2, L"R2=000200, R3=000005", L"(R2)=000111" },
        { L"ASHC R1,R0",  { 0073001 }, { 1, 2, 3, 0, 0, 0, STACK }, {}, 0, 0, 0,
            1, L"R1=000002, R0=000001", L"" },
        { L"MUL R2,R0",   { 0070002 }, { 1, 2, 3, 0, 0, 0, STACK }, {}, 0, 0, 0,
            1, L"R2=000003, R0=000001", L"" },
    };
    CheckHints(cases);
}

TEST(HintTests, Hint_StandaloneHintFunctions)
{
    // The standalone functions return the regular and jump hints by value.
    {
        TestBoard tb;
        const uint16_t words[3] = { 0012122, 0, 0 };  // MOV (R1)+,(R2)+
        const uint16_t regs[7] = { 0, 0200, 0300, 0, 0, 0, STACK };
        const MemWord mem[MAX_MEM] = { { 0200, 0111 }, { 0300, 0222 } };
        Prepare(tb, words, regs, mem, 0, 0, 0);
        const auto hint = Disasm_GetInstructionHint(words, *tb.CPU(), *tb.CPU()->GetMemoryControllerConst());
        ASSERT_EQ(2, hint.count);
        ASSERT_STREQ(L"R1=000200, R2=000300", hint.lines[0].c_str());
        ASSERT_STREQ(L"(R1)=000111, (R2)=000222", hint.lines[1].c_str());
    }
    {
        TestBoard tb;
        const uint16_t words[3] = { 0001002, 0, 0 };  // BNE
        const uint16_t regs[7] = { 0, 0, 0, 0, 0, 0, STACK };
        Prepare(tb, words, regs, NO_MEM_ARRAY, 0, 0, 0);
        const auto hint = Disasm_GetJumpConditionHint(words, *tb.CPU(), *tb.CPU()->GetMemoryControllerConst());
        ASSERT_TRUE(hint.predict);  // Z=0: BNE jumps
        ASSERT_STREQ(L"Z=0", hint.text.c_str());
    }
}

TEST(HintTests, Hint_Fis)
{
    // FADD, FSUB, FMUL, FDIV: the register points at two 32-bit values, (Rn) and (Rn+4), shown as word pairs HIGH:LOW and the decoded value, in lines 2 and 3
    static const HintCase cases[] =
    {
        { L"FADD R1", { 0075001 }, { 0, 0200, 0, 0, 0, 0, STACK },
            { { 0200, 040200 }, { 0202, 0 }, { 0204, 040000 }, { 0206, 01 } }, 0, 0, 0,
            3, L"R1=000200", L"(R1)=040200:000000 = 1", L"(R1+4)=040000:000001 = 0.50000006" },
        { L"FSUB R1", { 0075011 }, { 0, 0200, 0, 0, 0, 0, STACK },
            { { 0200, 040200 }, { 0202, 0 }, { 0204, 040000 }, { 0206, 01 } }, 0, 0, 0,
            3, L"R1=000200", L"(R1)=040200:000000 = 1", L"(R1+4)=040000:000001 = 0.50000006" },
        { L"FMUL R1", { 0075021 }, { 0, 0200, 0, 0, 0, 0, STACK },
            { { 0200, 040200 }, { 0202, 0 }, { 0204, 040000 }, { 0206, 01 } }, 0, 0, 0,
            3, L"R1=000200", L"(R1)=040200:000000 = 1", L"(R1+4)=040000:000001 = 0.50000006" },
        { L"FDIV R1", { 0075031 }, { 0, 0200, 0, 0, 0, 0, STACK },
            { { 0200, 040200 }, { 0202, 0 }, { 0204, 040000 }, { 0206, 01 } }, 0, 0, 0,
            3, L"R1=000200", L"(R1)=040200:000000 = 1", L"(R1+4)=040000:000001 = 0.50000006" },
        { L"FADD SP", { 0075006 }, { 0, 0, 0, 0, 0, 0, 0200 },
            { { 0200, 040200 }, { 0202, 0 }, { 0204, 040000 }, { 0206, 0 } }, 0, 0, 0,
            3, L"SP=000200", L"(SP)=040200:000000 = 1", L"(SP+4)=040000:000000 = 0.5" },
        // an odd register cannot address a word
        { L"FADD R1, odd", { 0075001 }, { 0, 0201, 0, 0, 0, 0, STACK }, {}, 0, 0, 0,
            3, L"R1=000201", L"(R1)=N/A", L"(R1+4)=N/A" },
    };
    CheckHints(cases);
}

TEST(HintTests, Hint_CarryInstructions)
{
    // ADC, SBC, ROR, ROL: the destination hint and the carry flag
    static const HintCase cases[] =
    {
        { L"ADC R1, C=1",  { 0005501 }, { 0, 010, 0, 0, 0, 0, STACK }, {}, TF_C, 0, 0,
            1, L"R1=000010, C=1", L"" },
        { L"ADC R1, C=0",  { 0005501 }, { 0, 010, 0, 0, 0, 0, STACK }, {}, 0, 0, 0,
            1, L"R1=000010, C=0", L"" },
        { L"ADC (R1)",     { 0005511 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0123456 } }, TF_C, 0, 0,
            2, L"R1=000200, C=1", L"(R1)=123456" },
        { L"SBC R1",       { 0005601 }, { 0, 010, 0, 0, 0, 0, STACK }, {}, TF_C, 0, 0,
            1, L"R1=000010, C=1", L"" },
        { L"ROR R1",       { 0006001 }, { 0, 010, 0, 0, 0, 0, STACK }, {}, 0, 0, 0,
            1, L"R1=000010, C=0", L"" },
        { L"ROL R1",       { 0006101 }, { 0, 010, 0, 0, 0, 0, STACK }, {}, TF_C, 0, 0,
            1, L"R1=000010, C=1", L"" },
        // the PC destination: the carry alone, or after the destination hint if it has one
        { L"ADC PC",       { 0005507 }, { 0, 010, 0, 0, 0, 0, STACK }, {}, TF_C, 0, 0,
            1, L"C=1", L"" },
        { L"ADC @#300",    { 0005537, 0300 }, { 0, 010, 0, 0, 0, 0, STACK }, { { 0300, 0123456 } }, 0, 0, 0,
            1, L"(000300)=123456, C=0", L"" },
    };
    CheckHints(cases);
}

TEST(HintTests, Hint_ConditionCodeInstructions)
{
    static const HintCase cases[] =
    {
        { L"CLC",  { 0000241 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_C | TF_N, 0, 0,
            1, L"C=1, V=0, Z=0, N=1", L"" },
        { L"SEC",  { 0000261 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_V | TF_Z, 0, 0,
            1, L"C=0, V=1, Z=1, N=0", L"" },
        { L"CCC",  { 0000257 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, TF_ALL, 0, 0,
            1, L"C=1, V=1, Z=1, N=1", L"" },
    };
    CheckHints(cases);
}

TEST(HintTests, Hint_ThirdLine_DeferredModes)
{
    // Line 2 is the pointer, line 3 is the operand at the pointer. The word at 0300 is 0123456
    // (low byte 056, high byte 0247), the word at 0300 for the byte case is 0111111 (high byte 0222).
    static const HintCase3 cases[] =
    {
        { L"CLR @(R1)+",   { 0005031 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0300 }, { 0300, 0123456 } }, 0,
            3, L"R1=000200", L"(R1)=000300", L"(000300)=123456" },
        { L"CLR @-(R1)",   { 0005051 }, { 0, 0202, 0, 0, 0, 0, STACK }, { { 0200, 0300 }, { 0300, 0123456 } }, 0,
            3, L"R1=000202", L"(R1-2)=000300", L"(000300)=123456" },
        { L"CLR @4(R1)",   { 0005071, 4 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0204, 0300 }, { 0300, 0123456 } }, 0,
            3, L"R1=000200", L"(R1+000004)=000300", L"(000300)=123456" },
        { L"CLRB @(R1)+",  { 0105031 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0301 }, { 0300, 0111111 } }, 0,
            3, L"R1=000200", L"(R1)=000301", L"(000301)=222" },  // the pointer is odd: the high byte
        { L"MOV @(R1)+,R2", { 0013102 }, { 0, 0200, 7, 0, 0, 0, STACK }, { { 0200, 0300 }, { 0300, 0123456 } }, 0,
            3, L"R1=000200, R2=000007", L"(R1)=000300", L"(000300)=123456" },
        { L"ADC @(R1)+",   { 0005531 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0300 }, { 0300, 0123456 } }, 0,
            3, L"R1=000200, C=0", L"(R1)=000300", L"(000300)=123456" },
    };
    CheckHints3(cases);
}

TEST(HintTests, Hint_ThirdLine_PcDeferred)
{
    // @X(PC): the pointer is at the PC-relative address (01004 + 0177174 = 0200), it goes to line 1,
    // and the operand to line 2
    static const HintCase3 cases[] =
    {
        { L"MOV @X(PC),R1", { 0017701, 0177174 }, { 0, 5, 0, 0, 0, 0, STACK }, { { 0200, 0300 }, { 0300, 0123456 } }, 0,
            2, L"(000200)=000300, R1=000005", L"(000300)=123456", L"" },
    };
    CheckHints3(cases);
}

TEST(HintTests, Hint_ThirdLine_SourceAndDestination)
{
    static const HintCase3 cases[] =
    {
        // Both operands are deferred: every line joins two pieces
        { L"MOV @(R1)+,@(R2)+", { 0013132 }, { 0, 0200, 0210, 0, 0, 0, STACK },
            { { 0200, 0300 }, { 0210, 0310 }, { 0300, 0111 }, { 0310, 0222 } }, 0,
            3, L"R1=000200, R2=000210", L"(R1)=000300, (R2)=000310", L"(000300)=000111, (000310)=000222" },
        // Only the destination is deferred: the pieces of the lines 2 and 3 are aligned under the destination piece
        { L"MOV R1,@(R2)+", { 0010132 }, { 0, 7, 0210, 0, 0, 0, STACK }, { { 0210, 0310 }, { 0310, 0222 } }, 0,
            3, L"R1=000007, R2=000210", L"           (R2)=000310", L"           (000310)=000222" },
    };
    CheckHints3(cases);
}

TEST(HintTests, Hint_ThirdLine_IoAndUnknownPointers)
{
    // "I/O" is not a value: when the pointer is an I/O port there is no third line;
    // when the operand is in the I/O range, the third line shows it as "I/O"
    static const HintCase3 cases[] =
    {
        { L"CLR @(R1)+, the pointer is I/O", { 0005031 }, { 0, 0177560, 0, 0, 0, 0, STACK }, {}, 0,
            2, L"R1=177560", L"(R1)=I/O", L"" },
        { L"CLR @(R1)+, the operand is I/O", { 0005031 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0177560 } }, 0,
            3, L"R1=000200", L"(R1)=177560", L"(177560)=I/O" },
    };
    CheckHints3(cases);
}

TEST(HintTests, Hint_DestinationSeesTheAutoincrementOfTheSource)
{
    static const HintCase cases[] =
    {
        // The source is at 0200, R0 becomes 0202, the destination is at 0202
        { L"MOV (R0)+,(R0)+", { 0012020 }, { 0200, 0, 0, 0, 0, 0, STACK }, { { 0200, 0111 }, { 0202, 0222 } }, 0, 0, 0,
            2, L"R0=000200, R0=000202", L"(R0)=000111, (R0)=000222" },
        // R1 becomes 0202, the destination is at 0202 + 2 = 0204
        { L"MOV (R1)+,2(R1)", { 0012161, 2 }, { 0, 0200, 0, 0, 0, 0, STACK },
            { { 0200, 0111 }, { 0202, 0222 }, { 0204, 0333 } }, 0, 0, 0,
            2, L"R1=000200, R1=000202", L"(R1)=000111, (R1+000002)=000333" },
        // R2 becomes 0204 after the source, the destination is at 0204 - 2 = 0202
        { L"MOV -(R2),-(R2)", { 0014242 }, { 0, 0, 0206, 0, 0, 0, STACK }, { { 0202, 0222 }, { 0204, 0111 } }, 0, 0, 0,
            2, L"R2=000206, R2=000204", L"(R2-2)=000111, (R2-2)=000222" },
    };
    CheckHints(cases);
}

// 1.3: PC as a register has an extra word only in the modes 2, 3, 6 and 7. MOV PC,2(R1) has one
// extra word (the index of the destination), and the hint takes it for the word of the source.
TEST(HintTests, Hint_PcRegisterWithoutAnExtraWord)
{
    static const HintCase cases[] =
    {
        // The third word (05252) is not a part of the instruction
        { L"MOV PC,2(R1)", { 0010761, 2, 05252 }, { 0, 0200, 0, 0, 0, 0, STACK },
            { { 0200, 0111 }, { 0202, 0777 } }, 0, 0, 0,
            2, L"R1=000200", L"(R1+000002)=000777" },
    };
    CheckHints(cases);
}

// 1.4: a byte operation with -(SP) steps by 2, so the operand is the low byte of the word at SP-2
TEST(HintTests, Hint_ByteDecrementOfSpSteps2)
{
    static const HintCase cases[] =
    {
        { L"CLRB -(SP)", { 0105046 }, { 0, 0, 0, 0, 0, 0, 0402 }, { { 0400, 0123456 } }, 0, 0, 0,
            2, L"SP=000402", L"(SP-2)=056" },
    };
    CheckHints(cases);
}

// 1.7: SUB has the bit 15 set, but it is a word operation: the operand is a word
TEST(HintTests, Hint_SubIsAWordOperation)
{
    static const HintCase cases[] =
    {
        { L"SUB (R1),R0", { 0161100 }, { 0, 0200, 0, 0, 0, 0, STACK }, { { 0200, 0123456 } }, 0, 0, 0,
            2, L"R1=000200, R0=000000", L"(R1)=123456" },
    };
    CheckHints(cases);
}

// 1.5: an I/O port is not memory: reading it from the view gives 0, and the hint must not show it as a value.
// The CPU in USER mode sees 0160000-0177777 as I/O.
TEST(HintTests, Hint_IoPortIsNotShownAsAValue)
{
    static const HintCase cases[] =
    {
        { L"MOV @#177560,R0", { 0013700, 0177560 }, { 0, 0, 0, 0, 0, 0, STACK }, {}, 0, 0, 0,
            1, L"(177560)=I/O, R0=000000", L"" },
        { L"MOV (R1),R2",     { 0011102 }, { 0, 0177560, 0, 0, 0, 0, STACK }, {}, 0, 0, 0,
            2, L"R1=177560, R2=000000", L"(R1)=I/O" },
    };
    CheckHints(cases);
}
}
