/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "VirtualKeyboard.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <string_view>

TEST(VirtualKeyboard, LayoutContainsValidKeysAndSeparateKeypadEnter)
{
    const auto KEYS = virtual_keyboard::Keys();
    EXPECT_GE(KEYS.size(), 75U);
    for (const auto& key : KEYS)
    {
        EXPECT_NE(key.scan, 0);
        EXPECT_LT(key.scan, 128);
        EXPECT_GT(key.width, 0);
        EXPECT_LT(key.row, 6U);
    }
    EXPECT_TRUE(std::ranges::any_of(KEYS, [](const auto& key) { return key.scan == 0153; }));
    EXPECT_TRUE(std::ranges::any_of(KEYS, [](const auto& key) { return key.scan == 0166; }));
}

TEST(VirtualKeyboard, PointerKeysAreHeldUntilRelease)
{
    virtual_keyboard::State state;
    const virtual_keyboard::Key a{.label = "A", .scan = 0072, .width = 1, .row = 0};
    const virtual_keyboard::Key b{.label = "B", .scan = 0076, .width = 1, .row = 0};
    const auto PRESS = state.Press(a);
    ASSERT_TRUE(PRESS); EXPECT_TRUE(PRESS->pressed); EXPECT_TRUE(state.Down(a.scan));
    EXPECT_FALSE(state.Press(b));
    const auto RELEASE = state.ReleasePointer();
    ASSERT_TRUE(RELEASE); EXPECT_EQ(RELEASE->scan, a.scan); EXPECT_FALSE(RELEASE->pressed);
    EXPECT_FALSE(state.Down(a.scan)); EXPECT_FALSE(state.ReleasePointer());
}

TEST(VirtualKeyboard, LegendsUsePhysicalUkNcPositionsAndPreserveSpecialKeys)
{
    using virtual_keyboard::Legend;
    const virtual_keyboard::Key LETTER{.label = "J", .scan = 0027, .width = 1, .row = 0};
    const auto UTF8 = [](std::u8string_view text) {
        return std::string(reinterpret_cast<const char*>(text.data()), text.size());
    };
    EXPECT_EQ(virtual_keyboard::Label(LETTER, Legend::latin), "J");
    EXPECT_EQ(virtual_keyboard::Label(LETTER, Legend::cyrillic), UTF8(u8"\u0419"));
    EXPECT_EQ(virtual_keyboard::Label(LETTER, Legend::both), "J\n" + UTF8(u8"\u0419"));
    const virtual_keyboard::Key SPECIAL{.label = "Ctrl", .scan = 0046, .width = 1, .row = 0, .sticky = true};
    EXPECT_EQ(virtual_keyboard::Label(SPECIAL, Legend::both), "Ctrl");
    EXPECT_EQ(virtual_keyboard::Label(SPECIAL, Legend::cyrillic), "Ctrl");
}

TEST(VirtualKeyboard, ModifiersLatchWhileOtherKeysArePressedAndResetTogether)
{
    virtual_keyboard::State state;
    const virtual_keyboard::Key SHIFT{.label = "Shift", .scan = 0105, .width = 1, .row = 0, .sticky = true};
    const virtual_keyboard::Key CTRL{.label = "Ctrl", .scan = 0046, .width = 1, .row = 0, .sticky = true};
    const virtual_keyboard::Key a{.label = "A", .scan = 0072, .width = 1, .row = 0};
    const auto SHIFT_PRESS = state.Press(SHIFT);
    ASSERT_TRUE(SHIFT_PRESS);
    ASSERT_TRUE(SHIFT_PRESS->pressed);
    const auto CTRL_PRESS = state.Press(CTRL);
    ASSERT_TRUE(CTRL_PRESS);
    ASSERT_TRUE(CTRL_PRESS->pressed);
    const auto A_PRESS = state.Press(a);
    ASSERT_TRUE(A_PRESS);
    ASSERT_TRUE(A_PRESS->pressed);
    ASSERT_TRUE(state.ReleasePointer());
    EXPECT_TRUE(state.Down(SHIFT.scan)); EXPECT_TRUE(state.Down(CTRL.scan));
    const auto SHIFT_RELEASE = state.Press(SHIFT);
    ASSERT_TRUE(SHIFT_RELEASE);
    ASSERT_FALSE(SHIFT_RELEASE->pressed);
    EXPECT_FALSE(state.Down(SHIFT.scan));
    state.Reset();
    EXPECT_FALSE(state.Down(CTRL.scan));
}
