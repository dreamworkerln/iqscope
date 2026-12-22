#include "iqscope/io/GqrxFilename.hpp"

#include <gtest/gtest.h>

#include <array>
#include <string_view>

namespace iqscope::io {
namespace {

TEST(GqrxFilenameTest, ExtractsHzHintsForViewerScenario) {
    const auto hints = parseGqrxFilename("gqrx_20261209_134500_469400000_2500000_fc.raw");
    if (!hints.has_value()) {
        ADD_FAILURE() << "Expected GQRX filename hints";
        return;
    }
    EXPECT_DOUBLE_EQ(hints->sampleRateHz, 2'500'000.0);
    EXPECT_DOUBLE_EQ(hints->centerFrequencyHz, 469'400'000.0);
    EXPECT_EQ(hints->suggestedFormat, SampleFormat::Cf32Le);
}

TEST(GqrxFilenameTest, ReadsFrequencyAndRateBeforeUserNotes) {
    constexpr std::array annotated{
        std::string_view{"gqrx_20261207_123007_469400000_2500000_fc_bw500_sf12.raw"},
        std::string_view{"gqrx_20261207_135041_469400000_2500000_fc_bw62_5_sf7.raw"},
        std::string_view{"gqrx_20261207_122918_469400000_2500000_fc._bw500_sf7.raw"},
        std::string_view{"gqrx_20261207_135432_469400000_2500000_fc._bw41_7_sf7.raw"}};
    for (const auto name : annotated) {
        const auto hints = parseGqrxFilename(name);
        if (!hints) {
            FAIL() << name;
        }
        EXPECT_DOUBLE_EQ(hints->sampleRateHz, 2'500'000.0);
        EXPECT_DOUBLE_EQ(hints->centerFrequencyHz, 469'400'000.0);
        EXPECT_EQ(hints->suggestedFormat, SampleFormat::Cf32Le);
    }
}

TEST(GqrxFilenameTest, RejectsInvalidTagOrPathEvenWithUserNotes) {
    constexpr std::array invalid{
        std::string_view{"gqrx_20261207_135432_469324000_2500000_fcx_bw41_7.raw"},
        std::string_view{"gqrx_20261207_135432_469324000_2500000_fc._.raw"},
        std::string_view{"gqrx_20261207_135432_469324000_2500000_fc_note/other.raw"},
        std::string_view{"gqrx_20261207_135432_469324000_2500000_extra_fc_note.raw"},
        std::string_view{"gqrx_20261207_135432_469324000_0_fc_note.raw"}};
    for (const auto name : invalid) {
        EXPECT_FALSE(parseGqrxFilename(name).has_value()) << name;
    }
}

TEST(GqrxFilenameTest, AcceptsZeroAndSignedCenter) {
    const auto zero = parseGqrxFilename("gqrx_20240229_000000_0_1_fc.raw");
    if (!zero.has_value()) {
        ADD_FAILURE() << "Expected GQRX filename hints";
        return;
    }
    EXPECT_DOUBLE_EQ(zero->centerFrequencyHz, 0.0);
    const auto negative = parseGqrxFilename("gqrx_20240229_235959_-100_2000000_fc.raw");
    if (!negative.has_value()) {
        ADD_FAILURE() << "Expected GQRX filename hints";
        return;
    }
    EXPECT_DOUBLE_EQ(negative->centerFrequencyHz, -100.0);
}

TEST(GqrxFilenameTest, RejectsUnknownAndMalformedNames) {
    constexpr std::array<std::string_view, 11> names{"",
                                                     "recording.raw",
                                                     "gqrx_fc.raw",
                                                     "gqrx__fc.raw",
                                                     "gqrx_20261209_134500_469400000_fc.raw",
                                                     "gqrx_20261209_134500_469400000_2500000_fc.sigmf-data",
                                                     "gqrx_20261209_134500_469400000_2500000_sc.raw",
                                                     "gqrx_20261209_134500_469400000_2500000_fc.raw.bak",
                                                     "/tmp/gqrx_20261209_134500_469400000_2500000_fc.raw",
                                                     "gqrx_20261209_134500_469400000_2500000_extra_fc.raw",
                                                     "gqrx_20261209_134500__2500000_fc.raw"};
    for (const auto name : names) {
        EXPECT_FALSE(parseGqrxFilename(name).has_value()) << name;
    }
}

TEST(GqrxFilenameTest, RejectsInvalidDateAndTime) {
    constexpr std::array<std::string_view, 6> names{
        "gqrx_20230229_134500_469400000_2500000_fc.raw", "gqrx_20261301_134500_469400000_2500000_fc.raw",
        "gqrx_20261200_134500_469400000_2500000_fc.raw", "gqrx_20261209_240000_469400000_2500000_fc.raw",
        "gqrx_20261209_136000_469400000_2500000_fc.raw", "gqrx_20261209_134560_469400000_2500000_fc.raw"};
    for (const auto name : names) {
        EXPECT_FALSE(parseGqrxFilename(name).has_value()) << name;
    }
}

TEST(GqrxFilenameTest, RejectsInvalidOrInexactHz) {
    constexpr std::array<std::string_view, 8> names{
        "gqrx_20261209_134500_469400000_0_fc.raw",
        "gqrx_20261209_134500_469400000_-1_fc.raw",
        "gqrx_20261209_134500_469.4_2500000_fc.raw",
        "gqrx_20261209_134500_469400000_2e6_fc.raw",
        "gqrx_20261209_134500_469400000_2500000x_fc.raw",
        "gqrx_20261209_134500_469400000_ 2500000_fc.raw",
        "gqrx_20261209_134500_9007199254740993_2500000_fc.raw",
        "gqrx_20261209_134500_469400000_9223372036854775808_fc.raw"};
    for (const auto name : names) {
        EXPECT_FALSE(parseGqrxFilename(name).has_value()) << name;
    }
}

TEST(GqrxFilenameTest, AcceptsExactIntegerBoundary) {
    const auto hints = parseGqrxFilename("gqrx_20261209_134500_9007199254740992_1_fc.raw");
    if (!hints.has_value()) {
        ADD_FAILURE() << "Expected GQRX filename hints";
        return;
    }
    EXPECT_DOUBLE_EQ(hints->centerFrequencyHz, 9'007'199'254'740'992.0);
}

} // namespace
} // namespace iqscope::io
