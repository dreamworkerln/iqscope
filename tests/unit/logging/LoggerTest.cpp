#include "iqscope/logging/Logger.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>

namespace iqscope::logging {
namespace {

using namespace std::chrono_literals;

class TempLogDirectory {
  public:
    TempLogDirectory() {
        std::array<char, 32> name{"/tmp/iqscope-logs-XXXXXX"};
        if (::mkdtemp(name.data()) == nullptr) {
            throw std::runtime_error("mkdtemp failed");
        }
        path_ = std::filesystem::path{name.data()};
    }
    ~TempLogDirectory() {
        std::error_code error;
        std::filesystem::remove_all(path_, error);
    }
    TempLogDirectory(const TempLogDirectory&) = delete;
    TempLogDirectory& operator=(const TempLogDirectory&) = delete;
    [[nodiscard]] const std::filesystem::path& path() const { return path_; }

  private:
    std::filesystem::path path_;
};

std::string readText(const std::filesystem::path& path) {
    std::ifstream input(path);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

TEST(LoggerTest, CriticalBypassesQueueAndFlushesAfterStop) {
    const TempLogDirectory temp;
    Logger logger({temp.path(), 1, false});
    ASSERT_TRUE(logger.stats().fileOpened);
    logger.requestStop();
    logger.log(Category::Io, Level::Info, "ordinary after stop");
    logger.log(Category::Io, Level::Critical, "critical after stop");
    const auto text = readText(temp.path() / "iqscope.log");
    EXPECT_NE(text.find("[critical] [io]"), std::string::npos);
    EXPECT_NE(text.find("critical after stop"), std::string::npos);
    EXPECT_EQ(text.find("ordinary after stop"), std::string::npos);
    EXPECT_EQ(logger.stats().fileFailures, 0U);
}

TEST(LoggerTest, PreservesProducerIdentityAndFlushesNormalRecords) {
    const TempLogDirectory temp;
    Logger logger({temp.path(), 32, false});
    ASSERT_TRUE(logger.stats().fileOpened);
    logger.setCategory(Category::Fft, Level::Trace);
    logger.log(Category::Io, Level::Debug, "filtered out");
    // try-lock is allowed to drop even this single record on contention.
    // Retry boundedly until one has been accepted and flushed.
    const auto path = temp.path() / "iqscope.log";
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (std::chrono::steady_clock::now() < deadline) {
        logger.log(Category::Fft, Level::Trace, "normal producer record");
        if (readText(path).find("normal producer record") != std::string::npos) {
            break;
        }
        std::this_thread::sleep_for(100ms);
    }
    const auto text = readText(path);
    const auto producer = std::hash<std::thread::id>{}(std::this_thread::get_id());
    EXPECT_NE(text.find("[trace] [fft] [thread " + std::to_string(producer) + "] normal producer record"),
              std::string::npos);
    EXPECT_EQ(text.find("filtered out"), std::string::npos);
}

TEST(LoggerTest, FileOpenFailureFallsBackWithoutDependingOnUid) {
    const TempLogDirectory temp;
    const auto regularFile = temp.path() / "not-a-directory";
    std::ofstream(regularFile) << "fixture";
    Logger logger({regularFile, 2, false});
    EXPECT_FALSE(logger.stats().fileOpened);
    EXPECT_EQ(logger.stats().fileFailures, 1U);
    EXPECT_NO_THROW(logger.log(Category::App, Level::Error, "fallback error"));
    EXPECT_EQ(readText(regularFile), "fixture");
    EXPECT_EQ(logger.stats().stderrFailures, 0U);
}

TEST(LoggerTest, ReportsWriteOrFlushFailureUsingDevFull) {
    const TempLogDirectory temp;
    std::filesystem::create_symlink("/dev/full", temp.path() / "iqscope.log");
    Logger logger({temp.path(), 2, false});
    ASSERT_TRUE(logger.stats().fileOpened);
    EXPECT_NO_THROW(logger.log(Category::App, Level::Error, "disk full"));
    EXPECT_GT(logger.stats().fileFailures, 0U);
    EXPECT_EQ(logger.stats().stderrFailures, 0U);
}

TEST(LoggerTest, TruncatesOversizedEmergencyRecordWithAccounting) {
    const TempLogDirectory temp;
    Logger logger({temp.path(), 2, false});
    const std::string message(4096, 'x');
    logger.log(Category::App, Level::Error, message);
    const auto text = readText(temp.path() / "iqscope.log");
    EXPECT_NE(text.find(" [truncated]"), std::string::npos);
    EXPECT_EQ(text.find(message), std::string::npos);
    EXPECT_EQ(logger.stats().emergencyTruncated, 1U);
}

TEST(LoggerTest, RotatesAtConfiguredLimitAndRetainsFiveArchives) {
    constexpr std::uintmax_t limit = 10ULL * 1024 * 1024;
    const TempLogDirectory temp;
    const auto path = temp.path() / "iqscope.log";
    std::ofstream(path) << "old active";
    std::filesystem::resize_file(path, limit - 1);
    for (int i = 1; i <= 5; ++i) {
        std::ofstream(temp.path() / ("iqscope." + std::to_string(i) + ".log")) << i;
    }
    Logger logger({temp.path(), 2, false});
    ASSERT_TRUE(logger.stats().fileOpened);
    logger.log(Category::App, Level::Error, "rotate now");
    EXPECT_NE(readText(path).find("rotate now"), std::string::npos);
    EXPECT_EQ(std::filesystem::file_size(temp.path() / "iqscope.1.log"), limit - 1);
    EXPECT_EQ(readText(temp.path() / "iqscope.5.log"), "4");
    EXPECT_FALSE(std::filesystem::exists(temp.path() / "iqscope.6.log"));
}

} // namespace
} // namespace iqscope::logging
