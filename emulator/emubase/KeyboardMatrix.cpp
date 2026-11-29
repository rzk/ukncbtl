/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "KeyboardMatrix.h"

#include "ImageSerialization.h"

void KeyboardMatrix::Reset()
{
    scannedKey_ = 0;
    rows_.fill({});
    rows_[3].keys = 0xff;
}

void KeyboardMatrix::SetKey(std::uint8_t code, bool pressed)
{
    auto& row = rows_[code & 0xf];
    const auto bit = 1u << ((code & 0x70) >> 4);
    if (pressed) row.keys |= bit;
    else row.keys &= ~bit;
}

KeyboardMatrix::Scan KeyboardMatrix::ScanNext()
{
    const auto code = scannedKey_++;
    auto& row = rows_[code & 0xf];
    if ((code & 0200) == 0)
    {
        const auto bit = 1u << ((code & 0x70) >> 4);
        if (!row.processed && (row.keys & bit))
        {
            row.processed = 1;
            return {code, true};
        }
    }
    else if (row.processed && row.keys == 0)
    {
        row.processed = 0;
        return {static_cast<std::uint8_t>(code & 0x8f), true};
    }
    return {code, false};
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
