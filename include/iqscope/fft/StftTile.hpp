#pragma once

#include "iqscope/cache/TypedCache.hpp"
#include "iqscope/fft/StftEngine.hpp"

namespace iqscope::fft {

struct StftTileSettings {
    std::size_t fftSize;
    std::uint64_t hop;
    WindowType window;
    SpectrumResult::Quantity quantity;
    std::size_t targetBytes = resources::defaultTilePayloadBytes;
    StftLodSettings lod{};
};

struct StftTileKey {
    io::SourceId source;
    io::SegmentId segment;
    std::uint64_t dataRevision;
    std::uint64_t segmentStart;
    double sampleRateHz;
    std::optional<double> centerFrequencyHz;
    std::optional<std::int64_t> relativeStartNs;
    std::size_t fftSize;
    std::uint64_t hop;
    WindowType window;
    SpectrumResult::Quantity quantity;
    std::uint64_t framesPerTile;
    std::uint64_t tileIndex;
    StftLodSettings lod{};

    bool operator==(const StftTileKey&) const = default;
};

struct StftTileKeyHash {
    [[nodiscard]] std::size_t operator()(const StftTileKey& key) const noexcept;
};

class StftTilePlan {
  public:
    [[nodiscard]] const StftTileKey& key() const noexcept { return key_; }
    [[nodiscard]] const StftRequest& request() const noexcept { return request_; }
    [[nodiscard]] std::size_t reservationBytes() const noexcept { return reservationBytes_; }
    [[nodiscard]] std::size_t workspaceBytes() const noexcept { return workspaceBytes_; }

  private:
    friend std::optional<StftTilePlan> planStftTile(const io::SourceSnapshot&, io::SegmentId, std::uint64_t,
                                                    const StftTileSettings&, std::uint64_t);

    struct MemoryCharge {
        std::size_t reservation;
        std::size_t workspace;
    };

    StftTilePlan(StftTileKey key, StftRequest request, MemoryCharge memory)
        : key_(std::move(key)), request_(std::move(request)), reservationBytes_(memory.reservation),
          workspaceBytes_(memory.workspace) {}

    StftTileKey key_;
    StftRequest request_;
    std::size_t reservationBytes_;
    std::size_t workspaceBytes_;
};

// Empty for an unavailable tile. Invalid settings throw invalid_argument.
[[nodiscard]] std::optional<StftTilePlan> planStftTile(const io::SourceSnapshot& source,
                                                       io::SegmentId segmentId, std::uint64_t revision,
                                                       const StftTileSettings& settings,
                                                       std::uint64_t tileIndex);

class StftTileCache {
  public:
    explicit StftTileCache(resources::ResourceBudget& budget,
                           std::size_t limitBytes = resources::defaultCpuCacheBytes)
        : tiles_(budget, limitBytes) {}

    // Register the revision or advance it. Append-only growth keeps the same revision.
    [[nodiscard]] bool advanceRevision(const io::SourceId& source, std::uint64_t revision);
    void removeSource(const io::SourceId& source);

    [[nodiscard]] cache::CacheLease<StftBlock> acquire(const StftTilePlan& plan);
    [[nodiscard]] bool contains(const StftTilePlan& plan) const;
    [[nodiscard]] cache::CacheEntryObservation observe(const StftTilePlan& plan);
    [[nodiscard]] cache::CachePublishResult
    publish(const StftTilePlan& plan, cache::CachePayload<StftBlock>& payload, bool allowEviction = true);

    [[nodiscard]] std::size_t evictBytes(std::size_t bytes) { return tiles_.evictBytes(bytes); }
    [[nodiscard]] cache::CacheSnapshot snapshot() const { return tiles_.snapshot(); }

  private:
    [[nodiscard]] bool hasRevision(const StftTileKey& key) const;

    mutable std::mutex revisionsMutex_;
    std::unordered_map<std::string, std::uint64_t> revisions_;
    cache::TypedCache<StftTileKey, StftBlock, StftTileKeyHash> tiles_;
};

} // namespace iqscope::fft
