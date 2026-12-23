#include "iqscope/coordinates/TimeCoordinates.hpp"
#include "iqscope/fft/FullSpanSpectrum.hpp"
#include "iqscope/fft/SelectionFft.hpp"
#include "iqscope/fft/StftEngine.hpp"
#include "iqscope/io/IqWaveform.hpp"
#include "iqscope/io/PacedIqSource.hpp"
#include "iqscope/io/RawIqFile.hpp"

#include "../unit/io/SyntheticIqSource.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <barrier>
#include <bit>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <limits>
#include <numbers>
#include <numeric>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <system_error>
#include <unistd.h>
#include <utility>
#include <vector>

namespace {
using namespace iqscope::fft;
namespace io = iqscope::io;
using Complex = std::complex<float>;
constexpr std::size_t budget = 65536;
constexpr std::size_t n = 32;
constexpr double fs = 32000.0;
constexpr double rf = 868000000.0;

class IqFixture {
  public:
    explicit IqFixture(std::span<const Complex> samples, std::uint64_t firstSample = 0) {
        std::array<char, 32> name{"/tmp/iqscope-fft-XXXXXX"};
        const int fd = ::mkstemp(name.data());
        if (fd < 0) {
            throw std::system_error(errno, std::generic_category(), "mkstemp");
        }
        (void)::close(fd);
        try {
            path_ = name.data();
            std::ofstream out(path_, std::ios::binary);
            out.exceptions(std::ios::failbit | std::ios::badbit);
            out.seekp(static_cast<std::streamoff>(firstSample * io::cf32LeSampleBytes));
            for (const auto sample : samples) {
                writeFloat(out, sample.real());
                writeFloat(out, sample.imag());
            }
            out.close();
        } catch (...) {
            (void)::unlink(name.data());
            throw;
        }
    }
    ~IqFixture() { (void)::unlink(path_.c_str()); }
    IqFixture(const IqFixture&) = delete;
    IqFixture& operator=(const IqFixture&) = delete;

    [[nodiscard]] io::RawIqFile open(io::SourceId id = {"integration"}) const {
        return io::openRawIqFile(path_, std::move(id), {fs, rf});
    }
    [[nodiscard]] std::vector<char> bytes() const {
        std::ifstream in(path_, std::ios::binary);
        if (!in) {
            throw std::runtime_error("Cannot read IQ fixture");
        }
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }

    [[nodiscard]] bool matchesBytes(std::span<const char> expected) const {
        std::ifstream in(path_, std::ios::binary);
        if (!in) {
            throw std::runtime_error("Cannot reread IQ fixture");
        }
        return std::ranges::equal(expected.begin(), expected.end(), std::istreambuf_iterator<char>{in},
                                  std::istreambuf_iterator<char>{});
    }

  private:
    static void writeFloat(std::ostream& out, float value) {
        const auto bits = std::bit_cast<std::uint32_t>(value);
        for (unsigned shift = 0; shift < 32; shift += 8) {
            out.put(static_cast<char>((bits >> shift) & 0xffU));
        }
    }
    std::filesystem::path path_;
};

struct TonePosition {
    std::size_t index;
    int bin;
};

Complex tone(TonePosition position) {
    const auto angle = 2.0 * std::numbers::pi * static_cast<double>(position.index) *
                       static_cast<double>(position.bin) / static_cast<double>(n);
    return 0.5F * Complex{static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle))};
}

StftRequest request(const io::IIqDataSource& source, std::uint64_t hop, StftFrameRange frames) {
    const auto snapshot = source.snapshot();
    return {snapshot.id, snapshot.segments.at(0), hop, frames, SpectrumQuantity::TonePower, budget};
}

struct ExpectedPeak {
    std::size_t row;
    std::size_t bin;
};

void checkPeak(const StftBlock& block, ExpectedPeak peak, float power) {
    const auto bins = block.realBins().subspan(peak.row * n, n);
    EXPECT_EQ(static_cast<std::size_t>(std::ranges::max_element(bins) - bins.begin()), peak.bin);
    EXPECT_NEAR(bins[peak.bin], power, 1e-5F);
}

