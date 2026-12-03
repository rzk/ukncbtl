/*  This file is part of UKNCBTL.
    UKNCBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    UKNCBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
UKNCBTL. If not, see <http://www.gnu.org/licenses/>. */

/// \file Disasm.cpp
/// \brief Disassembler for KM1801VM2 processor
/// \details See defines in header file Emubase.h

#include "Defines.h"
#include "Disasm.h"

#include <math.h>
#include "Processor.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cwchar>
#include <format>
#include <string_view>
#include <tuple>
#include <utility>
#include <cstdint>
#include <optional>
#include <span>
#include <string>


namespace {
constexpr std::array<const wchar_t*, 8> registerNames{
    L"R0", L"R1", L"R2", L"R3", L"R4", L"R5", L"SP", L"PC"};
struct OperandText
{
    std::wstring text;
    uint16_t extraWords;
};

// addr is the address of the operand word, if one is present.
OperandText FormatOperand(uint8_t reg, uint8_t mode, uint16_t addr, uint16_t word)
{
    const auto *const NAME = registerNames[reg];
    if (reg != 7)
    {
        switch (mode)
        {
        case 0:
            return {.text = NAME, .extraWords = 0};
        case 1:
            return {.text = std::format(L"({})", NAME), .extraWords = 0};
        case 2:
            return {.text = std::format(L"({})+", NAME), .extraWords = 0};
        case 3:
            return {.text = std::format(L"@({})+", NAME), .extraWords = 0};
        case 4:
            return {.text = std::format(L"-({})", NAME), .extraWords = 0};
        case 5:
            return {.text = std::format(L"@-({})", NAME), .extraWords = 0};
        case 6:
            return {.text = std::format(L"{:06o}({})", word, NAME), .extraWords = 1};
        case 7:
            return {.text = std::format(L"@{:06o}({})", word, NAME), .extraWords = 1};
        }
    }
    else
    {
        switch (mode)
        {
        case 0:
            return {.text = L"PC", .extraWords = 0};
        case 1:
            return {.text = L"(PC)", .extraWords = 0};
        case 2:
            return {.text = std::format(L"#{:06o}", word), .extraWords = 1};
        case 3:
            return {.text = std::format(L"@#{:06o}", word), .extraWords = 1};
        case 4:
            return {.text = L"-(PC)", .extraWords = 0};
        case 5:
            return {.text = L"@-(PC)", .extraWords = 0};
        case 6:
            return {.text = std::format(L"{:06o}", static_cast<uint16_t>(addr + word + 2)), .extraWords = 1};
        case 7:
            return {.text = std::format(L"@{:06o}", static_cast<uint16_t>(addr + word + 2)), .extraWords = 1};
        }
    }
    return {}; // mode comes from a three-bit instruction field.
}
}

