#include "lk3D/render/frontend/l3dtextures.h"
#include "lkgui/image/limage.h"
#include "lkgui/image/limagereader.h"
#include "lkcore/ldebug.h"

LK_NAMESPACE_BEGIN

L3DTexture::L3DTexture()
    : L3DComponent(NodeType::Component)
{
}

bool L3DTexture::loadFromFile(const std::string &path)
{
    std::shared_ptr<LImage> image = LImageReader::loadFromFile(path);
    if (image == nullptr) {
        lWarn() << "[lk3d] failed to load texture" << path;
        return false;
    }
    if (!setFromImage(image)) {
        return false;
    }
    m_sourcePath = path;
    return true;
}

bool L3DTexture::setFromImage(const std::shared_ptr<LImage> &image)
{
    if (image == nullptr || image->width() <= 0 || image->height() <= 0) {
        return false;
    }
    // ABGR32 按字节顺序即 R,G,B,A，可直接作为 RGBA8 上传。
    std::shared_ptr<LImage> rgba = image->format() == LImage::Format::ABGR32
            ? image : image->convertToFormat(LImage::Format::ABGR32);
    if (rgba == nullptr) {
        return false;
    }
    const int byteCount = rgba->width() * rgba->height() * 4;
    const uint8_t *bits = rgba->bits();
    if (bits == nullptr) {
        return false;
    }
    m_pixels.assign(bits, bits + byteCount);
    m_width = rgba->width();
    m_height = rgba->height();
    ++m_version;
    markDirty("pixels");
    return true;
}

void L3DTexture::setPixels(const std::vector<uint8_t> &rgba, int width, int height)
{
    if (width <= 0 || height <= 0 || rgba.size() < size_t(width) * size_t(height) * 4) {
        return;
    }
    m_pixels.assign(rgba.begin(), rgba.begin() + size_t(width) * size_t(height) * 4);
    m_width = width;
    m_height = height;
    ++m_version;
    markDirty("pixels");
}

LK_NAMESPACE_END
