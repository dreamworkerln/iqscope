#include "StftTilePipeline.hpp"
#include "iqscope/io/IqSynthesizer.hpp"

#include <gtest/gtest.h>

namespace iqscope::app {
namespace {

TEST(StftInFlight, SharesOneCalculationAndCancelsOnlyTheSelectedConsumer) {
    using namespace std::chrono_literals;
    constexpr auto bytes = 1024U * 1024U;
    resources::ResourceBudget budget(bytes);
    auto external =
        budget.tryReserve({bytes, resources::MemoryCategory::Other, resources::MemoryAccuracy::Exact});
    ASSERT_EQ(external.status, resources::ReservationStatus::Granted);

    StftTilePipeline pipeline(budget, SchedulerLimits{.workers = 1});
    auto source = std::make_shared<io::IqSynthesizer>(
        io::SourceId{"in-flight"},
        io::IqSynthesisParameters{.sampleCount = 128, .sampleRateHz = 1024.0, .waveform = io::IqTone{64}});
    const auto snapshot = source->snapshot();
    const auto plan =
        fft::planStftTile(snapshot, snapshot.segments.front().id, 1,
                          {64, 32, fft::WindowType::Hann, fft::SpectrumQuantity::TonePower, 512}, 0);
    if (!plan) {
        FAIL() << "Missing value: plan";
    }
    ASSERT_TRUE(pipeline.advanceRevision(snapshot.id, 1));

    StftConsumer first;
    StftConsumer second;
    auto firstRequest = pipeline.submit(source, *plan, first, TaskPriority::Prefetch, 1);
    auto secondRequest = pipeline.submit(source, *plan, second, TaskPriority::Visible, 2);
    ASSERT_EQ(firstRequest.status, TaskSubmitStatus::Accepted);
    ASSERT_EQ(secondRequest.status, TaskSubmitStatus::Accepted);
    EXPECT_NE(firstRequest.request.id(), secondRequest.request.id());
    EXPECT_EQ(pipeline.requestSnapshot().newJobs, 1U);
    EXPECT_EQ(pipeline.requestSnapshot().joined, 1U);

    firstRequest.request.cancel();
    EXPECT_EQ(firstRequest.request.completion().get(), TaskOutcome::Cancelled);
    EXPECT_EQ(pipeline.requestSnapshot().jobStopRequests, 0U);
    external.reservation.reset();
    pipeline.scheduler().notifyResourcesChanged();
    const auto ready = secondRequest.request.completion();
    ASSERT_EQ(ready.wait_for(3s), std::future_status::ready);
    EXPECT_EQ(ready.get(), TaskOutcome::Completed);
    EXPECT_TRUE(secondRequest.request.acquire());
    EXPECT_FALSE(firstRequest.request.acquire());

    second.advanceGeneration();
    EXPECT_FALSE(secondRequest.request.acquire());
    EXPECT_TRUE(pipeline.acquire(*plan));
}

} // namespace
} // namespace iqscope::app
