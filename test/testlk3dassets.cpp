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
#include "lk3D/core/l3dtransform.h"
#include "lk3D/render/frontend/l3drenderables.h"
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

    std::cout << "[lk3d assets] failures =" << g_failures << std::endl;
    return g_failures == 0 ? 0 : 1;
}
