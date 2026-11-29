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


uint16_t CSecondMemoryController::GetPortWord(uint16_t address)
{
    uint16_t value;
    switch (address)
    {
    case 0177010:
    case 0177011:
        return m_Port177010;  // Plane address register
    case 0177012:
    case 0177013:
        return m_Port177012;  // Plane 0 data register
    case 0177014:
    case 0177015:
        return m_Port177014;  // Plane 1 & 2 data register
    case 0177016:
    case 0177017:
        return m_Port177016;  // Sprite Color
    case 0177020:
    case 0177021:
        return m_Port177020;  // Plane 0,1,2 bits 0-3
    case 0177022:
    case 0177023:
        return m_Port177022;  // Plane 0,1,2 bits 4-7
    case 0177024:  // Load background registers
    case 0177025:
        {
            std::array<uint8_t, 3> planes{};
            planes[0] = m_pBoard->GetRAMByte(0, m_Port177010);
            planes[1] = m_pBoard->GetRAMByte(1, m_Port177010);
            planes[2] = m_pBoard->GetRAMByte(2, m_Port177010);

            m_Port177020 = 0;
            m_Port177022 = 0;

            m_Port177020 |= ((planes[0] & (1 << 0)) ? 1 : 0) << 0;
            m_Port177020 |= ((planes[0] & (1 << 1)) ? 1 : 0) << 4;
            m_Port177020 |= ((planes[0] & (1 << 2)) ? 1 : 0) << 8;
            m_Port177020 |= ((planes[0] & (1 << 3)) ? 1 : 0) << 12;
            m_Port177022 |= ((planes[0] & (1 << 4)) ? 1 : 0) << 0;
            m_Port177022 |= ((planes[0] & (1 << 5)) ? 1 : 0) << 4;
            m_Port177022 |= ((planes[0] & (1 << 6)) ? 1 : 0) << 8;
            m_Port177022 |= ((planes[0] & (1 << 7)) ? 1 : 0) << 12;

            m_Port177020 |= ((planes[1] & (1 << 0)) ? 1 : 0) << 1;
            m_Port177020 |= ((planes[1] & (1 << 1)) ? 1 : 0) << 5;
            m_Port177020 |= ((planes[1] & (1 << 2)) ? 1 : 0) << 9;
            m_Port177020 |= ((planes[1] & (1 << 3)) ? 1 : 0) << 13;
            m_Port177022 |= ((planes[1] & (1 << 4)) ? 1 : 0) << 1;
            m_Port177022 |= ((planes[1] & (1 << 5)) ? 1 : 0) << 5;
            m_Port177022 |= ((planes[1] & (1 << 6)) ? 1 : 0) << 9;
            m_Port177022 |= ((planes[1] & (1 << 7)) ? 1 : 0) << 13;

            m_Port177020 |= ((planes[2] & (1 << 0)) ? 1 : 0) << 2;
            m_Port177020 |= ((planes[2] & (1 << 1)) ? 1 : 0) << 6;
            m_Port177020 |= ((planes[2] & (1 << 2)) ? 1 : 0) << 10;
            m_Port177020 |= ((planes[2] & (1 << 3)) ? 1 : 0) << 14;
            m_Port177022 |= ((planes[2] & (1 << 4)) ? 1 : 0) << 2;
            m_Port177022 |= ((planes[2] & (1 << 5)) ? 1 : 0) << 6;
            m_Port177022 |= ((planes[2] & (1 << 6)) ? 1 : 0) << 10;
            m_Port177022 |= ((planes[2] & (1 << 7)) ? 1 : 0) << 14;
        }
        return 0;
    case 0177026:
    case 0177027:
        return m_Port177026;  // Plane Mask

    case 0177054:
    case 0177055:
        return m_Port177054;

    case 0177060:
    case 0177061:
        return m_pBoard->ChanReadByPPU(0);
    case 0177062:
    case 0177063:
        return m_pBoard->ChanReadByPPU(1);
    case 0177064:
    case 0177065:
        return m_pBoard->ChanReadByPPU(2);
    case 0177066:
    case 0177067:
        return m_pBoard->ChanRxStateGetPPU();
    case 0177070:
    case 0177071:
    case 0177072:
    case 0177073:
    case 0177074:
    case 0177075:
        return 0;
    case 0177076:
    case 0177077:
        return m_pBoard->ChanTxStateGetPPU();

    case 0177100:  // i8255 port A -- Parallel port output data
        return m_Port177100;
    case 0177101:  // i8255 port B
        return m_Port177101;
    case 0177102:  // i8255 port C
        return m_Port177102 & 0x0f;
    case 0177103:  // i8255 control
        return 0;

    case 0177360:  // Sound AY
    case 0177362:
    case 0177364:
        return 0; //m_pBoard->GetSoundAYVal((address >> 1) & 3);

    case 0177400:  // Mouse
        if (!m_okMouse)
        {
            m_pProcessor->MemoryError();
            break;
        }
        else
        {
            int16_t dx = m_mousedx;
            if (dx < -63) dx = -63;
            if (dx > 63) dx = 63;
            m_mousedx -= dx;
            int16_t dy = m_mousedy;
            if (dy < -63) dy = -63;
            if (dy > 63) dy = 63;
            m_mousedy -= dy;
            uint16_t word = static_cast<uint16_t>( (((static_cast<uint16_t>(dy)) & 127) << 9) | (((static_cast<uint16_t>(dx)) & 127) << 1) | (m_mouseflags & 0x0101) );
            return word;
        }

    case 0177700:
    case 0177701:
        return m_Port177700;  // Keyboard status
    case 0177702:  // Keyboard data
    case 0177703:
        {
            uint16_t a = m_Port177702;
            if (m_Port177700 & 0200) m_Port177702 = m_pBoard->GetScannedKey();
            m_Port177700 &= ~0200;  // Reset bit 7 - "data ready" flag
            m_pProcessor->InterruptVIRQ(3, 0);
            return a;
        }

    case 0177704:
    case 0177705:
        return 010000; //!!!

    case 0177710:
    case 0177711:
        return m_pBoard->GetTimerState();
    case 0177714:
    case 0177715:
        return m_pBoard->GetTimerValue();

    case 0177716:
    case 0177717:
        return m_Port177716;  // System control register

    case 0177130:  // FDD status
    case 0177131:
        value = m_pBoard->GetFloppyState();
        return value;
    case 0177132: //fdd data
    case 0177133:
        value = m_pBoard->GetFloppyData();
        return value;

        // HDD ports
    case 0110016: case 0111016:
    case 0110014:
    case 0110012:
    case 0110010:
    case 0110006:
    case 0110004:
    case 0110002:
    case 0110000:
        return m_pBoard->GetHardPortWord(((m_Port177054 & 8) == 0) ? 1 : 2, address);

    case 0114002:
        return 0;

    default:
        m_pProcessor->MemoryError();
        break;
    }

    return 0;
}

