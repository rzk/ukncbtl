/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "PreviewSettings.h"
#include "util/Profiler.h"
#include "FramePacing.h"
#include "util/ScreenScale.h"
#include "util/SettingsCodec.h"
#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string_view>
#include <system_error>

namespace
{
constexpr std::wstring_view section = L"SDLPreview";
constexpr std::wstring_view hexDigits = L"0123456789abcdef";

std::optional<std::wstring> EncodeLayout(std::string_view layout)
{
    if (layout.size() > preview_settings::MaxUiLayoutBytes || layout.contains('\0'))
    {
        return std::nullopt;
    }
    const auto BYTES = std::span(reinterpret_cast<const std::uint8_t*>(layout.data()), layout.size());
    if (!ini_encoding::Decode(BYTES))
    {
        return std::nullopt;
    }
    std::wstring result;
    result.reserve(layout.size() * 2);
    for (const auto CH : layout)
    { const auto BYTE = static_cast<unsigned char>(CH); result.push_back(hexDigits[BYTE >> 4]); result.push_back(hexDigits[BYTE & 15]); }
    return result;
}

std::optional<std::string> DecodeLayout(std::wstring_view text)
{
    if (((text.size() & 1) != 0U) || text.size() > preview_settings::MaxUiLayoutBytes * 2)
    {
        return std::nullopt;
    }
    const auto DIGIT = [](wchar_t ch) -> int {
        if (ch >= L'0' && ch <= L'9')
        {
            return ch - L'0';
        }
        if (ch >= L'a' && ch <= L'f')
        {
            return ch - L'a' + 10;
        }
        if (ch >= L'A' && ch <= L'F')
        {
            return ch - L'A' + 10;
        }
        return -1;
    };
    std::string result;
    result.reserve(text.size() / 2);
    for (std::size_t index = 0; index < text.size(); index += 2)
    {
        const int HIGH = DIGIT(text[index]), LOW = DIGIT(text[index + 1]);
        if (HIGH < 0 || LOW < 0 || (HIGH == 0 && LOW == 0))
        {
            return std::nullopt;
        }
        result.push_back(static_cast<char>((HIGH * 16) + LOW));
    }
    const auto BYTES = std::span(reinterpret_cast<const std::uint8_t*>(result.data()), result.size());
    if (!ini_encoding::Decode(BYTES))
    {
        return std::nullopt;
    }
    return result;
}

// Hexadecimal UTF-8 keeps INI delimiters, whitespace and newlines in paths
// unambiguous and independent of the host's native path encoding.
std::optional<std::wstring> EncodePath(const std::filesystem::path& path)
{
    try
    {
        const auto UTF8 = path.u8string();
        if (UTF8.size() > 32768)
        {
            return std::nullopt;
        }
        std::wstring result;
        result.reserve(UTF8.size() * 2);
        for (const auto VALUE : UTF8)
        { const auto BYTE = static_cast<unsigned char>(VALUE); result.push_back(hexDigits[BYTE >> 4]); result.push_back(hexDigits[BYTE & 15]); }
        return result;
    }
    catch (const std::filesystem::filesystem_error&) { return std::nullopt; }
}

std::optional<std::filesystem::path> DecodePath(std::wstring_view text)
{
    if (((text.size() % 2) != 0U) || text.size() > 65536)
    {
        return std::nullopt;
    }
    const auto DIGIT = [](wchar_t ch) -> int {
        if (ch >= L'0' && ch <= L'9')
        {
            return ch - L'0';
        }
        if (ch >= L'a' && ch <= L'f')
        {
            return ch - L'a' + 10;
        }
        if (ch >= L'A' && ch <= L'F')
        {
            return ch - L'A' + 10;
        }
        return -1;
    };
    std::u8string utf8;
    utf8.reserve(text.size() / 2);
    for (std::size_t i = 0; i < text.size(); i += 2)
    {
        const int HI = DIGIT(text[i]), LO = DIGIT(text[i + 1]);
        if (HI < 0 || LO < 0 || (HI == 0 && LO == 0))
        {
            return std::nullopt;
        }
        utf8.push_back(static_cast<char8_t>((HI * 16) + LO));
    }
    const auto BYTES = std::span(reinterpret_cast<const std::uint8_t*>(utf8.data()), utf8.size());
    if (!ini_encoding::Decode(BYTES))
    {
        return std::nullopt;
    }
    try { return std::filesystem::path(utf8); }
    catch (const std::filesystem::filesystem_error&) { return std::nullopt; }
}

std::filesystem::path ReadPath(const IniDocument& doc, std::wstring_view key)
{
    const auto TEXT = doc.Get(section, key);
    return TEXT ? DecodePath(*TEXT).value_or(std::filesystem::path{}) : std::filesystem::path{};
}

bool WritePath(IniDocument& doc, std::wstring_view key, const std::filesystem::path& path)
{
    const auto ENCODED = EncodePath(path);
    return ENCODED && doc.Set(section, key, *ENCODED);
}

std::expected<std::optional<IniFile>, IniFileError> Read(const std::filesystem::path& path)
{
    if (path.empty())
    {
        return std::unexpected(IniFileError::open_failed);
    }
    std::error_code error;
    const bool EXISTS = std::filesystem::exists(path, error);
    if (error)
    {
        return std::unexpected(IniFileError::open_failed);
    }
    if (!EXISTS)
    {
        return std::optional<IniFile>{};
    }
    auto file = IniFile::Open(path);
    if (!file)
    {
        return std::unexpected(file.error());
    }
    return std::optional<IniFile>{std::move(*file)};
}

std::optional<std::uint32_t> Number(const IniDocument& doc, std::wstring_view key)
{
    const auto TEXT = doc.Get(section, key);
    return TEXT && TEXT->size() < 64 ? settings_codec::DecodeUnsignedDecimal(*TEXT) : std::nullopt;
}

bool ReadOnlySetting(const IniDocument& doc, std::wstring_view key)
{
    if (!doc.Get(section, key))
    {
        return false; // Older settings did not have a mount mode.
    }
    const auto VALUE = Number(doc, key);
    return !VALUE || *VALUE != 0; // Malformed values must not enable writes.
}

using SavedBreakpoints = std::array<std::uint16_t, BreakpointSet::Capacity - 1>;
std::wstring BreakpointKey(std::wstring_view prefix, std::size_t index)
{ return std::wstring(prefix) + std::to_wstring(index); }

SavedBreakpoints ReadBreakpoints(const IniDocument& doc, std::wstring_view prefix)
{
    auto result = preview_settings::EmptyBreakpoints();
    std::size_t count = 0;
    for (std::size_t index = 0; index < result.size(); ++index)
    {
        const auto VALUE = Number(doc, BreakpointKey(prefix, index));
        if (!VALUE || *VALUE >= BreakpointSet::NoBreakpoint || ((*VALUE & 1) != 0U))
        {
            continue;
        }
        const auto ADDRESS = static_cast<std::uint16_t>(*VALUE);
        if (std::find(result.begin(), result.begin() + count, ADDRESS) == result.begin() + count)
        {
            result[count++] = ADDRESS;
        }
    }
    std::sort(result.begin(), result.begin() + count);
    return result;
}

bool ValidBreakpoints(const SavedBreakpoints& values)
{
    for (std::size_t index = 0; index < values.size(); ++index)
    {
        const auto VALUE = values[index];
        if (VALUE == BreakpointSet::NoBreakpoint)
        {
            continue;
        }
        if (((VALUE & 1) != 0) || std::find(values.begin(), values.begin() + index, VALUE) != values.begin() + index)
        {
            return false;
        }
    }
    return true;
}
}

