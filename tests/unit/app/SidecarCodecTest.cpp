#include "SidecarCodec.hpp"

#include <QJsonArray>
#include <QJsonDocument>

#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <utility>

namespace iqscope::app {
namespace {

QByteArray exampleJson() {
    return R"json({
        "schema_version": 1,
        "recording": {
            "sample_count": "9007199254740995",
            "segments": [
                {"id":"7", "first_sample":"0", "end_sample":"9007199254740993",
                 "sample_format":"CF32_LE", "sample_rate_hz":2500000,
                 "center_frequency_hz":469400000, "relative_start_ns":"-9223372036854775808",
                 "extension":{"value":7}},
                {"id":"8", "first_sample":"9007199254740993", "end_sample":"9007199254740995",
                 "sample_format":"CF32_LE", "sample_rate_hz":1000000,
                 "center_frequency_hz":null, "relative_start_ns":null,
                 "extension":{"value":8}}
            ],
            "gaps":[{"before_segment_id":"8", "lost_samples":null, "duration_ns":"0",
                     "reason":"future"}],
            "device":{"name":"future"}
        },
        "view":{"zoom":42}, "markers":[{"tag":"marker"}], "annotations":[1],
        "future":{"text":"quoted \"id\": and braces { }"}
    })json";
}

QJsonObject encodedObject(const SidecarDocument& document) {
    const auto encoded = encodeSidecar(document);
    const auto* bytes = std::get_if<QByteArray>(&encoded);
    if (bytes == nullptr) {
        ADD_FAILURE() << "Expected successful encoding";
        return {};
    }
    return QJsonDocument::fromJson(*bytes).object();
}

