#include "iqscope/io/PacedIqSource.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace iqscope::io {

PacedIqSource::PacedIqSource(std::unique_ptr<const IIqDataSource> source, std::chrono::nanoseconds publicationPeriod,
                             std::chrono::nanoseconds history, Now now)
    : source_(std::move(source)), publicationPeriod_(publicationPeriod), now_(std::move(now)) {
    if (!source_ || !now_ || publicationPeriod_ <= std::chrono::nanoseconds::zero() || history < publicationPeriod_) {
        throw std::invalid_argument("Replay requires a source, a clock, and history covering one publication period");
    }
    original_ = source_->snapshot();
    if (original_.id.value.empty() || original_.available.count() == 0 || original_.segments.size() != 1 ||
        original_.segments.front().range != original_.available ||
        !std::isfinite(original_.segments.front().metadata.sampleRateHz) ||
        original_.segments.front().metadata.sampleRateHz <= 0) {
        throw std::invalid_argument("Replay requires an immutable, nonempty single-segment source");
    }
    historySamples_ = samplesFor(history);
    if (historySamples_ == 0) {
        throw std::invalid_argument("Replay history must cover at least one sample");
    }
    start_ = now_();
}

std::uint64_t PacedIqSource::samplesFor(std::chrono::nanoseconds duration) const noexcept {
    const auto samples = static_cast<long double>(duration.count()) *
                         original_.segments.front().metadata.sampleRateHz / 1'000'000'000.0L;
    const auto limit = original_.available.count();
    return samples >= static_cast<long double>(limit) ? limit : static_cast<std::uint64_t>(samples);
}

SampleRange PacedIqSource::publishedRange() const {
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::max(now_() - start_, Clock::duration::zero()));
    const auto boundary = publicationPeriod_ * (elapsed / publicationPeriod_);
    const auto published = samplesFor(boundary);
    const auto retained = std::min(published, historySamples_);
    const auto end = original_.available.first.value + published;
    return {{end - retained}, {end}};
}

SourceSnapshot PacedIqSource::snapshot() const {
    const auto available = publishedRange();
    SourceSnapshot result{original_.id, available, available.end == original_.available.end, {}};
    if (available.count() != 0) {
        auto segment = original_.segments.front();
        segment.range.end = available.end;
        result.segments.push_back(std::move(segment));
    }
    return result;
}

ReadResult PacedIqSource::acquireSamples(SampleRange range, std::stop_token stop) const {
    if (stop.stop_requested()) {
        return ReadError::Cancelled;
    }
    if (range.count() == 0) {
        return ReadError::InvalidRange;
    }
    const auto available = publishedRange();
    if (range.first.value < available.first.value) {
        return ReadError::Evicted;
    }
    if (range.end.value > available.end.value) {
        return available.end == original_.available.end ? ReadError::EndOfSource : ReadError::NotYetAvailable;
    }
    return source_->acquireSamples(range, stop);
}

} // namespace iqscope::io
