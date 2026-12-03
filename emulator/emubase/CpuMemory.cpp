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
#include "ImageSerialization.h"
#include <cstdint>
#include <span>


// CPU memory controller
// is connected to RAM plane 1 & 2.
//
// 174000-177777 I/O - USER - read/write
// 160000-173777     - USER - access denied
// 000000-157777 RAM - USER - read/write/execute
//
// 174000-177777 I/O - HALT - read/write
// 174000-177777 RAM - HALT - execute
// 160000-173777 RAM - HALT - read/write/execute
// 000000-157777 RAM - HALT - read/write/execute
//
// For RAM access, bytes at even addresses (low byte of word) belongs to plane 1,
// and bytes at odd addresses (high byte of word) - belongs to plane 2.

CFirstMemoryController::CFirstMemoryController()
{
    m_Port176640 = 0;
    m_Port176642 = 0;
    m_Port176644 = 0;
    m_Port176646 = 0;
    m_Port176560 = m_Port176562 = m_Port176566 = 0;  // Network adapter
    m_Port176564 = 0200;
    m_Port176570 = m_Port176572 = m_Port176576 = 0;  // RS-232 ports
    m_Port176574 = 0200;
    m_NetStation = 0;
}

void CFirstMemoryController::DCLO_Signal()
{
    m_Port176564 = 0200;
    m_Port176574 = 0200;
}

void CFirstMemoryController::ResetDevices()
{
    m_pBoard->ChanResetByCPU();
    m_Port176644 = 0;
    m_pProcessor->InterruptVIRQ(6, 0);
    m_Port176560 = 0;
    m_Port176564 = 0200;
    m_Port176570 = 0;
    m_Port176574 = 0200;
    //TODO
}

int CFirstMemoryController::TranslateAddress(uint16_t address, bool okHaltMode, bool /*okExec*/, uint16_t* pOffset, bool okView) const
{
    if ((!okView) && ((m_Port176644 & 0x101) == 0x101) && (address == m_Port176646) && (((m_Port176644 & 2) == 2) == okHaltMode))
    {
        m_pProcessor->InterruptVIRQ(6, m_Port176644 & 0xFC);
    }
    if (address < 0160000)    // CPU RAM (plane 1 & 2)
    {
        *pOffset = address;
        return ADDRTYPE_RAM12;
    }
    else
    {
        if (okHaltMode)
        {
            // HALT mode
            *pOffset = address;
            return ADDRTYPE_RAM12;
        }
        else
        {
            *pOffset = address;
            return ADDRTYPE_IO;
        }
    }

    //ASSERT(false);  // If we are here - then if isn't cover all addresses
    //return 0;
}

uint8_t CFirstMemoryController::GetPortByte(uint16_t address)
{
    uint16_t word = GetPortWord(address);
    return (static_cast<uint8_t>(address & 1) != 0U) ? static_cast<uint8_t>((word >> 8) & 0xff) : static_cast<uint8_t>(word & 0xff);
}

uint16_t CFirstMemoryController::GetPortWord(uint16_t address)
{
    switch (address)
    {
    case 0176640:
    case 0176641:
        return m_Port176640;  // Plane address register
    case 0176642:
    case 0176643:
        m_Port176642 = memory::MakeWord(m_pBoard->GetRAMByte(1, m_Port176640), m_pBoard->GetRAMByte(2, m_Port176640));
        return m_Port176642;  // Plane 1 & 2 data register

    case 0176644: case 0176645:
        return (m_Port176644 & 0x200);
    case 0176646: case 0176647:
        return 0;

    case 0177560:
    case 0177561:
        return m_pBoard->ChanRxStateGetCPU(0);
    case 0177562:
    case 0177563:
        return m_pBoard->ChanReadByCPU(0);
    case 0177564:
    case 0177565:
        return m_pBoard->ChanTxStateGetCPU(0);

    case 0176660:
    case 0176661:
        return m_pBoard->ChanRxStateGetCPU(1);
    case 0176662:
    case 0176663:
        return m_pBoard->ChanReadByCPU(1);
    case 0176664:
    case 0176665:
        return m_pBoard->ChanTxStateGetCPU(1);
    case 0176674:
    case 0176675:
        return m_pBoard->ChanTxStateGetCPU(2);
    case 0177566:
    case 0177567:
    case 0176666:
    case 0176667:
    case 0176676:
    case 0176677:
    case 0176670:
    case 0176671:
    case 0176672:
    case 0176673:
        return 0;

    case 0176560: //network
    case 0176561: // Network adapter: receiver status register
        return (m_Port176560 + m_NetStation);
    case 0176562: // Network adapter: receiver data register
    case 0176563: // lower 8 bits are readable
        m_Port176560 &= ~010200;  // Reset bit 12 and bit 7
        return (m_Port176562 + m_NetStation);
    case 0176564: // Network adapter: transmitter status register
    case 0176565:
        return (m_Port176564 + m_NetStation);
    case 0176566: // Network adapter: transmitter data register
    case 0176567:
        return (0360 + m_NetStation);

    case 0176570:  // Serial: receiver status register
    case 0176571:
        return m_Port176570;
    case 0176572:  // Serial: receiver data register
    case 0176573:  // lower 8 bits are readable
        m_Port176570 &= ~010200;  // Reset bit 12 and bit 7
        return m_Port176572;
    case 0176574:  // Serial: transmitter status register
    case 0176575:
        return m_Port176574;
    case 0176576:  // Serial: transmitter data register
    case 0176577:
        return 0370;

    default:
        if (!(((m_Port176644 & 0x103) == 0x100) && m_Port176646 == address))
        {
            m_pProcessor->MemoryError();
        }
        return 0x0;
    }

    //ASSERT(0);
    //return 0;
}


