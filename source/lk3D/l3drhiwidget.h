#ifndef L3DRHIWIDGET_H
#define L3DRHIWIDGET_H

#include "lk3D/core/l3dengine.h"
#include "lk3D/render/backend/l3dbackendscene.h"
#include "lk3D/render/l3drenderer.h"
#include "lkwidgets/core/lrhiwidget.h"
#include <memory>
#include <vector>

LK_NAMESPACE_BEGIN

class L3DFrameGraphNode;

// 3D 版 LRhiWidget：RHI 渲染到离屏纹理，再作为普通 widget 绘制。
// 不需要 LWindowContainer / 原生子窗口。
class LK3DDEF L3DRhiWidget : public LRhiWidget
{
public:
    L3DRhiWidget(std::shared_ptr<LWidget> parent = nullptr, LFlags<LWindowType> f = 0);
    ~L3DRhiWidget() override;

    bool initialize(LRhi::Implementation backend = LRhi::D3D11);

    std::shared_ptr<L3DAspectEngine> engine() const { return m_engine; }
    std::shared_ptr<L3DRenderer> renderer() const { return m_renderer; }

    void setRootEntity(const std::shared_ptr<L3DEntity> &root);
    void setFrameGraphRoot(const std::shared_ptr<L3DFrameGraphNode> &root);
    bool renderFrame(float dt);

protected:
    bool initializeRhi() override;
    void releaseRhi() override;
    void resizeRhi(const LSize<int> &pixelSize) override;
    void render(LRhiCommandBuffer *cb) override;

private:
    std::shared_ptr<L3DAspectEngine> m_engine;
    std::shared_ptr<L3DRenderer> m_renderer;
    std::shared_ptr<L3DBackendScene> m_backendScene;
    std::shared_ptr<L3DFrameGraphNode> m_frameGraphRoot;
    std::vector<std::shared_ptr<L3DChange> > m_changes;
    bool m_sceneReady{false};
};

LK_NAMESPACE_END
#endif
