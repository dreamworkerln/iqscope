#include "RecordingMetadataStore.hpp"

#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <gtest/gtest.h>

namespace iqscope::app {
namespace {

bool writeFile(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.flush();
}

QByteArray readFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

io::SidecarRecording recording() { return {2, {{{1}, {{0}, {2}}, {2'500'000.0, std::nullopt}, 0}}, {}}; }

QByteArray existingSidecar() {
    return R"json({"schema_version":1,"recording":{"sample_count":"2","segments":[{
        "id":"1","first_sample":"0","end_sample":"2","sample_format":"CF32_LE",
        "sample_rate_hz":2500000,"center_frequency_hz":null,"relative_start_ns":"0",
        "extension":"keep"}],"gaps":[]},"view":{"future":42},"future_root":true})json";
}

bool succeeded(const MetadataStoreResult& result) { return std::holds_alternative<std::monostate>(result); }

TEST(RecordingMetadataStoreTest, CreatesExplicitlyAndSavesSectionsWithoutChangingRaw) {
    const QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto raw = directory.filePath(QStringLiteral("test.raw"));
    const QByteArray originalRaw(19, 'a');
    ASSERT_TRUE(writeFile(raw, originalRaw));
    const auto sidecar = sidecarPathFor(raw);
    RecordingMetadataStore store(raw);
    EXPECT_EQ(store.load(), MetadataStoreResult{SidecarFileError::Missing});
    EXPECT_EQ(store.save(), MetadataStoreResult{MetadataStoreError::NotInitialized});
    ASSERT_TRUE(succeeded(store.initializeNew(recording())));
    EXPECT_TRUE(store.dirty());
    EXPECT_FALSE(QFile::exists(sidecar));
    ASSERT_TRUE(succeeded(store.patchView({{QStringLiteral("zoom"), 4}})));
    ASSERT_TRUE(succeeded(store.replaceMarkers(QJsonArray{QStringLiteral("marker")})));
    ASSERT_TRUE(succeeded(store.replaceAnnotations(QJsonArray{QStringLiteral("annotation")})));
    ASSERT_TRUE(succeeded(store.save()));
    EXPECT_FALSE(store.dirty());
    RecordingMetadataStore reopened(raw);
    ASSERT_TRUE(succeeded(reopened.load()));
    const auto state = reopened.snapshot();
    if (!state) {
        ADD_FAILURE() << "Expected loaded metadata";
        return;
    }
    EXPECT_EQ(state->recording.sampleCount, 2U);
    EXPECT_EQ(state->original.value(QStringLiteral("view")).toObject().value(QStringLiteral("zoom")),
              QJsonValue(4));
    EXPECT_EQ(state->original.value(QStringLiteral("markers")).toArray(),
              QJsonArray{QStringLiteral("marker")});
    EXPECT_EQ(state->original.value(QStringLiteral("annotations")).toArray(),
              QJsonArray{QStringLiteral("annotation")});
    EXPECT_EQ(readFile(raw), originalRaw);
}

TEST(RecordingMetadataStoreTest, UpdatesIndependentSectionsAndPreservesExtensions) {
    const QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto raw = directory.filePath(QStringLiteral("test.raw"));
    ASSERT_TRUE(writeFile(raw, QByteArray(16, 'a')));
    const auto path = sidecarPathFor(raw);
    ASSERT_TRUE(writeFile(path, existingSidecar()));
    RecordingMetadataStore store(raw);
    ASSERT_TRUE(succeeded(store.load()));
    EXPECT_FALSE(store.dirty());
    ASSERT_TRUE(succeeded(store.save()));
    EXPECT_EQ(readFile(path), existingSidecar());
    auto updated = recording();
    updated.segments.front().metadata.sampleRateHz = 1'000'000.0;
    ASSERT_TRUE(succeeded(store.patchView({{QStringLiteral("zoom"), 4}})));
    ASSERT_TRUE(succeeded(store.updateRecording(updated)));
    ASSERT_TRUE(succeeded(store.save()));
    ASSERT_TRUE(succeeded(store.patchView({{QStringLiteral("zoom"), 8}})));
    ASSERT_TRUE(succeeded(store.save()));
    const auto state = store.snapshot();
    if (!state) {
        ADD_FAILURE() << "Expected saved metadata";
        return;
    }
    EXPECT_DOUBLE_EQ(state->recording.segments.front().metadata.sampleRateHz, 1'000'000.0);
    const auto view = state->original.value(QStringLiteral("view")).toObject();
    EXPECT_EQ(view.value(QStringLiteral("future")), QJsonValue(42));
    EXPECT_EQ(view.value(QStringLiteral("zoom")), QJsonValue(8));
    EXPECT_TRUE(state->original.value(QStringLiteral("future_root")).toBool());
    const auto segments = state->original.value(QStringLiteral("recording"))
                              .toObject()
                              .value(QStringLiteral("segments"))
                              .toArray();
    EXPECT_EQ(segments.at(0).toObject().value(QStringLiteral("extension")),
              QJsonValue(QStringLiteral("keep")));
}

