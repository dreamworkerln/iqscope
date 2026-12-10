#include "iqscope/coordinates/PhysicalRoi.hpp"

#include <algorithm>
#include <cmath>

namespace iqscope::coordinates {
namespace {

template <typename Band> bool validBand(const Band& band) noexcept {
    return std::isfinite(band.first.hz) && std::isfinite(band.end.hz) && band.first.hz < band.end.hz;
}

bool validSelection(const PhysicalRoi& roi) noexcept {
    if (roi.samples.count() == 0) {
        return false;
    }
    if (!roi.band) {
        return true;
    }
    if (const auto* base = std::get_if<BasebandBand>(&*roi.band)) {
        return validBand(*base);
    }
    const auto* rf = std::get_if<RfBand>(&*roi.band);
    return rf != nullptr && validBand(*rf);
}

bool validSnapshot(const io::SourceSnapshot& source) noexcept {
    if (!source.available.valid()) {
        return false;
    }
    std::uint64_t previousEnd = 0;
    for (const auto& segment : source.segments) {
        if (!segment.range.valid() || segment.range.first.value < previousEnd) {
            return false;
        }
        previousEnd = segment.range.end.value;
    }
    return true;
}

RoiSampleStatus checkCoverage(const PhysicalRoi& roi, const io::SourceSnapshot& source) noexcept {
    auto cursor = roi.samples.first.value;
    for (const auto& segment : source.segments) {
        if (segment.range.end.value <= cursor) {
            continue;
        }
        if (segment.range.first.value > cursor) {
            return RoiSampleStatus::Gap;
        }
        cursor = segment.range.end.value;
        if (cursor >= roi.samples.end.value) {
            return RoiSampleStatus::Available;
        }
    }
    return RoiSampleStatus::Gap;
}

RoiSampleStatus checkSamples(const PhysicalRoi& roi, const io::SourceSnapshot& source) noexcept {
    if (!validSelection(roi)) {
        return RoiSampleStatus::InvalidSelection;
    }
    if (roi.source != source.id) {
        return RoiSampleStatus::WrongSource;
    }
    if (!validSnapshot(source)) {
        return RoiSampleStatus::InvalidSnapshot;
    }
    if (roi.samples.first.value < source.available.first.value) {
        return RoiSampleStatus::Evicted;
    }
    if (roi.samples.end.value > source.available.end.value) {
        return source.completed ? RoiSampleStatus::EndOfSource : RoiSampleStatus::NotYetAvailable;
    }
    return checkCoverage(roi, source);
}

template <typename Band>
RoiBandStatus compareBand(const Band& requested, const std::optional<Band>& recorded) noexcept {
    if (!recorded) {
        return RoiBandStatus::Unavailable;
    }
    return requested.first.hz >= recorded->first.hz && requested.end.hz <= recorded->end.hz
               ? RoiBandStatus::Available
               : RoiBandStatus::OutsideBand;
}

RoiBandStatus segmentBand(const RoiBand& band, const io::RecordingMetadata& metadata) noexcept {
    if (const auto* base = std::get_if<BasebandBand>(&band)) {
        return compareBand(*base, recordedBaseband(metadata));
    }
    if (const auto* rf = std::get_if<RfBand>(&band)) {
        return compareBand(*rf, recordedRfBand(metadata));
    }
    return RoiBandStatus::Unavailable;
}

bool intersects(io::SampleRange first, io::SampleRange second) noexcept {
    return std::max(first.first.value, second.first.value) < std::min(first.end.value, second.end.value);
}

RoiBandStatus checkBands(const PhysicalRoi& roi, const io::SourceSnapshot& source) noexcept {
    if (!roi.band) {
        return RoiBandStatus::NotRequested;
    }
    auto result = RoiBandStatus::Available;
    for (const auto& segment : source.segments) {
        if (!intersects(roi.samples, segment.range)) {
            continue;
        }
        const auto status = segmentBand(*roi.band, segment.metadata);
        if (status == RoiBandStatus::OutsideBand) {
            return status;
        }
        if (status == RoiBandStatus::Unavailable) {
            result = status;
        }
    }
    return result;
}

} // namespace

RoiAvailability checkRoi(const PhysicalRoi& roi, const io::SourceSnapshot& source) noexcept {
    const auto samples = checkSamples(roi, source);
    if (samples != RoiSampleStatus::Available) {
        return {samples, RoiBandStatus::NotChecked};
    }
    return {samples, checkBands(roi, source)};
}

} // namespace iqscope::coordinates
