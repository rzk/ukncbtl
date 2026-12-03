/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include "DiskImageFile.h"
#include "DisplayListDump.h"
#include "ScreenshotFile.h"
#include "util/Utf8Path.h"
#include <system_error>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

namespace sdl_frontend
{
namespace command = sdl_file_dialog::command;

namespace
{
template<class... Handler>
struct DialogHandlers : Handler...
{
    using Handler::operator()...;
};
}

bool Session::IsSettingsFile(const std::filesystem::path& path)
{
    return path_identity::SameFile(path, resources.protectedPath);
}

bool Session::ConflictsWithOutputOrPendingFile(const std::filesystem::path& path)
{
    const auto RESERVED = [&](const auto&... operations) { return (ReservesPath(operations, path) || ...); };
    return RESERVED(screenshotSave, snapshotSave, snapshotLoad, diskCreate, debuggerExport, subtitleLoad, romLoad,
                    tapePrepare, diskMount) ||
           IsSettingsFile(path) || resources.printer.Conflicts(path) || resources.tape.Conflicts(path) ||
           resources.debugger.TraceConflicts(path);
}

bool Session::Conflicts(const std::filesystem::path& path)
{
    return ConflictsWithOutputOrPendingFile(path) || resources.media.Conflicts(path) || resources.roms.Conflicts(path);
}

bool Session::FlushFloppy()
{
    return RunBoardOperation([&] { return resources.media.FlushFloppy(); });
}

void Session::ReportMountError(media_slots::Error error)
{
    if (error == media_slots::Error::already_mounted)
    {
        ReportActionError("The image is already mounted; shared mounts must all be read-only.");
    }
    else if (error == media_slots::Error::missing_cartridge)
    {
        ReportActionError("Insert the matching hard-disk ROM cartridge first.");
    }
    else
    {
        ReportActionError("Could not attach the disk image. Check the file and the selected drive.");
    }
}

void Session::CollectFileOutputs()
{
    if (const auto SAVED = screenshotSave.Poll(); SAVED && !*SAVED)
    {
        ReportActionError("Could not save the screenshot image.");
        screenshotErrorUnacknowledged = true;
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.screenshotFailureExit)
        {
            done = true;
        }
        if (smoke.screenshotErrorMerge)
        {
            actionError = "Another operation failed.";
            showActionError = true;
        }
#endif
    }
    if (const auto SAVED = snapshotSave.Poll(); SAVED && !*SAVED)
    {
        ReportActionError("Could not save the state image.");
        snapshotErrorUnacknowledged = true;
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.snapshotFailureExit)
        {
            done = true;
        }
#endif
    }
    if (const auto CREATED = diskCreate.Poll(); CREATED && !*CREATED)
    {
        ReportActionError("Could not create the disk image.");
        diskErrorUnacknowledged = true;
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.diskFailureExit)
        {
            done = true;
        }
#endif
    }
    if (const auto SAVED = debuggerExport.Poll(); SAVED && !*SAVED)
    {
        ReportActionError("Could not save the debugger export. The file may be incomplete.");
        exportErrorUnacknowledged = true;
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.exportFailureExit)
        {
            done = true;
        }
#endif
    }
}

