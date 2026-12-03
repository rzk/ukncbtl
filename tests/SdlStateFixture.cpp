/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "PreviewRoms.h"
#include "Snapshot.h"
#include "emubase/Emubase.h"
#include "util/WavPcmFile.h"
#include <SDL3/SDL_main.h>
#include <filesystem>
#include <string>
#include <string_view>

void DebugLog(const wchar_t* /*unused*/)
{
}

int main(int argc, char** argv)
{
    const bool WAV = argc == 3 && std::string_view(argv[2]) == "--wav";
    if (argc != 2 && !WAV)
    {
        return 2;
    }
    const std::u8string PATH(reinterpret_cast<const char8_t*>(argv[1]));
    if (WAV)
    {
        auto file = WavPcmFile::Create(std::filesystem::path(PATH), 44100);
        return file && file->WriteOne(0) && file->WriteOne(0xff000000) && file->Close() ? 0 : 1;
    }
    bool saved = false;
    {
        CMotherboard board;
        preview_roms::Roms roms(board);
        board.Reset();
        saved = snapshot::Save(std::filesystem::path(PATH), board, 123);
    }
    return saved ? 0 : 1;
}
