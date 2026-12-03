/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_UTIL_STAGEDFILE_H_INCLUDED
#define UKNCBTL_EMULATOR_UTIL_STAGEDFILE_H_INCLUDED
#include <expected>
#include <filesystem>
#include <utility>

namespace staged_file
{
enum class Error { invalid_path, create_failed, replace_failed };

// A uniquely created sibling directory keeps the temporary file on the same filesystem.
// Destruction removes only the staging file and directory created by this object.
class File
{
public:
    [[nodiscard]] static std::expected<File, Error> Create(const std::filesystem::path& destination);
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    File(File&& other) noexcept;
    File& operator=(File&&) = delete;
    ~File();
    [[nodiscard]] std::filesystem::path Path() const { return output_; }
    [[nodiscard]] std::expected<void, Error> Commit();
private:
    File(std::filesystem::path directory, std::filesystem::path output, std::filesystem::path destination) noexcept
        : directory_(std::move(directory)), output_(std::move(output)), destination_(std::move(destination)) {}
    std::filesystem::path directory_, output_, destination_;
};
}

#endif // UKNCBTL_EMULATOR_UTIL_STAGEDFILE_H_INCLUDED