bool Session::CollectMedia(media_slots::Kind diskKind)
{
    const int DISK_SLOT = diskMount.Slot();
    if (diskMount.Ready())
    {
        std::optional<std::expected<void, media_slots::Error>> mounted;
        const bool COLLECTED = RunBoardOperation([&] {
            mounted = diskMount.Finish(resources.media);
            return mounted.has_value();
        });
        const bool ATTACHED = COLLECTED && mounted && mounted->has_value();
        if (!ATTACHED)
        {
            ReportMountError(COLLECTED && mounted ? mounted->error() : media_slots::Error::attach_failed);
        }
        else
        {
            const bool FLOPPY = diskKind == media_slots::Kind::floppy;
            (FLOPPY ? commandFloppies[DISK_SLOT] : commandHardDisks[DISK_SLOT]) = false;
            if (resources.settings.restoreMedia)
            {
                (FLOPPY ? resources.settings.floppies[DISK_SLOT] : resources.settings.hardDisks[DISK_SLOT]) =
                    *resources.media.Path(diskKind, DISK_SLOT);
                (FLOPPY ? resources.settings.floppyReadOnly[DISK_SLOT] : resources.settings.hardDiskReadOnly[DISK_SLOT]) =
                    resources.media.RequestedReadOnly(diskKind, DISK_SLOT);
                settingsDirty = true;
            }
        }
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.diskMountPath != nullptr)
        {
            if (ATTACHED == smoke.hardMountFailure || resources.media.Attached(diskKind, DISK_SLOT) != ATTACHED ||
                (ATTACHED && !resources.media.ReadOnly(diskKind, DISK_SLOT)))
            {
                return false;
            }
            smoke.verifiedDiskMount = true;
        }
#endif
    }
    if (auto prepared = tapePrepare.Poll())
    {
        const bool CREATING_TAPE = prepared->Mode() == preview_tape::FileMode::recording;
        const bool INSERTED = std::move(*prepared).InsertInto(resources.tape);
        if (!INSERTED)
        {
            if (CREATING_TAPE)
            {
                tapeCreateErrorUnacknowledged = true;
            }
            ReportActionError(CREATING_TAPE ? tapeCreateError
                                           : "Could not open the WAV file or its format is unsupported.");
        }
        else
        {
            commandTape = false;
            if (resources.settings.restoreMedia)
            {
                resources.settings.tapePath = CREATING_TAPE ? std::filesystem::path{} : resources.tape.Path();
                settingsDirty = true;
            }
        }
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.tapePath != nullptr)
        {
            if (INSERTED == smoke.tapeOpenFailure || resources.tape.Inserted() != INSERTED ||
                (INSERTED &&
                    (resources.tape.Recording() != smoke.tapeCreate ||
                        resources.tape.Length() != (smoke.tapeCreate ? 0U : 2U) || resources.tape.Frequency() != 44100)))
            {
                return false;
            }
            if (smoke.boardOperations)
            {
                const auto BEFORE = smoke.pumpedBoardOperations;
                if (!INSERTED || !ToggleTape() || !resources.tape.Playing() || !ToggleTape() ||
                    resources.tape.Playing())
                {
                    return false;
                }
                if (!CREATING_TAPE && (!SeekTape(1) || resources.tape.Position() != 1))
                {
                    return false;
                }
                if (!RewindTape() || resources.tape.Position() != 0 || !CloseTape() || resources.tape.Inserted() ||
                    smoke.pumpedBoardOperations - BEFORE != (CREATING_TAPE ? 4U : 5U))
                {
                    return false;
                }
            }
            smoke.verifiedTapeOpen = true;
        }
#endif
    }
    if (auto loaded = subtitleLoad.Poll())
    {
        if (!loaded->cancelled && !loaded->items)
        {
            ReportActionError("Could not load the UTF-16LE disassembly listing.");
        }
        else if (!loaded->cancelled)
        {
            resources.debugger.SetSubtitles(std::move(loaded->path), std::move(*loaded->items));
        }
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.subtitlePath != nullptr)
        {
            if (loaded->cancelled != smoke.subtitleCancel ||
                (!loaded->cancelled && loaded->items.has_value() == smoke.subtitleFailure) ||
                (resources.debugger.SubtitlePath() != nullptr) != (!smoke.subtitleCancel && !smoke.subtitleFailure))
            {
                return false;
            }
            smoke.verifiedSubtitleLoad = true;
        }
