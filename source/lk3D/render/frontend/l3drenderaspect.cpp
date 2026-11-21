#include "lk3D/render/frontend/l3drenderaspect.h"
#include "lk3D/render/backend/l3dbackendsyncjob.h"
#include "lk3D/render/l3drenderer.h"

LK_NAMESPACE_BEGIN

namespace {

class L3DRenderJob : public L3DJob
{
public:
    L3DRenderJob(std::shared_ptr<L3DBackendScene> backendScene,
                 std::shared_ptr<L3DRenderer> renderer)
        : m_backendScene(backendScene)
        , m_renderer(renderer)
    {
        setJobName("render");
    }

    void run() override
    {
        if (m_renderer != nullptr && m_backendScene != nullptr) {
            // 逻辑线程只构建帧数据并投递队列；只读后端快照，不访问前端节点。
            m_renderer->prepareAndEnqueue(*m_backendScene);
        }
    }

private:
    std::shared_ptr<L3DBackendScene> m_backendScene;
    std::shared_ptr<L3DRenderer> m_renderer;
};

} // namespace

L3DRenderAspect::L3DRenderAspect()
    : m_backendScene(makeInit<L3DBackendScene>())
{
}

void L3DRenderAspect::setFrameGraphRoot(const std::shared_ptr<L3DFrameGraphNode> &root)
{
    m_frameGraphRoot = root;
}

void L3DRenderAspect::setRenderer(const std::shared_ptr<L3DRenderer> &renderer)
{
    m_renderer = renderer;
}

std::vector<std::shared_ptr<L3DJob> > L3DRenderAspect::collectJobs(float)
{
    std::vector<std::shared_ptr<L3DJob> > result;
    std::shared_ptr<L3DAspectEngine> engine = m_engine.lock();
    if (engine == nullptr || engine->rootEntity() == nullptr || m_frameGraphRoot == nullptr) {
        return result;
    }

    result.push_back(std::make_shared<L3DBackendSyncJob>(
            engine->rootEntity(), m_frameGraphRoot, m_backendScene,
            engine->lastChanges()));

    std::shared_ptr<L3DRenderer> renderer = m_renderer.lock();
    if (renderer != nullptr) {
        result.push_back(std::make_shared<L3DRenderJob>(m_backendScene, renderer));
    }
    return result;
}

LK_NAMESPACE_END