uint8_t CSecondMemoryController::GetPortByte(uint16_t address)
{
    uint16_t word = GetPortWord(address);
    return static_cast<uint8_t>(address & 1) ? static_cast<uint8_t>((word >> 8) & 0xff) : static_cast<uint8_t>(word & 0xff);
}

void CSecondMemoryController::SetPortByte(uint16_t address, uint8_t byte)
{
    uint16_t word = (address & 1) ? (static_cast<uint16_t>(byte)) << 8 : static_cast<uint16_t>(byte);
    if ((address >= 0110000) && (address < 0120000))
        address &= 0110016;
    switch (address)
    {
    case 0177010:
    case 0177011:
        SetPortWord(address, word);
        break;
    case 0177012:
    case 0177013:
        SetPortWord(address, word);
        break;
    case 0177014:
        m_Port177014 &= 0xFF00;
        m_Port177014 |= word;
        m_pBoard->SetRAMByte(1, m_Port177010, static_cast<uint8_t>(word & 0xff));
        break;
    case 0177015:
        m_Port177014 &= 0xFF;
        m_Port177014 |= word;
        m_pBoard->SetRAMByte(2, m_Port177010, static_cast<uint8_t>((word >> 8) & 0xff));
        break;
    case 0177016:
    case 0177017:
        SetPortWord(address, word);
        break;
    case 0177020:
    case 0177021:
        SetPortWord(address, word);
        break;
    case 0177022:
    case 0177023:
        SetPortWord(address, word);
        break;
    case 0177024:
    case 0177025:
        SetPortWord(address, word);
        break;
    case 0177026:
    case 0177027:
        SetPortWord(address, word);
        break;
    case 0177054:
    case 0177055:
        SetPortWord(address, word);
        break;

    case 0177060:
    case 0177061:
    case 0177062:
    case 0177063:
    case 0177064:
    case 0177065:
        break;
    case 0177066:  // RX status, channels 0,1,2
        m_pBoard->ChanRxStateSetPPU(static_cast<uint8_t>(word));
        break;
    case 0177067:
        m_pBoard->ChanRxStateSetPPU(0);
        break;
    case 0177070:  // TX data, channel 0
        m_pBoard->ChanWriteByPPU(0, static_cast<uint8_t>(word));
        break;
    case 0177071:
        m_pBoard->ChanWriteByPPU(0, 0);
        break;
    case 0177072:  // TX data, channel 1
        m_pBoard->ChanWriteByPPU(1, static_cast<uint8_t>(word));
        break;
    case 0177073:
        m_pBoard->ChanWriteByPPU(1, 0);
        break;
    case 0177074:
    case 0177075:
        break;
    case 0177076:  // TX status, channels 0,1
        m_pBoard->ChanTxStateSetPPU(static_cast<uint8_t>(word));
        break;
    case 0177077:
        m_pBoard->ChanTxStateSetPPU(0);
        break;

    case 0177100:  // i8255 port A -- Parallel port output data
        m_Port177100 = static_cast<uint8_t>(word & 0xff);
        break;
    case 0177101:  // i8255 port B
        break;
    case 0177102:  // i8255 port C
        m_Port177102 = static_cast<uint8_t>((m_Port177102 & 0x0f) | (word & 0xf0));
        break;
    case 0177103:  // i8255 control byte
        break;

    case 0177130:  // FDD status
    case 0177131:
        m_pBoard->SetFloppyState(word);
        break;
    case 0177132:  // FDD data
    case 0177133:
        m_pBoard->SetFloppyData(word);
        break;

    case 0177360:  // Sound AY
    case 0177362:
    case 0177364:
        m_pBoard->SetSoundAYVal((address >> 1) & 3, byte);
        break;

    case 0177400:
    case 0177401:
        if (!m_okMouse)
            m_pProcessor->MemoryError();
        break;

    case 0177700:  // Keyboard status
    case 0177701:
        SetPortWord(address, word);
        break;
    case 0177704: // fdd params:
    case 0177705:
        break;

    case 0177710: //timer status
    case 0177711:
        m_pBoard->SetTimerState(word);
        break;
    case 0177712: //timer latch
    case 0177713:
        m_pBoard->SetTimerReload(word);
        break;
    case 0177714: //timer counter
    case 0177715:
        //m_pBoard->sett
        break;
    case 0177716:  // System control register
    case 0177717:
        SetPortWord(address, word);
        break;

        // HDD ports
    case 0110016: case 0111016:
    case 0110014:
    case 0110012:
    case 0110010:
    case 0110006:
    case 0110004:
    case 0110002:
    case 0110000:
        m_pBoard->SetHardPortWord(((m_Port177054 & 8) == 0) ? 1 : 2, address, word);
        break;

    case 0114002://STUB
        break;

    default:
        m_pProcessor->MemoryError();
        //ASSERT(0);
        break;
    }
}

