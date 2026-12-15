#include "iqscope/resources/ProcessMemoryStats.hpp"

#include <array>
#include <charconv>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace iqscope::resources {
namespace {

using Field = std::optional<std::uint64_t> ProcessMemoryStats::*;
using FieldMapping = std::pair<std::string_view, Field>;

constexpr std::array statusFields{
    FieldMapping{"VmRSS", &ProcessMemoryStats::rssBytes},
    FieldMapping{"VmHWM", &ProcessMemoryStats::peakRssBytes},
    FieldMapping{"RssAnon", &ProcessMemoryStats::anonymousRssBytes},
    FieldMapping{"RssFile", &ProcessMemoryStats::fileRssBytes},
    FieldMapping{"VmSize", &ProcessMemoryStats::virtualBytes},
};
constexpr std::array rollupFields{
    FieldMapping{"Pss", &ProcessMemoryStats::pssBytes},
    FieldMapping{"Swap", &ProcessMemoryStats::swapBytes},
};

void trim(std::string_view& text) noexcept {
    constexpr std::string_view whitespace = " \t\r";
    const auto first = text.find_first_not_of(whitespace);
    if (first == std::string_view::npos) {
        text = {};
        return;
    }
    text = text.substr(first, text.find_last_not_of(whitespace) - first + 1);
}

std::optional<std::uint64_t> parseBytes(std::string_view text) noexcept {
    trim(text);
    if (text.empty()) {
        return std::nullopt;
    }
    std::uint64_t kib{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), kib);
    if (error != std::errc{} || kib > std::numeric_limits<std::uint64_t>::max() / 1024U) {
        return std::nullopt;
    }
    text.remove_prefix(static_cast<std::size_t>(end - text.data()));
    if (text.empty() || (text.front() != ' ' && text.front() != '\t')) {
        return std::nullopt;
    }
    trim(text);
    if (text != "kB") {
        return std::nullopt;
    }
    return kib * 1024U;
}

template <std::size_t N>
void parseFields(std::istream& stream, const std::array<FieldMapping, N>& fields, ProcessMemoryStats& stats) {
    std::string line;
    while (std::getline(stream, line)) {
        const std::string_view view{line};
        const auto separator = view.find(':');
        if (separator == std::string_view::npos) {
            continue;
        }
        for (const auto& [name, field] : fields) {
            if (view.substr(0, separator) == name) {
                stats.*field = parseBytes(view.substr(separator + 1));
                break;
            }
        }
    }
}

} // namespace

ProcessMemoryStats parseLinuxProcessMemoryStats(LinuxProcessMemoryInputs inputs) {
    ProcessMemoryStats stats;
    parseFields(inputs.status, statusFields, stats);
    parseFields(inputs.rollup, rollupFields, stats);
    return stats;
}

ProcessMemoryStats readProcessMemoryStats() {
    std::ifstream status("/proc/self/status");
    std::ifstream rollup("/proc/self/smaps_rollup");
    return parseLinuxProcessMemoryStats({.status = status, .rollup = rollup});
}

} // namespace iqscope::resources
