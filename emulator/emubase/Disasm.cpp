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
#include "DisasmDetail.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cwchar>
#include <format>
#include <utility>
#include <cstdint>
#include <optional>
#include <span>
#include <string>


namespace {
using disasm_detail::registerNames;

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
    const auto words = disasm_detail::PadWords(memory);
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
    double res = 0.0;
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
