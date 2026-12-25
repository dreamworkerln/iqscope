#include "TaskScheduler.hpp"

#include <QThread>
#include <QThreadPool>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <list>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace iqscope::app {
namespace {

using Clock = std::chrono::steady_clock;
using resources::MemoryAccuracy;
using resources::MemoryCategory;
using resources::ReservationStatus;

constexpr std::array<std::size_t, 15> weights{0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 3};
constexpr auto agingInterval = std::chrono::seconds(2);
enum class WaitReason : std::uint8_t { Ready, Memory, Context };
constexpr auto idleLifetime = std::chrono::seconds(30);

#ifdef IQSCOPE_PROFILING
using Duration = std::chrono::nanoseconds;

struct Durations {
    std::array<Duration, 256> values{};
    std::size_t next{};
    std::size_t count{};

    void add(Duration elapsed) noexcept {
        values[next] = elapsed;
        next = (next + 1) % values.size();
        count = std::min(values.size(), count + 1);
    }

    [[nodiscard]] std::optional<resources::LatencySummary> summarize() {
        if (count == 0) {
            return std::nullopt;
        }
        std::sort(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(count));
        return resources::LatencySummary{count, values[(count - 1) / 2], values[(95 * count + 99) / 100 - 1],
                                         values[count - 1]};
    }
};
#endif

std::size_t index(TaskPriority priority) { return static_cast<std::size_t>(priority); }

void validateLimits(const SchedulerLimits& limits) {
    if (limits.workers < 1) {
        throw std::invalid_argument("TaskScheduler requires at least one worker");
    }
}

struct Job {
    std::uint64_t id{};
    TaskRequest request;
    Clock::time_point submitted;
#ifdef IQSCOPE_PROFILING
    std::optional<Duration> elapsed{};
#endif
    std::promise<TaskOutcome> completion;
    std::stop_source stop;
    WaitReason wait{WaitReason::Ready};
    std::uint64_t pass{};
    TaskPriority admissionClass{TaskPriority::Background};
    std::size_t effective{};
    std::uint64_t priorityVersion{};
};

void complete(Job& job, TaskOutcome outcome) {
    job.completion.set_value(outcome);
    if (job.request.onCompleted) {
        try {
            job.request.onCompleted(outcome);
        } catch (...) {
            std::fputs("IQScope: scheduler completion callback threw an exception\n", stderr);
        }
    }
}

std::size_t effectivePriority(const Job& job, Clock::time_point now) {
    if (job.request.priority != TaskPriority::Background || now - job.submitted < agingInterval) {
        return index(job.request.priority);
    }
    return now - job.submitted < 2 * agingInterval ? 2 : 1;
}

bool usesResources(const Job& job) {
    return job.request.resultBytes != 0 || job.request.workspaceBytes != 0 || job.request.fftSize != 0;
}

bool betterGroup(std::uint64_t candidate, std::uint64_t current, std::uint64_t previous) {
    const auto candidateWrapped = candidate <= previous;
    const auto currentWrapped = current <= previous;
    return candidateWrapped != currentWrapped ? !candidateWrapped : candidate < current;
}

struct Admission {
    std::shared_ptr<TaskResources> resources;
    WaitReason wait{WaitReason::Memory};
    bool impossible{};
};

std::size_t requiredMemory(const TaskRequest& job) {
    const auto workspace = fft::fftWorkspaceCharge(job.fftSize);
    const auto fftBytes = workspace ? workspace->bufferBytes + workspace->estimatedPlanBytes : 0;
    constexpr auto max = std::numeric_limits<std::size_t>::max();
    if (job.resultBytes > max - job.workspaceBytes || job.resultBytes + job.workspaceBytes > max - fftBytes) {
        return max;
    }
    return job.resultBytes + job.workspaceBytes + fftBytes;
}

bool terminalReservation(ReservationStatus status) {
    return status == ReservationStatus::Impossible || status == ReservationStatus::InvalidRequest;
}

TaskOutcome perform(Job& job, TaskResources& resources) noexcept {
    const auto token = job.stop.get_token();
    if (token.stop_requested()) {
        return TaskOutcome::Cancelled;
    }
    try {
        return job.request.work(resources, token);
    } catch (...) {
        return TaskOutcome::Failed;
    }
}

} // namespace

struct TaskScheduler::Impl {
    using JobPtr = std::shared_ptr<Job>;
    using Queue = std::list<JobPtr>;

