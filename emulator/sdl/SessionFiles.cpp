/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include "DiskImageFile.h"
#include "DisplayListDump.h"
#include "ScreenshotFile.h"
#include "util/Utf8Path.h"
#include <system_error>

namespace sdl_frontend
{
bool Session::IsSettingsFile(const std::filesystem::path& path)
{
    return path_identity::SameFile(path, resources.protectedPath);
}

bool Session::ConflictsWithOutputOrPendingFile(const std::filesystem::path& path)
{
    const auto reserved = [&](const auto&... operations) { return (ReservesPath(operations, path) || ...); };
    return reserved(screenshotSave, snapshotSave, snapshotLoad, diskCreate, debuggerExport, subtitleLoad, romLoad,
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
        ReportActionError("The image is already mounted; shared mounts must all be read-only.");
    else if (error == media_slots::Error::missing_cartridge)
        ReportActionError("Insert the matching hard-disk ROM cartridge first.");
    else
        ReportActionError("Could not attach the disk image. Check the file and the selected drive.");
}

void Session::CollectFileOutputs()
{
    if (const auto saved = screenshotSave.Poll(); saved && !*saved)
    {
        ReportActionError("Could not save the screenshot image.");
        screenshotErrorUnacknowledged = true;
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.screenshotFailureExit) done = true;
        if (smoke.screenshotErrorMerge)
        {
            actionError = "Another operation failed.";
            showActionError = true;
        }
#endif
    }
    if (const auto saved = snapshotSave.Poll(); saved && !*saved)
    {
        ReportActionError("Could not save the state image.");
        snapshotErrorUnacknowledged = true;
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.snapshotFailureExit) done = true;
#endif
    }
    if (const auto created = diskCreate.Poll(); created && !*created)
    {
        ReportActionError("Could not create the disk image.");
        diskErrorUnacknowledged = true;
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.diskFailureExit) done = true;
#endif
    }
    if (const auto saved = debuggerExport.Poll(); saved && !*saved)
    {
        ReportActionError("Could not save the debugger export. The file may be incomplete.");
        exportErrorUnacknowledged = true;
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.exportFailureExit) done = true;
#endif
    }
}

bool Session::CollectMedia(media_slots::Kind diskKind)
{
    const int diskSlot = diskMount.Slot();
    if (diskMount.Ready())
    {
        std::optional<std::expected<void, media_slots::Error>> mounted;
        const bool collected = RunBoardOperation([&] {
            mounted = diskMount.Finish(resources.media);
            return mounted.has_value();
        });
        const bool attached = collected && mounted->has_value();
        if (!attached)
            ReportMountError(collected ? mounted->error() : media_slots::Error::attach_failed);
        else
        {
            const bool floppy = diskKind == media_slots::Kind::floppy;
            (floppy ? commandFloppies[diskSlot] : commandHardDisks[diskSlot]) = false;
            if (resources.settings.restoreMedia)
            {
                (floppy ? resources.settings.floppies[diskSlot] : resources.settings.hardDisks[diskSlot]) =
                    *resources.media.Path(diskKind, diskSlot);
                (floppy ? resources.settings.floppyReadOnly[diskSlot] : resources.settings.hardDiskReadOnly[diskSlot]) =
                    resources.media.RequestedReadOnly(diskKind, diskSlot);
                settingsDirty = true;
            }
        }
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.diskMountPath)
        {
            if (attached == smoke.hardMountFailure || resources.media.Attached(diskKind, diskSlot) != attached ||
                (attached && !resources.media.ReadOnly(diskKind, diskSlot)))
                return false;
            smoke.verifiedDiskMount = true;
        }
#endif
    }
    if (auto prepared = tapePrepare.Poll())
    {
        const bool creatingTape = prepared->Mode() == preview_tape::FileMode::recording;
        const bool inserted = std::move(*prepared).InsertInto(resources.tape);
        if (!inserted)
        {
            if (creatingTape) tapeCreateErrorUnacknowledged = true;
            ReportActionError(creatingTape ? tapeCreateError
                                           : "Could not open the WAV file or its format is unsupported.");
        }
        else
        {
            commandTape = false;
            if (resources.settings.restoreMedia)
            {
                resources.settings.tapePath = creatingTape ? std::filesystem::path{} : resources.tape.Path();
                settingsDirty = true;
            }
        }
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.tapePath)
        {
            if (inserted == smoke.tapeOpenFailure || resources.tape.Inserted() != inserted ||
                (inserted &&
                 (resources.tape.Recording() != smoke.tapeCreate ||
                  resources.tape.Length() != (smoke.tapeCreate ? 0u : 2u) || resources.tape.Frequency() != 44100)))
                return false;
            if (smoke.boardOperations)
            {
                const auto before = smoke.pumpedBoardOperations;
                if (!inserted || !ToggleTape() || !resources.tape.Playing() || !ToggleTape() ||
                    resources.tape.Playing())
                    return false;
                if (!creatingTape && (!SeekTape(1) || resources.tape.Position() != 1)) return false;
                if (!RewindTape() || resources.tape.Position() != 0 || !CloseTape() || resources.tape.Inserted() ||
                    smoke.pumpedBoardOperations - before != (creatingTape ? 4u : 5u))
                    return false;
            }
            smoke.verifiedTapeOpen = true;
        }
