#include "iqscope/io/IqSynthesizer.hpp"

#include <bit>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace iqscope::io {
namespace {

static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);

constexpr SegmentId segment{1};
constexpr auto addressableEnd = std::numeric_limits<std::uint64_t>::max();
constexpr auto radiansPerCycle = 2.0L * std::numbers::pi_v<long double>;

void validate(const SourceId& source, const IqSynthesisParameters& parameters) {
    if (source.value.empty()) {
        throw std::invalid_argument("Synthetic IQ source identity is empty");
    }
    if (parameters.sampleCount == 0 || parameters.sampleCount > IqSynthesizer::maxSampleCount) {
        throw std::invalid_argument("Synthetic IQ sample count is out of range");
    }
    if (!std::isfinite(parameters.sampleRateHz) || parameters.sampleRateHz <= 0.0) {
        throw std::invalid_argument("Synthetic IQ sample rate must be finite and positive");
    }
    if (!std::isfinite(parameters.amplitude) || parameters.amplitude < 0.0F ||
        !std::isfinite(parameters.initialPhaseRadians)) {
        throw std::invalid_argument("Synthetic IQ amplitude or phase is invalid");
    }
}

long double cyclesPerSample(double frequencyHz, double sampleRateHz) {
    const auto normalized = static_cast<long double>(frequencyHz) / static_cast<long double>(sampleRateHz);
    if (!std::isfinite(normalized) || normalized < -0.5L || normalized >= 0.5L) {
        throw std::invalid_argument("Synthetic IQ frequency must be inside the Nyquist interval");
    }
    return normalized;
}

// Reduce as we multiply so distant sweep indices do not swallow fractional cycles.
struct SweepPhase {
    std::uint64_t sweep;
    long double cyclesPerSweep;
};

long double cycleOffset(SweepPhase phase) noexcept {
    auto [sweep, cyclesPerSweep] = phase;
    long double cycles = 0.0L;
    while (sweep != 0) {
        if ((sweep & 1U) != 0) {
            cycles = std::remainder(cycles + cyclesPerSweep, 1.0L);
        }
        sweep >>= 1U;
        cyclesPerSweep = std::remainder(cyclesPerSweep * 2.0L, 1.0L);
    }
    return cycles;
}

void encodeFloat(float value, std::byte* output) noexcept {
    const auto bits = std::bit_cast<std::uint32_t>(value);
    for (unsigned i = 0; i < sizeof(float); ++i) {
        output[i] = static_cast<std::byte>((bits >> (8U * i)) & 0xffU);
    }
}

} // namespace

IqSynthesizer::IqSynthesizer(SourceId source, IqSynthesisParameters parameters)
    : source_(std::move(source)), parameters_(parameters), availableEnd_(parameters_.sampleCount),
      sweepSamples_(parameters_.sampleCount) {
    validate(source_, parameters_);
    const auto rate = parameters_.sampleRateHz;
    initialPhase_ =
        std::remainder(static_cast<long double>(parameters_.initialPhaseRadians), radiansPerCycle);
    if (const auto* tone = std::get_if<IqTone>(&parameters_.waveform)) {
        initialCyclesPerSample_ = cyclesPerSample(tone->frequencyHz, rate);
        return;
    }

    const auto& chirp = std::get<IqLinearChirp>(parameters_.waveform);
    if (chirp.repeatCount < -1 || chirp.repeatCount == 0) {
        throw std::invalid_argument("Linear chirp repeat count must be positive or -1");
    }
    const auto continuous = chirp.repeatCount == -1;
    availableEnd_ = continuous ? addressableEnd : parameters_.sampleCount;
    const auto repeats = continuous ? std::uint64_t{1} : static_cast<std::uint64_t>(chirp.repeatCount);
    if (parameters_.sampleCount % repeats != 0 || parameters_.sampleCount / repeats < 2) {
        throw std::invalid_argument("Linear chirp requires equal sweeps with at least two samples each");
    }
    sweepSamples_ = parameters_.sampleCount / repeats;
    initialCyclesPerSample_ = cyclesPerSample(chirp.startFrequencyHz, rate);
    const auto end = cyclesPerSample(chirp.endFrequencyHz, rate);
    const auto lastIndex = static_cast<long double>(sweepSamples_ - 1);
    quadraticCycles_ = (end - initialCyclesPerSample_) / (2.0L * lastIndex);

    // Integrate over the sweep, then hold the final frequency for the
    // last sample interval before starting the next sweep.
    const auto cyclesToLastSample = lastIndex * (initialCyclesPerSample_ + end) / 2.0L;
    cyclesPerSweep_ = std::remainder(cyclesToLastSample + end, 1.0L);
}

SourceSnapshot IqSynthesizer::snapshot() const {
    const SampleRange range{{0}, {availableEnd_}};
    const RecordingMetadata metadata{parameters_.sampleRateHz, std::nullopt, SampleFormat::Cf32Le};
    return {source_, range, availableEnd_ != addressableEnd, {{segment, range, metadata, 0}}};
}

IqSample IqSynthesizer::sampleAt(SweepPosition position) const noexcept {
    const auto [indexInSweep, sweepOffset] = position;
    const auto n = static_cast<long double>(indexInSweep);
    // Integral of the normalized, linearly swept frequency in sample time.
    const auto cycles = std::remainder(n * std::fma(quadraticCycles_, n, initialCyclesPerSample_), 1.0L);
    const auto phase = initialPhase_ + radiansPerCycle * (sweepOffset + cycles);
    const auto amplitude = static_cast<long double>(parameters_.amplitude);
    return {static_cast<float>(amplitude * std::cos(phase)), static_cast<float>(amplitude * std::sin(phase))};
}

ReadResult IqSynthesizer::acquireSamples(SampleRange range, std::stop_token stop) const {
    if (stop.stop_requested()) {
        return ReadError::Cancelled;
    }
    const auto count = range.count();
    if (count == 0) {
        return ReadError::InvalidRange;
    }
    if (range.end.value > availableEnd_) {
        return ReadError::EndOfSource;
    }
    if (count > maxBlockSamples) {
        return ReadError::InvalidRange;
    }

    const auto byteCount = static_cast<std::size_t>(count) * cf32LeSampleBytes;
    auto bytes = std::make_unique<std::byte[]>(byteCount);
    auto sweep = range.first.value / sweepSamples_;
    auto indexInSweep = range.first.value % sweepSamples_;
    auto sweepOffset = cycleOffset({sweep, cyclesPerSweep_});
    for (std::size_t offset = 0; offset < static_cast<std::size_t>(count); ++offset) {
        if (offset % 256 == 0 && stop.stop_requested()) {
            return ReadError::Cancelled;
        }
        if (indexInSweep == sweepSamples_) {
            indexInSweep = 0;
            sweepOffset = cycleOffset({++sweep, cyclesPerSweep_});
        }
        const auto sample = sampleAt({indexInSweep++, sweepOffset});
        auto* output = bytes.get() + offset * cf32LeSampleBytes;
        encodeFloat(sample.i, output);
        encodeFloat(sample.q, output + sizeof(float));
    }
    if (stop.stop_requested()) {
        return ReadError::Cancelled;
    }

    std::shared_ptr<std::byte[]> owner(std::move(bytes));
    std::shared_ptr<const std::byte> lease(owner, owner.get());
    return SampleBlock(source_, range, segment, std::move(lease), byteCount);
}

} // namespace iqscope::io
