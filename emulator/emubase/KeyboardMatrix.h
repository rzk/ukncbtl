/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_EMUBASE_KEYBOARDMATRIX_H_INCLUDED
#define UKNCBTL_EMULATOR_EMUBASE_KEYBOARDMATRIX_H_INCLUDED

#include <array>
#include <cstdint>

namespace image { class Reader; class Writer; }

class KeyboardMatrix
{
public:
    struct Scan
    {
        std::uint8_t code;
        bool notify;
    };

    void Reset();
    void SetKey(std::uint8_t code, bool pressed);
    [[nodiscard]] Scan ScanNext();
    [[nodiscard]] std::uint8_t ScannedKey() const { return scannedKey_; }

    void Save(image::Writer& writer) const;
    void Load(image::Reader& reader);

private:
    struct Row
    {
        std::uint8_t processed = 0;
        std::uint8_t keys = 0;
    };

    std::array<Row, 16> rows_{};
    std::uint8_t scannedKey_ = 0;
};

#endif // UKNCBTL_EMULATOR_EMUBASE_KEYBOARDMATRIX_H_INCLUDED
