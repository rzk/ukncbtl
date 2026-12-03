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
#include "ImageSerialization.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>

// PPU memory controller
// is connected to RAM plane 0 and ROM.
//
// 177000-177777 I/O - only read/write
// 100000-176777 ROM - full access - read/write/execute
// 000000-077777 RAM - full access - read/write/execute

CSecondMemoryController::CSecondMemoryController()
{
    m_Port177010 = m_Port177012 = m_Port177014 = 0;

    m_Port177026 = m_Port177024 = 0;
    m_Port177020 = m_Port177022 = 0;
    m_Port177016 = 0;

    m_Port177700 = m_Port177702 = 0;
    m_Port177716 = 0;

    m_Port177054 = 01401;

    m_Port177100 = m_Port177101 = m_Port177102 = 0377;

    m_okMouse = false;
    m_mousedx = m_mousedy = 0;
    m_mouseflags = 0;
}

void CSecondMemoryController::DCLO_Signal()
{
    DCLO_177716();
}

void CSecondMemoryController::ResetDevices()
{
    Init_177716();
    m_pBoard->ChanResetByPPU();
    //TODO
}

void CSecondMemoryController::UpdateMemoryMap()
{
    CMemoryController::UpdateMemoryMap();

    auto mapping = std::span{m_pMapping};

    // 000000-077777 - PPU RAM
    std::ranges::fill(mapping.first<0100000>(), ADDRTYPE_RAM0);

    // 100000-117777 - Window block 0
    uint8_t filler = ADDRTYPE_NONE;
    if ((m_Port177054 & 16) != 0)
    { // Port 177054 bit 4 set => RAM selected
        std::ranges::fill(mapping.subspan<0100000, 020000>(), ADDRTYPE_RAM0);
    }
    else if ((m_Port177054 & 1) != 0)
    { // ROM selected
        std::ranges::fill(mapping.subspan<0100000, 020000>(), ADDRTYPE_ROM);
    }
    else if ((m_Port177054 & 14) != 0) // ROM cartridge selected
    {
        const int SLOT = (m_Port177054 & 8) == 0 ? 1 : 2;
        const bool VALID_BANK = (m_Port177054 & 6) != 0;
        filler = VALID_BANK ? (SLOT == 1 ? ADDRTYPE_ROMCART1 : ADDRTYPE_ROMCART2) : ADDRTYPE_DENY;
        std::ranges::fill(mapping.subspan<0100000, 010000>(), filler);
        if (!m_pBoard->IsHardImageAttached(SLOT))
        {
            std::ranges::fill(mapping.subspan<0110000, 010000>(), filler);
        }
    }

    // 120000-137777 - Window block 1
    filler = ((m_Port177054 & 32) == 0 ? ADDRTYPE_ROM : ADDRTYPE_RAM0);  // Port 177054 bit 5 set => RAM selected
    std::ranges::fill(mapping.subspan<0120000, 020000>(), filler);

    // 140000-157777 - Window block 2
    filler = ((m_Port177054 & 64) == 0 ? ADDRTYPE_ROM : ADDRTYPE_RAM0);  // Port 177054 bit 6 set => RAM selected
    std::ranges::fill(mapping.subspan<0140000, 020000>(), filler);

    // 160000-176777 - Window block 3
    filler = ((m_Port177054 & 128) == 0 ? ADDRTYPE_ROM : ADDRTYPE_RAM0);  // Port 177054 bit 7 set => RAM selected
    std::ranges::fill(mapping.subspan<0160000, 017000>(), filler);

    // 177000-177777 - I/O addresses
    for (uint16_t addr = 0177777; addr >= 0177000; addr--)
    {
        if ((m_pMapping[addr] & (128 + 64)) != ADDRTYPE_IO)
        {
            m_pMapping[addr] = ADDRTYPE_IO;
        }
    }
}

