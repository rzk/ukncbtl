/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Snapshot.h"
#include "util/Profiler.h"
#include "InstructionHistory.h"
#include "emubase/Board.h"
#include "emubase/ImageSerialization.h"
#include "util/StagedFile.h"
#include <fstream>
#include <vector>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <ios>
#include <optional>
#include <span>

namespace snapshot {
namespace
{
constexpr std::size_t headerFieldsSize = 5 * sizeof(uint32_t);
static_assert(headerFieldsSize <= UKNCIMAGE_HEADER_SIZE);

std::optional<uint32_t> ReadUptime(std::span<const uint8_t, UKNCIMAGE_SIZE> bytes)
{
    image::Reader header(bytes.first<headerFieldsSize>());
    if (header.dword() != UKNCIMAGE_HEADER1 || header.dword() != UKNCIMAGE_HEADER2 ||
        header.dword() != UKNCIMAGE_VERSION || header.dword() != UKNCIMAGE_SIZE)
    {
        return std::nullopt;
    }
    return header.dword();
}
}

std::vector<uint8_t> Capture(CMotherboard& board, uint32_t uptime)
{
    UKNC_PROFILE_SCOPE("Capture snapshot");
    std::vector<uint8_t> bytes(UKNCIMAGE_SIZE, 0);
    image::Writer header(std::span{bytes}.first<headerFieldsSize>());
    header.dword(UKNCIMAGE_HEADER1);
    header.dword(UKNCIMAGE_HEADER2);
    header.dword(UKNCIMAGE_VERSION);
    header.dword(UKNCIMAGE_SIZE);
    header.dword(uptime);
    board.SaveToImage(std::span{bytes}.first<UKNCIMAGE_SIZE>());
    return bytes;
}

bool Write(const std::filesystem::path& path, std::span<const uint8_t> bytes)
{
    UKNC_PROFILE_SCOPE("Write snapshot");
    if (path.empty() || bytes.size() != UKNCIMAGE_SIZE)
    {
        return false;
    }
    auto staged = staged_file::File::Create(path);
    if (!staged)
    {
        return false;
    }
    std::ofstream file(staged->Path(), std::ios::binary | std::ios::trunc);
    if (!file)
    {
        return false;
    }
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    file.close();
    return !file.fail() && static_cast<bool>(staged->Commit());
}

bool Save(const std::filesystem::path& path, CMotherboard& board, uint32_t uptime)
{
    if (path.empty())
    {
        return false;
    }
    return Write(path, Capture(board, uptime));
}

std::optional<std::vector<uint8_t>> Read(const std::filesystem::path& path)
{
    UKNC_PROFILE_SCOPE("Read snapshot");
    if (path.empty())
    {
        return std::nullopt;
    }
    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        return std::nullopt;
    }
    std::vector<uint8_t> bytes(UKNCIMAGE_SIZE);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
    {
        return std::nullopt;
    }

    if (!ReadUptime(std::span{bytes}.first<UKNCIMAGE_SIZE>()))
    {
        return std::nullopt;
    }
    return bytes;
}

bool Restore(std::span<const uint8_t> bytes, CMotherboard& board, uint32_t& uptime,
             InstructionHistory& history, const std::function<void()>& stop)
{
    UKNC_PROFILE_SCOPE("Restore snapshot");
    if (bytes.size() != UKNCIMAGE_SIZE)
    {
        return false;
    }
    const auto image = bytes.first<UKNCIMAGE_SIZE>();
    const auto uptime_from_image = ReadUptime(image);
    if (!uptime_from_image)
    {
        return false;
    }
    stop();
    board.Reset();
    board.LoadFromImage(image);
    history.Clear();
    uptime = *uptime_from_image;
    return true;
}

bool Load(const std::filesystem::path& path, CMotherboard& board, uint32_t& uptime,
          InstructionHistory& history, const std::function<void()>& stop)
{
    const auto BYTES = Read(path);
    return BYTES && Restore(*BYTES, board, uptime, history, stop);
}
}
