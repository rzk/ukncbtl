/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_ASYNCSCREENSHOT_H_INCLUDED
#define UKNCBTL_EMULATOR_ASYNCSCREENSHOT_H_INCLUDED
#include "PendingFileWrite.h"
#include "ScreenshotFile.h"
#include <filesystem>
#include <optional>

namespace screenshot_file
{
// Main-thread owned. One outstanding save bounds memory and reserves its path
// until its result is collected. Destruction waits for an outstanding save.
class AsyncSave
{
public:
    enum class PreparationError { invalid_pixels, unexpected_failure };
    using SaveError = std::variant<Error, PreparationError>;
    using Result = std::expected<void, SaveError>;

    explicit AsyncSave(background::Notify notify = {}) : result_(std::move(notify)) {}
    [[nodiscard]] bool Start(std::filesystem::path path, screenshot_image::Image image);
    // Own the unscaled screen pixels and prepare the requested mode on the worker.
    [[nodiscard]] bool StartScaled(std::filesystem::path path, std::vector<std::uint32_t> pixels, int mode);
    [[nodiscard]] bool Pending() const { return result_.Pending(); }
    [[nodiscard]] const std::filesystem::path& Path() const { return result_.Path(); }
    // No value while idle or still running; otherwise the completed write result.
    [[nodiscard]] std::optional<Result> Poll() { return result_.Poll(); }
    [[nodiscard]] std::optional<Result> Finish() { return result_.Finish(); }
private:
    background::PendingFileWrite<Result> result_;
};
}

#endif // UKNCBTL_EMULATOR_ASYNCSCREENSHOT_H_INCLUDED
