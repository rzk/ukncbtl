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

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

using namespace processor_timing;

const CProcessor::ExecuteMethodMap& CProcessor::ExecutionMethods()
{
    static const std::unique_ptr<const ExecuteMethodMap> TABLE = [] {
        auto map = std::make_unique<ExecuteMethodMap>();
        auto& methods = *map;
        const auto REGISTER_METHOD_OPC = [&methods](uint16_t opcode, ExecuteMethodRef method)
        {
            methods[opcode] = method;
        };
        const auto REGISTER_METHOD_REF = [&methods](uint16_t first, uint16_t last, ExecuteMethodRef method)
        {
            std::ranges::fill(std::span{methods}.subspan(first, static_cast<size_t>(last) - first + 1), method);
        };

        // First fill the table with references to the ExecuteUNKNOWN method, which executes TRAP 10
        methods.fill(&CProcessor::ExecuteUNKNOWN);

        REGISTER_METHOD_OPC( 0000000, &CProcessor::ExecuteHALT );
        REGISTER_METHOD_OPC( 0000001, &CProcessor::ExecuteWAIT );
        REGISTER_METHOD_OPC( 0000002, &CProcessor::ExecuteRTI );
        REGISTER_METHOD_OPC( 0000003, &CProcessor::ExecuteBPT );
        REGISTER_METHOD_OPC( 0000004, &CProcessor::ExecuteIOT );
        REGISTER_METHOD_OPC( 0000005, &CProcessor::ExecuteRESET );
        REGISTER_METHOD_OPC( 0000006, &CProcessor::ExecuteRTT );

        REGISTER_METHOD_REF( 0000010, 0000013, &CProcessor::ExecuteRUN );
        REGISTER_METHOD_REF( 0000014, 0000017, &CProcessor::ExecuteSTEP );
        REGISTER_METHOD_OPC( 0000020,          &CProcessor::ExecuteRSEL);
        REGISTER_METHOD_OPC( 0000021,          &CProcessor::ExecuteMFUS);
        REGISTER_METHOD_REF( 0000022, 0000023, &CProcessor::ExecuteRCPC);
        REGISTER_METHOD_REF( 0000024, 0000027, &CProcessor::ExecuteRCPS);
        REGISTER_METHOD_OPC( 0000030,          &CProcessor::Execute000030);
        REGISTER_METHOD_OPC( 0000031,          &CProcessor::ExecuteMTUS);
        REGISTER_METHOD_REF( 0000032, 0000033, &CProcessor::ExecuteWCPC);
        REGISTER_METHOD_REF( 0000034, 0000037, &CProcessor::ExecuteWCPS);

        REGISTER_METHOD_REF( 0000100, 0000177, &CProcessor::ExecuteJMP);
        REGISTER_METHOD_REF( 0000200, 0000207, &CProcessor::ExecuteRTS);  // RTS / RETURN

        REGISTER_METHOD_REF( 0000240, 0000257, &CProcessor::ExecuteCCC);

        REGISTER_METHOD_REF( 0000260, 0000277, &CProcessor::ExecuteSCC);

        REGISTER_METHOD_REF( 0000300, 0000377, &CProcessor::ExecuteSWAB);

        REGISTER_METHOD_REF( 0000400, 0000777, &CProcessor::ExecuteBR);
        REGISTER_METHOD_REF( 0001000, 0001377, &CProcessor::ExecuteBNE);
        REGISTER_METHOD_REF( 0001400, 0001777, &CProcessor::ExecuteBEQ);
        REGISTER_METHOD_REF( 0002000, 0002377, &CProcessor::ExecuteBGE);
        REGISTER_METHOD_REF( 0002400, 0002777, &CProcessor::ExecuteBLT);
        REGISTER_METHOD_REF( 0003000, 0003377, &CProcessor::ExecuteBGT);
        REGISTER_METHOD_REF( 0003400, 0003777, &CProcessor::ExecuteBLE);

        REGISTER_METHOD_REF( 0004000, 0004777, &CProcessor::ExecuteJSR);  // JSR / CALL

        REGISTER_METHOD_REF( 0005000, 0005077, &CProcessor::ExecuteCLR);
        REGISTER_METHOD_REF( 0005100, 0005177, &CProcessor::ExecuteCOM);
        REGISTER_METHOD_REF( 0005200, 0005277, &CProcessor::ExecuteINC);
        REGISTER_METHOD_REF( 0005300, 0005377, &CProcessor::ExecuteDEC);
        REGISTER_METHOD_REF( 0005400, 0005477, &CProcessor::ExecuteNEG);
        REGISTER_METHOD_REF( 0005500, 0005577, &CProcessor::ExecuteADC);
        REGISTER_METHOD_REF( 0005600, 0005677, &CProcessor::ExecuteSBC);
        REGISTER_METHOD_REF( 0005700, 0005777, &CProcessor::ExecuteTST);
        REGISTER_METHOD_REF( 0006000, 0006077, &CProcessor::ExecuteROR);
        REGISTER_METHOD_REF( 0006100, 0006177, &CProcessor::ExecuteROL);
        REGISTER_METHOD_REF( 0006200, 0006277, &CProcessor::ExecuteASR);
        REGISTER_METHOD_REF( 0006300, 0006377, &CProcessor::ExecuteASL);

        REGISTER_METHOD_REF( 0006400, 0006477, &CProcessor::ExecuteMARK);
        REGISTER_METHOD_REF( 0006700, 0006777, &CProcessor::ExecuteSXT);

        REGISTER_METHOD_REF( 0010000, 0017777, &CProcessor::ExecuteMOV);
        REGISTER_METHOD_REF( 0020000, 0027777, &CProcessor::ExecuteCMP);
        REGISTER_METHOD_REF( 0030000, 0037777, &CProcessor::ExecuteBIT);
        REGISTER_METHOD_REF( 0040000, 0047777, &CProcessor::ExecuteBIC);
        REGISTER_METHOD_REF( 0050000, 0057777, &CProcessor::ExecuteBIS);
        REGISTER_METHOD_REF( 0060000, 0067777, &CProcessor::ExecuteADD);

        REGISTER_METHOD_REF( 0070000, 0070777, &CProcessor::ExecuteMUL);
        REGISTER_METHOD_REF( 0071000, 0071777, &CProcessor::ExecuteDIV);
        REGISTER_METHOD_REF( 0072000, 0072777, &CProcessor::ExecuteASH);
        REGISTER_METHOD_REF( 0073000, 0073777, &CProcessor::ExecuteASHC);
        REGISTER_METHOD_REF( 0074000, 0074777, &CProcessor::ExecuteXOR);
        REGISTER_METHOD_REF( 0075000, 0075037, &CProcessor::ExecuteFIS);
        REGISTER_METHOD_REF( 0077000, 0077777, &CProcessor::ExecuteSOB);

        REGISTER_METHOD_REF( 0100000, 0100377, &CProcessor::ExecuteBPL);
        REGISTER_METHOD_REF( 0100400, 0100777, &CProcessor::ExecuteBMI);
        REGISTER_METHOD_REF( 0101000, 0101377, &CProcessor::ExecuteBHI);
        REGISTER_METHOD_REF( 0101400, 0101777, &CProcessor::ExecuteBLOS);
        REGISTER_METHOD_REF( 0102000, 0102377, &CProcessor::ExecuteBVC);
        REGISTER_METHOD_REF( 0102400, 0102777, &CProcessor::ExecuteBVS);
        REGISTER_METHOD_REF( 0103000, 0103377, &CProcessor::ExecuteBHIS);  // BCC
        REGISTER_METHOD_REF( 0103400, 0103777, &CProcessor::ExecuteBLO);   // BCS

        REGISTER_METHOD_REF( 0104000, 0104377, &CProcessor::ExecuteEMT);
        REGISTER_METHOD_REF( 0104400, 0104777, &CProcessor::ExecuteTRAP);

        REGISTER_METHOD_REF( 0105000, 0105077, &CProcessor::ExecuteCLRB);
        REGISTER_METHOD_REF( 0105100, 0105177, &CProcessor::ExecuteCOMB);
        REGISTER_METHOD_REF( 0105200, 0105277, &CProcessor::ExecuteINCB);
        REGISTER_METHOD_REF( 0105300, 0105377, &CProcessor::ExecuteDECB);
        REGISTER_METHOD_REF( 0105400, 0105477, &CProcessor::ExecuteNEGB);
        REGISTER_METHOD_REF( 0105500, 0105577, &CProcessor::ExecuteADCB);
        REGISTER_METHOD_REF( 0105600, 0105677, &CProcessor::ExecuteSBCB);
        REGISTER_METHOD_REF( 0105700, 0105777, &CProcessor::ExecuteTSTB);
        REGISTER_METHOD_REF( 0106000, 0106077, &CProcessor::ExecuteRORB);
        REGISTER_METHOD_REF( 0106100, 0106177, &CProcessor::ExecuteROLB);
        REGISTER_METHOD_REF( 0106200, 0106277, &CProcessor::ExecuteASRB);
        REGISTER_METHOD_REF( 0106300, 0106377, &CProcessor::ExecuteASLB);

        REGISTER_METHOD_REF( 0106400, 0106477, &CProcessor::ExecuteMTPS);
        REGISTER_METHOD_REF( 0106700, 0106777, &CProcessor::ExecuteMFPS);

        REGISTER_METHOD_REF( 0110000, 0117777, &CProcessor::ExecuteMOVB);
        REGISTER_METHOD_REF( 0120000, 0127777, &CProcessor::ExecuteCMPB);
        REGISTER_METHOD_REF( 0130000, 0137777, &CProcessor::ExecuteBITB);
        REGISTER_METHOD_REF( 0140000, 0147777, &CProcessor::ExecuteBICB);
        REGISTER_METHOD_REF( 0150000, 0157777, &CProcessor::ExecuteBISB);
        REGISTER_METHOD_REF( 0160000, 0167777, &CProcessor::ExecuteSUB);
        return map;
    }();
    return *TABLE;
}

