#ifndef L3DRENDERASPECT_H
#define L3DRENDERASPECT_H

#include "lk3D/core/l3dengine.h"
#include "lk3D/render/backend/l3dbackendscene.h"
#include "lk3D/render/frontend/l3dframegraph.h"

LK_NAMESPACE_BEGIN

class L3DRenderer;

// 渲染 Aspect：先由同步 job 把前端 ECS 对账成后端场景快照，
// 再由渲染 job 只读该快照构建帧数据。对应 Qt3D 的 QRenderAspect。
class LK3DDEF L3DRenderAspect : public L3DAspect
{
public:
    L3DRenderAspect();

    void setFrameGraphRoot(const std::shared_ptr<L3DFrameGraphNode> &root);
    std::shared_ptr<L3DFrameGraphNode> frameGraphRoot() const { return m_frameGraphRoot; }

    void setRenderer(const std::shared_ptr<L3DRenderer> &renderer);
    std::shared_ptr<L3DRenderer> renderer() const { return m_renderer.lock(); }

    // 产出两个有序 job：backend-sync -> render。
    std::vector<std::shared_ptr<L3DJob> > collectJobs(float dt) override;

    std::shared_ptr<L3DBackendScene> backendScene() const { return m_backendScene; }

    std::string aspectType() const override { return "render"; }
    std::vector<std::string> aspectDependencies() const override
    {
        return {"logic", "input", "animation"};
    }

private:
    std::shared_ptr<L3DFrameGraphNode> m_frameGraphRoot;
    std::weak_ptr<L3DRenderer> m_renderer;
    std::shared_ptr<L3DBackendScene> m_backendScene;
};

LK_NAMESPACE_END
#endif
