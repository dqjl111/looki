#ifndef L3DNODE_H
#define L3DNODE_H

#include "lkcore/ltreeobj.h"
#include <atomic>
#include <list>
#include <string>

LK_NAMESPACE_BEGIN

class L3DEntity;
class L3DChangeArbiter;

// ECS 前端节点的公共基类。对应 Qt3D 的 QNode。
// 节点 id 在进程内唯一，供后端/调试器稳定引用。
class LK3DDEF L3DNode : public LTreeObj
{
public:
    enum class NodeType {
        Node,
        Entity,
        Component,
        Transform,
        FrameGraph,
        Camera,
        Mesh,
        Material,
        Logic,
        Action,
        Axis,
        InputSettings,
        Layer
    };

    L3DNode();
    explicit L3DNode(NodeType type);

    uint64_t id() const { return m_id; }
    NodeType nodeType() const { return m_nodeType; }

    // 无参调用保持旧语义：仅标脏，由引擎按节点粒度收集。
    // 传入属性名时，额外向仲裁器投递一条 PropertyChange 供后端镜像同步。
    void markDirty(const std::string &property = std::string());
    bool takeDirty()
    {
        return m_dirty.exchange(false, std::memory_order_relaxed);
    }

    void setChangeArbiter(const std::shared_ptr<L3DChangeArbiter> &arbiter);
    bool hasChangeArbiter() const { return !m_arbiter.expired(); }

protected:
    uint64_t m_id;
    NodeType m_nodeType;
    std::atomic<bool> m_dirty{true};
    std::weak_ptr<L3DChangeArbiter> m_arbiter;
};

// 组件：必须依附于一个实体，自身不参与父子树。对应 Qt3D 的 QComponent。
class LK3DDEF L3DComponent : public L3DNode
{
public:
    explicit L3DComponent(NodeType type = NodeType::Component);

    std::shared_ptr<L3DEntity> entity() const;
    void setEntity(const std::shared_ptr<L3DEntity> &entity);

private:
    std::weak_ptr<L3DEntity> m_entity;
};

// 实体：聚合组件并可拥有子实体。对应 Qt3D 的 QEntity。
class LK3DDEF L3DEntity : public L3DNode
{
public:
    L3DEntity();

    void addComponent(const std::shared_ptr<L3DComponent> &component);
    void removeComponent(const std::shared_ptr<L3DComponent> &component);
    const std::list<std::shared_ptr<L3DComponent> > &components() const
    {
        return m_components;
    }

    // 启用状态：对应 Qt3D 的 QNode::setEnabled。禁用的实体及其子树不参与
    // 后端收集与渲染，等价于从场景树隐藏。
    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }

    template<class T>
    std::shared_ptr<T> component() const
    {
        for (const std::shared_ptr<L3DComponent> &c : m_components) {
            std::shared_ptr<T> result = std::dynamic_pointer_cast<T>(c);
            if (result != nullptr) {
                return result;
            }
        }
        return nullptr;
    }

private:
    std::list<std::shared_ptr<L3DComponent> > m_components;
    bool m_enabled{true};
};

LK_NAMESPACE_END
#endif
