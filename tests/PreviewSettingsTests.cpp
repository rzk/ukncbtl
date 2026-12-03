/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "PreviewSettings.h"
#include "util/PathIdentity.h"
#include <gtest/gtest.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <ios>
#include <system_error>

namespace
{
class PreviewSettingsTest : public testing::Test
{
protected:
    std::filesystem::path directory, path;
    void SetUp() override
    {
        directory = std::filesystem::temp_directory_path() /
            ("ukncbtl-preview-settings-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        ASSERT_TRUE(std::filesystem::create_directory(directory));
        path = directory / std::filesystem::path(u8"\u65e5\u672c.ini");
    }
    void TearDown() override
    {
        std::error_code error;
        std::filesystem::remove(path, error);
        std::filesystem::remove(directory / "imported.ini", error);
        std::filesystem::remove(directory, error);
    }
    void Write(const std::string& bytes)
    {
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        ASSERT_TRUE(output.write(bytes.data(), static_cast<std::streamsize>(bytes.size())));
    }
    std::string Read()
    {
        std::ifstream input(path, std::ios::binary);
        return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    }
};

TEST_F(PreviewSettingsTest, MissingFileUsesDefaultsWithoutCreatingIt)
{
    const auto SETTINGS = preview_settings::Load(path);
    ASSERT_TRUE(SETTINGS);
    EXPECT_EQ(SETTINGS->windowWidth, 960);
    EXPECT_EQ(SETTINGS->windowHeight, 720);
    EXPECT_EQ(SETTINGS->screenshotMode, 1);
    EXPECT_TRUE(SETTINGS->sound);
    EXPECT_EQ(SETTINGS->displayMode, 1);
    EXPECT_EQ(SETTINGS->paletteMode, 0);
    EXPECT_EQ(SETTINGS->speed, 1);
    EXPECT_FALSE(SETTINGS->soundAY);
    EXPECT_FALSE(SETTINGS->soundCovox);
    EXPECT_EQ(SETTINGS->volume, 100);
    EXPECT_FALSE(SETTINGS->mouse);
    EXPECT_FALSE(SETTINGS->keyboard);
    EXPECT_TRUE(SETTINGS->autostart);
    EXPECT_FALSE(SETTINGS->spriteViewer);
    EXPECT_EQ(SETTINGS->spriteAddress, 0);
    EXPECT_EQ(SETTINGS->spriteWidth, 2);
    EXPECT_EQ(SETTINGS->spriteMode, 0);
    EXPECT_FALSE(SETTINGS->debuggerVisible);
    EXPECT_FALSE(SETTINGS->consoleVisible);
    EXPECT_FALSE(SETTINGS->debuggerPpu);
    EXPECT_EQ(SETTINGS->networkStation, 0);
    EXPECT_EQ(SETTINGS->cpuBreakpoints, preview_settings::EmptyBreakpoints());
    EXPECT_EQ(SETTINGS->ppuBreakpoints, preview_settings::EmptyBreakpoints());
    EXPECT_FALSE(std::filesystem::exists(path));
}

TEST_F(PreviewSettingsTest, MediaPathsRoundTripAndInvalidEncodedPathsAreIgnored)
{
    preview_settings::Settings input;
    input.restoreMedia = true;
    input.systemRom = directory / std::filesystem::path(u8"\u65e5\u672c rom.bin");
    input.floppies[2] = directory / std::filesystem::path(u8"\u0414\u0438\u0441\u043a;1.dsk");
    input.cartridges[0] = directory / "cart.bin";
    input.hardDisks[1] = directory / "disk.img";
    input.tapePath = directory / std::filesystem::path(u8"\u65e5\u672c.wav");
    input.tapeVisible = true;
    input.floppyReadOnly[2] = true; input.hardDiskReadOnly[1] = true;
    ASSERT_TRUE(preview_settings::Save(path, input));
    const auto LOADED = preview_settings::Load(path);
    ASSERT_TRUE(LOADED);
    EXPECT_TRUE(LOADED->restoreMedia);
    EXPECT_EQ(LOADED->systemRom, input.systemRom);
    EXPECT_EQ(LOADED->floppies, input.floppies);
    EXPECT_EQ(LOADED->cartridges, input.cartridges);
    EXPECT_EQ(LOADED->hardDisks, input.hardDisks);
    EXPECT_EQ(LOADED->tapePath, input.tapePath);
    EXPECT_TRUE(LOADED->tapeVisible);
    EXPECT_EQ(LOADED->floppyReadOnly, input.floppyReadOnly);
    EXPECT_EQ(LOADED->hardDiskReadOnly, input.hardDiskReadOnly);
    Write("[SDLPreview]\nRestoreMedia=1\nFloppyPath0=0061\nFloppyPath1=not-hex\nFloppyPath2=ff\n"
          "FloppyReadOnly0=invalid\nHardDiskReadOnly0=2\n");
    const auto MALFORMED = preview_settings::Load(path);
    ASSERT_TRUE(MALFORMED);
    for (const auto& value : MALFORMED->floppies)
    {
        EXPECT_TRUE(value.empty());
    }
    EXPECT_TRUE(MALFORMED->floppyReadOnly[0]);
    EXPECT_TRUE(MALFORMED->hardDiskReadOnly[0]);
    EXPECT_FALSE(MALFORMED->floppyReadOnly[1]);
}

TEST_F(PreviewSettingsTest, SameFileDetectsExistingAndFuturePathAliases)
{
    const auto ALIAS = directory / "alias.ini";
    struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code ec; std::filesystem::remove(path, ec); } } cleanup{ALIAS};
    EXPECT_TRUE(path_identity::SameFile(path, directory / "." / path.filename()));
    EXPECT_FALSE(path_identity::SameFile(path, ALIAS));
    EXPECT_FALSE(path_identity::SameFile({}, path));
    Write("[SDLPreview]\nSound=1\n");
    std::error_code error;
    std::filesystem::create_hard_link(path, ALIAS, error);
    if (!error)
    {
        EXPECT_TRUE(path_identity::SameFile(path, ALIAS));
    }
}

