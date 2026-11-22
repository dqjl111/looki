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
    ~LRhiWidget() override;

    bool initialize(LRhi::Implementation backend = LRhi::D3D11);
    bool initialize(const std::shared_ptr<LRhi> &rhi);
    void shutdown();

    std::shared_ptr<LRhi> rhi() const { return m_rhi; }
    std::shared_ptr<LRhiTexture> colorTexture() const { return m_color; }
    std::shared_ptr<LRhiTextureRenderTarget> renderTarget() const { return m_target; }
    LSize<int> targetSize() const { return m_targetSize; }
    std::shared_ptr<LImage> frameImage() const { return m_image; }

    void setClearColor(const LColor &color) { m_clearColor = color; }
    LColor clearColor() const { return m_clearColor; }

    // 触发一帧离屏渲染并把结果投递到 widget backing store。
    bool renderOnce();

protected:
    // 子类在 RT 创建后创建自己的 RHI 资源。
    virtual bool initializeRhi() { return true; }
    virtual void releaseRhi() {}
    virtual void resizeRhi(const LSize<int> &pixelSize) { (void)pixelSize; }
    // 子类在 beginPass/endPass 之间录制绘制命令。
    virtual void render(LRhiCommandBuffer *cb) = 0;

    void paintEvent(std::shared_ptr<LPaintEvent> event) override;
    void resizeEvent(std::shared_ptr<LResizeEvent> event) override;

private:
    bool ensureTarget();
    void destroyTarget();

    std::shared_ptr<LRhi> m_rhi;
    std::shared_ptr<LRhiTexture> m_color;
    std::shared_ptr<LRhiRenderBuffer> m_depth;
    std::shared_ptr<LRhiTextureRenderTarget> m_target;
    std::shared_ptr<LRhiRenderPassDescriptor> m_renderPass;
    LSize<int> m_targetSize;
    LColor m_clearColor{24, 38, 64, 255};
    std::vector<uint8_t> m_pixels;
    std::shared_ptr<LImage> m_image;
    bool m_initialized{false};
};

LK_NAMESPACE_END
#endif
