/*  This file is part of UKNCBTL.
    UKNCBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    UKNCBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
UKNCBTL. If not, see <http://www.gnu.org/licenses/>. */

/// \file Hard.cpp
/// \brief Hard disk drive emulation.
/// \details See defines in header file Emubase.h

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <system_error>
#include <string_view>
#include <utility>
#include "Emubase.h"
#include "FrameWorker.h"
#include "util/LittleEndian.h"
#include "util/Profiler.h"
#include <array>
#include <chrono>
#include <exception>
#include <expected>
#include <ios>
#include <memory>
#include <span>
#ifdef UKNCBTL_HARD_PREFETCH_TEST_HOOKS
#include "HardDiskTestHooks.h"
#include <atomic>
namespace
{
std::atomic<const hard_disk_testing::ReadObserver*> readObserver{nullptr};
}
void hard_disk_testing::ObserveReadAhead(const ReadObserver* observer)
{
    readObserver.store(observer);
}
#endif


//////////////////////////////////////////////////////////////////////
// Constants

static constexpr auto TIME_PER_SECTOR = IDE_DISK_SECTOR_SIZE / 2;

static constexpr auto IDE_PORT_DATA = 0x1f0;
static constexpr auto IDE_PORT_ERROR = 0x1f1;
static constexpr auto IDE_PORT_SECTOR_COUNT = 0x1f2;
static constexpr auto IDE_PORT_SECTOR_NUMBER = 0x1f3;
static constexpr auto IDE_PORT_CYLINDER_LSB = 0x1f4;
static constexpr auto IDE_PORT_CYLINDER_MSB = 0x1f5;
static constexpr auto IDE_PORT_HEAD_NUMBER = 0x1f6;
static constexpr auto IDE_PORT_STATUS_COMMAND = 0x1f7;

static constexpr auto IDE_STATUS_ERROR = 0x01;
static constexpr auto IDE_STATUS_BUFFER_READY = 0x08;
static constexpr auto IDE_STATUS_SEEK_COMPLETE = 0x10;
static constexpr auto IDE_STATUS_DRIVE_READY = 0x40;
static constexpr auto IDE_STATUS_BUSY = 0x80;

static constexpr auto IDE_COMMAND_READ_MULTIPLE = 0x20;
static constexpr auto IDE_COMMAND_READ_MULTIPLE1 = 0x21;
static constexpr auto IDE_COMMAND_SET_CONFIG = 0x91;
static constexpr auto IDE_COMMAND_WRITE_MULTIPLE = 0x30;
static constexpr auto IDE_COMMAND_WRITE_MULTIPLE1 = 0x31;
static constexpr auto IDE_COMMAND_IDENTIFY = 0xec;

static constexpr auto IDE_ERROR_NONE = 0x00;
static constexpr auto IDE_ERROR_BAD_SECTOR = 0x80;


//////////////////////////////////////////////////////////////////////

// Inverts 512 bytes in the buffer
static void InvertBuffer(std::span<uint8_t, IDE_DISK_SECTOR_SIZE> buffer)
{
    for (auto& byte : buffer)
    {
        byte = static_cast<uint8_t>(~byte);
    }
}

namespace
{
bool ReadFileSector(std::fstream& stream, long offset, std::span<uint8_t, IDE_DISK_SECTOR_SIZE> buffer)
{
    UKNC_PROFILE_SCOPE("Hard disk host read");
    stream.clear();
    stream.seekg(offset, std::ios::beg);
    return stream && stream.read(reinterpret_cast<char*>(buffer.data()), IDE_DISK_SECTOR_SIZE);
}
}

// The board owns the IDE registers and buffer. The reader borrows the stream
// and writes only its separate sector buffer until the result is collected.
struct CHardDrive::SectorReader
{
    void Start(std::fstream& source, long offset)
    {
        usable = false;
        if (pending)
        {
            if (!worker.WaitFor(std::chrono::milliseconds(0)))
            {
                return;
            }
            (void)Finish();
        }
        stream = &source;
        position = offset;
        pending = worker.Start();
        usable = pending;
    }

    bool Finish()
    {
        if (!pending)
        {
            return false;
        }
        UKNC_PROFILE_SCOPE("Hard disk read handoff");
        const auto RESULT = worker.WaitOutcome();
        pending = usable = false;
        return RESULT == FrameWorker::Outcome::completed;
    }

