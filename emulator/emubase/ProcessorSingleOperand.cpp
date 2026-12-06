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
#include <concepts>
#include <cstdint>
#include <limits>
#include <utility>

using namespace processor_timing;

namespace
{
enum class Adjustment { increment, decrement };

template<std::unsigned_integral T>
constexpr std::pair<T, uint8_t> AdjustByOne(T value, uint8_t psw, Adjustment adjustment)
{
    constexpr auto sign_bit = (std::numeric_limits<T>::max() / 2) + 1;
    const bool increment = adjustment == Adjustment::increment;
    const auto result = static_cast<T>(increment ? value + 1 : value - 1);
    uint8_t flags = psw & 0xF1;
    if ((result & sign_bit) != 0)
    {
        flags |= PSW_N;
    }
    if (result == 0)
    {
        flags |= PSW_Z;
    }
    if (result == (increment ? sign_bit : sign_bit - 1))
    {
        flags |= PSW_V;
    }
    return {result, flags};
}

constexpr std::array<uint16_t, 8> TST_TIMING =
{
    0x000B, 0x0018, 0x0019, 0x0025, 0x0019, 0x0025, 0x0031, 0x003D
};

constexpr std::array<uint16_t, 8> MTPS_TIMING =
{
    0x0018, 0x0029, 0x0029, 0x0035, 0x0029, 0x0035, 0x0041, 0x004D
};
}

void CProcessor::ExecuteSWAB ()
{
    uint16_t ea = 0;
    uint16_t dst = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;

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

    dst = ((dst >> 8) & 0377) | (dst << 8);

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

    if ((dst & 0200) != 0)
    {
        new_psw |= PSW_N;
    }
    if (static_cast<uint8_t>(dst & 0xff) == 0)
    {
        new_psw |= PSW_Z;
    }
    SetLPSW(new_psw);
    m_internalTick = MOV_TIMING[m_methdest][m_methdest];
}

