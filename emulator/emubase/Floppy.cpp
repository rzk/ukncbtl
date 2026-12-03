/*  This file is part of UKNCBTL.
    UKNCBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    UKNCBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
UKNCBTL. If not, see <http://www.gnu.org/licenses/>. */

/// \file Floppy.cpp
/// \brief Floppy controller and drives emulation
/// \details See defines in header file Emubase.h

#include "util/Trace.h"
#include "util/Profiler.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <memory>
#include "Emubase.h"
#include "FrameWorker.h"
#include <chrono>
#include <cstdint>
#include <exception>
#include <format>
#include <ios>
#include <optional>
#include <span>
#include <string>
#include <utility>
#ifdef UKNCBTL_FLOPPY_PREFETCH_TEST_HOOKS
#include "FloppyReadTestHooks.h"
#include <atomic>
namespace
{
std::atomic<const floppy_testing::ReadObserver*> readObserver{nullptr};
}
void floppy_testing::ObserveReadAhead(const ReadObserver* observer)
{
    readObserver.store(observer);
}
#endif


//////////////////////////////////////////////////////////////////////

// Mask of all flags stored in m_flags
const uint16_t FLOPPY_CMD_MASKSTORED =
    FLOPPY_CMD_CORRECTION250 | FLOPPY_CMD_CORRECTION500 | FLOPPY_CMD_SIDEUP | FLOPPY_CMD_DIR | FLOPPY_CMD_SKIPSYNC |
    FLOPPY_CMD_ENGINESTART;

static void EncodeTrackData(std::span<const uint8_t, 5120> source,
    std::span<uint8_t, FLOPPY_RAWTRACKSIZE> data,
    std::span<uint8_t, FLOPPY_RAWMARKERSIZE> marker, uint16_t track, uint16_t side);
static bool DecodeTrackData(std::span<const uint8_t, FLOPPY_RAWTRACKSIZE> raw,
    std::span<uint8_t, 5120> destination);

namespace
{
long TrackOffset(uint16_t track, uint16_t side, bool netRt11)
{
    return (((track * 2) + side) * 5120L) + (netRt11 ? 256 : 0);
}

bool ReadTrackData(std::fstream& file, long offset, std::span<uint8_t, 5120> data,
    [[maybe_unused]] bool speculative = false)
{
    UKNC_PROFILE_SCOPE("Floppy host track read");
#ifdef UKNCBTL_FLOPPY_PREFETCH_TEST_HOOKS
    if (const auto* observer = readObserver.load(); (observer != nullptr) && !observer->read(observer->context, offset, speculative))
    {
        return false;
    }
#endif
    file.clear();
    file.seekg(offset, std::ios::beg);
    bool success = static_cast<bool>(file);
    if (success)
    {
        file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
        // Short reads at EOF retain the zero-filled bytes.
        success = !file.bad() && (!file.fail() || file.eof());
    }
    file.clear();
    return success;
}
}

struct CFloppyController::TrackReader
{
    void Start(CFloppyDrive& drive, uint16_t nextTrack, uint16_t nextSide)
    {
        if ((stream != nullptr) && !worker.WaitFor(std::chrono::milliseconds(0)))
        {
            return;
        }
        (void)Finish();
        stream = drive.fpFile.get();
        offset = TrackOffset(nextTrack, nextSide, drive.okNetRT11Image);
        track = nextTrack;
        side = nextSide;
        usable = worker.Start();
        if (!usable)
        {
            stream = nullptr;
        }
    }

    bool Load(CFloppyDrive& drive, uint16_t requestedTrack, uint16_t requestedSide)
    {
        if (stream != drive.fpFile.get())
        {
            return false;
        }
        const bool MATCH = usable && track == requestedTrack && side == requestedSide;
        if (!Finish() || !MATCH)
        {
            return false;
        }
        drive.data = data;
        drive.marker = markers;
        return true;
    }

    void Discard(const std::fstream& file)
    {
        if (stream == &file)
        {
            (void)Finish();
        }
    }

    bool Finish()
    {
        if (stream == nullptr)
        {
            return false;
        }
        UKNC_PROFILE_SCOPE("Floppy track read handoff");
        const auto OUTCOME = worker.WaitOutcome();
        stream = nullptr;
        usable = false;
        return OUTCOME == FrameWorker::Outcome::completed;
    }

