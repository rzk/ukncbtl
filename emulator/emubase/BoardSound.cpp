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
#include <array>
#include <cstdint>


void CMotherboard::SetSoundAYReg(int chip, uint8_t reg)
{
    if (chip >= 0 && chip < 3)
    {
        m_nSoundAYReg[chip] = reg;
    }
}

void CMotherboard::SetSoundAYVal(int chip, uint8_t val)
{
    if (m_okSoundAY && chip >= 0 && chip < 3)
    {
        m_pSoundAY[chip]->SetReg(m_nSoundAYReg[chip], val);
    }
}

void CMotherboard::DoSound()
{
    freq_out[0] = (timer_.Value() >> 3) & 1; //8000
    if (timer_.SoundMultiplier() >= 4)
    {
        freq_out[0] = 0;
    }

    freq_out[1] = (timer_.Value() >> 6) & 1; //1000
    freq_out[2] = (timer_.Value() >> 7) & 1; //500
    freq_out[3] = (timer_.Value() >> 8) & 1; //250
    freq_out[4] = (timer_.Value() >> 10) & 1; //60

    const bool GLOBAL = freq_enable[5] != 0 &&
                        ((freq_out[0] & freq_enable[0]) == 0) && ((freq_out[1] & freq_enable[1]) == 0) &&
                        ((freq_out[2] & freq_enable[2]) == 0) && ((freq_out[3] & freq_enable[3]) == 0) && ((freq_out[4] & freq_enable[4]) == 0);

    if (m_SoundPrevValue == 0 && static_cast<int>(GLOBAL) != 0)
    {
        m_SoundChanges++;
    }
    m_SoundPrevValue = static_cast<int>(GLOBAL);

    uint16_t value = GLOBAL ? 0x7fff : 0;
    if (m_okSoundAY)
    {
        std::array<uint8_t, 2> bufferay{};
        uint8_t valueay = 0;
        m_pSoundAY[0]->Callback(bufferay);
        valueay |= bufferay[1];
        m_pSoundAY[1]->Callback(bufferay);
        valueay |= bufferay[1];
        m_pSoundAY[2]->Callback(bufferay);
        valueay |= bufferay[1];
        value ^= valueay << 7;
    }

    if (m_okSoundCovox)
    {
        // Get byte from printer port output register, inverted, and merge it with the channel data
        uint8_t valuecovox = m_pSecondMemCtl->ParallelOutputByte() ^ 0xff;
        value ^= valuecovox << 7;
    }

    if (m_SoundGenCallback != nullptr)
    {
        (*m_SoundGenCallback)(value, value);
    }
    else if (m_SoundGenContextCallback != nullptr)
    {
        m_SoundGenContextCallback(m_SoundGenContext, value, value);
    }
}

void CMotherboard::SetSound(uint16_t val)
{
    if ((val & (1 << 7)) != 0)
    {
        freq_enable[5] = 1;
    }
    else
    {
        freq_enable[5] = 0;
    }
//12 11 10 9 8

if ((val & (1 << 12)) != 0)
{
    freq_enable[0] = 1;
}
else
{
    freq_enable[0] = 0;
}

if ((val & (1 << 11)) != 0)
{
    freq_enable[1] = 1;
}
else
{
    freq_enable[1] = 0;
}

if ((val & (1 << 10)) != 0)
{
    freq_enable[2] = 1;
}
else
{
    freq_enable[2] = 0;
}

if ((val & (1 << 9)) != 0)
{
    freq_enable[3] = 1;
}
else
{
    freq_enable[3] = 0;
}

if ((val & (1 << 8)) != 0)
{
    freq_enable[4] = 1;
}
else
{
    freq_enable[4] = 0;
}
}

void CMotherboard::SetSoundGenCallback(SOUNDGENCALLBACK callback)
{
    m_SoundGenCallback = callback;
    m_SoundGenContextCallback = nullptr;
    m_SoundGenContext = nullptr;
}

void CMotherboard::SetSoundGenCallbackWithContext(SOUNDGENCONTEXTCALLBACK callback, void* context)
{
    m_SoundGenCallback = nullptr;
    m_SoundGenContextCallback = callback;
    m_SoundGenContext = (callback != nullptr) ? context : nullptr;
}
