// Demonstrates the cost of false sharing.
//
// We run two threads that each increment their own atomic counter for N
// iterations. In one variant the counters share a cache line; in the
// other they sit on separate cache lines. The padded variant is
// typically 5-10x faster because there is no MESI ping-pong.

#include <atomic>
#include <thread>

#include <benchmark/benchmark.h>

#include "quant/cache_line.hpp"

namespace {

struct ContendedPair
{
    std::atomic<std::uint64_t> a;
    std::atomic<std::uint64_t> b;
};

struct PaddedPair
{
    alignas(quant::kCacheLine) std::atomic<std::uint64_t> a;
    alignas(quant::kCacheLine) std::atomic<std::uint64_t> b;
};

template <typename Pair>
void run_two_threads(benchmark::State& state, Pair& p)
{
    constexpr std::size_t kIters = 200'000;
    for (auto _ : state)
    {
        std::thread t1([&] {
            for (std::size_t i = 0; i < kIters; ++i)
            {
                p.a.fetch_add(1, std::memory_order_relaxed);
            }
        });
        std::thread t2([&] {
            for (std::size_t i = 0; i < kIters; ++i)
            {
                p.b.fetch_add(1, std::memory_order_relaxed);
            }
        });
        t1.join();
        t2.join();
    }
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(kIters) * 2);
}

void BM_FalseSharing_Contended(benchmark::State& state)
{
    ContendedPair p{0, 0};
    run_two_threads(state, p);
}
BENCHMARK(BM_FalseSharing_Contended)->UseRealTime();

void BM_FalseSharing_Padded(benchmark::State& state)
{
    PaddedPair p{0, 0};
    run_two_threads(state, p);
}
BENCHMARK(BM_FalseSharing_Padded)->UseRealTime();

}  // namespace

BENCHMARK_MAIN();
