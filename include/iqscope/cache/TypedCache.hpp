#pragma once

#include "iqscope/cache/CacheLease.hpp"
#include "iqscope/resources/ResourceBudget.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <list>
#include <mutex>
#include <optional>
#include <unordered_map>

namespace iqscope::cache {

enum class CacheEntryState : std::uint8_t { Present, Evicted, Removed };
using CacheEntryObservation = std::shared_ptr<const std::atomic<CacheEntryState>>;

enum class CachePublishResult : std::uint8_t { Published, Duplicate, Stale, Invalid, TooLarge, Deferred };

struct CacheSnapshot {
    std::size_t limitBytes{};
    std::size_t activeBytes{};
    std::size_t activeEntries{};
    std::size_t pinnedBytes{};
    std::size_t pinnedEntries{};
    std::size_t retiredBytes{};
    std::size_t retiredEntries{};
    std::size_t evictableBytes{};
    std::uint64_t retiredBytesReleased{};
    std::uint64_t lookups{};
    std::uint64_t hits{};
    std::uint64_t publications{};
    std::uint64_t duplicates{};
    std::uint64_t evictions{};
    std::uint64_t evictedBytes{};
    std::uint64_t invalidations{};
    std::uint64_t invalidatedBytes{};
};

// The producer reserves the actual payload charge before allocation. Passing
// ownership as one object preserves destruction order even on failed publication.
template <class Value> class CachePayload {
  public:
    CachePayload(resources::MemoryReservation reservation, std::unique_ptr<const Value> value) noexcept
        : reservation_(std::move(reservation)), value_(std::move(value)) {}

    CachePayload(CachePayload&&) noexcept = default;
    CachePayload& operator=(CachePayload&&) = delete;

    [[nodiscard]] explicit operator bool() const noexcept { return value_ && reservation_; }
    [[nodiscard]] const Value* get() const noexcept { return value_.get(); }
    [[nodiscard]] std::size_t reservedBytes() const noexcept { return reservation_.bytes(); }

  private:
    template <class, class, class, class> friend class TypedCache;

    resources::MemoryReservation reservation_;
    std::unique_ptr<const Value> value_;
};

namespace detail {

struct RetiredSnapshot {
    std::size_t bytes{};
    std::size_t entries{};
    std::uint64_t releasedBytes{};
};

class RetiredAccounting {
  public:
    void add(std::size_t bytes) {
        const std::scoped_lock lock(mutex_);
        data_.bytes += bytes;
        ++data_.entries;
    }

    void released(std::size_t bytes) {
        const std::scoped_lock lock(mutex_);
        data_.bytes -= bytes;
        --data_.entries;
        data_.releasedBytes += bytes;
    }

    [[nodiscard]] RetiredSnapshot snapshot() const {
        const std::scoped_lock lock(mutex_);
        return data_;
    }

  private:
    mutable std::mutex mutex_;
    RetiredSnapshot data_;
};

template <class Value> struct CacheItem {
    resources::MemoryReservation reservation;
    std::unique_ptr<const Value> value;
    std::shared_ptr<RetiredAccounting> retired;
    std::shared_ptr<std::atomic<CacheEntryState>> observation;

    void notifyRemoval(CacheEntryState state) const noexcept {
        if (observation) {
            observation->store(state, std::memory_order_relaxed);
        }
    }

    ~CacheItem() {
        if (retired) {
            const auto bytes = reservation.bytes();
            value.reset();
            // The local quota keeps counting the retired value until its memory dies.
            retired->released(bytes);
            reservation.reset();
        }
    }

    void retire(const std::shared_ptr<RetiredAccounting>& accounting) {
        (void)reservation.reclassify(resources::MemoryCategory::Retired);
        retired = accounting;
        retired->add(reservation.bytes());
    }
};

} // namespace detail

// The borrowed budget must outlive the cache facade. Leases and their charges
// can outlive both. Only this cache's index and leases own its active payloads.
template <class Key, class Value, class Hash = std::hash<Key>, class Equal = std::equal_to<Key>>
class TypedCache {
  public:
    explicit TypedCache(resources::ResourceBudget& budget,
                        std::size_t limitBytes = resources::defaultCpuCacheBytes)
        : budget_(budget), limitBytes_(limitBytes) {}

    ~TypedCache() {
        // After the facade stops accepting calls, only existing leases may
        // access the payload. This walk does not hash keys or allocate.
        for (auto& node : entries_) {
            node.item->notifyRemoval(CacheEntryState::Removed);
            if (isPinned(node)) {
                node.item->retire(retired_);
            }
        }
    }

