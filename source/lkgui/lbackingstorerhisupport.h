#ifndef LBACKINGSTORERHISUPPORT_H
#define LBACKINGSTORERHISUPPORT_H

#include "lkgui/lwindow.h"
#include "lkgui/rhi/lrhi.h"
#include "lkgui/lplatformbackingstore.h"

LK_NAMESPACE_BEGIN

class LBackingStoreRhiSupport
{
public:
    LBackingStoreRhiSupport();
    void reset();
    bool create(LRhi::Flags flags = LRhi::Flags());

    std::shared_ptr<LRhi> m_rhi;
    LSurfaceFormat m_format;
    LPlatformBackingStoreRhiConfig m_config;
    std::shared_ptr<LRhiSwapChain> swapChainForWindow(std::shared_ptr<LWindow> window);
};

LK_NAMESPACE_END

#endif // LBACKINGSTORERHISUPPORT_H
