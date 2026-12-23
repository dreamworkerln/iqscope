#include "StftPrefetch.hpp"
#include "iqscope/io/IqSynthesizer.hpp"

#include <gtest/gtest.h>
#include <thread>

namespace iqscope::app {
namespace {

TEST(StftPrefetch, ShiftsFixedDepthForwardAndCountsOneSubsequentUse) {
    using namespace std::chrono_literals;
    resources::ResourceBudget budget(1U << 20U);
    StftTilePipeline pipeline(budget, SchedulerLimits{.workers = 1});
    const auto source = std::make_shared<const io::IqSynthesizer>(
        io::SourceId{"prefetch-test"}, io::IqSynthesisParameters{.sampleCount = 64 + 9 * 32,
                                                                 .sampleRateHz = 1024.0,
                                                                 .waveform = io::IqTone{64.0}});
    const auto snapshot = source->snapshot();
    ASSERT_TRUE(pipeline.advanceRevision(snapshot.id, 1));
    const StftPrefetchViewport view{snapshot.segments.front().id,
                                    1,
                                    {64, 32, fft::WindowType::Hann, fft::SpectrumQuantity::TonePower, 256},
                                    3,
                                    5,
                                    StftPan::Forward};
    StftPrefetch prefetch(pipeline, budget);
    prefetch.update(1, source, view);
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (prefetch.snapshot().active != 0 && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_EQ(prefetch.snapshot().completed, 4U);
    for (std::uint64_t tile = 0; tile < 10; ++tile) {
        const auto plan = fft::planStftTile(snapshot, view.segment, 1, view.settings, tile);
        if (!plan) {
            FAIL() << "Missing value: plan";
        }
        EXPECT_EQ(pipeline.contains(*plan), tile == 2 || (tile >= 5 && tile <= 7));
    }
    const auto demand = fft::planStftTile(snapshot, view.segment, 1, view.settings, 5);
    if (!demand) {
        FAIL() << "Missing value: demand";
    }
    ASSERT_TRUE(pipeline.acquire(*demand));
    prefetch.markUsed(*demand);
    prefetch.markUsed(*demand);
    EXPECT_EQ(prefetch.snapshot().used, 1U);
    EXPECT_EQ(prefetch.snapshot().pendingEvaluation, 3U);
}

TEST(StftPrefetch, ExplicitCorridorUsesTheViewportWidthAndSourceBounds) {
    using namespace std::chrono_literals;
    resources::ResourceBudget budget(1U << 20U);
    StftTilePipeline pipeline(budget, SchedulerLimits{.workers = 1});
    const auto source = std::make_shared<const io::IqSynthesizer>(
        io::SourceId{"prefetch-corridor"}, io::IqSynthesisParameters{.sampleCount = 64 + 15 * 32,
                                                                     .sampleRateHz = 1024.0,
                                                                     .waveform = io::IqTone{64.0}});
    const auto snapshot = source->snapshot();
    ASSERT_TRUE(pipeline.advanceRevision(snapshot.id, 1));
    const auto plan = planViewportTiles(1, 7, 16, 1);
    const StftPrefetchViewport view{snapshot.segments.front().id,
                                    1,
                                    {64, 32, fft::WindowType::Hann, fft::SpectrumQuantity::TonePower, 256},
                                    plan.visible.first,
                                    plan.visible.end,
                                    StftPan::Forward,
                                    plan.corridor};
    StftPrefetch prefetch(pipeline, budget);
    prefetch.update(1, source, view);
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (prefetch.snapshot().active != 0 && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_EQ(prefetch.snapshot().completed, 7U);
    for (std::uint64_t index = 0; index < 16; ++index) {
        const auto tile = fft::planStftTile(snapshot, view.segment, 1, view.settings, index);
        if (!tile) {
            FAIL() << "Missing value: tile";
        }
        EXPECT_EQ(pipeline.contains(*tile), index == 0 || (index >= 7 && index < 13));
    }
}

TEST(StftLod, RetainsLevelNearScaleBoundary) {
    EXPECT_EQ(chooseStftLod(0, 10), std::nullopt);
    EXPECT_EQ(chooseStftLod(80, 10), 3);
    EXPECT_EQ(chooseStftLod(79, 10, 3), 3);
    EXPECT_EQ(chooseStftLod(60, 10, 3), 2);
}

} // namespace
} // namespace iqscope::app