#endif
    }
    if (auto loaded = romLoad.Poll())
    {
        if (!loaded->cancelled && !loaded->image)
        {
            ReportActionError(loaded->slot == -1 ? "Could not load the system ROM image."
                                                 : "Could not load the ROM cartridge image.");
        }
        else if (!loaded->cancelled && loaded->slot == -1)
        {
            if (!FlushFloppy())
            {
                ReportActionError("Could not flush floppy changes; ROM change was canceled.");
            }
            else
            {
                resources.roms.InstallSystem(loaded->path, std::get<preview_roms::SystemImage>(*loaded->image));
                commandSystem = false;
                if (resources.settings.restoreMedia)
                {
                    resources.settings.systemRom = loaded->path;
                    settingsDirty = true;
                }
                if (ResetMachine())
                {
                    scheduler.Restart(frame_pacing::Clock::now());
                }
            }
        }
        else if (!loaded->cancelled)
        {
            if (!resources.roms.InstallCartridge(loaded->slot, loaded->path,
                    std::get<preview_roms::CartridgeImage>(*loaded->image)))
            {
                ReportActionError("Could not load the ROM cartridge image.");
            }
            else
            {
                commandCartridges[loaded->slot] = false;
                if (resources.settings.restoreMedia)
                {
                    resources.settings.cartridges[loaded->slot] = loaded->path;
                    settingsDirty = true;
                }
            }
        }
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.romPath != nullptr)
        {
            if (loaded->cancelled != smoke.romCancel ||
                (!loaded->cancelled && loaded->image.has_value() == smoke.romFailure))
            {
                return false;
            }
            if (!smoke.romFailure && !smoke.romCancel &&
                (smoke.romCartridge ? !resources.roms.Inserted(0)
                                    : resources.roms.Source() != preview_roms::SystemSource::file))
            {
                return false;
            }
            if (smoke.romCancel &&
                (smoke.romCartridge ? resources.roms.Inserted(0)
                                    : resources.roms.Source() != preview_roms::SystemSource::embedded))
            {
                return false;
            }
            smoke.verifiedRomLoad = true;
        }
#endif
    }
    if (auto loaded = snapshotLoad.Poll())
    {
        if (loaded->cancelled)
        {
#ifdef UKNCBTL_TEST_HOOKS
            if (smoke.snapshotLoadCancel)
            {
                if (loaded->image || resources.roms.Source() == preview_roms::SystemSource::snapshot)
                {
                    return false;
                }
                smoke.verifiedSnapshotLoad = true;
            }
#endif
        }
        else if (!loaded->image)
        {
            ReportActionError("Could not load the state image.");
        }
        else if (!FlushFloppy())
        {
            ReportActionError("Could not flush floppy changes; state load was canceled.");
        }
        else
        {
            // AsyncLoad has already validated the image.
            pendingSearch.reset();
            ReleaseKeys();
            ReleaseMouse();
            resources.debugger.Stop();
            running = false;
            bool audio_paused = true;
            const bool RESTORED = RunBoardOperation([&] {
                if (!audioDeviceLost && resources.audio.IsOpen() &&
                    !(resources.audio.Active() ? resources.audio.SetActive(false) : resources.audio.Reset()))
                {
                    audio_paused = CloseFailedAudio("Audio pause failed");
                }
                if (!resources.snapshots.Restore(*loaded->image, [] {}))
                {
                    return false;
                }
                resources.roms.MarkRestoredFromSnapshot();
                resources.printer.Synchronize();
                resources.debugger.ClearHistory();
                return true;
            });
            if (!audio_paused)
            {
                ReportAudioError();
            }
            if (!RESTORED)
            {
                frameFailure.Observe(FrameWorker::Outcome::failed);
                ReportActionError("Could not load the state image.");
            }
            else
            {
                frameFailure.Recovered();
#ifdef UKNCBTL_TEST_HOOKS
                if (smoke.snapshotLoadPath != nullptr)
                {
                    if (smoke.boardOperations && smoke.pumpedBoardOperations != 2)
                    {
                        return false;
                    }
                    smoke.verifiedSnapshotLoad = true;
                    StartMachine(frame_pacing::Clock::now());
                }
#endif
            }
        }
    }
    return true;
}

