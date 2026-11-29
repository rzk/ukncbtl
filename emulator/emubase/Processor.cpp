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

using namespace processor_timing;

const CProcessor::ExecuteMethodMap& CProcessor::ExecutionMethods()
{
    static const std::unique_ptr<const ExecuteMethodMap> table = [] {
        auto map = std::make_unique<ExecuteMethodMap>();
        auto& methods = *map;
        const auto RegisterMethodOpc = [&methods](uint16_t opcode, ExecuteMethodRef method)
        {
            methods[opcode] = method;
        };
        const auto RegisterMethodRef = [&methods](uint16_t first, uint16_t last, ExecuteMethodRef method)
        {
            std::ranges::fill(std::span{methods}.subspan(first, static_cast<size_t>(last) - first + 1), method);
        };

        // First fill the table with references to the ExecuteUNKNOWN method, which executes TRAP 10
        methods.fill(&CProcessor::ExecuteUNKNOWN);

        RegisterMethodOpc( 0000000, &CProcessor::ExecuteHALT );
        RegisterMethodOpc( 0000001, &CProcessor::ExecuteWAIT );
        RegisterMethodOpc( 0000002, &CProcessor::ExecuteRTI );
        RegisterMethodOpc( 0000003, &CProcessor::ExecuteBPT );
        RegisterMethodOpc( 0000004, &CProcessor::ExecuteIOT );
        RegisterMethodOpc( 0000005, &CProcessor::ExecuteRESET );
        RegisterMethodOpc( 0000006, &CProcessor::ExecuteRTT );

        RegisterMethodRef( 0000010, 0000013, &CProcessor::ExecuteRUN );
        RegisterMethodRef( 0000014, 0000017, &CProcessor::ExecuteSTEP );
        RegisterMethodOpc( 0000020,          &CProcessor::ExecuteRSEL);
        RegisterMethodOpc( 0000021,          &CProcessor::ExecuteMFUS);
        RegisterMethodRef( 0000022, 0000023, &CProcessor::ExecuteRCPC);
        RegisterMethodRef( 0000024, 0000027, &CProcessor::ExecuteRCPS);
        RegisterMethodOpc( 0000030,          &CProcessor::Execute000030);
        RegisterMethodOpc( 0000031,          &CProcessor::ExecuteMTUS);
        RegisterMethodRef( 0000032, 0000033, &CProcessor::ExecuteWCPC);
        RegisterMethodRef( 0000034, 0000037, &CProcessor::ExecuteWCPS);

        RegisterMethodRef( 0000100, 0000177, &CProcessor::ExecuteJMP);
        RegisterMethodRef( 0000200, 0000207, &CProcessor::ExecuteRTS);  // RTS / RETURN

        RegisterMethodRef( 0000240, 0000257, &CProcessor::ExecuteCCC);

        RegisterMethodRef( 0000260, 0000277, &CProcessor::ExecuteSCC);

        RegisterMethodRef( 0000300, 0000377, &CProcessor::ExecuteSWAB);

        RegisterMethodRef( 0000400, 0000777, &CProcessor::ExecuteBR);
        RegisterMethodRef( 0001000, 0001377, &CProcessor::ExecuteBNE);
        RegisterMethodRef( 0001400, 0001777, &CProcessor::ExecuteBEQ);
        RegisterMethodRef( 0002000, 0002377, &CProcessor::ExecuteBGE);
        RegisterMethodRef( 0002400, 0002777, &CProcessor::ExecuteBLT);
        RegisterMethodRef( 0003000, 0003377, &CProcessor::ExecuteBGT);
        RegisterMethodRef( 0003400, 0003777, &CProcessor::ExecuteBLE);

        RegisterMethodRef( 0004000, 0004777, &CProcessor::ExecuteJSR);  // JSR / CALL

        RegisterMethodRef( 0005000, 0005077, &CProcessor::ExecuteCLR);
        RegisterMethodRef( 0005100, 0005177, &CProcessor::ExecuteCOM);
        RegisterMethodRef( 0005200, 0005277, &CProcessor::ExecuteINC);
        RegisterMethodRef( 0005300, 0005377, &CProcessor::ExecuteDEC);
        RegisterMethodRef( 0005400, 0005477, &CProcessor::ExecuteNEG);
        RegisterMethodRef( 0005500, 0005577, &CProcessor::ExecuteADC);
        RegisterMethodRef( 0005600, 0005677, &CProcessor::ExecuteSBC);
        RegisterMethodRef( 0005700, 0005777, &CProcessor::ExecuteTST);
        RegisterMethodRef( 0006000, 0006077, &CProcessor::ExecuteROR);
        RegisterMethodRef( 0006100, 0006177, &CProcessor::ExecuteROL);
        RegisterMethodRef( 0006200, 0006277, &CProcessor::ExecuteASR);
        RegisterMethodRef( 0006300, 0006377, &CProcessor::ExecuteASL);

        RegisterMethodRef( 0006400, 0006477, &CProcessor::ExecuteMARK);
        RegisterMethodRef( 0006700, 0006777, &CProcessor::ExecuteSXT);

        RegisterMethodRef( 0010000, 0017777, &CProcessor::ExecuteMOV);
        RegisterMethodRef( 0020000, 0027777, &CProcessor::ExecuteCMP);
        RegisterMethodRef( 0030000, 0037777, &CProcessor::ExecuteBIT);
        RegisterMethodRef( 0040000, 0047777, &CProcessor::ExecuteBIC);
        RegisterMethodRef( 0050000, 0057777, &CProcessor::ExecuteBIS);
        RegisterMethodRef( 0060000, 0067777, &CProcessor::ExecuteADD);

        RegisterMethodRef( 0070000, 0070777, &CProcessor::ExecuteMUL);
        RegisterMethodRef( 0071000, 0071777, &CProcessor::ExecuteDIV);
        RegisterMethodRef( 0072000, 0072777, &CProcessor::ExecuteASH);
        RegisterMethodRef( 0073000, 0073777, &CProcessor::ExecuteASHC);
        RegisterMethodRef( 0074000, 0074777, &CProcessor::ExecuteXOR);
        RegisterMethodRef( 0075000, 0075037, &CProcessor::ExecuteFIS);
        RegisterMethodRef( 0077000, 0077777, &CProcessor::ExecuteSOB);

        RegisterMethodRef( 0100000, 0100377, &CProcessor::ExecuteBPL);
        RegisterMethodRef( 0100400, 0100777, &CProcessor::ExecuteBMI);
        RegisterMethodRef( 0101000, 0101377, &CProcessor::ExecuteBHI);
        RegisterMethodRef( 0101400, 0101777, &CProcessor::ExecuteBLOS);
        RegisterMethodRef( 0102000, 0102377, &CProcessor::ExecuteBVC);
        RegisterMethodRef( 0102400, 0102777, &CProcessor::ExecuteBVS);
        RegisterMethodRef( 0103000, 0103377, &CProcessor::ExecuteBHIS);  // BCC
        RegisterMethodRef( 0103400, 0103777, &CProcessor::ExecuteBLO);   // BCS

        RegisterMethodRef( 0104000, 0104377, &CProcessor::ExecuteEMT);
        RegisterMethodRef( 0104400, 0104777, &CProcessor::ExecuteTRAP);

        RegisterMethodRef( 0105000, 0105077, &CProcessor::ExecuteCLRB);
        RegisterMethodRef( 0105100, 0105177, &CProcessor::ExecuteCOMB);
        RegisterMethodRef( 0105200, 0105277, &CProcessor::ExecuteINCB);
        RegisterMethodRef( 0105300, 0105377, &CProcessor::ExecuteDECB);
        RegisterMethodRef( 0105400, 0105477, &CProcessor::ExecuteNEGB);
        RegisterMethodRef( 0105500, 0105577, &CProcessor::ExecuteADCB);
        RegisterMethodRef( 0105600, 0105677, &CProcessor::ExecuteSBCB);
        RegisterMethodRef( 0105700, 0105777, &CProcessor::ExecuteTSTB);
        RegisterMethodRef( 0106000, 0106077, &CProcessor::ExecuteRORB);
        RegisterMethodRef( 0106100, 0106177, &CProcessor::ExecuteROLB);
        RegisterMethodRef( 0106200, 0106277, &CProcessor::ExecuteASRB);
        RegisterMethodRef( 0106300, 0106377, &CProcessor::ExecuteASLB);

        RegisterMethodRef( 0106400, 0106477, &CProcessor::ExecuteMTPS);
        RegisterMethodRef( 0106700, 0106777, &CProcessor::ExecuteMFPS);

        RegisterMethodRef( 0110000, 0117777, &CProcessor::ExecuteMOVB);
        RegisterMethodRef( 0120000, 0127777, &CProcessor::ExecuteCMPB);
        RegisterMethodRef( 0130000, 0137777, &CProcessor::ExecuteBITB);
        RegisterMethodRef( 0140000, 0147777, &CProcessor::ExecuteBICB);
        RegisterMethodRef( 0150000, 0157777, &CProcessor::ExecuteBISB);
        RegisterMethodRef( 0160000, 0167777, &CProcessor::ExecuteSUB);
        return map;
    }();
    return *table;
}

