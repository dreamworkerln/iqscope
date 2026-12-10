#pragma once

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

} // namespace iqscope::logging
