#ifndef L3DCHANGE_H
#define L3DCHANGE_H

#include "lk3D/core/l3dnode.h"
#include <string>

LK_NAMESPACE_BEGIN

// 前端节点变更类型。后端同步层据此决定创建/更新/销毁后端镜像节点。
enum class L3DChangeType {
    NodeCreated,
    PropertyChange,
    NodeDestroyed
};

// 一条前端变更。只保存前端节点的弱引用，避免后端长期持有前端对象；
// 后端在同步阶段读取所需属性并写入自己的镜像节点。
class LK3DDEF L3DChange : public LObject
{
public:
    L3DChange(L3DChangeType type, const std::shared_ptr<L3DNode> &frontNode);

    L3DChangeType changeType() const { return m_type; }
    uint64_t nodeId() const { return m_nodeId; }
    L3DNode::NodeType nodeType() const { return m_nodeType; }
    std::shared_ptr<L3DNode> frontNode() const { return m_frontNode.lock(); }

private:
    L3DChangeType m_type;
    uint64_t m_nodeId;
    L3DNode::NodeType m_nodeType;
    std::weak_ptr<L3DNode> m_frontNode;
};

class LK3DDEF L3DNodeCreatedChange : public L3DChange
{
public:
    explicit L3DNodeCreatedChange(const std::shared_ptr<L3DNode> &node)
        : L3DChange(L3DChangeType::NodeCreated, node)
    {
    }
};

class LK3DDEF L3DNodeDestroyedChange : public L3DChange
{
public:
    explicit L3DNodeDestroyedChange(const std::shared_ptr<L3DNode> &node)
        : L3DChange(L3DChangeType::NodeDestroyed, node)
    {
    }
};

// 属性变更目前只需标识“哪个节点的哪个属性变了”，后端通过 frontNode()
// 读取新值。后续若要彻底线程解耦，可在此扩展为携带值拷贝的 payload。
class LK3DDEF L3DPropertyChange : public L3DChange
{
public:
    L3DPropertyChange(const std::shared_ptr<L3DNode> &node, const std::string &property)
        : L3DChange(L3DChangeType::PropertyChange, node)
        , m_property(property)
    {
    }

    const std::string &propertyName() const { return m_property; }

private:
    std::string m_property;
};

LK_NAMESPACE_END
#endif
