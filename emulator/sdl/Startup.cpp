/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Startup.h"

#include "Session.h"

#include "Replay.h"
#include "UiAppearance.h"
#include "UiFont.h"
#include "emubase/Board.h"
#include "emubase/Processor.h"
#include "util/Profiler.h"
#include "util/Utf8Path.h"
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <cstdio>
#include <stop_token>
#include <system_error>
#include <atomic>
#include <chrono>
#include <cwchar>
#include <exception>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>

void DebugLog(const wchar_t* message)
{
    std::fputws(message, stderr);
}

namespace
{
struct SdlRuntime
{
    ~SdlRuntime() { SDL_Quit(); }
};
struct ImGuiRuntime
{
    bool platform = false;
    bool renderer = false;
    ~ImGuiRuntime()
    {
        if (renderer)
        {
            ImGui_ImplSDLRenderer3_Shutdown();
        }
        if (platform)
        {
            ImGui_ImplSDL3_Shutdown();
        }
        if (ImGui::GetCurrentContext() != nullptr)
        {
            ImGui::DestroyContext();
        }
    }
};

#ifdef UKNCBTL_TEST_HOOKS
bool WaitForStartupTestEvent(Uint32 type, const std::atomic<bool>& observed)
{
    SDL_Event event{};
    event.type = type;
    if (!SDL_PushEvent(&event))
    {
        return false;
    }
    const auto DEADLINE = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!observed.load() && std::chrono::steady_clock::now() < DEADLINE)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return observed.load();
}
#endif

} // namespace

