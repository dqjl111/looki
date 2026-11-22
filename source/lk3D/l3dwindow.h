#ifndef L3DWINDOW_H
#define L3DWINDOW_H

#include "lk3D/core/l3dengine.h"
#include "lk3D/render/frontend/l3drenderaspect.h"
#include "lk3D/render/l3drenderer.h"
#include "lkgui/lwindow.h"

LK_NAMESPACE_BEGIN

class L3DAnimationAspect;

// 3D 窗口：把 GUI 窗口、LRhi 渲染后端和 Aspect 引擎组装在一起。
// 对应 Qt3DExtras 的 Qt3DWindow，但把帧驱动暴露为 renderFrame()，
// 由宿主选择事件循环、定时器或独立渲染线程调用。
class LK3DDEF L3DWindow : public LWindow
{
public:
    L3DWindow();
    ~L3DWindow() override;

    bool initialize(LRhi::Implementation backend = LRhi::D3D11);
    void renderFrame(float dt);
    void shutdown();

    std::shared_ptr<L3DAspectEngine> engine() const { return m_engine; }
    std::shared_ptr<L3DRenderer> renderer() const { return m_renderer; }
    std::shared_ptr<L3DRenderAspect> renderAspect() const { return m_renderAspect; }

private:
    std::shared_ptr<L3DAspectEngine> m_engine;
    std::shared_ptr<L3DRenderer> m_renderer;
    std::shared_ptr<L3DAnimationAspect> m_animationAspect;
    std::shared_ptr<L3DRenderAspect> m_renderAspect;
};

LK_NAMESPACE_END
#endif
