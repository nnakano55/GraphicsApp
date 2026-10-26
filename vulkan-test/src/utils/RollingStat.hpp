#pragma once

#include <array>
#include <cstddef>
#include <limits>

// Fixed-size ring buffer of float samples with running min/max/average.
//
// A single frame's time is noise: one page fault or a compositor hiccup and it
// doubles. Every number shown in the profiler overlay should be one of these,
// and any number you quote in a write-up should be the average over the whole
// window, not a value read off the screen at one instant.
//
// The layout is chosen so ImGui::PlotLines can draw it without a copy:
//   ImGui::PlotLines("##frame", stat.data(), stat.size(), stat.offset());
// PlotLines treats `offset` as the index of the oldest sample and wraps.
template <std::size_t N>
class RollingStat {
    static_assert(N > 0, "RollingStat needs at least one slot");

public:

    void push(float sample) {
        if (m_count == N) {
            m_sum -= m_samples[m_head];   // oldest sample, about to be overwritten
        } else {
            ++m_count;
        }

        m_samples[m_head] = sample;
        m_sum += sample;
        m_head = (m_head + 1) % N;
    }

    float average() const {
        if (m_count == 0) {
            return 0.0f;
        }
        return m_sum / static_cast<float>(m_count);
    }

    float min() const {
        // Linear scan: N is a few hundred, cheaper than maintaining a heap.
        // Until the buffer fills, the valid samples are [0, m_count), not
        // [0, N) - the rest are zero-initialised slots.
        if (m_count == 0) {
            return 0.0f;
        }

        float min = std::numeric_limits<float>::max();
        for (size_t i = 0; i < m_count; i++) {
            if (min > m_samples[i]) {
                min = m_samples[i];
            }
        }
        return min;
    }

    float max() const {
        if (m_count == 0) {
            return 0.0f;
        }

        float max = std::numeric_limits<float>::lowest();
        for (size_t i = 0; i < m_count; i++) {
            if (max < m_samples[i]) {
                max = m_samples[i];
            }
        }
        return max;
    }

    float last() const {
        if (m_count == 0) {
            return 0.0f;
        }
        return m_samples[(m_head + N - 1) % N];
    }

    // For ImGui::PlotLines. See the class comment.
    const float* data() const { return m_samples.data(); }
    int size() const { return static_cast<int>(m_count); }

    // Index of the oldest sample. While the buffer is still filling the oldest
    // sample is slot 0; once it is full, it is the slot about to be
    // overwritten, which is m_head.
    int offset() const { return m_count == N ? static_cast<int>(m_head) : 0; }

private:
    std::array<float, N> m_samples{};
    std::size_t m_head = 0;   // next slot to write
    std::size_t m_count = 0;  // valid samples, <= N
    float m_sum = 0.0f;
};