    std::fstream* stream = nullptr;
    long offset = 0;
    uint16_t track = 0, side = 0;
    bool usable = false;
    std::array<uint8_t, FLOPPY_RAWTRACKSIZE> data{};
    std::array<uint8_t, FLOPPY_RAWMARKERSIZE> markers{};
    FrameWorker worker{[this] {
        std::array<uint8_t, 5120> image{};
        if (!ReadTrackData(*stream, offset, image, true))
        {
            return false;
        }
        EncodeTrackData(image, data, markers, track, side);
        return true;
    }, {}, "Floppy read-ahead"};
};

//////////////////////////////////////////////////////////////////////


CFloppyDrive::CFloppyDrive()
{
    fpFile = nullptr;
    okNetRT11Image = okReadOnly = false;
    datatrack = dataside = 0;
    dataptr = 0;
    track = side = 0;
    data.fill(0);
    marker.fill(0);
}

void CFloppyDrive::Reset()
{
    datatrack = dataside = 0;
    dataptr = 0;
}


//////////////////////////////////////////////////////////////////////


CFloppyController::CFloppyController()
{
    m_drive = m_side = m_track = 0;
    m_pDrive = m_drivedata.data();
    m_datareg = m_writereg = m_shiftreg = 0;
    m_writing = m_searchsync = m_writemarker = m_crccalculus = false;
    m_writeflag = m_shiftflag = m_shiftmarker = false;
    m_trackchanged = false;
    m_status = FLOPPY_STATUS_TRACK0 | FLOPPY_STATUS_WRITEPROTECT;
    m_flags = FLOPPY_CMD_CORRECTION500 | FLOPPY_CMD_SIDEUP | FLOPPY_CMD_DIR | FLOPPY_CMD_SKIPSYNC;
    m_okTrace = false;
}

CFloppyController::~CFloppyController()
{
    DrainReadAhead();
    // Flush the active track without calling a trace sink during teardown.
    m_okTrace = false;
    m_traceCallback = nullptr;
    try
    {
        (void)FlushChanges();
    }
    catch (...)
    {
        // The owned streams still close during member destruction.
        return;
    }
}

void CFloppyController::Trace(std::wstring text) const
{
    if (m_traceCallback != nullptr)
    {
        m_traceCallback(m_traceContext, text);
    }
    else
    {
        DebugLog(text.c_str());
    }
}

void CFloppyController::Reset()
{
    if (Tracing())
    {
        Trace(L"Floppy RESET\r\n");
    }

    if (!FlushChanges())
    {
        return;
    }

    if (m_reader)
    {
        m_reader->usable = false;
    }
    m_drive = m_side = m_track = 0;
    m_pDrive = m_drivedata.data();
    m_datareg = m_writereg = m_shiftreg = 0;
    m_writing = m_searchsync = m_writemarker = m_crccalculus = false;
    m_writeflag = m_shiftflag = false;
    m_trackchanged = false;
    m_status = m_pDrive->okReadOnly ? FLOPPY_STATUS_TRACK0 | FLOPPY_STATUS_WRITEPROTECT : FLOPPY_STATUS_TRACK0;
    m_flags = FLOPPY_CMD_CORRECTION500 | FLOPPY_CMD_SIDEUP | FLOPPY_CMD_DIR | FLOPPY_CMD_SKIPSYNC;

    PrepareTrack();
}

bool CFloppyController::AttachImage(int drive, const std::filesystem::path& path, bool readOnly)
{
    if (path.empty() || !PrepareAttachment(drive))
    {
        return false;
    }
    auto image = OpenImage(path, readOnly);
    if (!image)
    {
        return false;
    }
    InstallImage(drive, std::move(*image));
    return true;
}

bool CFloppyController::PrepareAttachment(int drive)
{
    if (drive < 0 || drive >= static_cast<int>(m_drivedata.size()) || !FlushChanges())
    {
        return false;
    }
    if (m_drivedata[drive].fpFile != nullptr)
    {
        DetachImage(drive);
        if (m_drivedata[drive].fpFile != nullptr)
        {
            return false;
        }
    }
    return true;
}

