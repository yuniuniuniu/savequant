#include <gtest/gtest.h>

#include <thread>

#include "quant/cpu_affinity.hpp"

TEST(CpuAffinity, OnlineCountReasonable)
{
    EXPECT_GE(quant::online_cpu_count(), 1);
}

TEST(CpuAffinity, ParseSingleAndRanges)
{
    const auto v = quant::parse_core_list("1,3,5-7,9");
    ASSERT_EQ(v.size(), 6u);
    EXPECT_EQ(v[0], 1);
    EXPECT_EQ(v[1], 3);
    EXPECT_EQ(v[2], 5);
    EXPECT_EQ(v[3], 6);
    EXPECT_EQ(v[4], 7);
    EXPECT_EQ(v[5], 9);
}

TEST(CpuAffinity, ParseEmptyAndWhitespace)
{
    EXPECT_TRUE(quant::parse_core_list("").empty());
    EXPECT_EQ(quant::parse_core_list(",,,").size(), 0u);
}

TEST(CpuAffinity, ParseRejectsInvertedRange)
{
    EXPECT_THROW((void) quant::parse_core_list("5-3"), std::invalid_argument);
}

TEST(CpuAffinity, PinDoesNotCrash)
{
    // Pin to core 0 - on Linux this should succeed; macOS may or may
    // not honor the request. Either way the call is harmless.
    const bool ok = quant::pin_current_thread_to_core(0);
    SUCCEED() << "pin_current_thread_to_core(0) returned " << (ok ? "true" : "false");
}
