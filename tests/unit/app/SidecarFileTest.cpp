#include "SidecarFile.hpp"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <gtest/gtest.h>

namespace iqscope::app {
namespace {

QByteArray twoSampleSidecar() {
    return R"json({"schema_version":1,"recording":{"sample_count":"2","segments":[{
        "id":"1","first_sample":"0","end_sample":"2","sample_format":"CF32_LE",
        "sample_rate_hz":2500000,"center_frequency_hz":null,"relative_start_ns":"0"}],"gaps":[]},
        "view":{"future":42}})json";
}

bool writeFile(const QString& path, const QByteArray& data) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.flush();
}

bool resizeFile(const QString& path, qint64 bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.resize(bytes);
}

TEST(SidecarFileTest, AppendsSuffixWithoutReplacingRawExtension) {
    EXPECT_EQ(sidecarPathFor(QStringLiteral("/recordings/test.raw")),
              QStringLiteral("/recordings/test.raw.iqscope.json"));
}

TEST(SidecarFileTest, LoadsRecordingAndReportsPartialLastSample) {
    const QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto raw = directory.filePath(QStringLiteral("recording.raw"));
    const QByteArray originalRaw(19, 'a');
    ASSERT_TRUE(writeFile(raw, originalRaw));
    const auto sidecar = sidecarPathFor(raw);
    const auto json = twoSampleSidecar();
    ASSERT_TRUE(writeFile(sidecar, json));
    const auto result = loadSidecarForRawFile(raw);
    const auto* loaded = std::get_if<LoadedSidecar>(&result);
    if (loaded == nullptr) {
        ADD_FAILURE() << "Expected a validated sidecar";
        return;
    }
    EXPECT_EQ(loaded->rawFileBytes, 19U);
    EXPECT_EQ(loaded->trailingBytes, 3U);
    EXPECT_EQ(loaded->document.recording.sampleCount, 2U);
    EXPECT_EQ(loaded->document.original.value(QStringLiteral("view"))
                  .toObject()
                  .value(QStringLiteral("future"))
                  .toInt(),
              42);
    QFile rawFile(raw);
    ASSERT_TRUE(rawFile.open(QIODevice::ReadOnly));
    EXPECT_EQ(rawFile.readAll(), originalRaw);
    QFile metadataFile(sidecar);
    ASSERT_TRUE(metadataFile.open(QIODevice::ReadOnly));
    EXPECT_EQ(metadataFile.readAll(), json);
}

TEST(SidecarFileTest, DistinguishesAbsentRawAndAbsentMetadata) {
    const QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto raw = directory.filePath(QStringLiteral("recording.raw"));
    const auto absent = loadSidecarForRawFile(raw);
    ASSERT_TRUE(std::holds_alternative<SidecarFileError>(absent));
    EXPECT_EQ(std::get<SidecarFileError>(absent), SidecarFileError::RawFileUnavailable);
    ASSERT_TRUE(resizeFile(raw, 0));
    const auto result = loadSidecarForRawFile(raw);
    ASSERT_TRUE(std::holds_alternative<SidecarFileError>(result));
    EXPECT_EQ(std::get<SidecarFileError>(result), SidecarFileError::Missing);
    EXPECT_FALSE(QFile::exists(sidecarPathFor(raw)));
}

TEST(SidecarFileTest, RejectsCountMismatchInBothDirections) {
    const QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto raw = directory.filePath(QStringLiteral("recording.raw"));
    ASSERT_TRUE(writeFile(sidecarPathFor(raw), twoSampleSidecar()));
    for (const qint64 bytes : {8, 24}) {
        ASSERT_TRUE(resizeFile(raw, bytes));
        const auto result = loadSidecarForRawFile(raw);
        ASSERT_TRUE(std::holds_alternative<SidecarFileError>(result));
        EXPECT_EQ(std::get<SidecarFileError>(result), SidecarFileError::SampleCountMismatch);
    }
}

