#pragma once

#include "iqscope/io/SampleBlock.hpp"

#include <cstdint>
#include <stop_token>
#include <variant>

namespace iqscope::io {

enum class ReadError : std::uint8_t {
    InvalidRange,
    EndOfSource,
    NotYetAvailable,
    Evicted,
    Discontinuity,
    Cancelled,
};

using ReadResult = std::variant<SampleBlock, ReadError>;

// Range reads are all-or-nothing. Empty/reversed ranges are invalid. A request
// extending past a completed source is EndOfSource, not a shortened block.
// A successful block is independent of subsequent source lifetime/eviction.
// Implementations support concurrent snapshot/read calls; callers must retain
// the source itself while a call is in progress.
class IIqDataSource {
  public:
    virtual ~IIqDataSource() = default;
    [[nodiscard]] virtual SourceSnapshot snapshot() const = 0;
    [[nodiscard]] virtual ReadResult acquireSamples(SampleRange range, std::stop_token stop = {}) const = 0;

  protected:
    IIqDataSource() = default;
    IIqDataSource(const IIqDataSource&) = default;
    IIqDataSource& operator=(const IIqDataSource&) = default;
};

} // namespace iqscope::io
