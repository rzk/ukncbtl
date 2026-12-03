/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "IniDocument.h"
#include <algorithm>
#include <utility>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace
{
std::wstring_view Trim(std::wstring_view text)
{
    const auto START = text.find_first_not_of(L" \t");
    if (START == std::wstring_view::npos)
    {
        return {};
    }
    return text.substr(START, text.find_last_not_of(L" \t") - START + 1);
}

wchar_t Fold(wchar_t c)
{
    return c >= L'A' && c <= L'Z' ? c + (L'a' - L'A') : c;
}

bool Equal(std::wstring_view a, std::wstring_view b)
{
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(),
        [](wchar_t x, wchar_t y) { return Fold(x) == Fold(y); });
}

std::optional<std::wstring_view> Section(std::wstring_view line)
{
    line = Trim(line);
    if (line.size() < 2 || line.front() != L'[' || line.back() != L']')
    {
        return std::nullopt;
    }
    return Trim(line.substr(1, line.size() - 2));
}

std::optional<std::pair<std::wstring_view, std::wstring_view>> Entry(std::wstring_view line)
{
    line = Trim(line);
    if (line.empty() || line.front() == L';')
    {
        return std::nullopt;
    }
    const auto DELIMITER = line.find(L'=');
    if (DELIMITER == std::wstring_view::npos)
    {
        return std::nullopt;
    }
    const auto NAME = Trim(line.substr(0, DELIMITER));
    if (NAME.empty())
    {
        return std::nullopt;
    }
    return std::pair{NAME, Trim(line.substr(DELIMITER + 1))};
}

bool ValidName(std::wstring_view name, std::wstring_view forbidden)
{
    return !name.empty() && name == Trim(name) && !name.contains(L'\0') &&
        name.find_first_of(forbidden) == std::wstring_view::npos;
}
}

IniDocument::IniDocument(std::wstring_view text)
{
    bool found_ending = false;
    while (!text.empty())
    {
        const auto END = text.find_first_of(L"\r\n");
        if (END == std::wstring_view::npos) {
            lines_.push_back({.text = std::wstring(text), .ending = {}});
            break;
        }
        auto length = std::size_t{1};
        if (text[END] == L'\r' && END + 1 < text.size() && text[END + 1] == L'\n')
        {
            ++length;
        }
        auto ending = std::wstring(text.substr(END, length));
        if (!found_ending) { defaultEnding_ = ending; found_ending = true; }
        lines_.push_back({.text = std::wstring(text.substr(0, END)), .ending = std::move(ending)});
        text.remove_prefix(END + length);
    }
}

std::optional<std::wstring> IniDocument::Get(std::wstring_view section, std::wstring_view key) const
{
    bool active = false;
    for (const auto& line : lines_)
    {
        if (const auto NAME = Section(line.text)) { active = Equal(*NAME, section); continue; }
        if (!active)
        {
            continue;
        }
        if (const auto ENTRY = Entry(line.text); ENTRY && Equal(ENTRY->first, key))
        {
            auto value = ENTRY->second;
            if (value.size() >= 2 && (value.front() == L'\'' || value.front() == L'"') && value.front() == value.back())
            {
                value = value.substr(1, value.size() - 2);
            }
            return std::wstring(value);
        }
    }
    return std::nullopt;
}

bool IniDocument::Set(std::wstring_view section, std::wstring_view key, std::wstring_view value)
{
    if (!ValidName(section, L"[]\r\n") || !ValidName(key, L"=\r\n") ||
        key.front() == L';' ||
        value.contains(L'\0') || value.find_first_of(L"\r\n") != std::wstring_view::npos)
    {
        return false;
    }
    std::wstring encoded(value);
    const bool QUOTED = value.size() >= 2 && (value.front() == L'\'' || value.front() == L'"') && value.front() == value.back();
    if (value != Trim(value) || QUOTED)
    {
        const wchar_t QUOTE = QUOTED && value.front() == L'"' ? L'\'' : L'"';
        encoded = QUOTE + encoded + QUOTE;
    }
    std::size_t insert = lines_.size();
    bool active = false, found = false;
    for (std::size_t i = 0; i < lines_.size(); ++i)
    {
        if (const auto NAME = Section(lines_[i].text))
        {
            if (active) { insert = i; break; }
            active = Equal(*NAME, section);
            found |= active;
            continue;
        }
        if (active)
        {
            if (const auto ENTRY = Entry(lines_[i].text); ENTRY && Equal(ENTRY->first, key))
            {
                lines_[i].text = std::wstring(key) + L"=" + encoded;
                return true;
            }
        }
    }
    if (insert == lines_.size() && !lines_.empty() && lines_.back().ending.empty())
    {
        lines_.back().ending = defaultEnding_;
    }
    if (!found)
    {
        lines_.push_back({.text = L"[" + std::wstring(section) + L"]", .ending = defaultEnding_});
        insert = lines_.size();
    }
    lines_.insert(lines_.begin() + insert, {.text = std::wstring(key) + L"=" + encoded, .ending = defaultEnding_});
    return true;
}

bool IniDocument::Remove(std::wstring_view section, std::wstring_view key)
{
    bool active = false;
    for (auto it = lines_.begin(); it != lines_.end(); ++it)
    {
        if (const auto NAME = Section(it->text)) { active = Equal(*NAME, section); continue; }
        if (!active)
        {
            continue;
        }
        if (const auto ENTRY = Entry(it->text); ENTRY && Equal(ENTRY->first, key))
        {
            lines_.erase(it);
            return true;
        }
    }
    return false;
}

std::wstring IniDocument::Serialize() const
{
    std::wstring result;
    for (const auto& line : lines_) { result += line.text; result += line.ending; }
    return result;
}
