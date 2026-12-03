/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "SdlScreenRenderer.h"
#include "util/Profiler.h"
#include <algorithm>
#include <limits>
#include <utility>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>

sdl_screen::Renderer::Renderer(SDL_Renderer& renderer) : renderer_(&renderer) {}

std::expected<void, sdl_screen::Error> sdl_screen::Renderer::UploadTopDown(
    int width, int height, std::span<const std::uint32_t> pixels)
{
    UKNC_PROFILE_SCOPE("Screen texture upload");
    if (width <= 0 || height <= 0 || width > std::numeric_limits<int>::max() / 4)
    {
        return std::unexpected(Error::invalid_image);
    }
    const auto COUNT = static_cast<std::uint64_t>(width) * height;
    if (COUNT > pixels.size() || COUNT > std::numeric_limits<std::uint32_t>::max() / 4)
    {
        return std::unexpected(Error::invalid_image);
    }

    if (!texture_ || width_ != width || height_ != height)
    {
        std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> replacement(
            SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING,
                width, height), SDL_DestroyTexture);
        if (!replacement || !SDL_SetTextureBlendMode(replacement.get(), SDL_BLENDMODE_NONE) ||
            !SDL_SetTextureScaleMode(replacement.get(), SDL_SCALEMODE_NEAREST))
        {
            return std::unexpected(Error::sdl_failure);
        }
        texture_ = std::move(replacement);
        width_ = width;
        height_ = height;
    }
    void* destination = nullptr;
    int pitch = 0;
    if (!SDL_LockTexture(texture_.get(), nullptr, &destination, &pitch))
    {
        Invalidate();
        return std::unexpected(Error::sdl_failure);
    }
    std::unique_ptr<SDL_Texture, decltype(&SDL_UnlockTexture)> lock(texture_.get(), SDL_UnlockTexture);
    const auto ROW_BYTES = static_cast<std::size_t>(width) * sizeof(std::uint32_t);
    const bool VALID = (destination != nullptr) && pitch > 0 && static_cast<std::size_t>(pitch) >= ROW_BYTES &&
                       static_cast<std::uint64_t>(pitch) * height <= std::numeric_limits<std::size_t>::max();
    if (!VALID)
    {
        lock.reset();
        Invalidate();
        return std::unexpected(Error::sdl_failure);
    }
    const auto STRIDE = static_cast<std::size_t>(pitch);
    const auto OUTPUT_SIZE = ((static_cast<std::size_t>(height) - 1) * STRIDE) + ROW_BYTES;
    auto output = std::span(static_cast<std::byte*>(destination), OUTPUT_SIZE);
    const auto INPUT = std::as_bytes(pixels.first(static_cast<std::size_t>(COUNT)));
    if (STRIDE == ROW_BYTES)
    {
        std::ranges::copy(INPUT, output.begin());
    }
    else
    {
        for (std::size_t row = 0; row < static_cast<std::size_t>(height); ++row)
        {
            std::ranges::copy(INPUT.subspan(row * ROW_BYTES, ROW_BYTES), output.subspan(row * STRIDE, ROW_BYTES).begin());
        }
    }
    return {};
}

std::expected<void, sdl_screen::Error> sdl_screen::Renderer::Draw(
    const SDL_FRect& destination, const SDL_FRect* source) const
{
    UKNC_PROFILE_SCOPE("Screen draw");
    if (!texture_)
    {
        return std::unexpected(Error::invalid_image);
    }
    if (!SDL_RenderTexture(renderer_, texture_.get(), source, &destination))
    {
        return std::unexpected(Error::sdl_failure);
    }
    return {};
}

void sdl_screen::Renderer::Invalidate() { texture_.reset(); }
