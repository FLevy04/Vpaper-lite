#pragma once
#include <d3d11.h>
#include <string>
#include "config.h"

struct SpriteTexture {
    ID3D11Texture2D* texture = nullptr;
    ID3D11ShaderResourceView* srv = nullptr;
    int width = 0;
    int height = 0;
    bool loaded = false;

    void Release() {
        if (srv) { srv->Release(); srv = nullptr; }
        if (texture) { texture->Release(); texture = nullptr; }
        width = 0;
        height = 0;
        loaded = false;
    }
};

class D3D11Renderer {
public:
    bool Init(HWND hwnd, int width, int height);
    void Shutdown();

    void ResizeSwapChain(int width, int height);
    bool EnsureOutputRenderTarget(int width, int height);

    bool LoadStateImage(int stateIndex, const std::string& utf8Path);
    void UnloadStateImage(int stateIndex);
    bool IsStateLoaded(int stateIndex) const;
    int GetActiveTextureIndex(int desiredState) const;

    // Renders the active PNG state to the offscreen transparent RGBA render target
    // and optionally sends it via Spout2 to OBS.
    void RenderAvatarOffscreen(
        int stateIndex,
        float brightness,
        float scale,
        float offsetX,
        float offsetY,
        float jumpOffsetPx,
        bool spoutEnabled,
        const std::string& spoutName
    );

    void BeginMainFrame(const float clearColor[4]);
    void EndMainFrame(bool vsync);

    ID3D11Device* GetDevice() const { return m_device; }
    ID3D11DeviceContext* GetContext() const { return m_context; }
    ID3D11ShaderResourceView* GetOutputSRV() const { return m_outputSRV; }
    int GetOutputWidth() const { return m_outWidth; }
    int GetOutputHeight() const { return m_outHeight; }
    bool IsSpoutActive() const { return m_spoutActive; }

private:
    bool CreateShadersAndQuad();
    void UpdateSpoutSender(const std::string& senderName, bool enabled);

    ID3D11Device* m_device = nullptr;
    ID3D11DeviceContext* m_context = nullptr;
    IDXGISwapChain* m_swapChain = nullptr;
    ID3D11RenderTargetView* m_mainRTV = nullptr;

    // Offscreen Render Target (sent to Spout2 & displayed in UI preview)
    ID3D11Texture2D* m_outputTex = nullptr;
    ID3D11RenderTargetView* m_outputRTV = nullptr;
    ID3D11ShaderResourceView* m_outputSRV = nullptr;
    int m_outWidth = 0;
    int m_outHeight = 0;

    // Pipeline objects for sprite rendering
    ID3D11VertexShader* m_vs = nullptr;
    ID3D11PixelShader* m_ps = nullptr;
    ID3D11InputLayout* m_inputLayout = nullptr;
    ID3D11Buffer* m_vertexBuffer = nullptr;
    ID3D11Buffer* m_constantBuffer = nullptr;
    ID3D11SamplerState* m_sampler = nullptr;
    ID3D11BlendState* m_blendState = nullptr;
    ID3D11RasterizerState* m_rasterState = nullptr;

    SpriteTexture m_states[STATE_COUNT];

    // Spout2 state
    struct SpoutImpl;
    SpoutImpl* m_spout = nullptr;
    bool m_spoutActive = false;
    std::string m_currentSpoutName;
};
