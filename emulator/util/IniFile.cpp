/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "IniFile.h"
#include "StagedFile.h"
#include <array>
#include <fstream>
#include <string>
#include <utility>
#include <vector>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <ios>

namespace
{
IniFileError EncodingError(ini_encoding::Error error)
{
    return error == ini_encoding::Error::unsupported_encoding
        ? IniFileError::unsupported_encoding : IniFileError::invalid_text;
}

std::expected<std::vector<std::uint8_t>, IniFileError> ReadBytes(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        return std::unexpected(IniFileError::open_failed);
    }
    std::vector<std::uint8_t> bytes;
    std::array<char, 4096> chunk;
    while (file.read(chunk.data(), chunk.size()) || file.gcount() > 0)
    {
        const auto COUNT = static_cast<std::size_t>(file.gcount());
        if (COUNT > IniFile::MaxBytes - bytes.size())
        {
            return std::unexpected(IniFileError::too_large);
        }
        bytes.insert(bytes.end(), chunk.begin(), chunk.begin() + COUNT);
    }
    if (file.bad() || !file.eof())
    {
        return std::unexpected(IniFileError::read_failed);
    }
    return bytes;
}
}

std::expected<IniFile, IniFileError> IniFile::Open(const std::filesystem::path& path)
{
    const auto BYTES = ReadBytes(path);
    if (!BYTES)
    {
        return std::unexpected(BYTES.error());
    }
    const auto DECODED = ini_encoding::Decode(*BYTES);
    if (!DECODED)
    {
        return std::unexpected(EncodingError(DECODED.error()));
    }
    IniFile result;
    result.document_ = IniDocument(DECODED->text);
    result.encoding_ = DECODED->encoding;
    return result;
}

std::expected<void, IniFileError> IniFile::Save(const std::filesystem::path& path) const
{
    const auto ENCODED = ini_encoding::Encode(document_.Serialize(), encoding_);
    if (!ENCODED)
    {
        return std::unexpected(EncodingError(ENCODED.error()));
    }
    if (ENCODED->size() > MaxBytes)
    {
        return std::unexpected(IniFileError::too_large);
    }
    auto staged = staged_file::File::Create(path);
    if (!staged)
    {
        return std::unexpected(staged.error() == staged_file::Error::invalid_path
                                   ? IniFileError::replace_failed
                                   : IniFileError::open_failed);
    }
    std::ofstream file(staged->Path(), std::ios::binary | std::ios::trunc);
    if (!file)
    {
        return std::unexpected(IniFileError::open_failed);
    }
    if (!ENCODED->empty())
    {
        file.write(reinterpret_cast<const char*>(ENCODED->data()), static_cast<std::streamsize>(ENCODED->size()));
    }
    file.close();
    if (!file)
    {
        return std::unexpected(IniFileError::write_failed);
    }
    if (!staged->Commit())
    {
        return std::unexpected(IniFileError::replace_failed);
    }
    return {};
}