bool preview_settings::ValidWindowSize(int width, int height)
{
    return width >= 320 && width <= 7680 && height >= 240 && height <= 4320;
}

std::expected<preview_settings::Settings, IniFileError> preview_settings::Load(const std::filesystem::path& path)
{
    UKNC_PROFILE_SCOPE("Load settings");
    auto file = Read(path);
    if (!file)
    {
        return std::unexpected(file.error());
    }
    Settings settings;
    if (!*file)
    {
        return settings;
    }
    const auto& doc = (*file)->Document();
    const auto WIDTH = Number(doc, L"WindowWidth");
    const auto HEIGHT = Number(doc, L"WindowHeight");
    if (WIDTH && HEIGHT && *WIDTH <= 7680 && *HEIGHT <= 4320 &&
        ValidWindowSize(static_cast<int>(*WIDTH), static_cast<int>(*HEIGHT)))
    {
        settings.windowWidth = static_cast<int>(*WIDTH);
        settings.windowHeight = static_cast<int>(*HEIGHT);
    }
    const auto MODE = Number(doc, L"ScreenshotMode");
    if (MODE && *MODE < screen_scale::Modes().size())
    {
        settings.screenshotMode = static_cast<int>(*MODE);
    }
    const auto SOUND = Number(doc, L"Sound");
    if (SOUND && *SOUND <= 1)
    {
        settings.sound = *SOUND != 0;
    }
    const auto DISPLAY = Number(doc, L"DisplayMode");
    if (DISPLAY && *DISPLAY < screen_scale::Modes().size())
    {
        settings.displayMode = static_cast<int>(*DISPLAY);
    }
    const auto PALETTE = Number(doc, L"PaletteMode");
    if (PALETTE && *PALETTE <= 2)
    {
        settings.paletteMode = static_cast<int>(*PALETTE);
    }
    const auto SPEED = Number(doc, L"Speed");
    if (SPEED && *SPEED <= 0xffff && frame_pacing::IsSupportedSpeed(static_cast<std::uint16_t>(*SPEED)))
    {
        settings.speed = static_cast<std::uint16_t>(*SPEED);
    }
    const auto AY = Number(doc, L"SoundAY");
    if (AY && *AY <= 1)
    {
        settings.soundAY = *AY != 0;
    }
    const auto COVOX = Number(doc, L"SoundCovox");
    if (COVOX && *COVOX <= 1)
    {
        settings.soundCovox = *COVOX != 0;
    }
    const auto VOLUME = Number(doc, L"Volume");
    if (VOLUME && *VOLUME <= 100)
    {
        settings.volume = static_cast<int>(*VOLUME);
    }
    const auto MOUSE = Number(doc, L"Mouse");
    if (MOUSE && *MOUSE <= 1)
    {
        settings.mouse = *MOUSE != 0;
    }
    const auto KEYBOARD = Number(doc, L"Keyboard");
    if (KEYBOARD && *KEYBOARD <= 1)
    {
        settings.keyboard = *KEYBOARD != 0;
    }
    const auto AUTOSTART = Number(doc, L"Autostart");
    if (AUTOSTART && *AUTOSTART <= 1)
    {
        settings.autostart = *AUTOSTART != 0;
    }
    const auto SPRITE_VIEWER = Number(doc, L"SpriteViewer");
    if (SPRITE_VIEWER && *SPRITE_VIEWER <= 1)
    {
        settings.spriteViewer = *SPRITE_VIEWER != 0;
    }
    const auto SPRITE_ADDRESS = Number(doc, L"SpriteAddress");
    if (SPRITE_ADDRESS && *SPRITE_ADDRESS <= 0xffff)
    {
        settings.spriteAddress = static_cast<std::uint16_t>(*SPRITE_ADDRESS);
    }
    const auto SPRITE_WIDTH = Number(doc, L"SpriteWidth");
    if (SPRITE_WIDTH && *SPRITE_WIDTH >= 1 && *SPRITE_WIDTH <= 32)
    {
        settings.spriteWidth = static_cast<int>(*SPRITE_WIDTH);
    }
    const auto SPRITE_MODE = Number(doc, L"SpriteMode");
    if (SPRITE_MODE && *SPRITE_MODE <= 4)
    {
        settings.spriteMode = static_cast<int>(*SPRITE_MODE);
    }
    const auto DEBUGGER_VISIBLE = Number(doc, L"DebuggerVisible");
    if (DEBUGGER_VISIBLE && *DEBUGGER_VISIBLE <= 1)
    {
        settings.debuggerVisible = *DEBUGGER_VISIBLE != 0;
    }
    const auto CONSOLE_VISIBLE = Number(doc, L"ConsoleVisible");
    if (CONSOLE_VISIBLE && *CONSOLE_VISIBLE <= 1)
    {
        settings.consoleVisible = *CONSOLE_VISIBLE != 0;
    }
    const auto DEBUGGER_PPU = Number(doc, L"DebuggerPpu");
    if (DEBUGGER_PPU && *DEBUGGER_PPU <= 1)
    {
        settings.debuggerPpu = *DEBUGGER_PPU != 0;
    }
    const auto STATION = Number(doc, L"NetworkStation");
    if (STATION && *STATION <= 0xffff)
    {
        settings.networkStation = static_cast<std::uint16_t>(*STATION);
    }
    settings.cpuBreakpoints = ReadBreakpoints(doc, L"CpuBreakpoint");
    settings.ppuBreakpoints = ReadBreakpoints(doc, L"PpuBreakpoint");
    const auto RESTORE = Number(doc, L"RestoreMedia");
    if (RESTORE && *RESTORE <= 1)
    {
        settings.restoreMedia = *RESTORE != 0;
    }
    settings.systemRom = ReadPath(doc, L"SystemRomPath");
    settings.tapePath = ReadPath(doc, L"TapePath");
    const auto TAPE_VISIBLE = Number(doc, L"TapeVisible");
    if (TAPE_VISIBLE && *TAPE_VISIBLE <= 1)
    {
        settings.tapeVisible = *TAPE_VISIBLE != 0;
    }
    const auto MEDIA_VISIBLE = Number(doc, L"MediaVisible");
    if (MEDIA_VISIBLE && *MEDIA_VISIBLE <= 1)
    {
        settings.mediaVisible = *MEDIA_VISIBLE != 0;
    }
    for (std::size_t index = 0; index < settings.floppies.size(); ++index)
    {
        settings.floppies[index] = ReadPath(doc, L"FloppyPath" + std::to_wstring(index));
        settings.floppyReadOnly[index] = ReadOnlySetting(doc, L"FloppyReadOnly" + std::to_wstring(index));
    }
    for (std::size_t index = 0; index < settings.cartridges.size(); ++index)
    {
        settings.cartridges[index] = ReadPath(doc, L"CartridgePath" + std::to_wstring(index));
        settings.hardDisks[index] = ReadPath(doc, L"HardDiskPath" + std::to_wstring(index));
        settings.hardDiskReadOnly[index] = ReadOnlySetting(doc, L"HardDiskReadOnly" + std::to_wstring(index));
    }
    const auto MEMORY_SOURCE = Number(doc, L"MemorySource");
    if (MEMORY_SOURCE && *MEMORY_SOURCE <= 6)
    {
        settings.memorySource = static_cast<int>(*MEMORY_SOURCE);
    }
    const auto MEMORY_BYTES = Number(doc, L"MemoryBytes");
    if (MEMORY_BYTES && *MEMORY_BYTES <= 1)
    {
        settings.memoryBytes = *MEMORY_BYTES != 0;
    }
    const auto MEMORY_HEX = Number(doc, L"MemoryHex");
    if (MEMORY_HEX && *MEMORY_HEX <= 1)
    {
        settings.memoryHex = *MEMORY_HEX != 0;
    }
    const auto TOOLBAR = Number(doc, L"Toolbar");
    if (TOOLBAR && *TOOLBAR <= 1)
    {
        settings.toolbar = *TOOLBAR != 0;
    }
    const auto STATUS_BAR = Number(doc, L"StatusBar");
    if (STATUS_BAR && *STATUS_BAR <= 1)
    {
        settings.statusBar = *STATUS_BAR != 0;
    }
    const auto TRACE_MASK = Number(doc, L"TraceMask");
    if (TRACE_MASK && ((*TRACE_MASK) != 0U) && ((*TRACE_MASK & ~03700U) == 0U))
    {
        settings.traceMask = static_cast<std::uint16_t>(*TRACE_MASK);
    }
    const auto KEYBOARD_LEGEND = Number(doc, L"KeyboardLegend");
    if (KEYBOARD_LEGEND && *KEYBOARD_LEGEND <= 3)
    {
        settings.keyboardLegend = static_cast<int>(*KEYBOARD_LEGEND);
    }
    const auto KEYBOARD_SCALE = Number(doc, L"KeyboardScale");
    if (KEYBOARD_SCALE && *KEYBOARD_SCALE >= 75 && *KEYBOARD_SCALE <= 175)
    {
        settings.keyboardScale = static_cast<int>(*KEYBOARD_SCALE);
    }
    const auto UI_THEME = Number(doc, L"UiTheme");
    if (UI_THEME && *UI_THEME <= 2)
    {
        settings.uiTheme = static_cast<int>(*UI_THEME);
    }
    const auto UI_SCALE = Number(doc, L"UiScale");
    if (UI_SCALE && *UI_SCALE >= 75 && *UI_SCALE <= 200)
    {
        settings.uiScale = static_cast<int>(*UI_SCALE);
    }
    if (const auto LAYOUT = doc.Get(section, L"UiLayout"))
    {
        settings.uiLayout = DecodeLayout(*LAYOUT).value_or(std::string{});
    }
    return settings;
}