std::optional<PreparedFloppyImage> CFloppyController::OpenImage(const std::filesystem::path& path, bool readOnly)
{
    UKNC_PROFILE_SCOPE("Open floppy image");
    if (path.empty())
    {
        return std::nullopt;
    }
    // Detect if this is a .dsk image or .rtd image, using the file extension
    auto extension = path.extension().u8string();
    for (auto& ch : extension)
    {
        if (ch >= u8'A' && ch <= u8'Z')
        {
            ch += u8'a' - u8'A';
        }
    }
    auto file = std::make_unique<std::fstream>();
    if (!readOnly)
    {
        file->open(path, std::ios::binary | std::ios::in | std::ios::out);
    }
    if (readOnly || !*file)
    {
        readOnly = true;
        file = std::make_unique<std::fstream>(path, std::ios::binary | std::ios::in);
    }
    if (!*file)
    {
        return std::nullopt;
    }
    return PreparedFloppyImage{.stream = std::move(file), .netRt11 = extension == u8".rtd", .readOnly = readOnly};
}

bool CFloppyController::AttachPreparedImage(int drive, PreparedFloppyImage image)
{
    if (!image.stream || !PrepareAttachment(drive))
    {
        return false;
    }
    InstallImage(drive, std::move(image));
    return true;
}

void CFloppyController::InstallImage(int drive, PreparedFloppyImage image)
{
    auto& target = m_drivedata[drive];
    target.fpFile = std::move(image.stream);
    target.okNetRT11Image = image.netRt11;
    target.okReadOnly = image.readOnly;
    target.readAhead = image.readAhead;
    m_side = m_track = m_drivedata[drive].datatrack = m_drivedata[drive].dataside = 0;
    m_drivedata[drive].dataptr = 0;
    m_datareg = m_writereg = m_shiftreg = 0;
    m_writing = m_searchsync = m_writemarker = m_crccalculus = false;
    m_writeflag = m_shiftflag = false;
    m_trackchanged = false;
    m_status = m_pDrive->okReadOnly ? FLOPPY_STATUS_TRACK0 | FLOPPY_STATUS_WRITEPROTECT : FLOPPY_STATUS_TRACK0;
    m_flags = FLOPPY_CMD_CORRECTION500 | FLOPPY_CMD_SIDEUP | FLOPPY_CMD_DIR | FLOPPY_CMD_SKIPSYNC;

    PrepareTrack();
}

void CFloppyController::DetachImage(int drive)
{
    if (m_drivedata[drive].fpFile == nullptr)
    {
        return;
    }

    if (drive == m_drive && !FlushChanges())
    {
        return;
    }

    if (m_reader)
    {
        m_reader->Discard(*m_drivedata[drive].fpFile);
    }
    m_drivedata[drive].fpFile.reset();
    m_drivedata[drive].okNetRT11Image = m_drivedata[drive].okReadOnly = m_drivedata[drive].readAhead = false;
    m_drivedata[drive].Reset();
}

void CFloppyController::DrainReadAhead()
{
    m_reader.reset(); // Join before releasing any stream borrowed by the reader.
}

//////////////////////////////////////////////////////////////////////


uint16_t CFloppyController::GetState()
{
    if (m_track == 0)
    {
        m_status |= FLOPPY_STATUS_TRACK0;
    }
    else
    {
        m_status &= ~FLOPPY_STATUS_TRACK0;
    }
    if (m_pDrive->dataptr < FLOPPY_INDEXLENGTH)
    {
        m_status |= FLOPPY_STATUS_INDEXMARK;
    }
    else
    {
        m_status &= ~FLOPPY_STATUS_INDEXMARK;
    }

    uint16_t res = m_status;

    if (m_drivedata[m_drive].fpFile == nullptr)
    {
        res |= FLOPPY_STATUS_MOREDATA;
    }

    return res;
}

