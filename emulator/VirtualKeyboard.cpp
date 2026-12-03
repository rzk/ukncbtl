/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "VirtualKeyboard.h"
#include <array>
#include <string_view>
#include <utility>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace
{
using virtual_keyboard::Key;
constexpr auto keys = std::to_array<Key>({{.label = "K1", .scan = 0010, .width = 1, .row = 0}, {.label = "K2", .scan = 0011, .width = 1, .row = 0}, {.label = "K3", .scan = 0012, .width = 1, .row = 0}, {.label = "K4", .scan = 0014, .width = 1, .row = 0}, {.label = "K5", .scan = 0015, .width = 1, .row = 0},
    {.label = "POM", .scan = 0172, .width = 1.3F, .row = 0}, {.label = "UST", .scan = 0152, .width = 1.3F, .row = 0}, {.label = "ISP", .scan = 0151, .width = 1.3F, .row = 0}, {.label = "RESET", .scan = 0171, .width = 1.5F, .row = 0}, {.label = "STOP", .scan = 0004, .width = 1.3F, .row = 0},
    {.label = "AR2", .scan = 0006, .width = 1.2F, .row = 1}, {.label = ";", .scan = 0007, .width = 1, .row = 1}, {.label = "1", .scan = 0030, .width = 1, .row = 1}, {.label = "2", .scan = 0031, .width = 1, .row = 1}, {.label = "3", .scan = 0032, .width = 1, .row = 1}, {.label = "4", .scan = 0013, .width = 1, .row = 1},
    {.label = "5", .scan = 0034, .width = 1, .row = 1}, {.label = "6", .scan = 0035, .width = 1, .row = 1}, {.label = "7", .scan = 0016, .width = 1, .row = 1}, {.label = "8", .scan = 0017, .width = 1, .row = 1}, {.label = "9", .scan = 0177, .width = 1, .row = 1}, {.label = "0", .scan = 0176, .width = 1, .row = 1},
    {.label = "-", .scan = 0175, .width = 1, .row = 1}, {.label = "/", .scan = 0173, .width = 1, .row = 1}, {.label = "Back", .scan = 0132, .width = 1.6F, .row = 1}, {.label = "KP+", .scan = 0131, .width = 1.2F, .row = 1}, {.label = "KP-", .scan = 0025, .width = 1.2F, .row = 1}, {.label = "KP,", .scan = 0005, .width = 1.2F, .row = 1},
    {.label = "Tab", .scan = 0026, .width = 1.5F, .row = 2}, {.label = "J", .scan = 0027, .width = 1, .row = 2}, {.label = "C", .scan = 0050, .width = 1, .row = 2}, {.label = "U", .scan = 0051, .width = 1, .row = 2}, {.label = "K", .scan = 0052, .width = 1, .row = 2}, {.label = "E", .scan = 0033, .width = 1, .row = 2},
    {.label = "N", .scan = 0054, .width = 1, .row = 2}, {.label = "G", .scan = 0055, .width = 1, .row = 2}, {.label = "[", .scan = 0036, .width = 1, .row = 2}, {.label = "]", .scan = 0037, .width = 1, .row = 2}, {.label = "Z", .scan = 0157, .width = 1, .row = 2}, {.label = "H", .scan = 0156, .width = 1, .row = 2},
    {.label = "Hard", .scan = 0155, .width = 1.3F, .row = 2}, {.label = ":", .scan = 0174, .width = 1, .row = 2}, {.label = "Enter", .scan = 0153, .width = 1.8F, .row = 2}, {.label = "7", .scan = 0125, .width = 1, .row = 2}, {.label = "8", .scan = 0145, .width = 1, .row = 2}, {.label = "9", .scan = 0165, .width = 1, .row = 2},
    {.label = "Ctrl", .scan = 0046, .width = 1.6F, .row = 3, .sticky = true}, {.label = "F", .scan = 0047, .width = 1, .row = 3}, {.label = "Y", .scan = 0070, .width = 1, .row = 3}, {.label = "W", .scan = 0071, .width = 1, .row = 3}, {.label = "A", .scan = 0072, .width = 1, .row = 3}, {.label = "P", .scan = 0053, .width = 1, .row = 3},
    {.label = "R", .scan = 0074, .width = 1, .row = 3}, {.label = "O", .scan = 0075, .width = 1, .row = 3}, {.label = "L", .scan = 0056, .width = 1, .row = 3}, {.label = "D", .scan = 0057, .width = 1, .row = 3}, {.label = "V", .scan = 0137, .width = 1, .row = 3}, {.label = "\\", .scan = 0136, .width = 1, .row = 3},
    {.label = ".", .scan = 0135, .width = 1, .row = 3}, {.label = "4", .scan = 0130, .width = 1, .row = 3}, {.label = "5", .scan = 0150, .width = 1, .row = 3}, {.label = "6", .scan = 0170, .width = 1, .row = 3},
    {.label = "ALF", .scan = 0106, .width = 1.3F, .row = 4}, {.label = "GRAF", .scan = 0066, .width = 1.4F, .row = 4}, {.label = "Q", .scan = 0067, .width = 1, .row = 4}, {.label = "^", .scan = 0110, .width = 1, .row = 4}, {.label = "S", .scan = 0111, .width = 1, .row = 4}, {.label = "M", .scan = 0112, .width = 1, .row = 4},
    {.label = "I", .scan = 0073, .width = 1, .row = 4}, {.label = "T", .scan = 0114, .width = 1, .row = 4}, {.label = "X", .scan = 0115, .width = 1, .row = 4}, {.label = "B", .scan = 0076, .width = 1, .row = 4}, {.label = "@", .scan = 0077, .width = 1, .row = 4}, {.label = ",", .scan = 0117, .width = 1, .row = 4},
    {.label = "Left", .scan = 0116, .width = 1.3F, .row = 4}, {.label = "Up", .scan = 0154, .width = 1.2F, .row = 4}, {.label = "Right", .scan = 0133, .width = 1.5F, .row = 4}, {.label = "1", .scan = 0127, .width = 1, .row = 4}, {.label = "2", .scan = 0147, .width = 1, .row = 4}, {.label = "3", .scan = 0167, .width = 1, .row = 4},
    {.label = "Shift", .scan = 0105, .width = 1.8F, .row = 5, .sticky = true}, {.label = "FIKS", .scan = 0107, .width = 1.4F, .row = 5}, {.label = "Space", .scan = 0113, .width = 6, .row = 5}, {.label = "Shift", .scan = 0105, .width = 1.8F, .row = 5, .sticky = true},
    {.label = "Down", .scan = 0134, .width = 1.5F, .row = 5}, {.label = "0", .scan = 0126, .width = 1, .row = 5}, {.label = ".", .scan = 0146, .width = 1, .row = 5}, {.label = "KP Enter", .scan = 0166, .width = 2, .row = 5}});
}

