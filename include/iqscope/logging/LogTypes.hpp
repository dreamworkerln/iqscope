#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace iqscope::logging {

enum class Level : std::uint8_t { Trace, Debug, Info, Warn, Error, Critical, Off };
enum class Category : std::uint8_t {
    App,
    Io,
    Fft,
    Dsp,
    Cache,
    Scheduler,
    Lod,
    Render,
    Ui,
    Settings,
    Measurement,
    Demod
};

inline constexpr std::size_t levelCount = static_cast<std::size_t>(Level::Off);
inline constexpr std::size_t categoryCount = static_cast<std::size_t>(Category::Demod) + 1;

struct QueueStats {
    std::array<std::uint64_t, levelCount> dropped{};
    std::uint64_t truncated{};
    std::uint64_t discardedAtStop{};
    bool operator==(const QueueStats&) const = default;
};

} // namespace iqscope::logging
