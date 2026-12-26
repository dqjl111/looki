#ifndef L3DRENDERER_H
#define L3DRENDERER_H

#include "lk3D/render/backend/l3dbackendscene.h"
#include "lk3D/render/l3drenderqueue.h"
#include "lkcore/lobject.h"
#include "lkgui/rhi/lrhi.h"
#include <atomic>
#include <map>
#include <memory>
#include <thread>
#include <unordered_map>
#include <vector>

LK_NAMESPACE_BEGIN

// 单个绘制请求：由渲染 Aspect 从后端场景快照收集，交给渲染线程执行。
// 不再持有任何前端 ECS 节点。
struct L3DRenderView
{
    std::shared_ptr<L3DBackendMeshData> mesh;
    std::shared_ptr<L3DBackendSkinData> skin;
    std::shared_ptr<L3DBackendMaterialData> material;
    LMatrix4x4 worldMatrix;
};

// 基于 LRhi 的最小渲染后端，带独立渲染线程。
//
// 线程模型（对应 Qt3D 的 Aspect 线程 + Render 线程）：
//   - 同步 job 把前端 ECS 对账成 L3DBackendScene（唯一读前端的地方）。
//   - 逻辑线程 prepareFrame() 只读后端快照，计算 MVP 与顶点数据并投递队列。
//   - 渲染线程 submitFrame() 执行全部 RHI 绘制调用。
//   - 所有 RHI 资源只在渲染线程访问，逻辑线程不直接触碰 GPU。
class LK3DDEF L3DRenderer : public LObject
{
public:
    L3DRenderer();
    ~L3DRenderer() override;

    bool initialize(const std::shared_ptr<LRhi> &rhi,
                    const std::shared_ptr<LWindow> &window);
    // 离屏模式：渲染到外部 LRhiWidget 提供的纹理目标，不创建 swapchain / 渲染线程。
    bool initializeOffscreen(const std::shared_ptr<LRhi> &rhi,
                             const std::shared_ptr<LRhiTextureRenderTarget> &target,
                             const LSize<int> &pixelSize);
    bool setOffscreenTarget(const std::shared_ptr<LRhiTextureRenderTarget> &target,
                            const LSize<int> &pixelSize);
    void shutdown();

    // 在 LRhiWidget 的离屏帧内录制一帧：内部负责 beginPass/endPass。
    void renderExternal(const L3DBackendScene &scene, std::shared_ptr<LRhiCommandBuffer> commandBuffer);

    // 逻辑线程：从后端快照构建一帧数据并投递到队列。
    void prepareAndEnqueue(const L3DBackendScene &scene);

    std::shared_ptr<LRhi> rhi() const { return m_rhi; }
    std::shared_ptr<LRhiSwapChain> swapChain() const { return m_swapChain; }

    std::shared_ptr<L3DRenderQueue> queue() const { return m_queue; }
    bool isRenderThreadRunning() const
    {
        return m_renderRunning.load(std::memory_order_relaxed);
    }
    uint64_t submittedFrames() const
    {
        return m_submittedFrames.load(std::memory_order_relaxed);
    }

private:
    bool createResources();
    std::shared_ptr<LRhiGraphicsPipeline> getPipeline(const L3DPipelineKey &key);
    uint32_t vertexCapacity() const;

    // 逻辑线程：只做 CPU 计算，无 RHI 调用，也不访问前端节点。
    L3DFrameData prepareFrame(const L3DBackendScene &scene);
    // 渲染线程：执行全部 RHI 绘制。
    void submitFrame(const L3DFrameData &frame);
    bool targetAvailable() const;
    void uploadFrameBuffers(const L3DFrameData &frame);
    void recordFrame(const L3DFrameData &frame,
                     std::shared_ptr<LRhiCommandBuffer> commandBuffer,
                     const LSize<int> &pixelSize);

    void startRenderThread();
    void stopRenderThread();
    void renderThreadMain();

    std::shared_ptr<LRhi> m_rhi;
    std::shared_ptr<LRhiSwapChain> m_swapChain;
    std::shared_ptr<LRhiTextureRenderTarget> m_renderTarget;
    std::shared_ptr<LRhiRenderPassDescriptor> m_renderPass;
    LSize<int> m_targetSize;
    bool m_offscreen{false};
    std::shared_ptr<LRhiBuffer> m_vertexBuffer;
    std::shared_ptr<LRhiBuffer> m_indexBuffer;
    std::shared_ptr<LRhiTexture> m_texture;
    std::shared_ptr<LRhiSampler> m_sampler;
    std::shared_ptr<LRhiShaderResourceBindings> m_srb;
    // 默认常量缓冲：仅用于让管线根签名包含 b0（CBV）描述符表，
    // 实际绘制时每个批次都会绑定自己的 SRB（b0 常量 + t0 纹理）。
    std::shared_ptr<LRhiBuffer> m_defaultUniformBuffer;
    LShader m_vertexShader;
    LShader m_skinVertexShader;
    LShader m_fragmentShader;
    std::shared_ptr<LRhiGraphicsPipeline> m_defaultPipeline;
    std::map<L3DPipelineKey, std::shared_ptr<LRhiGraphicsPipeline> > m_pipelineCache;
    std::shared_ptr<LRhiResourceUpdateBatch> m_initialUpdates;

    struct TextureEntry {
        std::shared_ptr<LRhiTexture> texture;
        std::shared_ptr<LRhiShaderResourceBindings> srb;
        uint64_t version{0};
    };
    std::unordered_map<uint64_t, TextureEntry> m_textureCache;

    // 每个批次一个独立常量缓冲，避免同一帧内重复写入覆盖前一批次的矩阵与材质参数。
    struct BatchEntry {
        std::shared_ptr<LRhiBuffer> uniformBuffer;
        std::shared_ptr<LRhiShaderResourceBindings> srb;
        uint64_t textureId{0};
        uint64_t textureVersion{0};
        bool hasTexture{false};
    };
    std::vector<BatchEntry> m_batchCache;

    uint32_t m_maxVertices{16384};
    uint32_t m_maxIndices{65536};
    bool m_initialized{false};

    std::shared_ptr<L3DRenderQueue> m_queue;
    std::thread m_renderThread;
    std::atomic<bool> m_renderRunning{false};
    std::atomic<uint64_t> m_submittedFrames{0};
    std::atomic<uint64_t> m_frameCounter{0};
};

LK_NAMESPACE_END
#endif
