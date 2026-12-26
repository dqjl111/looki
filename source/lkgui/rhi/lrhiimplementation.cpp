#include "lrhiimplementation.h"
#include "lrhiplatform.h"
#ifdef WIN32
#include "lkgui/rhi/d3d/lrhid3d11.h"
#include "lkgui/rhi/d3d/lrhid3d12.h"
#endif

LK_NAMESPACE_BEGIN

LRhiImplementation::LRhiImplementation() {}

std::vector<std::shared_ptr<LRhiAdapter> > LRhiImplementation::enumerateAdaptersBeforeCreate(std::shared_ptr<LRhiNativeHandles> nativeHandles) const
{
    return std::vector<std::shared_ptr<LRhiAdapter> >();
}

std::shared_ptr<LRhiImplementation> LRhiImplementation::newInstance(LRhiApi impl, const LRhiInitParams& params, std::shared_ptr<LRhiNativeHandles> importDevice)
{
    std::shared_ptr<LRhiImplementation> d = nullptr;

    switch (impl) {
#ifdef WIN32
    case LRhiApi::D3D12:{
        std::shared_ptr<LRhiD3D12NativeHandles> d3dDev = std::dynamic_pointer_cast<LRhiD3D12NativeHandles>(importDevice);
        d = makeInit<LRhiD3D12>(params, d3dDev);
        break;
    }
    case LRhiApi::D3D11:{
        std::shared_ptr<LRhiD3D11NativeHandles> d3dDev = std::dynamic_pointer_cast<LRhiD3D11NativeHandles>(importDevice);
        d = makeInit<LRhiD3d11>(params, d3dDev);
        break;
    }
#endif
    default:{
        break;
    }
    }
    return d;
}

void LRhiImplementation::prepareForCreate(std::shared_ptr<LRhi> rhi, LRhiApi impl, LRhi::Flags flags, std::shared_ptr<LRhiAdapter> adapter)
{
    m_rhi = rhi;

    m_debugMarkers = flags | LRhiFlag::EnableDebugMarkers;
    m_implType = impl;
    m_requestedRhiAdapter = adapter;
}


LKGUIDEF bool operator==(const LRhiBytecodeCacheKey &a, const LRhiBytecodeCacheKey &b) noexcept{
    return a.sourceHash == b.sourceHash && a.target == b.target && a.entryPoint == b.entryPoint && a.compileFlags == b.compileFlags;
}

LK_NAMESPACE_END
