#include <vector>
#include "lkwidgets/core/lrhiwidget.h"
#include "lkwidgets/core/lapplication.h"
#include "lkwidgets/widget/lmainwindow.h"
#include "lkwidgets/core/lboxlayout.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <locale.h>
#include <langinfo.h>
#endif

#if LOOKI_NAMESPACE
using namespace lk;
#endif

static LShader hlslToShader(const std::string &hsls, LShader::Stage stage)
{
    LShader result;
    LShaderKey key;
    key.m_source = LShader::HlslShader;
    key.m_variant = LShader::StandardShader;

    std::shared_ptr<LShaderCode> code = std::make_shared<LShaderCode>();
    code->m_shader.assign(hsls.cbegin(), hsls.cend());
    const std::string entry = "main";
    code->m_entryPoint.assign(entry.cbegin(), entry.cend());
    code->m_entryPoint.push_back(uint8_t(0));
    result.m_stage = stage;
    result.m_shaders[key] = code;
    return result;
}

static float vertexData[] = {
    0.0f,   0.5f,   1.0f, 0.0f, 0.0f,
    -0.5f,  -0.5f,   0.0f, 1.0f, 0.0f,
    0.5f,  -0.5f,   0.0f, 0.0f, 1.0f,
};

class ExampleRhiWidget : public LRhiWidget
{
private:
    std::shared_ptr<LRhiBuffer> m_vbuf;
    std::shared_ptr<LRhiBuffer> m_ubuf;
    std::shared_ptr<LRhiShaderResourceBindings> m_srb;
    std::shared_ptr<LRhiGraphicsPipeline> m_pipeline;
    LMatrix4x4 m_viewProjection;
    float m_rotation = 0.0f;
public:
    ExampleRhiWidget(std::shared_ptr<LWidget> parent = nullptr) : LRhiWidget(parent) {
        config.m_api = LRhiApi::D3D12;
    }


protected:
    // 子类在 RT 创建后创建自己的 RHI 资源。
    virtual bool initialize(std::shared_ptr<LRhiCommandBuffer> cb) override{
        if (m_rhi != rhi()) {
            m_pipeline = nullptr;
            m_rhi = rhi();
        }
        //![init-1]
        //![init-pipeline]
        if (!m_pipeline) {
            m_vbuf = m_rhi->newBuffer(LRhiBuffer::Immutable, LRhiBufferUsage::Vertex, sizeof(vertexData));
            m_vbuf->create();

            m_ubuf = m_rhi->newBuffer(LRhiBuffer::Dynamic, LRhiBufferUsage::Uniform, 64);
            m_ubuf->create();

            m_srb = m_rhi->newShaderResourceBindings();
            m_srb->m_bindings.push_back(LRhiShaderResourceBinding::uniformBuffer(0, LRhiShaderResourceBindingStage::Vertex, m_ubuf));
            m_srb->create();

            m_pipeline = m_rhi->newGraphicsPipeline();
            std::string vertexHlsl=
                "cbuffer buf:register(b0){row_major float4x4 m:packoffset(c0);};\n"
                "struct SVIn{float4 p:TEXCOORD0;float3 c:TEXCOORD1;};\n"
                "struct SVOut{float3 c:TEXCOORD0;float4 p:SV_Position;};\n"
                "SVOut main(SVIn i){SVOut o;o.p = mul(i.p, m);o.c = i.c;return o;}";

            m_pipeline->m_shaderStages.push_back(LRhiShaderStage(LRhiShaderStage::Vertex, hlslToShader(vertexHlsl, LShader::VertexStage)));
            std::string fragmentHlsl=
                "struct SVIn{float3 c : TEXCOORD0;};struct SVOut{float4 c : SV_Target0;};SVOut main(SVIn i){SVOut o;o.c = float4(i.c, 1.0f);return o;}";
            m_pipeline->m_shaderStages.push_back(LRhiShaderStage(LRhiShaderStage::Fragment, hlslToShader(fragmentHlsl, LShader::FragmentStage)));

            m_pipeline->m_vertexInputLayout.m_bindings.push_back(LRhiVertexInputBinding(5 * sizeof(float) ));
            m_pipeline->m_vertexInputLayout.m_attributes.push_back(LRhiVertexInputAttribute(0,0, LRhiVertexInputAttribute::Float2, 0));
            m_pipeline->m_vertexInputLayout.m_attributes.push_back(LRhiVertexInputAttribute(0,1, LRhiVertexInputAttribute::Float3, 2 * sizeof(float)));
            m_pipeline->m_shaderResourceBindings = m_srb;
            if(m_renderTarget != nullptr){
                m_pipeline->m_renderPassDesc = m_renderTarget->m_renderPassDesc;
            }else{
                lWarn() << "Null render target";
            }
            m_pipeline->create();

            std::shared_ptr<LRhiResourceUpdateBatch> resourceUpdates = m_rhi->newResourceUpdateBatch();
            resourceUpdates->uploadStaticBuffer(m_vbuf, vertexData);
            cb->resourceUpdate(resourceUpdates);
        }
        //![init-pipeline]

        //![init-matrix]
        if(m_renderTarget != nullptr){
            const LSize<int> outputSize = m_renderTarget->pixelSize();
            m_viewProjection = m_rhi->clipSpaceCorrMatrix();
            m_viewProjection.perspective(45.0f, outputSize.width() / (float) outputSize.height(), 0.01f, 1000.0f);
            m_viewProjection.translate(0, 0, -4);
        }else{
            lWarn() << "Null render target";
        }
        return true;
    }

