// Orchestrates the full receive -> queue -> handle pipeline. The class
// itself owns:
//
//   * an SPSCQueue<Tick> shared between the gateway thread and the
//     handler thread,
//   * an AsyncLogger for hot-path-safe logging,
//   * a handler std::jthread,
//   * a LatencyHistogram per reporting window,
//   * the IMarketGateway implementation passed in via Config.
//
// Run for a duration via run_for(); single-threaded callers can also
// call start()/stop() and supply their own waiter.

#pragma once

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "marketcenter/i_market_gateway.hpp"
#include "marketcenter/latency_histogram.hpp"
#include "marketcenter/tick.hpp"

#include "quant/async_logger.hpp"
#include "quant/spsc_queue.hpp"

namespace quant::marketcenter {

class MarketCenter
{
public:
    static constexpr std::size_t kQueueCapacity = 1u << 16;  // 65536 ticks

    using TickQueue = quant::SPSCQueue<Tick, kQueueCapacity>;

    struct Config
    {
        std::unique_ptr<IMarketGateway> gateway;
        std::optional<int>              gateway_core{};
        std::optional<int>              handler_core{};
        std::string                     log_path = "marketcenter.log";
        std::chrono::milliseconds       report_interval{1000};
        bool                            latency_mode = true;
    };

    explicit MarketCenter(Config cfg);
    ~MarketCenter();

    MarketCenter(const MarketCenter&)            = delete;
    MarketCenter& operator=(const MarketCenter&) = delete;

    void start();
    void stop();
    void run_for(std::chrono::seconds duration);

    [[nodiscard]] std::uint64_t consumed_count() const noexcept
    {
        return m_consumed.load(std::memory_order_relaxed);
    }

    [[nodiscard]] std::uint64_t enqueue_failed_count() const noexcept
    {
        return m_enqueue_failed.load(std::memory_order_relaxed);
    }

    // Snapshot of the latency histogram covering the most recent
    // reporting window. Returns a copy so callers do not race with the
    // handler thread.
    [[nodiscard]] LatencyHistogram snapshot_window() const;

private:
    void                handler_loop();
    [[nodiscard]] bool  enqueue(const Tick& tick) noexcept;

    Config                          m_cfg;
    std::unique_ptr<TickQueue>      m_queue;
    std::unique_ptr<quant::AsyncLogger> m_logger;
    std::thread                     m_handler;
    std::atomic<bool>               m_stop{false};
    std::atomic<std::uint64_t>      m_consumed{0};
    std::atomic<std::uint64_t>      m_enqueue_failed{0};

    mutable std::mutex              m_window_mutex;
    LatencyHistogram                m_window;
};

}  // namespace quant::marketcenter
