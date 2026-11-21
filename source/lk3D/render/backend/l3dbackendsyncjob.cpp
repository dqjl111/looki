#include "lk3D/render/backend/l3dbackendsyncjob.h"

LK_NAMESPACE_BEGIN

L3DBackendSyncJob::L3DBackendSyncJob(
        const std::shared_ptr<L3DEntity> &sceneRoot,
        const std::shared_ptr<L3DFrameGraphNode> &frameGraphRoot,
        const std::shared_ptr<L3DBackendScene> &backendScene,
        const std::vector<std::shared_ptr<L3DChange> > &changes)
    : m_sceneRoot(sceneRoot)
    , m_frameGraphRoot(frameGraphRoot)
    , m_backendScene(backendScene)
    , m_changes(changes)
{
    setJobName("backend-sync");
}

void L3DBackendSyncJob::run()
{
    if (m_backendScene == nullptr) {
        return;
    }
    m_backendScene->sync(m_sceneRoot, m_frameGraphRoot, m_changes);
}

LK_NAMESPACE_END
