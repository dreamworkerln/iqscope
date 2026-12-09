#pragma once

#include "SidecarFile.hpp"

#include <QJsonArray>

namespace iqscope::app {

enum class MetadataStoreError : std::uint8_t {
    NotInitialized,
    AlreadyInitialized,
    DestinationChanged,
    RawSizeChanged,
    InvalidView,
    WriteFailed
};

using MetadataStoreResult = std::variant<std::monostate, MetadataStoreError, SidecarFileError, SidecarError>;

// One owner per offline RecordingSession. Calls are serialized by the session;
// neither this object nor its file is a concurrent multi-writer interface.
class RecordingMetadataStore final {
  public:
    explicit RecordingMetadataStore(const QString& rawPath);
    RecordingMetadataStore(const RecordingMetadataStore&) = delete;
    RecordingMetadataStore& operator=(const RecordingMetadataStore&) = delete;

    [[nodiscard]] MetadataStoreResult load();
    // Explicit creation only; an existing invalid or unsupported file is not replaced.
    [[nodiscard]] MetadataStoreResult initializeNew(io::SidecarRecording recording);
    [[nodiscard]] std::optional<SidecarDocument> snapshot() const;
    [[nodiscard]] bool dirty() const noexcept;

    [[nodiscard]] MetadataStoreResult updateRecording(io::SidecarRecording recording);
    // Replace only supplied top-level view keys, leaving other keys untouched.
    [[nodiscard]] MetadataStoreResult patchView(const QJsonObject& changes);
    // Explicit replacement of a whole collection; typed item edits belong to Coordinates.
    [[nodiscard]] MetadataStoreResult replaceMarkers(const QJsonArray& markers);
    [[nodiscard]] MetadataStoreResult replaceAnnotations(const QJsonArray& annotations);
    [[nodiscard]] MetadataStoreResult save();

  private:
    struct State {
        SidecarDocument document;
        std::uint64_t rawFileBytes{};
        std::optional<QByteArray> persistedBytes;
        bool dirty{};
    };

    [[nodiscard]] MetadataStoreResult checkDestination(const State& state) const;
    [[nodiscard]] MetadataStoreResult replaceCollection(const QString& key, const QJsonArray& values);
    static void refreshViewValidity(SidecarDocument& document);

    QString rawPath_;
    std::optional<State> state_;
};

} // namespace iqscope::app
