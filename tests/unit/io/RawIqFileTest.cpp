#include "iqscope/io/RawIqFile.hpp"

#include "iqscope/io/GqrxFilename.hpp"
#include "iqscope/io/IqSynthesizer.hpp"
#include "iqscope/io/PacedIqSource.hpp"
#include <chrono>

#include <gtest/gtest.h>

#include <array>
#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <unistd.h>

namespace iqscope::io {
namespace {
using Bytes = std::array<unsigned char, 8>;
// Independent, literal little-endian fixture: I = 1.0, Q = -0.5.
constexpr Bytes sample{0x00, 0x00, 0x80, 0x3f, 0x00, 0x00, 0x00, 0xbf};
constexpr Bytes second{0x00, 0x00, 0x00, 0xc0, 0x00, 0x00, 0x80, 0x40};
constexpr Bytes nonFinite{0x00, 0x00, 0xc0, 0x7f, 0x00, 0x00, 0x80, 0x7f};
// Both byte offset and complex sample index exceed 32 bits.
constexpr std::uint64_t largeOffset = 40ULL * 1024 * 1024 * 1024;

class TempFile {
  public:
    TempFile() {
        std::array<char, 32> name{"/tmp/iqscope-io-XXXXXX"};
        fd_ = ::mkstemp(name.data());
        if (fd_ == -1) {
            throw std::system_error(errno, std::generic_category(), "mkstemp");
        }
        path_ = std::filesystem::path{name.data()};
    }
    ~TempFile() {
        (void)::close(fd_);
        (void)::unlink(path_.c_str());
    }
    TempFile(const TempFile&) = delete;
    TempFile& operator=(const TempFile&) = delete;

    void write(const Bytes& bytes, std::uint64_t offset = 0) const {
        if (::pwrite(fd_, bytes.data(), bytes.size(), static_cast<off_t>(offset)) !=
            static_cast<ssize_t>(bytes.size())) {
            throw std::runtime_error("Failed to write IQ fixture");
        }
    }
    void resize(std::uint64_t size) const {
        if (::ftruncate(fd_, static_cast<off_t>(size)) == -1) {
            throw std::system_error(errno, std::generic_category(), "ftruncate");
        }
    }
    [[nodiscard]] const std::filesystem::path& path() const { return path_; }