CProcessor::CProcessor(const wchar_t* name)
{
    if (name != nullptr)
    {
        for (std::size_t i = 0; i + 1 < m_name.size() && name[i] != L'\0'; ++i)
        {
            m_name[i] = name[i];
        }
    }
}

void CProcessor::Execute()
{
    if (m_okStopped)
    {
        return; // Processor is stopped - nothing to do
    }

    if (m_internalTick > 0)
    {
        m_internalTick--;
        return;
    }

    if (!InterruptProcessing())
    {
        CommandExecution();
    }
}

bool CProcessor::InterruptProcessing ()
{
    uint16_t old_pc = GetPC();  // PC where the interrupt appears, for m_pInterruptCallback
    uint16_t intr_vector = 0xFFFF;
    bool curr_mode = ((m_psw & 0400) != 0);  // Current processor mode: true = HALT mode, false = USER mode
    bool intr_mode = false;  // true = HALT mode interrupt, false = USER mode interrupt

    if (m_stepmode)
    {
        m_stepmode = false;
    }
    else
    {
        m_ACLOreset = m_EVNTreset = false; m_VIRQreset = 0;
        m_TBITrq = (m_psw & 020) != 0;  // T-bit

        if (m_STRTrq)
        {
            intr_vector = 0; intr_mode = true;
            m_STRTrq = false;
        }
        else if (m_HALTrq)  // HALT command
        {
            intr_vector = 0170;  intr_mode = true;
            m_HALTrq = false;
        }
        else if (m_BPT_rq)  // BPT command
        {
            intr_vector = 0000014;  intr_mode = false;
            m_BPT_rq = false;
        }
        else if (m_IOT_rq)  // IOT command
        {
            intr_vector = 0000020;  intr_mode = false;
            m_IOT_rq = false;
        }
        else if (m_EMT_rq)  // EMT command
        {
            intr_vector = 0000030;  intr_mode = false;
            m_EMT_rq = false;
        }
        else if (m_TRAPrq)  // TRAP command
        {
            intr_vector = 0000034;  intr_mode = false;
            m_TRAPrq = false;
        }
        else if (m_FIS_rq)  // FIS commands -- Floating point Instruction Set
        {
            intr_vector = 0010;  intr_mode = true;
            m_FIS_rq = false;
        }
        else if (m_RPLYrq)  // Hangup, priority 1
        {
            if (m_buserror)
            {
                intr_vector = 0174; intr_mode = true;
            }
            else if (curr_mode)
            {
                intr_vector = 0004;  intr_mode = true;
            }
            else
            {
                intr_vector = 0000004; intr_mode = false;
            }
            m_buserror = true;
            m_RPLYrq = false;
        }
        else if (m_ILLGrq)
        {
            intr_vector = 000004;  intr_mode = false;
            m_ILLGrq = false;
        }
        else if (m_RSVDrq)  // Reserved command, priority 2
        {
            intr_vector = 000010;  intr_mode = false;
            m_RSVDrq = false;
        }
        else if (m_TBITrq && (!m_waitmode))  // T-bit, priority 3
        {
            intr_vector = 000014;  intr_mode = false;
            m_TBITrq = false;
        }
        else if (m_ACLOrq && (m_psw & 0600) != 0600)  // ACLO, priority 4
        {
            intr_vector = 000024;  intr_mode = false;
            m_ACLOreset = true;
        }
        else if (m_haltpin && (m_psw & 0400) != 0400)  // HALT signal in USER mode, priority 5
        {
            intr_vector = 0170;  intr_mode = true;
        }
        else if (m_EVNTrq && (m_psw & 0200) != 0200)  // EVNT signal, priority 6
        {
            intr_vector = 0000100;  intr_mode = false;
            m_EVNTreset = true;
        }
        else if ((m_psw & 0200) != 0200)  // VIRQ, priority 7
        {
            intr_mode = false;
            for (uint8_t irq = 1; irq <= 15; irq++)
            {
                if (m_virq[irq] != 0)
                {
                    intr_vector = m_virq[irq];
                    m_VIRQreset = irq;
                    break;
                }
            }
        }
        if (intr_vector != 0xFFFF)
        {
            if (m_internalTick == 0)
            {
                m_internalTick = EMT_TIMING; //ANYTHING UNKNOWN WILL CAUSE EXCEPTION (EMT)
            }

            m_waitmode = false;

            if (intr_mode)  // HALT mode interrupt
            {
                uint16_t sel_vector = GetMemoryController()->GetSelRegister() & 0x0ff00;
                uint16_t new_pc, new_psw;
                intr_vector |= sel_vector;
                // Save PC/PSW to CPC/CPSW
                //m_savepc = GetPC();
                //m_savepsw = GetPSW();
                //m_psw |= 0400;
                SetHALT(true);
                new_pc = GetWord(intr_vector);
                new_psw = GetWord(intr_vector + 2);
                if (!m_RPLYrq)
                {
                    SetPSW(new_psw);
                    SetPC(new_pc);
                }
            }
            else  // USER mode interrupt
            {
                uint16_t new_pc, new_psw;

                SetHALT(false);
                // Save PC/PSW to stack
                SetSP(GetSP() - 2);
                SetWord(GetSP(), GetCPSW());
                SetSP(GetSP() - 2);
                if (!m_RPLYrq)
                {
                    SetWord(GetSP(), GetCPC());
                    if (!m_RPLYrq)
                    {
                        if (m_ACLOreset)
                        {
                            m_ACLOrq = false;
                        }
                        if (m_EVNTreset)
                        {
                            m_EVNTrq = false;
                        }
                        if (m_VIRQreset != 0U)
                        {
                            m_virq[m_VIRQreset] = 0;
                        }
                        new_pc = GetWord(intr_vector);
                        new_psw = GetWord(intr_vector + 2);
                        if (!m_RPLYrq)
                        {
                            SetLPSW(static_cast<uint8_t>(new_psw & 0xff));
                            SetPC(new_pc);
                        }
                    }
                }
            }

            // The interrupt is taken when the new PC/PSW were loaded; on a bus error (m_RPLYrq) it was not
            if (!m_RPLYrq)
            {
                if (m_interruptContextCallback != nullptr)
                {
                    m_interruptContextCallback(m_interruptContext, this, old_pc, intr_vector);
                }
                else if (m_pInterruptCallback != nullptr)
                {
                    m_pInterruptCallback(this, old_pc, intr_vector);
                }
            }

            return true;
        }
    }
    return false;
}

