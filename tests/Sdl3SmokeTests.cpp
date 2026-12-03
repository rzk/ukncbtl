/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include <SDL3/SDL.h>
#include <gtest/gtest.h>
#include <memory>

TEST(Sdl3Smoke, SavesAndLoadsPngWithoutVideoInitialization)
{
    EXPECT_GE(SDL_GetVersion(), SDL_VERSIONNUM(3, 4, 0));
    const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> SURFACE(
        SDL_CreateSurface(2, 2, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    ASSERT_TRUE(SURFACE) << SDL_GetError();
    ASSERT_TRUE(SDL_FillSurfaceRect(SURFACE.get(), nullptr, SDL_MapSurfaceRGBA(SURFACE.get(), 12, 34, 56, 255))) << SDL_GetError();
    const std::unique_ptr<SDL_IOStream, decltype(&SDL_CloseIO)> IO(SDL_IOFromDynamicMem(), SDL_CloseIO);
    ASSERT_TRUE(IO) << SDL_GetError();
    ASSERT_TRUE(SDL_SavePNG_IO(SURFACE.get(), IO.get(), false)) << SDL_GetError();
    ASSERT_EQ(SDL_SeekIO(IO.get(), 0, SDL_IO_SEEK_SET), 0) << SDL_GetError();
    const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> DECODED(SDL_LoadPNG_IO(IO.get(), false), SDL_DestroySurface);
    ASSERT_TRUE(DECODED) << SDL_GetError();
    EXPECT_EQ(DECODED->w, 2);
    EXPECT_EQ(DECODED->h, 2);
    Uint8 r = 0, g = 0, b = 0, a = 0;
    ASSERT_TRUE(SDL_ReadSurfacePixel(DECODED.get(), 1, 1, &r, &g, &b, &a)) << SDL_GetError();
    EXPECT_EQ(r, 12);
    EXPECT_EQ(g, 34);
    EXPECT_EQ(b, 56);
    EXPECT_EQ(a, 255);
}
