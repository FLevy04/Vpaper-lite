#include "spout_output.h"

#include <cstring>

namespace vl {

template <class T> static void SafeRelease(T*& p) {
    if (p) { p->Release(); p = nullptr; }
}

bool SpoutOutput::Init(std::wstring* error) {
    Shutdown();
    lastError_.clear();

    auto fail = [&](const std::wstring& msg) {
        Shutdown();
        lastError_ = WideToUtf8(msg); // set after Shutdown so it survives
        if (error) *error = msg;
        return false;
    };

    // The exe imports SpoutDX.dll, so a package built without the DLLs beside
    // the executable never gets this far. A stale or wrong-architecture copy
    // does, and the loader error is the only clue worth showing - report which
    // file is wrong instead of a generic "Spout unavailable".
    if (HMODULE probe = LoadLibraryW(L"SpoutDX.dll")) {
        FreeLibrary(probe);
    } else {
        const DWORD code = GetLastError();
        wchar_t msg[512];
        swprintf_s(msg, 512,
                   L"SpoutDX.dll failed to load (error %lu). Copy the DLLs from "
                   L"third_party\\spout\\bin next to %s.",
                   (unsigned long)code, ExeDir().c_str());
        return fail(msg);
    }

    // Some machines have no working hardware D3D11 driver; WARP still shares
    // textures with Spout, so a software device is better than no sender.
    const D3D_DRIVER_TYPE drivers[] = { D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP };
    HRESULT hr = E_FAIL;
    for (D3D_DRIVER_TYPE driver : drivers) {
        D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
        hr = D3D11CreateDevice(nullptr, driver, nullptr, 0, nullptr, 0,
                               D3D11_SDK_VERSION, &dev_, &level, &ctx_);
        if (SUCCEEDED(hr)) break;
        SafeRelease(dev_);
        SafeRelease(ctx_);
    }
    if (FAILED(hr)) {
        wchar_t msg[256];
        swprintf_s(msg, 256, L"DirectX 11 device unavailable (0x%08lX).",
                   (unsigned long)hr);
        return fail(msg);
    }

    sender_ = new (std::nothrow) spoutDX();
    if (!sender_ || !sender_->OpenDirectX11(dev_)) {
        return fail(L"Spout DX11 sender could not be initialized.");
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

bool SpoutOutput::ReopenSender() {
    // Release the old sender first so its (possibly lost) registration is torn
    // down and the name can be re-registered cleanly. The D3D11 device and the
    // shared/staging textures stay intact; only the sender object is rebuilt.
    if (sender_) {
        sender_->ReleaseSender();
        delete sender_;
        sender_ = nullptr;
    }
    sender_ = new (std::nothrow) spoutDX();
    if (!sender_ || !sender_->OpenDirectX11(dev_)) {
        if (sender_) { delete sender_; sender_ = nullptr; }
        lastError_ = "Spout DX11 sender could not be re-initialized.";
        return false;
    }
    // Force SetSenderName to run again on the next Send.
    lastName_.clear();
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

    // Self-heal against Spout's cold-start quirk: when this app is the first
    // Spout sender of a session, Spout can create the sender-name map in a state
    // that drops the first registration - the sender sends fine but never
    // appears for receivers. Detect it (our name is missing from the registry)
    // and rebuild the sender once. On the retry the map already exists, so the
    // registration lands and OBS sees the sender.
    if (!recovered_ && sender_->GetSenderIndex(name.c_str()) < 0) {
        if (ReopenSender()) {
            sender_->SetSenderName(name.c_str());
            lastName_ = name;
            if (!sender_->SendTexture(shared_)) {
                lastError_ = "Spout rejected the texture after recovery";
                recovered_ = true; // only one attempt per session
                return false;
            }
        }
        recovered_ = true; // one attempt regardless of outcome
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
    recovered_ = false;
}

} // namespace vl
