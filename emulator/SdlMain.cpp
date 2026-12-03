/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "sdl/Startup.h"

#include <SDL3/SDL_main.h>
#include <cstdio>
#include <string_view>
#include <vector>

int main(int argc, char** argv)
{
    std::vector<std::string_view> arguments;
    for (int index = 1; index < argc; ++index)
    {
        arguments.emplace_back(argv[index]);
    }
    const auto OPTIONS = preview_options::Parse(arguments);
    if (!OPTIONS)
    {
        std::fputs(OPTIONS.error().c_str(), stderr);
        std::fputs("\nUse --help for usage.\n", stderr);
        return 2;
    }
    if (OPTIONS->help)
    {
        std::fputs("Usage: ukncbtl [--run|--paused] [--sound|--no-sound] [--fullscreen|--windowed]\n"
                   "  [--rom PATH] [--floppy 0..3 PATH] [--cartridge 1..2 PATH]\n"
                   "  [--floppy-read-only 0..3 PATH] [--hard-disk 1..2 PATH]\n"
                   "  [--hard-disk-read-only 1..2 PATH] [--tape PATH] [--state PATH]\n"
                   "  [--boot 1..7] [--settings PATH]\n",
                   stdout);
        return 0;
    }
    return sdl_frontend::Run(*OPTIONS);
}
