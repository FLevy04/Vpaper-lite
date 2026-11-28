#include "common.h"
#include "config.h"
#include "image.h"
#include "audio.h"
#include "spout_output.h"
#include "avatar.h"

#include <commdlg.h>
#include <cstdio>
#include <cstring>
#include <string>

namespace vl {

namespace {

enum ControlId {
    ID_SPRITE0 = 100, ID_SPRITE1, ID_SPRITE2, ID_SPRITE3,
    ID_BROWSE0 = 110, ID_BROWSE1, ID_BROWSE2, ID_BROWSE3,
    ID_THRESHOLD = 200, ID_OPENDELAY, ID_CLOSEDELAY,
    ID_DIM, ID_JUMPPX, ID_JUMPMS, ID_BLINKMIN, ID_BLINKMAX, ID_BLINKMS,
    ID_BUFMS = 212,
    ID_SPOUT = 220, ID_SPOUTNAME, ID_OVERLAY, ID_TOPMOST, ID_CLICKTHROUGH,
    ID_MIC, ID_FPS, ID_CANVASW, ID_CANVASH,
    ID_MICRETRY = 230,
    ID_SAVE = 240, ID_RELOAD, ID_QUIT,
    ID_STATUS = 300,
    ID_TIMER = 1,
    HK_MOUTH = 1, HK_EYE = 2, HK_OVERLAY = 3
};

struct App {
    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    HWND hOverlay = nullptr;
    Config cfg;
    Avatar avatar;
    AudioMonitor audio;
    SpoutOutput spout;
    bool loaded = false;
    bool populating = false;
    MouthMode mouthMode = MouthMode::Auto;
    EyeMode eyeMode = EyeMode::Auto;
    uint64_t lastStatus = 0;
    uint64_t lastFrameSerial = 0;
    bool controlsDirty = false;
    HFONT uiFont = nullptr;
    int appliedFps = 0;
    UINT_PTR timer = 0;
    // Last text pushed into the status box, so identical refreshes are skipped.
    std::wstring statusText;
    // A failed Spout init is retried on this schedule, not once per frame.
    uint64_t nextSpoutRetry = 0;

