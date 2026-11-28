#include "config.h"

namespace vl {

namespace {

const wchar_t* kSection = L"VpaperLite";

std::wstring ReadString(const std::wstring& file, const wchar_t* key, const wchar_t* fallback) {
    wchar_t buf[1024] = {0};
    GetPrivateProfileStringW(kSection, key, fallback, buf, 1024, file.c_str());
    return std::wstring(buf);
}

int ReadInt(const std::wstring& file, const wchar_t* key, int fallback, int lo, int hi) {
    int v = GetPrivateProfileIntW(kSection, key, fallback, file.c_str());
    return Clampi(v, lo, hi);
}

bool ReadBool(const std::wstring& file, const wchar_t* key, bool fallback) {
    std::wstring v = ReadString(file, key, fallback ? L"1" : L"0");
    return v == L"1" || v == L"true" || v == L"True" || v == L"yes";
}

void WriteString(const std::wstring& file, const wchar_t* key, const std::wstring& value) {
    WritePrivateProfileStringW(kSection, key, value.c_str(), file.c_str());
}

void WriteInt(const std::wstring& file, const wchar_t* key, int value) {
    wchar_t buf[32];
    swprintf_s(buf, L"%d", value);
    WritePrivateProfileStringW(kSection, key, buf, file.c_str());
}

} // namespace

bool LoadConfig(Config& cfg, std::wstring* warning) {
    std::wstring file = JoinPath(ExeDir(), L"config.ini");
    std::wstring dir = ExeDir();

    // Defaults point at the bundled sample avatars.
    cfg.sprite[0] = JoinPath(dir, L"assets\\mouth_closed_eye_open.png");
    cfg.sprite[1] = JoinPath(dir, L"assets\\mouth_open_eye_open.png");
    cfg.sprite[2] = JoinPath(dir, L"assets\\mouth_closed_eye_closed.png");
    cfg.sprite[3] = JoinPath(dir, L"assets\\mouth_open_eye_closed.png");

    if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) {
        if (warning) *warning = L"config.ini not found - defaults applied.";
        return false;
    }

    cfg.sprite[0] = ReadString(file, L"SpriteClosedEyeOpen", cfg.sprite[0].c_str());
    cfg.sprite[1] = ReadString(file, L"SpriteOpenEyeOpen", cfg.sprite[1].c_str());
    cfg.sprite[2] = ReadString(file, L"SpriteClosedEyeClosed", cfg.sprite[2].c_str());
    cfg.sprite[3] = ReadString(file, L"SpriteOpenEyeClosed", cfg.sprite[3].c_str());

    cfg.threshold    = ReadInt(file, L"Threshold", cfg.threshold, 0, 100);
    cfg.openDelayMs  = ReadInt(file, L"OpenDelayMs", cfg.openDelayMs, 0, 2000);
    cfg.closeDelayMs = ReadInt(file, L"CloseDelayMs", cfg.closeDelayMs, 0, 5000);
    cfg.audioBufferMs = ReadInt(file, L"AudioBufferMs", cfg.audioBufferMs, 10, 200);
    cfg.dimPercent   = ReadInt(file, L"DimPercent", cfg.dimPercent, 0, 90);
    cfg.jumpPx       = ReadInt(file, L"JumpPx", cfg.jumpPx, 0, 128);
    cfg.jumpMs       = ReadInt(file, L"JumpMs", cfg.jumpMs, 20, 2000);
    cfg.blinkMinMs   = ReadInt(file, L"BlinkMinMs", cfg.blinkMinMs, 200, 60000);
    cfg.blinkMaxMs   = ReadInt(file, L"BlinkMaxMs", cfg.blinkMaxMs, 200, 60000);
    if (cfg.blinkMaxMs < cfg.blinkMinMs) std::swap(cfg.blinkMinMs, cfg.blinkMaxMs);
    cfg.blinkMs      = ReadInt(file, L"BlinkMs", cfg.blinkMs, 20, 2000);

    cfg.spoutEnabled = ReadBool(file, L"SpoutEnabled", cfg.spoutEnabled);
    std::wstring name = ReadString(file, L"SpoutName", L"VpaperLite");
    cfg.spoutName = WideToUtf8(name);
    if (cfg.spoutName.empty()) cfg.spoutName = "VpaperLite";

    cfg.overlayEnabled      = ReadBool(file, L"OverlayEnabled", cfg.overlayEnabled);
    cfg.overlayTopmost      = ReadBool(file, L"OverlayTopmost", cfg.overlayTopmost);
    cfg.overlayClickThrough = ReadBool(file, L"OverlayClickThrough", cfg.overlayClickThrough);
    cfg.micDevice = ReadInt(file, L"MicDevice", cfg.micDevice, -1, 63);
    cfg.fps       = ReadInt(file, L"Fps", cfg.fps, 1, 120);
    cfg.canvasW   = ReadInt(file, L"CanvasW", cfg.canvasW, 64, 4096);
    cfg.canvasH   = ReadInt(file, L"CanvasH", cfg.canvasH, 64, 4096);
    return true;
}

bool SaveConfig(const Config& cfg, std::wstring* error) {
    std::wstring file = JoinPath(ExeDir(), L"config.ini");

    WriteString(file, L"SpriteClosedEyeOpen", cfg.sprite[0]);
    WriteString(file, L"SpriteOpenEyeOpen", cfg.sprite[1]);
    WriteString(file, L"SpriteClosedEyeClosed", cfg.sprite[2]);
    WriteString(file, L"SpriteOpenEyeClosed", cfg.sprite[3]);

    WriteInt(file, L"Threshold", cfg.threshold);
    WriteInt(file, L"OpenDelayMs", cfg.openDelayMs);
    WriteInt(file, L"CloseDelayMs", cfg.closeDelayMs);
    WriteInt(file, L"AudioBufferMs", cfg.audioBufferMs);
    WriteInt(file, L"DimPercent", cfg.dimPercent);
    WriteInt(file, L"JumpPx", cfg.jumpPx);
    WriteInt(file, L"JumpMs", cfg.jumpMs);
    WriteInt(file, L"BlinkMinMs", cfg.blinkMinMs);
    WriteInt(file, L"BlinkMaxMs", cfg.blinkMaxMs);
    WriteInt(file, L"BlinkMs", cfg.blinkMs);

    WriteString(file, L"SpoutEnabled", cfg.spoutEnabled ? L"1" : L"0");
    WriteString(file, L"SpoutName", Utf8ToWide(cfg.spoutName));
    WriteString(file, L"OverlayEnabled", cfg.overlayEnabled ? L"1" : L"0");
    WriteString(file, L"OverlayTopmost", cfg.overlayTopmost ? L"1" : L"0");
    WriteString(file, L"OverlayClickThrough", cfg.overlayClickThrough ? L"1" : L"0");
    WriteInt(file, L"MicDevice", cfg.micDevice);
    WriteInt(file, L"Fps", cfg.fps);
    WriteInt(file, L"CanvasW", cfg.canvasW);
    WriteInt(file, L"CanvasH", cfg.canvasH);

    if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) {
        if (error) *error = L"Could not write config.ini (check folder permissions).";
        return false;
    }
    return true;
}

} // namespace vl
