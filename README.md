# V-PaperLite

An ultra-lightweight, native Windows PNGTuber application built with **C++20, Win32, Direct3D 11, Dear ImGui, miniaudio (WASAPI), and Spout2**.

Designed as a fast, low-overhead alternative for livestreams (~15–25 MB RAM, <1% CPU), **V-PaperLite** renders your 4-state PNG avatar directly on the GPU and streams transparent RGBA frames to OBS Studio via Spout2.

## Features

- **Ultra-Lightweight Native Core**: ~15–25 MB RAM and <1% CPU usage with configurable FPS cap (30 / 60 / 120 FPS).
- **4-State PNG Avatar**:
  1. Eyes Open + Mouth Closed (Idle)
  2. Eyes Closed + Mouth Closed (Blink)
  3. Eyes Open + Mouth Open (Talking)
  4. Eyes Closed + Mouth Open (Talking + Blink)
- **Microphone Voice Detection (WASAPI)**: Device selector, live VU meter with visual threshold marker, sensitivity, gain, and mouth-hold smoothing.
- **Jump Effect on Mouth Open**: Smooth parabolic jump triggered when your mouth opens (with optional continuous hop while talking), customizable jump height and duration.
- **Custom Auto-Blink**: Configurable randomized min/max blink intervals and blink duration.
- **Idle Darkstage**: Automatically dims the avatar with a smooth fade after a configurable silence timeout.
- **OBS Spout2 Compatible**: Zero-copy Direct3D 11 transparent RGBA texture sharing via Spout2 (`SpoutDX`).
- **Stream Mode & Persistent Config**: Hide controls with one click and auto-save all settings to `config.ini`.

## OBS Studio Setup (Spout2)

1. Install the [OBS Spout2 Plugin](https://github.com/Off-World-Live/obs-spout2-plugin).
2. In OBS Studio, add a **Spout2 Capture** source and select **`V-PaperLite`**.
3. **Dual-GPU Laptop Note**: If the Spout2 source appears black in OBS, open **Windows Settings -> System -> Display -> Graphics** and assign both `obs64.exe` and `V-PaperLite.exe` to the same GPU.

## Building from Source

### Option 1: Visual Studio / MSVC Build Tools
Requires **CMake 3.20+**, **Git**, and **Visual Studio 2022** (or Build Tools with *Desktop development with C++*):
```bat
build.bat
```
Output: `build\Release\V-PaperLite.exe`

### Option 2: MinGW-w64 / w64devkit (Lightweight)
Requires **w64devkit** (or MinGW-w64), **CMake**, and **Git**:
```bat
build_mingw.bat
```
Output: `build_mingw\V-PaperLite.exe`

### Option 3: GitHub Actions (Cloud Build)
Push this repository to GitHub and download `V-PaperLite.exe` from the **Actions -> V-PaperLite-Windows-x64** artifact.

## License

This project is licensed under the [MIT License](LICENSE).
