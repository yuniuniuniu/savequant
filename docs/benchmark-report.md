# Benchmark Report

All numbers below were produced with Google Benchmark on an Apple Silicon
laptop (8 logical cores, macOS arm64, Apple Clang 17, `RelWithDebInfo`,
`-O2`). Absolute timings are hardware- and load-dependent; the
**ratios** between the modern primitives and the legacy implementation
are the interesting part and are stable across runs.

Reproduce with:

```bash
cmake --preset=release
cmake --build build/release
cmake --build build/release --target quant_run_benches
# or run an individual target, e.g.
./build/release/bench/spsc_queue_bench --benchmark_min_time=1s
```

Raw captured output lives under [docs/benchmark-data/](benchmark-data/).

---

## 1. SPSC queue: modern vs legacy

The legacy `utils/LockFreeQueue.hpp` is, despite its name, a spin lock
(`__sync_bool_compare_and_swap` plus `usleep(1)`) guarding a plain ring
buffer. `quant::SPSCQueue` is a true lock-free SPSC queue with
acquire/release atomics, cache-line-separated producer/consumer state,
and power-of-two masking instead of modulo.

| Benchmark (ns / operation, lower is better) | Legacy | Modern | Speed-up |
| --- | ---: | ---: | ---: |
| Single-thread enqueue + dequeue | 18.1 | **8.47** | 2.1x |
| 1-producer / 1-consumer, 2 threads | 96.1 | **22.4** | **4.3x** |

```mermaid
xychart-beta
    title "SPSC queue: ns per operation (lower is better)"
    x-axis ["single-thread", "2-thread P/C"]
    y-axis "ns / op" 0 --> 110
    bar [18.1, 96.1]
    bar [8.47, 22.4]
```

The two-thread case is where the legacy `usleep(1)` hurts most: every
time the consumer finds the queue momentarily empty (or the producer
finds it full) it sleeps for at least a scheduler tick, which is
microseconds, not nanoseconds. The modern queue simply spins on a
relaxed atomic load of a locally cached index.

Throughput, same data:

| Benchmark | Legacy | Modern |
| --- | ---: | ---: |
| Single-thread items/s | 113.8 M/s | **271.7 M/s** |
| 2-thread items/s | 10.4 M/s | **44.7 M/s** |

---

## 2. MPMC queue

`quant::MPMCQueue` is a Vyukov bounded queue with a per-slot sequence
number and cache-line-padded cells. There is no legacy equivalent (the
old code used the same spinlock queue for every role), so we report
absolute numbers.

| Benchmark | Time | Throughput |
| --- | ---: | ---: |
| Single-thread enqueue + dequeue | 10.8 ns | 203.7 M items/s |
| 4-producer / 4-consumer | 780 ns / batch | 5.5 M items/s |

The single-thread cost is only ~2.3 ns above the SPSC queue, the price
of the extra CAS on the shared position counters. Under 8-way contention
throughput drops as expected; this is the cost of true MPMC safety and
is still far better than a global lock.

---

## 3. Async logger hot path

`quant::AsyncLogger` does only `vsnprintf` + one MPMC enqueue on the
calling thread; a background thread formats timestamps and writes to
disk. The comparison point is synchronous `fprintf` to a buffered
`FILE*`.

| Benchmark | Time / call | Throughput |
| --- | ---: | ---: |
| `AsyncLogger::logf` (producer side) | **240 ns** | 4.28 M/s |
| `fprintf` to buffered file (sync) | 268 ns | 4.05 M/s |

On macOS with a buffered `FILE*` the synchronous path is not as
catastrophic as an unbuffered `write()` per line would be, so the gap
here is modest. The decisive advantage shows up under two conditions
this microbenchmark does not capture:

1. **Tail latency** - the synchronous path occasionally pays for a real
   `write()`/flush on the calling thread (hundreds of microseconds),
   whereas the async path's worst case is a bounded enqueue. In an HFT
   hot loop the p99.9 matters more than the mean.
2. **Disk contention** - when the backing store is slow, the
   synchronous logger blocks the trading thread; the async logger drops
   to the floor (and increments `dropped_count()`), never blocking the
   hot path.

---

## 4. False sharing

Two threads each increment their own `std::atomic<uint64_t>`. In the
contended variant the two counters share a cache line; in the padded
variant each gets its own (`alignas(quant::kCacheLine)`), the exact
technique used for the queue head/tail indices.

| Variant | Time / batch (200k x 2 increments) | Speed-up |
| --- | ---: | ---: |
| Shared cache line (false sharing) | 1,955,833 ns | - |
| Padded to separate cache lines | **506,842 ns** | **3.9x** |

```mermaid
xychart-beta
    title "False sharing cost (lower is better)"
    x-axis ["shared line", "padded"]
    y-axis "ns per batch" 0 --> 2100000
    bar [1955833, 506842]
```

This is the single most visual justification for the cache-line padding
sprinkled through `spsc_queue.hpp` and `mpmc_queue.hpp`.

---

## Takeaways

- Replacing `usleep`-based pseudo-lock-free code with real atomics gives
  a **4.3x** throughput win on the realistic two-thread SPSC path.
- Cache-line padding alone is worth **~3.9x** on a contended counter.
- A zero-syscall logging front end keeps the trading thread off the I/O
  path entirely, trading a bounded drop rate for unbounded tail latency.
