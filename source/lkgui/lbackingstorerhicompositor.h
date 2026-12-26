#ifndef LBACKINGSTORERHICOMPOSITOR_H
#define LBACKINGSTORERHICOMPOSITOR_H

#include "lkgui/rhi/lrhi.h"
#include "lkgui/lplatformbackingstore.h"

LK_NAMESPACE_BEGIN

class LPlatformBackingStore;
class LBackingStoreRhiCompositor
{
public:
    LBackingStoreRhiCompositor();
    void reset();

    std::shared_ptr<LRhiTexture> toTexture(const std::shared_ptr<LPlatformBackingStore> backingStore,
                           std::shared_ptr<LRhi> rhi,
                           std::shared_ptr<LRhiResourceUpdateBatch> resourceUpdates,
                           const std::shared_ptr<LRegion>  dirtyRegion,
                           LPlatformBackingStore::TextureFlags *flags) const;


    LPlatformBackingStore::FlushResult flush(std::shared_ptr<LPlatformBackingStore> backingStore,
                                             std::shared_ptr<LRhi> rhi,
                                             std::shared_ptr<LRhiSwapChain> swapchain,
                                             std::shared_ptr<LWindow> window,
                                             double sourceDevicePixelRatio,
                                             const std::shared_ptr<LRegion> region,
                                             const LPoint<int> &offset,
                                             std::shared_ptr<LRhiBackingStoreInfoList> textures,
                                             bool translucentBackground,
                                             double sourceTransformFactor);

private:
    void ensureResources(std::shared_ptr<LRhiResourceUpdateBatch> resourceUpdates,
                         std::shared_ptr<LRhiRenderPassDescriptor> rpDesc);
    std::shared_ptr<LRhiTexture> toTexture(const std::shared_ptr<LImage> image,
                                       std::shared_ptr<LRhi> rhi,
                                       std::shared_ptr<LRhiResourceUpdateBatch> resourceUpdates,
                                       const std::shared_ptr<LRegion> dirtyRegion,
                                       LPlatformBackingStore::TextureFlags *flags) const;

    mutable std::shared_ptr<LRhi> m_rhi = nullptr;
    mutable std::shared_ptr<LRhiTexture> m_texture = nullptr;

    std::shared_ptr<LRhiBuffer> m_vbuf = nullptr;
    std::shared_ptr<LRhiSampler> m_samplerNearest = nullptr;
    std::shared_ptr<LRhiSampler> m_samplerLinear = nullptr;
    std::shared_ptr<LRhiGraphicsPipeline> m_psNoBlend = nullptr;
    std::shared_ptr<LRhiGraphicsPipeline> m_psBlend = nullptr;
    std::shared_ptr<LRhiGraphicsPipeline> m_psPremulBlend = nullptr;

    struct PerQuadData {
        std::shared_ptr<LRhiBuffer> ubuf = nullptr;
        // All srbs are layout-compatible.
        std::shared_ptr<LRhiShaderResourceBindings> srb = nullptr;
        std::shared_ptr<LRhiShaderResourceBindings> srbExtra = nullptr; // may be null (used for stereo)
        std::shared_ptr<LRhiTexture> lastUsedTexture = nullptr;
        std::shared_ptr<LRhiTexture> lastUsedTextureExtra = nullptr;    // may be null (used for stereo)
        uint64_t lastUsedTextureVersion = 0;
        uint64_t lastUsedTextureExtraVersion = 0;
        LRhiSampler::Filter lastUsedFilter = LRhiSampler::None;
        bool isValid() const { return (ubuf !=nullptr) && (srb !=nullptr); }
        void reset() {
            ubuf = nullptr;
            srb = nullptr;
            srbExtra = nullptr;
            lastUsedTexture = nullptr;
            lastUsedTextureExtra = nullptr;
            lastUsedTextureVersion = 0;
            lastUsedTextureExtraVersion = 0;
            lastUsedFilter = LRhiSampler::None;
        }
    };
    PerQuadData m_widgetQuadData;
    std::vector<PerQuadData> m_textureQuadData;

    PerQuadData createPerQuadData(std::shared_ptr<LRhiTexture> texture, std::shared_ptr<LRhiTexture> textureExtra = nullptr);
    void updatePerQuadData(PerQuadData *d,
                           std::shared_ptr<LRhiTexture> texture,
                           std::shared_ptr<LRhiTexture> textureExtra = nullptr,
                           bool useLinearFilter = false);
    void updateUniforms(PerQuadData *d,
                        std::shared_ptr<LRhiResourceUpdateBatch> resourceUpdates,
                        const LMatrix4x4 &target, const LMatrix3x3 &source,
                        uint32_t textureSwizzle);
};

LK_NAMESPACE_END

#endif // LBACKINGSTORERHICOMPOSITOR_H
