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

void encodeFloat(float value, std::byte* output) noexcept {
    const auto bits = std::bit_cast<std::uint32_t>(value);
    for (unsigned i = 0; i < sizeof(float); ++i) {
        output[i] = static_cast<std::byte>((bits >> (8U * i)) & 0xffU);
    }
}

} // namespace

IqSynthesizer::IqSynthesizer(SourceId source, IqSynthesisParameters parameters)
    : source_(std::move(source)), parameters_(std::move(parameters)), sweepSamples_(parameters_.sampleCount) {
    validate(source_, parameters_);
    const auto rate = parameters_.sampleRateHz;
    initialPhase_ =
        std::remainder(static_cast<long double>(parameters_.initialPhaseRadians), radiansPerCycle);
    if (const auto* tone = std::get_if<IqTone>(&parameters_.waveform)) {
        initialCyclesPerSample_ = cyclesPerSample(tone->frequencyHz, rate);
        return;
    }

    const auto& chirp = std::get<IqLinearChirp>(parameters_.waveform);
    const auto repeats = chirp.repeatCount;
    if (repeats == 0 || parameters_.sampleCount % repeats != 0 || parameters_.sampleCount / repeats < 2) {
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
    const SampleRange range{{0}, {parameters_.sampleCount}};
    const RecordingMetadata metadata{parameters_.sampleRateHz, std::nullopt, SampleFormat::Cf32Le};
    return {source_, range, true, {{segment, range, metadata, 0}}};
}

IqSample IqSynthesizer::sampleAt(std::uint64_t index) const noexcept {
    auto n = static_cast<long double>(index);
    long double sweepOffset = 0.0L;
    if (index >= sweepSamples_) {
        const auto sweep = static_cast<long double>(index / sweepSamples_);
        n = static_cast<long double>(index % sweepSamples_);
        sweepOffset = std::remainder(sweep * cyclesPerSweep_, 1.0L);
    }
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
    if (range.end.value > parameters_.sampleCount) {
        return ReadError::EndOfSource;
    }
    if (count > maxBlockSamples) {
        return ReadError::InvalidRange;
    }

    const auto byteCount = static_cast<std::size_t>(count) * cf32LeSampleBytes;
    auto bytes = std::make_unique<std::byte[]>(byteCount);
    for (std::size_t offset = 0; offset < static_cast<std::size_t>(count); ++offset) {
        if (offset % 256 == 0 && stop.stop_requested()) {
            return ReadError::Cancelled;
        }
        const auto sample = sampleAt(range.first.value + offset);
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
