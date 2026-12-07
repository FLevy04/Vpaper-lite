#include "renderer.h"
#include "SpoutDX.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include <d3dcompiler.h>
#include <algorithm>
#include <cstring>

struct Vertex {
    float x, y;
    float u, v;
};

struct alignas(16) SpriteCB {
    float scaleX;
    float scaleY;
    float offsetX;
    float offsetY;
    float brightness;
    float pad[3];
};

struct D3D11Renderer::SpoutImpl {
    spoutDX sender;
    bool opened = false;
};

static const char* g_vsCode = R"(
cbuffer SpriteCB : register(b0) {
    float2 scale;
    float2 offset;
    float brightness;
    float3 pad;
};
struct VS_IN {
    float2 pos : POSITION;
    float2 uv  : TEXCOORD0;
};
struct PS_IN {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};
PS_IN main(VS_IN input) {
    PS_IN output;
    output.pos = float4(input.pos * scale + offset, 0.0f, 1.0f);
    output.uv = input.uv;
    return output;
}
)";

static const char* g_psCode = R"(
cbuffer SpriteCB : register(b0) {
    float2 scale;
    float2 offset;
    float brightness;
    float3 pad;
};
Texture2D tex0 : register(t0);
SamplerState samp0 : register(s0);
struct PS_IN {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};
float4 main(PS_IN input) : SV_TARGET {
    float4 col = tex0.Sample(samp0, input.uv);
    col.rgb *= brightness;
    return col;
}
)";

bool D3D11Renderer::Init(HWND hwnd, int width, int height) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = width;
    sd.BufferDesc.Height = height;
    sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT createDeviceFlags = 0;
    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[2] = {
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_0,
    };

    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, createDeviceFlags,
        featureLevelArray, 2, D3D11_SDK_VERSION, &sd,
        &m_swapChain, &m_device, &featureLevel, &m_context
    );
    if (FAILED(hr)) {
        hr = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, createDeviceFlags,
            featureLevelArray, 2, D3D11_SDK_VERSION, &sd,
            &m_swapChain, &m_device, &featureLevel, &m_context
        );
        if (FAILED(hr)) return false;
    }

    ID3D11Texture2D* pBackBuffer = nullptr;
    m_swapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    if (pBackBuffer) {
        m_device->CreateRenderTargetView(pBackBuffer, nullptr, &m_mainRTV);
        pBackBuffer->Release();
    }

    if (!CreateShadersAndQuad()) return false;

    m_spout = new SpoutImpl();
    if (m_spout->sender.OpenDirectX11(m_device)) {
        m_spout->opened = true;
    }

    return true;
}

void D3D11Renderer::Shutdown() {
    if (m_spout) {
        if (m_spoutActive) {
            m_spout->sender.ReleaseSender();
            m_spoutActive = false;
        }
        if (m_spout->opened) {
            m_spout->sender.CloseDirectX11();
        }
        delete m_spout;
        m_spout = nullptr;
    }

    for (int i = 0; i < STATE_COUNT; ++i) {
        m_states[i].Release();
    }

    if (m_outputSRV) { m_outputSRV->Release(); m_outputSRV = nullptr; }
    if (m_outputRTV) { m_outputRTV->Release(); m_outputRTV = nullptr; }
    if (m_outputTex) { m_outputTex->Release(); m_outputTex = nullptr; }

    if (m_rasterState) { m_rasterState->Release(); m_rasterState = nullptr; }
    if (m_blendState) { m_blendState->Release(); m_blendState = nullptr; }
    if (m_sampler) { m_sampler->Release(); m_sampler = nullptr; }
    if (m_constantBuffer) { m_constantBuffer->Release(); m_constantBuffer = nullptr; }
    if (m_vertexBuffer) { m_vertexBuffer->Release(); m_vertexBuffer = nullptr; }
    if (m_inputLayout) { m_inputLayout->Release(); m_inputLayout = nullptr; }
    if (m_ps) { m_ps->Release(); m_ps = nullptr; }
    if (m_vs) { m_vs->Release(); m_vs = nullptr; }

    if (m_mainRTV) { m_mainRTV->Release(); m_mainRTV = nullptr; }
    if (m_swapChain) { m_swapChain->Release(); m_swapChain = nullptr; }
    if (m_context) { m_context->Release(); m_context = nullptr; }
    if (m_device) { m_device->Release(); m_device = nullptr; }
}