    HDC overlayDC = nullptr;
    HGDIOBJ overlayOldBitmap = nullptr;
    HBITMAP overlayBitmap = nullptr;
    void* overlayBits = nullptr;
    int overlayW = 0, overlayH = 0;
};

App g;

const wchar_t* kMainClass = L"VpaperLiteMain";
const wchar_t* kOverlayClass = L"VpaperLiteOverlay";

HWND MakeControl(HWND parent, const wchar_t* cls, const wchar_t* text, int id,
                 int x, int y, int w, int h, DWORD style) {
    HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style,
                             x, y, w, h, parent, (HMENU)(INT_PTR)id, g.hInst, nullptr);
    return c;
}

HWND Label(HWND parent, const wchar_t* text, int x, int y, int w, int h = 18) {
    return MakeControl(parent, L"Static", text, 0, x, y, w, h, SS_LEFT);
}

HWND EditBox(HWND parent, int id, int x, int y, int w, const wchar_t* text = L"") {
    return MakeControl(parent, L"Edit", text, id, x, y, w, 22,
                       WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL);
}

HWND CheckBox(HWND parent, int id, const wchar_t* text, int x, int y, int w) {
    return MakeControl(parent, L"Button", text, id, x, y, w, 22,
                       BS_AUTOCHECKBOX | WS_TABSTOP);
}

HWND PushButton(HWND parent, int id, const wchar_t* text, int x, int y, int w) {
    return MakeControl(parent, L"Button", text, id, x, y, w, 26,
                       BS_PUSHBUTTON | WS_TABSTOP);
}

void CreateControls(HWND hwnd) {
    Label(hwnd, L"SPRITES (PNG, alpha preserved)", 420, 14, 360);
    const wchar_t* names[4] = { L"Idle", L"Talking", L"Blink", L"Talk blink" };
    for (int i = 0; i < 4; ++i) {
        Label(hwnd, names[i], 420, 42 + i * 30, 96);
        EditBox(hwnd, ID_SPRITE0 + i, 518, 39 + i * 30, 214, g.cfg.sprite[i].c_str());
        PushButton(hwnd, ID_BROWSE0 + i, L"...", 738, 37 + i * 30, 46);
    }

    Label(hwnd, L"VOICE", 420, 168, 360);
    Label(hwnd, L"Threshold %", 420, 194, 90);
    EditBox(hwnd, ID_THRESHOLD, 512, 191, 56);
    Label(hwnd, L"Open delay ms", 604, 194, 90);
    EditBox(hwnd, ID_OPENDELAY, 700, 191, 84);
    Label(hwnd, L"Close delay ms", 420, 222, 90);
    EditBox(hwnd, ID_CLOSEDELAY, 512, 219, 56);
    Label(hwnd, L"Audio buf ms", 590, 222, 72);
    EditBox(hwnd, ID_BUFMS, 664, 219, 54);

    Label(hwnd, L"ANIMATION", 420, 262, 360);
    Label(hwnd, L"Idle dim %", 420, 288, 76);
    EditBox(hwnd, ID_DIM, 500, 285, 54);
    Label(hwnd, L"Jump px", 568, 288, 60);
    EditBox(hwnd, ID_JUMPPX, 632, 285, 54);
    Label(hwnd, L"Jump ms", 420, 316, 76);
    EditBox(hwnd, ID_JUMPMS, 500, 313, 54);
    Label(hwnd, L"Blink min ms", 568, 316, 72);
    EditBox(hwnd, ID_BLINKMIN, 646, 313, 62);
    Label(hwnd, L"Blink max ms", 420, 344, 76);
    EditBox(hwnd, ID_BLINKMAX, 500, 341, 54);
    Label(hwnd, L"Blink ms", 568, 344, 60);
    EditBox(hwnd, ID_BLINKMS, 632, 341, 54);

    Label(hwnd, L"OUTPUT", 420, 380, 360);
    CheckBox(hwnd, ID_SPOUT, L"Spout sender", 420, 404, 110);
    EditBox(hwnd, ID_SPOUTNAME, 536, 403, 196);
    CheckBox(hwnd, ID_OVERLAY, L"Overlay", 420, 432, 88);
    CheckBox(hwnd, ID_TOPMOST, L"Topmost", 512, 432, 88);
    CheckBox(hwnd, ID_CLICKTHROUGH, L"Click-through", 604, 432, 128);
    Label(hwnd, L"Mic device", 420, 462, 80);
    MakeControl(hwnd, L"ComboBox", L"", ID_MIC, 504, 459, 228, 200,
                CBS_DROPDOWNLIST | WS_TABSTOP);
    PushButton(hwnd, ID_MICRETRY, L"Retry", 738, 459, 46);

    Label(hwnd, L"FPS", 420, 490, 30);
    EditBox(hwnd, ID_FPS, 452, 487, 40);
    Label(hwnd, L"Canvas W", 500, 490, 58);
    EditBox(hwnd, ID_CANVASW, 560, 487, 50);
    Label(hwnd, L"H", 618, 490, 16);
    EditBox(hwnd, ID_CANVASH, 638, 487, 50);

    PushButton(hwnd, ID_SAVE, L"Save settings", 420, 526, 104);
    PushButton(hwnd, ID_RELOAD, L"Reload assets", 534, 526, 104);
    PushButton(hwnd, ID_QUIT, L"Quit", 648, 526, 84);

    HWND status = MakeControl(hwnd, L"Static", L"", ID_STATUS, 16, 416, 384, 88,
                              SS_LEFTNOWORDWRAP);
    HWND hint1 = Label(hwnd, L"Drag overlay to move. Right-click = blink toggle.",
                       16, 508, 384, 20);
    HWND hint2 = Label(hwnd, L"Ctrl+Alt+M mouth | Ctrl+Alt+B eyes | Ctrl+Alt+O overlay",
                       16, 530, 384, 20);
    // SS_LEFT word-wraps long lines and pushes text into the hints below.
    // A fixed-width font plus explicit truncation keeps each line in place.
    if (g.uiFont) {
        SendMessageW(status, WM_SETFONT, (WPARAM)g.uiFont, TRUE);
        SendMessageW(hint1, WM_SETFONT, (WPARAM)g.uiFont, TRUE);
        SendMessageW(hint2, WM_SETFONT, (WPARAM)g.uiFont, TRUE);
    }
}

void RefreshMicDevices() {
    HWND combo = GetDlgItem(g.hwnd, ID_MIC);
    if (!combo) return;
    int sel = (int)SendMessageW(combo, CB_GETCURSEL, 0, 0);
    if (sel < 0) sel = 0;
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)L"Default input");
    if (AudioMonitor::DeviceCount() == 0)
        SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)L"No inputs found");
    for (int i = 0; i < AudioMonitor::DeviceCount(); ++i)
        SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)AudioMonitor::DeviceName(i).c_str());
    SendMessageW(combo, CB_SETCURSEL, (WPARAM)sel, 0);
}

