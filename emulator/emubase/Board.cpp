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
#include "util/Profiler.h"

#include "Emubase.h"

#include <algorithm>
#include <cassert>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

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
        {.start = 0177710, .length = 6}, // 177710-177715
    });

constexpr auto CpuChannelsAddressRanges = std::to_array<BusAddressRange>(
    {
        {.start = 0176660, .length = 16},
        {.start = 0177560, .length = 8},
    });

constexpr auto PpuChannelsAddressRanges = std::to_array<BusAddressRange>(
    {
        {.start = 0177060, .length = 16},
    });

constexpr auto NetworkAdapterAddressRanges = std::to_array<BusAddressRange>(
    {
        {.start = 0176560, .length = 8},
    });

constexpr auto SerialPortAddressRanges = std::to_array<BusAddressRange>(
    {
        {.start = 0176570, .length = 8},
    });

constexpr auto CpuMemoryAccessAddressRanges = std::to_array<BusAddressRange>(
    {
        {.start = 0176640, .length = 8},
    });

constexpr auto PpuMemoryAccessAddressRanges = std::to_array<BusAddressRange>(
    {
        {.start = 0177010, .length = 16},
        {.start = 0177054, .length = 2},
    });

constexpr auto ProgrammablePortAddressRanges = std::to_array<BusAddressRange>(
    {
        {.start = 0177100, .length = 4}, // i8255 ports
    });

constexpr auto KeyboardAddressRanges = std::to_array<BusAddressRange>(
    {
        {.start = 0177700, .length = 6},
    });

constexpr auto FloppyControllerAddressRanges = std::to_array<BusAddressRange>(
    {
        {.start = 0177130, .length = 4},
    });

constexpr auto HardDriveAddressRanges = std::to_array<BusAddressRange>(
    {
        {.start = 0110000, .length = 010000},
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
    {
        chip = std::make_unique<CSoundAY>();
    }

    // Connect devices
    m_pCPU->AttachMemoryController(m_pFirstMemCtl.get());
    m_pFirstMemCtl->Attach(this, m_pCPU.get());
    m_pPPU->AttachMemoryController(m_pSecondMemCtl.get());
    m_pSecondMemCtl->Attach(this, m_pPPU.get());

    // Allocate memory for RAM and ROM
    for (auto& plane : m_pRAM)
    {
        plane = std::make_unique<RamPlane>();
    }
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
    {
        m_pCpuDevices[i] = m_cpuDeviceOwners[i].get();
    }
    for (std::size_t i = 0; i < m_ppuDeviceOwners.size(); ++i)
    {
        m_pPpuDevices[i] = m_ppuDeviceOwners[i].get();
    }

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
    UKNC_PROFILE_SCOPE("Board reset");
    m_pPPU->SetDCLOPin(true);
    m_pPPU->SetACLOPin(true);

    ResetFloppy();

    if (m_pHardDrives[0] != nullptr)
    {
        m_pHardDrives[0]->Reset();
    }
    if (m_pHardDrives[1] != nullptr)
    {
        m_pHardDrives[1]->Reset();
    }

    m_cputicks = 0;
    m_pputicks = 0;
    m_lineticks = 0;
    timer_.Reset();

    m_chan0disabled = 0;

    keyboard_.Reset();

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
    CFirstMemoryController* p_mem_ctl = m_pFirstMemCtl.get();
    p_mem_ctl->m_NetStation = station;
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
void CMotherboard::KeyboardEvent(uint8_t scancode, bool pressed)
{
    keyboard_.SetKey(scancode, pressed);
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
        res = ((b22556 & 0200) != 0) ? KEYB_RUS : KEYB_LAT;
        break;
    case 07514: //lower register
        res = ((b22556 & 0200) != 0) ? (KEYB_RUS | KEYB_LOWERREG) : (KEYB_LAT | KEYB_LOWERREG);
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
    CSecondMemoryController* p_mem_ctl = m_pSecondMemCtl.get();
    if (outcallback == nullptr)  // Reset callback
    {
        p_mem_ctl->m_Port177101 &= ~2;  // Reset OnLine flag
        m_ParallelOutCallback = nullptr;
    }
    else
    {
        p_mem_ctl->m_Port177101 |= 2;  // Set OnLine flag
        m_ParallelOutCallback = outcallback;
    }
}

void CMotherboard::SetParallelOutCallbackWithContext(PARALLELOUTCONTEXTCALLBACK outcallback, void* context)
{
    SetParallelOutCallback(nullptr);
    if (outcallback != nullptr)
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
