#ifndef L3DGLTFLOADER_H
#define L3DGLTFLOADER_H

#include "lk3D/core/l3dnode.h"
#include <cstdint>
#include <string>
#include <vector>

LK_NAMESPACE_BEGIN

// glTF 2.0 加载器（.gltf JSON 与 .glb 二进制容器）。
// 把 glTF 场景转换为 Looki 前端实体树：node -> L3DEntity，
// primitive -> L3DMesh + L3DMaterial，image -> L3DTexture。
class LK3DDEF L3DGlTFLoader
{
public:
    struct Result {
        std::shared_ptr<L3DEntity> root;
        std::string error;
        bool success() const { return root != nullptr && error.empty(); }
    };

    static Result loadFromFile(const std::string &path);

    // jsonText 为 .gltf 文本内容，或 .glb 中的 JSON chunk。
    // baseDir 用于解析相对路径的 buffer / image URI。
    // embeddedBuffer 为 .glb 的 BIN chunk，作为无 URI 的 buffer 0。
    static Result loadFromMemory(const std::string &jsonText,
                                 const std::string &baseDir = std::string(),
                                 const std::vector<uint8_t> &embeddedBuffer
                                         = std::vector<uint8_t>());
};

LK_NAMESPACE_END
#endif
