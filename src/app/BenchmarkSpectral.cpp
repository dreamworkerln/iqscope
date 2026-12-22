#include "BenchmarkRunner.hpp"

#include "iqscope/fft/StftEngine.hpp"
#include "iqscope/io/IqSynthesizer.hpp"

#include <chrono>
#include <stdexcept>

namespace iqscope::app {
namespace {

using Clock = std::chrono::steady_clock;
using fft::FftContext;
using fft::FftPlanManager;
using io::IqSynthesizer;

constexpr std::size_t fftBuffers(std::size_t size) { return 2 * size * sizeof(std::complex<float>); }

qint64 elapsedNs(Clock::time_point started) {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - started).count();
}

bool fillFftInput(FftContext& context, const std::stop_token& stop) {
    const auto size = context.size();
    const IqSynthesizer tone({"benchmark-tone"}, {.sampleCount = size,
                                                  .sampleRateHz = quickSampleRateHz,
                                                  .amplitude = quickSignalAmplitude,
                                                  .waveform = io::IqTone{quickFftToneHz}});
    const auto read = tone.acquireSamples({{0}, {size}}, stop);
    if (const auto* block = std::get_if<io::SampleBlock>(&read)) {
        auto input = context.input();
        for (std::size_t n = 0; n < size; ++n) {
            const auto sample = block->at(n);
            input[n] = {sample.i, sample.q};
        }
        return true;
    }
    if (stop.stop_requested()) {
        return false;
    }
    throw std::runtime_error("Cannot prepare the FFT benchmark tone.");
}

BenchmarkBatch measureFftBatch(FftContext& context, int limit, const std::stop_token& stop) {
    const auto started = Clock::now();
    int completed = 0;
    for (; completed < limit && !stop.stop_requested(); ++completed) {
        (void)context.execute();
    }
    return {completed, elapsedNs(started)};
}

void measureFft(BenchmarkSpectralCase& result, const std::stop_token& stop,
                const BenchmarkProgress& progress) {
    const auto size = static_cast<std::size_t>(result.fftSize);
    FftPlanManager manager;
    FftContext context(manager, size, fftBuffers(size));
    if (!fillFftInput(context, stop)) {
        return;
    }
    (void)measureFftBatch(context, quickFftWarmup, stop);

    for (int batch = 0; batch < quickSpectralBatches && !stop.stop_requested(); ++batch) {
        result.measurements.add(measureFftBatch(context, quickFftsPerBatch, stop));
        progress(static_cast<int>(result.measurements.operations * 100 /
                                  (static_cast<qint64>(quickSpectralBatches) * quickFftsPerBatch)));
    }
}

BenchmarkBatch measureStftBlock(const IqSynthesizer& source, const fft::StftRequest& request,
                                FftContext& context, const fft::Window& window, const std::stop_token& stop) {
    const auto started = Clock::now();
    const auto output = fft::StftEngine::compute(source, request, context, window, stop);
    const auto duration = elapsedNs(started);
    if (const auto* block = std::get_if<fft::StftBlock>(&output)) {
        return {static_cast<qint64>(block->metadata().frames.count()), duration};
    }
    if (std::get<io::ReadError>(output) == io::ReadError::Cancelled) {
        return {};
    }
    throw std::runtime_error("STFT benchmark computation failed.");
}

void measureStft(BenchmarkSpectralCase& result, const std::stop_token& stop,
                 const BenchmarkProgress& progress) {
    constexpr auto size = static_cast<std::size_t>(quickStftFftSize);
    constexpr auto payloadBytes = size * quickStftFramesPerBlock * sizeof(float);
    const IqSynthesizer chirp({"benchmark-chirp"},
                              {.sampleCount = quickStftSamples,
                               .sampleRateHz = quickSampleRateHz,
                               .amplitude = quickSignalAmplitude,
                               .waveform = io::IqLinearChirp{quickStftStartHz, quickStftEndHz}});
    const auto snapshot = chirp.snapshot();
    const fft::StftRequest request{snapshot.id,
                                   snapshot.segments.front(),
                                   quickStftHop,
                                   {0, quickStftFramesPerBlock},
                                   fft::SpectrumQuantity::TonePower,
                                   payloadBytes};
    FftPlanManager manager;
    FftContext context(manager, size, fftBuffers(size));
    const fft::Window window(fft::WindowType::Hann, size, size * sizeof(float));
    for (int i = 0; i < quickStftWarmup && !stop.stop_requested(); ++i) {
        (void)measureStftBlock(chirp, request, context, window, stop);
    }
    for (int batch = 0; batch < quickSpectralBatches && !stop.stop_requested(); ++batch) {
        result.measurements.add(measureStftBlock(chirp, request, context, window, stop));
        progress(static_cast<int>(result.measurements.operations * 100 /
                                  (static_cast<qint64>(quickSpectralBatches) * quickStftFramesPerBlock)));
    }
}

} // namespace

void measureQuickSpectral(QList<BenchmarkSpectralCase>& cases, const std::stop_token& stop,
                          const BenchmarkProgress& progress) {
    for (qsizetype i = 0; i < cases.size() && !stop.stop_requested(); ++i) {
        auto& current = cases[i];
        current.measurements.batches.reserve(quickSpectralBatches);
        const auto caseProgress = [&](int percent) {
            progress(static_cast<int>((i * 100 + percent) / cases.size()));
        };
        if (current.operation == SpectralOperation::Fft) {
            measureFft(current, stop, caseProgress);
        } else {
            measureStft(current, stop, caseProgress);
        }
    }
}

} // namespace iqscope::app
