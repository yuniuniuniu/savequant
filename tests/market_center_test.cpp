#include <chrono>
#include <filesystem>
#include <thread>

#include <gtest/gtest.h>

#include "marketcenter/market_center.hpp"
#include "marketcenter/mock_market_gateway.hpp"

namespace fs = std::filesystem;

namespace {

class MarketCenterFixture : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_log = fs::temp_directory_path() /
                ("quant_mc_" + std::to_string(::getpid()) + "_" +
                 ::testing::UnitTest::GetInstance()->current_test_info()->name() + ".log");
        std::error_code ec;
        fs::remove(m_log, ec);
    }
    void TearDown() override
    {
        std::error_code ec;
        fs::remove(m_log, ec);
    }

    fs::path m_log;
};

TEST_F(MarketCenterFixture, MockGatewayDeliversTicksToHandler)
{
    using namespace quant::marketcenter;

    MockMarketGateway::Config gcfg;
    gcfg.symbols          = {"DEMO"};
    gcfg.ticks_per_second = 10'000;

    MarketCenter::Config cfg;
    cfg.gateway        = std::make_unique<MockMarketGateway>(std::move(gcfg));
    cfg.log_path       = m_log.string();
    cfg.report_interval = std::chrono::milliseconds(50);
    cfg.latency_mode   = true;

    MarketCenter mc(std::move(cfg));
    mc.run_for(std::chrono::seconds(1));

    // We asked for 10k tps over 1s -> expect at least a few thousand to
    // make it through; the upper end depends on host scheduling.
    EXPECT_GE(mc.consumed_count(), 2'000u);
    EXPECT_LE(mc.consumed_count(), 30'000u);
}

}  // namespace
