#pragma once
// Work-queue thread pool with a data-parallel helper.
#include "vayu/core/Types.h"

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace vayu {

/// With zero worker threads every job runs inline on the calling thread, which keeps
/// headless runs and unit tests fully deterministic.
class JobSystem {
public:
    using Job = std::function<void()>;

    explicit JobSystem(unsigned workerThreads);
    ~JobSystem();
    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;

    /// A sensible default for phones: hardware threads - 1, clamped to [1, 4].
    static unsigned defaultWorkerCount();
    unsigned workerCount() const { return static_cast<unsigned>(workers_.size()); }

    /// Fire and forget. Exceptions thrown by the job are caught and logged.
    void submit(Job job);

    /// Blocks until every submitted job has finished. The caller helps run queued jobs.
    void waitIdle();

    /// Splits [0, count) into chunks of `grain` items and runs `body(begin, end)` on the pool.
    /// Returns when all chunks are done. `body` must be safe to call concurrently.
    void parallelFor(u32 count, u32 grain, const std::function<void(u32 begin, u32 end)>& body);

private:
    void workerMain();
    bool runOneQueued();
    void finishJob();

    std::vector<std::thread> workers_;
    std::deque<Job> queue_;
    std::mutex mutex_;
    std::condition_variable cvWork_;
    std::condition_variable cvIdle_;
    usize pending_ = 0;  // queued + running
    bool stop_ = false;
};

}  // namespace vayu
