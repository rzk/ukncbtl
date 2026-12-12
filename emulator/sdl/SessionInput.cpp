/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include "emubase/Board.h"
#include "util/Profiler.h"
#include <imgui_impl_sdl3.h>
#include <algorithm>
#include <cstdint>
#include <utility>

namespace sdl_frontend
{
void Session::DeliverInput(const replay::Input& input)
{
    replay::ApplyInput(resources.board, input);
    if (replayRecorder)
    {
        replayRecorder->RecordInput(input);
    }
}

void Session::QueueKey(sdl_keyboard::Source source, sdl_keyboard::Event event)
{
    if (const auto MERGED = keyMerge.Transition(source, event))
    {
        keyDelivery.Push(*MERGED);
    }
}

void Session::ReleasePhysicalKeys()
{
    for (const auto EVENT : keyboard.ReleaseAll())
    {
        QueueKey(sdl_keyboard::Source::physical, EVENT);
    }
}

void Session::ReleaseVirtualKeys()
{
    for (std::uint8_t scan = 1; scan < 128; ++scan)
    {
        if (virtualKeys.Down(scan))
        {
            QueueKey(sdl_keyboard::Source::virtualKey, {.scan = scan, .pressed = false});
        }
    }
    virtualKeys.Reset();
    autoBoot.Cancel();
}

void Session::ReleaseMouse()
{
    mouse.Reset();
    DeliverInput(mouse_input::Sample{});
}

void Session::ReleaseKeys()
{
    (void)keyboard.ReleaseAll();
    virtualKeys.Reset();
    keyMerge.Reset();
    for (const auto EVENT : keyDelivery.Reset())
    {
        DeliverInput(replay::KeyTransition{EVENT.scan, EVENT.pressed});
    }
}

bool Session::PollEvents(UiFrame& ui)
{
    UKNC_PROFILE_SCOPE("SDL events");
    SDL_Event event;
    while (SDL_PollEvent(&event))
    {
        if (resources.completionWake.Consume(event.type))
        {
            ui.backgroundCompletedDuringEvents = true;
            continue;
        }
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.slowFrame && event.type == smoke.slowEventType)
        {
            ++smoke.receivedSlowEvents;
            if (event.user.code != smoke.receivedSlowEvents)
            {
                return false;
            }
        }
#endif
        ImGui_ImplSDL3_ProcessEvent(&event);
        if (event.type == SDL_EVENT_RENDER_DEVICE_RESET || event.type == SDL_EVENT_RENDER_TARGETS_RESET)
        {
            screen.Invalidate();
            screenNeedsUpload = true;
            spriteTexture.Invalidate();
        }
        if ((event.type == SDL_EVENT_AUDIO_DEVICE_ADDED || event.type == SDL_EVENT_AUDIO_DEVICE_REMOVED) &&
            !event.adevice.recording)
        {
            audioDevicesStale = true;
            if (event.type == SDL_EVENT_AUDIO_DEVICE_REMOVED)
            {
                resources.audioOpen.DeviceRemoved(event.adevice.which);
                std::erase_if(audioDevices, [&](const auto& device) { return device.id == event.adevice.which; });
                if (!done && !audioDeviceLost && resources.audio.MatchesRemoval(event.adevice.which, false))
                {
                    audioDeviceLost = true;
                    if (!resources.audioOpen.Pending())
                    {
                        StartAudioRecovery();
                    }
#ifdef UKNCBTL_TEST_HOOKS
                    if (smoke.audioOpenExit && event.adevice.which == smoke.removedAudioDevice)
                    {
                        if (!resources.audioOpen.Pending() || !audioDeviceLost)
                        {
                            return false;
                        }
                        smoke.verifiedAudioOpenExit = true;
                        done = true;
                    }
#endif
                }
            }
        }
        if (!replayRecorder && (event.type == SDL_EVENT_DROP_BEGIN || event.type == SDL_EVENT_DROP_FILE ||
             event.type == SDL_EVENT_DROP_COMPLETE) &&
            event.drop.windowID == SDL_GetWindowID(resources.window))
        {
            if (event.type == SDL_EVENT_DROP_BEGIN)
            {
                dropBatch.Begin();
            }
            else if (event.type == SDL_EVENT_DROP_FILE)
            {
                dropBatch.Add(event.drop.data);
            }
            else if (event.type == SDL_EVENT_DROP_COMPLETE)
            {
                auto path = dropBatch.Finish();
                if (dropBatch.Rejected())
                {
                    actionError = "Drop one file at a time.";
                    showActionError = true;
                }
                else if (path)
                {
                    if (fileDialog->Pending() || droppedFile)
                    {
                        actionError = "Finish the current file selection before dropping another file.";
                        showActionError = true;
                    }
                    else
                    {
                        droppedFile = std::move(path);
                        dropReadOnly = false;
                        showDropChooser = true;
                    }
                }
            }
        }
        if (event.type == SDL_EVENT_KEY_DOWN && event.key.windowID == SDL_GetWindowID(resources.window))
        {
            if (const auto SHORTCUT = sdl_shortcuts::Classify(event.key);
                SHORTCUT && (!replayRecorder || *SHORTCUT == sdl_shortcuts::Action::fullscreen))
            {
                ui.shortcuts.push_back(*SHORTCUT);
            }
        }
        if ((event.type == SDL_EVENT_MOUSE_MOTION && event.motion.windowID == SDL_GetWindowID(resources.window)) ||
            ((event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP) &&
                event.button.windowID == SDL_GetWindowID(resources.window)))
        {
            ui.mouseEvents.push_back(event);
        }
        if ((event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) &&
            event.key.windowID == SDL_GetWindowID(resources.window))
        {
            const auto KEY = keyboard.Transition(event.key.scancode, event.type == SDL_EVENT_KEY_DOWN, event.key.repeat,
                                                 !running || ImGui::GetIO().WantCaptureKeyboard,
                                                 (resources.board.GetKeyboardRegister() & KEYB_LAT) != 0);
            if (KEY)
            {
                QueueKey(sdl_keyboard::Source::physical, *KEY);
            }
        }
        if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST && event.window.windowID == SDL_GetWindowID(resources.window))
        {
            ReleaseKeys();
            ui.focusLost = true;
        }
        if (event.type == SDL_EVENT_QUIT || (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                                                event.window.windowID == SDL_GetWindowID(resources.window)))
        {
            done = true;
        }
    }
    return true;
}
} // namespace sdl_frontend
