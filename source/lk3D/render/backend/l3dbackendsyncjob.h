#ifndef L3DBACKENDSYNCJOB_H
#define L3DBACKENDSYNCJOB_H

#include "lk3D/core/l3dengine.h"
#include "lk3D/render/backend/l3dbackendscene.h"

LK_NAMESPACE_BEGIN

// 前端 -> 后端同步 job。这是整条渲染链路中唯一读取前端节点的地方；
// 成功后渲染 job 只依赖 L3DBackendScene 的不可变快照。
class LK3DDEF L3DBackendSyncJob : public L3DJob
{
public:
    L3DBackendSyncJob(const std::shared_ptr<L3DEntity> &sceneRoot,
                      const std::shared_ptr<L3DFrameGraphNode> &frameGraphRoot,
                      const std::shared_ptr<L3DBackendScene> &backendScene,
                      const std::vector<std::shared_ptr<L3DChange> > &changes);

    void run() override;

private:
    std::shared_ptr<L3DEntity> m_sceneRoot;
    std::shared_ptr<L3DFrameGraphNode> m_frameGraphRoot;
    std::shared_ptr<L3DBackendScene> m_backendScene;
    std::vector<std::shared_ptr<L3DChange> > m_changes;
};

LK_NAMESPACE_END
#endif