int CSecondMemoryController::TranslateAddress(uint16_t address, bool /*okHaltMode*/, bool okExec, uint16_t* pOffset, bool /*okView*/) const
{
    switch ((address >> 13) & 7)
    {
    default:  // case 0..3 - 000000-077777 - PPU RAM
        {
            *pOffset = address;
            return ADDRTYPE_RAM0;
        }
    case 4:  // 100000-117777 - Window block 0
        {
            if ((m_Port177054 & 16) != 0)  // Port 177054 bit 4 set => RAM selected
            {
                *pOffset = address;
                return ADDRTYPE_RAM0;
            }
            if ((m_Port177054 & 1) != 0)  // ROM selected
            {
                *pOffset = address - 0100000;
                return ADDRTYPE_ROM;
            }
            if ((m_Port177054 & 14) != 0)  // ROM cartridge selected
            {
                int slot = ((m_Port177054 & 8) == 0) ? 1 : 2;
                if (m_pBoard->IsHardImageAttached(slot) && address >= 0110000)
                {
                    *pOffset = address;
                    return ADDRTYPE_IO;  // 110000-117777 - HDD ports
                }
                const int BANK = (m_Port177054 & 6) >> 1;
                // Bit 3 selects the slot independently of the bank and IDE ports.
                if (BANK != 0 && m_pBoard->IsROMCartridgeLoaded(slot))
                {
                    *pOffset = address - 0100000 + static_cast<uint16_t>((BANK - 1) << 13);
                    return (slot == 1) ? ADDRTYPE_ROMCART1 : ADDRTYPE_ROMCART2;
                }
                return ADDRTYPE_DENY;
            }
            return ADDRTYPE_NONE;
        }
    case 5:  // 120000-137777 - Window block 1
        {
            if ((m_Port177054 & 32) != 0)  // Port 177054 bit 5 set => RAM selected
            {
                *pOffset = address;
                return ADDRTYPE_RAM0;
            }
            *pOffset = address - 0100000;
            return ADDRTYPE_ROM;
        }
    case 6:  // 140000-157777 - Window block 2
        {
            if ((m_Port177054 & 64) != 0)  // Port 177054 bit 6 set => RAM selected
            {
                *pOffset = address;
                return ADDRTYPE_RAM0;
            }
            *pOffset = address - 0100000;
            return ADDRTYPE_ROM;
        }
    case 7:  // 160000-177777 - Window block 3 and I/O
        {
            if (address >= 0177000)  // 177000-177777 - I/O addresses
            {
                if (okExec)    // Execution on this address is denied
                {
                    *pOffset = 0;
                    return ADDRTYPE_DENY;
                }
                else
                {
                    *pOffset = address;
                    return ADDRTYPE_IO;
                }
            }

            // 160000-176777 - Window block 3
            if ((m_Port177054 & 128) != 0)  // Port 177054 bit 7 set => RAM selected
            {
                *pOffset = address;
                return ADDRTYPE_RAM0;
            }
            *pOffset = address - 0100000;
            return ADDRTYPE_ROM;
        }
    }

    //ASSERT(false);  // If we are here - then if isn't cover all addresses
    //return ADDRTYPE_NONE;
}

void CSecondMemoryController::ApplyKeyboardScan(uint8_t code, bool notify)
{
    m_Port177702 = code;
    if (!notify)
    {
        return;
    }
    m_Port177700 |= 0200;
    if ((m_Port177700 & 0100) != 0)
    {
        m_pProcessor->InterruptVIRQ(3, 0300);
    }
}

std::optional<uint8_t> CSecondMemoryController::PollPrinterOutput()
{
    const bool STROBE = (m_Port177102 & 0x80) != 0;
    const bool ACKNOWLEDGED = (m_Port177101 & 0x80) != 0;
    if (STROBE && ACKNOWLEDGED)
    {
        m_Port177101 &= ~0x80;
    }
    if (!STROBE && !ACKNOWLEDGED)
    {
        return m_Port177100;
    }
    return std::nullopt;
}