    Impl(resources::ResourceBudget& budget, SchedulerLimits limits, Reclaim reclaim)
        : budget(budget), limits(limits), reclaim(std::move(reclaim)),
          fftPool(budget, static_cast<std::size_t>(limits.workers)) {
        threads.setMaxThreadCount(limits.workers);
        coordinator = std::thread([this] { coordinate(); });
    }

    ~Impl() { shutdown(); }

    void shutdown() {
        std::call_once(stopOnce, [this] { stopAndJoin(); });
    }

    void stopAndJoin() {
        Queue pending;
        std::vector<JobPtr> active;
        {
            const std::scoped_lock lock(mutex);
            closing = true;
            pending.swap(queue);
            active.assign(running.begin(), running.end());
        }
        changed.notify_one();
        for (const auto& job : pending) {
            complete(*job, TaskOutcome::Cancelled);
        }
        for (const auto& job : active) {
            job->stop.request_stop();
        }
        coordinator.join();
        threads.waitForDone();
    }

    void signal() {
        ++generation;
        changed.notify_one();
    }

    void record(TaskOutcome outcome) {
        switch (outcome) {
        case TaskOutcome::Completed:
            ++stats.completed;
            break;
        case TaskOutcome::Cancelled:
            ++stats.cancelled;
            break;
        case TaskOutcome::Failed:
            ++stats.failed;
            break;
        case TaskOutcome::Impossible:
            ++stats.impossible;
            break;
        case TaskOutcome::Deferred:
            ++stats.deferred;
            break;
        }
    }

    std::array<std::size_t, 4> counts() const {
        std::array<std::size_t, 4> result{};
        for (const auto& job : queue) {
            ++result[index(job->admissionClass)];
        }
        return result;
    }

    static Queue::iterator findQueued(Queue& queue, std::uint64_t id) {
        return std::find_if(queue.begin(), queue.end(), [id](const auto& job) { return job->id == id; });
    }

    TaskSubmission submit(TaskRequest request) {
        if (!request.work || index(request.priority) >= 4 || request.kind > TaskKind::StftTile ||
            (request.fftSize != 0 && !fft::fftWorkspaceCharge(request.fftSize)) ||
            requiredMemory(request) == std::numeric_limits<std::size_t>::max() ||
            (request.resultAccuracy != MemoryAccuracy::Exact &&
             request.resultAccuracy != MemoryAccuracy::Estimated)) {
            return {TaskSubmitStatus::Invalid, 0, {}};
        }

        auto job = std::make_shared<Job>(
            Job{.request = std::move(request), .submitted = Clock::now(), .completion = {}, .stop = {}});
        auto completion = job->completion.get_future();
        // Allocate the list node before locking. The splice below only relinks it.
        // cppcheck-suppress variableScope
        Queue staging{job};
        JobPtr dropped;
        {
            const std::scoped_lock lock(mutex);
            if (closing) {
                return {TaskSubmitStatus::Closed, 0, {}};
            }
            const auto priority = index(job->request.priority);
            if (counts()[priority] >= limits.waiting[priority] ||
                !makeSpace(job->request.priority, dropped)) {
                return reject(job->request.priority);
            }
            job->id = ++lastId;
            job->admissionClass = job->request.priority;
            job->effective = priority;
            queue.splice(queue.end(), staging);
            ++stats.submitted;
            stats.peakQueued = std::max(stats.peakQueued, queue.size());
            signal();
        }
        if (dropped) {
            complete(*dropped, TaskOutcome::Cancelled);
        }
        return {TaskSubmitStatus::Accepted, job->id, std::move(completion)};
    }

    bool makeSpace(TaskPriority priority, JobPtr& dropped) {
        if (queue.size() < limits.totalWaiting) {
            return true;
        }
        if (index(priority) > index(TaskPriority::Visible) || queue.size() != limits.totalWaiting) {
            return false;
        }
        const auto candidate = std::find_if(queue.rbegin(), queue.rend(), [](const auto& job) {
            return job->request.priority == TaskPriority::Prefetch;
        });
        if (candidate == queue.rend()) {
            return false;
        }
        dropped = *candidate;
        queue.erase(std::next(candidate).base());
        ++stats.droppedPrefetch;
        return true;
    }

