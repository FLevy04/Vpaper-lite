#pragma once
#include <string>
#include <fstream>
#include <sstream>
#include <algorithm>

enum AvatarState : int {
    STATE_EYES_OPEN_MOUTH_CLOSED = 0,   // Default / Idle
    STATE_EYES_CLOSED_MOUTH_CLOSED = 1, // Blink
    STATE_EYES_OPEN_MOUTH_OPEN = 2,     // Talking
    STATE_EYES_CLOSED_MOUTH_OPEN = 3,   // Talking + Blink
    STATE_COUNT = 4
};

struct AppConfig {
    // 4-State PNG paths (UTF-8)
    std::string imagePaths[STATE_COUNT] = { "", "", "", "" };

    // Output & Transform
    int outputWidth = 1024;
    int outputHeight = 1024;
    float spriteScale = 1.0f;
    float offsetX = 0.0f;
    float offsetY = 0.0f;

    // Jump Effect on Mouth Open
    bool jumpOnMouthOpen = true;
    bool continuousJump = false;    // If true, repeats jump while mouth stays open
    float jumpHeight = 28.0f;       // Jump height in pixels
    int jumpDurationMs = 220;       // Duration of one jump arc in ms

    // Microphone & Voice Detection
    std::string micDeviceName = ""; // Empty = System Default
    float micSensitivity = 0.04f;   // Volume threshold (0.002 - 0.400)
    float micGain = 1.0f;           // Gain multiplier (0.5 - 5.0)
    int mouthHoldMs = 130;          // Hold mouth open after sound drops

    // Auto-Blink
    bool autoBlink = true;
    float blinkMinIntervalSec = 2.0f;
    float blinkMaxIntervalSec = 5.5f;
    int blinkDurationMs = 120;

    // Idle State & Idle Darkstage
    bool idleDarkstage = true;
    float idleTimeoutSec = 5.0f;
    float darkstageDimPercent = 65.0f; // 0% = no dim, 100% = pitch black
    float darkstageFadeSpeed = 4.0f;

    // Spout2 Output (OBS Compatible)
    bool spoutEnabled = true;
    std::string spoutSenderName = "V-PaperLite";

    // Performance & Preview
    int targetFps = 60;             // 30, 60, 120
    int previewBgMode = 0;          // 0 = Checkerboard, 1 = Dark Solid, 2 = Green Screen
};

