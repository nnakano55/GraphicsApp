
#include <mutex>
#include <functional>
#include "JobSystem.hpp"
#include "Profile.hpp"
#include <exception>
#include <stdexcept>

JobSystem::JobSystem(int numWorkers) {
    for (int i = 0; i < numWorkers; i++) {
        m_workers.emplace_back([this] { workerLoop(); });
    }
}

JobSystem::~JobSystem() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = true;
    }

    m_jobAvailable.notify_all();

    for (int i = 0; i < (int)m_workers.size(); i++) {
        m_workers[i].join();
    }
}

void JobSystem::submit(std::function<void()> job) {
    if (m_stop) {
        throw std::runtime_error("Cannot submit work to a stopped JobSystem");
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_jobs.push(std::move(job));
    }

    m_jobAvailable.notify_one();
}

std::size_t JobSystem::pendingCount() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_jobs.size();
}

std::size_t JobSystem::busyWorkerCount() const {
    return m_busyWorkers.load(std::memory_order_relaxed);
}

void JobSystem::workerLoop() {
    // Once per thread, so Tracy groups the workers under a name instead of a
    // raw thread id. Gaps between "Job" zones on a worker's row are idle time.
    PROFILE_THREAD("Job worker");

    while (true) {
        std::function<void()> job;

        {
            std::unique_lock<std::mutex> lock(m_mutex);

            m_jobAvailable.wait(lock, [this] {
                return m_stop || !m_jobs.empty();
            });

            if (m_stop && m_jobs.empty())
                return;

            job = std::move(m_jobs.front());
            m_jobs.pop();
        }

        // A hint for the overlay, not a synchronisation primitive, so counting
        // outside the lock is fine. The decrement sits after the try so a
        // throwing job cannot leave the counter one too high.
        m_busyWorkers++;
        try {
            PROFILE_ZONE("Job");
            job();
        } catch (const std::exception&) {
            // Jobs report their own failures (AssetManager pushes a failure
            // message); this only stops an escaped exception killing the worker.
        }
        m_busyWorkers--;
    }
}