    bool Read(std::fstream& source, long offset, std::array<uint8_t, IDE_DISK_SECTOR_SIZE>& buffer)
    {
        const bool MATCHES = usable && position == offset;
        const bool COMPLETED = Finish();
        if (!MATCHES)
        {
            return ReadFileSector(source, offset, buffer);
        }
        if (COMPLETED)
        {
            buffer = sector;
        }
        return COMPLETED;
    }

    std::fstream* stream = nullptr;
    long position = 0;
    std::array<uint8_t, IDE_DISK_SECTOR_SIZE> sector{};
    bool pending = false, usable = false;
    FrameWorker worker{[this] {
#ifdef UKNCBTL_HARD_PREFETCH_TEST_HOOKS
                           if (const auto* observer = readObserver.load(); observer && !observer->read(observer->context, position))
                           {
                               return false;
                           }
#endif
                           return ReadFileSector(*stream, position, sector);
                       },
        {}, "Hard disk read-ahead"};
};

//////////////////////////////////////////////////////////////////////


CHardDrive::CHardDrive()
{
    m_fpFile = nullptr;

    m_status = IDE_STATUS_BUSY;
    m_error = IDE_ERROR_NONE;
    m_command = 0;
    m_timeoutcount = 0;
    m_sectorcount = 0;

    m_numsectors = m_numheads = m_numcylinders = 0;
    m_curcylinder = m_curhead = m_curheadreg = m_cursector = m_bufferoffset = 0;
    m_buffer.fill(0);

    m_okInverted = false;
    m_okReadOnly = false;
}

CHardDrive::~CHardDrive()
{
    DetachImage();
}

void CHardDrive::Reset()
{

    AbandonReadAhead();
    m_status = IDE_STATUS_BUSY;
    m_error = IDE_ERROR_NONE;
    m_command = 0;
    m_timeoutcount = 2;
    m_timeoutevent = TimeoutEvent::reset_done;
}

bool CHardDrive::AttachImage(const std::filesystem::path& path, bool readOnly)
{
    UKNC_PROFILE_SCOPE("Open hard disk image");
    if (path.empty() || m_fpFile != nullptr)
    {
        return false;
    }

    // Open file
    m_okReadOnly = readOnly;
    auto file = std::make_unique<std::fstream>();
    if (!readOnly)
    {
        file->open(path, std::ios::binary | std::ios::in | std::ios::out);
    }
    if (readOnly || !*file)
    {
        m_okReadOnly = true;
        file = std::make_unique<std::fstream>(path, std::ios::binary | std::ios::in);
    }
    if (!*file)
    {
        return false;
    }

    // Check file size
    file->seekg(0, std::ios::end);
    if (!*file)
    {
        return false;
    }
    const auto FILE_SIZE = file->tellg();
    if (FILE_SIZE < 0 || FILE_SIZE > std::numeric_limits<int32_t>::max())
    {
        return false;
    }
    file->seekg(0, std::ios::beg);
    if (!*file)
    {
        return false;
    }
    uint32_t dw_file_size = static_cast<uint32_t>(FILE_SIZE);
    if (dw_file_size % 512 != 0)
    {
        return false;
    }

    // Read first sector
    if (!file->read(reinterpret_cast<char*>(m_buffer.data()), IDE_DISK_SECTOR_SIZE))
    {
        return false;
    }

    // Detect hard disk type
    const auto SECTOR = std::span{m_buffer};
    const auto SIGNATURE = little_endian::read<uint16_t>(SECTOR.subspan<0, 2>());
    const auto MARKER1 = little_endian::read<uint16_t>(SECTOR.subspan<2, 2>());
    const auto MARKER2 = little_endian::read<uint16_t>(SECTOR.subspan<4, 2>());
    const bool INVERTED_HEADER = SIGNATURE == 0xAB56 && MARKER1 == 0x0010 && MARKER2 == 0x0100;
    if ((SIGNATURE == 0x54A9 && MARKER1 == 0xFFEF && MARKER2 == 0xFEFF) || INVERTED_HEADER)
    {
        m_okInverted = INVERTED_HEADER;
        if (m_okInverted)
        {
            InvertBuffer(m_buffer);
        }

        // Calculate geometry
        m_numsectors = little_endian::read<uint16_t>(SECTOR.subspan<8, 2>());
        if (m_numsectors == 0)
        {
            return false; // Geometry params are not defined
        }
        const auto SECTORS_PER_CYLINDER = little_endian::read<uint16_t>(SECTOR.subspan<10, 2>());
        m_numheads = static_cast<uint8_t>(SECTORS_PER_CYLINDER / m_numsectors);
        if (m_numheads == 0)
        {
            return false; // Geometry params are not defined
        }
        m_numcylinders = dw_file_size / 512 / m_numsectors / m_numheads;
        if (m_numcylinders == 0)
        {
            return false;
        }
    }
    else  // ID or WD type
    {
        // Autodetect inverted image
        uint8_t test = 0xff;
        for (int i = 0x1f0; i <= 0x1fb; i++)
        {
            test &= m_buffer[i];
        }
        m_okInverted = (test == 0xff);
        // Invert the buffer if needed
        if (m_okInverted)
        {
            InvertBuffer(m_buffer);
        }

        // Calculate geometry
        m_numsectors = m_buffer[0];
        m_numheads = m_buffer[1];
        if (m_numsectors == 0 || m_numheads == 0)
        {
            return false; // Geometry params are not defined
        }
        m_numcylinders = dw_file_size / 512 / m_numsectors / m_numheads;
        if (m_numcylinders == 0 || m_numcylinders > 1024)
        {
            return false;
        }
    }

    m_fpFile = std::move(file);
    m_curcylinder = m_curhead = m_curheadreg = m_cursector = m_bufferoffset = 0;

    m_status = IDE_STATUS_BUSY;
    m_error = IDE_ERROR_NONE;

    return true;
}

