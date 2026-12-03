/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "Subtitles.h"
#include "util/Octal.h"
#include <utility>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace subtitles
{
std::expected<std::vector<DisasmSubtitleItem>, ParseError> Parse(std::wstring_view text)
{
    text = text.substr(0, text.find(L'\0'));
    if (text.empty())
    {
        return std::unexpected(ParseError::Empty);
    }
    if (text.front() == 0xfffe)
    {
        return std::unexpected(ParseError::BigEndian);
    }
    if (text.front() == 0xfeff)
    {
        text.remove_prefix(1);
    }
    std::vector<DisasmSubtitleItem> items;
    std::wstring block;
    while (!text.empty())
    {
        const auto END = text.find_first_of(L"\r\n");
        auto line = text.substr(0, END);
        text.remove_prefix(END == std::wstring_view::npos ? text.size() : END + 1);
        if (line.empty())
        {
            continue;
        }
        if (line.front() < L'0' || line.front() > L'9')
        {
            block = line.front() == L';' ? std::wstring(line) : std::wstring{};
            continue;
        }
        const auto DIGITS = line.find_first_not_of(L"0123456789");
        const auto ADDRESS = ParseOctalValue(line.substr(0, DIGITS));
        if (!ADDRESS)
        {
            return std::unexpected(ParseError::InvalidAddress);
        }
        if (!block.empty())
        {
            items.push_back({.address = *ADDRESS, .type = DisasmSubtitleType::blockComment, .comment = std::move(block)});
            block.clear();
        }
        line.remove_prefix(DIGITS == std::wstring_view::npos ? line.size() : DIGITS);
        const auto CONTENT = line.find_first_not_of(L" \t$:");
        line.remove_prefix(CONTENT == std::wstring_view::npos ? line.size() : CONTENT);
        const auto TYPE = !line.empty() && line.front() == L'.' ? DisasmSubtitleType::data : DisasmSubtitleType::none;
        const auto COMMENT = line.find(L';');
        if (COMMENT != std::wstring_view::npos)
        {
            items.push_back({.address = *ADDRESS, .type = DisasmSubtitleType::comment | TYPE, .comment = std::wstring(line.substr(COMMENT))});
        }
        else if (TYPE == DisasmSubtitleType::data)
        {
            items.push_back({.address = *ADDRESS, .type = TYPE, .comment = {}});
        }
    }
    return items;
}

const DisasmSubtitleItem* Find(std::span<const DisasmSubtitleItem> items, std::uint16_t address, DisasmSubtitleType mask)
{
    for (const auto& item : items)
    {
        if (item.address == address && MatchesSubtitleType(item.type, mask))
        {
            return &item;
        }
    }
    return nullptr;
}
}