void CFloppyController::SetCommand(uint16_t cmd)
{
    if (Tracing())
    {
        Trace(std::format(L"Floppy COMMAND {:06o}\r\n", cmd));
    }

    bool ok_prepare_track = false;  // Is it needed to load the track into the buffer

    // Check if the current drive was changed or not
    uint16_t newdrive = (cmd & 3) ^ 3;
    const bool DRIVE_CHANGES = (cmd & 02000) != 0 && m_drive != newdrive;
    const bool SIDE_CHANGES = ((cmd & FLOPPY_CMD_SIDEUP) != 0) != (m_side != 0);
    const bool TRACK_CHANGES = (cmd & FLOPPY_CMD_STEP) != 0 &&
        (((cmd & FLOPPY_CMD_DIR) != 0 && m_track < 79) ||
         ((cmd & FLOPPY_CMD_DIR) == 0 && m_track >= 1));
    if ((DRIVE_CHANGES || SIDE_CHANGES || TRACK_CHANGES) && !FlushChanges())
    {
        return;
    }
    if ((cmd & 02000) != 0 && m_drive != newdrive)
    {
        if (Tracing())
        {
            Trace(std::format(L"Floppy DRIVE {}\r\n", newdrive));
        }
        else
        {
            DebugLogFormat(L"Floppy DRIVE {}\r\n", newdrive);
        }

        m_drive = newdrive;
        m_pDrive = &m_drivedata[m_drive];
        if (m_pDrive->fpFile == nullptr || m_pDrive->okReadOnly)
        {
            m_status |= FLOPPY_STATUS_WRITEPROTECT;
        }
        else
        {
            m_status &= ~FLOPPY_STATUS_WRITEPROTECT;
        }
        ok_prepare_track = true;
    }
    cmd &= ~3;  // Remove the info about the current drive

    // Copy new flags to m_flags
    m_flags &= ~FLOPPY_CMD_MASKSTORED;
    m_flags |= cmd & FLOPPY_CMD_MASKSTORED;

    // Check if the side was changed
    if ((m_flags & FLOPPY_CMD_SIDEUP) != 0) // Side selection: 0 - down, 1 - up
    {
        if (m_side == 0) { m_side = 1;  ok_prepare_track = true; }
    }
    else
    {
        if (m_side == 1) { m_side = 0;  ok_prepare_track = true; }
    }

    if ((cmd & FLOPPY_CMD_STEP) != 0) // Move head for one track to center or from center
    {
        if (Tracing())
        {
            Trace(L"Floppy STEP\r\n");
        }

        m_side = ((m_flags & FLOPPY_CMD_SIDEUP) != 0) ? 1 : 0; // DO WE NEED IT HERE?

        if ((m_flags & FLOPPY_CMD_DIR) != 0)
        {
            if (m_track < 79) { m_track++;  ok_prepare_track = true; }
        }
        else
        {
            if (m_track >= 1) { m_track--;  ok_prepare_track = true; }
        }
    }
    if (ok_prepare_track)
    {
        PrepareTrack(TRACK_CHANGES ? (((cmd & FLOPPY_CMD_DIR) != 0) ? 1 : -1) : 0);
    }

    if ((cmd & FLOPPY_CMD_SEARCHSYNC) != 0) // Search for marker
    {

        m_flags &= ~FLOPPY_CMD_SEARCHSYNC;
        m_searchsync = true;
        m_crccalculus = true;
        m_status &= ~(FLOPPY_STATUS_CHECKSUMOK | FLOPPY_STATUS_MOREDATA); // a pending word must not block the search
    }

    if (m_writing && ((cmd & FLOPPY_CMD_SKIPSYNC) != 0)) // Writing marker
    {

        m_writemarker = true;
        m_status &= ~FLOPPY_STATUS_CHECKSUMOK;
    }
}

uint16_t CFloppyController::GetData()
{
    if (Tracing())
    {
        Trace(std::format(L"Floppy READ\t\t{:04x}\r\n", m_datareg));
    }

    m_status &= ~FLOPPY_STATUS_MOREDATA;
    m_writing = m_searchsync = false;
    m_writeflag = m_shiftflag = false;

    return m_datareg;
}

void CFloppyController::WriteData(uint16_t data)
{

    m_writing = true;  // Switch to write mode if not yet
    m_searchsync = false;

    if (!m_writeflag && !m_shiftflag)  // Both registers are empty
    {
        m_shiftreg = data;
        m_shiftflag = true;
        m_status |= FLOPPY_STATUS_MOREDATA;
    }
    else if (!m_writeflag && m_shiftflag)  // Write register is empty
    {
        m_writereg = data;
        m_writeflag = true;
        m_status &= ~FLOPPY_STATUS_MOREDATA;
    }
    else if (m_writeflag && !m_shiftflag)  // Shift register is empty
    {
        m_shiftreg = m_writereg;
        m_shiftflag = true;
        m_writereg = data;
        m_status &= ~FLOPPY_STATUS_MOREDATA;
    }
    else  // Both registers are not empty
    {
        m_writereg = data;
    }
}

