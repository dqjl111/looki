#ifndef LRHID3DHELPER_H
#define LRHID3DHELPER_H
#include "lkgui/rhi/lrhi.h"

#define _EN_DXC_


LK_NAMESPACE_BEGIN

class LRhiD3DHelper
{
public:
    LRhiD3DHelper();

    template <class Int>
    static inline Int aligned(Int v, Int byteAlign)
    {
        return (v + byteAlign - 1) & ~(byteAlign - 1);
    }

    static LShader guiVertexShader();
    static LShader guiFragmentShader();

    static std::vector<uint8_t> makeHlslTargetString(LShader::Stage stage, uint8_t version);

#ifdef _EN_DXC_
    /** DXC（dxcompiler.dll + dxil.dll）是否可用；只探测一次并缓存结果 */
    static bool dxcAvailable();

    static std::vector<uint8_t> dxcCompile(const std::shared_ptr<LShaderCode> code,
                                           const std::vector<uint8_t>& target,
                                           LFlags<LRhiFlag> rhiFlags = LFlags<LRhiFlag>());
#endif

    static std::vector<uint8_t> legacyCompile(const std::shared_ptr<LShaderCode> code,
                                           const std::vector<uint8_t>& target,
                                           LFlags<LRhiFlag> rhiFlags = LFlags<LRhiFlag>());

    static std::vector<uint8_t> compileShaderSource(const LShader &shader,
                                        LShader::Variant shaderVariant,
                                        LFlags<LRhiFlag> rhiFlags  = LFlags<LRhiFlag>(),
                                        uint8_t defaultVersion = 50,
                                        LShaderKey *usedShaderKey = nullptr);
};

LK_NAMESPACE_END

#endif // LRHID3DHELPER_H
