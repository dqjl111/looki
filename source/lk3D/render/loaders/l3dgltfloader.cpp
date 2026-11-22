#include "lk3D/render/loaders/l3dgltfloader.h"

#include "lk3D/core/l3danimation.h"
#include "lk3D/core/l3dtransform.h"
#include "lk3D/render/frontend/l3drenderables.h"
#include "lk3D/render/frontend/l3dskinning.h"
#include "lk3D/render/frontend/l3dtextures.h"
#include "lkcore/io/liofileman.h"
#include "lkcore/io/ljson.h"
#include "lkcore/ldebug.h"
#include "lkgui/image/limagereader.h"

#include <algorithm>
#include <cmath>
#include <ios>
#include <unordered_map>
#include <unordered_set>

LK_NAMESPACE_BEGIN

namespace {

constexpr float kPi = 3.14159265358979323846f;

struct Document {
    LJson json;
    std::vector<std::vector<uint8_t> > buffers;
    std::string baseDir;
};

struct NodeRecord {
    std::shared_ptr<L3DEntity> entity;
    std::vector<std::shared_ptr<L3DEntity> > primitives;
};

using NodeMap = std::unordered_map<int, NodeRecord>;

std::vector<uint8_t> readFileBytes(const std::string &path)
{
    LIOFileMan file(path, std::ios_base::in | std::ios_base::binary);
    if (!file.open(std::ios_base::in | std::ios_base::binary)) {
        return std::vector<uint8_t>();
    }
    return file.readAll();
}

std::string joinPath(const std::string &base, const std::string &relative)
{
    if (base.empty()) {
        return relative;
    }
    const char last = base.back();
    if (last == '/' || last == '\\') {
        return base + relative;
    }
    return base + "/" + relative;
}

std::vector<uint8_t> decodeBase64(const std::string &input)
{
    static const std::string alphabet =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::vector<uint8_t> output;
    int value = 0;
    int bits = -8;
    for (unsigned char c : input) {
        if (c == '=') {
            break;
        }
        const size_t index = alphabet.find(char(c));
        if (index == std::string::npos) {
            continue;
        }
        value = (value << 6) | int(index);
        bits += 6;
        if (bits >= 0) {
            output.push_back(uint8_t((value >> bits) & 0xff));
            bits -= 8;
        }
    }
    return output;
}

bool decodeDataUri(const std::string &uri, std::vector<uint8_t> &out)
{
    if (uri.compare(0, 5, "data:") != 0) {
        return false;
    }
    const size_t comma = uri.find(',');
    if (comma == std::string::npos) {
        return false;
    }
    const std::string meta = uri.substr(0, comma);
    const std::string payload = uri.substr(comma + 1);
    if (meta.find(";base64") != std::string::npos) {
        out = decodeBase64(payload);
    } else {
        out.assign(payload.begin(), payload.end());
    }
    return true;
}

uint32_t readU32(const uint8_t *p)
{
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8)
            | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

int componentSize(int componentType)
{
    switch (componentType) {
    case 5120: case 5121: return 1;
    case 5122: case 5123: return 2;
    case 5125: case 5126: return 4;
    default: return 0;
    }
}

int typeComponentCount(const std::string &type)
{
    if (type == "SCALAR") return 1;
    if (type == "VEC2") return 2;
    if (type == "VEC3") return 3;
    if (type == "VEC4") return 4;
    if (type == "MAT2") return 4;
    if (type == "MAT3") return 9;
    if (type == "MAT4") return 16;
    return 0;
}

float readComponent(const uint8_t *p, int componentType)
{
    switch (componentType) {
    case 5120: return float(*reinterpret_cast<const int8_t *>(p));
    case 5121: return float(*reinterpret_cast<const uint8_t *>(p));
    case 5122: return float(*reinterpret_cast<const int16_t *>(p));
    case 5123: return float(*reinterpret_cast<const uint16_t *>(p));
    case 5125: return float(*reinterpret_cast<const uint32_t *>(p));
    case 5126: return *reinterpret_cast<const float *>(p);
    default: return 0.0f;
    }
}

bool readAccessor(const Document &doc, int accessorIndex,
                  std::vector<float> &out, int &components)
{
    components = 0;
    const LJson &accessors = doc.json["accessors"];
    if (!accessors.isArray() || accessorIndex < 0
            || size_t(accessorIndex) >= accessors.toArray().size()) {
        return false;
    }
    const LJson &accessor = accessors[size_t(accessorIndex)];
    const int bufferViewIndex = accessor["bufferView"].toInt();
    const LJson &bufferViews = doc.json["bufferViews"];
    if (!bufferViews.isArray() || bufferViewIndex < 0
            || size_t(bufferViewIndex) >= bufferViews.toArray().size()) {
        return false;
    }
    const LJson &bufferView = bufferViews[size_t(bufferViewIndex)];
    const int bufferIndex = bufferView["buffer"].toInt();
    if (bufferIndex < 0 || size_t(bufferIndex) >= doc.buffers.size()) {
        return false;
    }
    const int elementSize = componentSize(accessor["componentType"].toInt());
    const int count = typeComponentCount(accessor["type"].toString());
    const int elementCount = accessor["count"].toInt();
    if (elementSize <= 0 || count <= 0 || elementCount <= 0) {
        return false;
    }
    int byteStride = bufferView["byteStride"].toInt();
    if (byteStride <= 0) {
        byteStride = elementSize * count;
    }
    const size_t base = size_t(bufferView["byteOffset"].toInt()
                               + accessor["byteOffset"].toInt());
    const std::vector<uint8_t> &buffer = doc.buffers[size_t(bufferIndex)];
    out.assign(size_t(elementCount) * size_t(count), 0.0f);
    for (int i = 0; i < elementCount; ++i) {
        for (int c = 0; c < count; ++c) {
            const size_t offset = base + size_t(i) * size_t(byteStride)
                    + size_t(c) * size_t(elementSize);
            if (offset + size_t(elementSize) > buffer.size()) {
                return false;
            }
            out[size_t(i) * size_t(count) + size_t(c)] =
                    readComponent(buffer.data() + offset, accessor["componentType"].toInt());
        }
    }
    components = count;
    return true;
}

// WEIGHTS_0 可以是 normalized 整数，readAccessor 只返回原始数值，这里按 componentType 归一化。
void normalizeWeights(const Document &doc, int accessorIndex, std::vector<float> &weights)
{
    const LJson &accessors = doc.json["accessors"];
    if (!accessors.isArray() || accessorIndex < 0
            || size_t(accessorIndex) >= accessors.toArray().size()) {
        return;
    }
    const LJson &accessor = accessors[size_t(accessorIndex)];
    if (!accessor["normalized"].toBool()) {
        return;
    }
    float maximum = 1.0f;
    switch (accessor["componentType"].toInt()) {
    case 5120: maximum = 127.0f; break;   // BYTE
    case 5121: maximum = 255.0f; break;   // UNSIGNED_BYTE
    case 5122: maximum = 32767.0f; break; // SHORT
    case 5123: maximum = 65535.0f; break; // UNSIGNED_SHORT
    default: return;
    }
    for (float &weight : weights) {
        weight /= maximum;
    }
}

bool getBufferViewBytes(const Document &doc, int bufferViewIndex, std::vector<uint8_t> &out)
{
    const LJson &bufferViews = doc.json["bufferViews"];
    if (!bufferViews.isArray() || bufferViewIndex < 0
            || size_t(bufferViewIndex) >= bufferViews.toArray().size()) {
        return false;
    }
    const LJson &view = bufferViews[size_t(bufferViewIndex)];
    const int bufferIndex = view["buffer"].toInt();
    const size_t offset = size_t(view["byteOffset"].toInt());
    const size_t length = size_t(view["byteLength"].toInt());
    if (bufferIndex < 0 || size_t(bufferIndex) >= doc.buffers.size()) {
        return false;
    }
    const std::vector<uint8_t> &buffer = doc.buffers[size_t(bufferIndex)];
    if (offset + length > buffer.size()) {
        return false;
    }
    out.assign(buffer.begin() + offset, buffer.begin() + offset + length);
    return true;
}

std::shared_ptr<L3DTexture> loadTexture(const Document &doc, int textureIndex,
                                        std::string &outPath)
{
    outPath.clear();
    if (textureIndex < 0) {
        return nullptr;
    }
    const LJson &textures = doc.json["textures"];
    if (!textures.isArray() || size_t(textureIndex) >= textures.toArray().size()) {
        return nullptr;
    }
    const int imageIndex = textures[size_t(textureIndex)]["source"].toInt();
    const LJson &images = doc.json["images"];
    if (!images.isArray() || imageIndex < 0
            || size_t(imageIndex) >= images.toArray().size()) {
        return nullptr;
    }
    const LJson &image = images[size_t(imageIndex)];

    std::vector<uint8_t> data;
    if (image["uri"].isString()) {
        const std::string uri = image["uri"].toString();
        outPath = uri;
        if (!decodeDataUri(uri, data)) {
            data = readFileBytes(joinPath(doc.baseDir, uri));
        }
    } else if (image["bufferView"].isNumber()) {
        getBufferViewBytes(doc, image["bufferView"].toInt(), data);
        outPath = "embedded";
    }
    if (data.empty()) {
        return nullptr;
    }
    std::shared_ptr<LImage> decoded =
            LImageReader::loadFromMemory(data.data(), data.size());
    if (decoded == nullptr) {
        lWarn() << "[lk3d] glTF image decode failed" << outPath;
        return nullptr;
    }
    std::shared_ptr<L3DTexture> texture = makeInit<L3DTexture>();
    if (!texture->setFromImage(decoded)) {
        return nullptr;
    }
    texture->setSourcePath(outPath);
    return texture;
}

std::shared_ptr<L3DMaterial> loadMaterial(const Document &doc, int materialIndex,
                                          std::shared_ptr<L3DTexture> &outTexture)
{
    std::shared_ptr<L3DMaterial> material = makeInit<L3DMaterial>();
    if (materialIndex < 0) {
        return material;
    }
    const LJson &materials = doc.json["materials"];
    if (!materials.isArray() || size_t(materialIndex) >= materials.toArray().size()) {
        return material;
    }
    const LJson &source = materials[size_t(materialIndex)];
    const LJson &pbr = source["pbrMetallicRoughness"];
    if (pbr["baseColorFactor"].isArray()) {
        const LJson::array &factor = pbr["baseColorFactor"].toArray();
        if (factor.size() >= 4) {
            material->setTint(float(factor[0].toDouble()), float(factor[1].toDouble()),
                              float(factor[2].toDouble()), float(factor[3].toDouble()));
        }
    }
    if (pbr["baseColorTexture"].isObject()) {
        std::string path;
        outTexture = loadTexture(doc, pbr["baseColorTexture"]["index"].toInt(), path);
        if (outTexture != nullptr) {
            material->setTexture(outTexture);
        }
    }
    const std::string alphaMode = source["alphaMode"].toString();
    if (alphaMode == "BLEND" || alphaMode == "MASK") {
        material->setBlendMode(L3DMaterial::BlendMode::Alpha);
    }
    material->setCullMode(source["doubleSided"].toBool()
                          ? L3DMaterial::CullMode::None : L3DMaterial::CullMode::Back);
    return material;
}

std::shared_ptr<L3DMesh> loadPrimitive(const Document &doc, int meshIndex, int primitiveIndex)
{
    const LJson &meshes = doc.json["meshes"];
    if (!meshes.isArray() || meshIndex < 0
            || size_t(meshIndex) >= meshes.toArray().size()) {
        return nullptr;
    }
    const LJson &primitives = meshes[size_t(meshIndex)]["primitives"];
    if (!primitives.isArray() || primitiveIndex < 0
            || size_t(primitiveIndex) >= primitives.toArray().size()) {
        return nullptr;
    }
    const LJson &primitive = primitives[size_t(primitiveIndex)];
    const LJson &attributes = primitive["attributes"];

    std::vector<float> positions;
    std::vector<float> normals;
    std::vector<float> uvs;
    std::vector<float> joints;
    std::vector<float> weights;
    std::vector<float> rawIndices;
    int positionComponents = 3;
    int normalComponents = 3;
    int uvComponents = 2;
    int jointComponents = 4;
    int weightComponents = 4;
    int indexComponents = 1;
    if (!readAccessor(doc, attributes["POSITION"].toInt(), positions, positionComponents)
            || positionComponents < 3) {
        return nullptr;
    }
    if (attributes["NORMAL"].isNumber()) {
        readAccessor(doc, attributes["NORMAL"].toInt(), normals, normalComponents);
    }
    if (attributes["TEXCOORD_0"].isNumber()) {
        readAccessor(doc, attributes["TEXCOORD_0"].toInt(), uvs, uvComponents);
    }
    if (attributes["JOINTS_0"].isNumber()) {
        readAccessor(doc, attributes["JOINTS_0"].toInt(), joints, jointComponents);
    }
    if (attributes["WEIGHTS_0"].isNumber()) {
        const int weightsAccessor = attributes["WEIGHTS_0"].toInt();
        readAccessor(doc, weightsAccessor, weights, weightComponents);
        normalizeWeights(doc, weightsAccessor, weights);
    }
    if (primitive["indices"].isNumber()) {
        readAccessor(doc, primitive["indices"].toInt(), rawIndices, indexComponents);
    }

    std::shared_ptr<L3DMesh> mesh = makeInit<L3DMesh>();
    std::vector<L3DMesh::Vertex> vertices;
    const size_t vertexCount = positions.size() / size_t(positionComponents);
    vertices.reserve(vertexCount);
    for (size_t i = 0; i < vertexCount; ++i) {
        L3DMesh::Vertex vertex{};
        vertex.px = positions[i * size_t(positionComponents)];
        vertex.py = positions[i * size_t(positionComponents) + 1];
        vertex.pz = positions[i * size_t(positionComponents) + 2];
        vertex.pw = 1.0f;
        vertex.r = vertex.g = vertex.b = vertex.a = 1.0f;
        vertex.jointIndices[0] = vertex.jointIndices[1] =
                vertex.jointIndices[2] = vertex.jointIndices[3] = 0;
        vertex.jointWeights[0] = 1.0f;
        vertex.jointWeights[1] = vertex.jointWeights[2] =
                vertex.jointWeights[3] = 0.0f;
        if (uvs.size() >= (i + 1) * size_t(uvComponents)) {
            vertex.u = uvs[i * size_t(uvComponents)];
            vertex.v = uvs[i * size_t(uvComponents) + 1];
        }
        if (normals.size() >= (i + 1) * 3) {
            vertex.nx = normals[i * 3];
            vertex.ny = normals[i * 3 + 1];
            vertex.nz = normals[i * 3 + 2];
        } else {
            vertex.nz = 1.0f;
        }
        if (!joints.empty()) {
            const size_t jointBase = i * size_t(jointComponents);
            for (int c = 0; c < 4 && c < jointComponents; ++c) {
                if (jointBase + size_t(c) < joints.size()) {
                    const float raw = joints[jointBase + size_t(c)];
                    vertex.jointIndices[c] = uint16_t(std::max(0.0f, raw));
                }
            }
            if (!weights.empty()) {
                const size_t weightBase = i * size_t(weightComponents);
                float total = 0.0f;
                for (int c = 0; c < 4; ++c) {
                    vertex.jointWeights[c] = 0.0f;
                }
                for (int c = 0; c < 4 && c < weightComponents; ++c) {
                    if (weightBase + size_t(c) < weights.size()) {
                        vertex.jointWeights[c] = std::max(0.0f,
                                                          weights[weightBase + size_t(c)]);
                        total += vertex.jointWeights[c];
                    }
                }
                if (total > 1e-6f) {
                    for (int c = 0; c < 4; ++c) {
                        vertex.jointWeights[c] /= total;
                    }
                } else {
                    vertex.jointWeights[0] = 1.0f;
                }
            }
        }
        vertices.push_back(vertex);
    }

    std::vector<uint16_t> indices;
    if (!rawIndices.empty()) {
        indices.reserve(rawIndices.size());
        for (float value : rawIndices) {
            indices.push_back(uint16_t(value));
        }
    } else {
        for (size_t i = 0; i < vertexCount; ++i) {
            indices.push_back(uint16_t(i));
        }
    }
    mesh->setVertices(vertices);
    mesh->setIndices(indices);
    return mesh;
}

LVector3D quaternionToEuler(float x, float y, float z, float w)
{
    const float sinRollCosPitch = 2.0f * (w * x + y * z);
    const float cosRollCosPitch = 1.0f - 2.0f * (x * x + y * y);
    const float roll = std::atan2(sinRollCosPitch, cosRollCosPitch);
    const float sinPitch = 2.0f * (w * y - z * x);
    const float pitch = std::fabs(sinPitch) >= 1.0f
            ? std::copysign(kPi * 0.5f, sinPitch) : std::asin(sinPitch);
    const float sinYawCosPitch = 2.0f * (w * z + x * y);
    const float cosYawCosPitch = 1.0f - 2.0f * (y * y + z * z);
    const float yaw = std::atan2(sinYawCosPitch, cosYawCosPitch);
    const float degrees = 180.0f / kPi;
    return LVector3D(roll * degrees, pitch * degrees, yaw * degrees);
}

void applyNodeMatrix(const LJson &node, const std::shared_ptr<L3DTransform> &transform)
{
    if (!node["matrix"].isArray()) {
        return;
    }
    const LJson::array &values = node["matrix"].toArray();
    if (values.size() < 16) {
        return;
    }
    float raw[16];
    for (int i = 0; i < 16; ++i) {
        raw[i] = float(values[size_t(i)].toDouble());
    }
    // glTF MAT4 为列主序；该构造函数按列主序解释 raw。
    const LMatrix4x4 matrix(raw, 4, 4);
    const LVector4D translation = matrix.column(3);
    transform->setPosition(LVector3D(translation.x(), translation.y(), translation.z()));

    float scaleValues[3];
    for (int c = 0; c < 3; ++c) {
        const LVector4D column = matrix.column(c);
        scaleValues[c] = std::sqrt(column.x() * column.x()
                                   + column.y() * column.y()
                                   + column.z() * column.z());
        if (scaleValues[c] < 1e-6f) {
            scaleValues[c] = 1.0f;
        }
    }
    transform->setScale(LVector3D(scaleValues[0], scaleValues[1], scaleValues[2]));

    LMatrix3x3 rotation;
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            rotation(row, col) = matrix(row, col) / scaleValues[col];
        }
    }
    const LVector3D euler = LQuaternion::fromRotationMatrix(rotation).toEulerAngles();
    const float degrees = 180.0f / kPi;
    transform->setRotation(LVector3D(euler.x() * degrees,
                                     euler.y() * degrees,
                                     euler.z() * degrees));
}