std::optional<DisassembledInstruction> DisassembleInstruction(std::span<const uint16_t> memory, uint16_t addr)
{
    if (memory.empty())
    {
        return std::nullopt;
    }
    std::array<uint16_t, 3> words{};
    std::ranges::copy(memory.first((std::min)(memory.size(), words.size())), words.begin());
    const uint16_t INSTR = words[0];
    const auto MAKE = [](std::wstring mnemonic, std::wstring argument = {}, uint16_t length = 1) {
        return DisassembledInstruction{.mnemonic = std::move(mnemonic), .argument = std::move(argument), .length = length};
    };

    switch (INSTR)
    {
    case PI_HALT: return MAKE(L"HALT");
    case PI_WAIT: return MAKE(L"WAIT");
    case PI_RTI: return MAKE(L"RTI");
    case PI_BPT: return MAKE(L"BPT");
    case PI_IOT: return MAKE(L"IOT");
    case PI_RESET: return MAKE(L"RESET");
    case PI_RTT: return MAKE(L"RTT");
    case PI_NOP: return MAKE(L"NOP");
    case PI_CLC: return MAKE(L"CLC");
    case PI_CLV: return MAKE(L"CLV");
    case PI_CLVC: return MAKE(L"CLVC");
    case PI_CLZ: return MAKE(L"CLZ");
    case PI_CLZC: return MAKE(L"CLZC");
    case PI_CLZV: return MAKE(L"CLZV");
    case PI_CLZVC: return MAKE(L"CLZVC");
    case PI_CLN: return MAKE(L"CLN");
    case PI_CLNC: return MAKE(L"CLNC");
    case PI_CLNV: return MAKE(L"CLNV");
    case PI_CLNVC: return MAKE(L"CLNVC");
    case PI_CLNZ: return MAKE(L"CLNZ");
    case PI_CLNZC: return MAKE(L"CLNZC");
    case PI_CLNZV: return MAKE(L"CLNZV");
    case PI_CCC: return MAKE(L"CCC");
    case PI_NOP260: return MAKE(L"NOP260");
    case PI_SEC: return MAKE(L"SEC");
    case PI_SEV: return MAKE(L"SEV");
    case PI_SEVC: return MAKE(L"SEVC");
    case PI_SEZ: return MAKE(L"SEZ");
    case PI_SEZC: return MAKE(L"SEZC");
    case PI_SEZV: return MAKE(L"SEZV");
    case PI_SEZVC: return MAKE(L"SEZVC");
    case PI_SEN: return MAKE(L"SEN");
    case PI_SENC: return MAKE(L"SENC");
    case PI_SENV: return MAKE(L"SENV");
    case PI_SENVC: return MAKE(L"SENVC");
    case PI_SENZ: return MAKE(L"SENZ");
    case PI_SENZC: return MAKE(L"SENZC");
    case PI_SENZV: return MAKE(L"SENZV");
    case PI_SCC: return MAKE(L"SCC");
    case PI_START: return MAKE(L"START");
    case PI_STEP: return MAKE(L"STEP");
    case PI_RSEL: return MAKE(L"RSEL");
    case PI_MFUS: return MAKE(L"MFUS");
    case PI_RCPC: return MAKE(L"RCPC");
    case PI_RCPS: return MAKE(L"RCPS");
    case PI_MTUS: return MAKE(L"MTUS");
    case PI_WCPC: return MAKE(L"WCPC");
    case PI_WCPS: return MAKE(L"WCPS");
    }

    if ((INSTR & ~static_cast<uint16_t>(7)) == PI_RTS)
    {
        return GetDigit(INSTR, 0) == 7 ? MAKE(L"RETURN") : MAKE(L"RTS", registerNames[GetDigit(INSTR, 0)]);
    }

    switch (INSTR & ~static_cast<uint16_t>(7))
    {
    case PI_FADD: return MAKE(L"FADD", registerNames[GetDigit(INSTR, 0)]);
    case PI_FSUB: return MAKE(L"FSUB", registerNames[GetDigit(INSTR, 0)]);
    case PI_FMUL: return MAKE(L"FMUL", registerNames[GetDigit(INSTR, 0)]);
    case PI_FDIV: return MAKE(L"FDIV", registerNames[GetDigit(INSTR, 0)]);
    }
    if ((INSTR & ~static_cast<uint16_t>(077)) == PI_MARK)
    {
        return MAKE(L"MARK", std::format(L"{:o}", INSTR & 077));
    }

    const auto DESTINATION = FormatOperand(GetDigit(INSTR, 0), GetDigit(INSTR, 1), static_cast<uint16_t>(addr + 2), words[1]);
    const auto ONE_OPERAND = [&](std::wstring mnemonic) {
        return MAKE(std::move(mnemonic), DESTINATION.text, static_cast<uint16_t>(1 + DESTINATION.extraWords));
    };
    switch (INSTR & ~static_cast<uint16_t>(077))
    {
    case PI_JMP: return ONE_OPERAND(L"JMP");
    case PI_SWAB: return ONE_OPERAND(L"SWAB");
    case PI_SXT: return ONE_OPERAND(L"SXT");
    case PI_MTPS: return ONE_OPERAND(L"MTPS");
    case PI_MFPS: return ONE_OPERAND(L"MFPS");
    }
    const bool BYTE = (INSTR & 0100000) != 0;
    switch (INSTR & ~static_cast<uint16_t>(0100077))
    {
    case PI_CLR: return ONE_OPERAND(BYTE ? L"CLRB" : L"CLR");
    case PI_COM: return ONE_OPERAND(BYTE ? L"COMB" : L"COM");
    case PI_INC: return ONE_OPERAND(BYTE ? L"INCB" : L"INC");
    case PI_DEC: return ONE_OPERAND(BYTE ? L"DECB" : L"DEC");
    case PI_NEG: return ONE_OPERAND(BYTE ? L"NEGB" : L"NEG");
    case PI_ADC: return ONE_OPERAND(BYTE ? L"ADCB" : L"ADC");
    case PI_SBC: return ONE_OPERAND(BYTE ? L"SBCB" : L"SBC");
    case PI_TST: return ONE_OPERAND(BYTE ? L"TSTB" : L"TST");
    case PI_ROR: return ONE_OPERAND(BYTE ? L"RORB" : L"ROR");
    case PI_ROL: return ONE_OPERAND(BYTE ? L"ROLB" : L"ROL");
    case PI_ASR: return ONE_OPERAND(BYTE ? L"ASRB" : L"ASR");
    case PI_ASL: return ONE_OPERAND(BYTE ? L"ASLB" : L"ASL");
    }

    const auto BRANCH_TARGET = static_cast<uint16_t>(addr + (static_cast<int8_t>(INSTR & 0xff) * 2) + 2);
    const auto BRANCH = [&](std::wstring mnemonic) {
        return MAKE(std::move(mnemonic), std::format(L"{:06o}", BRANCH_TARGET));
    };
    switch (INSTR & ~static_cast<uint16_t>(0377))
    {
    case PI_BR: return BRANCH(L"BR");
    case PI_BNE: return BRANCH(L"BNE");
    case PI_BEQ: return BRANCH(L"BEQ");
    case PI_BGE: return BRANCH(L"BGE");
    case PI_BLT: return BRANCH(L"BLT");
    case PI_BGT: return BRANCH(L"BGT");
    case PI_BLE: return BRANCH(L"BLE");
    case PI_BPL: return BRANCH(L"BPL");
    case PI_BMI: return BRANCH(L"BMI");
    case PI_BHI: return BRANCH(L"BHI");
    case PI_BLOS: return BRANCH(L"BLOS");
    case PI_BVC: return BRANCH(L"BVC");
    case PI_BVS: return BRANCH(L"BVS");
    case PI_BHIS: return BRANCH(L"BHIS");
    case PI_BLO: return BRANCH(L"BLO");
    case PI_EMT: return MAKE(L"EMT", std::format(L"{:03o}", INSTR & 0xff));
    case PI_TRAP: return MAKE(L"TRAP", std::format(L"{:03o}", INSTR & 0xff));
    }

    const auto *const REG = registerNames[GetDigit(INSTR, 2)];
    const auto ARITHMETIC = [&](std::wstring mnemonic, bool registerFirst) {
        return MAKE(std::move(mnemonic), registerFirst ? std::format(L"{}, {}", REG, DESTINATION.text)
                    : std::format(L"{}, {}", DESTINATION.text, REG), static_cast<uint16_t>(1 + DESTINATION.extraWords));
    };
    switch (INSTR & ~static_cast<uint16_t>(0777))
    {
    case PI_JSR:
        return GetDigit(INSTR, 2) == 7 ? ONE_OPERAND(L"CALL") : ARITHMETIC(L"JSR", true);
    case PI_MUL: return ARITHMETIC(L"MUL", false);
    case PI_DIV: return ARITHMETIC(L"DIV", false);
    case PI_ASH: return ARITHMETIC(L"ASH", false);
    case PI_ASHC: return ARITHMETIC(L"ASHC", false);
    case PI_XOR: return ARITHMETIC(L"XOR", true);
    case PI_SOB:
        return MAKE(L"SOB", std::format(L"{}, {:06o}", REG,
                                static_cast<uint16_t>(addr - (((GetDigit(INSTR, 1) * 8) + GetDigit(INSTR, 0)) * 2) + 2)));
    }

    const auto SOURCE = FormatOperand(GetDigit(INSTR, 2), GetDigit(INSTR, 3), static_cast<uint16_t>(addr + 2), words[1]);
    const auto TARGET = FormatOperand(GetDigit(INSTR, 0), GetDigit(INSTR, 1),
        static_cast<uint16_t>(addr + 2 + (SOURCE.extraWords * 2)), words[1 + SOURCE.extraWords]);
    const auto TWO_OPERANDS = [&](std::wstring mnemonic) {
        return MAKE(std::move(mnemonic), std::format(L"{}, {}", SOURCE.text, TARGET.text),
                    static_cast<uint16_t>(1 + SOURCE.extraWords + TARGET.extraWords));
    };
    switch (INSTR & ~static_cast<uint16_t>(0107777))
    {
    case PI_MOV: return TWO_OPERANDS(BYTE ? L"MOVB" : L"MOV");
    case PI_CMP: return TWO_OPERANDS(BYTE ? L"CMPB" : L"CMP");
    case PI_BIT: return TWO_OPERANDS(BYTE ? L"BITB" : L"BIT");
    case PI_BIC: return TWO_OPERANDS(BYTE ? L"BICB" : L"BIC");
    case PI_BIS: return TWO_OPERANDS(BYTE ? L"BISB" : L"BIS");
    }
    switch (INSTR & ~static_cast<uint16_t>(0007777))
    {
    case PI_ADD: return TWO_OPERANDS(L"ADD");
    case PI_SUB: return TWO_OPERANDS(L"SUB");
    }
    return MAKE(L"unknown", std::format(L"{:06o}", INSTR));
}