void CHardDrive::DetachImage()
{
    m_timeoutcount = 0;
    m_timeoutevent = TimeoutEvent::none;
    m_status = IDE_STATUS_BUSY;
    m_command = 0;
    m_sectorcount = m_bufferoffset = 0;
    m_reader.reset(); // Join before closing the stream borrowed by a read.
    m_fpFile.reset();
}

uint16_t CHardDrive::ReadPort(uint16_t port)
{
    assert(port >= 0x1F0 && port <= 0x1F7);

    uint16_t data = 0;
    switch (port)
    {
    case IDE_PORT_DATA:
        if ((m_status & IDE_STATUS_BUFFER_READY) != 0)
        {
            data = static_cast<uint16_t>(m_buffer[m_bufferoffset] |
                (m_buffer[m_bufferoffset + 1] << 8));
            if (!m_okInverted)
            {
                data = ~data; // Image stored non-inverted, but QBUS inverts the bits
            }
            m_bufferoffset += 2;

            //if (m_bufferoffset == 2)

            if (m_bufferoffset >= IDE_DISK_SECTOR_SIZE)
            {

                ContinueRead();
            }
        }
        break;
    case IDE_PORT_ERROR:
        data = 0xff00 | m_error;
        break;
    case IDE_PORT_SECTOR_COUNT:
        data = 0xff00 | static_cast<uint16_t>(m_sectorcount);
        break;
    case IDE_PORT_SECTOR_NUMBER:
        data = 0xff00 | static_cast<uint16_t>(m_cursector);
        break;
    case IDE_PORT_CYLINDER_LSB:
        data = 0xff00 | static_cast<uint16_t>(m_curcylinder & 0xff);
        break;
    case IDE_PORT_CYLINDER_MSB:
        data = 0xff00 | static_cast<uint16_t>((m_curcylinder >> 8) & 0xff);
        break;
    case IDE_PORT_HEAD_NUMBER:
        data = 0xff00 | static_cast<uint16_t>(m_curheadreg);
        break;
    case IDE_PORT_STATUS_COMMAND:
        data = 0xff00 | m_status;
        break;
    }

    return data;
}

