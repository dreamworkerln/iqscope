#include "iqscope/Version.hpp"

#include "BuildInfoGenerated.hpp"

namespace iqscope {

auto version() noexcept -> std::string_view { return buildInfo().version; }

auto buildInfo() noexcept -> const BuildInfo& { return detail::buildInfo; }

} // namespace iqscope
