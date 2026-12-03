/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "util/Profiler.h"
#include "ScreenScale.h"
#include "VideoDecoder.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace screen_scale {
namespace {
constexpr std::array<Mode, 8> modes{{
    {.width = 640, .height = 288, .description = L"640 x 288 Standard"},
    {.width = 640, .height = 432, .description = L"640 x 432 Upscaled to 1.5"},
    {.width = 640, .height = 576, .description = L"640 x 576 Interlaced"},
    {.width = 640, .height = 576, .description = L"640 x 576 Doubled"},
    {.width = 960, .height = 576, .description = L"960 x 576 Interlaced"},
    {.width = 960, .height = 720, .description = L"960 x 720, 4:3"},
    {.width = 1120, .height = 864, .description = L"1120 x 864 Interlaced"},
    {.width = 1280, .height = 864, .description = L"1280 x 864 Interlaced"},
}};

constexpr uint32_t AverageRgb(uint32_t a, uint32_t b)
{
    return ((a & 0xfefefeffU) + (b & 0xfefefeffU)) >> 1;
}

struct OutputRows
{
    struct InputBand { int begin, end, step; };

    uint32_t* bottom;
    std::ptrdiff_t stride;

    uint32_t* operator[](int bottomRow) const {
        return bottom + (bottomRow * stride);
    }

    // Keep writes moving forward through the destination in either layout.
    InputBand Traversal(int first, int end, int group) const
    {
        return stride > 0 ? InputBand{.begin = first, .end = end, .step = group} : InputBand{.begin = end - group, .end = first - group, .step = -group};
    }
};

static void PrepareScreenCopy(std::span<const uint32_t> source, OutputRows destination, int first, int end)
{
    if (destination.stride < 0)
    {
        const int UPPER_ROW = video::Height - end;
        std::copy_n(source.data() + (UPPER_ROW * video::Width), (end - first) * video::Width, destination[end - 1]);
        return;
    }
    for (int line = first; line < end; ++line)
    {
        const uint32_t* p_src = source.data() + (video::Width * (video::Height - 1 - line));
        std::copy_n(p_src, video::Width, destination[line]);
    }
}

// Upscale screen from height 288 to 432
static void PrepareScreenUpscale(std::span<const uint32_t> source, OutputRows destination, int first, int end)
{
    const auto [START, LIMIT, STEP] = destination.Traversal(first, end, 2);
    for (int line = START; line != LIMIT; line += STEP)
    {
        const auto LOWER = source.subspan((video::Height - 1 - line) * video::Width, video::Width);
        const auto UPPER = source.subspan((video::Height - 2 - line) * video::Width, video::Width);
        const int ROW = line / 2 * 3;
        std::ranges::copy(LOWER, destination[ROW]);
        std::ranges::transform(LOWER, UPPER, destination[ROW + 1], AverageRgb);
        std::ranges::copy(UPPER, destination[ROW + 2]);
    }
}

// Upscale screen to twice height with "interlaced" effect
static void PrepareScreenUpscale2(std::span<const uint32_t> source, OutputRows destination, int first, int end)
{
    const auto [START, LIMIT, STEP] = destination.Traversal(first, end, 1);
    for (int ukncline = START; ukncline != LIMIT; ukncline += STEP)
    {
        const uint32_t* psrc = source.data() + ((video::Height - 1 - ukncline) * video::Width);
        std::copy_n(psrc, video::Width, destination[ukncline * 2]);
        std::fill_n(destination[(ukncline * 2) + 1], video::Width, 0);
    }
}

// Upscale screen to twice height
static void PrepareScreenUpscale2d(std::span<const uint32_t> source, OutputRows destination, int first, int end)
{
    const auto [START, LIMIT, STEP] = destination.Traversal(first, end, 1);
    for (int ukncline = START; ukncline != LIMIT; ukncline += STEP)
    {
        const uint32_t* psrc = source.data() + ((video::Height - 1 - ukncline) * video::Width);
        std::copy_n(psrc, video::Width, destination[ukncline * 2]);
        std::copy_n(psrc, video::Width, destination[(ukncline * 2) + 1]);
    }
}

// Upscale screen width 640->960, height 288->720
static void PrepareScreenUpscale4(std::span<const uint32_t> source, OutputRows destination, int first, int end)
{
    const auto [START, LIMIT, STEP] = destination.Traversal(first, end, 2);
    for (int ukncline = START; ukncline != LIMIT; ukncline += STEP)
    {
        const uint32_t* psrc1 = source.data() + ((video::Height - 1 - ukncline) * video::Width);
        const uint32_t* psrc2 = psrc1 - video::Width;
        const int ROW = ukncline / 2 * 5;
        uint32_t* pdest0 = destination[ROW];
        uint32_t* pdest1 = destination[ROW + 1];
        uint32_t* pdest2 = destination[ROW + 2];
        uint32_t* pdest3 = destination[ROW + 3];
        uint32_t* pdest4 = destination[ROW + 4];
        for (int i = 0; i < video::Width / 2; i++)
        {
            uint32_t c1a = *(psrc1++);  uint32_t c1b = *(psrc1++);
            uint32_t c2a = *(psrc2++);  uint32_t c2b = *(psrc2++);
            uint32_t c1 = AverageRgb(c1a, c1b);
            uint32_t c2 = AverageRgb(c2a, c2b);
            uint32_t ca = AverageRgb(c1a, c2a);
            uint32_t cb = AverageRgb(c1b, c2b);
            uint32_t c  = AverageRgb(ca,  cb);
            (*pdest0++) = c1a;  (*pdest0++) = c1;  (*pdest0++) = c1b;
            (*pdest1++) = c1a;  (*pdest1++) = c1;  (*pdest1++) = c1b;
            (*pdest2++) = ca;   (*pdest2++) = c;   (*pdest2++) = cb;
            (*pdest3++) = c2a;  (*pdest3++) = c2;  (*pdest3++) = c2b;
            (*pdest4++) = c2a;  (*pdest4++) = c2;  (*pdest4++) = c2b;
        }
    }
}

// Upscale screen width 640->960, height 288->576 with "interlaced" effect
static void PrepareScreenUpscale3(std::span<const uint32_t> source, OutputRows destination, int first, int end)
{
    const auto [START, LIMIT, STEP] = destination.Traversal(first, end, 1);
    for (int ukncline = START; ukncline != LIMIT; ukncline += STEP)
    {
        const uint32_t* psrc = source.data() + ((video::Height - 1 - ukncline) * video::Width);
        uint32_t* pdest = destination[ukncline * 2];
        for (int i = 0; i < video::Width / 2; ++i)
        {
            const uint32_t C1 = *psrc++;
            const uint32_t C2 = *psrc++;
            *pdest++ = C1;
            *pdest++ = AverageRgb(C1, C2);
            *pdest++ = C2;
        }
        std::fill_n(destination[(ukncline * 2) + 1], 960, 0);
    }
}

// Upscale screen width 640->1120 (x1.75), height 288->864 (x3) with "interlaced" effect
static void PrepareScreenUpscale175(std::span<const uint32_t> source, OutputRows destination, int first, int end)
{
    const auto [START, LIMIT, STEP] = destination.Traversal(first, end, 1);
    for (int ukncline = START; ukncline != LIMIT; ukncline += STEP)
    {
        const uint32_t* psrc = source.data() + ((video::Height - 1 - ukncline) * video::Width);
        uint32_t* pdest1 = destination[ukncline * 3];
        uint32_t* pdest2 = destination[(ukncline * 3) + 1];
        for (int i = 0; i < video::Width / 4; i++)
        {
            uint32_t c1 = *(psrc++);
            uint32_t c2 = *(psrc++);
            uint32_t c3 = *(psrc++);
            uint32_t c4 = *(psrc++);

            *(pdest1++) = *(pdest2++) = c1;
            *(pdest1++) = *(pdest2++) = AverageRgb(c1, c2);
            *(pdest1++) = *(pdest2++) = c2;
            *(pdest1++) = *(pdest2++) = AverageRgb(c2, c3);
            *(pdest1++) = *(pdest2++) = c3;
            *(pdest1++) = *(pdest2++) = AverageRgb(c3, c4);
            *(pdest1++) = *(pdest2++) = c4;
        }
        std::fill_n(destination[(ukncline * 3) + 2], 1120, 0);
    }
}

// Upscale screen width 640->1280, height 288->864 with "interlaced" effect
static void PrepareScreenUpscale5(std::span<const uint32_t> source, OutputRows destination, int first, int end)
{
    const auto [START, LIMIT, STEP] = destination.Traversal(first, end, 1);
    for (int ukncline = START; ukncline != LIMIT; ukncline += STEP)
    {
        const uint32_t* psrc = source.data() + ((video::Height - 1 - ukncline) * video::Width);
        uint32_t* pdest = destination[ukncline * 3];
        uint32_t* pdest2 = destination[(ukncline * 3) + 1];
        for (int i = 0; i < video::Width; ++i)
        {
            const uint32_t COLOR = *psrc++;
            *pdest++ = COLOR;
            *pdest++ = COLOR;
            *pdest2++ = COLOR;
            *pdest2++ = COLOR;
        }
        std::fill_n(destination[(ukncline * 3) + 2], 1280, 0);
    }
}


std::size_t ModeIndex(int mode)
{
    return mode >= 0 && static_cast<std::size_t>(mode) < modes.size() ? static_cast<std::size_t>(mode) : 1;
}
}

