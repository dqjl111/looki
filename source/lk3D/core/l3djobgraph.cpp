#include "lk3D/core/l3djobgraph.h"
#include <unordered_map>

LK_NAMESPACE_BEGIN

void L3DJobDependencyGraph::addJob(const std::shared_ptr<L3DJob> &job)
{
    if (job == nullptr) {
        return;
    }
    for (const std::shared_ptr<L3DJob> &existing : m_jobs) {
        if (existing.get() == job.get()) {
            return;
        }
    }
    m_jobs.push_back(job);
}

void L3DJobDependencyGraph::addDependency(const std::shared_ptr<L3DJob> &before,
                                          const std::shared_ptr<L3DJob> &after)
{
    if (before == nullptr || after == nullptr) {
        return;
    }
    addJob(before);
    addJob(after);
    m_edges.push_back(std::make_pair(before.get(), after.get()));
}

bool L3DJobDependencyGraph::topologicalSort(std::vector<std::shared_ptr<L3DJob> > &out) const
{
    out.clear();
    const size_t count = m_jobs.size();
    if (count == 0) {
        return true;
    }

    std::unordered_map<const L3DJob *, size_t> indices;
    indices.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        indices[m_jobs[i].get()] = i;
    }

    std::vector<std::vector<size_t> > successors(count);
    std::vector<size_t> inDegree(count, 0);
    for (const std::pair<const L3DJob *, const L3DJob *> &edge : m_edges) {
        auto from = indices.find(edge.first);
        auto to = indices.find(edge.second);
        if (from == indices.end() || to == indices.end() || from->second == to->second) {
            continue;
        }
        successors[from->second].push_back(to->second);
        ++inDegree[to->second];
    }

    std::vector<bool> visited(count, false);
    for (size_t emitted = 0; emitted < count; ++emitted) {
        size_t pick = count;
        for (size_t i = 0; i < count; ++i) {
            if (!visited[i] && inDegree[i] == 0) {
                pick = i;
                break;
            }
        }
        if (pick == count) {
            out.clear();
            return false;
        }
        visited[pick] = true;
        out.push_back(m_jobs[pick]);
        for (size_t next : successors[pick]) {
            --inDegree[next];
        }
    }
    return true;
}

void L3DJobDependencyGraph::clear()
{
    m_jobs.clear();
    m_edges.clear();
}

LK_NAMESPACE_END
