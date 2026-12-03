#include <gtest/gtest.h>
#include <cstdint>
#include "emubase/Processor.h"
static testing::AssertionResult CheckOverflow(unsigned a,unsigned b,unsigned bits)
{
    const int LIMIT=1<<(bits-1);
    const int X = a < static_cast<unsigned>(LIMIT) ? static_cast<int>(a) : static_cast<int>(a) - (2 * LIMIT);
    const int Y = b < static_cast<unsigned>(LIMIT) ? static_cast<int>(b) : static_cast<int>(b) - (2 * LIMIT);
    const bool ADD=X+Y < -LIMIT || X+Y>=LIMIT,SUB=X-Y < -LIMIT || X-Y>=LIMIT;
    const int ACTUAL_ADD = static_cast<const int>(bits == 8 ? cpu_overflow::Add<uint8_t>(a, b) : cpu_overflow::Add<uint16_t>(a, b));
    const int ACTUAL_SUB = static_cast<const int>(bits == 8 ? cpu_overflow::Subtract<uint8_t>(a, b) : cpu_overflow::Subtract<uint16_t>(a, b));
    if (ACTUAL_ADD == static_cast<int>(ADD) && ACTUAL_SUB == static_cast<int>(SUB))
    {
        return testing::AssertionSuccess();
    }
    return testing::AssertionFailure()<<bits<<" bits, a="<<a<<", b="<<b<<": add="<<ACTUAL_ADD<<" expected "<<ADD<<", sub="<<ACTUAL_SUB<<" expected "<<SUB;
}
TEST(CpuOverflowTests, EveryByteOperandPair)
{
    for (unsigned a = 0; a < 256; ++a)
    {
        for (unsigned b = 0; b < 256; ++b)
        {
            ASSERT_TRUE(CheckOverflow(a, b, 8));
        }
    }
}
class WordOverflowEdges : public testing::TestWithParam<unsigned> {};
TEST_P(WordOverflowEdges, EveryWordOperandInBothOrders)
{
    for(unsigned b=0;b<65536;++b) { ASSERT_TRUE(CheckOverflow(GetParam(),b,16)); ASSERT_TRUE(CheckOverflow(b,GetParam(),16)); }
}
INSTANTIATE_TEST_SUITE_P(Boundaries, WordOverflowEdges, testing::Values(0U, 1U, 2U, 32766U, 32767U, 32768U, 32769U, 65534U, 65535U));
TEST(CpuOverflowTests, MillionDeterministicWordPairs)
{
    uint32_t state=1;
    for(unsigned i=0;i<1000000;++i) {
        state = (state * 1664525U) + 1013904223U;
        const unsigned A = state >> 16;
        state = (state * 1664525U) + 1013904223U;
        ASSERT_TRUE(CheckOverflow(A, state >> 16, 16));
    }
}
