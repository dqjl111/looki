#include "lk3D/core/l3dbackendnode.h"

LK_NAMESPACE_BEGIN

L3DBackendNode::L3DBackendNode(uint64_t frontId, L3DNode::NodeType frontType)
    : m_frontId(frontId)
    , m_frontType(frontType)
{
}

void L3DBackendNodeMapper::registerFactory(L3DNode::NodeType type, const Factory &factory)
{
    m_factories[static_cast<int>(type)] = factory;
}

void L3DBackendNodeMapper::applyChanges(
        const std::vector<std::shared_ptr<L3DChange> > &changes)
{
    for (const std::shared_ptr<L3DChange> &change : changes) {
        if (change == nullptr) {
            continue;
        }
        const uint64_t id = change->nodeId();
        switch (change->changeType()) {
        case L3DChangeType::NodeCreated: {
            if (m_nodes.find(id) != m_nodes.end()) {
                break;
            }
            auto it = m_factories.find(static_cast<int>(change->nodeType()));
            if (it == m_factories.end() || !it->second) {
                break;
            }
            std::shared_ptr<L3DBackendNode> node = it->second(change->frontNode());
            if (node != nullptr) {
                m_nodes[id] = node;
            }
            break;
        }
        case L3DChangeType::PropertyChange: {
            auto it = m_nodes.find(id);
            if (it == m_nodes.end()) {
                break;
            }
            std::shared_ptr<L3DPropertyChange> property =
                    std::dynamic_pointer_cast<L3DPropertyChange>(change);
            if (property != nullptr) {
                it->second->syncProperty(property->propertyName(), property->frontNode());
            }
            break;
        }
        case L3DChangeType::NodeDestroyed: {
            auto it = m_nodes.find(id);
            if (it != m_nodes.end()) {
                it->second->onFrontDestroyed();
                m_nodes.erase(it);
            }
            break;
        }
        }
    }
}

std::shared_ptr<L3DBackendNode> L3DBackendNodeMapper::backendNode(uint64_t frontId) const
{
    auto it = m_nodes.find(frontId);
    return it == m_nodes.end() ? nullptr : it->second;
}

void L3DBackendNodeMapper::clear()
{
    m_nodes.clear();
}

LK_NAMESPACE_END
