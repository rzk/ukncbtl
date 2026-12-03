/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "PreviewOptions.h"
#include "util/Utf8Path.h"
#include <cstddef>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <utility>

std::expected<preview_options::Options, std::string> preview_options::Parse(std::span<const std::string_view> args)
{
    Options options;
    for (std::size_t i = 0; i < args.size(); ++i)
    {
        const auto ARG = args[i];
        if (ARG == "--help" || ARG == "-h")
        {
            options.help = true;
        }
        else if (ARG == "--smoke-test")
        {
            options.smokeTest = true;
        }
        else if (ARG == "--run")
        {
            options.run = true;
        }
        else if (ARG == "--paused")
        {
            options.run = false;
        }
        else if (ARG == "--sound")
        {
            options.sound = true;
        }
        else if (ARG == "--no-sound")
        {
            options.sound = false;
        }
        else if (ARG == "--fullscreen")
        {
            options.fullscreen = true;
        }
        else if (ARG == "--windowed")
        {
            options.fullscreen = false;
        }
        else if (ARG == "--boot")
        {
            if (++i == args.size() || args[i].size() != 1 || args[i][0] < '1' || args[i][0] > '7')
            {
                return std::unexpected("--boot requires a selection from 1 to 7");
            }
            options.boot = args[i][0] - '0';
        }
        else if (ARG == "--settings" || ARG == "--rom" || ARG == "--tape" || ARG == "--state" || ARG == "--floppy" || ARG == "--floppy-read-only" ||
            ARG == "--cartridge" || ARG == "--hard-disk" || ARG == "--hard-disk-read-only")
        {
            int slot = 0;
            const bool FLOPPY = ARG == "--floppy" || ARG == "--floppy-read-only";
            const bool HARD_DISK = ARG == "--hard-disk" || ARG == "--hard-disk-read-only";
            if (ARG != "--rom" && ARG != "--settings" && ARG != "--tape" && ARG != "--state")
            {
                if (++i == args.size() || args[i].size() != 1 || args[i][0] < (FLOPPY ? '0' : '1') ||
                    args[i][0] > (FLOPPY ? '3' : '2'))
                {
                    return std::unexpected(std::string(ARG) + " has an invalid slot");
                }
                slot = args[i][0] - (FLOPPY ? '0' : '1');
            }
            if (++i == args.size() || args[i].empty() || args[i].starts_with("--"))
            {
                return std::unexpected(std::string(ARG) + " requires a file path");
            }
            auto path = PathFromUtf8(args[i]);
            if (ARG == "--settings")
            {
                options.settingsFile = std::move(path);
            }
            else if (ARG == "--rom")
            {
                options.rom = std::move(path);
            }
            else if (ARG == "--tape")
            {
                options.tape = std::move(path);
            }
            else if (ARG == "--state")
            {
                options.state = std::move(path);
            }
            else if (FLOPPY)
            {
                options.floppies[slot] = std::move(path);
                options.floppyReadOnly[slot] = ARG == "--floppy-read-only";
            }
            else if (ARG == "--cartridge")
            {
                options.cartridges[slot] = std::move(path);
            }
            else if (HARD_DISK)
            {
                options.hardDisks[slot] = std::move(path);
                options.hardDiskReadOnly[slot] = ARG == "--hard-disk-read-only";
            }
        }
        else
        {
            return std::unexpected("Unknown option: " + std::string(ARG));
        }
    }
    if ((options.boot != 0) && options.run == false)
    {
        return std::unexpected("--boot cannot be combined with --paused");
    }
    if (options.state && ((options.boot != 0) || options.rom))
    {
        return std::unexpected("--state cannot be combined with --boot or --rom");
    }
    return options;
}

bool preview_options::StartRunning(const Options& options, bool autostart, bool restoreFailed)
{
    return options.smokeTest || options.boot != 0 || options.run.value_or(!options.state && autostart && !restoreFailed);
}
