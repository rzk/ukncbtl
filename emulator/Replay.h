/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_REPLAY_H_INCLUDED
#define UKNCBTL_EMULATOR_REPLAY_H_INCLUDED

#include "MouseInput.h"
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <variant>
#include <vector>

class CMotherboard;

namespace replay
{
struct KeyTransition { std::uint8_t scan; bool pressed; };
using Input = std::variant<KeyTransition, mouse_input::Sample>;

inline constexpr bool mouseEnabled = true;
inline constexpr std::size_t maxInputsPerFrame = 1024;
// Use on a fresh board with the embedded ROM and no attached media.
void ConfigureBoard(CMotherboard& board);
void ApplyInput(CMotherboard& board, const Input& input);

struct Checkpoint
{
    std::uint64_t cpu, ppu, ram;
    std::uint16_t cpuPc, ppuPc;
    bool operator==(const Checkpoint&) const = default;
};

enum class Error { open, writer, write, replace, format, rom, input, stopped, diverged, verify };
[[nodiscard]] std::string_view Describe(Error error);

class Recorder
{
public:
    [[nodiscard]] static std::expected<Recorder, Error> Start(const std::filesystem::path& path,
                                                               const CMotherboard& board);
    Recorder(Recorder&&) noexcept;
    Recorder& operator=(Recorder&&) = delete;
    ~Recorder();

    // Use from one thread at a time. Inputs are kept in guest delivery order.
    void RecordInput(const Input& input);
    // Copies the completed state while the caller owns the board, then queues it for writing.
    [[nodiscard]] std::expected<void, Error> CompleteFrame(CMotherboard& board);
    [[nodiscard]] std::uint64_t Frames() const { return frames_; }
    // Commits a complete file. Inputs after the last completed frame are discarded.
    [[nodiscard]] std::expected<void, Error> Finish();

private:
    class Writer;
    explicit Recorder(std::unique_ptr<Writer> writer);
    std::unique_ptr<Writer> writer_;
    std::uint64_t frames_ = 0;
    std::optional<Error> error_;
    bool finished_ = false;
};

struct Divergence { Checkpoint expected, actual; };
struct Failure
{
    Error error;
    std::uint64_t frame = 0; // Zero denotes a file or ROM error before playback.
    std::optional<Divergence> divergence;
};

using Verification = std::expected<std::uint64_t, Failure>;
inline constexpr std::size_t maxVerifyJobs = 32;

// Replay against the embedded ROM and return the number of verified guest frames.
[[nodiscard]] Verification Verify(const std::filesystem::path& path);
// Each replay gets a separate board. Results follow the input path order.
[[nodiscard]] std::vector<Verification> VerifyBatch(std::span<const std::filesystem::path> paths,
                                                    std::size_t jobs);

#ifdef UKNCBTL_REPLAY_TEST_HOOKS
namespace testing
{
void FailFrameWrites(bool fail);
}
#endif
}

#endif // UKNCBTL_EMULATOR_REPLAY_H_INCLUDED