void CProcessor::CommandExecution()
{
    if (!m_waitmode)
    {
        m_instructionpc = m_R[7];  // Store address of the current instruction
        FetchInstruction();  // Read next instruction from memory
        if (!m_RPLYrq)
        {
            m_buserror = false;
            TranslateInstruction();  // Execute next instruction
        }
    }
    if (m_HALTrq || m_BPT_rq || m_IOT_rq || m_EMT_rq || m_TRAPrq || m_FIS_rq)
    {
        InterruptProcessing();
    }
}

void CProcessor::TickEVNT()
{
    if (m_okStopped)
    {
        return; // Processor is stopped - nothing to do
    }

    m_EVNTrq = true;
}

void CProcessor::SetDCLOPin(bool value)
{
    m_DCLOpin = value;
    if (m_DCLOpin)
    {
        m_okStopped = true;

        m_stepmode = false;
        m_buserror = false;
        m_waitmode = false;
        m_internalTick = 0;
        m_RPLYrq = m_RSVDrq = m_TBITrq = m_ACLOrq = m_HALTrq = m_EVNTrq = false;
        m_ILLGrq = m_FIS_rq = m_BPT_rq = m_IOT_rq = m_EMT_rq = m_TRAPrq = false;
        m_virq.fill({});
        m_ACLOreset = m_EVNTreset = false; m_VIRQreset = 0;
        m_pMemoryController->DCLO_Signal();
        m_pMemoryController->ResetDevices();
    }
}