TEST(FftStftIntegration, ComparesOfflineAndPacedReadsOfTheSameRawRecording) {
    using namespace std::chrono_literals;
    std::vector<Complex> samples(4 * n);
    for (std::size_t i = 0; i < samples.size(); ++i) {
        samples[i] = tone({.index = i, .bin = i < 2 * n ? 3 : -5});
    }
    const IqFixture file(samples);
    const auto offline = file.open();
    io::PacedIqSource::Clock::time_point now{};
    io::PacedIqSource replay(file.open({"paced-integration"}).source, {1ms, 10ms}, [&] { return now; });

    const auto full = offline.source->snapshot();
    ASSERT_EQ(full.available.count(), 4 * n);
    EXPECT_EQ(replay.snapshot().available.count(), 0U);
    EXPECT_NE(full.id, replay.snapshot().id);
    now += 2ms;
    const auto published = replay.snapshot();
    ASSERT_EQ(published.available.count(), 2 * n);
    ASSERT_EQ(published.segments.size(), 1U);
    EXPECT_FALSE(published.completed);
    EXPECT_EQ(published.segments[0].metadata.centerFrequencyHz, rf);

    FftPlanManager manager;
    FftContext context(manager, n, budget);
    const Window window(WindowType::Hann, n, budget);
    const auto offlineStft = StftEngine::compute(*offline.source, request(*offline.source, n, {0, 2}), context, window);
    const auto replayStft = StftEngine::compute(replay, request(replay, n, {0, 2}), context, window);
    ASSERT_TRUE(std::holds_alternative<StftBlock>(offlineStft));
    ASSERT_TRUE(std::holds_alternative<StftBlock>(replayStft));
    EXPECT_TRUE(std::ranges::equal(std::get<StftBlock>(offlineStft).realBins(),
                                   std::get<StftBlock>(replayStft).realBins()));

    const auto offlineWave = io::readWaveform(*offline.source, published.available, 16);
    const auto replayWave = io::readWaveform(replay, published.available, 16);
    ASSERT_TRUE(std::holds_alternative<std::vector<io::WaveformPoint>>(offlineWave));
    ASSERT_TRUE(std::holds_alternative<std::vector<io::WaveformPoint>>(replayWave));
    const auto& offlinePoints = std::get<std::vector<io::WaveformPoint>>(offlineWave);
    const auto& replayPoints = std::get<std::vector<io::WaveformPoint>>(replayWave);
    ASSERT_EQ(offlinePoints.size(), replayPoints.size());
    for (std::size_t i = 0; i < replayPoints.size(); ++i) {
        EXPECT_EQ(offlinePoints[i].first, replayPoints[i].first);
        EXPECT_EQ(offlinePoints[i].end, replayPoints[i].end);
        EXPECT_FLOAT_EQ(offlinePoints[i].i.minimum, replayPoints[i].i.minimum);
        EXPECT_FLOAT_EQ(offlinePoints[i].i.maximum, replayPoints[i].i.maximum);
        EXPECT_FLOAT_EQ(offlinePoints[i].q.minimum, replayPoints[i].q.minimum);
        EXPECT_FLOAT_EQ(offlinePoints[i].q.maximum, replayPoints[i].q.maximum);
    }

    const auto offlineInterval =
        computeFullSpanSpectrum(*offline.source, full.segments.front().id, context, window, {}, published.available);
    const auto replayInterval =
        computeFullSpanSpectrum(replay, published.segments.front().id, context, window, {}, published.available);
    ASSERT_TRUE(std::holds_alternative<FullSpanSpectrum>(offlineInterval));
    ASSERT_TRUE(std::holds_alternative<FullSpanSpectrum>(replayInterval));
    const auto& interval = std::get<FullSpanSpectrum>(replayInterval);
    EXPECT_EQ(interval.windows, 2U);
    EXPECT_EQ(interval.mean, std::get<FullSpanSpectrum>(offlineInterval).mean);
    EXPECT_EQ(interval.peak, std::get<FullSpanSpectrum>(offlineInterval).peak);

    now += 2ms;
    ASSERT_TRUE(replay.snapshot().completed);
    const auto offlineOverview = computeFullSpanSpectrum(*offline.source, full.segments.front().id, context, window);
    const auto replayOverview = computeFullSpanSpectrum(replay, published.segments.front().id, context, window);
    ASSERT_TRUE(std::holds_alternative<FullSpanSpectrum>(offlineOverview));
    ASSERT_TRUE(std::holds_alternative<FullSpanSpectrum>(replayOverview));
    EXPECT_EQ(std::get<FullSpanSpectrum>(offlineOverview).peak, std::get<FullSpanSpectrum>(replayOverview).peak);
    EXPECT_EQ(std::get<FullSpanSpectrum>(offlineOverview).mean, std::get<FullSpanSpectrum>(replayOverview).mean);
}

