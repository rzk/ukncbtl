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
#include <array>
#include <cstdint>

namespace
{
constexpr std::array<uint16_t, 8> XOR_TIMING =
{
    0x000B, 0x0025, 0x002B, 0x0037, 0x002F, 0x003B, 0x003B, 0x0047
};

constexpr std::array<uint16_t, 8> ASH_TIMING =
{
    0x0029, 0x003D, 0x003D, 0x0049, 0x0041, 0x004D, 0x0055, 0x0062
};

constexpr uint16_t ASH_S_TIMING = 0x0008;

constexpr std::array<uint16_t, 8> ASHC_TIMING =
{
    0x0039, 0x004E, 0x004D, 0x005A, 0x0051, 0x005D, 0x0066, 0x0072
};

constexpr uint16_t ASHC_S_TIMING = 0x0008;

constexpr std::array<uint16_t, 8> MUL_TIMING =
{
    0x0060, 0x00C7, 0x00C7, 0x00D4, 0x00CA, 0x00D8, 0x00E1, 0x00EC
};

constexpr std::array<uint16_t, 8> DIV_TIMING =
{
    0x0080, 0x00E8, 0x00E7, 0x00F4, 0x00EB, 0x00F8, 0x0100, 0x010D
};
}

void CProcessor::ExecuteXOR()  // XOR
{
    uint16_t dst = 0;
    uint16_t ea = 0;
    uint8_t new_psw = GetLPSW() & 0xF1;

    if (m_methdest != 0U)
    {
        ea = GetWordAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        dst = GetWord(ea);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        dst = GetReg(m_regdest);
    }

    dst = dst ^ GetReg(m_regsrc);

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
    SetLPSW(new_psw);
    m_internalTick = XOR_TIMING[m_methdest];
}

void CProcessor::ExecuteMUL()  // MUL - multiply
{
    uint16_t dst = GetReg(m_regsrc);
    uint16_t src, ea = 0;
    int res = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;

    if (m_methdest != 0U)
    {
        ea = GetWordAddr(m_methdest, m_regdest);
    }
    if (m_RPLYrq)
    {
        return;
    }
    src = (m_methdest != 0U) ? GetWord(ea) : GetReg(m_regdest);
    if (m_RPLYrq)
    {
        return;
    }

    res = static_cast<signed short>(dst) * static_cast<signed short>(src);

    SetReg(m_regsrc, static_cast<uint16_t>((res >> 16) & 0xffff));
    SetReg(m_regsrc | 1, static_cast<uint16_t>(res & 0xffff));

    if (res < 0)
    {
        new_psw |= PSW_N;
    }
    if (res == 0)
    {
        new_psw |= PSW_Z;
    }
    if ((res > 32767) || (res < -32768))
    {
        new_psw |= PSW_C;
    }
    SetLPSW(new_psw);
    m_internalTick = MUL_TIMING[m_methdest];
}

void CProcessor::ExecuteDIV()  // DIV - divide
{
    uint16_t ea = 0;
    int32_t longsrc = 0;
    int res, res1, src2;
    uint8_t new_psw = GetLPSW() & 0xF0;

    if (m_methdest != 0U)
    {
        ea = GetWordAddr(m_methdest, m_regdest);
    }
    if (m_RPLYrq)
    {
        return;
    }
    src2 = static_cast<int>(static_cast<signed short>((m_methdest != 0U) ? GetWord(ea) : GetReg(m_regdest)));
    if (m_RPLYrq)
    {
        return;
    }

    longsrc = static_cast<int32_t>((static_cast<uint32_t>(GetReg(m_regsrc | 1))) | (static_cast<uint32_t>(GetReg(m_regsrc)) << 16));

    m_internalTick = DIV_TIMING[m_methdest];

    if (src2 == 0)
    {
        new_psw |= (PSW_V | PSW_C); //if dividing by 0, set V and C
        SetLPSW(new_psw);
        return;
    }
    if ((longsrc == static_cast<int32_t>(020000000000)) && (src2 == -1))
    {
        new_psw |= PSW_V; // overflow
        SetLPSW(new_psw);
        return;
    }

    res = longsrc / src2;
    res1 = longsrc % src2;

    if ((res > 32767) || (res < -32768))
    {
        new_psw |= PSW_V; // overflow
        SetLPSW(new_psw);
        return;
    }

    SetReg(m_regsrc | 1, res1 & 0177777);
    SetReg(m_regsrc, res & 0177777);

    if (res < 0)
    {
        new_psw |= PSW_N;
    }
    if (res == 0)
    {
        new_psw |= PSW_Z;
    }
    SetLPSW(new_psw);
}

