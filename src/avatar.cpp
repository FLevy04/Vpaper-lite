#include "avatar.h"

#include <cstdlib>
#include <cstring>
#include <ctime>

namespace vl {

namespace {
const float kPi = 3.14159265358979323846f;

uint64_t RandomBetween(uint64_t lo, uint64_t hi) {
    if (hi <= lo) return lo;
    return lo + (uint64_t)rand() % (hi - lo + 1);
}
} // namespace

bool Avatar::Load(const Config& cfg, std::wstring* error) {
    for (int i = 0; i < 4; ++i) {
        Image img;
        std::wstring err;
        if (!LoadPng(cfg.sprite[i], img, &err)) {
            if (i == 0) {
                if (error) *error = L"Primary sprite failed: " + err;
                return false;
            }
            // Missing secondary states reuse the primary sprite.
            img = sprites_[0];
        }
        sprites_[i] = std::move(img);
    }

    SetCanvas(cfg.canvasW, cfg.canvasH);
    srand((unsigned int)time(nullptr));
    level_ = 0.0f;
    dim_ = (float)cfg.dimPercent / 100.0f;
    mouth_ = false;
    eye_ = false;
    openSince_ = closeSince_ = blinkStart_ = jumpStart_ = 0;
    nextBlink_ = NowMs() + RandomBetween((uint64_t)cfg.blinkMinMs, (uint64_t)cfg.blinkMaxMs);
    needCompose_ = true;
    Compose(cfg, NowMs());
    needCompose_ = false;
    return true;
}

void Avatar::SetCanvas(int w, int h) {
    w_ = Clampi(w, 64, 4096);
    h_ = Clampi(h, 64, 4096);
    frame_.assign((size_t)w_ * h_, 0u);
    overlay_.assign((size_t)w_ * h_, 0u);
    needCompose_ = true;
}

void Avatar::Tick(const Config& cfg, float micLevel, uint64_t now,
                  MouthMode mouthMode, EyeMode eyeMode) {
    level_ += (micLevel - level_) * (micLevel > level_ ? 0.65f : 0.16f);
    level_ = Clampf(level_, 0.0f, 1.0f);

    const float on = (float)cfg.threshold / 100.0f;
    const float off = on * 0.62f; // hysteresis stops mouth chatter

    bool previousMouth = mouth_;
    bool previousEye = eye_;
    if (mouthMode == MouthMode::ForceOpen) {
        mouth_ = true;
        openSince_ = closeSince_ = 0;
    } else if (mouthMode == MouthMode::ForceClosed) {
        mouth_ = false;
        openSince_ = closeSince_ = 0;
    } else if (!mouth_) {
        if (level_ >= on) {
            if (openSince_ == 0) openSince_ = now;
            if (now - openSince_ >= (uint64_t)cfg.openDelayMs) {
                mouth_ = true;
                openSince_ = 0;
            }
        } else {
            openSince_ = 0;
        }
    } else {
        if (level_ <= off) {
            if (closeSince_ == 0) closeSince_ = now;
            if (now - closeSince_ >= (uint64_t)cfg.closeDelayMs) {
                mouth_ = false;
                closeSince_ = 0;
            }
        } else {
            closeSince_ = 0;
        }
    }

    if (mouth_ != previousMouth) needCompose_ = true;
    if (mouth_ && !previousMouth) jumpStart_ = now;

    if (eyeMode == EyeMode::ForceClosed) {
        eye_ = true;
        blinkStart_ = 0;
    } else {
        if (eye_ && blinkStart_ != 0 && now - blinkStart_ >= (uint64_t)cfg.blinkMs) {
            eye_ = false;
            blinkStart_ = 0;
        }
        if (!eye_ && now >= nextBlink_) {
            eye_ = true;
            blinkStart_ = now;
            nextBlink_ = now + RandomBetween((uint64_t)cfg.blinkMinMs, (uint64_t)cfg.blinkMaxMs);
        }
    }

    if (eye_ != previousEye) needCompose_ = true;
    if (jumpStart_ != 0) needCompose_ = true;

    const float dimTarget = mouth_ ? 0.0f : (float)cfg.dimPercent / 100.0f;
    float dimDelta = dimTarget - dim_;
    if (fabsf(dimDelta) < 0.001f) {
        dim_ = dimTarget; // snap so idle stops recompositing forever
    } else {
        dim_ += dimDelta * 0.22f;
        needCompose_ = true;
    }

    if (needCompose_) {
        Compose(cfg, now);
        needCompose_ = false;
    }
}

void Avatar::Compose(const Config& cfg, uint64_t now) {
    std::fill(frame_.begin(), frame_.end(), 0u);

    const int index = (eye_ ? 2 : 0) + (mouth_ ? 1 : 0);
    const Image& img = sprites_[index];
    if (!img.Valid()) return;

    int dy = 0;
    if (jumpStart_ != 0) {
        float t = (float)(now - jumpStart_) / (float)cfg.jumpMs;
        if (t >= 0.0f && t < 1.0f)
            dy = -(int)(cfg.jumpPx * sinf(kPi * t));
        else
            jumpStart_ = 0;
    }

    const int ox = (w_ - img.w) / 2;
    const int oy = (h_ - img.h) / 2 + dy;
    // Integer multiplier avoids three float conversions per pixel.
    const int bright256 = Clampi((int)((1.0f - dim_) * 256.0f + 0.5f), 0, 256);

    for (int y = 0; y < img.h; ++y) {
        int dstY = oy + y;
        if (dstY < 0 || dstY >= h_) continue;
        const uint32_t* srcRow = img.px.data() + (size_t)y * img.w;
        uint32_t* dstRow = frame_.data() + (size_t)dstY * w_;
        for (int x = 0; x < img.w; ++x) {
            int dstX = ox + x;
            if (dstX < 0 || dstX >= w_) continue;
            uint32_t s = srcRow[x];
            uint8_t sa = (uint8_t)(s >> 24);
            if (sa == 0) continue;

            uint8_t sr = (uint8_t)((((s >> 16) & 0xFF) * bright256) >> 8);
            uint8_t sg = (uint8_t)((((s >> 8) & 0xFF) * bright256) >> 8);
            uint8_t sb = (uint8_t)(((s & 0xFF) * bright256) >> 8);

            uint32_t d = dstRow[dstX];
            uint8_t da = (uint8_t)(d >> 24);
            if (da == 0) {
                dstRow[dstX] = ((uint32_t)sa << 24) | ((uint32_t)sr << 16) |
                               ((uint32_t)sg << 8) | sb;
                continue;
            }

            float a1 = sa / 255.0f, a0 = da / 255.0f;
            float ao = a1 + a0 * (1.0f - a1);
            if (ao <= 0.0f) { dstRow[dstX] = 0; continue; }
            float wr = a1 / ao, wd = a0 * (1.0f - a1) / ao;
            uint8_t r = (uint8_t)Clampf(sr * wr + ((d >> 16) & 0xFF) * wd, 0.0f, 255.0f);
            uint8_t g = (uint8_t)Clampf(sg * wr + ((d >> 8) & 0xFF) * wd, 0.0f, 255.0f);
            uint8_t b = (uint8_t)Clampf(sb * wr + (d & 0xFF) * wd, 0.0f, 255.0f);
            dstRow[dstX] = ((uint32_t)(ao * 255.0f) << 24) | ((uint32_t)r << 16) |
                           ((uint32_t)g << 8) | b;
        }
    }

    // Layered windows require premultiplied alpha.
    overlay_.resize(frame_.size());
    for (size_t i = 0; i < frame_.size(); ++i) {
        uint32_t p = frame_[i];
        uint32_t a = p >> 24;
        uint32_t r = ((p >> 16) & 0xFF) * a / 255;
        uint32_t g = ((p >> 8) & 0xFF) * a / 255;
        uint32_t b = (p & 0xFF) * a / 255;
        overlay_[i] = (a << 24) | (r << 16) | (g << 8) | b;
    }
    ++frameSerial_;
}

std::vector<uint32_t> Avatar::MakePreview(int w, int h) const {
    w = Clampi(w, 1, 2048);
    h = Clampi(h, 1, 2048);
    std::vector<uint32_t> out((size_t)w * h);
    for (int y = 0; y < h; ++y) {
        int sy = (int)((int64_t)y * h_ / h);
        for (int x = 0; x < w; ++x) {
            int sx = (int)((int64_t)x * w_ / w);
            uint32_t d = (((x / 16) + (y / 16)) & 1) ? 0xFF333940u : 0xFF252A31u;
            uint32_t s = frame_[(size_t)sy * w_ + sx];
            uint32_t a = s >> 24;
            if (a) {
                // d has alpha 255; integer blend of s over d.
                uint32_t ia = 255 - a;
                uint32_t r = (((s >> 16) & 0xFF) * a + ((d >> 16) & 0xFF) * ia) / 255;
                uint32_t g = (((s >> 8) & 0xFF) * a + ((d >> 8) & 0xFF) * ia) / 255;
                uint32_t b = ((s & 0xFF) * a + (d & 0xFF) * ia) / 255;
                d = 0xFF000000u | (r << 16) | (g << 8) | b;
            }
            out[(size_t)y * w + x] = d;
        }
    }
    return out;
}

} // namespace vl
