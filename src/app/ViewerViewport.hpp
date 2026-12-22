#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>

namespace iqscope::app {

// One wheel notch pans by a tenth of the visible span.
inline constexpr double wheelPanFraction = 0.1;

struct ViewZoom {
    double factor;
    double anchor;
};

struct TileInterval {
    std::uint64_t first{};
    std::uint64_t end{};
    bool operator==(const TileInterval&) const = default;
};

struct ViewportTilePlan {
    TileInterval visible;
    TileInterval corridor;
};

// Coordinates are relative to the origin of the tile grid. Round the
// sample corridor outward to whole tiles after clipping it to the source.
[[nodiscard]] inline ViewportTilePlan planViewportTiles(std::uint64_t first, std::uint64_t end,
                                                        std::uint64_t limit, std::uint64_t stride) {
    if (stride == 0 || first >= end || end > limit) {
        return {};
    }
    const auto margin = end - first;
    const auto before = first - std::min(first, margin);
    const auto after = end + std::min(limit - end, margin);
    return {{first / stride, 1 + (end - 1) / stride}, {before / stride, 1 + (after - 1) / stride}};
}

// One complete view, owned by the GUI. A rapid sequence of detail changes
// keeps the same fallback until a complete target is published.
template <class View> class ViewportPresentation {
  public:
    void requestAtomic(bool changed) { pending_ = pending_ || changed; }
    void confirm() { pending_ = false; }

    void publish(View view) {
        complete_.emplace(std::move(view));
        confirm();
    }

    [[nodiscard]] std::optional<View> takeComplete() { return std::exchange(complete_, std::nullopt); }

    void clear() {
        complete_.reset();
        confirm();
    }

    [[nodiscard]] const View* complete() const noexcept { return complete_ ? &*complete_ : nullptr; }
    [[nodiscard]] View* complete() noexcept { return complete_ ? &*complete_ : nullptr; }

    [[nodiscard]] const View* preview(bool failed) const noexcept {
        return pending_ && !failed ? complete() : nullptr;
    }

  private:
    std::optional<View> complete_;
    bool pending_ = false;
};

} // namespace iqscope::app
