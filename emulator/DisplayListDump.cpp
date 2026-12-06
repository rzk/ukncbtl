/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "DisplayListDump.h"
#include "util/Profiler.h"
#include <format>
#include <fstream>
#include <ostream>
#include <expected>
#include <filesystem>
#include <ios>
#include <string>

std::string display_list_dump::FormatLine(int line, const video::DisplayTag& tag)
{
    auto result = std::format("{:4d}  {:06o}  ", line, tag.address);
    if (tag.kind != video::TagKind::Short)
    {
        result += std::format("{:06o} {:06o} ", tag.tag1, tag.tag2);
    }
    else
    {
        result += "------ ------ ";
    }
    result += std::format("{:06o} {:06o}  ", tag.pixels, tag.link);
    if (tag.kind == video::TagKind::Palette)
    {
        result += "palette; ";
    }
    else if (tag.kind == video::TagKind::Parameters)
    {
        result += std::format("scale {}; ", tag.Scale());
    }
    if (tag.NextKind() != video::TagKind::Short)
    {
        result += std::format("next: 4-word at {:06o}", tag.NextAddress());
    }
    result += '\n';
    return result;
}

bool display_list_dump::Write(std::ostream& output, const video::DisplayList& tags)
{
    output << "line address  tag 1  tag 2  addr   next   \n";
    if (!output)
    {
        return false;
    }
    int line = 0;
    for (const auto& tag : tags)
    {
        output << FormatLine(line++, tag);
        if (!output)
        {
            return false;
        }
    }
    return true;
}

std::expected<void, display_list_dump::FileError> display_list_dump::Save(
    const std::filesystem::path& path, const video::DisplayList& tags)
{
    UKNC_PROFILE_SCOPE("Save debugger display list");
    if (path.empty())
    {
        return std::unexpected(FileError::open_failed);
    }
    std::ofstream file(path, std::ios::out | std::ios::trunc);
    if (!file)
    {
        return std::unexpected(FileError::open_failed);
    }
    const bool WRITTEN = Write(file, tags);
    file.flush();
    const bool FLUSHED = static_cast<bool>(file);
    file.close();
    if (!WRITTEN || !FLUSHED)
    {
        return std::unexpected(FileError::write_failed);
    }
    if (!file)
    {
        return std::unexpected(FileError::close_failed);
    }
    return {};
}

bool display_list_dump::Write(std::ostream& output, const CMotherboard& board) { return Write(output, video::CaptureDisplayList(board)); }
bool display_list_dump::Write(std::ostream& output, const video::MemorySnapshot& snapshot) { return Write(output, video::CaptureDisplayList(snapshot)); }
std::expected<void, display_list_dump::FileError> display_list_dump::Save(const std::filesystem::path& path, const CMotherboard& board)
{ return Save(path, video::CaptureDisplayList(board)); }
std::expected<void, display_list_dump::FileError> display_list_dump::Save(const std::filesystem::path& path, const video::MemorySnapshot& snapshot)
{ return Save(path, video::CaptureDisplayList(snapshot)); }
