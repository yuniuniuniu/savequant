// Producer-side latency of quant::AsyncLogger compared with synchronous
// stdio fprintf. spdlog comparisons are intentionally omitted here; that
// is a build-system choice, not a methodology choice. The point is to
// show that the AsyncLogger hot path is dominated by snprintf + a few
// atomics, vs fprintf which performs a write() syscall per call.

#include <unistd.h>

#include <cstdio>
#include <filesystem>
#include <string>

#include <benchmark/benchmark.h>

#include "quant/async_logger.hpp"

namespace {

std::filesystem::path bench_log_path(const std::string& tag)
{
    return std::filesystem::temp_directory_path() /
           ("quant_bench_logger_" + tag + "_" + std::to_string(::getpid()) + ".log");
}

void BM_AsyncLogger_Logf(benchmark::State& state)
{
    quant::AsyncLogger::Config cfg;
    cfg.file_path = bench_log_path("async").string();
    cfg.flush_interval = std::chrono::milliseconds(100);
    quant::AsyncLogger logger(cfg);

    std::uint64_t i = 0;
    for (auto _ : state)
    {
        ++i;
        logger.logf(quant::LogLevel::Info, "tick id=%llu price=%.4f vol=%u",
                    static_cast<unsigned long long>(i), 123.4567, 42u);
    }
    state.SetItemsProcessed(state.iterations());
    logger.flush_blocking();
    std::filesystem::remove(cfg.file_path);
}
BENCHMARK(BM_AsyncLogger_Logf);

void BM_StdioFprintf_Sync(benchmark::State& state)
{
    const auto path = bench_log_path("stdio");
    std::FILE* fp = std::fopen(path.c_str(), "w");
    if (fp == nullptr)
    {
        state.SkipWithError("cannot open file");
        return;
    }
    std::uint64_t i = 0;
    for (auto _ : state)
    {
        ++i;
        std::fprintf(fp, "tick id=%llu price=%.4f vol=%u\n",
                     static_cast<unsigned long long>(i), 123.4567, 42u);
    }
    std::fclose(fp);
    std::filesystem::remove(path);
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_StdioFprintf_Sync);

}  // namespace

BENCHMARK_MAIN();