#endif
    }
    if (auto loaded = subtitleLoad.Poll())
    {
        if (!loaded->cancelled && !loaded->items)
            ReportActionError("Could not load the UTF-16LE disassembly listing.");
        else if (!loaded->cancelled)
            resources.debugger.SetSubtitles(std::move(loaded->path), std::move(*loaded->items));
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.subtitlePath)
        {
            if (loaded->cancelled != smoke.subtitleCancel ||
                (!loaded->cancelled && loaded->items.has_value() == smoke.subtitleFailure) ||
                (resources.debugger.SubtitlePath() != nullptr) != (!smoke.subtitleCancel && !smoke.subtitleFailure))
                return false;
            smoke.verifiedSubtitleLoad = true;
        }
#endif
    }
    if (auto loaded = romLoad.Poll())
    {
        if (!loaded->cancelled && !loaded->image)
            ReportActionError(loaded->slot == -1 ? "Could not load the system ROM image."
                                                 : "Could not load the ROM cartridge image.");
        else if (!loaded->cancelled && loaded->slot == -1)
        {
            if (!FlushFloppy())
                ReportActionError("Could not flush floppy changes; ROM change was canceled.");
            else
            {
                resources.roms.InstallSystem(loaded->path, std::get<preview_roms::SystemImage>(*loaded->image));
                commandSystem = false;
                if (resources.settings.restoreMedia)
                {
                    resources.settings.systemRom = loaded->path;
                    settingsDirty = true;
                }
                if (ResetMachine()) scheduler.Restart(frame_pacing::Clock::now());
            }
        }
        else if (!loaded->cancelled)
        {
            if (!resources.roms.InstallCartridge(loaded->slot, loaded->path,
                                                 std::get<preview_roms::CartridgeImage>(*loaded->image)))
                ReportActionError("Could not load the ROM cartridge image.");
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
        if (smoke.romPath)
        {
            if (loaded->cancelled != smoke.romCancel ||
                (!loaded->cancelled && loaded->image.has_value() == smoke.romFailure))
                return false;
            if (!smoke.romFailure && !smoke.romCancel &&
                (smoke.romCartridge ? !resources.roms.Inserted(0)
                                    : resources.roms.Source() != preview_roms::SystemSource::file))
                return false;
            if (smoke.romCancel &&
                (smoke.romCartridge ? resources.roms.Inserted(0)
                                    : resources.roms.Source() != preview_roms::SystemSource::embedded))
                return false;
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
                if (loaded->image || resources.roms.Source() == preview_roms::SystemSource::snapshot) return false;
                smoke.verifiedSnapshotLoad = true;
            }
#endif
        }
        else if (!loaded->image)
            ReportActionError("Could not load the state image.");
        else if (!FlushFloppy())
            ReportActionError("Could not flush floppy changes; state load was canceled.");
        else
        {
            // AsyncLoad has already validated the image.
            pendingSearch.reset();
            ReleaseKeys();
            ReleaseMouse();
            resources.debugger.Stop();
            running = false;
            bool audioPaused = true;
            const bool restored = RunBoardOperation([&] {
                if (!audioDeviceLost && resources.audio.IsOpen() &&
                    !(resources.audio.Active() ? resources.audio.SetActive(false) : resources.audio.Reset()))
                    audioPaused = CloseFailedAudio("Audio pause failed");
                if (!resources.snapshots.Restore(*loaded->image, [] {})) return false;
                resources.roms.MarkRestoredFromSnapshot();
                resources.printer.Synchronize();
                resources.debugger.ClearHistory();
                return true;
            });
            if (!audioPaused) ReportAudioError();
            if (!restored)
            {
                frameFailure.Observe(FrameWorker::Outcome::failed);
                ReportActionError("Could not load the state image.");
            }
            else
            {
                frameFailure.Recovered();
#ifdef UKNCBTL_TEST_HOOKS
                if (smoke.snapshotLoadPath)
                {
                    if (smoke.boardOperations && smoke.pumpedBoardOperations != 2) return false;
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
    if (const auto result = fileDialog->Take())
    {
        if (result->status == sdl_file_dialog::Status::failed)
        {
            actionError = "Could not open the file dialog.";
            showActionError = true;
        }
        else if (result->status == sdl_file_dialog::Status::selected)
        {
            const auto path = PathFromUtf8(result->path);
            if (result->purpose == sdl_file_dialog::Purpose::trace)
            {
                auto target = path;
                if (!target.has_extension()) target += ".log";
                if (Conflicts(target) || !StartTrace(target, static_cast<std::uint16_t>(result->slot)))
                {
                    actionError = "Could not start the trace. The selected file may be in use or unavailable.";
                    showActionError = true;
                }
            }
            else if (result->purpose == sdl_file_dialog::Purpose::memoryDump ||
                     result->purpose == sdl_file_dialog::Purpose::displayListDump ||
                     result->purpose == sdl_file_dialog::Purpose::consoleLog)
            {
                auto target = path;
                const bool memory = result->purpose == sdl_file_dialog::Purpose::memoryDump;
                const bool log = result->purpose == sdl_file_dialog::Purpose::consoleLog;
                if (!target.has_extension()) target += memory ? ".bin" : ".txt";
                if (Conflicts(target))
                {
                    actionError = "The selected file is used by the emulator. Choose another file.";
                    showActionError = true;
                }
                else if (debuggerExport.Pending())
                    ReportActionError("A debugger export is already being saved.");
                else
                {
                    std::optional<debugger_export::AsyncSave::Data> data;
                    const bool captured = RunBoardOperation([&] {
                        if (memory)
                        {
                            auto words = resources.debugger.CaptureMemory(
                                static_cast<preview_debugger::MemorySource>(result->slot), debugProcessor,
                                result->start, result->end);
                            if (!words) return false;
                            data.emplace(std::move(*words));
                        }
                        else if (log)
                            data.emplace(console.Log());
                        else
                        {
                            auto snapshot = std::make_unique<video::MemorySnapshot>();
                            video::CaptureMemory(resources.board, *snapshot);
                            data.emplace(std::move(snapshot));
                        }
                        return true;
                    });
                    if (!captured || !debuggerExport.Start(target, std::move(*data)))
                        ReportActionError("Could not start saving the debugger export.");
#ifdef UKNCBTL_TEST_HOOKS
                    else if (smoke.exportPath)
                    {
                        if (!debuggerExport.Pending() || !Conflicts(target.parent_path() / "." / target.filename()) ||
                            (smoke.boardOperations && smoke.pumpedBoardOperations != 1))
                            return false;
                        smoke.verifiedExportReservation = true;
                    }
#endif
                }
            }
            else if (result->purpose == sdl_file_dialog::Purpose::tapeOpen ||
                     result->purpose == sdl_file_dialog::Purpose::tapeCreate)
            {
                auto target = path;
                const bool creating = result->purpose == sdl_file_dialog::Purpose::tapeCreate;
                if (creating && !target.has_extension()) target += ".wav";
                if (Conflicts(target))
                {
                    actionError = "The selected file is used by the emulator. Choose another file.";
                    showActionError = true;
                }
                else if (tapePrepare.Pending())
                    ReportActionError("A tape file operation is already in progress.");
                else if (resources.tape.Inserted() ||
                         !tapePrepare.Start(target, creating ? preview_tape::FileMode::recording
                                                             : preview_tape::FileMode::playback))
                    ReportActionError(creating ? "Could not start creating the WAV file."
                                               : "Could not start opening the WAV file.");
#ifdef UKNCBTL_TEST_HOOKS
                else if (smoke.tapePath)
                {
                    if (!Conflicts(target.parent_path() / "." / target.filename())) return false;
                    if (smoke.tapeCreateExit) done = true;
                }
#endif
            }
            else if (result->purpose == sdl_file_dialog::Purpose::createDisk)
            {
                auto target = path;
                if (!target.has_extension()) target += ".dsk";
                if (Conflicts(target))
                {
                    actionError = "The selected file is used by the emulator. Choose another file.";
                    showActionError = true;
                }
                else if (diskCreate.Pending())
                    ReportActionError("A disk image is already being created.");
                else if (!diskCreate.Start(target, result->slot))
                    ReportActionError("Could not start creating the disk image.");
#ifdef UKNCBTL_TEST_HOOKS
                else if (smoke.diskPath)
                {
                    if (!diskCreate.Pending() || !Conflicts(target.parent_path() / "." / target.filename()))
                        return false;
                    smoke.verifiedDiskReservation = true;
                }
#endif
            }
            else if (result->purpose == sdl_file_dialog::Purpose::printer)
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
            else if (result->purpose != sdl_file_dialog::Purpose::screenshot &&
                     result->purpose != sdl_file_dialog::Purpose::snapshotSave &&
                     ConflictsWithOutputOrPendingFile(path))
            {
                actionError = "The selected file is used for emulator output. Choose another file.";
                showActionError = true;
            }
            else if (result->purpose == sdl_file_dialog::Purpose::screenshot)
            {
                const auto format =
                    result->filter == 1 ? screenshot_format::Format::bmp : screenshot_format::Format::png;
                ui.screenshotPath = screenshot_file::WithDefaultExtension(path, format);
            }
            else if (result->purpose == sdl_file_dialog::Purpose::subtitles)
            {
                const auto& source = path;
                if (subtitleLoad.Pending())
                    ReportActionError("A disassembly listing is already being loaded.");
                else if (Conflicts(source))
                    ReportActionError("The selected file is used by the emulator. Choose another file.");
                else if (!subtitleLoad.Start(source))
                    ReportActionError("Could not start loading the disassembly listing.");
#ifdef UKNCBTL_TEST_HOOKS
                else if (smoke.subtitlePath)
                {
                    if (!subtitleLoad.Pending() || !Conflicts(source.parent_path() / "." / source.filename()))
                        return false;
                    if (smoke.subtitleCancel) subtitleLoad.Cancel();
                }
#endif
            }
            else if (result->purpose == sdl_file_dialog::Purpose::snapshotLoad)
            {
                if (snapshotLoad.Pending())
                    ReportActionError("A state image is already being loaded.");
                else if (Conflicts(path))
                    ReportActionError("The selected file is used by the emulator. Choose another file.");
                else if (!snapshotLoad.Start(path))
                    ReportActionError("Could not start loading the state image.");
                else if (romLoad.Pending() && romLoad.Slot() == -1)
                    romLoad.Cancel();
#ifdef UKNCBTL_TEST_HOOKS
                else if (smoke.snapshotLoadPath)
                {
                    if (!snapshotLoad.Pending() || !Conflicts(path.parent_path() / "." / path.filename())) return false;
                    if (smoke.snapshotLoadCancel && (!ResetMachine() || !snapshotLoad.Cancelled() ||
                                                     (smoke.boardOperations && smoke.pumpedBoardOperations != 2)))
                        return false;
                }
#endif
            }
            else if (result->purpose == sdl_file_dialog::Purpose::snapshotSave)
            {
                const auto target = preview_snapshot::WithDefaultExtension(path);
                if (Conflicts(target))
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
                    const bool captured = RunBoardOperation([&] {
                        flushed = resources.media.FlushFloppy();
                        if (!flushed) return false;
                        image = resources.snapshots.Capture();
                        return true;
                    });
                    if (!captured)
                        ReportActionError(flushed ? "Could not capture the state image."
                                                  : "Could not flush floppy changes; state save was canceled.");
                    else if (!snapshotSave.Start(target, std::move(image)))
                        ReportActionError("Could not start saving the state image.");
#ifdef UKNCBTL_TEST_HOOKS
                    else if (smoke.snapshotPath)
                    {
                        const auto alias = target.parent_path() / "." / target.filename();
                        if (!snapshotSave.Pending() || !Conflicts(alias) ||
                            (smoke.boardOperations && smoke.pumpedBoardOperations != 1))
                            return false;
                        smoke.verifiedSnapshotReservation = true;
                    }
#endif
                }
            }
            else if (result->purpose == sdl_file_dialog::Purpose::systemRom)
            {
                const auto& source = path;
                if (romLoad.Pending())
                    ReportActionError("A ROM image is already being loaded.");
                else if (resources.media.Conflicts(source))
                    ReportActionError("The selected file is used by the emulator. Choose another file.");
                else if (!romLoad.Start(source, -1))
                    ReportActionError("Could not start loading the system ROM image.");
                else
                {
                    snapshotLoad.Cancel();
#ifdef UKNCBTL_TEST_HOOKS
                    if (smoke.romPath)
                    {
                        if (!Conflicts(source.parent_path() / "." / source.filename())) return false;
                        if (smoke.romCancel && (!ResetMachine() || !romLoad.Cancelled())) return false;
                    }
#endif
                }
            }
            else if (result->purpose == sdl_file_dialog::Purpose::cartridge)
            {
                const auto& source = path;
                if (romLoad.Pending())
                    ReportActionError("A ROM image is already being loaded.");
                else if (result->slot < 0 || result->slot >= 2 || resources.roms.Inserted(result->slot) ||
                         resources.media.Conflicts(source))
                    ReportActionError("Could not load the ROM cartridge image.");
                else if (!romLoad.Start(source, result->slot))
                    ReportActionError("Could not start loading the ROM cartridge image.");
#ifdef UKNCBTL_TEST_HOOKS
                else if (smoke.romPath)
                {
                    if (!Conflicts(source.parent_path() / "." / source.filename())) return false;
                    if (smoke.romCancel) romLoad.Cancel();
                }
#endif
            }
            else
            {
                const auto& source = path;
                if (diskMount.Pending())
                    ReportActionError("A disk image is already being opened.");
                else if (const auto allowed =
                             resources.media.CheckAttach(result->kind, result->slot, source, result->readOnly);
                         !allowed)
                    ReportMountError(allowed.error());
                else if (!diskMount.Start(result->kind, source, result->slot, result->readOnly))
                    ReportActionError("Could not start opening the disk image.");
#ifdef UKNCBTL_TEST_HOOKS
                else if (smoke.diskMountPath && !Conflicts(source.parent_path() / "." / source.filename()))
                    return false;
#endif
            }
        }
    }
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
    if (!sdl_file_dialog::OpenRom(fileDialog, *resources.window, sdl_file_dialog::Purpose::cartridge, slot))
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
