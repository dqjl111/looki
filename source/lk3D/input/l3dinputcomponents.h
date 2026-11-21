#ifndef L3DINPUTCOMPONENTS_H
#define L3DINPUTCOMPONENTS_H

#include "lk3D/core/l3dnode.h"
#include "lkcore/lcoreenums.h"
#include "lkcore/lsignal.h"
#include <cstdint>
#include <vector>

LK_NAMESPACE_BEGIN

// 输入动作组件：把一个/多个键或鼠标按钮绑定为布尔动作。
// 对应 Qt3D Input 的 QAction + QActionInput。
class LK3DDEF L3DAction : public L3DComponent
{
public:
    L3DAction();

    void addKey(LKey key);
    void addKey(uint32_t key);
    void addMouseButton(LMouseButton button);
    void clearBindings();

    const std::vector<uint32_t> &boundKeys() const { return m_keys; }
    const std::vector<LMouseButton> &boundMouseButtons() const { return m_mouseButtons; }

    // 当前是否处于激活（按下）状态。
    bool isActive() const { return m_active; }
    // 本帧是否刚从非激活变为激活（由 InputAspect 的 job 每帧更新）。
    bool justTriggered() const { return m_triggered; }

    LSignal<bool> sigActiveChanged;
    LSignal<> sigTriggered;

    // InputAspect 内部调用，游戏逻辑不应直接调用。
    void applyState(bool active);
    void beginFrame() { m_triggered = false; }

private:
    std::vector<uint32_t> m_keys;
    std::vector<LMouseButton> m_mouseButtons;
    bool m_active{false};
    bool m_triggered{false};
};

// 输入轴组件：把按键对/鼠标位移/滚轮映射为 [-1,1] 的连续值。
// 对应 Qt3D Input 的 QAxis + QAnalogAxisInput / QButtonAxisInput。
class LK3DDEF L3DAxis : public L3DComponent
{
public:
    enum class Source {
        Keys,       // 负键 = -1，正键 = +1
        MouseX,     // 鼠标水平移动增量
        MouseY,     // 鼠标垂直移动增量
        Wheel       // 滚轮增量
    };

    L3DAxis();

    void setKeys(LKey negative, LKey positive);
    void setKeys(uint32_t negative, uint32_t positive);
    void setMouseX(float sensitivity = 1.0f);
    void setMouseY(float sensitivity = 1.0f);
    void setWheel(float sensitivity = 1.0f);

    Source source() const { return m_source; }
    float sensitivity() const { return m_sensitivity; }
    uint32_t negativeKey() const { return m_negativeKey; }
    uint32_t positiveKey() const { return m_positiveKey; }

    float value() const { return m_value; }
    LSignal<float> sigValueChanged;

    // InputAspect 内部调用。
    void applyValue(float value);

private:
    Source m_source{Source::Keys};
    uint32_t m_negativeKey{0};
    uint32_t m_positiveKey{0};
    float m_sensitivity{1.0f};
    float m_value{0.0f};
};

// 输入设置组件：挂在根实体上，指定事件来源窗口。
// 若未设置，InputAspect 使用构造时传入的窗口。
// 对应 Qt3D Input 的 QInputSettings。
class LK3DDEF L3DInputSettings : public L3DComponent
{
public:
    L3DInputSettings();

    void setEventSource(const std::shared_ptr<class LWindow> &window);
    std::shared_ptr<class LWindow> eventSource() const { return m_eventSource; }

private:
    std::shared_ptr<class LWindow> m_eventSource;
};

LK_NAMESPACE_END
#endif
