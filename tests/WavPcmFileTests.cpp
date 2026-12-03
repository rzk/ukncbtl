#include <gtest/gtest.h>
#include "util/WavPcmFile.h"
#include <array>
#include <algorithm>
#include <tuple>
#include <cstdio>
#include <chrono>
#include <climits>
#include <filesystem>
#include <fstream>
#include <vector>
#include <cstdint>
#include <expected>
#include <ios>
#include <string>
#include <system_error>
#include <utility>

namespace {
void Put32(std::vector<uint8_t>& bytes, size_t pos, uint32_t value)
{
    for (int i = 0; i < 4; ++i)
    {
        bytes[pos + i] = static_cast<uint8_t>(value >> (8 * i));
    }
}
std::vector<uint8_t> Wave()
{
    const uint8_t RAW[] = {
        'R','I','F','F', 38,0,0,0, 'W','A','V','E',
        'f','m','t',' ', 16,0,0,0, 1,0, 1,0,
        0,0,0,0, 0,0,0,0, 1,0, 8,0,
        'd','a','t','a', 2,0,0,0, 0x80,0x81
    };
    std::vector<uint8_t> result(RAW, RAW + sizeof(RAW));
    Put32(result, 24, 96000);
    Put32(result, 28, 96000);
    return result;
}
bool Write(const std::filesystem::path& path, const std::vector<uint8_t>& bytes)
{
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file.write(reinterpret_cast<const char*>(bytes.data()), bytes.size()))
    {
        return false;
    }
    file.close();
    return !file.fail();
}
}

