#include <gtest/gtest.h>

#include <chrono>
#include <thread>

#include "quant/time_util.hpp"

TEST(TimeUtil, MonotonicNsAdvances)
{
    const auto a = quant::monotonic_ns();
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    const auto b = quant::monotonic_ns();
    EXPECT_GT(b, a);
    EXPECT_GE(b - a, 1'000'000ull);  // at least 1ms
}

TEST(TimeUtil, RdtscAdvances)
{
    const auto a = quant::rdtsc();
    const auto b = quant::rdtsc();
    EXPECT_GE(b, a);
}

TEST(TimeUtil, TscHzWithinSanityRange)
{
    const auto hz = quant::tsc_hz();
    // Plausible: somewhere between 10MHz (slow embedded) and 10GHz.
    EXPECT_GT(hz, 1.0e7);
    EXPECT_LT(hz, 1.0e10);
}

TEST(TimeUtil, CyclesToNsRoughlyAgreesWithMonotonic)
{
    const auto t0   = quant::monotonic_ns();
    const auto c0   = quant::rdtsc();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const auto t1   = quant::monotonic_ns();
    const auto c1   = quant::rdtsc();
    const auto dns  = t1 - t0;
    const auto dcyc = c1 - c0;
    const auto dnsCyc = quant::cycles_to_ns(dcyc);

    // Allow generous tolerance because tsc_hz calibration may differ
    // from the actual sampled interval, and on macOS we're under
    // sandbox/sleep variance.
    const double ratio = static_cast<double>(dnsCyc) / static_cast<double>(dns);
    EXPECT_GT(ratio, 0.5);
    EXPECT_LT(ratio, 2.0);
}
