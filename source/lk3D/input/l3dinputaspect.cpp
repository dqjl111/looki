#include "lk3D/input/l3dinputaspect.h"
#include "lkcore/ldebug.h"

LK_NAMESPACE_BEGIN

namespace {

class L3DInputJob : public L3DJob
{
public:
    L3DInputJob(std::shared_ptr<L3DEntity> root,
                std::shared_ptr<L3DInputAspect> input)
        : m_root(root)
        , m_input(input)
    {
    }

    void run() override
    {
        L3DAspectEngine::traverse(m_root, [this](const std::shared_ptr<L3DEntity> &entity) {
            // 一个实体可挂多个 Action/Axis（例如 axisX + axisY、
            // growAction + shrinkAction），必须遍历全部组件，
            // 不能用 component<T>()（它只返回第一个匹配项）。
            for (const std::shared_ptr<L3DComponent> &component : entity->components()) {
                std::shared_ptr<L3DAction> action =
                        std::dynamic_pointer_cast<L3DAction>(component);
                if (action != nullptr) {
                    action->beginFrame();
                    bool active = false;
                    for (uint32_t key : action->boundKeys()) {
                        if (m_input->isKeyPressed(key)) {
                            active = true;
                            break;
                        }
                    }
                    if (!active) {
                        for (LMouseButton button : action->boundMouseButtons()) {
                            if (m_input->isMouseButtonPressed(button)) {
                                active = true;
                                break;
                            }
                        }
                    }
                    action->applyState(active);
                    continue;
                }

                std::shared_ptr<L3DAxis> axis =
                        std::dynamic_pointer_cast<L3DAxis>(component);
                if (axis != nullptr) {
                    float value = 0.0f;
                    switch (axis->source()) {
                    case L3DAxis::Source::Keys: {
                        const float neg = m_input->isKeyPressed(axis->negativeKey()) ? 1.0f : 0.0f;
                        const float pos = m_input->isKeyPressed(axis->positiveKey()) ? 1.0f : 0.0f;
                        value = pos - neg;
                        break;
                    }
                    case L3DAxis::Source::MouseX:
                        value = float(m_input->mouseDelta().m_x) * axis->sensitivity();
                        break;
                    case L3DAxis::Source::MouseY:
                        value = float(m_input->mouseDelta().m_y) * axis->sensitivity();
                        break;
                    case L3DAxis::Source::Wheel:
                        value = float(m_input->wheelDelta()) * axis->sensitivity();
                        break;
                    }
                    axis->applyValue(value);
                }
            }
        });
    }

private:
    std::shared_ptr<L3DEntity> m_root;
    std::shared_ptr<L3DInputAspect> m_input;
};

} // namespace

L3DInputAspect::L3DInputAspect(const std::shared_ptr<LWindow> &window)
    : m_window(window)
{
}

L3DInputAspect::~L3DInputAspect()
{
    uninstallFilter();
}

void L3DInputAspect::initialize(const std::shared_ptr<L3DAspectEngine> &engine)
{
    L3DAspect::initialize(engine);
    std::shared_ptr<LWindow> window = m_window.lock();
    if (window != nullptr) {
        window->addEventFilter(getPtrT<L3DInputAspect>());
    }
}

void L3DInputAspect::uninstallFilter()
{
    std::shared_ptr<LWindow> window = m_window.lock();
    if (window != nullptr) {
        window->removeEventFilter(getPtrT<L3DInputAspect>());
    }
}

bool L3DInputAspect::eventFilter(std::shared_ptr<LObject>, std::shared_ptr<LEvent> event)
{
    if (event == nullptr) {
        return false;
    }
    switch (event->type()) {
    case LEvent::KeyPress:
    case LEvent::KeyRelease: {
        std::shared_ptr<LKeyEvent> keyEvent = std::dynamic_pointer_cast<LKeyEvent>(event);
        if (keyEvent != nullptr) {
            const uint32_t key = keyEvent->key();
            if (event->type() == LEvent::KeyPress) {
                m_pressedKeys.insert(key);
            } else {
                m_pressedKeys.erase(key);
            }
        }
        break;
    }
    case LEvent::MouseMove: {
        std::shared_ptr<LMouseEvent> mouseEvent = std::dynamic_pointer_cast<LMouseEvent>(event);
        if (mouseEvent != nullptr) {
            const LPoint<double> &pos = mouseEvent->localPos();
            m_mouseDelta.m_x = pos.m_x - m_mousePos.m_x;
            m_mouseDelta.m_y = pos.m_y - m_mousePos.m_y;
            m_mousePos = pos;
        }
        break;
    }
    case LEvent::MouseButtonPress:
    case LEvent::MouseButtonRelease: {
        std::shared_ptr<LMouseEvent> mouseEvent = std::dynamic_pointer_cast<LMouseEvent>(event);
        if (mouseEvent != nullptr) {
            m_mouseButtons = mouseEvent->buttons();
        }
        break;
    }
    case LEvent::Wheel: {
        std::shared_ptr<LWheelEvent> wheelEvent = std::dynamic_pointer_cast<LWheelEvent>(event);
        if (wheelEvent != nullptr) {
            m_wheelDelta += wheelEvent->angleDelta().m_y;
        }
        break;
    }
    default:
        break;
    }
    return false;
}

bool L3DInputAspect::isKeyPressed(uint32_t key) const
{
    return m_pressedKeys.find(key) != m_pressedKeys.end();
}

bool L3DInputAspect::isMouseButtonPressed(LMouseButton button) const
{
    return (m_mouseButtons.value() & static_cast<uint32_t>(button)) != 0;
}

std::shared_ptr<L3DJob> L3DInputAspect::jobsToExecute(float)
{
    std::shared_ptr<L3DAspectEngine> engine = m_engine.lock();
    if (engine == nullptr || engine->rootEntity() == nullptr) {
        return nullptr;
    }
    return std::make_shared<L3DInputJob>(engine->rootEntity(), getPtrT<L3DInputAspect>());
}

void L3DInputAspect::frameDone()
{
    // 鼠标增量与滚轮是"本帧累计量"，每帧末清零。
    m_mouseDelta = LPoint<double>();
    m_wheelDelta = 0;
}

LK_NAMESPACE_END
