#include "quant/async_logger.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <stdexcept>
#include <system_error>
#include <thread>

#include "quant/mpmc_queue.hpp"

namespace quant {

namespace {

constexpr std::size_t kQueueDepth = 1u << 14;  // 16384 records, ~4 MB

[[nodiscard]] std::uint64_t monotonic_ns() noexcept
{
    struct ::timespec ts {};
    ::clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ull +
           static_cast<std::uint64_t>(ts.tv_nsec);
}

[[nodiscard]] std::uint64_t native_thread_id() noexcept
{
    static thread_local std::uint64_t cached =
        std::hash<std::thread::id>{}(std::this_thread::get_id());
    return cached;
}

void format_timestamp_iso(std::uint64_t ns_since_boot, char* out, std::size_t out_size) noexcept
{
    // We log a wall-clock timestamp captured at message time. To keep the
    // hot path lean we recompute the wall clock once per call here in the
    // backend thread (not the producer).
    using namespace std::chrono;
    const auto wall = system_clock::now();
    const auto secs = duration_cast<seconds>(wall.time_since_epoch());
    const auto micros =
        duration_cast<microseconds>(wall.time_since_epoch() - secs).count();
    std::time_t        t  = static_cast<std::time_t>(secs.count());
    struct ::tm        tm {};
    ::localtime_r(&t, &tm);
    std::snprintf(out, out_size, "%04d-%02d-%02d %02d:%02d:%02d.%06lld",
                  tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min,
                  tm.tm_sec, static_cast<long long>(micros));
    (void) ns_since_boot;  // hot-path captured this; we only use wall clock
}

}  // namespace

struct AsyncLogger::Impl
{
    using Queue = MPMCQueue<LogRecord, kQueueDepth>;

    explicit Impl(const Config& cfg)
        : config(cfg),
          file(std::fopen(cfg.file_path.c_str(), "ae")),
          queue(std::make_unique<Queue>())
    {
        if (file == nullptr)
        {
            throw std::system_error(errno, std::generic_category(),
                                    "AsyncLogger: cannot open " + cfg.file_path);
        }
        // 64 KB user-space buffer to amortize libc fwrite overhead.
        static constexpr std::size_t kStdioBufBytes = 64 * 1024;
        std::setvbuf(file, nullptr, _IOFBF, kStdioBufBytes);
        worker = std::thread(&Impl::run, this);
    }

    ~Impl()
    {
        stop.store(true, std::memory_order_release);
        if (worker.joinable())
        {
            worker.join();
        }
        if (file != nullptr)
        {
            std::fflush(file);
            std::fclose(file);
        }
    }

    void run() noexcept
    {
        char         line[512];
        char         ts[40];
        LogRecord    rec;
        const auto   flush_every = config.flush_interval;
        auto         last_flush  = std::chrono::steady_clock::now();
        std::size_t  pending     = 0;
        while (!stop.load(std::memory_order_acquire) || queue->size_approx() > 0)
        {
            bool work = false;
            while (queue->try_pop(rec))
            {
                work = true;
                format_timestamp_iso(rec.timestamp_ns, ts, sizeof(ts));
                const int n = std::snprintf(
                    line, sizeof(line), "%s [%s] [%llu] %.*s\n", ts,
                    quant::to_cstr(rec.level),
                    static_cast<unsigned long long>(rec.thread_id),
                    static_cast<int>(rec.message_len), rec.message);
                if (n > 0)
                {
                    std::fwrite(line, 1, static_cast<std::size_t>(n), file);
                    ++pending;
                }
                drained.fetch_add(1, std::memory_order_release);
            }
            const auto now = std::chrono::steady_clock::now();
            if (pending > 0 && (now - last_flush) >= flush_every)
            {
                std::fflush(file);
                pending    = 0;
                last_flush = now;
            }
            if (!work)
            {
                std::this_thread::sleep_for(std::chrono::microseconds(50));
            }
        }
        std::fflush(file);
    }

    Config                          config;
    std::FILE*                      file{nullptr};
    std::unique_ptr<Queue>          queue;
    std::thread                     worker;
    std::atomic<bool>               stop{false};
    std::atomic<std::uint64_t>      drained{0};
};

AsyncLogger::AsyncLogger(Config cfg)
    : m_impl(std::make_unique<Impl>(cfg)), m_min_level(cfg.min_level)
{
}

AsyncLogger::~AsyncLogger() = default;

bool AsyncLogger::log(LogLevel level, std::string_view message) noexcept
{
    if (level < m_min_level.load(std::memory_order_relaxed))
    {
        return true;
    }
    LogRecord rec;
    rec.timestamp_ns = monotonic_ns();
    rec.thread_id    = native_thread_id();
    rec.level        = level;
    rec.reserved     = 0;
    const auto bytes = message.size() < kMaxMessageBytes ? message.size() : kMaxMessageBytes;
    rec.message_len  = static_cast<std::uint16_t>(bytes);
    if (bytes > 0)
    {
        std::memcpy(rec.message, message.data(), bytes);
    }
    if (m_impl->queue->try_push(rec))
    {
        m_enqueued.fetch_add(1, std::memory_order_relaxed);
        return true;
    }
    m_dropped.fetch_add(1, std::memory_order_relaxed);
    return false;
}

bool AsyncLogger::logf(LogLevel level, const char* fmt, ...) noexcept
{
    if (level < m_min_level.load(std::memory_order_relaxed))
    {
        return true;
    }
    LogRecord rec;
    rec.timestamp_ns = monotonic_ns();
    rec.thread_id    = native_thread_id();
    rec.level        = level;
    rec.reserved     = 0;

    std::va_list ap;
    va_start(ap, fmt);
    const int n = std::vsnprintf(rec.message, kMaxMessageBytes, fmt, ap);
    va_end(ap);

    if (n < 0)
    {
        rec.message_len = 0;
    }
    else if (static_cast<std::size_t>(n) >= kMaxMessageBytes)
    {
        rec.message_len = static_cast<std::uint16_t>(kMaxMessageBytes);
    }
    else
    {
        rec.message_len = static_cast<std::uint16_t>(n);
    }
    if (m_impl->queue->try_push(rec))
    {
        m_enqueued.fetch_add(1, std::memory_order_relaxed);
        return true;
    }
    m_dropped.fetch_add(1, std::memory_order_relaxed);
    return false;
}

void AsyncLogger::flush_blocking()
{
    while (m_impl->drained.load(std::memory_order_acquire) <
           m_enqueued.load(std::memory_order_acquire))
    {
        std::this_thread::sleep_for(std::chrono::microseconds(100));
    }
    std::fflush(m_impl->file);
}

}  // namespace quant