    TaskSubmission reject(TaskPriority priority) {
        if (priority == TaskPriority::Prefetch) {
            ++stats.droppedPrefetch;
            return {TaskSubmitStatus::Dropped, 0, {}};
        }
        ++stats.rejected;
        return {priority == TaskPriority::Background ? TaskSubmitStatus::Backpressure
                                                     : TaskSubmitStatus::Overload,
                0,
                {}};
    }

    Admission tryAdmission(const TaskRequest& request) {
        if (requiredMemory(request) > budget.snapshot().limitBytes) {
            return {{}, WaitReason::Memory, true};
        }

        auto admitted = std::make_shared<TaskResources>();
        if (request.resultBytes != 0) {
            auto result =
                budget.tryReserve({request.resultBytes, MemoryCategory::InFlight, request.resultAccuracy});
            if (result.status != ReservationStatus::Granted) {
                return {{}, WaitReason::Memory, terminalReservation(result.status)};
            }
            admitted->result = std::move(result.reservation);
        }
        if (request.workspaceBytes != 0) {
            auto result =
                budget.tryReserve({request.workspaceBytes, MemoryCategory::Workspace, MemoryAccuracy::Exact});
            if (result.status != ReservationStatus::Granted) {
                admitted->result.rollback();
                return {{}, WaitReason::Memory, terminalReservation(result.status)};
            }
            admitted->workspace = std::move(result.reservation);
        }
        if (request.fftSize != 0) {
            auto result = fftPool.checkout(request.fftSize);
            if (result.status != fft::FftCheckoutStatus::Granted) {
                admitted->result.rollback();
                admitted->workspace.rollback();
                return {{},
                        result.status == fft::FftCheckoutStatus::NoSlot ? WaitReason::Context
                                                                        : WaitReason::Memory,
                        result.status == fft::FftCheckoutStatus::Impossible ||
                            result.status == fft::FftCheckoutStatus::Invalid};
            }
            admitted->fft = std::move(result.lease);
        }
        return {std::move(admitted), WaitReason::Ready, false};
    }

    Admission admit(const TaskRequest& request, bool allowReclaim) {
        auto admission = tryAdmission(request);
        if (allowReclaim && !admission.resources && !admission.impossible &&
            admission.wait == WaitReason::Memory) {
            const auto needed = requiredMemory(request);
            const auto available = budget.snapshot().availableBytes;
            const auto shortage = needed - std::min(available, needed);
            if (shortage != 0) {
                const auto freed = fftPool.evictIdle(shortage);
                if (reclaim && freed < shortage) {
                    (void)reclaim(shortage - freed);
                }
                admission = tryAdmission(request);
            }
        }
        return admission;
    }

    JobPtr oldestProtected(Clock::time_point now) {
        const auto found = std::ranges::find_if(queue, [now](const auto& job) {
            return job->wait == WaitReason::Memory && job->request.priority != TaskPriority::Prefetch &&
                   now - job->submitted >= agingInterval;
        });
        return found != queue.end() ? *found : JobPtr{};
    }

    JobPtr choose(std::uint64_t pass) {
        const auto now = Clock::now();
        for (const auto& job : queue) {
            const auto priority = effectivePriority(*job, now);
            if (priority < job->effective) {
                stats.promotions += job->effective - priority;
                job->effective = priority;
            }
        }
        auto protectedJob = oldestProtected(now);
        if (protectedJob && protectedJob->pass != pass) {
            protectedJob->pass = pass;
            return protectedJob;
        }
        for (std::size_t offset = 0; offset < weights.size(); ++offset) {
            const auto slot = (cursor + offset) % weights.size();
            const auto priority = weights[slot];
            auto candidate = chooseGroup(priority, pass, static_cast<bool>(protectedJob));
            if (candidate) {
                cursor = (slot + 1) % weights.size();
                candidate->pass = pass;
                return candidate;
            }
        }
        return {};
    }

    JobPtr chooseGroup(std::size_t priority, std::uint64_t pass, bool protectMemory) {
        JobPtr chosen;
        for (const auto& job : queue) {
            if (job->effective != priority || job->pass == pass || (protectMemory && usesResources(*job))) {
                continue;
            }
            if (!chosen || betterGroup(job->request.group, chosen->request.group, lastGroup[priority])) {
                chosen = job;
            }
        }
        return chosen;
    }

