// High-resolution timing helpers.
//
// rdtsc() reads a hardware cycle counter:
//   * x86_64       -> RDTSC instruction (constant TSC assumed),
//   * aarch64      -> CNTVCT_EL0 system register,
//   * other        -> falls back to monotonic_ns().
//
// On aarch64 the counter frequency is exposed via CNTFRQ_EL0 and is
// known at process start. On x86_64 we calibrate against
// CLOCK_MONOTONIC over a small interval.
//
// monotonic_ns() returns CLOCK_MONOTONIC nanoseconds and is the
// preferred clock for latency measurements. The functions are
// noexcept and reentrant.

#pragma once

#include <cstdint>

namespace quant {

[[nodiscard]] std::uint64_t rdtsc() noexcept;

[[nodiscard]] double tsc_hz() noexcept;

[[nodiscard]] inline std::uint64_t cycles_to_ns(std::uint64_t cycles) noexcept
{
    return static_cast<std::uint64_t>(static_cast<double>(cycles) * 1.0e9 / tsc_hz());
}

[[nodiscard]] std::uint64_t monotonic_ns() noexcept;

[[nodiscard]] std::uint64_t wall_ns() noexcept;

}  // namespace quant