TEST(FftStftIntegration, RawFskPhysicalPeaksAndFileUnchanged) {
    std::vector<Complex> samples(4 * n + 3);
    constexpr std::array frequencies{-5, 6, -5, 6};
    for (std::size_t i = 0; i < 4 * n; ++i) {
        samples[i] = tone({.index = i, .bin = frequencies[i / n]});
    }
    const IqFixture file(samples);
    const auto before = file.bytes();
    const auto recording = file.open();
    FftPlanManager manager;
    FftContext context(manager, n, budget);
    const Window window(WindowType::Hann, n, budget);
    auto job = request(*recording.source, n, {0, 4});
    const auto result = StftEngine::compute(*recording.source, job, context, window);
    const auto& block = std::get<StftBlock>(result);
    EXPECT_EQ(block.metadata().grid.frameCount(), 4U);
    EXPECT_EQ(block.realBins().size(), 4 * n);
    for (std::size_t row = 0; row < frequencies.size(); ++row) {
        const auto k = static_cast<std::size_t>(std::int64_t{16} + frequencies[row]);
        checkPeak(block, {.row = row, .bin = k}, 0.25F);
        EXPECT_EQ(block.metadata().frequency.rf(k),
                  std::optional<iqscope::coordinates::RfFrequency>{{rf + 1000.0 * frequencies[row]}});
        EXPECT_EQ(iqscope::coordinates::sampleToTime(block.metadata().grid.frameCenter(row), job.segment),
                  std::optional<iqscope::coordinates::RelativeTime>{
                      {static_cast<std::int64_t>(row) * 1000000 + 484375}});
    }
    job.frames = {4, 5};
    EXPECT_EQ(std::get<io::ReadError>(StftEngine::compute(*recording.source, job, context, window)),
              io::ReadError::InvalidRange);
    EXPECT_TRUE(file.matchesBytes(before));
}

TEST(FftStftIntegration, SparseSamplingCanMissShortBurst) {
    std::vector<Complex> samples(5 * n);
    for (std::size_t i = n; i < 2 * n; ++i) {
        samples[i] = tone({.index = i, .bin = 4});
    }
    const IqFixture file(samples);
    const auto recording = file.open();
    FftPlanManager manager;
    FftContext context(manager, n, budget);
    const Window window(WindowType::Rectangular, n, budget);
    const auto dense =
        StftEngine::compute(*recording.source, request(*recording.source, n, {0, 5}), context, window);
    const auto sparse =
        StftEngine::compute(*recording.source, request(*recording.source, 2 * n, {0, 3}), context, window);
    checkPeak(std::get<StftBlock>(dense), {.row = 1, .bin = 20}, 0.25F);
    const auto& block = std::get<StftBlock>(sparse);
    EXPECT_TRUE(block.metadata().grid.sparse());
    EXPECT_EQ(block.metadata().grid.frameSamples(1).first.value, 2 * n);
    for (const auto power : block.realBins()) {
        EXPECT_EQ(power, 0.0F);
    }
}

