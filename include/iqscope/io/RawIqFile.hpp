#pragma once

#include "iqscope/io/IIqDataSource.hpp"

#include <filesystem>
#include <memory>

namespace iqscope::io {

struct RawIqFile {
    std::unique_ptr<IIqDataSource> source;
    std::uint64_t fileSizeBytes{};
    // Nonzero is an explicit warning for the caller: partial last sample ignored.
    std::uint64_t trailingBytes{};
};

// The caller assigns a distinct ID for each source/interpretation lifetime.
// Format and metadata must be confirmed by the caller, never inferred here.
// Empty files are valid completed sources with no samples. Invalid metadata
// throws invalid_argument; OS resource errors throw system_error. The file
// MUST remain immutable while any source/block is alive (truncation can SIGBUS).
[[nodiscard]] RawIqFile openRawIqFile(const std::filesystem::path& path, SourceId id,
                                      RecordingMetadata metadata);

} // namespace iqscope::io
