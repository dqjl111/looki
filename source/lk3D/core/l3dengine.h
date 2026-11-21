#ifndef L3DENGINE_H
#define L3DENGINE_H

#include "lk3D/core/l3dnode.h"
#include "lk3D/core/l3dchange.h"
#include "lkcore/lobject.h"
#include <list>
#include <string>
#include <unordered_map>
#include <vector>

LK_NAMESPACE_BEGIN

class L3DAspectEngine;
class L3DBackendNodeMapper;

// 每帧执行的工作单元。对应 Qt3D 的 QAspectJob。
class LK3DDEF L3DJob : public LObject
{
public:
    virtual void run() = 0;

    const std::string &jobName() const { return m_jobName; }
    void setJobName(const std::string &name) { m_jobName = name; }

    // job 级细粒度依赖：本 job 需等待的依赖 job。
    void addDependency(const std::shared_ptr<L3DJob> &job);
    const std::vector<std::shared_ptr<L3DJob> > &dependencies() const
    {
        return m_dependencies;
    }

private:
    std::string m_jobName;
    std::vector<std::shared_ptr<L3DJob> > m_dependencies;
};

// 系统抽象：逻辑、渲染、输入各自作为一个 Aspect 接入引擎。
// 对应 Qt3D 的 QAbstractAspect。
class LK3DDEF L3DAspect : public LObject
{
public:
    virtual void initialize(const std::shared_ptr<L3DAspectEngine> &engine);

    // 旧接口：单个 job。现有 Aspect 继续实现它即可，无需改动。
    virtual std::shared_ptr<L3DJob> jobsToExecute(float dt);

    // 新接口：一个 Aspect 可产出多个 job。默认包装旧的 jobsToExecute()。
    virtual std::vector<std::shared_ptr<L3DJob> > collectJobs(float dt);

    // Aspect 级粗粒度依赖。返回本 Aspect 依赖的其他 Aspect 的 aspectType()。
    virtual std::string aspectType() const { return std::string(); }
    virtual std::vector<std::string> aspectDependencies() const
    {
        return std::vector<std::string>();
    }

    virtual void frameDone() {}

protected:
    std::weak_ptr<L3DAspectEngine> m_engine;
};

// 变更仲裁：收集被标脏的前端节点与 typed 变更，供后端同步层取走。
// 对应 Qt3D 的 QChangeArbiter。
class LK3DDEF L3DChangeArbiter : public LObject
{
public:
    void addDirtyNode(const std::shared_ptr<L3DNode> &node);
    void takeDirtyNodes(std::list<std::shared_ptr<L3DNode> > &out);
    size_t dirtyCount() const { return m_dirtyNodes.size(); }

    void postChange(const std::shared_ptr<L3DChange> &change);
    void takeChanges(std::vector<std::shared_ptr<L3DChange> > &out);
    size_t changeCount() const { return m_changes.size(); }
    void clearChanges() { m_changes.clear(); }

private:
    std::list<std::shared_ptr<L3DNode> > m_dirtyNodes;
    std::vector<std::shared_ptr<L3DChange> > m_changes;
};

// 引擎总入口：注册 Aspect、设置根实体、驱动每帧调度。
// 对应 Qt3D 的 QAspectEngine。
class LK3DDEF L3DAspectEngine : public LObject
{
public:
    L3DAspectEngine();

    void registerAspect(const std::shared_ptr<L3DAspect> &aspect);
    void setRootEntity(const std::shared_ptr<L3DEntity> &root);
    std::shared_ptr<L3DEntity> rootEntity() const { return m_rootEntity; }
    std::shared_ptr<L3DChangeArbiter> changeArbiter() const { return m_arbiter; }
    std::shared_ptr<L3DBackendNodeMapper> backendNodeMapper() const
    {
        return m_backendMapper;
    }
    const std::vector<std::shared_ptr<L3DChange> > &lastChanges() const
    {
        return m_changes;
    }
    const std::vector<std::shared_ptr<L3DAspect> > &aspects() const { return m_aspects; }

    // 一帧：扫描变更 -> 同步后端 -> 构建依赖图 -> 拓扑执行 -> frameDone。
    void processFrame(float dt);

    // 深度优先遍历实体树。
    static void traverse(const std::shared_ptr<L3DEntity> &root,
                         const std::function<void(const std::shared_ptr<L3DEntity> &)> &visitor);

private:
    std::vector<std::shared_ptr<L3DAspect> > m_aspects;
    std::shared_ptr<L3DEntity> m_rootEntity;
    std::shared_ptr<L3DChangeArbiter> m_arbiter;
    std::shared_ptr<L3DBackendNodeMapper> m_backendMapper;

    // 上一帧已知的前端节点，用于差分出 NodeCreated / NodeDestroyed。
    std::unordered_map<uint64_t, std::shared_ptr<L3DNode> > m_knownNodes;
    std::vector<std::shared_ptr<L3DChange> > m_changes;
};

LK_NAMESPACE_END
#endif
