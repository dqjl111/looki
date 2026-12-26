#ifndef L3DRENDERQUEUE_H
#define L3DRENDERQUEUE_H

#include "lkcore/lobject.h"
#include "lkgui/math/lmatrix4x4.h"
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
    bool skinned{false};
    uint8_t blendMode{0};   // 0=None, 1=Alpha, 2=Additive
    uint8_t cullMode{0};    // 0=None, 1=Front, 2=Back

    uint32_t code() const
    {
        return (depthTest ? 1u : 0u) | (depthWrite ? 2u : 0u)
                | (uint32_t(blendMode) << 2) | (uint32_t(cullMode) << 5)
                | (skinned ? 128u : 0u);
    }
    bool operator<(const L3DPipelineKey &other) const { return code() < other.code(); }
};

// GPU 蒙皮批次的矩阵数据：由逻辑线程计算，渲染线程写入常量缓冲。
struct L3DSkinBatchData
{
    bool skinned{false};
    LMatrix4x4 mvp;
    std::vector<LMatrix4x4> jointMatrices;
};

// 一个绘制批次：引用顶点/索引缓冲中的一段，使用指定管线状态。
struct L3DBatch
{
    uint32_t firstIndex{0};
    uint32_t indexCount{0};
    L3DPipelineKey state;
    uint64_t textureId{0};   // 0 表示使用默认棋盘格纹理
    L3DSkinBatchData skin;
    // 每批次 Globals 常量缓冲数据（ViewProjection/Model/材质/光照/骨骼调色板），
    // 由逻辑线程计算，渲染线程直接写入该批次专属的 uniform buffer。
    std::vector<float> constants;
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
    // 交错顶点：pos4 + color4 + uv2 + normal3 + weights4 + indices4 = 21 floats。
    // POSITION 存模型局部坐标，由顶点着色器完成 MVP 变换与（可选的）GPU 蒙皮。
    std::vector<float> vertexData;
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
