#include "WaveformTiles.hpp"

#include "iqscope/io/IqSynthesizer.hpp"

#include <QThread>
#include <atomic>
#include <chrono>
#include <gtest/gtest.h>
#include <thread>

namespace iqscope::app {
namespace {

using namespace std::chrono_literals;

class CountingSource final : public io::IIqDataSource {
  public:
    [[nodiscard]] io::SourceSnapshot snapshot() const override { return tone_.snapshot(); }

    [[nodiscard]] io::ReadResult acquireSamples(io::SampleRange range, std::stop_token stop) const override {
        ++reads;
        while (gate.load() && !stop.stop_requested()) {
            std::this_thread::sleep_for(1ms);
        }
        return tone_.acquireSamples(range, stop);
    }

    mutable std::atomic<int> reads{};
    std::atomic<bool> gate{};

  private:
    io::IqSynthesizer tone_{{"waveform-tiles"},
                            {.sampleCount = 32'768, .sampleRateHz = 48'000, .waveform = io::IqTone{6000}}};
};

template <class Predicate> bool waitFor(WaveformTiles& tiles, Predicate ready) {
    const auto limit = std::chrono::steady_clock::now() + 2s;
    while (std::chrono::steady_clock::now() < limit) {
        (void)tiles.advance();
        if (ready()) {
            return true;
        }
        std::this_thread::sleep_for(1ms);
    }
    return false;
}

TEST(WaveformTiles, ReusesPreparedTilesForOverlappingPan) {
    WaveformTiles tiles;
    auto source = std::make_shared<CountingSource>();
    tiles.setSource(source, source->snapshot().available);
    tiles.setViewport({{1024}, {2048}}, 1024);
    ASSERT_TRUE(waitFor(tiles, [&] { return tiles.ready() && !tiles.active(); }));
    const auto reads = source->reads.load();
    EXPECT_GT(reads, 0);

    tiles.setViewport({{1536}, {2560}}, 1024);
    EXPECT_TRUE(tiles.ready()); // The newly visible tile was prefetched.
    ASSERT_FALSE(tiles.points().empty());
    EXPECT_EQ(tiles.points().front().first.value, 1536U);
    EXPECT_EQ(source->reads.load(), reads);

    tiles.setViewport({{1024}, {2048}}, 1024);
    EXPECT_TRUE(tiles.ready());
    EXPECT_EQ(source->reads.load(), reads);
}

TEST(WaveformTiles, PreservesIndividualSamplesAtIntermediateZoom) {
    WaveformTiles tiles;
    auto source = std::make_shared<CountingSource>();
    tiles.setSource(source, source->snapshot().available);
    tiles.setViewport({{0}, {240}}, 100);
    ASSERT_TRUE(waitFor(tiles, [&] { return tiles.ready(); }));
    ASSERT_FALSE(tiles.points().empty());
    EXPECT_EQ(tiles.points().front().end.value - tiles.points().front().first.value, 1U);

    tiles.setViewport({{0}, {800}}, 100);
    ASSERT_TRUE(waitFor(tiles, [&] { return tiles.ready(); }));
    ASSERT_FALSE(tiles.points().empty());
    EXPECT_EQ(tiles.points().front().end.value - tiles.points().front().first.value, 8U);
}

TEST(WaveformTiles, DispatchesIndependentTilesConcurrently) {
    if (QThread::idealThreadCount() < 2) {
        GTEST_SKIP() << "Requires at least two available threads";
    }
    WaveformTiles tiles;
    auto source = std::make_shared<CountingSource>();
    source->gate = true;
    tiles.setSource(source, source->snapshot().available);
    tiles.setViewport({{1024}, {2048}}, 1024);
    const auto concurrent = waitFor(tiles, [&] { return source->reads.load() >= 2; });
    source->gate = false;
    EXPECT_TRUE(concurrent);
    EXPECT_TRUE(waitFor(tiles, [&] { return tiles.ready(); }));
}

} // namespace
} // namespace iqscope::app
