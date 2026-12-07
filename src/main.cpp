#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <psapi.h>

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

#include "config.h"
#include "audio.h"
#include "renderer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <thread>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

static D3D11Renderer g_renderer;
static AppConfig g_cfg;
static AudioCapture g_audio;
static bool g_streamMode = false;
static int g_lastClickedSlot = 0;

static std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return "";
    int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string out(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), out.data(), len, nullptr, nullptr);
    return out;
}

static std::string OpenImageFileDialog(HWND owner) {
    wchar_t fileBuf[MAX_PATH] = L"";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"Image Files (*.png;*.webp;*.jpg;*.bmp)\0*.png;*.webp;*.jpg;*.jpeg;*.bmp\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) {
        return WideToUtf8(fileBuf);
    }
    return "";
}

static LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    switch (msg) {
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) {
            g_renderer.ResizeSwapChain((UINT)LOWORD(lParam), (UINT)HIWORD(lParam));
        }
        return 0;
    case WM_DROPFILES: {
        HDROP hDrop = (HDROP)wParam;
        wchar_t path[MAX_PATH];
        if (DragQueryFileW(hDrop, 0, path, MAX_PATH)) {
            std::string utf8 = WideToUtf8(path);
            if (g_renderer.LoadStateImage(g_lastClickedSlot, utf8)) {
                g_cfg.imagePaths[g_lastClickedSlot] = utf8;
                SaveConfig(g_cfg);
            }
        }
        DragFinish(hDrop);
        return 0;
    }
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static void ApplyModernDarkStyle() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 6.0f;
    style.FrameRounding = 5.0f;
    style.GrabRounding = 4.0f;
    style.TabRounding = 5.0f;
    style.WindowPadding = ImVec2(12, 12);
    style.FramePadding = ImVec2(8, 5);
    style.ItemSpacing = ImVec2(8, 7);

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg]         = ImVec4(0.09f, 0.10f, 0.12f, 1.00f);
    colors[ImGuiCol_ChildBg]          = ImVec4(0.12f, 0.13f, 0.16f, 1.00f);
    colors[ImGuiCol_FrameBg]          = ImVec4(0.18f, 0.20f, 0.24f, 1.00f);
    colors[ImGuiCol_FrameBgHovered]   = ImVec4(0.24f, 0.27f, 0.32f, 1.00f);
    colors[ImGuiCol_FrameBgActive]    = ImVec4(0.28f, 0.32f, 0.38f, 1.00f);
    colors[ImGuiCol_Button]           = ImVec4(0.22f, 0.44f, 0.78f, 1.00f);
    colors[ImGuiCol_ButtonHovered]    = ImVec4(0.28f, 0.52f, 0.88f, 1.00f);
    colors[ImGuiCol_ButtonActive]     = ImVec4(0.18f, 0.38f, 0.70f, 1.00f);
    colors[ImGuiCol_CheckMark]        = ImVec4(0.36f, 0.76f, 1.00f, 1.00f);
    colors[ImGuiCol_SliderGrab]       = ImVec4(0.32f, 0.66f, 0.96f, 1.00f);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.45f, 0.78f, 1.00f, 1.00f);
    colors[ImGuiCol_Header]           = ImVec4(0.20f, 0.34f, 0.54f, 0.80f);
    colors[ImGuiCol_HeaderHovered]    = ImVec4(0.26f, 0.44f, 0.68f, 0.90f);
    colors[ImGuiCol_Tab]              = ImVec4(0.15f, 0.17f, 0.21f, 1.00f);
    colors[ImGuiCol_TabSelected]      = ImVec4(0.22f, 0.44f, 0.78f, 1.00f);
}