void CProcessor::ExecuteASH()  // ASH - arithmetic shift
{
    uint16_t ea = 0;
    short src = 0;
    short dst = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;

    if (m_methdest != 0U)
    {
        ea = GetWordAddr(m_methdest, m_regdest);
    }
    if (m_RPLYrq)
    {
        return;
    }
    src = static_cast<short>((m_methdest != 0U) ? GetWord(ea) : GetReg(m_regdest));
    if (m_RPLYrq)
    {
        return;
    }
    src &= 0x3F;
    src |= ((src & 040) != 0) ? 0177700 : 0;
    dst = static_cast<short>(GetReg(m_regsrc));

    m_internalTick = ASH_TIMING[m_methdest];

    if (src >= 0)
    {
        while ((src--) != 0)
        {
            if ((dst & 0100000) != 0)
            {
                new_psw |= PSW_C;
            }
            else
            {
                new_psw &= ~PSW_C;
            }
            dst <<= 1;
            if ((dst < 0) != ((new_psw & PSW_C) != 0))
            {
                new_psw |= PSW_V;
            }
            m_internalTick = m_internalTick + ASH_S_TIMING;
        }
    }
    else
    {
        while ((src++) != 0)
        {
            if ((dst & 1) != 0)
            {
                new_psw |= PSW_C;
            }
            else
            {
                new_psw &= ~PSW_C;
            }
            dst >>= 1;
            m_internalTick = m_internalTick + ASH_S_TIMING;
        }
    }

    SetReg(m_regsrc, dst);

    if (dst < 0)
    {
        new_psw |= PSW_N;
    }
    if (dst == 0)
    {
        new_psw |= PSW_Z;
    }
    SetLPSW(new_psw);
}

void CProcessor::ExecuteASHC()  // ASHC - arithmetic shift combined
{
    uint16_t ea = 0;
    int16_t src = 0;
    int32_t dst = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;

    if (m_methdest != 0U)
    {
        ea = GetWordAddr(m_methdest, m_regdest);
    }
    if (m_RPLYrq)
    {
        return;
    }
    src = static_cast<int16_t>((m_methdest != 0U) ? GetWord(ea) : GetReg(m_regdest));
    if (m_RPLYrq)
    {
        return;
    }
    src &= 0x3F;
    src |= ((src & 040) != 0) ? 0177700 : 0;
    dst = (static_cast<uint32_t>(GetReg(m_regsrc | 1))) | (static_cast<uint32_t>(GetReg(m_regsrc)) << 16);
    m_internalTick = ASHC_TIMING[m_methdest];
    if (src >= 0)
    {
        while ((src--) != 0)
        {
            if ((dst & static_cast<int32_t>(0x80000000L)) != 0)
            {
                new_psw |= PSW_C;
            }
            else
            {
                new_psw &= ~PSW_C;
            }
            dst <<= 1;
            if ((dst < 0) != ((new_psw & PSW_C) != 0))
            {
                new_psw |= PSW_V;
            }
            m_internalTick = m_internalTick + ASHC_S_TIMING;
        }
    }
    else
    {
        while ((src++) != 0)
        {
            if ((dst & 1) != 0)
            {
                new_psw |= PSW_C;
            }
            else
            {
                new_psw &= ~PSW_C;
            }
            dst >>= 1;
            m_internalTick = m_internalTick + ASHC_S_TIMING;
        }
    }

    SetReg(m_regsrc, static_cast<uint16_t>((dst >> 16) & 0xffff));
    SetReg(m_regsrc | 1, static_cast<uint16_t>(dst & 0xffff));

    SetN(dst < 0);
    SetZ(dst == 0);
    if (dst < 0)
    {
        new_psw |= PSW_N;
    }
    if (dst == 0)
    {
        new_psw |= PSW_Z;
    }
    SetLPSW(new_psw);
}