void SetCheck(int id, bool value) {
    SendMessageW(GetDlgItem(g.hwnd, id), BM_SETCHECK, value ? BST_CHECKED : BST_UNCHECKED, 0);
}

bool GetCheck(int id) {
    return SendMessageW(GetDlgItem(g.hwnd, id), BM_GETCHECK, 0, 0) == BST_CHECKED;
}

void PopulateControls() {
    g.populating = true;
    for (int i = 0; i < 4; ++i)
        SetDlgItemTextW(g.hwnd, ID_SPRITE0 + i, g.cfg.sprite[i].c_str());

    SetDlgItemInt(g.hwnd, ID_THRESHOLD, g.cfg.threshold, FALSE);
    SetDlgItemInt(g.hwnd, ID_OPENDELAY, g.cfg.openDelayMs, FALSE);
    SetDlgItemInt(g.hwnd, ID_CLOSEDELAY, g.cfg.closeDelayMs, FALSE);
    SetDlgItemInt(g.hwnd, ID_BUFMS, g.cfg.audioBufferMs, FALSE);
    SetDlgItemInt(g.hwnd, ID_DIM, g.cfg.dimPercent, FALSE);
    SetDlgItemInt(g.hwnd, ID_JUMPPX, g.cfg.jumpPx, FALSE);
    SetDlgItemInt(g.hwnd, ID_JUMPMS, g.cfg.jumpMs, FALSE);
    SetDlgItemInt(g.hwnd, ID_BLINKMIN, g.cfg.blinkMinMs, FALSE);
    SetDlgItemInt(g.hwnd, ID_BLINKMAX, g.cfg.blinkMaxMs, FALSE);
    SetDlgItemInt(g.hwnd, ID_BLINKMS, g.cfg.blinkMs, FALSE);
    SetDlgItemInt(g.hwnd, ID_FPS, g.cfg.fps, FALSE);
    SetDlgItemInt(g.hwnd, ID_CANVASW, g.cfg.canvasW, FALSE);
    SetDlgItemInt(g.hwnd, ID_CANVASH, g.cfg.canvasH, FALSE);

    SetCheck(ID_SPOUT, g.cfg.spoutEnabled);
    SetCheck(ID_OVERLAY, g.cfg.overlayEnabled);
    SetCheck(ID_TOPMOST, g.cfg.overlayTopmost);
    SetCheck(ID_CLICKTHROUGH, g.cfg.overlayClickThrough);
    SetDlgItemTextW(g.hwnd, ID_SPOUTNAME, Utf8ToWide(g.cfg.spoutName).c_str());
    RefreshMicDevices();
    SendMessageW(GetDlgItem(g.hwnd, ID_MIC), CB_SETCURSEL,
                 g.cfg.micDevice < 0 ? 0 : g.cfg.micDevice + 1, 0);
    g.populating = false;
}

int ReadInt(int id, int fallback, int lo, int hi) {
    BOOL ok = FALSE;
    UINT v = GetDlgItemInt(g.hwnd, id, &ok, TRUE);
    if (!ok) return fallback;
    return Clampi((int)v, lo, hi);
}