static void DrawPreviewBackground(ImDrawList* dl, ImVec2 p0, ImVec2 p1, int mode) {
    if (mode == 1) {
        dl->AddRectFilled(p0, p1, IM_COL32(28, 30, 36, 255));
        return;
    }
    if (mode == 2) {
        dl->AddRectFilled(p0, p1, IM_COL32(0, 177, 64, 255));
        return;
    }
    dl->PushClipRect(p0, p1, true);
    const float cell = 16.0f;
    for (float y = p0.y; y < p1.y; y += cell) {
        int row = (int)((y - p0.y) / cell);
        for (float x = p0.x; x < p1.x; x += cell) {
            int col = (int)((x - p0.x) / cell);
            ImU32 c = ((row + col) % 2 == 0) ? IM_COL32(42, 45, 52, 255) : IM_COL32(32, 34, 40, 255);
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + cell, y + cell), c);
        }
    }
    dl->PopClipRect();
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    SetProcessDPIAware();

    WNDCLASSEXW wc{
        sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, hInstance,
        nullptr, LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr,
        L"V-PaperLiteClass", nullptr
    };
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowW(
        wc.lpszClassName, L"V-PaperLite - Lightweight Spout2 PNGTuber",
        WS_OVERLAPPEDWINDOW, 100, 100, 980, 680,
        nullptr, nullptr, wc.hInstance, nullptr
    );
    DragAcceptFiles(hwnd, TRUE);

    if (!g_renderer.Init(hwnd, 980, 680)) {
        g_renderer.Shutdown();
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        MessageBoxW(nullptr, L"Failed to initialize Direct3D 11.", L"Error", MB_OK | MB_ICONERROR);
        return 1;
    }

    LoadConfig(g_cfg);
    g_renderer.EnsureOutputRenderTarget(g_cfg.outputWidth, g_cfg.outputHeight);
    for (int i = 0; i < STATE_COUNT; ++i) {
        if (!g_cfg.imagePaths[i].empty()) {
            g_renderer.LoadStateImage(i, g_cfg.imagePaths[i]);
        }
    }

    g_audio.Init();
    g_audio.StartCapture(g_cfg.micDeviceName);

    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ApplyModernDarkStyle();

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_renderer.GetDevice(), g_renderer.GetContext());

    using Clock = std::chrono::steady_clock;
    auto lastFrameTime = Clock::now();
    auto lastVoiceTime = Clock::now() - std::chrono::seconds(10);

    std::mt19937 rng{ std::random_device{}() };
    auto nextBlinkDelay = [&]() {
        float lo = (std::min)(g_cfg.blinkMinIntervalSec, g_cfg.blinkMaxIntervalSec);
        float hi = (std::max)(g_cfg.blinkMinIntervalSec, g_cfg.blinkMaxIntervalSec);
        std::uniform_real_distribution<float> dist((std::max)(0.2f, lo), (std::max)(0.3f, hi));
        return dist(rng);
    };

    float blinkTimer = 0.0f;
    float nextBlinkAt = nextBlinkDelay();
    bool isBlinking = false;
    float currentBrightness = 1.0f;

    // Jump-on-mouth-open state
    bool wasTalking = false;
    bool isJumping = false;
    float jumpElapsedSec = 0.0f;

    char spoutNameBuf[128] = {};
    snprintf(spoutNameBuf, sizeof(spoutNameBuf), "%s", g_cfg.spoutSenderName.c_str());

    const char* stateLabels[STATE_COUNT] = {
        "1. Eyes Open - Mouth Closed (Idle)",
        "2. Eyes Closed - Mouth Closed (Blink)",
        "3. Eyes Open - Mouth Open (Talking)",
        "4. Eyes Closed - Mouth Open (Talk+Blink)"
    };

    bool running = true;
    while (running) {
        MSG msg;
        while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
            if (msg.message == WM_QUIT) running = false;
        }
        if (!running) break;

        auto now = Clock::now();
        float dt = std::chrono::duration<float>(now - lastFrameTime).count();
        lastFrameTime = now;
        if (dt > 0.1f) dt = 0.1f;

        // 1. Microphone & Voice Gate
        float rawMic = g_audio.GetLevel();
        float micLevel = (std::min)(1.0f, rawMic * g_cfg.micGain);
        if (micLevel >= g_cfg.micSensitivity) {
            lastVoiceTime = now;
        }
        float msSinceVoice = std::chrono::duration<float, std::milli>(now - lastVoiceTime).count();
        bool isTalking = (msSinceVoice <= (float)g_cfg.mouthHoldMs);

        // 2. Jump Effect on Mouth Open (parabolic arc: 4 * t * (1 - t))
        if (g_cfg.jumpOnMouthOpen) {
            if (!wasTalking && isTalking) {
                // Trigger jump immediately when mouth opens
                isJumping = true;
                jumpElapsedSec = 0.0f;
            } else if (g_cfg.continuousJump && isTalking && !isJumping) {
                isJumping = true;
                jumpElapsedSec = 0.0f;
            }
        } else {
            isJumping = false;
            jumpElapsedSec = 0.0f;
        }
        wasTalking = isTalking;

        float jumpOffsetPx = 0.0f;
        if (isJumping) {
            float durSec = (std::max)(0.05f, (float)g_cfg.jumpDurationMs / 1000.0f);
            jumpElapsedSec += dt;
            float t = jumpElapsedSec / durSec;
            if (t >= 1.0f) {
                isJumping = false;
                jumpOffsetPx = 0.0f;
            } else {
                // Smooth parabolic arc peaking at t=0.5
                jumpOffsetPx = 4.0f * t * (1.0f - t) * g_cfg.jumpHeight;
            }
        }

        // 3. Auto-Blink State Machine
        if (g_cfg.autoBlink) {
            blinkTimer += dt;
            if (!isBlinking) {
                if (blinkTimer >= nextBlinkAt) {
                    isBlinking = true;
                    blinkTimer = 0.0f;
                }
            } else {
                if (blinkTimer * 1000.0f >= (float)g_cfg.blinkDurationMs) {
                    isBlinking = false;
                    blinkTimer = 0.0f;
                    nextBlinkAt = nextBlinkDelay();
                }
            }
        } else {
            isBlinking = false;
        }

        // 4. Determine 4-State Index
        int currentState = STATE_EYES_OPEN_MOUTH_CLOSED;
        if (!isBlinking && !isTalking) currentState = STATE_EYES_OPEN_MOUTH_CLOSED;
        else if (isBlinking && !isTalking) currentState = STATE_EYES_CLOSED_MOUTH_CLOSED;
        else if (!isBlinking && isTalking) currentState = STATE_EYES_OPEN_MOUTH_OPEN;
        else currentState = STATE_EYES_CLOSED_MOUTH_OPEN;

        // 5. Idle Darkstage Smooth Fade
        bool isIdleDarkstage = g_cfg.idleDarkstage && ((msSinceVoice / 1000.0f) >= g_cfg.idleTimeoutSec);
        float targetBrightness = isIdleDarkstage ? (1.0f - std::clamp(g_cfg.darkstageDimPercent, 0.0f, 100.0f) / 100.0f) : 1.0f;
        float fadeAlpha = (std::min)(1.0f, dt * g_cfg.darkstageFadeSpeed);
        currentBrightness += (targetBrightness - currentBrightness) * fadeAlpha;

        // 6. Render Offscreen Avatar & Send to Spout2
        g_renderer.EnsureOutputRenderTarget(g_cfg.outputWidth, g_cfg.outputHeight);
        g_renderer.RenderAvatarOffscreen(
            currentState,
            currentBrightness,
            g_cfg.spriteScale,
            g_cfg.offsetX,
            g_cfg.offsetY,
            jumpOffsetPx,
            g_cfg.spoutEnabled,
            g_cfg.spoutSenderName
        );

        // 7. Build Dear ImGui Frame
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->WorkPos);
        ImGui::SetNextWindowSize(vp->WorkSize);
        ImGui::Begin("MainDock", nullptr,
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBringToFrontOnFocus);

        // Top Status Bar
        {
            PROCESS_MEMORY_COUNTERS pmc{};
            float ramMB = 0.0f;
            if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
                ramMB = (float)pmc.WorkingSetSize / (1024.0f * 1024.0f);
            }
            const char* stateBadge =
                (currentState == 0) ? "IDLE" :
                (currentState == 1) ? "BLINK" :
                (currentState == 2) ? "TALKING" : "TALK + BLINK";

            ImGui::Text("V-PaperLite | %s%s", stateBadge, isIdleDarkstage ? " [DARKSTAGE]" : "");
            ImGui::SameLine();
            ImGui::TextDisabled(" |  Spout2: %s  |  RAM: %.1f MB  |  %.0f FPS",
                g_renderer.IsSpoutActive() ? g_cfg.spoutSenderName.c_str() : "OFF",
                ramMB, io.Framerate);

            ImGui::SameLine(ImGui::GetWindowWidth() - 150.0f);
            if (ImGui::Button(g_streamMode ? "Show Controls" : "Stream Mode", ImVec2(130, 0))) {
                g_streamMode = !g_streamMode;
            }
            ImGui::Separator();
        }

        float availW = ImGui::GetContentRegionAvail().x;
        float availH = ImGui::GetContentRegionAvail().y;

        // Left Pane: Live Preview
        float previewPaneW = g_streamMode ? availW : (std::max)(260.0f, availW * 0.44f);
        ImGui::BeginChild("PreviewPane", ImVec2(previewPaneW, availH), true);
        {
            ImGui::Text("Output Preview (%dx%d)", g_cfg.outputWidth, g_cfg.outputHeight);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(120);
            const char* bgItems[] = { "Checkerboard", "Dark Solid", "Green Screen" };
            if (ImGui::Combo("##BgMode", &g_cfg.previewBgMode, bgItems, 3)) SaveConfig(g_cfg);

            ImVec2 boxAvail = ImGui::GetContentRegionAvail();
            float outAspect = (float)g_cfg.outputWidth / (float)(std::max)(1, g_cfg.outputHeight);
            float drawW = boxAvail.x;
            float drawH = drawW / outAspect;
            if (drawH > boxAvail.y - 8.0f) {
                drawH = boxAvail.y - 8.0f;
                drawW = drawH * outAspect;
            }
            ImVec2 cursor = ImGui::GetCursorScreenPos();
            ImVec2 p0(cursor.x + (boxAvail.x - drawW) * 0.5f, cursor.y + (boxAvail.y - drawH) * 0.5f);
            ImVec2 p1(p0.x + drawW, p0.y + drawH);

            DrawPreviewBackground(ImGui::GetWindowDrawList(), p0, p1, g_cfg.previewBgMode);
            if (g_renderer.GetOutputSRV()) {
                ImGui::GetWindowDrawList()->AddImage(
                    (ImTextureID)g_renderer.GetOutputSRV(), p0, p1
                );
            }
            ImGui::GetWindowDrawList()->AddRect(p0, p1, IM_COL32(80, 90, 110, 255));
        }
        ImGui::EndChild();

        if (!g_streamMode) {
            ImGui::SameLine();
            ImGui::BeginChild("ControlsPane", ImVec2(0, availH), true);
            if (ImGui::BeginTabBar("SettingsTabs")) {

                // TAB 1: 4-State Images
                if (ImGui::BeginTabItem("4-State Images")) {
                    ImGui::TextWrapped("Assign PNG images for the 4 default states (or drag & drop a PNG onto the window after clicking a slot).");
                    ImGui::Spacing();

                    for (int i = 0; i < STATE_COUNT; ++i) {
                        ImGui::PushID(i);
                        ImGui::Text("%s", stateLabels[i]);
                        std::string displayPath = g_cfg.imagePaths[i].empty() ? "<Not Assigned>" : g_cfg.imagePaths[i];
                        ImGui::TextDisabled("%s", displayPath.c_str());

                        if (ImGui::Button("Browse PNG...", ImVec2(130, 0))) {
                            g_lastClickedSlot = i;
                            std::string chosen = OpenImageFileDialog(hwnd);
                            if (!chosen.empty() && g_renderer.LoadStateImage(i, chosen)) {
                                g_cfg.imagePaths[i] = chosen;
                                SaveConfig(g_cfg);
                            }
                        }
                        ImGui::SameLine();
                        if (ImGui::Button("Clear", ImVec2(70, 0))) {
                            g_renderer.UnloadStateImage(i);
                            g_cfg.imagePaths[i].clear();
                            SaveConfig(g_cfg);
                        }
                        ImGui::SameLine();
                        ImGui::TextColored(
                            g_renderer.IsStateLoaded(i) ? ImVec4(0.3f, 0.9f, 0.4f, 1.0f) : ImVec4(0.9f, 0.4f, 0.4f, 1.0f),
                            g_renderer.IsStateLoaded(i) ? "Loaded" : "Empty"
                        );
                        ImGui::Separator();
                        ImGui::PopID();
                    }
                    ImGui::EndTabItem();
                }

                // TAB 2: Microphone & Jump Effect
                if (ImGui::BeginTabItem("Microphone")) {
                    const auto& devices = g_audio.GetDevices();
                    const char* currentDevLabel = g_cfg.micDeviceName.empty() ? "System Default" : g_cfg.micDeviceName.c_str();
                    if (ImGui::BeginCombo("Input Device", currentDevLabel)) {
                        if (ImGui::Selectable("System Default", g_cfg.micDeviceName.empty())) {
                            g_cfg.micDeviceName.clear();
                            g_audio.StartCapture("");
                            SaveConfig(g_cfg);
                        }
                        for (const auto& dev : devices) {
                            bool selected = (g_cfg.micDeviceName == dev.name);
                            if (ImGui::Selectable(dev.name.c_str(), selected)) {
                                g_cfg.micDeviceName = dev.name;
                                g_audio.StartCapture(dev.name);
                                SaveConfig(g_cfg);
                            }
                        }
                        ImGui::EndCombo();
                    }
                    if (ImGui::Button("Refresh Mic List")) {
                        g_audio.RefreshDevices();
                    }

                    ImGui::Spacing();
                    ImGui::Text("Live Mic Level & Sensitivity Threshold:");

                    ImVec2 barPos = ImGui::GetCursorScreenPos();
                    float barW = ImGui::GetContentRegionAvail().x;
                    float barH = 22.0f;
                    ImDrawList* dl = ImGui::GetWindowDrawList();
                    dl->AddRectFilled(barPos, ImVec2(barPos.x + barW, barPos.y + barH), IM_COL32(25, 28, 34, 255), 4.0f);

                    float normLevel = std::clamp(micLevel / 0.5f, 0.0f, 1.0f);
                    ImU32 barCol = isTalking ? IM_COL32(70, 210, 110, 255) : IM_COL32(70, 140, 220, 255);
                    if (normLevel > 0.001f) {
                        dl->AddRectFilled(barPos, ImVec2(barPos.x + barW * normLevel, barPos.y + barH), barCol, 4.0f);
                    }
                    float normThresh = std::clamp(g_cfg.micSensitivity / 0.5f, 0.0f, 1.0f);
                    float tx = barPos.x + barW * normThresh;
                    dl->AddLine(ImVec2(tx, barPos.y - 2), ImVec2(tx, barPos.y + barH + 2), IM_COL32(255, 90, 90, 255), 2.5f);
                    ImGui::Dummy(ImVec2(barW, barH + 6));

                    if (ImGui::SliderFloat("Mic Sensitivity", &g_cfg.micSensitivity, 0.002f, 0.400f, "%.3f")) SaveConfig(g_cfg);
                    if (ImGui::SliderFloat("Mic Gain", &g_cfg.micGain, 0.5f, 5.0f, "%.2fx")) SaveConfig(g_cfg);
                    if (ImGui::SliderInt("Mouth Hold (ms)", &g_cfg.mouthHoldMs, 30, 500)) SaveConfig(g_cfg);

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Spacing();

                    ImGui::Text("Jump Effect (When Mouth Opens)");
                    if (ImGui::Checkbox("Enable Jump on Mouth Open", &g_cfg.jumpOnMouthOpen)) SaveConfig(g_cfg);
                    if (g_cfg.jumpOnMouthOpen) {
                        if (ImGui::Checkbox("Continuous Hop While Talking", &g_cfg.continuousJump)) SaveConfig(g_cfg);
                        if (ImGui::SliderFloat("Jump Height (px)", &g_cfg.jumpHeight, 4.0f, 120.0f, "%.0f px")) SaveConfig(g_cfg);
                        if (ImGui::SliderInt("Jump Duration (ms)", &g_cfg.jumpDurationMs, 80, 600)) SaveConfig(g_cfg);
                        if (ImGui::Button("Test Jump")) {
                            isJumping = true;
                            jumpElapsedSec = 0.0f;
                        }
                    }
                    ImGui::EndTabItem();
                }

                // TAB 3: Auto-Blink & Idle Darkstage
                if (ImGui::BeginTabItem("Blink & Darkstage")) {
                    ImGui::Text("Auto-Blink Settings");
                    if (ImGui::Checkbox("Enable Auto-Blink", &g_cfg.autoBlink)) SaveConfig(g_cfg);
                    if (g_cfg.autoBlink) {
                        if (ImGui::SliderFloat("Min Blink Interval (s)", &g_cfg.blinkMinIntervalSec, 0.5f, 10.0f, "%.1f s")) SaveConfig(g_cfg);
                        if (ImGui::SliderFloat("Max Blink Interval (s)", &g_cfg.blinkMaxIntervalSec, 0.5f, 15.0f, "%.1f s")) SaveConfig(g_cfg);
                        if (ImGui::SliderInt("Blink Duration (ms)", &g_cfg.blinkDurationMs, 40, 400)) SaveConfig(g_cfg);
                        if (ImGui::Button("Test Blink Now")) {
                            isBlinking = true;
                            blinkTimer = 0.0f;
                        }
                    }

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Spacing();

                    ImGui::Text("Idle State & Darkstage");
                    if (ImGui::Checkbox("Enable Idle Darkstage", &g_cfg.idleDarkstage)) SaveConfig(g_cfg);
                    if (g_cfg.idleDarkstage) {
                        if (ImGui::SliderFloat("Idle Timeout (s)", &g_cfg.idleTimeoutSec, 1.0f, 30.0f, "%.1f s")) SaveConfig(g_cfg);
                        if (ImGui::SliderFloat("Darkstage Dimming (%)", &g_cfg.darkstageDimPercent, 0.0f, 95.0f, "%.0f%%")) SaveConfig(g_cfg);
                        if (ImGui::SliderFloat("Fade Speed", &g_cfg.darkstageFadeSpeed, 1.0f, 15.0f, "%.1f")) SaveConfig(g_cfg);
                    }
                    ImGui::EndTabItem();
                }

                // TAB 4: Output & Spout2
                if (ImGui::BeginTabItem("Output & Spout2")) {
                    ImGui::Text("Spout2 Output (OBS Studio Plugin Compatible)");
                    if (ImGui::Checkbox("Enable Spout2 Output", &g_cfg.spoutEnabled)) SaveConfig(g_cfg);
                    if (ImGui::InputText("Spout2 Sender Name", spoutNameBuf, sizeof(spoutNameBuf))) {
                        g_cfg.spoutSenderName = spoutNameBuf;
                        SaveConfig(g_cfg);
                    }
                    ImGui::TextDisabled("In OBS: Add Source -> Spout2 Capture -> Select '%s'", g_cfg.spoutSenderName.c_str());

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Spacing();

                    ImGui::Text("Output Resolution");
                    if (ImGui::Button("512x512")) { g_cfg.outputWidth = 512; g_cfg.outputHeight = 512; SaveConfig(g_cfg); }
                    ImGui::SameLine();
                    if (ImGui::Button("1024x1024")) { g_cfg.outputWidth = 1024; g_cfg.outputHeight = 1024; SaveConfig(g_cfg); }
                    ImGui::SameLine();
                    if (ImGui::Button("1280x720")) { g_cfg.outputWidth = 1280; g_cfg.outputHeight = 720; SaveConfig(g_cfg); }
                    ImGui::SameLine();
                    if (ImGui::Button("1920x1080")) { g_cfg.outputWidth = 1920; g_cfg.outputHeight = 1080; SaveConfig(g_cfg); }

                    if (ImGui::InputInt("Width", &g_cfg.outputWidth, 64, 256)) {
                        g_cfg.outputWidth = std::clamp(g_cfg.outputWidth, 128, 3840);
                        SaveConfig(g_cfg);
                    }
                    if (ImGui::InputInt("Height", &g_cfg.outputHeight, 64, 256)) {
                        g_cfg.outputHeight = std::clamp(g_cfg.outputHeight, 128, 2160);
                        SaveConfig(g_cfg);
                    }

                    ImGui::Spacing();
                    ImGui::Text("Sprite Transform");
                    if (ImGui::SliderFloat("Scale", &g_cfg.spriteScale, 0.1f, 3.0f, "%.2fx")) SaveConfig(g_cfg);
                    if (ImGui::SliderFloat("Offset X (px)", &g_cfg.offsetX, -500.0f, 500.0f, "%.0f px")) SaveConfig(g_cfg);
                    if (ImGui::SliderFloat("Offset Y (px)", &g_cfg.offsetY, -500.0f, 500.0f, "%.0f px")) SaveConfig(g_cfg);
                    if (ImGui::Button("Reset Transform")) {
                        g_cfg.spriteScale = 1.0f;
                        g_cfg.offsetX = 0.0f;
                        g_cfg.offsetY = 0.0f;
                        SaveConfig(g_cfg);
                    }

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Spacing();

                    ImGui::Text("Performance");
                    const char* fpsOptions[] = { "30 FPS (Lowest CPU)", "60 FPS (Smooth)", "120 FPS" };
                    int fpsIdx = (g_cfg.targetFps <= 30) ? 0 : (g_cfg.targetFps <= 60 ? 1 : 2);
                    if (ImGui::Combo("Frame Rate Cap", &fpsIdx, fpsOptions, 3)) {
                        g_cfg.targetFps = (fpsIdx == 0) ? 30 : (fpsIdx == 1 ? 60 : 120);
                        SaveConfig(g_cfg);
                    }
                    ImGui::EndTabItem();
                }

                ImGui::EndTabBar();
            }
            ImGui::EndChild();
        }

        ImGui::End();
        ImGui::Render();

        const float clearMain[4] = { 0.07f, 0.08f, 0.10f, 1.0f };
        g_renderer.BeginMainFrame(clearMain);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_renderer.EndMainFrame(false);

        double targetFrameSec = 1.0 / (double)(std::max)(15, g_cfg.targetFps);
        auto frameEnd = Clock::now();
        double elapsedSec = std::chrono::duration<double>(frameEnd - now).count();
        if (elapsedSec < targetFrameSec) {
            double sleepMs = (targetFrameSec - elapsedSec) * 1000.0;
            if (sleepMs > 1.5) {
                std::this_thread::sleep_for(std::chrono::milliseconds((int)(sleepMs - 1.0)));
            }
        }
    }

    SaveConfig(g_cfg);
    g_audio.Shutdown();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    g_renderer.Shutdown();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}
