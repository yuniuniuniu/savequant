// Bounded multi-producer / multi-consumer (MPMC) lock-free queue.
//
// Implementation is the classic Vyukov bounded MPMC queue:
// http://www.1024cores.net/home/lock-free-algorithms/queues/bounded-mpmc-queue
//
// Compared to the legacy utils/LockFreeQueue.hpp:
//
// * Lock-free in the strict sense: the per-slot sequence atomic + a
//   CAS on the enqueue/dequeue position avoids any blocking primitive.
//   The legacy version was a spinlock + usleep(1) per op which goes
//   into kernel mode and ruins p99 tail latency.
//
// * Per-slot cache-line padding eliminates contention between adjacent
//   cells when the queue is short.
//
// * The producer/consumer position counters live on their own cache
//   lines so producers and consumers never invalidate each other's
//   metadata cache line.

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <new>
#include <type_traits>
#include <utility>

#include "quant/cache_line.hpp"

namespace quant {

template <typename T, std::size_t Capacity>
class MPMCQueue
{
    static_assert(Capacity >= 2, "Capacity must be >= 2");
    static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of two");
    static_assert(std::is_nothrow_destructible_v<T>, "T must be nothrow-destructible");

public:
    using value_type = T;
    using size_type  = std::size_t;

    static constexpr size_type kCapacity  = Capacity;
    static constexpr size_type kIndexMask = Capacity - 1;

    MPMCQueue() noexcept
    {
        for (size_type i = 0; i < kCapacity; ++i)
        {
            m_cells[i].sequence.store(i, std::memory_order_relaxed);
        }
        m_enqueue_pos.store(0, std::memory_order_relaxed);
        m_dequeue_pos.store(0, std::memory_order_relaxed);
    }

    ~MPMCQueue() noexcept
    {
        T tmp;
        while (try_pop(tmp))
        {
        }
    }

    MPMCQueue(const MPMCQueue&)            = delete;
    MPMCQueue& operator=(const MPMCQueue&) = delete;
    MPMCQueue(MPMCQueue&&)                 = delete;
    MPMCQueue& operator=(MPMCQueue&&)      = delete;

    template <typename U>
    [[nodiscard]] bool try_push(U&& value) noexcept(std::is_nothrow_constructible_v<T, U&&>)
    {
        Cell*     cell = nullptr;
        size_type pos  = m_enqueue_pos.load(std::memory_order_relaxed);
        for (;;)
        {
            cell                = &m_cells[pos & kIndexMask];
            const size_type seq = cell->sequence.load(std::memory_order_acquire);
            const auto      dif = static_cast<std::intptr_t>(seq) - static_cast<std::intptr_t>(pos);
            if (dif == 0)
            {
                if (m_enqueue_pos.compare_exchange_weak(
                        pos, pos + 1, std::memory_order_relaxed))
                {
                    break;
                }
            }
            else if (dif < 0)
            {
                return false;  // queue is full
            }
            else
            {
                pos = m_enqueue_pos.load(std::memory_order_relaxed);
            }
        }
        ::new (static_cast<void*>(&cell->storage)) T(std::forward<U>(value));
        cell->sequence.store(pos + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] bool try_pop(T& out) noexcept(
        std::is_nothrow_move_constructible_v<T> || std::is_nothrow_copy_constructible_v<T>)
    {
        Cell*     cell = nullptr;
        size_type pos  = m_dequeue_pos.load(std::memory_order_relaxed);
        for (;;)
        {
            cell                = &m_cells[pos & kIndexMask];
            const size_type seq = cell->sequence.load(std::memory_order_acquire);
            const auto      dif = static_cast<std::intptr_t>(seq) -
                              static_cast<std::intptr_t>(pos + 1);
            if (dif == 0)
            {
                if (m_dequeue_pos.compare_exchange_weak(
                        pos, pos + 1, std::memory_order_relaxed))
                {
                    break;
                }
            }
            else if (dif < 0)
            {
                return false;  // queue is empty
            }
            else
            {
                pos = m_dequeue_pos.load(std::memory_order_relaxed);
            }
        }
        T* p = std::launder(reinterpret_cast<T*>(&cell->storage));
        if constexpr (std::is_nothrow_move_assignable_v<T>)
        {
            out = std::move(*p);
        }
        else
        {
            out = *p;
        }
        p->~T();
        cell->sequence.store(pos + kIndexMask + 1, std::memory_order_release);
        return true;
    }

    // Approximate size for diagnostics; racy under contention.
    [[nodiscard]] size_type size_approx() const noexcept
    {
        const size_type e = m_enqueue_pos.load(std::memory_order_acquire);
        const size_type d = m_dequeue_pos.load(std::memory_order_acquire);
        return e - d;
    }

    [[nodiscard]] static constexpr size_type capacity() noexcept { return kCapacity; }

private:
    struct alignas(kCacheLine) Cell
    {
        std::atomic<size_type>                                     sequence;
        alignas(alignof(T)) std::byte                              storage[sizeof(T)];
    };

    alignas(kCacheLine) Cell m_cells[Capacity]{};

    alignas(kCacheLine) std::atomic<size_type> m_enqueue_pos{0};
    char m_pad_enq[kCacheLine - sizeof(std::atomic<size_type>)]{};

    alignas(kCacheLine) std::atomic<size_type> m_dequeue_pos{0};
    char m_pad_deq[kCacheLine - sizeof(std::atomic<size_type>)]{};

    static_assert(std::atomic<size_type>::is_always_lock_free,
                  "std::atomic<size_type> must be lock-free");
};

}  // namespace quant