// Read word from port for debugger
uint16_t CFirstMemoryController::GetPortView(uint16_t address) const
{
    switch (address)
    {
    case 0176640:  return m_Port176640;  // Plane address register
    case 0176642:  return m_Port176642;  // Plane 1 & 2 data register

        //TODO

    default:
        return 0;
    }
}

void CFirstMemoryController::SetPortByte(uint16_t address, uint8_t byte)
{
    uint16_t word = ((address & 1) != 0) ? (static_cast<uint16_t>(byte)) << 8 : static_cast<uint16_t>(byte);
    switch (address)
    {
    case 0176640:  // Plane address register
    case 0176641:
        SetPortWord(address, word);
        break;
    case 0176642:  // Plane 1 & 2 data register
        m_Port176642 &= 0xFF00;
        m_Port176642 |= word;
        m_pBoard->SetRAMByte(1, m_Port176640, static_cast<uint8_t>(word & 0xff));
        break;
    case 0176643:
        m_Port176642 &= 0xFF;
        m_Port176642 |= word;
        m_pBoard->SetRAMByte(2, m_Port176640, static_cast<uint8_t>((word >> 8) & 0xff));
        break;

    case 0176644: case 0176645:
        SetPortWord(address, word);
        break;
    case 0176646: case 0176647:
        SetPortWord(address, word);
        break;

    case 0177560:
        m_pBoard->ChanRxStateSetCPU(0, static_cast<uint8_t>(word));
        break;
    case 0177561:
        m_pBoard->ChanRxStateSetCPU(0, 0);
        break;
    case 0177562:
    case 0177563:
        break;
    case 0177564:
        m_pBoard->ChanTxStateSetCPU(0, static_cast<uint8_t>(word));
        break;
    case 0177565:
        m_pBoard->ChanTxStateSetCPU(0, 0);
        break;
    case 0177566:  // TX data, channel 0
        m_pBoard->ChanWriteByCPU(0, static_cast<uint8_t>(word));
        break;
    case 0177567:
        m_pBoard->ChanWriteByCPU(0, 0);
        break;
    case 0176660:
        m_pBoard->ChanRxStateSetCPU(1, static_cast<uint8_t>(word));
        break;
    case 0176661:
        m_pBoard->ChanRxStateSetCPU(1, 0);
        break;
    case 0176662:
    case 0176663:
        break ;
    case 0176664:
        m_pBoard->ChanTxStateSetCPU(1, static_cast<uint8_t>(word));
        break;
    case 0176665:
        m_pBoard->ChanTxStateSetCPU(1, 0);
        break;
    case 0176666:  // TX data, channel 1
        m_pBoard->ChanWriteByCPU(1, static_cast<uint8_t>(word));
        break;
    case 0176667:
        m_pBoard->ChanWriteByCPU(1, 0);
        break;
    case 0176674:
        m_pBoard->ChanTxStateSetCPU(2, static_cast<uint8_t>(word));
        break;
    case 0176675:
        m_pBoard->ChanTxStateSetCPU(2, 0);
        break;
    case 0176676:  // TX data, channel 2
        m_pBoard->ChanWriteByCPU(2, static_cast<uint8_t>(word));
        break;
    case 0176677:
        m_pBoard->ChanWriteByCPU(2, 0);
        break;
    case 0176670:
    case 0176671:
    case 0176672:
    case 0176673:
        break;

    case 0176560: //network
    case 0176561: // Network adapter: receiver status register
        m_Port176560 = (m_Port176560 & ~0104) | (word & 0104);  // Bits 2,6 only
        break;
    case 0176562: // Network adapter: receiver data register
    case 0176563: // not writable
        return;
    case 0176564: // Network adapter: transmitter status register
    case 0176565:
        m_Port176564 = (m_Port176564 & ~0105) | (word & 0105);  // Bits 0,2,6
        break;
    case 0176566: // Network adapter: transmitter data register
    case 0176567: // lower 8 bits are writable
        m_Port176566 = word & 0xff;
        m_Port176564 &= ~0200;  // Reset bit 7 (Ready)
        break;

    case 0176570:  // Serial: receiver status register
    case 0176571:
        m_Port176570 = (m_Port176570 & ~0100) | (word & 0100);  // Bit 6 only
        break;
    case 0176572:  // Serial: receiver data register
    case 0176573:  // not writable
        return;
    case 0176574:  // Serial: transmitter status register
    case 0176575:
        m_Port176574 = (m_Port176574 & ~0105) | (word & 0105);  // Bits 0,2,6
        break;
    case 0176576:  // Serial: transmitter data register
    case 0176577:  // lower 8 bits are writable
        m_Port176576 = word & 0xff;
        m_Port176574 &= ~0200;  // Reset bit 7 (Ready)
        break;

    default:
        if (!(((m_Port176644 & 0x103) == 0x100) && m_Port176646 == address))
        {
            m_pProcessor->MemoryError();
        }
        break;
    }
}

