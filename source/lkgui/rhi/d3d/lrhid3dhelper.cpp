#include "lrhid3dhelper.h"
#include <d3dcompiler.h>
#include "lkgui/rhi/lrhiimplementation.h"
#include "lkcore/plugin/ldynamiclibrary.h"
#include <dxgi.h>
#ifdef _EN_DXC_
#include <dxcapi.h>
#endif

LK_NAMESPACE_BEGIN

static LRhiBinaryCache<LRhiBytecodeCacheKey> m_d3dBytecodeCache;
LRhiD3DHelper::LRhiD3DHelper() {}

LShader LRhiD3DHelper::guiVertexShader()
{
    static LShader fShader;
    if(fShader.m_shaders.empty()){
        std::shared_ptr<LShaderCode> code = std::make_shared<LShaderCode>();
        const std::string src=
            "cbuffer buf:register(b0){row_major float4x4 v:packoffset(c0);row_major float3x3 t:packoffset(c4);};\n"
            "struct VSIn{float3 p:TEXCOORD0;float2 t:TEXCOORD1;};\n"
            "struct VSOut{float2 t:TEXCOORD0;float4 p:SV_Position;};\n"
            "VSOut main(VSIn i){VSOut o;o.t=mul(float3(i.t,1.0f),t).xy;o.p=mul(float4(i.p, 1.0f),v);return o;}";

        code->m_shader.assign(src.cbegin(), src.cend());
        const std::string entry = "main";
        code->m_entryPoint.assign(entry.begin(), entry.end());
        code->m_entryPoint.push_back(uint8_t(0));
        std::vector<uint8_t> target = makeHlslTargetString(LShader::VertexStage, 50);
        code->m_shader = legacyCompile(code, target);

        LShaderKey key;
        key.m_source = LShader::DxbcShader;
        key.m_variant = LShader::StandardShader;

        fShader.m_stage = LShader::VertexStage;
        fShader.m_shaders[key] = code;
    }
    return fShader;
}

LShader LRhiD3DHelper::guiFragmentShader()
{
    static LShader fShader;
    if(fShader.m_shaders.empty()){
        std::shared_ptr<LShaderCode> code = std::make_shared<LShaderCode>();
        const std::string src=
            "cbuffer buf:register(b0){float o:packoffset(c7);int s:packoffset(c7.y);};\n"
            "Texture2D<float4> t:register(t1);SamplerState d:register(s1);\n"
            "struct PSIn{float2 v:TEXCOORD0;};struct PSOut{float4 c:SV_Target0;};\n"
            "PSOut main(PSIn i){float4 c=t.Sample(d,i.v);c.a*=o;if(s!=0){if(s==2){c=float4(c.y, c.z, c.w, c.x);}else{c=float4(c.z, c.y, c.x, c.w);}}PSOut r;r.c=c;return r;}";

        code->m_shader.assign(src.cbegin(), src.cend());
        const std::string entry = "main";
        code->m_entryPoint.assign(entry.begin(), entry.end());
        code->m_entryPoint.push_back(uint8_t(0));
        std::vector<uint8_t> target = makeHlslTargetString(LShader::FragmentStage, 50);
        code->m_shader = legacyCompile(code, target);

        LShaderKey key;
        key.m_source = LShader::DxbcShader;
        key.m_variant = LShader::StandardShader;

        fShader.m_stage = LShader::FragmentStage;
        fShader.m_shaders[key] = code;
    }
    return fShader;
}

std::vector<uint8_t> LRhiD3DHelper::makeHlslTargetString(LShader::Stage stage, uint8_t version)
{
    std::vector<uint8_t> target;
    const int smMajor = version / 10;
    const int smMinor = version % 10;
    switch (stage) {
    case LShader::VertexStage:{
        target.resize(7);
        target[0] = 'v';
        break;
    }
    case LShader::TessellationControlStage:{
        target.resize(7);
        target[0] = 'h';
        break;
    }
    case LShader::TessellationEvaluationStage:{
        target.resize(7);
        target[0] = 'd';
        break;
    }
    case LShader::GeometryStage:{
        target.resize(7);
        target[0] = 'g';
        break;
    }
    case LShader::FragmentStage:{
        target.resize(7);
        target[0] = 'p';
        break;
    }
    case LShader::ComputeStage:{
        target.resize(7);
        target[0] = 'c';
        break;
    }
    default:{
        lWarn() << "compileHlslShaderSource: Unknown SM stage" << stage;
        return target;
    }
    }
    target[1] = 's';
    target[2] = '_';
    target[3] = '0' + smMajor;
    target[4] = '_';
    target[5] = '0' + smMinor;
    target[6] = '\0';
    return target;
}




