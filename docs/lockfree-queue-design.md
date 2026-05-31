# Lock-free queue design notes

This is the "talk me through it" companion to `utils/quant/spsc_queue.hpp`
and `mpmc_queue.hpp`. It also explains exactly what was wrong with the
legacy `utils/LockFreeQueue.hpp` so the before/after is concrete.

## What the legacy queue actually did

```cpp
// utils/LockFreeQueue.hpp (legacy, abridged)
inline void Lock() {
    while (!__sync_bool_compare_and_swap(&m_Mutex, 0, 1))
        usleep(1);                 // <-- not lock-free; sleeps in the kernel
}
bool Push(const T& value) {
    m_SpinLock.Lock();             // every push takes a lock
    if (IsFull()) { ... }
    memcpy(m_buffer + *m_tail, &value, sizeof(T));
    *m_tail = (*m_tail + 1) % m_size;   // modulo on the hot path
    m_SpinLock.UnLock();
}
```

Problems for a low-latency context:

1. **It is not lock-free.** It is a test-and-set spin lock, and worse, it
   `usleep(1)`s on contention — a syscall that parks the thread for at
   least a scheduler tick (tens of microseconds). On the realistic
   producer/consumer path that dominates the cost.
2. **No memory ordering.** `m_head`/`m_tail` are plain `int`. Correct
   publication of the buffer write relative to the index update relies on
   the lock; outside the lock there are no fences. SPSC users got no
   benefit from being SPSC.
3. **False sharing.** `m_head` and `m_tail` are adjacent members on the
   same cache line, so the producer's write to `tail` invalidates the
   consumer's cached line containing `head`, and vice versa — a constant
   MESI ping-pong.
4. **Modulo on the hot path.** `% m_size` is an integer division (several
   cycles) when a power-of-two mask would be one cycle.

## The modern SPSC queue

```cpp
template <typename T, std::size_t Capacity>   // Capacity must be 2^N
class SPSCQueue {
    alignas(kCacheLine) std::atomic<size_t> m_write{0};
    size_t m_cached_read{0};        // producer-private snapshot of reader
    char   m_pad_producer[...];

    alignas(kCacheLine) std::atomic<size_t> m_read{0};
    size_t m_cached_write{0};       // consumer-private snapshot of writer
    char   m_pad_consumer[...];
};
```

Design decisions:

- **Acquire/release ordering.** The producer does
  `m_write.store(next, release)` *after* constructing the element; the
  consumer does `m_write.load(acquire)` before reading it. That pairing
  guarantees the element write is visible before the index advance, with
  no full barrier.
- **Cache-line separation.** `m_write` and `m_read` live on different
  cache lines (enforced with `alignas(kCacheLine)` + padding), so the two
  threads never fight over the same line.
- **Cached opposite index.** The producer keeps `m_cached_read`, a private
  copy of the last reader position it saw. On the steady-state fast path
  the producer never even loads the consumer's atomic; it only refreshes
  when the queue *looks* full. Symmetric for the consumer. This removes
  almost all cross-thread atomic loads.
- **Power-of-two masking.** `idx & (Capacity - 1)` replaces `% Capacity`.
- **Placement-new storage.** Elements are constructed in place and
  destroyed on pop, so non-trivial `T` is handled correctly, while POD
  ticks stay copy-cheap. A `static_assert` keeps `T` nothrow-destructible.

### Why "size = next - cached" works across wraparound

`m_write` and `m_read` are *monotonically increasing* counters (never
wrapped); only the *index into storage* is masked. Because they are
unsigned, `write - read` is the live element count even after the counters
themselves wrap around `SIZE_MAX`, so `next - cached_read > Capacity`
is the correct "full" test.

## The modern MPMC queue (Vyukov)

For many-producer/many-consumer use we cannot get away with two plain
atomics. We use Dmitry Vyukov's bounded MPMC algorithm:

- Each cell carries its own `std::atomic<size_t> sequence`.
- An enqueuer CAS-claims a ticket on `m_enqueue_pos`, then waits until the
  target cell's `sequence` equals that ticket, writes, and publishes
  `sequence = pos + 1`.
- A dequeuer mirrors this against `m_dequeue_pos`, expecting
  `sequence == pos + 1`, and on success republishes
  `sequence = pos + Capacity` so the cell is reusable a full lap later.
- Cells are cache-line aligned; the two position counters sit on separate
  lines.

This is lock-free (a stalled thread never blocks others from making
progress) and has no per-op syscall. The cost over SPSC is one extra CAS
on the shared position, which the benchmarks show as ~2.3 ns.

## Verification

- **Correctness under races:** the multi-threaded tests
  (`spsc_queue_test`, `mpmc_queue_test`) run under ThreadSanitizer in CI.
  The MPMC test validates a checksum over 200k items across 4 producers
  and 4 consumers.
- **Performance:** `bench/spsc_queue_bench.cpp` measures the new queue
  against the legacy one directly; results in
  [benchmark-report.md](benchmark-report.md).

## Takeaway numbers

| | legacy | modern | speed-up |
| --- | ---: | ---: | ---: |
| SPSC single-thread enqueue+dequeue | 18.1 ns | 8.47 ns | 2.1x |
| SPSC 1P/1C two threads | 96.1 ns | 22.4 ns | 4.3x |

The two-thread gap is the headline: removing `usleep(1)` and the false
sharing is worth more than 4x.
