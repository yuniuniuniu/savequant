// quant marketcenter executable.
//
// Usage:
//   marketcenter [--gateway mock|ctp]
//                [--rate <ticks/sec>] [--symbols A,B,C]
//                [--gateway-core N] [--handler-core N]
//                [--duration <sec>] [--log-path <path>]
//                [--no-latency-report]
//
// Defaults pick the mock gateway, 100k ticks/sec, IF2412+IC2412, 5s
// duration, latency reporting on.

#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "marketcenter/market_center.hpp"
#include "marketcenter/mock_market_gateway.hpp"

namespace {

std::vector<std::string> split(const std::string& s, char sep = ',')
{
    std::vector<std::string> out;
    std::string              token;
    std::stringstream        ss(s);
    while (std::getline(ss, token, sep))
    {
        if (!token.empty()) out.push_back(token);
    }
    return out;
}

void print_help()
{
    std::cout << R"(
quant marketcenter

Options:
  --gateway <mock|ctp>     gateway implementation (default: mock; ctp requires
                           building with -DQUANT_ENABLE_CTP=ON on Linux)
  --rate <ticks/sec>       mock target tick rate (default: 100000)
  --symbols A,B,C          comma-separated symbols (default: IF2412,IC2412)
  --gateway-core <N>       pin gateway thread to logical core N
  --handler-core <N>       pin handler thread to logical core N
  --duration <sec>         run length in seconds (default: 5)
  --log-path <path>        async logger output path (default: marketcenter.log)
  --no-latency-report      disable per-second p50/p99/p99.9 reporting
  -h, --help               show this help and exit
)";
}

}  // namespace

int main(int argc, char** argv)
{
    using namespace quant::marketcenter;

    std::string              gateway_kind = "mock";
    double                   rate         = 100'000.0;
    std::vector<std::string> symbols      = {"IF2412", "IC2412"};
    std::optional<int>       gateway_core, handler_core;
    int                      duration_sec = 5;
    std::string              log_path     = "marketcenter.log";
    bool                     latency      = true;

    auto parse_int = [](const char* s, int& out) {
        return std::from_chars(s, s + std::strlen(s), out).ec == std::errc{};
    };

    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "-h" || a == "--help") { print_help(); return 0; }
        if (a == "--gateway"  && i + 1 < argc) { gateway_kind = argv[++i]; continue; }
        if (a == "--rate"     && i + 1 < argc) { rate = std::stod(argv[++i]); continue; }
        if (a == "--symbols"  && i + 1 < argc) { symbols = split(argv[++i]); continue; }
        if (a == "--duration" && i + 1 < argc) { (void) parse_int(argv[++i], duration_sec); continue; }
        if (a == "--log-path" && i + 1 < argc) { log_path = argv[++i]; continue; }
        if (a == "--gateway-core" && i + 1 < argc)
        {
            int v = 0;
            if (parse_int(argv[++i], v)) gateway_core = v;
            continue;
        }
        if (a == "--handler-core" && i + 1 < argc)
        {
            int v = 0;
            if (parse_int(argv[++i], v)) handler_core = v;
            continue;
        }
        if (a == "--no-latency-report") { latency = false; continue; }
        std::cerr << "unknown argument: " << a << '\n';
        print_help();
        return 2;
    }

    std::unique_ptr<IMarketGateway> gateway;
    if (gateway_kind == "mock")
    {
        MockMarketGateway::Config gcfg;
        gcfg.symbols          = std::move(symbols);
        gcfg.ticks_per_second = rate;
        gcfg.cpu_core         = gateway_core;
        gateway               = std::make_unique<MockMarketGateway>(std::move(gcfg));
    }
    else if (gateway_kind == "ctp")
    {
#ifdef QUANT_ENABLE_CTP
        std::cerr << "CTP gateway is enabled at build time but not yet implemented in this "
                     "demo build.\n";
        return 1;
#else
        std::cerr << "CTP gateway requires -DQUANT_ENABLE_CTP=ON at build time.\n";
        return 1;
#endif
    }
    else
    {
        std::cerr << "unknown gateway: " << gateway_kind << '\n';
        return 2;
    }

    MarketCenter::Config cfg;
    cfg.gateway       = std::move(gateway);
    cfg.gateway_core  = gateway_core;
    cfg.handler_core  = handler_core;
    cfg.log_path      = log_path;
    cfg.latency_mode  = latency;

    MarketCenter mc(std::move(cfg));
    std::cout << "marketcenter running for " << duration_sec << " seconds, log -> "
              << log_path << '\n';
    mc.run_for(std::chrono::seconds(duration_sec));
    std::cout << "consumed=" << mc.consumed_count()
              << " enqueue_failed=" << mc.enqueue_failed_count() << '\n';
    return 0;
}
