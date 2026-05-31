// Benchmarks the new lock-free SPSC queue against the legacy
// utils/LockFreeQueue.hpp (which under the hood is a spinlock + usleep).
//
// We measure two things:
//   * single-thread enqueue/dequeue cost (lower bound for the primitive),
//   * producer/consumer throughput on two threads.

#include <atomic>
#include <thread>

#include <benchmark/benchmark.h>

// The legacy header was not written with -Wsign-compare in mind; we
// silence those warnings here rather than mutate the legacy code.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wsign-compare"
#pragma clang diagnostic ignored "-Wshadow"
#pragma clang diagnostic ignored "-Wold-style-cast"
#pragma clang diagnostic ignored "-Wnon-c-typedef-for-linkage"
#include "LockFreeQueue.hpp"  // legacy
#pragma clang diagnostic pop

#include "quant/spsc_queue.hpp"

namespace {

template <typename Queue>
void enqueue_dequeue_singlethread(benchmark::State& state, Queue& q)
{
    int v = 0;
    for (auto _ : state)
    {
        benchmark::DoNotOptimize(q.try_push(v));
        int out = 0;
        benchmark::DoNotOptimize(q.try_pop(out));
    }
    state.SetItemsProcessed(state.iterations() * 2);
}

void BM_QuantSPSCQueue_SingleThread(benchmark::State& state)
{
    quant::SPSCQueue<int, 1024> q;
    enqueue_dequeue_singlethread(state, q);
}
BENCHMARK(BM_QuantSPSCQueue_SingleThread);

void BM_LegacyLockFreeQueue_SingleThread(benchmark::State& state)
{
    Utils::LockFreeQueue<int> q(1024);
    int v = 0;
    for (auto _ : state)
    {
        benchmark::DoNotOptimize(q.Push(v));
        int out = 0;
        benchmark::DoNotOptimize(q.Pop(out));
    }
    state.SetItemsProcessed(state.iterations() * 2);
}
BENCHMARK(BM_LegacyLockFreeQueue_SingleThread);

// ----------------------------------------------------------------------------
// Two-thread throughput: one producer, one consumer.
// ----------------------------------------------------------------------------

void BM_QuantSPSCQueue_Throughput(benchmark::State& state)
{
    constexpr std::size_t kCapacity = 4096;
    auto q = std::make_unique<quant::SPSCQueue<std::uint64_t, kCapacity>>();
    std::atomic<bool> stop{false};
    std::atomic<std::uint64_t> consumed{0};

    std::thread consumer([&] {
        std::uint64_t v;
        while (!stop.load(std::memory_order_acquire))
        {
            if (q->try_pop(v))
            {
                consumed.fetch_add(1, std::memory_order_relaxed);
            }
        }
        while (q->try_pop(v))
        {
            consumed.fetch_add(1, std::memory_order_relaxed);
        }
    });

    std::uint64_t produced = 0;
    for (auto _ : state)
    {
        ++produced;
        while (!q->try_push(produced))
        {
            // queue full - busy spin; producer rate caps to consumer rate.
        }
    }
    stop.store(true, std::memory_order_release);
    consumer.join();
    state.SetItemsProcessed(static_cast<std::int64_t>(produced));
}
BENCHMARK(BM_QuantSPSCQueue_Throughput)->UseRealTime();

void BM_LegacyLockFreeQueue_Throughput(benchmark::State& state)
{
    Utils::LockFreeQueue<std::uint64_t> q(4096);
    std::atomic<bool> stop{false};
    std::atomic<std::uint64_t> consumed{0};

    std::thread consumer([&] {
        std::uint64_t v;
        while (!stop.load(std::memory_order_acquire))
        {
            if (q.Pop(v))
            {
                consumed.fetch_add(1, std::memory_order_relaxed);
            }
        }
        while (q.Pop(v))
        {
            consumed.fetch_add(1, std::memory_order_relaxed);
        }
    });

    std::uint64_t produced = 0;
    for (auto _ : state)
    {
        ++produced;
        while (!q.Push(produced))
        {
        }
    }
    stop.store(true, std::memory_order_release);
    consumer.join();
    state.SetItemsProcessed(static_cast<std::int64_t>(produced));
}
BENCHMARK(BM_LegacyLockFreeQueue_Throughput)->UseRealTime();

}  // namespace

BENCHMARK_MAIN();
