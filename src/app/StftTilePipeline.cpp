#include "StftTilePipeline.hpp"

#include "iqscope/fft/StftLod.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <exception>
#include <limits>
#include <list>
#include <vector>

namespace iqscope::app {
namespace {

#ifdef IQSCOPE_PROFILING
using Clock = std::chrono::steady_clock;
#endif
using Lease = cache::CacheLease<fft::StftBlock>;
using Plan = fft::StftTilePlan;
using Source = std::shared_ptr<const io::IIqDataSource>;

template <class CanEvict>
TaskOutcome computeTile(const io::IIqDataSource& source, fft::StftTileCache& cache, const Plan& plan,
                        TaskResources& resources, const std::stop_token& stop, bool& stalePublication,
                        CanEvict canEvict) {
    if (cache.acquire(plan)) {
        return TaskOutcome::Completed;
    }
    auto& context = resources.fft.context();
    const auto& key = plan.key();
    const fft::Window window(key.window, key.fftSize, key.fftSize * sizeof(float));
    auto result = fft::StftLodEngine::compute(source, plan, context, window, stop);
    auto* block = std::get_if<fft::StftBlock>(&result);
    if (!block) {
        return std::get<io::ReadError>(result) == io::ReadError::Cancelled ? TaskOutcome::Cancelled
                                                                           : TaskOutcome::Failed;
    }
    if (stop.stop_requested()) {
        return TaskOutcome::Cancelled;
    }
    auto tile = std::make_unique<fft::StftBlock>(std::move(*block));
    cache::CachePayload<fft::StftBlock> payload(std::move(resources.result), std::move(tile));
    switch (cache.publish(plan, payload, canEvict())) {
    case cache::CachePublishResult::Published:
    case cache::CachePublishResult::Duplicate:
        return TaskOutcome::Completed;
    case cache::CachePublishResult::Stale:
        stalePublication = true;
        return TaskOutcome::Cancelled;
    case cache::CachePublishResult::TooLarge:
        return TaskOutcome::Impossible;
    case cache::CachePublishResult::Deferred:
        return TaskOutcome::Deferred;
    case cache::CachePublishResult::Invalid:
        return TaskOutcome::Failed;
    }
    return TaskOutcome::Failed;
}

} // namespace

namespace detail {

struct StftGeneration {
    std::stop_source stop;
};

struct Flight;

struct Subscription {
    Subscription(std::uint64_t requestId, Plan target, const std::shared_ptr<StftGeneration>& owner,
                 TaskPriority requested, std::uint64_t groupId)
        : id(requestId), plan(std::move(target)), generation(owner), priority(requested), group(groupId),
          future(promise.get_future().share()) {}

    std::uint64_t id;
    Plan plan;
    std::weak_ptr<StftGeneration> generation;
    TaskPriority priority;
    std::uint64_t group;
    std::promise<TaskOutcome> promise;
    std::shared_future<TaskOutcome> future;
    std::weak_ptr<Flight> flight;
    std::weak_ptr<StftRequestControl> control;
    std::atomic<bool> revoked{false};
    std::atomic<bool> pending{false};
};

struct Flight {
    Flight(Source source, Plan plan) : source(std::move(source)), plan(std::move(plan)) {}
    Source source;
    Plan plan;
    std::list<std::shared_ptr<Subscription>> subscribers;
    std::uint64_t schedulerId{};
    std::uint64_t priorityVersion{1};
    TaskPriority priority{TaskPriority::Background};
    std::uint64_t group{};
    bool stopped{};
#ifdef IQSCOPE_PROFILING
    Clock::time_point stoppedAt{};
#endif
};

struct Flights {
    std::shared_ptr<Flight> active;
    std::shared_ptr<Flight> successor;
};

struct StftRequestControl {
    using StopCallback = std::stop_callback<std::function<void()>>;

    StftRequestControl(std::weak_ptr<StftInFlightState> registry, std::shared_ptr<Subscription> subscription)
        : registry(std::move(registry)), subscription(std::move(subscription)) {}
    ~StftRequestControl();
    void observe(const std::stop_token& token);
    void cancel() noexcept;

