#ifndef L3DRENDERQUEUE_H
#define L3DRENDERQUEUE_H

#include "lkcore/lobject.h"
#include "lkgui/paint/lcolor.h"
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

LK_NAMESPACE_BEGIN

// 管线状态键（按材质分组批次用）。编码为整数便于 map 缓存。
struct L3DPipelineKey
{
    bool depthTest{true};
    bool depthWrite{true};
    uint8_t blendMode{0};   // 0=None, 1=Alpha, 2=Additive
    uint8_t cullMode{0};    // 0=None, 1=Front, 2=Back

    uint32_t code() const
    {
        return (depthTest ? 1u : 0u) | (depthWrite ? 2u : 0u)
                | (uint32_t(blendMode) << 2) | (uint32_t(cullMode) << 5);
    }
    bool operator<(const L3DPipelineKey &other) const { return code() < other.code(); }
};

// 一个绘制批次：引用顶点/索引缓冲中的一段，使用指定管线状态。
struct L3DBatch
{
    uint32_t firstIndex{0};
    uint32_t indexCount{0};
    L3DPipelineKey state;
    uint64_t textureId{0};   // 0 表示使用默认棋盘格纹理
};

// 归一化视口矩形（FrameGraph 的 L3DViewport 产出）。
struct L3DViewportRect
{
    double x{0.0};
    double y{0.0};
    double width{1.0};
    double height{1.0};
};

// 纹理上传描述：渲染线程据此创建/更新 RHI 纹理与资源绑定。
// 不含任何 RHI 对象句柄，可安全跨线程传递。
struct L3DTextureUpload
{
    uint64_t textureId{0};
    int width{0};
    int height{0};
    uint64_t version{0};
    std::vector<uint8_t> rgba;
};

// 一帧已完成的 CPU 端渲染数据，由逻辑线程产出、渲染线程消费。
// 不含任何 RHI 对象句柄，可安全跨线程传递。
struct L3DFrameData
{
    std::vector<float> vertexData;    // 交错顶点：pos4 + color4 + uv2 + normal3 = 13 floats
    std::vector<uint16_t> indexData;
    std::vector<L3DBatch> batches;    // 按管线状态 + 纹理分组的绘制批次
    std::vector<L3DTextureUpload> textureUploads;
    LColor clearColor{24, 38, 64};
    L3DViewportRect viewport;
    bool hasViewport{false};
    uint64_t frameNumber{0};
};

// 有界帧队列：逻辑线程 enqueue，渲染线程 dequeue。
// 对应 Qt3D 的 RenderQueue —— 生产方持续产帧，消费方按自身节奏取帧。
// 队列满时丢弃最旧的一帧，保证渲染线程总是处理最新画面。
class LK3DDEF L3DRenderQueue : public LObject
{
public:
    explicit L3DRenderQueue(size_t capacity = 3);

    void enqueue(L3DFrameData &&frame);
    bool dequeue(L3DFrameData &out);
    bool waitAndDequeue(L3DFrameData &out);
    void clear();
    void wakeAll();

    size_t pending() const;
    size_t capacity() const { return m_capacity; }
    uint64_t droppedCount() const { return m_dropped.load(std::memory_order_relaxed); }

private:
    size_t m_capacity;
    std::deque<L3DFrameData> m_queue;
    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    bool m_woke{false};
    std::atomic<uint64_t> m_dropped{0};
};

LK_NAMESPACE_END
#endif
