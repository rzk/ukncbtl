/*  This file is part of UKNCBTL.
    UKNCBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    UKNCBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
UKNCBTL. If not, see <http://www.gnu.org/licenses/>. */

#include "WavPcmFile.h"
#include "Profiler.h"
#include "LittleEndian.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cstring>
#include <utility>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <memory>
#include <span>

namespace {
constexpr std::array<uint8_t, 4> riff{'R', 'I', 'F', 'F'};
constexpr std::array<uint8_t, 4> wave{'W', 'A', 'V', 'E'};
constexpr std::array<uint8_t, 4> formatId{'f', 'm', 't', ' '};
constexpr std::array<uint8_t, 4> dataId{'d', 'a', 't', 'a'};
constexpr uint16_t pcmFormat = 1;

template<int Bits>
uint32_t DecodeSample(std::span<const uint8_t> frame)
{
    if constexpr (Bits == 8)
    {
        return static_cast<uint32_t>(frame[0]) << 24;
    }
    else if constexpr (Bits == 16)
    {
        return (static_cast<uint32_t>(little_endian::read<uint16_t>(frame.first<2>())) << 16) ^ 0x80000000U;
    }
    else
    {
        return little_endian::read<uint32_t>(frame.first<4>()) ^ 0x80000000U;
    }
}
}

WavPcmFile::WavPcmFile(File file, int sampleFrequency, int bitsPerSample, int blockAlign,
                       uint32_t dataOffset, uint32_t dataSize, bool writing)
    : file_(std::move(file)), sampleFrequency_(sampleFrequency), bitsPerSample_(bitsPerSample),
      blockAlign_(blockAlign), dataOffset_(dataOffset), dataSize_(dataSize), writing_(writing)
{
}

WavPcmFile::~WavPcmFile()
{
    try
    {
        // Callers that need the finalization result use Close() explicitly.
        [[maybe_unused]] const auto RESULT = Close();
    }
    catch (...)
    {
        file_.reset();
    }
}

std::expected<WavPcmFile, WavError> WavPcmFile::Create(const std::filesystem::path& filename, int sampleRate)
{
    UKNC_PROFILE_SCOPE("Create WAV recording");
    if (filename.empty() || sampleRate <= 0)
    {
        return std::unexpected(WavError::invalid_argument);
    }
    auto file = std::make_unique<std::fstream>(filename, std::ios::binary | std::ios::in | std::ios::out | std::ios::trunc);
    if (!*file)
    {
        return std::unexpected(WavError::open_failed);
    }

    constexpr uint16_t CHANNELS = 1, BITS = 8, ALIGNMENT = 1;
    const uint32_t RATE = static_cast<uint32_t>(sampleRate);
    std::array<uint8_t, 44> header{};
    const auto BYTES = std::span{header};
    std::ranges::copy(riff, BYTES.first<riff.size()>().begin());
    std::ranges::copy(wave, BYTES.subspan<8, wave.size()>().begin());
    std::ranges::copy(formatId, BYTES.subspan<12, formatId.size()>().begin());
    little_endian::write<uint32_t>(BYTES.subspan<4, 4>(), 36);
    little_endian::write<uint32_t>(BYTES.subspan<16, 4>(), 16);
    little_endian::write<uint16_t>(BYTES.subspan<20, 2>(), pcmFormat);
    little_endian::write<uint16_t>(BYTES.subspan<22, 2>(), CHANNELS);
    little_endian::write<uint32_t>(BYTES.subspan<24, 4>(), RATE);
    little_endian::write<uint32_t>(BYTES.subspan<28, 4>(), RATE * ALIGNMENT);
    little_endian::write<uint16_t>(BYTES.subspan<32, 2>(), ALIGNMENT);
    little_endian::write<uint16_t>(BYTES.subspan<34, 2>(), BITS);
    std::ranges::copy(dataId, BYTES.subspan<36, dataId.size()>().begin());
    if (!file->write(reinterpret_cast<const char*>(header.data()), static_cast<std::streamsize>(header.size())))
    {
        return std::unexpected(WavError::io_error);
    }

    return WavPcmFile(std::move(file), sampleRate, BITS, ALIGNMENT,
                      static_cast<uint32_t>(header.size()), 0, true);
}