bool Session::HandleFileSelection(UiFrame& ui)
{
    const auto RESULT = fileDialog->Take();
    if (!RESULT)
    {
        return true;
    }
    if (RESULT->status == sdl_file_dialog::Status::failed)
    {
        actionError = "Could not open the file dialog.";
        showActionError = true;
        return true;
    }
    if (RESULT->status == sdl_file_dialog::Status::canceled)
    {
        return true;
    }

    const auto PATH = PathFromUtf8(RESULT->path);
    const auto ACCEPTS_INPUT = [&] {
        if (!ConflictsWithOutputOrPendingFile(PATH))
        {
            return true;
        }
        actionError = "The selected file is used for emulator output. Choose another file.";
        showActionError = true;
        return false;
    };
    return std::visit(DialogHandlers{
        [&](command::StartTrace request) {
            HandleTraceSelection(PATH, request);
            return true;
        },
        [&](command::DumpMemory) { return HandleExportSelection(PATH, RESULT->command); },
        [&](command::DumpDisplayList) { return HandleExportSelection(PATH, RESULT->command); },
        [&](command::SaveConsoleLog) { return HandleExportSelection(PATH, RESULT->command); },
        [&](command::OpenTape) { return HandleTapeSelection(PATH, preview_tape::FileMode::playback); },
        [&](command::CreateTape) { return HandleTapeSelection(PATH, preview_tape::FileMode::recording); },
        [&](command::CreateDisk request) { return HandleDiskCreation(PATH, request); },
        [&](command::SavePrinter) {
            HandlePrinterSelection(PATH);
            return true;
        },
        [&](command::SaveScreenshot) {
            HandleScreenshotSelection(PATH, RESULT->filter, ui);
            return true;
        },
        [&](command::LoadSubtitles) { return !ACCEPTS_INPUT() || HandleSubtitleSelection(PATH); },
        [&](command::LoadSnapshot) { return !ACCEPTS_INPUT() || HandleSnapshotLoad(PATH); },
        [&](command::SaveSnapshot) { return HandleSnapshotSave(PATH); },
        [&](command::LoadSystemRom) { return !ACCEPTS_INPUT() || HandleSystemRomSelection(PATH); },
        [&](command::LoadCartridge request) { return !ACCEPTS_INPUT() || HandleCartridgeSelection(PATH, request); },
        [&](command::MountDisk request) { return !ACCEPTS_INPUT() || HandleDiskMount(PATH, request); },
    }, RESULT->command);
}

void Session::HandleTraceSelection(const std::filesystem::path& path, const command::StartTrace& request)
{
    auto target = path;
    if (!target.has_extension())
    {
        target += ".log";
    }
    if (Conflicts(target) || !StartTrace(target, request.mask))
    {
        actionError = "Could not start the trace. The selected file may be in use or unavailable.";
        showActionError = true;
    }
}

