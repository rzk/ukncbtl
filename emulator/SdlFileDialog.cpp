/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "SdlFileDialog.h"
#include <SDL3/SDL_dialog.h>
#include <array>
#include <utility>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <variant>

bool sdl_file_dialog::State::Begin()
{
    const std::scoped_lock LOCK(mutex_);
    if (pending_ || result_)
    {
        return false;
    }
    pending_ = true;
    return true;
}

void sdl_file_dialog::State::Complete(Result result)
{
    {
        const std::scoped_lock LOCK(mutex_);
        if (!pending_)
        {
            return;
        }
        result_ = std::move(result);
        pending_ = false;
    }
    background::Signal(notify_);
}

std::optional<sdl_file_dialog::Result> sdl_file_dialog::State::Take()
{
    const std::scoped_lock LOCK(mutex_);
    auto result = std::move(result_);
    result_.reset();
    return result;
}

bool sdl_file_dialog::State::Pending() const
{
    const std::scoped_lock LOCK(mutex_);
    return pending_;
}

void sdl_file_dialog::DropBatch::Begin()
{
    path_.reset();
    rejected_ = false;
}

void sdl_file_dialog::DropBatch::Add(const char* path)
{
    if (rejected_)
    {
        return;
    }
    if ((path == nullptr) || ((*path) == 0) || path_)
    {
        path_.reset();
        rejected_ = true;
        return;
    }
    path_ = path;
}

std::optional<std::string> sdl_file_dialog::DropBatch::Finish()
{
    auto result = std::move(path_);
    path_.reset();
    return result;
}

namespace
{
struct Request {
    std::shared_ptr<sdl_file_dialog::State> state;
    sdl_file_dialog::Command command;
};

void SDLCALL OnDialog(void* userdata, const char* const* files, int filter)
{
    const std::unique_ptr<Request> REQUEST(static_cast<Request*>(userdata));
    try
    {
        const auto STATUS = (files == nullptr) ? sdl_file_dialog::Status::failed : (files[0] == nullptr) ? sdl_file_dialog::Status::canceled
                                                                                                         : sdl_file_dialog::Status::selected;
        REQUEST->state->Complete({.status = STATUS, .path = STATUS == sdl_file_dialog::Status::selected ? files[0] : "", .command = REQUEST->command, .filter = filter});
    }
    catch (...)
    {
        // Never let an exception cross SDL's C callback boundary.
        try {
            REQUEST->state->Complete({.status = sdl_file_dialog::Status::failed, .path = {}, .command = REQUEST->command});
        }
        catch (...) {}
    }
}
}

bool sdl_file_dialog::Open(const std::shared_ptr<State>& state, SDL_Window& window,
    media_slots::Kind kind, int slot, bool readOnly)
{
    if (!state)
    {
        return false;
    }
    auto request = std::make_unique<Request>(state, command::MountDisk{.kind = kind, .slot = slot, .readOnly = readOnly});
    if (!state->Begin())
    {
        return false;
    }
    static constexpr auto FILTERS = std::to_array<SDL_DialogFileFilter>({{.name = "Disk images", .pattern = "dsk;rtd;img;hdi"}, {.name = "All files", .pattern = "*"}});
    SDL_ShowOpenFileDialog(OnDialog, request.release(), &window, FILTERS.data(), static_cast<int>(FILTERS.size()), nullptr, false);
    return true;
}

bool sdl_file_dialog::SaveScreenshot(const std::shared_ptr<State>& state, SDL_Window& window)
{
    if (!state)
    {
        return false;
    }
    auto request = std::make_unique<Request>(state, command::SaveScreenshot{});
    if (!state->Begin())
    {
        return false;
    }
    static constexpr auto FILTERS = std::to_array<SDL_DialogFileFilter>({{.name = "PNG image", .pattern = "png"}, {.name = "BMP image", .pattern = "bmp"}});
    SDL_ShowSaveFileDialog(OnDialog, request.release(), &window, FILTERS.data(), static_cast<int>(FILTERS.size()), nullptr);
    return true;
}

