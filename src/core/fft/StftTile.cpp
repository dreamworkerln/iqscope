#include "iqscope/fft/StftTile.hpp"

#include <cmath>
#include <limits>
#include <stdexcept>

namespace iqscope::fft {
namespace {

template <class T> void mix(std::size_t& hash, const T& value) noexcept {
    hash ^= std::hash<T>{}(value) + std::size_t{0x9e3779b9U} + (hash << 6U) + (hash >> 2U);
}

std::size_t tileMetadataBytes(const StftTileKey& key) {
    // Estimate source identities, index nodes, and shared ownership.
    constexpr auto overhead = sizeof(StftBlock) + sizeof(StftTileKey) + 256;
    const auto identities = resources::checkedByteSize(key.source.value.size(), 3);
    if (!identities || *identities > std::numeric_limits<std::size_t>::max() - overhead) {
        throw std::length_error("STFT tile metadata charge overflow");
    }
    return overhead + *identities;
}

void validateSettings(const StftTileSettings& settings) {
    if (settings.fftSize == 0 ||
        settings.fftSize > static_cast<std::size_t>(std::numeric_limits<int>::max()) || settings.hop == 0 ||
        settings.targetBytes == 0 || settings.window > WindowType::BlackmanHarris) {
        throw std::invalid_argument("Invalid STFT tile settings");
    }
    if (const auto* quantity = std::get_if<SpectrumQuantity>(&settings.quantity);
        quantity && *quantity > SpectrumQuantity::PowerSpectralDensity) {
        throw std::invalid_argument("Invalid STFT tile quantity");
    }
}

} // namespace

std::size_t StftTileKeyHash::operator()(const StftTileKey& key) const noexcept {
    std::size_t hash = 0;
    mix(hash, key.source.value);
    mix(hash, key.segment.value);
    mix(hash, key.dataRevision);
    mix(hash, key.segmentStart);
    mix(hash, key.sampleRateHz);
    mix(hash, key.centerFrequencyHz);
    mix(hash, key.relativeStartNs);
    mix(hash, key.fftSize);
    mix(hash, key.hop);
    mix(hash, static_cast<unsigned>(key.window));
    mix(hash, key.quantity);
    mix(hash, key.framesPerTile);
    mix(hash, key.tileIndex);
    return hash;
}

std::optional<StftTilePlan> planStftTile(const io::SourceSnapshot& source, io::SegmentId segmentId,
                                         std::uint64_t revision, const StftTileSettings& settings,
                                         std::uint64_t tileIndex) {
    validateSettings(settings);
    const auto found = std::find_if(source.segments.begin(), source.segments.end(),
                                    [segmentId](const auto& segment) { return segment.id == segmentId; });
    if (source.id.value.empty() || found == source.segments.end()) {
        return std::nullopt;
    }
    auto segment = *found;
    if (!std::isfinite(segment.metadata.sampleRateHz) || segment.metadata.sampleRateHz <= 0 ||
        (segment.metadata.centerFrequencyHz && !std::isfinite(*segment.metadata.centerFrequencyHz))) {
        throw std::invalid_argument("Invalid STFT tile source metadata");
    }
    const auto itemSize = std::holds_alternative<std::monostate>(settings.quantity)
                              ? sizeof(std::complex<float>)
                              : sizeof(float);
    const auto frameBytes = resources::checkedByteSize(settings.fftSize, itemSize);
    if (!frameBytes) {
        throw std::length_error("STFT frame size overflow");
    }
    const auto framesPerTile = std::max(std::size_t{1}, settings.targetBytes / *frameBytes);
    if (tileIndex > std::numeric_limits<std::uint64_t>::max() / framesPerTile) {
        return std::nullopt;
    }
    const StftGrid grid(segment.range, {settings.fftSize, settings.hop});
    const auto complete = grid.containedIn(source.available);
    const auto first = tileIndex * framesPerTile;
    if (first < complete.first || first >= complete.end) {
        return std::nullopt;
    }
    const auto count = std::min<std::uint64_t>(framesPerTile, complete.end - first);
    const auto end = first + count;
    const auto payload = resources::checkedByteSize(static_cast<std::size_t>(count), *frameBytes);
    const auto workspace =
        resources::checkedByteSize(settings.fftSize, sizeof(float) + io::cf32LeSampleBytes);
    StftTileKey key{source.id,
                    segmentId,
                    revision,
                    segment.range.first.value,
                    segment.metadata.sampleRateHz,
                    segment.metadata.centerFrequencyHz,
                    segment.relativeStartNs,
                    settings.fftSize,
                    settings.hop,
                    settings.window,
                    settings.quantity,
                    framesPerTile,
                    tileIndex};
    const auto overhead = tileMetadataBytes(key);
    if (!payload || !workspace || *payload > std::numeric_limits<std::size_t>::max() - overhead) {
        throw std::length_error("STFT tile charge overflow");
    }

    // Fix the stored grid's endpoint at the last complete frame of this tile,
    // preserving the segment origin and keeping full tiles stable on append.
    segment.range.end = grid.frameSamples(end - 1).end;
    return StftTilePlan(std::move(key),
                        {source.id, segment, settings.hop, {first, end}, settings.quantity, *payload},
                        *payload + overhead, *workspace);
}

bool StftTileCache::advanceRevision(const io::SourceId& source, std::uint64_t revision) {
    const std::scoped_lock lock(revisionsMutex_);
    const auto [it, inserted] = revisions_.try_emplace(source.value, revision);
    if (inserted || it->second == revision) {
        return true;
    }
    if (revision < it->second) {
        return false;
    }
    it->second = revision;
    tiles_.invalidateIf(
        [&](const auto& key) { return key.source == source && key.dataRevision != revision; });
    return true;
}

void StftTileCache::removeSource(const io::SourceId& source) {
    const std::scoped_lock lock(revisionsMutex_);
    revisions_.erase(source.value);
    tiles_.invalidateIf([&](const auto& key) { return key.source == source; });
}

bool StftTileCache::hasRevision(const StftTileKey& key) const {
    const auto revision = revisions_.find(key.source.value);
    return revision != revisions_.end() && revision->second == key.dataRevision;
}

cache::CacheLease<StftBlock> StftTileCache::acquire(const StftTilePlan& plan) {
    const std::scoped_lock lock(revisionsMutex_);
    if (!hasRevision(plan.key())) {
        return {};
    }
    auto lease = tiles_.acquire(plan.key());
    if (lease && lease->metadata().frames.end < plan.request().frames.end) {
        lease.reset();
    }
    return lease;
}

cache::CachePublishResult StftTileCache::publish(const StftTilePlan& plan,
                                                 cache::CachePayload<StftBlock>& payload) {
    using Result = cache::CachePublishResult;
    const auto* value = payload.get();
    const auto& key = plan.key();
    if (!value || value->metadata().source != key.source || value->metadata().segment != key.segment ||
        value->metadata().frames != plan.request().frames || value->metadata().window != key.window ||
        value->metadata().grid.segment() != plan.request().segment.range ||
        value->metadata().grid.windowSize() != key.fftSize || value->metadata().grid.hopSize() != key.hop ||
        value->quantity() != key.quantity || payload.reservedBytes() < plan.reservationBytes() ||
        value->payloadCapacityBytes() > plan.request().payloadBudgetBytes) {
        return Result::Invalid;
    }

    const std::scoped_lock lock(revisionsMutex_);
    if (!hasRevision(key)) {
        return Result::Stale;
    }
    auto previous = tiles_.acquire(key);
    if (previous && previous->metadata().frames.end >= plan.request().frames.end) {
        return Result::Duplicate;
    }
    return previous ? tiles_.replace(key, previous, payload) : tiles_.publish(key, payload);
}

} // namespace iqscope::fft
