#include "lshader.h"
#include "lshaderdescription.h"

LK_NAMESPACE_BEGIN

LShaderCode::LShaderCode()
{

}

LCbor LShaderCode::toCbor() const
{
    LCbor::map ret;
    ret[0] = m_shader;
    ret[1] = m_entryPoint;
    return ret;
}

bool LShaderCode::fromCbor(const LCbor &cb)
{
    m_shader.clear();
    LCbor::map cm = cb.toMap();
    LCbor::map::const_iterator iter = cm.find(0);
    if(iter != cm.cend()){
        m_shader = iter->second.toBinary();
    }

    m_entryPoint.clear();
    iter = cm.find(1);
    if(iter != cm.cend()){
        m_entryPoint = iter->second.toBinary();
    }
    return true;
}


LShader::LShader() {

}

bool LShader::isValid() const
{
    return !m_shaders.empty();
}

std::list<LShaderKey> LShader::availableShaders() const
{
    std::list<LShaderKey> keys;
    for(const auto& kv : m_shaders) {
        keys.push_back(kv.first);
    }
    return keys;
}

bool operator==(const LShader &lhs, const LShader &rhs) noexcept
{
    return lhs.m_stage == rhs.m_stage
           && lhs.m_shaders == rhs.m_shaders
           && lhs.m_bindings == rhs.m_bindings;
}

LCbor LShader::toCbor() const
{
    LCbor::map cb;
    cb[0] = (int)m_stage;
    if(m_description != nullptr){
        cb[1] = m_description->toCbor();;
    }

    {
        LCbor::map tcb;
        std::map<LShaderKey, std::shared_ptr<LShaderCode> >::const_iterator iter = m_shaders.cbegin();
        for(; iter != m_shaders.cend(); ++iter){
            if(iter->second != nullptr){
                tcb[iter->first.m_value] = iter->second->toCbor();
            }
        }
        cb[2] = tcb;
    }

    {
        LCbor::map tcb;
        std::map<LShaderKey, NativeResourceBindingMap >::const_iterator iter = m_bindings.cbegin();
        for(; iter != m_bindings.cend(); ++iter){
            if(!iter->second.empty()){
                LCbor::map ttcb;
                NativeResourceBindingMap::const_iterator tIter = iter->second.cbegin();
                for(; tIter != iter->second.cend(); ++tIter){
                    LCbor::array arr;
                    arr.push_back(tIter->second.first);
                    arr.push_back(tIter->second.second);
                    ttcb[tIter->first] = arr;
                }
                tcb[iter->first.m_value] = ttcb;
            }

        }
        cb[3] = tcb;
    }

    {
        LCbor::map tcb;
        std::map<LShaderKey, SeparateToCombinedImageSamplerMappingList>::const_iterator iter = m_combinedImageMap.cbegin();
        for(; iter != m_combinedImageMap.cend(); ++iter){
            if(!iter->second.empty()){
                LCbor::array ttcb;
                for(const SeparateToCombinedImageSamplerMapping& item : iter->second){
                    LCbor::map tttcb;
                    tttcb[0] = LCbor(item.combinedSamplerName);
                    tttcb[1] = item.textureBinding;
                    tttcb[2] = item.samplerBinding;

                    ttcb.push_back(tttcb);
                }
                tcb[iter->first.m_value] = ttcb;
            }
        }
        cb[4] = tcb;
    }

    {
        LCbor::map tcb;
        std::map<LShaderKey, NativeShaderInfo>::const_iterator iter = m_nativeShaderInfoMap.cbegin();
        for(; iter != m_nativeShaderInfoMap.cend(); ++iter){
            LCbor::map ttcb;
            const std::map<int, int>& extraBufferBindings = iter->second.extraBufferBindings;
            if(!extraBufferBindings.empty()){
                LCbor::map tttcb;
                std::map<int, int>::const_iterator tIter = extraBufferBindings.cbegin();
                for(; tIter != extraBufferBindings.cend(); ++tIter){
                    tttcb[tIter->first] = tIter->second;
                }
                ttcb[0] = tttcb;
            }
            ttcb[1] = iter->second.flags;
            tcb[iter->first.m_value] = ttcb;
        }
        cb[5] = tcb;
    }
    return cb;
}

