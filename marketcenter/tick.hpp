// Compact, trivially-copyable market tick used everywhere downstream of
// the gateway. Producers (gateway thread) fill in exchange_ts_ns and
// recv_ts_ns; consumers (handler thread) fill in consume_ts_ns when
// running in latency-instrumentation mode.

#pragma once

#include <cstdint>

namespace quant::marketcenter {

inline constexpr std::size_t kSymbolMax = 16;

struct Tick
{
    char          symbol[kSymbolMax]{};
    std::uint64_t exchange_ts_ns{0};
    std::uint64_t recv_ts_ns{0};
    std::uint64_t consume_ts_ns{0};
    double        last_price{0.0};
    double        bid_price{0.0};
    double        ask_price{0.0};
    std::uint64_t total_volume{0};
    std::uint32_t bid_volume{0};
    std::uint32_t ask_volume{0};
    std::uint32_t sequence{0};
    std::uint32_t flags{0};
};

static_assert(std::is_trivially_copyable_v<Tick>);

}  // namespace quant::marketcenter