TEST(FftStftIntegration, ParallelReorderedOverlappingBlocksMatchSerial) {
    std::array<Complex, 4 * n> samples{};
    for (std::size_t i = 0; i < samples.size(); ++i) {
        // Continuous linear chirp, not a series of independent tones.
        const auto t = static_cast<double>(i);
        const auto phase = 2.0 * std::numbers::pi * (-0.2 * t + 0.0015 * t * t);
        samples[i] = {static_cast<float>(std::cos(phase)), static_cast<float>(std::sin(phase))};
    }
    const IqFixture file(samples);
    const auto recording = file.open();
    FftPlanManager manager;
    FftContext first(manager, n, budget);
    FftContext second(manager, n, budget);
    const Window window(WindowType::Hann, n, budget);
    const auto all = request(*recording.source, n / 2, {0, 7});
    auto low = all;
    low.frames = {0, 3};
    auto high = all;
    high.frames = {3, 7};
    const auto reference = StftEngine::compute(*recording.source, all, first, window);
    std::barrier start(2);
    auto later = std::async(std::launch::async, [&] {
        start.arrive_and_wait();
        return StftEngine::compute(*recording.source, high, second, window);
    });
    start.arrive_and_wait();
    const auto earlier = StftEngine::compute(*recording.source, low, first, window);
    const auto upper = later.get();
    const auto bins = std::get<StftBlock>(reference).realBins();
    EXPECT_TRUE(std::ranges::equal(std::get<StftBlock>(earlier).realBins(), bins.first(3 * n)));
    EXPECT_TRUE(std::ranges::equal(std::get<StftBlock>(upper).realBins(), bins.subspan(3 * n)));
    // A linear chirp should peak within one bin of its instantaneous frequency
    // at the symmetric real-window center (periodic Hann differs by half a sample).
    for (std::size_t row = 0; row < 7; ++row) {
        const auto frame = bins.subspan(row * n, n);
        const auto peak = static_cast<std::size_t>(std::ranges::max_element(frame) - frame.begin());
        const auto expected = fs * (-0.2 + 0.003 * (16.0 * static_cast<double>(row) + 15.5));
        EXPECT_NEAR(std::get<StftBlock>(reference).metadata().frequency.baseband(peak).hz, expected, 1000.0);
    }
    // Also explicitly execute later frames before earlier ones on one context.
    const auto reverseHigh = StftEngine::compute(*recording.source, high, first, window);
    const auto reverseLow = StftEngine::compute(*recording.source, low, first, window);
    EXPECT_TRUE(std::ranges::equal(std::get<StftBlock>(reverseHigh).realBins(), bins.subspan(3 * n)));
    EXPECT_TRUE(std::ranges::equal(std::get<StftBlock>(reverseLow).realBins(), bins.first(3 * n)));
    const auto& upperBlock = std::get<StftBlock>(upper);
    EXPECT_EQ(upperBlock.metadata().grid.frameCenter(3), (iqscope::coordinates::SamplePosition{{63}, true}));
}

TEST(FftStftIntegration, SegmentRatesAndLargeCoordinates) {
    io::test::SyntheticIqSource source({rf, rf + 1000000.0, std::nullopt});
    using Synthetic = io::test::SyntheticIqSource;
    source.publish({{Synthetic::base}, {Synthetic::limit}}, true);
    const auto snapshot = source.snapshot();
    FftPlanManager manager;
    FftContext context(manager, 2, budget);
    const Window window(WindowType::Rectangular, 2, budget);
    constexpr std::array rates{1000.0, 2000.0, 4000.0};
    const std::array<std::optional<iqscope::coordinates::RfFrequency>, 3> centers{
        iqscope::coordinates::RfFrequency{rf}, iqscope::coordinates::RfFrequency{rf + 1000000.0},
        std::nullopt};
    for (std::size_t i = 0; i < rates.size(); ++i) {
        const auto& segment = snapshot.segments.at(i);
        const StftRequest job{snapshot.id, segment, 1, {0, 1}, SpectrumQuantity::TonePower, budget};
        const auto result = StftEngine::compute(source, job, context, window);
        const auto& meta = std::get<StftBlock>(result).metadata();
        EXPECT_EQ(meta.frequency.spacingHz(), rates[i] / 2.0);
        EXPECT_EQ(meta.segment, segment.id);
        EXPECT_EQ(meta.grid.frameCenter(0),
                  (iqscope::coordinates::SamplePosition{segment.range.first, true}));
        EXPECT_EQ(meta.frequency.rf(1), centers.at(i));
    }
    // Extending stale caller metadata cannot make the source return a frame
    // spanning two adjacent but physically incompatible segments.
    auto second = snapshot.segments.at(1);
    second.range.end.value += 1;
    const StftRequest crossing{snapshot.id, second, 1, {2, 3}, SpectrumQuantity::TonePower, budget};
    EXPECT_EQ(std::get<io::ReadError>(StftEngine::compute(source, crossing, context, window)),
              io::ReadError::Discontinuity);
}