TEST(RecordingMetadataStoreTest, RefusesCreationOverDamagedOrUnsupportedMetadata) {
    const QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto raw = directory.filePath(QStringLiteral("test.raw"));
    ASSERT_TRUE(writeFile(raw, QByteArray(16, 'a')));
    const auto path = sidecarPathFor(raw);
    for (const QByteArray& bytes : {QByteArray("{"), QByteArray("{\"schema_version\":2}")}) {
        ASSERT_TRUE(writeFile(path, bytes));
        RecordingMetadataStore store(raw);
        EXPECT_TRUE(std::holds_alternative<SidecarError>(store.load()));
        EXPECT_TRUE(std::holds_alternative<SidecarError>(store.initializeNew(recording())));
        EXPECT_EQ(store.save(), MetadataStoreResult{MetadataStoreError::NotInitialized});
        EXPECT_EQ(readFile(path), bytes);
    }
}

TEST(RecordingMetadataStoreTest, RefusesOverwriteWhenDestinationAppearsOrChanges) {
    const QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto raw = directory.filePath(QStringLiteral("test.raw"));
    ASSERT_TRUE(writeFile(raw, QByteArray(16, 'a')));
    const auto path = sidecarPathFor(raw);
    RecordingMetadataStore newStore(raw);
    ASSERT_TRUE(succeeded(newStore.initializeNew(recording())));
    ASSERT_TRUE(writeFile(path, existingSidecar()));
    EXPECT_EQ(newStore.save(), MetadataStoreResult{MetadataStoreError::DestinationChanged});
    EXPECT_TRUE(newStore.dirty());
    EXPECT_EQ(readFile(path), existingSidecar());
    RecordingMetadataStore loadedStore(raw);
    ASSERT_TRUE(succeeded(loadedStore.load()));
    ASSERT_TRUE(succeeded(loadedStore.patchView({{QStringLiteral("zoom"), 4}})));
    const auto external = existingSidecar() + '\n';
    ASSERT_TRUE(writeFile(path, external));
    EXPECT_EQ(loadedStore.save(), MetadataStoreResult{MetadataStoreError::DestinationChanged});
    EXPECT_TRUE(loadedStore.dirty());
    EXPECT_EQ(readFile(path), external);
    ASSERT_TRUE(QFile::remove(path));
    EXPECT_EQ(loadedStore.save(), MetadataStoreResult{MetadataStoreError::DestinationChanged});
    EXPECT_FALSE(QFile::exists(path));
}

TEST(RecordingMetadataStoreTest, RefusesRawSizeChangesIncludingPartialSamples) {
    const QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto raw = directory.filePath(QStringLiteral("test.raw"));
    ASSERT_TRUE(writeFile(raw, QByteArray(16, 'a')));
    RecordingMetadataStore store(raw);
    ASSERT_TRUE(succeeded(store.initializeNew(recording())));
    ASSERT_TRUE(writeFile(raw, QByteArray(17, 'b')));
    EXPECT_EQ(store.save(), MetadataStoreResult{MetadataStoreError::RawSizeChanged});
    EXPECT_TRUE(store.dirty());
    EXPECT_FALSE(QFile::exists(sidecarPathFor(raw)));
}

