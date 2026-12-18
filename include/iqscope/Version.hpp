#pragma once

#include <cstdint>
#include <string_view>

namespace iqscope {

enum class GitWorktree : std::uint8_t { Unknown, Clean, Dirty };

struct BuildInfo {
    std::string_view version;
    std::string_view gitSha;
    std::string_view gitShortSha;
    std::string_view gitBranch;
    GitWorktree gitWorktree;
    std::string_view configuration;
    std::string_view buildTimestampUtc;
    std::string_view compiler;
    std::string_view compilerVersion;
    std::string_view cppStandard;
    std::string_view qtVersion;
    std::string_view fftwVersion;
    std::string_view sanitizer;
    std::string_view targetArchitecture;
    bool guiEnabled;
    bool testsEnabled;
};

[[nodiscard]] auto version() noexcept -> std::string_view;
[[nodiscard]] auto buildInfo() noexcept -> const BuildInfo&;

} // namespace iqscope
