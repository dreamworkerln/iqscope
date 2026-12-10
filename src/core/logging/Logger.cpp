#include "iqscope/logging/Logger.hpp"

#include "LogQueue.hpp"

#include <spdlog/details/log_msg.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_sinks.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <numeric>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace iqscope::logging {
namespace {

using namespace std::chrono_literals;
constexpr auto flushInterval = 1s;
constexpr std::size_t rotationBytes = 10ULL * 1024 * 1024;
constexpr std::size_t rotationArchives = 5;
constexpr auto logPattern = "%Y-%m-%d %H:%M:%S.%e [%l] [%n] [thread %t] %v";
constexpr std::array<std::string_view, categoryCount> categoryNames{
    "app", "io", "fft", "dsp", "cache", "scheduler", "lod", "render", "ui", "settings", "measurement", "demod"};
constexpr std::array<spdlog::level::level_enum, levelCount> sinkLevels{
    spdlog::level::trace, spdlog::level::debug, spdlog::level::info,
    spdlog::level::warn, spdlog::level::err,   spdlog::level::critical};

std::filesystem::path absoluteEnvironmentPath(const char* name) {
    const auto* value = std::getenv(name);
    const std::filesystem::path path = value != nullptr ? value : "";
    return path.is_absolute() ? path : std::filesystem::path{};
}

spdlog::string_view_t sinkView(std::string_view text) {
    return {text.data(), text.size()};
}

// The sink sees producer metadata, not the consumer's timestamp/thread.
spdlog::details::log_msg sinkMessage(const LogRecord& record, std::string_view text) {
    const auto category = categoryNames[static_cast<std::size_t>(record.category)];
    spdlog::details::log_msg msg(record.timestamp, {}, sinkView(category),
                                 sinkLevels[static_cast<std::size_t>(record.level)], sinkView(text));
    msg.thread_id = std::hash<std::thread::id>{}(record.thread);
    return msg;
}

bool writeSink(spdlog::sinks::sink& sink, const spdlog::details::log_msg& message, bool flush) noexcept {
    try {
        sink.log(message);
        if (flush) {
            sink.flush();
        }
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

} // namespace

std::filesystem::path defaultLogDirectory() {
    const auto state = absoluteEnvironmentPath("XDG_STATE_HOME");
    if (!state.empty()) {
        return state / "iqscope/logs";
    }
    const auto home = absoluteEnvironmentPath("HOME");
    if (!home.empty()) {
        return home / ".local/state/iqscope/logs";
    }
    return {};
}

class Logger::Impl {
  public:
    explicit Impl(const LogConfig& config) : queue(config.queueCapacity), mirror(config.mirrorToStderr) {
        stderrSink.set_pattern(logPattern);
        openFile(config.directory.empty() ? defaultLogDirectory() : config.directory);
        worker = std::jthread([this] { consume(); });
    }

    ~Impl() {
        queue.stop();
        worker.join();
    }

    void log(Category category, Level level, std::string_view message) {
        if (!filter.enabled(category, level)) {
            return;
        }
        if (queue.tryPush(category, level, message) == EnqueueResult::Bypass) {
            const auto record = makeLogRecord(category, level, message);
            if (record.truncated) {
                emergencyTruncated.fetch_add(1, std::memory_order_relaxed);
            }
            emitRecord(record, true);
        }
    }

    [[nodiscard]] LogStats stats() const noexcept {
        return {queue.stats(), fileFailures.load(std::memory_order_relaxed),
                stderrFailures.load(std::memory_order_relaxed), emergencyTruncated.load(std::memory_order_relaxed),
                fileSink != nullptr};
    }

    LogFilter filter;
    LogQueue queue;

  private:
    void openFile(const std::filesystem::path& directory) {
        try {
            if (directory.empty()) {
                throw std::runtime_error("No log directory");
            }
            std::filesystem::create_directories(directory);
            auto sink = std::make_unique<spdlog::sinks::rotating_file_sink_mt>(
                (directory / "iqscope.log").string(), rotationBytes, rotationArchives);
            sink->set_pattern(logPattern);
            fileSink = std::move(sink);
        } catch (const std::exception&) {
            const auto record = makeLogRecord(Category::App, Level::Error, "Cannot open log file; using stderr");
            fileFailures.fetch_add(1, std::memory_order_relaxed);
            emit(record, record.message(), true);
        }
    }

    void emit(const LogRecord& record, std::string_view text, bool flush) noexcept {
        const auto msg = sinkMessage(record, text);
        const bool written = fileSink && writeSink(*fileSink, msg, flush);
        if (fileSink && !written) {
            fileFailures.fetch_add(1, std::memory_order_relaxed);
        }
        if ((mirror || !written) && !writeSink(stderrSink, msg, flush)) {
            stderrFailures.fetch_add(1, std::memory_order_relaxed);
        }
    }

    void emitRecord(const LogRecord& record, bool flush) noexcept {
        constexpr std::string_view suffix = " [truncated]";
        if (!record.truncated) {
            emit(record, record.message(), flush);
            return;
        }
        std::array<char, maxLogMessageBytes + suffix.size()> text{};
        auto end = std::copy(record.message().begin(), record.message().end(), text.begin());
        std::copy(suffix.begin(), suffix.end(), end);
        emit(record, {text.data(), record.length + suffix.size()}, flush);
    }

    void flushFile() noexcept {
        if (!fileSink) {
            return;
        }
        try {
            fileSink->flush();
        } catch (const std::exception&) {
            fileFailures.fetch_add(1, std::memory_order_relaxed);
            const auto record = makeLogRecord(Category::App, Level::Error, "Log file flush failed");
            if (!writeSink(stderrSink, sinkMessage(record, record.message()), true)) {
                stderrFailures.fetch_add(1, std::memory_order_relaxed);
            }
        }
    }

    void reportLosses(const QueueStats& stats) {
        const auto drops = std::accumulate(stats.dropped.begin(), stats.dropped.end(), std::uint64_t{});
        std::array<char, 256> text{};
        const auto length = std::snprintf(text.data(), text.size(),
                                          "logging totals: dropped=%llu, truncated=%llu, discarded at stop=%llu",
                                          static_cast<unsigned long long>(drops),
                                          static_cast<unsigned long long>(stats.truncated),
                                          static_cast<unsigned long long>(stats.discardedAtStop));
        if (length > 0) {
            const auto record = makeLogRecord(Category::App, Level::Warn, text.data());
            emitRecord(record, false);
        }
    }

    void reportAndFlush(QueueStats& previous) {
        const auto current = queue.stats();
        if (current != previous) {
            reportLosses(current);
            previous = current;
        }
        flushFile();
    }

    void consume() {
        QueueStats previous;
        auto nextFlush = std::chrono::steady_clock::now() + flushInterval;
        while (!queue.stopped()) {
            const auto record = queue.popFor(100ms);
            if (record.has_value()) {
                emitRecord(*record, false);
            }
            if (std::chrono::steady_clock::now() >= nextFlush) {
                reportAndFlush(previous);
                nextFlush = std::chrono::steady_clock::now() + flushInterval;
            }
        }
        reportAndFlush(previous);
    }

    const bool mirror;
    std::atomic<std::uint64_t> fileFailures{};
    std::atomic<std::uint64_t> stderrFailures{};
    std::atomic<std::uint64_t> emergencyTruncated{};
    std::unique_ptr<spdlog::sinks::rotating_file_sink_mt> fileSink;
    spdlog::sinks::stderr_sink_mt stderrSink;
    std::jthread worker;
};

Logger::Logger(const LogConfig& config) : impl_(std::make_unique<Impl>(config)) {}
Logger::~Logger() = default;

void Logger::setGlobal(Level level) noexcept {
    impl_->filter.setGlobal(level);
}

void Logger::setCategory(Category category, std::optional<Level> level) noexcept {
    impl_->filter.setCategory(category, level);
}

bool Logger::enabled(Category category, Level level) const noexcept {
    return impl_->filter.enabled(category, level);
}

void Logger::log(Category category, Level level, std::string_view message) {
    impl_->log(category, level, message);
}

LogStats Logger::stats() const noexcept {
    return impl_->stats();
}

void Logger::requestStop() {
    impl_->queue.stop();
}

} // namespace iqscope::logging
