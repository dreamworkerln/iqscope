#include "ViewerCompute.hpp"

#include <QThread>

namespace iqscope::app {
namespace {

constexpr std::size_t mib = std::size_t{1} << 20U;

} // namespace

std::size_t WaveformTileKeyHash::operator()(const WaveformTileKey& key) const noexcept {
    std::size_t hash = 0;
    for (const auto value : {key.sourceRevision, key.segment.value, static_cast<std::uint64_t>(key.format),
                             key.span, key.index, key.range.first.value, key.range.end.value}) {
        hash ^= std::hash<std::uint64_t>{}(value) + 0x9e3779b9U + (hash << 6U) + (hash >> 2U);
    }
    return hash;
}

ViewerCompute::ViewerCompute()
    : limits{.workers = std::clamp(QThread::idealThreadCount(), 1, 4)}, budget(256U * mib),
      stftCache(std::make_shared<fft::StftTileCache>(budget, 128U * mib)),
      waveformCache(std::make_shared<WaveformCache>(budget, 8U * mib)),
      scheduler(std::make_shared<TaskScheduler>(
          budget, limits, [waveform = waveformCache, stft = stftCache](std::size_t bytes) {
              const auto freed = waveform->evictBytes(bytes);
              return freed + stft->evictBytes(bytes - std::min(bytes, freed));
          })) {}

ViewerCompute::~ViewerCompute() { scheduler->shutdown(); }

void ViewerCompute::beginShutdown() {
    if (!drain_.valid()) {
        drain_ = std::async(std::launch::async, [scheduler = scheduler] { scheduler->shutdown(); });
    }
}

bool ViewerCompute::shutdownComplete() const {
    return !drain_.valid() || drain_.wait_for(std::chrono::seconds::zero()) == std::future_status::ready;
}

} // namespace iqscope::app
