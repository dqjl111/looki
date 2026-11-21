// lk3D 架构测试：变更事件、后端节点映射、Job 依赖图调度。
// 纯逻辑测试，无窗口；失败时返回非零退出码。
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

#include "lkcore/ldebug.h"
#include "lkcore/livar.h"
#include "lk3D/core/l3dengine.h"
#include "lk3D/core/l3dchange.h"
#include "lk3D/core/l3dbackendnode.h"
#include "lk3D/core/l3djobgraph.h"
#include "lk3D/core/l3dtransform.h"
#include "lk3D/render/frontend/l3dframegraph.h"
#include "lk3D/render/frontend/l3drenderables.h"
#include "lk3D/render/backend/l3dbackendsyncjob.h"
#include "lk3D/render/frontend/l3drenderaspect.h"
#include "lk3D/render/l3drenderer.h"

#if LOOKI_NAMESPACE
using namespace lk;
#endif

namespace {

int g_failures = 0;

void check(bool condition, const char *message)
{
    if (condition) {
        std::cout << "[ ok ] " << message << std::endl;
    } else {
        ++g_failures;
        std::cout << "[FAIL] " << message << std::endl;
    }
}

class L3DRecordJob : public L3DJob
{
public:
    L3DRecordJob(const std::string &name, std::vector<std::string> &log)
        : m_log(log)
    {
        setJobName(name);
    }

    void run() override
    {
        m_log.push_back(jobName());
    }

private:
    std::vector<std::string> &m_log;
};

class L3DRecordAspect : public L3DAspect
{
public:
    L3DRecordAspect(const std::string &type, std::vector<std::string> &log,
                    const std::vector<std::string> &dependencies = std::vector<std::string>())
        : m_type(type)
        , m_log(log)
        , m_dependencies(dependencies)
    {
    }

    std::shared_ptr<L3DJob> jobsToExecute(float) override
    {
        return std::make_shared<L3DRecordJob>(m_type, m_log);
    }

    std::string aspectType() const override { return m_type; }
    std::vector<std::string> aspectDependencies() const override { return m_dependencies; }

private:
    std::string m_type;
    std::vector<std::string> &m_log;
    std::vector<std::string> m_dependencies;
};

class L3DTestBackendNode : public L3DBackendNode
{
public:
    L3DTestBackendNode(uint64_t id, L3DNode::NodeType type,
                       int &syncCount, int &destroyCount)
        : L3DBackendNode(id, type)
        , m_syncCount(syncCount)
        , m_destroyCount(destroyCount)
    {
    }

    void syncProperty(const std::string &property,
                      const std::shared_ptr<L3DNode> &) override
    {
        if (property == "position") {
            ++m_syncCount;
        }
    }

    void onFrontDestroyed() override
    {
        ++m_destroyCount;
    }

private:
    int &m_syncCount;
    int &m_destroyCount;
};

int countChanges(const std::vector<std::shared_ptr<L3DChange> > &changes,
                 L3DChangeType type)
{
    int result = 0;
    for (const std::shared_ptr<L3DChange> &change : changes) {
        if (change != nullptr && change->changeType() == type) {
            ++result;
        }
    }
    return result;
}

} // namespace

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
#ifdef _WIN32
    LLoger::defaultLogEncode = GetACP() == CP_UTF8 ? "" : "gbk";
