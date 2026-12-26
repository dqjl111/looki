#include "lshaderdescription.h"

LK_NAMESPACE_BEGIN

LCbor toCbor(const LShaderDescription::BlockVariable& v){
    LCbor::map ret;
    ret[0] = v.name;
    ret[1] = (int)v.type;
    ret[2] = v.offset;
    ret[3] = v.size;
    ret[4] = v.arrayStride;
    ret[5] = v.matrixStride;
    ret[6] = v.matrixIsRowMajor;

    {
        LCbor::array arr;
        for(const int& v: v.arrayDims){
            arr.push_back(v);
        }
        ret[10] = arr;
    }
    {
        LCbor::array arr;
        for(const LShaderDescription::BlockVariable& vv: v.structMembers){
            arr.push_back(toCbor(vv));
        }
        ret[11] = arr;
    }
    return ret;
}

bool fromCbor(const LCbor& cb, LShaderDescription::BlockVariable& b){
    LCbor::map t = cb.toMap();
    b.name = t[0].toString();
    b.type = (LShaderDescription::VariableType)t[1].toInt64();
    b.offset = t[2].toInt64();
    b.size = t[3].toInt64();
    b.arrayStride = t[4].toInt64();
    b.matrixStride = t[5].toInt64();
    b.matrixIsRowMajor = t[6].toBool();

    b.arrayDims.clear();
    {
        LCbor::array arr = t[10].toArray();
        for(int i=0; i<arr.size(); ++i){
            b.arrayDims.push_back((int)arr[i].toInt64());
        }
    }
    b.structMembers.clear();
    {
        LCbor::array arr = t[11].toArray();
        for(int i=0; i<arr.size(); ++i){
            LShaderDescription::BlockVariable t;
            fromCbor(arr[i], t);
            b.structMembers.push_back(t);
        }
    }
    return true;
}

LCbor toCbor(const LShaderDescription::InOutVariable& v){
    LCbor::map ret;
    ret[0] = v.name;
    ret[1] = (int)v.type;
    ret[2] = v.location;
    ret[3] = v.binding;
    ret[4] = v.descriptorSet;
    ret[5] = (int)v.imageFormat;
    ret[6] = (int)v.imageFlags.value();
    ret[7] = v.perPatch;
    {
        LCbor::array arr;
        for(const int& v: v.arrayDims){
            arr.push_back(v);
        }
        ret[10] = arr;
    }
    {
        LCbor::array arr;
        for(const LShaderDescription::BlockVariable& vv: v.structMembers){
            arr.push_back(toCbor(vv));
        }
        ret[11] = arr;
    }
    return ret;
}

bool fromCbor(const LCbor& cb, LShaderDescription::InOutVariable& b){
    LCbor::map t = cb.toMap();
    b.name = t[0].toString();
    b.type = (LShaderDescription::VariableType)t[1].toInt64();
    b.location = t[2].toInt64();
    b.binding = t[3].toInt64();
    b.descriptorSet = t[4].toInt64();
    b.imageFormat = (LShaderDescription::ImageFormat)t[5].toInt64();
    b.imageFlags =  (uint8_t)t[6].toInt64();
    b.perPatch = t[7].toBool();

    b.arrayDims.clear();
    {
        LCbor::array arr = t[10].toArray();
        for(int i=0; i<arr.size(); ++i){
            b.arrayDims.push_back((int)arr[i].toInt64());
        }
    }
    b.structMembers.clear();
    {
        LCbor::array arr = t[11].toArray();
        for(int i=0; i<arr.size(); ++i){
            LShaderDescription::BlockVariable t;
            fromCbor(arr[i], t);
            b.structMembers.push_back(t);
        }
    }
    return true;
}

LCbor toCbor(const LShaderDescription::UniformBlock& v){
    LCbor::map ret;
    ret[0] = v.blockName;
    ret[1] = v.structName;
    ret[2] = v.size;
    ret[3] = v.binding;
    ret[4] = v.descriptorSet;
    {
        LCbor::array arr;
        for(const LShaderDescription::BlockVariable& vv: v.members){
            arr.push_back(toCbor(vv));
        }
        ret[11] = arr;
    }
    return ret;
}

bool fromCbor(const LCbor& cb, LShaderDescription::UniformBlock& b){
    LCbor::map t = cb.toMap();
    b.blockName = t[0].toString();
    b.structName = t[1].toString();
    b.size = t[2].toInt64();
    b.binding = t[3].toInt64();
    b.descriptorSet = t[4].toInt64();
    b.members.clear();
    {
        LCbor::array arr = t[11].toArray();
        for(int i=0; i<arr.size(); ++i){
            LShaderDescription::BlockVariable t;
            fromCbor(arr[i], t);
            b.members.push_back(t);
        }
    }
    return true;
}