TEST_F(PreviewSettingsTest, RoundTripsAndPreservesUnrelatedEntries)
{
    Write("; retain\n[Other]\nKey=value\n[SDLPreview]\nExtra=keep\n");
    preview_settings::Settings input{.windowWidth = 1280, .windowHeight = 800, .screenshotMode = 6, .sound = false, .displayMode = 5, .paletteMode = 2, .speed = 0x7ffe, .soundAY = true, .soundCovox = true, .volume = 35, .mouse = true, .keyboard = true, .autostart = false, .spriteViewer = true, .spriteAddress = 012345, .spriteWidth = 8, .spriteMode = 3};
    input.debuggerVisible = true; input.consoleVisible = true; input.debuggerPpu = true;
    input.networkStation = 01234;
    input.memorySource = 5; input.memoryBytes = true; input.memoryHex = true;
    input.toolbar = false; input.statusBar = false;
    input.mediaVisible = true;
    input.traceMask = 0500;
    input.keyboardLegend = 3; input.keyboardScale = 150;
    input.uiTheme = 1; input.uiScale = 150;
    input.uiLayout = "[Window][Debugger]\nPos=20,40\nSize=500,300\n";
    input.cpuBreakpoints[0] = 0; input.cpuBreakpoints[1] = 0177776;
    input.ppuBreakpoints[0] = 01000;
    ASSERT_TRUE(preview_settings::Save(path, input));
    const auto OUTPUT = preview_settings::Load(path);
    ASSERT_TRUE(OUTPUT);
    EXPECT_EQ(OUTPUT->windowWidth, input.windowWidth);
    EXPECT_EQ(OUTPUT->windowHeight, input.windowHeight);
    EXPECT_EQ(OUTPUT->screenshotMode, input.screenshotMode);
    EXPECT_EQ(OUTPUT->sound, input.sound);
    EXPECT_EQ(OUTPUT->displayMode, input.displayMode);
    EXPECT_EQ(OUTPUT->paletteMode, input.paletteMode);
    EXPECT_EQ(OUTPUT->speed, input.speed);
    EXPECT_EQ(OUTPUT->soundAY, input.soundAY);
    EXPECT_EQ(OUTPUT->soundCovox, input.soundCovox);
    EXPECT_EQ(OUTPUT->volume, input.volume);
    EXPECT_EQ(OUTPUT->mouse, input.mouse);
    EXPECT_EQ(OUTPUT->keyboard, input.keyboard);
    EXPECT_EQ(OUTPUT->autostart, input.autostart);
    EXPECT_EQ(OUTPUT->spriteViewer, input.spriteViewer);
    EXPECT_EQ(OUTPUT->spriteAddress, input.spriteAddress);
    EXPECT_EQ(OUTPUT->spriteWidth, input.spriteWidth);
    EXPECT_EQ(OUTPUT->spriteMode, input.spriteMode);
    EXPECT_EQ(OUTPUT->debuggerVisible, input.debuggerVisible);
    EXPECT_EQ(OUTPUT->consoleVisible, input.consoleVisible);
    EXPECT_EQ(OUTPUT->debuggerPpu, input.debuggerPpu);
    EXPECT_EQ(OUTPUT->networkStation, input.networkStation);
    EXPECT_EQ(OUTPUT->memorySource, input.memorySource);
    EXPECT_EQ(OUTPUT->memoryBytes, input.memoryBytes);
    EXPECT_EQ(OUTPUT->memoryHex, input.memoryHex);
    EXPECT_EQ(OUTPUT->toolbar, input.toolbar);
    EXPECT_EQ(OUTPUT->statusBar, input.statusBar);
    EXPECT_EQ(OUTPUT->mediaVisible, input.mediaVisible);
    EXPECT_EQ(OUTPUT->traceMask, input.traceMask);
    EXPECT_EQ(OUTPUT->keyboardLegend, input.keyboardLegend);
    EXPECT_EQ(OUTPUT->keyboardScale, input.keyboardScale);
    EXPECT_EQ(OUTPUT->uiTheme, input.uiTheme);
    EXPECT_EQ(OUTPUT->uiScale, input.uiScale);
    EXPECT_EQ(OUTPUT->uiLayout, input.uiLayout);
    EXPECT_EQ(OUTPUT->cpuBreakpoints, input.cpuBreakpoints);
    EXPECT_EQ(OUTPUT->ppuBreakpoints, input.ppuBreakpoints);
    const auto FILE = IniFile::Open(path);
    ASSERT_TRUE(FILE);
    EXPECT_EQ(FILE->Document().Get(L"Other", L"Key"), L"value");
    EXPECT_EQ(FILE->Document().Get(L"SDLPreview", L"Extra"), L"keep");
    EXPECT_NE(Read().find("; retain"), std::string::npos);
}

