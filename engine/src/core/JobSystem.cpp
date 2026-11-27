#include "vayu/core/JobSystem.h"

#include "vayu/core/Log.h"

#include <algorithm>
#include <atomic>
#include <exception>
#include <memory>

namespace vayu {
namespace {

void runJob(JobSystem::Job& job) {
    try {
        if (job) job();
    } catch (const std::exception& e) {
        VAYU_LOGE("jobs", "job threw an exception: %s", e.what());
    } catch (...) {
        VAYU_LOGE("jobs", "job threw an unknown exception");
    }
}

}  // namespace

JobSystem::JobSystem(unsigned workerThreads) {
    workers_.reserve(workerThreads);
    for (unsigned i = 0; i < workerThreads; ++i) {
        workers_.emplace_back([this] { workerMain(); });
    }
}

JobSystem::~JobSystem() {
    waitIdle();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    cvWork_.notify_all();
    for (std::thread& t : workers_) t.join();
}

unsigned JobSystem::defaultWorkerCount() {
    const unsigned hardware = std::thread::hardware_concurrency();
    if (hardware <= 2) return 1;
    return std::min(hardware - 1, 4u);
}

void JobSystem::submit(Job job) {
    if (workers_.empty()) {
        runJob(job);
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        queue_.push_back(std::move(job));
        ++pending_;
    }
    cvWork_.notify_one();
}

void JobSystem::workerMain() {
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cvWork_.wait(lock, [this] { return stop_ || !queue_.empty(); });
            if (queue_.empty()) return;  // stopping and nothing left to do
            job = std::move(queue_.front());
            queue_.pop_front();
        }
        runJob(job);
        finishJob();
    }
}

bool JobSystem::runOneQueued() {
    Job job;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (queue_.empty()) return false;
        job = std::move(queue_.front());
        queue_.pop_front();
    }
    runJob(job);
    finishJob();
    return true;
}

void JobSystem::finishJob() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        --pending_;
    }
    cvIdle_.notify_all();
}

void JobSystem::waitIdle() {
    for (;;) {
        if (runOneQueued()) continue;
        std::unique_lock<std::mutex> lock(mutex_);
        if (pending_ == 0) return;
        cvIdle_.wait(lock, [this] { return pending_ == 0 || !queue_.empty(); });
        if (pending_ == 0) return;
    }
}

void JobSystem::parallelFor(u32 count, u32 grain, const std::function<void(u32, u32)>& body) {
    if (count == 0) return;
    if (grain == 0) grain = 1;
    if (workers_.empty() || count <= grain) {
        body(0, count);
        return;
    }

    const u32 chunks = (count + grain - 1) / grain;
    auto remaining = std::make_shared<std::atomic<u32>>(chunks);
    for (u32 c = 0; c < chunks; ++c) {
        const u32 begin = c * grain;
        const u32 end = std::min(count, begin + grain);
        submit([&body, begin, end, remaining] {
            struct Done {
                std::atomic<u32>& counter;
                ~Done() { counter.fetch_sub(1, std::memory_order_acq_rel); }
            } done{*remaining};
            body(begin, end);
        });
    }

    // Help drain the queue while waiting so the calling thread is never idle.
    for (;;) {
        if (remaining->load(std::memory_order_acquire) == 0) return;
        if (runOneQueued()) continue;
        std::unique_lock<std::mutex> lock(mutex_);
        cvIdle_.wait(lock, [&] { return remaining->load(std::memory_order_acquire) == 0 || !queue_.empty(); });
    }
}

}  // namespace vayu