#ifdef _EN_DXC_
struct LDxcState
{
    IDxcCompiler *compiler = nullptr;
    IDxcLibrary *library = nullptr;
    bool available() const { return compiler != nullptr && library != nullptr; }
};

static const LDxcState &dxcState()
{
    static const LDxcState state = [] {
        LDxcState s;
        // resolve() 默认只搜 System32，这里按 exe 目录 -> 系统目录 -> PATH 顺序查找
        DxcCreateInstanceProc func =
                (DxcCreateInstanceProc)LDynamicLibrary::resolve(
                    "dxcompiler", "DxcCreateInstance",
                    LDynamicLibrary::AppPath | LDynamicLibrary::SystemPath | LDynamicLibrary::EnvPath);
        if (!func) {
            // 运行目录/PATH 中没有 dxcompiler.dll：静默回退到 FXC(SM5)
            return s;
        }
        if (FAILED(func(CLSID_DxcCompiler, __uuidof(IDxcCompiler),
                        reinterpret_cast<void **>(&s.compiler))) || s.compiler == nullptr) {
            return s;
        }
        if (FAILED(func(CLSID_DxcLibrary, __uuidof(IDxcLibrary),
                        reinterpret_cast<void **>(&s.library))) || s.library == nullptr) {
            s.compiler->Release();
            s.compiler = nullptr;
            return s;
        }
        return s;
    }();
    return state;
}

bool LRhiD3DHelper::dxcAvailable()
{
    return dxcState().available();
}

std::vector<uint8_t> LRhiD3DHelper::dxcCompile(const std::shared_ptr<LShaderCode> code,
                                       const std::vector<uint8_t>& target,
                                       LFlags<LRhiFlag> rhiFlags)
{
    IDxcCompiler *compiler = dxcState().compiler;
    IDxcLibrary *library = dxcState().library;
    if (compiler == nullptr || library == nullptr) {
        return std::vector<uint8_t>();
    }

    IDxcBlobEncoding *sourceBlob = nullptr;
    HRESULT hr = library->CreateBlobWithEncodingOnHeapCopy(code->m_shader.data(),
                                                           UINT32(code->m_shader.size()),
                                                           DXC_CP_UTF8,
                                                           &sourceBlob);
    if (FAILED(hr)) {
        lWarn() << "Failed to create source blob for dxc";
        return std::vector<uint8_t>();
    }

    const std::wstring entryPointStr = LStringUtil::utf8ToWide(std::string((char*)code->m_entryPoint.data()));
    const std::wstring targetStr = LStringUtil::utf8ToWide(std::string((char*)target.data()));

    std::vector<LPCWSTR> argPtrs;
    std::wstring debugArg;
    if (rhiFlags.testFlag(LRhiFlag::EnableDebugMarkers)) {
        debugArg = DXC_ARG_DEBUG;
        argPtrs.push_back(reinterpret_cast<LPCWSTR>(debugArg.data()));
    }

    IDxcOperationResult *result = nullptr;
    hr = compiler->Compile(sourceBlob,
                           nullptr,
                           reinterpret_cast<LPCWSTR>(entryPointStr.data()),
                           reinterpret_cast<LPCWSTR>(targetStr.data()),
                           argPtrs.data(), argPtrs.size(),
                           nullptr, 0,
                           nullptr,
                           &result);
    sourceBlob->Release();
    if (result == nullptr) {
        lWarn() << "No result from IDxcCompiler";
        return std::vector<uint8_t>();
    }
    if (SUCCEEDED(hr))
        result->GetStatus(&hr);
    if (FAILED(hr)) {
        lWarn() << "HLSL shader compilation failed";
        if (result) {
            IDxcBlobEncoding *errorsBlob = nullptr;
            if (SUCCEEDED(result->GetErrorBuffer(&errorsBlob))) {
                if (errorsBlob) {
                    lWarn() << std::string(static_cast<const char *>(errorsBlob->GetBufferPointer()),errorsBlob->GetBufferSize());
                    errorsBlob->Release();
                }
            }
        }
        return std::vector<uint8_t>();
    }

    IDxcBlob *bytecode = nullptr;
    if FAILED(result->GetResult(&bytecode)) {
        lWarn() << "No result from IDxcCompiler";
        return std::vector<uint8_t>();
    }

    std::vector<uint8_t> ba;
    ba.resize(int(bytecode->GetBufferSize()));
    memcpy(ba.data(), bytecode->GetBufferPointer(), size_t(ba.size()));
    bytecode->Release();
    return ba;
}