    void finish(const JobPtr& job, TaskOutcome outcome) {
        {
            const std::scoped_lock lock(mutex);
            running.remove(job);
#ifdef IQSCOPE_PROFILING
            if (job->elapsed) {
                execution[static_cast<std::size_t>(job->request.kind)].add(*job->elapsed);
            }
#endif
            record(outcome);
            signal();
        }
        complete(*job, outcome);
    }

    void start(const JobPtr& job, std::shared_ptr<TaskResources> resources) {
        // running accounts for every dispatched job until resource release.
        try {
            threads.start([this, job, resources] {
#ifdef IQSCOPE_PROFILING
                const auto started = Clock::now();
#endif
                const auto outcome = perform(*job, *resources);
#ifdef IQSCOPE_PROFILING
                job->elapsed = std::chrono::duration_cast<Duration>(Clock::now() - started);
#endif
                resources->fft.reset();
                resources->workspace.reset();
                resources->result.reset();
                finish(job, outcome);
            });
        } catch (...) {
            resources.reset();
            finish(job, TaskOutcome::Failed);
        }
    }

    void resolveCandidate(const JobPtr& job, Admission admission, bool failed) {
        bool dispatch = false;
        const auto outcome = failed ? TaskOutcome::Failed : TaskOutcome::Impossible;
        {
            const std::scoped_lock lock(mutex);
            const auto position = findQueued(queue, job->id);
            if (closing || position == queue.end()) {
                return;
            }
            if (failed || admission.impossible) {
                queue.erase(position);
                record(outcome);
            } else if (admission.resources && running.size() < static_cast<std::size_t>(limits.workers)) {
                running.splice(running.end(), queue, position);
#ifdef IQSCOPE_PROFILING
                queueWait[index(job->admissionClass)].add(
                    std::chrono::duration_cast<Duration>(Clock::now() - job->submitted));
#endif
                lastGroup[job->effective] = job->request.group;
                dispatch = true;
            } else {
                job->wait = admission.wait;
            }
        }
        if (dispatch) {
            start(job, std::move(admission.resources));
        } else if (failed || admission.impossible) {
            complete(*job, outcome);
        }
    }

    void schedule(std::uint64_t pass) {
        while (true) {
            JobPtr job;
            bool allowReclaim = false;
            {
                const std::scoped_lock lock(mutex);
                if (closing || running.size() >= static_cast<std::size_t>(limits.workers)) {
                    return;
                }
                job = choose(pass);
                allowReclaim = job && job->request.priority != TaskPriority::Prefetch;
            }
            if (!job) {
                return;
            }
            Admission admission;
            bool failed = false;
            try {
                admission = admit(job->request, allowReclaim);
            } catch (...) {
                failed = true;
            }
            resolveCandidate(job, std::move(admission), failed);
        }
    }

    Clock::time_point nextWake() const {
        const auto now = Clock::now();
        auto wake = Clock::time_point::max();
        for (const auto& job : queue) {
            if (job->request.priority == TaskPriority::Prefetch) {
                continue;
            }
            for (const auto intervals : {1, 2}) {
                const auto limit = job->submitted + agingInterval * intervals;
                if (limit > now) {
                    wake = std::min(wake, limit);
                }
            }
        }
        return wake;
    }

    void coordinate() {
        std::uint64_t observed = 0;
        std::uint64_t pass = 0;
        auto idleCheck = Clock::now() + idleLifetime;
        int workers = threads.maxThreadCount();
        while (true) {
            int target;
            {
                std::unique_lock lock(mutex);
                changed.wait_until(lock, std::min(nextWake(), idleCheck),
                                   [&] { return closing || observed != generation; });
                if (closing) {
                    return;
                }
                observed = generation;
                target = limits.workers;
            }
            if (target != workers) {
                fftPool.setLimit(static_cast<std::size_t>(target));
                threads.setMaxThreadCount(target);
                workers = target;
            }
            if (Clock::now() >= idleCheck) {
                fftPool.evictIdleOlderThan(idleLifetime);
                idleCheck = Clock::now() + idleLifetime;
            }
            schedule(++pass);
        }
    }

    resources::ResourceBudget& budget;
    SchedulerLimits limits;
    Reclaim reclaim;
    fft::FftContextPool fftPool;
    QThreadPool threads;
    std::thread coordinator;
    mutable std::mutex mutex;
    std::condition_variable changed;
    Queue queue;
    Queue running;
    std::array<std::uint64_t, 4> lastGroup{};
    SchedulerSnapshot stats;
#ifdef IQSCOPE_PROFILING
    std::array<Durations, 4> queueWait;
    std::array<Durations, 2> execution;
#endif
    std::size_t cursor{};
    std::uint64_t lastId{};
    std::uint64_t generation{};
    bool closing{};
    std::once_flag stopOnce;
};

