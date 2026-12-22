#include "AnritsuMetadata.hpp"

#include "iqscope/io/IqTypes.hpp"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QXmlStreamReader>
#include <cmath>

namespace iqscope::app {
namespace {

using Fields = QHash<QString, QString>;

void readFields(QXmlStreamReader& xml, Fields& fields) {
    while (xml.readNextStartElement()) {
        if (xml.name() == QStringLiteral("Attribute")) {
            const auto attributes = xml.attributes();
            const auto name = attributes.value(QStringLiteral("Name")).toString();
            if (name.isEmpty() || !attributes.hasAttribute(QStringLiteral("Value")) || fields.contains(name)) {
                xml.raiseError(QStringLiteral("Missing or repeated Anritsu metadata field."));
                return;
            }
            fields.insert(name, attributes.value(QStringLiteral("Value")).toString());
        }
        xml.skipCurrentElement();
    }
}

Fields readParameters(QXmlStreamReader& xml) {
    Fields fields;
    if (!xml.readNextStartElement() || xml.name() != QStringLiteral("SignalAnalyzerProject")) {
        xml.raiseError(QStringLiteral("Expected an Anritsu SignalAnalyzerProject."));
        return {};
    }
    bool hasParams = false;
    while (xml.readNextStartElement()) {
        if (xml.name() == QStringLiteral("Params")) {
            if (hasParams) {
                xml.raiseError(QStringLiteral("Repeated Anritsu Params section."));
                return {};
            }
            hasParams = true;
            readFields(xml, fields);
        } else {
            xml.skipCurrentElement();
        }
    }
    while (!xml.atEnd()) {
        xml.readNext();
    }
    return fields;
}

} // namespace

std::variant<AnritsuMetadata, QString> readAnritsuMetadata(const QString& xmlPath, const QFileInfo& recording) {
    constexpr qint64 maxXmlBytes = 1024LL * 1024;
    constexpr qint64 bytesPerSample = io::cf32LeSampleBytes;
    QFile file(xmlPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return file.errorString();
    }
    const auto bytes = file.read(maxXmlBytes + 1);
    if (file.error() != QFileDevice::NoError) {
        return file.errorString();
    }
    if (bytes.size() > maxXmlBytes) {
        return QStringLiteral("The Anritsu XML exceeds 1 MiB.");
    }

    QXmlStreamReader xml(bytes);
    const auto fields = readParameters(xml);
    if (xml.hasError()) {
        return xml.errorString();
    }
    if (fields.value(QStringLiteral("FileName")).compare(recording.fileName(), Qt::CaseInsensitive) != 0) {
        return QStringLiteral("The XML FileName does not match the selected .dgz recording.");
    }
    if (fields.value(QStringLiteral("Format")) != QStringLiteral("Float") ||
        fields.value(QStringLiteral("IQReverse"), QStringLiteral("Normal")) != QStringLiteral("Normal")) {
        return QStringLiteral("Expected Anritsu Float I/Q in normal order.");
    }
    bool rateOk = false;
    bool centerOk = false;
    const auto rate = fields.value(QStringLiteral("SamplingClock")).toDouble(&rateOk);
    const auto center = fields.value(QStringLiteral("CenterFrequency")).toDouble(&centerOk);
    if (!rateOk || !std::isfinite(rate) || rate <= 0 || !centerOk || !std::isfinite(center) || center < 0) {
        return QStringLiteral("Invalid SamplingClock or CenterFrequency in the Anritsu XML.");
    }
    bool countOk = false;
    const auto count = fields.value(QStringLiteral("CaptureSample")).toULongLong(&countOk);
    const auto fileBytes = recording.size();
    if (!countOk || count == 0 || fileBytes <= 0 || fileBytes % bytesPerSample != 0 ||
        count != static_cast<std::uint64_t>(fileBytes / bytesPerSample)) {
        return QStringLiteral("CaptureSample does not match the number of I/Q samples in the .dgz file.");
    }
    return AnritsuMetadata{rate, center, count};
}

} // namespace iqscope::app