void D3D11Renderer::ResizeSwapChain(int width, int height) {
    if (!m_swapChain || width <= 0 || height <= 0) return;
    if (m_mainRTV) { m_mainRTV->Release(); m_mainRTV = nullptr; }
    m_swapChain->ResizeBuffers(0, (UINT)width, (UINT)height, DXGI_FORMAT_UNKNOWN, 0);
    ID3D11Texture2D* pBackBuffer = nullptr;
    m_swapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    if (pBackBuffer) {
        m_device->CreateRenderTargetView(pBackBuffer, nullptr, &m_mainRTV);
        pBackBuffer->Release();
    }
}

bool D3D11Renderer::EnsureOutputRenderTarget(int width, int height) {
    if (width <= 0 || height <= 0) return false;
    if (m_outputTex && m_outWidth == width && m_outHeight == height) return true;

    if (m_outputSRV) { m_outputSRV->Release(); m_outputSRV = nullptr; }
    if (m_outputRTV) { m_outputRTV->Release(); m_outputRTV = nullptr; }
    if (m_outputTex) { m_outputTex->Release(); m_outputTex = nullptr; }

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = (UINT)width;
    desc.Height = (UINT)height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    desc.MiscFlags = D3D11_RESOURCE_MISC_SHARED;

    if (FAILED(m_device->CreateTexture2D(&desc, nullptr, &m_outputTex))) return false;
    if (FAILED(m_device->CreateRenderTargetView(m_outputTex, nullptr, &m_outputRTV))) return false;
    if (FAILED(m_device->CreateShaderResourceView(m_outputTex, nullptr, &m_outputSRV))) return false;

    m_outWidth = width;
    m_outHeight = height;
    return true;
}

bool D3D11Renderer::CreateShadersAndQuad() {
    ID3DBlob* vsBlob = nullptr;
    ID3DBlob* psBlob = nullptr;
    ID3DBlob* errBlob = nullptr;

    if (FAILED(D3DCompile(g_vsCode, strlen(g_vsCode), nullptr, nullptr, nullptr, "main", "vs_4_0", 0, 0, &vsBlob, &errBlob))) {
        if (errBlob) errBlob->Release();
        return false;
    }
    if (FAILED(m_device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &m_vs))) {
        vsBlob->Release();
        return false;
    }

    D3D11_INPUT_ELEMENT_DESC layout[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    if (FAILED(m_device->CreateInputLayout(layout, 2, vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), &m_inputLayout))) {
        vsBlob->Release();
        return false;
    }
    vsBlob->Release();

    if (FAILED(D3DCompile(g_psCode, strlen(g_psCode), nullptr, nullptr, nullptr, "main", "ps_4_0", 0, 0, &psBlob, &errBlob))) {
        if (errBlob) errBlob->Release();
        return false;
    }
    if (FAILED(m_device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &m_ps))) {
        psBlob->Release();
        return false;
    }
    psBlob->Release();

    Vertex quad[6] = {
        { -1.0f,  1.0f, 0.0f, 0.0f },
        {  1.0f,  1.0f, 1.0f, 0.0f },
        { -1.0f, -1.0f, 0.0f, 1.0f },
        {  1.0f,  1.0f, 1.0f, 0.0f },
        {  1.0f, -1.0f, 1.0f, 1.0f },
        { -1.0f, -1.0f, 0.0f, 1.0f },
    };

    D3D11_BUFFER_DESC vbd{};
    vbd.Usage = D3D11_USAGE_IMMUTABLE;
    vbd.ByteWidth = sizeof(quad);
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA initData{ quad, 0, 0 };
    if (FAILED(m_device->CreateBuffer(&vbd, &initData, &m_vertexBuffer))) return false;

    D3D11_BUFFER_DESC cbd{};
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.ByteWidth = sizeof(SpriteCB);
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(m_device->CreateBuffer(&cbd, nullptr, &m_constantBuffer))) return false;

    D3D11_SAMPLER_DESC sampDesc{};
    sampDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    if (FAILED(m_device->CreateSamplerState(&sampDesc, &m_sampler))) return false;

    D3D11_BLEND_DESC blendDesc{};
    blendDesc.RenderTarget[0].BlendEnable = TRUE;
    blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(m_device->CreateBlendState(&blendDesc, &m_blendState))) return false;

    D3D11_RASTERIZER_DESC rastDesc{};
    rastDesc.FillMode = D3D11_FILL_SOLID;
    rastDesc.CullMode = D3D11_CULL_NONE;
    if (FAILED(m_device->CreateRasterizerState(&rastDesc, &m_rasterState))) return false;

    return true;
}

