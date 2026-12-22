#pragma once

#include "iqscope/io/IIqDataSource.hpp"

#include <chrono>
#include <cstdint>
#include <memory>

namespace iqscope::app {

inline constexpr auto technodramaDuration = std::chrono::seconds(30);

enum class TechnodramaView : std::uint8_t { Spectrogram, FullSpan, Waveform };

struct TechnodramaCue {
    const char* title;
    TechnodramaView view;
};

[[nodiscard]] TechnodramaCue technodramaCueAt(std::chrono::milliseconds elapsed);
[[nodiscard]] std::unique_ptr<io::IIqDataSource> makeTechnodramaSignal();

} // namespace iqscope::app