std::expected<WavPcmFile, WavError> WavPcmFile::Open(const std::filesystem::path& filename)
{
    UKNC_PROFILE_SCOPE("Open WAV playback");
    if (filename.empty())
    {
        return std::unexpected(WavError::invalid_argument);
    }
    auto file = std::make_unique<std::fstream>(filename, std::ios::binary | std::ios::in);
    if (!*file)
    {
        return std::unexpected(WavError::open_failed);
    }
    file->seekg(0, std::ios::end);
    const auto FILE_LENGTH = file->tellg();
    if (FILE_LENGTH < 0 || FILE_LENGTH > INT32_MAX)
    {
        return std::unexpected(WavError::io_error);
    }
    file->seekg(0, std::ios::beg);
    if (!*file)
    {
        return std::unexpected(WavError::io_error);
    }
    if (FILE_LENGTH < 12)
    {
        return std::unexpected(WavError::invalid_format);
    }

    std::array<uint8_t, 12> header{};
    if (!file->read(reinterpret_cast<char*>(header.data()), static_cast<std::streamsize>(header.size())))
    {
        return std::unexpected(WavError::io_error);
    }
    const auto HEADER = std::span{header};
    if (!std::ranges::equal(riff, HEADER.first<riff.size()>()) ||
        !std::ranges::equal(wave, HEADER.subspan<8, wave.size()>()))
    {
        return std::unexpected(WavError::invalid_format);
    }
    const uint32_t RIFF_SIZE = little_endian::read<uint32_t>(HEADER.subspan<4, 4>());
    if (RIFF_SIZE < 4 || RIFF_SIZE > static_cast<uint32_t>(FILE_LENGTH) - 8)
    {
        return std::unexpected(WavError::invalid_format);
    }

    const uint32_t STATED_SIZE = RIFF_SIZE + 8;
    uint32_t offset = static_cast<uint32_t>(header.size());
    uint32_t sample_frequency = 0, data_offset = 0, data_size = 0;
    uint16_t bits_per_sample = 0, block_align = 0;
    bool format_specified = false, data_specified = false;
    while (offset < STATED_SIZE)
    {
        std::array<uint8_t, 8> chunk{};
        if (STATED_SIZE - offset < chunk.size())
        {
            return std::unexpected(WavError::invalid_format);
        }
        if (!file->read(reinterpret_cast<char*>(chunk.data()), static_cast<std::streamsize>(chunk.size())))
        {
            return std::unexpected(WavError::io_error);
        }
        offset += static_cast<uint32_t>(chunk.size());
        const uint32_t CHUNK_SIZE = little_endian::read<uint32_t>(std::span{chunk}.subspan<4, 4>());
        if (CHUNK_SIZE > STATED_SIZE - offset)
        {
            return std::unexpected(WavError::invalid_format);
        }
        if (std::equal(formatId.begin(), formatId.end(), chunk.begin()))
        {
            std::array<uint8_t, 16> format{};
            if (format_specified || CHUNK_SIZE < format.size())
            {
                return std::unexpected(WavError::invalid_format);
            }
            if (!file->read(reinterpret_cast<char*>(format.data()), static_cast<std::streamsize>(format.size())))
            {
                return std::unexpected(WavError::io_error);
            }
            const auto FIELDS = std::span{format};
            const auto TYPE = little_endian::read<uint16_t>(FIELDS.subspan<0, 2>());
            const auto CHANNELS = little_endian::read<uint16_t>(FIELDS.subspan<2, 2>());
            sample_frequency = little_endian::read<uint32_t>(FIELDS.subspan<4, 4>());
            const auto BYTES_PER_SECOND = little_endian::read<uint32_t>(FIELDS.subspan<8, 4>());
            block_align = little_endian::read<uint16_t>(FIELDS.subspan<12, 2>());
            bits_per_sample = little_endian::read<uint16_t>(FIELDS.subspan<14, 2>());
            if (TYPE != pcmFormat)
            {
                return std::unexpected(WavError::unsupported_format);
            }
            if ((bits_per_sample != 8 && bits_per_sample != 16 && bits_per_sample != 32) ||
                CHANNELS == 0 || block_align == 0 || block_align > 16 ||
                block_align != CHANNELS * (bits_per_sample / 8) || sample_frequency == 0 ||
                sample_frequency > INT_MAX || static_cast<uint64_t>(sample_frequency) * block_align != BYTES_PER_SECOND)
            {
                return std::unexpected(WavError::invalid_format);
            }
            format_specified = true;
        }
        else if (std::equal(dataId.begin(), dataId.end(), chunk.begin()))
        {
            if (!format_specified || data_specified || CHUNK_SIZE % block_align != 0)
            {
                return std::unexpected(WavError::invalid_format);
            }
            data_specified = true;
            data_offset = offset;
            data_size = CHUNK_SIZE;
        }
        offset += CHUNK_SIZE;
        // Older emulator versions omitted padding on an odd-sized final data chunk.
        if (((CHUNK_SIZE & 1) != 0U) && offset < STATED_SIZE)
        {
            ++offset;
        }
        file->seekg(offset, std::ios::beg);
        if (!*file)
        {
            return std::unexpected(WavError::io_error);
        }
    }
    if (!format_specified || !data_specified)
    {
        return std::unexpected(WavError::invalid_format);
    }
    file->seekg(data_offset, std::ios::beg);
    if (!*file)
    {
        return std::unexpected(WavError::io_error);
    }
    return WavPcmFile(std::move(file), static_cast<int>(sample_frequency), bits_per_sample,
                      block_align, data_offset, data_size, false);
}

