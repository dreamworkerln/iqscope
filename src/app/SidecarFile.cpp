#include "SidecarFile.hpp"

#include <QFile>
#include <QFileInfo>

#include <utility>

namespace iqscope::app {
namespace {

using SidecarBytesResult = std::variant<QByteArray, SidecarFileError>;

SidecarBytesResult readSidecarBytes(const QString& path) {
    const QFileInfo info(path);
    // Do not follow sidecar symlinks: a future save must have unambiguous ownership.
    if (info.isSymLink()) {
        return SidecarFileError::Unreadable;
    }
    if (!info.exists()) {
        return SidecarFileError::Missing;
    }
    if (!info.isFile()) {
        return SidecarFileError::Unreadable;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return SidecarFileError::Unreadable;
    }
    if (file.size() > maxSidecarFileBytes) {
        return SidecarFileError::TooLarge;
    }
    const auto bytes = file.read(maxSidecarFileBytes + 1);
    if (file.error() != QFileDevice::NoError) {
        return SidecarFileError::Unreadable;
    }
    if (bytes.size() > maxSidecarFileBytes) {
        return SidecarFileError::TooLarge;
    }
    if (!file.atEnd()) {
        return SidecarFileError::Unreadable;
    }
    return bytes;
}

} // namespace

QString sidecarPathFor(const QString& rawPath) {
    return rawPath + QStringLiteral(".iqscope.json");
}

SidecarFileResult loadSidecarForRawFile(const QString& rawPath) {
    const QFileInfo raw(rawPath);
    if (!raw.isFile() || raw.size() < 0) {
        return SidecarFileError::RawFileUnavailable;
    }
    const auto rawBytes = static_cast<std::uint64_t>(raw.size());
    auto bytes = readSidecarBytes(sidecarPathFor(rawPath));
    if (const auto* error = std::get_if<SidecarFileError>(&bytes)) {
        return *error;
    }
    auto decoded = decodeSidecar(std::get<QByteArray>(bytes));
    if (const auto* error = std::get_if<SidecarError>(&decoded)) {
        return *error;
    }
    auto& document = std::get<SidecarDocument>(decoded);
    if (document.recording.sampleCount != rawBytes / io::cf32LeSampleBytes) {
        return SidecarFileError::SampleCountMismatch;
    }
    return LoadedSidecar{std::move(document), rawBytes, rawBytes % io::cf32LeSampleBytes,
                         std::move(std::get<QByteArray>(bytes))};
}

} // namespace iqscope::app
