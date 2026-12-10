#pragma once

#include "iqscope/logging/LogTypes.hpp"

#include <filesystem>
#include <memory>
#include <optional>
#include <string_view>

namespace iqscope::logging {

struct LogConfig {
    // Empty directory selects XDG_STATE_HOME or HOME/.local/state.
    std::filesystem::path directory;
    std::size_t queueCapacity{4096};
    bool mirrorToStderr{false};
};

struct LogStats {
    QueueStats queue;
    std::uint64_t fileFailures{};
    std::uint64_t stderrFailures{};
    std::uint64_t emergencyTruncated{};
    bool fileOpened{};
};

[[nodiscard]] std::filesystem::path defaultLogDirectory();

// Explicitly owned service. All callers must finish before destruction.
// Ordinary messages never perform I/O. Error/Critical are synchronous,
// bypass the queue, and flush immediately. Do not use from signal handlers.
class Logger {
  public:
    explicit Logger(const LogConfig& config = {});
    ~Logger();
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    void setGlobal(Level level) noexcept;
    void setCategory(Category category, std::optional<Level> level) noexcept;
    [[nodiscard]] bool enabled(Category category, Level level) const noexcept;
    void log(Category category, Level level, std::string_view message);
    [[nodiscard]] LogStats stats() const noexcept;

    // Close the normal queue without draining it; wake the worker. Destruction
    // joins the worker and can wait for already in-progress I/O. The app must
    // enforce the process-level shutdown policy separately (ADR-005).
    void requestStop();

  private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace iqscope::logging