std::shared_ptr<L3DEntity> buildNode(const Document &doc, int nodeIndex,
                                     NodeMap &nodeMap, std::unordered_set<int> &building)
{
    if (nodeIndex < 0) {
        return nullptr;
    }
    auto existing = nodeMap.find(nodeIndex);
    if (existing != nodeMap.end()) {
        return existing->second.entity;
    }
    if (building.find(nodeIndex) != building.end()) {
        return nullptr;
    }
    const LJson &nodes = doc.json["nodes"];
    if (!nodes.isArray() || size_t(nodeIndex) >= nodes.toArray().size()) {
        return nullptr;
    }
    building.insert(nodeIndex);

    const LJson &node = nodes[size_t(nodeIndex)];
    std::shared_ptr<L3DEntity> entity = makeInit<L3DEntity>();
    if (node["name"].isString()) {
        entity->setName(node["name"].toString());
    }

    NodeRecord record;
    record.entity = entity;
    nodeMap[nodeIndex] = record;
    NodeRecord &recordRef = nodeMap[nodeIndex];

    std::shared_ptr<L3DTransform> transform = makeInit<L3DTransform>();
    if (node["translation"].isArray()) {
        const LJson::array &a = node["translation"].toArray();
        if (a.size() >= 3) {
            transform->setPosition(LVector3D(float(a[0].toDouble()),
                                             float(a[1].toDouble()),
                                             float(a[2].toDouble())));
        }
    }
    if (node["rotation"].isArray()) {
        const LJson::array &a = node["rotation"].toArray();
        if (a.size() >= 4) {
            transform->setRotation(quaternionToEuler(float(a[0].toDouble()),
                                                     float(a[1].toDouble()),
                                                     float(a[2].toDouble()),
                                                     float(a[3].toDouble())));
        }
    }
    if (node["scale"].isArray()) {
        const LJson::array &a = node["scale"].toArray();
        if (a.size() >= 3) {
            transform->setScale(LVector3D(float(a[0].toDouble()),
                                          float(a[1].toDouble()),
                                          float(a[2].toDouble())));
        }
    }
    applyNodeMatrix(node, transform);
    entity->addComponent(transform);

    if (node["mesh"].isNumber()) {
        const int meshIndex = node["mesh"].toInt();
        const LJson &meshes = doc.json["meshes"];
        if (meshes.isArray() && meshIndex >= 0
                && size_t(meshIndex) < meshes.toArray().size()) {
            const LJson &primitives = meshes[size_t(meshIndex)]["primitives"];
            if (primitives.isArray()) {
                for (size_t i = 0; i < primitives.toArray().size(); ++i) {
                    const LJson &primitive = primitives[i];
                    std::shared_ptr<L3DEntity> primitiveEntity = makeInit<L3DEntity>();
                    std::shared_ptr<L3DMesh> mesh = loadPrimitive(doc, meshIndex, int(i));
                    if (mesh != nullptr) {
                        primitiveEntity->addComponent(mesh);
                    }
                    std::shared_ptr<L3DTexture> texture;
                    const int materialIndex = primitive["material"].isNumber()
                            ? primitive["material"].toInt() : -1;
                    std::shared_ptr<L3DMaterial> material =
                            loadMaterial(doc, materialIndex, texture);
                    primitiveEntity->addComponent(material);
                    if (texture != nullptr) {
                        primitiveEntity->addComponent(texture);
                    }
                    entity->pushChild(primitiveEntity);
                    recordRef.primitives.push_back(primitiveEntity);
                }
            }
        }
    }

    if (node["children"].isArray()) {
        for (const LJson &child : node["children"].toArray()) {
            std::shared_ptr<L3DEntity> childEntity =
                    buildNode(doc, child.toInt(), nodeMap, building);
            if (childEntity != nullptr && childEntity->parent() == nullptr) {
                entity->pushChild(childEntity);
            }
        }
    }

    building.erase(nodeIndex);
    return entity;
}

