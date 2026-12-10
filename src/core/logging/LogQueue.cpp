#include "LogQueue.hpp"

#include <algorithm>
#include <stdexcept>

namespace iqscope::logging {
namespace {

constexpr std::size_t maxQueueCapacity = 16384;

std::size_t checkedCapacity(std::size_t capacity) {
    if (capacity == 0 || capacity > maxQueueCapacity) {
        throw std::invalid_argument("Invalid log queue capacity");
    }
    return capacity;
}

} // namespace

LogRecord makeLogRecord(Category category, Level level, std::string_view message) {
    LogRecord record{std::chrono::system_clock::now(), std::this_thread::get_id(), category, level};
    record.length = std::min(message.size(), record.bytes.size());
    record.truncated = record.length < message.size();
    std::copy_n(message.begin(), record.length, record.bytes.begin());
    return record;
}

LogFilter::LogFilter() {
    for (auto& level : overrides_) {
        level.store(inherit, std::memory_order_relaxed);
    }
}

void LogFilter::setGlobal(Level level) noexcept {
    global_.store(level, std::memory_order_relaxed);
}

void LogFilter::setCategory(Category category, std::optional<Level> level) noexcept {
    const auto index = static_cast<std::size_t>(category);
    if (index < overrides_.size()) {
        overrides_[index].store(level ? static_cast<int>(*level) : inherit, std::memory_order_relaxed);
    }
}

bool LogFilter::enabled(Category category, Level level) const noexcept {
    const auto index = static_cast<std::size_t>(category);
    if (index >= overrides_.size() || level >= Level::Off) {
        return false;
    }
    const auto override = overrides_[index].load(std::memory_order_relaxed);
    const auto threshold = override == inherit ? global_.load(std::memory_order_relaxed)
                                               : static_cast<Level>(override);
    return level >= threshold;
}

LogQueue::LogQueue(std::size_t capacity) : slots_(checkedCapacity(capacity)) {}

EnqueueResult LogQueue::tryPush(Category category, Level level, std::string_view message) {
    if (level >= Level::Off || static_cast<std::size_t>(category) >= categoryCount) {
        return EnqueueResult::Ignored;
    }
    if (level >= Level::Error) {
        return EnqueueResult::Bypass;
    }
    if (stopped()) {
        return EnqueueResult::Stopped;
    }
    std::unique_lock lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock()) {
        return drop(level);
    }
    if (stopped()) {
        return EnqueueResult::Stopped;
    }
    if (fullFor(level)) {
        return drop(level);
    }
    auto& slot = slots_[(head_ + size_) % slots_.size()];
    slot = makeLogRecord(category, level, message);
    if (slot.truncated) {
        truncated_.fetch_add(1, std::memory_order_relaxed);
    }
    ++size_;
    lock.unlock();
    ready_.notify_one();
    return EnqueueResult::Queued;
}

std::optional<LogRecord> LogQueue::popFor(std::chrono::milliseconds timeout) {
    std::unique_lock lock(mutex_);
    ready_.wait_for(lock, timeout, [this] { return size_ != 0 || stopped(); });
    if (size_ == 0) {
        return std::nullopt;
    }
    auto record = slots_[head_];
    head_ = (head_ + 1) % slots_.size();
    --size_;
    return record;
}

void LogQueue::stop() {
    {
        const std::scoped_lock lock(mutex_);
        stopped_.store(true, std::memory_order_relaxed);
        discardedAtStop_.fetch_add(size_, std::memory_order_relaxed);
        size_ = 0;
    }
    ready_.notify_all();
}

bool LogQueue::stopped() const noexcept {
    return stopped_.load(std::memory_order_relaxed);
}

QueueStats LogQueue::stats() const noexcept {
    QueueStats result;
    for (std::size_t i = 0; i < dropped_.size(); ++i) {
        result.dropped[i] = dropped_[i].load(std::memory_order_relaxed);
    }
    result.truncated = truncated_.load(std::memory_order_relaxed);
    result.discardedAtStop = discardedAtStop_.load(std::memory_order_relaxed);
    return result;
}

EnqueueResult LogQueue::drop(Level level) noexcept {
    dropped_[static_cast<std::size_t>(level)].fetch_add(1, std::memory_order_relaxed);
    return EnqueueResult::Dropped;
}

bool LogQueue::fullFor(Level level) const noexcept {
    // Reserve the last quarter for Info/Warn. Even these can be dropped when
    // saturated: bounded memory and non-blocking producers rule out a guarantee.
    const auto reserve = level < Level::Info ? slots_.size() / 4 : 0U;
    return size_ >= slots_.size() - reserve;
}

} // namespace iqscope::logging