std::span<const virtual_keyboard::Key> virtual_keyboard::Keys() { return keys; }

std::string virtual_keyboard::Label(const Key& key, Legend legend)
{
    constexpr auto CYRILLIC = std::to_array<std::pair<std::uint8_t, std::u8string_view>>({
        {0047, u8"\u0424"}, {0073, u8"\u0418"}, {0111, u8"\u0421"}, {0071, u8"\u0412"},
        {0051, u8"\u0423"}, {0072, u8"\u0410"}, {0053, u8"\u041f"}, {0074, u8"\u0420"},
        {0036, u8"\u0428"}, {0075, u8"\u041e"}, {0056, u8"\u041b"}, {0057, u8"\u0414"},
        {0115, u8"\u042c"}, {0114, u8"\u0422"}, {0037, u8"\u0429"}, {0157, u8"\u0417"},
        {0027, u8"\u0419"}, {0052, u8"\u041a"}, {0070, u8"\u042b"}, {0033, u8"\u0415"},
        {0055, u8"\u0413"}, {0112, u8"\u041c"}, {0050, u8"\u0426"}, {0110, u8"\u0427"},
        {0054, u8"\u041d"}, {0067, u8"\u042f"}, {0156, u8"\u0425"}, {0155, u8"\u042a"},
        {0137, u8"\u0416"}, {0136, u8"\u042d"}, {0076, u8"\u0411"}, {0077, u8"\u042e"}});
    if (legend == Legend::latin)
    {
        return key.label;
    }
    for (const auto& [SCAN, TEXT] : CYRILLIC)
    {
        if (SCAN == key.scan)
        {
            const std::string TRANSLATED(reinterpret_cast<const char*>(TEXT.data()), TEXT.size());
            return legend == Legend::both ? std::string(key.label) + "\n" + TRANSLATED : TRANSLATED;
        }
    }
    return key.label;
}

std::optional<virtual_keyboard::Event> virtual_keyboard::State::Press(const Key& key)
{
    if ((key.scan == 0U) || key.scan >= sticky_.size())
    {
        return std::nullopt;
    }
    if (key.sticky)
    {
        sticky_[key.scan] = !sticky_[key.scan];
        return Event{.scan = key.scan, .pressed = sticky_[key.scan]};
    }
    if (pointer_ != 0U)
    {
        return std::nullopt;
    }
    pointer_ = key.scan;
    return Event{.scan = key.scan, .pressed = true};
}

std::optional<virtual_keyboard::Event> virtual_keyboard::State::ReleasePointer()
{
    if (pointer_ == 0U)
    {
        return std::nullopt;
    }
    const auto SCAN = pointer_;
    pointer_ = 0;
    return Event{.scan = SCAN, .pressed = false};
}

void virtual_keyboard::State::Reset() { pointer_ = 0; sticky_.fill(false); }
bool virtual_keyboard::State::Down(std::uint8_t scan) const
{
    return (scan != 0U) && scan < sticky_.size() && (sticky_[scan] || pointer_ == scan);
}
