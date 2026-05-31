#include "quant/time_util.hpp"

#include <ctime>
#include <thread>

#if defined(__x86_64__)
    #include <x86intrin.h>
#endif

namespace quant {

std::uint64_t monotonic_ns() noexcept
{
    struct ::timespec ts {};
    ::clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ull +
           static_cast<std::uint64_t>(ts.tv_nsec);
}

std::uint64_t wall_ns() noexcept
{
    struct ::timespec ts {};
    ::clock_gettime(CLOCK_REALTIME, &ts);
    return static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ull +
           static_cast<std::uint64_t>(ts.tv_nsec);
}

std::uint64_t rdtsc() noexcept
{
#if defined(__x86_64__)
    return static_cast<std::uint64_t>(__rdtsc());
#elif defined(__aarch64__)
    std::uint64_t v = 0;
    asm volatile("mrs %0, cntvct_el0" : "=r"(v));
    return v;
#else
    return monotonic_ns();
#endif
}

namespace {

#if defined(__aarch64__)
double cntfrq_aarch64() noexcept
{
    std::uint64_t v = 0;
    asm volatile("mrs %0, cntfrq_el0" : "=r"(v));
    return static_cast<double>(v);
}
#endif

double initialize_tsc_hz() noexcept
{
#if defined(__aarch64__)
    const double v = cntfrq_aarch64();
    return v > 0 ? v : 1.0e9;
#elif defined(__x86_64__)
    using namespace std::chrono_literals;
    const auto t0_ns = monotonic_ns();
    const auto c0    = rdtsc();
    std::this_thread::sleep_for(20ms);
    const auto t1_ns = monotonic_ns();
    const auto c1    = rdtsc();
    const auto dt_ns = t1_ns - t0_ns;
    const auto dc    = c1 - c0;
    if (dt_ns == 0)
    {
        return 1.0e9;
    }
    return static_cast<double>(dc) * 1.0e9 / static_cast<double>(dt_ns);
#else
    return 1.0e9;
#endif
}

}  // namespace

double tsc_hz() noexcept
{
    static const double kHz = initialize_tsc_hz();
    return kHz;
}

}  // namespace quant
