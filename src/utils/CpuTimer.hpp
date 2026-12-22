#pragma once

#include <chrono>

// Wall-clock stopwatch for the in-app stats. Deliberately separate from the
// Tracy zones in Profile.hpp: those are for deep dives in an external viewer,
// this is for the numbers the ImGui overlay shows every frame, with Tracy off.
//
// steady_clock, never system_clock: the latter can jump when NTP adjusts it.
class CpuTimer {
public:
    using Clock = std::chrono::steady_clock;

    CpuTimer() : m_start(Clock::now()) {}

    void restart() {
        m_start = Clock::now();
    }

    float elapsedMs() const {
        return std::chrono::duration<float, std::milli>(Clock::now() - m_start).count();
    }

    // Milliseconds since `start`, for timings that cross a thread boundary
    // (e.g. job submitted on the main thread, picked up on a worker).
    static float msSince(Clock::time_point start) {
        return std::chrono::duration<float, std::milli>(Clock::now() - start).count();
    }

private:
    Clock::time_point m_start;
};