void CProcessor::ExecuteCLR ()  // CLR
{
    uint16_t dst_addr = 0;

    if (m_methdest != 0U)
    {
        dst_addr = GetWordAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        SetWord(dst_addr, 0);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        SetReg(m_regdest, 0);
    }

    SetLPSW((GetLPSW() & 0xF0) | PSW_Z);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteCLRB ()  // CLRB
{
    uint16_t dst_addr = 0;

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
        SetByte(dst_addr, 0);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        SetLReg(m_regdest, 0);
    }

    SetLPSW((GetLPSW() & 0xF0) | PSW_Z);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteCOM()  // COM
{
    uint16_t ea = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint16_t dst = 0;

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

    dst = ~dst;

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
    new_psw |= PSW_C;
    SetLPSW(new_psw);
    m_internalTick = CLR_TIMING[m_methdest];
}
void CProcessor::ExecuteCOMB()  // COM
{
    uint16_t ea = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint8_t dst = 0;

    if (m_methdest != 0U)
    {
        ea = GetByteAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        dst = GetByte(ea);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        dst = GetLReg(m_regdest);
    }

    dst = ~dst;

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
    new_psw |= PSW_C;
    SetLPSW(new_psw);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteINC()  // INC - Increment
{
    uint16_t ea = 0;
    const auto original_flags = GetLPSW();
    uint16_t dst = 0;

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

    const auto [result, flags] = AdjustByOne(dst, original_flags, Adjustment::increment);

    if (m_methdest != 0U)
    {
        SetWord(ea, result);
    }
    else
    {
        SetReg(m_regdest, result);
    }
    if (m_RPLYrq)
    {
        return;
    }

    SetLPSW(flags);
    m_internalTick = CLR_TIMING[m_methdest];
}
void CProcessor::ExecuteINCB()  // INCB - Increment
{
    uint16_t ea = 0;
    const auto original_flags = GetLPSW();
    uint8_t dst = 0;

    if (m_methdest != 0U)
    {
        ea = GetByteAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        dst = GetByte(ea);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        dst = GetLReg(m_regdest);
    }

    const auto [result, flags] = AdjustByOne(dst, original_flags, Adjustment::increment);

    if (m_methdest != 0U)
    {
        SetByte(ea, result);
    }
    else
    {
        SetLReg(m_regdest, result);
    }
    if (m_RPLYrq)
    {
        return;
    }

    SetLPSW(flags);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteDEC()  // DEC - Decrement
{
    uint16_t ea = 0;
    const auto original_flags = GetLPSW();
    uint16_t dst = 0;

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

    const auto [result, flags] = AdjustByOne(dst, original_flags, Adjustment::decrement);

    if (m_methdest != 0U)
    {
        SetWord(ea, result);
    }
    else
    {
        SetReg(m_regdest, result);
    }
    if (m_RPLYrq)
    {
        return;
    }

    SetLPSW(flags);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteDECB ()  // DECB - Decrement
{
    uint16_t ea = 0;
    const auto original_flags = GetLPSW();
    uint8_t dst = 0;

    if (m_methdest != 0U)
    {
        ea = GetByteAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        dst = GetByte(ea);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        dst = GetLReg(m_regdest);
    }

    const auto [result, flags] = AdjustByOne(dst, original_flags, Adjustment::decrement);

    if (m_methdest != 0U)
    {
        SetByte(ea, result);
    }
    else
    {
        SetLReg(m_regdest, result);
    }
    if (m_RPLYrq)
    {
        return;
    }

    SetLPSW(flags);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteNEG()
{
    uint16_t ea = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint16_t dst = 0;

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

    dst = 0 - dst;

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
    if (dst == 0100000)
    {
        new_psw |= PSW_V;
    }
    if (dst != 0)
    {
        new_psw |= PSW_C;
    }
    SetLPSW(new_psw);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteNEGB ()
{
    uint16_t ea = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint8_t dst = 0;

    if (m_methdest != 0U)
    {
        ea = GetByteAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        dst = GetByte(ea);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        dst = GetLReg(m_regdest);
    }

    dst = 0 - dst ;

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
    if (dst == 0200)
    {
        new_psw |= PSW_V;
    }
    if (dst != 0)
    {
        new_psw |= PSW_C;
    }
    SetLPSW(new_psw);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteADC()
{
    uint16_t ea = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint16_t dst = 0;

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

    dst = dst + ((GetC() != 0U) ? 1 : 0);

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
    if ((dst == 0100000) && (GetC() != 0U))
    {
        new_psw |= PSW_V;
    }
    if ((dst == 0) && (GetC() != 0U))
    {
        new_psw |= PSW_C;
    }
    SetLPSW(new_psw);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteADCB()  // ADCB
{
    uint16_t ea = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint8_t dst = 0;

    if (m_methdest != 0U)
    {
        ea = GetByteAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        dst = GetByte(ea);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        dst = GetLReg(m_regdest);
    }

    dst = dst + ((GetC() != 0U) ? 1 : 0);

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
    if ((dst == 0200) && (GetC() != 0U))
    {
        new_psw |= PSW_V;
    }
    if ((dst == 0) && (GetC() != 0U))
    {
        new_psw |= PSW_C;
    }
    SetLPSW(new_psw);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteSBC()
{
    uint16_t ea = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint16_t dst = 0;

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

    dst = dst - ((GetC() != 0U) ? 1 : 0);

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
    if ((dst == 077777) && (GetC() != 0U))
    {
        new_psw |= PSW_V;
    }
    if ((dst == 0177777) && (GetC() != 0U))
    {
        new_psw |= PSW_C;
    }
    SetLPSW(new_psw);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteSBCB()
{
    uint16_t ea = 0;
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint8_t dst = 0;

    if (m_methdest != 0U)
    {
        ea = GetByteAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        dst = GetByte(ea);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        dst = GetLReg(m_regdest);
    }

    dst = dst - ((GetC() != 0U) ? 1 : 0);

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
    if ((dst == 0177) && (GetC() != 0U))
    {
        new_psw |= PSW_V;
    }
    if ((dst == 0377) && (GetC() != 0U))
    {
        new_psw |= PSW_C;
    }
    SetLPSW(new_psw);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteTST()  // TST
{
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint16_t dst = 0;

    if (m_methdest != 0U)
    {
        uint16_t ea = GetWordAddr(m_methdest, m_regdest);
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

    if ((dst & 0100000) != 0)
    {
        new_psw |= PSW_N;
    }
    if (dst == 0)
    {
        new_psw |= PSW_Z;
    }
    SetLPSW(new_psw);
    m_internalTick = TST_TIMING[m_methdest];
}

void CProcessor::ExecuteTSTB()  // TSTB
{
    uint8_t new_psw = GetLPSW() & 0xF0;
    uint8_t dst = 0;

    if (m_methdest != 0U)
    {
        uint16_t ea = GetByteAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        dst = GetByte(ea);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        dst = GetLReg(m_regdest);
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
    m_internalTick = TST_TIMING[m_methdest];
}

void CProcessor::ExecuteSXT()  // SXT - sign-extend
{
    uint8_t new_psw = GetLPSW() & 0xF9;
    if (m_methdest != 0U)
    {
        uint16_t ea = GetWordAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        SetWord(ea, (GetN() != 0U) ? 0177777 : 0);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        SetReg(m_regdest, (GetN() != 0U) ? 0177777 : 0); //sign extend
    }

    if (GetN() == 0U)
    {
        new_psw |= PSW_Z;
    }
    SetLPSW(new_psw);
    m_internalTick = CLR_TIMING[m_methdest];
}

void CProcessor::ExecuteMTPS()  // MTPS - move to PS
{
    uint8_t dst = 0;
    if (m_methdest != 0U)
    {
        uint16_t ea = GetByteAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        dst = GetByte(ea);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        dst = GetLReg(m_regdest);
    }

    SetLPSW((GetLPSW() & 0x10) | (dst & 0xEF));
    SetPC(GetPC());
    m_internalTick = MTPS_TIMING[m_methdest];
}

void CProcessor::ExecuteMFPS()  // MFPS - move from PS
{
    uint8_t psw = GetLPSW();
    uint8_t new_psw = psw & 0xF1;

    if (m_methdest != 0U)
    {
        uint16_t ea = GetByteAddr(m_methdest, m_regdest);
        if (m_RPLYrq)
        {
            return;
        }
        GetByte(ea);
        if (m_RPLYrq)
        {
            return;
        }
        SetByte(ea, psw);
        if (m_RPLYrq)
        {
            return;
        }
    }
    else
    {
        SetReg(m_regdest, static_cast<uint16_t>(static_cast<int8_t>(psw))); // Sign extend.
    }

    if ((psw & 0200) != 0)
    {
        new_psw |= PSW_N;
    }
    if (psw == 0)
    {
        new_psw |= PSW_Z;
    }
    SetLPSW(new_psw);
    m_internalTick = CLR_TIMING[m_methdest];
}
