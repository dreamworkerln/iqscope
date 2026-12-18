#include "iqscope/Version.hpp"

#include <fftw3.h>
#include <gtest/gtest.h>
#include <spdlog/spdlog.h>

TEST(BuildSmoke, CoreVersion) {
    EXPECT_FALSE(iqscope::version().empty());
    EXPECT_EQ(iqscope::version(), iqscope::buildInfo().version);
}

TEST(BuildSmoke, EmbeddedBuildInfo) {
    const auto& build = iqscope::buildInfo();
    EXPECT_FALSE(build.configuration.empty());
    EXPECT_FALSE(build.compiler.empty());
    EXPECT_FALSE(build.compilerVersion.empty());
    EXPECT_EQ(build.cppStandard, "20");
    EXPECT_NE(build.fftwVersion, "unknown");
    EXPECT_FALSE(build.targetArchitecture.empty());
    EXPECT_TRUE(build.buildTimestampUtc.ends_with('Z'));
    EXPECT_TRUE(build.testsEnabled);
    if (build.gitSha == "unknown") {
        EXPECT_EQ(build.gitShortSha, "unknown");
        EXPECT_EQ(build.gitWorktree, iqscope::GitWorktree::Unknown);
    } else {
        EXPECT_TRUE(build.gitSha.size() == 40U || build.gitSha.size() == 64U);
        EXPECT_EQ(build.gitShortSha, build.gitSha.substr(0, 12));
    }
}

TEST(BuildSmoke, FftwSinglePrecisionLinked) { EXPECT_NE(fftwf_version[0], '\0'); }

TEST(BuildSmoke, SpdlogLinked) { EXPECT_NE(spdlog::default_logger(), nullptr); }
