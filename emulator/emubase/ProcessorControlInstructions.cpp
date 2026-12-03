/*  This file is part of UKNCBTL.
    UKNCBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    UKNCBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
UKNCBTL. If not, see <http://www.gnu.org/licenses/>. */

#include "Processor.h"
#include "ProcessorTiming.h"
#include <array>
#include <cstdint>

using namespace processor_timing;

namespace
{
constexpr std::array<uint16_t, 7> JMP_TIMING =
{
    0x002D, 0x002D, 0x003D, 0x002D, 0x003D, 0x0031, 0x0041
};

constexpr std::array<uint16_t, 7> JSR_TIMING =
{
    0x0045, 0x0045, 0x0056, 0x0045, 0x0056, 0x0049, 0x0059
};

constexpr uint16_t BRANCH_TRUE_TIMING = 0x0025;

constexpr uint16_t BRANCH_FALSE_TIMING = 0x0010;

constexpr uint16_t BPT_TIMING = 0x0094;

constexpr uint16_t RTI_TIMING = 0x0059;

constexpr uint16_t RTS_TIMING = 0x0031;

constexpr uint16_t NOP_TIMING = 0x0010;

constexpr uint16_t SOB_TIMING = 0x002D;

constexpr uint16_t SOB_LAST_TIMING = 0x0019; //last iteration of SOB

constexpr uint16_t BR_TIMING = 0x0025;

constexpr uint16_t MARK_TIMING = 0x0041;

constexpr uint16_t RESET_TIMING = 105 + 968;  // Technical description of KM1801VM2, p. 134
}

void CProcessor::ExecuteWAIT ()  // WAIT - Wait for an interrupt
{
    m_waitmode = true;
}

void CProcessor::ExecuteSTEP()  // STEP (ШАГ)
{
    if ((m_psw & PSW_HALT) == 0)
    { // This command is executed only in HALT mode
        m_RSVDrq = true;
    }
    else
    {
        SetPC(m_savepc);        // PC <- CPC
        SetPSW(m_savepsw);      // PSW(8:0) <- CPSW(8:0)
        m_stepmode = true;
    }
}

void CProcessor::ExecuteRSEL()  // RSEL (ЧПТ) -- read the non-addressable register
{
    if ((m_psw & PSW_HALT) == 0)
    { // This command is executed only in HALT mode
        m_RSVDrq = true;
    }
    else
    {
        SetReg(0, GetMemoryController()->GetSelRegister());  // R0 <- (SEL)
    }
}

void CProcessor::Execute000030()  // Unknown command
{
    if ((m_psw & PSW_HALT) == 0)  // This command is executed only in HALT mode
    {
        m_RSVDrq = true;
        return;
    }

    // Description: This command first clears register R0. Then a loop is executed, which ends when
    //              bit 07 of R0 or R2 is set to one. In the loop the registers are processed as
    //              follows: registers R1 to R3 are shifted left, a zero is shifted into the low bit
    //              of R1, and the contents of the C bit are shifted into R2 and R3; the high part of
    //              R2 is extended by the sign bit of its low part, R0 is incremented. Since the
    //              command stops when bit 7 of R0 or R2 is set, after the command R0 can take values
    //              from 0 to 10 (octal) or 200 (octal). The value 200 (octal) is obtained when the low part
    //              of R2 was zero before the command and the C bit was cleared.
    // Flags:       N - cleared,
    //              Z - set if the value in R0 is zero, otherwise cleared,
    //              V - cleared,
    //              C - cleared.

    SetReg(0, 0);
    while ((GetReg(0) & 0200) == 0 && (GetReg(2) & 0200) == 0)
    {
        SetReg(1, GetReg(1) << 1);
        SetReg(2, ((static_cast<uint16_t>(GetLReg(2))) << 1) | ((GetC() != 0U) ? 1 : 0));
        SetReg(2, (((GetReg(2) & 0200) != 0) ? 0xff00 : 0) | GetLReg(2));
        SetReg(3, (GetReg(3) << 1) | ((GetC() != 0U) ? 1 : 0));
        SetReg(0, GetReg(0) + 1);
    }
    SetN(false);
    SetZ(GetReg(0) == 0);
    SetV(false);
    SetC(false);
}

void CProcessor::ExecuteFIS()  // Floating point instruction set: FADD, FSUB, FMUL, FDIV
{
    if ((GetMemoryController()->GetSelRegister() & 0200) != 0)
    {                     // bit 7 set?
        m_RSVDrq = true;  // FIS emulation program is missing, interrupt on the reserved code
    }
    else
    {
        m_FIS_rq = true; // FIS processing interrupt
    }
}