namespace sdl_frontend
{
int Run(const preview_options::Options& options)
{
    UKNC_PROFILE_THREAD("SDL main");
    const bool SMOKE_TEST = options.smokeTest;
    const bool RECORDING = options.recordReplay.has_value();
#ifdef UKNCBTL_TEST_HOOKS
    const bool TEST_FRAME_AND_PRINTER_FAILURE =
        SMOKE_TEST && SDL_getenv("UKNCBTL_TEST_FRAME_AND_PRINTER_FAILURE") != nullptr;
    const bool TEST_STARTUP_PUMP = SMOKE_TEST && SDL_getenv("UKNCBTL_TEST_STARTUP_PUMP") != nullptr;
    const bool TEST_STARTUP_QUIT = TEST_STARTUP_PUMP && SDL_getenv("UKNCBTL_TEST_STARTUP_QUIT") != nullptr;
    const bool TEST_STARTUP_SETTINGS = SMOKE_TEST && SDL_getenv("UKNCBTL_TEST_STARTUP_SETTINGS") != nullptr;
    const bool TEST_STARTUP_SETTINGS_QUIT =
        TEST_STARTUP_SETTINGS && SDL_getenv("UKNCBTL_TEST_STARTUP_SETTINGS_QUIT") != nullptr;
    const bool TEST_AUDIO_STARTUP_OVERLAP = SMOKE_TEST && SDL_getenv("UKNCBTL_TEST_AUDIO_STARTUP_OVERLAP") != nullptr;
#else
    constexpr bool TEST_AUDIO_STARTUP_OVERLAP = false;
#endif
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        SDL_Log("SDL initialization failed: %s", SDL_GetError());
        return 1;
    }
    SdlRuntime sdl;
    sdl_display::CompletionWake completion_wake;
    const auto NOTIFY_UI = completion_wake.Notifier();
    preview_settings::Settings settings;
    std::optional<std::filesystem::path> settings_path;
    std::string startup_error;
    if (RECORDING)
    {
        settings.mouse = replay::mouseEnabled;
        settings.sound = false;
    }
    else if (!SMOKE_TEST)
    {
        if (options.settingsFile)
        {
            settings_path = *options.settingsFile;
        }
        else
        {
            // Keep the existing settings location so upgrades retain preferences and layout.
            const std::unique_ptr<char, decltype(&SDL_free)> DIRECTORY(SDL_GetPrefPath("UKNCBTL", "SDL Preview"),
                                                                       SDL_free);
            if (DIRECTORY)
            {
                settings_path = PathFromUtf8(DIRECTORY.get()) / "settings.ini";
            }
        }
        if (!settings_path)
        {
            startup_error = "Could not locate application settings. Changes will not be saved.";
        }
    }
    else
    {
        settings.keyboard = true;
        settings.spriteViewer = true;
        settings.tapeVisible = true;
        settings.mediaVisible = true;
    } // Exercise tool windows in the smoke test.
#ifdef UKNCBTL_TEST_HOOKS
    if (TEST_STARTUP_SETTINGS)
    {
        if (!options.settingsFile)
        {
            return 1;
        }
        settings_path = *options.settingsFile;
    }
    const Uint32 SETTINGS_EVENT =
        TEST_STARTUP_SETTINGS ? (TEST_STARTUP_SETTINGS_QUIT ? SDL_EVENT_QUIT : SDL_RegisterEvents(1)) : 0;
    const Uint32 STARTUP_EVENT = TEST_STARTUP_PUMP ? (TEST_STARTUP_QUIT ? SDL_EVENT_QUIT : SDL_RegisterEvents(1)) : 0;
    if ((TEST_STARTUP_SETTINGS && (SETTINGS_EVENT == 0U)) || (TEST_STARTUP_PUMP && (STARTUP_EVENT == 0U)))
    {
        return 1;
    }
    std::atomic<bool> observed_settings_event{false}, observed_startup_event{false};
#endif
    const auto PROTECTED_PATH = settings_path.value_or(std::filesystem::path{});
    const auto LOAD_SETTINGS = [&]() -> std::expected<preview_settings::Settings, IniFileError> {
#ifdef UKNCBTL_TEST_HOOKS
        if (TEST_STARTUP_SETTINGS && !WaitForStartupTestEvent(SETTINGS_EVENT, observed_settings_event))
        {
            return std::unexpected(IniFileError::read_failed);
        }
#endif
        return preview_settings::Load(PROTECTED_PATH);
    };
    background::Job<std::expected<preview_settings::Settings, IniFileError>> settings_work(NOTIFY_UI);
    if (settings_path)
    {
        try
        {
            settings_work.Start(LOAD_SETTINGS);
        }
        catch (const std::system_error&)
        {
        } // The settings can still be read on the caller.
    }

    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> WINDOW(
        SDL_CreateWindow("UKNCBTL", settings.windowWidth, settings.windowHeight,
                         SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN),
        SDL_DestroyWindow);
    if (!WINDOW)
    {
        SDL_Log("Window creation failed: %s", SDL_GetError());
        return 1;
    }
    const auto SHOW_WINDOW = [&] {
        if (SMOKE_TEST || !(SDL_GetWindowFlags(WINDOW.get()) & SDL_WINDOW_HIDDEN))
        {
            return true;
        }
        if (SDL_ShowWindow(WINDOW.get()))
        {
            return true;
        }
        SDL_Log("Window could not be shown: %s", SDL_GetError());
        return false;
    };
    bool quit_during_startup = false;
    std::stop_source stop_startup_media;
    const auto OBSERVE_STARTUP_EVENTS = [&] {
        quit_during_startup = quit_during_startup || sdl_display::CloseRequested(*WINDOW);
        if (quit_during_startup)
        {
            stop_startup_media.request_stop();
        }
#ifdef UKNCBTL_TEST_HOOKS
        if (SETTINGS_EVENT && SDL_HasEvent(SETTINGS_EVENT))
        {
            observed_settings_event.store(true);
        }
        if (STARTUP_EVENT && SDL_HasEvent(STARTUP_EVENT))
        {
            observed_startup_event.store(true);
        }
#endif
    };
    const auto WAIT_FOR_STARTUP = [&](const auto& work, const char* title) {
        if (!work.Pending() || work.Ready())
        {
            OBSERVE_STARTUP_EVENTS();
            return true;
        }
        (void)SDL_SetWindowTitle(WINDOW.get(), title);
        if (!SHOW_WINDOW())
        {
            return false;
        }
        sdl_display::WaitForCompletion(
            completion_wake, [&](auto timeout) { return work.WaitFor(timeout); }, OBSERVE_STARTUP_EVENTS);
        OBSERVE_STARTUP_EVENTS();
        (void)SDL_SetWindowTitle(WINDOW.get(), "UKNCBTL");
        return true;
    };
    CMotherboard board;
    media_slots::Slots media(board);
    preview_roms::Roms roms(board);
    preview_printer::Session printer(board);
    preview_tape::Session tape(board);
    const auto LOAD_STARTUP_MEDIA = [&]() -> std::expected<preview_media_restore::StartupMedia, std::string> {
#ifdef UKNCBTL_TEST_HOOKS
        if (TEST_STARTUP_PUMP && !WaitForStartupTestEvent(STARTUP_EVENT, observed_startup_event))
        {
            return std::unexpected("Startup did not pump events.");
        }
#endif
        return preview_media_restore::PrepareStartup(settings, options, roms, media, tape, PROTECTED_PATH,
                                                     stop_startup_media.get_token());
    };
    background::Job<std::expected<preview_media_restore::StartupMedia, std::string>> startup_work(NOTIFY_UI);
    const auto START_MEDIA = [&] {
        if (settings_path)
        {
            if (!WAIT_FOR_STARTUP(settings_work, "UKNCBTL - Loading settings..."))
            {
                return false;
            }
            if (quit_during_startup)
            {
                return true;
            }
            auto loaded = settings_work.Pending() ? settings_work.Take() : LOAD_SETTINGS();
            if (loaded)
            {
                if ((loaded->windowWidth != settings.windowWidth || loaded->windowHeight != settings.windowHeight) &&
                    !SDL_SetWindowSize(WINDOW.get(), loaded->windowWidth, loaded->windowHeight))
                {
                    SDL_Log("Could not restore window size: %s", SDL_GetError());
                }
                settings = std::move(*loaded);
            }
            else
            {
#ifdef UKNCBTL_TEST_HOOKS
                if (TEST_STARTUP_SETTINGS)
                {
                    return false;
                }
#endif
                settings_path.reset();
                startup_error = "Could not load application settings. Changes will not be saved.";
            }
        }
#ifdef UKNCBTL_TEST_HOOKS
        if (TEST_STARTUP_SETTINGS)
        {
            int width = 0, height = 0;
            if (TEST_STARTUP_SETTINGS_QUIT || !observed_settings_event.load() || !SDL_SyncWindow(WINDOW.get()) ||
                !SDL_GetWindowSize(WINDOW.get(), &width, &height) || width != 1024 || height != 768 ||
                settings.uiScale != 125)
            {
                return false;
            }
        }
#endif
        if (!SHOW_WINDOW())
        {
            return false;
        }
        if (options.fullscreen.value_or(false) && !SDL_SetWindowFullscreen(WINDOW.get(), true))
        {
            SDL_Log("Fullscreen request failed: %s", SDL_GetError());
            return false;
        }
        try
        {
            startup_work.Start(LOAD_STARTUP_MEDIA);
        }
        catch (const std::system_error&)
        {
        } // Retry on the caller if thread creation failed.
        return true;
    };