#endif

    // ---- 1. Job 依赖图：拓扑顺序与环检测 ----
    {
        std::vector<std::string> ignored;
        std::shared_ptr<L3DJob> a = std::make_shared<L3DRecordJob>("a", ignored);
        std::shared_ptr<L3DJob> b = std::make_shared<L3DRecordJob>("b", ignored);
        std::shared_ptr<L3DJob> c = std::make_shared<L3DRecordJob>("c", ignored);

        L3DJobDependencyGraph graph;
        graph.addJob(c);
        graph.addJob(a);
        graph.addJob(b);
        graph.addDependency(a, c);
        std::vector<std::shared_ptr<L3DJob> > ordered;
        check(graph.topologicalSort(ordered), "acyclic graph sorts successfully");
        check(ordered.size() == 3, "topological sort keeps all jobs");
        check(ordered.size() == 3 && ordered[0] == a && ordered[1] == c && ordered[2] == b,
              "topological order respects dependency and insertion order");

        L3DJobDependencyGraph cyclic;
        cyclic.addDependency(a, b);
        cyclic.addDependency(b, a);
        check(!cyclic.topologicalSort(ordered), "cycle is detected");
        check(ordered.empty(), "cycle produces no executable order");
    }

    // ---- 2. 引擎集成：typed 变更 + 后端映射 + Aspect 依赖调度 ----
    {
        std::shared_ptr<L3DAspectEngine> engine = makeInit<L3DAspectEngine>();
        std::shared_ptr<L3DEntity> root = makeInit<L3DEntity>();
        std::shared_ptr<L3DTransform> transform = makeInit<L3DTransform>();
        root->addComponent(transform);
        engine->setRootEntity(root);

        int syncCount = 0;
        int destroyCount = 0;
        engine->backendNodeMapper()->registerFactory(
                L3DNode::NodeType::Transform,
                [&syncCount, &destroyCount](const std::shared_ptr<L3DNode> &node) {
                    return std::make_shared<L3DTestBackendNode>(
                            node->id(), node->nodeType(), syncCount, destroyCount);
                });

        // 故意逆序注册：render -> input -> logic，依赖图应纠正为 input -> logic -> render。
        std::vector<std::string> log;
        engine->registerAspect(std::make_shared<L3DRecordAspect>(
                "render", log, std::vector<std::string>{"logic", "input"}));
        engine->registerAspect(std::make_shared<L3DRecordAspect>("input", log));
        engine->registerAspect(std::make_shared<L3DRecordAspect>("logic", log,
                std::vector<std::string>{"input"}));

        engine->processFrame(0.016f);
        check(countChanges(engine->lastChanges(), L3DChangeType::NodeCreated) == 2,
              "first frame emits NodeCreated for entity and component");
        check(engine->backendNodeMapper()->backendNode(transform->id()) != nullptr,
              "backend mirror node is created by factory");
        const std::vector<std::string> expected = {"input", "logic", "render"};
        check(log == expected, "aspect jobs run in dependency order");

        transform->setPosition(LVector3D(1.0f, 2.0f, 3.0f));
        engine->processFrame(0.016f);
        check(countChanges(engine->lastChanges(), L3DChangeType::PropertyChange) >= 1,
              "property setter emits PropertyChange");
        check(syncCount >= 1, "backend mirror receives property sync");

        root->removeComponent(transform);
        engine->processFrame(0.016f);
        check(countChanges(engine->lastChanges(), L3DChangeType::NodeDestroyed) >= 1,
              "removed component emits NodeDestroyed");
        check(engine->backendNodeMapper()->backendNode(transform->id()) == nullptr,
              "backend mirror node is removed");
        check(destroyCount >= 1, "backend mirror receives destruction callback");
    }

    // ---- 3. 后端场景镜像：前端数据值拷贝 + 两级渲染 job 流水线 ----
    {
        std::shared_ptr<L3DBackendScene> backendScene = makeInit<L3DBackendScene>();

        std::shared_ptr<L3DEntity> sceneRoot = makeInit<L3DEntity>();
        std::shared_ptr<L3DEntity> child = makeInit<L3DEntity>();
        sceneRoot->pushChild(child);

        std::shared_ptr<L3DTransform> parentTransform = makeInit<L3DTransform>();
        parentTransform->setPosition(LVector3D(1.0f, 0.0f, 0.0f));
        sceneRoot->addComponent(parentTransform);
        std::shared_ptr<L3DTransform> childTransform = makeInit<L3DTransform>();
        childTransform->setPosition(LVector3D(0.0f, 2.0f, 0.0f));
        child->addComponent(childTransform);

        std::shared_ptr<L3DMesh> mesh = L3DMesh::triangle();
        child->addComponent(mesh);
        std::shared_ptr<L3DMaterial> material = makeInit<L3DMaterial>();
        material->setTint(0.5f, 0.25f, 0.75f, 0.5f);
        material->setBlendMode(L3DMaterial::BlendMode::Alpha);
        child->addComponent(material);
        std::shared_ptr<L3DLayer> layer = makeInit<L3DLayer>();
        layer->setLayer(L"enemy");
        child->addComponent(layer);

        std::shared_ptr<L3DEntity> cameraEntity = makeInit<L3DEntity>();
        std::shared_ptr<L3DTransform> cameraTransform = makeInit<L3DTransform>();
        cameraTransform->setPosition(LVector3D(0.0f, 0.0f, 3.0f));
        cameraEntity->addComponent(cameraTransform);
        std::shared_ptr<L3DCamera> camera = makeInit<L3DCamera>();
        camera->setPerspective(60.0f, 0.1f, 100.0f);
        camera->setLookAt(LVector3D(0.0f, 0.0f, 0.0f));
        cameraEntity->addComponent(camera);
        sceneRoot->pushChild(cameraEntity);

        std::shared_ptr<L3DViewport> viewport = makeInit<L3DViewport>();
        viewport->setRect(0.25, 0.0, 0.5, 1.0);
        std::shared_ptr<L3DCameraSelector> cameraSelector = makeInit<L3DCameraSelector>();
        cameraSelector->setCamera(cameraEntity);
        viewport->pushChild(cameraSelector);
        std::shared_ptr<L3DLayerFilter> layerFilter = makeInit<L3DLayerFilter>();
        layerFilter->setLayer(L"enemy");
        viewport->pushChild(layerFilter);

        std::vector<std::shared_ptr<L3DChange> > noChanges;
        backendScene->sync(sceneRoot, viewport, noChanges);

        check(backendScene->entityCount() == 3, "backend scene mirrors every entity");
        std::shared_ptr<L3DBackendEntityData> childData = backendScene->entity(child->id());
        check(childData != nullptr && childData->mesh != nullptr
              && childData->mesh->vertices.size() == mesh->vertices().size()
              && childData->mesh->indices.size() == mesh->indices().size(),
              "mesh vertex/index data copied by value");
        check(childData != nullptr && childData->material != nullptr
              && childData->material->blendMode == 1,
              "material blend state copied by value");
        check(childData != nullptr && childData->layers.size() == 1
              && childData->layers[0] == L"enemy", "layer copied by value");
        const LVector4D translation = childData->worldMatrix.column(3);
        check(std::fabs(translation.x() - 1.0f) < 1e-3f
              && std::fabs(translation.y() - 2.0f) < 1e-3f,
              "backend world matrix composes parent and child transforms");
        check(backendScene->frameContext().hasCamera
              && std::fabs(backendScene->frameContext().fieldOfView - 60.0f) < 1e-3f,
              "camera parameters mirrored into backend frame context");
        check(backendScene->frameContext().hasViewport
              && std::fabs(backendScene->frameContext().viewport.width - 0.5) < 1e-9,
              "viewport mirrored into backend frame context");
        check(backendScene->frameContext().layerFilter == L"enemy",
              "layer filter mirrored into backend frame context");

        child->removeComponent(material);
        backendScene->sync(sceneRoot, viewport, noChanges);
        check(backendScene->entity(child->id())->material == nullptr,
              "removed component disappears from backend mirror");

        std::shared_ptr<L3DAspectEngine> engine2 = makeInit<L3DAspectEngine>();
        engine2->setRootEntity(sceneRoot);
        std::shared_ptr<L3DRenderAspect> renderAspect = makeInit<L3DRenderAspect>();
        engine2->registerAspect(renderAspect);
        renderAspect->setFrameGraphRoot(viewport);
        std::vector<std::shared_ptr<L3DJob> > jobs = renderAspect->collectJobs(0.016f);
        check(jobs.size() == 1 && jobs[0]->jobName() == "backend-sync",
              "render aspect emits sync job without renderer");

        std::shared_ptr<L3DRenderer> renderer = makeInit<L3DRenderer>();
        renderAspect->setRenderer(renderer);
        jobs = renderAspect->collectJobs(0.016f);
        check(jobs.size() == 2 && jobs[0]->jobName() == "backend-sync"
              && jobs[1]->jobName() == "render",
              "render aspect emits ordered two-stage job pipeline");
    }

    std::cout << "[lk3d jobs] failures =" << g_failures << std::endl;
    return g_failures == 0 ? 0 : 1;
}
