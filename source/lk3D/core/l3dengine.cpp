#include "lk3D/core/l3dengine.h"
#include "lk3D/core/l3dbackendnode.h"
#include "lk3D/core/l3djobgraph.h"
#include "lkcore/ldebug.h"

LK_NAMESPACE_BEGIN

void L3DJob::addDependency(const std::shared_ptr<L3DJob> &job)
{
    if (job == nullptr || job.get() == this) {
        return;
    }
    m_dependencies.push_back(job);
}

void L3DAspect::initialize(const std::shared_ptr<L3DAspectEngine> &engine)
{
    m_engine = engine;
}

std::shared_ptr<L3DJob> L3DAspect::jobsToExecute(float)
{
    return nullptr;
}

std::vector<std::shared_ptr<L3DJob> > L3DAspect::collectJobs(float dt)
{
    std::vector<std::shared_ptr<L3DJob> > result;
    std::shared_ptr<L3DJob> job = jobsToExecute(dt);
    if (job != nullptr) {
        result.push_back(job);
    }
    return result;
}

void L3DChangeArbiter::addDirtyNode(const std::shared_ptr<L3DNode> &node)
{
    if (node != nullptr) {
        m_dirtyNodes.push_back(node);
    }
}

void L3DChangeArbiter::takeDirtyNodes(std::list<std::shared_ptr<L3DNode> > &out)
{
    out.splice(out.end(), m_dirtyNodes);
}

void L3DChangeArbiter::postChange(const std::shared_ptr<L3DChange> &change)
{
    if (change != nullptr) {
        m_changes.push_back(change);
    }
}

void L3DChangeArbiter::takeChanges(std::vector<std::shared_ptr<L3DChange> > &out)
{
    out.insert(out.end(), m_changes.begin(), m_changes.end());
    m_changes.clear();
}

L3DAspectEngine::L3DAspectEngine()
{
    m_arbiter = makeInit<L3DChangeArbiter>();
    m_backendMapper = makeInit<L3DBackendNodeMapper>();
}

void L3DAspectEngine::registerAspect(const std::shared_ptr<L3DAspect> &aspect)
{
    if (aspect == nullptr) {
        return;
    }
    m_aspects.push_back(aspect);
    aspect->initialize(getPtrT<L3DAspectEngine>());
}

void L3DAspectEngine::setRootEntity(const std::shared_ptr<L3DEntity> &root)
{
    m_rootEntity = root;
    if (root == nullptr) {
        for (const auto &entry : m_knownNodes) {
            m_arbiter->postChange(std::make_shared<L3DNodeDestroyedChange>(entry.second));
        }
        m_knownNodes.clear();
    }
}

void L3DAspectEngine::traverse(
        const std::shared_ptr<L3DEntity> &root,
        const std::function<void(const std::shared_ptr<L3DEntity> &)> &visitor)
{
    if (root == nullptr) {
        return;
    }
    visitor(root);
    for (const std::shared_ptr<LTreeObj> &child : root->children()) {
        std::shared_ptr<L3DEntity> entity = std::dynamic_pointer_cast<L3DEntity>(child);
        if (entity != nullptr) {
            traverse(entity, visitor);
        }
    }
}

void L3DAspectEngine::processFrame(float dt)
{
    // 1) 扫描场景树：标脏节点走旧路径，节点生命期差分投递 typed 变更。
    std::unordered_map<uint64_t, std::shared_ptr<L3DNode> > currentNodes;

    auto recordNode = [this, &currentNodes](const std::shared_ptr<L3DNode> &node) {
        if (node == nullptr) {
            return;
        }
        node->setChangeArbiter(m_arbiter);
        currentNodes[node->id()] = node;
        if (m_knownNodes.find(node->id()) == m_knownNodes.end()) {
            m_arbiter->postChange(std::make_shared<L3DNodeCreatedChange>(node));
        }
        if (node->takeDirty()) {
            m_arbiter->addDirtyNode(node);
        }
    };

    traverse(m_rootEntity, [&recordNode](const std::shared_ptr<L3DEntity> &entity) {
        recordNode(entity);
        for (const std::shared_ptr<L3DComponent> &component : entity->components()) {
            recordNode(component);
        }
    });

    for (const auto &entry : m_knownNodes) {
        if (currentNodes.find(entry.first) == currentNodes.end()) {
            m_arbiter->postChange(std::make_shared<L3DNodeDestroyedChange>(entry.second));
        }
    }
    m_knownNodes.swap(currentNodes);

    // 2) 前端 -> 后端同步。后端只拿到变更列表与前端弱引用。
    m_changes.clear();
    m_arbiter->takeChanges(m_changes);
    if (m_backendMapper != nullptr) {
        m_backendMapper->applyChanges(m_changes);
    }

    // 3) 收集所有 Aspect 的 job，建立依赖图。
    struct Group {
        std::shared_ptr<L3DAspect> aspect;
        std::string type;
        std::vector<std::shared_ptr<L3DJob> > jobs;
    };
    std::vector<Group> groups;
    std::vector<std::shared_ptr<L3DJob> > allJobs;
    std::unordered_map<std::string, std::vector<std::shared_ptr<L3DJob> > > jobsByType;

    for (const std::shared_ptr<L3DAspect> &aspect : m_aspects) {
        Group group;
        group.aspect = aspect;
        group.type = aspect->aspectType();
        group.jobs = aspect->collectJobs(dt);
        jobsByType[group.type] = group.jobs;
        allJobs.insert(allJobs.end(), group.jobs.begin(), group.jobs.end());
        groups.push_back(group);
    }

    L3DJobDependencyGraph graph;
    for (const Group &group : groups) {
        for (const std::shared_ptr<L3DJob> &job : group.jobs) {
            graph.addJob(job);
            for (const std::shared_ptr<L3DJob> &dependency : job->dependencies()) {
                graph.addDependency(dependency, job);
            }
        }
        // 同一 Aspect 内的多个 job 按产出顺序串行。
        for (size_t i = 1; i < group.jobs.size(); ++i) {
            graph.addDependency(group.jobs[i - 1], group.jobs[i]);
        }
    }
    for (const Group &group : groups) {
        for (const std::string &dependencyType : group.aspect->aspectDependencies()) {
            auto it = jobsByType.find(dependencyType);
            if (it == jobsByType.end() || it->second.empty() || group.jobs.empty()) {
                continue;
            }
            // 被依赖 Aspect 的最后一个 job -> 本 Aspect 的第一个 job。
            graph.addDependency(it->second.back(), group.jobs.front());
        }
    }

    // 4) 拓扑序执行。出现环时退化为收集顺序，保证帧循环不被中断。
    std::vector<std::shared_ptr<L3DJob> > ordered;
    if (graph.topologicalSort(ordered)) {
        for (const std::shared_ptr<L3DJob> &job : ordered) {
            job->run();
        }
    } else {
        lWarn() << "[lk3d] job dependency cycle detected, fallback to collect order";
        for (const std::shared_ptr<L3DJob> &job : allJobs) {
            job->run();
        }
    }

    for (const std::shared_ptr<L3DAspect> &aspect : m_aspects) {
        aspect->frameDone();
    }
}

LK_NAMESPACE_END