struct JointRef {
    int skeletonIndex{-1};
    int jointIndex{-1};
};

// 解析 skins：创建骨架组件、关节索引，并把 skin matrix 引用挂到带蒙皮数据的 primitive 上。
void attachSkins(const Document &doc, NodeMap &nodeMap,
                 const std::shared_ptr<L3DEntity> &root,
                 std::vector<std::shared_ptr<L3DSkeleton> > &skeletons,
                 std::unordered_map<int, JointRef> &jointByNode)
{
    const LJson &nodes = doc.json["nodes"];
    const LJson &skins = doc.json["skins"];
    if (!skins.isArray()) {
        return;
    }

    for (size_t s = 0; s < skins.toArray().size(); ++s) {
        const LJson &skin = skins[size_t(s)];
        const LJson &jointNodes = skin["joints"];
        std::vector<std::shared_ptr<L3DEntity> > joints;
        if (jointNodes.isArray()) {
            joints.reserve(jointNodes.toArray().size());
        }
        std::vector<LMatrix4x4> inverseBindMatrices(joints.size());
        if (jointNodes.isArray()) {
            for (size_t j = 0; j < jointNodes.toArray().size(); ++j) {
                const int nodeIndex = jointNodes[size_t(j)].toInt();
                auto it = nodeMap.find(nodeIndex);
                if (it == nodeMap.end() || it->second.entity == nullptr) {
                    joints.push_back(nullptr);
                    continue;
                }
                std::shared_ptr<L3DEntity> jointEntity = it->second.entity;
                std::shared_ptr<L3DJoint> joint = jointEntity->component<L3DJoint>();
                if (joint == nullptr) {
                    joint = makeInit<L3DJoint>();
                    jointEntity->addComponent(joint);
                }
                joint->setIndex(int(j));
                std::shared_ptr<L3DTransform> jointTransform =
                        jointEntity->component<L3DTransform>();
                if (jointTransform != nullptr) {
                    joint->setBindPose(
                            jointTransform->position(),
                            LQuaternion::fromEulerAngles(jointTransform->rotation()),
                            jointTransform->scale3D());
                }
                joints.push_back(jointEntity);
                jointByNode[nodeIndex] = JointRef{int(s), int(j)};

                // 关节若不在场景层级中，需要挂到根实体，否则 worldMatrix 不会累乘。
                if (jointEntity->parent() == nullptr) {
                    root->pushChild(jointEntity);
                }
            }
        }

        inverseBindMatrices.resize(joints.size());
        if (skin["inverseBindMatrices"].isNumber()) {
            std::vector<float> raw;
            int components = 0;
            if (readAccessor(doc, skin["inverseBindMatrices"].toInt(), raw, components)
                    && components == 16) {
                for (size_t i = 0; i < joints.size(); ++i) {
                    const size_t offset = i * 16;
                    if (offset + 16 <= raw.size()) {
                        inverseBindMatrices[i] = LMatrix4x4(raw.data() + offset, 4, 4);
                    }
                }
            }
        }

        std::shared_ptr<L3DSkeleton> skeleton = makeInit<L3DSkeleton>();
        skeleton->setJoints(joints);
        skeleton->setInverseBindMatrices(inverseBindMatrices);
        skeletons.push_back(skeleton);
    }

    for (auto &entry : nodeMap) {
        const LJson &node = nodes[size_t(entry.first)];
        if (!node["skin"].isNumber()) {
            continue;
        }
        const int skinIndex = node["skin"].toInt();
        if (skinIndex < 0 || size_t(skinIndex) >= skeletons.size()) {
            continue;
        }
        for (const std::shared_ptr<L3DEntity> &primitive : entry.second.primitives) {
            if (primitive == nullptr) {
                continue;
            }
            std::shared_ptr<L3DSkin> skinComponent = makeInit<L3DSkin>();
            skinComponent->setSkeleton(skeletons[size_t(skinIndex)]);
            primitive->addComponent(skinComponent);
        }
    }
}

