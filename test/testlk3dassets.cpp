// lk3D 资产系统测试：内置几何体、纹理组件与 glTF 加载。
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
#include "lk3D/core/l3danimation.h"
#include "lk3D/core/l3dengine.h"
#include "lk3D/core/l3dtransform.h"
#include "lk3D/render/frontend/l3drenderables.h"
#include "lk3D/render/frontend/l3dskinning.h"
#include "lk3D/render/frontend/l3dtextures.h"
#include "lk3D/render/backend/l3dbackendscene.h"
#include "lk3D/render/loaders/l3dgltfloader.h"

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

std::string base64Encode(const std::vector<uint8_t> &data)
{
    static const char alphabet[] =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    size_t i = 0;
    while (i + 3 <= data.size()) {
        const uint32_t value = (uint32_t(data[i]) << 16)
                | (uint32_t(data[i + 1]) << 8) | uint32_t(data[i + 2]);
        out.push_back(alphabet[(value >> 18) & 63]);
        out.push_back(alphabet[(value >> 12) & 63]);
        out.push_back(alphabet[(value >> 6) & 63]);
        out.push_back(alphabet[value & 63]);
        i += 3;
    }
    if (i + 1 == data.size()) {
        const uint32_t value = uint32_t(data[i]) << 16;
        out.push_back(alphabet[(value >> 18) & 63]);
        out.push_back(alphabet[(value >> 12) & 63]);
        out += "==";
    } else if (i + 2 == data.size()) {
        const uint32_t value = (uint32_t(data[i]) << 16) | (uint32_t(data[i + 1]) << 8);
        out.push_back(alphabet[(value >> 18) & 63]);
        out.push_back(alphabet[(value >> 12) & 63]);
        out.push_back(alphabet[(value >> 6) & 63]);
        out.push_back('=');
    }
    return out;
}

std::string buildTriangleGltf()
{
    const std::vector<float> positions = {
            0.0f, 0.5f, 0.0f,
            -0.5f, -0.5f, 0.0f,
            0.5f, -0.5f, 0.0f,
    };
    const std::vector<uint16_t> indices = {0, 1, 2};

    std::vector<uint8_t> bytes;
    const uint8_t *positionBytes = reinterpret_cast<const uint8_t *>(positions.data());
    bytes.insert(bytes.end(), positionBytes,
                 positionBytes + positions.size() * sizeof(float));
    const uint8_t *indexBytes = reinterpret_cast<const uint8_t *>(indices.data());
    bytes.insert(bytes.end(), indexBytes,
                 indexBytes + indices.size() * sizeof(uint16_t));

    std::string json =
            "{\"asset\":{\"version\":\"2.0\"},"
            "\"scene\":0,\"scenes\":[{\"nodes\":[0]}],"
            "\"nodes\":[{\"name\":\"Tri\",\"mesh\":0,\"translation\":[1,2,3]}],"
            "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},"
            "\"indices\":1,\"material\":0}]}],"
            "\"materials\":[{\"pbrMetallicRoughness\":{\"baseColorFactor\":[1,0,0,0.5]},"
            "\"doubleSided\":true}],"
            "\"buffers\":[{\"byteLength\":" + std::to_string(bytes.size())
            + ",\"uri\":\"data:application/octet-stream;base64,"
            + base64Encode(bytes) + "\"}],"
            "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36},"
            "{\"buffer\":0,\"byteOffset\":36,\"byteLength\":6}],"
            "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,"
            "\"type\":\"VEC3\"},{\"bufferView\":1,\"componentType\":5123,\"count\":3,"
            "\"type\":\"SCALAR\"}]}";
    return json;
}

template<class T>
void appendBytes(std::vector<uint8_t> &out, const std::vector<T> &values)
{
    const uint8_t *begin = reinterpret_cast<const uint8_t *>(values.data());
    out.insert(out.end(), begin, begin + values.size() * sizeof(T));
}

std::vector<float> identityMatrix()
{
    std::vector<float> values(16, 0.0f);
    for (int i = 0; i < 4; ++i) {
        values[size_t(i) * 4 + size_t(i)] = 1.0f;
    }
    return values;
}

