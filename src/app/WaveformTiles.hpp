#pragma once

#include "iqscope/io/IqWaveform.hpp"

#include <QThreadPool>
#include <compare>
#include <future>
#include <map>
#include <span>

namespace iqscope::app {

// GUI-owned cache and admission for the waveform. Jobs never access this object.
class WaveformTiles {
  public:
    WaveformTiles();
    ~WaveformTiles();

    void setSource(std::shared_ptr<const io::IIqDataSource> source, io::SampleRange bounds);
    void setViewport(io::SampleRange visible, std::size_t columns);
    [[nodiscard]] bool advance();
    void beginShutdown();
    [[nodiscard]] bool shutdownComplete();

    [[nodiscard]] bool ready() const noexcept { return ready_; }
    [[nodiscard]] bool failed() const noexcept { return failed_; }
    [[nodiscard]] bool active() const noexcept { return !jobs_.empty(); }
    [[nodiscard]] std::span<const io::WaveformPoint> points() const noexcept { return display_; }

  private:
    struct Key {
        std::uint64_t samplesPerPoint;
        std::uint64_t index;
        auto operator<=>(const Key&) const = default;
    };

    struct Selection {
        std::uint64_t samplesPerPoint{};
        std::uint64_t first{};
        std::uint64_t end{};
        bool operator==(const Selection&) const = default;
    };

    struct Job {
        Key key;
        std::shared_ptr<const io::IIqDataSource> source;
        std::stop_source stop;
        std::future<io::WaveformReadResult> result;
    };

    struct Entry {
        // Empty points indicate failure.
        std::vector<io::WaveformPoint> points;
        std::uint64_t lastUse;
    };

    [[nodiscard]] bool wanted(Key key) const;
    [[nodiscard]] bool keepJob(const Job& job) const;
    void submit(Key key);
    void collect(Job& job);
    void updateDisplay();

    std::shared_ptr<const io::IIqDataSource> source_;
    io::SampleRange bounds_{};
    Selection view_{};
    QThreadPool pool_;
    std::vector<Job> jobs_;
    std::map<Key, Entry> cache_;
    std::vector<io::WaveformPoint> display_;
    std::uint64_t clock_{};
    bool dirty_{};
    bool ready_{};
    bool failed_{};
    bool closing_{};
};

} // namespace iqscope::app
