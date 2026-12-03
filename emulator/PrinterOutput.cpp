/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "PrinterOutput.h"
#include <utility>
#include <cstdint>
#include <filesystem>
#include <ios>
#include <span>

bool PrinterOutput::Open(const std::filesystem::path& path)
{
    if (path.empty() || file_.is_open())
    {
        return false;
    }
    file_.clear();
    file_.open(path, std::ios::binary | std::ios::trunc);
    return static_cast<bool>(file_);
}

bool PrinterOutput::Write(std::uint8_t value)
{
    if (!file_.is_open()) { error_ = true; return false; }
    file_.put(static_cast<char>(value));
    const bool OK = static_cast<bool>(file_);
    error_ |= !OK;
    return OK;
}

bool PrinterOutput::Write(std::span<const std::uint8_t> bytes)
{
    if (!file_.is_open()) { error_ = true; return false; }
    file_.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    const bool OK = static_cast<bool>(file_);
    error_ |= !OK;
    return OK;
}

bool PrinterOutput::Flush()
{
    if (!file_.is_open()) { error_ = true; return false; }
    file_.flush();
    const bool OK = static_cast<bool>(file_);
    error_ |= !OK;
    return OK;
}

bool PrinterOutput::Close()
{
    if (!file_.is_open())
    {
        return true;
    }
    file_.close();
    const bool OK = static_cast<bool>(file_);
    error_ |= !OK;
    file_.clear();
    return OK;
}

bool PrinterOutput::TakeError()
{
    return std::exchange(error_, false);
}
