#include <atomic>
#include <chrono>
#include <numeric>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "quant/spsc_queue.hpp"

namespace {

using quant::SPSCQueue;

TEST(SPSCQueue, EmptyOnInit)
{
    SPSCQueue<int, 8> q;
    EXPECT_TRUE(q.empty());
    EXPECT_EQ(q.size_approx(), 0u);
    int sink = 0;
    EXPECT_FALSE(q.try_pop(sink));
}

TEST(SPSCQueue, BasicPushPop)
{
    SPSCQueue<int, 4> q;
    EXPECT_TRUE(q.try_push(1));
    EXPECT_TRUE(q.try_push(2));
    EXPECT_TRUE(q.try_push(3));
    EXPECT_EQ(q.size_approx(), 3u);
    int v = 0;
    EXPECT_TRUE(q.try_pop(v));
    EXPECT_EQ(v, 1);
    EXPECT_TRUE(q.try_pop(v));
    EXPECT_EQ(v, 2);
    EXPECT_TRUE(q.try_pop(v));
    EXPECT_EQ(v, 3);
    EXPECT_FALSE(q.try_pop(v));
}

TEST(SPSCQueue, FullCapacityIsCapacity)
{
    SPSCQueue<int, 4> q;
    EXPECT_TRUE(q.try_push(10));
    EXPECT_TRUE(q.try_push(11));
    EXPECT_TRUE(q.try_push(12));
    EXPECT_TRUE(q.try_push(13));
    EXPECT_FALSE(q.try_push(14));  // queue full
    EXPECT_EQ(q.size_approx(), 4u);
}

TEST(SPSCQueue, WrapAround)
{
    SPSCQueue<int, 4> q;
    for (int round = 0; round < 16; ++round)
    {
        EXPECT_TRUE(q.try_push(round));
        int v = -1;
        EXPECT_TRUE(q.try_pop(v));
        EXPECT_EQ(v, round);
    }
    EXPECT_TRUE(q.empty());
}

struct Counted
{
    static inline int s_alive = 0;
    Counted() noexcept { ++s_alive; }
    Counted(const Counted&) noexcept { ++s_alive; }
    Counted(Counted&&) noexcept { ++s_alive; }
    Counted& operator=(const Counted&) noexcept = default;
    Counted& operator=(Counted&&) noexcept      = default;
    ~Counted() noexcept { --s_alive; }
};

TEST(SPSCQueue, NonTrivialType)
{
    {
        SPSCQueue<Counted, 4> q;
        for (int i = 0; i < 3; ++i)
        {
            EXPECT_TRUE(q.try_push(Counted{}));
        }
        Counted c;
        while (q.try_pop(c))
        {
        }
    }
    EXPECT_EQ(Counted::s_alive, 0);
}

TEST(SPSCQueue, ProducerConsumerStress)
{
    constexpr std::size_t kCapacity = 1024;
    constexpr std::size_t kCount    = 200'000;
    SPSCQueue<std::uint64_t, kCapacity> q;
    std::atomic<bool> done{false};

    std::thread producer([&]() {
        for (std::uint64_t i = 1; i <= kCount; ++i)
        {
            while (!q.try_push(i))
            {
                // backoff via yield
                std::this_thread::yield();
            }
        }
        done.store(true, std::memory_order_release);
    });

    std::uint64_t expected = 1;
    std::uint64_t last     = 0;
    std::size_t   popped   = 0;
    while (!(done.load(std::memory_order_acquire) && q.empty()))
    {
        std::uint64_t v = 0;
        if (q.try_pop(v))
        {
            ASSERT_EQ(v, expected);
            ++expected;
            last = v;
            ++popped;
        }
    }
    producer.join();
    EXPECT_EQ(popped, kCount);
    EXPECT_EQ(last, kCount);
}

}  // namespace
