/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "PreviewSnapshot.h"
#include "Snapshot.h"
#include "emubase/Board.h"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <vector>

std::filesystem::path preview_snapshot::WithDefaultExtension(std::filesystem::path path)
{
    const auto NAME = path.filename().native();
    const auto HIDDEN_UKNC = NAME.size() == 5 && NAME[0] == '.' &&
        (NAME[1] == 'u' || NAME[1] == 'U') && (NAME[2] == 'k' || NAME[2] == 'K') &&
        (NAME[3] == 'n' || NAME[3] == 'N') && (NAME[4] == 'c' || NAME[4] == 'C');
    if (!path.empty() && path.has_filename() && !path.has_extension() &&
        !HIDDEN_UKNC)
    {
        path += ".uknc";
    }
    return path;
}

preview_snapshot::Session::Session(CMotherboard& board) : board_(board), timing_(FRAMERATE)
{
    timing_.Start(frame_timing::Clock::now());
}

void preview_snapshot::Session::FrameCompleted()
{
    (void)timing_.OnFrame(frame_timing::Clock::now());
}

void preview_snapshot::Session::ResetTracking()
{
    timing_.ResetUptime();
    timing_.Start(frame_timing::Clock::now());
    history_.Clear();
}

bool preview_snapshot::Session::Save(const std::filesystem::path& path)
{
    return snapshot::Save(path, board_, timing_.Uptime());
}

std::vector<std::uint8_t> preview_snapshot::Session::Capture()
{
    return snapshot::Capture(board_, timing_.Uptime());
}

bool preview_snapshot::Session::Load(const std::filesystem::path& path, const std::function<void()>& stop)
{
    const auto IMAGE = snapshot::Read(path);
    return IMAGE && Restore(*IMAGE, stop);
}

bool preview_snapshot::Session::Restore(std::span<const std::uint8_t> image, const std::function<void()>& stop)
{
    auto uptime = timing_.Uptime();
    if (!snapshot::Restore(image, board_, uptime, history_, stop))
    {
        return false;
    }
    timing_.ResetUptime();
    timing_.SetUptime(uptime);
    timing_.Start(frame_timing::Clock::now());
    return true;
}
