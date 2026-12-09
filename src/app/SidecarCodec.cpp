#include "SidecarCodec.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <QSet>
#include <QString>

#include <string_view>
#include <utility>
#include <vector>

namespace iqscope::app {
namespace {

// Qt's object parser collapses duplicate keys. Once syntax is validated by Qt,
// scan quoted tokens and object boundaries, decoding keys with Qt itself so
// escaped spellings of the same key compare equal. Arrays need no key scope.
std::size_t stringEnd(std::string_view text, std::size_t pos) {
    while (++pos < text.size()) {
        if (text[pos] == '\\') {
            ++pos;
        } else if (text[pos] == '"') {
            return pos;
        }
    }
    return text.size();
}

std::size_t skipWhitespace(std::string_view text, std::size_t pos) {
    while (pos < text.size() && std::string_view(" \t\r\n").find(text[pos]) != std::string_view::npos) {
        ++pos;
    }
    return pos;
}

QString decodedKey(std::string_view token) {
    QByteArray array("[");
    array.append(token.data(), static_cast<qsizetype>(token.size()));
    array.append(']');
    return QJsonDocument::fromJson(array).array().at(0).toString();
}

bool uniqueKeys(const QByteArray& json) {
    const std::string_view text(json.constData(), static_cast<std::size_t>(json.size()));
    std::vector<QSet<QString>> objects;
    for (std::size_t pos = 0; pos < text.size(); ++pos) {
        switch (text[pos]) {
        case '{':
            objects.emplace_back();
            break;
        case '}':
            objects.pop_back();
            break;
        case '"': {
            const auto end = stringEnd(text, pos);
            const auto next = skipWhitespace(text, end + 1);
            if (next < text.size() && text[next] == ':') {
                auto& keys = objects.back();
                const auto key = decodedKey(text.substr(pos, end - pos + 1));
                if (keys.contains(key)) {
                    return false;
                }
                keys.insert(key);
            }
            pos = end;
            break;
        }
        default:
            break;
        }
    }
    return true;
}

bool supportedVersion(const QJsonObject& root) {
    const auto version = root.value(QStringLiteral("schema_version"));
    return version.isDouble() && version.toDouble() == io::sidecarSchemaVersion;
}

std::optional<std::uint64_t> unsignedValue(const QJsonValue& value) {
    if (!value.isString()) {
        return std::nullopt;
    }
    return io::parseSidecarUnsigned(value.toString().toStdString());
}

std::optional<std::int64_t> signedValue(const QJsonValue& value) {
    if (!value.isString()) {
        return std::nullopt;
    }
    return io::parseSidecarSigned(value.toString().toStdString());
}

std::optional<double> numberValue(const QJsonValue& value) {
    if (!value.isDouble()) {
        return std::nullopt;
    }
    return value.toDouble();
}

template <typename T>
bool readNullable(const QJsonValue& value, std::optional<T>& output,
                  std::optional<T> (*read)(const QJsonValue&)) {
    if (value.isNull()) {
        output.reset();
        return true;
    }
    output = read(value);
    return output.has_value();
}

std::optional<io::SignalSegment> decodeSegment(const QJsonObject& object) {
    const auto id = unsignedValue(object.value(QStringLiteral("id")));
    const auto first = unsignedValue(object.value(QStringLiteral("first_sample")));
    const auto end = unsignedValue(object.value(QStringLiteral("end_sample")));
    const auto rate = numberValue(object.value(QStringLiteral("sample_rate_hz")));
    if (!id || !first || !end || !rate) {
        return std::nullopt;
    }
    if (object.value(QStringLiteral("sample_format")) != QJsonValue(QStringLiteral("CF32_LE"))) {
        return std::nullopt;
    }
    io::SignalSegment segment{{*id}, {{*first}, {*end}}, {*rate, std::nullopt}, std::nullopt};
    if (!readNullable(object.value(QStringLiteral("center_frequency_hz")),
                      segment.metadata.centerFrequencyHz, numberValue) ||
        !readNullable(object.value(QStringLiteral("relative_start_ns")), segment.relativeStartNs,
                      signedValue)) {
        return std::nullopt;
    }
    return segment;
}

std::optional<io::RecordingGap> decodeGap(const QJsonObject& object) {
    const auto id = unsignedValue(object.value(QStringLiteral("before_segment_id")));
    if (!id) {
        return std::nullopt;
    }
    io::RecordingGap gap{{*id}, std::nullopt, std::nullopt};
    if (!readNullable(object.value(QStringLiteral("lost_samples")), gap.lostSamples, unsignedValue) ||
        !readNullable(object.value(QStringLiteral("duration_ns")), gap.durationNs, unsignedValue)) {
        return std::nullopt;
    }
    return gap;
}

template <typename T>
bool decodeRecords(const QJsonValue& value, std::vector<T>& records,
                   std::optional<T> (*decode)(const QJsonObject&)) {
    if (!value.isArray()) {
        return false;
    }
    const auto array = value.toArray();
    records.reserve(static_cast<std::size_t>(array.size()));
    for (const QJsonValue item : array) {
        if (!item.isObject()) {
            return false;
        }
        const auto record = decode(item.toObject());
        if (!record) {
            return false;
        }
        records.push_back(*record);
    }
    return true;
}

std::optional<io::SidecarRecording> decodeRecording(const QJsonObject& object) {
    const auto count = unsignedValue(object.value(QStringLiteral("sample_count")));
    if (!count) {
        return std::nullopt;
    }
    io::SidecarRecording recording{*count, {}, {}};
    if (!decodeRecords(object.value(QStringLiteral("segments")), recording.segments, decodeSegment) ||
        !decodeRecords(object.value(QStringLiteral("gaps")), recording.gaps, decodeGap)) {
        return std::nullopt;
    }
    if (io::validateSidecarRecording(recording) != io::LayoutError::None) {
        return std::nullopt;
    }
    return recording;
}

bool validViewState(const QJsonObject& root) {
    const auto view = root.value(QStringLiteral("view"));
    const auto markers = root.value(QStringLiteral("markers"));
    const auto annotations = root.value(QStringLiteral("annotations"));
    return (view.isUndefined() || view.isObject()) && (markers.isUndefined() || markers.isArray()) &&
           (annotations.isUndefined() || annotations.isArray());
}

template <typename T> QString decimal(T value) {
    return QString::fromStdString(std::to_string(value));
}

template <typename T> QJsonValue nullableDecimal(const std::optional<T>& value) {
    return value ? QJsonValue(decimal(*value)) : QJsonValue(QJsonValue::Null);
}

QJsonValue nullableNumber(const std::optional<double>& value) {
    return value ? QJsonValue(*value) : QJsonValue(QJsonValue::Null);
}

// Match by stable ID, never by position: an inserted/reordered record must
// not accidentally inherit extensions belonging to a different segment.
QMap<QString, QJsonObject> byId(const QJsonArray& array, const QString& field) {
    QMap<QString, QJsonObject> result;
    for (const QJsonValue value : array) {
        const auto object = value.toObject();
        result.insert(object.value(field).toString(), object);
    }
    return result;
}

QJsonObject encodeSegment(const io::SignalSegment& segment, QJsonObject object) {
    object.insert(QStringLiteral("id"), decimal(segment.id.value));
    object.insert(QStringLiteral("first_sample"), decimal(segment.range.first.value));
    object.insert(QStringLiteral("end_sample"), decimal(segment.range.end.value));
    object.insert(QStringLiteral("sample_format"), QStringLiteral("CF32_LE"));
    object.insert(QStringLiteral("sample_rate_hz"), segment.metadata.sampleRateHz);
    object.insert(QStringLiteral("center_frequency_hz"), nullableNumber(segment.metadata.centerFrequencyHz));
    object.insert(QStringLiteral("relative_start_ns"), nullableDecimal(segment.relativeStartNs));
    return object;
}

QJsonObject encodeGap(const io::RecordingGap& gap, QJsonObject object) {
    object.insert(QStringLiteral("before_segment_id"), decimal(gap.beforeSegment.value));
    object.insert(QStringLiteral("lost_samples"), nullableDecimal(gap.lostSamples));
    object.insert(QStringLiteral("duration_ns"), nullableDecimal(gap.durationNs));
    return object;
}

QJsonObject encodeRecording(const io::SidecarRecording& recording, QJsonObject object) {
    const auto segmentsById = byId(object.value(QStringLiteral("segments")).toArray(), QStringLiteral("id"));
    const auto gapsById =
        byId(object.value(QStringLiteral("gaps")).toArray(), QStringLiteral("before_segment_id"));
    QJsonArray segments;
    for (const auto& segment : recording.segments) {
        segments.append(encodeSegment(segment, segmentsById.value(decimal(segment.id.value))));
    }
    QJsonArray gaps;
    for (const auto& gap : recording.gaps) {
        gaps.append(encodeGap(gap, gapsById.value(decimal(gap.beforeSegment.value))));
    }
    object.insert(QStringLiteral("sample_count"), decimal(recording.sampleCount));
    object.insert(QStringLiteral("segments"), segments);
    object.insert(QStringLiteral("gaps"), gaps);
    return object;
}

void addViewDefaults(QJsonObject& root) {
    if (!root.contains(QStringLiteral("view"))) {
        root.insert(QStringLiteral("view"), QJsonObject{});
    }
    if (!root.contains(QStringLiteral("markers"))) {
        root.insert(QStringLiteral("markers"), QJsonArray{});
    }
    if (!root.contains(QStringLiteral("annotations"))) {
        root.insert(QStringLiteral("annotations"), QJsonArray{});
    }
}

} // namespace

SidecarDecodeResult decodeSidecar(const QByteArray& json) {
    const auto parsed = QJsonDocument::fromJson(json);
    if (!parsed.isObject()) {
        return SidecarError::MalformedJson;
    }
    if (!uniqueKeys(json)) {
        return SidecarError::DuplicateKey;
    }
    auto root = parsed.object();
    if (!supportedVersion(root)) {
        return SidecarError::UnsupportedVersion;
    }
    auto recording = decodeRecording(root.value(QStringLiteral("recording")).toObject());
    if (!recording) {
        return SidecarError::InvalidRecording;
    }
    const bool invalidViewState = !validViewState(root);
    addViewDefaults(root);
    return SidecarDocument{std::move(*recording), std::move(root), invalidViewState};
}

SidecarEncodeResult encodeSidecar(const SidecarDocument& document) {
    auto root = document.original;
    if (!root.isEmpty() && !supportedVersion(root)) {
        return SidecarError::UnsupportedVersion;
    }
    if (io::validateSidecarRecording(document.recording) != io::LayoutError::None) {
        return SidecarError::InvalidRecording;
    }
    root.insert(QStringLiteral("schema_version"), io::sidecarSchemaVersion);
    root.insert(QStringLiteral("recording"),
                encodeRecording(document.recording, root.value(QStringLiteral("recording")).toObject()));
    addViewDefaults(root);
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

} // namespace iqscope::app
