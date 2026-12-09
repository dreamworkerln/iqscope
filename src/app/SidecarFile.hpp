#pragma once

#include "SidecarCodec.hpp"

#include <QString>

namespace iqscope::app {

// Bound the on-disk metadata read, independently of the size of the IQ file.
inline constexpr qint64 maxSidecarFileBytes = 16LL * 1024 * 1024;

enum class SidecarFileError : std::uint8_t {
    RawFileUnavailable,
    Missing,
    Unreadable,
    TooLarge,
    SampleCountMismatch
};

struct LoadedSidecar {
    SidecarDocument document;
    std::uint64_t rawFileBytes{};
    std::uint64_t trailingBytes{};
    QByteArray originalBytes;
};

using SidecarFileResult = std::variant<LoadedSidecar, SidecarFileError, SidecarError>;

[[nodiscard]] QString sidecarPathFor(const QString& rawPath);

// Offline preflight: stat the raw file, read only the sidecar, compare complete
// CF32 samples. The raw reader must still verify the size from its opened file.
// A missing/error result is not permission to overwrite or create a sidecar.
[[nodiscard]] SidecarFileResult loadSidecarForRawFile(const QString& rawPath);

} // namespace iqscope::app