void CHardDrive::WritePort(uint16_t port, uint16_t data)
{
    assert(port >= 0x1F0 && port <= 0x1F7);


    switch (port)
    {
    case IDE_PORT_DATA:
        if ((m_status & IDE_STATUS_BUFFER_READY) != 0)
        {
            if (!m_okInverted)
            {
                data = ~data; // Image stored non-inverted, but QBUS inverts the bits
            }
            m_buffer[m_bufferoffset] = static_cast<uint8_t>(data);
            m_buffer[m_bufferoffset + 1] = static_cast<uint8_t>(data >> 8);
            m_bufferoffset += 2;

            //if (m_bufferoffset == 2)

            if (m_bufferoffset >= IDE_DISK_SECTOR_SIZE)
            {
                m_status &= ~IDE_STATUS_BUFFER_READY;

                ContinueWrite();
            }
        }
        break;
    case IDE_PORT_ERROR:
        // Writing precompensation value -- ignore
        break;
    case IDE_PORT_SECTOR_COUNT:
        data &= 0x0ff;
        m_sectorcount = (data == 0) ? 256 : data;
        break;
    case IDE_PORT_SECTOR_NUMBER:
        data &= 0x0ff;
        m_cursector = data;
        break;
    case IDE_PORT_CYLINDER_LSB:
        data &= 0x0ff;
        m_curcylinder = (m_curcylinder & 0xff00) | (data & 0xff);
        break;
    case IDE_PORT_CYLINDER_MSB:
        data &= 0x0ff;
        m_curcylinder = (m_curcylinder & 0x00ff) | ((data & 0xff) << 8);
        break;
    case IDE_PORT_HEAD_NUMBER:
        data &= 0x0ff;
        m_curhead = data & 0x0f;
        m_curheadreg = data;
        break;
    case IDE_PORT_STATUS_COMMAND:
        data &= 0x0ff;
        HandleCommand(static_cast<uint8_t>(data));
        break;
    }
}

// Called from CMotherboard::SystemFrame() every tick
void CHardDrive::Periodic()
{
    if (m_timeoutcount > 0)
    {
        m_timeoutcount--;
        if (m_timeoutcount == 0)
        {
            const auto EVT = std::exchange(m_timeoutevent, TimeoutEvent::none);
            switch (EVT)
            {
            case TimeoutEvent::none:
                break;
            case TimeoutEvent::reset_done:
                m_status &= ~IDE_STATUS_BUSY;
                m_status |= IDE_STATUS_DRIVE_READY | IDE_STATUS_SEEK_COMPLETE;
                break;
            case TimeoutEvent::read_sector_done:
                ReadSectorDone();
                break;
            case TimeoutEvent::write_sector_done:
                WriteSectorDone();
                break;
            }
        }
    }
}

void CHardDrive::HandleCommand(uint8_t command)
{
    m_command = command;
    switch (command)
    {
    case IDE_COMMAND_READ_MULTIPLE:
    case IDE_COMMAND_READ_MULTIPLE1:
        //        command, m_curcylinder, m_curhead, m_cursector, m_sectorcount);

        m_status &= ~IDE_STATUS_BUFFER_READY;
        ScheduleRead(TIME_PER_SECTOR * 3); // Seek for the first sector.
        break;

    case IDE_COMMAND_SET_CONFIG:
        //        command, m_curhead, m_sectorcount);

        m_numsectors = m_sectorcount;
        m_numheads = m_curhead + 1;
        break;

    case IDE_COMMAND_WRITE_MULTIPLE:
    case IDE_COMMAND_WRITE_MULTIPLE1:
        //        command, m_curcylinder, m_curhead, m_cursector, m_sectorcount);

        AbandonReadAhead();
        m_timeoutcount = 0;
        m_timeoutevent = TimeoutEvent::none;
        m_status &= ~(IDE_STATUS_BUSY | IDE_STATUS_ERROR);
        m_error = IDE_ERROR_NONE;
        m_bufferoffset = 0;
        m_status |= IDE_STATUS_BUFFER_READY;
        break;

    case IDE_COMMAND_IDENTIFY:

        AbandonReadAhead();
        IdentifyDrive();  // Prepare the buffer
        m_timeoutcount = 0;
        m_timeoutevent = TimeoutEvent::none;
        m_bufferoffset = 0;
        m_sectorcount = 0;  // IDENTIFY has no following disk sectors to read.
        m_status |= IDE_STATUS_BUFFER_READY | IDE_STATUS_SEEK_COMPLETE | IDE_STATUS_DRIVE_READY;
        m_status &= ~IDE_STATUS_BUSY;
        m_status &= ~IDE_STATUS_ERROR;
        break;

    default:
        //        command, m_curcylinder, m_curhead, m_cursector, m_sectorcount);
        break;
    }
}