void CFloppyController::Periodic()
{
    //if (!IsEngineOn()) return;  // Rotate diskettes only if the motor is on

    // Rotating all the disks at once
    for (int drive = 0; drive < 4; drive++)
    {
        m_drivedata[drive].dataptr += 2;
        if (m_drivedata[drive].dataptr >= FLOPPY_RAWTRACKSIZE)
        {
            m_drivedata[drive].dataptr = 0;
        }
    }

    // Then process reading/writing on the current drive
    if (!IsAttached(m_drive))
    {
        return;
    }

    if (!m_writing)  // Read mode
    {
        m_datareg = (m_pDrive->data[m_pDrive->dataptr] << 8) | m_pDrive->data[m_pDrive->dataptr + 1];
        if ((m_status & FLOPPY_STATUS_MOREDATA) != 0)
        {
            if (m_crccalculus)  // Stop CRC calculation
            {
                m_crccalculus = false;
                //TODO: Compare calculated CRC to m_datareg
                m_status |= FLOPPY_STATUS_CHECKSUMOK;
            }
        }
        else
        {
            if (m_searchsync)  // Search for marker
            {
                if (m_pDrive->marker[m_pDrive->dataptr / 2] != 0)  // Marker found
                {
                    m_status |= FLOPPY_STATUS_MOREDATA;
                    m_searchsync = false;
                }
            }
            else
            { // Just read
                m_status |= FLOPPY_STATUS_MOREDATA;
            }
        }
    }
    else  // Write mode
    {
        if (m_shiftflag)
        {
            if ((m_status & FLOPPY_STATUS_WRITEPROTECT) == 0)
            {
                m_pDrive->data[m_pDrive->dataptr] = static_cast<uint8_t>(m_shiftreg);
                m_pDrive->data[m_pDrive->dataptr + 1] = static_cast<uint8_t>(m_shiftreg >> 8);
                m_trackchanged = true;
                m_pDrive->marker[m_pDrive->dataptr / 2] = m_shiftmarker ? 1 : 0;
                if (m_shiftmarker)
                {
                    m_crccalculus = true; // Start CRC calculation
                }
            }
            m_shiftflag = false;
            m_shiftmarker = false;

            if (m_writeflag)
            {
                m_shiftreg = m_writereg;
                m_shiftflag = true;
                m_writeflag = false;
                m_shiftmarker = m_writemarker;
                m_writemarker = false;
                m_status |= FLOPPY_STATUS_MOREDATA;
            }
            else
            {
                if (m_crccalculus)  // Stop CRC calclation
                {
                    m_shiftreg = 0x4444;  //STUB
                    m_shiftflag = false; //Should be true, but temporarily disabled
                    m_shiftmarker = false;
                    m_crccalculus = false;
                    m_status |= FLOPPY_STATUS_CHECKSUMOK;
                }
            }
        }
    }
}

