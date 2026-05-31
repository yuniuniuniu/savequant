#include "marketcenter/mock_market_gateway.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <stdexcept>

#include "quant/cpu_affinity.hpp"
#include "quant/time_util.hpp"

namespace quant::marketcenter {

MockMarketGateway::MockMarketGateway(Config cfg) : m_cfg(std::move(cfg))
{
    if (m_cfg.symbols.empty())
    {
        throw std::invalid_argument("MockMarketGateway: at least one symbol required");
    }
    if (m_cfg.ticks_per_second <= 0.0)
    {
        throw std::invalid_argument("MockMarketGateway: ticks_per_second must be > 0");
    }
}

MockMarketGateway::~MockMarketGateway()
{
    stop();
    join();
}

void MockMarketGateway::start(TickSink sink)
{
    if (m_thread.joinable())
    {
        return;
    }
    m_sink = std::move(sink);
    m_stop.store(false, std::memory_order_release);
    m_thread = std::thread(&MockMarketGateway::run, this);
    if (m_cfg.cpu_core.has_value())
    {
        quant::pin_thread_to_core(m_thread, *m_cfg.cpu_core);
    }
}

void MockMarketGateway::stop()
{
    m_stop.store(true, std::memory_order_release);
}

void MockMarketGateway::join()
{
    if (m_thread.joinable())
    {
        m_thread.join();
    }
}

void MockMarketGateway::run() noexcept
{
    std::mt19937_64                     rng(m_cfg.seed);
    std::normal_distribution<double>    price_jitter(0.0, 0.2);
    std::uniform_int_distribution<int>  vol(1, 50);

    // Per-symbol mid price walks.
    std::vector<double> mids(m_cfg.symbols.size(), 0.0);
    for (std::size_t i = 0; i < m_cfg.symbols.size(); ++i)
    {
        mids[i] = 100.0 + 10.0 * static_cast<double>(i);
    }

    const double  period_ns = 1.0e9 / m_cfg.ticks_per_second;
    std::uint64_t next_at   = quant::monotonic_ns();
    std::uint32_t seq       = 0;

    while (!m_stop.load(std::memory_order_acquire))
    {
        // Busy-wait for the next emission boundary so that the rate stays
        // close to ticks_per_second even at high frequencies.
        const auto now = quant::monotonic_ns();
        if (now < next_at)
        {
            // Light pause to avoid burning CPU at low rates. Anything below
            // ~10us tries to spin to keep p99 dispersion small.
            const auto sleep_ns = next_at - now;
            if (sleep_ns > 50'000)
            {
                std::this_thread::sleep_for(
                    std::chrono::nanoseconds(static_cast<long long>(sleep_ns) - 20'000));
            }
            continue;
        }
        next_at += static_cast<std::uint64_t>(period_ns);

        for (std::size_t i = 0; i < m_cfg.symbols.size(); ++i)
        {
            mids[i] = std::max(0.01, mids[i] + price_jitter(rng));
            Tick tick;
            const auto& sym = m_cfg.symbols[i];
            const auto  n   = std::min(sym.size(), kSymbolMax - 1);
            std::memcpy(tick.symbol, sym.data(), n);
            tick.symbol[n]     = '\0';
            tick.exchange_ts_ns = quant::wall_ns();
            tick.recv_ts_ns     = quant::monotonic_ns();
            tick.last_price     = mids[i];
            tick.bid_price      = mids[i] - 0.05;
            tick.ask_price      = mids[i] + 0.05;
            tick.bid_volume     = static_cast<std::uint32_t>(vol(rng));
            tick.ask_volume     = static_cast<std::uint32_t>(vol(rng));
            tick.total_volume += tick.bid_volume + tick.ask_volume;
            tick.sequence       = ++seq;
            tick.flags          = 0;

            if (m_sink && m_sink(tick))
            {
                m_published.fetch_add(1, std::memory_order_relaxed);
            }
            else
            {
                m_dropped.fetch_add(1, std::memory_order_relaxed);
            }
        }
    }
}

}  // namespace quant::marketcenter
