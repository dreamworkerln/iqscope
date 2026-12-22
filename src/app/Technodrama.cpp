#include "Technodrama.hpp"

#include "PrototypeSignal.hpp"
#include "iqscope/io/RawIqFile.hpp"

#include <QDir>
#include <QFile>
#include <QTemporaryFile>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <iterator>
#include <numbers>
#include <stdexcept>

namespace iqscope::app {
namespace {

constexpr double turn = 2 * std::numbers::pi;
constexpr int sampleRate = static_cast<int>(demoSampleRate);
constexpr int rampSamples = sampleRate / 100;
constexpr int sampleBytes = static_cast<int>(io::cf32LeSampleBytes);

struct Oscillator {
    double cycles;
    double gain;
};

struct Sample {
    double i{};
    double q{};

    void oscillator(Oscillator component) {
        const auto [cycles, gain] = component;
        const auto phase = turn * std::remainder(cycles, 1.0);
        i += gain * std::cos(phase);
        q += gain * std::sin(phase);
    }
};

double fraction(double value) { return value - std::floor(value); }

double pulse(double phase) {
    const auto sine = std::sin(std::numbers::pi * phase);
    return sine * sine;
}

Sample radar(double t) {
    Sample sample;
    const auto ramp = fraction(t * 2.5) / 2.5;
    sample.oscillator({-72'000 * ramp + 165'000 * ramp * ramp, 0.61 * pulse(ramp * 2.5)});
    sample.oscillator({45'000 * t + 180.0 * std::sin(turn * 1.2 * t), 0.20});
    sample.oscillator({-42'000 * t, 0.16 * pulse(fraction(9 * t))});
    return sample;
}

Sample hops(double t) {
    constexpr std::array centers{-63'000, 37'000, -21'000, 60'000, -43'000, 18'000, 69'000, -8'000};
    const auto step = t * 2;
    const auto slot = static_cast<std::size_t>(step) % centers.size();
    const auto local = fraction(step) / 2;
    const auto center = centers[slot];
    Sample sample;
    sample.oscillator({center * local, 0.63});
    sample.oscillator({(center - 4200) * local, 0.18});
    sample.oscillator({(center + 7600) * local, 0.13});
    return sample;
}

Sample telemetry(double t) {
    const auto burst = pulse(fraction(4.3 * t));
    Sample sample;
    sample.oscillator({25 * t + std::sin(turn * 1.5 * t), 0.09 + 0.70 * burst * burst});
    sample.oscillator({-69 * t, 0.15 * burst});
    return sample;
}

Sample crossing(double t) {
    const auto phase = fraction(1.7 * t);
    const auto local = phase / 1.7;
    Sample sample;
    sample.oscillator({-70'000 * local + 119'000 * local * local, 0.44 * pulse(phase)});
    sample.oscillator({72'000 * local - 119'000 * local * local, 0.35 * pulse(phase)});
    sample.oscillator({32'000 * t + 2400 * std::sin(turn * 1.6 * t), 0.16});
    return sample;
}

Sample comb(double t) {
    const auto center = -6500 * std::cos(turn * 0.46 * t);
    // Integrate the common frequency movement so the entire comb drifts together.
    const auto drift = -6500 * std::sin(turn * 0.46 * t) / (turn * 0.46);
    const auto opening = 0.5 + 0.5 * std::sin(turn * 1.05 * t);
    Sample sample;
    for (int tooth = -4; tooth <= 4; ++tooth) {
        const auto taper = 1.0 - 0.14 * std::abs(tooth);
        const auto gain = 0.12 * taper * (0.60 + 0.40 * std::cos(turn * opening * tooth / 4));
        sample.oscillator({drift + (12'000.0 * t) * tooth + 0.11 * tooth * tooth, gain});
    }
    sample.oscillator({66'000 * t + center / 110, 0.10});
    return sample;
}

Sample interference(double t) {
    const auto beat = 0.5 + 0.5 * std::sin(turn * 0.77 * t);
    Sample sample;
    sample.oscillator({38 * t, 0.38});
    sample.oscillator({43.3 * t + 0.3 * std::sin(turn * 1.6 * t), 0.22 + 0.16 * beat});
    sample.oscillator({-13.7 * t, 0.13});
    return sample;
}

Sample finale(double t) {
    Sample sample;
    for (int band = -2; band <= 2; ++band) {
        const auto carrier = 24'000.0 * band;
        const auto rate = 0.7 + 0.18 * band;
        const auto cycles = carrier * t + 13'000 * std::sin(turn * rate * t + 0.8 * band) / (turn * rate);
        sample.oscillator({cycles, 0.10 + 0.075 * pulse(fraction(3.5 * t + 0.19 * band))});
    }
    return sample;
}

struct Scene {
    int start;
    TechnodramaCue cue;
    Sample (*generate)(double);
};

constexpr std::array scenes{
    Scene{0, {"Radar sweep", TechnodramaView::Spectrogram}, radar},
    Scene{5, {"Frequency hops", TechnodramaView::FullSpan}, hops},
    Scene{9, {"Telemetry bursts", TechnodramaView::Waveform}, telemetry},
    Scene{13, {"Crossing sweeps", TechnodramaView::Spectrogram}, crossing},
    Scene{18, {"Moving harmonics", TechnodramaView::FullSpan}, comb},
    Scene{22, {"Interference beats", TechnodramaView::Waveform}, interference},
    Scene{26, {"Finale", TechnodramaView::Spectrogram}, finale},
};

void writeScene(QTemporaryFile& file, const Scene& scene, int seconds) {
    constexpr int blockSamples = 8192;
    std::array<char, static_cast<std::size_t>(blockSamples) * sampleBytes> bytes{};
    const auto total = seconds * sampleRate;
    for (int start = 0; start < total; start += blockSamples) {
        const auto count = std::min(blockSamples, total - start);
        for (int offset = 0; offset < count; ++offset) {
            const auto index = start + offset;
            const auto sample = scene.generate(static_cast<double>(index) / sampleRate);
            const auto gain = std::min({1.0, static_cast<double>(index) / rampSamples,
                                        static_cast<double>(total - 1 - index) / rampSamples});
            auto* pair = bytes.data() + static_cast<std::ptrdiff_t>(offset) * sampleBytes;
            qToLittleEndian(std::bit_cast<quint32>(static_cast<float>(sample.i * gain)), pair);
            qToLittleEndian(std::bit_cast<quint32>(static_cast<float>(sample.q * gain)), pair + sizeof(float));
        }
        const auto size = static_cast<qint64>(count) * sampleBytes;
        if (file.write(bytes.data(), size) != size) {
            throw std::runtime_error(file.errorString().toStdString());
        }
    }
}

} // namespace

TechnodramaCue technodramaCueAt(std::chrono::milliseconds elapsed) {
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(elapsed).count();
    const auto firstLater = std::ranges::upper_bound(scenes, std::max(seconds, std::int64_t{0}), {}, &Scene::start);
    return std::prev(firstLater)->cue;
}

std::unique_ptr<io::IIqDataSource> makeTechnodramaSignal() {
    QTemporaryFile file(QStringLiteral("%1/iqscope-technodrama-XXXXXX.raw").arg(QDir::tempPath()));
    if (!file.open()) {
        throw std::runtime_error(file.errorString().toStdString());
    }
    for (std::size_t i = 0; i < scenes.size(); ++i) {
        const auto end = i + 1 < scenes.size() ? scenes[i + 1].start : static_cast<int>(technodramaDuration.count());
        writeScene(file, scenes[i], end - scenes[i].start);
    }
    if (!file.flush()) {
        throw std::runtime_error(file.errorString().toStdString());
    }
    // RawIqFile leases the read-only mapping. The temporary file can then be unlinked.
    return io::openRawIqFile(QFile::encodeName(file.fileName()).constData(), {"technodrama"},
                             {sampleRate, std::nullopt, io::SampleFormat::Cf32Le}).source;
}

} // namespace iqscope::app
