/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_EMUBASE_BOARDTIMER_H_INCLUDED
#define UKNCBTL_EMULATOR_EMUBASE_BOARDTIMER_H_INCLUDED

#include <cstdint>

namespace image { class Reader; class Writer; }

class BoardTimer
{
public:
    void Reset();
    // True when the countdown requests a PPU interrupt.
    [[nodiscard]] bool Tick();
    void LatchExternalEvent() { flags_ |= 040; }

    std::uint16_t ReadValue();
    std::uint16_t ReadStatus();
    void SetReload(std::uint16_t value);
    void SetStatus(std::uint16_t value);

    [[nodiscard]] std::uint16_t Value() const { return value_; }
    [[nodiscard]] std::uint16_t Status() const { return flags_; }
    [[nodiscard]] std::uint16_t Reload() const { return reload_; }
    [[nodiscard]] std::uint16_t SoundMultiplier() const { return soundMultiplier_; }

    void SaveRegisters(image::Writer& writer) const;
    void LoadRegisters(image::Reader& reader);
    // The legacy board image stores the sound divider separately from the registers.
    void RestoreSoundMultiplier(std::uint16_t value) { soundMultiplier_ = value; }

private:
    std::uint16_t value_ = 0;
    std::uint16_t reload_ = 0;
    std::uint16_t flags_ = 0;
    std::uint16_t divider_ = 0;
    std::uint16_t soundMultiplier_ = 1;
};

#endif // UKNCBTL_EMULATOR_EMUBASE_BOARDTIMER_H_INCLUDED