    TypedCache(const TypedCache&) = delete;
    TypedCache& operator=(const TypedCache&) = delete;

    [[nodiscard]] CacheLease<Value> acquire(const Key& key) {
        const std::scoped_lock lock(mutex_);
        ++stats_.lookups;
        const auto found = index_.find(key);
        if (found == index_.end()) {
            return {};
        }
        ++stats_.hits;
        const auto position = found->second;
        entries_.splice(entries_.begin(), entries_, position);
        const auto& item = position->item;
        return CacheLease<Value>(std::shared_ptr<const Value>(item, item->value.get()));
    }

    // Metadata-only observation without a lease, hit accounting or LRU promotion.
    template <class Predicate> [[nodiscard]] bool contains(const Key& key, Predicate matches) const {
        const std::scoped_lock lock(mutex_);
        const auto found = index_.find(key);
        return found != index_.end() && matches(*found->second->item->value);
    }

    // Observes an individual version without retaining the value or changing LRU order.
    template <class Predicate>
    [[nodiscard]] CacheEntryObservation observe(const Key& key, Predicate matches) {
        const std::scoped_lock lock(mutex_);
        const auto found = index_.find(key);
        if (found == index_.end() || !matches(*found->second->item->value)) {
            return {};
        }
        auto& observation = found->second->item->observation;
        if (!observation) {
            observation = std::make_shared<std::atomic<CacheEntryState>>(CacheEntryState::Present);
        }
        return observation;
    }

    // Only Published consumes the producer's payload and original reservation.
    [[nodiscard]] CachePublishResult publish(const Key& key, CachePayload<Value>& payload,
                                             bool allowEviction = true) {
        return publishImpl(key, nullptr, payload, allowEviction);
    }

    // Require the currently published version. Both reservations stay charged
    // while prior leases are alive. Competing replacements cannot overwrite it.
    [[nodiscard]] CachePublishResult replace(const Key& key, const CacheLease<Value>& expected,
                                             CachePayload<Value>& payload, bool allowEviction = true) {
        return publishImpl(key, &expected, payload, allowEviction);
    }

    [[nodiscard]] bool invalidate(const Key& key) {
        Nodes removed;
        const std::scoped_lock lock(mutex_);
        const auto found = index_.find(key);
        if (found == index_.end()) {
            return false;
        }
        const auto position = found->second;
        index_.erase(found);
        retireOrRemove(position, removed);
        return true;
    }

    // The predicate sees only the key. It must not re-enter the cache.
    template <class Predicate> void invalidateIf(Predicate matches) {
        Nodes removed;
        const std::scoped_lock lock(mutex_);
        for (auto item = index_.begin(); item != index_.end();) {
            if (matches(item->first)) {
                const auto position = item->second;
                item = index_.erase(item);
                retireOrRemove(position, removed);
            } else {
                ++item;
            }
        }
    }

    void clear() {
        Nodes removed;
        const std::scoped_lock lock(mutex_);
        index_.clear();
        while (!entries_.empty()) {
            retireOrRemove(entries_.begin(), removed);
        }
    }

    // Pressure eviction can free up to the requested amount (or the next
    // whole entry beyond it) and never waits for a pinned value to unpin.
    [[nodiscard]] std::size_t evictBytes(std::size_t requested) {
        Nodes removed;
        const std::scoped_lock lock(mutex_);
        return evictUnlocked(requested, removed);
    }

    void setLimit(std::size_t limitBytes) {
        Nodes removed;
        const std::scoped_lock lock(mutex_);
        limitBytes_ = limitBytes;
        const auto retired = retired_->snapshot().bytes;
        const auto allowed = limitBytes_ - std::min(limitBytes_, retired);
        (void)evictUnlocked(activeBytes_ - std::min(activeBytes_, allowed), removed);
    }

    [[nodiscard]] CacheSnapshot snapshot() const {
        const std::scoped_lock lock(mutex_);
        auto result = stats_;
        result.limitBytes = limitBytes_;
        result.activeBytes = activeBytes_;
        result.activeEntries = entries_.size();
        const auto retired = retired_->snapshot();
        result.retiredBytes = retired.bytes;
        result.retiredEntries = retired.entries;
        result.retiredBytesReleased = retired.releasedBytes;
        for (const auto& node : entries_) {
            if (isPinned(node)) {
                result.pinnedBytes += node.item->reservation.bytes();
                ++result.pinnedEntries;
            }
        }
        result.evictableBytes = activeBytes_ - result.pinnedBytes;
        return result;
    }

  private:
    struct Node {
        Key key;
        std::shared_ptr<detail::CacheItem<Value>> item;
    };
    using Nodes = std::list<Node>;
    using Position = typename Nodes::iterator;