    std::weak_ptr<StftInFlightState> registry;
    std::shared_ptr<Subscription> subscription;
    std::unique_ptr<StopCallback> generationStop;
};

struct PriorityChange {
    std::uint64_t job{};
    TaskPriority priority{TaskPriority::Background};
    std::uint64_t group{};
    std::uint64_t version{};
};

struct AcceptedSubscription {
    TaskSubmitStatus status{TaskSubmitStatus::Accepted};
    std::shared_ptr<StftRequestControl> control;
    std::shared_ptr<Flight> newFlight;
    PriorityChange priority;
    bool freshControl{};
};

struct StftInFlightState : std::enable_shared_from_this<StftInFlightState> {
    StftInFlightState(resources::ResourceBudget& budget, SchedulerLimits limits, std::size_t cacheBytes,
                      std::size_t subscriptionLimit)
        : StftInFlightState(std::make_shared<fft::StftTileCache>(budget, cacheBytes), {}, limits,
                            subscriptionLimit) {
        scheduler = std::make_shared<TaskScheduler>(
            budget, limits, [cache = cache](std::size_t bytes) { return cache->evictBytes(bytes); });
    }

    StftInFlightState(std::shared_ptr<fft::StftTileCache> sharedCache,
                      std::shared_ptr<TaskScheduler> sharedScheduler, const SchedulerLimits& limits,
                      std::size_t subscriptionLimit)
        : cache(std::move(sharedCache)), scheduler(std::move(sharedScheduler)),
          jobLimit(limits.totalWaiting +
                   std::min(static_cast<std::size_t>(limits.workers),
                            std::numeric_limits<std::size_t>::max() - limits.totalWaiting)) {
        stats.subscriptionLimit = subscriptionLimit;
    }

    std::shared_ptr<StftRequestControl> makeControl(const std::shared_ptr<Subscription>& sub) {
        auto control = std::make_shared<StftRequestControl>(weak_from_this(), sub);
        sub->control = control;
        return control;
    }

    void resolve(Subscription& sub, TaskOutcome outcome) {
        if (sub.pending) {
            --stats.activeSubscriptions;
            sub.pending = false;
        }
        sub.promise.set_value(outcome);
    }

    PriorityChange refreshPriority(Flight& flight) {
        const auto best =
            std::min_element(flight.subscribers.begin(), flight.subscribers.end(),
                             [](const auto& a, const auto& b) { return a->priority < b->priority; });
        if (best == flight.subscribers.end()) {
            return {};
        }
        if (flight.priority == (*best)->priority && flight.group == (*best)->group) {
            return {};
        }
        flight.priority = (*best)->priority;
        flight.group = (*best)->group;
        ++flight.priorityVersion;
        ++stats.priorityUpdates;
        return {flight.schedulerId, flight.priority, flight.group, flight.priorityVersion};
    }

    void applyPriority(const PriorityChange& change) {
        if (change.job != 0) {
            scheduler->reprioritize(
                change.job, {.priority = change.priority, .group = change.group, .version = change.version});
        }
    }

    AcceptedSubscription accept(Source source, Plan plan, const std::shared_ptr<StftGeneration>& generation,
                                TaskPriority priority, std::uint64_t group) {
        const std::scoped_lock lock(mutex);
        ++stats.requests;
        if (closed || generation->stop.stop_requested()) {
            return {.status = TaskSubmitStatus::Closed, .control = {}, .newFlight = {}, .priority = {}};
        }
        auto sub =
            std::make_shared<Subscription>(++lastRequest, std::move(plan), generation, priority, group);
        if (cache->acquire(sub->plan)) {
            ++stats.cacheHits;
            auto control = makeControl(sub);
            resolve(*sub, TaskOutcome::Completed);
            return {.control = std::move(control), .newFlight = {}, .priority = {}, .freshControl = true};
        }

        auto found = flights.find(sub->plan.key());
        if (found != flights.end()) {
            for (const auto& flight : {found->second.active, found->second.successor}) {
                if (flight) {
                    if (auto existing = coalesce(*flight, *sub, generation)) {
                        ++stats.coalesced;
                        return {.control = std::move(existing),
                                .newFlight = {},
                                .priority = refreshPriority(*flight)};
                    }
                }
            }
        }
        if (stats.activeSubscriptions >= stats.subscriptionLimit) {
            return rejected(priority);
        }
        return attach(std::move(source), sub, found);
    }

