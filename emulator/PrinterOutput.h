/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_PRINTEROUTPUT_H_INCLUDED
#define UKNCBTL_EMULATOR_PRINTEROUTPUT_H_INCLUDED

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>

// Binary parallel-port output. Opening truncates the destination.
class PrinterOutput
{
public:
    [[nodiscard]] bool Open(const std::filesystem::path& path);
    [[nodiscard]] bool Write(std::uint8_t value);
    [[nodiscard]] bool Write(std::span<const std::uint8_t> bytes);
    [[nodiscard]] bool Flush();
    [[nodiscard]] bool Close();
    [[nodiscard]] bool IsOpen() const { return file_.is_open(); }
    // Returns and clears any write, flush or close failure since the last call.
    [[nodiscard]] bool TakeError();

private:
    std::ofstream file_;
    bool error_ = false;
};

#endif // UKNCBTL_EMULATOR_PRINTEROUTPUT_H_INCLUDED
