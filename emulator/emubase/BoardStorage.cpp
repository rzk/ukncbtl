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

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <utility>

void CMotherboard::SetTrace(uint32_t dwTrace)
{
    m_dwTrace = dwTrace;
    if (m_pFloppyCtl != nullptr)
    {
        m_pFloppyCtl->SetTrace((dwTrace & TRACE_FLOPPY) != 0);
    }
}

void CMotherboard::SetFloppyTraceCallback(FLOPPYTRACECALLBACK callback, void* context)
{
    if (m_pFloppyCtl)
    {
        m_pFloppyCtl->SetTraceCallback(callback, context);
    }
}

bool CMotherboard::FlushFloppyImage() { return m_pFloppyCtl->Flush(); }
void CMotherboard::DrainFloppyReadAhead() { m_pFloppyCtl->DrainReadAhead(); }
std::optional<FloppyFailure> CMotherboard::TakeFloppyFailure() { return m_pFloppyCtl->TakeFailure(); }

bool CMotherboard::IsFloppyImageAttached(int slot) const
{
    assert(slot >= 0 && slot < 4);
    return m_pFloppyCtl->IsAttached(slot);
}

bool CMotherboard::IsFloppyReadOnly(int slot) const
{
    assert(slot >= 0 && slot < 4);
    return m_pFloppyCtl->IsReadOnly(slot);
}

bool CMotherboard::IsFloppyEngineOn() const
{
    return m_pFloppyCtl->IsEngineOn();
}

bool CMotherboard::AttachFloppyImage(int slot, const std::filesystem::path& path, bool readOnly)
{
    assert(slot >= 0 && slot < 4);
    return m_pFloppyCtl->AttachImage(slot, path, readOnly);
}

bool CMotherboard::AttachPreparedFloppy(int slot, PreparedFloppyImage image)
{
    return m_pFloppyCtl->AttachPreparedImage(slot, std::move(image));
}

void CMotherboard::DetachFloppyImage(int slot)
{
    assert(slot >= 0 && slot < 4);
    m_pFloppyCtl->DetachImage(slot);
}

void CMotherboard::ResetFloppy()
{
    m_pFloppyCtl->Reset();
}

uint16_t CMotherboard::GetFloppyState()
{
    return m_pFloppyCtl->GetState();
}
uint16_t CMotherboard::GetFloppyData()
{
    return m_pFloppyCtl->GetData();
}
void CMotherboard::SetFloppyState(uint16_t val)
{
    m_pFloppyCtl->SetCommand(val);
}
void CMotherboard::SetFloppyData(uint16_t val)
{
    m_pFloppyCtl->WriteData(val);
}

bool CMotherboard::IsHardImageAttached(int slot) const
{
    assert(slot >= 1 && slot <= 2);
    return (m_pHardDrives[slot - 1] != nullptr);
}

bool CMotherboard::IsHardImageReadOnly(int slot) const
{
    assert(slot >= 1 && slot <= 2);
    CHardDrive* p_hard_drive = m_pHardDrives[slot - 1].get();
    if (p_hard_drive == nullptr)
    {
        return false;
    }
    return p_hard_drive->IsReadOnly();
}

std::optional<HardDiskFailure> CMotherboard::TakeHardDiskFailure()
{
    for (std::size_t index = 0; index < m_pHardDrives.size(); ++index)
    {
        auto& failure = m_hardFailures[index];
        if (!failure && m_pHardDrives[index])
        {
            failure = m_pHardDrives[index]->TakeHostFailure();
        }
        if (failure)
        {
            const auto ERROR = *failure;
            failure.reset();
            return HardDiskFailure{.error = ERROR, .slot = static_cast<int>(index)};
        }
    }
    return std::nullopt;
}

bool CMotherboard::AttachHardImage(int slot, const std::filesystem::path& path, bool readOnly)
{
    assert(slot >= 1 && slot <= 2);

    auto drive = std::make_unique<CHardDrive>();
    if (!drive->AttachImage(path, readOnly))
    {
        return false;
    }

    InstallHardDrive(slot, std::move(drive));
    return true;
}

void CMotherboard::InstallHardDrive(int slot, std::unique_ptr<CHardDrive> drive)
{
    assert(slot >= 1 && slot <= 2 && drive);
    drive->Reset();
    const auto INDEX = static_cast<std::size_t>(slot - 1);
    if (m_pHardDrives[INDEX] && !m_hardFailures[INDEX])
    {
        m_hardFailures[INDEX] = m_pHardDrives[INDEX]->TakeHostFailure();
    }
    m_pHardDrives[slot - 1] = std::move(drive);
    m_pSecondMemCtl->UpdateMemoryMap();
}
void CMotherboard::DetachHardImage(int slot)
{
    assert(slot >= 1 && slot <= 2);
    const auto INDEX = static_cast<std::size_t>(slot - 1);
    if (m_pHardDrives[INDEX] && !m_hardFailures[INDEX])
    {
        m_hardFailures[INDEX] = m_pHardDrives[INDEX]->TakeHostFailure();
    }
    m_pHardDrives[slot - 1].reset();
}

uint16_t CMotherboard::GetHardPortWord(int slot, uint16_t port)
{
    assert(slot >= 1 && slot <= 2);

    if (m_pHardDrives[slot - 1] == nullptr)
    {
        return 0;
    }
    port = static_cast<uint16_t>(~(port >> 1) & 7) | 0x1f0;
    uint16_t data = m_pHardDrives[slot - 1]->ReadPort(port);
    return ~data;  // QBUS inverts the bits
}
void CMotherboard::SetHardPortWord(int slot, uint16_t port, uint16_t data)
{
    assert(slot >= 1 && slot <= 2);

    if (m_pHardDrives[slot - 1] == nullptr)
    {
        return;
    }
    port = static_cast<uint16_t>(~(port >> 1) & 7) | 0x1f0;
    data = ~data;  // QBUS inverts the bits
    m_pHardDrives[slot - 1]->WritePort(port, data);
}
