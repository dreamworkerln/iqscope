#include "iqscope/io/RawIqFile.hpp"

#include <cerrno>
#include <cmath>
#include <fcntl.h>
#include <limits>
#include <stdexcept>
#include <sys/mman.h>
#include <sys/stat.h>
#include <system_error>
#include <unistd.h>
#include <utility>

namespace iqscope::io {
namespace {
static_assert(sizeof(off_t) >= 8 && sizeof(std::size_t) >= 8);

[[noreturn]] void throwOsError(const char* operation) {
    throw std::system_error(errno, std::generic_category(), operation);
}

class FileDescriptor {
  public:
    explicit FileDescriptor(const std::filesystem::path& path)
        : fd_(::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK)) {
        if (fd_ == -1) {
            throwOsError("open IQ file");
        }
    }
    ~FileDescriptor() { (void)::close(fd_); }
    FileDescriptor(const FileDescriptor&) = delete;
    FileDescriptor& operator=(const FileDescriptor&) = delete;
    [[nodiscard]] int get() const noexcept { return fd_; }

  private:
    int fd_;
};

class Mapping {
  public:
    Mapping(const FileDescriptor& file, std::size_t length) : length_(length) {
        address_ = ::mmap(nullptr, length_, PROT_READ, MAP_PRIVATE, file.get(), 0);
        if (address_ == MAP_FAILED) {
            throwOsError("mmap IQ file");
        }
    }
    ~Mapping() { (void)::munmap(address_, length_); }
    Mapping(const Mapping&) = delete;
    Mapping& operator=(const Mapping&) = delete;
    [[nodiscard]] const std::byte* data() const noexcept { return static_cast<const std::byte*>(address_); }

  private:
    std::size_t length_;
    void* address_{};
};

class MappedFileSource final : public IIqDataSource {
  public:
    MappedFileSource(SourceSnapshot snapshot, std::shared_ptr<const Mapping> mapping)
        : snapshot_(std::move(snapshot)), mapping_(std::move(mapping)) {}

    [[nodiscard]] SourceSnapshot snapshot() const override { return snapshot_; }

    [[nodiscard]] ReadResult acquireSamples(SampleRange range, std::stop_token stop) const override {
        if (stop.stop_requested()) {
            return ReadError::Cancelled;
        }
        if (range.count() == 0) {
            return ReadError::InvalidRange;
        }
        if (range.end.value > snapshot_.available.end.value) {
            return ReadError::EndOfSource;
        }
        // Validated file size and range bound both byte products. No page is
        // touched here; the lease aliases the requested portion of the mapping.
        const auto offset = static_cast<std::size_t>(range.first.value * cf32LeSampleBytes);
        const auto length = static_cast<std::size_t>(range.count() * cf32LeSampleBytes);
        std::shared_ptr<const std::byte> bytes(mapping_, mapping_->data() + offset);
        return SampleBlock(snapshot_.id, range, snapshot_.segments.front().id, std::move(bytes), length);
    }

  private:
    SourceSnapshot snapshot_;
    std::shared_ptr<const Mapping> mapping_;
};

void validateMetadata(const SourceId& id, const RecordingMetadata& metadata) {
    if (id.value.empty() || !std::isfinite(metadata.sampleRateHz) || metadata.sampleRateHz <= 0.0 ||
        metadata.format != SampleFormat::Cf32Le) {
        throw std::invalid_argument("Invalid source identity, sample rate or IQ format");
    }
    if (metadata.centerFrequencyHz && !std::isfinite(*metadata.centerFrequencyHz)) {
        throw std::invalid_argument("Invalid center frequency");
    }
}

std::uint64_t fileSize(const FileDescriptor& file) {
    struct stat info {};
    if (::fstat(file.get(), &info) == -1) {
        throwOsError("fstat IQ file");
    }
    if (!S_ISREG(info.st_mode) || info.st_size < 0) {
        throw std::invalid_argument("IQ source must be a regular file");
    }
    const auto size = static_cast<std::uint64_t>(info.st_size);
    if (size > static_cast<std::uint64_t>(std::numeric_limits<std::ptrdiff_t>::max())) {
        throw std::length_error("IQ file exceeds addressable mapping size");
    }
    return size;
}
} // namespace

RawIqFile openRawIqFile(const std::filesystem::path& path, SourceId id, RecordingMetadata metadata) {
    validateMetadata(id, metadata);
    const FileDescriptor file(path);
    const auto bytes = fileSize(file);
    const SampleRange range{{0}, {bytes / cf32LeSampleBytes}};
    SourceSnapshot snapshot{std::move(id), range, true, {}};
    std::shared_ptr<const Mapping> mapping;
    if (range.count() != 0) {
        mapping = std::make_shared<Mapping>(file, static_cast<std::size_t>(bytes));
    }
    snapshot.segments.push_back({{0}, range, metadata, 0});
    return {std::make_unique<MappedFileSource>(std::move(snapshot), std::move(mapping)), bytes,
            bytes % cf32LeSampleBytes};
}

} // namespace iqscope::io