LCbor toCbor(const LShaderDescription::PushConstantBlock& v){
    LCbor::map ret;
    ret[0] = v.name;
    ret[1] = v.size;
    {
        LCbor::array arr;
        for(const LShaderDescription::BlockVariable& vv: v.members){
            arr.push_back(toCbor(vv));
        }
        ret[11] = arr;
    }
    return ret;
}

bool fromCbor(const LCbor& cb, LShaderDescription::PushConstantBlock& b){
    LCbor::map t = cb.toMap();
    b.name = t[0].toString();
    b.size = t[1].toInt64();
    b.members.clear();
    {
        LCbor::array arr = t[11].toArray();
        for(int i=0; i<arr.size(); ++i){
            LShaderDescription::BlockVariable t;
            fromCbor(arr[i], t);
            b.members.push_back(t);
        }
    }
    return true;
}

LCbor toCbor(const LShaderDescription::StorageBlock& v){
    LCbor::map ret;
    ret[0] = v.blockName;
    ret[1] = v.instanceName;
    ret[2] = v.knownSize;
    ret[3] = v.binding;
    ret[4] = v.descriptorSet;
    ret[5] = v.runtimeArrayStride;
    ret[6] = v.qualifierFlags.value();
    {
        LCbor::array arr;
        for(const LShaderDescription::BlockVariable& vv: v.members){
            arr.push_back(toCbor(vv));
        }
        ret[11] = arr;
    }
    return ret;
}

bool fromCbor(const LCbor& cb, LShaderDescription::StorageBlock& b){
    LCbor::map t = cb.toMap();
    b.blockName = t[0].toString();
    b.instanceName = t[1].toString();
    b.knownSize = t[2].toInt64();
    b.binding = t[3].toInt64();
    b.descriptorSet = t[4].toInt64();
    b.runtimeArrayStride = t[5].toInt64();
    b.qualifierFlags = (uint8_t)t[6].toInt64();
    b.members.clear();
    {
        LCbor::array arr = t[11].toArray();
        for(int i=0; i<arr.size(); ++i){
            LShaderDescription::BlockVariable t;
            fromCbor(arr[i], t);
            b.members.push_back(t);
        }
    }
    return true;
}

LCbor toCbor(const LShaderDescription::BuiltinVariable& v){
    LCbor::map ret;
    ret[0] = (int)v.type;
    ret[1] = (int)v.varType;
    {
        LCbor::array arr;
        for(const int& v: v.arrayDims){
            arr.push_back(v);
        }
        ret[10] = arr;
    }
    return ret;
}

bool fromCbor(const LCbor& cb, LShaderDescription::BuiltinVariable& b){
    LCbor::map t = cb.toMap();
    b.type = (LShaderDescription::BuiltinType)t[0].toInt64();
    b.varType = (LShaderDescription::VariableType)t[1].toInt64();
    b.arrayDims.clear();
    {
        LCbor::array arr = t[10].toArray();
        for(int i=0; i<arr.size(); ++i){
            b.arrayDims.push_back((int)arr[i].toInt64());
        }
    }
    return true;
}

LShaderDescription::LShaderDescription() {}

bool LShaderDescription::isValid() const
{
    return !m_inVars.empty() || !m_outVars.empty()
    || !m_uniformBlocks.empty() || !m_pushConstantBlocks.empty() || !m_storageBlocks.empty()
        || !m_combinedImageSamplers.empty() || !m_storageImages.empty()
        || !m_separateImages.empty() || !m_separateSamplers.empty()
        || !m_inBuiltins.empty() || !m_outBuiltins.empty();
}


