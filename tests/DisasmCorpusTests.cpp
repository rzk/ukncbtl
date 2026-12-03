/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include <gtest/gtest.h>
#include "emubase/Emubase.h"
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>


static uint64_t DisassemblyHash()
{
    uint64_t hash = 14695981039346656037ULL;
    const auto ADD = [&hash](uint16_t value) {
        hash = (hash ^ (value & 0xff)) * 1099511628211ULL;
        hash = (hash ^ (value >> 8)) * 1099511628211ULL;
    };
    for (const auto& fixture : std::array<std::array<uint16_t, 3>, 2>{{
            {01000, 012345, 065432}, {0177776, 0177777, 0100000}}})
    {
        for (uint32_t opcode = 0; opcode <= 0xffff; ++opcode)
        {
            const std::array<uint16_t, 3> WORDS{static_cast<uint16_t>(opcode), fixture[1], fixture[2]};
            const auto DECODED = DisassembleInstruction(WORDS, fixture[0]);
            if (!DECODED)
            {
                std::abort();
            }
            ADD(DECODED->length);
            for (const auto CH : DECODED->mnemonic)
            {
                ADD(static_cast<uint16_t>(CH));
            }
            ADD(0);
            for (const auto CH : DECODED->argument)
            {
                ADD(static_cast<uint16_t>(CH));
            }
            ADD(0);
        }
    }
    return hash;
}

static uint64_t HintHash()
{
    uint64_t hash = 14695981039346656037ULL;
    const auto ADD = [&hash](uint16_t value) {
        hash = (hash ^ (value & 0xff)) * 1099511628211ULL;
        hash = (hash ^ (value >> 8)) * 1099511628211ULL;
    };
    const auto ADD_TEXT = [&ADD](const std::wstring& value) {
        for (const auto CH : value)
        {
            ADD(static_cast<uint16_t>(CH));
        }
        ADD(0);
    };
    CMotherboard board;
    board.Reset();
    CProcessor& cpu = *board.GetCPU();
    auto& memory = *board.GetCPUMemoryController();
    for (int i = 0; i < 6; ++i)
    {
        cpu.SetReg(i, static_cast<uint16_t>(0400 + (i * 0100)));
    }
    cpu.SetSP(02000);
    cpu.SetPC(01000);
    cpu.SetCPC(01234);
    cpu.SetCPSW(07654);
    for (uint16_t address = 0400; address < 03000; address += 2)
    {
        board.SetRAMWord(0, address, static_cast<uint16_t>(address ^ 012345));
    }

    for (const auto PSW : std::array<uint16_t, 2>{0, 0417})
    {
        cpu.SetPSW(PSW);
        for (uint32_t opcode = 0; opcode <= 0xffff; ++opcode)
        {
            const std::array<uint16_t, 3> WORDS{static_cast<uint16_t>(opcode), 01234, 05670};
            const auto HINT = Disasm_GetHint(WORDS, cpu, memory);
            ADD(static_cast<uint16_t>(HINT.count));
            ADD(static_cast<uint16_t>(HINT.isJump));
            ADD(static_cast<uint16_t>(HINT.jumpPredict));
            for (const auto& line : HINT.lines)
            {
                ADD_TEXT(line);
            }
            const auto INSTRUCTION = Disasm_GetInstructionHint(WORDS, cpu, memory);
            ADD(static_cast<uint16_t>(INSTRUCTION.count));
            for (const auto& line : INSTRUCTION.lines)
            {
                ADD_TEXT(line);
            }
            const auto JUMP = Disasm_GetJumpConditionHint(WORDS, cpu, memory);
            ADD(static_cast<uint16_t>(JUMP.predict));
            ADD_TEXT(JUMP.text);
        }
    }
    return hash;
}
TEST(DisasmCorpusTests, EveryOpcodeMatchesDisassemblyBaseline)
{
    EXPECT_EQ(0x1d71c2c39c45930cULL, DisassemblyHash());
}
TEST(DisasmCorpusTests, EveryOpcodeMatchesHintBaseline)
{
    const auto HASH=HintHash();
    EXPECT_EQ(0xe2a07d058b2a589dULL, HASH);
}