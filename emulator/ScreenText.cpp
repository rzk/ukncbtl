/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "ScreenText.h"
#include "util/UkncCharset.h"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
namespace screen_text {
namespace {
constexpr std::size_t SCREEN_WIDTH = 640;
constexpr std::size_t GLYPH_WIDTH = 8;
constexpr std::size_t GLYPH_HEIGHT = 11;
constexpr std::size_t GLYPH_PIXELS = (SCREEN_WIDTH * (GLYPH_HEIGHT - 1)) + GLYPH_WIDTH;

uint8_t recognize_glyph(std::span<const uint8_t> fontcur, std::span<const uint8_t> fontstd,
    std::span<const uint32_t> pixels)
{
    int16_t bestmatch = -32767;
    uint8_t bestchar = 0;
    for (uint8_t charidx = 0; charidx < FontSize / GLYPH_HEIGHT; ++charidx)
    {
        int16_t matchcur = 0;
        int16_t matchstd = 0;
        for (std::size_t y = 0; y < GLYPH_HEIGHT; ++y)
        {
            const auto FONT_OFFSET = (charidx * GLYPH_HEIGHT) + y;
            const auto FONTCURDATA = fontcur[FONT_OFFSET];
            const auto FONTSTDDATA = fontstd[FONT_OFFSET];
            for (std::size_t x = 0; x < GLYPH_WIDTH; ++x)
            {
                const auto COLOR = pixels[(y * SCREEN_WIDTH) + x];
                int sum = (COLOR & 0xff) + ((COLOR >> 8) & 0xff) + ((COLOR >> 16) & 0xff);
                uint8_t fontcurbit = (FONTCURDATA >> x) & 1;
                uint8_t fontstdbit = (FONTSTDDATA >> x) & 1;
                if (sum > 384)
                {
                    matchcur += fontcurbit;  matchstd += fontstdbit;
                }
                else
                {
                    matchcur -= fontcurbit;  matchstd -= fontstdbit;
                }
            }
        }
        if (matchcur > bestmatch)
        {
            bestmatch = matchcur;
            bestchar = charidx;
        }
        if (matchstd > bestmatch)
        {
            bestmatch = matchstd;
            bestchar = charidx;
        }
    }

    return 0x20 + bestchar;
}
}

std::optional<uint8_t> Recognize(std::span<const uint8_t> fontcur, std::span<const uint8_t> fontstd,
    std::span<const uint32_t> pixels)
{
    if (fontcur.size() < FontSize || fontstd.size() < FontSize || pixels.size() < GLYPH_PIXELS)
    {
        return std::nullopt;
    }
    return recognize_glyph(fontcur, fontstd, pixels);
}

bool Convert(std::span<const uint8_t> current, std::span<const uint8_t> standard,
    std::span<const uint32_t> pixels, std::span<uint8_t> output)
{
    if (current.size() < FontSize || standard.size() < FontSize ||
        pixels.size() < FrameSize || output.size() < OutputSize)
    {
        return false;
    }
    std::size_t index = 0;
    for (std::size_t row = 0; row < 26; ++row)
    {
        const std::size_t Y = (row * GLYPH_HEIGHT) + (row > 0 ? 1 : 0) + (row == 25 ? 1 : 0);
        for (std::size_t x = 0; x < SCREEN_WIDTH; x += GLYPH_WIDTH)
        {
            output[index++] = recognize_glyph(current, standard, pixels.subspan((Y * SCREEN_WIDTH) + x));
        }
        output[index++] = '\r';
        output[index++] = '\n';
    }
    output[index] = 0;
    return true;
}

std::string ToUtf8(std::span<const uint8_t> text)
{
    std::string result;
    result.reserve(text.size());
    for (const auto BYTE : text)
    {
        if (BYTE == 0U)
        {
            break;
        }
        const auto CH = uknc_charset::ToUnicode(BYTE);
        if (CH < 0x80)
        {
            result.push_back(static_cast<char>(CH));
        }
        else if (CH < 0x800)
        {
            result.push_back(static_cast<char>(0xc0 | (CH >> 6)));
            result.push_back(static_cast<char>(0x80 | (CH & 0x3f)));
        }
        else
        {
            result.push_back(static_cast<char>(0xe0 | (CH >> 12)));
            result.push_back(static_cast<char>(0x80 | ((CH >> 6) & 0x3f)));
            result.push_back(static_cast<char>(0x80 | (CH & 0x3f)));
        }
    }
    return result;
}
}
