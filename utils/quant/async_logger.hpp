// Asynchronous, lock-free logger.
//
// Producer side (any thread) does at most:
//   * one stack vsnprintf call (no allocation),
//   * one timestamp read (clock_gettime CLOCK_MONOTONIC),
//   * one MPMC enqueue (a few atomic ops).
//
// Crucially the producer never opens a file, never calls write(), never
// formats with std::string, never takes a mutex. Compare that to spdlog's
// synchronous loggers (which call write per message) or even spdlog
// async (which still allocates a thread-name string and uses moodycamel
// queues with extra indirection).
//
// Backend (one dedicated thread) drains the queue in batches and writes
// the resulting bytes through a buffered FILE* stream, flushing at most
// every Config::flush_interval.
//
// The logger drops messages when the queue is full to avoid blocking the
// hot path. The dropped count is exposed through dropped_count() so
// trading code can surface it as a health metric.

#pragma once

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <thread>

namespace quant {

enum class LogLevel : std::uint8_t
{
    Trace = 0,
    Debug = 1,
    Info  = 2,
    Warn  = 3,
    Error = 4,
    Crit  = 5,
};

[[nodiscard]] inline constexpr const char* to_cstr(LogLevel level) noexcept
{
    switch (level)
    {
        case LogLevel::Trace: return "TRC";
        case LogLevel::Debug: return "DBG";
        case LogLevel::Info:  return "INF";
        case LogLevel::Warn:  return "WRN";
        case LogLevel::Error: return "ERR";
        case LogLevel::Crit:  return "CRT";
    }
    return "???";
}

class AsyncLogger
{
public:
    static constexpr std::size_t kMaxMessageBytes = 236;

    struct LogRecord
    {
        std::uint64_t timestamp_ns;     // offset 0
        std::uint64_t thread_id;        // offset 8
        LogLevel      level;            // offset 16
        std::uint8_t  reserved;         // offset 17
        std::uint16_t message_len;      // offset 18
        char          message[kMaxMessageBytes];  // offset 20
    };
    static_assert(sizeof(LogRecord) == 256, "LogRecord must fit in one 256B slot");
    static_assert(std::is_trivially_copyable_v<LogRecord>);

    struct Config
    {
        std::string               file_path;
        std::chrono::milliseconds flush_interval{50};
        LogLevel                  min_level{LogLevel::Info};
    };

    explicit AsyncLogger(Config cfg);
    ~AsyncLogger();

    AsyncLogger(const AsyncLogger&)            = delete;
    AsyncLogger& operator=(const AsyncLogger&) = delete;
    AsyncLogger(AsyncLogger&&)                 = delete;
    AsyncLogger& operator=(AsyncLogger&&)      = delete;

    // Pre-formatted log. Returns true on enqueue, false on drop.
    bool log(LogLevel level, std::string_view message) noexcept;

    // Printf-style log. The compiler validates the format string when
    // built with -Wformat=2. Returns true on enqueue.
    bool logf(LogLevel level, const char* fmt, ...) noexcept
#if defined(__GNUC__) || defined(__clang__)
        __attribute__((format(printf, 3, 4)))
#endif
        ;

    void set_min_level(LogLevel level) noexcept
    {
        m_min_level.store(level, std::memory_order_relaxed);
    }

    [[nodiscard]] LogLevel min_level() const noexcept
    {
        return m_min_level.load(std::memory_order_relaxed);
    }

    [[nodiscard]] std::uint64_t enqueued_count() const noexcept
    {
        return m_enqueued.load(std::memory_order_relaxed);
    }

    [[nodiscard]] std::uint64_t dropped_count() const noexcept
    {
        return m_dropped.load(std::memory_order_relaxed);
    }

    // Block until the backend thread has flushed all currently-enqueued
    // records to the underlying file.
    void flush_blocking();

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
    std::atomic<LogLevel> m_min_level;
    std::atomic<std::uint64_t> m_enqueued{0};
    std::atomic<std::uint64_t> m_dropped{0};
};

}  // namespace quant
