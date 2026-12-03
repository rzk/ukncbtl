/*  This file is part of UKNCBTL.
    UKNCBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    UKNCBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
UKNCBTL. If not, see <http://www.gnu.org/licenses/>. */

#include "Memory.h"

#include "Board.h"
#include "Processor.h"
#include "MemoryWord.h"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>

CMemoryController::CMemoryController()
{
    m_pMapping.fill(ADDRTYPE_NONE);
}

CMemoryController::~CMemoryController() = default;

void CMemoryController::AttachDevices(std::span<const CBusDevice* const> devices)
{
    m_pDevices.assign(devices.begin(), devices.end());

    // Update the memory map
    UpdateMemoryMap();
}

void CMemoryController::UpdateMemoryMap()
{
    m_pMapping.fill(ADDRTYPE_NONE);

    for (size_t device = 0; device < m_pDevices.size(); ++device)
    {
        const CBusDevice* p_device = m_pDevices[device];
        uint8_t device_index = static_cast<uint8_t>(device + 1) | ADDRTYPE_IO;
        for (const auto& range : p_device->GetAddressRanges())
        {
            for (uint32_t addr = range.start; addr < static_cast<uint32_t>(range.start) + range.length && addr < m_pMapping.size(); addr++)
            {
                m_pMapping[addr] = device_index;
            }
        }
    }
}

// Read word from memory for debugger
// To check if the address is valid: (addrtype != ADDRTYPE_IO) && (addrtype != ADDRTYPE_DENY)
MemoryWordView CMemoryController::GetWordView(uint16_t address, bool okHaltMode, bool okExec) const
{
    uint16_t offset = 0;
    const int ADDRTYPE = TranslateAddress(address, okHaltMode, okExec, &offset, true);
    uint16_t value = 0;

    switch (ADDRTYPE)
    {
    case ADDRTYPE_RAM0:
        value = m_pBoard->GetRAMWord(0, offset); break;
    case ADDRTYPE_RAM1:
        value = m_pBoard->GetRAMWord(1, offset); break;
    case ADDRTYPE_RAM2:
        value = m_pBoard->GetRAMWord(2, offset); break;
    case ADDRTYPE_RAM12:
        value = memory::MakeWord(
                m_pBoard->GetRAMByte(1, offset / 2),
                m_pBoard->GetRAMByte(2, offset / 2)); break;
    case ADDRTYPE_ROMCART1:
        value = m_pBoard->GetROMCartWord(1, offset); break;
    case ADDRTYPE_ROMCART2:
        value = m_pBoard->GetROMCartWord(2, offset); break;
    case ADDRTYPE_ROM:
        value = m_pBoard->GetROMWord(offset); break;
    case ADDRTYPE_IO:  // I/O port, not memory
    case ADDRTYPE_DENY:  // This memory is inaccessible for reading
    case ADDRTYPE_NONE:
        break;
    default:
        assert(false);  // Unexpected address type
        break;
    }
    return {.value = value, .addressType = ADDRTYPE};
}

uint16_t CMemoryController::GetWord(uint16_t address, bool okHaltMode, bool okExec)
{
    uint16_t offset = 0;
    int addrtype = TranslateAddress(address, okHaltMode, okExec, &offset);

    switch (addrtype)
    {
    case ADDRTYPE_RAM0:
        return m_pBoard->GetRAMWord(0, offset);
    case ADDRTYPE_RAM1:
        return m_pBoard->GetRAMWord(1, offset);
    case ADDRTYPE_RAM2:
        return m_pBoard->GetRAMWord(2, offset);
    case ADDRTYPE_RAM12:
        return memory::MakeWord(
                m_pBoard->GetRAMByte(1, offset / 2),
                m_pBoard->GetRAMByte(2, offset / 2));
    case ADDRTYPE_ROM:
        return m_pBoard->GetROMWord(offset);
    case ADDRTYPE_IO:
        //TODO: What to do if okExec == true ?
        return GetPortWord(address);
    case ADDRTYPE_ROMCART1:
        return m_pBoard->GetROMCartWord(1, offset);
    case ADDRTYPE_ROMCART2:
        return m_pBoard->GetROMCartWord(2, offset);
    case ADDRTYPE_DENY:
    case ADDRTYPE_NONE:
        m_pProcessor->MemoryError();
        return 0;
    }

    assert(false);  // If we are here - then addrtype has invalid value
    return 0;
}

