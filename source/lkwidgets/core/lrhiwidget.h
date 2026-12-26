#ifndef LRHIWIDGET_H
#define LRHIWIDGET_H

#include "lkgui/image/limage.h"
#include "lkgui/paint/lcolor.h"
#include "lkgui/rhi/lrhi.h"
#include "lkwidgets/core/lwidget.h"
#include <memory>
#include <vector>

LK_NAMESPACE_BEGIN

// 类似 QRhiWidget 的 widget 级 RHI 渲染面。
// RHI 渲染到离屏纹理，回读为 LImage 后交给普通 paintEvent 合成。
// 这样不需要 LWindowContainer / 原生子窗口。
class LKWIDGETSDEF LRhiWidget : public LWidget
{
public:
    LRhiWidget(std::shared_ptr<LWidget> parent = nullptr, LFlags<LWindowType> f = 0);
    LRhiWidget(LRhiApi api, bool isDebug, std::shared_ptr<LWidget> parent = nullptr, LFlags<LWindowType> f = 0);
    void shutdown();

    std::shared_ptr<LRhi> rhi() const;
    std::shared_ptr<LRhiTexture> colorTexture() const { return m_colorTexture; }
    std::shared_ptr<LRhiTextureRenderTarget> renderTarget() const { return m_renderTarget; }

    virtual LPlatformBackingStoreRhiConfig rhiConfig() const override { return config; }
    virtual bool handleEvent(std::shared_ptr<LEvent> event) override;
    virtual std::shared_ptr<LRhiTexture> rhiTextureLeft() const override;
protected:
    // 子类在 RT 创建后创建自己的 RHI 资源。
    virtual bool initialize(std::shared_ptr<LRhiCommandBuffer> cb) { return true; }
    virtual void releaseRhi() {}
    virtual void resizeRhi(const LSize<int> &pixelSize) { (void)pixelSize; }
    virtual std::shared_ptr<LImage> grabFramebuffer() override;
    // 子类在 beginPass/endPass 之间录制绘制命令。
    virtual void render(std::shared_ptr<LRhiCommandBuffer> cb) = 0;
    void releaseResources();

    void paintEvent(std::shared_ptr<LPaintEvent> event) override;
    void resizeEvent(std::shared_ptr<LResizeEvent> event) override;

    bool ensureRhi();
    void resetColorBufferObjects();
    void resetRenderTargetObjects();
    bool ensureTexture(bool *changed);
    bool invokeInitialize(std::shared_ptr<LRhiCommandBuffer> cb);

    LPlatformBackingStoreRhiConfig config;
    bool m_noSize = false;
    std::shared_ptr<LRhi> m_rhi;
    std::shared_ptr<LRhiTexture> m_colorTexture;
    std::shared_ptr<LRhiRenderBuffer> m_depthStencilBuffer;
    std::shared_ptr<LRhiTextureRenderTarget> m_renderTarget;
    std::shared_ptr<LRhiRenderPassDescriptor> m_renderPassDescriptor;
    LSize<int> m_fixedSize;
};

LK_NAMESPACE_END
#endif
