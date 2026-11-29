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
        m_pPPU->TickEVNT();
    if ((m_pPPU->GetMemoryController()->GetPortView(0177054) & 01000) == 0)
        m_pCPU->TickEVNT();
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
    if (!m_pPPU->IsStopped()) while (m_pPPU->InterruptProcessing()) {}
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
    const auto executeWithBreakpoints = [](CProcessor& processor, std::span<const uint16_t> breakpoints)
    {
        processor.Execute();
        return !std::ranges::contains(breakpoints, processor.GetPC());
    };
    const auto executeCPU = [&] { return executeWithBreakpoints(*m_pCPU, m_CPUbps); };
    const auto executePPU = [&] { return executeWithBreakpoints(*m_pPPU, m_PPUbps); };
    int frameticks = 0;  // count 10000 ticks

    m_SoundChanges = 0;
    int soundSamplesPerFrame = SAMPLERATE / FRAMERATE, soundBrasErr = 0;

    const int serialOutTicks = FRAMETICKS / (9600 / FRAMERATE);
    int serialTxCount = 0;
    const int networkOutTicks = 7; // FRAMETICKS / (57600 / FRAMERATE);
    int networkTxCount = 0;

    constexpr uint64_t tapeTicksPerSecond = FRAMETICKS * FRAMERATE;

    do
    {
        TimerTick();  // System timer tick

        if (frameticks == 0)
            Tick50();  // 1/50 timer event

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
            /*  0 */  if (!executeCPU() || !executePPU()) return false;
            /*  1 */  if (!executeCPU() || !executePPU()) return false;
            /*  2 */  if (!executeCPU() || !executePPU() || !executeCPU()) return false;
            /*  3 */  if (!executeCPU() || !executePPU()) return false;
            /*  4 */  if (!executeCPU() || !executePPU()) return false;
            /*  5 */  if (!executeCPU() || !executePPU() || !executeCPU()) return false;
            /*  6 */  if (!executeCPU() || !executePPU()) return false;
            /*  7 */  if (!executeCPU() || !executePPU()) return false;
            /*  8 */  if (!executeCPU() || !executePPU() || !executeCPU()) return false;
            /*  9 */  if (!executeCPU() || !executePPU()) return false;
            /* 10 */  if (!executeCPU() || !executePPU()) return false;
            /* 11 */  if (!executeCPU() || !executePPU() || !executeCPU()) return false;
            if ((frameticks & 1) == 0)  // (frameticks % 2 == 0) PPU extra ticks
            {
                if (!executePPU()) return false;
            }
        }

        if ((frameticks & 31) == 0)  // (frameticks % 32 == 0)
        {
            m_pFloppyCtl->Periodic();  // Each 32nd tick -- FDD tick

            // Keyboard processing
            CSecondMemoryController* pMemCtl = m_pSecondMemCtl.get();
            if ((pMemCtl->m_Port177700 & 0200) == 0)
            {
                uint8_t row_Y = m_scanned_key & 0xF;
                uint8_t col_X = (m_scanned_key & 0x70) >> 4;
                uint8_t bit_X = 1 << col_X;
                pMemCtl->m_Port177702 = m_scanned_key;
                if ((m_scanned_key & 0200) == 0)
                {
                    if ((m_kbd_matrix[row_Y].processed == 0) && ((m_kbd_matrix[row_Y].row_Y & bit_X) != 0))
                    {
                        pMemCtl->m_Port177700 |= 0200;
                        m_kbd_matrix[row_Y].processed = 1;
                        if (pMemCtl->m_Port177700 & 0100)
                            m_pPPU->InterruptVIRQ(3, 0300);
                    }
                }
                else
                {
                    if ((m_kbd_matrix[row_Y].processed != 0) && (m_kbd_matrix[row_Y].row_Y == 0))
                    {
                        pMemCtl->m_Port177700 |= 0200;
                        m_kbd_matrix[row_Y].processed = 0;
                        if (pMemCtl->m_Port177700 & 0100)
                            m_pPPU->InterruptVIRQ(3, 0300);
                        pMemCtl->m_Port177702 = m_scanned_key & 0x8F;
                    }
                }
                m_scanned_key++;
            }
        }

        if (m_pHardDrives[0] != nullptr)
            m_pHardDrives[0]->Periodic();
        if (m_pHardDrives[1] != nullptr)
            m_pHardDrives[1]->Periodic();

        soundBrasErr += soundSamplesPerFrame;
        if (2 * soundBrasErr >= FRAMETICKS)
        {
            soundBrasErr -= FRAMETICKS;
            DoSound();
        }

        if (m_TapeReadCallback || m_TapeWriteCallback || m_TapeReadContextCallback || m_TapeWriteContextCallback)
        {
            m_tapeSamplePhase += static_cast<uint64_t>(m_nTapeSampleRate);
            const auto samples = static_cast<unsigned int>(m_tapeSamplePhase / tapeTicksPerSecond);
            m_tapeSamplePhase %= tapeTicksPerSecond;
            if (samples != 0)
            {
                if (m_TapeReadCallback || m_TapeReadContextCallback)  // Tape reading
                {
                    bool tapeBit = m_TapeReadContextCallback ? m_TapeReadContextCallback(m_TapeContext, samples) :
                        m_TapeReadCallback(samples);
                    CSecondMemoryController* pMemCtl = m_pSecondMemCtl.get();
                    if (pMemCtl->TapeInput(tapeBit))
                    {
                        m_timerflags |= 040;  // Set bit 5 of timer state: external event ready to read
                    }
                }
                else if (m_TapeWriteCallback || m_TapeWriteContextCallback)  // Tape writing
                {
                    CSecondMemoryController* pMemCtl = m_pSecondMemCtl.get();
                    unsigned int value = pMemCtl->TapeOutput() ? 0xffffffff : 0;
                    if (m_TapeWriteContextCallback) m_TapeWriteContextCallback(m_TapeContext, value, samples);
                    else m_TapeWriteCallback(value, samples);
                }
            }
        }

        if (m_SerialInCallback != nullptr && frameticks % 416 == 0)
        {
            CFirstMemoryController* pMemCtl = m_pFirstMemCtl.get();
            if ((pMemCtl->m_Port176574 & 004) == 0)  // Not loopback?
            {
                uint8_t b;
                if (m_SerialInCallback(&b))
                {
                    if (pMemCtl->SerialInput(b) && (pMemCtl->m_Port176570 & 0100))
                        m_pCPU->InterruptVIRQ(7, 0370);
                }
            }
        }
        if (m_SerialOutCallback != nullptr && frameticks % serialOutTicks == 0)
        {
            CFirstMemoryController* pMemCtl = m_pFirstMemCtl.get();
            if (serialTxCount > 0)
            {
                serialTxCount--;
                if (serialTxCount == 0)  // Translation countdown finished - the byte translated
                {
                    if ((pMemCtl->m_Port176574 & 004) == 0)  // Not loopback?
                        (*m_SerialOutCallback)(static_cast<uint8_t>(pMemCtl->m_Port176576 & 0xff));
                    else  // Loopback
                    {
                        if (pMemCtl->SerialInput(static_cast<uint8_t>(pMemCtl->m_Port176576 & 0xff)) && (pMemCtl->m_Port176570 & 0100))
                            m_pCPU->InterruptVIRQ(7, 0370);
                    }
                    pMemCtl->m_Port176574 |= 0200;  // Set Ready flag
                    if (pMemCtl->m_Port176574 & 0100)  // Interrupt?
                        m_pCPU->InterruptVIRQ(8, 0374);
                }
            }
            else if ((pMemCtl->m_Port176574 & 0200) == 0)  // Ready is 0?
            {
                serialTxCount = 8;  // Start translation countdown
            }
        }

        if (m_NetworkInCallback != nullptr && frameticks % 64 == 0)
        {
            CFirstMemoryController* pMemCtl = m_pFirstMemCtl.get();
            if ((pMemCtl->m_Port176564 & 004) == 0)  // Not loopback?
            {
                uint8_t b;
                if (m_NetworkInCallback(&b))
                {
                    if (pMemCtl->NetworkInput(b) && (pMemCtl->m_Port176560 & 0100))
                    {
                        m_pCPU->InterruptVIRQ(9, 0360);
                    }
                }
            }
        }
        if (m_NetworkOutCallback != nullptr && frameticks % networkOutTicks == 0)
        {
            CFirstMemoryController* pMemCtl = m_pFirstMemCtl.get();
            if (networkTxCount > 0)
            {
                networkTxCount--;
                if (networkTxCount == 0)  // Translation countdown finished - the byte translated
                {
                    if ((pMemCtl->m_Port176564 & 004) == 0)  // Not loopback?
                        (*m_NetworkOutCallback)(static_cast<uint8_t>(pMemCtl->m_Port176566 & 0xff));
                    else  // Loopback
                    {
                        if (pMemCtl->NetworkInput(static_cast<uint8_t>(pMemCtl->m_Port176566 & 0xff)) && (pMemCtl->m_Port176560 & 0100))
                            m_pCPU->InterruptVIRQ(9, 0360);
                    }
                    pMemCtl->m_Port176564 |= 0200;  // Set Ready flag
                    if (pMemCtl->m_Port176564 & 0100)  // Interrupt?
                    {
                        m_pCPU->InterruptVIRQ(10, 0364);
                    }
                }
            }
            else if ((pMemCtl->m_Port176564 & 0200) == 0)  // Ready is 0?
            {
                networkTxCount = 4;  // Start translation countdown
            }
        }

        if ((m_ParallelOutCallback != nullptr || m_ParallelOutContextCallback != nullptr) && !m_okSoundCovox)
        {
            CSecondMemoryController* pMemCtl = m_pSecondMemCtl.get();
            if ((pMemCtl->m_Port177102 & 0x80) == 0x80 && (pMemCtl->m_Port177101 & 0x80) == 0x80)
            {
                // Strobe set, Printer Ack set => reset Printer Ack
                pMemCtl->m_Port177101 &= ~0x80;
                // Now printer waits for a next byte
            }
            else if ((pMemCtl->m_Port177102 & 0x80) == 0 && (pMemCtl->m_Port177101 & 0x80) == 0)
            {
                // Strobe reset, Printer Ack reset => byte is ready, print it
                if (m_ParallelOutContextCallback)
                    m_ParallelOutContextCallback(m_ParallelOutContext, pMemCtl->m_Port177100);
                else
                    m_ParallelOutCallback(pMemCtl->m_Port177100);
                pMemCtl->m_Port177101 |= 0x80;  // Set Printer Acknowledge
                // Now the printer waits for Strobe
            }
        }

        frameticks++;
    }
    while (frameticks < FRAMETICKS);

    return true;
}
