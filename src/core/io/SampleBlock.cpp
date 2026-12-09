#include "iqscope/io/SampleBlock.hpp"

#include <bit>
#include <limits>
#include <stdexcept>
#include <utility>

namespace iqscope::io {
namespace {
static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);

float decodeFloat(const std::byte* bytes) noexcept {
    // Decode little-endian IEEE-754 without alignment or aliasing assumptions.
    const auto bits = std::to_integer<std::uint32_t>(bytes[0]) |
                      (std::to_integer<std::uint32_t>(bytes[1]) << 8U) |
                      (std::to_integer<std::uint32_t>(bytes[2]) << 16U) |
                      (std::to_integer<std::uint32_t>(bytes[3]) << 24U);
    return std::bit_cast<float>(bits);
}
} // namespace

SampleBlock::SampleBlock(SourceId source, SampleRange range, SegmentId segment, std::shared_ptr<const std::byte> bytes,
                         std::size_t byteCount)
    : source_(std::move(source)), range_(range), segment_(segment), bytes_(std::move(bytes)) {
    if (source_.value.empty() || !bytes_ || bytes_.use_count() == 0 || range_.count() == 0 || byteCount % cf32LeSampleBytes != 0 ||
        range_.count() != byteCount / cf32LeSampleBytes ||
        byteCount > static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max())) {
        throw std::invalid_argument("Invalid IQ block range or storage size");
    }
}

IqSample SampleBlock::at(std::uint64_t offsetInBlock) const {
    if (offsetInBlock >= size()) {
        throw std::out_of_range("IQ block sample offset");
    }
    const auto* sample = bytes_.get() + static_cast<std::size_t>(offsetInBlock) * cf32LeSampleBytes;
    return {decodeFloat(sample), decodeFloat(sample + sizeof(float))};
}

} // namespace iqscope::io
