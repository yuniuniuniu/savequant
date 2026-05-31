#include <sys/wait.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>

#include <gtest/gtest.h>

#include "quant/shm_region.hpp"
#include "quant/shm_spsc_queue.hpp"

namespace {

// macOS limits POSIX shm names to roughly 31 bytes, so we keep the
// suffix short. To avoid colliding with leftovers from a previous run
// that may not have reached the destructor (sandbox/SIGKILL), the test
// body should unlink the name before constructing.
std::string unique_name(const char* tag)
{
    static std::atomic<std::uint32_t> seq{0};
    return std::string("/q_") + tag + "_" +
           std::to_string(::getpid() & 0xFFFFu) + "_" +
           std::to_string(seq.fetch_add(1, std::memory_order_relaxed));
}

// Helper that removes any stale region with the same name before the
// real test begins.
struct ShmName
{
    explicit ShmName(const char* tag) : value(unique_name(tag))
    {
        quant::ShmRegion::unlink(value);
    }
    ~ShmName() { quant::ShmRegion::unlink(value); }

    std::string value;
};

TEST(ShmRegion, CreateWriteAttachRead)
{
    ShmName name("rwa");
    constexpr std::size_t kSize = 4096;
    {
        quant::ShmRegion creator(name.value, kSize, quant::ShmRegion::Mode::Create);
        EXPECT_TRUE(creator.is_owner());
        EXPECT_GE(creator.size(), kSize);
        std::strcpy(static_cast<char*>(creator.address()), "hello-shm");

        quant::ShmRegion attacher(name.value, kSize, quant::ShmRegion::Mode::Open);
        EXPECT_FALSE(attacher.is_owner());
        EXPECT_STREQ(static_cast<const char*>(attacher.address()), "hello-shm");
    }
    // After both go out of scope, owner unlinked. Verify attaching now fails.
    EXPECT_THROW(quant::ShmRegion(name.value, kSize, quant::ShmRegion::Mode::Open),
                 std::system_error);
}

TEST(ShmRegion, CreateOrOpenIsIdempotent)
{
    ShmName name("idem");
    {
        quant::ShmRegion first(name.value, 4096, quant::ShmRegion::Mode::CreateOrOpen);
        std::strcpy(static_cast<char*>(first.address()), "v1");

        quant::ShmRegion second(name.value, 4096, quant::ShmRegion::Mode::CreateOrOpen);
        EXPECT_STREQ(static_cast<const char*>(second.address()), "v1");
    }
}

TEST(ShmRegion, RejectsRelativeOrInvalidNames)
{
    EXPECT_THROW(quant::ShmRegion("noslash", 4096, quant::ShmRegion::Mode::Create),
                 std::invalid_argument);
    EXPECT_THROW(quant::ShmRegion("", 4096, quant::ShmRegion::Mode::Create),
                 std::invalid_argument);
    EXPECT_THROW(
        quant::ShmRegion("/x", 0, quant::ShmRegion::Mode::Create), std::invalid_argument);
}

TEST(ShmSPSCQueue, SameProcessTwoHandlesProducerConsumer)
{
    ShmName name("spq");
    constexpr std::size_t kCount = 50'000;

    using Queue = quant::ShmSPSCQueue<std::uint64_t, 1024>;

    Queue producer(name.value, Queue::Mode::Create);
    Queue consumer(name.value, Queue::Mode::Open);

    std::atomic<bool> done{false};

    std::thread prod([&]() {
        for (std::uint64_t i = 1; i <= kCount; ++i)
        {
            while (!producer.try_push(i))
            {
                std::this_thread::yield();
            }
        }
        done.store(true, std::memory_order_release);
    });

    std::uint64_t expected = 1;
    std::size_t   popped   = 0;
    while (!(done.load(std::memory_order_acquire) && consumer.empty()))
    {
        std::uint64_t v = 0;
        if (consumer.try_pop(v))
        {
            ASSERT_EQ(v, expected);
            ++expected;
            ++popped;
        }
    }
    prod.join();
    EXPECT_EQ(popped, kCount);
}

TEST(ShmSPSCQueue, ForkProducerConsumer)
{
    ShmName name("fork");
    constexpr std::size_t kCount = 10'000;
    using Queue = quant::ShmSPSCQueue<std::uint64_t, 256>;

    // Parent creates the queue first; child must attach after fork.
    Queue parent(name.value, Queue::Mode::Create);

    const ::pid_t pid = ::fork();
    ASSERT_NE(pid, -1) << "fork failed: " << std::strerror(errno);

    if (pid == 0)
    {
        // Child = consumer.
        Queue child(name.value, Queue::Mode::Open);
        std::uint64_t expected = 1;
        while (expected <= kCount)
        {
            std::uint64_t v = 0;
            if (child.try_pop(v))
            {
                if (v != expected)
                {
                    _exit(2);
                }
                ++expected;
            }
        }
        _exit(0);
    }

    // Parent = producer.
    for (std::uint64_t i = 1; i <= kCount; ++i)
    {
        while (!parent.try_push(i))
        {
            std::this_thread::yield();
        }
    }

    int status = 0;
    ASSERT_EQ(::waitpid(pid, &status, 0), pid);
    ASSERT_TRUE(WIFEXITED(status));
    EXPECT_EQ(WEXITSTATUS(status), 0);
}

}  // namespace