TEST(SidecarCodecTest, RoundTripsExactIntegersAndNulls) {
    const auto decoded = decodeSidecar(exampleJson());
    const auto* doc = std::get_if<SidecarDocument>(&decoded);
    if (doc == nullptr) {
        ADD_FAILURE() << "Expected valid recording";
        return;
    }
    EXPECT_EQ(doc->recording.sampleCount, 9'007'199'254'740'995ULL);
    ASSERT_EQ(doc->recording.segments.size(), 2U);
    EXPECT_EQ(doc->recording.segments.front().range.end.value, 9'007'199'254'740'993ULL);
    EXPECT_EQ(doc->recording.segments.front().relativeStartNs, std::numeric_limits<std::int64_t>::min());
    EXPECT_FALSE(doc->recording.segments.back().metadata.centerFrequencyHz.has_value());
    EXPECT_FALSE(doc->recording.segments.back().relativeStartNs.has_value());
    ASSERT_EQ(doc->recording.gaps.size(), 1U);
    EXPECT_FALSE(doc->recording.gaps.front().lostSamples.has_value());
    EXPECT_EQ(doc->recording.gaps.front().durationNs, 0U);
    EXPECT_FALSE(doc->invalidViewState);
    EXPECT_EQ(encodedObject(*doc), QJsonDocument::fromJson(exampleJson()).object());
}

TEST(SidecarCodecTest, NewDocumentSupportsUint64LimitAndDefaultSections) {
    constexpr auto max = std::numeric_limits<std::uint64_t>::max();
    const SidecarDocument doc{{max, {{{max}, {{0}, {max}}, {1.0, std::nullopt}, 0}}, {}}, {}, false};
    const auto encoded = encodeSidecar(doc);
    const auto* bytes = std::get_if<QByteArray>(&encoded);
    if (bytes == nullptr) {
        ADD_FAILURE() << "Expected valid encoding";
        return;
    }
    const auto decoded = decodeSidecar(*bytes);
    const auto* roundtrip = std::get_if<SidecarDocument>(&decoded);
    if (roundtrip == nullptr) {
        ADD_FAILURE() << "Expected valid decoding";
        return;
    }
    EXPECT_EQ(roundtrip->recording.sampleCount, max);
    EXPECT_EQ(roundtrip->recording.segments.front().id.value, max);
    EXPECT_TRUE(roundtrip->original.value(QStringLiteral("view")).isObject());
    EXPECT_TRUE(roundtrip->original.value(QStringLiteral("markers")).isArray());
    EXPECT_TRUE(roundtrip->original.value(QStringLiteral("annotations")).isArray());
}

TEST(SidecarCodecTest, PreservesExtensionsByIdentityAfterInsertion) {
    auto decoded = decodeSidecar(exampleJson());
    auto* doc = std::get_if<SidecarDocument>(&decoded);
    if (doc == nullptr) {
        ADD_FAILURE() << "Expected valid recording";
        return;
    }
    auto& recording = doc->recording;
    recording.segments.front().range.end.value = 1;
    const io::SignalSegment inserted{{6}, {{1}, {9'007'199'254'740'993ULL}}, {1.0, std::nullopt}, 0};
    recording.segments.insert(recording.segments.begin() + 1, inserted);
    recording.gaps.front().lostSamples = 17;
    const auto root = encodedObject(*doc);
    const auto layout = root.value(QStringLiteral("recording")).toObject();
    const auto segments = layout.value(QStringLiteral("segments")).toArray();
    ASSERT_EQ(segments.size(), 3);
    EXPECT_FALSE(segments.at(1).toObject().contains(QStringLiteral("extension")));
    EXPECT_EQ(segments.at(2).toObject().value(QStringLiteral("extension")).toObject(),
              doc->original.value(QStringLiteral("recording"))
                  .toObject()
                  .value(QStringLiteral("segments"))
                  .toArray()
                  .at(1)
                  .toObject()
                  .value(QStringLiteral("extension"))
                  .toObject());
    const auto gap = layout.value(QStringLiteral("gaps")).toArray().at(0).toObject();
    EXPECT_EQ(gap.value(QStringLiteral("reason")).toString(), QStringLiteral("future"));
    EXPECT_EQ(gap.value(QStringLiteral("lost_samples")).toString(), QStringLiteral("17"));
    for (const auto* field : {"view", "markers", "annotations", "future"}) {
        const auto key = QString::fromLatin1(field);
        EXPECT_EQ(root.value(key), doc->original.value(key));
    }
    EXPECT_EQ(layout.value(QStringLiteral("device")),
              doc->original.value(QStringLiteral("recording")).toObject().value(QStringLiteral("device")));
}

TEST(SidecarCodecTest, RejectsMalformedAndUnsupportedDocuments) {
    for (const auto* json : {"{\"schema_version\":", "[]"}) {
        const auto decoded = decodeSidecar(json);
        const auto* error = std::get_if<SidecarError>(&decoded);
        ASSERT_NE(error, nullptr);
        EXPECT_EQ(*error, SidecarError::MalformedJson);
    }
    for (const auto* json : {"{}", R"({"schema_version":2})", R"({"schema_version":"1"})"}) {
        const auto decoded = decodeSidecar(json);
        const auto* error = std::get_if<SidecarError>(&decoded);
        ASSERT_NE(error, nullptr);
        EXPECT_EQ(*error, SidecarError::UnsupportedVersion);
    }
}

TEST(SidecarCodecTest, RejectsDuplicateKeysIncludingEscapedAndNestedKeys) {
    for (const auto* json :
         {R"({"schema_version":1,"schema_version":1})", R"({"schema_version":1,"schema_\u0076ersion":1})",
          R"({"future":[{"x":1,"\u0078":2}],"schema_version":1})"}) {
        const auto decoded = decodeSidecar(json);
        const auto* error = std::get_if<SidecarError>(&decoded);
        ASSERT_NE(error, nullptr);
        EXPECT_EQ(*error, SidecarError::DuplicateKey);
    }
}

TEST(SidecarCodecTest, RejectsWrongTypesMissingRequiredFieldsAndInvalidLayout) {
    const std::array<std::pair<const char*, const char*>, 6> replacements{{
        {R"("sample_count": "9007199254740995")", R"("sample_count": 9007199254740995)"},
        {R"("id":"7")", R"("id":"07")"},
        {R"("sample_format":"CF32_LE")", R"("sample_format":"CI16_LE")"},
        {R"("sample_rate_hz":2500000)", R"("sample_rate_hz":0)"},
        {R"("center_frequency_hz":null,)", ""},
        {R"("first_sample":"0")", R"("first_sample":"1")"},
    }};
    for (const auto& [before, after] : replacements) {
        auto json = exampleJson();
        ASSERT_TRUE(json.contains(before));
        json.replace(before, after);
        const auto decoded = decodeSidecar(json);
        const auto* error = std::get_if<SidecarError>(&decoded);
        ASSERT_NE(error, nullptr);
        EXPECT_EQ(*error, SidecarError::InvalidRecording) << before;
    }
}

TEST(SidecarCodecTest, InvalidViewDoesNotDiscardRecordingOrSilentlyEraseView) {
    auto json = exampleJson();
    json.replace(R"("view":{"zoom":42})", R"("view":17)");
    const auto decoded = decodeSidecar(json);
    const auto* doc = std::get_if<SidecarDocument>(&decoded);
    if (doc == nullptr) {
        ADD_FAILURE() << "Recording should remain usable";
        return;
    }
    EXPECT_TRUE(doc->invalidViewState);
    EXPECT_EQ(encodedObject(*doc).value(QStringLiteral("view")).toInt(), 17);
}

TEST(SidecarCodecTest, RejectsInvalidRecordingOnEncode) {
    const SidecarDocument doc{};
    const auto result = encodeSidecar(doc);
    const auto* error = std::get_if<SidecarError>(&result);
    ASSERT_NE(error, nullptr);
    EXPECT_EQ(*error, SidecarError::InvalidRecording);
}

} // namespace
} // namespace iqscope::app
