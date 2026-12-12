/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_SDL_SESSION_H_INCLUDED
#define UKNCBTL_EMULATOR_SDL_SESSION_H_INCLUDED

#include "AsyncClipboard.h"
#include "AsyncDebuggerExport.h"
#include "AsyncDiskImage.h"
#include "AsyncDiskMount.h"
#include "AsyncRoms.h"
#include "AsyncScreenshot.h"
#include "AsyncSnapshot.h"
#include "AsyncSubtitles.h"
#include "AutoBoot.h"
#include "BackgroundJob.h"
#include "BoardExecution.h"
#include "DebuggerCommands.h"
#include "FramePacing.h"
#include "FrameWorker.h"
#include "MediaSlots.h"
#include "MouseInput.h"
#include "PreviewConsole.h"
#include "PreviewDebugger.h"
#include "PreviewMediaRestore.h"
#include "PreviewPrinter.h"
#include "PreviewRoms.h"
#include "PreviewSnapshot.h"
#include "PreviewSprite.h"
#include "PreviewTape.h"
#include "Replay.h"
#include "SdlAudio.h"
#include "SdlDisplay.h"
#include "SdlFileDialog.h"
#include "SdlKeyboard.h"
#include "SdlScreenRenderer.h"
#include "SdlShortcuts.h"
#include "SdlSprite.h"
#include "VideoDecoder.h"
#include "VirtualKeyboard.h"
#include "util/PathIdentity.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace sdl_frontend
{
bool StartAudioOpen(sdl_audio::AsyncDeviceOpen& audioOpen, const preview_settings::Settings& settings,
                    SDL_AudioDeviceID device);

// Owned by startup and valid for the entire session.
struct SessionResources
{
    sdl_display::CompletionWake& completionWake;
    preview_settings::Settings& settings;
    const std::optional<std::filesystem::path>& settingsPath;
    const std::filesystem::path& protectedPath;
    SDL_Window* window;
    SDL_Renderer* renderer;
    CMotherboard& board;
    media_slots::Slots& media;
    preview_roms::Roms& roms;
    preview_printer::Session& printer;
    preview_tape::Session& tape;
    preview_debugger::Session& debugger;
    preview_snapshot::Session& snapshots;
    sdl_audio::Playback& audio;
    sdl_audio::AsyncDeviceOpen& audioOpen;
};

struct SmokeOptions
{
    bool enabled;
    bool frameAndPrinterFailure = false;
    bool audioStartupOverlap = false;
};

class Session
{
  public:
    Session(SessionResources resources, SmokeOptions smokeOptions, bool initialSound, std::string startupError);
    int Run(const preview_options::Options& options, preview_media_restore::StartupMedia& startup);

  private:
    struct UiFrame
    {
        bool copyScreenshot = false;
        bool copyScreenText = false;
        std::vector<sdl_shortcuts::Action> shortcuts;
        bool toggleFullscreen = false;
        bool speedChanged = false;
        bool volumeChanged = false;
        std::optional<std::filesystem::path> screenshotPath;
        std::optional<debugger_commands::Inspect> debuggerInspection;
        std::vector<SDL_Event> mouseEvents;
        bool focusLost = false;
        bool backgroundCompletedDuringEvents = false;
        float menuHeight = 0, toolbarHeight = 0, statusHeight = 0;
    };

    struct ImGuiClipboard
    {
        explicit ImGuiClipboard(screenshot_clipboard::AsyncCopy& clipboard);
        ~ImGuiClipboard();

        ImGuiPlatformIO& io = ImGui::GetPlatformIO();
        decltype(io.Platform_SetClipboardTextFn) previousSetter = io.Platform_SetClipboardTextFn;
        void* previousUserData = io.Platform_ClipboardUserData;
    };

    class MemoryPanel
    {
    public:
        explicit MemoryPanel(background::Notify notify) : search_(std::move(notify)) {}
        [[nodiscard]] std::optional<debugger_commands::ReadMemoryPage> Draw(Session& session);
        void ShowAddress(Session& session, std::uint16_t address);
        bool StartSearch(Session& session, std::uint16_t address, std::uint16_t value,
                         preview_debugger::SearchDirection direction);
        bool CollectSearch(const Session& session);
        void DiscardSearch() { pendingSearch_.reset(); }
#ifdef UKNCBTL_TEST_HOOKS
        void SetAddress(std::uint16_t address) { WriteOctalAddress(address_, address); }
        [[nodiscard]] bool IsAtAddress(std::uint16_t address) const;
#endif

    private:
        struct SearchContext
        {
            preview_debugger::MemorySource source;
            bool bytes, hex;
            std::array<char, 16> address, value;
            bool operator==(const SearchContext&) const = default;
        };

        [[nodiscard]] SearchContext CurrentSearch(const Session& session) const;

        std::array<char, 16> address_{'0', '0', '0', '0', '0', '0', 0};
        std::array<char, 16> writeValue_{}, searchValue_{};
        std::array<char, 16> dumpStart_{'0', '0', '0', '0', '0', '0', 0};
        std::array<char, 16> dumpEnd_{'1', '7', '7', '7', '7', '7', 0};
        std::optional<SearchContext> pendingSearch_;
        std::string error_;
        bool open_ = false;
        background::Job<std::optional<std::uint16_t>> search_;
    };

    static void WriteOctalAddress(std::span<char, 16> text, std::uint16_t address);
    static int ConsoleHistoryCallback(ImGuiInputTextCallbackData* data);

    static bool ReservesPath(const auto& operation, const std::filesystem::path& path)
    {
        return operation.Pending() && path_identity::SameFile(path, operation.Path());
    }

    bool RunDebuggerCommand(const auto& command)
    {
        if (RunBoardOperation([&] {
                command();
                return true;
            }))
        {
            return true;
        }
        ReportDebuggerCommandFailure();
        return false;
    }

    enum class AudioOpenPurpose
    {
        startup,
        selection,
        recovery
    };
    void ReportActionError(std::string_view message);
    bool CaptureUiLayout(preview_settings::Settings& destination);

    bool RequestAudioOpen(SDL_AudioDeviceID device, AudioOpenPurpose purpose);
    void ReportStartupAudioFailure(const char* error);
    bool RunAudioOperation(std::function<bool()> operation);
    void ReportAudioError();
    bool CloseFailedAudio(const char* message);
    bool UpdateAudio(bool active, bool speedChanged, bool volumeChanged);
    void HandleAudioSubmissionFailure();
    void AudioRecoveryFailed();
    void StartAudioRecovery();
    void RefreshAudioDevices();
    bool CollectAudio();

    void QueueKey(sdl_keyboard::Source source, sdl_keyboard::Event event);
    void DeliverInput(const replay::Input& input);
    void ReleasePhysicalKeys();
    void ReleaseVirtualKeys();
    void ReleaseMouse();
    void ReleaseKeys();
    bool PollEvents(UiFrame& ui);

    bool IsSettingsFile(const std::filesystem::path& path);
    bool ConflictsWithOutputOrPendingFile(const std::filesystem::path& path);
    bool Conflicts(const std::filesystem::path& path);
    bool FlushFloppy();
    void ReportMountError(media_slots::Error error);
    void CollectFileOutputs();
    bool CollectMedia(media_slots::Kind diskKind);
    bool HandleFileSelection(UiFrame& ui);
    void HandleTraceSelection(const std::filesystem::path& path, const sdl_file_dialog::command::StartTrace& request);
    bool HandleExportSelection(const std::filesystem::path& path, const sdl_file_dialog::Command& request);
    bool HandleTapeSelection(const std::filesystem::path& path, preview_tape::FileMode mode);
    bool HandleDiskCreation(const std::filesystem::path& path, const sdl_file_dialog::command::CreateDisk& request);
    void HandlePrinterSelection(const std::filesystem::path& path);
    void HandleScreenshotSelection(const std::filesystem::path& path, int filter, UiFrame& ui);
    bool HandleSubtitleSelection(const std::filesystem::path& path);
    bool HandleSnapshotLoad(const std::filesystem::path& path);
    bool HandleSnapshotSave(const std::filesystem::path& path);
    bool HandleSystemRomSelection(const std::filesystem::path& path);
    bool HandleCartridgeSelection(const std::filesystem::path& path, const sdl_file_dialog::command::LoadCartridge& request);
    bool HandleDiskMount(const std::filesystem::path& path, const sdl_file_dialog::command::MountDisk& request);
    void EjectCartridge(int slot);
    void OpenCartridge(int slot);
    void EjectDisk(media_slots::Kind kind, int slot);
    void OpenDisk(media_slots::Kind kind, int slot, bool readOnly);

    bool StartScreenTextCopy();
    bool CollectClipboard([[maybe_unused]] bool duringFrame = false);
#ifdef UKNCBTL_TEST_HOOKS
    static bool ImageOnClipboard();
#endif
#ifdef UKNCBTL_TEST_HOOKS
    static bool ScreenTextOnClipboard();
#endif

    void StartMachine(frame_pacing::Clock::time_point now);
    bool RunFrame();
    bool RunBoardOperation(std::function<bool()> operation, [[maybe_unused]] bool gateForTest = true);
    void PauseMachine();
    bool ResetMachine();
    bool StartPrinter(const std::filesystem::path& path);
    bool StopPrinter();
    void ReportPrinterError();
    bool ToggleTape();
    bool RewindTape();
    bool SeekTape(std::uint32_t position);
    bool CloseTape();

    bool CaptureComparison();
    [[nodiscard]] debugger_commands::Result RunDebuggerRequest(debugger_commands::Command command, bool gateForTest = true);
    [[nodiscard]] bool PublishDebuggerInspection(debugger_commands::Result result);
    void ReportDebuggerCommandFailure();
    void StepMachine(bool over, frame_pacing::Clock::time_point now);
    preview_console::Action SubmitConsoleCommand(std::string_view command);
    bool StartTrace(const std::filesystem::path& path, std::uint16_t mask);
    bool ClearTrace();
    bool StopTrace();
    void DrawDebugger(UiFrame& ui, frame_pacing::Clock::time_point started);
    void DrawDebuggerControls(frame_pacing::Clock::time_point started);
    void DrawRegisters();
    void DrawBreakpoints(frame_pacing::Clock::time_point started);
    void DrawDisassembly(const CProcessor& processor, frame_pacing::Clock::time_point started);
    void DrawStack(const CProcessor& processor);
    void DrawPorts();
    void DrawInstructionHistory();
    void DrawDisplayList();
    void CopyValueMenu(std::uint16_t value, bool byteMode = false);
    void CopyAddressMenu(std::uint16_t address);
    void DrawConsole(frame_pacing::Clock::time_point started);

    void BeginGui(UiFrame& ui, frame_pacing::Clock::time_point started);
    void SelectScaleMode(int& mode, int& setting);
    void DrawMenu(UiFrame& ui, frame_pacing::Clock::time_point started);
    void DrawRecordingControls(UiFrame& ui);
    void DrawEmulatorMenu(UiFrame& ui, frame_pacing::Clock::time_point started);
    void DrawDisplayMenu(UiFrame& ui);
    void DrawDebugMenu();
    void DrawScreenshotMenu(UiFrame& ui);
    void DrawCartridgesMenu();
    void DrawDisksMenu();
    void DrawTapeMenu();
    void DrawBars(UiFrame& ui, frame_pacing::Clock::time_point started);

    void DrawMedia();
    void DrawKeyboard(bool focusLost);
    void DrawTape();
    bool DrawSprite(frame_pacing::Clock::time_point started);
    bool ReportDeviceFailures();
    bool DrawPopups();

    static void FinalizeGui();
    bool RenderFrame(UiFrame& ui, frame_pacing::Clock::time_point started);

#ifdef UKNCBTL_TEST_HOOKS
    bool PrepareSmokeTest();
    bool StartSmokeOutputs();
    bool PrepareSmokeFrame(UiFrame& ui);
    bool FileOutputPending();
    bool CheckSmokeDiskEject(media_slots::Kind diskKind);
    bool CheckSmokeCompletion(frame_pacing::Clock::time_point started);
#endif

    int Finish();

    const SessionResources resources;
    const SmokeOptions smokeOptions;
    const bool initialSound;
    const background::Notify notifyUi{resources.completionWake.Notifier()};
    std::string actionError;
    bool showActionError = !actionError.empty();
#ifdef UKNCBTL_TEST_HOOKS
    struct SmokeTest
    {
        const SmokeOptions options;
        const bool frameFailure =
            (options.enabled && SDL_getenv("UKNCBTL_TEST_FRAME_FAILURE") != nullptr) || options.frameAndPrinterFailure;
        const bool screenshotFailureExit =
            options.enabled && SDL_getenv("UKNCBTL_TEST_SCREENSHOT_FAILURE_EXIT") != nullptr;
        const bool screenshotErrorMerge =
            options.enabled && SDL_getenv("UKNCBTL_TEST_SCREENSHOT_ERROR_MERGE") != nullptr;
        const bool snapshotFailureExit = options.enabled && SDL_getenv("UKNCBTL_TEST_SNAPSHOT_FAILURE_EXIT") != nullptr;
        const bool diskFailureExit = options.enabled && SDL_getenv("UKNCBTL_TEST_DISK_FAILURE_EXIT") != nullptr;
        const bool snapshotLoadCancel = options.enabled && SDL_getenv("UKNCBTL_TEST_SNAPSHOT_LOAD_CANCEL") != nullptr;
        const bool exportFailureExit = options.enabled && SDL_getenv("UKNCBTL_TEST_EXPORT_FAILURE_EXIT") != nullptr;
        const bool subtitleCancel = options.enabled && SDL_getenv("UKNCBTL_TEST_SUBTITLE_CANCEL") != nullptr;
        const bool subtitleFailure = options.enabled && SDL_getenv("UKNCBTL_TEST_SUBTITLE_FAILURE") != nullptr;
        const bool romCancel = options.enabled && SDL_getenv("UKNCBTL_TEST_ROM_CANCEL") != nullptr;
        const bool romFailure = options.enabled && SDL_getenv("UKNCBTL_TEST_ROM_FAILURE") != nullptr;
        const bool clipboardDuringFrame =
            options.enabled && SDL_getenv("UKNCBTL_TEST_CLIPBOARD_DURING_FRAME") != nullptr;
        const bool saveDuringFrame = options.enabled && SDL_getenv("UKNCBTL_TEST_SAVE_DURING_FRAME") != nullptr;
        const bool debuggerInspection = options.enabled && SDL_getenv("UKNCBTL_TEST_DEBUGGER_INSPECTION") != nullptr;
        const bool debuggerSearchDiscard =
            debuggerInspection && SDL_getenv("UKNCBTL_TEST_DEBUGGER_SEARCH_DISCARD") != nullptr;
        const bool slowFrame = clipboardDuringFrame || saveDuringFrame || debuggerInspection ||
                               (options.enabled && SDL_getenv("UKNCBTL_TEST_SLOW_FRAME") != nullptr);
        const bool audioOverlap = options.enabled && SDL_getenv("UKNCBTL_TEST_AUDIO_OVERLAP") != nullptr;
        const bool audioOpenExit = audioOverlap && SDL_getenv("UKNCBTL_TEST_AUDIO_OPEN_EXIT") != nullptr;
        bool audioSubmittedBeforePresent = false, verifiedAudioOverlap = false, verifiedAudioReplacement = false;
        bool verifiedAudioStartup = false, verifiedAudioOpenExit = false;
        SDL_AudioDeviceID removedAudioDevice = 0;
        const bool staticVideo = options.enabled && SDL_getenv("UKNCBTL_TEST_STATIC_VIDEO") != nullptr;
        unsigned staticVideoPhase = 0;
        const bool spriteImage = options.enabled && SDL_getenv("UKNCBTL_TEST_SPRITE_IMAGE") != nullptr;
        unsigned spriteTestPhase = 0;
        const bool boardOperations = options.enabled && SDL_getenv("UKNCBTL_TEST_BOARD_OPERATIONS") != nullptr;
        const bool shutdownPump = options.enabled && SDL_getenv("UKNCBTL_TEST_SHUTDOWN_PUMP") != nullptr;
        const bool earlyFrameExit = options.enabled && SDL_getenv("UKNCBTL_TEST_EARLY_FRAME_EXIT") != nullptr;
        const bool screenshotConflict = options.enabled && SDL_getenv("UKNCBTL_TEST_SCREENSHOT_CONFLICT") != nullptr;
        const bool copyScreenshot =
            clipboardDuringFrame || (options.enabled && SDL_getenv("UKNCBTL_TEST_COPY_SCREENSHOT") != nullptr);
        const bool clipboardSupersede = copyScreenshot && SDL_getenv("UKNCBTL_TEST_CLIPBOARD_SUPERSEDE") != nullptr;
        const bool imGuiClipboard = clipboardSupersede && SDL_getenv("UKNCBTL_TEST_IMGUI_CLIPBOARD") != nullptr;
        const bool clipboardExit = copyScreenshot && SDL_getenv("UKNCBTL_TEST_CLIPBOARD_EXIT") != nullptr;
        const bool screenTextExit = options.enabled && SDL_getenv("UKNCBTL_TEST_SCREEN_TEXT_EXIT") != nullptr;
        static constexpr auto clipboardTestText = "Newer screen text";
        const bool traceFailure = options.enabled && SDL_getenv("UKNCBTL_TEST_TRACE_FAILURE") != nullptr;
        const bool traceFailureExit = options.enabled && SDL_getenv("UKNCBTL_TEST_TRACE_FAILURE_EXIT") != nullptr;
        const bool traceRecordFailure = options.enabled && SDL_getenv("UKNCBTL_TEST_TRACE_RECORD_FAILURE") != nullptr;
        const char* printerPath = options.enabled ? SDL_getenv("UKNCBTL_TEST_PRINTER_PATH") : nullptr;
        const bool printerFailureExit = options.enabled && SDL_getenv("UKNCBTL_TEST_PRINTER_FAILURE_EXIT") != nullptr;
        unsigned printerTestFrames = 0;
        const char* screenshotPath = options.enabled ? SDL_getenv("UKNCBTL_TEST_SCREENSHOT_PATH") : nullptr;
        const char* snapshotPath = options.enabled ? SDL_getenv("UKNCBTL_TEST_SNAPSHOT_PATH") : nullptr;
        const char* snapshotLoadPath = options.enabled ? SDL_getenv("UKNCBTL_TEST_SNAPSHOT_LOAD_PATH") : nullptr;
        const char* diskPath = options.enabled ? SDL_getenv("UKNCBTL_TEST_DISK_PATH") : nullptr;
        const char* exportPath = options.enabled ? SDL_getenv("UKNCBTL_TEST_EXPORT_PATH") : nullptr;
        const char* exportKind = options.enabled ? SDL_getenv("UKNCBTL_TEST_EXPORT_KIND") : nullptr;
        const char* subtitlePath = options.enabled ? SDL_getenv("UKNCBTL_TEST_SUBTITLE_PATH") : nullptr;
        const char* romPath = options.enabled ? SDL_getenv("UKNCBTL_TEST_ROM_PATH") : nullptr;
        const char* tapePath = options.enabled ? SDL_getenv("UKNCBTL_TEST_TAPE_PATH") : nullptr;
        const bool tapeOpenFailure = options.enabled && SDL_getenv("UKNCBTL_TEST_TAPE_OPEN_FAILURE") != nullptr;
        const bool tapeCreate = options.enabled && SDL_getenv("UKNCBTL_TEST_TAPE_CREATE") != nullptr;
        const bool tapeCreateExit = tapeCreate && SDL_getenv("UKNCBTL_TEST_TAPE_CREATE_EXIT") != nullptr;
        const char* hardMountPath = options.enabled ? SDL_getenv("UKNCBTL_TEST_HARD_MOUNT_PATH") : nullptr;
        const char* floppyMountPath = options.enabled ? SDL_getenv("UKNCBTL_TEST_FLOPPY_MOUNT_PATH") : nullptr;
        const char* diskMountPath = (floppyMountPath != nullptr) ? floppyMountPath : hardMountPath;
        const bool hardMountFailure = options.enabled && SDL_getenv("UKNCBTL_TEST_HARD_MOUNT_FAILURE") != nullptr;
        const bool romCartridge = options.enabled && SDL_getenv("UKNCBTL_TEST_ROM_CARTRIDGE") != nullptr;
        const char* tracePath = options.enabled ? SDL_getenv("UKNCBTL_TEST_TRACE_PATH") : nullptr;
        bool injectedFrameFailure = false, verifiedFrameRecovery = false;
        bool requestedTestScreenshot = false, verifiedScreenshotReservation = false;
        bool verifiedSaveDuringFrame = false;
        bool requestedTestClipboard = false, verifiedTestClipboard = false;
        bool requestedTestClipboardText = false;
        bool verifiedScreenshotConflict = false;
        bool verifiedScreenshotErrorMerge = false;
        bool verifiedSnapshotReservation = false;
        bool verifiedSnapshotLoad = false;
        bool verifiedDiskReservation = false;
        bool verifiedExportReservation = false;
        bool verifiedSubtitleLoad = false;
        bool verifiedRomLoad = false;
        bool verifiedTapeOpen = false;
        bool verifiedDiskMount = false;
        bool verifiedTraceRecovery = false;
        unsigned framesAfterTraceRecovery = 0;
        bool injectedSlowFrame = false, pumpedDuringSlowFrame = false;
        static constexpr std::uint16_t memoryAddress = 0x2345;
        bool requestedDebuggerSearch = false, verifiedDebuggerSearch = false;
        int receivedSlowEvents = 0;
        std::atomic<bool> releaseSlowFrame{false};
        Uint32 slowEventType = 0;
        Uint32 boardOperationTestEvent = 0;
        unsigned pumpedBoardOperations = 0;
        bool verifiedDiskEject = false;
        std::atomic<bool> releaseScreenText{false};
        static constexpr auto traceMask =
            preview_debugger::TraceInstructionsCpu | preview_debugger::TraceInstructionsPpu;
    };
    SmokeTest smoke{.options = smokeOptions};
#endif
    background::Job<std::vector<sdl_audio::DeviceInfo>> audioDeviceScan{notifyUi};
    std::vector<sdl_audio::DeviceInfo> audioDevices;
    bool audioDevicesStale = true;
    bool audioDeviceLost = false;
    AudioOpenPurpose audioOpenPurpose = AudioOpenPurpose::startup;
    bool soundEnabled;
    std::vector<std::uint32_t> pixels = std::vector<std::uint32_t>(video::Width * video::Height);
    video::MemorySnapshot videoMemory;
    std::vector<std::uint32_t> displayPixels;
    std::optional<std::pair<int, int>> preparedVideoModes;
    bool screenNeedsUpload = true;
    // The frame worker and UI also need CPU time while decoding overlaps them.
    sdl_display::CompletionWake videoWake{false};
    video::ParallelDecoder videoDecoder{
        std::thread::hardware_concurrency() >= 4,
        {
            .notify = videoWake.Notifier(),
            .waitUntilReady = [this](FrameWorker& worker) { sdl_display::WaitUntilWorkerReady(worker, videoWake); },
        }};
    sdl_screen::Renderer screen{*resources.renderer};
    preview_sprite::Image spriteImage{std::thread::hardware_concurrency() >= 2, notifyUi};
    sdl_sprite::Texture spriteTexture{*resources.renderer};
    std::uint64_t uploadedSpriteRevision = 0;
    sdl_keyboard::Keyboard keyboard;
    sdl_keyboard::Merge keyMerge;
    sdl_keyboard::Delivery keyDelivery;
    virtual_keyboard::State virtualKeys;
    auto_boot::Sequence autoBoot;
    mouse_input::Tracker mouse;
    preview_snapshot::AsyncLoad snapshotLoad{notifyUi};
    preview_roms::AsyncLoad romLoad{notifyUi};
    FrameFailureLatch frameFailure;
    screenshot_file::AsyncSave screenshotSave{notifyUi};
    screenshot_clipboard::AsyncCopy clipboardCopy{notifyUi};
    ImGuiClipboard imguiClipboard{clipboardCopy};
    preview_snapshot::AsyncSave snapshotSave{notifyUi};
    disk_image::AsyncCreate diskCreate{notifyUi};
    debugger_export::AsyncSave debuggerExport{notifyUi};
    subtitles::AsyncLoad subtitleLoad{notifyUi};
    preview_tape::AsyncPrepare tapePrepare{notifyUi};
    media_slots::AsyncDiskMount diskMount{notifyUi};
    bool screenshotErrorUnacknowledged = false;
    bool snapshotErrorUnacknowledged = false;
    bool traceErrorUnacknowledged = false;
    bool diskErrorUnacknowledged = false;
    bool exportErrorUnacknowledged = false;
    bool printerErrorUnacknowledged = false;
    bool tapeCreateErrorUnacknowledged = false;
    static constexpr std::string_view tapeCreateError = "Could not create the WAV file.";
    static constexpr std::string_view printerError = "Printer output failed and was stopped.";
    bool running = false;
    std::optional<replay::Recorder> replayRecorder;
    bool resetUiLayout = false;
    int appliedTheme = resources.settings.uiTheme;
    int appliedScale = resources.settings.uiScale;
    bool settingsDirty = false;
    std::array<bool, 4> commandFloppies{};
    std::array<bool, 2> commandCartridges{}, commandHardDisks{};
    bool commandSystem = false;
    bool commandTape = false;
    const std::shared_ptr<sdl_file_dialog::State> fileDialog{std::make_shared<sdl_file_dialog::State>(notifyUi)};
    frame_pacing::Scheduler scheduler{{}};
    bool done = false;
    bool forceQuit = false, showFloppyQuit = false;
    bool showDebugger = smokeOptions.enabled || resources.settings.debuggerVisible;
    bool showConsole = smokeOptions.enabled || resources.settings.consoleVisible;
    preview_debugger::Processor debugProcessor =
        resources.settings.debuggerPpu ? preview_debugger::Processor::ppu : preview_debugger::Processor::cpu;
    int networkStationDraft = resources.settings.networkStation;
    std::string networkStationError;
    preview_console::Console console;
    std::array<char, 256> consoleInput{};
    bool consoleScroll = true;
    std::array<char, 16> breakpointAddress{};
    debugger_commands::InspectionCache debuggerInspection;
    MemoryPanel memoryPanel{notifyUi};
    std::array<char, 16> registerValue{};
    int registerIndex = 0;
    std::array<char, 16> disasmAddress{};
    std::uint16_t disasmBase = 0;
    bool followPc = true;
    std::string disasmError;
    std::array<char, 16> spriteAddress{};
    std::string spriteError;
    std::string debuggerError;
    std::string registerError;
    std::array<bool, 6> mediaReadOnly{};
    int screenshotMode = resources.settings.screenshotMode;
    int displayMode = resources.settings.displayMode;
    int paletteMode = resources.settings.paletteMode;
    sdl_file_dialog::DropBatch dropBatch;
    std::optional<std::string> droppedFile;
    bool showDropChooser = false, dropReadOnly = false;
    bool printerOkAfterFrame = true;
    unsigned frames = 0;
    using ClipboardCopy = screenshot_clipboard::AsyncCopy;
    static constexpr std::string_view clipboardError = "Could not copy the screenshot to the clipboard.";
    static constexpr std::string_view screenTextError = "Could not copy screen text to the clipboard.";

    // The worker must join before any of the objects used by RunFrame are destroyed.
    std::optional<BoardExecution> boardExecution;
};
} // namespace sdl_frontend

#endif // UKNCBTL_EMULATOR_SDL_SESSION_H_INCLUDED
