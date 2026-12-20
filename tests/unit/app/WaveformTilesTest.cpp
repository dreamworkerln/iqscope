#include "WaveformTiles.hpp"
#include "StftTilePipeline.hpp"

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
    auto compute = std::make_shared<ViewerCompute>();
    WaveformTiles tiles(compute);
    auto source = std::make_shared<CountingSource>();
    tiles.setSource(source, source->snapshot().available);
    tiles.setViewport({{1024}, {2048}}, 1024);
    ASSERT_TRUE(waitFor(tiles, [&] { return tiles.ready() && !tiles.active(); }));
    const auto reads = source->reads.load();
    EXPECT_GT(reads, 0);

    tiles.setViewport({{1152}, {2176}}, 1024);
    EXPECT_TRUE(tiles.ready()); // The newly visible tile was prefetched.
    ASSERT_FALSE(tiles.leases().empty());
    EXPECT_EQ(tiles.leases().front()->front().first.value, 1152U);
    EXPECT_EQ(source->reads.load(), reads);

    tiles.setViewport({{1024}, {2048}}, 1024);
    EXPECT_TRUE(tiles.ready());
    EXPECT_EQ(source->reads.load(), reads);
}

TEST(WaveformTiles, DispatchesIndependentTilesConcurrently) {
    if (QThread::idealThreadCount() < 2) {
        GTEST_SKIP() << "Requires at least two available threads";
    }
    auto compute = std::make_shared<ViewerCompute>();
    WaveformTiles tiles(compute);
    auto source = std::make_shared<CountingSource>();
    source->gate = true;
    tiles.setSource(source, source->snapshot().available);
    tiles.setViewport({{1024}, {2048}}, 1024);
    const auto concurrent = waitFor(tiles, [&] { return source->reads.load() >= 2; });
    source->gate = false;
    EXPECT_TRUE(concurrent);
    EXPECT_TRUE(waitFor(tiles, [&] { return tiles.ready(); }));
}

TEST(WaveformTiles, SourceReplacementRetiresLeasedPayloadAndReadsTheNewBinding) {
    auto compute = std::make_shared<ViewerCompute>();
    WaveformTiles tiles(compute);
    auto first = std::make_shared<CountingSource>();
    tiles.setSource(first, first->snapshot().available);
    const io::SampleRange view{{1024}, {1152}};
    tiles.setViewport(view, 128);
    ASSERT_TRUE(waitFor(tiles, [&] { return tiles.ready() && !tiles.active(); }));
    auto retained = tiles.leases().front();
    EXPECT_GT(compute->waveformCache->snapshot().pinnedBytes, 0U);

    auto second = std::make_shared<CountingSource>();
    tiles.setSource(second, second->snapshot().available);
    EXPECT_EQ(compute->waveformCache->snapshot().activeEntries, 0U);
    EXPECT_GT(compute->waveformCache->snapshot().retiredBytes, 0U);
    EXPECT_EQ(retained->front().first, view.first);
    retained = {};
    EXPECT_EQ(compute->waveformCache->snapshot().retiredBytes, 0U);

    tiles.setViewport(view, 128);
    ASSERT_TRUE(waitFor(tiles, [&] { return tiles.ready(); }));
    EXPECT_GT(second->reads.load(), 0);
    tiles.beginShutdown();
    ASSERT_TRUE(waitFor(tiles, [&] { return tiles.shutdownComplete(); }));
    EXPECT_EQ(compute->waveformCache->snapshot().activeBytes, 0U);
}

TEST(WaveformTiles, BorrowedStftPipelineDoesNotStopViewerScheduler) {
    auto compute = std::make_shared<ViewerCompute>();
    {
        StftTilePipeline pipeline(compute->stftCache, compute->scheduler, compute->limits);
        EXPECT_EQ(&pipeline.scheduler(), compute->scheduler.get());
    }
    WaveformTiles tiles(compute);
    auto source = std::make_shared<CountingSource>();
    tiles.setSource(source, source->snapshot().available);
    tiles.setViewport({{1024}, {1152}}, 128);
    ASSERT_TRUE(waitFor(tiles, [&] { return tiles.ready(); }));
    EXPECT_GT(compute->waveformCache->snapshot().activeBytes, 0U);
}

} // namespace
} // namespace iqscope::app