TEST(FftStftIntegration, SparseRawFileAt64BitSampleOffset) {
    constexpr std::uint64_t first = 5ULL * 1024 * 1024 * 1024;
    std::array<Complex, n> samples{};
    for (std::size_t i = 0; i < samples.size(); ++i) {
        samples[i] = tone({.index = i, .bin = -5});
    }
    const IqFixture file(samples, first);
    const auto recording = file.open();
    EXPECT_EQ(recording.fileSizeBytes, (first + n) * io::cf32LeSampleBytes);
    FftPlanManager manager;
    FftContext context(manager, n, budget);
    const Window window(WindowType::Rectangular, n, budget);
    const auto frame = first / n;
    const auto job = request(*recording.source, n, {frame, frame + 1});
    const auto result = StftEngine::compute(*recording.source, job, context, window);
    const auto& block = std::get<StftBlock>(result);
    checkPeak(block, {.row = 0, .bin = 11}, 0.25F);
    EXPECT_EQ(block.metadata().grid.frameSamples(frame), (io::SampleRange{{first}, {first + n}}));
    EXPECT_EQ(block.metadata().grid.frameCenter(frame),
              (iqscope::coordinates::SamplePosition{{first + 15}, true}));
}

TEST(FftStftIntegration, NoisePsdIntegratesToKnownPowerForAllWindows) {
    std::array<Complex, 4 * n> samples{};
    // A fixed seed keeps the PSD regression input reproducible.
    // NOLINTNEXTLINE(bugprone-random-generator-seed)
    std::mt19937 random(1729);
    for (auto& sample : samples) {
        const float i = (random() & 1U) != 0 ? 0.5F : -0.5F;
        const float q = (random() & 1U) != 0 ? 0.5F : -0.5F;
        sample = {i, q};
    }
    const IqFixture file(samples);
    const auto recording = file.open();
    FftPlanManager manager;
    FftContext context(manager, n, budget);
    auto job = request(*recording.source, n, {0, 4});
    job.quantity = SpectrumQuantity::PowerSpectralDensity;
    constexpr std::array types{WindowType::Rectangular, WindowType::Hann, WindowType::Hamming,
                               WindowType::Blackman, WindowType::BlackmanHarris};
    for (const auto type : types) {
        const Window window(type, n, budget);
        const auto result = StftEngine::compute(*recording.source, job, context, window);
        const auto& block = std::get<StftBlock>(result);
        for (std::size_t row = 0; row < 4; ++row) {
            const auto bins = block.realBins().subspan(row * n, n);
            const double integral =
                std::accumulate(bins.begin(), bins.end(), 0.0) * block.metadata().frequency.spacingHz();
            // Every real sample has |IQ|^2=0.5, independent of random sign
            // and of the window's weights. This is an analytical reference.
            EXPECT_NEAR(integral, 0.5, 1e-6);
        }
    }
}

TEST(FftStftIntegration, DamagedIqDoesNotBecomeSilence) {
    std::vector<Complex> samples(3 * n);
    samples[n + 5] = {std::numeric_limits<float>::quiet_NaN(), 0.0F};
    samples[2 * n + 5] = {std::numeric_limits<float>::infinity(), 0.0F};
    const IqFixture file(samples);
    const auto recording = file.open();
    FftPlanManager manager;
    FftContext context(manager, n, budget);
    const Window window(WindowType::Rectangular, n, budget);
    const auto result =
        StftEngine::compute(*recording.source, request(*recording.source, n, {0, 3}), context, window);
    const auto bins = std::get<StftBlock>(result).realBins();
    for (const auto power : bins.first(n)) {
        EXPECT_EQ(power, 0.0F);
    }
    for (const auto power : bins.subspan(n)) {
        EXPECT_TRUE(std::isnan(power));
    }
}

