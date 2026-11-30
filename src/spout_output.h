#pragma once
#include "common.h"
#include <d3d11.h>

#ifndef SPOUT_IMPORT_DLL
#define SPOUT_IMPORT_DLL
#endif
#include "SpoutDX.h"

namespace vl {

// Sends the RGBA frame to Spout as a shared DX11 texture with alpha intact.
class SpoutOutput {
public:
    ~SpoutOutput() { Shutdown(); }

    bool Init(std::wstring* error);
    bool Send(const uint32_t* rgba, int w, int h, const std::string& name);
    void Shutdown();
    bool Ready() const { return ready_; }
    std::string Name() const {
        const char* n = sender_ ? sender_->GetName() : nullptr;
        return n ? n : std::string();
    }
    const std::string& LastError() const { return lastError_; }

private:
    bool EnsureTextures(int w, int h);
    bool ReopenSender();

    ID3D11Device* dev_ = nullptr;
    ID3D11DeviceContext* ctx_ = nullptr;
    ID3D11Texture2D* shared_ = nullptr;
    ID3D11Texture2D* staging_ = nullptr;
    spoutDX* sender_ = nullptr;
    int texW_ = 0, texH_ = 0;
    std::string lastName_;
    std::string lastError_;
    bool ready_ = false;
    // Set once a cold-start sender registration has been recovered, so we only
    // pay the re-create cost once per session instead of every frame.
    bool recovered_ = false;
};

} // namespace vl