void CProcessor::ExecuteRUN()  // RUN (ПУСК) / START
{
    if ((m_psw & PSW_HALT) == 0)
    { // This command is executed only in HALT mode
        m_RSVDrq = true;
    }
    else
    {
        SetPC(m_savepc);        // PC <- CPC
        SetPSW(m_savepsw);      // PSW(8:0) <- CPSW(8:0)
    }
}

void CProcessor::ExecuteHALT ()  // HALT -- stop
{
    m_HALTrq = true;
}

void CProcessor::ExecuteRCPC()  // RCPC (ЧКСК) -- read the copy of the program counter
{
    if ((m_psw & PSW_HALT) == 0)
    { // This command is executed only in HALT mode
        m_RSVDrq = true;
    }
    else
    {
        SetReg(0, m_savepc);        // R0 <- CPC
        m_internalTick = NOP_TIMING;
    }
}
void CProcessor::ExecuteRCPS()  // RCPS (ЧКСП) -- read the copy of the processor status word
{
    if ((m_psw & PSW_HALT) == 0)
    { // This command is executed only in HALT mode
        m_RSVDrq = true;
    }
    else
    {
        SetReg(0, m_savepsw);       // R0 <- CPSW
        m_internalTick = NOP_TIMING;
    }
}
void CProcessor::ExecuteWCPC()  // WCPC (ЗКСК) -- write the copy of the program counter
{
    if ((m_psw & PSW_HALT) == 0)
    { // This command is executed only in HALT mode
        m_RSVDrq = true;
    }
    else
    {
        m_savepc = GetReg(0);       // CPC <- R0
        m_internalTick = NOP_TIMING;
    }
}
void CProcessor::ExecuteWCPS()  // WCPS (ЗКСП) -- write the copy of the processor status word
{
    if ((m_psw & PSW_HALT) == 0)
    { // This command is executed only in HALT mode
        m_RSVDrq = true;
    }
    else
    {
        m_savepsw = GetReg(0);      // CPSW <- R0
        m_internalTick = NOP_TIMING;
    }
}

void CProcessor::ExecuteMFUS ()  // MFUS (ЧЧП), move from user space -- read memory of the USER address space
{
    if ((m_psw & PSW_HALT) == 0)  // This command is executed only in HALT mode
    {
        m_RSVDrq = true;
        return;
    }

    //r0 = (r5)+
    SetHALT(false);
    uint16_t addr = GetReg(5);
    uint16_t word = GetWord(addr);  // Read in USER mode
    SetHALT(true);
    SetReg(5, addr + 2);
    if (!m_RPLYrq)
    {
        SetReg(0, word);
    }

    m_internalTick = MOV_TIMING[0][2];
}

void CProcessor::ExecuteMTUS()  // MTUS (ЗЧП), move to user space -- write to memory of the USER address space
{
    if ((m_psw & PSW_HALT) == 0)  // This command is executed only in HALT mode
    {
        m_RSVDrq = true;
        return;
    }

    // -(r5) = r0
    SetReg(5, GetReg(5) - 2);
    SetHALT(false);
    SetWord(GetReg(5), GetReg(0));  // Write in USER mode
    SetHALT(true);

    m_internalTick = MOV_TIMING[0][2];
}

void CProcessor::ExecuteRTI()  // RTI - Return from Interrupt
{
    uint16_t word = 0;
    word = GetWord(GetSP());
    SetSP( GetSP() + 2 );
    if (m_RPLYrq)
    {
        return;
    }
    SetPC(word);  // Pop PC
    word = GetWord ( GetSP() );  // Pop PSW --- saving HALT
    SetSP( GetSP() + 2 );
    if (m_RPLYrq)
    {
        return;
    }
    if (GetPC() < 0160000)
    {
        SetLPSW(static_cast<uint8_t>(word & 0xff));
    }
    else
    {
        SetPSW(word); //load new mode
    }
    m_internalTick = RTI_TIMING;
}

void CProcessor::ExecuteRTT ()  // RTT - Return from Trace Trap
{
    uint16_t word = 0;
    word = GetWord(GetSP());
    SetSP( GetSP() + 2 );
    if (m_RPLYrq)
    {
        return;
    }
    SetPC(word);  // Pop PC
    word = GetWord ( GetSP() );  // Pop PSW --- saving HALT
    SetSP( GetSP() + 2 );
    if (m_RPLYrq)
    {
        return;
    }
    if (GetPC() < 0160000)
    {
        SetLPSW(static_cast<uint8_t>(word & 0xff));
    }
    else
    {
        SetPSW(word); //load new mode
    }

    m_stepmode = (word & PSW_T) ? true : false;

    m_internalTick = RTI_TIMING;
}

