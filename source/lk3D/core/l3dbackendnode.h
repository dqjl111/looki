#ifndef L3DBACKENDNODE_H
#define L3DBACKENDNODE_H

#include "lk3D/core/l3dchange.h"
#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

LK_NAMESPACE_BEGIN

// 后端镜像节点基类。对应 Qt3D 的 BackendNode。
// 前端节点只负责记录“发生了什么”，后端节点保存与之对应的渲染/逻辑状态。
class LK3DDEF L3DBackendNode : public LObject
{
public:
    L3DBackendNode(uint64_t frontId, L3DNode::NodeType frontType);

    uint64_t frontId() const { return m_frontId; }
    L3DNode::NodeType frontType() const { return m_frontType; }

    virtual void syncProperty(const std::string &property,
                              const std::shared_ptr<L3DNode> &frontNode)
    {
        (void)property;
        (void)frontNode;
    }

    virtual void onFrontDestroyed() {}

private:
    uint64_t m_frontId;
    L3DNode::NodeType m_frontType;
};

// 前端 id -> 后端节点 的映射，同时按前端 NodeType 注册工厂。
// 引擎每帧把仲裁器中的变更投递到这里，完成前端到后端的单向同步。
class LK3DDEF L3DBackendNodeMapper : public LObject
{
public:
    using Factory = std::function<std::shared_ptr<L3DBackendNode>(
            const std::shared_ptr<L3DNode> &)>;

    void registerFactory(L3DNode::NodeType type, const Factory &factory);
    void applyChanges(const std::vector<std::shared_ptr<L3DChange> > &changes);

    std::shared_ptr<L3DBackendNode> backendNode(uint64_t frontId) const;
    size_t nodeCount() const { return m_nodes.size(); }
    void clear();

private:
    std::unordered_map<uint64_t, std::shared_ptr<L3DBackendNode> > m_nodes;
    std::unordered_map<int, Factory> m_factories;
};

LK_NAMESPACE_END
#endif
