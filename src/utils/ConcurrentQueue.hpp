#pragma once

#include <condition_variable>
#include <mutex>
#include <optional>
#include <queue>
#include <utility>

template<typename T>
class ConcurrentQueue {
public:
    void push(T value)
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_queue.push(std::move(value));
        }

        m_available.notify_one();
    }

    std::optional<T> tryPop()
    {
        std::lock_guard lock(m_mutex);

        if (m_queue.empty()) {
            return std::nullopt;
        }

        T value = std::move(m_queue.front());
        m_queue.pop();
        return value;
    }

private:
    mutable std::mutex m_mutex;
    std::condition_variable m_available;
    std::queue<T> m_queue;
};