bool Session::HandleExportSelection(const std::filesystem::path& path, const sdl_file_dialog::Command& request)
{
    const auto* memory = std::get_if<command::DumpMemory>(&request);
    auto target = path;
    if (!target.has_extension())
    {
        target += (memory != nullptr) ? ".bin" : ".txt";
    }
    if (Conflicts(target))
    {
        actionError = "The selected file is used by the emulator. Choose another file.";
        showActionError = true;
    }
    else if (debuggerExport.Pending())
    {
        ReportActionError("A debugger export is already being saved.");
    }
    else
    {
        std::optional<debugger_export::AsyncSave::Data> data;
        const bool CAPTURED = RunBoardOperation([&] {
            if (memory)
            {
                auto words = resources.debugger.CaptureMemory(
                    memory->source, debugProcessor,
                    memory->start, memory->end);
                if (!words)
                {
                    return false;
                }
                data.emplace(std::move(*words));
            }
            else if (std::holds_alternative<command::SaveConsoleLog>(request))
            {
                data.emplace(console.Log());
            }
            else
            {
                auto snapshot = std::make_unique<video::MemorySnapshot>();
                video::CaptureMemory(resources.board, *snapshot);
                data.emplace(std::move(snapshot));
            }
            return true;
        });
        if (!CAPTURED || !data || !debuggerExport.Start(target, std::move(*data)))
        {
            ReportActionError("Could not start saving the debugger export.");
#ifdef UKNCBTL_TEST_HOOKS
        }
        else if (smoke.exportPath != nullptr)
        {
            if (!debuggerExport.Pending() || !Conflicts(target.parent_path() / "." / target.filename()) ||
                (smoke.boardOperations && smoke.pumpedBoardOperations != 1))
            {
                return false;
            }
            smoke.verifiedExportReservation = true;
        }
#endif
    }
    return true;
}

bool Session::HandleTapeSelection(const std::filesystem::path& path, preview_tape::FileMode mode)
{
    const bool CREATING = mode == preview_tape::FileMode::recording;
    auto target = path;
    if (CREATING && !target.has_extension())
    {
        target += ".wav";
    }
    if (Conflicts(target))
    {
        actionError = "The selected file is used by the emulator. Choose another file.";
        showActionError = true;
    }
    else if (tapePrepare.Pending())
    {
        ReportActionError("A tape file operation is already in progress.");
    }
    else if (resources.tape.Inserted() ||
             !tapePrepare.Start(target, mode))
    {
        ReportActionError(CREATING ? "Could not start creating the WAV file."
                                   : "Could not start opening the WAV file.");
#ifdef UKNCBTL_TEST_HOOKS
    }
    else if (smoke.tapePath != nullptr)
    {
        if (!Conflicts(target.parent_path() / "." / target.filename()))
        {
            return false;
        }
        if (smoke.tapeCreateExit)
        {
            done = true;
        }
    }
#endif
    return true;
}

bool Session::HandleDiskCreation(const std::filesystem::path& path, const command::CreateDisk& request)
{
    auto target = path;
    if (!target.has_extension())
    {
        target += ".dsk";
    }
    if (Conflicts(target))
    {
        actionError = "The selected file is used by the emulator. Choose another file.";
        showActionError = true;
    }
    else if (diskCreate.Pending())
    {
        ReportActionError("A disk image is already being created.");
    }
    else if (!diskCreate.Start(target, request.tracks))
    {
        ReportActionError("Could not start creating the disk image.");
#ifdef UKNCBTL_TEST_HOOKS
    }
    else if (smoke.diskPath != nullptr)
    {
        if (!diskCreate.Pending() || !Conflicts(target.parent_path() / "." / target.filename()))
        {
            return false;
        }
        smoke.verifiedDiskReservation = true;
    }
#endif
    return true;
}

void Session::HandlePrinterSelection(const std::filesystem::path& path)
{
    const auto& target = path;
    if (Conflicts(target))
    {
        actionError = "The selected file is used by the emulator. Choose another file.";
        showActionError = true;
    }
    else if (!StartPrinter(target))
    {
        actionError = "Could not open the printer output file.";
        showActionError = true;
    }
}

void Session::HandleScreenshotSelection(const std::filesystem::path& path, int filter, UiFrame& ui)
{
    const auto FORMAT =
        filter == 1 ? screenshot_format::Format::bmp : screenshot_format::Format::png;
    ui.screenshotPath = screenshot_file::WithDefaultExtension(path, FORMAT);
}