std::optional<int> Disasm_CheckForJump(std::span<const uint16_t> memory, uint16_t address)
{
    if (memory.empty())
    {
        return std::nullopt;
    }
    const uint16_t INSTR = memory.front();

    // BR, BNE, BEQ, BGE, BLT, BGT, BLE
    // BPL, BMI, BHI, BLOS, BVC, BVS, BHIS, BLO
    if (((INSTR & 0177400) >= 0000400 && (INSTR & 0177400) < 0004000) ||
        ((INSTR & 0177400) >= 0100000 && (INSTR & 0177400) < 0104000))
    {
        return static_cast<int>(static_cast<int8_t>(INSTR & 0xff)) + 1;
    }

    // SOB
    if ((INSTR & ~static_cast<uint16_t>(0777)) == PI_SOB)
    {
        return -((GetDigit(INSTR, 1) * 8) + GetDigit(INSTR, 0)) + 1;
    }

    // JMP and JSR (with any link register, CALL is JSR PC) with a target that is known without the registers:
    // the relative X(PC) and the absolute @#addr addressing; the word after the instruction is the offset or the address
    if ((INSTR & ~static_cast<uint16_t>(077)) == PI_JMP || (INSTR & ~static_cast<uint16_t>(0777)) == PI_JSR)
    {
        if (memory.size() < 2)
        {
            return std::nullopt;
        }
        if ((INSTR & 077) == 067)  // X(PC): the target is the address after the offset word plus the offset
        {
            if ((memory[1] & 1) != 0)
            {
                return std::nullopt; // an odd offset gives an odd target
            }
            return (static_cast<int16_t>(memory[1]) + 4) / 2;
        }
        if ((INSTR & 077) == 037)  // @#addr
        {
            uint16_t target = memory[1];
            if ((target & 1) != 0)
            {
                return std::nullopt; // an odd address is not a target of a jump
            }
            return static_cast<int>(static_cast<int16_t>(static_cast<uint16_t>(target - address))) / 2;
        }
    }

    return std::nullopt;
}

// Register values as the operand being decoded sees them. The source operand changes its register
// (autoincrement, autodecrement) before the destination is decoded, so the hint of the destination is built
// from the registers as the source left them.
struct HintRegs
{
    std::array<uint16_t, 8> r{};
};

namespace {
std::array<uint16_t, 3> PadHintWords(std::span<const uint16_t> memory)
{
    std::array<uint16_t, 3> words{};
    std::ranges::copy(memory.first((std::min)(memory.size(), words.size())), words.begin());
    return words;
}

}

// Does the operand with the register and the addressing mode have an extra word after the instruction
static bool Disasm_HasExtraWord(int regnum, int regmod)
{
    if (regnum == 7)
    {
        return regmod == 2 || regmod == 3 || regmod == 6 || regmod == 7; // #n, @#addr, addr, @addr
    }
    return regmod == 6 || regmod == 7;  // the index
}

// Step of the autoincrement / autodecrement: a byte operation steps by 1, but by 2 for SP and PC.
// The deferred modes 3 and 5 use a word pointer, step 2.
static int Disasm_GetStep(int regnum, int regmod, bool byteword)
{
    return (byteword && regnum < 6 && (regmod == 2 || regmod == 4)) ? 1 : 2;
}

// The change of the register made by the operand
static void Disasm_ApplySideEffect(HintRegs& regs, int regnum, int regmod, bool byteword)
{
    int step = Disasm_GetStep(regnum, regmod, byteword);
    if (regmod == 2 || regmod == 3)
    {
        regs.r[regnum] = static_cast<uint16_t>(regs.r[regnum] + step);
    }
    else if (regmod == 4 || regmod == 5)
    {
        regs.r[regnum] = static_cast<uint16_t>(regs.r[regnum] - step);
    }
}

struct HintValue
{
    std::optional<uint16_t> value;
    std::wstring text;
};

// I/O and inaccessible addresses have descriptive text but no readable value.
static HintValue Disasm_ReadHintValue(const CMemoryController& memoryController, bool haltMode,
        uint16_t address, bool byteword)
{
    auto [word, addrtype] = memoryController.GetWordView(static_cast<uint16_t>(address & ~1), haltMode, false);
    // The types: memory is below ADDRTYPE_IO (64), an I/O port is 64..127 (the device number is in the low bits),
    // ADDRTYPE_NONE (128) and ADDRTYPE_DENY (255) have no value. ADDRTYPE_DENY has the I/O bit set too,
    // so everything from ADDRTYPE_NONE up is tested before the range of the I/O ports.
    if (addrtype >= ADDRTYPE_NONE)
    {
        return {.value = std::nullopt, .text = L"N/A"};
    }
    if (addrtype >= ADDRTYPE_IO)
    {
        return {.value = std::nullopt, .text = L"I/O"};
    }
    if (byteword)
    {
        word = ((address & 1) != 0) ? (word >> 8) : (word & 0xff);
        return {.value = word, .text = std::format(L"{:03o}", word)};
    }
    return {.value = word, .text = std::format(L"{:06o}", word)};
}

// "(label)=value", the value is read at the address
static std::wstring Disasm_MemoryHint(const CMemoryController& memoryController, bool haltMode,
        std::wstring_view label, uint16_t address, bool byteword)
{
    const auto VALUE = Disasm_ReadHintValue(memoryController, haltMode, address, byteword);
    return std::format(L"{}={}", label, VALUE.text);
}

