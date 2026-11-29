/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include "util/SdlThreadCleanup.h"
#include <algorithm>
#include <system_error>

namespace sdl_frontend
{
bool StartAudioOpen(sdl_audio::AsyncDeviceOpen& audioOpen, const preview_settings::Settings& settings,
                    SDL_AudioDeviceID device)
{
    if (!(SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) return false;
    return audioOpen.Start(device, settings.speed, settings.volume);
}

bool Session::RequestAudioOpen(SDL_AudioDeviceID device, AudioOpenPurpose purpose)
{
    if (!StartAudioOpen(resources.audioOpen, resources.settings, device)) return false;
    audioOpenPurpose = purpose;
    return true;
}

void Session::ReportStartupAudioFailure(const char* error)
{
    SDL_Log("Audio unavailable: %s", error);
    if (!smokeOptions.enabled && initialSound) ReportActionError("Audio is unavailable. Use Audio > Output to retry.");
}

bool Session::RunAudioOperation(std::function<bool()> operation)
{
    return RunBoardOperation(
        [operation = std::move(operation)] {
            thread_local const SdlThreadCleanup cleanup;
            return operation();
        }
#ifdef UKNCBTL_TEST_HOOKS
        ,
        smoke.audioOverlap
#else
        ,
        false
#endif
    );
}

void Session::ReportAudioError()
{
    ReportActionError("Audio failed. Use Audio > Output to retry.");
}

bool Session::CloseFailedAudio(const char* message)
{
    SDL_Log("%s: %s", message, SDL_GetError());
    resources.audio.Close();
    return false;
}

bool Session::UpdateAudio(bool active, bool speedChanged, bool volumeChanged)
{
    if (audioDeviceLost || !resources.audio.IsOpen() ||
        (!speedChanged && !volumeChanged && resources.audio.Active() == active))
        return true;
    const bool updated = RunAudioOperation([&] {
        if ((speedChanged && !resources.audio.Reset()) ||
            ((speedChanged || volumeChanged) &&
             !resources.audio.Configure(resources.settings.speed, resources.settings.volume)))
            return CloseFailedAudio("Audio configuration failed");
        if (!resources.audio.SetActive(active)) return CloseFailedAudio("Audio device failed");
        return true;
    });
    if (!updated) ReportAudioError();
    return updated;
}

void Session::HandleAudioSubmissionFailure()
{
    SDL_Log("Audio submission failed.");
    (void)RunAudioOperation([&] {
        resources.audio.Close();
        return true;
    });
    ReportAudioError();
}

void Session::AudioRecoveryFailed()
{
    audioDeviceLost = false;
    (void)RunAudioOperation([&] {
        resources.audio.Close();
        return true;
    });
    ReportActionError("Audio output was disconnected. Use Audio > Output to retry.");
}

void Session::StartAudioRecovery()
{
    if (!RequestAudioOpen(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, AudioOpenPurpose::recovery)) AudioRecoveryFailed();
}

void Session::RefreshAudioDevices()
{
    if (!audioDevicesStale || audioDeviceScan.Pending() || !(SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO)) return;
    audioDevicesStale = false;
    try
    {
        audioDeviceScan.Start([] {
            thread_local const SdlThreadCleanup cleanup;
            return sdl_audio::PlaybackDevices();
        });
    }
    catch (const std::system_error&)
    {
        SDL_Log("Could not start the audio device scan");
    }
}

bool Session::CollectAudio()
{
    if (audioDeviceScan.Ready())
    {
        try
        {
            auto devices = audioDeviceScan.Take();
            if (!audioDevicesStale) audioDevices = std::move(devices);
        }
        catch (const std::exception&)
        {
            SDL_Log("Could not scan audio output devices");
        }
    }
    bool collectAudioOpen = true;
#ifdef UKNCBTL_TEST_HOOKS
    // Exercise a guest frame while the detached replacement is outstanding.
    collectAudioOpen = !smoke.audioOverlap || !smoke.removedAudioDevice || frames >= 2;
    if (smokeOptions.audioStartupOverlap)
    {
        collectAudioOpen = frames > 0;
        RefreshAudioDevices();
    }
#endif
    if (auto opened = collectAudioOpen ? resources.audioOpen.Poll() : std::nullopt)
    {
#ifdef UKNCBTL_TEST_HOOKS
        const auto before = smoke.pumpedBoardOperations;
#endif
        const bool installed = opened->prepared && RunAudioOperation([&] {
                                   return resources.audio.Install(std::move(opened->prepared), resources.settings.speed,
                                                                  resources.settings.volume, running && soundEnabled);
                               });
        if (installed)
        {
            if (audioDeviceLost)
                ReportActionError(opened->device == SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK
                                      ? "Audio output was disconnected; switched to the system default."
                                      : "Audio output was disconnected; switched to the selected device.");
            audioDeviceLost = false;
#ifdef UKNCBTL_TEST_HOOKS
            if (smokeOptions.audioStartupOverlap && audioOpenPurpose == AudioOpenPurpose::startup)
                smoke.verifiedAudioStartup = frames > 0 && resources.audio.IsOpen() && resources.audio.Active();
            if (smoke.audioOverlap && smoke.removedAudioDevice && !smoke.verifiedAudioReplacement)
            {
                if (!resources.audio.Active() || resources.audio.LogicalDevice() == smoke.removedAudioDevice ||
                    frames < 2 || smoke.pumpedBoardOperations - before != 1)
                {
                    SDL_Log("Replacement audio check failed: active=%d old=%u new=%u frames=%u operations=%u",
                            resources.audio.Active(), smoke.removedAudioDevice, resources.audio.LogicalDevice(), frames,
                            smoke.pumpedBoardOperations - before);
                    return false;
                }
                smoke.verifiedAudioReplacement = true;
            }
#endif
        }
        else if (audioDeviceLost)
        {
            if (audioOpenPurpose == AudioOpenPurpose::recovery)
                AudioRecoveryFailed();
            else
                StartAudioRecovery();
        }
        else if (audioOpenPurpose == AudioOpenPurpose::startup)
            ReportStartupAudioFailure(opened->error.empty() ? "Could not install audio output" : opened->error.c_str());
        else
            ReportActionError("Could not open the selected audio device.");
    }
    if (!audioDeviceLost && !resources.audio.CheckSubmission()) HandleAudioSubmissionFailure();
    return true;
}
} // namespace sdl_frontend
