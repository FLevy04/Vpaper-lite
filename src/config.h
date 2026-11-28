#pragma once
#include "common.h"

namespace vl {

struct Config {
    // Index 0 = mouth closed + eye open, 1 = mouth open + eye open,
    // 2 = mouth closed + eye closed, 3 = mouth open + eye closed.
    std::wstring sprite[4];

    int threshold       = 25;   // 0..100 percent of normalized mic level
    int openDelayMs     = 90;   // sustain above threshold before opening
    int closeDelayMs    = 260;  // sustain below hysteresis before closing
    int audioBufferMs   = 40;   // waveIn buffer length: the real capture latency
    int dimPercent      = 22;   // darkening applied while mouth is closed
    int jumpPx          = 12;   // upward jump when speech starts
    int jumpMs          = 190;  // jump duration
    int blinkMinMs      = 3200; // random blink interval lower bound
    int blinkMaxMs      = 6200; // random blink interval upper bound
    int blinkMs         = 130;  // eye-closed duration

    bool spoutEnabled   = true;
    std::string spoutName = "VpaperLite";
    bool overlayEnabled = true;
    bool overlayTopmost = true;
    bool overlayClickThrough = false;
    int micDevice       = -1;   // -1 = default input device
    int fps             = 30;
    int canvasW         = 512;
    int canvasH         = 512;
};

bool LoadConfig(Config& cfg, std::wstring* warning);
bool SaveConfig(const Config& cfg, std::wstring* error);

} // namespace vl