bool LShader::fromCbor(const LCbor &cb)
{
    if(cb.isMap()){
        LCbor::map cm = cb.toMap();
        LCbor::map::const_iterator iter = cm.find(0);
        if(iter != cm.end()){
            if(iter->second.isInt()){
                int64_t v = iter->second.toInt64();
                if(v>= (int64_t)VertexStage && v<= (int64_t)ComputeStage){
                    m_stage = (Stage)v;
                }
            }
        }

        iter = cm.find(1);
        if(iter != cm.end()){
            m_description = std::make_shared<LShaderDescription>();
            m_description->fromCbor(iter->second);
        }else{
            m_description = nullptr;
        }

        m_shaders.clear();
        iter = cm.find(2);
        if(iter != cm.end()){
            if(iter->second.isMap()){
                LCbor::map ccm = iter->second.toMap();
                LCbor::map::const_iterator tIter = ccm.cbegin();
                for(; tIter != ccm.cend(); ++tIter){
                    if(tIter->first.isInt()){
                        LShaderKey key((uint16_t)tIter->first.toInt64());
                        std::shared_ptr<LShaderCode> shaderCode = std::make_shared<LShaderCode>();
                        if(shaderCode->fromCbor(tIter->second)){
                            m_shaders[key] = shaderCode;
                        }
                    }
                }
            }
        }

        m_bindings.clear();
        iter = cm.find(3);
        if(iter != cm.end()){
            if(iter->second.isMap()){
                LCbor::map ccm = iter->second.toMap();
                LCbor::map::const_iterator tIter = ccm.cbegin();
                for(; tIter != ccm.cend(); ++tIter){
                    if(tIter->first.isInt()){
                        LShaderKey key((uint16_t)tIter->first.toInt64());
                        NativeResourceBindingMap temp;

                        LCbor::map cccm = tIter->second.toMap();
                        LCbor::map::const_iterator ttIter = cccm.cbegin();
                        for(; ttIter!= cccm.cend(); ++ttIter){
                            if(ttIter->second.isArray()){
                                LCbor::array varr = ttIter->second;
                                if(varr.size() != 2){
                                    temp[(int)ttIter->first.toInt64()] = std::pair<int, int>((int)varr[0].toInt64(), (int)varr[1].toInt64());
                                }
                            }
                        }

                        if(!temp.empty()){
                            m_bindings[key] = temp;
                        }
                    }
                }
            }
        }

        m_combinedImageMap.clear();
        iter = cm.find(4);
        if(iter != cm.end()){
            if(iter->second.isMap()){
                LCbor::map ccm = iter->second.toMap();
                LCbor::map::const_iterator tIter = ccm.cbegin();
                for(; tIter != ccm.cend(); ++tIter){
                    if(tIter->first.isInt()){
                        LShaderKey key((uint16_t)tIter->first.toInt64());
                        SeparateToCombinedImageSamplerMappingList temp;
                        LCbor::array ccca = tIter->second.toArray();
                        for(int i=0; i< ccca.size(); ++i){
                            LCbor::map im= ccca[i].toMap();
                            SeparateToCombinedImageSamplerMapping m;
                            LCbor::map::const_iterator t = im.find(0);
                            if(t != im.end()){
                                m.combinedSamplerName = t->second.toBinary();
                            }

                            t = im.find(1);
                            if(t != im.end()){
                                m.textureBinding = t->second.toInt64();
                            }

                            t = im.find(2);
                            if(t != im.end()){
                                m.samplerBinding = t->second.toInt64();
                            }
                            temp.push_back(m);
                        }

                        if(!temp.empty()){
                            m_combinedImageMap[key] = temp;
                        }
                    }
                }
            }
        }

        m_nativeShaderInfoMap.clear();
        iter = cm.find(5);
        if(iter != cm.end()){
            if(iter->second.isMap()){
                LCbor::map ccm = iter->second.toMap();
                LCbor::map::const_iterator tIter = ccm.cbegin();
                for(; tIter != ccm.cend(); ++tIter){
                    if(tIter->first.isInt()){
                        LShaderKey key((uint16_t)tIter->first.toInt64());
                        NativeShaderInfo temp;
                        LCbor::map cccm = tIter->second.toMap();
                        LCbor::map::const_iterator t = cccm.find(0);
                        if(t != cccm.cend()){
                            LCbor::map ccccm = t->second;
                            LCbor::map::const_iterator ttIter = ccccm.cbegin();
                            for(; ttIter != ccccm.cend(); ++ttIter){
                                temp.extraBufferBindings[(int)ttIter->first.toInt64()] = (int)ttIter->second.toInt64();
                            }
                        }

                        t = cccm.find(1);
                        if(t != cccm.cend()){
                            temp.flags = (int)t->second.toInt64();
                        }
                        m_nativeShaderInfoMap[key] = temp;
                    }
                }
            }
        }
        return true;
    }
    return false;
}

LShader LShader::getShader(const std::string &name)
{
    LShader ret;
    LCbor cbor;
    if(cbor.read(name)){
        ret.fromCbor(cbor);
    }
    return ret;
}

// LShader LShader::widgetShader(Stage stage)
// {
//     // switch(){

//     // }

//     // return LShader();
// }

bool operator==(const LShaderKey &lhs, const LShaderKey &rhs) noexcept
{
    return lhs.m_source == rhs.m_source && lhs.m_variant == rhs.m_variant;
}

bool operator<(const LShaderKey &lhs, const LShaderKey &rhs) noexcept
{
    if (int(lhs.m_source) < int(rhs.m_source))
        return true;

    if (int(lhs.m_source) == int(rhs.m_source)) {
        if (int(lhs.m_variant) < int(rhs.m_variant)){
            return true;
        }
    }

    return false;
}

bool operator==(const LShaderCode &lhs, const LShaderCode &rhs) noexcept
{
    return lhs.m_shader == rhs.m_shader && lhs.m_entryPoint == rhs.m_entryPoint;
}

LK_NAMESPACE_END
