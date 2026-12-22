#pragma once

#include "iqscope/io/IIqDataSource.hpp"

#include <chrono>
#include <functional>
#include <memory>

namespace iqscope::io {

// Replay an immutable single-segment source with a clock-driven published range.
// The backing source is exclusively owned and has a dedicated SourceId.
// A supplied clock must be monotonic and safe to call concurrently.
class PacedIqSource final : public IIqDataSource {
  public:
    using Clock = std::chrono::steady_clock;
    using Now = std::function<Clock::time_point()>;

    struct Timing {
        std::chrono::nanoseconds publicationPeriod;
        std::chrono::nanoseconds history;
    };
    PacedIqSource(std::unique_ptr<const IIqDataSource> source, Timing timing, Now now = Clock::now);

    [[nodiscard]] SourceSnapshot snapshot() const override;
    [[nodiscard]] ReadResult acquireSamples(SampleRange range, std::stop_token stop = {}) const override;

  private:
    [[nodiscard]] std::uint64_t samplesFor(std::chrono::nanoseconds duration) const noexcept;
    [[nodiscard]] SampleRange publishedRange() const;

    std::unique_ptr<const IIqDataSource> source_;
    SourceSnapshot original_;
    std::chrono::nanoseconds publicationPeriod_;
    Now now_;
    Clock::time_point start_;
    std::uint64_t historySamples_;
};

} // namespace iqscope::io
