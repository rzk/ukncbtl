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
#include "util/Profiler.h"

#include <algorithm>
#include <cstdint>
#include <span>

void CMotherboard::Tick8000 ()
{
    m_pCPU->Execute();
}
void CMotherboard::Tick6250 ()
{
    m_pPPU->Execute();
}
void CMotherboard::Tick50 ()
{
    if ((m_pPPU->GetMemoryController()->GetPortView(0177054) & 0400) == 0)
    {
        m_pPPU->TickEVNT();
    }
    if ((m_pPPU->GetMemoryController()->GetPortView(0177054) & 01000) == 0)
    {
        m_pCPU->TickEVNT();
    }
}

void CMotherboard::ExecuteCPU ()
{
    m_pCPU->Execute();
}

void CMotherboard::ExecutePPU ()
{
    m_pPPU->Execute();
}

void CMotherboard::DebugTicks()
{
    if (!m_pPPU->IsStopped())
    {
        while (m_pPPU->InterruptProcessing()) {}
        m_pPPU->CommandExecution();
        while (m_pPPU->InterruptProcessing()) {}
    }
    if (!m_pCPU->IsStopped())
    {
        while (m_pCPU->InterruptProcessing()) {}
        m_pCPU->CommandExecution();
        while (m_pCPU->InterruptProcessing()) {}
    }
    if (!m_pPPU->IsStopped())
    {
        while (m_pPPU->InterruptProcessing())
        {
        }
    }
}

/*
Each frame is 1/50 second = 20 ms = 10000 ticks, 1 tick = 2 us of machine time.
* 10000 system timer ticks - on every tick
* 1 EVNT signal, at tick 0 of the frame
* 160000 CPU ticks - 16 times per tick
* 125000 PPU ticks - 12.5 times per tick
* Drawing 312 lines
* 625 FDD ticks - every 32nd tick
* 48 COM port exchange ticks - every 416th tick
* 8?? NET port exchange ticks - every 64th tick ???
*/

