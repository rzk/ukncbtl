/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "AsyncDebuggerExport.h"
#include "DisplayListDump.h"
#include "MemoryDump.h"
#include "util/Profiler.h"
#include <fstream>
#include <type_traits>
#include <utility>
#include <cstdint>
#include <filesystem>
#include <ios>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

bool debugger_export::AsyncSave::Start(std::filesystem::path path, Data data)
{
    if (path.empty())
    {
        return false;
    }
    return result_.Start(std::move(path), [data = std::move(data)](const auto& destination) {
        return std::visit([&](const auto& value) -> bool {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, std::vector<std::uint16_t>>)
            {
                return memory_dump::Save(destination, value).has_value();
            }
            else if constexpr (std::is_same_v<T, std::unique_ptr<const video::DisplayList>>)
            {
                return value && display_list_dump::Save(destination, *value).has_value();
            }
            else
            {
                UKNC_PROFILE_SCOPE("Write debugger console export");
                std::ofstream file(destination, std::ios::binary | std::ios::trunc);
                if (!file)
                {
                    return false;
                }
                file.write(value.data(), static_cast<std::streamsize>(value.size()));
                file.flush();
                const bool WRITTEN = static_cast<bool>(file);
                file.close();
                return WRITTEN && static_cast<bool>(file);
            }
        }, data);
    }, false);
}
