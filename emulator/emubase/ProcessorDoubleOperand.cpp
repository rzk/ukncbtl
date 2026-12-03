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
constexpr std::array<std::array<uint16_t, 8>, 8> MOVB_TIMING =
{{
    {0x000B, 0x0025, 0x002B, 0x0037, 0x002F, 0x003B, 0x003B, 0x0047},
    {0x0018, 0x0035, 0x003B, 0x0047, 0x003F, 0x004C, 0x004B, 0x0057},
    {0x0019, 0x003B, 0x003B, 0x0047, 0x0040, 0x004B, 0x004C, 0x0057},
    {0x0025, 0x0047, 0x0047, 0x0054, 0x004B, 0x0057, 0x0057, 0x0063},
    {0x0019, 0x003B, 0x003B, 0x0047, 0x0040, 0x004B, 0x004C, 0x0057},
    {0x0025, 0x0047, 0x0047, 0x0054, 0x004B, 0x0057, 0x0057, 0x0063},
    {0x0029, 0x003D, 0x0043, 0x004F, 0x0043, 0x004F, 0x0054, 0x005F},
    {0x0035, 0x0049, 0x004F, 0x005B, 0x004F, 0x005B, 0x005F, 0x006C}
}};

constexpr std::array<std::array<uint16_t, 8>, 8> CMP_TIMING =
{{
    {0x000B, 0x001C, 0x001D, 0x0029, 0x0021, 0x002D, 0x0035, 0x0041},
    {0x0018, 0x002D, 0x002D, 0x0039, 0x0031, 0x003D, 0x0045, 0x0051},
    {0x0019, 0x002D, 0x002D, 0x0039, 0x0031, 0x003D, 0x0045, 0x0051},
    {0x0025, 0x0039, 0x0039, 0x0045, 0x003D, 0x0049, 0x0051, 0x005E},
    {0x0019, 0x002D, 0x002D, 0x0039, 0x0031, 0x003D, 0x0045, 0x0051},
    {0x0025, 0x0039, 0x0039, 0x0045, 0x003D, 0x0049, 0x0051, 0x005E},
    {0x0029, 0x0035, 0x0035, 0x0041, 0x0035, 0x0041, 0x004D, 0x005A},
    {0x0035, 0x0041, 0x0041, 0x004E, 0x0041, 0x004E, 0x005A, 0x0065}
}};
}

