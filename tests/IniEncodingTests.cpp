/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "util/IniDocument.h"
#include "util/IniEncoding.h"
#include <gtest/gtest.h>
#include <array>
#include <vector>
#include <cstdint>
#include <string>
#include <utility>

using namespace ini_encoding;

TEST(IniEncoding, DecodesKnownUtf8AndUtf16AndPreservesEncoding)
{
    const std::vector<std::uint8_t> UTF8{0x41, 0xc3, 0xa9, 0xe6, 0x97, 0xa5, 0xf0, 0x9f, 0x98, 0x80};
    const std::vector<std::uint8_t> UTF16{0xff, 0xfe, 0x41, 0, 0xe9, 0, 0xe5, 0x65, 0x3d, 0xd8, 0, 0xde};
    for (const auto& [BYTES, FORMAT] : std::array{
             std::pair{UTF8, Encoding::utf8}, std::pair{UTF16, Encoding::utf16_le}})
    {
        const auto DECODED = Decode(BYTES);
        ASSERT_TRUE(DECODED);
        EXPECT_EQ(DECODED->text, L"A\u00e9\u65e5\U0001f600");
        EXPECT_EQ(DECODED->encoding, FORMAT);
        const auto ENCODED = Encode(DECODED->text, FORMAT);
        ASSERT_TRUE(ENCODED);
        EXPECT_EQ(*ENCODED, BYTES);
    }
}

TEST(IniEncoding, Utf8BomAndEmptyInputsRoundTrip)
{
    for (const auto FORMAT : {Encoding::utf8, Encoding::utf8_bom, Encoding::utf16_le})
    {
        const auto BYTES = Encode(L"", FORMAT);
        ASSERT_TRUE(BYTES);
        const auto DECODED = Decode(*BYTES);
        ASSERT_TRUE(DECODED);
        EXPECT_EQ(DECODED->text, L"");
        EXPECT_EQ(DECODED->encoding, FORMAT);
    }
    const std::vector<std::uint8_t> BYTES{0xef, 0xbb, 0xbf, 0x61};
    const auto DECODED = Decode(BYTES);
    ASSERT_TRUE(DECODED);
    EXPECT_EQ(DECODED->text, L"a");
    EXPECT_EQ(DECODED->encoding, Encoding::utf8_bom);
    EXPECT_EQ(Encode(DECODED->text, DECODED->encoding).value(), BYTES);
}

TEST(IniEncoding, RejectsMalformedUtf8)
{
    const std::vector<std::vector<std::uint8_t>> BAD{
        {0x80}, {0xc0, 0x80}, {0xe0, 0x80, 0x80}, {0xed, 0xa0, 0x80},
        {0xf0, 0x80, 0x80, 0x80}, {0xf4, 0x90, 0x80, 0x80}, {0xf5, 0x80, 0x80, 0x80},
        {0xe2, 0x82}, {0xc2, 0x41}, {0xff}
    };
    for (const auto& bytes : BAD)
    {
        const auto DECODED = Decode(bytes);
        ASSERT_FALSE(DECODED);
        EXPECT_EQ(DECODED.error(), Error::invalid_text);
    }
}

TEST(IniEncoding, RejectsMalformedUtf16AndUnsupportedBoms)
{
    for (const auto& bytes : std::vector<std::vector<std::uint8_t>>{
             {0xff, 0xfe, 0x41}, {0xff, 0xfe, 0x00, 0xd8},
             {0xff, 0xfe, 0x00, 0xdc}, {0xff, 0xfe, 0x00, 0xd8, 0x41, 0x00}})
    {
        const auto DECODED = Decode(bytes);
        ASSERT_FALSE(DECODED);
        EXPECT_EQ(DECODED.error(), Error::invalid_text);
    }
    for (const auto& bytes : std::vector<std::vector<std::uint8_t>>{
             {0xfe, 0xff}, {0xff, 0xfe, 0x00, 0x00}, {0x00, 0x00, 0xfe, 0xff}})
    {
        const auto DECODED = Decode(bytes);
        ASSERT_FALSE(DECODED);
        EXPECT_EQ(DECODED.error(), Error::unsupported_encoding);
    }
}

TEST(IniEncoding, RejectsInvalidWideText)
{
    const std::wstring INVALID(1, static_cast<wchar_t>(0xd800));
    for (const auto FORMAT : {Encoding::utf8, Encoding::utf8_bom, Encoding::utf16_le})
    {
        const auto ENCODED = Encode(INVALID, FORMAT);
        ASSERT_FALSE(ENCODED);
        EXPECT_EQ(ENCODED.error(), Error::invalid_text);
    }
}

TEST(IniEncoding, DocumentUpdatePreservesUtf16AndUnicodePaths)
{
    const auto INITIAL = Encode(L"[UKNCBTL]\r\nPath=\u65e5\u672c/\U0001f600\r\n", Encoding::utf16_le);
    ASSERT_TRUE(INITIAL);
    const auto DECODED = Decode(*INITIAL);
    ASSERT_TRUE(DECODED);
    IniDocument document(DECODED->text);
    ASSERT_TRUE(document.Set(L"UKNCBTL", L"Sound", L"1"));
    const auto SAVED = Encode(document.Serialize(), DECODED->encoding);
    ASSERT_TRUE(SAVED);
    const auto REOPENED = Decode(*SAVED);
    ASSERT_TRUE(REOPENED);
    EXPECT_EQ(REOPENED->encoding, Encoding::utf16_le);
    EXPECT_EQ(IniDocument(REOPENED->text).Get(L"UKNCBTL", L"Path"), L"\u65e5\u672c/\U0001f600");
    EXPECT_EQ(IniDocument(REOPENED->text).Get(L"UKNCBTL", L"Sound"), L"1");
}
