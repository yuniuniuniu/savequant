# Architecture

This document describes the renovated, low-latency core. The preserved
legacy multi-process trading system is described in
[../README_zh.md](../README_zh.md).

## Layers

```mermaid
flowchart TB
    subgraph app [Applications]
        mc[marketcenter]
        legacy["legacy: trader / server / watcher / riskjudge"]
    end
    subgraph core ["quant_core (utils/quant)"]
        spsc[SPSCQueue]
        mpmc[MPMCQueue]
        shm["ShmRegion / ShmSPSCQueue"]
        log[AsyncLogger]
        cpu[CpuAffinity]
        time[TimeUtil]
    end
    mc --> spsc
    mc --> log
    mc --> cpu
    mc --> time
    log --> mpmc
    shm --> spsc
    legacy -.->|preserved, Linux+CTP| core
```

`quant_core` is the foundation library. Everything latency-sensitive
depends only on it and the standard library.

## Market-data pipeline

The renovated `marketcenter` is a two-thread pipeline:

```mermaid
sequenceDiagram
    participant Feed as Market feed
    participant GW as Gateway thread
    participant Q as SPSCQueue&lt;Tick&gt;
    participant H as Handler thread
    participant Hist as LatencyHistogram
    participant Log as AsyncLogger

    Feed->>GW: raw market update
    GW->>GW: fill Tick (recv_ts_ns = monotonic)
    GW->>Q: try_push(tick)  [non-blocking]
    H->>Q: try_pop(tick)
    H->>H: consume_ts_ns = monotonic
    H->>Hist: record(consume - recv)
    H-->>Log: logf(...)  [non-blocking, may drop]
    Note over GW,H: each thread can be pinned to an isolated core
```

Key properties:

- **Single writer, single reader** between gateway and handler, so we use
  the cheapest correct structure: `SPSCQueue`.
- The `Tick` is 256 bytes and trivially copyable, so the queue copies it
  with a plain `memcpy`-equivalent and no allocation.
- Latency is measured *inside* the pipeline (recv→pop) and reported as
  p50/p99/p99.9 every second via `LatencyHistogram`.
- Logging never blocks the handler: a full logger queue drops and
  increments a counter.

## Gateway abstraction

```mermaid
classDiagram
    class IMarketGateway {
        <<interface>>
        +start(TickSink) void
        +stop() void
        +join() void
        +name() string_view
    }
    class MockMarketGateway {
        +start(TickSink)
        -run() noexcept
    }
    class CtpMarketGateway {
        note "QUANT_ENABLE_CTP only"
    }
    IMarketGateway <|-- MockMarketGateway
    IMarketGateway <|-- CtpMarketGateway
```

`MockMarketGateway` synthesizes ticks at a configurable rate so the whole
pipeline is exercisable without a broker connection. A real `CtpMarketGateway`
slots in behind the same interface when built on Linux with
`-DQUANT_ENABLE_CTP=ON`.

## Cross-process channels

The legacy system spanned multiple colo machines and processes. The
modern equivalent is `ShmSPSCQueue`: a `quant::SPSCQueue` placement-new'd
inside a `quant::ShmRegion` (POSIX `shm_open` + `mmap`). Two processes map
the same named region and get a lock-free channel with zero serialization.
The `ShmSPSCQueue.ForkProducerConsumer` test demonstrates this across a
real `fork()`.

## Threading and core placement

`quant::pin_thread_to_core` (and the `"1,3,5-7"` core-list parser) lets a
deployment isolate the gateway and handler threads onto dedicated cores —
the standard HFT move to remove scheduler jitter and keep hot data in L1/L2.
On macOS the affinity request is advisory; on Linux it is enforced via
`pthread_setaffinity_np`.