bool D3D11Renderer::LoadStateImage(int stateIndex, const std::string& utf8Path) {
    if (stateIndex < 0 || stateIndex >= STATE_COUNT) return false;
    m_states[stateIndex].Release();
    if (utf8Path.empty()) return false;

    int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8Path.c_str(), -1, nullptr, 0);
    std::wstring wpath(wlen, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8Path.c_str(), -1, wpath.data(), wlen);

    FILE* f = _wfopen(wpath.c_str(), L"rb");
    if (!f) return false;

    int w = 0, h = 0, channels = 0;
    unsigned char* pixels = stbi_load_from_file(f, &w, &h, &channels, 4);
    fclose(f);
    if (!pixels) return false;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = (UINT)w;
    desc.Height = (UINT)h;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA subData{};
    subData.pSysMem = pixels;
    subData.SysMemPitch = (UINT)(w * 4);

    ID3D11Texture2D* tex = nullptr;
    ID3D11ShaderResourceView* srv = nullptr;
    HRESULT hr = m_device->CreateTexture2D(&desc, &subData, &tex);
    stbi_image_free(pixels);

    if (FAILED(hr) || !tex) return false;
    hr = m_device->CreateShaderResourceView(tex, nullptr, &srv);
    if (FAILED(hr) || !srv) {
        tex->Release();
        return false;
    }

    m_states[stateIndex].texture = tex;
    m_states[stateIndex].srv = srv;
    m_states[stateIndex].width = w;
    m_states[stateIndex].height = h;
    m_states[stateIndex].loaded = true;
    return true;
}

void D3D11Renderer::UnloadStateImage(int stateIndex) {
    if (stateIndex >= 0 && stateIndex < STATE_COUNT) {
        m_states[stateIndex].Release();
    }
}

bool D3D11Renderer::IsStateLoaded(int stateIndex) const {
    if (stateIndex < 0 || stateIndex >= STATE_COUNT) return false;
    return m_states[stateIndex].loaded;
}

int D3D11Renderer::GetActiveTextureIndex(int desiredState) const {
    if (desiredState >= 0 && desiredState < STATE_COUNT && m_states[desiredState].loaded) {
        return desiredState;
    }
    if (desiredState == STATE_EYES_CLOSED_MOUTH_OPEN) {
        if (m_states[STATE_EYES_OPEN_MOUTH_OPEN].loaded) return STATE_EYES_OPEN_MOUTH_OPEN;
        if (m_states[STATE_EYES_CLOSED_MOUTH_CLOSED].loaded) return STATE_EYES_CLOSED_MOUTH_CLOSED;
    } else if (desiredState == STATE_EYES_CLOSED_MOUTH_CLOSED) {
        if (m_states[STATE_EYES_OPEN_MOUTH_CLOSED].loaded) return STATE_EYES_OPEN_MOUTH_CLOSED;
    } else if (desiredState == STATE_EYES_OPEN_MOUTH_OPEN) {
        if (m_states[STATE_EYES_OPEN_MOUTH_CLOSED].loaded) return STATE_EYES_OPEN_MOUTH_CLOSED;
    }
    for (int i = 0; i < STATE_COUNT; ++i) {
        if (m_states[i].loaded) return i;
    }
    return -1;
}

