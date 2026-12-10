#include "iqscope/coordinates/SampleCoordinates.hpp"

#include <limits>

namespace iqscope::coordinates {

std::optional<ByteOffset> sampleToByteOffset(io::SampleIndex sample) noexcept {
    if (sample.value > std::numeric_limits<std::uint64_t>::max() / io::cf32LeSampleBytes) {
        return std::nullopt;
    }
    return ByteOffset{sample.value * io::cf32LeSampleBytes};
}

std::optional<io::SampleIndex> byteOffsetToSample(ByteOffset offset) noexcept {
    if (offset.value % io::cf32LeSampleBytes != 0) {
        return std::nullopt;
    }
    return io::SampleIndex{offset.value / io::cf32LeSampleBytes};
}

std::optional<SamplePosition> windowCenter(io::SampleRange window, io::SampleRange segment) noexcept {
    if (!window.valid() || window.count() == 0 || !segment.valid() ||
        window.first.value < segment.first.value || window.end.value > segment.end.value) {
        return std::nullopt;
    }
    const auto span = window.count() - 1;
    return SamplePosition{{window.first.value + span / 2}, span % 2 != 0};
}

} // namespace iqscope::coordinates
