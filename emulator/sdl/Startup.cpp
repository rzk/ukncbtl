/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Startup.h"

#include "Session.h"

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
        if (renderer) ImGui_ImplSDLRenderer3_Shutdown();
        if (platform) ImGui_ImplSDL3_Shutdown();
        if (ImGui::GetCurrentContext()) ImGui::DestroyContext();
    }
};

#ifdef UKNCBTL_TEST_HOOKS
bool WaitForStartupTestEvent(Uint32 type, const std::atomic<bool>& observed)
{
    SDL_Event event{};
    event.type = type;
    if (!SDL_PushEvent(&event)) return false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!observed.load() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    return observed.load();
}
#endif

} // namespace

namespace sdl_frontend
{
int Run(const preview_options::Options& options)
{
    UKNC_PROFILE_THREAD("SDL main");
    const bool smokeTest = options.smokeTest;
#ifdef UKNCBTL_TEST_HOOKS
    const bool testFrameAndPrinterFailure =
        smokeTest && SDL_getenv("UKNCBTL_TEST_FRAME_AND_PRINTER_FAILURE") != nullptr;
    const bool testStartupPump = smokeTest && SDL_getenv("UKNCBTL_TEST_STARTUP_PUMP") != nullptr;
    const bool testStartupQuit = testStartupPump && SDL_getenv("UKNCBTL_TEST_STARTUP_QUIT") != nullptr;
    const bool testStartupSettings = smokeTest && SDL_getenv("UKNCBTL_TEST_STARTUP_SETTINGS") != nullptr;
    const bool testStartupSettingsQuit =
        testStartupSettings && SDL_getenv("UKNCBTL_TEST_STARTUP_SETTINGS_QUIT") != nullptr;
    const bool testAudioStartupOverlap = smokeTest && SDL_getenv("UKNCBTL_TEST_AUDIO_STARTUP_OVERLAP") != nullptr;
#else
    constexpr bool testAudioStartupOverlap = false;
#endif
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        SDL_Log("SDL initialization failed: %s", SDL_GetError());
        return 1;
    }
    SdlRuntime sdl;
    sdl_display::CompletionWake completionWake;
    const auto notifyUi = completionWake.Notifier();
    preview_settings::Settings settings;
    std::optional<std::filesystem::path> settingsPath;
    std::string startupError;
    if (!smokeTest)
    {
        if (options.settingsFile)
            settingsPath = *options.settingsFile;
        else
        {
            // Keep the existing settings location so upgrades retain preferences and layout.
            const std::unique_ptr<char, decltype(&SDL_free)> directory(SDL_GetPrefPath("UKNCBTL", "SDL Preview"),
                                                                       SDL_free);
            if (directory) settingsPath = PathFromUtf8(directory.get()) / "settings.ini";
        }
        if (!settingsPath) startupError = "Could not locate application settings. Changes will not be saved.";
    }
    else
    {
        settings.keyboard = true;
        settings.spriteViewer = true;
        settings.tapeVisible = true;
        settings.mediaVisible = true;
    } // Exercise tool windows in the smoke test.
#ifdef UKNCBTL_TEST_HOOKS
    if (testStartupSettings)
    {
        if (!options.settingsFile) return 1;
        settingsPath = *options.settingsFile;
    }
    const Uint32 settingsEvent =
        testStartupSettings ? (testStartupSettingsQuit ? SDL_EVENT_QUIT : SDL_RegisterEvents(1)) : 0;
    const Uint32 startupEvent = testStartupPump ? (testStartupQuit ? SDL_EVENT_QUIT : SDL_RegisterEvents(1)) : 0;
    if ((testStartupSettings && !settingsEvent) || (testStartupPump && !startupEvent)) return 1;
    std::atomic<bool> observedSettingsEvent{false}, observedStartupEvent{false};
#endif
    const auto protectedPath = settingsPath.value_or(std::filesystem::path{});
    const auto loadSettings = [&]() -> std::expected<preview_settings::Settings, IniFileError> {
#ifdef UKNCBTL_TEST_HOOKS
        if (testStartupSettings && !WaitForStartupTestEvent(settingsEvent, observedSettingsEvent))
            return std::unexpected(IniFileError::read_failed);
#endif
        return preview_settings::Load(protectedPath);
    };
    background::Job<std::expected<preview_settings::Settings, IniFileError>> settingsWork(notifyUi);
    if (settingsPath)
    {
        try
        {
            settingsWork.Start(loadSettings);
        }
        catch (const std::system_error&)
        {
        } // The settings can still be read on the caller.
    }

    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("UKNCBTL", settings.windowWidth, settings.windowHeight,
                         SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN),
        SDL_DestroyWindow);
    if (!window)
    {
        SDL_Log("Window creation failed: %s", SDL_GetError());
        return 1;
    }
    const auto showWindow = [&] {
        if (smokeTest || !(SDL_GetWindowFlags(window.get()) & SDL_WINDOW_HIDDEN)) return true;
        if (SDL_ShowWindow(window.get())) return true;
        SDL_Log("Window could not be shown: %s", SDL_GetError());
        return false;
    };
    bool quitDuringStartup = false;
    std::stop_source stopStartupMedia;
    const auto observeStartupEvents = [&] {
        quitDuringStartup = quitDuringStartup || sdl_display::CloseRequested(*window);
        if (quitDuringStartup) stopStartupMedia.request_stop();
#ifdef UKNCBTL_TEST_HOOKS
        if (settingsEvent && SDL_HasEvent(settingsEvent)) observedSettingsEvent.store(true);
        if (startupEvent && SDL_HasEvent(startupEvent)) observedStartupEvent.store(true);
#endif
    };
    const auto waitForStartup = [&](const auto& work, const char* title) {
        if (!work.Pending() || work.Ready())
        {
            observeStartupEvents();
            return true;
        }
        (void)SDL_SetWindowTitle(window.get(), title);
        if (!showWindow()) return false;
        sdl_display::WaitForCompletion(
            completionWake, [&](auto timeout) { return work.WaitFor(timeout); }, observeStartupEvents);
        observeStartupEvents();
        (void)SDL_SetWindowTitle(window.get(), "UKNCBTL");
        return true;
    };
    CMotherboard board;
    media_slots::Slots media(board);
    preview_roms::Roms roms(board);
    preview_printer::Session printer(board);
    preview_tape::Session tape(board);
    const auto loadStartupMedia = [&]() -> std::expected<preview_media_restore::StartupMedia, std::string> {
#ifdef UKNCBTL_TEST_HOOKS
        if (testStartupPump && !WaitForStartupTestEvent(startupEvent, observedStartupEvent))
            return std::unexpected("Startup did not pump events.");
#endif
        return preview_media_restore::PrepareStartup(settings, options, roms, media, tape, protectedPath,
                                                     stopStartupMedia.get_token());
    };
    background::Job<std::expected<preview_media_restore::StartupMedia, std::string>> startupWork(notifyUi);
    const auto startMedia = [&] {
        if (settingsPath)
        {
            if (!waitForStartup(settingsWork, "UKNCBTL - Loading settings...")) return false;
            if (quitDuringStartup) return true;
            auto loaded = settingsWork.Pending() ? settingsWork.Take() : loadSettings();
            if (loaded)
            {
                if ((loaded->windowWidth != settings.windowWidth || loaded->windowHeight != settings.windowHeight) &&
                    !SDL_SetWindowSize(window.get(), loaded->windowWidth, loaded->windowHeight))
                {
                    SDL_Log("Could not restore window size: %s", SDL_GetError());
                }
                settings = std::move(*loaded);
            }
            else
            {
#ifdef UKNCBTL_TEST_HOOKS
                if (testStartupSettings) return false;
#endif
                settingsPath.reset();
                startupError = "Could not load application settings. Changes will not be saved.";
            }
        }
#ifdef UKNCBTL_TEST_HOOKS
        if (testStartupSettings)
        {
            int width = 0, height = 0;
            if (testStartupSettingsQuit || !observedSettingsEvent.load() || !SDL_SyncWindow(window.get()) ||
                !SDL_GetWindowSize(window.get(), &width, &height) || width != 1024 || height != 768 ||
                settings.uiScale != 125)
                return false;
        }
#endif
        if (!showWindow()) return false;
        if (options.fullscreen.value_or(false) && !SDL_SetWindowFullscreen(window.get(), true))
        {
            SDL_Log("Fullscreen request failed: %s", SDL_GetError());
            return false;
        }
        try
        {
            startupWork.Start(loadStartupMedia);
        }
        catch (const std::system_error&)
        {
        } // Retry on the caller if thread creation failed.
        return true;
    };

    // Start media early when settings are already available. Otherwise overlap
    // the settings read with renderer and ImGui backend initialization.
    const bool settingsInFlight = settingsWork.Pending() && !settingsWork.Ready();
    if (!settingsInFlight && !startMedia()) return 1;
    if (quitDuringStartup) return 0;

    const auto createRenderer = [&] {
        UKNC_PROFILE_SCOPE("Create SDL renderer");
        return SDL_CreateRenderer(window.get(), nullptr);
    };
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
        createRenderer(), SDL_DestroyRenderer);
    if (!renderer)
    {
        SDL_Log("Renderer creation failed: %s", SDL_GetError());
        return 1;
    }

    ImGuiRuntime gui;
    IMGUI_CHECKVERSION();
    if (!ImGui::CreateContext()) return 1;
    ImGui::GetIO().IniFilename = nullptr;
    gui.platform = ImGui_ImplSDL3_InitForSDLRenderer(window.get(), renderer.get());
    if (!gui.platform)
    {
        SDL_Log("ImGui SDL initialization failed");
        return 1;
    }
    gui.renderer = ImGui_ImplSDLRenderer3_Init(renderer.get());
    if (!gui.renderer)
    {
        SDL_Log("ImGui renderer initialization failed");
        return 1;
    }

    if (settingsInFlight && !startMedia()) return 1;
    if (quitDuringStartup) return 0;
    if (!ui_font::Install())
    {
        SDL_Log("Could not load the UI font.");
        return 1;
    }
    if (!ui_appearance::Apply(settings.uiTheme, settings.uiScale)) return 1;
    if (!settings.uiLayout.empty())
        ImGui::LoadIniSettingsFromMemory(settings.uiLayout.data(), settings.uiLayout.size());
    if (!waitForStartup(startupWork, "UKNCBTL - Loading media...")) return 1;
    std::expected<preview_media_restore::StartupMedia, std::string> startup;
    try
    {
        startup = startupWork.Pending() ? startupWork.Take() : loadStartupMedia();
    }
    catch (const std::exception& error)
    {
        SDL_Log("Could not prepare startup media: %s", error.what());
        return 1;
    }
    if (quitDuringStartup) return 0;
