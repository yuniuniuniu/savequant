// Bounded single-producer / single-consumer (SPSC) lock-free queue.
//
// Design notes (compared to the legacy utils/LockFreeQueue.hpp):
//
// * Truly lock-free: producer and consumer each own one std::atomic<size_t>
//   with acquire/release ordering. No spin-locks, no usleep().
//
// * False-sharing free: producer-side state (m_write + cached read) lives
//   on its own cache line; consumer-side state lives on a different one.
//   The data buffer sits on its own line as well.
//
// * Power-of-two capacity lets us replace the `% Capacity` modulo of the
//   legacy queue with a single AND, removing a ~10ns hot-path division on
//   x86 (3-25 cycles depending on uarch).
//
// * Cached opposite index: each side stores a private snapshot of the
//   other side's atomic so the steady-state push/pop reads zero
//   cross-thread atomics. We only refresh on the slow path (queue
//   apparently full / empty).
//
// * Generic T: any nothrow-destructible value works. Construction uses
//   placement-new so non-trivially-copyable types are also supported,
//   though POD payloads are recommended for HFT code paths.
//
// Reference: Lamport 1983 ("Specifying Concurrent Program Modules"),
// Vyukov's MPMC blog post for the cached-index trick.

#pragma once

#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <new>
#include <type_traits>
#include <utility>

#include "quant/cache_line.hpp"

namespace quant {

template <typename T, std::size_t Capacity>
class SPSCQueue
{
    static_assert(Capacity > 0, "Capacity must be > 0");
    static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of two");
    static_assert(std::is_nothrow_destructible_v<T>, "T must be nothrow-destructible");

public:
    using value_type = T;
    using size_type  = std::size_t;

    static constexpr size_type kCapacity  = Capacity;
    static constexpr size_type kIndexMask = Capacity - 1;

    SPSCQueue() noexcept = default;

    ~SPSCQueue() noexcept
    {
        // Drain any unconsumed items so their destructors run.
        T tmp;
        while (try_pop(tmp))
        {
        }
    }

    SPSCQueue(const SPSCQueue&)            = delete;
    SPSCQueue& operator=(const SPSCQueue&) = delete;
    SPSCQueue(SPSCQueue&&)                 = delete;
    SPSCQueue& operator=(SPSCQueue&&)      = delete;

    // Producer side. May only be called from a single thread.
    template <typename U>
    [[nodiscard]] bool try_push(U&& value) noexcept(std::is_nothrow_constructible_v<T, U&&>)
    {
        const size_type write     = m_write.load(std::memory_order_relaxed);
        const size_type next      = write + 1;
        const size_type cached    = m_cached_read;
        if (next - cached > kCapacity)
        {
            // Refresh from the consumer: it may have advanced.
            m_cached_read = m_read.load(std::memory_order_acquire);
            if (next - m_cached_read > kCapacity)
            {
                return false;
            }
        }
        ::new (static_cast<void*>(slot(write))) T(std::forward<U>(value));
        m_write.store(next, std::memory_order_release);
        return true;
    }

    // Consumer side. May only be called from a single thread.
    [[nodiscard]] bool try_pop(T& out) noexcept(
        std::is_nothrow_move_constructible_v<T> || std::is_nothrow_copy_constructible_v<T>)
    {
        const size_type read   = m_read.load(std::memory_order_relaxed);
        const size_type cached = m_cached_write;
        if (read == cached)
        {
            m_cached_write = m_write.load(std::memory_order_acquire);
            if (read == m_cached_write)
            {
                return false;
            }
        }
        T* p = slot(read);
        if constexpr (std::is_nothrow_move_assignable_v<T>)
        {
            out = std::move(*p);
        }
        else
        {
            out = *p;
        }
        p->~T();
        m_read.store(read + 1, std::memory_order_release);
        return true;
    }

    // Approximate size for diagnostics. Not race-free.
    [[nodiscard]] size_type size_approx() const noexcept
    {
        const size_type w = m_write.load(std::memory_order_acquire);
        const size_type r = m_read.load(std::memory_order_acquire);
        return w - r;
    }

    [[nodiscard]] bool empty() const noexcept { return size_approx() == 0; }

    [[nodiscard]] static constexpr size_type capacity() noexcept { return kCapacity; }

private:
    [[nodiscard]] T* slot(size_type idx) noexcept
    {
        return std::launder(reinterpret_cast<T*>(&m_storage[(idx & kIndexMask) * sizeof(T)]));
    }

    // Slot alignment: at least cache line so the buffer starts cleanly,
    // but not less than alignof(T).
    static constexpr size_type kSlotAlignment =
        (alignof(T) > kCacheLine) ? alignof(T) : kCacheLine;

    alignas(kSlotAlignment) std::byte m_storage[sizeof(T) * Capacity]{};

    // Producer cache line: m_write (written by producer) + m_cached_read
    // (read & written only by producer).
    alignas(kCacheLine) std::atomic<size_type> m_write{0};
    size_type                                  m_cached_read{0};
    char m_pad_producer[kCacheLine - sizeof(std::atomic<size_type>) - sizeof(size_type)]{};

    // Consumer cache line.
    alignas(kCacheLine) std::atomic<size_type> m_read{0};
    size_type                                  m_cached_write{0};
    char m_pad_consumer[kCacheLine - sizeof(std::atomic<size_type>) - sizeof(size_type)]{};

    static_assert(std::atomic<size_type>::is_always_lock_free,
                  "std::atomic<size_type> must be lock-free for SPSCQueue to be useful");
};

}  // namespace quant
