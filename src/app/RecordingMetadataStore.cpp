#include "RecordingMetadataStore.hpp"

#include <QFileInfo>
#include <QSaveFile>

#include <utility>

namespace iqscope::app {
namespace {

std::optional<std::uint64_t> rawFileSize(const QString& path) {
    const QFileInfo info(path);
    if (!info.isFile() || info.size() < 0) {
        return std::nullopt;
    }
    return static_cast<std::uint64_t>(info.size());
}

MetadataStoreResult checkRecording(const io::SidecarRecording& recording, std::uint64_t rawBytes) {
    if (io::validateSidecarRecording(recording) != io::LayoutError::None) {
        return SidecarError::InvalidRecording;
    }
    if (recording.sampleCount != rawBytes / io::cf32LeSampleBytes) {
        return SidecarFileError::SampleCountMismatch;
    }
    return std::monostate{};
}

MetadataStoreResult writeAtomically(const QString& path, const QByteArray& bytes) {
    if (bytes.size() > maxSidecarFileBytes) {
        return SidecarFileError::TooLarge;
    }
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) {
        return MetadataStoreError::WriteFailed;
    }
    if (file.write(bytes) != bytes.size()) {
        file.cancelWriting();
        return MetadataStoreError::WriteFailed;
    }
    if (!file.commit()) {
        return MetadataStoreError::WriteFailed;
    }
    return std::monostate{};
}

} // namespace

RecordingMetadataStore::RecordingMetadataStore(const QString& rawPath)
    : rawPath_(QFileInfo(rawPath).absoluteFilePath()) {}

MetadataStoreResult RecordingMetadataStore::load() {
    if (state_) {
        return MetadataStoreError::AlreadyInitialized;
    }
    auto result = loadSidecarForRawFile(rawPath_);
    if (const auto* error = std::get_if<SidecarFileError>(&result)) {
        return *error;
    }
    if (const auto* error = std::get_if<SidecarError>(&result)) {
        return *error;
    }
    auto& loaded = std::get<LoadedSidecar>(result);
    state_.emplace(State{std::move(loaded.document), loaded.rawFileBytes, std::move(loaded.originalBytes),
                         false});
    return std::monostate{};
}

MetadataStoreResult RecordingMetadataStore::initializeNew(io::SidecarRecording recording) {
    if (state_) {
        return MetadataStoreError::AlreadyInitialized;
    }
    const auto result = loadSidecarForRawFile(rawPath_);
    if (const auto* error = std::get_if<SidecarError>(&result)) {
        return *error;
    }
    const auto* fileError = std::get_if<SidecarFileError>(&result);
    if (fileError == nullptr) {
        return MetadataStoreError::DestinationChanged;
    }
    if (*fileError != SidecarFileError::Missing) {
        return *fileError;
    }
    const auto rawBytes = rawFileSize(rawPath_);
    if (!rawBytes) {
        return SidecarFileError::RawFileUnavailable;
    }
    const auto validation = checkRecording(recording, *rawBytes);
    if (!std::holds_alternative<std::monostate>(validation)) {
        return validation;
    }
    QJsonObject envelope;
    envelope.insert(QStringLiteral("schema_version"), io::sidecarSchemaVersion);
    envelope.insert(QStringLiteral("view"), QJsonObject{});
    envelope.insert(QStringLiteral("markers"), QJsonArray{});
    envelope.insert(QStringLiteral("annotations"), QJsonArray{});
    state_.emplace(State{SidecarDocument{std::move(recording), std::move(envelope), false}, *rawBytes,
                         std::nullopt, true});
    return std::monostate{};
}

std::optional<SidecarDocument> RecordingMetadataStore::snapshot() const {
    if (!state_) {
        return std::nullopt;
    }
    return state_->document;
}

bool RecordingMetadataStore::dirty() const noexcept {
    return state_.has_value() && state_->dirty;
}

MetadataStoreResult RecordingMetadataStore::updateRecording(io::SidecarRecording recording) {
    if (!state_) {
        return MetadataStoreError::NotInitialized;
    }
    const auto validation = checkRecording(recording, state_->rawFileBytes);
    if (!std::holds_alternative<std::monostate>(validation)) {
        return validation;
    }
    state_->document.recording = std::move(recording);
    state_->dirty = true;
    return std::monostate{};
}

