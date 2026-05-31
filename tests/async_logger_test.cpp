#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "quant/async_logger.hpp"

namespace fs = std::filesystem;

namespace {

class AsyncLoggerFixture : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_path = fs::temp_directory_path() /
                 ("quant_logger_" + std::to_string(::getpid()) + "_" +
                  ::testing::UnitTest::GetInstance()->current_test_info()->name() + ".log");
        // Always start fresh.
        std::error_code ec;
        fs::remove(m_path, ec);
    }

    void TearDown() override
    {
        std::error_code ec;
        fs::remove(m_path, ec);
    }

    [[nodiscard]] std::string read_file() const
    {
        std::ifstream     in(m_path);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }

    fs::path m_path;
};

TEST_F(AsyncLoggerFixture, BasicEnqueueAndFlush)
{
    {
        quant::AsyncLogger::Config cfg;
        cfg.file_path      = m_path.string();
        cfg.flush_interval = std::chrono::milliseconds(5);
        cfg.min_level      = quant::LogLevel::Debug;
        quant::AsyncLogger logger(cfg);
        logger.log(quant::LogLevel::Info, "hello world");
        logger.logf(quant::LogLevel::Warn, "value=%d", 42);
        logger.flush_blocking();
        EXPECT_EQ(logger.enqueued_count(), 2u);
        EXPECT_EQ(logger.dropped_count(), 0u);
    }
    const auto text = read_file();
    EXPECT_NE(text.find("hello world"), std::string::npos) << text;
    EXPECT_NE(text.find("value=42"), std::string::npos) << text;
    EXPECT_NE(text.find("[INF]"), std::string::npos) << text;
    EXPECT_NE(text.find("[WRN]"), std::string::npos) << text;
}

TEST_F(AsyncLoggerFixture, RespectsMinLevel)
{
    {
        quant::AsyncLogger::Config cfg;
        cfg.file_path = m_path.string();
        cfg.min_level = quant::LogLevel::Warn;
        quant::AsyncLogger logger(cfg);
        logger.log(quant::LogLevel::Info, "should-be-filtered");
        logger.log(quant::LogLevel::Error, "should-be-kept");
        logger.flush_blocking();
        EXPECT_EQ(logger.enqueued_count(), 1u);
    }
    const auto text = read_file();
    EXPECT_EQ(text.find("should-be-filtered"), std::string::npos) << text;
    EXPECT_NE(text.find("should-be-kept"),     std::string::npos) << text;
}

TEST_F(AsyncLoggerFixture, MultiThreadedProducers)
{
    constexpr std::size_t kProducers      = 4;
    constexpr std::size_t kPerProducer    = 5'000;
    {
        quant::AsyncLogger::Config cfg;
        cfg.file_path      = m_path.string();
        cfg.flush_interval = std::chrono::milliseconds(5);
        quant::AsyncLogger logger(cfg);

        std::vector<std::thread> threads;
        threads.reserve(kProducers);
        for (std::size_t t = 0; t < kProducers; ++t)
        {
            threads.emplace_back([&logger, t]() {
                for (std::size_t i = 0; i < kPerProducer; ++i)
                {
                    logger.logf(quant::LogLevel::Info, "thread=%zu i=%zu", t, i);
                }
            });
        }
        for (auto& th : threads)
        {
            th.join();
        }
        logger.flush_blocking();
        EXPECT_EQ(logger.enqueued_count() + logger.dropped_count(),
                  kProducers * kPerProducer);
    }
    // Spot-check a few markers from each producer thread.
    const auto text = read_file();
    for (std::size_t t = 0; t < kProducers; ++t)
    {
        const std::string needle = "thread=" + std::to_string(t) + " i=0";
        EXPECT_NE(text.find(needle), std::string::npos)
            << "missing first record for thread " << t;
    }
}

TEST_F(AsyncLoggerFixture, DropsWhenSpammingFasterThanBackend)
{
    quant::AsyncLogger::Config cfg;
    cfg.file_path      = m_path.string();
    cfg.flush_interval = std::chrono::milliseconds(1000);
    quant::AsyncLogger logger(cfg);

    // Spam well past the queue depth (16384).
    constexpr std::size_t kSpam = 200'000;
    for (std::size_t i = 0; i < kSpam; ++i)
    {
        logger.logf(quant::LogLevel::Info, "burst i=%zu", i);
    }

    // The drop counter should be non-zero on a single-thread spam loop.
    EXPECT_GT(logger.dropped_count(), 0u);
    EXPECT_LE(logger.enqueued_count() + logger.dropped_count(), kSpam);
}

}  // namespace
