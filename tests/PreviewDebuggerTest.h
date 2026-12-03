/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_TESTS_PREVIEWDEBUGGERTEST_H_INCLUDED
#define UKNCBTL_TESTS_PREVIEWDEBUGGERTEST_H_INCLUDED

#include "PreviewDebugger.h"
#include "emubase/Emubase.h"

#include <gtest/gtest.h>
#include <memory>

class PreviewDebuggerTest : public testing::Test
{
protected:
    std::unique_ptr<CMotherboard> board;
    void SetUp() override
    {
        board = std::make_unique<CMotherboard>(); board->Reset();
        board->GetCPU()->SetDCLOPin(true); board->GetPPU()->SetDCLOPin(true);
        auto* cpu = board->GetCPU();
        cpu->SetACLOPin(true); cpu->SetDCLOPin(false); cpu->SetACLOPin(false); cpu->InterruptProcessing();
        cpu->SetPSW(0200); cpu->SetPC(01000); cpu->SetSP(0400); cpu->ClearInternalTick();
        auto* memory = cpu->GetMemoryController();
        memory->SetWord(01000, false, 0005200); // INC R0
        memory->SetWord(01002, false, 0000240); // NOP
        memory->SetWord(01004, false, 0000240);
    }
    void TearDown() override { board.reset(); }
};

#endif // UKNCBTL_TESTS_PREVIEWDEBUGGERTEST_H_INCLUDED
