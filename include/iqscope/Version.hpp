#pragma once

#include <string_view>

namespace iqscope {
[[nodiscard]] auto version() noexcept -> std::string_view;
} // namespace iqscope
