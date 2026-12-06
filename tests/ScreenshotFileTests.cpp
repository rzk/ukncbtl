/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "ScreenshotFile.h"
#include "AsyncScreenshot.h"
#include "ScreenshotClipboard.h"
#include "VideoDecoder.h"
#include <SDL3/SDL.h>
#include <gtest/gtest.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>
#include <cstddef>
#include <cstdint>
#include <ios>
#include <optional>
#include <system_error>
#include <utility>
#include <variant>

namespace
{
TEST(ScreenshotFile, AddsOnlyMissingExtensionsAccordingToSelectedFormat)
{
    using screenshot_format::Format;
    EXPECT_EQ(screenshot_file::WithDefaultExtension("screen", Format::png), std::filesystem::path("screen.png"));
    EXPECT_EQ(screenshot_file::WithDefaultExtension("screen", Format::bmp), std::filesystem::path("screen.bmp"));
    EXPECT_EQ(screenshot_file::WithDefaultExtension("screen.BMP", Format::png), std::filesystem::path("screen.BMP"));
    EXPECT_EQ(screenshot_file::WithDefaultExtension("screen.other", Format::bmp), std::filesystem::path("screen.other"));
    EXPECT_EQ(screenshot_file::WithDefaultExtension(".bmp", Format::png), std::filesystem::path(".bmp"));
    EXPECT_EQ(screenshot_file::WithDefaultExtension(".PnG", Format::bmp), std::filesystem::path(".PnG"));
    EXPECT_TRUE(screenshot_file::WithDefaultExtension({}, Format::png).empty());
    const std::filesystem::path UNICODE(u8"\u65e5\u672c");
    EXPECT_EQ(screenshot_file::WithDefaultExtension(UNICODE, Format::png), std::filesystem::path(u8"\u65e5\u672c.png"));
}

class ScreenshotFileTest : public testing::Test
{
protected:
  const screenshot_image::Image image{.width = 2, .height = 2, .pixels = {0x00ff0000, 0x0000ff00, 0x000000ff, 0x00ffffff}};
  std::filesystem::path directory;
  void SetUp() override
  {
      directory = std::filesystem::temp_directory_path() /
                  ("ukncbtl-screenshot-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
      ASSERT_TRUE(std::filesystem::create_directory(directory));
  }
    void TearDown() override
    {
        std::error_code error;
        std::filesystem::remove(directory / std::filesystem::path(u8"\u65e5\u672c.BMP"), error);
        std::filesystem::remove(directory / std::filesystem::path(u8"\u65e5\u672c.dat"), error);
        std::filesystem::remove(directory, error);
    }
    std::vector<char> Read(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        EXPECT_TRUE(file);
        return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    }
};

TEST_F(ScreenshotFileTest, SavesBmpAndPngWithExpectedPixels)
{
    for (const bool bmp : {false, true})
    {
        const auto PATH = directory / std::filesystem::path(bmp ? u8"\u65e5\u672c.BMP" : u8"\u65e5\u672c.dat");
        ASSERT_TRUE(screenshot_file::Save(PATH, image));
        const auto BYTES = Read(PATH);
        ASSERT_GT(BYTES.size(), 8U);
        if (bmp) { EXPECT_EQ(BYTES[0], 'B'); EXPECT_EQ(BYTES[1], 'M'); }
        else { EXPECT_EQ(static_cast<unsigned char>(BYTES[0]), 0x89); EXPECT_EQ(BYTES[1], 'P'); }
        SDL_IOStream* io = SDL_IOFromConstMem(BYTES.data(), BYTES.size());
        ASSERT_NE(io, nullptr) << SDL_GetError();
        const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> DECODED(
            bmp ? SDL_LoadBMP_IO(io, true) : SDL_LoadPNG_IO(io, true), SDL_DestroySurface);
        ASSERT_TRUE(DECODED) << SDL_GetError();
        EXPECT_EQ(DECODED->w, 2);
        EXPECT_EQ(DECODED->h, 2);
        Uint8 r = 0, g = 0, b = 0, a = 0;
        ASSERT_TRUE(SDL_ReadSurfacePixel(DECODED.get(), 0, 0, &r, &g, &b, &a));
        EXPECT_EQ(r, 0); EXPECT_EQ(g, 0); EXPECT_EQ(b, 255); EXPECT_EQ(a, 255);
        ASSERT_TRUE(SDL_ReadSurfacePixel(DECODED.get(), 0, 1, &r, &g, &b, &a));
        EXPECT_EQ(r, 255); EXPECT_EQ(g, 0); EXPECT_EQ(b, 0); EXPECT_EQ(a, 255);
    }
}

TEST_F(ScreenshotFileTest, AsyncSaveOwnsImageAndReservesOneJobUntilCollected)
{
    const auto PATH = directory / std::filesystem::path(u8"\u65e5\u672c.BMP");
    screenshot_file::AsyncSave save;
    auto copy = image;
    ASSERT_TRUE(save.Start(PATH, std::move(copy)));
    EXPECT_TRUE(save.Pending());
    EXPECT_EQ(save.Path(), PATH);
    EXPECT_FALSE(save.Start(PATH, image));
    const auto RESULT = save.Finish();
    ASSERT_TRUE(RESULT.has_value());
    EXPECT_TRUE(*RESULT);
    EXPECT_FALSE(save.Pending());
    EXPECT_FALSE(save.Finish().has_value());
    const auto BYTES = Read(PATH);
    ASSERT_GT(BYTES.size(), 2U);
    EXPECT_EQ(BYTES[0], 'B'); EXPECT_EQ(BYTES[1], 'M');
}

TEST_F(ScreenshotFileTest, AsyncSaveReportsFailureAndCanBeReused)
{
    const auto PATH = directory / std::filesystem::path(u8"\u65e5\u672c.BMP");
    screenshot_file::AsyncSave save;
    ASSERT_TRUE(save.Start(PATH, screenshot_image::Image{2, 2, {0}}));
    const auto FAILED = save.Finish();
    ASSERT_TRUE(FAILED.has_value()); EXPECT_FALSE(*FAILED);
    ASSERT_TRUE(save.Start(PATH, image));
    const auto SUCCEEDED = save.Finish();
    ASSERT_TRUE(SUCCEEDED.has_value()); EXPECT_TRUE(*SUCCEEDED);
}

TEST_F(ScreenshotFileTest, AsyncSaveScalesOwnedPixelsAndPreservesDestinationOnFailure)
{
    const auto PATH = directory / std::filesystem::path(u8"\u65e5\u672c.BMP");
    std::vector<std::uint32_t> pixels(video::Width * video::Height, 0x123456);
    pixels.front() = 0xabcdef;
    const auto EXPECTED = screenshot_image::Prepare(pixels, 3);
    ASSERT_TRUE(EXPECTED);
    screenshot_file::AsyncSave save;
    ASSERT_TRUE(save.StartScaled(PATH, pixels, 3));
    pixels.assign(pixels.size(), 0);
    ASSERT_EQ(save.Finish(), screenshot_file::AsyncSave::Result{});
    const auto ASYNCHRONOUS = Read(PATH);
    ASSERT_TRUE(screenshot_file::Save(PATH, *EXPECTED));
    EXPECT_EQ(Read(PATH), ASYNCHRONOUS);
    ASSERT_TRUE(save.StartScaled(PATH, {}, 3));
    const auto failed = save.Finish();
    ASSERT_TRUE(failed.has_value());
    ASSERT_FALSE(failed->has_value());
    using AsyncSave = screenshot_file::AsyncSave;
    EXPECT_EQ(failed->error(), AsyncSave::SaveError{AsyncSave::PreparationError::invalid_pixels});
    EXPECT_EQ(Read(PATH), ASYNCHRONOUS);
}

TEST_F(ScreenshotFileTest, AsyncSaveDestructorWaitsForPendingWrite)
{
    const auto PATH = directory / std::filesystem::path(u8"\u65e5\u672c.BMP");
    { screenshot_file::AsyncSave save; ASSERT_TRUE(save.Start(PATH, image)); }
    EXPECT_GT(Read(PATH).size(), 2U);
}

TEST_F(ScreenshotFileTest, ReportsEncoderErrorsWithoutOverwritingForInvalidPixels)
{
    for (const bool bmp : {false, true})
    {
        const auto PATH = directory / std::filesystem::path(bmp ? u8"\u65e5\u672c.BMP" : u8"\u65e5\u672c.dat");
        ASSERT_TRUE(screenshot_file::Save(PATH, image));
        const auto ORIGINAL = Read(PATH);
        const screenshot_image::Image INVALID{.width = 2, .height = 2, .pixels = {0}};
        const auto RESULT = screenshot_file::Save(PATH, INVALID);
        ASSERT_FALSE(RESULT);
        if (bmp)
        {
            EXPECT_EQ(std::get<bmp_file::Error>(RESULT.error()), bmp_file::Error::invalid_input);
        }
        else
        {
            EXPECT_EQ(std::get<png_file::Error>(RESULT.error()), png_file::Error::invalid_input);
        }
        EXPECT_EQ(Read(PATH), ORIGINAL);
    }
}

TEST_F(ScreenshotFileTest, FailedReplacementPreservesDestinationDirectory)
{
    const auto OCCUPIED = directory / "occupied.bmp";
    ASSERT_TRUE(std::filesystem::create_directory(OCCUPIED));
    { std::ofstream file(OCCUPIED / "keep"); file << "safe"; }
    const auto RESULT = screenshot_file::Save(OCCUPIED, image);
    ASSERT_FALSE(RESULT);
    ASSERT_TRUE(std::holds_alternative<staged_file::Error>(RESULT.error()));
    EXPECT_EQ(std::get<staged_file::Error>(RESULT.error()), staged_file::Error::replace_failed);
    EXPECT_TRUE(std::filesystem::exists(OCCUPIED / "keep"));
    std::error_code error;
    std::filesystem::remove(OCCUPIED / "keep", error);
    std::filesystem::remove(OCCUPIED, error);
}

TEST_F(ScreenshotFileTest, PreparedFrameProducesMatchingFileAndClipboardImages)
{
    ASSERT_TRUE(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
    ASSERT_TRUE(SDL_Init(SDL_INIT_VIDEO)) << SDL_GetError();
    struct Quit { ~Quit() { SDL_Quit(); } } quit;
    std::vector<std::uint32_t> source(video::Width * video::Height);
    for (int y = 0; y < video::Height; ++y)
    {
        for (int x = 0; x < video::Width; ++x)
        {
            source[(y * video::Width) + x] = y < video::Height / 2 ? 0x00ff0000 : 0x000000ff;
        }
    }
    const auto CAPTURE = screenshot_image::Prepare(source, 0);
    ASSERT_TRUE(CAPTURE);
    const auto PATH = directory / std::filesystem::path(u8"\u65e5\u672c.dat");
    ASSERT_TRUE(screenshot_file::Save(PATH, *CAPTURE));
    ASSERT_TRUE(screenshot_clipboard::SetImage(*CAPTURE)) << SDL_GetError();
    const auto FILE_BYTES = Read(PATH);
    std::size_t clipboard_size = 0;
    const std::unique_ptr<void, decltype(&SDL_free)> CLIPBOARD(
        SDL_GetClipboardData("image/bmp", &clipboard_size), SDL_free);
    ASSERT_TRUE(CLIPBOARD);
    const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> PNG(
        SDL_LoadPNG_IO(SDL_IOFromConstMem(FILE_BYTES.data(), FILE_BYTES.size()), true), SDL_DestroySurface);
    const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> bmp(
        SDL_LoadBMP_IO(SDL_IOFromConstMem(CLIPBOARD.get(), clipboard_size), true), SDL_DestroySurface);
    ASSERT_TRUE(PNG); ASSERT_TRUE(bmp);
    for (auto* surface : {PNG.get(), bmp.get()})
    {
        EXPECT_EQ(surface->w, video::Width);
        EXPECT_EQ(surface->h, video::Height);
        Uint8 r = 0, g = 0, b = 0, a = 0;
        ASSERT_TRUE(SDL_ReadSurfacePixel(surface, 0, 0, &r, &g, &b, &a));
        EXPECT_EQ(r, 255); EXPECT_EQ(g, 0); EXPECT_EQ(b, 0);
        ASSERT_TRUE(SDL_ReadSurfacePixel(surface, 0, video::Height - 1, &r, &g, &b, &a));
        EXPECT_EQ(r, 0); EXPECT_EQ(g, 0); EXPECT_EQ(b, 255);
    }
}
}
