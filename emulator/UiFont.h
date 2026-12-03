/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_UIFONT_H_INCLUDED
#define UKNCBTL_EMULATOR_UIFONT_H_INCLUDED
namespace ui_font
{
// Install the bundled font into the current ImGui context before the first frame.
[[nodiscard]] bool Install();
}

#endif // UKNCBTL_EMULATOR_UIFONT_H_INCLUDED