bool Session::HandleSubtitleSelection(const std::filesystem::path& path)
{
    const auto& source = path;
    if (subtitleLoad.Pending())
    {
        ReportActionError("A disassembly listing is already being loaded.");
    }
    else if (Conflicts(source))
    {
        ReportActionError("The selected file is used by the emulator. Choose another file.");
    }
    else if (!subtitleLoad.Start(source))
    {
        ReportActionError("Could not start loading the disassembly listing.");
#ifdef UKNCBTL_TEST_HOOKS
    }
    else if (smoke.subtitlePath != nullptr)
    {
        if (!subtitleLoad.Pending() || !Conflicts(source.parent_path() / "." / source.filename()))
        {
            return false;
        }
        if (smoke.subtitleCancel)
        {
            subtitleLoad.Cancel();
        }
    }
#endif
    return true;
}

bool Session::HandleSnapshotLoad(const std::filesystem::path& path)
{
    if (snapshotLoad.Pending())
    {
        ReportActionError("A state image is already being loaded.");
    }
    else if (Conflicts(path))
    {
        ReportActionError("The selected file is used by the emulator. Choose another file.");
    }
    else if (!snapshotLoad.Start(path))
    {
        ReportActionError("Could not start loading the state image.");
    }
    else if (romLoad.Pending() && romLoad.Slot() == -1)
    {
        romLoad.Cancel();
#ifdef UKNCBTL_TEST_HOOKS
    }
    else if (smoke.snapshotLoadPath != nullptr)
    {
        if (!snapshotLoad.Pending() || !Conflicts(path.parent_path() / "." / path.filename()))
        {
            return false;
        }
        if (smoke.snapshotLoadCancel && (!ResetMachine() || !snapshotLoad.Cancelled() ||
                                            (smoke.boardOperations && smoke.pumpedBoardOperations != 2)))
        {
            return false;
        }
    }
#endif
    return true;
}

bool Session::HandleSnapshotSave(const std::filesystem::path& path)
{
    const auto TARGET = preview_snapshot::WithDefaultExtension(path);
    if (Conflicts(TARGET))
    {
        actionError = "The selected file is used by the emulator. Choose another file.";
        showActionError = true;
    }
    else if (snapshotSave.Pending())
    {
        actionError = "A state image is already being saved.";
        showActionError = true;
    }
    else
    {
        std::vector<std::uint8_t> image;
        bool flushed = false;
        const bool CAPTURED = RunBoardOperation([&] {
            flushed = resources.media.FlushFloppy();
            if (!flushed)
            {
                return false;
            }
            image = resources.snapshots.Capture();
            return true;
        });
        if (!CAPTURED)
        {
            ReportActionError(flushed ? "Could not capture the state image."
                                      : "Could not flush floppy changes; state save was canceled.");
        }
        else if (!snapshotSave.Start(TARGET, std::move(image)))
        {
            ReportActionError("Could not start saving the state image.");
#ifdef UKNCBTL_TEST_HOOKS
        }
        else if (smoke.snapshotPath != nullptr)
        {
            const auto ALIAS = TARGET.parent_path() / "." / TARGET.filename();
            if (!snapshotSave.Pending() || !Conflicts(ALIAS) ||
                (smoke.boardOperations && smoke.pumpedBoardOperations != 1))
            {
                return false;
            }
            smoke.verifiedSnapshotReservation = true;
        }
#endif
    }
    return true;
}

bool Session::HandleSystemRomSelection(const std::filesystem::path& path)
{
    const auto& source = path;
    if (romLoad.Pending())
    {
        ReportActionError("A ROM image is already being loaded.");
    }
    else if (resources.media.Conflicts(source))
    {
        ReportActionError("The selected file is used by the emulator. Choose another file.");
    }
    else if (!romLoad.Start(source, -1))
    {
        ReportActionError("Could not start loading the system ROM image.");
    }
    else
    {
        snapshotLoad.Cancel();
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.romPath != nullptr)
        {
            if (!Conflicts(source.parent_path() / "." / source.filename()))
            {
                return false;
            }
            if (smoke.romCancel && (!ResetMachine() || !romLoad.Cancelled()))
            {
                return false;
            }
        }
#endif
    }
    return true;
}