void CProcessor::SetACLOPin(bool value)
{
    if (m_okStopped && !m_DCLOpin && m_ACLOpin && !value)
    {
        m_okStopped = false;
        m_internalTick = 0;

        m_stepmode = false;
        m_waitmode = false;
        m_buserror = false;
        m_RPLYrq = m_RSVDrq = m_TBITrq = m_ACLOrq = m_HALTrq = m_EVNTrq = false;
        m_ILLGrq = m_FIS_rq = m_BPT_rq = m_IOT_rq = m_EMT_rq = m_TRAPrq = false;
        m_virq.fill({});
        m_ACLOreset = m_EVNTreset = false; m_VIRQreset = 0;

        // "Turn On" interrupt processing
        m_STRTrq = true;
    }
    if (!m_okStopped && !m_DCLOpin && !m_ACLOpin && value)
    {
        m_ACLOrq = true;
    }
    m_ACLOpin = value;
}

void CProcessor::MemoryError()
{
    m_RPLYrq = true;
}


//////////////////////////////////////////////////////////////////////

void CProcessor::FetchInstruction()
{
    // Read the next instruction
    uint16_t pc = GetPC();
    assert((pc & 1) == 0); // it have to be word aligned

    m_instruction = GetWordExec(pc);
    SetPC(GetPC() + 2);
}

void CProcessor::TranslateInstruction()
{
    if (m_instructionContextCallback != nullptr)
    {
        m_instructionContextCallback(m_instructionContext, this, m_instructionpc, m_instruction);
    }
    else if (m_pInstructionCallback != nullptr)
    {
        m_pInstructionCallback(this, m_instructionpc, m_instruction);
    }

    // Prepare values to help decode the command
    m_regdest  = GetDigit(m_instruction, 0);
    m_methdest = GetDigit(m_instruction, 1);
    m_regsrc   = GetDigit(m_instruction, 2);
    m_methsrc  = GetDigit(m_instruction, 3);

    // Find command implementation using the command map
    ExecuteMethodRef methodref = ExecutionMethods()[m_instruction];
    (this->*methodref)();  // Call command implementation method
}

void CProcessor::ExecuteUNKNOWN ()  // No such instruction -- just call TRAP 10
{
//    DebugPrintFormat(_T(">>Invalid OPCODE = {:06o} @ {:06o}\r\n"), m_instruction, GetPC()-2);

    m_RSVDrq = true;
}