void ApplyControls() {
    if (g.populating) return;
    for (int i = 0; i < 4; ++i) {
        wchar_t buf[1024];
        GetDlgItemTextW(g.hwnd, ID_SPRITE0 + i, buf, 1024);
        g.cfg.sprite[i] = buf;
    }

    g.cfg.threshold    = ReadInt(ID_THRESHOLD, g.cfg.threshold, 0, 100);
    g.cfg.openDelayMs  = ReadInt(ID_OPENDELAY, g.cfg.openDelayMs, 0, 2000);
    g.cfg.closeDelayMs = ReadInt(ID_CLOSEDELAY, g.cfg.closeDelayMs, 0, 5000);
    g.cfg.audioBufferMs = ReadInt(ID_BUFMS, g.cfg.audioBufferMs, 10, 200);
    g.cfg.dimPercent   = ReadInt(ID_DIM, g.cfg.dimPercent, 0, 90);
    g.cfg.jumpPx       = ReadInt(ID_JUMPPX, g.cfg.jumpPx, 0, 128);
    g.cfg.jumpMs       = ReadInt(ID_JUMPMS, g.cfg.jumpMs, 20, 2000);
    g.cfg.blinkMinMs   = ReadInt(ID_BLINKMIN, g.cfg.blinkMinMs, 200, 60000);
    g.cfg.blinkMaxMs   = ReadInt(ID_BLINKMAX, g.cfg.blinkMaxMs, 200, 60000);
    if (g.cfg.blinkMaxMs < g.cfg.blinkMinMs) std::swap(g.cfg.blinkMinMs, g.cfg.blinkMaxMs);
    g.cfg.blinkMs      = ReadInt(ID_BLINKMS, g.cfg.blinkMs, 20, 2000);
    g.cfg.fps          = ReadInt(ID_FPS, g.cfg.fps, 1, 120);
    g.cfg.canvasW      = ReadInt(ID_CANVASW, g.cfg.canvasW, 64, 4096);
    g.cfg.canvasH      = ReadInt(ID_CANVASH, g.cfg.canvasH, 64, 4096);

    wchar_t name[256] = {0};
    GetDlgItemTextW(g.hwnd, ID_SPOUTNAME, name, 256);
    g.cfg.spoutName = WideToUtf8(name);
    if (g.cfg.spoutName.empty()) g.cfg.spoutName = "VpaperLite";

    g.cfg.spoutEnabled = GetCheck(ID_SPOUT);
    g.cfg.overlayEnabled = GetCheck(ID_OVERLAY);
    g.cfg.overlayTopmost = GetCheck(ID_TOPMOST);
    g.cfg.overlayClickThrough = GetCheck(ID_CLICKTHROUGH);

    int sel = (int)SendMessageW(GetDlgItem(g.hwnd, ID_MIC), CB_GETCURSEL, 0, 0);
    g.cfg.micDevice = (sel <= 0) ? -1 : sel - 1;

    if (g.hOverlay) {
        LONG_PTR ex = GetWindowLongPtrW(g.hOverlay, GWL_EXSTYLE);
        ex &= ~(WS_EX_TOPMOST | WS_EX_TRANSPARENT);
        if (g.cfg.overlayTopmost) ex |= WS_EX_TOPMOST;
        if (g.cfg.overlayClickThrough) ex |= WS_EX_TRANSPARENT;
        SetWindowLongPtrW(g.hOverlay, GWL_EXSTYLE, ex);
        ShowWindow(g.hOverlay, g.cfg.overlayEnabled ? SW_SHOW : SW_HIDE);
        SetWindowPos(g.hOverlay, g.cfg.overlayTopmost ? HWND_TOPMOST : HWND_NOTOPMOST,
                     0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    if (g.timer && g.appliedFps != g.cfg.fps) {
        KillTimer(g.hwnd, g.timer);
        g.timer = SetTimer(g.hwnd, ID_TIMER, (UINT_PTR)(1000 / g.cfg.fps), nullptr);
        g.appliedFps = g.cfg.fps;
    }
    if (g.loaded && (g.avatar.Width() != g.cfg.canvasW || g.avatar.Height() != g.cfg.canvasH))
        g.avatar.SetCanvas(g.cfg.canvasW, g.cfg.canvasH);
}

LRESULT CALLBACK OverlayProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_NCHITTEST:
        return HTCAPTION;
    case WM_RBUTTONUP:
        g.eyeMode = (g.eyeMode == EyeMode::Auto) ? EyeMode::ForceClosed : EyeMode::Auto;
        return 0;
    case WM_LBUTTONDBLCLK:
        g.cfg.overlayEnabled = false;
        ShowWindow(hwnd, SW_HIDE);
        SetCheck(ID_OVERLAY, false);
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

void EnsureOverlayDib(int w, int h) {
    if (g.overlayBitmap && g.overlayW == w && g.overlayH == h) return;
    if (g.overlayBitmap) {
        if (g.overlayOldBitmap) SelectObject(g.overlayDC, g.overlayOldBitmap);
        DeleteObject(g.overlayBitmap);
    } else {
        g.overlayDC = CreateCompatibleDC(nullptr);
    }

    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    g.overlayBitmap = CreateDIBSection(g.overlayDC, &bi, DIB_RGB_COLORS, &g.overlayBits, nullptr, 0);
    g.overlayOldBitmap = SelectObject(g.overlayDC, g.overlayBitmap);
    g.overlayW = w;
    g.overlayH = h;
}

void UpdateOverlay() {
    if (!g.hOverlay || !g.cfg.overlayEnabled || !IsWindowVisible(g.hOverlay)) return;
    const int w = g.avatar.Width(), h = g.avatar.Height();
    EnsureOverlayDib(w, h);
    if (!g.overlayBits) return;

    // Overlay() is premultiplied with BGRA memory order (bits: A,G,B,R),
    // exactly what a 32-bit DIB section / UpdateLayeredWindow expects.
    const std::vector<uint32_t>& src = g.avatar.Overlay();
    memcpy(g.overlayBits, src.data(), src.size() * sizeof(uint32_t));

    RECT rc;
    GetWindowRect(g.hOverlay, &rc);
    POINT pos = { rc.left, rc.top };
    SIZE size = { w, h };
    POINT srcPt = { 0, 0 };
    BLENDFUNCTION blend = {};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = 255;
    blend.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(g.hOverlay, nullptr, &pos, &size, g.overlayDC, &srcPt,
                        0, &blend, ULW_ALPHA);
}

void CreateOverlay() {
    DWORD ex = WS_EX_LAYERED | (g.cfg.overlayTopmost ? WS_EX_TOPMOST : 0) |
               (g.cfg.overlayClickThrough ? WS_EX_TRANSPARENT : 0);
    int w = g.cfg.canvasW, h = g.cfg.canvasH;
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    g.hOverlay = CreateWindowExW(ex, kOverlayClass, L"Vpaper Lite", WS_POPUP,
                                 x, y, w, h, nullptr, nullptr, g.hInst, nullptr);
    if (g.hOverlay) ShowWindow(g.hOverlay, g.cfg.overlayEnabled ? SW_SHOW : SW_HIDE);
}

void UpdateStatus() {
    const wchar_t* mouth = g.mouthMode == MouthMode::ForceOpen ? L"OPEN" :
                           (g.mouthMode == MouthMode::ForceClosed ? L"SHUT" : L"auto");
    const wchar_t* eyes = g.eyeMode == EyeMode::ForceClosed ? L"BLINK" : L"auto";
    // Keep every line short enough for the 384 px status box. SS_LEFT would
    // word-wrap overlong lines into the hint labels below it.
    wchar_t spoutText[64] = L"off";
    if (g.cfg.spoutEnabled) {
        const std::wstring err = Utf8ToWide(g.spout.LastError());
        if (!err.empty()) {
            std::wstring shortErr = err.size() > 20 ? err.substr(0, 19) + L"." : err;
            swprintf_s(spoutText, 64, L"err: %s", shortErr.c_str());
        } else if (!g.spout.Ready()) {
            wcscpy_s(spoutText, L"unavailable");
        } else {
            std::wstring name = Utf8ToWide(g.spout.Name());
            if (name.size() > 14) name = name.substr(0, 13) + L".";
            swprintf_s(spoutText, 64, L"active (%s)", name.c_str());
        }
    }
    wchar_t micLine[256] = L"";
    if (g.audio.IsRunning()) {
        std::wstring dev = AudioMonitor::DeviceName(g.cfg.micDevice);
        if (dev.size() > 22) dev = dev.substr(0, 21) + L".";
        swprintf_s(micLine, 256, L"Input: %s | %s | %d inputs",
                   dev.c_str(), g.audio.ActiveFormat().c_str(),
                   AudioMonitor::DeviceCount());
    } else {
        std::wstring err = g.audio.LastError();
        if (err.size() > 34) err = err.substr(0, 33) + L".";
        swprintf_s(micLine, 256, L"Mic ERROR: %s (%d inputs)",
                   err.empty() ? L"not started" : err.c_str(),
                   AudioMonitor::DeviceCount());
    }

    wchar_t buf[512];
    swprintf_s(buf, 512,
        L"State: %s, %s | Mouth: %s | Eyes: %s\n"
        L"Mic: %3.0f%% | Spout: %s | %dx%d\n%s",
        g.avatar.MouthOpen() ? L"talking" : L"idle",
        g.avatar.EyeClosed() ? L"closed" : L"open",
        mouth, eyes, g.avatar.SmoothedLevel() * 100.0f,
        spoutText, g.avatar.Width(), g.avatar.Height(), micLine);
    if (g.statusText == buf) return; // nothing changed: no repaint, no flicker
    g.statusText = buf;
    SetDlgItemTextW(g.hwnd, ID_STATUS, buf);
}

void BrowseSprite(int id) {
    wchar_t file[MAX_PATH] = {0};
    GetDlgItemTextW(g.hwnd, id, file, MAX_PATH);
    OPENFILENAMEW of = {};
    of.lStructSize = sizeof(of);
    of.hwndOwner = g.hwnd;
    of.lpstrFilter = L"PNG image\0*.png\0All files\0*.*\0\0";
    of.lpstrFile = file;
    of.nMaxFile = MAX_PATH;
    of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    of.lpstrTitle = L"Choose transparent PNG sprite";
    if (GetOpenFileNameW(&of)) SetDlgItemTextW(g.hwnd, id, file);
}

void ReloadAssets() {
    ApplyControls();
    std::wstring err;
    if (!g.avatar.Load(g.cfg, &err)) {
        MessageBoxW(g.hwnd, err.c_str(), L"Vpaper Lite - sprite error", MB_ICONERROR);
        return;
    }
    g.loaded = true;
    g.lastFrameSerial = 0; // force a fresh upload/preview paint

    g.audio.Start(g.cfg.micDevice, g.cfg.audioBufferMs, nullptr);

    if (g.cfg.spoutEnabled && !g.spout.Ready()) {
        g.nextSpoutRetry = 0;
        g.spout.Init(nullptr);
    } else if (!g.cfg.spoutEnabled) {
        g.spout.Shutdown();
    }

    if (g.hOverlay) {
        RECT rc;
        GetWindowRect(g.hOverlay, &rc);
        SetWindowPos(g.hOverlay, nullptr, rc.left, rc.top,
                     g.avatar.Width(), g.avatar.Height(), SWP_NOZORDER | SWP_NOACTIVATE);
    }
    UpdateStatus();
}

LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g.hwnd = hwnd; // child controls need it during population
        g.uiFont = CreateFontW(-12, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                               FIXED_PITCH | FF_MODERN, L"Consolas");
        g.populating = true; // suppress change notifications while creating controls
        CreateControls(hwnd);
        PopulateControls();
        return 0;

    case WM_CTLCOLORSTATIC: {
        // Every static control must paint its own background. Drawing the text
        // only (TRANSPARENT + NULL_BRUSH) leaves the previous glyphs on screen:
        // the status box is rewritten ~7 times a second with changing numbers,
        // so each update stacks on top of the last and the "State:" line turns
        // into an unreadable pile. Returning a brush makes the control erase
        // its rectangle before drawing the new text.
        HDC dc = (HDC)wParam;
        SetBkMode(dc, OPAQUE);
        SetBkColor(dc, GetSysColor(COLOR_WINDOW));
        return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    }

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);

        RECT border = { 15, 15, 401, 401 };
        HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, border.left, border.top, border.right, border.bottom);
        SelectObject(hdc, oldBrush);

        if (g.loaded) {
            std::vector<uint32_t> px = g.avatar.MakePreview(384, 384);
            BITMAPINFO bi = {};
            bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bi.bmiHeader.biWidth = 384;
            bi.bmiHeader.biHeight = -384;
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 32;
            bi.bmiHeader.biCompression = BI_RGB;
            StretchDIBits(hdc, 16, 16, 384, 384, 0, 0, 384, 384,
                          px.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
        }

        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_TIMER:
        if (wParam != ID_TIMER) break;
        // Reading ~20 child controls every frame costs more than the actual
        // compositing. Only re-read when a control notified us of a change.
        if (g.controlsDirty) {
            g.controlsDirty = false;
            ApplyControls();
        }
        if (g.loaded) {
            uint64_t now = NowMs();
            g.avatar.Tick(g.cfg, g.audio.Level(), now, g.mouthMode, g.eyeMode);

            // While idle nothing changes: skip texture upload, layered-window
            // update and preview repaint entirely.
            uint64_t serial = g.avatar.FrameSerial();
            if (serial != g.lastFrameSerial) {
                g.lastFrameSerial = serial;
                if (g.cfg.spoutEnabled) {
                    // A failed start (no GPU, stale DLLs, ...) is retried on a
                    // timer instead of once per changed frame, so the status
                    // box keeps the reason visible without hammering D3D11.
                    if (!g.spout.Ready() && now >= g.nextSpoutRetry) {
                        std::wstring err;
                        if (!g.spout.Init(&err)) g.nextSpoutRetry = now + 2000;
                    }
                    if (g.spout.Ready())
                        g.spout.Send(g.avatar.Rgba().data(), g.avatar.Width(),
                                     g.avatar.Height(), g.cfg.spoutName);
                }
                UpdateOverlay();
                // Invalidating the whole client area repaints all ~40 child
                // controls every frame. Only the preview needs redrawing.
                RECT preview = { 15, 15, 401, 401 };
                InvalidateRect(hwnd, &preview, FALSE);
            }
            if (now - g.lastStatus > 150) {
                g.lastStatus = now;
                UpdateStatus();
            }
        }
        return 0;

    case WM_COMMAND: {
        int id = LOWORD(wParam);
        int notify = HIWORD(wParam);
        if (id >= ID_BROWSE0 && id <= ID_BROWSE3) {
            BrowseSprite(ID_SPRITE0 + (id - ID_BROWSE0));
            ApplyControls();
            return 0;
        }
        switch (id) {
        case ID_SAVE: {
            ApplyControls();
            std::wstring err;
            if (SaveConfig(g.cfg, &err))
                MessageBoxW(hwnd, L"Settings saved to config.ini.", L"Vpaper Lite", MB_OK);
            else
                MessageBoxW(hwnd, err.c_str(), L"Vpaper Lite", MB_ICONERROR);
            return 0;
        }
        case ID_RELOAD:
            ReloadAssets();
            return 0;
        case ID_QUIT:
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
            return 0;
        case ID_SPOUT:
        case ID_OVERLAY:
        case ID_TOPMOST:
        case ID_CLICKTHROUGH:
            ApplyControls();
            if (id == ID_SPOUT) {
                if (!g.cfg.spoutEnabled) {
                    g.spout.Shutdown();
                } else {
                    g.nextSpoutRetry = 0; // user asked again: retry right away
                    g.spout.Init(nullptr);
                    g.lastFrameSerial = 0; // push one frame even if idle
                }
            }
            if (id == ID_OVERLAY && g.cfg.overlayEnabled) g.lastFrameSerial = 0;
            return 0;
        case ID_MIC:
            if (notify == CBN_SELCHANGE) {
                ApplyControls();
                g.audio.Start(g.cfg.micDevice, g.cfg.audioBufferMs, nullptr);
                UpdateStatus();
            }
            return 0;
        case ID_BUFMS:
            if (notify == EN_CHANGE) {
                ApplyControls();
                g.audio.Start(g.cfg.micDevice, g.cfg.audioBufferMs, nullptr);
                UpdateStatus();
            }
            return 0;
        case ID_MICRETRY:
            ApplyControls();
            RefreshMicDevices();
            SendMessageW(GetDlgItem(g.hwnd, ID_MIC), CB_SETCURSEL,
                         g.cfg.micDevice < 0 ? 0 : g.cfg.micDevice + 1, 0);
            g.audio.Start(g.cfg.micDevice, g.cfg.audioBufferMs, nullptr);
            UpdateStatus();
            return 0;
        default:
            if (!g.populating && (notify == EN_CHANGE || notify == CBN_SELCHANGE ||
                                  notify == BN_CLICKED))
                g.controlsDirty = true;
            return 0;
        }
    }

    case WM_HOTKEY:
        if (wParam == HK_MOUTH) {
            g.mouthMode = (g.mouthMode == MouthMode::Auto) ? MouthMode::ForceOpen :
                          (g.mouthMode == MouthMode::ForceOpen) ? MouthMode::ForceClosed :
                          MouthMode::Auto;
            UpdateStatus();
        } else if (wParam == HK_EYE) {
            g.eyeMode = (g.eyeMode == EyeMode::Auto) ? EyeMode::ForceClosed : EyeMode::Auto;
            UpdateStatus();
        } else if (wParam == HK_OVERLAY) {
            g.cfg.overlayEnabled = !g.cfg.overlayEnabled;
            SetCheck(ID_OVERLAY, g.cfg.overlayEnabled);
            ApplyControls();
            if (g.cfg.overlayEnabled) g.lastFrameSerial = 0;
        }
        return 0;

    case WM_CLOSE:
        if (g.timer) KillTimer(hwnd, g.timer);
        UnregisterHotKey(hwnd, HK_MOUTH);
        UnregisterHotKey(hwnd, HK_EYE);
        UnregisterHotKey(hwnd, HK_OVERLAY);
        g.audio.Stop();
        g.spout.Shutdown();
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        if (g.uiFont) {
            DeleteObject(g.uiFont);
            g.uiFont = nullptr;
        }
        if (g.overlayDC) {
            if (g.overlayOldBitmap) SelectObject(g.overlayDC, g.overlayOldBitmap);
            if (g.overlayBitmap) DeleteObject(g.overlayBitmap);
            DeleteDC(g.overlayDC);
        }
        PostQuitMessage(0);
        return 0;

    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

bool RegisterClasses(HINSTANCE hInst) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = MainProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = kMainClass;
    if (!RegisterClassExW(&wc)) return false;

    wc.lpfnWndProc = OverlayProc;
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kOverlayClass;
    return RegisterClassExW(&wc) != 0;
}

} // namespace