bool sdl_file_dialog::OpenSnapshot(const std::shared_ptr<State>& state, SDL_Window& window)
{
    if (!state)
    {
        return false;
    }
    auto request = std::make_unique<Request>(state, command::LoadSnapshot{});
    if (!state->Begin())
    {
        return false;
    }
    static constexpr auto FILTERS = std::to_array<SDL_DialogFileFilter>({{.name = "UKNC state images", .pattern = "uknc"}, {.name = "All files", .pattern = "*"}});
    SDL_ShowOpenFileDialog(OnDialog, request.release(), &window, FILTERS.data(), static_cast<int>(FILTERS.size()), nullptr, false);
    return true;
}

bool sdl_file_dialog::SaveSnapshot(const std::shared_ptr<State>& state, SDL_Window& window)
{
    if (!state)
    {
        return false;
    }
    auto request = std::make_unique<Request>(state, command::SaveSnapshot{});
    if (!state->Begin())
    {
        return false;
    }
    static constexpr auto FILTERS = std::to_array<SDL_DialogFileFilter>({{.name = "UKNC state images", .pattern = "uknc"}, {.name = "All files", .pattern = "*"}});
    SDL_ShowSaveFileDialog(OnDialog, request.release(), &window, FILTERS.data(), static_cast<int>(FILTERS.size()), nullptr);
    return true;
}

bool sdl_file_dialog::OpenRom(const std::shared_ptr<State>& state, SDL_Window& window,
    std::variant<command::LoadSystemRom, command::LoadCartridge> rom)
{
    if (!state)
    {
        return false;
    }
    const auto* cartridge = std::get_if<command::LoadCartridge>(&rom);
    if ((cartridge != nullptr) && (cartridge->slot < 0 || cartridge->slot >= 2))
    {
        return false;
    }
    auto request = std::make_unique<Request>(state, std::visit([](auto value) -> Command { return value; }, rom));
    if (!state->Begin())
    {
        return false;
    }
    static constexpr auto FILTERS = std::to_array<SDL_DialogFileFilter>({{.name = "ROM images", .pattern = "bin;rom"}, {.name = "All files", .pattern = "*"}});
    SDL_ShowOpenFileDialog(OnDialog, request.release(), &window, FILTERS.data(), static_cast<int>(FILTERS.size()), nullptr, false);
    return true;
}

bool sdl_file_dialog::SaveDisk(const std::shared_ptr<State>& state, SDL_Window& window, int tracks)
{
    if (!state || (tracks != 40 && tracks != 80))
    {
        return false;
    }
    auto request = std::make_unique<Request>(state, command::CreateDisk{tracks});
    if (!state->Begin())
    {
        return false;
    }
    static constexpr auto FILTERS = std::to_array<SDL_DialogFileFilter>({{.name = "Floppy disk images", .pattern = "dsk"}});
    SDL_ShowSaveFileDialog(OnDialog, request.release(), &window, FILTERS.data(), static_cast<int>(FILTERS.size()), nullptr);
    return true;
}

bool sdl_file_dialog::SavePrinter(const std::shared_ptr<State>& state, SDL_Window& window)
{
    if (!state)
    {
        return false;
    }
    auto request = std::make_unique<Request>(state, command::SavePrinter{});
    if (!state->Begin())
    {
        return false;
    }
    static constexpr auto FILTERS = std::to_array<SDL_DialogFileFilter>({{.name = "Printer output", .pattern = "txt;log"}, {.name = "All files", .pattern = "*"}});
    SDL_ShowSaveFileDialog(OnDialog, request.release(), &window, FILTERS.data(), static_cast<int>(FILTERS.size()), nullptr);
    return true;
}

bool sdl_file_dialog::OpenTape(const std::shared_ptr<State>& state, SDL_Window& window)
{
    if (!state)
    {
        return false;
    }
    auto request = std::make_unique<Request>(state, command::OpenTape{});
    if (!state->Begin())
    {
        return false;
    }
    static constexpr auto FILTERS = std::to_array<SDL_DialogFileFilter>({{.name = "WAV audio", .pattern = "wav"}, {.name = "All files", .pattern = "*"}});
    SDL_ShowOpenFileDialog(OnDialog, request.release(), &window, FILTERS.data(), static_cast<int>(FILTERS.size()), nullptr, false);
    return true;
}

