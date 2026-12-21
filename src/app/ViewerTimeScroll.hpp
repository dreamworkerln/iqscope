#pragma once

#include <QScrollBar>
#include <QSignalBlocker>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace iqscope::app {

// Qt uses int slider coordinates, but time positions remain 64-bit in the
// owning viewport. Fit the slider to the recording and keep both ends exact.
inline void updateTimeScroll(QScrollBar& scroll, std::uint64_t total, std::uint64_t start, std::uint64_t count) {
    const QSignalBlocker block(&scroll);
    constexpr std::uint64_t maxSliderUnits = 1'000'000'000;
    const auto room = total - std::min(count, total);
    const auto scale = total == 0 ? 0.0L : static_cast<long double>(std::min(total, maxSliderUnits)) / total;
    const auto maximum = room == 0 ? 0 : std::max(1, static_cast<int>(std::round(room * scale)));
    const auto page = std::max(1, static_cast<int>(std::round(std::min(count, total) * scale)));
    const int value = room == 0 ? 0 :
        static_cast<int>(std::round(static_cast<long double>(std::min(start, room)) / room * maximum));
    scroll.setRange(0, maximum);
    scroll.setPageStep(page);
    scroll.setSingleStep(std::max(1, page / 10));
    scroll.setValue(value);
    scroll.setEnabled(count != 0 && room != 0);
}

[[nodiscard]] inline std::uint64_t timeScrollOffset(int value, int maximum, std::uint64_t room) {
    if (maximum == 0 || value <= 0) {
        return 0;
    }
    if (value >= maximum) {
        return room;
    }
    return static_cast<std::uint64_t>(std::round(static_cast<long double>(value) / maximum * room));
}

} // namespace iqscope::app
