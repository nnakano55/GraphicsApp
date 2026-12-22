#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

class JobSystem {
public:
    JobSystem(int numWorkers = 4);
    ~JobSystem();

    void submit(std::function<void()> job);

    // Snapshots for the profiler overlay; stale the moment they return.
    std::size_t pendingCount() const;
    std::size_t busyWorkerCount() const;

private:
    void workerLoop();

private:
    std::vector<std::thread> m_workers;
    std::queue<std::function<void()>> m_jobs;
    mutable std::mutex m_mutex;  // mutable: pendingCount() locks it
    std::condition_variable m_jobAvailable;
    std::atomic<bool> m_stop = false;

    // Workers between taking a job and finishing it, for the overlay.
    std::atomic<std::size_t> m_busyWorkers = 0;
};