std::vector<uint8_t> LRhiD3DHelper::legacyCompile(const std::shared_ptr<LShaderCode> code,
                                                  const std::vector<uint8_t> &target,
                                                  LFlags<LRhiFlag> rhiFlags)
{
    UINT compileFlags = 0;
    if (rhiFlags.testFlag(LRhiFlag::EnableDebugMarkers)){
        compileFlags |= D3DCOMPILE_DEBUG;
    }

    ID3DBlob *bytecode = nullptr;
    ID3DBlob *errors = nullptr;
    HRESULT hr = D3DCompile((char*)code->m_shader.data(), SIZE_T(code->m_shader.size()),
                            nullptr, nullptr, nullptr,
                            (char*)code->m_entryPoint.data(), (char*)target.data(), compileFlags, 0, &bytecode, &errors);

    if (FAILED(hr) || !bytecode) {
        lWarn() << "HLSL shader compilation failed";
        if (errors) {
            lWarn() << std::string(static_cast<const char *>(errors->GetBufferPointer()),errors->GetBufferSize());
            errors->Release();
        }
        return std::vector<uint8_t>();
    }

    std::vector<uint8_t> result;
    result.resize(int(bytecode->GetBufferSize()));
    memcpy(result.data(), bytecode->GetBufferPointer(), size_t(result.size()));
    bytecode->Release();
    return result;
}
#endif

std::vector<uint8_t> LRhiD3DHelper::compileShaderSource(const LShader &shader,
                                                            LShader::Variant shaderVariant,
                                                            LFlags<LRhiFlag> rhiFlags,
                                                            uint8_t defaultVersion,
                                                            LShaderKey *usedShaderKey)
{
    LShaderKey key(LShader::DxilShader, shaderVariant);
    std::map<LShaderKey, std::shared_ptr<LShaderCode> >::const_iterator iter;
#ifdef _EN_DXC_
    if (defaultVersion >= 60) {
        iter = shader.m_shaders.find(key);
        if (iter != shader.m_shaders.end()) {
            if (usedShaderKey != nullptr){
                *usedShaderKey = key;
            }
            std::shared_ptr<LShaderCode> code = iter->second;
            if(code != nullptr){
                return code->m_shader;
            }
        }
    }
#endif
    key.m_source = LShader::DxbcShader;
    iter = shader.m_shaders.find(key);
    if (iter != shader.m_shaders.end()) {
        if (usedShaderKey != nullptr){
            *usedShaderKey = key;
        }
        std::shared_ptr<LShaderCode> code = iter->second;
        if(code != nullptr){
            return code->m_shader;
        }
    }

    key.m_source = LShader::HlslShader;
    iter = shader.m_shaders.find(key);
    if (iter == shader.m_shaders.end()) {
        lWarn() << "No HLSL (shader model) code found in baked shader";
        return std::vector<uint8_t>();
    }

    std::shared_ptr<LShaderCode> code = iter->second;
    if(code == nullptr){
        lWarn() << "Null HLSL (shader model) code found in baked shader";
        return std::vector<uint8_t>();
    }

    if (usedShaderKey){
        *usedShaderKey = key;
    }


    std::vector<uint8_t> target = makeHlslTargetString(shader.m_stage, defaultVersion);
    if(target.empty()){
        return std::vector<uint8_t>();
    }

    LRhiBytecodeCacheKey cacheKey;
    if (rhiFlags.testFlag(LRhiFlag::EnablePipelineCacheDataSave)) {
        cacheKey.sourceHash = (code->m_shader);
        cacheKey.target = target;
        cacheKey.entryPoint = code->m_entryPoint;
        cacheKey.compileFlags = rhiFlags & LRhiFlag::EnablePipelineCacheDataSave;
        auto cacheIt = m_d3dBytecodeCache.data.find(cacheKey);
        if (cacheIt != m_d3dBytecodeCache.data.cend()){
            return cacheIt->second;
        }
    }
    std::vector<uint8_t> result;
#ifdef _EN_DXC_
    if (defaultVersion >= 60 && dxcAvailable()) {
        result = dxcCompile(code, target, rhiFlags);
    }
    if (result.empty()) {
        // dxcompiler.dll/dxil.dll 未部署（或 DXC 编译失败）时回退到 FXC 编译 DXBC；
        // D3D12 可直接消费 SM5 DXBC 字节码
        const uint8_t fxcVersion = defaultVersion >= 60 ? uint8_t(50) : defaultVersion;
        std::vector<uint8_t> fxcTarget = makeHlslTargetString(shader.m_stage, fxcVersion);
        if (!fxcTarget.empty()) {
            result = legacyCompile(code, fxcTarget, rhiFlags);
        }
    }
#else
    result = legacyCompile(code, target, rhiFlags);
#endif
    if (rhiFlags.testFlag(LRhiFlag::EnablePipelineCacheDataSave)){
        m_d3dBytecodeCache.insertWithCapacityLimit(cacheKey, result);
    }
    return result;
}


LK_NAMESPACE_END