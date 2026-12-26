#ifndef LPLATFORMBACKINGSTORE_H
#define LPLATFORMBACKINGSTORE_H

#include "lkgui/lwindow.h"

LK_NAMESPACE_BEGIN
class LRhiTexture;
struct LRhiBackingStoreInfo
{
    std::weak_ptr<LObject> source; // may be null
    std::weak_ptr<LRhiTexture> texture;
    std::weak_ptr<LRhiTexture> textureExtra;
    LRect<int> rect;
    LRect<int> clipRect;
    LFlags<LRhiBackingStoreFlag> flags;
};


class LKGUIDEF LRhiBackingStoreInfoList
{
public:
    LRhiBackingStoreInfoList(){
    }

    void appendTexture(std::shared_ptr<LObject> source,
                       std::shared_ptr<LRhiTexture> texture,
                       const LRect<int> &geometry,
                       const LRect<int> &clipRect = LRect<int>(),
                        LFlags<LRhiBackingStoreFlag> flags = { });

    void appendTexture(std::shared_ptr<LObject> source,
                       std::shared_ptr<LRhiTexture> textureLeft,
                       std::shared_ptr<LRhiTexture> textureRight,
                       const LRect<int> &geometry,
                       const LRect<int> &clipRect = LRect<int>(),
                       LFlags<LRhiBackingStoreFlag> flags = { });

    inline int count() const{
        return infos.size();
    }

    std::list<LRhiBackingStoreInfo> infos;
};


struct LKGUIDEF LPlatformBackingStoreRhiConfig
{
public:

    LPlatformBackingStoreRhiConfig()
        : m_enable(false)
    { }

    LPlatformBackingStoreRhiConfig(LRhiApi api)
        : m_enable(true),
        m_api(api)
    { }

    bool m_enable = false;
    bool m_debugLayer = false;
    LRhiApi m_api = LRhiApi::Null;
    friend bool operator==(const LPlatformBackingStoreRhiConfig &a, const LPlatformBackingStoreRhiConfig &b);
    static LSurface::SurfaceType surfaceType(LRhiApi api);
    inline LSurface::SurfaceType surfaceType(){
        return surfaceType(m_api);
    }

};

inline bool operator==(const LPlatformBackingStoreRhiConfig &a, const LPlatformBackingStoreRhiConfig &b)
{
    return a.m_enable == b.m_enable
           && a.m_api == b.m_api
           && a.m_debugLayer == b.m_debugLayer;
}

inline bool operator!=(const LPlatformBackingStoreRhiConfig &a, const LPlatformBackingStoreRhiConfig &b)
{
    return !(a == b);
}

enum LPlatformTextureFlag {
    TextureSwizzle = 0x01,
    TextureFlip = 0x02,
    TexturePremultiplied = 0x04
};

L_EN_FLAGS(LPlatformTextureFlag)


class LBackingStore;
class LRhi;
struct LSurfaceSupport;
class LKGUIDEF LPlatformBackingStore : public LIVar
{
public:
    enum FlushResult {
        FlushSuccess,
        FlushFailed,
        FlushFailedDueToLostDevice
    };

    using  TextureFlags = LFlags<LPlatformTextureFlag>;

    LPlatformBackingStore();
    inline std::shared_ptr<LBackingStore> backingStore(){
        return m_backingStore.lock();
    }
    inline void setBackingStore(std::shared_ptr<LBackingStore>  store){
        m_backingStore = store;
    }

    virtual void resize(const LSize<int> &size, const std::shared_ptr<LRegion> staticContents) = 0;
    virtual void flush(std::shared_ptr<LWindow> window,
                       const std::shared_ptr<LRegion> region,
                       const LPoint<int> &offset) = 0;

    virtual FlushResult rhiFlush(std::shared_ptr<LWindow> window,
                                 double sourceDevicePixelRatio,
                                 const std::shared_ptr<LRegion> region,
                                 const LPoint<int> &offset,
                                 const std::shared_ptr<LRhiBackingStoreInfoList> textures,
                                 bool translucentBackground,
                                 double sourceTransformFactor = 0);

    virtual std::shared_ptr<LPaintDevice> paintDevice() = 0;
    virtual void beginPaint(const std::shared_ptr<LRegion> );
    virtual void endPaint();

    std::shared_ptr<LWindow> window() const;
    bool createRhi( std::shared_ptr<LWindow> window, LPlatformBackingStoreRhiConfig config);
    std::shared_ptr<LRhi> rhi(std::shared_ptr<LWindow> window) const;

    virtual bool scroll(const std::shared_ptr<LRegion> area, int dx, int dy);
    virtual std::shared_ptr<LImage> toImage() const;
    bool graphicsDeviceReportedLost(std::shared_ptr<LWindow> window);

protected:
    std::weak_ptr<LBackingStore> m_backingStore;
    std::map<LSurface::SurfaceType, std::shared_ptr<LSurfaceSupport>> m_surfaceSupport;
};

LK_NAMESPACE_END

#endif // LPLATFORMBACKINGSTORE_H