std::span<const Mode> Modes() { return modes; }
const Mode& GetMode(int mode) { return modes[ModeIndex(mode)]; }

bool ApplyBand(int mode, std::span<const uint32_t> source, std::span<uint32_t> destination,
    int first, int end, RowOrder order)
{
    UKNC_PROFILE_SCOPE("Screen scale");
    const std::size_t INDEX = ModeIndex(mode);
    const auto& selected = modes[INDEX];
    if (first < 0 || end < first || end > video::Height || first % 2 != 0 || end % 2 != 0 ||
        source.size() < static_cast<std::size_t>(video::Width) * video::Height ||
        destination.size() < static_cast<std::size_t>(selected.width) * selected.height)
    {
        return false;
    }
    if (first == end)
    {
        return true;
    }

    const OutputRows ROWS = order == RowOrder::topDown
                                ? OutputRows{.bottom = destination.data() + ((selected.height - 1) * selected.width), .stride = -selected.width}
                                : OutputRows{.bottom = destination.data(), .stride = selected.width};
    switch (INDEX)
    {
    case 0: PrepareScreenCopy(source, ROWS, first, end); break;
    case 1: PrepareScreenUpscale(source, ROWS, first, end); break;
    case 2: PrepareScreenUpscale2(source, ROWS, first, end); break;
    case 3: PrepareScreenUpscale2d(source, ROWS, first, end); break;
    case 4: PrepareScreenUpscale3(source, ROWS, first, end); break;
    case 5: PrepareScreenUpscale4(source, ROWS, first, end); break;
    case 6: PrepareScreenUpscale175(source, ROWS, first, end); break;
    case 7: PrepareScreenUpscale5(source, ROWS, first, end); break;
    }
    return true;
}

bool Apply(int mode, std::span<const uint32_t> source, std::span<uint32_t> destination, RowOrder order)
{
    return ApplyBand(mode, source, destination, 0, video::Height, order);
}
}
