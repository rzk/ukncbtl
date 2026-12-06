/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_ASYNCDISKIMAGE_H_INCLUDED
#define UKNCBTL_EMULATOR_ASYNCDISKIMAGE_H_INCLUDED
#include "DiskImageFile.h"
#include "PendingFileWrite.h"
#include <filesystem>
#include <optional>

namespace disk_image
{
// UI-owned; the destination remains reserved until the result is collected.
class AsyncCreate
{
public:
    using Result = std::expected<void, FileError>;

    explicit AsyncCreate(background::Notify notify = {}) : result_(std::move(notify)) {}
    [[nodiscard]] bool Start(std::filesystem::path path, int tracks);
    [[nodiscard]] bool Pending() const { return result_.Pending(); }
    [[nodiscard]] const std::filesystem::path& Path() const { return result_.Path(); }
    [[nodiscard]] std::optional<Result> Poll() { return result_.Poll(); }
    [[nodiscard]] std::optional<Result> Finish() { return result_.Finish(); }
private:
    background::PendingFileWrite<Result> result_;
};
}

#endif // UKNCBTL_EMULATOR_ASYNCDISKIMAGE_H_INCLUDED