#ifdef UKNCBTL_TEST_HOOKS
    if (testStartupQuit) return 1;
#endif
    if (!startup)
    {
        SDL_Log("%s", startup.error().c_str());
        return 1;
    }
    const auto& restoreErrors = startup->restoreErrors;
    if (!restoreErrors.empty())
    {
        if (!startupError.empty()) startupError += "\n";
        startupError += "Could not restore saved media:";
        for (const auto& item : restoreErrors)
            startupError += "\n" + item;
        startupError += "\nThe saved paths are kept for the next launch.";
    }
    preview_debugger::Session debugger(board);
    if (smokeTest) debugger.CaptureComparison();
    for (const auto address : settings.cpuBreakpoints)
        if (address != BreakpointSet::NoBreakpoint)
            (void)debugger.Breakpoints(preview_debugger::Processor::cpu).Add(address);
    for (const auto address : settings.ppuBreakpoints)
        if (address != BreakpointSet::NoBreakpoint)
            (void)debugger.Breakpoints(preview_debugger::Processor::ppu).Add(address);
    board.Reset();
    board.SetSoundAY(settings.soundAY);
    board.SetSoundCovox(settings.soundCovox);
    board.SetMouse(settings.mouse);
    board.SetNetStation(settings.networkStation);
    if (smokeTest) debugger.SetHistoryEnabled(true);
    preview_snapshot::Session snapshots(board);
    sdl_audio::Playback audio(board);
    sdl_audio::AsyncDeviceOpen audioOpen(notifyUi);
    const bool initialSound = options.sound.value_or(settings.sound);
    const auto reportStartupAudioFailure = [&](const char* error) {
        SDL_Log("Audio unavailable: %s", error);
        if (!smokeTest && initialSound)
        {
            if (!startupError.empty()) startupError += "\n";
            startupError += "Audio is unavailable. Use Audio > Output to retry.";
        }
    };
    if (!StartAudioOpen(audioOpen, settings, SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK))
        reportStartupAudioFailure(SDL_GetError());
    if (smokeTest && !testAudioStartupOverlap)
    {
        if (!audioOpen.Pending() || !waitForStartup(audioOpen, "UKNCBTL - Opening audio output...")) return 1;
        if (quitDuringStartup) return 0;
        auto opened = audioOpen.Finish();
        if (!opened->prepared || !audio.Install(std::move(opened->prepared), settings.speed, settings.volume, false))
        {
            reportStartupAudioFailure(opened->error.empty() ? SDL_GetError() : opened->error.c_str());
            return 1;
        }
    }
    const SessionResources resources{
        .completionWake = completionWake,
        .settings = settings,
        .settingsPath = settingsPath,
        .protectedPath = protectedPath,
        .window = window.get(),
        .renderer = renderer.get(),
        .board = board,
        .media = media,
        .roms = roms,
        .printer = printer,
        .tape = tape,
        .debugger = debugger,
        .snapshots = snapshots,
        .audio = audio,
        .audioOpen = audioOpen,
    };
    const SmokeOptions smokeOptions{
        .enabled = smokeTest,
#ifdef UKNCBTL_TEST_HOOKS
        .frameAndPrinterFailure = testFrameAndPrinterFailure,
        .audioStartupOverlap = testAudioStartupOverlap,
#endif
    };
    Session session(resources, smokeOptions, initialSound, std::move(startupError));
    return session.Run(options, *startup);
}
} // namespace sdl_frontend
