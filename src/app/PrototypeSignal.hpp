#pragma once

#include "iqscope/io/IqSynthesizer.hpp"

namespace iqscope::app {

inline constexpr int demoSpectrogramFftSize = 1024;
inline constexpr std::uint64_t demoSpectrogramHop = 512;
inline constexpr int demoSpectrogramFrames = 8192;
inline constexpr double demoSampleRate = 192'000;

[[nodiscard]] inline std::shared_ptr<const io::IIqDataSource> makePrototypeSignal(bool tone) {
    io::IqSynthesisParameters settings{
        .sampleCount = demoSpectrogramFftSize + (demoSpectrogramFrames - 1) * demoSpectrogramHop,
        .sampleRateHz = demoSampleRate,
        .amplitude = 0.8F,
        .waveform = io::IqLinearChirp{-15'000, 15'000, 8},
    };
    if (tone) {
        settings.waveform = io::IqTone{6000};
    }
    return std::make_shared<const io::IqSynthesizer>(io::SourceId{tone ? "viewer-tone" : "viewer-chirp"},
                                                     settings);
}

} // namespace iqscope::app
