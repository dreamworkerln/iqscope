#include "TaskScheduler.hpp"

#include <gtest/gtest.h>

namespace iqscope::app {
namespace {

TEST(TaskScheduler, SkipsWaitingJobAndRetriesAfterExternalRelease) {
    using namespace std::chrono_literals;
    resources::ResourceBudget budget(256);
    auto external =
        budget.tryReserve({128, resources::MemoryCategory::Other, resources::MemoryAccuracy::Exact});
    ASSERT_EQ(external.status, resources::ReservationStatus::Granted);

    TaskScheduler scheduler(budget, SchedulerLimits{.workers = 1});
    auto first = scheduler.submit({.priority = TaskPriority::Visible,
                                   .group = 1,
                                   .resultBytes = 200,
                                   .work = [](const TaskResources& resources, const std::stop_token&) {
                                       return resources.result.bytes() == 200 ? TaskOutcome::Completed
                                                                              : TaskOutcome::Failed;
                                   }});
    auto second = scheduler.submit(
        {.priority = TaskPriority::Visible, .group = 2, .work = [](TaskResources&, const std::stop_token&) {
             return TaskOutcome::Completed;
         }});
    ASSERT_EQ(first.status, TaskSubmitStatus::Accepted);
    ASSERT_EQ(second.status, TaskSubmitStatus::Accepted);
    ASSERT_EQ(second.completion.wait_for(3s), std::future_status::ready);
    EXPECT_EQ(second.completion.get(), TaskOutcome::Completed);
    EXPECT_EQ(first.completion.wait_for(0s), std::future_status::timeout);

    external.reservation.reset();
    scheduler.notifyResourcesChanged();
    ASSERT_EQ(first.completion.wait_for(3s), std::future_status::ready);
    EXPECT_EQ(first.completion.get(), TaskOutcome::Completed);
    EXPECT_EQ(budget.snapshot().usedBytes, 0U);
    const auto stats = scheduler.snapshot();
    EXPECT_EQ(stats.completed, 2U);
#ifdef IQSCOPE_PROFILING
    const auto& wait = stats.queueWait[static_cast<std::size_t>(TaskPriority::Visible)];
    const auto& execution = stats.execution[static_cast<std::size_t>(TaskKind::Generic)];
    ASSERT_TRUE(wait.has_value());
    ASSERT_TRUE(execution.has_value());
    EXPECT_EQ(wait->sampleCount, 2U);
    EXPECT_EQ(execution->sampleCount, 2U);
#endif
}

} // namespace
} // namespace iqscope::app
