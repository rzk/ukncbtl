/*  This file is part of UKNCBTL.
    UKNCBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    UKNCBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
UKNCBTL. If not, see <http://www.gnu.org/licenses/>. */

#ifndef UKNCBTL_EMULATOR_EMUBASE_MEMORYWORD_H_INCLUDED
#define UKNCBTL_EMULATOR_EMUBASE_MEMORYWORD_H_INCLUDED

#include <cstdint>

namespace memory
{
constexpr uint16_t MakeWord(uint8_t low, uint8_t high)
{
    return static_cast<uint16_t>(low | (static_cast<uint16_t>(high) << 8));
}
}

#endif // UKNCBTL_EMULATOR_EMUBASE_MEMORYWORD_H_INCLUDED