  private:
    int fd_{-1};
    std::filesystem::path path_;
};

RawIqFile open(const TempFile& file) {
    return openRawIqFile(file.path(), {"test-source"}, {2'500'000.0, 469'400'000.0});
}

TEST(PacedIqSourceTest, SynthesizerHistoryExpiresWithoutInvalidatingIssuedBlocks) {
    using namespace std::chrono_literals;
    PacedIqSource::Clock::time_point now{};
    const IqSynthesisParameters parameters{16, 1000.0, 1.0F, 0.0, IqTone{125.0}};
    PacedIqSource source(std::make_unique<IqSynthesizer>(SourceId{"replay-synth"}, parameters), {2ms, 4ms},
                         [&] { return now; });
    now += 1ms;
    EXPECT_EQ(std::get<ReadError>(source.acquireSamples({{0}, {1}})), ReadError::NotYetAvailable);
    EXPECT_TRUE(source.snapshot().segments.empty());
    now += 3ms;
    const auto first = source.acquireSamples({{0}, {4}});
    ASSERT_TRUE(std::holds_alternative<SampleBlock>(first));
    const auto& retained = std::get<SampleBlock>(first);
    now += 4ms;
    const auto published = source.snapshot();
    EXPECT_EQ(published.available, (SampleRange{{4}, {8}}));
    ASSERT_EQ(published.segments.size(), 1U);
    EXPECT_EQ(published.segments.front().range, (SampleRange{{0}, {8}}));
    EXPECT_EQ(std::get<ReadError>(source.acquireSamples(retained.range())), ReadError::Evicted);
    EXPECT_FLOAT_EQ(retained.at(0).i, 1.0F);
    EXPECT_EQ(retained.source(), published.id);
    now += 8ms;
    EXPECT_TRUE(source.snapshot().completed);
    EXPECT_EQ(source.snapshot().available, (SampleRange{{12}, {16}}));
    EXPECT_EQ(std::get<ReadError>(source.acquireSamples({{16}, {17}})), ReadError::EndOfSource);
}

TEST(RawIqFileTest, ReadsLittleEndianAndRange) {
    const TempFile file;
    file.write(sample);
    file.write(second, 8);
    const auto recording = open(file);
    const auto snapshot = recording.source->snapshot();
    EXPECT_EQ(snapshot.id, (SourceId{"test-source"}));
    EXPECT_TRUE(snapshot.completed);
    EXPECT_EQ(snapshot.available.count(), 2U);
    ASSERT_EQ(snapshot.segments.size(), 1U);
    EXPECT_DOUBLE_EQ(snapshot.segments.front().metadata.sampleRateHz, 2'500'000.0);
    EXPECT_EQ(snapshot.segments.front().metadata.centerFrequencyHz, 469'400'000.0);
    const auto result = recording.source->acquireSamples({{1}, {2}});
    ASSERT_TRUE(std::holds_alternative<SampleBlock>(result));
    const auto& block = std::get<SampleBlock>(result);
    EXPECT_EQ(block.range(), (SampleRange{{1}, {2}}));
    EXPECT_EQ(block.source(), snapshot.id);
    EXPECT_EQ(block.segment(), snapshot.segments.front().id);
    EXPECT_EQ(block.size(), 1U);
    EXPECT_FLOAT_EQ(block.at(0).i, -2.0F);
    EXPECT_FLOAT_EQ(block.at(0).q, 4.0F);
    EXPECT_THROW((void)block.at(1), std::out_of_range);
}

TEST(RawIqFileTest, FilenameHintsDoNotOverrideConfirmedMetadata) {
    const auto hints = parseGqrxFilename("gqrx_20261209_134500_469400000_2500000_fc.raw");
    if (!hints.has_value()) {
        ADD_FAILURE() << "Expected GQRX filename hints";
        return;
    }
    const TempFile file;
    file.write(sample);
    const auto recording =
        openRawIqFile(file.path(), {"manual-source"}, {1'000'000.0, std::nullopt, hints->suggestedFormat});
    const auto snapshot = recording.source->snapshot();
    ASSERT_EQ(snapshot.segments.size(), 1U);
    EXPECT_DOUBLE_EQ(snapshot.segments.front().metadata.sampleRateHz, 1'000'000.0);
    EXPECT_FALSE(snapshot.segments.front().metadata.centerFrequencyHz.has_value());
    EXPECT_EQ(snapshot.available.count(), 1U);
}

TEST(RawIqFileTest, BlockRetainsMappingAfterSourceDestruction) {
    const TempFile file;
    file.write(sample);
    auto recording = open(file);
    const auto result = recording.source->acquireSamples({{0}, {1}});
    const auto block = std::get<SampleBlock>(result);
    recording.source.reset();
    EXPECT_FLOAT_EQ(block.at(0).i, 1.0F);
    EXPECT_FLOAT_EQ(block.at(0).q, -0.5F);
}

TEST(RawIqFileTest, ConcurrentImmutableRangeReads) {
    const TempFile file;
    file.write(sample);
    file.write(second, 8);
    const auto recording = open(file);
    const std::jthread first([&recording] {
        for (int n = 0; n < 128; ++n) {
            const auto result = recording.source->acquireSamples({{0}, {1}});
            ASSERT_TRUE(std::holds_alternative<SampleBlock>(result));
            EXPECT_FLOAT_EQ(std::get<SampleBlock>(result).at(0).i, 1.0F);
        }
    });
    const std::jthread last([&recording] {
        for (int n = 0; n < 128; ++n) {
            const auto result = recording.source->acquireSamples({{1}, {2}});
            ASSERT_TRUE(std::holds_alternative<SampleBlock>(result));
            EXPECT_FLOAT_EQ(std::get<SampleBlock>(result).at(0).q, 4.0F);
        }
    });
}

TEST(RawIqFileTest, RejectsInvalidAndOutOfBoundsRanges) {
    const TempFile file;
    file.write(sample);
    const auto recording = open(file);
    const auto& source = *recording.source;
    EXPECT_EQ(std::get<ReadError>(source.acquireSamples({{0}, {0}})), ReadError::InvalidRange);
    EXPECT_EQ(std::get<ReadError>(source.acquireSamples({{2}, {1}})), ReadError::InvalidRange);
    EXPECT_EQ(std::get<ReadError>(source.acquireSamples({{0}, {2}})), ReadError::EndOfSource);
    EXPECT_EQ(std::get<ReadError>(source.acquireSamples({{1}, {2}})), ReadError::EndOfSource);
    const auto max = std::numeric_limits<std::uint64_t>::max();
    EXPECT_EQ(std::get<ReadError>(source.acquireSamples({{max - 1}, {max}})), ReadError::EndOfSource);
}

TEST(RawIqFileTest, CancellationBeforeAcquire) {
    const TempFile file;
    file.write(sample);
    const auto recording = open(file);
    std::stop_source stop;
    stop.request_stop();
    EXPECT_EQ(std::get<ReadError>(recording.source->acquireSamples({{0}, {1}}, stop.get_token())),
              ReadError::Cancelled);
}

TEST(RawIqFileTest, EmptyFileAndIncompleteTail) {
    const TempFile empty;
    const auto emptyRecording = open(empty);
    EXPECT_EQ(emptyRecording.source->snapshot().available.count(), 0U);
    EXPECT_EQ(std::get<ReadError>(emptyRecording.source->acquireSamples({{0}, {1}})), ReadError::EndOfSource);
    const TempFile partial;
    partial.write(sample);
    partial.resize(11);
    const auto recording = open(partial);
    EXPECT_EQ(recording.fileSizeBytes, 11U);
    EXPECT_EQ(recording.trailingBytes, 3U);
    EXPECT_EQ(recording.source->snapshot().available.count(), 1U);
    EXPECT_TRUE(std::holds_alternative<SampleBlock>(recording.source->acquireSamples({{0}, {1}})));
}

TEST(RawIqFileTest, SparseFileBeyondFourGiBAnd32BitSampleIndex) {
    const TempFile file;
    file.write(sample);
    file.write(second, largeOffset);
    const auto recording = open(file);
    EXPECT_EQ(recording.fileSizeBytes, largeOffset + 8U);
    const auto index = largeOffset / cf32LeSampleBytes;
    const auto result = recording.source->acquireSamples({{index}, {index + 1}});
    ASSERT_TRUE(std::holds_alternative<SampleBlock>(result));
    EXPECT_FLOAT_EQ(std::get<SampleBlock>(result).at(0).i, -2.0F);
    EXPECT_FLOAT_EQ(std::get<SampleBlock>(result).at(0).q, 4.0F);
}

TEST(RawIqFileTest, PreservesNonFiniteSamplesForInvalidDataDetection) {
    const TempFile file;
    file.write(nonFinite);
    const auto recording = open(file);
    const auto result = recording.source->acquireSamples({{0}, {1}});
    const auto value = std::get<SampleBlock>(result).at(0);
    EXPECT_FALSE(value.isFinite());
    EXPECT_TRUE(std::isnan(value.i));
    EXPECT_TRUE(std::isinf(value.q));
}

TEST(RawIqFileTest, InvalidMetadataAndNonRegularPath) {
    const TempFile file;
    EXPECT_THROW((void)openRawIqFile(file.path(), {"test"}, {0.0, {}}), std::invalid_argument);
    EXPECT_THROW((void)openRawIqFile(file.path(), {"test"}, {1.0, std::numeric_limits<double>::infinity()}),
                 std::invalid_argument);
    EXPECT_THROW((void)openRawIqFile("/tmp", {"test"}, {1.0, {}}), std::invalid_argument);
    EXPECT_THROW((void)openRawIqFile(file.path() / "missing", {"test"}, {1.0, {}}), std::system_error);
    const auto recording = openRawIqFile(file.path(), {"test"}, {1.0, {}});
    EXPECT_FALSE(recording.source->snapshot().segments.front().metadata.centerFrequencyHz.has_value());
}
} // namespace
} // namespace iqscope::io