std::expected<void, IniFileError> preview_settings::Save(const std::filesystem::path& path, const Settings& settings)
{
    UKNC_PROFILE_SCOPE("Save settings");
    if (!ValidWindowSize(settings.windowWidth, settings.windowHeight) || settings.screenshotMode < 0 ||
        static_cast<std::size_t>(settings.screenshotMode) >= screen_scale::Modes().size() || settings.displayMode < 0 ||
        static_cast<std::size_t>(settings.displayMode) >= screen_scale::Modes().size() ||
        settings.paletteMode < 0 || settings.paletteMode > 2 || !frame_pacing::IsSupportedSpeed(settings.speed) ||
        settings.volume < 0 || settings.volume > 100 || settings.spriteWidth < 1 || settings.spriteWidth > 32 ||
        settings.spriteMode < 0 || settings.spriteMode > 4 || settings.memorySource < 0 || settings.memorySource > 6 ||
        (settings.traceMask == 0U) || ((settings.traceMask & ~03700U) != 0U) ||
        settings.keyboardLegend < 0 || settings.keyboardLegend > 3 || settings.keyboardScale < 75 || settings.keyboardScale > 175 ||
        settings.uiTheme < 0 || settings.uiTheme > 2 || settings.uiScale < 75 || settings.uiScale > 200 ||
        !ValidBreakpoints(settings.cpuBreakpoints) || !ValidBreakpoints(settings.ppuBreakpoints))
    {
        return std::unexpected(IniFileError::invalid_entry);
    }
    const auto UI_LAYOUT = EncodeLayout(settings.uiLayout);
    if (!UI_LAYOUT)
    {
        return std::unexpected(IniFileError::invalid_entry);
    }
    auto file = Read(path);
    if (!file)
    {
        return std::unexpected(file.error());
    }
    if (!*file)
    {
        file->emplace();
    }
    auto& doc = (*file)->Document();
    if (!doc.Set(section, L"WindowWidth", std::to_wstring(settings.windowWidth)) ||
        !doc.Set(section, L"WindowHeight", std::to_wstring(settings.windowHeight)) ||
        !doc.Set(section, L"ScreenshotMode", std::to_wstring(settings.screenshotMode)) ||
        !doc.Set(section, L"Sound", settings.sound ? L"1" : L"0") ||
        !doc.Set(section, L"DisplayMode", std::to_wstring(settings.displayMode)) ||
        !doc.Set(section, L"PaletteMode", std::to_wstring(settings.paletteMode)) ||
        !doc.Set(section, L"Speed", std::to_wstring(settings.speed)) ||
        !doc.Set(section, L"SoundAY", settings.soundAY ? L"1" : L"0") ||
        !doc.Set(section, L"SoundCovox", settings.soundCovox ? L"1" : L"0") ||
        !doc.Set(section, L"Volume", std::to_wstring(settings.volume)) ||
        !doc.Set(section, L"Mouse", settings.mouse ? L"1" : L"0") ||
        !doc.Set(section, L"Keyboard", settings.keyboard ? L"1" : L"0") ||
        !doc.Set(section, L"Autostart", settings.autostart ? L"1" : L"0") ||
        !doc.Set(section, L"SpriteViewer", settings.spriteViewer ? L"1" : L"0") ||
        !doc.Set(section, L"SpriteAddress", std::to_wstring(settings.spriteAddress)) ||
        !doc.Set(section, L"SpriteWidth", std::to_wstring(settings.spriteWidth)) ||
        !doc.Set(section, L"SpriteMode", std::to_wstring(settings.spriteMode)) ||
        !doc.Set(section, L"DebuggerVisible", settings.debuggerVisible ? L"1" : L"0") ||
        !doc.Set(section, L"ConsoleVisible", settings.consoleVisible ? L"1" : L"0") ||
        !doc.Set(section, L"DebuggerPpu", settings.debuggerPpu ? L"1" : L"0") ||
        !doc.Set(section, L"NetworkStation", std::to_wstring(settings.networkStation)) ||
        !doc.Set(section, L"MemorySource", std::to_wstring(settings.memorySource)) ||
        !doc.Set(section, L"MemoryBytes", settings.memoryBytes ? L"1" : L"0") ||
        !doc.Set(section, L"MemoryHex", settings.memoryHex ? L"1" : L"0") ||
        !doc.Set(section, L"Toolbar", settings.toolbar ? L"1" : L"0") ||
        !doc.Set(section, L"StatusBar", settings.statusBar ? L"1" : L"0") ||
        !doc.Set(section, L"TraceMask", std::to_wstring(settings.traceMask)) ||
        !doc.Set(section, L"KeyboardLegend", std::to_wstring(settings.keyboardLegend)) ||
        !doc.Set(section, L"KeyboardScale", std::to_wstring(settings.keyboardScale)) ||
        !doc.Set(section, L"UiTheme", std::to_wstring(settings.uiTheme)) ||
        !doc.Set(section, L"UiScale", std::to_wstring(settings.uiScale)) ||
        !doc.Set(section, L"UiLayout", *UI_LAYOUT))
    {
        return std::unexpected(IniFileError::invalid_entry);
    }
    for (std::size_t index = 0; index < settings.cpuBreakpoints.size(); ++index)
    {
        if (!doc.Set(section, BreakpointKey(L"CpuBreakpoint", index), std::to_wstring(settings.cpuBreakpoints[index])) ||
            !doc.Set(section, BreakpointKey(L"PpuBreakpoint", index), std::to_wstring(settings.ppuBreakpoints[index])))
        {
            return std::unexpected(IniFileError::invalid_entry);
        }
    }
    if (!doc.Set(section, L"RestoreMedia", settings.restoreMedia ? L"1" : L"0") ||
        !WritePath(doc, L"SystemRomPath", settings.systemRom) || !WritePath(doc, L"TapePath", settings.tapePath) ||
        !doc.Set(section, L"TapeVisible", settings.tapeVisible ? L"1" : L"0") ||
        !doc.Set(section, L"MediaVisible", settings.mediaVisible ? L"1" : L"0"))
    {
        return std::unexpected(IniFileError::invalid_entry);
    }
    for (std::size_t index = 0; index < settings.floppies.size(); ++index)
    {
        if (!WritePath(doc, L"FloppyPath" + std::to_wstring(index), settings.floppies[index]) ||
            !doc.Set(section, L"FloppyReadOnly" + std::to_wstring(index), settings.floppyReadOnly[index] ? L"1" : L"0"))
        {
            return std::unexpected(IniFileError::invalid_entry);
        }
    }
    for (std::size_t index = 0; index < settings.cartridges.size(); ++index)
    {
        if (!WritePath(doc, L"CartridgePath" + std::to_wstring(index), settings.cartridges[index]) ||
            !WritePath(doc, L"HardDiskPath" + std::to_wstring(index), settings.hardDisks[index]) ||
            !doc.Set(section, L"HardDiskReadOnly" + std::to_wstring(index), settings.hardDiskReadOnly[index] ? L"1" : L"0"))
        {
            return std::unexpected(IniFileError::invalid_entry);
        }
    }
    return (*file)->Save(path);
}
