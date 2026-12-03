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


void CMotherboard::SetTapeReadCallback(TAPEREADCALLBACK callback, int sampleRate)
{
    m_TapeReadContextCallback = nullptr;
    if ((callback != nullptr) && sampleRate > 0)
    {
        m_TapeWriteContextCallback = nullptr;
        m_TapeContext = nullptr;
    }
    m_tapeSamplePhase = 0;
    if (callback == nullptr || sampleRate <= 0)  // Reset callback
    {
        m_TapeReadCallback = nullptr;
        m_nTapeSampleRate = 0;
    }
    else
    {
        m_TapeReadCallback = callback;
        m_nTapeSampleRate = sampleRate;
        m_TapeWriteCallback = nullptr;
    }
}

void CMotherboard::SetTapeWriteCallback(TAPEWRITECALLBACK callback, int sampleRate)
{
    m_TapeWriteContextCallback = nullptr;
    if ((callback != nullptr) && sampleRate > 0)
    {
        m_TapeReadContextCallback = nullptr;
        m_TapeContext = nullptr;
    }
    m_tapeSamplePhase = 0;
    if (callback == nullptr || sampleRate <= 0)  // Reset callback
    {
        m_TapeWriteCallback = nullptr;
        m_nTapeSampleRate = 0;
    }
    else
    {
        m_TapeWriteCallback = callback;
        m_nTapeSampleRate = sampleRate;
        m_TapeReadCallback = nullptr;
    }
}

void CMotherboard::SetTapeReadCallbackWithContext(TAPEREADCONTEXTCALLBACK callback, void* context, int sampleRate)
{
    SetTapeReadCallback(nullptr, 0);
    if ((callback != nullptr) && sampleRate > 0)
    {
        m_TapeWriteCallback = nullptr;
        m_TapeWriteContextCallback = nullptr;
        m_TapeReadContextCallback = callback;
        m_TapeContext = context;
        m_nTapeSampleRate = sampleRate;
    }
}

void CMotherboard::SetTapeWriteCallbackWithContext(TAPEWRITECONTEXTCALLBACK callback, void* context, int sampleRate)
{
    SetTapeWriteCallback(nullptr, 0);
    if ((callback != nullptr) && sampleRate > 0)
    {
        m_TapeReadCallback = nullptr;
        m_TapeReadContextCallback = nullptr;
        m_TapeWriteContextCallback = callback;
        m_TapeContext = context;
        m_nTapeSampleRate = sampleRate;
    }
}