void D3D11Renderer::UpdateSpoutSender(const std::string& senderName, bool enabled) {
    if (!m_spout || !m_spout->opened) return;

    if (!enabled) {
        if (m_spoutActive) {
            m_spout->sender.ReleaseSender();
            m_spoutActive = false;
        }
        return;
    }

    std::string targetName = senderName.empty() ? "V-PaperLite" : senderName;
    if (!m_spoutActive || m_currentSpoutName != targetName) {
        if (m_spoutActive) {
            m_spout->sender.ReleaseSender();
        }
        m_spout->sender.SetSenderName(targetName.c_str());
        m_currentSpoutName = targetName;
        m_spoutActive = true;
    }
}

void D3D11Renderer::RenderAvatarOffscreen(
    int stateIndex,
    float brightness,
    float scale,
    float offsetX,
    float offsetY,
    float jumpOffsetPx,
    bool spoutEnabled,
    const std::string& spoutName
) {
    if (!m_outputRTV || m_outWidth <= 0 || m_outHeight <= 0) return;

    const float clearTransparent[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    m_context->OMSetRenderTargets(1, &m_outputRTV, nullptr);
    m_context->ClearRenderTargetView(m_outputRTV, clearTransparent);

    D3D11_VIEWPORT vp{};
    vp.Width = (float)m_outWidth;
    vp.Height = (float)m_outHeight;
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    m_context->RSSetViewports(1, &vp);

    int texIdx = GetActiveTextureIndex(stateIndex);
    if (texIdx >= 0) {
        const SpriteTexture& st = m_states[texIdx];

        float imgAspect = (float)st.width / (float)(std::max)(1, st.height);
        float outAspect = (float)m_outWidth / (float)(std::max)(1, m_outHeight);

        float sx = scale;
        float sy = scale;
        if (imgAspect > outAspect) {
            sy = scale * (outAspect / imgAspect);
        } else {
            sx = scale * (imgAspect / outAspect);
        }

        float ndcOffsetX = (offsetX / (float)m_outWidth) * 2.0f;
        float ndcOffsetY = ((offsetY + jumpOffsetPx) / (float)m_outHeight) * 2.0f;

        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (SUCCEEDED(m_context->Map(m_constantBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            auto* cb = static_cast<SpriteCB*>(mapped.pData);
            cb->scaleX = sx;
            cb->scaleY = sy;
            cb->offsetX = ndcOffsetX;
            cb->offsetY = ndcOffsetY;
            cb->brightness = brightness;
            m_context->Unmap(m_constantBuffer, 0);
        }

        UINT stride = sizeof(Vertex);
        UINT offset = 0;
        float blendFactor[4] = { 0, 0, 0, 0 };

        m_context->IASetInputLayout(m_inputLayout);
        m_context->IASetVertexBuffers(0, 1, &m_vertexBuffer, &stride, &offset);
        m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        m_context->VSSetShader(m_vs, nullptr, 0);
        m_context->VSSetConstantBuffers(0, 1, &m_constantBuffer);
        m_context->PSSetShader(m_ps, nullptr, 0);
        m_context->PSSetConstantBuffers(0, 1, &m_constantBuffer);
        m_context->PSSetShaderResources(0, 1, &st.srv);
        m_context->PSSetSamplers(0, 1, &m_sampler);

        m_context->OMSetBlendState(m_blendState, blendFactor, 0xFFFFFFFF);
        m_context->RSSetState(m_rasterState);

        m_context->Draw(6, 0);

        ID3D11ShaderResourceView* nullSRV = nullptr;
        m_context->PSSetShaderResources(0, 1, &nullSRV);
    }

    ID3D11RenderTargetView* nullRTV = nullptr;
    m_context->OMSetRenderTargets(1, &nullRTV, nullptr);

    UpdateSpoutSender(spoutName, spoutEnabled);
    if (spoutEnabled && m_spoutActive && m_outputTex) {
        m_spout->sender.SendTexture(m_outputTex);
    }
}

void D3D11Renderer::BeginMainFrame(const float clearColor[4]) {
    m_context->OMSetRenderTargets(1, &m_mainRTV, nullptr);
    m_context->ClearRenderTargetView(m_mainRTV, clearColor);
}

void D3D11Renderer::EndMainFrame(bool vsync) {
    m_swapChain->Present(vsync ? 1 : 0, 0);
}
