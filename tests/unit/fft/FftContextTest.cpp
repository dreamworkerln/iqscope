#include "iqscope/fft/FftContext.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <thread>

namespace {

using iqscope::fft::FftContext;
using iqscope::fft::FftPlanManager;
using Complex = std::complex<float>;
constexpr std::size_t budget = 4096;

void fillTone(FftContext& context, int bin) {
    auto samples = context.input();
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const auto angle = 2.0 * std::numbers::pi * static_cast<double>(bin) * static_cast<double>(i) /
                           static_cast<double>(samples.size());
        samples[i] = {static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle))};
    }
}

bool matchesTone(FftContext& context, std::size_t bin) {
    const auto spectrum = context.execute();
    for (std::size_t i = 0; i < spectrum.size(); ++i) {
        const Complex expected{i == bin ? static_cast<float>(context.size()) : 0.0F, 0.0F};
        if (std::abs(spectrum[i] - expected) > 0.001F) {
            return false;
        }
    }
    return true;
}

TEST(FftContext, RejectsInvalidSizeAndBudget) {
    FftPlanManager manager;
    EXPECT_THROW((void)FftContext(manager, 0, budget), std::invalid_argument);
    EXPECT_THROW((void)FftContext(manager, std::numeric_limits<std::size_t>::max(), budget),
                 std::invalid_argument);
    EXPECT_THROW((void)FftContext(manager, 16, 16 * sizeof(Complex) * 2 - 1), std::length_error);
    FftContext context(manager, 16, 16 * sizeof(Complex) * 2);
    EXPECT_EQ(context.size(), 16U);
}

TEST(FftContext, NativeOrderPositiveAndNegativeTones) {
    FftPlanManager manager;
    for (const auto size : {7U, 8U, 15U, 16U}) {
        FftContext context(manager, size, budget);
        fillTone(context, 2);
        EXPECT_TRUE(matchesTone(context, 2));
        fillTone(context, -2);
        EXPECT_TRUE(matchesTone(context, size - 2));
    }
}

TEST(FftContext, ImpulseAndSingleSample) {
    FftPlanManager manager;
    for (const auto size : {1U, 11U, 16U}) {
        FftContext context(manager, size, budget);
        auto input = context.input();
        std::ranges::fill(input, Complex{});
        input.front() = {2.0F, -3.0F};
        for (const auto value : context.execute()) {
            EXPECT_NEAR(value.real(), 2.0F, 0.0001F);
            EXPECT_NEAR(value.imag(), -3.0F, 0.0001F);
        }
    }
}

TEST(FftContext, ReusesBuffersAndDoesNotMutateInput) {
    FftPlanManager manager;
    FftContext context(manager, 8, budget);
    fillTone(context, 1);
    std::array<Complex, 8> original{};
    std::ranges::copy(context.input(), original.begin());
    const auto* inputAddress = context.input().data();
    const auto* outputAddress = context.execute().data();
    EXPECT_TRUE(std::ranges::equal(context.input(), original));
    EXPECT_TRUE(matchesTone(context, 1));
    EXPECT_EQ(context.input().data(), inputAddress);
    EXPECT_EQ(context.execute().data(), outputAddress);
}

TEST(FftContext, PlanSurvivesFirstContextAndService) {
    std::unique_ptr<FftContext> retained;
    {
        FftPlanManager manager;
        FftContext first(manager, 17, budget);
        retained = std::make_unique<FftContext>(manager, 17, budget);
    }
    fillTone(*retained, -3);
    EXPECT_TRUE(matchesTone(*retained, 14));
}

TEST(FftContext, ConcurrentIndependentContexts) {
    FftPlanManager manager;
    FftContext first(manager, 31, budget);
    FftContext second(manager, 31, budget);
    bool firstOk = true;
    bool secondOk = true;
    std::jthread workerA([&] {
        for (int i = 0; i < 100; ++i) {
            fillTone(first, 3);
            firstOk = matchesTone(first, 3) && firstOk;
        }
    });
    std::jthread workerB([&] {
        for (int i = 0; i < 100; ++i) {
            fillTone(second, -4);
            secondOk = matchesTone(second, 27) && secondOk;
        }
    });
    workerA.join();
    workerB.join();
    EXPECT_TRUE(firstOk);
    EXPECT_TRUE(secondOk);
}

TEST(FftContext, ConcurrentPlannerAcrossServices) {
    bool firstOk = true;
    bool secondOk = true;
    const auto run = [](bool& ok) {
        FftPlanManager manager;
        for (std::size_t size = 3; size < 30; ++size) {
            FftContext context(manager, size, budget);
            fillTone(context, 1);
            ok = matchesTone(context, 1) && ok;
        }
    };
    std::jthread first(run, std::ref(firstOk));
    std::jthread second(run, std::ref(secondOk));
    first.join();
    second.join();
    EXPECT_TRUE(firstOk);
    EXPECT_TRUE(secondOk);
}

} // namespace
