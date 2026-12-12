/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Replay.h"
#include "sdl/Startup.h"

#include <SDL3/SDL_main.h>
#include <cstddef>
#include <cstdio>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace
{
void PrintReplayResult(const replay::Verification& result, std::FILE* output)
{
    if (result)
    {
        std::fputs(std::format("Verified {} replay frames.\n", *result).c_str(), output);
        return;
    }
    const auto& failure = result.error();
    if (failure.frame != 0)
    {
        std::fputs(std::format("Replay frame {}: {}.\n", failure.frame, replay::Describe(failure.error)).c_str(), output);
    }
    else
    {
        std::fputs(std::format("Replay: {}.\n", replay::Describe(failure.error)).c_str(), output);
    }
    if (failure.divergence)
    {
        const auto& [expected, actual] = *failure.divergence;
        std::fputs(std::format("Expected CPU PC {:06o}, PPU PC {:06o}; actual CPU PC {:06o}, PPU PC {:06o}.\n"
                               "Checksums: CPU {}, PPU {}, RAM {}.\n",
                               expected.cpuPc, expected.ppuPc, actual.cpuPc, actual.ppuPc,
                               expected.cpu == actual.cpu ? "match" : "differ",
                               expected.ppu == actual.ppu ? "match" : "differ",
                               expected.ram == actual.ram ? "match" : "differ").c_str(), output);
    }
}

int VerifyReplays(const preview_options::Options& options)
{
    const auto& paths = options.verifyReplays;
    const auto results = replay::VerifyBatch(paths, options.replayJobs.value_or(1));
    if (paths.size() == 1)
    {
        PrintReplayResult(results.front(), results.front() ? stdout : stderr);
        return results.front() ? 0 : 1;
    }
    bool success = true;
    for (std::size_t index = 0; index < paths.size(); ++index)
    {
        const auto name = paths[index].u8string();
        std::fputs(std::format("{}: ", std::string(name.begin(), name.end())).c_str(), stdout);
        PrintReplayResult(results[index], stdout);
        success = success && results[index].has_value();
    }
    return success ? 0 : 1;
}
}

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
        std::fputs("  ukncbtl --record-replay PATH [--boot 1..7]\n"
                   "  ukncbtl --verify-replay PATH [PATH ...] [--jobs N]\n", stdout);
        return 0;
    }
    if (!OPTIONS->verifyReplays.empty())
    {
        return VerifyReplays(*OPTIONS);
    }
    return sdl_frontend::Run(*OPTIONS);
}
