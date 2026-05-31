// Convenience wrapper: a quant::SPSCQueue laid out inside a quant::ShmRegion.
// Two processes can connect to the same name; the creator owns the region
// lifecycle and the attacher just maps it.
//
// Example (producer process):
//   quant::ShmSPSCQueue<Tick, 1<<20> q("/quant.tickfeed",
//                                     quant::ShmSPSCQueue<...>::Mode::Create);
//   q.try_push(tick);
//
// Example (consumer process):
//   quant::ShmSPSCQueue<Tick, 1<<20> q("/quant.tickfeed",
//                                     quant::ShmSPSCQueue<...>::Mode::Open);
//   q.try_pop(tick);

#pragma once

#include <cstddef>
#include <new>
#include <string>
#include <type_traits>

#include "quant/shm_region.hpp"
#include "quant/spsc_queue.hpp"

namespace quant {

template <typename T, std::size_t Capacity>
class ShmSPSCQueue
{
public:
    using QueueType = SPSCQueue<T, Capacity>;
    using Mode      = ShmRegion::Mode;

    ShmSPSCQueue(std::string name, Mode mode, bool huge_pages = false)
        : m_region(std::move(name), sizeof(QueueType), mode, huge_pages),
          m_queue(open_or_construct(m_region))
    {
    }

    ~ShmSPSCQueue()
    {
        if (m_region.is_owner() && m_queue != nullptr)
        {
            m_queue->~QueueType();
        }
    }

    ShmSPSCQueue(const ShmSPSCQueue&)            = delete;
    ShmSPSCQueue& operator=(const ShmSPSCQueue&) = delete;
    ShmSPSCQueue(ShmSPSCQueue&&)                 = delete;
    ShmSPSCQueue& operator=(ShmSPSCQueue&&)      = delete;

    template <typename U>
    [[nodiscard]] bool try_push(U&& value) noexcept(std::is_nothrow_constructible_v<T, U&&>)
    {
        return m_queue->try_push(std::forward<U>(value));
    }

    [[nodiscard]] bool try_pop(T& out) noexcept(
        std::is_nothrow_move_constructible_v<T> || std::is_nothrow_copy_constructible_v<T>)
    {
        return m_queue->try_pop(out);
    }

    [[nodiscard]] std::size_t size_approx() const noexcept { return m_queue->size_approx(); }
    [[nodiscard]] bool        empty() const noexcept { return m_queue->empty(); }
    [[nodiscard]] static constexpr std::size_t capacity() noexcept { return Capacity; }
    [[nodiscard]] bool        is_owner() const noexcept { return m_region.is_owner(); }

private:
    static QueueType* open_or_construct(ShmRegion& region)
    {
        void* addr = region.address();
        if (region.is_owner())
        {
            return ::new (addr) QueueType();
        }
        return std::launder(static_cast<QueueType*>(addr));
    }

    ShmRegion  m_region;
    QueueType* m_queue{nullptr};
};

}  // namespace quant
