#include "lk3D/render/l3drenderqueue.h"

LK_NAMESPACE_BEGIN

L3DRenderQueue::L3DRenderQueue(size_t capacity)
    : m_capacity(capacity < 1 ? 1 : capacity)
{
}

void L3DRenderQueue::enqueue(L3DFrameData &&frame)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_queue.size() >= m_capacity) {
            m_queue.pop_front();
            m_dropped.fetch_add(1, std::memory_order_relaxed);
        }
        m_queue.push_back(std::move(frame));
    }
    m_cv.notify_one();
}

bool L3DRenderQueue::dequeue(L3DFrameData &out)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_queue.empty()) {
        return false;
    }
    out = std::move(m_queue.front());
    m_queue.pop_front();
    return true;
}

bool L3DRenderQueue::waitAndDequeue(L3DFrameData &out)
{
    std::unique_lock<std::mutex> lock(m_mutex);
    m_cv.wait(lock, [this] { return !m_queue.empty() || m_woke; });
    if (m_queue.empty()) {
        return false;
    }
    out = std::move(m_queue.front());
    m_queue.pop_front();
    return true;
}

void L3DRenderQueue::clear()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_queue.clear();
}

void L3DRenderQueue::wakeAll()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_woke = true;
    }
    m_cv.notify_all();
}

size_t L3DRenderQueue::pending() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_queue.size();
}

LK_NAMESPACE_END
