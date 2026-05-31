#include <algorithm>
#include <atomic>
#include <thread>
#include <unordered_set>
#include <vector>

#include <gtest/gtest.h>

#include "quant/mpmc_queue.hpp"

namespace {

using quant::MPMCQueue;

TEST(MPMCQueue, EmptyOnInit)
{
    MPMCQueue<int, 8> q;
    EXPECT_EQ(q.size_approx(), 0u);
    int sink = 0;
    EXPECT_FALSE(q.try_pop(sink));
}

TEST(MPMCQueue, BasicPushPop)
{
    MPMCQueue<int, 4> q;
    EXPECT_TRUE(q.try_push(7));
    EXPECT_TRUE(q.try_push(8));
    int v = 0;
    EXPECT_TRUE(q.try_pop(v));
    EXPECT_EQ(v, 7);
    EXPECT_TRUE(q.try_pop(v));
    EXPECT_EQ(v, 8);
    EXPECT_FALSE(q.try_pop(v));
}

TEST(MPMCQueue, FullThenDrain)
{
    MPMCQueue<int, 4> q;
    EXPECT_TRUE(q.try_push(1));
    EXPECT_TRUE(q.try_push(2));
    EXPECT_TRUE(q.try_push(3));
    EXPECT_TRUE(q.try_push(4));
    EXPECT_FALSE(q.try_push(5));
    int v = 0;
    for (int expected : {1, 2, 3, 4})
    {
        EXPECT_TRUE(q.try_pop(v));
        EXPECT_EQ(v, expected);
    }
    EXPECT_FALSE(q.try_pop(v));
}

TEST(MPMCQueue, MultiProducerMultiConsumerCorrectness)
{
    constexpr std::size_t kCapacity     = 1024;
    constexpr std::size_t kProducers    = 4;
    constexpr std::size_t kConsumers    = 4;
    constexpr std::size_t kPerProducer  = 50'000;
    constexpr std::size_t kTotal        = kProducers * kPerProducer;

    MPMCQueue<std::uint64_t, kCapacity> q;
    std::atomic<std::size_t>            popped{0};
    std::atomic<std::uint64_t>          checksum{0};

    std::vector<std::thread> producers;
    producers.reserve(kProducers);
    for (std::size_t p = 0; p < kProducers; ++p)
    {
        producers.emplace_back([&q, p]() {
            const std::uint64_t base = (static_cast<std::uint64_t>(p) << 32);
            for (std::size_t i = 1; i <= kPerProducer; ++i)
            {
                while (!q.try_push(base | i))
                {
                    std::this_thread::yield();
                }
            }
        });
    }

    std::vector<std::thread> consumers;
    consumers.reserve(kConsumers);
    for (std::size_t c = 0; c < kConsumers; ++c)
    {
        consumers.emplace_back([&]() {
            std::uint64_t local_sum = 0;
            while (popped.load(std::memory_order_acquire) < kTotal)
            {
                std::uint64_t v = 0;
                if (q.try_pop(v))
                {
                    local_sum += v;
                    popped.fetch_add(1, std::memory_order_acq_rel);
                }
                else
                {
                    std::this_thread::yield();
                }
            }
            checksum.fetch_add(local_sum, std::memory_order_relaxed);
        });
    }

    for (auto& t : producers)
    {
        t.join();
    }
    for (auto& t : consumers)
    {
        t.join();
    }

    // Compute the expected checksum: sum_{p,i} ((p << 32) | i)
    std::uint64_t expected = 0;
    for (std::uint64_t p = 0; p < kProducers; ++p)
    {
        const std::uint64_t base = p << 32;
        for (std::uint64_t i = 1; i <= kPerProducer; ++i)
        {
            expected += base | i;
        }
    }

    EXPECT_EQ(popped.load(), kTotal);
    EXPECT_EQ(checksum.load(), expected);
}

}  // namespace
