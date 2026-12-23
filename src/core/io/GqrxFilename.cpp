#include "iqscope/io/GqrxFilename.hpp"

#include <array>
#include <charconv>
#include <chrono>
#include <system_error>

namespace iqscope::io {
namespace {

// All accepted integer Hz values must be exactly representable in double.
constexpr std::int64_t maxExactHz = static_cast<std::int64_t>(std::uint64_t{1} << 53U);
constexpr std::string_view prefix = "gqrx_";
constexpr std::string_view formatTag = "_fc";
constexpr std::string_view extension = ".raw";

std::optional<std::int64_t> parseInteger(std::string_view field) noexcept {
    if (field.empty()) {
        return std::nullopt;
    }
    std::int64_t value{};
    const char* const begin = field.data();
    const char* const end = begin + field.size();
    const auto result = std::from_chars(begin, end, value);
    if (result.ec != std::errc{} || result.ptr != end) {
        return std::nullopt;
    }
    return value;
}

std::optional<std::int64_t> parseFixedDigits(std::string_view field, std::size_t width) noexcept {
    if (field.empty() || field.size() != width || field.front() < '0' || field.front() > '9') {
        return std::nullopt;
    }
    return parseInteger(field);
}

bool validDate(std::string_view field) noexcept {
    const auto digits = parseFixedDigits(field, 8);
    if (!digits || *digits < 10'000) {
        return false;
    }
    const std::chrono::year_month_day date{std::chrono::year{static_cast<int>(*digits / 10'000)},
                                           std::chrono::month{static_cast<unsigned>(*digits / 100 % 100)},
                                           std::chrono::day{static_cast<unsigned>(*digits % 100)}};
    return date.ok();
}

bool validTime(std::string_view field) noexcept {
    const auto digits = parseFixedDigits(field, 6);
    return digits && *digits / 10'000 < 24 && *digits / 100 % 100 < 60 && *digits % 100 < 60;
}

using Fields = std::array<std::string_view, 4>;

std::optional<Fields> splitFields(std::string_view text) noexcept {
    Fields fields{};
    for (std::size_t index = 0; index + 1 < fields.size(); ++index) {
        const auto separator = text.find('_');
        if (separator == std::string_view::npos) {
            return std::nullopt;
        }
        fields[index] = text.substr(0, separator);
        text.remove_prefix(separator + 1);
    }
    fields.back() = text;
    return fields;
}

std::optional<double> parseHz(std::string_view field) noexcept {
    const auto value = parseInteger(field);
    if (!value || *value < -maxExactHz || *value > maxExactHz) {
        return std::nullopt;
    }
    return static_cast<double>(*value);
}

} // namespace

std::optional<GqrxFilenameHints> parseGqrxFilename(std::string_view filename) noexcept {
    if (!filename.starts_with(prefix) || !filename.ends_with(extension) ||
        filename.find_first_of("/\\") != std::string_view::npos) {
        return std::nullopt;
    }
    filename.remove_prefix(prefix.size());
    filename.remove_suffix(extension.size());
    const auto tag = filename.find(formatTag);
    if (tag == std::string_view::npos) {
        return std::nullopt;
    }
    auto note = filename.substr(tag + formatTag.size());
    if (note.starts_with("._")) {
        note.remove_prefix(1);
    }
    if (!note.empty() && (!note.starts_with('_') || note.size() == 1)) {
        return std::nullopt;
    }
    const auto fields = splitFields(filename.substr(0, tag));
    if (!fields || !validDate((*fields)[0]) || !validTime((*fields)[1])) {
        return std::nullopt;
    }
    const auto center = parseHz((*fields)[2]);
    const auto rate = parseHz((*fields)[3]);
    if (!center || !rate || *rate <= 0.0) {
        return std::nullopt;
    }
    return GqrxFilenameHints{*rate, *center};
}

} // namespace iqscope::io
