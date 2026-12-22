#pragma once

#include "ViewerCompute.hpp"
#include "ViewerViewport.hpp"

#include <set>
#include <span>

namespace iqscope::app {

// GUI-owned view and its interests. Workers only access sources and cache payloads.
class WaveformTiles {
  public:
    explicit WaveformTiles(std::shared_ptr<ViewerCompute> compute);
    ~WaveformTiles();

    void setSource(std::shared_ptr<const io::IIqDataSource> source, io::SampleRange bounds);
    void updateAvailability(const io::SourceSnapshot& snapshot);
    void setViewport(io::SampleRange visible, std::size_t columns);
    void setAtomicUpdates(bool enabled);
    void setPrefetchEnabled(bool enabled);
    [[nodiscard]] bool advance();
    void beginShutdown();
    [[nodiscard]] bool shutdownComplete();

    [[nodiscard]] bool ready() const noexcept { return ready_; }
    [[nodiscard]] bool failed() const noexcept { return failed_; }
    [[nodiscard]] bool active() const noexcept { return retryVisible_ || !jobs_.empty(); }
    [[nodiscard]] bool showingPreview() const noexcept;
    struct DisplayFrame {
        io::SampleRange viewport;
        std::span<const WaveformLease> tiles;
        bool held{};
    };
    [[nodiscard]] DisplayFrame displayFrame(bool followLive = false) const noexcept;

    struct Frame {
        io::SampleRange viewport;
        std::vector<WaveformLease> tiles;
    };
    [[nodiscard]] const Frame* completeFrame() const noexcept { return presentation_.complete(); }

  private:
    struct Selection {
        std::uint64_t span{};
        std::uint64_t first{};
        std::uint64_t end{};
        std::uint64_t prefetchFirst{};
        std::uint64_t prefetchEnd{};
        bool operator==(const Selection&) const = default;
    };

    struct Revision {
        explicit Revision(std::uint64_t revision) : number(revision) {}
        const std::uint64_t number;
        std::mutex mutex;
        bool retired{};
    };

    struct TileWork {
        std::shared_ptr<const io::IIqDataSource> source;
        io::SampleRange range;
        WaveformTileKey key;
        std::shared_ptr<WaveformCache> cache;
        std::shared_ptr<Revision> revision;
        std::shared_ptr<std::atomic<bool>> visible;

        [[nodiscard]] TaskOutcome operator()(TaskResources& resources, const std::stop_token& stop) const;
    };

    struct Job {
        WaveformTileKey key;
        std::uint64_t id;
        std::shared_ptr<std::atomic<bool>> visible;
        std::uint64_t priorityVersion{};
        std::future<TaskOutcome> result;
        bool cancelled{};
    };

    [[nodiscard]] io::SampleRange tileRange(std::uint64_t index) const;
    [[nodiscard]] WaveformTileKey tileKey(std::uint64_t index) const;
    [[nodiscard]] bool wanted(const WaveformTileKey& key) const;
    void updateInterests();
    void cancel(Job& job);
    void releaseSource();
    void submit(std::uint64_t index, bool visible);
    void collect(Job& job);
    void updateDisplay();
    void prefetch();

    std::shared_ptr<ViewerCompute> compute_;
    std::shared_ptr<const io::IIqDataSource> source_;
    std::shared_ptr<Revision> revision_;
    std::vector<io::SignalSegment> segments_;
    io::SampleRange bounds_{};
    std::uint64_t origin_{};
    bool availabilityChanged_{};
    Selection view_{};
    std::vector<Job> jobs_;
    io::SampleRange viewport_{};
    ViewportPresentation<Frame> presentation_;
    std::vector<WaveformLease> partial_;
    std::set<std::uint64_t> unavailable_;
    std::set<std::uint64_t> attemptedPrefetch_;
    bool dirty_{};
    bool ready_{};
    bool failed_{};
    bool closing_{};
    bool retryVisible_{};
    bool atomicUpdates_ = true;
    bool prefetchEnabled_ = true;
};

} // namespace iqscope::app
