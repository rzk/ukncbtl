/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "util/Trace.h"
#include <gtest/gtest.h>
#include <string>

namespace { std::wstring captured; }
void DebugLog(const wchar_t* message) { captured = message; }

TEST(Trace, FormatsValuesAndDeliversCompleteMessageToHost)
{
    const std::wstring PAYLOAD(2048, L'x');
    DebugLogFormat(L"Floppy COMMAND {:06o}: {}", 01234, PAYLOAD);
    EXPECT_EQ(captured, L"Floppy COMMAND 001234: " + PAYLOAD);
}