void CProcessor::ExecuteMOV()  // MOV - move
{
    uint16_t src_addr, dst_addr;
    uint8_t new_psw = GetLPSW() & 0xF1;
    uint16_t dst = 0;

    if (m_methsrc != 0U)
    {
        src_addr = GetWordAddr(m_methsrc, m_regsrc);
        if (m_RPLYrq)
        {
            return;
        }
        dst = GetWord(src_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        dst = GetReg(m_regsrc);
    }

    if (m_methdest != 0U)
    {
        dst_addr = GetWordAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        SetWord(dst_addr, dst);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        SetReg(m_regdest, dst);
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
    m_internalTick = MOV_TIMING[m_methsrc][m_methdest];
}

void CProcessor::ExecuteMOVB()  // MOVB - move byte
{
    uint16_t src_addr, dst_addr;
    uint8_t new_psw = GetLPSW() & 0xF1;
    uint8_t dst = 0;

    if (m_methsrc != 0U)
    {
        src_addr = GetByteAddr(m_methsrc, m_regsrc);
        if (m_RPLYrq)
        {
            return;
        }
        dst = GetByte(src_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        dst = GetLReg(m_regsrc);
    }

    if (m_methdest != 0U)
    {
        dst_addr = GetByteAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        GetByte(dst_addr);
        if (m_RPLYrq)
        {
            return;
        }
        SetByte(dst_addr, dst);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        SetReg(m_regdest, static_cast<uint16_t>(static_cast<int8_t>(dst)));
    }

    if ((dst & 0200) != 0)
    {
        new_psw |= PSW_N;
    }
    if (dst == 0)
    {
        new_psw |= PSW_Z;
    }
    SetLPSW(new_psw);
    m_internalTick = MOVB_TIMING[m_methsrc][m_methdest];
}

void CProcessor::ExecuteCMP()  // CMP - compare
{
    uint16_t src_addr, dst_addr;
    uint8_t new_psw = GetLPSW() & 0xF0;

    uint16_t src = 0;
    uint16_t src2 = 0;
    uint16_t dst = 0;

    if (m_methsrc != 0U)
    {
        src_addr = GetWordAddr(m_methsrc, m_regsrc);
        if (m_RPLYrq)
        {
            return;
        }
        src = GetWord(src_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src = GetReg(m_regsrc);
    }

    if (m_methdest != 0U)
    {
        dst_addr = GetWordAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        src2 = GetWord(dst_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src2 = GetReg(m_regdest);
    }

    dst = src - src2;

    if ((dst & 0100000) != 0)
    {
        new_psw |= PSW_N;
    }
    if (dst == 0)
    {
        new_psw |= PSW_Z;
    }
    if ((((src ^ src2) & ~(dst ^ src2)) & 0100000) != 0)
    {
        new_psw |= PSW_V;
    }
    if ((((~src & src2) | (~(src ^ src2) & dst)) & 0100000) != 0)
    {
        new_psw |= PSW_C;
    }
    SetLPSW(new_psw);
    m_internalTick = CMP_TIMING[m_methsrc][m_methdest];
}

void CProcessor::ExecuteCMPB()  // CMPB - compare byte
{
    uint16_t src_addr, dst_addr;
    uint8_t new_psw = GetLPSW() & 0xF0;

    uint8_t src = 0;
    uint8_t src2 = 0;
    uint8_t dst = 0;

    if (m_methsrc != 0U)
    {
        src_addr = GetByteAddr(m_methsrc, m_regsrc);
        if (m_RPLYrq)
        {
            return;
        }
        src = GetByte(src_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src = GetLReg(m_regsrc);
    }

    if (m_methdest != 0U)
    {
        dst_addr = GetByteAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        src2 = GetByte(dst_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src2 = GetLReg(m_regdest);
    }

    dst = src - src2;

    if ((dst & 0200) != 0)
    {
        new_psw |= PSW_N;
    }
    if (dst == 0)
    {
        new_psw |= PSW_Z;
    }
    if ((((src ^ src2) & ~(dst ^ src2)) & 0200) != 0)
    {
        new_psw |= PSW_V;
    }
    if ((((~src & src2) | (~(src ^ src2) & dst)) & 0200) != 0)
    {
        new_psw |= PSW_C;
    }
    SetLPSW(new_psw);
    m_internalTick = CMP_TIMING[m_methsrc][m_methdest];
}

void CProcessor::ExecuteBIT()  // BIT - bit test
{
    uint16_t src_addr, dst_addr;
    uint8_t new_psw = GetLPSW() & 0xF1;
    uint16_t src = 0;
    uint16_t src2 = 0;
    uint16_t dst = 0;

    if (m_methsrc != 0U)
    {
        src_addr = GetWordAddr(m_methsrc, m_regsrc);
        if (m_RPLYrq)
        {
            return;
        }
        src = GetWord(src_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src = GetReg(m_regsrc);
    }

    if (m_methdest != 0U)
    {
        dst_addr = GetWordAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        src2 = GetWord(dst_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src2 = GetReg(m_regdest);
    }

    dst = src2 & src;

    if ((dst & 0100000) != 0)
    {
        new_psw |= PSW_N;
    }
    if (dst == 0)
    {
        new_psw |= PSW_Z;
    }
    SetLPSW(new_psw);
    m_internalTick = CMP_TIMING[m_methsrc][m_methdest];
}

void CProcessor::ExecuteBITB()  // BITB - bit test on byte
{
    uint16_t src_addr, dst_addr;
    uint8_t new_psw = GetLPSW() & 0xF1;
    uint8_t src = 0;
    uint8_t src2 = 0;
    uint8_t dst = 0;

    if (m_methsrc != 0U)
    {
        src_addr = GetByteAddr(m_methsrc, m_regsrc);
        if (m_RPLYrq)
        {
            return;
        }
        src = GetByte(src_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src = GetLReg(m_regsrc);
    }

    if (m_methdest != 0U)
    {
        dst_addr = GetByteAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        src2 = GetByte(dst_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src2 = GetLReg(m_regdest);
    }

    dst = src2 & src;

    if ((dst & 0200) != 0)
    {
        new_psw |= PSW_N;
    }
    if (dst == 0)
    {
        new_psw |= PSW_Z;
    }
    SetLPSW(new_psw);
    m_internalTick = CMP_TIMING[m_methsrc][m_methdest];
}

void CProcessor::ExecuteBIC()  // BIC - bit clear
{
    uint16_t src_addr, dst_addr = 0;
    uint8_t new_psw = GetLPSW() & 0xF1;
    uint16_t src = 0;
    uint16_t src2 = 0;
    uint16_t dst = 0;

    if (m_methsrc != 0U)
    {
        src_addr = GetWordAddr(m_methsrc, m_regsrc);
        if (m_RPLYrq)
        {
            return;
        }
        src = GetWord(src_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src = GetReg(m_regsrc);
    }

    if (m_methdest != 0U)
    {
        dst_addr = GetWordAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        src2 = GetWord(dst_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src2 = GetReg(m_regdest);
    }

    dst = src2 & (~src);

    if (m_methdest != 0U)
    {
        SetWord(dst_addr, dst);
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
    m_internalTick = MOV_TIMING[m_methsrc][m_methdest];
}

void CProcessor::ExecuteBICB()  // BICB - bit clear
{
    uint16_t src_addr, dst_addr = 0;
    uint8_t new_psw = GetLPSW() & 0xF1;
    uint8_t src = 0;
    uint8_t src2 = 0;
    uint8_t dst = 0;

    if (m_methsrc != 0U)
    {
        src_addr = GetByteAddr(m_methsrc, m_regsrc);
        if (m_RPLYrq)
        {
            return;
        }
        src = GetByte(src_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src = GetLReg(m_regsrc);
    }

    if (m_methdest != 0U)
    {
        dst_addr = GetByteAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        src2 = GetByte(dst_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src2 = GetLReg(m_regdest);
    }

    dst = src2 & (~src);

    if (m_methdest != 0U)
    {
        SetByte(dst_addr, dst);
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
    SetLPSW(new_psw);
    m_internalTick = MOVB_TIMING[m_methsrc][m_methdest];
}

void CProcessor::ExecuteBIS()  // BIS - bit set
{
    uint16_t src_addr, dst_addr = 0;
    uint8_t new_psw = GetLPSW() & 0xF1;
    uint16_t src = 0;
    uint16_t src2 = 0;
    uint16_t dst = 0;

    if (m_methsrc != 0U)
    {
        src_addr = GetWordAddr(m_methsrc, m_regsrc);
        if (m_RPLYrq)
        {
            return;
        }
        src = GetWord(src_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src = GetReg(m_regsrc);
    }

    if (m_methdest != 0U)
    {
        dst_addr = GetWordAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        src2 = GetWord(dst_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src2 = GetReg(m_regdest);
    }

    dst = src2 | src;

    if (m_methdest != 0U)
    {
        SetWord(dst_addr, dst);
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
    m_internalTick = MOV_TIMING[m_methsrc][m_methdest];
}

void CProcessor::ExecuteBISB()  // BISB - bit set on byte
{
    uint16_t src_addr, dst_addr = 0;
    uint8_t new_psw = GetLPSW() & 0xF1;
    uint8_t src = 0;
    uint8_t src2 = 0;
    uint8_t dst = 0;

    if (m_methsrc != 0U)
    {
        src_addr = GetByteAddr(m_methsrc, m_regsrc);
        if (m_RPLYrq)
        {
            return;
        }
        src = GetByte(src_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src = GetLReg(m_regsrc);
    }

    if (m_methdest != 0U)
    {
        dst_addr = GetByteAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        src2 = GetByte(dst_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src2 = GetLReg(m_regdest);
    }

    dst = src2 | src;

    if (m_methdest != 0U)
    {
        SetByte(dst_addr, dst);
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
    SetLPSW(new_psw);
    m_internalTick = MOVB_TIMING[m_methsrc][m_methdest];
}

void CProcessor::ExecuteADD()  // ADD
{
    uint16_t src_addr, dst_addr = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint16_t src, src2, dst;

    if (m_methsrc != 0U)
    {
        src_addr = GetWordAddr(m_methsrc, m_regsrc);
        if (m_RPLYrq)
        {
            return;
        }
        src = GetWord(src_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src = GetReg(m_regsrc);
    }

    if (m_methdest != 0U)
    {
        dst_addr = GetWordAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        src2 = GetWord(dst_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src2 = GetReg(m_regdest);
    }

    dst = src2 + src;

    if (m_methdest != 0U)
    {
        SetWord(dst_addr, dst);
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
    if (((~(src ^ src2) & (dst ^ src2)) & 0100000) != 0)
    {
        new_psw |= PSW_V;
    }
    if ((((src & src2) | ((src ^ src2) & ~dst)) & 0100000) != 0)
    {
        new_psw |= PSW_C;
    }
    SetLPSW(new_psw);
    m_internalTick = MOVB_TIMING[m_methsrc][m_methdest];
}

void CProcessor::ExecuteSUB()  // SUB
{
    uint16_t src_addr, dst_addr = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint16_t src, src2, dst;

    if (m_methsrc != 0U)
    {
        src_addr = GetWordAddr(m_methsrc, m_regsrc);
        if (m_RPLYrq)
        {
            return;
        }
        src = GetWord(src_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src = GetReg(m_regsrc);
    }

    if (m_methdest != 0U)
    {
        dst_addr = GetWordAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        src2 = GetWord(dst_addr);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        src2 = GetReg(m_regdest);
    }

    dst = src2 - src;

    if (m_methdest != 0U)
    {
        SetWord(dst_addr, dst);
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
    if ((((src ^ src2) & ~(dst ^ src)) & 0100000) != 0)
    {
        new_psw |= PSW_V;
    }
    if ((((src & ~src2) | (~(src ^ src2) & dst)) & 0100000) != 0)
    {
        new_psw |= PSW_C;
    }
    SetLPSW(new_psw);
    m_internalTick = MOVB_TIMING[m_methsrc][m_methdest];
}