void CProcessor::ExecuteBPT ()  // BPT - Breakpoint
{
    m_BPT_rq = true;
    m_internalTick = BPT_TIMING;
}

void CProcessor::ExecuteIOT ()  // IOT - I/O trap
{
    m_IOT_rq = true;
    m_internalTick = EMT_TIMING;
}

void CProcessor::ExecuteRESET ()  // Reset input/output devices -- reset external devices
{
    m_EVNTrq = false;
    m_pMemoryController->ResetDevices();  // INIT signal

    m_internalTick = RESET_TIMING;
}

void CProcessor::ExecuteRTS ()  // RTS - return from subroutine
{
    uint16_t word = 0;
    SetPC(GetReg(m_regdest));
    word = GetWord(GetSP());
    SetSP(GetSP() + 2);
    if (m_RPLYrq)
    {
        return;
    }
    SetReg(m_regdest, word);
    m_internalTick = RTS_TIMING;
}

void CProcessor::ExecuteCCC ()
{
    SetLPSW(GetLPSW() &  ~(static_cast<uint8_t>(m_instruction & 0xff) & 017));
    m_internalTick = NOP_TIMING;
}
void CProcessor::ExecuteSCC ()
{
    SetLPSW(GetLPSW() |  (static_cast<uint8_t>(m_instruction & 0xff) & 017));
    m_internalTick = NOP_TIMING;
}

void CProcessor::ExecuteJMP ()  // JMP - jump: PC = &d (a-mode > 0)
{
    if (m_methdest == 0)  // Invalid addressing mode
    {
        m_ILLGrq = true;
        m_internalTick = EMT_TIMING;
    }
    else
    {
        uint16_t word = 0;
        word = GetWordAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        SetPC(word);
        m_internalTick = JMP_TIMING[m_methdest - 1];
    }
}

void CProcessor::ExecuteBR()
{
    SetPC(GetPC() + (2 * static_cast<int8_t>(m_instruction)));
    m_internalTick = BR_TIMING;
}

void CProcessor::ExecuteBNE()
{
    if (GetZ() != 0U)
    {
        m_internalTick = BRANCH_FALSE_TIMING;
    }
    else
    {
        SetPC(GetPC() + (2 * static_cast<int8_t>(m_instruction)));
        m_internalTick = BRANCH_TRUE_TIMING;
    }
}

void CProcessor::ExecuteBEQ()
{
    if (GetZ() == 0U)
    {
        m_internalTick = BRANCH_FALSE_TIMING;
    }
    else
    {
        m_internalTick = BRANCH_TRUE_TIMING;
        SetPC(GetPC() + (2 * static_cast<int8_t>(m_instruction)));
    }
}

void CProcessor::ExecuteBGE()
{
    if (GetN() != GetV())
    {
        m_internalTick = BRANCH_FALSE_TIMING;
    }
    else
    {
        m_internalTick = BRANCH_TRUE_TIMING;
        SetPC(GetPC() + (2 * static_cast<int8_t>(m_instruction)));
    }
}

void CProcessor::ExecuteBLT()
{
    if (GetN() == GetV())
    {
        m_internalTick = BRANCH_FALSE_TIMING;
    }
    else
    {
        m_internalTick = BRANCH_TRUE_TIMING;
        SetPC(GetPC() + (2 * static_cast<int8_t>(m_instruction)));
    }
}

void CProcessor::ExecuteBGT()
{
    if ((GetN() != GetV()) || (GetZ() != 0U))
    {
        m_internalTick = BRANCH_FALSE_TIMING;
    }
    else
    {
        m_internalTick = BRANCH_TRUE_TIMING;
        SetPC(GetPC() + (2 * static_cast<int8_t>(m_instruction)));
    }
}

void CProcessor::ExecuteBLE()
{
    if (!((GetN() != GetV()) || (GetZ() != 0U)))
    {
        m_internalTick = BRANCH_FALSE_TIMING;
    }
    else
    {
        m_internalTick = BRANCH_TRUE_TIMING;
        SetPC(GetPC() + (2 * static_cast<int8_t>(m_instruction)));
    }
}

