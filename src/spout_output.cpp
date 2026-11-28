#include "spout_output.h"

#include <cstring>

namespace vl {

template <class T> static void SafeRelease(T*& p) {
    if (p) { p->Release(); p = nullptr; }
}

bool SpoutOutput::Init(std::wstring* error) {
    Shutdown();

    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
                                   nullptr, 0, D3D11_SDK_VERSION, &dev_, &level, &ctx_);
    if (FAILED(hr)) {
        if (error) *error = L"DirectX 11 hardware device unavailable (Spout disabled).";
        Shutdown();
        return false;
    }

    sender_ = new (std::nothrow) spoutDX();
    if (!sender_ || !sender_->OpenDirectX11(dev_)) {
        if (error) *error = L"Spout DX11 sender could not be initialized.";
        Shutdown();
        return false;
    }

    ready_ = true;
    return true;
}

bool SpoutOutput::EnsureTextures(int w, int h) {
    if (shared_ && staging_ && texW_ == w && texH_ == h) return true;

    SafeRelease(shared_);
    SafeRelease(staging_);
    texW_ = texH_ = 0;

    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = (UINT)w;
    desc.Height = (UINT)h;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    desc.MiscFlags = D3D11_RESOURCE_MISC_SHARED;

    HRESULT hr = dev_->CreateTexture2D(&desc, nullptr, &shared_);
    if (FAILED(hr)) {
        lastError_ = "Could not create shared texture";
        return false;
    }

    D3D11_TEXTURE2D_DESC sd = desc;
    sd.Usage = D3D11_USAGE_STAGING;
    sd.BindFlags = 0;
    sd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    sd.MiscFlags = 0;
    hr = dev_->CreateTexture2D(&sd, nullptr, &staging_);
    if (FAILED(hr)) {
        lastError_ = "Could not create staging texture";
        SafeRelease(shared_);
        return false;
    }

    texW_ = w;
    texH_ = h;
    return true;
}

bool SpoutOutput::Send(const uint32_t* rgba, int w, int h, const std::string& name) {
    if (!ready_ || !dev_ || !ctx_ || !sender_ || !rgba || w <= 0 || h <= 0) return false;
    if (!EnsureTextures(w, h)) return false;

    if (name != lastName_) {
        sender_->SetSenderName(name.c_str());
        lastName_ = name;
    }

    D3D11_MAPPED_SUBRESOURCE mapped = {};
    // Staging textures require MAP_WRITE (WRITE_DISCARD is for DYNAMIC textures).
    HRESULT hr = ctx_->Map(staging_, 0, D3D11_MAP_WRITE, 0, &mapped);
    if (FAILED(hr)) {
        lastError_ = "Could not map staging texture";
        return false;
    }
    // frame_ stores R in bits 16-23 (little-endian memory B,G,R,A), but the
    // shared texture is R8G8B8A8, so swap the red/blue bytes while copying.
    const BYTE* src = (const BYTE*)rgba;
    BYTE* dst = (BYTE*)mapped.pData;
    const size_t rowBytes = (size_t)w * 4;
    for (int y = 0; y < h; ++y) {
        const BYTE* s = src + (size_t)y * rowBytes;
        BYTE* d = dst + (size_t)y * mapped.RowPitch;
        for (int x = 0; x < w; ++x) {
            d[0] = s[2];
            d[1] = s[1];
            d[2] = s[0];
            d[3] = s[3];
            s += 4;
            d += 4;
        }
    }
    ctx_->Unmap(staging_, 0);
    ctx_->CopyResource(shared_, staging_);

    if (!sender_->SendTexture(shared_)) {
        lastError_ = "Spout rejected the texture";
        return false;
    }
    lastError_.clear();
    return true;
}

void SpoutOutput::Shutdown() {
    SafeRelease(shared_);
    SafeRelease(staging_);
    if (sender_) {
        sender_->ReleaseSender();
        delete sender_;
        sender_ = nullptr;
    }
    SafeRelease(ctx_);
    SafeRelease(dev_);
    texW_ = texH_ = 0;
    lastName_.clear();
    ready_ = false;
}

} // namespace vl
