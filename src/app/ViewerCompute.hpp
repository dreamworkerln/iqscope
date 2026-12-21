#pragma once

#include "TaskScheduler.hpp"
#include "iqscope/cache/TypedCache.hpp"
#include "iqscope/fft/StftTile.hpp"
#include "iqscope/io/IqWaveform.hpp"

namespace iqscope::app {

struct WaveformTileKey {
    // Assigned on source binding. Includes the identity and revision of that
    // binding even when a replacement source reuses the same external ID.
    std::uint64_t sourceRevision;
    io::SegmentId segment;
    io::SampleFormat format;
    std::uint64_t span;
    std::uint64_t index;
    io::SampleRange range;
    bool operator==(const WaveformTileKey&) const = default;
};

struct WaveformTileKeyHash {
    [[nodiscard]] std::size_t operator()(const WaveformTileKey& key) const noexcept;
};

using WaveformTile = std::vector<io::WaveformPoint>;
using WaveformCache = cache::TypedCache<WaveformTileKey, WaveformTile, WaveformTileKeyHash>;
using WaveformLease = cache::CacheLease<WaveformTile>;

// One owner per Viewer session. Its consumers detach before shutdown begins.
class ViewerCompute {
  public:
    ViewerCompute();
    ~ViewerCompute();

    [[nodiscard]] std::uint64_t nextWaveformRevision() noexcept { return ++waveformRevision_; }
    void beginShutdown();
    [[nodiscard]] bool shutdownComplete() const;

    const SchedulerLimits limits;
    resources::ResourceBudget budget;
    const std::shared_ptr<fft::StftTileCache> stftCache;
    const std::shared_ptr<WaveformCache> waveformCache;
    const std::shared_ptr<TaskScheduler> scheduler;

  private:
    std::uint64_t waveformRevision_{};
    std::future<void> drain_;
};

} // namespace iqscope::app