// 解析 animations：把每个动画通道转换为关节索引 + 关键帧曲线，并挂上播放器。
void attachAnimations(const Document &doc,
                      const std::vector<std::shared_ptr<L3DSkeleton> > &skeletons,
                      const std::unordered_map<int, JointRef> &jointByNode,
                      const std::shared_ptr<L3DEntity> &root)
{
    const LJson &animations = doc.json["animations"];
    if (!animations.isArray()) {
        return;
    }

    for (size_t animationIndex = 0; animationIndex < animations.toArray().size();
         ++animationIndex) {
        const LJson &animation = animations[animationIndex];
        const LJson &channels = animation["channels"];
        const LJson &samplers = animation["samplers"];
        if (!channels.isArray() || !samplers.isArray()) {
            continue;
        }

        std::vector<L3DAnimationClip::Channel> clipChannels;
        int clipSkeletonIndex = -1;
        float duration = 0.0f;

        for (const LJson &channelJson : channels.toArray()) {
            const int samplerIndex = channelJson["sampler"].toInt();
            const int targetNode = channelJson["target"]["node"].toInt();
            auto jointIt = jointByNode.find(targetNode);
            if (samplerIndex < 0 || size_t(samplerIndex) >= samplers.toArray().size()
                    || jointIt == jointByNode.end()) {
                continue;
            }
            const JointRef &jointRef = jointIt->second;
            if (clipSkeletonIndex < 0) {
                clipSkeletonIndex = jointRef.skeletonIndex;
            }
            if (jointRef.skeletonIndex != clipSkeletonIndex) {
                continue;
            }

            const LJson &sampler = samplers[size_t(samplerIndex)];
            std::vector<float> times;
            std::vector<float> output;
            int timeComponents = 0;
            int outputComponents = 0;
            if (!readAccessor(doc, sampler["input"].toInt(), times, timeComponents)
                    || !readAccessor(doc, sampler["output"].toInt(), output, outputComponents)) {
                continue;
            }
            if (times.empty() || outputComponents < 3) {
                continue;
            }

            const std::string path = channelJson["target"]["path"].toString();
            const std::string interpolation = sampler["interpolation"].toString();
            L3DAnimationClip::Channel channel;
            channel.jointIndex = jointRef.jointIndex;
            channel.path = path;
            channel.interpolation = interpolation == "STEP"
                    ? L3DAnimationClip::Interpolation::Step
                    : L3DAnimationClip::Interpolation::Linear;
            channel.keys.reserve(times.size());

            const int valueComponents = path == "rotation" ? 4 : 3;
            for (size_t i = 0; i < times.size(); ++i) {
                // CUBICSPLINE 每个关键帧有 in/value/out 三段，取中间的 value。
                const size_t keyIndex = interpolation == "CUBICSPLINE"
                        ? i * 3 + 1 : i;
                const size_t base = keyIndex * size_t(outputComponents);
                if (base + size_t(valueComponents) > output.size()) {
                    break;
                }
                L3DAnimationClip::Keyframe key;
                key.time = times[i];
                key.value = LVector4D(output[base], output[base + 1], output[base + 2],
                                      valueComponents >= 4 ? output[base + 3] : 0.0f);
                channel.keys.push_back(key);
                duration = std::max(duration, key.time);
            }
            if (!channel.keys.empty()) {
                clipChannels.push_back(channel);
            }
        }

        if (clipChannels.empty() || clipSkeletonIndex < 0
                || size_t(clipSkeletonIndex) >= skeletons.size()) {
            continue;
        }
        std::shared_ptr<L3DAnimationClip> clip = makeInit<L3DAnimationClip>();
        clip->setChannels(clipChannels);
        clip->setDuration(duration);

        std::shared_ptr<L3DAnimator> animator = makeInit<L3DAnimator>();
        animator->setClip(clip);
        animator->setSkeleton(skeletons[size_t(clipSkeletonIndex)]);
        animator->setLooping(true);
        animator->setPlaying(animationIndex == 0);
        root->addComponent(animator);
    }
}

} // namespace

