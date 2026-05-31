// Abstract interface every market gateway implementation must satisfy.
//
// A gateway owns its receiver thread, decodes wire-format messages from
// some upstream feed, populates a Tick, and pushes it through the
// supplied TickSink. The sink returns false if the downstream queue is
// full; gateways may either drop the tick (preferred for HFT) or apply
// flow-control upstream.

#pragma once

#include <functional>
#include <string_view>

#include "marketcenter/tick.hpp"

namespace quant::marketcenter {

using TickSink = std::function<bool(const Tick&)>;

class IMarketGateway
{
public:
    virtual ~IMarketGateway() = default;

    // Begin pushing ticks into `sink`. Implementations should spawn one
    // dedicated receiver thread internally and return immediately.
    virtual void start(TickSink sink) = 0;

    // Request termination of the receiver thread. Idempotent.
    virtual void stop() = 0;

    // Block until the receiver thread has fully exited.
    virtual void join() = 0;

    // Human-readable name, used in logs and the latency report.
    [[nodiscard]] virtual std::string_view name() const = 0;
};

}  // namespace quant::marketcenter
