#include "iqscope/fft/FftContextPool.hpp"
#include "iqscope/fft/StftTile.hpp"
#include "iqscope/io/IqSynthesizer.hpp"

#include <gtest/gtest.h>

namespace iqscope::fft {
namespace {

constexpr StftTileSettings settings{64, 32, WindowType::Hann, SpectrumQuantity::TonePower, 1024};

io::IqSynthesizer tone(std::uint64_t size) {
    return {{"append-test"}, {.sampleCount = size, .sampleRateHz = 1024.0, .waveform = io::IqTone{64.0}}};
}

cache::CachePayload<StftBlock> compute(resources::ResourceBudget& budget, const io::IIqDataSource& source,
                                       const StftTilePlan& plan) {
    auto reserve = budget.tryReserve(
        {plan.reservationBytes(), resources::MemoryCategory::InFlight, resources::MemoryAccuracy::Estimated});
    FftPlanManager manager;
    FftContext context(manager, settings.fftSize, 2 * settings.fftSize * sizeof(std::complex<float>));
    Window window(settings.window, settings.fftSize, settings.fftSize * sizeof(float));
    auto block = StftEngine::compute(source, plan.request(), context, window);
    return {std::move(reserve.reservation),
            std::make_unique<StftBlock>(std::get<StftBlock>(std::move(block)))};
}

TEST(StftTile, AppendKeepsFullTileAndExtendsTailWithoutChangingOldLease) {
    const auto initial = tone(192);
    const auto extended = tone(256);
    const auto first = planStftTile(initial.snapshot(), {1}, 0, settings, 0);
    const auto sameFirst = planStftTile(extended.snapshot(), {1}, 0, settings, 0);
    const auto tail = planStftTile(initial.snapshot(), {1}, 0, settings, 1);
    const auto longer = planStftTile(extended.snapshot(), {1}, 0, settings, 1);
    if (!first || !sameFirst || !tail || !longer) {
        FAIL() << "Missing an STFT tile plan";
    }
    EXPECT_EQ(first->key(), sameFirst->key());
    EXPECT_EQ(first->request().segment.range, sameFirst->request().segment.range);
    EXPECT_EQ(tail->key(), longer->key());
    ASSERT_LT(tail->request().frames.count(), longer->request().frames.count());

    resources::ResourceBudget budget(1U << 20U);
    StftTileCache cache(budget);
    ASSERT_TRUE(cache.advanceRevision(initial.snapshot().id, 0));
    auto oldValue = compute(budget, initial, *tail);
    ASSERT_EQ(cache.publish(*tail, oldValue), cache::CachePublishResult::Published);
    auto lease = cache.acquire(*tail);
    if (!lease) {
        FAIL() << "Missing value: lease";
    }
    EXPECT_FALSE(cache.acquire(*longer));
    auto replacement = compute(budget, extended, *longer);
    ASSERT_EQ(cache.publish(*longer, replacement), cache::CachePublishResult::Published);
    ASSERT_TRUE(cache.acquire(*longer));
    EXPECT_EQ(lease->metadata().frames, tail->request().frames);
    EXPECT_GT(cache.snapshot().retiredBytes, 0U);

    ASSERT_TRUE(cache.advanceRevision(initial.snapshot().id, 1));
    EXPECT_FALSE(cache.acquire(*longer));
    EXPECT_EQ(lease->metadata().frames, tail->request().frames);
}

TEST(FftContextPool, ReusesIdleContextAndKeepsLeaseAcrossShrink) {
    resources::ResourceBudget budget(1U << 20U);
    FftContextPool pool(budget, 1);
    auto first = pool.checkout(1024);
    ASSERT_EQ(first.status, FftCheckoutStatus::Granted);
    const auto* context = &first.lease.context();
    EXPECT_EQ(pool.checkout(1024).status, FftCheckoutStatus::NoSlot);
    first.lease.reset();

    auto second = pool.checkout(1024);
    ASSERT_EQ(second.status, FftCheckoutStatus::Granted);
    EXPECT_EQ(&second.lease.context(), context);
    EXPECT_EQ(pool.snapshot().reused, 1U);
    pool.setLimit(0);
    EXPECT_EQ(pool.snapshot().active, 1U);
    EXPECT_EQ(second.lease.context().size(), 1024U);
    second.lease.reset();
    EXPECT_EQ(pool.snapshot().active, 0U);
    EXPECT_EQ(budget.snapshot().usedBytes, 0U);
}

} // namespace
} // namespace iqscope::fft
