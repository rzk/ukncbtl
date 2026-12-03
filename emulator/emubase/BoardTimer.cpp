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

#include "ImageSerialization.h"
#include "Processor.h"
#include <cstdint>


void BoardTimer::Reset()
{
    value_ = reload_ = flags_ = divider_ = 0;
}

bool BoardTimer::Tick()
{
    if ((flags_ & 1) == 0 || (flags_ & 040) != 0)
    {
        return false;
    }

    const auto PERIOD = 1U << ((flags_ >> 1) & 3);
    ++divider_;
    if (PERIOD != 1 && divider_ < PERIOD)
    {
        return false;
    }
    divider_ = 0;

    value_ = (value_ - 1) & 07777;
    if (value_ != 0)
    {
        return false;
    }
    if ((flags_ & 0200) != 0)
    {
        flags_ |= 010; // A previous expiration is still pending.
    }
    flags_ |= 0200;
    value_ = reload_ & 07777;
    return (flags_ & 0100) != 0;
}

uint16_t BoardTimer::ReadValue()  // Returns current timer value
{
    if ((flags_ & 0240) == 0)
    {
        return value_;
    }

    flags_ &= ~0240;  // Clear flags
    uint16_t res = value_;
    value_ = reload_ & 07777; // Reload it
    return res;
}
uint16_t BoardTimer::ReadStatus() // Returns timer state
{
    uint16_t res = flags_;
    flags_ &= ~010;  // Clear overflow
    return res;
}

void BoardTimer::SetReload(uint16_t val)  // Sets timer reload value
{
    reload_ = val & 07777;
    if ((flags_ & 1) == 0)
    {
        value_ = reload_;
    }
}

void BoardTimer::SetStatus(uint16_t val) // Sets timer state
{
    // 753   200 40 10
    if (((val & 1) != 0) && ((flags_ & 1) == 0))
    {
        value_ = reload_ & 07777;
    }

    flags_ &= 0250;  // Clear everything but bits 7,5,3
    flags_ |= (val & (~0250));  // Preserve bits 753

    soundMultiplier_ = 8U >> ((flags_ >> 1) & 3);
}

void BoardTimer::SaveRegisters(image::Writer& writer) const
{
    writer.word(value_);
    writer.word(reload_);
    writer.word(flags_);
    writer.word(divider_);
}

void BoardTimer::LoadRegisters(image::Reader& reader)
{
    value_ = reader.word();
    reload_ = reader.word();
    flags_ = reader.word();
    divider_ = reader.word();
}

void CMotherboard::TimerTick()
{
    if (timer_.Tick())
    {
        m_pPPU->InterruptVIRQ(2, 0304);
    }
}

uint16_t CMotherboard::GetTimerValue() { return timer_.ReadValue(); }
uint16_t CMotherboard::GetTimerReload() { return timer_.Reload(); }
uint16_t CMotherboard::GetTimerState() { return timer_.ReadStatus(); }
void CMotherboard::SetTimerReload(uint16_t value) { timer_.SetReload(value); }
void CMotherboard::SetTimerState(uint16_t value) { timer_.SetStatus(value); }