void CFirstMemoryController::SetPortWord(uint16_t address, uint16_t word)
{
    switch (address)
    {
    case 0176640:  // Plane address register
    case 0176641:
        m_Port176640 = word;
        m_Port176642 = memory::MakeWord(
                m_pBoard->GetRAMByte(1, m_Port176640), m_pBoard->GetRAMByte(2, m_Port176640));
        break;
    case 0176642:  // Plane 1 & 2 data register
    case 0176643:
        m_Port176642 = word;
        m_pBoard->SetRAMByte(1, m_Port176640, static_cast<uint8_t>(word & 0xff));
        m_pBoard->SetRAMByte(2, m_Port176640, static_cast<uint8_t>((word >> 8) & 0xff));
        break;

    case 0176644: case 0176645:
        word &= 0x3FF;
        m_Port176644 = word;
        if ((word & 0x101) == 0x101)
        {
            if (m_pProcessor->GetVIRQ(6) != 0)
            {
                m_pProcessor->InterruptVIRQ(6, word & 0xFC);
            }
        }
        else
        {
            m_pProcessor->InterruptVIRQ(6, 0);
        }
        break;
    case 0176646: case 0176647:
        m_Port176646 = word;
        break;

    case 0177560:
    case 0177561:
        m_pBoard->ChanRxStateSetCPU(0, static_cast<uint8_t>(word));
        break;
    case 0177562:
    case 0177563:
        break;

    case 0177564:
    case 0177565:
        m_pBoard->ChanTxStateSetCPU(0, static_cast<uint8_t>(word));
        break;
    case 0177566:  // TX data, channel 0
    case 0177567:
        m_pBoard->ChanWriteByCPU(0, static_cast<uint8_t>(word));
        break;
    case 0176660:
    case 0176661:
        m_pBoard->ChanRxStateSetCPU(1, static_cast<uint8_t>(word));
        break;
    case 0176662:
    case 0176663:
        break ;
    case 0176664:
    case 0176665:
        m_pBoard->ChanTxStateSetCPU(1, static_cast<uint8_t>(word));
        break;
    case 0176666:  // TX data, channel 1
    case 0176667:
        m_pBoard->ChanWriteByCPU(1, static_cast<uint8_t>(word));
        break;
    case 0176674:
    case 0176675:
        m_pBoard->ChanTxStateSetCPU(2, static_cast<uint8_t>(word));
        break;
    case 0176676:  // TX data, channel 2
    case 0176677:
        m_pBoard->ChanWriteByCPU(2, static_cast<uint8_t>(word));
        break;
    case 0176670:
    case 0176671:
    case 0176672:
    case 0176673:
        break;

    case 0176560: //network
    case 0176561: // Network adapter: receiver status register
        if (((m_Port176560 & 0300) == 0200) && ((word & 0100) != 0))
        {
            m_pProcessor->InterruptVIRQ(9, 0360);
        }
        m_Port176560 = (m_Port176560 & ~0104) | (word & 0104);  // Bits 2,6 only
        break;
    case 0176562:  // Network adapter: receiver data register
    case 0176563:  // not writable
        return;
    case 0176564:  // Network adapter: transmitter status register
    case 0176565:
        if (((m_Port176564 & 0300) == 0200) && ((word & 0100) != 0))
        {
            m_pProcessor->InterruptVIRQ(10, 0364);
        }
        m_Port176564 = (m_Port176564 & ~0105) | (word & 0105);  // Bits 0,2,6
        break;
    case 0176566:  // Network adapter: transmitter data register
    case 0176567:  // lower 8 bits are writable
        m_Port176566 = word & 0xff;
        m_Port176564 &= ~0200;  // Reset bit 7 (Ready)
        break;

    case 0176570:  // Serial: receiver status register
    case 0176571:
        m_Port176570 = (m_Port176570 & ~0100) | (word & 0100);  // Bit 6 only
        break;
    case 0176572:  // Serial: receiver data register
    case 0176573:  // not writable
        return;
    case 0176574:  // Serial: transmitter status register
    case 0176575:
        if (((m_Port176574 & 0300) == 0200) && ((word & 0100) != 0))
        {
            m_pProcessor->InterruptVIRQ(8, 0374);
        }
        m_Port176574 = (m_Port176574 & ~0105) | (word & 0105);  // Bits 0,2,6
        break;
    case 0176576:  // Serial: transmitter data register
    case 0176577:  // lower 8 bits are writable
        m_Port176576 = word & 0xff;
        m_Port176574 &= ~128;  // Reset bit 7 (Ready)
        break;

    default:
        if (!(((m_Port176644 & 0x103) == 0x100) && m_Port176646 == address))
        {
            m_pProcessor->MemoryError();
        }
        break;
    }
}