std::expected<void, WavError> WavPcmFile::SetPosition(uint32_t position)
{
    if (!file_)
    {
        return std::unexpected(WavError::io_error);
    }
    if (position > Length())
    {
        return std::unexpected(WavError::invalid_position);
    }
    const auto OFFSET = static_cast<uint64_t>(dataOffset_) + (static_cast<uint64_t>(position) * blockAlign_);
    if (OFFSET > INT32_MAX)
    {
        return std::unexpected(WavError::invalid_position);
    }
    file_->clear();
    if (writing_)
    {
        file_->seekp(static_cast<std::streamoff>(OFFSET), std::ios::beg);
    }
    else
    {
        file_->seekg(static_cast<std::streamoff>(OFFSET), std::ios::beg);
    }
    if (!*file_)
    {
        return std::unexpected(WavError::io_error);
    }
    position_ = position;
    return {};
}

std::expected<uint32_t, WavError> WavPcmFile::ReadOne()
{
    if (!file_ || writing_)
    {
        return std::unexpected(WavError::io_error);
    }
    if (position_ >= Length())
    {
        return std::unexpected(WavError::end_of_data);
    }
    std::array<uint8_t, 16> data{};
    if (!file_->read(reinterpret_cast<char*>(data.data()), blockAlign_))
    {
        return std::unexpected(WavError::io_error);
    }
    ++position_;
    switch (bitsPerSample_)
    {
    case 8: return DecodeSample<8>(data);
    case 16: return DecodeSample<16>(data);
    case 32: return DecodeSample<32>(data);
    default: return std::unexpected(WavError::invalid_format);
    }
}

WavReadResult WavPcmFile::ReadSamples(std::span<uint32_t> output)
{
    UKNC_PROFILE_SCOPE("Read WAV sample block");
    if (!file_ || writing_)
    {
        return {.samples = 0, .error = WavError::io_error};
    }
    if (output.empty())
    {
        return {};
    }
    if (position_ >= Length())
    {
        return {.samples = 0, .error = WavError::end_of_data};
    }

    std::array<uint8_t, 4096> bytes;
    const auto STRIDE = static_cast<std::size_t>(blockAlign_);
    const auto TARGET = (std::min)(output.size(), static_cast<std::size_t>(Length() - position_));
    WavReadResult result;
    while (result.samples < TARGET)
    {
        const auto COUNT = (std::min)(TARGET - result.samples, bytes.size() / STRIDE);
        file_->read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(COUNT * STRIDE));
        const auto COMPLETE = static_cast<std::size_t>(file_->gcount()) / STRIDE;
        auto samples = output.subspan(result.samples, COMPLETE);
        // Convert the first channel and skip the rest of each PCM frame.
        const auto CONVERT = [&](auto decode) {
            for (std::size_t i = 0; i < samples.size(); ++i)
            {
                samples[i] = decode(std::span<const uint8_t>{bytes}.subspan(i * STRIDE));
            }
        };
        switch (bitsPerSample_)
        {
        case 8: CONVERT(DecodeSample<8>); break;
        case 16: CONVERT(DecodeSample<16>); break;
        case 32: CONVERT(DecodeSample<32>); break;
        }
        result.samples += COMPLETE;
        position_ += static_cast<uint32_t>(COMPLETE);
        if (!*file_)
        {
            result.error = WavError::io_error;
            break;
        }
    }
    UKNC_PROFILE_VALUE(result.samples);
    return result;
}