// Copy the string to the destination, swapping bytes in every word
void CHardDrive::IdentifyDrive()
{
    const uint32_t TOTAL_SECTORS = static_cast<uint32_t>(m_numcylinders) * m_numheads * m_numsectors;
    std::ranges::fill(m_buffer, 0);
    const auto WRITE_WORD = [this](size_t index, uint16_t value)
    {
        m_buffer[index * 2] = static_cast<uint8_t>(value);
        m_buffer[(index * 2) + 1] = static_cast<uint8_t>(value >> 8);
    };
    const auto WRITE_DWORD = [&WRITE_WORD](size_t index, uint32_t value)
    {
        WRITE_WORD(index, static_cast<uint16_t>(value));
        WRITE_WORD(index + 1, static_cast<uint16_t>(value >> 16));
    };
    const auto WRITE_TEXT = [this](size_t index, size_t words, std::string_view text) {
        for (size_t i = 0; i < words * 2; ++i)
        {
            m_buffer[(index * 2) + (i ^ 1)] = static_cast<uint8_t>(i < text.size() ? text[i] : ' ');
        }
    };

    WRITE_WORD(0, 0x045a);  // Configuration: fixed disk
    WRITE_WORD(1, static_cast<uint16_t>(m_numcylinders));
    WRITE_WORD(3, static_cast<uint16_t>(m_numheads));
    WRITE_WORD(6, static_cast<uint16_t>(m_numsectors));
    WRITE_TEXT(10, 10, "0000000000");  // Serial number
    WRITE_TEXT(23, 4, "1.0");  // Firmware version
    WRITE_TEXT(27, 20, "UKNCBTL Hard Disk");  // Model
    WRITE_WORD(47, 0x8001);  // Read/write multiple support
    WRITE_WORD(49, 0x2f00);  // Capabilities: bit9 = LBA
    WRITE_WORD(53, 1);  // Words 54-58 are valid
    WRITE_WORD(54, static_cast<uint16_t>(m_numcylinders));
    WRITE_WORD(55, static_cast<uint16_t>(m_numheads));
    WRITE_WORD(56, static_cast<uint16_t>(m_numsectors));
    WRITE_DWORD(57, TOTAL_SECTORS);  // Current CHS capacity
    WRITE_DWORD(60, TOTAL_SECTORS);
    WRITE_DWORD(100, TOTAL_SECTORS);
    if (m_okInverted)
    {
        InvertBuffer(m_buffer);
    }
}

std::expected<long, CHardDrive::AddressError> CHardDrive::CalculateOffset() const
{
    if (m_curcylinder < 0 || m_curcylinder >= m_numcylinders || m_curhead < 0 ||
        m_curhead >= m_numheads || m_cursector < 1 || m_cursector > m_numsectors)
    {
        return std::unexpected(AddressError::invalid_geometry);
    }
    const uint64_t SECTOR = (((static_cast<uint64_t>(m_curcylinder) * m_numheads) + m_curhead) *
                                m_numsectors) +
                            (m_cursector - 1);
    const uint64_t BYTE_OFFSET = SECTOR * IDE_DISK_SECTOR_SIZE;
    if (BYTE_OFFSET > static_cast<uint64_t>(std::numeric_limits<int32_t>::max()))
    {
        return std::unexpected(AddressError::offset_overflow);
    }
    return static_cast<long>(BYTE_OFFSET);
}

void CHardDrive::ScheduleRead(int ticks)
{
    m_status |= IDE_STATUS_BUSY;
    m_timeoutcount = ticks;
    m_timeoutevent = TimeoutEvent::read_sector_done;

    AbandonReadAhead();
    if (!m_readAheadEnabled || !m_fpFile)
    {
        return;
    }
    const auto OFFSET = CalculateOffset();
    if (!OFFSET)
    {
        return;
    }
    if (!m_reader)
    {
        try { m_reader = std::make_unique<SectorReader>(); }
        catch (const std::exception&) { m_readAheadEnabled = false; return; }
    }
    m_reader->Start(*m_fpFile, *OFFSET);
}

void CHardDrive::AbandonReadAhead()
{
    if (m_reader)
    {
        m_reader->usable = false;
    }
}

