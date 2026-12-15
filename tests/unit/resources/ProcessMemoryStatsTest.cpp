#include "iqscope/resources/ProcessMemoryStats.hpp"

#include <gtest/gtest.h>

#include <sstream>

namespace iqscope::resources {
namespace {

TEST(ProcessMemoryStatsTest, ParsesLinuxCountersInBytes) {
    std::istringstream status("Name:\tiqscope\nVmRSS:\t100 kB\nVmHWM: 120 kB\nRssAnon: 40 kB\n"
                              "RssFile: 60 kB\nVmSize: 200 kB\nVmSwap: 9 kB\n");
    std::istringstream rollup("00400000-00600000 ---p 00000000 00:00 0 [rollup]\n"
                              "Pss: 80 kB\nSwap: 2 kB\nSwapPss: 1 kB\n");
    const auto stats = parseLinuxProcessMemoryStats({.status = status, .rollup = rollup});
    EXPECT_EQ(stats.rssBytes, 100U * 1024U);
    EXPECT_EQ(stats.peakRssBytes, 120U * 1024U);
    EXPECT_EQ(stats.anonymousRssBytes, 40U * 1024U);
    EXPECT_EQ(stats.fileRssBytes, 60U * 1024U);
    EXPECT_EQ(stats.virtualBytes, 200U * 1024U);
    EXPECT_EQ(stats.pssBytes, 80U * 1024U);
    EXPECT_EQ(stats.swapBytes, 2U * 1024U);
}

TEST(ProcessMemoryStatsTest, MissingAndInvalidFieldsAreNotZero) {
    std::istringstream status("VmRSS: -1 kB\nVmHWM: 18446744073709551615 kB\nRssAnon: 4 MB\n"
                              "RssFile: 0 kB\nVmSize: 12kB\nVmSwap: 9 kB\n");
    std::istringstream rollup("Pss: 5 kB junk\n");
    const auto stats = parseLinuxProcessMemoryStats({.status = status, .rollup = rollup});
    EXPECT_FALSE(stats.rssBytes.has_value());
    EXPECT_FALSE(stats.peakRssBytes.has_value());
    EXPECT_FALSE(stats.anonymousRssBytes.has_value());
    EXPECT_EQ(stats.fileRssBytes, 0U);
    EXPECT_FALSE(stats.virtualBytes.has_value());
    EXPECT_FALSE(stats.pssBytes.has_value());
    EXPECT_FALSE(stats.swapBytes.has_value());
}

TEST(ProcessMemoryStatsTest, EmptyProcFilesRemainUnavailable) {
    std::istringstream status;
    std::istringstream rollup;
    const auto stats = parseLinuxProcessMemoryStats({.status = status, .rollup = rollup});
    EXPECT_FALSE(stats.rssBytes.has_value());
    EXPECT_FALSE(stats.peakRssBytes.has_value());
    EXPECT_FALSE(stats.anonymousRssBytes.has_value());
    EXPECT_FALSE(stats.fileRssBytes.has_value());
    EXPECT_FALSE(stats.virtualBytes.has_value());
    EXPECT_FALSE(stats.pssBytes.has_value());
    EXPECT_FALSE(stats.swapBytes.has_value());
}

} // namespace
} // namespace iqscope::resources