void CProcessor::ExecuteBPL()
{
    if (GetN() != 0U)
    {
        m_internalTick = BRANCH_FALSE_TIMING;
    }
    else
    {
        m_internalTick = BRANCH_TRUE_TIMING;
        SetPC(GetPC() + (2 * static_cast<int8_t>(m_instruction)));
    }
}

void CProcessor::ExecuteBMI()
{
    if (GetN() == 0U)
    {
        m_internalTick = BRANCH_FALSE_TIMING;
    }
    else
    {
        m_internalTick = BRANCH_TRUE_TIMING;
        SetPC(GetPC() + (2 * static_cast<int8_t>(m_instruction)));
    }
}

void CProcessor::ExecuteBHI()
{
    if ((GetZ() != 0U) || (GetC() != 0U))
    {
        m_internalTick = BRANCH_FALSE_TIMING;
    }
    else
    {
        m_internalTick = BRANCH_TRUE_TIMING;
        SetPC(GetPC() + (2 * static_cast<int8_t>(m_instruction)));
    }
}

void CProcessor::ExecuteBLOS()
{
    if (!((GetZ() != 0U) || (GetC() != 0U)))
    {
        m_internalTick = BRANCH_FALSE_TIMING;
    }
    else
    {
        m_internalTick = BRANCH_TRUE_TIMING;
        SetPC(GetPC() + (2 * static_cast<int8_t>(m_instruction)));
    }
}

void CProcessor::ExecuteBVC()
{
    if (GetV() != 0U)
    {
        m_internalTick = BRANCH_FALSE_TIMING;
    }
    else
    {
        m_internalTick = BRANCH_TRUE_TIMING;
        SetPC(GetPC() + (2 * static_cast<int8_t>(m_instruction)));
    }
}

void CProcessor::ExecuteBVS()
{
    if (GetV() == 0U)
    {
        m_internalTick = BRANCH_FALSE_TIMING;
    }
    else
    {
        m_internalTick = BRANCH_TRUE_TIMING;
        SetPC(GetPC() + (2 * static_cast<int8_t>(m_instruction)));
    }
}

void CProcessor::ExecuteBHIS()
{
    if (GetC() != 0U)
    {
        m_internalTick = BRANCH_FALSE_TIMING;
    }
    else
    {
        m_internalTick = BRANCH_TRUE_TIMING;
        SetPC(GetPC() + (2 * static_cast<int8_t>(m_instruction)));
    }
}

void CProcessor::ExecuteBLO()
{
    if (GetC() == 0U)
    {
        m_internalTick = BRANCH_FALSE_TIMING;
    }
    else
    {
        m_internalTick = BRANCH_TRUE_TIMING;
        SetPC(GetPC() + (2 * static_cast<int8_t>(m_instruction)));
    }
}

void CProcessor::ExecuteSOB()  // SOB - subtract one: R = R - 1 ; if R != 0 : PC = PC - 2*nn
{
    uint16_t dst = GetReg(m_regsrc);

    m_internalTick = SOB_LAST_TIMING;
    --dst;
    SetReg(m_regsrc, dst);

    if (dst != 0U)
    {
        m_internalTick = SOB_TIMING;
        SetPC(GetPC() - ((m_instruction & static_cast<uint16_t>(077)) * 2));
    }
}

void CProcessor::ExecuteEMT()  // EMT - emulator trap
{
    m_EMT_rq = true;
    m_internalTick = EMT_TIMING;
}

void CProcessor::ExecuteTRAP()
{
    m_TRAPrq = true;
    m_internalTick = EMT_TIMING;
}

void CProcessor::ExecuteJSR()  // JSR - jump subroutine: *--SP = R; R = PC; PC = &d (a-mode > 0)
{
    if (m_methdest == 0)
    {
        // Invalid addressing mode
        m_ILLGrq = true;
        m_internalTick = EMT_TIMING;
    }
    else
    {
        uint16_t dst = 0;
        dst = GetWordAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }

        SetSP( GetSP() - 2 );
        SetWord( GetSP(), GetReg(m_regsrc) );
        SetReg(m_regsrc, GetPC());
        SetPC(dst);
        if (m_RPLYrq)
        {
            return;
        }

        m_internalTick = JSR_TIMING[m_methdest - 1];
    }
}

void CProcessor::ExecuteMARK ()  // MARK
{
    SetSP(GetPC() + ((m_instruction & 0x003F) * 2));
    SetPC( GetReg(5) );
    SetReg(5, GetWord( GetSP() ));
    SetSP( GetSP() + 2 );
    if (m_RPLYrq)
    {
        return;
    }

    m_internalTick = MARK_TIMING;
}
