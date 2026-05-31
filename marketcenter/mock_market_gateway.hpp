// Synthetic gateway used for portable demo/CI/benchmark. Generates
// reasonable-looking ticks at a configurable rate so the rest of the
// pipeline can be exercised without real CTP credentials or a colo
// connection.

#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "marketcenter/i_market_gateway.hpp"

namespace quant::marketcenter {

class MockMarketGateway final : public IMarketGateway
{
public:
    struct Config
    {
        std::vector<std::string> symbols{"IF2412"};
        double                   ticks_per_second = 100'000.0;
        std::optional<int>       cpu_core{};
        std::uint64_t            seed = 0x5EEDu;
    };

    explicit MockMarketGateway(Config cfg);
    ~MockMarketGateway() override;

    MockMarketGateway(const MockMarketGateway&)            = delete;
    MockMarketGateway& operator=(const MockMarketGateway&) = delete;

    void                        start(TickSink sink) override;
    void                        stop() override;
    void                        join() override;
    [[nodiscard]] std::string_view name() const override { return "mock"; }

private:
    void run() noexcept;

    Config                       m_cfg;
    TickSink                     m_sink;
    std::thread                  m_thread;
    std::atomic<bool>            m_stop{false};
    std::atomic<std::uint64_t>   m_published{0};
    std::atomic<std::uint64_t>   m_dropped{0};
};

}  // namespace quant::marketcenter
