#include "lk3D/core/l3dlogic.h"

LK_NAMESPACE_BEGIN

namespace {
class L3DLogicJob : public L3DJob
{
public:
    L3DLogicJob(std::shared_ptr<L3DEntity> root, float dt)
        : m_root(root)
        , m_dt(dt)
    {
    }

    void run() override
    {
        L3DAspectEngine::traverse(m_root, [this](const std::shared_ptr<L3DEntity> &entity) {
            std::shared_ptr<L3DFrameAction> action = entity->component<L3DFrameAction>();
            if (action == nullptr) {
                return;
            }
            action->sigTriggered.emt(m_dt);
            if (action->callback != nullptr) {
                action->callback(m_dt);
            }
        });
    }

private:
    std::shared_ptr<L3DEntity> m_root;
    float m_dt;
};
}

L3DFrameAction::L3DFrameAction()
    : L3DComponent(NodeType::Logic)
{
}

std::shared_ptr<L3DJob> L3DLogicAspect::jobsToExecute(float dt)
{
    std::shared_ptr<L3DAspectEngine> engine = m_engine.lock();
    if (engine == nullptr || engine->rootEntity() == nullptr) {
        return nullptr;
    }
    return std::make_shared<L3DLogicJob>(engine->rootEntity(), dt);
}

LK_NAMESPACE_END