TEST_F(PreviewSettingsTest, InvalidOrDuplicateBreakpointsAreIgnoredIndependently)
{
    Write("[SDLPreview]\nDebuggerVisible=2\nConsoleVisible=1\nDebuggerPpu=bad\nMediaVisible=2\nNetworkStation=65536\n"
          "CpuBreakpoint0=1024\nCpuBreakpoint1=3\nCpuBreakpoint2=0\nCpuBreakpoint3=1024\n"
          "CpuBreakpoint4=65535\nCpuBreakpoint5=65534\nPpuBreakpoint0=2048\nPpuBreakpoint1=invalid\n");
    const auto SETTINGS = preview_settings::Load(path);
    ASSERT_TRUE(SETTINGS);
    EXPECT_FALSE(SETTINGS->debuggerVisible);
    EXPECT_TRUE(SETTINGS->consoleVisible);
    EXPECT_FALSE(SETTINGS->debuggerPpu);
    EXPECT_FALSE(SETTINGS->mediaVisible);
    EXPECT_EQ(SETTINGS->networkStation, 0);
    EXPECT_EQ(SETTINGS->cpuBreakpoints[0], 0);
    EXPECT_EQ(SETTINGS->cpuBreakpoints[1], 1024);
    EXPECT_EQ(SETTINGS->cpuBreakpoints[2], 65534);
    EXPECT_EQ(SETTINGS->cpuBreakpoints[3], BreakpointSet::NoBreakpoint);
    EXPECT_EQ(SETTINGS->ppuBreakpoints[0], 2048);
    EXPECT_EQ(SETTINGS->ppuBreakpoints[1], BreakpointSet::NoBreakpoint);
}