bool sdl_file_dialog::SaveTape(const std::shared_ptr<State>& state, SDL_Window& window)
{
    if (!state)
    {
        return false;
    }
    auto request = std::make_unique<Request>(state, command::CreateTape{});
    if (!state->Begin())
    {
        return false;
    }
    static constexpr auto FILTERS = std::to_array<SDL_DialogFileFilter>({{.name = "WAV audio", .pattern = "wav"}});
    SDL_ShowSaveFileDialog(OnDialog, request.release(), &window, FILTERS.data(), static_cast<int>(FILTERS.size()), nullptr);
    return true;
}

bool sdl_file_dialog::OpenSubtitles(const std::shared_ptr<State>& state, SDL_Window& window)
{
    if (!state)
    {
        return false;
    }
    auto request = std::make_unique<Request>(state, command::LoadSubtitles{});
    if (!state->Begin())
    {
        return false;
    }
    static constexpr auto FILTERS = std::to_array<SDL_DialogFileFilter>({{.name = "Disassembly listings", .pattern = "lst;txt"}, {.name = "All files", .pattern = "*"}});
    SDL_ShowOpenFileDialog(OnDialog, request.release(), &window, FILTERS.data(), static_cast<int>(FILTERS.size()), nullptr, false);
    return true;
}

bool sdl_file_dialog::SaveMemoryDump(const std::shared_ptr<State>& state, SDL_Window& window, preview_debugger::MemorySource source,
    std::uint16_t start, std::uint16_t end)
{
    if (!state || end <= start || source < preview_debugger::MemorySource::cpu || source > preview_debugger::MemorySource::rom)
    {
        return false;
    }
    auto request = std::make_unique<Request>(state, command::DumpMemory{.source = source, .start = start, .end = end});
    if (!state->Begin())
    {
        return false;
    }
    static constexpr auto FILTERS = std::to_array<SDL_DialogFileFilter>({{.name = "Binary memory dump", .pattern = "bin"}});
    SDL_ShowSaveFileDialog(OnDialog, request.release(), &window, FILTERS.data(), static_cast<int>(FILTERS.size()), nullptr);
    return true;
}

bool sdl_file_dialog::SaveDisplayList(const std::shared_ptr<State>& state, SDL_Window& window)
{
    if (!state)
    {
        return false;
    }
    auto request = std::make_unique<Request>(state, command::DumpDisplayList{});
    if (!state->Begin())
    {
        return false;
    }
    static constexpr auto FILTERS = std::to_array<SDL_DialogFileFilter>({{.name = "Text file", .pattern = "txt"}});
    SDL_ShowSaveFileDialog(OnDialog, request.release(), &window, FILTERS.data(), static_cast<int>(FILTERS.size()), nullptr);
    return true;
}

bool sdl_file_dialog::SaveConsoleLog(const std::shared_ptr<State>& state, SDL_Window& window)
{
    if (!state)
    {
        return false;
    }
    auto request = std::make_unique<Request>(state, command::SaveConsoleLog{});
    if (!state->Begin())
    {
        return false;
    }
    static constexpr auto FILTERS = std::to_array<SDL_DialogFileFilter>({{.name = "Text file", .pattern = "txt"}});
    SDL_ShowSaveFileDialog(OnDialog, request.release(), &window, FILTERS.data(), static_cast<int>(FILTERS.size()), nullptr);
    return true;
}

bool sdl_file_dialog::SaveTrace(const std::shared_ptr<State>& state, SDL_Window& window, std::uint16_t mask)
{
    if (!state || (mask == 0U))
    {
        return false;
    }
    auto request = std::make_unique<Request>(state, command::StartTrace{mask});
    if (!state->Begin())
    {
        return false;
    }
    static constexpr auto FILTERS = std::to_array<SDL_DialogFileFilter>({{.name = "Trace log", .pattern = "log;txt"}, {.name = "All files", .pattern = "*"}});
    SDL_ShowSaveFileDialog(OnDialog, request.release(), &window, FILTERS.data(), static_cast<int>(FILTERS.size()), nullptr);
    return true;
}