bool Session::HandleCartridgeSelection(const std::filesystem::path& path, const command::LoadCartridge& request)
{
    const auto& source = path;
    if (romLoad.Pending())
    {
        ReportActionError("A ROM image is already being loaded.");
    }
    else if (request.slot < 0 || request.slot >= 2 || resources.roms.Inserted(request.slot) ||
             resources.media.Conflicts(source))
    {
        ReportActionError("Could not load the ROM cartridge image.");
    }
    else if (!romLoad.Start(source, request.slot))
    {
        ReportActionError("Could not start loading the ROM cartridge image.");
#ifdef UKNCBTL_TEST_HOOKS
    }
    else if (smoke.romPath != nullptr)
    {
        if (!Conflicts(source.parent_path() / "." / source.filename()))
        {
            return false;
        }
        if (smoke.romCancel)
        {
            romLoad.Cancel();
        }
    }
#endif
    return true;
}

bool Session::HandleDiskMount(const std::filesystem::path& path, const command::MountDisk& request)
{
    const auto& source = path;
    if (diskMount.Pending())
    {
        ReportActionError("A disk image is already being opened.");
    }
    else if (const auto ALLOWED =
                 resources.media.CheckAttach(request.kind, request.slot, source, request.readOnly);
        !ALLOWED)
    {
        ReportMountError(ALLOWED.error());
    }
    else if (!diskMount.Start(request.kind, source, request.slot, request.readOnly))
    {
        ReportActionError("Could not start opening the disk image.");
#ifdef UKNCBTL_TEST_HOOKS
    }
    else if ((smoke.diskMountPath != nullptr) && !Conflicts(source.parent_path() / "." / source.filename()))
    {
        return false;
    }
#endif
    return true;
}

void Session::EjectCartridge(int slot)
{
    if (!resources.roms.Eject(slot))
    {
        actionError = "Eject the matching hard disk before removing its cartridge.";
        showActionError = true;
    }
    else
    {
        commandCartridges[slot] = false;
        if (resources.settings.restoreMedia)
        {
            resources.settings.cartridges[slot].clear();
            settingsDirty = true;
        }
    }
}

void Session::OpenCartridge(int slot)
{
    if (!sdl_file_dialog::OpenRom(fileDialog, *resources.window, sdl_file_dialog::command::LoadCartridge{slot}))
    {
        actionError = "Could not open the file dialog.";
        showActionError = true;
    }
}

void Session::EjectDisk(media_slots::Kind kind, int slot)
{
    if (!RunBoardOperation([&] { return resources.media.Eject(kind, slot).has_value(); }))
    {
        actionError = "Could not eject the disk image.";
        showActionError = true;
    }
    else if (kind == media_slots::Kind::floppy)
    {
        commandFloppies[slot] = false;
        if (resources.settings.restoreMedia)
        {
            resources.settings.floppies[slot].clear();
            resources.settings.floppyReadOnly[slot] = false;
            settingsDirty = true;
        }
    }
    else
    {
        commandHardDisks[slot] = false;
        if (resources.settings.restoreMedia)
        {
            resources.settings.hardDisks[slot].clear();
            resources.settings.hardDiskReadOnly[slot] = false;
            settingsDirty = true;
        }
    }
}

void Session::OpenDisk(media_slots::Kind kind, int slot, bool readOnly)
{
    if (kind == media_slots::Kind::hardDisk && !resources.roms.Inserted(slot))
    {
        actionError = "Insert the matching hard-disk ROM cartridge first.";
        showActionError = true;
    }
    else if (!sdl_file_dialog::Open(fileDialog, *resources.window, kind, slot, readOnly))
    {
        actionError = "Could not open the file dialog.";
        showActionError = true;
    }
}
} // namespace sdl_frontend