// Keyboard key pressed or released
void CSecondMemoryController::KeyboardEvent(uint8_t scancode, bool okPressed)
{
    if (okPressed)
    {
        m_Port177702 = (scancode & 0177);
    }
    else
    {
        m_Port177702 = (scancode & 017) | 0200;
    }

    m_Port177700 |= 0200;  // Set bit 7 - "data ready" flag

    if ((m_Port177700 & 0100) != 0)  // Keyboard interrupt enabled
    {
        m_pProcessor->InterruptVIRQ(3, 0300);
    }
}

// A new bit from the tape input received
bool CSecondMemoryController::TapeInput(bool inputBit)
{
    bool res = false;
    // Check port 177716 bit 2
    if ((m_Port177716 & 4) != 0)
    {
        // Check port 177716 bit 0 old state
        uint16_t tape_bit_old = (m_Port177716 & 1);
        uint16_t tape_bit_new = inputBit ? 0 : 1;
        if (tape_bit_new != tape_bit_old)
        {
            res = true;
            m_Port177716 = (m_Port177716 & 0177776) | tape_bit_new;
            //if ((m_Port177716 & 8) == 0)
            {
                m_pProcessor->InterruptVIRQ(3, 0310);
            }
        }
    }
    return res;
}

bool CSecondMemoryController::TapeOutput()
{
    return (m_Port177716 & 2) != 0;
}

void CSecondMemoryController::DCLO_177716()
{
    m_Port177716 &= 0077717;
    CProcessor* p_cpu = m_pBoard->GetCPU();
    p_cpu->SetHALTPin(false);
    p_cpu->SetDCLOPin(false);
    p_cpu->SetACLOPin(true);
}

void CSecondMemoryController::Init_177716()
{
    m_Port177716 &= 0117461;
}

void CSecondMemoryController::MouseMove(int16_t dx, int16_t dy, bool btnLeft, bool btnRight)
{
    // Clamp before narrowing: accumulated int16_t deltas can otherwise wrap.
    m_mousedx = static_cast<int16_t>(std::clamp(static_cast<int>(m_mousedx) + dx, -256, 256));
    m_mousedy = static_cast<int16_t>(std::clamp(static_cast<int>(m_mousedy) - dy, -256, 256));
    m_mouseflags = (btnLeft ? 0x0100 : 0) | (btnRight ? 0x0001 : 0);
}

//////////////////////////////////////////////////////////////////////
//
// PPU memory/IO controller image format (64 bytes):
//   2*12 bytes     12 port registers
//      3 bytes     3 port registers
//     37 bytes     Reserved

void CSecondMemoryController::SaveToImage(std::span<uint8_t, 64> image)
{
    image::Writer writer(image);
    writer.word(m_Port177010);
    writer.word(m_Port177012);
    writer.word(m_Port177014);

    writer.word(m_Port177016);
    writer.word(m_Port177020);
    writer.word(m_Port177022);
    writer.word(m_Port177024);
    writer.word(m_Port177026);

    writer.word(m_Port177700);
    writer.word(m_Port177702);
    writer.word(m_Port177716);

    writer.word(m_Port177054);


    writer.byte(m_Port177100);
    writer.byte(m_Port177101);
    writer.byte(m_Port177102);
}
void CSecondMemoryController::LoadFromImage(std::span<const uint8_t, 64> image)
{
    image::Reader reader(image);
    m_Port177010 = reader.word();
    m_Port177012 = reader.word();
    m_Port177014 = reader.word();

    m_Port177016 = reader.word();
    m_Port177020 = reader.word();
    m_Port177022 = reader.word();
    m_Port177024 = reader.word();
    m_Port177026 = reader.word();

    m_Port177700 = reader.word();
    m_Port177702 = reader.word();
    m_Port177716 = reader.word();

    m_Port177054 = reader.word();


    m_Port177100 = reader.byte();
    m_Port177101 = reader.byte();
    m_Port177102 = reader.byte();

    UpdateMemoryMap();
}