    // Acquiring the first lease and detaching an entry both take mutex_.
    // Once only the cache owns a value, a concurrent lease copy cannot pin it.
    [[nodiscard]] static bool isPinned(const Node& node) noexcept { return node.item.use_count() > 1; }

    [[nodiscard]] bool canEvict(std::size_t bytes) const {
        for (auto node = entries_.rbegin(); bytes != 0 && node != entries_.rend(); ++node) {
            if (!isPinned(*node)) {
                bytes -= std::min(bytes, node->item->reservation.bytes());
            }
        }
        return bytes == 0;
    }

    [[nodiscard]] std::size_t evictUnlocked(std::size_t requested, Nodes& removed) {
        std::size_t freed = 0;
        auto next = entries_.end();
        while (next != entries_.begin() && freed < requested) {
            const auto candidate = std::prev(next);
            if (isPinned(*candidate)) {
                next = candidate;
                continue;
            }
            const auto bytes = candidate->item->reservation.bytes();
            candidate->item->notifyRemoval(CacheEntryState::Evicted);
            index_.erase(candidate->key);
            removed.splice(removed.end(), entries_, candidate);
            activeBytes_ -= bytes;
            freed += bytes;
            ++stats_.evictions;
            stats_.evictedBytes += bytes;
        }
        return freed;
    }

    void retireOrRemove(Position position, Nodes& removed) {
        const auto bytes = position->item->reservation.bytes();
        position->item->notifyRemoval(CacheEntryState::Removed);
        if (isPinned(*position)) {
            position->item->retire(retired_);
        }
        activeBytes_ -= bytes;
        ++stats_.invalidations;
        stats_.invalidatedBytes += bytes;
        removed.splice(removed.end(), entries_, position);
    }

    [[nodiscard]] std::optional<CachePublishResult> evictForPublication(std::size_t bytes, Nodes& removed,
                                                                        bool allowEviction) {
        if (bytes > limitBytes_) {
            return CachePublishResult::TooLarge;
        }
        const auto retired = retired_->snapshot().bytes;
        if (retired > limitBytes_ - bytes) {
            return CachePublishResult::Deferred;
        }
        const auto allowed = limitBytes_ - bytes - retired;
        const auto need = activeBytes_ - std::min(activeBytes_, allowed);
        if ((!allowEviction && need != 0) || !canEvict(need)) {
            return CachePublishResult::Deferred;
        }
        (void)evictUnlocked(need, removed);
        return std::nullopt;
    }

    [[nodiscard]] CachePublishResult publishImpl(const Key& key, const CacheLease<Value>* expected,
                                                 CachePayload<Value>& payload, bool allowEviction) {
        if (!payload || !budget_.owns(payload.reservation_)) {
            return CachePublishResult::Invalid;
        }

        Nodes removed;
        Nodes staging;
        staging.push_back({key, std::make_shared<detail::CacheItem<Value>>()});
        const auto position = staging.begin();
        const std::scoped_lock lock(mutex_);
        const auto found = index_.find(key);
        if (expected == nullptr && found != index_.end()) {
            ++stats_.duplicates;
            return CachePublishResult::Duplicate;
        }
        if (expected != nullptr &&
            (found == index_.end() || found->second->item->value.get() != expected->get())) {
            return CachePublishResult::Stale;
        }
        const auto bytes = payload.reservation_.bytes();
        if (const auto failure = evictForPublication(bytes, removed, allowEviction)) {
            return *failure;
        }
        if (expected == nullptr) {
            index_.try_emplace(position->key, position);
        } else {
            const auto previous = found->second;
            found->second = position;
            retireOrRemove(previous, removed);
        }

        auto& item = *position->item;
        item.reservation = std::move(payload.reservation_);
        item.value = std::move(payload.value_);
        // The budget never calls into the cache. Payload destruction (and
        // releasing reservations from detached entries) happens after unlocking.
        (void)item.reservation.reclassify(resources::MemoryCategory::Cache);
        entries_.splice(entries_.begin(), staging, position);
        activeBytes_ += bytes;
        ++stats_.publications;
        return CachePublishResult::Published;
    }

    resources::ResourceBudget& budget_;
    mutable std::mutex mutex_;
    std::size_t limitBytes_;
    std::size_t activeBytes_{};
    std::shared_ptr<detail::RetiredAccounting> retired_ = std::make_shared<detail::RetiredAccounting>();
    Nodes entries_;
    std::unordered_map<Key, Position, Hash, Equal> index_;
    CacheSnapshot stats_;
};

} // namespace iqscope::cache
