/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include <gtest/gtest.h>
#include "emubase/Emubase.h"
#include <array>
#include <format>
#include <memory>
#include <vector>
#include <cstdint>
#include <span>
namespace {
void Same(const DisassembledInstruction& a,const DisassembledInstruction& b) {
    EXPECT_EQ(a.mnemonic,b.mnemonic); EXPECT_EQ(a.argument,b.argument); EXPECT_EQ(a.length,b.length);
}
void Same(const DisasmHint& a,const DisasmHint& b) {
    EXPECT_EQ(a.lines,b.lines); EXPECT_EQ(a.count,b.count); EXPECT_EQ(a.isJump,b.isJump); EXPECT_EQ(a.jumpPredict,b.jumpPredict);
}
constexpr std::array<uint16_t,15> branches{0000400,0001000,0001400,0002000,0002400,0003000,0003400,0100000,0100400,0101000,0101400,0102000,0102400,0103000,0103400};
constexpr std::array<const wchar_t*,15> names{L"BR",L"BNE",L"BEQ",L"BGE",L"BLT",L"BGT",L"BLE",L"BPL",L"BMI",L"BHI",L"BLOS",L"BVC",L"BVS",L"BHIS",L"BLO"};
}
class DisasmEdges : public testing::Test {
protected:
    std::unique_ptr<CMotherboard> board;
    void SetUp() override { board=std::make_unique<CMotherboard>(); board->Reset(); board->GetCPU()->SetPC(0177776); }
    void TearDown() override { board.reset(); }
};
TEST_F(DisasmEdges, EmptyInputHasNoInstructionArrowOrHint) {
    EXPECT_FALSE(DisassembleInstruction({},0)); EXPECT_FALSE(Disasm_CheckForJump({},0));
    const auto& cpu=*board->GetCPU(); const auto& mem=*board->GetCPUMemoryController();
    Same({},Disasm_GetHint({},cpu,mem)); Same({},Disasm_GetInstructionHint({},cpu,mem));
    const auto JUMP=Disasm_GetJumpConditionHint({},cpu,mem); EXPECT_FALSE(JUMP.predict); EXPECT_TRUE(JUMP.text.empty());
}
class ShortInputs : public DisasmEdges, public testing::WithParamInterface<int> {};
TEST_P(ShortInputs, EveryOpcodeUsesZeroForMissingWordsAndIgnoresTrailingWords) {
    const auto& cpu=*board->GetCPU(); const auto& mem=*board->GetCPUMemoryController();
    for(unsigned opcode=0;opcode<65536;++opcode) {
        SCOPED_TRACE(opcode);
        const std::array<uint16_t,5> STORAGE{static_cast<uint16_t>(opcode),012345,065432,0177777,0177777};
        const auto INPUT=std::span(STORAGE).first(GetParam());
        std::array<uint16_t,3> padded{STORAGE[0],GetParam()>1?STORAGE[1]:uint16_t{0},GetParam()>2?STORAGE[2]:uint16_t{0}};
        const auto DECODED=DisassembleInstruction(INPUT,0177776), REFERENCE=DisassembleInstruction(padded,0177776);
        ASSERT_TRUE(DECODED); ASSERT_TRUE(REFERENCE); Same(*DECODED,*REFERENCE); EXPECT_GE(DECODED->length,1); EXPECT_LE(DECODED->length,3);
        Same(Disasm_GetHint(INPUT,cpu,mem),Disasm_GetHint(padded,cpu,mem));
        Same(Disasm_GetInstructionHint(INPUT,cpu,mem),Disasm_GetInstructionHint(padded,cpu,mem));
        auto a=Disasm_GetJumpConditionHint(INPUT,cpu,mem), b=Disasm_GetJumpConditionHint(padded,cpu,mem);
        EXPECT_EQ(a.text,b.text); EXPECT_EQ(a.predict,b.predict);
    }
}
INSTANTIATE_TEST_SUITE_P(SpanLengths,ShortInputs,testing::Values(1,2,5));
class BranchSemantics : public DisasmEdges,public testing::WithParamInterface<int> {};
TEST_P(BranchSemantics, AllOffsetsWrapAndAllConditionCodesPredictCorrectly) {
    const int INDEX=GetParam();
    for (uint16_t address : {uint16_t{0}, uint16_t{2}, uint16_t{01000}, uint16_t{0177776}})
    {
        for (int offset = -128; offset < 128; ++offset)
        {
            const std::array<uint16_t, 1> WORDS{static_cast<uint16_t>(branches[INDEX] | (offset & 255))};
            const auto RESULT = DisassembleInstruction(WORDS, address);
            ASSERT_TRUE(RESULT);
            EXPECT_EQ(names[INDEX], RESULT->mnemonic);
            EXPECT_EQ(1, RESULT->length);
            EXPECT_EQ(std::format(L"{:06o}", static_cast<uint16_t>(address + 2 + 2 * offset)), RESULT->argument);
            EXPECT_EQ(offset + 1, Disasm_CheckForJump(WORDS, address));
        }
    }
    for(int flags=0;flags<16;++flags) {
        const bool N=flags&8,Z=flags&4,V=flags&2,C=flags&1;
        const std::array<bool,15> TRUTH{true,!Z,Z,N==V,N!=V,!Z&&N==V,Z||N!=V,!N,N,!C&&!Z,C||Z,!V,V,!C,C};
        board->GetCPU()->SetPSW(flags); const std::array<uint16_t,1> WORDS{branches[INDEX]};
        const auto HINT=Disasm_GetHint(WORDS,*board->GetCPU(),*board->GetCPUMemoryController());
        EXPECT_TRUE(HINT.isJump); EXPECT_EQ(TRUTH[INDEX],HINT.jumpPredict);
        EXPECT_EQ(TRUTH[INDEX],Disasm_GetJumpConditionHint(WORDS,*board->GetCPU(),*board->GetCPUMemoryController()).predict);
    }
}
INSTANTIATE_TEST_SUITE_P(Conditions,BranchSemantics,testing::Range(0,15));
class OperandPairs : public testing::TestWithParam<int> {};
TEST_P(OperandPairs, AllPcModesConsumeExtensionsInOrderAcrossAddressWrap) {
    constexpr std::array<uint16_t,12> OPCODES{0010000,0110000,0020000,0120000,0030000,0130000,0040000,0140000,0050000,0150000,0060000,0160000};
    constexpr std::array<const wchar_t*,12> MNEMONICS{L"MOV",L"MOVB",L"CMP",L"CMPB",L"BIT",L"BITB",L"BIC",L"BICB",L"BIS",L"BISB",L"ADD",L"SUB"};
    // At FFFE, the first extension is at 0000; a second extension is at 0002.
    constexpr std::array<const wchar_t*,8> SOURCE{L"PC",L"(PC)",L"#000004",L"@#000004",L"-(PC)",L"@-(PC)",L"000006",L"@000006"};
    constexpr std::array<const wchar_t*,8> SECOND{L"PC",L"(PC)",L"#177770",L"@#177770",L"-(PC)",L"@-(PC)",L"177774",L"@177774"};
    constexpr std::array<int,8> EXTENSIONS{0,0,1,1,0,0,1,1};
    for (int src = 0; src < 8; ++src)
    {
        for (int dst = 0; dst < 8; ++dst)
        {
            const std::array<uint16_t, 3> WORDS{static_cast<uint16_t>(OPCODES[GetParam()] | (((src * 8) + 7) << 6) | ((dst * 8) + 7)), 4, 0177770};
            const auto RESULT = DisassembleInstruction(WORDS, 0177776);
            ASSERT_TRUE(RESULT);
            EXPECT_EQ(MNEMONICS[GetParam()], RESULT->mnemonic);
            EXPECT_EQ(1 + EXTENSIONS[src] + EXTENSIONS[dst], RESULT->length);
            EXPECT_EQ(std::format(L"{}, {}", SOURCE[src], EXTENSIONS[src] ? SECOND[dst] : SOURCE[dst]), RESULT->argument);
        }
    }
}
INSTANTIATE_TEST_SUITE_P(Instructions,OperandPairs,testing::Range(0,12));
TEST(DisasmSpanEdges, MissingJumpExtensionHasNoArrowAndOddTargetsAreRejected) {
    for(uint16_t opcode : {uint16_t{0000167},uint16_t{0000137},uint16_t{0004767},uint16_t{0004737}}) {
        const std::array<uint16_t,2> WORDS{opcode,1};
        EXPECT_FALSE(Disasm_CheckForJump(std::span(WORDS).first(1),0)); EXPECT_FALSE(Disasm_CheckForJump(WORDS,0));
    }
}
TEST(DisasmSpanEdges, SobEveryRegisterAndOffsetWraps) {
    constexpr std::array NAMES{L"R0", L"R1", L"R2", L"R3", L"R4", L"R5", L"SP", L"PC"};
    for (int reg = 0; reg < 8; ++reg)
    {
        for (int offset = 0; offset < 64; ++offset)
        {
            const std::array<uint16_t, 1> WORDS{static_cast<uint16_t>(0077000 | (reg << 6) | offset)};
            const auto RESULT = DisassembleInstruction(WORDS, 0);
            ASSERT_TRUE(RESULT);
            EXPECT_EQ(L"SOB", RESULT->mnemonic);
            EXPECT_EQ(std::format(L"{}, {:06o}", NAMES[reg], static_cast<uint16_t>(2 - offset * 2)), RESULT->argument);
            EXPECT_EQ(1 - offset, Disasm_CheckForJump(WORDS, 0));
        }
    }
}
TEST_F(DisasmEdges, HintQueriesPreserveMachineStateForEveryOpcode) {
    std::vector<uint8_t> before(UKNCIMAGE_SIZE),after(UKNCIMAGE_SIZE);
    board->SaveToImage(std::span<uint8_t,UKNCIMAGE_SIZE>(before.data(),before.size()));
    for(unsigned opcode=0;opcode<65536;++opcode) {
        const std::array<uint16_t,3> WORDS{static_cast<uint16_t>(opcode),0177702,0177130};
        const auto HINT=Disasm_GetHint(WORDS,*board->GetCPU(),*board->GetCPUMemoryController());
        ASSERT_GE(HINT.count,0); ASSERT_LE(HINT.count,DISASM_HINT_LINES);
    }
    board->SaveToImage(std::span<uint8_t,UKNCIMAGE_SIZE>(after.data(),after.size())); EXPECT_EQ(before,after);
}
