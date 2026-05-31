#include "marketcenter/market_center.hpp"

#include <chrono>
#include <stdexcept>
#include <utility>

#include "quant/cpu_affinity.hpp"
#include "quant/time_util.hpp"

namespace quant::marketcenter {

MarketCenter::MarketCenter(Config cfg) : m_cfg(std::move(cfg))
{
    if (m_cfg.gateway == nullptr)
    {
        throw std::invalid_argument("MarketCenter: gateway is null");
    }

    quant::AsyncLogger::Config lcfg;
    lcfg.file_path      = m_cfg.log_path;
    lcfg.flush_interval = std::chrono::milliseconds(50);
    lcfg.min_level      = quant::LogLevel::Info;
    m_logger            = std::make_unique<quant::AsyncLogger>(lcfg);

    m_queue = std::make_unique<TickQueue>();
}

MarketCenter::~MarketCenter()
{
    stop();
    if (m_handler.joinable())
    {
        m_handler.join();
    }
}

bool MarketCenter::enqueue(const Tick& tick) noexcept
{
    if (m_queue->try_push(tick))
    {
        return true;
    }
    m_enqueue_failed.fetch_add(1, std::memory_order_relaxed);
    return false;
}

void MarketCenter::start()
{
    m_logger->logf(quant::LogLevel::Info, "MarketCenter starting (gateway=%.*s)",
                   static_cast<int>(m_cfg.gateway->name().size()),
                   m_cfg.gateway->name().data());

    m_stop.store(false, std::memory_order_release);
    m_handler = std::thread(&MarketCenter::handler_loop, this);
    if (m_cfg.handler_core.has_value())
    {
        quant::pin_thread_to_core(m_handler, *m_cfg.handler_core);
    }

    m_cfg.gateway->start([this](const Tick& t) { return this->enqueue(t); });
}

void MarketCenter::stop()
{
    if (m_stop.exchange(true, std::memory_order_acq_rel))
    {
        return;
    }
    if (m_cfg.gateway != nullptr)
    {
        m_cfg.gateway->stop();
        m_cfg.gateway->join();
    }
    if (m_handler.joinable())
    {
        m_handler.join();
    }
    if (m_logger != nullptr)
    {
        m_logger->logf(quant::LogLevel::Info,
                       "MarketCenter stopped consumed=%llu enqueue_failed=%llu",
                       static_cast<unsigned long long>(m_consumed.load()),
                       static_cast<unsigned long long>(m_enqueue_failed.load()));
        m_logger->flush_blocking();
    }
}

void MarketCenter::handler_loop()
{
    Tick tick;
    while (!m_stop.load(std::memory_order_acquire))
    {
        if (m_queue->try_pop(tick))
        {
            const auto consume_ts = quant::monotonic_ns();
            const auto latency_ns =
                consume_ts > tick.recv_ts_ns ? consume_ts - tick.recv_ts_ns : 0u;
            tick.consume_ts_ns = consume_ts;

            if (m_cfg.latency_mode)
            {
                std::lock_guard<std::mutex> lock(m_window_mutex);
                m_window.record(latency_ns);
            }
            m_consumed.fetch_add(1, std::memory_order_relaxed);
        }
        else
        {
            // Drain pause - busy-wait briefly to keep latency low when
            // the queue refills.
            for (int i = 0; i < 64; ++i)
            {
                if (m_queue->size_approx() > 0)
                {
                    break;
                }
            }
        }
    }
    // Drain remaining ticks after stop.
    while (m_queue->try_pop(tick))
    {
        m_consumed.fetch_add(1, std::memory_order_relaxed);
    }
}

LatencyHistogram MarketCenter::snapshot_window() const
{
    std::lock_guard<std::mutex> lock(m_window_mutex);
    return m_window;
}

void MarketCenter::run_for(std::chrono::seconds duration)
{
    start();
    const auto deadline = std::chrono::steady_clock::now() + duration;
    auto       next     = std::chrono::steady_clock::now() + m_cfg.report_interval;
    while (std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_until(next);
        next += m_cfg.report_interval;
        if (m_cfg.latency_mode)
        {
            LatencyHistogram snap;
            {
                std::lock_guard<std::mutex> lock(m_window_mutex);
                snap = m_window;
                m_window.reset();
            }
            m_logger->logf(quant::LogLevel::Info,
                           "rcv2pop count=%llu min=%lluns p50<%lluns p99<%lluns "
                           "p999<%lluns max=%lluns",
                           static_cast<unsigned long long>(snap.count()),
                           static_cast<unsigned long long>(snap.min()),
                           static_cast<unsigned long long>(snap.quantile(0.50)),
                           static_cast<unsigned long long>(snap.quantile(0.99)),
                           static_cast<unsigned long long>(snap.quantile(0.999)),
                           static_cast<unsigned long long>(snap.max()));
        }
    }
    stop();
}

}  // namespace quant::marketcenter