bool CFirstMemoryController::SerialInput(uint8_t inputByte)
{
    if ((m_Port176570 & 0200) != 0)
    {                            // Ready?
        m_Port176570 |= 010000;  // Set Overflow flag
    }
    else
    {
        m_Port176572 = static_cast<uint16_t>(inputByte);
        m_Port176570 |= 0200;  // Set Ready flag
        if ((m_Port176570 & 0100) != 0)
        { // Interrupt?
            return true;
        }
    }

    return false;
}

bool CFirstMemoryController::NetworkInput(uint8_t inputByte)
{
    if ((m_Port176560 & 0200) != 0)
    {                            // Ready?
        m_Port176560 |= 010000;  // Set Overflow flag
    }
    else
    {
        m_Port176562 = static_cast<uint16_t>(inputByte);
        m_Port176560 |= 0200;  // Set Ready flag
        if ((m_Port176560 & 0100) != 0)
        { // Interrupt?
            return true;
        }
    }

    return false;
}


//////////////////////////////////////////////////////////////////////
//
// CPU memory/IO controller image format (64 bytes):
//   2*8 bytes      8 port registers
//    48 bytes      Reserved

void CFirstMemoryController::SaveToImage(std::span<uint8_t, 64> image)
{
    image::Writer writer(image);
    writer.word(m_Port176640);
    writer.word(m_Port176642);
    writer.word(m_Port176644);
    writer.word(m_Port176646);
    writer.word(m_Port176570);
    writer.word(m_Port176572);
    writer.word(m_Port176574);
    writer.word(m_Port176576);
}
void CFirstMemoryController::LoadFromImage(std::span<const uint8_t, 64> image)
{
    image::Reader reader(image);
    m_Port176640 = reader.word();
    m_Port176642 = reader.word();
    m_Port176644 = reader.word();
    m_Port176646 = reader.word();
    m_Port176570 = reader.word();
    m_Port176572 = reader.word();
    m_Port176574 = reader.word();
    m_Port176576 = reader.word();
}
