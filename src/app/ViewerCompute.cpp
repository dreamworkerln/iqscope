#include "ViewerCompute.hpp"

#include <QThread>

namespace iqscope::app {

std::size_t WaveformTileKeyHash::operator()(const WaveformTileKey& key) const noexcept {
    std::size_t hash = 0;
    for (const auto value : {key.sourceRevision, key.segment.value, static_cast<std::uint64_t>(key.format),
                             key.span, key.index, key.range.first.value, key.range.end.value}) {
        hash ^= std::hash<std::uint64_t>{}(value) + 0x9e3779b9U + (hash << 6) + (hash >> 2);
    }
    return hash;
}

ViewerCompute::ViewerCompute()
    : limits{.workers = std::clamp(QThread::idealThreadCount(), 1, 4)}, budget(128U * 1024U * 1024U),
      stftCache(std::make_shared<fft::StftTileCache>(budget, 64U * 1024U * 1024U)),
      waveformCache(std::make_shared<WaveformCache>(budget, 4U * 1024U * 1024U)),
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