class WavFile : public testing::Test
{
protected:
    std::filesystem::path path;
    void SetUp() override
    {
        const auto SUFFIX = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        path = std::filesystem::temp_directory_path() / ("ukncbtl-wav-" + SUFFIX);
        path += std::filesystem::path(u8"-\u65e5\u672c.wav");
        std::ofstream file(path, std::ios::binary);
        ASSERT_TRUE(file);
    }
    void TearDown() override { std::error_code error; std::filesystem::remove(path, error); }
    void Store(const std::vector<uint8_t>& bytes) { ASSERT_TRUE(Write(path, bytes)); }
};
TEST_F(WavFile, HighRateEightBitDataStopsAtChunkAndRewinds)
{
    Store(Wave());
    auto wav = WavPcmFile::Open(path); ASSERT_TRUE(wav);
    EXPECT_EQ(96000, wav->Frequency()); EXPECT_EQ(2, wav->Length()); EXPECT_EQ(0, wav->Position());
    EXPECT_EQ(0x80000000U, wav->ReadOne());
    EXPECT_EQ(0x81000000U, wav->ReadOne());
    EXPECT_EQ(std::unexpected(WavError::end_of_data), wav->ReadOne());
    ASSERT_TRUE(wav->SetPosition(0));
    EXPECT_EQ(0x80000000U, wav->ReadOne());
    EXPECT_EQ(std::unexpected(WavError::invalid_position), wav->SetPosition(UINT_MAX));
    EXPECT_EQ(1, wav->Position());
    ASSERT_TRUE(wav->SetPosition(2)); EXPECT_EQ(std::unexpected(WavError::end_of_data), wav->ReadOne());
}
TEST_F(WavFile, UnknownOddChunksAndTrailingChunksAreSkipped)
{
    auto bytes = Wave();
    const std::vector<uint8_t> JUNK{'J','U','N','K',1,0,0,0,42,0};
    bytes.insert(bytes.begin() + 36, JUNK.begin(), JUNK.end());
    bytes.insert(bytes.end(), JUNK.begin(), JUNK.end());
    Put32(bytes, 4, static_cast<uint32_t>(bytes.size() - 8)); Store(bytes);
    auto wav = WavPcmFile::Open(path); ASSERT_TRUE(wav);
    EXPECT_EQ(2, wav->Length());
    EXPECT_EQ(0x80000000U, wav->ReadOne());
    EXPECT_EQ(0x81000000U, wav->ReadOne());
    EXPECT_EQ(std::unexpected(WavError::end_of_data), wav->ReadOne());
}
TEST_F(WavFile, ExtendedFormatAndBytesOutsideRiffAreAccepted)
{
    auto bytes = Wave(); bytes.insert(bytes.begin() + 36, {0,0});
    Put32(bytes,16,18); Put32(bytes,4,static_cast<uint32_t>(bytes.size()-8));
    bytes.insert(bytes.end(), {1,2,3}); Store(bytes);
    auto wav = WavPcmFile::Open(path); ASSERT_TRUE(wav); EXPECT_EQ(2, wav->Length());
}
class PcmFormats : public WavFile, public testing::WithParamInterface<int> {};
TEST_P(PcmFormats, SignedBoundariesLittleEndianAndFirstChannelOnly)
{
    const int BITS = GetParam(), SIZE = BITS / 8;
    for (int channels : {1,2,4})
    {
        auto bytes = Wave(); bytes.resize(44);
        bytes[22] = static_cast<uint8_t>(channels); bytes[32] = static_cast<uint8_t>(channels * SIZE);
        bytes[34] = static_cast<uint8_t>(BITS); Put32(bytes,28,96000 * channels * SIZE);
        std::vector<uint32_t> samples = BITS == 8 ? std::vector<uint32_t>{0,127,128,255} :
            BITS == 16 ? std::vector<uint32_t>{0x8000,0xffff,0,0x7fff,0x1234} :
                         std::vector<uint32_t>{0x80000000,0xffffffff,0,0x7fffffff,0x56781234};
        for (auto sample : samples)
        {
            for (int i = 0; i < SIZE; ++i)
            {
                bytes.push_back(static_cast<uint8_t>(sample >> (8 * i)));
            }
            for (int i = SIZE; i < SIZE * channels; ++i)
            {
                bytes.push_back(0x55);
            }
        }
        Put32(bytes,40,static_cast<uint32_t>(bytes.size()-44));
        if ((bytes.size() % 2) != 0U)
        {
            bytes.push_back(0);
        }
        Put32(bytes,4,static_cast<uint32_t>(bytes.size()-8)); Store(bytes);
        auto wav = WavPcmFile::Open(path); ASSERT_TRUE(wav);
        EXPECT_EQ(samples.size(), wav->Length());
        for (auto sample : samples)
        {
            EXPECT_EQ(BITS == 8 ? sample << 24 : BITS == 16 ? (sample << 16) ^ 0x80000000U
                                                            : sample ^ 0x80000000U,
                wav->ReadOne());
        }
        ASSERT_TRUE(wav->SetPosition(1));
        EXPECT_EQ(BITS == 8 ? samples[1] << 24 : BITS == 16 ? (samples[1] << 16) ^ 0x80000000U
                                                            : samples[1] ^ 0x80000000U,
            wav->ReadOne());
        ASSERT_TRUE(wav->SetPosition(0));
        std::vector<uint32_t> bulk(samples.size() + 1, 0xdeadbeef);
        const auto RESULT = wav->ReadSamples(bulk);
        ASSERT_FALSE(RESULT.error);
        ASSERT_EQ(RESULT.samples, samples.size());
        EXPECT_EQ(wav->Position(), samples.size());
        EXPECT_EQ(bulk.back(), 0xdeadbeef);
        for (std::size_t i = 0; i < samples.size(); ++i)
        {
            EXPECT_EQ(bulk[i], BITS == 8 ? samples[i] << 24 : BITS == 16 ? (samples[i] << 16) ^ 0x80000000U
                                                                         : samples[i] ^ 0x80000000U);
        }
        EXPECT_EQ(wav->ReadSamples(bulk).error, WavError::end_of_data);
    }
}
INSTANTIATE_TEST_SUITE_P(All, PcmFormats, testing::Values(8,16,32));

TEST_F(WavFile, BulkReadSpansChunksAndLeavesUnusedOutputUntouched)
{
    constexpr std::size_t SAMPLE_COUNT = 10001;
    auto bytes = Wave();
    bytes.resize(44);
    for (std::size_t i = 0; i < SAMPLE_COUNT; ++i)
    {
        bytes.push_back(static_cast<uint8_t>(i * 7));
    }
    bytes.insert(bytes.end(), {0, 'J', 'U', 'N', 'K', 0, 0, 0, 0});
    Put32(bytes, 4, static_cast<uint32_t>(bytes.size() - 8));
    Put32(bytes, 40, SAMPLE_COUNT);
    Store(bytes);
    auto wav = WavPcmFile::Open(path);
    ASSERT_TRUE(wav);
    EXPECT_FALSE(wav->ReadSamples({}).error);
    EXPECT_EQ(wav->Position(), 0U);
    std::vector<uint32_t> output(SAMPLE_COUNT + 2, 0xdeadbeef);
    ASSERT_TRUE(wav->SetPosition(3));
    const auto RESULT = wav->ReadSamples(output);
    ASSERT_FALSE(RESULT.error);
    ASSERT_EQ(RESULT.samples, SAMPLE_COUNT - 3);
    EXPECT_EQ(wav->Position(), SAMPLE_COUNT);
    for (std::size_t i = 0; i < RESULT.samples; ++i)
    {
        ASSERT_EQ(output[i], static_cast<uint32_t>(bytes[44 + 3 + i]) << 24);
    }
    EXPECT_EQ(output[RESULT.samples], 0xdeadbeef);
    EXPECT_EQ(wav->ReadSamples(output).error, WavError::end_of_data);
}

