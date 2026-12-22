#pragma once

#include "iqscope/io/IIqDataSource.hpp"

namespace iqscope::io {

struct IqTone {
    double frequencyHz{};
};

struct IqLinearChirp {
    double startFrequencyHz{};
    double endFrequencyHz{};
    // Positive: equal sweeps across sampleCount. -1: repeat a
    // sampleCount-long sweep on demand with no configured endpoint.
    std::int64_t repeatCount{1};
};

struct IqSynthesisParameters {
    std::uint64_t sampleCount{};
    double sampleRateHz{};
    float amplitude{1.0F};
    double initialPhaseRadians{};
    std::variant<IqTone, IqLinearChirp> waveform;
};

// Immutable, on-demand source. The caller supplies an identity unique to the
// source/parameter lifetime. Invalid parameters throw std::invalid_argument.
class IqSynthesizer final : public IIqDataSource {
  public:
    static constexpr std::uint64_t maxSampleCount = 1ULL << 32U;
    static constexpr std::uint64_t maxBlockSamples = 65'536;

    IqSynthesizer(SourceId source, IqSynthesisParameters parameters);

    [[nodiscard]] const IqSynthesisParameters& parameters() const noexcept { return parameters_; }
    [[nodiscard]] SourceSnapshot snapshot() const override;

    // Generates only the requested block. A larger read must be split by the caller.
    [[nodiscard]] ReadResult acquireSamples(SampleRange range, std::stop_token stop = {}) const override;

  private:
    struct SweepPosition {
        std::uint64_t index;
        long double offset;
    };
    [[nodiscard]] IqSample sampleAt(SweepPosition position) const noexcept;

    SourceId source_;
    IqSynthesisParameters parameters_;
    std::uint64_t availableEnd_;
    std::uint64_t sweepSamples_;
    long double initialPhase_{};
    long double initialCyclesPerSample_{};
    long double quadraticCycles_{};
    long double cyclesPerSweep_{};
};

} // namespace iqscope::io