inline std::string TrimStr(const std::string& s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

inline void SaveConfig(const AppConfig& cfg, const std::string& filepath = "config.ini") {
    std::ofstream out(filepath, std::ios::trunc);
    if (!out.is_open()) return;

    out << "[Images]\n";
    out << "EyesOpenMouthClosed=" << cfg.imagePaths[0] << "\n";
    out << "EyesClosedMouthClosed=" << cfg.imagePaths[1] << "\n";
    out << "EyesOpenMouthOpen=" << cfg.imagePaths[2] << "\n";
    out << "EyesClosedMouthOpen=" << cfg.imagePaths[3] << "\n\n";

    out << "[Output]\n";
    out << "Width=" << cfg.outputWidth << "\n";
    out << "Height=" << cfg.outputHeight << "\n";
    out << "SpriteScale=" << cfg.spriteScale << "\n";
    out << "OffsetX=" << cfg.offsetX << "\n";
    out << "OffsetY=" << cfg.offsetY << "\n";
    out << "TargetFPS=" << cfg.targetFps << "\n";
    out << "PreviewBgMode=" << cfg.previewBgMode << "\n\n";

    out << "[JumpEffect]\n";
    out << "JumpOnMouthOpen=" << (cfg.jumpOnMouthOpen ? 1 : 0) << "\n";
    out << "ContinuousJump=" << (cfg.continuousJump ? 1 : 0) << "\n";
    out << "JumpHeight=" << cfg.jumpHeight << "\n";
    out << "JumpDurationMs=" << cfg.jumpDurationMs << "\n\n";

    out << "[Microphone]\n";
    out << "DeviceName=" << cfg.micDeviceName << "\n";
    out << "Sensitivity=" << cfg.micSensitivity << "\n";
    out << "Gain=" << cfg.micGain << "\n";
    out << "MouthHoldMs=" << cfg.mouthHoldMs << "\n\n";

    out << "[AutoBlink]\n";
    out << "Enabled=" << (cfg.autoBlink ? 1 : 0) << "\n";
    out << "MinIntervalSec=" << cfg.blinkMinIntervalSec << "\n";
    out << "MaxIntervalSec=" << cfg.blinkMaxIntervalSec << "\n";
    out << "DurationMs=" << cfg.blinkDurationMs << "\n\n";

    out << "[IdleDarkstage]\n";
    out << "Enabled=" << (cfg.idleDarkstage ? 1 : 0) << "\n";
    out << "TimeoutSec=" << cfg.idleTimeoutSec << "\n";
    out << "DimPercent=" << cfg.darkstageDimPercent << "\n";
    out << "FadeSpeed=" << cfg.darkstageFadeSpeed << "\n\n";

    out << "[Spout2]\n";
    out << "Enabled=" << (cfg.spoutEnabled ? 1 : 0) << "\n";
    out << "SenderName=" << cfg.spoutSenderName << "\n";
}

inline void LoadConfig(AppConfig& cfg, const std::string& filepath = "config.ini") {
    std::ifstream in(filepath);
    if (!in.is_open()) return;

    std::string line, section;
    while (std::getline(in, line)) {
        line = TrimStr(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') {
            section = line.substr(1, line.size() - 2);
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = TrimStr(line.substr(0, eq));
        std::string val = TrimStr(line.substr(eq + 1));

        try {
            if (section == "Images") {
                if (key == "EyesOpenMouthClosed") cfg.imagePaths[0] = val;
                else if (key == "EyesClosedMouthClosed") cfg.imagePaths[1] = val;
                else if (key == "EyesOpenMouthOpen") cfg.imagePaths[2] = val;
                else if (key == "EyesClosedMouthOpen") cfg.imagePaths[3] = val;
            } else if (section == "Output") {
                if (key == "Width") cfg.outputWidth = std::clamp(std::stoi(val), 128, 3840);
                else if (key == "Height") cfg.outputHeight = std::clamp(std::stoi(val), 128, 2160);
                else if (key == "SpriteScale") cfg.spriteScale = std::stof(val);
                else if (key == "OffsetX") cfg.offsetX = std::stof(val);
                else if (key == "OffsetY") cfg.offsetY = std::stof(val);
                else if (key == "TargetFPS") cfg.targetFps = std::clamp(std::stoi(val), 15, 144);
                else if (key == "PreviewBgMode") cfg.previewBgMode = std::clamp(std::stoi(val), 0, 2);
            } else if (section == "JumpEffect") {
                if (key == "JumpOnMouthOpen") cfg.jumpOnMouthOpen = (std::stoi(val) != 0);
                else if (key == "ContinuousJump") cfg.continuousJump = (std::stoi(val) != 0);
                else if (key == "JumpHeight") cfg.jumpHeight = std::clamp(std::stof(val), 0.0f, 300.0f);
                else if (key == "JumpDurationMs") cfg.jumpDurationMs = std::clamp(std::stoi(val), 50, 1000);
            } else if (section == "Microphone") {
                if (key == "DeviceName") cfg.micDeviceName = val;
                else if (key == "Sensitivity") cfg.micSensitivity = std::stof(val);
                else if (key == "Gain") cfg.micGain = std::stof(val);
                else if (key == "MouthHoldMs") cfg.mouthHoldMs = std::stoi(val);
            } else if (section == "AutoBlink") {
                if (key == "Enabled") cfg.autoBlink = (std::stoi(val) != 0);
                else if (key == "MinIntervalSec") cfg.blinkMinIntervalSec = std::stof(val);
                else if (key == "MaxIntervalSec") cfg.blinkMaxIntervalSec = std::stof(val);
                else if (key == "DurationMs") cfg.blinkDurationMs = std::stoi(val);
            } else if (section == "IdleDarkstage") {
                if (key == "Enabled") cfg.idleDarkstage = (std::stoi(val) != 0);
                else if (key == "TimeoutSec") cfg.idleTimeoutSec = std::stof(val);
                else if (key == "DimPercent") cfg.darkstageDimPercent = std::stof(val);
                else if (key == "FadeSpeed") cfg.darkstageFadeSpeed = std::stof(val);
            } else if (section == "Spout2") {
                if (key == "Enabled") cfg.spoutEnabled = (std::stoi(val) != 0);
                else if (key == "SenderName" && !val.empty()) cfg.spoutSenderName = val;
            }
        } catch (...) {
            // Ignore malformed numeric entries
        }
    }
}