    std::shared_ptr<StftRequestControl> coalesce(const Flight& flight, const Subscription& request,
                                                 const std::shared_ptr<StftGeneration>& generation) {
        for (const auto& sub : flight.subscribers) {
            if (sub->generation.lock() == generation &&
                sub->plan.request().frames == request.plan.request().frames && !sub->revoked.load()) {
                if (auto handle = sub->control.lock()) {
                    sub->priority = request.priority;
                    sub->group = request.group;
                    return handle;
                }
            }
        }
        return {};
    }

    using Index = std::unordered_map<fft::StftTileKey, Flights, fft::StftTileKeyHash>;

    AcceptedSubscription attach(Source source, const std::shared_ptr<Subscription>& sub,
                                Index::iterator found) {
        const auto requestedEnd = sub->plan.request().frames.end;
        std::shared_ptr<Flight> chosen;
        if (found != flights.end()) {
            const auto& active = found->second.active;
            chosen = !active->stopped && active->plan.request().frames.end >= requestedEnd
                         ? active
                         : found->second.successor;
        }
        const auto newJob = !chosen;
        if (newJob && stats.inFlight >= jobLimit) {
            return rejected(sub->priority);
        }

        auto control = makeControl(sub);
        std::shared_ptr<Flight> dispatch;
        if (newJob) {
            chosen = std::make_shared<Flight>(std::move(source), sub->plan);
        } else if (chosen->plan.request().frames.end < requestedEnd) {
            // Only a successor can need widening; an active job's plan is immutable.
            chosen->plan = sub->plan;
            chosen->source = std::move(source);
        }
        chosen->subscribers.push_back(sub);
        if (newJob) {
            if (found == flights.end()) {
                flights.emplace(sub->plan.key(), Flights{chosen, {}});
                dispatch = chosen;
            } else {
                found->second.successor = chosen;
            }
            ++stats.newJobs;
            ++stats.inFlight;
        } else {
            ++stats.joined;
        }
        sub->flight = chosen;
        sub->pending = true;
        ++stats.activeSubscriptions;
        stats.peakSubscriptionsPerJob = std::max(stats.peakSubscriptionsPerJob, chosen->subscribers.size());
        return {.control = std::move(control),
                .newFlight = std::move(dispatch),
                .priority = refreshPriority(*chosen),
                .freshControl = true};
    }

    AcceptedSubscription rejected(TaskPriority priority) {
        ++stats.rejected;
        const auto status = priority == TaskPriority::Prefetch     ? TaskSubmitStatus::Dropped
                            : priority == TaskPriority::Background ? TaskSubmitStatus::Backpressure
                                                                   : TaskSubmitStatus::Overload;
        return {.status = status, .control = {}, .newFlight = {}, .priority = {}};
    }

    bool markStopped(Flight& job) {
        if (job.stopped) {
            return false;
        }
        job.stopped = true;
#ifdef IQSCOPE_PROFILING
        job.stoppedAt = Clock::now();
#endif
        ++stats.jobStopRequests;
        return true;
    }

    void abandon(Subscription& sub) noexcept try {
        if (sub.revoked.exchange(true) || !sub.pending.load()) {
            return;
        }
        PriorityChange change;
        std::uint64_t stopId = 0;
        std::shared_ptr<Flight> flight;
        {
            const std::scoped_lock lock(mutex);
            flight = sub.flight.lock();
            if (!sub.pending || !flight) {
                return;
            }
            resolve(sub, TaskOutcome::Cancelled);
            ++stats.cancelledSubscriptions;
            flight->subscribers.remove_if([&](const auto& item) { return item.get() == &sub; });
            if (flight->subscribers.empty()) {
                const auto found = flights.find(flight->plan.key());
                if (found != flights.end() && found->second.successor == flight) {
                    found->second.successor.reset();
                    --stats.inFlight;
                } else if (markStopped(*flight)) {
                    stopId = flight->schedulerId;
                }
            } else {
                change = refreshPriority(*flight);
            }
        }
        if (stopId) {
            (void)scheduler->cancel(stopId);
        }
        applyPriority(change);
    } catch (...) {
        // A partially cancelled subscription cannot safely be reused.
        std::terminate();
    }