static constexpr auto FRAMETICKS = 10000;  // Number of ticks in one frame
bool CMotherboard::SystemFrame()
{
    UKNC_PROFILE_SCOPE("Core frame");
    const auto EXECUTE_WITH_BREAKPOINTS = [](CProcessor& processor, std::span<const uint16_t> breakpoints)
    {
        processor.Execute();
        return !std::ranges::contains(breakpoints, processor.GetPC());
    };
    const auto EXECUTE_CPU = [&] { return EXECUTE_WITH_BREAKPOINTS(*m_pCPU, m_CPUbps); };
    const auto EXECUTE_PPU = [&] { return EXECUTE_WITH_BREAKPOINTS(*m_pPPU, m_PPUbps); };
    int frameticks = 0;  // count 10000 ticks

    m_SoundChanges = 0;
    int sound_samples_per_frame = SAMPLERATE / FRAMERATE, sound_bras_err = 0;

    const int SERIAL_OUT_TICKS = FRAMETICKS / (9600 / FRAMERATE);
    int serial_tx_count = 0;
    const int NETWORK_OUT_TICKS = 7; // FRAMETICKS / (57600 / FRAMERATE);
    int network_tx_count = 0;

    constexpr uint64_t TAPE_TICKS_PER_SECOND = FRAMETICKS * FRAMERATE;

    do
    {
        TimerTick();  // System timer tick

        if (frameticks == 0)
        {
            Tick50(); // 1/50 timer event
        }

        // CPU - 16 times, PPU - 12.5 times
        if (m_CPUbps.empty() && m_PPUbps.empty())  // No breakpoints, no need to check
        {
            /*  0 */  m_pCPU->Execute();  m_pPPU->Execute();
            /*  1 */  m_pCPU->Execute();  m_pPPU->Execute();
            /*  2 */  m_pCPU->Execute();  m_pPPU->Execute();  m_pCPU->Execute();
            /*  3 */  m_pCPU->Execute();  m_pPPU->Execute();
            /*  4 */  m_pCPU->Execute();  m_pPPU->Execute();
            /*  5 */  m_pCPU->Execute();  m_pPPU->Execute();  m_pCPU->Execute();
            /*  6 */  m_pCPU->Execute();  m_pPPU->Execute();
            /*  7 */  m_pCPU->Execute();  m_pPPU->Execute();
            /*  8 */  m_pCPU->Execute();  m_pPPU->Execute();  m_pCPU->Execute();
            /*  9 */  m_pCPU->Execute();  m_pPPU->Execute();
            /* 10 */  m_pCPU->Execute();  m_pPPU->Execute();
            /* 11 */  m_pCPU->Execute();  m_pPPU->Execute();  m_pCPU->Execute();
            if ((frameticks & 1) == 0)  // (frameticks % 2 == 0) PPU extra ticks
            {
                m_pPPU->Execute();
            }
        }
        else  // Have breakpoint, need to check
        {
            /*  0 */ if (!EXECUTE_CPU() || !EXECUTE_PPU())
            {
                return false;
            }
            /*  1 */ if (!EXECUTE_CPU() || !EXECUTE_PPU())
            {
                return false;
            }
            /*  2 */ if (!EXECUTE_CPU() || !EXECUTE_PPU() || !EXECUTE_CPU())
            {
                return false;
            }
            /*  3 */ if (!EXECUTE_CPU() || !EXECUTE_PPU())
            {
                return false;
            }
            /*  4 */ if (!EXECUTE_CPU() || !EXECUTE_PPU())
            {
                return false;
            }
            /*  5 */ if (!EXECUTE_CPU() || !EXECUTE_PPU() || !EXECUTE_CPU())
            {
                return false;
            }
            /*  6 */ if (!EXECUTE_CPU() || !EXECUTE_PPU())
            {
                return false;
            }
            /*  7 */ if (!EXECUTE_CPU() || !EXECUTE_PPU())
            {
                return false;
            }
            /*  8 */ if (!EXECUTE_CPU() || !EXECUTE_PPU() || !EXECUTE_CPU())
            {
                return false;
            }
            /*  9 */ if (!EXECUTE_CPU() || !EXECUTE_PPU())
            {
                return false;
            }
            /* 10 */ if (!EXECUTE_CPU() || !EXECUTE_PPU())
            {
                return false;
            }
            /* 11 */ if (!EXECUTE_CPU() || !EXECUTE_PPU() || !EXECUTE_CPU())
            {
                return false;
            }
            if ((frameticks & 1) == 0)  // (frameticks % 2 == 0) PPU extra ticks
            {
                if (!EXECUTE_PPU()) return false;
            }
        }

        if ((frameticks & 31) == 0)  // (frameticks % 32 == 0)
        {
            m_pFloppyCtl->Periodic();  // Each 32nd tick -- FDD tick

            if (m_pSecondMemCtl->ReadyForKeyboardScan())
            {
                const auto SCAN = keyboard_.ScanNext();
                m_pSecondMemCtl->ApplyKeyboardScan(SCAN.code, SCAN.notify);
            }
        }

        if (m_pHardDrives[0] != nullptr)
        {
            m_pHardDrives[0]->Periodic();
        }
        if (m_pHardDrives[1] != nullptr)
        {
            m_pHardDrives[1]->Periodic();
        }

        sound_bras_err += sound_samples_per_frame;
        if (2 * sound_bras_err >= FRAMETICKS)
        {
            sound_bras_err -= FRAMETICKS;
            DoSound();
        }

        if ((m_TapeReadCallback != nullptr) || (m_TapeWriteCallback != nullptr) || (m_TapeReadContextCallback != nullptr) || (m_TapeWriteContextCallback != nullptr))
        {
            m_tapeSamplePhase += static_cast<uint64_t>(m_nTapeSampleRate);
            const auto SAMPLES = static_cast<unsigned int>(m_tapeSamplePhase / TAPE_TICKS_PER_SECOND);
            m_tapeSamplePhase %= TAPE_TICKS_PER_SECOND;
            if (SAMPLES != 0)
            {
                if ((m_TapeReadCallback != nullptr) || (m_TapeReadContextCallback != nullptr)) // Tape reading
                {
                    bool tape_bit = (m_TapeReadContextCallback != nullptr) ? m_TapeReadContextCallback(m_TapeContext, SAMPLES) : m_TapeReadCallback(SAMPLES);
                    CSecondMemoryController* p_mem_ctl = m_pSecondMemCtl.get();
                    if (p_mem_ctl->TapeInput(tape_bit))
                    {
                        timer_.LatchExternalEvent();
                    }
                }
                else if ((m_TapeWriteCallback != nullptr) || (m_TapeWriteContextCallback != nullptr)) // Tape writing
                {
                    CSecondMemoryController* p_mem_ctl = m_pSecondMemCtl.get();
                    unsigned int value = p_mem_ctl->TapeOutput() ? 0xffffffff : 0;
                    if (m_TapeWriteContextCallback != nullptr)
                    {
                        m_TapeWriteContextCallback(m_TapeContext, value, SAMPLES);
                    }
                    else
                    {
                        m_TapeWriteCallback(value, SAMPLES);
                    }
                }
            }
        }

        if (m_SerialInCallback != nullptr && frameticks % 416 == 0)
        {
            CFirstMemoryController* p_mem_ctl = m_pFirstMemCtl.get();
            if ((p_mem_ctl->m_Port176574 & 004) == 0)  // Not loopback?
            {
                uint8_t b = 0;
                if (m_SerialInCallback(&b))
                {
                    if (p_mem_ctl->SerialInput(b) && (p_mem_ctl->m_Port176570 & 0100))
                        m_pCPU->InterruptVIRQ(7, 0370);
                }
            }
        }
        if (m_SerialOutCallback != nullptr && frameticks % SERIAL_OUT_TICKS == 0)
        {
            CFirstMemoryController* p_mem_ctl = m_pFirstMemCtl.get();
            if (serial_tx_count > 0)
            {
                serial_tx_count--;
                if (serial_tx_count == 0)  // Translation countdown finished - the byte translated
                {
                    if ((p_mem_ctl->m_Port176574 & 004) == 0)
                    { // Not loopback?
                        (*m_SerialOutCallback)(static_cast<uint8_t>(p_mem_ctl->m_Port176576 & 0xff));
                    }
                    else // Loopback
                    {
                        if (p_mem_ctl->SerialInput(static_cast<uint8_t>(p_mem_ctl->m_Port176576 & 0xff)) && ((p_mem_ctl->m_Port176570 & 0100) != 0))
                        {
                            m_pCPU->InterruptVIRQ(7, 0370);
                        }
                    }
                    p_mem_ctl->m_Port176574 |= 0200;  // Set Ready flag
                    if ((p_mem_ctl->m_Port176574 & 0100) != 0)
                    { // Interrupt?
                        m_pCPU->InterruptVIRQ(8, 0374);
                    }
                }
            }
            else if ((p_mem_ctl->m_Port176574 & 0200) == 0)  // Ready is 0?
            {
                serial_tx_count = 8;  // Start translation countdown
            }
        }

        if (m_NetworkInCallback != nullptr && frameticks % 64 == 0)
        {
            CFirstMemoryController* p_mem_ctl = m_pFirstMemCtl.get();
            if ((p_mem_ctl->m_Port176564 & 004) == 0)  // Not loopback?
            {
                uint8_t b = 0;
                if (m_NetworkInCallback(&b))
                {
                    if (p_mem_ctl->NetworkInput(b) && (p_mem_ctl->m_Port176560 & 0100))
                    {
                        m_pCPU->InterruptVIRQ(9, 0360);
                    }
                }
            }
        }
        if (m_NetworkOutCallback != nullptr && frameticks % NETWORK_OUT_TICKS == 0)
        {
            CFirstMemoryController* p_mem_ctl = m_pFirstMemCtl.get();
            if (network_tx_count > 0)
            {
                network_tx_count--;
                if (network_tx_count == 0)  // Translation countdown finished - the byte translated
                {
                    if ((p_mem_ctl->m_Port176564 & 004) == 0)
                    { // Not loopback?
                        (*m_NetworkOutCallback)(static_cast<uint8_t>(p_mem_ctl->m_Port176566 & 0xff));
                    }
                    else // Loopback
                    {
                        if (p_mem_ctl->NetworkInput(static_cast<uint8_t>(p_mem_ctl->m_Port176566 & 0xff)) && ((p_mem_ctl->m_Port176560 & 0100) != 0))
                        {
                            m_pCPU->InterruptVIRQ(9, 0360);
                        }
                    }
                    p_mem_ctl->m_Port176564 |= 0200;  // Set Ready flag
                    if ((p_mem_ctl->m_Port176564 & 0100) != 0) // Interrupt?
                    {
                        m_pCPU->InterruptVIRQ(10, 0364);
                    }
                }
            }
            else if ((p_mem_ctl->m_Port176564 & 0200) == 0)  // Ready is 0?
            {
                network_tx_count = 4;  // Start translation countdown
            }
        }

        if ((m_ParallelOutCallback != nullptr || m_ParallelOutContextCallback != nullptr) && !m_okSoundCovox)
        {
            if (const auto BYTE = m_pSecondMemCtl->PollPrinterOutput())
            {
                if (m_ParallelOutContextCallback != nullptr)
                {
                    m_ParallelOutContextCallback(m_ParallelOutContext, *BYTE);
                }
                else
                {
                    m_ParallelOutCallback(*BYTE);
                }
                m_pSecondMemCtl->AcknowledgePrinterOutput();
            }
        }

        frameticks++;
    }
    while (frameticks < FRAMETICKS);

    return true;
}
