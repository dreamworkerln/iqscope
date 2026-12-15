#pragma once

#include <cstdint>
#include <iosfwd>
#include <optional>

namespace iqscope::resources {

// OS-observed memory, not a charge against ResourceBudget. Missing or invalid
// fields remain absent, including when smaps_rollup is inaccessible.
struct ProcessMemoryStats {
    std::optional<std::uint64_t> rssBytes;
    std::optional<std::uint64_t> peakRssBytes;
    std::optional<std::uint64_t> anonymousRssBytes;
    std::optional<std::uint64_t> fileRssBytes;
    std::optional<std::uint64_t> virtualBytes;
    std::optional<std::uint64_t> pssBytes;
    std::optional<std::uint64_t> swapBytes;
};

// Named, borrowed input streams, consumed synchronously by the parser.
struct LinuxProcessMemoryInputs {
    std::istream& status;
    std::istream& rollup;
};

// Parse Linux procfs snapshots. Values in procfs kB are units of 1024 bytes.
// This also permits deterministic testing with recorded snapshots.
[[nodiscard]] ProcessMemoryStats parseLinuxProcessMemoryStats(LinuxProcessMemoryInputs inputs);
// Performs filesystem IO: call outside GUI and outside budget/cache locks.
[[nodiscard]] ProcessMemoryStats readProcessMemoryStats();

} // namespace iqscope::resources