LCbor LShaderDescription::toCbor() const
{
    LCbor::map ret;
    {
        LCbor::array arr;
        for(const InOutVariable& var: m_inVars){
            arr.push_back(_LK::toCbor(var));
        }
        ret[0] = arr;
    }
    {
        LCbor::array arr;
        for(const InOutVariable& var: m_outVars){
            arr.push_back(_LK::toCbor(var));
        }
        ret[1] = arr;
    }
    {
        LCbor::array arr;
        for(const UniformBlock& var: m_uniformBlocks){
            arr.push_back(_LK::toCbor(var));
        }
        ret[2] = arr;
    }
    {
        LCbor::array arr;
        for(const PushConstantBlock& var: m_pushConstantBlocks){
            arr.push_back(_LK::toCbor(var));
        }
        ret[3] = arr;
    }
    {
        LCbor::array arr;
        for(const StorageBlock& var: m_storageBlocks){
            arr.push_back(_LK::toCbor(var));
        }
        ret[4] = arr;
    }
    {
        LCbor::array arr;
        for(const InOutVariable& var: m_combinedImageSamplers){
            arr.push_back(_LK::toCbor(var));
        }
        ret[5] = arr;
    }
    {
        LCbor::array arr;
        for(const InOutVariable& var: m_separateImages){
            arr.push_back(_LK::toCbor(var));
        }
        ret[6] = arr;
    }
    {
        LCbor::array arr;
        for(const InOutVariable& var: m_separateSamplers){
            arr.push_back(_LK::toCbor(var));
        }
        ret[7] = arr;
    }
    {
        LCbor::array arr;
        for(const InOutVariable& var: m_storageImages){
            arr.push_back(_LK::toCbor(var));
        }
        ret[8] = arr;
    }
    {
        LCbor::array arr;
        for(const BuiltinVariable& var: m_inBuiltins){
            arr.push_back(_LK::toCbor(var));
        }
        ret[9] = arr;
    }
    {
        LCbor::array arr;
        for(const BuiltinVariable& var: m_outBuiltins){
            arr.push_back(_LK::toCbor(var));
        }
        ret[10] = arr;
    }
    {
        LCbor::array arr;
        for(const uint32_t& var: m_localSize){
            arr.push_back(var);
        }
        ret[11] = arr;
    }
    ret[12] = m_tessOutVertCount;
    ret[13] = (int)m_tessMode;
    ret[14] = (int)m_tessWind;
    ret[15] = (int)m_tessPart;

    return ret;
}

bool LShaderDescription::fromCbor(const LCbor &cb)
{
    LCbor::map cm = cb.toMap();
    {
        m_inVars.clear();
        LCbor::array ca = cm[0].toArray();
        for(int i=0; i<ca.size(); ++i){
            InOutVariable t;
            _LK::fromCbor(ca, t);
            m_inVars.push_back(t);
        }
    }
    {
        m_outVars.clear();
        LCbor::array ca = cm[1].toArray();
        for(int i=0; i<ca.size(); ++i){
            InOutVariable t;
            _LK::fromCbor(ca, t);
            m_outVars.push_back(t);
        }
    }
    {
        m_uniformBlocks.clear();
        LCbor::array ca = cm[2].toArray();
        for(int i=0; i<ca.size(); ++i){
            UniformBlock t;
            _LK::fromCbor(ca, t);
            m_uniformBlocks.push_back(t);
        }
    }
    {
        m_pushConstantBlocks.clear();
        LCbor::array ca = cm[3].toArray();
        for(int i=0; i<ca.size(); ++i){
            PushConstantBlock t;
            _LK::fromCbor(ca, t);
            m_pushConstantBlocks.push_back(t);
        }
    }
    {
        m_storageBlocks.clear();
        LCbor::array ca = cm[4].toArray();
        for(int i=0; i<ca.size(); ++i){
            StorageBlock t;
            _LK::fromCbor(ca, t);
            m_storageBlocks.push_back(t);
        }
    }
    {
        m_combinedImageSamplers.clear();
        LCbor::array ca = cm[5].toArray();
        for(int i=0; i<ca.size(); ++i){
            InOutVariable t;
            _LK::fromCbor(ca, t);
            m_combinedImageSamplers.push_back(t);
        }
    }
    {
        m_separateImages.clear();
        LCbor::array ca = cm[6].toArray();
        for(int i=0; i<ca.size(); ++i){
            InOutVariable t;
            _LK::fromCbor(ca, t);
            m_separateImages.push_back(t);
        }
    }
    {
        m_separateSamplers.clear();
        LCbor::array ca = cm[7].toArray();
        for(int i=0; i<ca.size(); ++i){
            InOutVariable t;
            _LK::fromCbor(ca, t);
            m_separateSamplers.push_back(t);
        }
    }
    {
        m_storageImages.clear();
        LCbor::array ca = cm[8].toArray();
        for(int i=0; i<ca.size(); ++i){
            InOutVariable t;
            _LK::fromCbor(ca, t);
            m_storageImages.push_back(t);
        }
    }
    {
        m_inBuiltins.clear();
        LCbor::array ca = cm[9].toArray();
        for(int i=0; i<ca.size(); ++i){
            BuiltinVariable t;
            _LK::fromCbor(ca, t);
            m_inBuiltins.push_back(t);
        }
    }
    {
        m_outBuiltins.clear();
        LCbor::array ca = cm[10].toArray();
        for(int i=0; i<ca.size(); ++i){
            BuiltinVariable t;
            _LK::fromCbor(ca, t);
            m_outBuiltins.push_back(t);
        }
    }
    {
        LCbor::array ca = cm[11].toArray();
        for(int i=0; i<m_localSize.size(); ++i){
            if(i < ca.size()){
                m_localSize[i] = ca[i].toUInt64();
            }else{
                m_localSize[i] = 0;
            }
        }
    }

    m_tessOutVertCount = cm[12].toUInt64();
    m_tessMode = (TessellationMode)cm[13].toUInt64();
    m_tessWind = (TessellationWindingOrder)cm[14].toUInt64();
    m_tessPart = (TessellationPartitioning)cm[15].toUInt64();
    return true;
}


