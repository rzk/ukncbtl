/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Session.h"

#include "ScreenTextCapture.h"
#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>

namespace sdl_frontend
{
Session::ImGuiClipboard::ImGuiClipboard(screenshot_clipboard::AsyncCopy& clipboard)
{
    io.Platform_ClipboardUserData = &clipboard;
    io.Platform_SetClipboardTextFn = [](ImGuiContext*, const char* text) {
        auto& copy = *static_cast<screenshot_clipboard::AsyncCopy*>(ImGui::GetPlatformIO().Platform_ClipboardUserData);
        (void)copy.SetText(text);
    };
}

Session::ImGuiClipboard::~ImGuiClipboard()
{
    io.Platform_SetClipboardTextFn = previousSetter;
    io.Platform_ClipboardUserData = previousUserData;
}

bool Session::StartScreenTextCopy()
{
    try
    {
        auto input = std::make_unique<screen_text::CaptureInput>();
        screen_text::Capture(resources.board, *input);
        auto recognize = [input = std::move(input)] { return screen_text::Recognize(*input); };
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.clipboardSupersede)
        {
            return clipboardCopy.StartText([recognize = std::move(recognize), this] {
                const auto DEADLINE = std::chrono::steady_clock::now() + std::chrono::seconds(3);
                while (!smoke.releaseScreenText.load() && std::chrono::steady_clock::now() < DEADLINE)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                if (!smoke.releaseScreenText.load())
                {
                    return std::optional<std::string>{};
                }
                return recognize();
            });
        }
#endif
        return clipboardCopy.StartText(std::move(recognize));
    }
    catch (...)
    {
        return false;
    }
}

bool Session::CollectClipboard([[maybe_unused]] bool duringFrame)
{
    while (const auto COPIED = clipboardCopy.Poll())
    {
        if (COPIED->outcome == ClipboardCopy::Outcome::failed)
        {
            ReportActionError(COPIED->kind == ClipboardCopy::Kind::image ? clipboardError : screenTextError);
        }
#ifdef UKNCBTL_TEST_HOOKS
        if (smoke.copyScreenshot && COPIED->kind == ClipboardCopy::Kind::image)
        {
            if (smoke.clipboardDuringFrame ? (!duringFrame || frames != 0) : frames < 3)
            {
                return false;
            }
            if (smoke.clipboardSupersede)
            {
                const std::unique_ptr<char, decltype(&SDL_free)> TEXT(SDL_GetClipboardText(), SDL_free);
                const bool EXPECTED_TEXT = smoke.imGuiClipboard
                                              ? TEXT && std::string_view(TEXT.get()) == SmokeTest::clipboardTestText
                                              : ScreenTextOnClipboard();
                smoke.verifiedTestClipboard =
                    COPIED->outcome == ClipboardCopy::Outcome::superseded && EXPECTED_TEXT && !ImageOnClipboard();
            }
            else
            {
                smoke.verifiedTestClipboard = COPIED->outcome == ClipboardCopy::Outcome::copied && ImageOnClipboard();
            }
            if (!smoke.verifiedTestClipboard)
            {
                return false;
            }
        }
#endif
    }
    return true;
}

#ifdef UKNCBTL_TEST_HOOKS
bool Session::ImageOnClipboard()
{
    return SDL_HasClipboardData("image/bmp") && SDL_HasClipboardData("image/png");
}
bool Session::ScreenTextOnClipboard()
{
    const std::unique_ptr<char, decltype(&SDL_free)> TEXT(SDL_GetClipboardText(), SDL_free);
    const std::string_view CONTENTS(TEXT ? TEXT.get() : "");
    return CONTENTS.ends_with("\r\n") && std::ranges::count(CONTENTS, '\n') == 26;
}

#endif
} // namespace sdl_frontend