std::string buildSkinnedGltf()
{
    const std::vector<float> positions = {
            0.0f, 0.0f, 0.0f,
            1.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f,
    };
    const std::vector<uint8_t> joints = {
            0, 1, 0, 0,
            0, 1, 0, 0,
            0, 1, 0, 0,
    };
    const std::vector<float> weights = {
            0.5f, 0.5f, 0.0f, 0.0f,
            0.5f, 0.5f, 0.0f, 0.0f,
            0.5f, 0.5f, 0.0f, 0.0f,
    };
    const std::vector<uint16_t> indices = {0, 1, 2};
    std::vector<float> inverseBindMatrices;
    for (int i = 0; i < 2; ++i) {
        const std::vector<float> matrix = identityMatrix();
        inverseBindMatrices.insert(inverseBindMatrices.end(), matrix.begin(), matrix.end());
    }
    const std::vector<float> animationTimes = {0.0f, 1.0f};
    const std::vector<float> animationValues = {
            0.0f, 2.0f, 0.0f,
            0.0f, 3.0f, 0.0f,
    };

    std::vector<uint8_t> bytes;
    appendBytes(bytes, positions);        // 0..35
    appendBytes(bytes, joints);           // 36..47
    appendBytes(bytes, weights);          // 48..95
    appendBytes(bytes, indices);          // 96..101
    bytes.insert(bytes.end(), 2, 0);      // 对齐到 4 字节：104
    appendBytes(bytes, inverseBindMatrices); // 104..231
    appendBytes(bytes, animationTimes);   // 232..239
    appendBytes(bytes, animationValues);  // 240..263

    std::string json =
            "{\"asset\":{\"version\":\"2.0\"},"
            "\"scene\":0,\"scenes\":[{\"nodes\":[0,2]}],"
            "\"nodes\":["
            "{\"name\":\"JointRoot\",\"translation\":[1,0,0],\"children\":[1]},"
            "{\"name\":\"JointChild\",\"translation\":[0,2,0]},"
            "{\"name\":\"SkinnedMesh\",\"mesh\":0,\"skin\":0}],"
            "\"skins\":[{\"joints\":[0,1],\"inverseBindMatrices\":4}],"
            "\"meshes\":[{\"primitives\":[{\"attributes\":{"
            "\"POSITION\":0,\"JOINTS_0\":1,\"WEIGHTS_0\":2},\"indices\":3}]}],"
            "\"animations\":[{\"samplers\":[{\"input\":5,\"output\":6,"
            "\"interpolation\":\"LINEAR\"}],\"channels\":[{\"sampler\":0,"
            "\"target\":{\"node\":1,\"path\":\"translation\"}}]}],"
            "\"buffers\":[{\"byteLength\":" + std::to_string(bytes.size())
            + ",\"uri\":\"data:application/octet-stream;base64,"
            + base64Encode(bytes) + "\"}],"
            "\"bufferViews\":["
            "{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36},"
            "{\"buffer\":0,\"byteOffset\":36,\"byteLength\":12},"
            "{\"buffer\":0,\"byteOffset\":48,\"byteLength\":48},"
            "{\"buffer\":0,\"byteOffset\":96,\"byteLength\":6},"
            "{\"buffer\":0,\"byteOffset\":104,\"byteLength\":128},"
            "{\"buffer\":0,\"byteOffset\":232,\"byteLength\":8},"
            "{\"buffer\":0,\"byteOffset\":240,\"byteLength\":24}],"
            "\"accessors\":["
            "{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
            "{\"bufferView\":1,\"componentType\":5121,\"count\":3,\"type\":\"VEC4\"},"
            "{\"bufferView\":2,\"componentType\":5126,\"count\":3,\"type\":\"VEC4\"},"
            "{\"bufferView\":3,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"},"
            "{\"bufferView\":4,\"componentType\":5126,\"count\":2,\"type\":\"MAT4\"},"
            "{\"bufferView\":5,\"componentType\":5126,\"count\":2,\"type\":\"SCALAR\"},"
            "{\"bufferView\":6,\"componentType\":5126,\"count\":2,\"type\":\"VEC3\"}]}";
    return json;
}

