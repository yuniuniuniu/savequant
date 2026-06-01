# quant — a low-latency C++20 trading system

[![CI](https://github.com/yuniuniuniu/savequant/actions/workflows/ci.yml/badge.svg)](https://github.com/yuniuniuniu/savequant/actions/workflows/ci.yml)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](https://en.cppreference.com/w/cpp/20)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)

A modular trading system rebuilt around **low-latency C++20** primitives.
The core of this project is a from-scratch set of lock-free building
blocks — SPSC/MPMC queues, an mmap-based shared-memory channel, and a
zero-syscall async logger — wired into a portable market-data pipeline
that anyone can build and run on macOS or Linux, **no broker account
required**.

> The original system (a CTP-based futures trading stack) is preserved
> under `trader/`, `server/`, `watcher/`, `riskjudge/` and documented in
> [README_zh.md](README_zh.md). This README covers the renovated,
> low-latency-focused core.

---

## Why this project

It started as a working but dated quant stack. The renovation targets the
things an HFT/low-latency interviewer actually probes:

- **Real** lock-free data structures (atomics + memory ordering), not a
  spin lock wearing a "lock-free" name tag.
- Mechanical-sympathy details: cache-line padding to kill false sharing,
  power-of-two ring masking, cached cross-thread indices, huge-page-ready
  shared memory.
- A measurement culture: every primitive ships with a Google Benchmark
  microbenchmark and the numbers are in [docs/benchmark-report.md](docs/benchmark-report.md).
- Modern engineering: CMake presets, sanitizers, GoogleTest, GitHub
  Actions, and a one-command Docker demo.

See [docs/benchmark-report.md](docs/benchmark-report.md) for the headline:
the rewritten SPSC queue is **4.3x faster** than the legacy one on the
realistic two-thread path, and cache-line padding alone buys **~3.9x** on
a contended counter.

---

## Architecture

```mermaid
flowchart LR
    subgraph gw [Gateway thread]
        feed[Market feed] --> gwimpl["IMarketGateway<br/>(Mock or CTP)"]
    end
    gwimpl -->|"Tick (256B, trivially copyable)"| q["SPSCQueue&lt;Tick, 65536&gt;<br/>lock-free, cache-line split"]
    subgraph hd [Handler thread]
        q --> handler[MarketCenter handler]
        handler --> hist["LatencyHistogram<br/>recv to pop p50/p99/p99.9"]
    end
    handler -.->|"non-blocking enqueue"| logq["AsyncLogger<br/>MPMC queue"]
    logq --> backend[Logger backend thread] --> disk[(log file)]
```

The same `quant::SPSCQueue` can be placement-new'd inside a
`quant::ShmRegion` to become a **cross-process** channel (see
`ShmSPSCQueue` and its `fork()` test). That is how the legacy multi-colo
modules would communicate without copying.

More detail: [docs/architecture.md](docs/architecture.md) and
[docs/lockfree-queue-design.md](docs/lockfree-queue-design.md).

---

## Core components (`utils/quant/`)

| Header | What it is | Low-latency highlights |
| --- | --- | --- |
| `spsc_queue.hpp` | Bounded SPSC queue | acquire/release atomics, cache-line-split head/tail, cached opposite index, 2^N masking |
| `mpmc_queue.hpp` | Bounded MPMC queue | Vyukov per-slot sequence numbers, padded cells |
| `shm_region.hpp` / `shm_spsc_queue.hpp` | POSIX shared memory + SPSC over it | `shm_open`+`mmap`, opt-in `MAP_HUGETLB`, page-rounded sizing, auto-unlink |
| `async_logger.hpp` | Async logger | zero-syscall producer (one `vsnprintf` + one enqueue), background formatting thread, bounded drop |
| `cpu_affinity.hpp` | Thread pinning | `pthread_setaffinity_np` (Linux) / `thread_policy_set` (macOS), `"1,3,5-7"` core-list parsing |
| `time_util.hpp` | High-res timing | `rdtsc` / `cntvct_el0`, calibrated `cycles_to_ns`, `CLOCK_MONOTONIC` helpers |

The renovated **marketcenter** (`marketcenter/`) ties these together with
an `IMarketGateway` abstraction and a portable `MockMarketGateway`.

---

## Quick start

### Prerequisites

- CMake ≥ 3.20, Ninja
- A C++20 compiler (GCC ≥ 12, Clang ≥ 16; on macOS use the Command Line
  Tools Clang, **not** the older Xcode-bundled one)
- Dependencies via your package manager, or let CMake fetch them:
  - macOS: `brew install spdlog yaml-cpp googletest google-benchmark`
  - Ubuntu: `sudo apt install libspdlog-dev libyaml-cpp-dev libgtest-dev libgmock-dev libbenchmark-dev`

### Build, test, run

```bash
# Configure + build the portable core (mock gateway, tests, benches)
cmake --preset=default
cmake --build build/default

# Run the unit tests (29 cases)
ctest --test-dir build/default --output-on-failure

# Run the demo: 100k ticks/sec for 5 seconds with latency reporting
./build/default/marketcenter/marketcenter --rate 100000 --duration 5

# Run all microbenchmarks
cmake --build build/default --target quant_run_benches
```

### Sanitizers

```bash
cmake --preset=tsan   && cmake --build build/tsan   && ctest --preset=tsan
cmake --preset=asan   && cmake --build build/asan   && ctest --preset=asan
```

### Docker (zero local toolchain)

```bash
docker compose -f docker/compose.yaml up --build
```

This builds the image (running the test suite as a build gate) and starts
a mock marketcenter streaming 200k ticks/sec across three symbols.

---

## CMake presets

| Preset | Purpose |
| --- | --- |
| `default` | RelWithDebInfo, tests + benches, warnings-as-errors |
| `debug` | Debug build |
| `release` | `-O3 -march=native` |
| `asan` / `tsan` / `ubsan` | Sanitizer builds |
| `ci` | What GitHub Actions runs |

Build options: `QUANT_BUILD_TESTS`, `QUANT_BUILD_BENCH`,
`QUANT_BUILD_LEGACY` (Linux + CTP only), `QUANT_ENABLE_CTP`,
`QUANT_ENABLE_HUGEPAGE`, `QUANT_WERROR`.

---

## Repository layout

```
utils/quant/      modern header-only low-latency primitives
utils/*.cpp       their implementation TUs + preserved legacy utils
marketcenter/     renovated market-data pipeline (mock + CTP gateways)
tests/            GoogleTest unit tests
bench/            Google Benchmark microbenchmarks
docs/             architecture, lock-free design notes, benchmark report
cmake/            warning/sanitizer/dependency/legacy helpers
docker/           multi-stage Dockerfile + compose demo
trader/ server/ watcher/ riskjudge/   preserved legacy modules
api/              vendored third-party SDKs (CTP, HP-Socket, ...)
```

---

## License

MIT — see [LICENSE](LICENSE). Vendored libraries under `api/` retain their
original licenses.