// Read track data from file and fill m_data
void CFloppyController::PrepareTrack(int step)
{
    if (!FlushChanges())
    {
        return;
    }

    if (Tracing())
    {
        Trace(std::format(L"Floppy PREP  {} TR {} SD {}\r\n", m_drive, m_track, m_side));
    }

    m_trackchanged = false;
    m_status |= FLOPPY_STATUS_MOREDATA;
    //NOTE: Not changing m_pDrive->dataptr
    m_pDrive->datatrack = m_track;
    m_pDrive->dataside = m_side;

    const bool PREFETCHED = m_pDrive->fpFile && m_reader && m_reader->Load(*m_pDrive, m_track, m_side);
    if (!PREFETCHED)
    {
        std::array<uint8_t, 5120> data{};
        if (m_pDrive->fpFile && !ReadTrackData(*m_pDrive->fpFile,
            TrackOffset(m_track, m_side, m_pDrive->okNetRT11Image), data))
        {
            ReportFailure(FloppyError::readFailed);
            m_pDrive->okReadOnly = true;
            m_pDrive->readAhead = false;
            m_status |= FLOPPY_STATUS_WRITEPROTECT;
            m_status &= ~FLOPPY_STATUS_CHECKSUMOK;
            DebugLog(L"Floppy image read failed; the drive is write-protected.\r\n");
        }
        EncodeTrackData(data, m_pDrive->data, m_pDrive->marker, m_track, m_side);
    }

    if (!m_pDrive->fpFile || !m_pDrive->readAhead || m_readAheadUnavailable)
    {
        return;
    }
    if (!m_reader)
    {
        try { m_reader = std::make_unique<TrackReader>(); }
        catch (const std::exception&) { m_readAheadUnavailable = true; return; }
    }
    const int NEXT_TRACK = m_track + step;
    if ((step != 0) && NEXT_TRACK >= 0 && NEXT_TRACK < 80)
    {
        m_reader->Start(*m_pDrive, static_cast<uint16_t>(NEXT_TRACK), m_side);
    }
    else
    {
        m_reader->Start(*m_pDrive, m_track, m_side ^ 1);
    }
}

bool CFloppyController::FlushChanges()
{
    if (!IsAttached(m_drive) || !m_trackchanged)
    {
        return true;
    }

    UKNC_PROFILE_SCOPE("Floppy track flush");
    if (Tracing())
    {
        Trace(std::format(L"Floppy FLUSH {} TR {} SD {}\r\n", m_drive, m_pDrive->datatrack, m_pDrive->dataside));
    }

    // Decode track data from m_data
    std::array<uint8_t, 5120> data{};
    bool decoded = DecodeTrackData(m_pDrive->data, data);

    if (decoded)  // Write to the file only if the track was correctly decoded from raw data
    {
        const long FOFFSET = TrackOffset(m_pDrive->datatrack, m_pDrive->dataside, m_pDrive->okNetRT11Image);

        // Check file length
        auto& file = *m_pDrive->fpFile;
        if (m_reader)
        {
            m_reader->Discard(file);
        }
        file.clear();
        file.seekp(0, std::ios::end);
        if (!file)
        {
            goto WriteError;
        }
        auto file_size = file.tellp();
        if (file_size < 0)
        {
            goto WriteError;
        }
        if (file_size > UINT32_MAX)
        {
            goto WriteError;
        }
        uint32_t current_file_size = static_cast<uint32_t>(file_size);
        while (current_file_size < static_cast<uint32_t>(FOFFSET + 5120))
        {
            std::array<uint8_t, 512> datafill{};
            uint32_t bytes_to_write = (static_cast<uint32_t>(FOFFSET + 5120) - current_file_size) % 512;
            if (bytes_to_write == 0)
            {
                bytes_to_write = 512;
            }
            if (!file.write(reinterpret_cast<const char*>(datafill.data()), bytes_to_write))
            {
                goto WriteError;
            }
            current_file_size += bytes_to_write;
        }

        // Save data into the file
        file.seekp(FOFFSET, std::ios::beg);
        if (!file || !file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size())))
        {
            goto WriteError;
        }
        file.flush();
        if (!file)
        {
            goto WriteError;
        }
    }
    else
    {
        m_status &= ~FLOPPY_STATUS_CHECKSUMOK;
        ReportFailure(FloppyError::invalidTrack);
        DebugLog(L"Floppy track cannot be represented in the disk image; changes retained.\r\n");
        return false;
    }

    m_trackchanged = false;
    if (!m_pDrive->okReadOnly)
    {
        m_status &= ~FLOPPY_STATUS_WRITEPROTECT;
    }
    return true;

WriteError:
    ReportFailure(FloppyError::writeFailed);
    m_pDrive->fpFile->clear();
    m_status |= FLOPPY_STATUS_WRITEPROTECT;
    m_status &= ~FLOPPY_STATUS_CHECKSUMOK;
    DebugLog(L"Floppy image write failed; track changes retained.\r\n");
    return false;

}


//////////////////////////////////////////////////////////////////////