    Lease readyLease(const Subscription& sub) {
        const std::scoped_lock lock(mutex);
        const auto generation = sub.generation.lock();
        if (closed || sub.revoked.load() || !generation || generation->stop.stop_requested()) {
            ++stats.staleDeliveries;
            return {};
        }
        if (sub.future.wait_for(std::chrono::seconds(0)) != std::future_status::ready ||
            sub.future.get() != TaskOutcome::Completed) {
            return {};
        }
        return cache->acquire(sub.plan);
    }

    void launch(const std::shared_ptr<Flight>& job) {
        try {
            auto target = launchTarget(*job);
            if (!target) {
                finish(job, TaskOutcome::Cancelled);
                return;
            }
            auto submission = makeTask(job, *target);
            if (submission.status != TaskSubmitStatus::Accepted) {
                const auto outcome = submission.status == TaskSubmitStatus::Closed ||
                                             submission.status == TaskSubmitStatus::Dropped
                                         ? TaskOutcome::Cancelled
                                         : TaskOutcome::Deferred;
                finish(job, outcome);
                return;
            }
            bool stopNow;
            PriorityChange change;
            {
                const std::scoped_lock lock(mutex);
                job->schedulerId = submission.id;
                stopNow = closed || job->stopped;
                change = {submission.id, job->priority, job->group, job->priorityVersion};
            }
            if (stopNow) {
                (void)scheduler->cancel(submission.id);
            } else {
                applyPriority(change);
            }
        } catch (...) {
            finish(job, TaskOutcome::Failed);
        }
    }

    struct LaunchTarget {
        Source source;
        Plan plan;
        TaskPriority priority;
        std::uint64_t group;
    };

    std::optional<LaunchTarget> launchTarget(const Flight& job) {
        const std::scoped_lock lock(mutex);
        if (closed || job.stopped) {
            return std::nullopt;
        }
        return LaunchTarget{job.source, job.plan, job.priority, job.group};
    }

    TaskSubmission makeTask(const std::shared_ptr<Flight>& job, const LaunchTarget& target) {
        auto work = [source = target.source, cache = cache, plan = target.plan, weak = weak_from_this(),
                     job](TaskResources& resources, const std::stop_token& stop) {
            const auto canEvict = [&] {
                if (const auto state = weak.lock()) {
                    const std::scoped_lock lock(state->mutex);
                    return job->priority != TaskPriority::Prefetch && !job->stopped;
                }
                return false;
            };
            bool stale = false;
            const auto outcome = computeTile(*source, *cache, plan, resources, stop, stale, canEvict);
            if (stale) {
                if (const auto state = weak.lock()) {
                    const std::scoped_lock lock(state->mutex);
                    ++state->stats.stalePublications;
                }
            }
            return outcome;
        };
        auto completed = [weak = weak_from_this(), job](TaskOutcome outcome) {
            if (const auto state = weak.lock()) {
                state->finish(job, outcome);
            }
        };
        return scheduler->submit({target.priority, target.group, target.plan.reservationBytes(),
                                  target.plan.workspaceBytes(), target.plan.key().fftSize, std::move(work),
                                  resources::MemoryAccuracy::Estimated, TaskKind::StftTile,
                                  std::move(completed)});
    }

    void finish(const std::shared_ptr<Flight>& job, TaskOutcome outcome) {
        std::shared_ptr<Flight> next;
        {
            const std::scoped_lock lock(mutex);
            const auto found = flights.find(job->plan.key());
            if (found == flights.end() || found->second.active != job) {
                return;
            }
            for (const auto& sub : job->subscribers) {
                resolve(*sub, sub->revoked.load() ? TaskOutcome::Cancelled : outcome);
            }
            job->subscribers.clear();
            --stats.inFlight;
            if (outcome == TaskOutcome::Cancelled) {
                ++stats.cancelledJobs;
            }
#ifdef IQSCOPE_PROFILING
            if (job->stopped) {
                const auto elapsed =
                    std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - job->stoppedAt);
                cancellationTimes[nextCancellation] = elapsed;
                nextCancellation = (nextCancellation + 1) % cancellationTimes.size();
                cancellationCount = std::min(cancellationCount + 1, cancellationTimes.size());
            }
#endif
            next = std::move(found->second.successor);
            if (next && !closed) {
                found->second.active = next;
            } else {
                flights.erase(found);
                next.reset();
            }
        }
        if (next) {
            launch(next);
        }
    }

