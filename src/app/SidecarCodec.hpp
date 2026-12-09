#pragma once

#include "iqscope/io/SidecarRecording.hpp"

#include <QByteArray>
#include <QJsonObject>

#include <variant>

namespace iqscope::app {

enum class SidecarError : std::uint8_t {
    MalformedJson,
    DuplicateKey,
    UnsupportedVersion,
    InvalidRecording
};

// The original envelope is retained to preserve extension fields, including
// fields in surviving segments/gaps. Only a successfully decoded document
// (or a new document with an empty envelope) may be used for encoding.
struct SidecarDocument {
    io::SidecarRecording recording;
    QJsonObject original;
    bool invalidViewState{};
};

using SidecarDecodeResult = std::variant<SidecarDocument, SidecarError>;
using SidecarEncodeResult = std::variant<QByteArray, SidecarError>;

[[nodiscard]] SidecarDecodeResult decodeSidecar(const QByteArray& json);
[[nodiscard]] SidecarEncodeResult encodeSidecar(const SidecarDocument& document);

} // namespace iqscope::app