// "(label)=HHHHHH:LLLLLL = value": a 32-bit FIS value, two words at the address and at address + 2.
// An odd address cannot be read as a word pair (bus error); a pair that is not readable shows N/A or I/O.
static std::wstring Disasm_PairHint(const CMemoryController& memoryController, bool haltMode,
        std::wstring_view label, uint16_t address)
{
    if ((address & 1) != 0)
    {
        return std::format(L"{}=N/A", label);
    }
    const auto HIGH = Disasm_ReadHintValue(memoryController, haltMode, address, false);
    const auto LOW = Disasm_ReadHintValue(memoryController, haltMode, static_cast<uint16_t>(address + 2), false);
    if (HIGH.value && LOW.value)
    {
        return std::format(L"{}={}:{} = {}", label, HIGH.text, LOW.text,
            Disasm_FloatToString(*HIGH.value, *LOW.value));
    }
    return std::format(L"{}={}", label, HIGH.value ? LOW.text : HIGH.text);
}

// Is the instruction a jump or a return, so that its hint has the color of the jump hints
static bool Disasm_IsJumpInstruction(uint16_t instr)
{
    if (((instr & 0177400) >= 0000400 && (instr & 0177400) < 0004000) ||
        ((instr & 0177400) >= 0100000 && (instr & 0177400) < 0104000))
    { // BR, BNE...BLE, BPL...BLO
        return true;
    }
    if ((instr & ~static_cast<uint16_t>(0777)) == PI_SOB)
    {
        return true;
    }
    if ((instr & ~static_cast<uint16_t>(077)) == PI_JMP || (instr & ~static_cast<uint16_t>(0777)) == PI_JSR)
    { // JMP, JSR, CALL
        return true;
    }
    if (instr >= 0000200 && instr <= 0000207)
    { // RTS, RETURN
        return true;
    }
    if (instr == PI_RTI || instr == PI_RTT || instr == PI_BPT || instr == PI_IOT)
    {
        return true;
    }
    if (instr >= PI_EMT && instr <= 0104777)
    { // EMT, TRAP
        return true;
    }
    return false;
}

struct JumpHintLines
{
    std::wstring first;
    std::wstring second;
    bool predict = true;
};

// Prepare the jump hint lines and the prediction for a conditional jump.
static JumpHintLines Disasm_JumpHintLines(std::span<const uint16_t, 3> memory,
        const CProcessor& processor, const CMemoryController& memoryController)
{
    JumpHintLines result;
    auto& buffer = result.first;
    auto& buffer2 = result.second;
    uint16_t instr = memory.front();
    uint16_t psw = processor.GetPSW();

    if (instr >= 0001000 && instr <= 0001777)  // BNE, BEQ
    {
        buffer = std::format(L"Z={}", ((psw & PSW_Z) != 0) ? L'1' : L'0');
        // BNE: IF (Z == 0)
        // BEQ: IF (Z == 1)
        bool value = ((psw & PSW_Z) != 0);
        result.predict = ((instr & 0400) == 0) ? !value : value;
        return result;
    }
    if (instr >= 0002000 && instr <= 0002777)  // BGE, BLT
    {
        buffer = std::format(L"N={}, V={}", ((psw & PSW_N) != 0) ? L'1' : L'0', ((psw & PSW_V) != 0) ? L'1' : L'0');
        // BGE: IF ((N xor V) == 0)
        // BLT: IF ((N xor V) == 1)
        bool value = (((psw & PSW_N) != 0) != ((psw & PSW_V) != 0));
        result.predict = ((instr & 0400) == 0) ? !value : value;
        return result;
    }
    if (instr >= 0003000 && instr <= 0003777)  // BGT, BLE
    {
        buffer = std::format(L"N={}, V={}, Z={}", ((psw & PSW_N) != 0) ? L'1' : L'0', ((psw & PSW_V) != 0) ? L'1' : L'0', ((psw & PSW_Z) != 0) ? L'1' : L'0');
        // BGT: IF (((N xor V) or Z) == 0)
        // BLE: IF (((N xor V) or Z) == 1)
        bool value = ((((psw & PSW_N) != 0) != ((psw & PSW_V) != 0)) || ((psw & PSW_Z) != 0));
        result.predict = ((instr & 0400) == 0) ? !value : value;
        return result;
    }
    if (instr >= 0100000 && instr <= 0100777)  // BPL, BMI
    {
        buffer = std::format(L"N={}", ((psw & PSW_N) != 0) ? L'1' : L'0');
        // BPL: IF (N == 0)
        // BMI: IF (N == 1)
        bool value = ((psw & PSW_N) != 0);
        result.predict = ((instr & 0400) == 0) ? !value : value;
        return result;
    }
    if (instr >= 0101000 && instr <= 0101777)  // BHI, BLOS
    {
        buffer = std::format(L"C={}, Z={}", ((psw & PSW_C) != 0) ? L'1' : L'0', ((psw & PSW_Z) != 0) ? L'1' : L'0');
        // BHI:  IF ((C or Z) == 0)
        // BLOS: IF ((C or Z) == 1)
        bool value = (((psw & PSW_C) != 0) || ((psw & PSW_Z) != 0));
        result.predict = ((instr & 0400) == 0) ? !value : value;
        return result;
    }
    if (instr >= 0102000 && instr <= 0102777)  // BVC, BVS
    {
        buffer = std::format(L"V={}", ((psw & PSW_V) != 0) ? L'1' : L'0');
        // BVC: IF (V == 0)
        // BVS: IF (V == 1)
        bool value = ((psw & PSW_V) != 0);
        result.predict = ((instr & 0400) == 0) ? !value : value;
        return result;
    }
    if (instr >= 0103000 && instr <= 0103777)  // BCC/BHIS, BCS/BLO
    {
        buffer = std::format(L"C={}", ((psw & PSW_C) != 0) ? L'1' : L'0');
        // BCC/BHIS: IF (C == 0)
        // BCS/BLO:  IF (C == 1)
        bool value = ((psw & PSW_C) != 0);
        result.predict = ((instr & 0400) == 0) ? !value : value;
        return result;
    }
    if (instr >= 0077000 && instr <= 0077777)  // SOB
    {
        int reg = (instr >> 6) & 7;
        uint16_t regvalue = processor.GetReg(reg);
        buffer = std::format(L"{}={:06o}", registerNames[reg], regvalue);
        result.predict = regvalue != 1;
        return result;
    }

    // JSR has no jump hint: its link register and its destination are shown by the instruction hint
    if (instr >= 000200 && instr <= 000207)  // RTS / RETURN
    {
        const auto HINT_SP = Disasm_MemoryHint(memoryController, processor.IsHaltMode(), L"(SP)", processor.GetSP(), false);
        if (instr == 000207)
        { // RETURN
            buffer = HINT_SP;
        }
        else // RTS
        {
            int reg = instr & 7;
            buffer = std::format(L"{}={:06o}, {}", registerNames[reg], processor.GetReg(reg), HINT_SP);
        }
        return result;
    }

    if (instr == 000002 || instr == 000006)  // RTI, RTT: the new PC and the new PSW from the stack
    {
        uint16_t sp = processor.GetSP();
        buffer = Disasm_MemoryHint(memoryController, processor.IsHaltMode(), L"(SP)", sp, false);
        buffer2 = Disasm_MemoryHint(memoryController, processor.IsHaltMode(), L"(SP+2)", static_cast<uint16_t>(sp + 2), false);
        return result;
    }
    if (instr == 000003 || instr == 000004 ||  // IOT, BPT
        (instr >= 0104000 && instr <= 0104777))  // TRAP, EMT
    {
        uint16_t intvec = 0;
        if (instr == 000003)
        {
            intvec = 000014;
        }
        else if (instr == 000004)
        {
            intvec = 000020;
        }
        else if (instr < 0104400)
        {
            intvec = 000030;
        }
        else
        {
            intvec = 000034;
        }

        // The trap is a USER mode interrupt: the new PC and PSW are read from the vector in USER mode
        buffer = Disasm_MemoryHint(memoryController, false, std::format(L"({:06o})", intvec), intvec, false);
        buffer2 = Disasm_MemoryHint(memoryController, false, std::format(L"({:06o})", intvec + 2), static_cast<uint16_t>(intvec + 2), false);
        return result;
    }

    return result;  // All other jumps are non-conditional
}

