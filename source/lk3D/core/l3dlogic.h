#ifndef L3DLOGIC_H
#define L3DLOGIC_H

#include "lk3D/core/l3dengine.h"
#include "lkcore/lsignal.h"
#include <functional>

LK_NAMESPACE_BEGIN

// 每帧逻辑回调组件。对应 Qt3D 的 QFrameAction。
class LK3DDEF L3DFrameAction : public L3DComponent
{
public:
    L3DFrameAction();

    LSignal<float> sigTriggered;

    // 轻量接入：不想用信号槽时可设置函数对象。
    std::function<void(float)> callback;
};

// 逻辑 Aspect：在每帧 job 中触发场景里所有 FrameAction。
// 对应 Qt3D 的 QLogicAspect。
class LK3DDEF L3DLogicAspect : public L3DAspect
{
public:
    std::shared_ptr<L3DJob> jobsToExecute(float dt) override;
    std::string aspectType() const override { return "logic"; }
    std::vector<std::string> aspectDependencies() const override { return {"input"}; }
};

LK_NAMESPACE_END
#endif
