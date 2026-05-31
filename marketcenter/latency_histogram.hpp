// Lightweight power-of-2 bucket histogram for ns-scale latency
// measurements. Not as precise as HdrHistogram (the bench/ targets use
// HdrHistogram for that), but good enough to print rolling p50/p99/p99.9
// from inside the marketcenter handler without pulling extra deps.

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <iosfwd>

namespace quant::marketcenter {

class LatencyHistogram
{
public:
    static constexpr std::size_t kBuckets = 30;  // up to 2^30 ns ~ 1s

    void record(std::uint64_t ns) noexcept
    {
        ++m_count;
        m_sum += ns;
        if (ns > m_max) m_max = ns;
        if (ns < m_min || m_count == 1) m_min = ns;
        // floor(log2(ns)) bucket. bucket 0 = 0..1 ns, bucket 1 = 1..3, ...
        std::size_t bucket = 0;
        std::uint64_t v = ns;
        while (v > 0 && bucket < kBuckets - 1)
        {
            v >>= 1;
            ++bucket;
        }
        ++m_buckets[bucket];
    }

    [[nodiscard]] std::uint64_t count() const noexcept { return m_count; }
    [[nodiscard]] std::uint64_t min()   const noexcept { return m_min; }
    [[nodiscard]] std::uint64_t max()   const noexcept { return m_max; }
    [[nodiscard]] double        avg()   const noexcept
    {
        return m_count == 0 ? 0.0 : static_cast<double>(m_sum) / static_cast<double>(m_count);
    }

    // Returns the high edge (in ns) of the bucket whose cumulative count
    // first crosses `q` (q in [0,1]).  Resolution is 2x because of the
    // log buckets, but adequate for at-a-glance reporting.
    [[nodiscard]] std::uint64_t quantile(double q) const noexcept
    {
        if (m_count == 0)
        {
            return 0;
        }
        const auto target = static_cast<std::uint64_t>(
            static_cast<double>(m_count) * std::clamp(q, 0.0, 1.0));
        std::uint64_t cum = 0;
        for (std::size_t b = 0; b < kBuckets; ++b)
        {
            cum += m_buckets[b];
            if (cum >= target)
            {
                return b == 0 ? 1ull : (1ull << b);
            }
        }
        return m_max;
    }

    void reset() noexcept
    {
        m_count = 0;
        m_sum   = 0;
        m_min   = 0;
        m_max   = 0;
        m_buckets.fill(0);
    }

private:
    std::uint64_t                       m_count{0};
    std::uint64_t                       m_sum{0};
    std::uint64_t                       m_min{0};
    std::uint64_t                       m_max{0};
    std::array<std::uint64_t, kBuckets> m_buckets{};
};

}  // namespace quant::marketcenter
