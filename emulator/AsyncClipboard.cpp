/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "AsyncClipboard.h"
#include "util/SdlThreadCleanup.h"
#include <SDL3/SDL_clipboard.h>
#include <chrono>
#include <utility>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <vector>
#ifdef UKNCBTL_CLIPBOARD_TEST_HOOKS
#include "ClipboardTestHooks.h"
#include <atomic>
#include <thread>

namespace
{
std::atomic<bool> holdEncoding{false};
}

void screenshot_clipboard::testing::HoldEncoding(bool hold)
{
    holdEncoding.store(hold);
}
#endif

namespace
{
std::expected<screenshot_clipboard::Prepared, screenshot_clipboard::Error> EncodeImage(const screenshot_image::Image& image)
{
#ifdef UKNCBTL_CLIPBOARD_TEST_HOOKS
    const auto DEADLINE = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (holdEncoding.load())
    {
        if (std::chrono::steady_clock::now() >= DEADLINE)
        {
            return std::unexpected(screenshot_clipboard::Error::encode_failed);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
#endif
    thread_local const SdlThreadCleanup CLEANUP;
    return screenshot_clipboard::Encode(image);
}
}

bool screenshot_clipboard::AsyncCopy::Start(const screenshot_image::Image& image)
{
    if (ImagePending())
    {
        return false;
    }
    try
    {
        image_.result.Start([image] { return EncodeImage(image); });
        image_.order = ++nextOrder_;
        return true;
    }
    catch (...) { return false; }
}

bool screenshot_clipboard::AsyncCopy::StartScaled(const std::vector<std::uint32_t>& pixels, int mode)
{
    if (ImagePending())
    {
        return false;
    }
    try
    {
        image_.result.Start([pixels, mode] {
            const auto IMAGE = screenshot_image::Prepare(pixels, mode);
            if (!IMAGE)
            {
                return std::expected<Prepared, Error>(std::unexpected(Error::invalid_image));
            }
            return EncodeImage(*IMAGE);
        });
        image_.order = ++nextOrder_;
        return true;
    }
    catch (...) { return false; }
}

bool screenshot_clipboard::AsyncCopy::StartText(std::move_only_function<std::optional<std::string>()> prepare)
{
    if (TextPending() || !prepare)
    {
        return false;
    }
    try
    {
        text_.result.Start(std::move(prepare));
        text_.order = ++nextOrder_;
        return true;
    }
    catch (...) { return false; }
}

std::optional<screenshot_clipboard::AsyncCopy::Kind> screenshot_clipboard::AsyncCopy::NewestPending() const
{
    if (TextPending() && (!ImagePending() || text_.order > image_.order))
    {
        return Kind::text;
    }
    if (ImagePending())
    {
        return Kind::image;
    }
    return std::nullopt;
}

std::optional<screenshot_clipboard::AsyncCopy::Completion> screenshot_clipboard::AsyncCopy::Poll()
{
    const auto KIND = NewestPending();
    if (!KIND)
    {
        return std::nullopt;
    }
    if (!(*KIND == Kind::image ? image_.result.Ready() : text_.result.Ready()))
    {
        return std::nullopt;
    }
    return Finish(*KIND);
}

bool screenshot_clipboard::AsyncCopy::SetText(const char* text)
{
    if (!SDL_SetClipboardText(text))
    {
        return false;
    }
    lastWritten_ = ++nextOrder_;
    return true;
}

std::optional<screenshot_clipboard::AsyncCopy::Completion> screenshot_clipboard::AsyncCopy::Finish()
{
    if (const auto KIND = NewestPending())
    {
        return Finish(*KIND);
    }
    return std::nullopt;
}

screenshot_clipboard::AsyncCopy::Completion screenshot_clipboard::AsyncCopy::Finish(Kind kind)
{
    const auto ORDER = kind == Kind::image ? image_.order : text_.order;
    const bool SUPERSEDED = ORDER < lastWritten_;
    bool written = false;
    try
    {
        if (kind == Kind::image)
        {
            auto encoded = image_.result.Take();
            written = !SUPERSEDED && encoded && SetPrepared(std::move(*encoded));
        }
        else
        {
            auto text = text_.result.Take();
            written = !SUPERSEDED && text && SDL_SetClipboardText(text->c_str());
        }
    }
    catch (...) {}
    if (written)
    {
        lastWritten_ = ORDER;
    }
    return {.kind = kind, .outcome = written ? Outcome::copied : SUPERSEDED ? Outcome::superseded
                                                                            : Outcome::failed};
}
