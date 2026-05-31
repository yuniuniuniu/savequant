// Cache-line constants used to align low-latency primitives and avoid
// false sharing between threads.
//
// std::hardware_destructive_interference_size is C++17 but only fully
// implemented in libstdc++ and (recently) libc++.  We fall back to 64
// which is correct for x86_64 and aarch64 / Apple Silicon today.

#pragma once

#include <cstddef>

#if __has_include(<new>) && defined(__cpp_lib_hardware_interference_size)
    #include <new>
#endif

namespace quant {

#if defined(__cpp_lib_hardware_interference_size)
inline constexpr std::size_t kCacheLine = std::hardware_destructive_interference_size;
#else
inline constexpr std::size_t kCacheLine = 64;
#endif

// Helper to cache-line align an arbitrary type without changing its
// public layout.  Useful for stack-allocated atomics in tests and
// benchmarks.
template <typename T>
struct alignas(kCacheLine) CacheLineAligned
{
    T value;
};

}  // namespace quant
