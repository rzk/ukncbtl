/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "ScreenText.h"
#include "ScreenTextCapture.h"
#include "emubase/Emubase.h"
#include <gtest/gtest.h>
#include <array>
#include <future>
#include <memory>
#include <string>
#include <utility>
#include <cstddef>
#include <cstdint>

void DebugLog(const wchar_t* /*unused*/)
{
}

TEST(ScreenTextPortable, ConvertsUkncCharactersToUtf8)
{
    const std::array<std::uint8_t, 8> INPUT{'A', 0xc1, 0xe1, 0x80, 0x9b, '\r', '\n', 0};
    const auto TEXT = screen_text::ToUtf8(INPUT);
    EXPECT_EQ(TEXT, "A\xd0\xb0\xd0\x90\xe2\x86\x91\xe2\x96\x91\r\n");
    EXPECT_TRUE(screen_text::ToUtf8({}).empty());
}

TEST(ScreenTextPortable, CapturesTwentySixRowsFromBoard)
{
    {
        CMotherboard board;
        board.Reset();
        const auto TEXT = screen_text::Capture(board);
        ASSERT_TRUE(TEXT);
        EXPECT_EQ(TEXT->size(), 26 * 82);
        for (std::size_t row = 0; row < 26; ++row)
        {
            EXPECT_EQ(TEXT->substr(row * 82, 80), std::string(80, ' '));
            EXPECT_EQ(TEXT->substr(row * 82 + 80, 2), "\r\n");
        }
    }
}

TEST(ScreenTextPortable, WorkerRecognizesDisplayAndFontsFromTheSameSnapshot)
{
    CMotherboard board;
    board.Reset();
    constexpr std::uint16_t DISPLAY_TAG = 0270, PIXEL_ADDRESS = 0x5000, GLYPH_ADDRESS = 0x6000;
    constexpr std::uint16_t FONT_TABLE = 014142 + (32 * 2);
    board.SetRAMWord(0, DISPLAY_TAG, PIXEL_ADDRESS);
    board.SetRAMWord(0, DISPLAY_TAG + 2, DISPLAY_TAG);
    board.SetRAMByte(2, PIXEL_ADDRESS, 0xa5);
    auto* ppu = board.GetPPUMemoryController();
    ppu->SetWord(FONT_TABLE + (('A' - ' ') * 2), false, GLYPH_ADDRESS);
    for (std::uint16_t row = 0; row < 11; ++row)
    {
        ppu->SetByte(GLYPH_ADDRESS + row, false, 0xa5);
    }

    auto input = std::make_unique<screen_text::CaptureInput>();
    screen_text::Capture(board, *input);
    auto recognition = std::async(std::launch::async, [input = std::move(input)] {
        return screen_text::Recognize(*input);
    });
    board.SetRAMByte(2, PIXEL_ADDRESS, 0);
    ppu->SetWord(FONT_TABLE + (('A' - ' ') * 2), false, 0);

    const auto TEXT = recognition.get();
    ASSERT_TRUE(TEXT);
    EXPECT_TRUE(TEXT->starts_with("A" + std::string(79, ' ') + "\r\n"));
    const auto CURRENT = screen_text::Capture(board);
    ASSERT_TRUE(CURRENT);
    EXPECT_TRUE(CURRENT->starts_with(std::string(80, ' ') + "\r\n"));
}