std::expected<void, WavError> WavPcmFile::WriteOne(uint32_t value)
{
    const auto SAMPLE = static_cast<uint8_t>(value >> 24);
    return WriteSamples(std::span{&SAMPLE, 1});
}

uint32_t WavPcmFile::RecordingLimit() const
{
    return writing_ ? (INT32_MAX - dataOffset_ - 1) / blockAlign_ : 0;
}

std::expected<void, WavError> WavPcmFile::WriteSamples(std::span<const uint8_t> samples)
{
    if (!file_ || !writing_)
    {
        return std::unexpected(WavError::io_error);
    }
    if (samples.empty())
    {
        return {};
    }
    const auto LIMIT = RecordingLimit();
    if (position_ > LIMIT || samples.size() > LIMIT - position_)
    {
        return std::unexpected(WavError::invalid_position);
    }
    if (!file_->write(reinterpret_cast<const char*>(samples.data()), static_cast<std::streamsize>(samples.size())))
    {
        return std::unexpected(WavError::io_error);
    }
    position_ += static_cast<uint32_t>(samples.size());
    dataSize_ = (std::max)(dataSize_, position_ * blockAlign_);
    return {};
}

std::expected<void, WavError> WavPcmFile::Sync()
{
    if (!file_ || !writing_)
    {
        return std::unexpected(WavError::io_error);
    }
    UKNC_PROFILE_SCOPE("Sync WAV recording");
    bool ok = true;
    if ((dataSize_ & 1) != 0U)
    {
        const uint8_t PADDING = 0;
        file_->seekp(dataOffset_ + dataSize_, std::ios::beg);
        ok = static_cast<bool>(*file_) && static_cast<bool>(file_->write(reinterpret_cast<const char*>(&PADDING), 1));
    }
    std::array<uint8_t, 4> size_bytes{};
    little_endian::write<uint32_t>(size_bytes, 36 + dataSize_ + (dataSize_ & 1));
    if (ok) { file_->seekp(4, std::ios::beg); ok = static_cast<bool>(*file_); }
    if (ok)
    {
        ok = static_cast<bool>(file_->write(reinterpret_cast<const char*>(size_bytes.data()), size_bytes.size()));
    }
    little_endian::write<uint32_t>(size_bytes, dataSize_);
    if (ok) { file_->seekp(40, std::ios::beg); ok = static_cast<bool>(*file_); }
    if (ok)
    {
        ok = static_cast<bool>(file_->write(reinterpret_cast<const char*>(size_bytes.data()), size_bytes.size()));
    }
    if (ok) {
        file_->seekp(dataOffset_ + (static_cast<std::uint64_t>(position_) * blockAlign_), std::ios::beg);
        ok = static_cast<bool>(*file_);
    }
    if (ok) { file_->flush(); ok = static_cast<bool>(*file_); }
    return ok ? std::expected<void, WavError>{} : std::unexpected(WavError::io_error);
}

std::expected<void, WavError> WavPcmFile::Close()
{
    if (!file_)
    {
        return {};
    }
    bool ok = !writing_ || static_cast<bool>(Sync());
    file_->close();
    if (file_->fail())
    {
        ok = false;
    }
    file_.reset();
    return ok ? std::expected<void, WavError>{} : std::unexpected(WavError::io_error);
}