    // Start media early when settings are already available. Otherwise overlap
    // the settings read with renderer and ImGui backend initialization.
    const bool SETTINGS_IN_FLIGHT = settings_work.Pending() && !settings_work.Ready();
    if (!SETTINGS_IN_FLIGHT && !START_MEDIA())
    {
        return 1;
    }
    if (quit_during_startup)
    {
        return 0;
    }

    const auto CREATE_RENDERER = [&] {
        UKNC_PROFILE_SCOPE("Create SDL renderer");
        return SDL_CreateRenderer(WINDOW.get(), nullptr);
    };
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> RENDERER(
        CREATE_RENDERER(), SDL_DestroyRenderer);
    if (!RENDERER)
    {
        SDL_Log("Renderer creation failed: %s", SDL_GetError());
        return 1;
    }

    ImGuiRuntime gui;
    IMGUI_CHECKVERSION();
    if (ImGui::CreateContext() == nullptr)
    {
        return 1;
    }
    ImGui::GetIO().IniFilename = nullptr;
    gui.platform = ImGui_ImplSDL3_InitForSDLRenderer(WINDOW.get(), RENDERER.get());
    if (!gui.platform)
    {
        SDL_Log("ImGui SDL initialization failed");
        return 1;
    }
    gui.renderer = ImGui_ImplSDLRenderer3_Init(RENDERER.get());
    if (!gui.renderer)
    {
        SDL_Log("ImGui renderer initialization failed");
        return 1;
    }

