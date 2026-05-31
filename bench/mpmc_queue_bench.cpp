// Single-thread baseline + 4P/4C throughput for the new MPMC queue.

#include <atomic>
#include <thread>
#include <vector>

#include <benchmark/benchmark.h>

#include "quant/mpmc_queue.hpp"

namespace {

void BM_QuantMPMCQueue_SingleThread(benchmark::State& state)
{
    quant::MPMCQueue<int, 1024> q;
    int v = 0;
    for (auto _ : state)
    {
        benchmark::DoNotOptimize(q.try_push(v));
        int out = 0;
        benchmark::DoNotOptimize(q.try_pop(out));
    }
    state.SetItemsProcessed(state.iterations() * 2);
}
BENCHMARK(BM_QuantMPMCQueue_SingleThread);

void BM_QuantMPMCQueue_4P4C(benchmark::State& state)
{
    constexpr std::size_t kCapacity  = 4096;
    constexpr std::size_t kProducers = 4;
    constexpr std::size_t kConsumers = 4;

    auto q = std::make_unique<quant::MPMCQueue<std::uint64_t, kCapacity>>();
    std::atomic<bool>          stop{false};
    std::atomic<std::uint64_t> consumed{0};

    std::vector<std::thread> consumers;
    for (std::size_t i = 0; i < kConsumers; ++i)
    {
        consumers.emplace_back([&] {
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
    }

    std::atomic<std::uint64_t> total_produced{0};
    std::vector<std::thread> producers;
    auto                     stop_producers = std::make_shared<std::atomic<bool>>(false);
    for (std::size_t i = 0; i < kProducers - 1; ++i)
    {
        producers.emplace_back([&q, &total_produced, stop_producers] {
            std::uint64_t local = 0;
            while (!stop_producers->load(std::memory_order_acquire))
            {
                if (q->try_push(local))
                {
                    ++local;
                }
            }
            total_produced.fetch_add(local, std::memory_order_relaxed);
        });
    }

    // The main benchmark thread is also a producer.
    std::uint64_t main_produced = 0;
    for (auto _ : state)
    {
        ++main_produced;
        while (!q->try_push(main_produced))
        {
        }
    }
    stop_producers->store(true, std::memory_order_release);
    for (auto& p : producers) p.join();
    total_produced.fetch_add(main_produced, std::memory_order_relaxed);
    stop.store(true, std::memory_order_release);
    for (auto& c : consumers) c.join();

    state.SetItemsProcessed(static_cast<std::int64_t>(total_produced.load()));
}
BENCHMARK(BM_QuantMPMCQueue_4P4C)->UseRealTime();

}  // namespace

BENCHMARK_MAIN();
