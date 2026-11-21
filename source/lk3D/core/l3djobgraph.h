#ifndef L3DJOBGRAPH_H
#define L3DJOBGRAPH_H

#include "lk3D/core/l3dengine.h"
#include <utility>
#include <vector>

LK_NAMESPACE_BEGIN

// Job 依赖图。边 (before -> after) 表示 before 必须先于 after 执行。
// 目前由引擎按拓扑序串行执行；后续可直接把互不依赖的 job 分派到线程池。
class LK3DDEF L3DJobDependencyGraph : public LObject
{
public:
    void addJob(const std::shared_ptr<L3DJob> &job);
    void addDependency(const std::shared_ptr<L3DJob> &before,
                       const std::shared_ptr<L3DJob> &after);

    // Kahn 拓扑排序。成功时 out 为可执行顺序；存在环时返回 false 且 out 为空。
    // 同层 job 保持加入图的先后顺序，保证每帧调度稳定可复现。
    bool topologicalSort(std::vector<std::shared_ptr<L3DJob> > &out) const;

    size_t size() const { return m_jobs.size(); }
    void clear();

private:
    std::vector<std::shared_ptr<L3DJob> > m_jobs;
    std::vector<std::pair<const L3DJob *, const L3DJob *> > m_edges;
};

LK_NAMESPACE_END
#endif
