/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "KeyboardMatrix.h"

#include "ImageSerialization.h"
#include <cstdint>

void KeyboardMatrix::Reset()
{
    scannedKey_ = 0;
    rows_.fill({});
    rows_[3].keys = 0xff;
}

void KeyboardMatrix::SetKey(std::uint8_t code, bool pressed)
{
    auto& row = rows_[code & 0xf];
    const auto BIT = 1U << ((code & 0x70) >> 4);
    if (pressed)
    {
        row.keys |= BIT;
    }
    else
    {
        row.keys &= ~BIT;
    }
}

KeyboardMatrix::Scan KeyboardMatrix::ScanNext()
{
    const auto CODE = scannedKey_++;
    auto& row = rows_[CODE & 0xf];
    if ((CODE & 0200) == 0)
    {
        const auto BIT = 1U << ((CODE & 0x70) >> 4);
        if ((row.processed == 0U) && ((row.keys & BIT) != 0U))
        {
            row.processed = 1;
            return {.code = CODE, .notify = true};
        }
    }
    else if ((row.processed != 0U) && row.keys == 0)
    {
        row.processed = 0;
        return {.code = static_cast<std::uint8_t>(CODE & 0x8f), .notify = true};
    }
    return {.code = CODE, .notify = false};
}

void KeyboardMatrix::Save(image::Writer& writer) const
{
    writer.byte(scannedKey_);
    for (const auto& row : rows_)
    {
        writer.byte(row.processed);
        writer.byte(row.keys);
    }
}

void KeyboardMatrix::Load(image::Reader& reader)
{
    scannedKey_ = reader.byte();
    for (auto& row : rows_)
    {
        row.processed = reader.byte();
        row.keys = reader.byte();
    }
}
