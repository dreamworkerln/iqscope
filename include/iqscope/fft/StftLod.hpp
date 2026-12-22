#pragma once

#include "iqscope/fft/StftTile.hpp"

namespace iqscope::fft {

class StftLodEngine {
  public:
    [[nodiscard]] static StftReadResult compute(const io::IIqDataSource& source, const StftTilePlan& plan,
                                                FftContext& context, const Window& window,
                                                const std::stop_token& stop = {});
};

} // namespace iqscope::fft