int Run(HINSTANCE hInst) {
    g.hInst = hInst;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    std::wstring warning;
    LoadConfig(g.cfg, &warning);
    if (!RegisterClasses(hInst)) {
        MessageBoxW(nullptr, L"Could not register window classes.", L"Vpaper Lite", MB_ICONERROR);
        return 1;
    }

    RECT rc = { 0, 0, 800, 570 };
    AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;

    g.hwnd = CreateWindowExW(0, kMainClass, L"Vpaper Lite - PNG VTuber",
                             WS_OVERLAPPEDWINDOW, x, y, w, h,
                             nullptr, nullptr, hInst, nullptr);
    if (!g.hwnd) {
        MessageBoxW(nullptr, L"Could not create main window.", L"Vpaper Lite", MB_ICONERROR);
        return 1;
    }

    ShowWindow(g.hwnd, SW_SHOW);
    UpdateWindow(g.hwnd);

    std::wstring err;
    if (!g.avatar.Load(g.cfg, &err)) {
        MessageBoxW(g.hwnd, err.c_str(), L"Vpaper Lite - sprite error", MB_ICONERROR);
    } else {
        g.loaded = true;
    }

    g.audio.Start(g.cfg.micDevice, g.cfg.audioBufferMs, nullptr);
    if (g.cfg.spoutEnabled) g.spout.Init(nullptr);
    CreateOverlay();

    RegisterHotKey(g.hwnd, HK_MOUTH, MOD_CONTROL | MOD_ALT, 'M');
    RegisterHotKey(g.hwnd, HK_EYE, MOD_CONTROL | MOD_ALT, 'B');
    RegisterHotKey(g.hwnd, HK_OVERLAY, MOD_CONTROL | MOD_ALT, 'O');
    g.timer = SetTimer(g.hwnd, ID_TIMER, (UINT_PTR)(1000 / g.cfg.fps), nullptr);
    g.appliedFps = g.cfg.fps;
    UpdateStatus();

    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    CoUninitialize();
    return 0;
}

} // namespace vl

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    return vl::Run(hInst);
}