void CHardDrive::ReadSectorDone()
{
    m_status &= ~IDE_STATUS_BUSY;
    m_status &= ~IDE_STATUS_ERROR;
    m_status |= IDE_STATUS_BUFFER_READY;
    m_status |= IDE_STATUS_SEEK_COMPLETE;

    // Guest register writes during the seek can change the requested offset.
    // A speculative result is usable only when it still matches at this tick.
    const auto FILE_OFFSET = CalculateOffset();
    const bool READABLE = m_fpFile && FILE_OFFSET;
    const bool READ = READABLE && (m_reader ? m_reader->Read(*m_fpFile, *FILE_OFFSET, m_buffer) :
        ReadFileSector(*m_fpFile, *FILE_OFFSET, m_buffer));
    if (!READ)
    {
        AbandonReadAhead();
        if (READABLE && !m_hostFailure)
        {
            m_hostFailure = HardDiskError::readFailed;
        }
        m_status &= ~IDE_STATUS_BUFFER_READY;
        m_status |= IDE_STATUS_ERROR;
        m_error = IDE_ERROR_BAD_SECTOR;
        return;
    }

    if (m_sectorcount > 0)
    {
        m_sectorcount--;
    }

    if (m_sectorcount > 0)
    {
        NextSector();
    }

    m_error = IDE_ERROR_NONE;
    m_bufferoffset = 0;
}

void CHardDrive::WriteSectorDone()
{
    UKNC_PROFILE_SCOPE("Hard disk sector commit");
    m_status &= ~IDE_STATUS_BUSY;
    m_status &= ~IDE_STATUS_ERROR;
    m_status |= IDE_STATUS_BUFFER_READY;
    m_status |= IDE_STATUS_SEEK_COMPLETE;

    // Write buffer to the HDD image
    const auto FILE_OFFSET = CalculateOffset();


    if (m_fpFile && !m_okReadOnly && FILE_OFFSET)
    {
        if (m_reader)
        {
            (void)m_reader->Finish();
        }
        m_fpFile->clear();
        m_fpFile->seekp(*FILE_OFFSET, std::ios::beg);
    }
    if (!m_fpFile || m_okReadOnly || !FILE_OFFSET || !*m_fpFile)
    {
        if (m_fpFile && !m_okReadOnly && FILE_OFFSET && !*m_fpFile && !m_hostFailure)
        {
            m_hostFailure = HardDiskError::writeFailed;
        }
        m_status &= ~IDE_STATUS_BUFFER_READY;
        m_status |= IDE_STATUS_ERROR;
        m_error = IDE_ERROR_BAD_SECTOR;
        return;
    }

    m_fpFile->write(reinterpret_cast<const char*>(m_buffer.data()), IDE_DISK_SECTOR_SIZE);
    m_fpFile->flush();
    if (!*m_fpFile)
    {
        if (!m_hostFailure)
        {
            m_hostFailure = HardDiskError::writeFailed;
        }
        m_status &= ~IDE_STATUS_BUFFER_READY;
        m_status |= IDE_STATUS_ERROR;
        m_error = IDE_ERROR_BAD_SECTOR;
        return;
    }

    if (m_sectorcount > 0)
    {
        m_sectorcount--;
    }

    if (m_sectorcount > 0)
    {
        NextSector();
    }
    else
    {
        m_status &= ~IDE_STATUS_BUFFER_READY;
    }

    m_error = IDE_ERROR_NONE;
    m_bufferoffset = 0;
}

void CHardDrive::NextSector()
{
    // Advance to the next sector, CHS-based
    m_cursector++;
    if (m_cursector > m_numsectors)  // Sectors are 1-based
    {
        m_cursector = 1;
        m_curhead++;
        if (m_curhead >= m_numheads)
        {
            m_curhead = 0;
            m_curcylinder++;
        }
    }
}

void CHardDrive::ContinueRead()
{
    m_bufferoffset = 0;

    m_status &= ~IDE_STATUS_BUFFER_READY;
    m_status &= ~IDE_STATUS_BUSY;

    if (m_sectorcount > 0)
    {
        ScheduleRead(TIME_PER_SECTOR * 2);
    }
}

void CHardDrive::ContinueWrite()
{
    m_bufferoffset = 0;

    m_status &= ~IDE_STATUS_BUFFER_READY;
    m_status |= IDE_STATUS_BUSY;

    m_timeoutcount = TIME_PER_SECTOR;
    m_timeoutevent = TimeoutEvent::write_sector_done;
}


//////////////////////////////////////////////////////////////////////