// Exercise the public time-only Selection FFT Core against a real source.
TEST(FftStftIntegration, SelectionReadsExactRangeAndPadsWorkspaceOnly) {
    std::vector<Complex> samples(3 * n);
    for (std::size_t i = 0; i < samples.size(); ++i) {
        samples[i] = tone({.index = i, .bin = -4});
    }
    const IqFixture file(samples);
    const auto before = file.bytes();
    const auto recording = file.open();
    const auto snapshot = recording.source->snapshot();
    const io::SampleRange roi{{7}, {23}};
    FftPlanManager manager;
    const Window window(WindowType::Hann, 16, budget);
    for (const auto size : {16U, 32U, 64U}) {
        FftContext context(manager, size, budget);
        std::ranges::fill(context.input(), Complex{123.0F, -456.0F});
        const auto computed = SelectionFft::compute(
            *recording.source, {{snapshot.id, roi, std::nullopt}, SpectrumQuantity::Amplitude, budget},
            context, window);
        const auto& result = std::get<SpectrumResult>(computed);
        EXPECT_NEAR(result.realBins()[size / 2 - size / 8], 0.5F, 1e-6F);
        EXPECT_EQ(result.metadata().samples, roi);
        EXPECT_EQ(result.metadata().center, (iqscope::coordinates::SamplePosition{{14}, true}));
    }
    EXPECT_TRUE(file.matchesBytes(before));
}

TEST(FftStftIntegration, SelectionRejectsInvalidCoverageAndBudget) {
    io::test::SyntheticIqSource source;
    constexpr auto base = io::test::SyntheticIqSource::base;
    source.publish({{base}, {base + 11}}, true);
    FftPlanManager manager;
    FftContext context(manager, 8, budget);
    const Window window(WindowType::Rectangular, 4, budget);
    const auto run = [&](io::SampleRange range, std::size_t bytes = budget) {
        return SelectionFft::compute(
            source, {{{"synthetic"}, range, std::nullopt}, SpectrumQuantity::Amplitude, bytes}, context,
            window);
    };
    EXPECT_EQ(std::get<io::ReadError>(run({{base + 1}, {base + 5}})), io::ReadError::Discontinuity);
    EXPECT_EQ(std::get<io::ReadError>(run({{base + 7}, {base + 11}})), io::ReadError::Discontinuity);
    EXPECT_EQ(std::get<io::ReadError>(run({{base + 8}, {base + 12}})), io::ReadError::EndOfSource);
    EXPECT_EQ(std::get<io::ReadError>(run({{base}, {base + 3}})), io::ReadError::InvalidRange);
    EXPECT_THROW((void)run({{base}, {base + 4}}, 31), std::length_error);
    const auto wrong = SelectionFft::compute(
        source, {{{"other"}, {{base}, {base + 4}}, std::nullopt}, SpectrumQuantity::Amplitude, budget},
        context, window);
    EXPECT_EQ(std::get<io::ReadError>(wrong), io::ReadError::InvalidRange);
    const auto band = SelectionFft::compute(
        source,
        {{{"synthetic"}, {{base}, {base + 4}}, iqscope::coordinates::BasebandBand{{-100.0}, {100.0}}},
         SpectrumQuantity::Amplitude,
         budget},
        context, window);
    EXPECT_EQ(std::get<io::ReadError>(band), io::ReadError::InvalidRange);
}

TEST(FftStftIntegration, SelectionAvailabilityCancellationAndOwningComplexResult) {
    io::test::SyntheticIqSource source;
    constexpr auto base = io::test::SyntheticIqSource::base;
    source.publish({{base}, {base + 2}});
    FftPlanManager manager;
    FftContext context(manager, 5, budget);
    const Window window(WindowType::Rectangular, 4, budget);
    const iqscope::coordinates::PhysicalRoi roi{{"synthetic"}, {{base}, {base + 4}}, std::nullopt};
    const auto run = [&](const std::stop_token& stop = {}) {
        return SelectionFft::compute(source, {roi, std::monostate{}, budget}, context, window, stop);
    };
    EXPECT_EQ(std::get<io::ReadError>(run()), io::ReadError::NotYetAvailable);
    source.publish({{base}, {base + 4}});
    std::stop_source cancellation;
    cancellation.request_stop();
    EXPECT_EQ(std::get<io::ReadError>(run(cancellation.get_token())), io::ReadError::Cancelled);
    const auto result = run();
    const auto& spectrum = std::get<SpectrumResult>(result);
    EXPECT_EQ(spectrum.complexBins().size(), 5U);
    EXPECT_EQ(spectrum.complexBins()[2], (Complex{1.0F, 3.5F}));
    std::ranges::fill(context.input(), Complex{});
    (void)context.execute();
    EXPECT_EQ(spectrum.complexBins()[2], (Complex{1.0F, 3.5F}));
    source.publish({{base + 1}, {base + 4}});
    EXPECT_EQ(std::get<io::ReadError>(run()), io::ReadError::Evicted);
}
// A valid snapshot does not reserve the data. A read may fail afterwards.
class SelectionReadProbe final : public io::IIqDataSource {
  public:
    explicit SelectionReadProbe(io::ReadError error) : error_(error) {
        backing_.publish({{base}, {base + 4}});
    }