MetadataStoreResult RecordingMetadataStore::patchView(const QJsonObject& changes) {
    if (!state_) {
        return MetadataStoreError::NotInitialized;
    }
    const auto existing = state_->document.original.value(QStringLiteral("view"));
    if (!existing.isObject()) {
        return MetadataStoreError::InvalidView;
    }
    auto view = existing.toObject();
    for (auto it = changes.constBegin(); it != changes.constEnd(); ++it) {
        view.insert(it.key(), it.value());
    }
    state_->document.original.insert(QStringLiteral("view"), view);
    state_->dirty = true;
    return std::monostate{};
}

void RecordingMetadataStore::refreshViewValidity(SidecarDocument& document) {
    const auto& root = document.original;
    document.invalidViewState = !root.value(QStringLiteral("view")).isObject() ||
                                !root.value(QStringLiteral("markers")).isArray() ||
                                !root.value(QStringLiteral("annotations")).isArray();
}

MetadataStoreResult RecordingMetadataStore::replaceCollection(const QString& key, const QJsonArray& values) {
    if (!state_) {
        return MetadataStoreError::NotInitialized;
    }
    state_->document.original.insert(key, values);
    refreshViewValidity(state_->document);
    state_->dirty = true;
    return std::monostate{};
}

MetadataStoreResult RecordingMetadataStore::replaceMarkers(const QJsonArray& markers) {
    return replaceCollection(QStringLiteral("markers"), markers);
}

MetadataStoreResult RecordingMetadataStore::replaceAnnotations(const QJsonArray& annotations) {
    return replaceCollection(QStringLiteral("annotations"), annotations);
}

MetadataStoreResult RecordingMetadataStore::checkDestination(const State& state) const {
    const auto rawBytes = rawFileSize(rawPath_);
    if (!rawBytes || *rawBytes != state.rawFileBytes) {
        return MetadataStoreError::RawSizeChanged;
    }
    const auto current = loadSidecarForRawFile(rawPath_);
    if (const auto* loaded = std::get_if<LoadedSidecar>(&current)) {
        if (loaded->rawFileBytes != state.rawFileBytes) {
            return MetadataStoreError::RawSizeChanged;
        }
        if (state.persistedBytes && *state.persistedBytes == loaded->originalBytes) {
            return std::monostate{};
        }
        return MetadataStoreError::DestinationChanged;
    }
    if (const auto* error = std::get_if<SidecarFileError>(&current)) {
        if (*error == SidecarFileError::Missing && !state.persistedBytes) {
            return std::monostate{};
        }
    }
    return MetadataStoreError::DestinationChanged;
}

MetadataStoreResult RecordingMetadataStore::save() {
    if (!state_) {
        return MetadataStoreError::NotInitialized;
    }
    if (!state_->dirty) {
        return std::monostate{};
    }
    auto encoded = encodeSidecar(state_->document);
    if (const auto* error = std::get_if<SidecarError>(&encoded)) {
        return *error;
    }
    auto& bytes = std::get<QByteArray>(encoded);
    if (bytes.size() > maxSidecarFileBytes) {
        return SidecarFileError::TooLarge;
    }
    // Re-decode before publishing: update the envelope to the actual persisted
    // version, so deleted segment extensions cannot reappear on a later save.
    auto decoded = decodeSidecar(bytes);
    if (const auto* error = std::get_if<SidecarError>(&decoded)) {
        return *error;
    }
    const auto check = checkDestination(*state_);
    if (!std::holds_alternative<std::monostate>(check)) {
        return check;
    }
    const auto written = writeAtomically(sidecarPathFor(rawPath_), bytes);
    if (!std::holds_alternative<std::monostate>(written)) {
        return written;
    }
    state_->document = std::move(std::get<SidecarDocument>(decoded));
    state_->persistedBytes = std::move(bytes);
    state_->dirty = false;
    return std::monostate{};
}

} // namespace iqscope::app
