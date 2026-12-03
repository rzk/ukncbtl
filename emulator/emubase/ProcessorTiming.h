/*  This file is part of UKNCBTL.
    UKNCBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    UKNCBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
UKNCBTL. If not, see <http://www.gnu.org/licenses/>. */

#ifndef UKNCBTL_EMULATOR_EMUBASE_PROCESSORTIMING_H_INCLUDED
#define UKNCBTL_EMULATOR_EMUBASE_PROCESSORTIMING_H_INCLUDED

#include <array>
#include <cstdint>

namespace processor_timing
{
inline constexpr std::array<std::array<uint16_t, 8>, 8> MOV_TIMING =
{{
    {0x000B, 0x0022, 0x0022, 0x0033, 0x0022, 0x0037, 0x0033, 0x0043},
    {0x0020, 0x0031, 0x0037, 0x0043, 0x003B, 0x0047, 0x0043, 0x0054},
    {0x0020, 0x0037, 0x0037, 0x0043, 0x003B, 0x0047, 0x0043, 0x0053},
    {0x0025, 0x0043, 0x0043, 0x004F, 0x0047, 0x0054, 0x004F, 0x0060},
    {0x0020, 0x0037, 0x0037, 0x0043, 0x003B, 0x0047, 0x0043, 0x0053},
    {0x0025, 0x0043, 0x0043, 0x004F, 0x0047, 0x0054, 0x004F, 0x0060},
    {0x0029, 0x0039, 0x003F, 0x004C, 0x003F, 0x004C, 0x004B, 0x005C},
    {0x0035, 0x0045, 0x004C, 0x0057, 0x004C, 0x0057, 0x0057, 0x0068}
}};

inline constexpr std::array<uint16_t, 8> CLR_TIMING =
{
    0x000B, 0x001C, 0x0023, 0x002F, 0x0023, 0x002F, 0x002F, 0x003F
};

// The current CLRB handler uses CLR_TIMING.
[[maybe_unused]] inline constexpr std::array<uint16_t, 8> CLRB_TIMING =
{
    0x000B, 0x0021, 0x0027, 0x0033, 0x0027, 0x0033, 0x0037, 0x0043
};

inline constexpr uint16_t EMT_TIMING = 0x009C;
}

#endif // UKNCBTL_EMULATOR_EMUBASE_PROCESSORTIMING_H_INCLUDED
