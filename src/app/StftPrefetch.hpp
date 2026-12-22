#pragma once

#include "StftTilePipeline.hpp"
#include "ViewerViewport.hpp"

#include <cstdint>
#include <vector>

namespace iqscope::app {

// Empty if there is no visible interval or no time axis to render.
[[nodiscard]] std::optional<std::uint8_t> chooseStftLod(std::uint64_t visibleFrames, std::size_t timePixels,
                                                        std::optional<std::uint8_t> previous = {}) noexcept;

enum class StftPan : std::uint8_t { Still, Forward, Backward };

struct StftPrefetchViewport {
    io::SegmentId segment;
    std::uint64_t revision;
    fft::StftTileSettings settings;
    std::uint64_t firstVisibleTile;
    std::uint64_t endVisibleTile;
    StftPan direction = StftPan::Still;
    std::optional<TileInterval> corridor = {};
};

struct StftPrefetchSnapshot {
    std::size_t active{};
    std::size_t pendingEvaluation{};
    std::uint64_t submitted{};
    std::uint64_t completed{};
    std::uint64_t used{};
    std::uint64_t evictedUnused{};
    std::uint64_t cancelled{};
    std::uint64_t dropped{};
    bool paused{};
};

// Use one coordinator per shared viewport. Call from its owning thread.
class StftPrefetch {
  public:
    static constexpr std::size_t defaultDepth = 2;
    static constexpr std::size_t maxDepth = 64;

    StftPrefetch(StftTilePipeline& pipeline, const resources::ResourceBudget& budget);

    std::vector<fft::StftTilePlan> update(std::uint64_t group,
                                          const std::shared_ptr<const io::IIqDataSource>& source,
                                          const StftPrefetchViewport& view,
                                          std::size_t depth = defaultDepth);
    // Call after visible demand acquires its tile. Pending interests remain independent.
    void markUsed(const fft::StftTilePlan& plan);
    void clear();
    [[nodiscard]] StftPrefetchSnapshot snapshot();

  private:
    struct Pending {
        fft::StftTilePlan plan;
        StftRequestHandle handle;
        bool used{};
    };

    void refresh();
    StftTilePipeline& pipeline_;
    const resources::ResourceBudget& budget_;
    StftConsumer consumer_;
    std::vector<Pending> pending_;
    struct Ready {
        fft::StftTilePlan plan;
        cache::CacheEntryObservation observation;
    };
    std::vector<Ready> ready_;
    StftPrefetchSnapshot stats_{};
};

} // namespace iqscope::app
