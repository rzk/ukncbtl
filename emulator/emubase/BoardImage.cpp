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
#include "ImageSerialization.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <tuple>

namespace
{
// Snapshot v1.1 stores the board registers, two processor states and two
// memory-controller states in the first 512 bytes, after the file header.
// Bytes after the last memory controller and before ROM are reserved.
constexpr std::size_t boardStateOffset = 32;
constexpr std::size_t boardStateSize = 128;
constexpr std::size_t processorStateSize = 64;
constexpr std::size_t memoryStateSize = 64;
constexpr std::size_t cpuStateOffset = boardStateOffset + boardStateSize;
constexpr std::size_t ppuStateOffset = cpuStateOffset + processorStateSize;
constexpr std::size_t cpuMemoryOffset = ppuStateOffset + processorStateSize;
constexpr std::size_t ppuMemoryOffset = cpuMemoryOffset + memoryStateSize;
constexpr std::size_t romOffset = UKNCIMAGE_HEADER_SIZE;
constexpr std::size_t romSize = 32 * 1024;
constexpr std::size_t ramPlaneSize = 64 * 1024;
constexpr std::size_t ramOffset = romOffset + romSize;
constexpr std::size_t ramSize = 3 * ramPlaneSize;
static_assert(ppuMemoryOffset + memoryStateSize <= romOffset);
static_assert(ramOffset + ramSize == UKNCIMAGE_SIZE);
}

void CMotherboard::SaveToImage(std::span<uint8_t, UKNCIMAGE_SIZE> image)
{
    static_assert(std::tuple_size_v<SystemRom> == romSize);
    static_assert(std::tuple_size_v<RamPlane> == ramPlaneSize);
    static_assert(std::tuple_size_v<decltype(m_pRAM)> * ramPlaneSize == ramSize);

    image::Writer writer(image.subspan<boardStateOffset, boardStateSize>());
    timer_.SaveRegisters(writer);
    const auto WRITE_CHANNELS = [&writer](auto& channels) {
        for (const auto& channel : channels)
        {
            writer.byte(channel.data);
            writer.byte(channel.ready);
            writer.byte(channel.irq);
            writer.byte(channel.rdwr);
        }
    };
    WRITE_CHANNELS(m_chancputx);
    WRITE_CHANNELS(m_chancpurx);
    WRITE_CHANNELS(m_chanpputx);
    WRITE_CHANNELS(m_chanppurx);
    writer.byte(m_chan0disabled);
    writer.byte(m_irq_cpureset);
    writer.byte(0);
    keyboard_.Save(writer);
    writer.word(timer_.SoundMultiplier());
    for (auto value : freq_per)
    {
        writer.word(value);
    }
    for (auto value : freq_out)
    {
        writer.word(value);
    }
    for (auto value : freq_enable)
    {
        writer.word(value);
    }
    // CPU status
    m_pCPU->SaveToImage(image.subspan<cpuStateOffset, processorStateSize>());
    // PPU status
    m_pPPU->SaveToImage(image.subspan<ppuStateOffset, processorStateSize>());
    // CPU memory/IO controller status
    m_pFirstMemCtl->SaveToImage(image.subspan<cpuMemoryOffset, memoryStateSize>());
    // PPU memory/IO controller status
    m_pSecondMemCtl->SaveToImage(image.subspan<ppuMemoryOffset, memoryStateSize>());

    std::ranges::copy(*m_pROM, image.subspan<romOffset, romSize>().begin());
    std::span<uint8_t> ram_image = image.subspan<ramOffset, ramSize>();
    for (const auto& plane : m_pRAM)
    {
        std::ranges::copy(*plane, ram_image.begin());
        ram_image = ram_image.subspan(plane->size());
    }
}
void CMotherboard::LoadFromImage(std::span<const uint8_t, UKNCIMAGE_SIZE> image)
{
    image::Reader reader(image.subspan<boardStateOffset, boardStateSize>());
    timer_.LoadRegisters(reader);
    const auto READ_CHANNELS = [&reader](auto& channels) {
        for (auto& channel : channels)
        {
            channel.data = reader.byte();
            channel.ready = reader.byte();
            channel.irq = reader.byte();
            channel.rdwr = reader.byte();
        }
    };
    READ_CHANNELS(m_chancputx);
    READ_CHANNELS(m_chancpurx);
    READ_CHANNELS(m_chanpputx);
    READ_CHANNELS(m_chanppurx);
    m_chan0disabled = reader.byte();
    m_irq_cpureset = reader.byte();
    reader.skip(1);
    keyboard_.Load(reader);
    timer_.RestoreSoundMultiplier(reader.word());
    for (auto& value : freq_per)
    {
        value = reader.word();
    }
    for (auto& value : freq_out)
    {
        value = reader.word();
    }
    for (auto& value : freq_enable)
    {
        value = reader.word();
    }
    // CPU status
    m_pCPU->LoadFromImage(image.subspan<cpuStateOffset, processorStateSize>());
    // PPU status
    m_pPPU->LoadFromImage(image.subspan<ppuStateOffset, processorStateSize>());
    // CPU memory/IO controller status
    m_pFirstMemCtl->LoadFromImage(image.subspan<cpuMemoryOffset, memoryStateSize>());
    // PPU memory/IO controller status
    m_pSecondMemCtl->LoadFromImage(image.subspan<ppuMemoryOffset, memoryStateSize>());

    std::ranges::copy(image.subspan<romOffset, romSize>(), m_pROM->begin());
    std::span<const uint8_t> ram_image = image.subspan<ramOffset, ramSize>();
    for (auto& plane : m_pRAM)
    {
        std::ranges::copy(ram_image.first(plane->size()), plane->begin());
        ram_image = ram_image.subspan(plane->size());
    }
}
