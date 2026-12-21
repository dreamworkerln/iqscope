#include "WaveformTiles.hpp"
#include "StftTilePipeline.hpp"

#include "iqscope/io/IqSynthesizer.hpp"
#include "iqscope/io/PacedIqSource.hpp"

#include <QThread>
#include <atomic>
#include <chrono>
#include <gtest/gtest.h>
#include <limits>
#include <thread>

namespace iqscope::app {
namespace {

using namespace std::chrono_literals;

class CountingSource final : public io::IIqDataSource {
  public:
    [[nodiscard]] io::SourceSnapshot snapshot() const override { return tone_.snapshot(); }

    [[nodiscard]] io::ReadResult acquireSamples(io::SampleRange range, std::stop_token stop) const override {
        ++reads;
        while ((gate.load() || blockedFirst == range.first.value) && !stop.stop_requested()) {
            std::this_thread::sleep_for(1ms);
        }
        return tone_.acquireSamples(range, stop);
    }

    mutable std::atomic<int> reads{};
    std::atomic<bool> gate{};
    std::atomic<std::uint64_t> blockedFirst{std::numeric_limits<std::uint64_t>::max()};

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

TEST(WaveformTiles, PrefetchesHalfAViewportOnBothSides) {
    auto compute = std::make_shared<ViewerCompute>();
    WaveformTiles tiles(compute);
    auto source = std::make_shared<CountingSource>();
    tiles.setSource(source, source->snapshot().available);
    tiles.setViewport({{1024}, {2048}}, 1024);
    ASSERT_TRUE(waitFor(tiles, [&] { return tiles.ready() && !tiles.active(); }));
    const auto reads = source->reads.load();
    ASSERT_EQ(reads, 16); // Eight visible tiles and four on either side.

    tiles.setViewport({{512}, {1536}}, 1024);
    ASSERT_TRUE(tiles.ready());
    ASSERT_FALSE(tiles.leases().empty());
    EXPECT_EQ(tiles.leases().front()->front().first.value, 512U);

    tiles.setViewport({{1536}, {2560}}, 1024);
    ASSERT_TRUE(tiles.ready());
    EXPECT_EQ(tiles.leases().back()->back().end.value, 2560U);
    EXPECT_EQ(source->reads.load(), reads);
}

TEST(WaveformTiles, UpdatesPublishedTileEdgesAndKeepsExistingLeasesValid) {
    std::atomic<std::int64_t> elapsedMs{};
    auto compute = std::make_shared<ViewerCompute>();
    WaveformTiles tiles(compute);
    tiles.setPrefetchEnabled(false);

    auto signal = std::make_unique<io::IqSynthesizer>(
        io::SourceId{"live-waveform"}, io::IqSynthesisParameters{
            .sampleCount = 256, .sampleRateHz = 1000, .waveform = io::IqTone{125}});
    auto source = std::make_shared<io::PacedIqSource>(std::move(signal), 1ms, 128ms, [&] {
        return io::PacedIqSource::Clock::time_point{} + std::chrono::milliseconds(elapsedMs.load());
    });
    tiles.setSource(source, source->snapshot().available);

    const auto publish = [&](std::int64_t time) {
        elapsedMs = time;
        const auto snapshot = source->snapshot();
        tiles.updateAvailability(snapshot);
        tiles.setViewport(snapshot.available, 128);
        return waitFor(tiles, [&] { return tiles.ready() && !tiles.leases().empty(); });
    };

    ASSERT_TRUE(publish(64));
    const auto oldEdge = tiles.leases().back();
    ASSERT_NE(tiles.completeFrame(), nullptr);
    EXPECT_EQ(tiles.completeFrame()->viewport, (io::SampleRange{{0}, {64}}));
    EXPECT_EQ(oldEdge->back().end.value, 64U);

    elapsedMs = 96;
    const auto snapshot = source->snapshot();
    tiles.updateAvailability(snapshot);
    tiles.setViewport(snapshot.available, 128);
    ASSERT_FALSE(tiles.ready());
    ASSERT_NE(tiles.completeFrame(), nullptr);
    EXPECT_EQ(tiles.completeFrame()->viewport, (io::SampleRange{{0}, {64}}));
    ASSERT_TRUE(waitFor(tiles, [&] { return tiles.ready(); }));
    EXPECT_EQ(tiles.completeFrame()->viewport, snapshot.available);
    EXPECT_EQ(tiles.leases().back()->back().end.value, 96U);
    EXPECT_EQ(oldEdge->back().end.value, 64U);

    ASSERT_TRUE(publish(150));
    EXPECT_EQ(tiles.leases().front()->front().first.value, 22U);
    EXPECT_EQ(tiles.leases().back()->back().end.value, 150U);
}

TEST(WaveformTiles, HoldsTheCompleteViewUntilColdZoomFinishes) {
    auto compute = std::make_shared<ViewerCompute>();
    WaveformTiles tiles(compute);
    auto source = std::make_shared<CountingSource>();
    tiles.setSource(source, source->snapshot().available);
    tiles.setViewport({{1024}, {2048}}, 128);
    ASSERT_TRUE(waitFor(tiles, [&] { return tiles.ready() && !tiles.active(); }));
    ASSERT_FALSE(tiles.leases().empty());
    const auto previous = tiles.leases().front();

    source->gate = true;
    tiles.setViewport({{1280}, {1792}}, 128);
    EXPECT_FALSE(tiles.ready());
    ASSERT_TRUE(tiles.showingPreview());
    ASSERT_FALSE(tiles.leases().empty());
    EXPECT_EQ(tiles.leases().front().get(), previous.get());
    EXPECT_FALSE(tiles.advance());
    source->gate = false;
    ASSERT_TRUE(waitFor(tiles, [&] { return tiles.ready(); }));
    EXPECT_FALSE(tiles.showingPreview());
    ASSERT_FALSE(tiles.leases().empty());
    EXPECT_NE(tiles.leases().front().get(), previous.get());

    tiles.setSource(std::make_shared<CountingSource>(), source->snapshot().available);
    EXPECT_TRUE(tiles.leases().empty());
    EXPECT_FALSE(tiles.showingPreview());
}

TEST(WaveformTiles, PublishesTheLeadingEdgeAfterItsLastTileAndSupportsLiveToggle) {
    auto compute = std::make_shared<ViewerCompute>();
    WaveformTiles tiles(compute);
    tiles.setPrefetchEnabled(false);
    auto source = std::make_shared<CountingSource>();
    tiles.setSource(source, source->snapshot().available);
    tiles.setViewport({{1024}, {1536}}, 1024);
    ASSERT_TRUE(waitFor(tiles, [&] { return tiles.ready() && !tiles.active(); }));
    ASSERT_EQ(source->reads.load(), 4);
    source->blockedFirst = 1664;
    tiles.setViewport({{1280}, {1792}}, 1024);
    ASSERT_TRUE(waitFor(tiles, [&] { return compute->waveformCache->snapshot().publications == 5; }));
    ASSERT_FALSE(tiles.ready());
    ASSERT_TRUE(tiles.showingPreview());
    ASSERT_FALSE(tiles.leases().empty());
    EXPECT_EQ(tiles.leases().back()->back().end.value, 1536U);
    tiles.setAtomicUpdates(false);
    EXPECT_FALSE(tiles.showingPreview());
    ASSERT_TRUE(waitFor(tiles, [&] { return tiles.leases().back()->back().end.value == 1664; }));
    tiles.setAtomicUpdates(true);
    source->blockedFirst = std::numeric_limits<std::uint64_t>::max();
    ASSERT_TRUE(waitFor(tiles, [&] { return tiles.ready(); }));
    EXPECT_EQ(tiles.leases().back()->back().end.value, 1792U);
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