SchedulerLimits defaultSchedulerLimits() { return {.workers = std::max(1, QThread::idealThreadCount() - 2)}; }

TaskScheduler::TaskScheduler(resources::ResourceBudget& budget, SchedulerLimits limits, Reclaim reclaim) {
    validateLimits(limits);
    impl_ = std::make_unique<Impl>(budget, limits, std::move(reclaim));
}

TaskScheduler::~TaskScheduler() = default;

TaskSubmission TaskScheduler::submit(TaskRequest request) { return impl_->submit(std::move(request)); }

bool TaskScheduler::cancel(std::uint64_t id) {
    Impl::JobPtr job;
    bool pending = false;
    {
        const std::scoped_lock lock(impl_->mutex);
        const auto position = Impl::findQueued(impl_->queue, id);
        if (position != impl_->queue.end()) {
            job = *position;
            impl_->queue.erase(position);
            impl_->record(TaskOutcome::Cancelled);
            impl_->signal();
            pending = true;
        } else {
            const auto running = std::find_if(impl_->running.begin(), impl_->running.end(),
                                              [id](const auto& active) { return active->id == id; });
            if (running != impl_->running.end()) {
                job = *running;
            }
        }
    }
    if (!job) {
        return false;
    }
    if (pending) {
        complete(*job, TaskOutcome::Cancelled);
    } else {
        job->stop.request_stop();
    }
    return true;
}

void TaskScheduler::reprioritize(std::uint64_t id, PriorityUpdate update) {
    const auto [priority, group, version] = update;
    if (index(priority) >= 4) {
        return;
    }
    const std::scoped_lock lock(impl_->mutex);
    const auto position = Impl::findQueued(impl_->queue, id);
    if (position == impl_->queue.end() || (*position)->priorityVersion >= version) {
        return;
    }
    auto& job = **position;
    job.priorityVersion = version;
    job.request.priority = priority;
    job.request.group = group;
    job.effective = effectivePriority(job, Clock::now());
    impl_->signal();
}

void TaskScheduler::shutdown() { impl_->shutdown(); }

void TaskScheduler::setLimits(const SchedulerLimits& limits) {
    validateLimits(limits);
    const std::scoped_lock lock(impl_->mutex);
    impl_->limits = limits;
    impl_->signal();
}

void TaskScheduler::notifyResourcesChanged() {
    const std::scoped_lock lock(impl_->mutex);
    impl_->signal();
}

SchedulerSnapshot TaskScheduler::snapshot() const {
    SchedulerSnapshot result;
#ifdef IQSCOPE_PROFILING
    std::array<Durations, 4> queueWait;
    std::array<Durations, 2> execution;
#endif
    {
        const std::scoped_lock lock(impl_->mutex);
        result = impl_->stats;
        result.running = impl_->running.size();
        result.capacity = impl_->limits.workers;
        result.queued = impl_->counts();
#ifdef IQSCOPE_PROFILING
        queueWait = impl_->queueWait;
        execution = impl_->execution;
        const auto now = Clock::now();
#endif
        for (const auto& job : impl_->queue) {
            result.ready += job->wait == WaitReason::Ready ? 1U : 0U;
            result.waitingForMemory += job->wait == WaitReason::Memory ? 1U : 0U;
            result.waitingForContext += job->wait == WaitReason::Context ? 1U : 0U;
#ifdef IQSCOPE_PROFILING
            result.maxCurrentWait =
                std::max(result.maxCurrentWait, std::chrono::duration_cast<Duration>(now - job->submitted));
#endif
        }
    }
#ifdef IQSCOPE_PROFILING
    for (std::size_t i = 0; i < queueWait.size(); ++i) {
        result.queueWait[i] = queueWait[i].summarize();
    }
    for (std::size_t i = 0; i < execution.size(); ++i) {
        result.execution[i] = execution[i].summarize();
    }
#endif
    return result;
}

fft::FftPoolSnapshot TaskScheduler::fftSnapshot() const { return impl_->fftPool.snapshot(); }

} // namespace iqscope::app
