#include "lplatformbackingstore.h"
#include "lbackingstore.h"
#include "lbackingstorerhicompositor.h"
#include "lbackingstorerhisupport.h"

LK_NAMESPACE_BEGIN

struct LSurfaceSupport {
    LBackingStoreRhiSupport rhiSupport;
    LBackingStoreRhiCompositor compositor;
};

void LRhiBackingStoreInfoList::appendTexture(std::shared_ptr<LObject> source, std::shared_ptr<LRhiTexture> texture, const LRect<int> &geometry, const LRect<int> &clipRect, LFlags<LRhiBackingStoreFlag> flags)
{
    LRhiBackingStoreInfo bi;
    bi.source = source;
    bi.texture = texture;
    bi.rect = geometry;
    bi.clipRect = clipRect;
    bi.flags = flags;
    infos.push_back(bi);
}

void LRhiBackingStoreInfoList::appendTexture(std::shared_ptr<LObject> source, std::shared_ptr<LRhiTexture> textureLeft, std::shared_ptr<LRhiTexture> textureRight, const LRect<int> &geometry, const LRect<int> &clipRect, LFlags<LRhiBackingStoreFlag> flags)
{

    LRhiBackingStoreInfo bi;
    bi.source = source;
    bi.texture = textureLeft;
    bi.textureExtra = textureRight;
    bi.rect = geometry;
    bi.clipRect = clipRect;
    bi.flags = flags;
    infos.push_back(bi);
}

LPlatformBackingStore::LPlatformBackingStore()
{

}

LPlatformBackingStore::FlushResult LPlatformBackingStore::rhiFlush(std::shared_ptr<LWindow> window,
                                                                   double sourceDevicePixelRatio,
                                                                   const std::shared_ptr<LRegion> region,
                                                                   const LPoint<int> &offset,
                                                                   const std::shared_ptr<LRhiBackingStoreInfoList> textures,
                                                                   bool translucentBackground,
                                                                   double sourceTransformFactor)
{
    std::shared_ptr<LSurfaceSupport> support;
    auto iter = m_surfaceSupport.find(window->surfaceType());
    if(iter != m_surfaceSupport.end()){
        support = iter->second;
        std::shared_ptr<LPlatformBackingStore> store = getPtrT<LPlatformBackingStore>();
        return support->compositor.flush(store,
                                       support->rhiSupport.m_rhi,
                                       support->rhiSupport.swapChainForWindow(window),
                                       window, sourceDevicePixelRatio, region, offset, textures,
                                       translucentBackground, sourceTransformFactor);
    }
    return FlushFailed;
}

void LPlatformBackingStore::beginPaint(const std::shared_ptr<LRegion>)
{

}

void LPlatformBackingStore::endPaint()
{

}

std::shared_ptr<LWindow> LPlatformBackingStore::window() const
{
    std::shared_ptr<LBackingStore> s = m_backingStore.lock();
    if(s != nullptr){
        return s->window();
    }
    return nullptr;
}

bool LPlatformBackingStore::createRhi(std::shared_ptr<LWindow> window, LPlatformBackingStoreRhiConfig config)
{
    if (!config.m_enable){
        return false;
    }

    std::shared_ptr<LSurfaceSupport> support;
    auto iter = m_surfaceSupport.find(window->surfaceType());
    if(iter == m_surfaceSupport.end()){
        support =  std::make_shared<LSurfaceSupport>();
        m_surfaceSupport[window->surfaceType()] = support;
    }else{
        support = iter->second;
    }

    if (support->rhiSupport.m_rhi == nullptr) {
        support->rhiSupport.m_config = config;
        support->rhiSupport.m_format = window->format();
        support->rhiSupport.create();
    }else{
        lDebug() << "Window already has RHI support with backend" << support->rhiSupport.m_rhi->backendName();
    }
    return support->rhiSupport.m_rhi != nullptr;
}

std::shared_ptr<LRhi> LPlatformBackingStore::rhi(std::shared_ptr<LWindow> window) const
{
    auto iter = m_surfaceSupport.find(window->surfaceType());
    if(iter != m_surfaceSupport.end()){
        return iter->second->rhiSupport.m_rhi;
    }
    return nullptr;
}

bool LPlatformBackingStore::scroll(const std::shared_ptr<LRegion> area, int dx, int dy)
{
    return false;
}

std::shared_ptr<LImage> LPlatformBackingStore::toImage() const
{
    return nullptr;
}

bool LPlatformBackingStore::graphicsDeviceReportedLost(std::shared_ptr<LWindow> window)
{
    std::shared_ptr<LSurfaceSupport> support;
    auto iter = m_surfaceSupport.find(window->surfaceType());
    if(iter == m_surfaceSupport.end()){
        support =  std::make_shared<LSurfaceSupport>();
        m_surfaceSupport[window->surfaceType()] = support;
    }else{
        support = iter->second;
        if(support->rhiSupport.m_rhi == nullptr){
            return false;
        }
    }
    support->compositor.reset();
    support->rhiSupport.reset();
    if(support->rhiSupport.create()){
        return true;
    }else{
        lWarn() << "Rhi backingstore: failed to reinitialize after losing the device";
    }
    return false;
}



LK_NAMESPACE_END
