#include "iqscope/fft/StftGrid.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <stdexcept>

namespace {
using iqscope::coordinates::SamplePosition;
using iqscope::fft::StftFrameRange;
using iqscope::fft::StftGrid;
using iqscope::io::SampleRange;

TEST(StftGrid, OverlapAndExactCenters) {
    const StftGrid grid({{100}, {120}}, {.windowSize = 6, .hopSize = 4});
    EXPECT_EQ(grid.frameCount(), 4U);
    EXPECT_EQ(grid.segment(), (SampleRange{{100}, {120}}));
    EXPECT_EQ(grid.windowSize(), 6U);
    EXPECT_EQ(grid.hopSize(), 4U);
    EXPECT_FALSE(grid.sparse());
    EXPECT_EQ(grid.frameSamples(3), (SampleRange{{112}, {118}}));
    EXPECT_EQ(grid.frameCenter(3), (SamplePosition{{114}, true}));
    EXPECT_THROW((void)grid.frameSamples(4), std::out_of_range);
    const StftGrid odd({{100}, {120}}, {.windowSize = 5, .hopSize = 5});
    EXPECT_EQ(odd.frameCenter(3), (SamplePosition{{117}, false}));
    EXPECT_EQ(odd.frameSamples(3).end.value, 120U);
}

TEST(StftGrid, SparseGapsAndSegmentTail) {
    const StftGrid grid({{100}, {130}}, {.windowSize = 4, .hopSize = 10});
    EXPECT_TRUE(grid.sparse());
    EXPECT_EQ(grid.frameCount(), 3U);
    EXPECT_EQ(grid.intersecting({{104}, {110}}).count(), 0U);
    EXPECT_EQ(grid.intersecting({{103}, {111}}), (StftFrameRange{0, 2}));
    EXPECT_EQ(grid.intersecting({{124}, {130}}).count(), 0U);
    EXPECT_EQ(grid.frameSamples(2), (SampleRange{{120}, {124}}));
}

TEST(StftGrid, QueriesPreserveFullWindowsAndOrigin) {
    const StftGrid grid({{100}, {120}}, {.windowSize = 6, .hopSize = 4});
    EXPECT_EQ(grid.intersecting({{105}, {109}}), (StftFrameRange{0, 3}));
    EXPECT_EQ(grid.containedIn({{105}, {109}}).count(), 0U);
    EXPECT_EQ(grid.containedIn({{105}, {119}}), (StftFrameRange{2, 4}));
    EXPECT_EQ(grid.intersecting({{0}, {100}}).count(), 0U);
    EXPECT_EQ(grid.intersecting({{120}, {130}}).count(), 0U);
    EXPECT_EQ(grid.intersecting({{107}, {107}}).count(), 0U);
    EXPECT_EQ(grid.containedIn({{0}, {130}}), (StftFrameRange{0, 4}));
}

TEST(StftGrid, ShortEmptyAndGrowingSegments) {
    const StftGrid empty({{8}, {8}}, {.windowSize = 4, .hopSize = 1});
    const StftGrid shortGrid({{8}, {11}}, {.windowSize = 4, .hopSize = 1});
    EXPECT_EQ(empty.frameCount(), 0U);
    EXPECT_EQ(shortGrid.frameCount(), 0U);
    EXPECT_THROW((void)shortGrid.frameCenter(0), std::out_of_range);
    const StftGrid grid({{8}, {30}}, {.windowSize = 4, .hopSize = 3});
    EXPECT_EQ(grid.containedIn({{8}, {11}}).count(), 0U);
    EXPECT_EQ(grid.containedIn({{8}, {12}}), (StftFrameRange{0, 1}));
    EXPECT_EQ(grid.containedIn({{8}, {15}}), (StftFrameRange{0, 2}));
}

TEST(StftGrid, MaximumCoordinatesAndHop) {
    constexpr auto max = std::numeric_limits<std::uint64_t>::max();
    const StftGrid grid({{0}, {max}}, {.windowSize = 1, .hopSize = 1});
    EXPECT_EQ(grid.frameCount(), max);
    EXPECT_EQ(grid.frameSamples(max - 1), (SampleRange{{max - 1}, {max}}));
    EXPECT_EQ(grid.intersecting({{max - 1}, {max}}), (StftFrameRange{max - 1, max}));
    EXPECT_EQ(grid.containedIn({{0}, {max}}), (StftFrameRange{0, max}));
    const StftGrid sparse({{max - 20}, {max}}, {.windowSize = 4, .hopSize = max});
    EXPECT_EQ(sparse.frameCount(), 1U);
    EXPECT_EQ(sparse.frameCenter(0), (SamplePosition{{max - 19}, true}));
    EXPECT_EQ(sparse.intersecting({{max - 1}, {max}}).count(), 0U);
    EXPECT_THROW((void)sparse.frameSamples(max), std::out_of_range);
}

TEST(StftGrid, RejectsInvalidParameters) {
    EXPECT_THROW((void)StftGrid({{4}, {3}}, {.windowSize = 1, .hopSize = 1}), std::invalid_argument);
    EXPECT_THROW((void)StftGrid({{0}, {3}}, {.windowSize = 0, .hopSize = 1}), std::invalid_argument);
    EXPECT_THROW((void)StftGrid({{0}, {3}}, {.windowSize = 1, .hopSize = 0}), std::invalid_argument);
    const auto max = std::numeric_limits<std::uint64_t>::max();
    EXPECT_THROW((void)StftGrid({{0}, {3}}, {.windowSize = max, .hopSize = 1}),
                 std::invalid_argument);
    const StftGrid grid({{0}, {10}}, {.windowSize = 1, .hopSize = 1});
    EXPECT_THROW((void)grid.intersecting({{2}, {1}}), std::invalid_argument);
    EXPECT_THROW((void)grid.containedIn({{2}, {1}}), std::invalid_argument);
}

// Compare closed-form queries against a brute-force reference across small grids.
TEST(StftGrid, ExhaustiveSmallGridQueries) {
    for (std::uint64_t size = 1; size <= 8; ++size) {
        for (std::uint64_t hop = 1; hop <= 10; ++hop) {
            const StftGrid grid({{3}, {17}}, {.windowSize = size, .hopSize = hop});
            for (std::uint64_t first = 0; first <= 19; ++first) {
                for (std::uint64_t end = first; end <= 19; ++end) {
                    const auto overlap = grid.intersecting({{first}, {end}});
                    const auto contained = grid.containedIn({{first}, {end}});
                    for (std::uint64_t k = 0; k < grid.frameCount(); ++k) {
                        const auto samples = grid.frameSamples(k);
                        EXPECT_EQ(k >= overlap.first && k < overlap.end,
                                  first < end && samples.first.value < end && first < samples.end.value);
                        EXPECT_EQ(k >= contained.first && k < contained.end,
                                  first <= samples.first.value && samples.end.value <= end);
                    }
                }
            }
        }
    }
}
} // namespace
