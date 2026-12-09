#pragma once

#include "iqscope/io/IqTypes.hpp"

#include <cstddef>
#include <memory>

namespace iqscope::io {

// An immutable, owning lease of interleaved CF32_LE bytes. No mapped bytes are
// treated as live C++ float/complex objects. Copies share the lease, not samples.
class SampleBlock {
  public:
    // The owning alias must cover byteCount readable, immutable bytes for the
    // entire lifetime of the lease. Construction rejects inconsistent sizes.
    SampleBlock(SourceId source, SampleRange range, SegmentId segment, std::shared_ptr<const std::byte> bytes,
                std::size_t byteCount);
    SampleBlock(const SampleBlock&) = default;
    SampleBlock& operator=(const SampleBlock&) = default;

    [[nodiscard]] const SourceId& source() const noexcept { return source_; }
    [[nodiscard]] SampleRange range() const noexcept { return range_; }
    [[nodiscard]] SegmentId segment() const noexcept { return segment_; }
    [[nodiscard]] std::uint64_t size() const noexcept { return range_.count(); }
    [[nodiscard]] IqSample at(std::uint64_t offsetInBlock) const;

  private:
    SourceId source_;
    SampleRange range_;
    SegmentId segment_;
    std::shared_ptr<const std::byte> bytes_;
};

} // namespace iqscope::io
