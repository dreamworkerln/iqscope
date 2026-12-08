#include "iqscope/Version.hpp"

namespace iqscope {
auto version() noexcept -> std::string_view {
    return IQSCOPE_VERSION;
}
} // namespace iqscope
