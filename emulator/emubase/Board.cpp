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

namespace
{
class MappedBusDevice final : public CBusDevice
{
public:
    MappedBusDevice(const wchar_t* name, std::span<const BusAddressRange> ranges)
        : name_(name), ranges_(ranges) {}

    const wchar_t* GetName() const override { return name_; }
    std::span<const BusAddressRange> GetAddressRanges() const override { return ranges_; }

private:
    const wchar_t* name_;
    std::span<const BusAddressRange> ranges_;
};

constexpr auto ProcessorTimerAddressRanges = std::to_array<BusAddressRange>(
{
    {0177710, 6},  // 177710-177715
});

constexpr auto CpuChannelsAddressRanges = std::to_array<BusAddressRange>(
{
    {0176660, 16},
    {0177560, 8},
});

constexpr auto PpuChannelsAddressRanges = std::to_array<BusAddressRange>(
{
    {0177060, 16},
});

constexpr auto NetworkAdapterAddressRanges = std::to_array<BusAddressRange>(
{
    {0176560, 8},
});

constexpr auto SerialPortAddressRanges = std::to_array<BusAddressRange>(
{
    {0176570, 8},
});

constexpr auto CpuMemoryAccessAddressRanges = std::to_array<BusAddressRange>(
{
    {0176640, 8},
});

constexpr auto PpuMemoryAccessAddressRanges = std::to_array<BusAddressRange>(
{
    {0177010, 16},
    {0177054, 2},
});

constexpr auto ProgrammablePortAddressRanges = std::to_array<BusAddressRange>(
{
    {0177100, 4},  // i8255 ports
});

constexpr auto KeyboardAddressRanges = std::to_array<BusAddressRange>(
{
    {0177700, 6},
});

constexpr auto FloppyControllerAddressRanges = std::to_array<BusAddressRange>(
{
    {0177130, 4},
});

constexpr auto HardDriveAddressRanges = std::to_array<BusAddressRange>(
{
    {0110000, 010000},
});
}

CMotherboard::CMotherboard()
    : m_pCPU(std::make_unique<CProcessor>(L"CPU")),
      m_pPPU(std::make_unique<CProcessor>(L"PPU")),
      m_pFirstMemCtl(std::make_unique<CFirstMemoryController>()),
      m_pSecondMemCtl(std::make_unique<CSecondMemoryController>()),
      m_pFloppyCtl(std::make_unique<CFloppyController>())
{
    for (auto& chip : m_pSoundAY)
        chip = std::make_unique<CSoundAY>();

    // Connect devices
    m_pCPU->AttachMemoryController(m_pFirstMemCtl.get());
    m_pFirstMemCtl->Attach(this, m_pCPU.get());
    m_pPPU->AttachMemoryController(m_pSecondMemCtl.get());
    m_pSecondMemCtl->Attach(this, m_pPPU.get());

    // Allocate memory for RAM and ROM
    for (auto& plane : m_pRAM)
        plane = std::make_unique<RamPlane>();
    m_pROM = std::make_unique<SystemRom>();

    // Prepare bus devices
    m_cpuDeviceOwners[0] = std::make_unique<MappedBusDevice>(L"Processor timer", ProcessorTimerAddressRanges);
    m_cpuDeviceOwners[1] = std::make_unique<MappedBusDevice>(L"CPU-PPU channels", CpuChannelsAddressRanges);
    m_cpuDeviceOwners[2] = std::make_unique<MappedBusDevice>(L"Network adapter", NetworkAdapterAddressRanges);
    m_cpuDeviceOwners[3] = std::make_unique<MappedBusDevice>(L"Serial port", SerialPortAddressRanges);
    m_cpuDeviceOwners[4] = std::make_unique<MappedBusDevice>(L"Memory access", CpuMemoryAccessAddressRanges);
    m_ppuDeviceOwners[0] = std::make_unique<MappedBusDevice>(L"Processor timer", ProcessorTimerAddressRanges);
    m_ppuDeviceOwners[1] = std::make_unique<MappedBusDevice>(L"CPU-PPU channels", PpuChannelsAddressRanges);
    m_ppuDeviceOwners[2] = std::make_unique<MappedBusDevice>(L"Memory access", PpuMemoryAccessAddressRanges);
    m_ppuDeviceOwners[3] = std::make_unique<MappedBusDevice>(L"Programmable port", ProgrammablePortAddressRanges);
    m_ppuDeviceOwners[4] = std::make_unique<MappedBusDevice>(L"Keyboard", KeyboardAddressRanges);
    m_ppuDeviceOwners[5] = std::make_unique<MappedBusDevice>(L"Floppy controller", FloppyControllerAddressRanges);
    m_ppuDeviceOwners[6] = std::make_unique<MappedBusDevice>(L"Hard drive", HardDriveAddressRanges);

    for (std::size_t i = 0; i < m_cpuDeviceOwners.size(); ++i)
        m_pCpuDevices[i] = m_cpuDeviceOwners[i].get();
    for (std::size_t i = 0; i < m_ppuDeviceOwners.size(); ++i)
        m_pPpuDevices[i] = m_ppuDeviceOwners[i].get();

    m_pFirstMemCtl->AttachDevices(m_pCpuDevices);
    m_pSecondMemCtl->AttachDevices(m_pPpuDevices);
}

