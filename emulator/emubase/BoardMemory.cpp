/*  This file is part of UKNCBTL.
    UKNCBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    UKNCBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
UKNCBTL. If not, see <http://www.gnu.org/licenses/>. */

#include "Board.h"

#include "Emubase.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <memory>
#include <span>

void CMotherboard::LoadROM(std::span<const uint8_t, 32768> buffer)  // Load 32 KB ROM image from the buffer
{
    std::ranges::copy(buffer, m_pROM->begin());
}

void CMotherboard::LoadROMCartridge(int cartno, std::span<const uint8_t, 24 * 1024> buffer)  // Load 24 KB ROM cartridge image
{
    assert(cartno == 1 || cartno == 2);  // Only two cartridges, #1 and #2

    int cartindex = cartno - 1;
    if (m_pROMCart[cartindex] == nullptr)
    {
        m_pROMCart[cartindex] = std::make_unique<CartridgeRom>();
    }

    std::ranges::copy(buffer, m_pROMCart[cartindex]->begin());
}

void CMotherboard::LoadRAM(int plan, std::span<const uint8_t, 32768> buffer)  // Load 32 KB RAM image from the buffer
{
    assert(plan >= 0 && plan <= 2);
    std::ranges::copy(buffer, m_pRAM[plan]->begin());
}

bool CMotherboard::IsROMCartridgeLoaded(int cartno) const
{
    assert(cartno == 1 || cartno == 2);  // Only two cartridges, #1 and #2
    int cartindex = cartno - 1;
    return (m_pROMCart[cartindex] != nullptr);
}

void CMotherboard::UnloadROMCartridge(int cartno)
{
    assert(cartno == 1 || cartno == 2);  // Only two cartridges, #1 and #2
    int cartindex = cartno - 1;
    m_pROMCart[cartindex].reset();
}

uint16_t CMotherboard::GetROMWord(uint16_t offset) const
{
    assert(offset < m_pROM->size());
    offset &= 0xFFFE;
    const auto& rom = *m_pROM;
    return static_cast<uint16_t>(rom[offset] | (rom[offset + 1] << 8));
}
uint8_t CMotherboard::GetROMByte(uint16_t offset) const
{
    assert(offset < m_pROM->size());
    return (*m_pROM)[offset];
}

uint16_t CMotherboard::GetROMCartWord(int cartno, uint16_t offset) const
{
    assert(cartno == 1 || cartno == 2);
    assert(offset < std::tuple_size_v<CartridgeRom>);
    int cartindex = cartno - 1;
    if (m_pROMCart[cartindex] == nullptr)
    {
        return 0177777;
    }
    offset &= 0xFFFE;
    const auto& rom = *m_pROMCart[cartindex];
    return static_cast<uint16_t>(rom[offset] | (rom[offset + 1] << 8));
}
uint8_t CMotherboard::GetROMCartByte(int cartno, uint16_t offset) const
{
    assert(cartno == 1 || cartno == 2);
    assert(offset < std::tuple_size_v<CartridgeRom>);
    int cartindex = cartno - 1;
    if (m_pROMCart[cartindex] == nullptr)
    {
        return 0377;
    }
    return (*m_pROMCart[cartindex])[offset];
}
