#include "lk3D/input/l3dinputcomponents.h"

LK_NAMESPACE_BEGIN

L3DAction::L3DAction()
    : L3DComponent(NodeType::Component)
{
}

void L3DAction::addKey(LKey key)
{
    addKey(static_cast<uint32_t>(key));
}

void L3DAction::addKey(uint32_t key)
{
    m_keys.push_back(key);
    markDirty();
}

void L3DAction::addMouseButton(LMouseButton button)
{
    m_mouseButtons.push_back(button);
    markDirty();
}

void L3DAction::clearBindings()
{
    m_keys.clear();
    m_mouseButtons.clear();
    markDirty();
}

void L3DAction::applyState(bool active)
{
    if (m_active == active) {
        return;
    }
    m_active = active;
    if (active) {
        m_triggered = true;
        sigTriggered.emt();
    }
    sigActiveChanged.emt(active);
}

L3DAxis::L3DAxis()
    : L3DComponent(NodeType::Component)
{
}

void L3DAxis::setKeys(LKey negative, LKey positive)
{
    setKeys(static_cast<uint32_t>(negative), static_cast<uint32_t>(positive));
}

void L3DAxis::setKeys(uint32_t negative, uint32_t positive)
{
    m_source = Source::Keys;
    m_negativeKey = negative;
    m_positiveKey = positive;
    markDirty();
}

void L3DAxis::setMouseX(float sensitivity)
{
    m_source = Source::MouseX;
    m_sensitivity = sensitivity;
    markDirty();
}

void L3DAxis::setMouseY(float sensitivity)
{
    m_source = Source::MouseY;
    m_sensitivity = sensitivity;
    markDirty();
}

void L3DAxis::setWheel(float sensitivity)
{
    m_source = Source::Wheel;
    m_sensitivity = sensitivity;
    markDirty();
}

void L3DAxis::applyValue(float value)
{
    if (m_value == value) {
        return;
    }
    m_value = value;
    sigValueChanged.emt(value);
}

L3DInputSettings::L3DInputSettings()
    : L3DComponent(NodeType::Component)
{
}

void L3DInputSettings::setEventSource(const std::shared_ptr<LWindow> &window)
{
    m_eventSource = window;
    markDirty();
}

LK_NAMESPACE_END