L3DGlTFLoader::Result L3DGlTFLoader::loadFromMemory(
        const std::string &jsonText, const std::string &baseDir,
        const std::vector<uint8_t> &embeddedBuffer)
{
    Result result;
    std::string error;
    LJson json = LJson::parse(jsonText, error);
    if (!json.isObject()) {
        result.error = error.empty() ? "glTF root is not an object" : error;
        return result;
    }

    Document doc;
    doc.json = json;
    doc.baseDir = baseDir;

    const LJson &buffers = json["buffers"];
    if (buffers.isArray()) {
        for (size_t i = 0; i < buffers.toArray().size(); ++i) {
            const LJson &buffer = buffers[i];
            std::vector<uint8_t> data;
            if (buffer["uri"].isString()) {
                const std::string uri = buffer["uri"].toString();
                if (!decodeDataUri(uri, data)) {
                    data = readFileBytes(joinPath(baseDir, uri));
                }
            } else if (i == 0 && !embeddedBuffer.empty()) {
                data = embeddedBuffer;
            }
            doc.buffers.push_back(data);
        }
    }

    std::shared_ptr<L3DEntity> root = makeInit<L3DEntity>();
    root->setName("glTF Scene");

    NodeMap nodeMap;
    std::unordered_set<int> building;
    auto attachSceneNode = [&](int nodeIndex) {
        std::shared_ptr<L3DEntity> node = buildNode(doc, nodeIndex, nodeMap, building);
        if (node != nullptr && node->parent() == nullptr) {
            root->pushChild(node);
        }
    };

    const int sceneIndex = json["scene"].isNumber() ? json["scene"].toInt() : 0;
    const LJson &scenes = json["scenes"];
    bool built = false;
    if (scenes.isArray() && sceneIndex >= 0
            && size_t(sceneIndex) < scenes.toArray().size()) {
        const LJson &nodes = scenes[size_t(sceneIndex)]["nodes"];
        if (nodes.isArray()) {
            for (const LJson &nodeIndex : nodes.toArray()) {
                attachSceneNode(nodeIndex.toInt());
            }
            built = true;
        }
    }
    if (!built) {
        const LJson &nodes = json["nodes"];
        if (nodes.isArray()) {
            for (size_t i = 0; i < nodes.toArray().size(); ++i) {
                attachSceneNode(int(i));
            }
        }
    }

    // 关节节点可能不在 scene 层级中，这里补齐所有节点再建立骨架关系。
    const LJson &allNodes = json["nodes"];
    if (allNodes.isArray()) {
        for (size_t i = 0; i < allNodes.toArray().size(); ++i) {
            buildNode(doc, int(i), nodeMap, building);
        }
    }

    std::vector<std::shared_ptr<L3DSkeleton> > skeletons;
    std::unordered_map<int, JointRef> jointByNode;
    attachSkins(doc, nodeMap, root, skeletons, jointByNode);
    attachAnimations(doc, skeletons, jointByNode, root);

    result.root = root;
    return result;
}

