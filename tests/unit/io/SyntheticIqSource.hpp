#pragma once

#include "iqscope/io/IIqDataSource.hpp"

#include <algorithm>
#include <array>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace iqscope::io::test {

// A deliberately small scripted source, not a recorder or ring buffer.
// Absolute indices are large; only three tiny immutable buffers exist.
class SyntheticIqSource final : public IIqDataSource {
  public:
    static constexpr std::uint64_t base = 1ULL << 34U;
    static constexpr std::uint64_t limit = base + 11;

    explicit SyntheticIqSource(std::array<std::optional<double>, 3> centers = {})
        : segments_{{makeSegment({{base}, {base + 4}}, {1}, 1000.0, 0, centers[0]),
                     makeSegment({{base + 6}, {base + 9}}, {2}, 2000.0, std::nullopt, centers[1]),
                     makeSegment({{base + 9}, {limit}}, {3}, 4000.0, std::nullopt, centers[2])}} {}

    // A single atomic publication. End and retention floor never move backwards.
    void publish(SampleRange available, bool completed = false) {
        const std::scoped_lock lock(mutex_);
        if (completed_ || !available.valid() || available.first.value < available_.first.value ||
            available.end.value < available_.end.value || available.end.value > limit) {
            throw std::invalid_argument("Invalid synthetic publication");
        }
        available_ = available;
        completed_ = completed;
        for (auto& segment : segments_) {
            if (segment.metadata.range.end.value <= available_.first.value) {
                segment.bytes.reset();
            }
        }
    }

    [[nodiscard]] SourceSnapshot snapshot() const override {
        const std::scoped_lock lock(mutex_);
        SourceSnapshot result{id_, available_, completed_, {}};
        for (const auto& segment : segments_) {
            if (available_.count() != 0 && segment.metadata.range.first.value < available_.end.value &&
                segment.bytes) {
                auto metadata = segment.metadata;
                // Preserve the original segment origin even after partial eviction.
                metadata.range.end.value = std::min(metadata.range.end.value, available_.end.value);
                result.segments.push_back(metadata);
            }
        }
        return result;
    }

    [[nodiscard]] ReadResult acquireSamples(SampleRange range, std::stop_token stop = {}) const override {
        const std::scoped_lock lock(mutex_);
        if (stop.stop_requested()) {
            return ReadError::Cancelled;
        }
        if (range.count() == 0) {
            return ReadError::InvalidRange;
        }
        if (range.first.value < available_.first.value) {
            return ReadError::Evicted;
        }
        if (range.end.value > available_.end.value) {
            return completed_ ? ReadError::EndOfSource : ReadError::NotYetAvailable;
        }
        return acquireSegment(range);
    }

  private:
    // Four literal samples: (1,-0.5), (-2,4), (0,1), (2,-1).
    using Bytes = std::array<std::byte, 32>;
    struct Segment {
        SignalSegment metadata;
        std::shared_ptr<const Bytes> bytes;
    };

    static Segment makeSegment(SampleRange range, SegmentId id, double rate,
                               std::optional<std::int64_t> start, std::optional<double> center) {
        constexpr std::array<unsigned char, 32> literal{0,   0,  128, 63,  0,  0,  0, 191, 0,   0,  0,
                                                        192, 0,  0,   128, 64, 0,  0, 0,   0,   0,  0,
                                                        128, 63, 0,   0,   0,  64, 0, 0,   128, 191};
        Bytes bytes{};
        for (std::size_t n = 0; n < bytes.size(); ++n) {
            bytes[n] = static_cast<std::byte>(literal[n]);
        }
        return {{id, range, {rate, center}, start}, std::make_shared<const Bytes>(bytes)};
    }

    [[nodiscard]] ReadResult acquireSegment(SampleRange range) const {
        for (const auto& segment : segments_) {
            const auto segmentRange = segment.metadata.range;
            if (range.first.value >= segmentRange.first.value && range.end.value <= segmentRange.end.value &&
                segment.bytes) {
                const auto offset = static_cast<std::size_t>(range.first.value - segmentRange.first.value);
                const auto length = static_cast<std::size_t>(range.count()) * cf32LeSampleBytes;
                const std::byte* const data = segment.bytes->data();
                std::shared_ptr<const std::byte> bytes(segment.bytes, data + offset * cf32LeSampleBytes);
                return SampleBlock(id_, range, segment.metadata.id, std::move(bytes), length);
            }
        }
        return ReadError::Discontinuity;
    }

    const SourceId id_{"synthetic"};
    mutable std::mutex mutex_;
    SampleRange available_{{base}, {base}};
    bool completed_{};
    std::array<Segment, 3> segments_;
};

} // namespace iqscope::io::test