    virtual void render(std::shared_ptr<LRhiCommandBuffer> cb) override{
        if(m_rhi != nullptr){
            std::shared_ptr<LRhiResourceUpdateBatch> resourceUpdates = m_rhi->newResourceUpdateBatch();
            m_rotation += 1.0f;
            LMatrix4x4 modelViewProjection = m_viewProjection;
            modelViewProjection.rotate(m_rotation, 0, 1, 0);
            resourceUpdates->updateDynamicBuffer(m_ubuf, 0, 64, modelViewProjection.constData());
            if(m_renderTarget != nullptr){
                //![render-1]
                //![render-pass]
                const LColor clearColor(102, 178, 0, 255);
                cb->beginPass(m_renderTarget, clearColor, { 1.0f, 0 }, resourceUpdates);

                cb->setGraphicsPipeline(m_pipeline);
                const LSize<int> outputSize = m_renderTarget->pixelSize();
                cb->setViewport(LRhiViewport(0, 0, outputSize.width(), outputSize.height()));
                cb->setShaderResources();
                const LRhiCommandBuffer::VertexInput vbufBinding(m_vbuf, 0);
                cb->setVertexInput(0, 1, &vbufBinding);
                cb->draw(3);

                cb->endPass();
            }else{
                lWarn() << "Null render target";
            }
        }else{
            lWarn() << "Null rhi";
        }
        update();
    }
};


class LRhiMainWindow : public LMainWindow
{
public:
    LRhiMainWindow(std::shared_ptr<LWidget> parent = nullptr, LFlags<LWindowType> f = 0):LMainWindow(parent, f) {
        m_leftMargin = m_rightMargin = m_topMargin = m_bottomMargin = 3;
    };
protected:
    virtual void initSpecific() override{
        std::shared_ptr<LVBoxLayout> layout = std::make_shared<LVBoxLayout>();
        setLayout(layout);

        std::shared_ptr<ExampleRhiWidget> rhiWidget = makeInit<ExampleRhiWidget>();
        rhiWidget->setSizePolicy(LSizePolicy(LSizePolicy::Expanding, LSizePolicy::Expanding));
        layout->addWidget(rhiWidget);
        setBaseSize(800, 500);
    }
private:
};

int main(int argc, char **argv)
{

#ifdef _WIN32
    LLoger::defaultLogEncode = GetACP() == CP_UTF8 ? "" : "gbk";
#else
    setlocale(LC_ALL, "");
    LLoger::defaultLogEncode = nl_langinfo(CODESET);
#endif
    std::shared_ptr<LApplication> app = makeInit<LApplication>(argc, argv);
    std::shared_ptr<LMainWindow> win = makeInit<LRhiMainWindow>(nullptr);
    win->show();
    return app->exec();
}