uint8_t CMemoryController::GetByte(uint16_t address, bool okHaltMode)
{
    uint16_t offset = 0;
    int addrtype = TranslateAddress(address, okHaltMode, false, &offset);

    switch (addrtype)
    {
    case ADDRTYPE_RAM0:
        return m_pBoard->GetRAMByte(0, offset);
    case ADDRTYPE_RAM1:
        return m_pBoard->GetRAMByte(1, offset);
    case ADDRTYPE_RAM2:
        return m_pBoard->GetRAMByte(2, offset);
    case ADDRTYPE_RAM12:
        if ((offset & 1) == 0)
        {
            return m_pBoard->GetRAMByte(1, offset / 2);
        }
        else
        {
            return m_pBoard->GetRAMByte(2, offset / 2);
        }
    case ADDRTYPE_ROM:
        return m_pBoard->GetROMByte(offset);
    case ADDRTYPE_IO:
        //TODO: What to do if okExec == true ?
        return GetPortByte(address);
    case ADDRTYPE_ROMCART1:
        return m_pBoard->GetROMCartByte(1, offset);
    case ADDRTYPE_ROMCART2:
        return m_pBoard->GetROMCartByte(2, offset);
    case ADDRTYPE_DENY:
    case ADDRTYPE_NONE:
        m_pProcessor->MemoryError();
        return 0;
    }

    assert(false);  // If we are here - then addrtype has invalid value
    return 0;
}

void CMemoryController::SetWord(uint16_t address, bool okHaltMode, uint16_t word)
{
    uint16_t offset = 0;
    int addrtype = TranslateAddress(address, okHaltMode, false, &offset);

    switch (addrtype)
    {
    case ADDRTYPE_RAM0:
        m_pBoard->SetRAMWord(0, offset, word);
        return;
    case ADDRTYPE_RAM1:
        m_pBoard->SetRAMWord(1, offset, word);
        return;
    case ADDRTYPE_RAM2:
        m_pBoard->SetRAMWord(2, offset, word);
        return;
    case ADDRTYPE_RAM12:
        m_pBoard->SetRAMByte(1, offset / 2, static_cast<uint8_t>(word & 0xff));
        m_pBoard->SetRAMByte(2, offset / 2, static_cast<uint8_t>((word >> 8) & 0xff));
        return;
    case ADDRTYPE_IO:
        SetPortWord(address, word);
        return;
    case ADDRTYPE_ROMCART1:
    case ADDRTYPE_ROMCART2:
    case ADDRTYPE_ROM:
        // Nothing to do: writing to ROM
        return;
    case ADDRTYPE_DENY:
    case ADDRTYPE_NONE:
        m_pProcessor->MemoryError();
        return;
    }

    assert(false);  // If we are here - then addrtype has invalid value
}

void CMemoryController::SetByte(uint16_t address, bool okHaltMode, uint8_t byte)
{
    uint16_t offset = 0;
    int addrtype = TranslateAddress(address, okHaltMode, false, &offset);

    switch (addrtype)
    {
    case ADDRTYPE_RAM0:
        m_pBoard->SetRAMByte(0, offset, byte);
        return;
    case ADDRTYPE_RAM1:
        m_pBoard->SetRAMByte(1, offset, byte);
        return;
    case ADDRTYPE_RAM2:
        m_pBoard->SetRAMByte(2, offset, byte);
        return;
    case ADDRTYPE_RAM12:
        if ((offset & 1) == 0)
        {
            m_pBoard->SetRAMByte(1, offset / 2, byte);
        }
        else
        {
            m_pBoard->SetRAMByte(2, offset / 2, byte);
        }
        return;
    case ADDRTYPE_IO:
        SetPortByte(address, byte);
        return;
    case ADDRTYPE_ROMCART1:
    case ADDRTYPE_ROMCART2:
    case ADDRTYPE_ROM:
        // Nothing to do: writing to ROM
        return;
    case ADDRTYPE_DENY:
    case ADDRTYPE_NONE:
        m_pProcessor->MemoryError();
        return;
    }

    assert(false);  // If we are here - then addrtype has invalid value
}