TEST(SidecarFileTest, SupportsEmptyAndLargeSparseRecordings) {
    const QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto raw = directory.filePath(QStringLiteral("recording.raw"));
    const auto sidecar = sidecarPathFor(raw);
    auto json = twoSampleSidecar();
    json.replace("\"2\"", "\"0\"");
    ASSERT_TRUE(resizeFile(raw, 0));
    ASSERT_TRUE(writeFile(sidecar, json));
    const auto empty = loadSidecarForRawFile(raw);
    const auto* emptyRecording = std::get_if<LoadedSidecar>(&empty);
    if (emptyRecording == nullptr) {
        ADD_FAILURE() << "Expected an empty recording";
        return;
    }
    EXPECT_EQ(emptyRecording->rawFileBytes, 0U);
    EXPECT_EQ(emptyRecording->document.recording.sampleCount, 0U);

    constexpr qint64 largeBytes = 40LL * 1024 * 1024 * 1024 + 5;
    json = twoSampleSidecar();
    json.replace("\"2\"", "\"5368709120\"");
    ASSERT_TRUE(resizeFile(raw, largeBytes));
    ASSERT_TRUE(writeFile(sidecar, json));
    const auto large = loadSidecarForRawFile(raw);
    const auto* largeRecording = std::get_if<LoadedSidecar>(&large);
    if (largeRecording == nullptr) {
        ADD_FAILURE() << "Expected a large recording";
        return;
    }
    EXPECT_EQ(largeRecording->rawFileBytes, static_cast<std::uint64_t>(largeBytes));
    EXPECT_EQ(largeRecording->trailingBytes, 5U);
    EXPECT_EQ(largeRecording->document.recording.sampleCount, 5'368'709'120ULL);
}

TEST(SidecarFileTest, PreservesCodecErrorsAndBadFiles) {
    const QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto raw = directory.filePath(QStringLiteral("recording.raw"));
    ASSERT_TRUE(resizeFile(raw, 16));
    const auto sidecar = sidecarPathFor(raw);
    ASSERT_TRUE(writeFile(sidecar, QByteArray("{")));
    auto result = loadSidecarForRawFile(raw);
    ASSERT_TRUE(std::holds_alternative<SidecarError>(result));
    EXPECT_EQ(std::get<SidecarError>(result), SidecarError::MalformedJson);
    ASSERT_TRUE(writeFile(sidecar, QByteArray("{\"schema_version\":2}")));
    result = loadSidecarForRawFile(raw);
    ASSERT_TRUE(std::holds_alternative<SidecarError>(result));
    EXPECT_EQ(std::get<SidecarError>(result), SidecarError::UnsupportedVersion);
    QFile unchanged(sidecar);
    ASSERT_TRUE(unchanged.open(QIODevice::ReadOnly));
    EXPECT_EQ(unchanged.readAll(), QByteArray("{\"schema_version\":2}"));
}

TEST(SidecarFileTest, RejectsDirectoryAndSymlinkAsMetadata) {
    const QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto raw = directory.filePath(QStringLiteral("recording.raw"));
    ASSERT_TRUE(resizeFile(raw, 16));
    const auto sidecar = sidecarPathFor(raw);
    ASSERT_TRUE(QDir().mkdir(sidecar));
    auto result = loadSidecarForRawFile(raw);
    ASSERT_TRUE(std::holds_alternative<SidecarFileError>(result));
    EXPECT_EQ(std::get<SidecarFileError>(result), SidecarFileError::Unreadable);
    ASSERT_TRUE(QDir().rmdir(sidecar));
    const auto target = directory.filePath(QStringLiteral("other.json"));
    ASSERT_TRUE(writeFile(target, twoSampleSidecar()));
    ASSERT_TRUE(QFile::link(target, sidecar));
    result = loadSidecarForRawFile(raw);
    ASSERT_TRUE(std::holds_alternative<SidecarFileError>(result));
    EXPECT_EQ(std::get<SidecarFileError>(result), SidecarFileError::Unreadable);
}

TEST(SidecarFileTest, RejectsOversizedMetadataBeforeParsing) {
    const QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto raw = directory.filePath(QStringLiteral("recording.raw"));
    ASSERT_TRUE(resizeFile(raw, 16));
    ASSERT_TRUE(resizeFile(sidecarPathFor(raw), maxSidecarFileBytes + 1));
    const auto result = loadSidecarForRawFile(raw);
    ASSERT_TRUE(std::holds_alternative<SidecarFileError>(result));
    EXPECT_EQ(std::get<SidecarFileError>(result), SidecarFileError::TooLarge);
}

} // namespace
} // namespace iqscope::app