    static constexpr auto base = io::test::SyntheticIqSource::base;
    [[nodiscard]] io::SourceSnapshot snapshot() const override { return backing_.snapshot(); }
    [[nodiscard]] io::ReadResult acquireSamples(io::SampleRange range,
                                                std::stop_token /*stop*/) const override {
        ++reads;
        requested = range;
        return error_;
    }

    mutable unsigned reads{};
    mutable io::SampleRange requested{};

  private:
    io::test::SyntheticIqSource backing_;
    io::ReadError error_;
};

TEST(FftStftIntegration, SelectionReadFailurePropagatesAndInvalidRequestsDoNotRead) {
    const SelectionReadProbe source(io::ReadError::Evicted);
    constexpr auto base = SelectionReadProbe::base;
    FftPlanManager manager;
    FftContext small(manager, 2, budget);
    FftContext context(manager, 8, budget);
    const Window window(WindowType::Hann, 4, budget);
    const iqscope::coordinates::PhysicalRoi roi{{"synthetic"}, {{base}, {base + 4}}, std::nullopt};
    const auto run = [&](FftContext& fft, std::size_t bytes) {
        return SelectionFft::compute(source, {roi, SpectrumQuantity::Amplitude, bytes}, fft, window);
    };
    EXPECT_EQ(std::get<io::ReadError>(run(small, budget)), io::ReadError::InvalidRange);
    EXPECT_THROW((void)run(context, 31), std::length_error);
    EXPECT_EQ(source.reads, 0U);
    EXPECT_EQ(std::get<io::ReadError>(run(context, budget)), io::ReadError::Evicted);
    EXPECT_EQ(source.reads, 1U);
    EXPECT_EQ(source.requested, roi.samples);
}

// A successful but mismatched lease must not be used by the FFT.
class MismatchedSelectionSource final : public io::IIqDataSource {
  public:
    MismatchedSelectionSource() { backing_.publish({{base}, {base + 4}}); }

    static constexpr auto base = io::test::SyntheticIqSource::base;
    [[nodiscard]] io::SourceSnapshot snapshot() const override { return backing_.snapshot(); }
    [[nodiscard]] io::ReadResult acquireSamples(io::SampleRange /*range*/,
                                                std::stop_token stop) const override {
        return backing_.acquireSamples({{base + 1}, {base + 3}}, stop);
    }

  private:
    io::test::SyntheticIqSource backing_;
};

TEST(FftStftIntegration, SelectionRejectsMismatchedReadBeforeTouchingWorkspace) {
    const MismatchedSelectionSource source;
    constexpr auto base = MismatchedSelectionSource::base;
    FftPlanManager manager;
    FftContext context(manager, 4, budget);
    const Window window(WindowType::Rectangular, 2, budget);
    const iqscope::coordinates::PhysicalRoi roi{{"synthetic"}, {{base}, {base + 2}}, std::nullopt};
    const Complex sentinel{12.0F, -34.0F};
    std::ranges::fill(context.input(), sentinel);
    const auto result =
        SelectionFft::compute(source, {roi, SpectrumQuantity::Amplitude, budget}, context, window);
    EXPECT_EQ(std::get<io::ReadError>(result), io::ReadError::Discontinuity);
    const auto unchanged = [sentinel](const auto& bin) { return bin == sentinel; };
    EXPECT_TRUE(std::ranges::all_of(context.input(), unchanged));
}
} // namespace
