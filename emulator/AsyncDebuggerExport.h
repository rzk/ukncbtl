/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_ASYNCDEBUGGEREXPORT_H_INCLUDED
#define UKNCBTL_EMULATOR_ASYNCDEBUGGEREXPORT_H_INCLUDED
#include "PendingFileWrite.h"
#include "VideoDecoder.h"
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace debugger_export
{
// The UI supplies owned data and retains the path reservation until collection.
class AsyncSave
{
public:
    using Data = std::variant<std::vector<std::uint16_t>, std::unique_ptr<const video::DisplayList>, std::string>;
    explicit AsyncSave(background::Notify notify = {}) : result_(std::move(notify)) {}
    [[nodiscard]] bool Start(std::filesystem::path path, Data data);
    [[nodiscard]] bool Pending() const { return result_.Pending(); }
    [[nodiscard]] const std::filesystem::path& Path() const { return result_.Path(); }
    [[nodiscard]] std::optional<bool> Poll() { return result_.Poll(); }
    [[nodiscard]] std::optional<bool> Finish() { return result_.Finish(); }
private:
    background::PendingFileWrite<bool> result_;
};
}

#endif // UKNCBTL_EMULATOR_ASYNCDEBUGGEREXPORT_H_INCLUDED