bool operator==(const LShaderDescription &lhs, const LShaderDescription &rhs) noexcept
{
    return lhs.m_inVars == rhs.m_inVars
           && lhs.m_outVars == rhs.m_outVars
           && lhs.m_uniformBlocks == rhs.m_uniformBlocks
           && lhs.m_pushConstantBlocks == rhs.m_pushConstantBlocks
           && lhs.m_storageBlocks == rhs.m_storageBlocks
           && lhs.m_combinedImageSamplers == rhs.m_combinedImageSamplers
           && lhs.m_separateImages == rhs.m_separateImages
           && lhs.m_separateSamplers == rhs.m_separateSamplers
           && lhs.m_storageImages == rhs.m_storageImages
           && lhs.m_inBuiltins == rhs.m_inBuiltins
           && lhs.m_outBuiltins == rhs.m_outBuiltins
           && lhs.m_localSize == rhs.m_localSize
           && lhs.m_tessOutVertCount == rhs.m_tessOutVertCount
           && lhs.m_tessMode == rhs.m_tessMode
           && lhs.m_tessWind == rhs.m_tessWind
           && lhs.m_tessPart == rhs.m_tessPart;
}


bool operator==(const LShaderDescription::InOutVariable &lhs, const LShaderDescription::InOutVariable &rhs) noexcept
{
    return lhs.name == rhs.name
           && lhs.type == rhs.type
           && lhs.location == rhs.location
           && lhs.binding == rhs.binding
           && lhs.descriptorSet == rhs.descriptorSet
           && lhs.imageFormat == rhs.imageFormat
           && lhs.imageFlags == rhs.imageFlags
           && lhs.arrayDims == rhs.arrayDims
           && lhs.perPatch == rhs.perPatch
           && lhs.structMembers == rhs.structMembers;
}

bool operator==(const LShaderDescription::BlockVariable &lhs, const LShaderDescription::BlockVariable &rhs) noexcept
{
    return lhs.name == rhs.name
           && lhs.type == rhs.type
           && lhs.offset == rhs.offset
           && lhs.size == rhs.size
           && lhs.arrayDims == rhs.arrayDims
           && lhs.arrayStride == rhs.arrayStride
           && lhs.matrixStride == rhs.matrixStride
           && lhs.matrixIsRowMajor == rhs.matrixIsRowMajor
           && lhs.structMembers == rhs.structMembers;
}

bool operator==(const LShaderDescription::UniformBlock &lhs, const LShaderDescription::UniformBlock &rhs) noexcept
{
    return lhs.blockName == rhs.blockName
           && lhs.structName == rhs.structName
           && lhs.size == rhs.size
           && lhs.binding == rhs.binding
           && lhs.descriptorSet == rhs.descriptorSet
           && lhs.members == rhs.members;
}


bool operator==(const LShaderDescription::PushConstantBlock &lhs, const LShaderDescription::PushConstantBlock &rhs) noexcept
{
    return lhs.name == rhs.name
           && lhs.size == rhs.size
           && lhs.members == rhs.members;
}

bool operator==(const LShaderDescription::StorageBlock &lhs, const LShaderDescription::StorageBlock &rhs) noexcept
{
    return lhs.blockName == rhs.blockName
           && lhs.instanceName == rhs.instanceName
           && lhs.knownSize == rhs.knownSize
           && lhs.binding == rhs.binding
           && lhs.descriptorSet == rhs.descriptorSet
           && lhs.runtimeArrayStride == rhs.runtimeArrayStride
           && lhs.qualifierFlags == rhs.qualifierFlags
           && lhs.members == rhs.members;
}


bool operator==(const LShaderDescription::BuiltinVariable &lhs, const LShaderDescription::BuiltinVariable &rhs) noexcept
{
    return lhs.type == rhs.type
           && lhs.varType == rhs.varType
           && lhs.arrayDims == rhs.arrayDims;
}
LK_NAMESPACE_END