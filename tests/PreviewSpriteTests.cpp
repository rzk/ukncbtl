/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#include "PreviewSprite.h"
#include "SpriteDecoder.h"
#include "emubase/Emubase.h"
#include <gtest/gtest.h>
#include <chrono>
#include <thread>
#include <cstdint>
#include <vector>

void DebugLog(const wchar_t* /*unused*/)
{
}

TEST(PreviewSprite, CapturesCpuMemoryTopDownWithOpaqueColors)
{
    {
        CMotherboard board;
        board.Reset();
        auto* cpu = board.GetCPU();
        cpu->SetPSW(0);
        auto* memory = cpu->GetMemoryController();
        memory->SetWord(01000, false, 0000001);
        const auto IMAGE = preview_sprite::Capture(board, 01000, 1, 0);
        ASSERT_TRUE(IMAGE);
        ASSERT_EQ(IMAGE->size(), sprite::Width * sprite::Height);
        EXPECT_EQ((*IMAGE)[0], 0xffffffffU);
        EXPECT_EQ((*IMAGE)[1], 0xff000000U);
        EXPECT_EQ((*IMAGE)[8], 0xff7f7f7fU);
        EXPECT_EQ((*IMAGE)[(sprite::Height - 1) * sprite::Width], 0xff000000U);
        memory->SetWord(01000, false, 0x0201);
        const auto COLOR = preview_sprite::Capture(board, 01000, 1, 1);
        ASSERT_TRUE(COLOR);
        EXPECT_EQ((*COLOR)[0], 0xff00ff00U);
        EXPECT_EQ((*COLOR)[1], 0xffff0000U);
        const auto ODD = preview_sprite::Capture(board, 01001, 1, 0);
        ASSERT_TRUE(ODD);
        EXPECT_EQ((*ODD)[0], 0xff000000U);
        EXPECT_EQ((*ODD)[1], 0xffffffffU);
        EXPECT_FALSE(preview_sprite::Capture(board, 0, 0, 0));
        EXPECT_FALSE(preview_sprite::Capture(board, 0, 1, 5));
    }
}

namespace
{
class SpriteImageTest : public testing::Test
{
protected:
};
}

TEST_F(SpriteImageTest, ReusesUnchangedPixelsAndMatchesTheRequestedSelection)
{
    CMotherboard board;
    board.Reset();
    board.GetCPU()->SetPSW(0);
    const auto* cpu = board.GetCPU();
    auto* memory = board.GetCPU()->GetMemoryController();
    memory->SetWord(01000, false, 0x0201);
    preview_sprite::Image image(false);
    const preview_sprite::Selection MONO{01000, 1, 0}, COLOR{01000, 1, 1};
    ASSERT_TRUE(image.Update(board, MONO));
    const auto ORIGINAL = image.Get(MONO);
    ASSERT_TRUE(ORIGINAL);
    EXPECT_EQ(ORIGINAL->pixels.front(), 0xffffffffU);
    EXPECT_FALSE(image.Get(COLOR));
    const auto REVISION = ORIGINAL->revision;
    ASSERT_TRUE(image.Update(board, MONO));
    const auto REPEATED = image.Get(MONO);
    ASSERT_TRUE(REPEATED);
    EXPECT_EQ(REPEATED->revision, REVISION);
    ASSERT_TRUE(image.Update(board, COLOR));
    const auto COLORED = image.Get(COLOR);
    ASSERT_TRUE(COLORED);
    EXPECT_NE(COLORED->revision, REVISION);
    EXPECT_EQ(COLORED->pixels.front(), 0xff00ff00U);
    EXPECT_FALSE(image.Get(MONO));

    const preview_sprite::Selection ODD{.address = 01001, .width = 1, .mode = 0};
    ASSERT_TRUE(image.Update(board, ODD));
    const auto ODD_IMAGE = image.Get(ODD);
    ASSERT_TRUE(ODD_IMAGE);
    const auto ODD_REVISION = ODD_IMAGE->revision;
    memory->SetByte(01000, false, 0xa5);
    memory->SetByte(static_cast<std::uint16_t>(ODD.address + sprite::PageBytes(ODD.width, ODD.mode)), false, 0x71);
    ASSERT_TRUE(image.Update(board, ODD));
    const auto ODD_UPDATED = image.Get(ODD);
    ASSERT_TRUE(ODD_UPDATED);
    EXPECT_EQ(ODD_UPDATED->revision, ODD_REVISION);

    const preview_sprite::Selection WRAPPED{.address = 0xffff, .width = 3, .mode = 2};
    std::vector<std::uint32_t> reference(sprite::Width * sprite::Height);
    ASSERT_TRUE(sprite::Decode(reference, WRAPPED.address, WRAPPED.width, WRAPPED.mode, [&](std::uint16_t at) {
        return memory->GetWordView(at, cpu->IsHaltMode(), false).value;
    }));
    ASSERT_TRUE(image.Update(board, WRAPPED));
    const auto ACTUAL = image.Get(WRAPPED);
    ASSERT_TRUE(ACTUAL);
    for (int row = 0; row < sprite::Height; ++row)
    {
        for (int x = 0; x < sprite::Width; ++x)
        {
            ASSERT_EQ(ACTUAL->pixels[row * sprite::Width + x],
                reference[(sprite::Height - 1 - row) * sprite::Width + x] | 0xff000000U);
        }
    }
}

TEST_F(SpriteImageTest, WorkerUsesTheCapturedPageAndPublishesLaterChanges)
{
    CMotherboard board;
    board.Reset();
    board.GetCPU()->SetPSW(0);
    auto* memory = board.GetCPU()->GetMemoryController();
    memory->SetWord(01000, false, 1);
    preview_sprite::Image image;
    const preview_sprite::Selection SELECTION{.address = 01000, .width = 1, .mode = 0};
    ASSERT_TRUE(image.Update(board, SELECTION));
    auto first = image.Get(SELECTION);
    memory->SetWord(01000, false, 2);
    const auto DEADLINE = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!first && std::chrono::steady_clock::now() < DEADLINE)
    {
        ASSERT_TRUE(image.Update(board, SELECTION));
        first = image.Get(SELECTION);
        std::this_thread::yield();
    }
    ASSERT_TRUE(first);
    EXPECT_EQ(first->pixels[0], 0xffffffffU);
    EXPECT_EQ(first->pixels[1], 0xff000000U);
    const auto FIRST_REVISION = first->revision;
    auto latest = first;
    while (latest->revision == FIRST_REVISION && std::chrono::steady_clock::now() < DEADLINE)
    {
        ASSERT_TRUE(image.Update(board, SELECTION));
        latest = image.Get(SELECTION);
        ASSERT_TRUE(latest);
        std::this_thread::yield();
    }
    EXPECT_NE(latest->revision, FIRST_REVISION);
    EXPECT_EQ(latest->pixels[0], 0xff000000U);
    EXPECT_EQ(latest->pixels[1], 0xffffffffU);
}