TEST(RecordingMetadataStoreTest, RejectsInvalidRecordingUpdateAndKeepsPreviousState) {
    const QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto raw = directory.filePath(QStringLiteral("test.raw"));
    ASSERT_TRUE(writeFile(raw, QByteArray(16, 'a')));
    RecordingMetadataStore store(raw);
    ASSERT_TRUE(succeeded(store.initializeNew(recording())));
    ASSERT_TRUE(succeeded(store.save()));
    auto invalid = recording();
    invalid.segments.clear();
    EXPECT_EQ(store.updateRecording(invalid), MetadataStoreResult{SidecarError::InvalidRecording});
    EXPECT_FALSE(store.dirty());
    const auto state = store.snapshot();
    if (!state) {
        ADD_FAILURE() << "Expected existing metadata";
        return;
    }
    EXPECT_EQ(state->recording.segments.size(), 1U);
}

TEST(RecordingMetadataStoreTest, PreservesInvalidViewInsteadOfImplicitlyReplacingIt) {
    const QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto raw = directory.filePath(QStringLiteral("test.raw"));
    ASSERT_TRUE(writeFile(raw, QByteArray(16, 'a')));
    auto json = existingSidecar();
    json.replace("{\"future\":42}", "17");
    ASSERT_TRUE(writeFile(sidecarPathFor(raw), json));
    RecordingMetadataStore store(raw);
    ASSERT_TRUE(succeeded(store.load()));
    EXPECT_EQ(store.patchView({{QStringLiteral("zoom"), 4}}),
              MetadataStoreResult{MetadataStoreError::InvalidView});
    ASSERT_TRUE(succeeded(store.replaceMarkers(QJsonArray{QStringLiteral("marker")})));
    ASSERT_TRUE(succeeded(store.save()));
    const auto state = store.snapshot();
    if (!state) {
        ADD_FAILURE() << "Expected metadata despite invalid view";
        return;
    }
    EXPECT_TRUE(state->invalidViewState);
    EXPECT_EQ(state->original.value(QStringLiteral("view")), QJsonValue(17));
}

TEST(RecordingMetadataStoreTest, RejectsOversizedSaveAndKeepsOriginalBytes) {
    const QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto raw = directory.filePath(QStringLiteral("test.raw"));
    ASSERT_TRUE(writeFile(raw, QByteArray(16, 'a')));
    const auto path = sidecarPathFor(raw);
    ASSERT_TRUE(writeFile(path, existingSidecar()));
    RecordingMetadataStore store(raw);
    ASSERT_TRUE(succeeded(store.load()));
    ASSERT_TRUE(succeeded(
        store.patchView({{QStringLiteral("large"),
                          QString(static_cast<qsizetype>(maxSidecarFileBytes), QLatin1Char('a'))}})));
    EXPECT_EQ(store.save(), MetadataStoreResult{SidecarFileError::TooLarge});
    EXPECT_TRUE(store.dirty());
    EXPECT_EQ(readFile(path), existingSidecar());
}

TEST(RecordingMetadataStoreTest, KeepsOriginalFileWhenAtomicWriteCannotOpen) {
    const QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto raw = directory.filePath(QStringLiteral("test.raw"));
    ASSERT_TRUE(writeFile(raw, QByteArray(16, 'a')));
    const auto path = sidecarPathFor(raw);
    ASSERT_TRUE(writeFile(path, existingSidecar()));
    RecordingMetadataStore store(raw);
    ASSERT_TRUE(succeeded(store.load()));
    ASSERT_TRUE(succeeded(store.patchView({{QStringLiteral("zoom"), 4}})));
    const auto originalPermissions = QFile::permissions(directory.path());
    ASSERT_TRUE(QFile::setPermissions(directory.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    if (QFileInfo(directory.path()).isWritable()) {
        ASSERT_TRUE(QFile::setPermissions(directory.path(), originalPermissions));
        GTEST_SKIP() << "Effective credentials can write to a read-only directory";
    }
    const auto result = store.save();
    ASSERT_TRUE(QFile::setPermissions(directory.path(), originalPermissions));
    EXPECT_EQ(result, MetadataStoreResult{MetadataStoreError::WriteFailed});
    EXPECT_TRUE(store.dirty());
    EXPECT_EQ(readFile(path), existingSidecar());
    ASSERT_TRUE(succeeded(store.save()));
    EXPECT_FALSE(store.dirty());
}

} // namespace
} // namespace iqscope::app
