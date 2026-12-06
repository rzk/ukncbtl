/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_EMUBASE_DISASMDETAIL_H_INCLUDED
#define UKNCBTL_EMULATOR_EMUBASE_DISASMDETAIL_H_INCLUDED

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

namespace disasm_detail
{
inline constexpr std::array<const wchar_t*, 8> registerNames{
    L"R0", L"R1", L"R2", L"R3", L"R4", L"R5", L"SP", L"PC"};

inline std::array<std::uint16_t, 3> PadWords(std::span<const std::uint16_t> memory)
{
    std::array<std::uint16_t, 3> words{};
    std::ranges::copy(memory.first((std::min)(memory.size(), words.size())), words.begin());
    return words;
}
}

#endif // UKNCBTL_EMULATOR_EMUBASE_DISASMDETAIL_H_INCLUDED