TEST_F(PreviewSettingsTest, SavesOnlyPermanentBreakpointsWhileTemporaryRunIsActive)
{
    BreakpointSet points;
    points.SetTemporary(04000);
    ASSERT_TRUE(points.Add(0));
    ASSERT_TRUE(points.Add(02000));
    auto settings = preview_settings::Settings{};
    settings.cpuBreakpoints = points.PermanentAddresses();
    ASSERT_TRUE(preview_settings::Save(path, settings));
    const auto RESTORED = preview_settings::Load(path);
    ASSERT_TRUE(RESTORED);
    EXPECT_EQ(RESTORED->cpuBreakpoints[0], 0);
    EXPECT_EQ(RESTORED->cpuBreakpoints[1], 02000);
    EXPECT_EQ(RESTORED->cpuBreakpoints[2], BreakpointSet::NoBreakpoint);
    EXPECT_EQ(RESTORED->cpuBreakpoints, settings.cpuBreakpoints);
}

TEST_F(PreviewSettingsTest, InvalidValuesFallBackIndependently)
{
    Write("[SDLPreview]\nWindowWidth=999999999\nWindowHeight=700\nScreenshotMode=999\nSound=0\nDisplayMode=8\nPaletteMode=99\nSpeed=4\nSoundAY=2\nSoundCovox=bad\nVolume=101\nMouse=2\nKeyboard=2\nAutostart=2\nSpriteViewer=2\nSpriteAddress=65536\nSpriteWidth=0\nSpriteMode=5\n");
    const auto SETTINGS = preview_settings::Load(path);
    ASSERT_TRUE(SETTINGS);
    EXPECT_EQ(SETTINGS->windowWidth, 960);
    EXPECT_EQ(SETTINGS->windowHeight, 720);
    EXPECT_EQ(SETTINGS->screenshotMode, 1);
    EXPECT_FALSE(SETTINGS->sound);
    EXPECT_EQ(SETTINGS->displayMode, 1);
    EXPECT_EQ(SETTINGS->paletteMode, 0);
    EXPECT_EQ(SETTINGS->speed, 1);
    EXPECT_FALSE(SETTINGS->soundAY);
    EXPECT_FALSE(SETTINGS->soundCovox);
    EXPECT_EQ(SETTINGS->volume, 100);
    EXPECT_FALSE(SETTINGS->mouse);
    EXPECT_FALSE(SETTINGS->keyboard);
    EXPECT_TRUE(SETTINGS->autostart);
    EXPECT_FALSE(SETTINGS->spriteViewer);
    EXPECT_EQ(SETTINGS->spriteAddress, 0);
    EXPECT_EQ(SETTINGS->spriteWidth, 2);
    EXPECT_EQ(SETTINGS->spriteMode, 0);
    Write("[SDLPreview]\nWindowWidth=640\nWindowHeight=480\nScreenshotMode=7\nSound=garbage\nKeyboardLegend=4\nKeyboardScale=10000\n");
    const auto SECOND = preview_settings::Load(path);
    ASSERT_TRUE(SECOND);
    EXPECT_EQ(SECOND->windowWidth, 640);
    EXPECT_EQ(SECOND->windowHeight, 480);
    EXPECT_EQ(SECOND->screenshotMode, 7);
    EXPECT_TRUE(SECOND->sound);
    EXPECT_EQ(SECOND->keyboardLegend, 2);
    EXPECT_EQ(SECOND->keyboardScale, 100);
}