DisasmJumpHint Disasm_GetJumpConditionHint(std::span<const uint16_t> memory,
    const CProcessor& processor, const CMemoryController& memoryController)
{
    if (memory.empty())
    {
        return {};
    }
    const auto WORDS = PadHintWords(memory);
    auto hint = Disasm_JumpHintLines(WORDS, processor, memoryController);
    return {.text = std::move(hint.first), .predict = hint.predict};
}

using OperandHints = std::array<std::wstring, DISASM_HINT_LINES>;

// A deferred operand shows both the pointer and, when readable, its target.
static std::pair<std::wstring, std::wstring> Disasm_PointerHint(
        const CProcessor& processor, const CMemoryController& memoryController,
        std::wstring_view label, uint16_t pointerAddress, bool byteword)
{
    const auto POINTER = Disasm_ReadHintValue(memoryController, processor.IsHaltMode(), pointerAddress, false);
    auto pointer_hint = std::format(L"{}={}", label, POINTER.text);
    std::wstring operand_hint;
    if (POINTER.value)
    {
        operand_hint = Disasm_MemoryHint(memoryController, processor.IsHaltMode(),
            std::format(L"({:06o})", *POINTER.value), *POINTER.value, byteword);
    }
    return {std::move(pointer_hint), std::move(operand_hint)};
}

static OperandHints Disasm_RegisterHint(const CProcessor& processor, const CMemoryController& memoryController,
        const HintRegs& regs, int regnum, int regmod, bool byteword, uint16_t indexval)
{
    OperandHints hints;
    const uint16_t REGVAL = regs.r[regnum];
    const auto *const REGNAME = registerNames[regnum];
    hints[0] = std::format(L"{}={:06o}", REGNAME, REGVAL);

    switch (regmod)
    {
    case 1:
    case 2:
        hints[1] = Disasm_MemoryHint(memoryController, processor.IsHaltMode(),
            std::format(L"({})", REGNAME), REGVAL, byteword);
        break;
    case 3:
        std::tie(hints[1], hints[2]) = Disasm_PointerHint(processor, memoryController,
            std::format(L"({})", REGNAME), REGVAL, byteword);
        break;
    case 4:
        {
            const int step = Disasm_GetStep(regnum, regmod, byteword);
            hints[1] = Disasm_MemoryHint(memoryController, processor.IsHaltMode(),
                std::format(L"({}-{})", REGNAME, step), static_cast<uint16_t>(REGVAL - step), byteword);
        }
        break;
    case 5:
        std::tie(hints[1], hints[2]) = Disasm_PointerHint(processor, memoryController,
            std::format(L"({}-2)", REGNAME), static_cast<uint16_t>(REGVAL - 2), byteword);
        break;
    case 6:
        hints[1] = Disasm_MemoryHint(memoryController, processor.IsHaltMode(),
            std::format(L"({}+{:06o})", REGNAME, indexval), static_cast<uint16_t>(REGVAL + indexval), byteword);
        break;
    case 7:
        std::tie(hints[1], hints[2]) = Disasm_PointerHint(processor, memoryController,
            std::format(L"({}+{:06o})", REGNAME, indexval), static_cast<uint16_t>(REGVAL + indexval), byteword);
        break;
    }
    return hints;
}

static OperandHints Disasm_RegisterHintPC(const CProcessor& processor, const CMemoryController& memoryController,
        int regmod, bool byteword, uint16_t curaddr, uint16_t value)
{
    OperandHints hints;
    if (regmod == 3)
    { // @#addr: the value is at the address in the instruction
        hints[0] = Disasm_MemoryHint(memoryController, processor.IsHaltMode(),
            std::format(L"({:06o})", value), value, byteword);
    }
    else if (regmod == 6) // PC-relative, after the offset word
    {
        const auto ADDRESS = static_cast<uint16_t>(curaddr + value);
        hints[0] = Disasm_MemoryHint(memoryController, processor.IsHaltMode(),
            std::format(L"({:06o})", ADDRESS), ADDRESS, byteword);
    }
    else if (regmod == 7)  // PC-relative pointer and operand
    {
        const auto ADDRESS = static_cast<uint16_t>(curaddr + value);
        std::tie(hints[0], hints[1]) = Disasm_PointerHint(processor, memoryController,
            std::format(L"({:06o})", ADDRESS), ADDRESS, byteword);
    }
    return hints;
}

// Join source and destination pieces, aligning a lone destination beneath line 1.
static std::wstring Disasm_JoinHints(std::wstring_view src,
        std::wstring_view dst, size_t dstColumn)
{
    if (!src.empty() && !dst.empty())
    {
        return src == dst ? std::wstring(src) : std::format(L"{}, {}", src, dst);
    }
    if (!src.empty())
    {
        return std::wstring(src);
    }
    if (dst.empty())
    {
        return {};
    }
    constexpr size_t ALIGNMENT_LIMIT = 63;
    const size_t COLUMN = dstColumn + dst.size() < ALIGNMENT_LIMIT ? dstColumn : 0;
    return std::wstring(COLUMN, L' ') + std::wstring(dst);
}

