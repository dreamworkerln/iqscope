#pragma once

#include "iqscope/logging/LogTypes.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string_view>
#include <thread>
#include <vector>

namespace iqscope::logging {

inline constexpr std::size_t levelCount = static_cast<std::size_t>(Level::Off);
inline constexpr std::size_t categoryCount = static_cast<std::size_t>(Category::Demod) + 1;
inline constexpr std::size_t maxLogMessageBytes = 1024;

// Overrides are independent of the global threshold and can be reset at runtime.
class LogFilter {
  public:
    LogFilter();
    void setGlobal(Level level) noexcept;
    void setCategory(Category category, std::optional<Level> level) noexcept;
    [[nodiscard]] bool enabled(Category category, Level level) const noexcept;

  private:
    static constexpr int inherit = -1;
    std::atomic<Level> global_{Level::Info};
    std::array<std::atomic<int>, categoryCount> overrides_{};
};

struct LogRecord {
    std::chrono::system_clock::time_point timestamp;
    std::thread::id thread;
    Category category{};
    Level level{};
    std::array<char, maxLogMessageBytes> bytes{};
    std::size_t length{};
    bool truncated{};

    [[nodiscard]] std::string_view message() const noexcept { return {bytes.data(), length}; }
};

struct QueueStats {
    std::array<std::uint64_t, levelCount> dropped{};
    std::uint64_t truncated{};
    std::uint64_t discardedAtStop{};
};

enum class EnqueueResult : std::uint8_t { Queued, Dropped, Stopped, Bypass, Ignored };

// Single consumer, multiple producers. Storage is allocated once, and the
// producer never waits for a lock, space, the consumer, or a disk operation.
// Error/Critical bypass this queue and must use the separate emergency path.
class LogQueue {
  public:
    explicit LogQueue(std::size_t capacity);
    [[nodiscard]] EnqueueResult tryPush(Category category, Level level, std::string_view message);
    [[nodiscard]] std::optional<LogRecord> popFor(std::chrono::milliseconds timeout);
    void stop();
    [[nodiscard]] bool stopped() const noexcept;
    [[nodiscard]] QueueStats stats() const noexcept;

  private:
    [[nodiscard]] EnqueueResult drop(Level level) noexcept;
    [[nodiscard]] bool fullFor(Level level) const noexcept;

    std::vector<LogRecord> slots_;
    std::mutex mutex_;
    std::condition_variable ready_;
    std::size_t head_{};
    std::size_t size_{};
    std::atomic<bool> stopped_{};
    std::array<std::atomic<std::uint64_t>, levelCount> dropped_{};
    std::atomic<std::uint64_t> truncated_{};
    std::atomic<std::uint64_t> discardedAtStop_{};
};

} // namespace iqscope::logging