TEST_F(PreviewSettingsTest, InvalidInputOrCorruptFileIsNeverOverwritten)
{
    Write("[SDLPreview]\nSound=1\n");
    const auto ORIGINAL = Read();
    EXPECT_FALSE(preview_settings::Save(path, {1, 720, 1, true}));
    EXPECT_FALSE(preview_settings::Save(path, {960, 720, -1, true}));
    EXPECT_FALSE(preview_settings::Save(path, {960, 720, 8, true}));
    EXPECT_FALSE(preview_settings::Save(path, {960, 720, 1, true, 8, 0}));
    EXPECT_FALSE(preview_settings::Save(path, {960, 720, 1, true, 1, 3}));
    EXPECT_FALSE(preview_settings::Save(path, {960, 720, 1, true, 1, 0, 4}));
    EXPECT_FALSE(preview_settings::Save(path, {960, 720, 1, true, 1, 0, 1, false, false, 101}));
    auto bad_sprite = preview_settings::Settings{};
    bad_sprite.spriteWidth = 0;
    EXPECT_FALSE(preview_settings::Save(path, bad_sprite));
    bad_sprite.spriteWidth = 33;
    EXPECT_FALSE(preview_settings::Save(path, bad_sprite));
    bad_sprite.spriteWidth = 2; bad_sprite.spriteMode = 5;
    EXPECT_FALSE(preview_settings::Save(path, bad_sprite));
    auto bad_memory = preview_settings::Settings{};
    bad_memory.memorySource = 7;
    EXPECT_FALSE(preview_settings::Save(path, bad_memory));
    auto bad_trace = preview_settings::Settings{};
    bad_trace.traceMask = 0040;
    EXPECT_FALSE(preview_settings::Save(path, bad_trace));
    auto bad_keyboard = preview_settings::Settings{};
    bad_keyboard.keyboardLegend = 4;
    EXPECT_FALSE(preview_settings::Save(path, bad_keyboard));
    bad_keyboard.keyboardLegend = 2; bad_keyboard.keyboardScale = 74;
    EXPECT_FALSE(preview_settings::Save(path, bad_keyboard));
    bad_keyboard.keyboardScale = 176;
    EXPECT_FALSE(preview_settings::Save(path, bad_keyboard));
    auto bad_ui = preview_settings::Settings{};
    bad_ui.uiTheme = 3;
    EXPECT_FALSE(preview_settings::Save(path, bad_ui));
    bad_ui.uiTheme = 0; bad_ui.uiScale = 201;
    EXPECT_FALSE(preview_settings::Save(path, bad_ui));
    bad_ui.uiScale = 100; bad_ui.uiLayout = std::string(preview_settings::MaxUiLayoutBytes + 1, 'a');
    EXPECT_FALSE(preview_settings::Save(path, bad_ui));
    bad_ui.uiLayout = std::string("a\0b", 3);
    EXPECT_FALSE(preview_settings::Save(path, bad_ui));
    auto bad_breakpoints = preview_settings::Settings{};
    bad_breakpoints.cpuBreakpoints[0] = 1;
    EXPECT_FALSE(preview_settings::Save(path, bad_breakpoints));
    bad_breakpoints.cpuBreakpoints[0] = 01000; bad_breakpoints.cpuBreakpoints[1] = 01000;
    EXPECT_FALSE(preview_settings::Save(path, bad_breakpoints));
    EXPECT_EQ(Read(), ORIGINAL);
    Write(std::string(1, static_cast<char>(0xff)));
    const auto BAD = Read();
    EXPECT_FALSE(preview_settings::Load(path));
    EXPECT_FALSE(preview_settings::Save(path, {}));
    EXPECT_EQ(Read(), BAD);
    EXPECT_FALSE(preview_settings::Save(directory / "missing" / "settings.ini", {}));
}

TEST_F(PreviewSettingsTest, InvalidLayoutAndAppearanceFallBackIndependently)
{
    Write("[SDLPreview]\nUiTheme=3\nUiScale=74\nUiLayout=0041\nSound=0\n");
    const auto SETTINGS = preview_settings::Load(path);
    ASSERT_TRUE(SETTINGS);
    EXPECT_EQ(SETTINGS->uiTheme, 0);
    EXPECT_EQ(SETTINGS->uiScale, 100);
    EXPECT_TRUE(SETTINGS->uiLayout.empty());
    EXPECT_FALSE(SETTINGS->sound);
}
}
