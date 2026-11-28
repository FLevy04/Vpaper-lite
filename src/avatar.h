#pragma once
#include "common.h"
#include "config.h"
#include "image.h"

namespace vl {

enum class MouthMode { Auto, ForceOpen, ForceClosed };
enum class EyeMode { Auto, ForceClosed };

class Avatar {
public:
    bool Load(const Config& cfg, std::wstring* error);
    void SetCanvas(int w, int h);
    void Tick(const Config& cfg, float micLevel, uint64_t now,
              MouthMode mouthMode, EyeMode eyeMode);

    const std::vector<uint32_t>& Rgba() const { return frame_; }
    const std::vector<uint32_t>& Overlay() const { return overlay_; }
    std::vector<uint32_t> MakePreview(int w, int h) const;

    bool MouthOpen() const { return mouth_; }
    bool EyeClosed() const { return eye_; }
    float SmoothedLevel() const { return level_; }
    int Width() const { return w_; }
    int Height() const { return h_; }
    // Incremented only when pixels actually change, so the caller can skip
    // texture uploads / layered-window updates while the avatar is idle.
    uint64_t FrameSerial() const { return frameSerial_; }

private:
    void Compose(const Config& cfg, uint64_t now);

    Image sprites_[4];
    std::vector<uint32_t> frame_;
    std::vector<uint32_t> overlay_;
    int w_ = 512, h_ = 512;
    float level_ = 0.0f;
    float dim_ = 0.0f;
    bool mouth_ = false;
    bool eye_ = false;
    uint64_t openSince_ = 0;
    uint64_t closeSince_ = 0;
    uint64_t blinkStart_ = 0;
    uint64_t nextBlink_ = 0;
    uint64_t jumpStart_ = 0;
    uint64_t frameSerial_ = 0;
    bool needCompose_ = true;
};

} // namespace vl