static OperandHints Disasm_InstructionHint(std::span<const uint16_t, 3> memory, const CProcessor& processor,
        const CMemoryController& memoryController, int srcreg, int srcmod, int dstreg, int dstmod, bool byteword)
{
    OperandHints source, destination;
    HintRegs regs;
    for (int i = 0; i < 8; ++i)
    {
        regs.r[i] = processor.GetReg(i);
    }
    size_t next_word = 1;
    uint16_t curaddr = processor.GetPC() + 2;

    if (srcreg >= 0)
    {
        uint16_t extra_word = 0;
        if (Disasm_HasExtraWord(srcreg, srcmod))
        {
            extra_word = memory[next_word++];
            curaddr += 2;
        }
        if (srcreg == 7)
        {
            source = Disasm_RegisterHintPC(processor, memoryController, srcmod, byteword, curaddr, extra_word);
        }
        else
        {
            source = Disasm_RegisterHint(processor, memoryController, regs, srcreg, srcmod, byteword, extra_word);
            Disasm_ApplySideEffect(regs, srcreg, srcmod, byteword);
        }
    }
    if (dstreg >= 0)
    {
        uint16_t extra_word = 0;
        if (Disasm_HasExtraWord(dstreg, dstmod))
        {
            extra_word = memory[next_word++];
            curaddr += 2;
        }
        if (dstreg == 7)
        {
            destination = Disasm_RegisterHintPC(processor, memoryController, dstmod, byteword, curaddr, extra_word);
        }
        else
        {
            destination = Disasm_RegisterHint(processor, memoryController, regs, dstreg, dstmod, byteword, extra_word);
        }
    }

    const size_t DST_COLUMN = !source[0].empty() && !destination[0].empty() && source[0] != destination[0]
        ? source[0].size() + 2 : 0;
    return {Disasm_JoinHints(source[0], destination[0], 0),
            Disasm_JoinHints(source[1], destination[1], DST_COLUMN),
            Disasm_JoinHints(source[2], destination[2], DST_COLUMN)};
}
// Prepare the lines of the instruction hint for a regular instruction.
static DisasmHint Disasm_InstructionHintLines(std::span<const uint16_t, 3> memory, const CProcessor& processor,
        const CMemoryController& memoryController)
{
    DisasmHint hint;
    auto& buffer = hint.lines[0];
    auto& buffer2 = hint.lines[1];
    auto& buffer3 = hint.lines[2];
    uint16_t instr = memory.front();

    // Source and Destination
    if ((instr & ~static_cast<uint16_t>(0107777)) == PI_MOV || (instr & ~static_cast<uint16_t>(0107777)) == PI_CMP ||
        (instr & ~static_cast<uint16_t>(0107777)) == PI_BIT || (instr & ~static_cast<uint16_t>(0107777)) == PI_BIC || (instr & ~static_cast<uint16_t>(0107777)) == PI_BIS ||
        (instr & ~static_cast<uint16_t>(0007777)) == PI_ADD || (instr & ~static_cast<uint16_t>(0007777)) == PI_SUB)
    {
        int srcreg = (instr >> 6) & 7;
        int srcmod = (instr >> 9) & 7;
        int dstreg = instr & 7;
        int dstmod = (instr >> 3) & 7;
        // The bit 15 is the byte flag, except for SUB (0160000), which is a word operation
        bool ok_byte = (instr & 0100000) != 0 && (instr & ~static_cast<uint16_t>(0007777)) != PI_SUB;
        hint.lines = Disasm_InstructionHint(memory, processor, memoryController, srcreg, srcmod, dstreg, dstmod, ok_byte);
    }

    // Register and Destination
    if ((instr & ~static_cast<uint16_t>(0777)) == PI_MUL || (instr & ~static_cast<uint16_t>(0777)) == PI_DIV ||
        (instr & ~static_cast<uint16_t>(0777)) == PI_ASH || (instr & ~static_cast<uint16_t>(0777)) == PI_ASHC ||
        (instr & ~static_cast<uint16_t>(0777)) == PI_XOR)
    {
        int srcreg = (instr >> 6) & 7;
        int dstreg = instr & 7;
        int dstmod = (instr >> 3) & 7;
        if ((instr & ~static_cast<uint16_t>(0777)) != PI_XOR)
        {
            // MUL, DIV, ASH, ASHC are written "operand, register": line 1 is the operand piece, then the register.
            // DIV and ASHC use the register pair Rn:Rn|1, so they show both; for an odd Rn the pair is Rn itself.
            // A register that the operand piece already shows is not repeated.
            bool ok_pair = (instr & ~static_cast<uint16_t>(0777)) == PI_DIV || (instr & ~static_cast<uint16_t>(0777)) == PI_ASHC;
            hint.lines = Disasm_InstructionHint(memory, processor, memoryController, -1, -1, dstreg, dstmod, false);
            for (int reg = srcreg; reg <= (ok_pair ? (srcreg | 1) : srcreg); reg++)
            {
                if (reg == dstreg && dstmod == 0)
                {
                    continue;
                }
                buffer += std::format(L"{}{}={:06o}",
                    buffer.empty() ? L"" : L", ", registerNames[reg], processor.GetReg(reg));
            }
        }
        else
        { // XOR is written "register, operand"
            hint.lines = Disasm_InstructionHint(memory, processor, memoryController, srcreg, 0, dstreg, dstmod, false);
        }
    }

    // Destination only
    if ((instr & ~static_cast<uint16_t>(0100077)) == PI_CLR || (instr & ~static_cast<uint16_t>(0100077)) == PI_COM ||
        (instr & ~static_cast<uint16_t>(0100077)) == PI_INC || (instr & ~static_cast<uint16_t>(0100077)) == PI_DEC || (instr & ~static_cast<uint16_t>(0100077)) == PI_NEG ||
        (instr & ~static_cast<uint16_t>(0100077)) == PI_TST ||
        (instr & ~static_cast<uint16_t>(0100077)) == PI_ASR || (instr & ~static_cast<uint16_t>(0100077)) == PI_ASL ||
        (instr & ~static_cast<uint16_t>(077)) == PI_SWAB || (instr & ~static_cast<uint16_t>(077)) == PI_SXT ||
        (instr & ~static_cast<uint16_t>(077)) == PI_MTPS || (instr & ~static_cast<uint16_t>(077)) == PI_MFPS)
    {
        int dstreg = instr & 7;
        int dstmod = (instr >> 3) & 7;
        // The bit 15 is the byte flag: CLRB...ASLB, MTPS and MFPS are byte operations, SWAB and SXT are not
        hint.lines = Disasm_InstructionHint(memory, processor, memoryController, -1, -1, dstreg, dstmod, (instr & 0100000) != 0);

        // MFPS, MTPS: also the low byte of the PSW; SXT: also the N flag, the value of the result is -N
        std::wstring extra;
        if ((instr & ~static_cast<uint16_t>(077)) == PI_MFPS || (instr & ~static_cast<uint16_t>(077)) == PI_MTPS)
        {
            extra = std::format(L"PS={:03o}", processor.GetPSW() & 0377);
        }
        else if ((instr & ~static_cast<uint16_t>(077)) == PI_SXT)
        {
            extra = std::format(L"N={}", ((processor.GetPSW() & PSW_N) != 0) ? L'1' : L'0');
        }
        if (!extra.empty())
        {
            buffer += (buffer.empty() ? L"" : L", ") + extra;
        }
    }

    // ADC, SBC, ROR, ROL: destination only, and also show C flag
    if ((instr & ~static_cast<uint16_t>(0100077)) == PI_ADC || (instr & ~static_cast<uint16_t>(0100077)) == PI_SBC ||
        (instr & ~static_cast<uint16_t>(0100077)) == PI_ROR || (instr & ~static_cast<uint16_t>(0100077)) == PI_ROL)
    {
        int dstreg = instr & 7;
        int dstmod = (instr >> 3) & 7;
        hint.lines = Disasm_InstructionHint(memory, processor, memoryController, -1, -1, dstreg, dstmod, (instr & 0100000) != 0);
        uint16_t psw = processor.GetPSW();
        buffer += std::format(L"{}C={}", buffer.empty() ? L"" : L", ", ((psw & PSW_C) != 0) ? L'1' : L'0');
    }

    // CLC..CCC, SEC..SCC -- show flags
    if ((instr >= 0000241 && instr <= 0000257) || (instr >= 0000261 && instr <= 0000277))
    {
        uint16_t psw = processor.GetPSW();
        buffer = std::format(L"C={}, V={}, Z={}, N={}",
            ((psw & PSW_C) != 0) ? L'1' : L'0', ((psw & PSW_V) != 0) ? L'1' : L'0',
            ((psw & PSW_Z) != 0) ? L'1' : L'0', ((psw & PSW_N) != 0) ? L'1' : L'0');
    }

    // JSR, JMP: the destination, except the relative and the absolute addressing, which have the arrow;
    // JSR also shows its link register (CALL, JSR PC, has none to show)
    bool ok_jsr = (instr & ~static_cast<uint16_t>(0777)) == PI_JSR;
    if (ok_jsr || (instr & ~static_cast<uint16_t>(077)) == PI_JMP)
    {
        bool ok_trivial = (instr & 077) == 067 || (instr & 077) == 037;
        int linkreg = ok_jsr ? ((instr >> 6) & 7) : -1;
        if (linkreg == 7)
        {
            linkreg = -1;
        }
        int dstreg = ok_trivial ? -1 : (instr & 7);
        int dstmod = ok_trivial ? -1 : ((instr >> 3) & 7);
        if (linkreg >= 0 || dstreg >= 0)
        {
            hint.lines = Disasm_InstructionHint(memory, processor, memoryController,
                linkreg, (linkreg >= 0) ? 0 : -1, dstreg, dstmod, false);
        }
        // The word at the jump target is the next instruction, not data, so it is never shown. What is shown is how
        // the target is calculated, in the form "expression=address": R1-2=XXXXXX, R1+N=XXXXXX. For (Rn) and (Rn)+
        // the target is Rn, which line 1 shows already. For a deferred mode the address is the one of the pointer, and
        // the next line shows the pointer, which is the target: (XXXXXX)=XXXXXX; @(Rn)+ has it as (Rn)=XXXXXX.
        // The lines are aligned under the destination piece of line 1 (after the JSR link register).
        buffer3.clear();
        if (dstreg == 7)
        {
            buffer2.clear();
        }
        else if (dstreg >= 0 && (dstmod == 1 || dstmod == 2))
        {
            buffer2.clear();
        }
        else if (dstreg >= 0 && dstmod >= 4)
        {
            size_t column = 0;
            while (column < buffer2.size() && buffer2[column] == L' ')
            {
                column++;
            }
            std::wstring expr;
            uint16_t address = processor.GetReg(dstreg);
            if (dstmod == 4 || dstmod == 5)
            {
                address -= 2;
                expr = std::format(L"{}-2", registerNames[dstreg]);
            }
            else
            {
                address += memory[1];  // the index word follows the instruction
                expr = std::format(L"{}+{:o}", registerNames[dstreg], memory[1]);
            }
            const std::wstring INDENT(column, L' ');
            buffer2 = INDENT + std::format(L"{}={:06o}", expr, address);
            if (dstmod == 5 || dstmod == 7)
            { // the pointer is the target
                buffer3 = INDENT + Disasm_MemoryHint(memoryController, processor.IsHaltMode(),
                                       std::format(L"({:06o})", address), address, false);
            }
        }
    }

    // FADD, FSUB, FMUL, FDIV: the register points at the arguments, the first one at (Rn), the second at (Rn+4);
    // the roles are not claimed, the values are shown by position. Line 1: the register; lines 2 and 3: the two values.
    if ((instr & ~static_cast<uint16_t>(7)) == PI_FADD || (instr & ~static_cast<uint16_t>(7)) == PI_FSUB ||
        (instr & ~static_cast<uint16_t>(7)) == PI_FMUL || (instr & ~static_cast<uint16_t>(7)) == PI_FDIV)
    {
        int reg = instr & 7;
        uint16_t regval = processor.GetReg(reg);
        buffer = std::format(L"{}={:06o}", registerNames[reg], regval);
        buffer2 = Disasm_PairHint(memoryController, processor.IsHaltMode(), std::format(L"({})", registerNames[reg]), regval);
        buffer3 = Disasm_PairHint(memoryController, processor.IsHaltMode(), std::format(L"({}+4)", registerNames[reg]), static_cast<uint16_t>(regval + 4));
    }

    // HALT mode commands (000010..000037): in USER mode they trap as a reserved instruction, so the hint is only the mode
    if (instr >= 0000010 && instr <= 0000037 && !processor.IsHaltMode())
    {
        buffer = L"USER mode";
    }
    else if (instr >= 0000010 && instr <= 0000017)  // RUN / START, STEP: PC and PSW are taken from the copies
    {
        buffer = std::format(L"PC'={:06o}, PS'={:06o}", processor.GetCPC(), processor.GetCPSW());
    }
    else if (instr == 0000032 || instr == 0000033)  // WCPC: CPC <- R0
    {
        buffer = std::format(L"R0={:06o}, PC'={:06o}", processor.GetReg(0), processor.GetCPC());
    }
    else if (instr >= 0000034 && instr <= 0000037)  // WCPS: CPSW <- R0
    {
        buffer = std::format(L"R0={:06o}, PS'={:06o}", processor.GetReg(0), processor.GetCPSW());
    }
    else if (instr == PI_MFUS)
    {
        buffer = std::format(L"R5={:06o}, R0={:06o}", processor.GetReg(5), processor.GetReg(0));
        // the word that becomes R0, read from the USER mode memory map
        buffer2 = Disasm_MemoryHint(memoryController, false, L"(R5)", processor.GetReg(5), false);
    }
    else if (instr == PI_MTUS)
    {
        buffer = std::format(L"R0={:06o}, R5={:06o}", processor.GetReg(0), processor.GetReg(5));
        // the word that will be overwritten, in the USER mode memory map
        buffer2 = Disasm_MemoryHint(memoryController, false, L"(R5-2)", static_cast<uint16_t>(processor.GetReg(5) - 2), false);
    }
    else if (instr == 0000022 || instr == 0000023)  // RCPC / MFPC
    {
        buffer = std::format(L"PC'={:06o}, R0={:06o}", processor.GetCPC(), processor.GetReg(0));
    }
    else if (instr >= 0000024 && instr <= 0000027)  // RCPS / MFPS
    {
        buffer = std::format(L"PS'={:06o}, R0={:06o}", processor.GetCPSW(), processor.GetReg(0));
    }
    else if (instr == PI_RSEL)
    {
        buffer = std::format(L"SEL={:06o}, R0={:06o}", memoryController.GetSelRegister(), processor.GetReg(0));
    }

    if ((instr & ~static_cast<uint16_t>(077)) == PI_MARK)
    {
        // MARK nn: SP = PC + 2*nn, PC = R5, R5 = (SP)+; here PC is the address of MARK, the instruction is one word long
        uint16_t spnew = static_cast<uint16_t>(processor.GetPC() + 2 + (2 * (instr & 077)));
        buffer = std::format(L"R5={:06o}", processor.GetReg(5));
        buffer2 = Disasm_MemoryHint(memoryController, processor.IsHaltMode(), std::format(L"({:06o})", spnew), spnew, false);
    }

    if (!buffer.empty())
    {
        hint.count = 1;
    }
    if (!buffer2.empty())
    {
        hint.count = 2;
    }
    if (!buffer3.empty())
    {
        hint.count = 3;
    }
    return hint;
}

