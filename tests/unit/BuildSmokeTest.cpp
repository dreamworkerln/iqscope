#include "iqscope/Version.hpp"

#include <fftw3.h>
#include <gtest/gtest.h>
#include <spdlog/spdlog.h>

TEST(BuildSmoke, CoreVersion) {
    EXPECT_FALSE(iqscope::version().empty());
}

TEST(BuildSmoke, FftwSinglePrecisionLinked) {
    EXPECT_NE(fftwf_version[0], '\0');
}

TEST(BuildSmoke, SpdlogLinked) {
    EXPECT_NE(spdlog::default_logger(), nullptr);
}