std::shared_ptr<L3DEntity> findEntityByName(const std::shared_ptr<L3DEntity> &root,
                                            const std::string &name)
{
    std::shared_ptr<L3DEntity> found;
    L3DAspectEngine::traverse(root, [&found, &name](const std::shared_ptr<L3DEntity> &entity) {
        if (found == nullptr && entity->name() == name) {
            found = entity;
        }
    });
    return found;
}

} // namespace

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
#ifdef _WIN32
    LLoger::defaultLogEncode = GetACP() == CP_UTF8 ? "" : "gbk";
#endif

    // ---- 1. 内置几何体 ----
    {
        std::shared_ptr<L3DMesh> cube = L3DMesh::cube();
        check(cube->vertices().size() == 24 && cube->indices().size() == 36,
              "cube has 24 vertices and 36 indices");

        std::shared_ptr<L3DMesh> sphere = L3DMesh::sphere(0.5f, 8, 12);
        check(sphere->vertices().size() == 9 * 13 && sphere->indices().size() == 8 * 12 * 6,
              "sphere topology matches ring/segment subdivisions");

        std::shared_ptr<L3DMesh> plane = L3DMesh::plane(2.0f, 2.0f, 2);
        check(plane->vertices().size() == 9 && plane->indices().size() == 24,
              "subdivided plane topology");

        std::shared_ptr<L3DMesh> quad = L3DMesh::quad();
        check(quad->vertices()[0].nx == 0.0f && quad->vertices()[0].nz == 1.0f,
              "built-in primitive carries normals");
    }

    // ---- 2. 纹理组件与后端镜像 ----
    {
        std::shared_ptr<L3DEntity> root = makeInit<L3DEntity>();
        std::shared_ptr<L3DTexture> texture = makeInit<L3DTexture>();
        const std::vector<uint8_t> pixels = {
                255, 0, 0, 255,
                0, 255, 0, 255,
                0, 0, 255, 255,
                255, 255, 255, 255,
        };
        texture->setPixels(pixels, 2, 2);
        check(texture->isValid() && texture->width() == 2
              && texture->height() == 2 && texture->version() == 1,
              "texture accepts raw RGBA pixels");

        std::shared_ptr<L3DMaterial> material = makeInit<L3DMaterial>();
        material->setTexture(texture);
        root->addComponent(texture);
        root->addComponent(material);

        std::shared_ptr<L3DBackendScene> scene = makeInit<L3DBackendScene>();
        std::vector<std::shared_ptr<L3DChange> > noChanges;
        scene->sync(root, nullptr, noChanges);
        check(scene->textureCount() == 1, "backend scene mirrors texture components");
        std::shared_ptr<L3DBackendTextureData> mirror = scene->texture(texture->id());
        check(mirror != nullptr && mirror->width == 2 && mirror->height == 2
              && mirror->pixels == pixels, "texture pixels copied by value");
        std::shared_ptr<L3DBackendEntityData> entityData = scene->entity(root->id());
        check(entityData != nullptr && entityData->material != nullptr
              && entityData->material->textureId == texture->id(),
              "material mirror references texture id");
    }

    // ---- 3. glTF 加载 ----
    {
        L3DGlTFLoader::Result result = L3DGlTFLoader::loadFromMemory(buildTriangleGltf());
        check(result.success(), "glTF JSON with data URI parsed");
        if (result.success()) {
            check(result.root->children().size() == 1, "glTF scene contains one root node");
            std::shared_ptr<L3DEntity> node =
                    std::dynamic_pointer_cast<L3DEntity>(*result.root->children().begin());
            check(node != nullptr && node->name() == "Tri", "glTF node name preserved");
            std::shared_ptr<L3DTransform> transform = node->component<L3DTransform>();
            check(transform != nullptr
                  && std::fabs(transform->position().x() - 1.0f) < 1e-3f
                  && std::fabs(transform->position().y() - 2.0f) < 1e-3f,
                  "glTF node translation mapped to transform");
            check(node->children().size() == 1, "glTF primitive becomes child entity");
            std::shared_ptr<L3DEntity> primitive =
                    std::dynamic_pointer_cast<L3DEntity>(*node->children().begin());
            std::shared_ptr<L3DMesh> mesh = primitive->component<L3DMesh>();
            check(mesh != nullptr && mesh->vertices().size() == 3
                  && mesh->indices().size() == 3, "glTF accessor data mapped to mesh");
            std::shared_ptr<L3DMaterial> material = primitive->component<L3DMaterial>();
            check(material != nullptr
                  && std::fabs(material->tint().x() - 1.0f) < 1e-3f
                  && std::fabs(material->tint().w() - 0.5f) < 1e-3f,
                  "glTF baseColorFactor mapped to material tint");
            check(material != nullptr
                  && material->cullMode() == L3DMaterial::CullMode::None,
                  "glTF doubleSided mapped to cull mode");
        }
    }

    // ---- 4. glTF 骨骼与动画 ----
    {
        L3DGlTFLoader::Result result = L3DGlTFLoader::loadFromMemory(buildSkinnedGltf());
        check(result.success(), "glTF skins/animations parsed");
        if (result.success()) {
            std::shared_ptr<L3DEntity> jointRoot =
                    findEntityByName(result.root, "JointRoot");
            std::shared_ptr<L3DEntity> jointChild =
                    findEntityByName(result.root, "JointChild");
            std::shared_ptr<L3DEntity> meshNode =
                    findEntityByName(result.root, "SkinnedMesh");
            check(jointRoot != nullptr && jointChild != nullptr && meshNode != nullptr,
                  "glTF joint hierarchy and skinned mesh node created");

            std::shared_ptr<L3DEntity> primitive;
            if (meshNode != nullptr && !meshNode->children().empty()) {
                primitive = std::dynamic_pointer_cast<L3DEntity>(*meshNode->children().begin());
            }
            std::shared_ptr<L3DMesh> mesh = primitive != nullptr
                    ? primitive->component<L3DMesh>() : nullptr;
            check(mesh != nullptr && mesh->vertices().size() == 3
                  && mesh->vertices()[0].jointIndices[0] == 0
                  && mesh->vertices()[0].jointIndices[1] == 1
                  && std::fabs(mesh->vertices()[0].jointWeights[0] - 0.5f) < 1e-3f,
                  "glTF JOINTS_0 / WEIGHTS_0 mapped to vertices");

            std::shared_ptr<L3DSkin> skin = primitive != nullptr
                    ? primitive->component<L3DSkin>() : nullptr;
            check(skin != nullptr && skin->skeleton() != nullptr
                  && skin->skeleton()->jointCount() == 2,
                  "glTF skin creates skeleton with two joints");

            std::shared_ptr<L3DAnimator> animator = result.root->component<L3DAnimator>();
            check(animator != nullptr && animator->clip() != nullptr
                  && animator->skeleton() != nullptr && animator->isPlaying(),
                  "glTF animation creates animator bound to skeleton");
            if (animator != nullptr && animator->clip() != nullptr
                    && !animator->clip()->channels().empty()) {
                const L3DAnimationClip::Channel &channel = animator->clip()->channels().front();
                check(channel.keys.size() == 2
                      && std::fabs(L3DAnimationClip::sampleValue(channel, 0.5f).y()
                                   - 2.5f) < 1e-3f,
                      "animation channel samples translation at midpoint");
            }

            std::shared_ptr<L3DAspectEngine> engine = makeInit<L3DAspectEngine>();
            engine->registerAspect(makeInit<L3DAnimationAspect>());
            engine->setRootEntity(result.root);
            engine->processFrame(0.5f);

            std::shared_ptr<L3DTransform> childTransform = jointChild != nullptr
                    ? jointChild->component<L3DTransform>() : nullptr;
            check(childTransform != nullptr
                  && std::fabs(childTransform->position().y() - 2.5f) < 1e-3f,
                  "animation job updates animated joint transform");
            check(skin != nullptr && skin->jointMatrices().size() == 2
                  && std::fabs(skin->jointMatrices()[1].column(3).y() - 2.5f) < 1e-3f,
                  "skin matrix palette evaluated after animation");

            std::shared_ptr<L3DBackendScene> scene = makeInit<L3DBackendScene>();
            std::vector<std::shared_ptr<L3DChange> > noChanges;
            scene->sync(result.root, nullptr, noChanges);
            std::shared_ptr<L3DBackendEntityData> backendPrimitive = primitive != nullptr
                    ? scene->entity(primitive->id()) : nullptr;
            check(backendPrimitive != nullptr && backendPrimitive->skin != nullptr
                  && backendPrimitive->skin->jointMatrices.size() == 2,
                  "backend scene mirrors skin matrix palette");
        }
    }

    // ---- 5. 多动画混合与骨骼挂点 ----
    {
        L3DGlTFLoader::Result result = L3DGlTFLoader::loadFromMemory(buildSkinnedGltf());
        check(result.success(), "skinned glTF reloads for blending test");
        if (result.success()) {
            std::shared_ptr<L3DAnimator> firstAnimator = result.root->component<L3DAnimator>();
            check(firstAnimator != nullptr, "first animator present");
            if (firstAnimator != nullptr) {
                firstAnimator->setWeight(0.5f);

                L3DAnimationClip::Channel channel;
                channel.jointIndex = 1;
                channel.path = "translation";
                channel.keys.push_back({0.0f, LVector4D(0.0f, 4.0f, 0.0f, 0.0f)});
                channel.keys.push_back({1.0f, LVector4D(0.0f, 4.0f, 0.0f, 0.0f)});
                std::shared_ptr<L3DAnimationClip> secondClip = makeInit<L3DAnimationClip>();
                secondClip->setChannels({channel});
                secondClip->setDuration(1.0f);

                std::shared_ptr<L3DAnimator> secondAnimator = makeInit<L3DAnimator>();
                secondAnimator->setClip(secondClip);
                secondAnimator->setSkeleton(firstAnimator->skeleton());
                secondAnimator->setWeight(0.5f);
                secondAnimator->setLooping(true);
                secondAnimator->setPlaying(true);
                result.root->addComponent(secondAnimator);

                std::shared_ptr<L3DEntity> attachment = makeInit<L3DEntity>();
                attachment->addComponent(makeInit<L3DTransform>());
                std::shared_ptr<L3DJointAttachment> attachmentComponent =
                        makeInit<L3DJointAttachment>();
                attachmentComponent->setSkeleton(firstAnimator->skeleton());
                attachmentComponent->setJointIndex(1);
                attachment->addComponent(attachmentComponent);
                result.root->pushChild(attachment);

                std::shared_ptr<L3DAspectEngine> engine = makeInit<L3DAspectEngine>();
                engine->registerAspect(makeInit<L3DAnimationAspect>());
                engine->setRootEntity(result.root);
                engine->processFrame(0.5f);

                std::shared_ptr<L3DEntity> jointChild =
                        findEntityByName(result.root, "JointChild");
                std::shared_ptr<L3DTransform> childTransform = jointChild != nullptr
                        ? jointChild->component<L3DTransform>() : nullptr;
                check(childTransform != nullptr
                      && std::fabs(childTransform->position().y() - 3.25f) < 1e-3f,
                      "two override clips blend by weight");

                std::shared_ptr<L3DTransform> attachmentTransform =
                        attachment->component<L3DTransform>();
                check(attachmentTransform != nullptr
                      && std::fabs(attachmentTransform->position().y() - 3.25f) < 1e-3f,
                      "joint attachment follows animated joint");

                std::shared_ptr<L3DDebugSkeleton> debug =
                        makeInit<L3DDebugSkeleton>();
                debug->setSkeleton(firstAnimator->skeleton());
                result.root->addComponent(debug);

                std::shared_ptr<L3DBackendScene> scene = makeInit<L3DBackendScene>();
                std::vector<std::shared_ptr<L3DChange> > noChanges;
                scene->sync(result.root, nullptr, noChanges);
                std::shared_ptr<L3DBackendEntityData> backendRoot =
                        scene->entity(result.root->id());
                check(backendRoot != nullptr && backendRoot->debugSkeletons.size() == 1
                      && backendRoot->debugSkeletons.front()->jointMatrices.size() == 2,
                      "debug skeleton mirrored with joint world matrices");
            }
        }
    }

    std::cout << "[lk3d assets] failures =" << g_failures << std::endl;
    return g_failures == 0 ? 0 : 1;
}
