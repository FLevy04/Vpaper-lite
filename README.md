# Vpaper Lite

A tiny, native Windows PNG VTuber engine. It takes four transparent PNG poses,
picks one from the microphone level, and publishes a transparent frame to
Spout2 and/or a layered desktop overlay.

No Python, no Electron, no game engine: one C++17 executable, ~1 MB of code,
WIC for PNG decoding, `waveIn` for the microphone, and D3D11 + the official
Spout SDK for texture sharing.

## Quick start

1. Double-click `build.bat` (requires Visual Studio 2022 C++ build tools).
   It produces `bin\VpaperLite.exe`, copies the Spout DLLs, `config.ini`, and
   the sample sprites.
2. Run `bin\VpaperLite.exe`.
3. Speak into the microphone. The avatar opens its mouth and jumps slightly;
   when quiet it dims and blinks occasionally.
4. In OBS, add a **Spout2 Receiver** source and select sender `VpaperLite`.
   Enable transparency in the receiver so the PNG alpha is respected.

`tools\generate_samples.ps1` can regenerate the four sample PNGs if you want
to start from something editable.

## Sprite states

| State | Default file |
| --- | --- |
| Mouth closed, eyes open | `assets\mouth_closed_eye_open.png` |
| Mouth open, eyes open | `assets\mouth_open_eye_open.png` |
| Mouth closed, eyes closed | `assets\mouth_closed_eye_closed.png` |
| Mouth open, eyes closed | `assets\mouth_open_eye_closed.png` |

Use PNGs with an alpha channel. They are centered on the output canvas, so
all four should be the same size (512×512 by default). Missing secondary
poses fall back to the first pose.

## Controls

| Action | Result |
| --- | --- |
| Speak | Mouth opens after `OpenDelayMs` above `Threshold`; closes after `CloseDelayMs` below 62% of the threshold |
| `Ctrl+Alt+M` | Cycle mouth override: automatic → forced open → forced shut → automatic |
| `Ctrl+Alt+B` | Toggle forced eye closure (manual blink) |
| `Ctrl+Alt+O` | Show/hide the desktop overlay |
| **Retry** (next to Mic device) | Re-scan inputs and restart capture |
| Drag overlay | Move the overlay window |
| Right-click overlay | Toggle blink |
| Double-click overlay | Hide the overlay |

The settings window exposes all four sprite paths, threshold, open/close
delay, idle dim amount, jump height/duration, blink timing, microphone device,
FPS, canvas size, Spout name, and overlay flags. Text-field changes apply
immediately; **Save settings** writes them to `config.ini`.

## Microphone troubleshooting

The status box (under the preview) shows the selected input, the negotiated
PCM format, the number of detected inputs, and any capture error. The **Mic:**
percentage in that box is the live level; speech typically reads 20-80%.

**Audio buf ms** is the dominant source of mouth latency: it is the length of
each `waveIn` capture buffer. The default 40 ms is a good low-latency value;
lower it to 10-20 ms if your driver supports it, or raise it if the level
becomes jittery. `OpenDelayMs` is an additional debounce on top of this.

If the level stays at zero:

1. Check **Windows Settings → Privacy & security → Microphone**: both
   "Microphone access" and "Let desktop apps access your microphone" must be
   on, then press **Retry**.
2. Select a specific device in **Mic device** instead of "Default input" -
   Windows sometimes maps the default to a headset/mixer that is silent.
   Press **Retry** and watch the meter.
3. Lower **Threshold** (e.g. 10) while testing. Raise it later to avoid
   triggering on room noise.
4. If the status says `Mic ERROR: ...`, that text is the exact `waveIn` error.
   The app tries 16 kHz mono first, then 48/44.1 kHz mono and stereo, so most
   drivers will find a compatible format automatically.

## Transparency

* The Spout texture uses `DXGI_FORMAT_R8G8B8A8_UNORM` with the PNG alpha
  passed through unchanged. OBS's Spout receiver should be set to transparent
  background mode.