void CSecondMemoryController::SetPortWord(uint16_t address, uint16_t word)
{
    if ((address >= 0110000) && (address < 0120000))
        address &= 0110016;
    switch (address)
    {
    case 0177010:  // Plane address register
    case 0177011:
        m_Port177010 = word;
        m_Port177012 = m_pBoard->GetRAMByte(0, word);
        m_Port177014 = memory::MakeWord(
                m_pBoard->GetRAMByte(1, word), m_pBoard->GetRAMByte(2, word));
        break;
    case 0177012:  // Plane 0 data register
    case 0177013:
        m_Port177012 = word & 0xFF;
        m_pBoard->SetRAMByte(0, m_Port177010, static_cast<uint8_t>(word & 0xff));
        break;
    case 0177014:  // Plane 1 & 2 data register
    case 0177015:
        m_Port177014 = word;
        m_pBoard->SetRAMByte(1, m_Port177010, static_cast<uint8_t>(word & 0xff));
        m_pBoard->SetRAMByte(2, m_Port177010, static_cast<uint8_t>((word >> 8) & 0xff));
        break;

    case 0177016:  // Sprite Color
    case 0177017:
        m_Port177016 = word & 7;
        break;
    case 0177020:  // Background color code, plane 0,1,2 bits 0-3
    case 0177021:
        m_Port177020 = word;
        break;
    case 0177022:  // Background color code, plane 0,1,2 bits 4-7
    case 0177023:
        m_Port177022 = word;
        break;
    case 0177024:  // Pixel byte
    case 0177025:
        {
            m_Port177024 = word & 0xFF;
            // Convert background into planes... it could've been modified by user
            std::array<uint8_t, 3> planebyte{};
            planebyte[0] = ((m_Port177020 & (1 << 0)) ? 1 : 0) << 0;
            planebyte[0] |= ((m_Port177020 & (1 << 4)) ? 1 : 0) << 1;
            planebyte[0] |= ((m_Port177020 & (1 << 8)) ? 1 : 0) << 2;
            planebyte[0] |= ((m_Port177020 & (1 << 12)) ? 1 : 0) << 3;
            planebyte[0] |= ((m_Port177022 & (1 << 0)) ? 1 : 0) << 4;
            planebyte[0] |= ((m_Port177022 & (1 << 4)) ? 1 : 0) << 5;
            planebyte[0] |= ((m_Port177022 & (1 << 8)) ? 1 : 0) << 6;
            planebyte[0] |= ((m_Port177022 & (1 << 12)) ? 1 : 0) << 7;

            planebyte[1] = ((m_Port177020 & (1 << 1)) ? 1 : 0) << 0;
            planebyte[1] |= ((m_Port177020 & (1 << 5)) ? 1 : 0) << 1;
            planebyte[1] |= ((m_Port177020 & (1 << 9)) ? 1 : 0) << 2;
            planebyte[1] |= ((m_Port177020 & (1 << 13)) ? 1 : 0) << 3;
            planebyte[1] |= ((m_Port177022 & (1 << 1)) ? 1 : 0) << 4;
            planebyte[1] |= ((m_Port177022 & (1 << 5)) ? 1 : 0) << 5;
            planebyte[1] |= ((m_Port177022 & (1 << 9)) ? 1 : 0) << 6;
            planebyte[1] |= ((m_Port177022 & (1 << 13)) ? 1 : 0) << 7;

            planebyte[2] = ((m_Port177020 & (1 << 2)) ? 1 : 0) << 0;
            planebyte[2] |= ((m_Port177020 & (1 << 6)) ? 1 : 0) << 1;
            planebyte[2] |= ((m_Port177020 & (1 << 10)) ? 1 : 0) << 2;
            planebyte[2] |= ((m_Port177020 & (1 << 14)) ? 1 : 0) << 3;
            planebyte[2] |= ((m_Port177022 & (1 << 2)) ? 1 : 0) << 4;
            planebyte[2] |= ((m_Port177022 & (1 << 6)) ? 1 : 0) << 5;
            planebyte[2] |= ((m_Port177022 & (1 << 10)) ? 1 : 0) << 6;
            planebyte[2] |= ((m_Port177022 & (1 << 14)) ? 1 : 0) << 7;
            // Draw sprite
            planebyte[0] &= ~m_Port177024;
            if (m_Port177016 & 1)
                planebyte[0] |= m_Port177024;
            planebyte[1] &= ~m_Port177024;
            if (m_Port177016 & 2)
                planebyte[1] |= m_Port177024;
            planebyte[2] &= ~m_Port177024;
            if (m_Port177016 & 4)
                planebyte[2] |= m_Port177024;

            if ((m_Port177026 & 1) == 0)
                m_pBoard->SetRAMByte(0, m_Port177010, planebyte[0]);
            if ((m_Port177026 & 2) == 0)
                m_pBoard->SetRAMByte(1, m_Port177010, planebyte[1]);
            if ((m_Port177026 & 4) == 0)
                m_pBoard->SetRAMByte(2, m_Port177010, planebyte[2]);
        }
        break;
    case 0177026:  // Pixel mask
    case 0177027:
        m_Port177026 = word & 7;
        break;
    case 0177054:  // Address space control
    case 0177055:
        {
            uint16_t oldvalue = m_Port177054;
            m_Port177054 = word & 01777;
            if (oldvalue != m_Port177054)
                UpdateMemoryMap();
        }
        break;

    case 0177060:
    case 0177061:
    case 0177062:
    case 0177063:
    case 0177064:
    case 0177065:
        break;
    case 0177066:  // RX status, channels 0,1,2
    case 0177067:
        m_pBoard->ChanRxStateSetPPU(static_cast<uint8_t>(word));
        break;
    case 0177070:  // TX data, channel 0
    case 0177071:
        m_pBoard->ChanWriteByPPU(0, static_cast<uint8_t>(word));
        break;
    case 0177072:  // TX data, channel 1
    case 0177073:
        m_pBoard->ChanWriteByPPU(1, static_cast<uint8_t>(word));
        break;
    case 0177074:
    case 0177075:
        break;
    case 0177076:  // TX status, channels 0,1
    case 0177077:
        m_pBoard->ChanTxStateSetPPU(static_cast<uint8_t>(word));
        break;

    case 0177100:  // i8255 port A -- Parallel port output data
        m_Port177100 = static_cast<uint8_t>(word & 0xff);
        break;
    case 0177101:  // i8255 port B
        break;
    case 0177102:  // i8255 port C
        m_Port177102 = uint8_t((m_Port177102 & 0x0f) | (word & 0xf0));
        break;
    case 0177103:  // i8255 control byte
        m_Port177100 = 0377;  // Writing to control register resets port A
        break;

    case 0177130:  // FDD status
    case 0177131:
        //ASSERT(word==0);
        m_pBoard->SetFloppyState(word);
        break;
    case 0177132:  // FDD data
    case 0177133:
        //ASSERT(word==0);
        m_pBoard->SetFloppyData(word);
        break;

    case 0177360:  // Sound AY
    case 0177362:
    case 0177364:
        m_pBoard->SetSoundAYReg((address >> 1) & 3, word & 0xFF);
        break;

    case 0177400:  // Mouse
        if (!m_okMouse)
            m_pProcessor->MemoryError();
        break;

    case 0177700:  // Keyboard status
    case 0177701:
        if (((m_Port177700 & 0100) == 0) && (word & 0100) && (m_Port177700 & 0200))
            m_pProcessor->InterruptVIRQ(3, 0300);
        if ((word & 0100) == 0)
            m_pProcessor->InterruptVIRQ(3, 0);
        m_Port177700 = (m_Port177700 & 0177677) | (word & 0100);
        break;
    case 0177702:  // Keyboard data register
        break;

    case 0177704: // fdd params:
    case 0177705:
        break;

    case 0177710: //timer status
    case 0177711:
        m_pBoard->SetTimerState(word);
        break;
    case 0177712: //timer latch
    case 0177713:
        m_pBoard->SetTimerReload(word);
        break;
    case 0177714: //timer counter
    case 0177715:
        //m_pBoard->sett
        break;
    case 0177716:  // System control register
    case 0177717:
        {
            CProcessor* pCPU = m_pBoard->GetCPU();
            word &= 0137676;
            pCPU->SetHALTPin((word & 020) ? true : false);
            pCPU->SetDCLOPin((word & 040) ? true : false);
            pCPU->SetACLOPin((word & 0100000) ? false : true);
            m_Port177716 &= 1;
            m_Port177716 |= word;
            m_pBoard->SetSound(word);
            break;
        }

        // HDD ports
    case 0110016: case 0111016:
    case 0110014:
    case 0110012:
    case 0110010:
    case 0110006:
    case 0110004:
    case 0110002:
    case 0110000:
        m_pBoard->SetHardPortWord(((m_Port177054 & 8) == 0) ? 1 : 2, address, word);
        break;

    case 0114002://STUB
        break;

    default:
        m_pProcessor->MemoryError();
        break;
    }
}

// Read word from port for debugger
uint16_t CSecondMemoryController::GetPortView(uint16_t address) const
{
    switch (address)
    {
    case 0177010:  return m_Port177010;
    case 0177012:  return m_Port177012;
    case 0177014:  return m_Port177014;
    case 0177016:  return m_Port177016;
    case 0177020:  return m_Port177020;
    case 0177022:  return m_Port177022;
    case 0177024:  return m_Port177024;
    case 0177026:  return m_Port177026;
    case 0177054:  return m_Port177054;
    case 0177700:  return m_Port177700;
    case 0177716:  return m_Port177716;

        //TODO

    default:
        return 0;
    }
}
