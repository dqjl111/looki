#include "lk3D/core/l3dchange.h"

LK_NAMESPACE_BEGIN

L3DChange::L3DChange(L3DChangeType type, const std::shared_ptr<L3DNode> &frontNode)
    : m_type(type)
    , m_nodeId(0)
    , m_nodeType(L3DNode::NodeType::Node)
    , m_frontNode(frontNode)
{
    if (frontNode != nullptr) {
        m_nodeId = frontNode->id();
        m_nodeType = frontNode->nodeType();
    }
}

LK_NAMESPACE_END