CMotherboard::~CMotherboard() = default;

CMemoryController* CMotherboard::GetCPUMemoryController() { return m_pFirstMemCtl.get(); }
CMemoryController* CMotherboard::GetPPUMemoryController() { return m_pSecondMemCtl.get(); }

void CMotherboard::SetInstructionCallback(INSTRUCTIONCALLBACK callback)
{
    m_pCPU->SetInstructionCallback(callback);
    m_pPPU->SetInstructionCallback(callback);
}

void CMotherboard::SetInstructionCallbackWithContext(INSTRUCTIONCONTEXTCALLBACK callback, void* context)
{
    m_pCPU->SetInstructionCallbackWithContext(callback, context);
    m_pPPU->SetInstructionCallbackWithContext(callback, context);
}

void CMotherboard::SetInterruptCallback(INTERRUPTCALLBACK callback)
{
    m_pCPU->SetInterruptCallback(callback);
    m_pPPU->SetInterruptCallback(callback);
}

void CMotherboard::SetInterruptCallbackWithContext(INTERRUPTCONTEXTCALLBACK callback, void* context)
{
    m_pCPU->SetInterruptCallbackWithContext(callback, context);
    m_pPPU->SetInterruptCallbackWithContext(callback, context);
}

void CMotherboard::Reset ()
{
    m_pPPU->SetDCLOPin(true);
    m_pPPU->SetACLOPin(true);

    ResetFloppy();

    if (m_pHardDrives[0] != nullptr)
        m_pHardDrives[0]->Reset();
    if (m_pHardDrives[1] != nullptr)
        m_pHardDrives[1]->Reset();

    m_cputicks = 0;
    m_pputicks = 0;
    m_lineticks = 0;
    m_timer = 0;
    m_timerreload = 0;
    m_timerflags = 0;
    m_timerdivider = 0;

    m_chan0disabled = 0;

    m_scanned_key = 0;
    m_kbd_matrix.fill({});
    m_kbd_matrix[3].row_Y = 0xFF;

    m_nSoundAYReg.fill({});
    m_pSoundAY[0]->Reset();
    m_pSoundAY[1]->Reset();
    m_pSoundAY[2]->Reset();

    //ChanResetByCPU();
    //ChanResetByPPU();

    // We always start with PPU
    m_pPPU->SetDCLOPin(false);
    m_pPPU->SetACLOPin(false);
}