* The desktop overlay is a `WS_EX_LAYERED` window updated with
  `UpdateLayeredWindow` and premultiplied alpha.
* Idle dimming multiplies RGB only; alpha is never modified.

## Configuration reference

All options live in `config.ini` next to the executable. See the bundled file
for defaults and comments. Notable keys:

* `Threshold` (0-100) — normalized microphone level needed to open the mouth.
  The live **Mic:** percentage is shown in the status box under the preview.
* `OpenDelayMs` / `CloseDelayMs` — debounce times. Increase if the mouth
  flickers on background noise.
* `DimPercent` — darkening applied while the mouth is closed (0 = none).
* `JumpPx` / `JumpMs` — one smooth hop when speech starts.
* `BlinkMinMs` / `BlinkMaxMs` / `BlinkMs` — random automatic blink timing.
* `SpoutEnabled` / `SpoutName` — sender name seen by Spout receivers.
* `OverlayClickThrough` — set to `1` to let mouse clicks pass through the
  overlay (disables dragging; use `Ctrl+Alt+O` to hide it).

## Performance

The app renders only when pixels actually change. While the avatar is idle it
skips compositing, the Spout texture upload, the layered-window update and the
preview repaint, so an idle instance uses effectively no CPU or GPU. Control
values are read only when a field changes, not on every timer tick.
## Windows security prompts

Windows may warn that the app is "from an unknown publisher". That label comes
from Authenticode signing, not from the code: a freshly built unsigned exe has
no publisher identity at all.

What the build already does:

* embeds a version resource, so Explorer properties, Task Manager and security
  dialogs show a product name, description and copyright instead of a bare file
  name;
* embeds the application manifest (`src/app.manifest`), which declares
  `asInvoker` explicitly. Unsigned executables shipped without an embedded
  manifest are subject to Windows' installer-detection heuristics, which can
  raise an "unknown publisher" elevation prompt for no reason.

What it cannot do without a certificate:

* remove the "unknown publisher" label, or satisfy SmartScreen. Only an
  Authenticode signature does that.

Options, cheapest first:

1. **Stay unsigned.** Local builds run fine; only the prompt is noisy.
2. **Self-signed certificate for your own machine.**
   `powershell -ExecutionPolicy Bypass -File tools\make-signing-cert.ps1 -Password (Read-Host -AsSecureString) -Trust`
   then `set VPAPER_SIGN_SHA1=<thumbprint>` and run `build.bat`.
   This makes Explorer, properties and elevation prompts show the publisher
   name on this PC. It does **not** override SmartScreen: SmartScreen decides
   from certificate reputation, and a self-signed chain has none, so its
   "unrecognized app" block can still appear. Other machines keep seeing
   "unknown publisher" regardless.
3. **Buy an OV or EV code-signing certificate.** EV is trusted by SmartScreen
   immediately; OV earns reputation over downloads. Then set
   `VPAPER_SIGN_SHA1` (thumbprint) or `VPAPER_SIGN_SUBJECT` (subject name) and
   run `build.bat`, or sign by hand:
   `signtool sign /fd SHA256 /td SHA256 /tr http://timestamp.digicert.com bin\VpaperLite.exe`

If Windows blocks a downloaded copy with "Windows protected your PC", the file
carries a Mark-of-the-Web. Either unblock it once with
`Unblock-File -Path bin\VpaperLite.exe`, or build from source locally - the mark
belongs to the downloaded file, not to the app.

## License

The Vpaper Lite source code is released under the [MIT License](LICENSE).
The vendored Spout SDK in `third_party/spout/` keeps its own BSD-style license.

## Build layout

```
src/          C++ sources
third_party/  Spout 2.007.018 SDK headers, import libs and DLLs
assets/       Sample transparent PNG poses
tools/        Sample PNG generator
bin/          Build output (created by build.bat)
```

See `LICENSE` for this project's MIT terms. The SDK files are redistributed
under the Spout BSD-style license; see the copyright header in
`third_party\spout\include\SpoutDX\SpoutDX.h`.