// Fill data array and marker array with marked data
static void EncodeTrackData(std::span<const uint8_t, 5120> source,
    std::span<uint8_t, FLOPPY_RAWTRACKSIZE> data,
    std::span<uint8_t, FLOPPY_RAWMARKERSIZE> marker, uint16_t track, uint16_t side)
{
    UKNC_PROFILE_SCOPE("Floppy track encode");
    std::ranges::fill(data, 0);
    std::ranges::fill(marker, 0);
    uint32_t count = 0;
    int ptr = 0;
    int gap = 34;
    for (int sect = 0; sect < 10; sect++)
    {
        // GAP
        for (count = 0; count < static_cast<uint32_t>(gap); count++)
        {
            data[ptr++] = 0x4e;
        }
        // sector header
        for (count = 0; count < 12; count++)
        {
            data[ptr++] = 0x00;
        }
        // marker
        marker[ptr / 2] = 1;  // ID marker; start CRC calculus
        data[ptr++] = 0xa1;  data[ptr++] = 0xa1;  data[ptr++] = 0xa1;
        data[ptr++] = 0xfe;

        data[ptr++] = static_cast<uint8_t>(track);
        data[ptr++] = static_cast<unsigned char>(side != 0);
        data[ptr++] = static_cast<uint8_t>(sect) + 1;  data[ptr++] = 2; // Assume 512 bytes per sector;
        // crc
        //TODO: Calculate CRC
        data[ptr++] = 0x12;  data[ptr++] = 0x34;  // CRC stub

        // sync
        for (count = 0; count < 24; count++)
        {
            data[ptr++] = 0x4e;
        }
        // data header
        for (count = 0; count < 12; count++)
        {
            data[ptr++] = 0x00;
        }
        // marker
        marker[ptr / 2] = 1;  // Data marker; start CRC calculus
        data[ptr++] = 0xa1;  data[ptr++] = 0xa1;  data[ptr++] = 0xa1;
        data[ptr++] = 0xfb;
        // data
        for (count = 0; count < 512; count++)
        {
            data[ptr++] = source[(sect * 512) + count];
        }
        // crc
        //TODO: Calculate CRC
        data[ptr++] = 0x43;  data[ptr++] = 0x21;  // CRC stub

        gap = 38;
    }
    // fill GAP4B to the end of the track
    while (ptr < FLOPPY_RAWTRACKSIZE)
    {
        data[ptr++] = 0x4e;
    }
}

// Decode a track into the sector order used by the disk image.
static bool DecodeTrackData(std::span<const uint8_t, FLOPPY_RAWTRACKSIZE> raw,
    std::span<uint8_t, 5120> destination)
{
    UKNC_PROFILE_SCOPE("Floppy track decode");
    constexpr size_t SECTOR_SIZE = 512;
    constexpr size_t SECTOR_COUNT = 10;
    std::array<bool, SECTOR_COUNT> seen{};
    size_t position = 0;
    size_t decoded = 0;

    const auto SKIP = [&raw, &position](uint8_t byte) {
        while (position < raw.size() && raw[position] == byte)
        {
            ++position;
        }
    };
    const auto MARKER = [&raw, &position](uint8_t value) {
        for (int i = 0; i < 3 && position < raw.size() && raw[position] == 0xa1; ++i)
        {
            ++position;
        }
        return position < raw.size() && raw[position++] == value;
    };

    for (;;)
    {
        SKIP(0x4e);  // GAP1 or GAP3
        if (position == raw.size())
        {
            break;
        }
        SKIP(0x00);
        if (!MARKER(0xfe) || raw.size() - position < 6)
        {
            return false;
        }

        const auto SECTOR = raw[position + 2];
        const auto SIZE_CODE = raw[position + 3];
        position += 6;  // ID fields and CRC
        if (SECTOR == 0 || SECTOR > SECTOR_COUNT || SIZE_CODE != 2 || seen[SECTOR - 1])
        {
            return false;
        }

        SKIP(0x4e);  // GAP2
        SKIP(0x00);
        if (!MARKER(0xfb) || raw.size() - position < SECTOR_SIZE + 2)
        {
            return false;
        }

        std::ranges::copy_n(raw.begin() + position, SECTOR_SIZE,
            destination.begin() + (SECTOR - 1) * SECTOR_SIZE);
        position += SECTOR_SIZE + 2;  // Data and CRC
        seen[SECTOR - 1] = true;
        ++decoded;
    }

    return decoded == SECTOR_COUNT;
}


//////////////////////////////////////////////////////////////////////

