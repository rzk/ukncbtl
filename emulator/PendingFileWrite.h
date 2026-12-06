/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_PENDINGFILEWRITE_H_INCLUDED
#define UKNCBTL_EMULATOR_PENDINGFILEWRITE_H_INCLUDED

#include "BackgroundJob.h"
#include <concepts>
#include <filesystem>
#include <functional>
#include <optional>
#include <type_traits>
#include <utility>

namespace background
{
// The owner reserves one destination through collection. The job owns its
// copy of the path and all write inputs, and joins before the reservation dies.
template<class Result>
class PendingFileWrite
{
public:
    explicit PendingFileWrite(Notify notify) : job_(std::move(notify)) {}

    template<class Work>
        requires std::same_as<std::invoke_result_t<Work, const std::filesystem::path&>, Result>
    [[nodiscard]] bool Start(std::filesystem::path path, Work work, Result on_exception)
    {
        if (Pending())
        {
            return false;
        }
        try
        {
            path_ = std::move(path);
            job_.Start([path = path_, work = std::move(work), on_exception = std::move(on_exception)]() mutable -> Result {
                try
                {
                    return std::invoke(std::move(work), std::as_const(path));
                }
                catch (...)
                {
                    return std::move(on_exception);
                }
            });
            return true;
        }
        catch (...)
        {
            path_.clear();
            return false;
        }
    }

    [[nodiscard]] bool Pending() const { return job_.Pending(); }
    [[nodiscard]] const std::filesystem::path& Path() const { return path_; }
    [[nodiscard]] std::optional<Result> Poll() { return job_.Ready() ? Finish() : std::nullopt; }

    [[nodiscard]] std::optional<Result> Finish()
    {
        if (!Pending())
        {
            return std::nullopt;
        }
        auto result = job_.Take();
        path_.clear();
        return result;
    }

private:
    std::filesystem::path path_;
    Job<Result> job_;
};
}

#endif // UKNCBTL_EMULATOR_PENDINGFILEWRITE_H_INCLUDED
