#include "lbackingstorerhisupport.h"
#include "lkgui/rhi/lrhiplatform.h"

LK_NAMESPACE_BEGIN

LSurface::SurfaceType LPlatformBackingStoreRhiConfig::surfaceType(LRhiApi api)
{
    {
        LSurface::SurfaceType type = LSurface::RasterSurface;
        switch (api) {
        case LRhiApi::D3D11:
        case LRhiApi::D3D12:{
            type = LSurface::Direct3DSurface;
            break;
        }
        case LRhiApi::Vulkan:{
            type = LSurface::VulkanSurface;
            break;
        }
        case LRhiApi::Metal:{
            type = LSurface::MetalSurface;
            break;
        }
        default:
            break;
        }
        return type;
    }
}


LBackingStoreRhiSupport::LBackingStoreRhiSupport() {}

void LBackingStoreRhiSupport::reset()
{
    m_rhi = nullptr;
}

bool LBackingStoreRhiSupport::create(LRhi::Flags flags)
{
    if(m_config.m_debugLayer){
        flags |= LRhiFlag::EnableDebugMarkers;
    }

    std::shared_ptr<LRhi> rhi = nullptr;
#ifdef _WIN32
    LRhiInitParams params;
    rhi = LRhi::create(m_config.m_api, params, flags);
    if (rhi == nullptr) {
        lWarn() << "Failed to create a D3D12 device with default settings";
        return false;
    }
#endif
    m_rhi = rhi;
    return true;
}

std::shared_ptr<LRhiSwapChain> LBackingStoreRhiSupport::swapChainForWindow(std::shared_ptr<LWindow> window)
{
    if(window == nullptr){
        return nullptr;
    }

    if(window->m_rhiSwapchain != nullptr){
        if(window->m_rhiSwapchain->rhi() == m_rhi){
            return window->m_rhiSwapchain;
        }
    }

    std::shared_ptr<LRhiSwapChain> swapchain = nullptr;
    std::shared_ptr<LRhiRenderPassDescriptor> rp = nullptr;
    if (m_rhi != nullptr) {
        LRhiSwapChain::Flags flags;
        const LSurfaceFormat format = window->requestedFormat();
        if (format.m_swapInterval == 0){
            flags |= LRhiSwapChainFlag::NoVSync;
        }
        if (format.m_alphaBufferSize > 0){
            flags |= LRhiSwapChainFlag::SurfaceHasNonPreMulAlpha;
        }
#ifdef __USE_VULKAN__ //Todo
        if (m_config.api() == LPlatformBackingStoreRhiConfig::Vulkan && !window->vulkanInstance())
            window->setVulkanInstance(LVulkanDefaultInstance::instance());
#endif
        swapchain = m_rhi->newSwapChain();
        swapchain->m_window = window;
        swapchain->m_flags = flags;
        rp = swapchain->newCompatibleRenderPassDescriptor();
        swapchain->m_renderPassDesc = rp;
        if (!swapchain->createOrResize()) {
            lWarn() << "Failed to create swapchain for window flushed with an RHI-enabled backingstore";
            return nullptr;
        }
        window->m_rhiSwapchain = swapchain;
        return window->m_rhiSwapchain;
    }else{
        return nullptr;
    }
}



LK_NAMESPACE_END