CProcessor::CProcessor(const wchar_t* name)
{
    if (name != nullptr)
        for (std::size_t i = 0; i + 1 < m_name.size() && name[i] != L'\0'; ++i)
            m_name[i] = name[i];
}

void CProcessor::Execute()
{
    if (m_okStopped) return;  // Processor is stopped - nothing to do

    if (m_internalTick > 0)
    {
        m_internalTick--;
        return;
    }

    if (!InterruptProcessing())
        CommandExecution();
}

bool CProcessor::InterruptProcessing ()
{
    uint16_t oldPc = GetPC();  // PC where the interrupt appears, for m_pInterruptCallback
    uint16_t intrVector = 0xFFFF;
    bool currMode = ((m_psw & 0400) != 0);  // Current processor mode: true = HALT mode, false = USER mode
    bool intrMode = false;  // true = HALT mode interrupt, false = USER mode interrupt

    if (m_stepmode)
        m_stepmode = false;
    else
    {
        m_ACLOreset = m_EVNTreset = false; m_VIRQreset = 0;
        m_TBITrq = (m_psw & 020) != 0;  // T-bit

        if (m_STRTrq)
        {
            intrVector = 0; intrMode = true;
            m_STRTrq = false;
        }
        else if (m_HALTrq)  // HALT command
        {
            intrVector = 0170;  intrMode = true;
            m_HALTrq = false;
        }
        else if (m_BPT_rq)  // BPT command
        {
            intrVector = 0000014;  intrMode = false;
            m_BPT_rq = false;
        }
        else if (m_IOT_rq)  // IOT command
        {
            intrVector = 0000020;  intrMode = false;
            m_IOT_rq = false;
        }
        else if (m_EMT_rq)  // EMT command
        {
            intrVector = 0000030;  intrMode = false;
            m_EMT_rq = false;
        }
        else if (m_TRAPrq)  // TRAP command
        {
            intrVector = 0000034;  intrMode = false;
            m_TRAPrq = false;
        }
        else if (m_FIS_rq)  // FIS commands -- Floating point Instruction Set
        {
            intrVector = 0010;  intrMode = true;
            m_FIS_rq = false;
        }
        else if (m_RPLYrq)  // Hangup, priority 1
        {
            if (m_buserror)
            {
                intrVector = 0174; intrMode = true;
            }
            else if (currMode)
            {
                intrVector = 0004;  intrMode = true;
            }
            else
            {
                intrVector = 0000004; intrMode = false;
            }
            m_buserror = true;
            m_RPLYrq = false;
        }
        else if (m_ILLGrq)
        {
            intrVector = 000004;  intrMode = false;
            m_ILLGrq = false;
        }
        else if (m_RSVDrq)  // Reserved command, priority 2
        {
            intrVector = 000010;  intrMode = false;
            m_RSVDrq = false;
        }
        else if (m_TBITrq && (!m_waitmode))  // T-bit, priority 3
        {
            intrVector = 000014;  intrMode = false;
            m_TBITrq = false;
        }
        else if (m_ACLOrq && (m_psw & 0600) != 0600)  // ACLO, priority 4
        {
            intrVector = 000024;  intrMode = false;
            m_ACLOreset = true;
        }
        else if (m_haltpin && (m_psw & 0400) != 0400)  // HALT signal in USER mode, priority 5
        {
            intrVector = 0170;  intrMode = true;
        }
        else if (m_EVNTrq && (m_psw & 0200) != 0200)  // EVNT signal, priority 6
        {
            intrVector = 0000100;  intrMode = false;
            m_EVNTreset = true;
        }
        else if ((m_psw & 0200) != 0200)  // VIRQ, priority 7
        {
            intrMode = false;
            for (uint8_t irq = 1; irq <= 15; irq++)
            {
                if (m_virq[irq] != 0)
                {
                    intrVector = m_virq[irq];
                    m_VIRQreset = irq;
                    break;
                }
            }
        }
        if (intrVector != 0xFFFF)
        {
            if (m_internalTick == 0) m_internalTick = EMT_TIMING;  //ANYTHING UNKNOWN WILL CAUSE EXCEPTION (EMT)

            m_waitmode = false;

            if (intrMode)  // HALT mode interrupt
            {
                uint16_t selVector = GetMemoryController()->GetSelRegister() & 0x0ff00;
                uint16_t new_pc, new_psw;
                intrVector |= selVector;
                // Save PC/PSW to CPC/CPSW
                //m_savepc = GetPC();
                //m_savepsw = GetPSW();
                //m_psw |= 0400;
                SetHALT(true);
                new_pc = GetWord(intrVector);
                new_psw = GetWord(intrVector + 2);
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
                        if (m_ACLOreset) m_ACLOrq = false;
                        if (m_EVNTreset) m_EVNTrq = false;
                        if (m_VIRQreset) m_virq[m_VIRQreset] = 0;
                        new_pc = GetWord(intrVector);
                        new_psw = GetWord(intrVector + 2);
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
                if (m_interruptContextCallback) m_interruptContextCallback(m_interruptContext, this, oldPc, intrVector);
                else if (m_pInterruptCallback) m_pInterruptCallback(this, oldPc, intrVector);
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
        InterruptProcessing();
}

void CProcessor::TickEVNT()
{
    if (m_okStopped) return;  // Processor is stopped - nothing to do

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
    if (m_instructionContextCallback) m_instructionContextCallback(m_instructionContext, this, m_instructionpc, m_instruction);
    else if (m_pInstructionCallback) m_pInstructionCallback(this, m_instructionpc, m_instruction);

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