TEST_F(WavFile, BulkShortReadExposesOnlyCompleteInterleavedFrames)
{
    constexpr std::size_t STRIDE = 4;
    constexpr uint32_t START = 8192;
    auto bytes = Wave();
    bytes.resize(44 + 65536);
    bytes[22] = 2; // Stereo 16-bit PCM.
    bytes[32] = STRIDE;
    bytes[34] = 16;
    Put32(bytes, 28, 96000 * STRIDE);
    Put32(bytes, 4, static_cast<uint32_t>(bytes.size() - 8));
    Put32(bytes, 40, 65536);
    const auto OFFSET = 44 + (START * STRIDE);
    bytes[OFFSET + STRIDE] = 0x34;
    bytes[OFFSET + STRIDE + 1] = 0x12;
    Store(bytes);
    auto wav = WavPcmFile::Open(path);
    ASSERT_TRUE(wav);
    ASSERT_TRUE(wav->SetPosition(START));
    std::error_code error;
    std::filesystem::resize_file(path, OFFSET + (STRIDE * 2) + 1, error);
    if (error)
    {
        GTEST_SKIP() << "The filesystem could not resize an open file: " << error.message();
    }
    std::array<uint32_t, 4> output;
    output.fill(0xdeadbeef);
    const auto RESULT = wav->ReadSamples(output);
    EXPECT_EQ(RESULT.error, WavError::io_error);
    EXPECT_EQ(RESULT.samples, 2U);
    EXPECT_EQ(wav->Position(), START + 2);
    EXPECT_EQ(output, (std::array<uint32_t, 4>{0x80000000, 0x92340000, 0xdeadbeef, 0xdeadbeef}));
    ASSERT_TRUE(wav->SetPosition(START));
    EXPECT_EQ(wav->ReadOne(), 0x80000000U);
}
class BadWaveField : public WavFile, public testing::WithParamInterface<std::tuple<size_t,uint32_t>> {};
TEST_P(BadWaveField, RejectsMalformedHeader)
{
    auto bytes = Wave(); const auto [OFFSET,VALUE] = GetParam(); Put32(bytes,OFFSET,VALUE); Store(bytes);
    auto wav = WavPcmFile::Open(path); ASSERT_FALSE(wav); EXPECT_EQ(WavError::invalid_format,wav.error());
}
constexpr std::array<std::tuple<size_t, uint32_t>, 15> BAD_WAVE_FIELDS{{
    {0,0}, {8,0}, {4,3}, {4,UINT_MAX}, {4,39},
    {16,15}, {16,UINT_MAX}, {24,0}, {24,0x80000000}, {28,1},
    {32,0}, {32,0x00080011}, {32,0x00180003}, {32,0x00080002}, {40,UINT_MAX},
}};
INSTANTIATE_TEST_SUITE_P(All, BadWaveField, testing::ValuesIn(BAD_WAVE_FIELDS));
TEST_F(WavFile, EveryTruncatedPrefixIsRejected)
{
    const auto COMPLETE = Wave();
    for (size_t size = 0; size < COMPLETE.size(); ++size)
    {
        Store(std::vector<uint8_t>(COMPLETE.begin(),COMPLETE.begin()+size));
        EXPECT_FALSE(WavPcmFile::Open(path)) << size;
    }
}
TEST_F(WavFile, UnsupportedFormatHasDistinctError)
{
    auto bytes = Wave(); bytes[20] = 3; Store(bytes);
    auto wav = WavPcmFile::Open(path); ASSERT_FALSE(wav); EXPECT_EQ(WavError::unsupported_format,wav.error());
}
TEST_F(WavFile, ZeroChannelsAndInconsistentFrameSizeRejected)
{
    auto bytes = Wave(); bytes[22] = 0; Store(bytes); EXPECT_FALSE(WavPcmFile::Open(path));
    bytes = Wave(); bytes[22] = 3; Store(bytes); EXPECT_FALSE(WavPcmFile::Open(path));
    bytes = Wave(); bytes[22] = 2; bytes[32] = 2; Put32(bytes,28,192000);
    Put32(bytes,40,1); Store(bytes); EXPECT_FALSE(WavPcmFile::Open(path));
}
TEST_F(WavFile, MissingDuplicateAndOutOfOrderChunksRejected)
{
    for (int variant = 0; variant < 5; ++variant)
    {
        auto bytes = Wave();
        if (variant == 0)
        {
            bytes[12] = 'x';
        }
        if (variant == 1)
        {
            bytes[36] = 'x';
        }
        if (variant == 2) { auto copy = bytes; bytes.insert(bytes.end(),copy.begin()+12,copy.begin()+36); }
        if (variant == 3) { auto copy = bytes; bytes.insert(bytes.end(),copy.begin()+36,copy.end()); }
        if (variant == 4)
        {
            std::rotate(bytes.begin() + 12, bytes.begin() + 36, bytes.end());
        }
        Put32(bytes,4,static_cast<uint32_t>(bytes.size()-8)); Store(bytes);
        EXPECT_FALSE(WavPcmFile::Open(path)) << variant;
    }
}
TEST_F(WavFile, IncompleteChunkHeaderAndChunkBeyondRiffRejected)
{
    auto bytes = Wave(); bytes.push_back(0); Put32(bytes,4,39); Store(bytes);
    EXPECT_FALSE(WavPcmFile::Open(path));
    bytes = Wave(); Put32(bytes,40,3); Store(bytes); EXPECT_FALSE(WavPcmFile::Open(path));
}
TEST_F(WavFile, EmptyAndLegacyUnpaddedOddDataAccepted)
{
    for (int size : {0,1})
    {
        auto bytes = Wave(); bytes.resize(44+size); Put32(bytes,40,size); Put32(bytes,4,36+size); Store(bytes);
        auto wav = WavPcmFile::Open(path); ASSERT_TRUE(wav); EXPECT_EQ(size,wav->Length());
    }
}
TEST_F(WavFile, InvalidArgumentsAndOpenFailure)
{
    EXPECT_EQ(WavError::invalid_argument,WavPcmFile::Open({}).error());
    EXPECT_EQ(WavError::invalid_argument,WavPcmFile::Create({},44100).error());
    EXPECT_EQ(WavError::invalid_argument,WavPcmFile::Create(path,0).error());
    EXPECT_EQ(WavError::invalid_argument,WavPcmFile::Create(path,-1).error());
    ASSERT_TRUE(std::filesystem::remove(path)); EXPECT_EQ(WavError::open_failed,WavPcmFile::Open(path).error());
}
TEST_F(WavFile, RecordingOverwriteAppendAndCloseRoundTrip)
{
    auto wav = WavPcmFile::Create(path,44100); ASSERT_TRUE(wav);
    ASSERT_TRUE(wav->WriteOne(0x80123456)); ASSERT_TRUE(wav->WriteOne(0x81000000));
    ASSERT_TRUE(wav->SetPosition(0)); ASSERT_TRUE(wav->WriteOne(0x82000000)); EXPECT_EQ(2,wav->Length());
    ASSERT_TRUE(wav->SetPosition(2)); ASSERT_TRUE(wav->WriteOne(0xff000000));
    EXPECT_EQ(3,wav->Length()); EXPECT_EQ(3,wav->Position()); ASSERT_TRUE(wav->Close());
    auto read = WavPcmFile::Open(path); ASSERT_TRUE(read);
    EXPECT_EQ(44100,read->Frequency()); EXPECT_EQ(3,read->Length());
    EXPECT_EQ(0x82000000U, read->ReadOne());
    EXPECT_EQ(0x81000000U, read->ReadOne());
    EXPECT_EQ(0xff000000U, read->ReadOne());
}
TEST_F(WavFile, SyncProducesReadableSnapshotsAndPreservesWritePosition)
{
    auto writer = WavPcmFile::Create(path, 44100); ASSERT_TRUE(writer);
    for (int count = 0; count < 4; ++count)
    {
        ASSERT_TRUE(writer->Sync());
        EXPECT_EQ(writer->Position(), count);
        auto reader = WavPcmFile::Open(path); ASSERT_TRUE(reader);
        EXPECT_EQ(reader->Length(), count);
        for (int i = 0; i < count; ++i)
        {
            EXPECT_EQ(reader->ReadOne(), static_cast<uint32_t>(i + 1) << 24);
        }
        ASSERT_TRUE(reader->Close());
        ASSERT_TRUE(writer->WriteOne(static_cast<uint32_t>(count + 1) << 24));
    }
    ASSERT_TRUE(writer->SetPosition(1));
    ASSERT_TRUE(writer->Sync());
    EXPECT_EQ(writer->Position(), 1U);
    ASSERT_TRUE(writer->WriteOne(0xaa000000));
    ASSERT_TRUE(writer->Sync());
    auto reader = WavPcmFile::Open(path); ASSERT_TRUE(reader);
    EXPECT_EQ(reader->Length(), 4U);
    EXPECT_EQ(reader->ReadOne(), 0x01000000U);
    EXPECT_EQ(reader->ReadOne(), 0xaa000000U);
    EXPECT_EQ(reader->ReadOne(), 0x03000000U);
    EXPECT_EQ(reader->ReadOne(), 0x04000000U);
}
TEST_F(WavFile, DestructorFinalizesAndMoveTransfersOwnership)
{
    {
        auto original = WavPcmFile::Create(path,22050); ASSERT_TRUE(original);
        ASSERT_TRUE(original->WriteOne(0x80000000));
        auto moved = std::move(*original);
        ASSERT_TRUE(original->Close());
        EXPECT_EQ(std::unexpected(WavError::io_error),original->WriteOne(0));
        ASSERT_TRUE(moved.WriteOne(0xff000000));
    }
    auto read = WavPcmFile::Open(path); ASSERT_TRUE(read); EXPECT_EQ(2,read->Length());
}
TEST_F(WavFile, ModesClosedOperationsAndRepeatedClose)
{
    auto writer = WavPcmFile::Create(path,44100); ASSERT_TRUE(writer);
    EXPECT_EQ(std::unexpected(WavError::io_error),writer->ReadOne());
    EXPECT_EQ(std::unexpected(WavError::invalid_position),writer->SetPosition(1));
    ASSERT_TRUE(writer->Close()); ASSERT_TRUE(writer->Close());
    EXPECT_EQ(std::unexpected(WavError::io_error),writer->WriteOne(0));
    EXPECT_EQ(std::unexpected(WavError::io_error),writer->SetPosition(0));
    auto reader = WavPcmFile::Open(path); ASSERT_TRUE(reader);
    EXPECT_EQ(std::unexpected(WavError::io_error), reader->Sync());
    EXPECT_EQ(std::unexpected(WavError::io_error),reader->WriteOne(0));
    EXPECT_EQ(std::unexpected(WavError::end_of_data),reader->ReadOne());
    ASSERT_TRUE(reader->Close()); EXPECT_EQ(std::unexpected(WavError::io_error),reader->ReadOne());
}
TEST_F(WavFile, FinalHeaderAndOddPaddingMatchPhysicalSize)
{
    for (int count : {0,1,2,3})
    {
        auto wav = WavPcmFile::Create(path,44100); ASSERT_TRUE(wav);
        for (int i = 0; i < count; ++i)
        {
            ASSERT_TRUE(wav->WriteOne(0xab123456));
        }
        ASSERT_TRUE(wav->Close());
        std::ifstream file(path, std::ios::binary); ASSERT_TRUE(file);
        std::vector<uint8_t> bytes(48); file.read(reinterpret_cast<char*>(bytes.data()), bytes.size());
        const auto SIZE = static_cast<size_t>(file.gcount());
        EXPECT_EQ(44+count+(count&1),SIZE); EXPECT_EQ(36+count+(count&1),bytes[4]); EXPECT_EQ(count,bytes[40]);
        for (int i = 0; i < count; ++i)
        {
            EXPECT_EQ(0xab, bytes[44 + i]);
        }
        if ((count & 1) != 0)
        {
            EXPECT_EQ(0, bytes[44 + count]);
        }
    }
}
