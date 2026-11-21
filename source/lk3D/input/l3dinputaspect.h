#ifndef L3DINPUTASPECT_H
#define L3DINPUTASPECT_H

#include "lk3D/core/l3dengine.h"
#include "lk3D/input/l3dinputcomponents.h"
#include "lkgui/lguievent.h"
#include "lkgui/lwindow.h"
#include <unordered_set>

LK_NAMESPACE_BEGIN

// 输入 Aspect：作为窗口的事件过滤器采集键盘/鼠标输入，
// 并在每帧 job 中把输入状态写入场景中的 L3DAction / L3DAxis 组件。
//
// 对应 Qt3D Input 的 QInputAspect + QInputSettings + QAction/QAxis 体系。
// 事件派发与 processFrame() 都在 GUI 线程，因此状态表无需加锁。
class LK3DDEF L3DInputAspect : public L3DAspect
{
public:
    // window 为事件来源窗口。构造时不安装过滤器，initialize() 时才安装，
    // 以保证 shared_from_this() 可用。
    explicit L3DInputAspect(const std::shared_ptr<LWindow> &window);
    ~L3DInputAspect() override;

    void initialize(const std::shared_ptr<L3DAspectEngine> &engine) override;
    std::shared_ptr<L3DJob> jobsToExecute(float dt) override;
    void frameDone() override;
    std::string aspectType() const override { return "input"; }

    // 事件过滤器：监听 LWindow 的 KeyPress/KeyRelease/MouseMove/Wheel。
    // 返回 false 表示不拦截，窗口仍可正常处理关闭等事件。
    bool eventFilter(std::shared_ptr<LObject> watched,
                     std::shared_ptr<LEvent> event) override;

    bool isKeyPressed(uint32_t key) const;
    bool isKeyPressed(LKey key) const { return isKeyPressed(static_cast<uint32_t>(key)); }
    bool isMouseButtonPressed(LMouseButton button) const;
    const LPoint<double> &mousePosition() const { return m_mousePos; }
    LPoint<double> mouseDelta() const { return m_mouseDelta; }
    int wheelDelta() const { return m_wheelDelta; }

private:
    void uninstallFilter();

    std::weak_ptr<LWindow> m_window;
    std::unordered_set<uint32_t> m_pressedKeys;
    LFlags<LMouseButton> m_mouseButtons;
    LPoint<double> m_mousePos;
    LPoint<double> m_mouseDelta;
    int m_wheelDelta{0};
};

LK_NAMESPACE_END
#endif