void CMotherboard::SetNetStation(uint16_t station)
{
    CFirstMemoryController* pMemCtl = m_pFirstMemCtl.get();
    pMemCtl->m_NetStation = station;
}

void CMotherboard::SetMouse(bool onoff)
{
    m_pSecondMemCtl->SetMouse(onoff);
}

void CMotherboard::MouseMove(int16_t dx, int16_t dy, bool btnLeft, bool btnRight)
{
    m_pSecondMemCtl->MouseMove(dx, dy, btnLeft, btnRight);
}

// Key pressed or released
void CMotherboard::KeyboardEvent(uint8_t scancode, bool okPressed)
{
    uint8_t row_Y = scancode & 0xF;
    uint8_t col_X = (scancode & 0x70) >> 4;
    uint8_t bit_X = 1 << col_X;
    if (okPressed)
        m_kbd_matrix[row_Y].row_Y |= bit_X;
    else
        m_kbd_matrix[row_Y].row_Y &= ~bit_X;
}

uint16_t CMotherboard::GetKeyboardRegister()
{
    uint16_t w7214 = GetRAMWord(0, 07214);
    uint8_t b22556 = GetRAMByte(0, 022556);

    uint16_t res = 0;
    switch (w7214)
    {
    case 010534: //fix
    case 07234:  //main
        res = (b22556 & 0200) ? KEYB_RUS : KEYB_LAT;
        break;
    case 07514: //lower register
        res = (b22556 & 0200) ? (KEYB_RUS | KEYB_LOWERREG) : (KEYB_LAT | KEYB_LOWERREG);
        break;
    case 07774: //graph
        res = KEYB_RUS;
        break;
    case 010254: //control
        res = KEYB_LAT;
        break;
    default:
        res = KEYB_LAT;
        break;
    }
    return res;
}

void CMotherboard::SetSerialCallbacks(SERIALINCALLBACK incallback, SERIALOUTCALLBACK outcallback)
{
    if (incallback == nullptr || outcallback == nullptr)  // Reset callbacks
    {
        m_SerialInCallback = nullptr;
        m_SerialOutCallback = nullptr;
        //TODO: Set port value to indicate we are not ready to translate
    }
    else
    {
        m_SerialInCallback = incallback;
        m_SerialOutCallback = outcallback;
        //TODO: Set port value to indicate we are ready to translate
    }
}

void CMotherboard::SetParallelOutCallback(PARALLELOUTCALLBACK outcallback)
{
    m_ParallelOutContextCallback = nullptr;
    m_ParallelOutContext = nullptr;
    CSecondMemoryController* pMemCtl = m_pSecondMemCtl.get();
    if (outcallback == nullptr)  // Reset callback
    {
        pMemCtl->m_Port177101 &= ~2;  // Reset OnLine flag
        m_ParallelOutCallback = nullptr;
    }
    else
    {
        pMemCtl->m_Port177101 |= 2;  // Set OnLine flag
        m_ParallelOutCallback = outcallback;
    }
}

void CMotherboard::SetParallelOutCallbackWithContext(PARALLELOUTCONTEXTCALLBACK outcallback, void* context)
{
    SetParallelOutCallback(nullptr);
    if (outcallback)
    {
        auto* controller = m_pSecondMemCtl.get();
        controller->m_Port177101 |= 2;
        m_ParallelOutContextCallback = outcallback;
        m_ParallelOutContext = context;
    }
}

void CMotherboard::SetNetworkCallbacks(NETWORKINCALLBACK incallback, NETWORKOUTCALLBACK outcallback)
{
    if (incallback == nullptr || outcallback == nullptr)  // Reset callbacks
    {
        m_NetworkInCallback = nullptr;
        m_NetworkOutCallback = nullptr;
        //TODO: Set port value to indicate we are not ready to translate
    }
    else
    {
        m_NetworkInCallback = incallback;
        m_NetworkOutCallback = outcallback;
        //TODO: Set port value to indicate we are ready to translate
    }
}