    template <class Predicate>
    void invalidateFlights(Predicate matches, std::vector<std::uint64_t>& stopIds) {
        for (auto& [key, slot] : flights) {
            if (!matches(key)) {
                continue;
            }
            cancelSubscribers(*slot.active);
            if (markStopped(*slot.active) && slot.active->schedulerId) {
                stopIds.push_back(slot.active->schedulerId);
            }
            if (slot.successor) {
                cancelSubscribers(*slot.successor);
                slot.successor.reset();
                --stats.inFlight;
            }
        }
    }

    void cancelSubscribers(Flight& job) {
        for (const auto& sub : job.subscribers) {
            sub->revoked = true;
            resolve(*sub, TaskOutcome::Cancelled);
            ++stats.cancelledSubscriptions;
        }
        job.subscribers.clear();
    }

    StftRequestSnapshot snapshot() {
        StftRequestSnapshot result;
#ifdef IQSCOPE_PROFILING
        decltype(cancellationTimes) values;
        std::size_t count;
#endif
        {
            const std::scoped_lock lock(mutex);
            result = stats;
#ifdef IQSCOPE_PROFILING
            values = cancellationTimes;
            count = cancellationCount;
#endif
        }
#ifdef IQSCOPE_PROFILING
        if (count != 0) {
            std::sort(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(count));
            result.cancellationLatency = resources::LatencySummary{
                count, values[(count - 1) / 2], values[(95 * count + 99) / 100 - 1], values[count - 1]};
        }
#endif
        return result;
    }

    std::mutex mutex;
    std::shared_ptr<fft::StftTileCache> cache;
    std::shared_ptr<TaskScheduler> scheduler;
    const std::size_t jobLimit;
    Index flights;
    StftRequestSnapshot stats;
#ifdef IQSCOPE_PROFILING
    std::array<std::chrono::nanoseconds, 256> cancellationTimes{};
    std::size_t cancellationCount{};
    std::size_t nextCancellation{};
#endif
    std::uint64_t lastRequest{};
    bool closed{};
};

StftRequestControl::~StftRequestControl() { cancel(); }

void StftRequestControl::cancel() noexcept {
    if (const auto state = registry.lock()) {
        state->abandon(*subscription);
    }
}

void StftRequestControl::observe(const std::stop_token& token) {
    generationStop = std::make_unique<StopCallback>(token, [weak = registry, sub = subscription] {
        if (const auto state = weak.lock()) {
            state->abandon(*sub);
        }
    });
}

} // namespace detail

StftConsumer::StftConsumer() : generation_(std::make_shared<detail::StftGeneration>()) {}

StftConsumer::~StftConsumer() { generation()->stop.request_stop(); }

std::shared_ptr<detail::StftGeneration> StftConsumer::generation() const {
    const std::scoped_lock lock(mutex_);
    return generation_;
}

void StftConsumer::advanceGeneration() {
    auto next = std::make_shared<detail::StftGeneration>();
    {
        const std::scoped_lock lock(mutex_);
        next.swap(generation_);
    }
    next->stop.request_stop();
}

std::uint64_t StftRequestHandle::id() const noexcept { return control_ ? control_->subscription->id : 0; }

std::shared_future<TaskOutcome> StftRequestHandle::completion() const {
    return control_ ? control_->subscription->future : std::shared_future<TaskOutcome>{};
}

Lease StftRequestHandle::acquire() const {
    if (control_) {
        if (const auto state = control_->registry.lock()) {
            return state->readyLease(*control_->subscription);
        }
    }
    return {};
}

void StftRequestHandle::cancel() noexcept {
    if (control_) {
        control_->cancel();
    }
}