    if (SETTINGS_IN_FLIGHT && !START_MEDIA())
    {
        return 1;
    }
    if (quit_during_startup)
    {
        return 0;
    }
    if (!ui_font::Install())
    {
        SDL_Log("Could not load the UI font.");
        return 1;
    }
    if (!ui_appearance::Apply(settings.uiTheme, settings.uiScale))
    {
        return 1;
    }
    if (!settings.uiLayout.empty())
    {
        ImGui::LoadIniSettingsFromMemory(settings.uiLayout.data(), settings.uiLayout.size());
    }
    if (!WAIT_FOR_STARTUP(startup_work, "UKNCBTL - Loading media..."))
    {
        return 1;
    }
    std::expected<preview_media_restore::StartupMedia, std::string> startup;
    try
    {
        startup = startup_work.Pending() ? startup_work.Take() : LOAD_STARTUP_MEDIA();
    }
    catch (const std::exception& error)
    {
        SDL_Log("Could not prepare startup media: %s", error.what());
        return 1;
    }
    if (quit_during_startup)
    {
        return 0;
    }
#ifdef UKNCBTL_TEST_HOOKS
    if (TEST_STARTUP_QUIT)
    {
        return 1;
    }
#endif
    if (!startup)
    {
        SDL_Log("%s", startup.error().c_str());
        return 1;
    }
    const auto& restore_errors = startup->restoreErrors;
    if (!restore_errors.empty())
    {
        if (!startup_error.empty())
        {
            startup_error += '\n';
        }
        startup_error += "Could not restore saved media:";
        for (const auto& item : restore_errors)
        {
            startup_error += "\n" + item;
        }
        startup_error += "\nThe saved paths are kept for the next launch.";
    }
    preview_debugger::Session debugger(board);
    if (SMOKE_TEST)
    {
        debugger.CaptureComparison();
    }
    for (const auto ADDRESS : settings.cpuBreakpoints)
    {
        if (ADDRESS != BreakpointSet::NoBreakpoint)
        {
            (void)debugger.Breakpoints(preview_debugger::Processor::cpu).Add(ADDRESS);
        }
    }
    for (const auto ADDRESS : settings.ppuBreakpoints)
    {
        if (ADDRESS != BreakpointSet::NoBreakpoint)
        {
            (void)debugger.Breakpoints(preview_debugger::Processor::ppu).Add(ADDRESS);
        }
    }
    if (RECORDING)
    {
        replay::ConfigureBoard(board);
    }
    else
    {
        board.Reset();
        board.SetSoundAY(settings.soundAY);
        board.SetSoundCovox(settings.soundCovox);
        board.SetMouse(settings.mouse);
        board.SetNetStation(settings.networkStation);
    }
    if (SMOKE_TEST)
    {
        debugger.SetHistoryEnabled(true);
    }
    preview_snapshot::Session snapshots(board);
    sdl_audio::Playback audio(board);
    sdl_audio::AsyncDeviceOpen audio_open(NOTIFY_UI);
    const bool INITIAL_SOUND = options.sound.value_or(settings.sound);
    const auto REPORT_STARTUP_AUDIO_FAILURE = [&](const char* error) {
        SDL_Log("Audio unavailable: %s", error);
        if (!SMOKE_TEST && INITIAL_SOUND)
        {
            if (!startup_error.empty())
            {
                startup_error += '\n';
            }
            startup_error += "Audio is unavailable. Use Audio > Output to retry.";
        }
    };
    if (!RECORDING && !StartAudioOpen(audio_open, settings, SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK))
    {
        REPORT_STARTUP_AUDIO_FAILURE(SDL_GetError());
    }
    if (SMOKE_TEST && !TEST_AUDIO_STARTUP_OVERLAP)
    {
        if (!audio_open.Pending() || !WAIT_FOR_STARTUP(audio_open, "UKNCBTL - Opening audio output..."))
        {
            return 1;
        }
        if (quit_during_startup)
        {
            return 0;
        }
        auto opened = audio_open.Finish();
        if (!opened || !opened->prepared ||
            !audio.Install(std::move(opened->prepared), settings.speed, settings.volume, false))
        {
            REPORT_STARTUP_AUDIO_FAILURE(opened && !opened->error.empty() ? opened->error.c_str() : SDL_GetError());
            return 1;
        }
    }
    const SessionResources RESOURCES{
        .completionWake = completion_wake,
        .settings = settings,
        .settingsPath = settings_path,
        .protectedPath = PROTECTED_PATH,
        .window = WINDOW.get(),
        .renderer = RENDERER.get(),
        .board = board,
        .media = media,
        .roms = roms,
        .printer = printer,
        .tape = tape,
        .debugger = debugger,
        .snapshots = snapshots,
        .audio = audio,
        .audioOpen = audio_open,
    };
    const SmokeOptions SMOKE_OPTIONS{
        .enabled = SMOKE_TEST,
#ifdef UKNCBTL_TEST_HOOKS
        .frameAndPrinterFailure = TEST_FRAME_AND_PRINTER_FAILURE,
        .audioStartupOverlap = TEST_AUDIO_STARTUP_OVERLAP,
#endif
    };
    Session session(RESOURCES, SMOKE_OPTIONS, INITIAL_SOUND, std::move(startup_error));
    return session.Run(options, *startup);
}
} // namespace sdl_frontend
