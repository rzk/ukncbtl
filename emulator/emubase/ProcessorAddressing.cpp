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
#include <cstdint>

uint16_t CProcessor::GetWordAddr (uint8_t meth, uint8_t reg)
{
    switch (meth)
    {
    case 1:   //(R)
        return GetReg(reg);
    case 2:   //(R)+
        {
            uint16_t addr = GetReg(reg);
            SetReg(reg, addr + 2);
            return addr;
        }
    case 3:  //@(R)+
        {
            uint16_t addr = GetReg(reg);
            SetReg(reg, addr + 2);
            return GetWord(addr);
        }
    case 4: //-(R)
        SetReg(reg, GetReg(reg) - 2);
        return GetReg(reg);
    case 5: //@-(R)
        {
            SetReg(reg, GetReg(reg) - 2);
            uint16_t addr = GetReg(reg);
            return GetWord(addr);
        }
    case 6: //d(R)
        {
            uint16_t addr = GetWord(GetPC());
            SetPC(GetPC() + 2);
            return GetReg(reg) + addr;
        }
    case 7: //@d(r)
        {
            uint16_t addr = GetWord(GetPC());
            SetPC(GetPC() + 2);
            addr = GetReg(reg) + addr;
            if (!m_RPLYrq)
            {
                return GetWord(addr);
            }
            return addr;
        }
    }
    return 0;
}

uint16_t CProcessor::GetByteAddr (uint8_t meth, uint8_t reg)
{
    uint16_t addr = 0;

    addr = 0;
    switch (meth)
    {
    case 1:
        addr = GetReg(reg);
        break;
    case 2:
        addr = GetReg(reg);
        SetReg(reg, addr + (reg < 6 ? 1 : 2));
        break;
    case 3:
        addr = GetReg(reg);
        SetReg(reg, addr + 2);
        addr = GetWord(addr);
        break;
    case 4:
        SetReg(reg, GetReg(reg) - (reg < 6 ? 1 : 2));
        addr = GetReg(reg);
        break;
    case 5:
        SetReg(reg, GetReg(reg) - 2);
        addr = GetReg(reg);
        addr = GetWord(addr);
        break;
    case 6: //d(R)
        addr = GetWord(GetPC());
        SetPC(GetPC() + 2);
        addr = GetReg(reg) + addr;
        break;
    case 7: //@d(r)
        addr = GetWord(GetPC());
        SetPC(GetPC() + 2);
        addr = GetReg(reg) + addr;
        if (!m_RPLYrq)
        {
            addr = GetWord(addr);
        }
        break;
    }

    return addr;
}
