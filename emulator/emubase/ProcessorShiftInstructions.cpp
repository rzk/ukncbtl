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
#include <cstdint>

using namespace processor_timing;

void CProcessor::ExecuteROR()  // ROR
{
    uint16_t ea = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint16_t src = 0;

    if (m_methdest != 0U)
    {
        ea = GetWordAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        src = GetWord(ea);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src = GetReg(m_regdest);
    }

    uint16_t dst = (src >> 1) | ((GetC() != 0U) ? 0100000 : 0);

    if (m_methdest != 0U)
    {
        SetWord(ea, dst);
    }
    else
    {
        SetReg(m_regdest, dst);
    }
    if (m_RPLYrq)
    {
        return;
    }

    if ((dst & 0100000) != 0)
    {
        new_psw |= PSW_N;
    }
    if (dst == 0)
    {
        new_psw |= PSW_Z;
    }
    if ((src & 1) != 0)
    {
        new_psw |= PSW_C;
    }
    if (((new_psw & PSW_N) != 0) != ((new_psw & PSW_C) != 0))
    {
        new_psw |= PSW_V;
    }
    SetLPSW(new_psw);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteRORB()  // RORB
{
    uint16_t ea = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint8_t src = 0;

    if (m_methdest != 0U)
    {
        ea = GetByteAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        src = GetByte(ea);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src = GetLReg(m_regdest);
    }

    uint8_t dst = (src >> 1) | ((GetC() != 0U) ? 0200 : 0);

    if (m_methdest != 0U)
    {
        SetByte(ea, dst);
    }
    else
    {
        SetLReg(m_regdest, dst);
    }
    if (m_RPLYrq)
    {
        return;
    }

    if ((dst & 0200) != 0)
    {
        new_psw |= PSW_N;
    }
    if (dst == 0)
    {
        new_psw |= PSW_Z;
    }
    if ((src & 1) != 0)
    {
        new_psw |= PSW_C;
    }
    if (((new_psw & PSW_N) != 0) != ((new_psw & PSW_C) != 0))
    {
        new_psw |= PSW_V;
    }
    SetLPSW(new_psw);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteROL()  // ROL
{
    uint16_t ea = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint16_t src, dst;

    if (m_methdest != 0U)
    {
        ea = GetWordAddr(static_cast<uint8_t>(m_methdest), static_cast<uint8_t>(m_regdest));
        if (m_RPLYrq)
        {
            return;
        }
        src = GetWord(ea);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src = GetReg(m_regdest);
    }

    dst = (src << 1) | ((GetC() != 0U) ? 1 : 0);

    if (m_methdest != 0U)
    {
        SetWord(ea, dst);
    }
    else
    {
        SetReg(m_regdest, dst);
    }
    if (m_RPLYrq)
    {
        return;
    }

    if ((dst & 0100000) != 0)
    {
        new_psw |= PSW_N;
    }
    if (dst == 0)
    {
        new_psw |= PSW_Z;
    }
    if ((src & 0100000) != 0)
    {
        new_psw |= PSW_C;
    }
    if (((new_psw & PSW_N) != 0) != ((new_psw & PSW_C) != 0))
    {
        new_psw |= PSW_V;
    }
    SetLPSW(new_psw);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteROLB()  // ROLB
{
    uint16_t ea = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint8_t src, dst;

    if (m_methdest != 0U)
    {
        ea = GetByteAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        src = GetByte(ea);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src = GetLReg(m_regdest);
    }

    dst = (src << 1) | ((GetC() != 0U) ? 1 : 0);

    if (m_methdest != 0U)
    {
        SetByte(ea, dst);
    }
    else
    {
        SetLReg(m_regdest, dst);
    }
    if (m_RPLYrq)
    {
        return;
    }

    if ((dst & 0200) != 0)
    {
        new_psw |= PSW_N;
    }
    if (dst == 0)
    {
        new_psw |= PSW_Z;
    }
    if ((src & 0200) != 0)
    {
        new_psw |= PSW_C;
    }
    if (((new_psw & PSW_N) != 0) != ((new_psw & PSW_C) != 0))
    {
        new_psw |= PSW_V;
    }
    SetLPSW(new_psw);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteASR()  // ASR
{
    uint16_t ea = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint16_t src, dst;

    if (m_methdest != 0U)
    {
        ea = GetWordAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        src = GetWord(ea);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src = GetReg(m_regdest);
    }

    dst = (src >> 1) | (src & 0100000);

    if (m_methdest != 0U)
    {
        SetWord(ea, dst);
    }
    else
    {
        SetReg(m_regdest, dst);
    }
    if (m_RPLYrq)
    {
        return;
    }

    if ((dst & 0100000) != 0)
    {
        new_psw |= PSW_N;
    }
    if (dst == 0)
    {
        new_psw |= PSW_Z;
    }
    if ((src & 1) != 0)
    {
        new_psw |= PSW_C;
    }
    if (((new_psw & PSW_N) != 0) != ((new_psw & PSW_C) != 0))
    {
        new_psw |= PSW_V;
    }
    SetLPSW(new_psw);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteASRB()  // ASRB
{
    uint16_t ea = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint8_t src, dst;

    if (m_methdest != 0U)
    {
        ea = GetByteAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        src = GetByte(ea);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src = GetLReg(m_regdest);
    }

    dst = (src >> 1) | (src & 0200);

    if (m_methdest != 0U)
    {
        SetByte(ea, dst);
    }
    else
    {
        SetLReg(m_regdest, dst);
    }
    if (m_RPLYrq)
    {
        return;
    }

    if ((dst & 0200) != 0)
    {
        new_psw |= PSW_N;
    }
    if (dst == 0)
    {
        new_psw |= PSW_Z;
    }
    if ((src & 1) != 0)
    {
        new_psw |= PSW_C;
    }
    if (((new_psw & PSW_N) != 0) != ((new_psw & PSW_C) != 0))
    {
        new_psw |= PSW_V;
    }
    SetLPSW(new_psw);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteASL()  // ASL
{
    uint16_t ea = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint16_t src, dst;

    if (m_methdest != 0U)
    {
        ea = GetWordAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        src = GetWord(ea);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src = GetReg(m_regdest);
    }

    dst = src << 1;

    if (m_methdest != 0U)
    {
        SetWord(ea, dst);
    }
    else
    {
        SetReg(m_regdest, dst);
    }
    if (m_RPLYrq)
    {
        return;
    }

    if ((dst & 0100000) != 0)
    {
        new_psw |= PSW_N;
    }
    if (dst == 0)
    {
        new_psw |= PSW_Z;
    }
    if ((src & 0100000) != 0)
    {
        new_psw |= PSW_C;
    }
    if (((new_psw & PSW_N) != 0) != ((new_psw & PSW_C) != 0))
    {
        new_psw |= PSW_V;
    }
    SetLPSW(new_psw);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteASLB()  // ASLB
{
    uint16_t ea = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint8_t src, dst;

    if (m_methdest != 0U)
    {
        ea = GetByteAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        src = GetByte(ea);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src = GetLReg(m_regdest);
    }

    dst = src << 1;

    if (m_methdest != 0U)
    {
        SetByte(ea, dst);
    }
    else
    {
        SetLReg(m_regdest, dst);
    }
    if (m_RPLYrq)
    {
        return;
    }

    if ((dst & 0200) != 0)
    {
        new_psw |= PSW_N;
    }
    if (dst == 0)
    {
        new_psw |= PSW_Z;
    }
    if ((src & 0200) != 0)
    {
        new_psw |= PSW_C;
    }
    if (((new_psw & PSW_N) != 0) != ((new_psw & PSW_C) != 0))
    {
        new_psw |= PSW_V;
    }
    SetLPSW(new_psw);
    m_internalTick = CLR_TIMING[m_methdest];
}
