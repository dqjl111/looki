#include "lk3D/core/l3dnode.h"
#include "lk3D/core/l3dchange.h"
#include "lk3D/core/l3dengine.h"

LK_NAMESPACE_BEGIN

namespace {
std::atomic<uint64_t> g_nextNodeId{1};
}

L3DNode::L3DNode()
    : L3DNode(NodeType::Node)
{
}

L3DNode::L3DNode(NodeType type)
    : m_id(g_nextNodeId.fetch_add(1, std::memory_order_relaxed))
    , m_nodeType(type)
{
}

void L3DNode::markDirty(const std::string &property)
{
    m_dirty.store(true, std::memory_order_relaxed);
    if (property.empty()) {
        return;
    }
    std::shared_ptr<L3DChangeArbiter> arbiter = m_arbiter.lock();
    if (arbiter != nullptr) {
        arbiter->postChange(
                std::make_shared<L3DPropertyChange>(getPtrT<L3DNode>(), property));
    }
}

void L3DNode::setChangeArbiter(const std::shared_ptr<L3DChangeArbiter> &arbiter)
{
    m_arbiter = arbiter;
}

L3DEntity::L3DEntity()
    : L3DNode(NodeType::Entity)
{
}

void L3DEntity::addComponent(const std::shared_ptr<L3DComponent> &component)
{
    if (component == nullptr) {
        return;
    }
    m_components.push_back(component);
    component->setEntity(getPtrT<L3DEntity>());
    component->markDirty();
    markDirty();
}

void L3DEntity::removeComponent(const std::shared_ptr<L3DComponent> &component)
{
    m_components.remove(component);
    markDirty();
}

void L3DEntity::setEnabled(bool enabled)
{
    if (m_enabled != enabled) {
        m_enabled = enabled;
        markDirty("enabled");
    }
}

L3DComponent::L3DComponent(NodeType type)
    : L3DNode(type)
{
}

std::shared_ptr<L3DEntity> L3DComponent::entity() const
{
    return m_entity.lock();
}

void L3DComponent::setEntity(const std::shared_ptr<L3DEntity> &entity)
{
    m_entity = entity;
}

LK_NAMESPACE_END