DisasmHint Disasm_GetInstructionHint(std::span<const uint16_t> memory,
    const CProcessor& processor, const CMemoryController& memoryController)
{
    if (memory.empty())
    {
        return {};
    }
    const auto WORDS = PadHintWords(memory);
    return Disasm_InstructionHintLines(WORDS, processor, memoryController);
}

DisasmHint Disasm_GetHint(std::span<const uint16_t> memory,
    const CProcessor& processor, const CMemoryController& memoryController)
{
    if (memory.empty())
    {
        return {};
    }
    const auto WORDS = PadHintWords(memory);
    auto jump = Disasm_JumpHintLines(WORDS, processor, memoryController);
    DisasmHint hint;
    if (!jump.first.empty())
    {
        hint.lines[0] = std::move(jump.first);
        hint.lines[1] = std::move(jump.second);
        hint.count = hint.lines[1].empty() ? 1 : 2;
    }
    else
    {
        hint = Disasm_InstructionHintLines(WORDS, processor, memoryController);
    }
    hint.isJump = Disasm_IsJumpInstruction(WORDS[0]);
    hint.jumpPredict = jump.predict;
    return hint;
}

// Round the absolute value to the 24-bit mantissa of the FIS number
static double Disasm_RoundMantissa24(double value)
{
    int e = 0;
    double m = std::frexp(std::fabs(value), &e);
    return std::ldexp(std::floor((m * 16777216.0) + 0.5), e - 24);
}