StftTilePipeline::StftTilePipeline(resources::ResourceBudget& budget, SchedulerLimits limits,
                                   std::size_t cacheBytes, std::size_t subscriptionLimit)
    : state_(std::make_shared<detail::StftInFlightState>(budget, limits, cacheBytes, subscriptionLimit)) {}

StftTilePipeline::StftTilePipeline(std::shared_ptr<fft::StftTileCache> cache,
                                   std::shared_ptr<TaskScheduler> scheduler, SchedulerLimits limits,
                                   std::size_t subscriptionLimit)
    : state_(std::make_shared<detail::StftInFlightState>(std::move(cache), std::move(scheduler), limits,
                                                         subscriptionLimit)),
      ownsScheduler_(false) {}

StftTilePipeline::~StftTilePipeline() {
    std::vector<std::uint64_t> stopIds;
    {
        const std::scoped_lock lock(state_->mutex);
        state_->closed = true;
        state_->invalidateFlights([](const auto&) { return true; }, stopIds);
    }
    if (ownsScheduler_) {
        state_->scheduler->shutdown();
    } else {
        for (const auto id : stopIds) {
            (void)state_->scheduler->cancel(id);
        }
    }
}

bool StftTilePipeline::advanceRevision(const io::SourceId& source, std::uint64_t revision) {
    std::vector<std::uint64_t> stopIds;
    {
        const std::scoped_lock lock(state_->mutex);
        if (!state_->cache->advanceRevision(source, revision)) {
            return false;
        }
        state_->invalidateFlights(
            [&](const auto& key) { return key.source == source && key.dataRevision != revision; }, stopIds);
    }
    for (const auto id : stopIds) {
        (void)state_->scheduler->cancel(id);
    }
    state_->scheduler->notifyResourcesChanged();
    return true;
}

void StftTilePipeline::removeSource(const io::SourceId& source) {
    std::vector<std::uint64_t> stopIds;
    {
        const std::scoped_lock lock(state_->mutex);
        state_->cache->removeSource(source);
        state_->invalidateFlights([&](const auto& key) { return key.source == source; }, stopIds);
    }
    for (const auto id : stopIds) {
        (void)state_->scheduler->cancel(id);
    }
    state_->scheduler->notifyResourcesChanged();
}

Lease StftTilePipeline::acquire(const Plan& plan) { return state_->cache->acquire(plan); }

StftTileSubmission StftTilePipeline::submit(Source source, Plan plan, const StftConsumer& consumer,
                                            TaskPriority priority, std::uint64_t group) {
    if (!source || priority > TaskPriority::Background) {
        return {};
    }
    auto generation = consumer.generation();
    auto accepted = state_->accept(std::move(source), std::move(plan), generation, priority, group);
    state_->applyPriority(accepted.priority);
    if (accepted.newFlight) {
        state_->launch(accepted.newFlight);
    }
    if (accepted.freshControl) {
        accepted.control->observe(generation->stop.get_token());
    }
    return {accepted.status, StftRequestHandle(std::move(accepted.control))};
}

TaskScheduler& StftTilePipeline::scheduler() noexcept { return *state_->scheduler; }
Lease StftTilePipeline::acquireProgressive(const Plan& exact, const Plan& preview) {
    auto comparable = preview.key();
    if (exact.key().lod.mode != fft::StftLodMode::Exact || comparable.lod.mode != fft::StftLodMode::Sparse) {
        return {};
    }
    comparable.lod.mode = fft::StftLodMode::Exact;
    comparable.lod.previewSamples = 0;
    if (comparable != exact.key() || exact.request().frames != preview.request().frames) {
        return {};
    }
    if (auto lease = acquire(exact)) {
        return lease;
    }
    return acquire(preview);
}

cache::CacheEntryObservation StftTilePipeline::observe(const Plan& plan) {
    return state_->cache->observe(plan);
}

bool StftTilePipeline::contains(const Plan& plan) const { return state_->cache->contains(plan); }

cache::CacheSnapshot StftTilePipeline::cacheSnapshot() const { return state_->cache->snapshot(); }
StftRequestSnapshot StftTilePipeline::requestSnapshot() const { return state_->snapshot(); }

} // namespace iqscope::app
