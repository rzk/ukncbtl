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

// Emulator image format:
//  Offset Size
//     0    32 bytes  - Header
//    32   128 bytes  - Board status
//   160    64 bytes  - CPU status
//   224    64 bytes  - PPU status
//   288    64 bytes  - CPU memory/IO
//   352    64 bytes  - PPU memory/IO
//   416    96 bytes  - reserved
//   512    --        - end of the header
//   512   32 Kbytes  - ROM image
//         64 Kbytes * 3  - RAM planes 0, 1, 2
//TODO: 256 bytes * 2 - Cartridge 1..2 path
//TODO: 256 bytes * 4 - Floppy 1..4 path
//TODO: 256 bytes * 2 - Hard 1..2 path
//TODO: Floppy drive state
//TODO: Hard drive state

void CMotherboard::SaveToImage(std::span<uint8_t, UKNCIMAGE_SIZE> image)
{
    image::Writer writer(image.subspan<32, 128>());
    writer.word(m_timer);
    writer.word(m_timerreload);
    writer.word(m_timerflags);
    writer.word(m_timerdivider);
    const auto writeChannels = [&writer](auto& channels) {
        for (const auto& channel : channels)
        {
            writer.byte(channel.data);
            writer.byte(channel.ready);
            writer.byte(channel.irq);
            writer.byte(channel.rdwr);
        }
    };
    writeChannels(m_chancputx);
    writeChannels(m_chancpurx);
    writeChannels(m_chanpputx);
    writeChannels(m_chanppurx);
    writer.byte(m_chan0disabled);
    writer.byte(m_irq_cpureset);
    writer.byte(0);
    writer.byte(m_scanned_key);
    for (const auto& row : m_kbd_matrix)
    {
        writer.byte(row.processed);
        writer.byte(row.row_Y);
    }
    writer.word(m_multiply);
    for (auto value : freq_per) writer.word(value);
    for (auto value : freq_out) writer.word(value);
    for (auto value : freq_enable) writer.word(value);
    // CPU status
    m_pCPU->SaveToImage(image.subspan<160, 64>());
    // PPU status
    m_pPPU->SaveToImage(image.subspan<224, 64>());
    // CPU memory/IO controller status
    m_pFirstMemCtl->SaveToImage(image.subspan<288, 64>());
    // PPU memory/IO controller status
    m_pSecondMemCtl->SaveToImage(image.subspan<352, 64>());

    constexpr auto romSize = std::tuple_size_v<SystemRom>;
    std::ranges::copy(*m_pROM, image.subspan<UKNCIMAGE_HEADER_SIZE, romSize>().begin());
    std::span<uint8_t> ramImage = image.subspan<UKNCIMAGE_HEADER_SIZE + romSize>();
    for (const auto& plane : m_pRAM)
    {
        std::ranges::copy(*plane, ramImage.begin());
        ramImage = ramImage.subspan(plane->size());
    }
}
void CMotherboard::LoadFromImage(std::span<const uint8_t, UKNCIMAGE_SIZE> image)
{
    image::Reader reader(image.subspan<32, 128>());
    m_timer = reader.word();
    m_timerreload = reader.word();
    m_timerflags = reader.word();
    m_timerdivider = reader.word();
    const auto readChannels = [&reader](auto& channels) {
        for (auto& channel : channels)
        {
            channel.data = reader.byte();
            channel.ready = reader.byte();
            channel.irq = reader.byte();
            channel.rdwr = reader.byte();
        }
    };
    readChannels(m_chancputx);
    readChannels(m_chancpurx);
    readChannels(m_chanpputx);
    readChannels(m_chanppurx);
    m_chan0disabled = reader.byte();
    m_irq_cpureset = reader.byte();
    reader.skip(1);
    m_scanned_key = reader.byte();
    for (auto& row : m_kbd_matrix)
    {
        row.processed = reader.byte();
        row.row_Y = reader.byte();
    }
    m_multiply = reader.word();
    for (auto& value : freq_per) value = reader.word();
    for (auto& value : freq_out) value = reader.word();
    for (auto& value : freq_enable) value = reader.word();
    // CPU status
    m_pCPU->LoadFromImage(image.subspan<160, 64>());
    // PPU status
    m_pPPU->LoadFromImage(image.subspan<224, 64>());
    // CPU memory/IO controller status
    m_pFirstMemCtl->LoadFromImage(image.subspan<288, 64>());
    // PPU memory/IO controller status
    m_pSecondMemCtl->LoadFromImage(image.subspan<352, 64>());

    constexpr auto romSize = std::tuple_size_v<SystemRom>;
    std::ranges::copy(image.subspan<UKNCIMAGE_HEADER_SIZE, romSize>(), m_pROM->begin());
    std::span<const uint8_t> ramImage = image.subspan<UKNCIMAGE_HEADER_SIZE + romSize>();
    for (auto& plane : m_pRAM)
    {
        std::ranges::copy(ramImage.first(plane->size()), plane->begin());
        ramImage = ramImage.subspan(plane->size());
    }
}