std::wstring Disasm_FloatToString(uint16_t high, uint16_t low)
{
    int exp = (high >> 7) & 0xFF;
    double res = NAN;
    if (exp == 0)
    { // zero exponent means real zero (0.0)
        res = 0.0;
    }
    else if (exp >= 3)
    {
        // DEC and IEEE single share the layout; DEC exponent = IEEE exponent + 2
        // (bias 128 and mantissa 0.1m vs bias 127 and 1.m), so subtract 1 from the high 7 bits of exponent
        uint32_t bits = (static_cast<uint32_t>(high) << 16) | low;
        bits = (bits & 0x80FFFFFF) | (((((bits >> 24) & 0x7F) - 1) & 0x7F) << 24);
        res = std::bit_cast<float>(bits);
    }
    else  // the result would be denormal in IEEE single
    {
        uint32_t mant = ((static_cast<uint32_t>(high) << 16 | low) & 0x7FFFFF) | 0x800000;
        res = std::ldexp(static_cast<double>(mant) / 16777216.0, exp - 128);
        if ((high & 0x8000) != 0)
        {
            res = -res;
        }
    }
    // Use the shortest representation that gives back the same 24-bit mantissa (at most 9 digits);
    // "%g" with a short precision switches to the exponent form too early, so keep the integer digits
    int digits = 1;
    if (res != 0.0)
    {
        int intdigits = static_cast<int>(std::floor(std::log10(std::fabs(res)))) + 1;
        if (intdigits > 1 && intdigits <= 9)
        {
            digits = intdigits;
        }
    }
    for (; digits < 9; digits++)
    {
        const auto TEXT = std::format(L"{:.{}g}", res, digits);
        if (Disasm_RoundMantissa24(std::wcstod(TEXT.c_str(), nullptr)) == Disasm_RoundMantissa24(res))
        {
            return TEXT;
        }
    }
    return std::format(L"{:.9g}", res);
}
