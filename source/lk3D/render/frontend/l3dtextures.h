#ifndef L3DTEXTURES_H
#define L3DTEXTURES_H

#include "lk3D/core/l3dnode.h"
#include <cstdint>
#include <string>
#include <vector>

LK_NAMESPACE_BEGIN

class LImage;

// 纹理组件：CPU 端 RGBA8 像素数据，供材质引用。
// 对应 Qt3D 的 QTexture 的简化形态；RHI 资源由渲染线程按 id 缓存。
class LK3DDEF L3DTexture : public L3DComponent
{
public:
    L3DTexture();

    bool loadFromFile(const std::string &path);
    bool setFromImage(const std::shared_ptr<LImage> &image);
    void setPixels(const std::vector<uint8_t> &rgba, int width, int height);

    const std::vector<uint8_t> &pixels() const { return m_pixels; }
    int width() const { return m_width; }
    int height() const { return m_height; }
    bool isValid() const { return m_width > 0 && m_height > 0 && !m_pixels.empty(); }

    const std::string &sourcePath() const { return m_sourcePath; }
    void setSourcePath(const std::string &path) { m_sourcePath = path; }

    // 每次像素变化递增，后端据此只上传变化的纹理。
    uint64_t version() const { return m_version; }

private:
    std::vector<uint8_t> m_pixels;
    int m_width{0};
    int m_height{0};
    std::string m_sourcePath;
    uint64_t m_version{0};
};

LK_NAMESPACE_END
#endif