L3DGlTFLoader::Result L3DGlTFLoader::loadFromFile(const std::string &path)
{
    Result result;
    const std::vector<uint8_t> bytes = readFileBytes(path);
    if (bytes.size() < 20) {
        result.error = "glTF file too small";
        return result;
    }

    std::string baseDir;
    const size_t separator = path.find_last_of("/\\");
    if (separator != std::string::npos) {
        baseDir = path.substr(0, separator);
    }

    if (readU32(bytes.data()) == 0x46546c67u) { // 'glTF'
        std::string jsonText;
        std::vector<uint8_t> binaryChunk;
        size_t offset = 12;
        while (offset + 8 <= bytes.size()) {
            const uint32_t length = readU32(bytes.data() + offset);
            const uint32_t type = readU32(bytes.data() + offset + 4);
            if (offset + 8 + length > bytes.size()) {
                break;
            }
            const uint8_t *chunk = bytes.data() + offset + 8;
            if (type == 0x4e4f534au) { // 'JSON'
                jsonText.assign(reinterpret_cast<const char *>(chunk), length);
            } else if (type == 0x004e4942u) { // 'BIN\0'
                binaryChunk.assign(chunk, chunk + length);
            }
            offset += 8 + size_t(length);
        }
        if (jsonText.empty()) {
            result.error = "glb missing JSON chunk";
            return result;
        }
        return loadFromMemory(jsonText, baseDir, binaryChunk);
    }

    const std::string jsonText(reinterpret_cast<const char *>(bytes.data()), bytes.size());
    return loadFromMemory(jsonText, baseDir);
}

LK_NAMESPACE_END
