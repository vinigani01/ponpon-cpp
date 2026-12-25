# Ponpon Native

A lightweight, native Windows desktop companion written in **C++20**, **Direct3D 11**, and **DirectComposition** — no Electron, no Chromium, and no WebView runtime.

> Lives right above your taskbar with ~0% idle CPU and a ~12 MB active working set under memory pressure, featuring a volumetric SDF raymarched hamster rendered via HLSL SM 5.0.

---

## Features

### Companion & Interactions
- **Volumetric 3D Hamster (`shaders/ponpon.hlsl`)** — Soft raymarched fur, natural breathing, blinking, ear twitches, and real-time cursor eye/head gaze tracking.
- **Interactive Actions** — Feed seeds (with chewing animation and a `"nam nam nam"` speech bubble), play with a physics-driven ball, trigger zoomies, toggle naps, or hide at the screen edge.
- **Draggable Props & World** — Left-drag Ponpon, the wooden **House**, the **File Drawer** cabinet, or the **Break Together** signpost anywhere along the desktop floor.
- **Sleep Nest & Study Mode** — Curled wood-shaving sleep nest when napping, plus mini desk clock and open book props during active focus sessions.
- **First Arrival Experience** — Guided one-time onboarding bubbles when launching for the first time (replayable via **Factory Reset**).
- **Modern Top-Centered UI** — All menus and panels open centered directly above Ponpon and stay anchored to the menu position when launched from it. Includes **More Options** → **Back**, **Scale** (`75%`, `100%`, `125%`, `150%`), **Factory Reset**, and **Quit Ponpon**.

### Productivity Tools
- **Break Together** — Work/break timer synced to a wooden desktop signpost (with live countdown and pause indicator), silent break toast notifications, and a settings panel.
- **Anti-Distraction** — Pair with the included browser extension (`browser-extension/`) via a local loopback bridge to track distracting sites, nudge with gentle countdown bubbles, and enforce per-domain daily limits.
- **Reminders** — Schedule reminders with snooze/dismiss bubbles and a compact missed-reminder badge when any pass unacknowledged.
- **File Drawer** — A miniature floor-side filing cabinet with native Windows OLE drag-and-drop support so you can stash and pull out frequently used files without cluttering your desktop.

### Desktop Integration
- Frameless, transparent, always-on-top overlay (`WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW`).
- Dynamic click-through (`WS_EX_TRANSPARENT`) across empty desktop space so clicks pass straight through to apps underneath.
- Per-Monitor DPI aware for crisp rendering across mixed-DPI displays.

---

## Performance & Memory Optimizations

Ponpon Native is engineered to stay invisible in Task Manager while preserving full 60 FPS motion quality:

| Optimization | How It Works | Impact |
| :--- | :--- | :--- |
| **Bottom-Strip Swapchain (35%)** | Sizes the DX11 swapchain to the bottom **35%** of the work area (`1920 × 361` on 1080p) using `DirectComposition` `SetOffsetY`. Auto-expands to full height if Ponpon, the ball, drawer, or particles rise above the strip, commits the visual offset atomically after `Present`, and shrinks back after a 2s cooldown. Popups/bubbles use separate Win32 windows and never trigger expansion. | Swapchain drops **~15.1 MB → ~5.3 MB** on 1080p (**~9.8 MB** saved) |
| **Zero Resident `d3dcompiler_47.dll`** | Removes static `d3dcompiler` linking. All **9 shaders** (including sprite and clear shaders) are cached in `shader_cache_v6.bin`. `d3dcompiler_47.dll` is loaded dynamically via `LoadLibraryW` *only* on a cache miss and freed immediately afterward. | **~4–6 MB** saved on every normal launch; works cleanly with MSYS2 (no `fxc.exe` needed) |
| **Lazy Popup Window Creation** | Creates only the main overlay `HWND` at startup. All **12 secondary windows** (context menu, panels, bubbles, dialogs, study props) are created on first use. | Faster launch & lower baseline Win32/GDI memory |
| **Offscreen Sleep-Nest Cache** | Bakes the layered wood-shaving sleep nest into cached offscreen back/front textures instead of re-emitting individual flakes each frame. | **115 → 2 draw calls/frame** while sleeping |
| **Dirty-Rect Clears & `Present1`** | Tracks a 2-slot flip-buffer history and clears/presents only the pixel regions modified on the last frame instead of wiping the entire render target. | Dramatically lowers GPU bandwidth & DWM work |
| **Smart Idle Frame Pacing** | Dynamically paces rendering without dropping responsiveness: **60 FPS** active/dragging/menus, **30 FPS** calm idle, **20 FPS** sleeping, **8 FPS** hidden. Wakes immediately on interaction. | **~0% CPU** at rest |
| **Adaptive Shader Quality** | Measures GPU timestamps and adjusts raymarch quality smoothly (starting from eco and ramping up when GPU headroom is confirmed). | Prevents stutter on integrated GPUs |
| **Startup Working-Set Trim** | Calls `SetProcessWorkingSetSize(-1, -1)` once right after shader warmup to release cold one-time initialization pages from active RAM. | Clean **~12–20 MB** baseline immediately after launch |

---

## Project Structure

```text
.
├── .github/workflows/  # GitHub Actions CI (builds setup exe + extension zip)
├── src/                # C++20 engine, DX11 renderer, Win32 UI & controllers
├── shaders/            # HLSL SM 5.0 shader source (ponpon.hlsl)
├── resources/          # Windows resource script (ponpon.rc) & icon.ico
├── installer/          # Inno Setup 6 script (ponpon.iss)
├── browser-extension/  # Companion extension for Anti-Distraction
├── CMakeLists.txt      # CMake build configuration
├── .gitignore          # Ignores build output, binaries & IDE files
└── README.md
```

> **Note:** Do not commit the generated `build/` directory to Git. Add `build/` to your `.gitignore` and attach compiled `PonponNative.exe` binaries to GitHub Releases instead.

---

## Prerequisites

- **Windows 10 / 11** with Direct3D 11 and DirectComposition support
- **MSYS2 UCRT64** (`C:\msys64\ucrt64\bin`) with `g++`, `cmake`, and `ninja` (or `mingw32-make`), plus Direct3D 11 headers *(MSVC is also supported)*

---

## Build & Run

From inside the `native-cpp/` folder in PowerShell:

### Release Build (Ninja)
```powershell
cmake -B build -S . -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
.\build\PonponNative.exe
```

> If your `build/` folder was previously configured with **MinGW Makefiles**, just run `cmake --build build` — or delete `build/` before switching generators to Ninja.

### Debug Build (`gdb`)
```powershell
cmake -B build-debug -S . -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build-debug
gdb .\build-debug\PonponNative.exe
```

### Browser Extension (Anti-Distraction)
See [`browser-extension/README.md`](browser-extension/README.md) to load and pair the unpacked extension for website tracking and daily limit nudges.

---

## Runtime Data & Shader Cache

User state, logs, and compiled shader bytecode are stored locally in:

```text
%LOCALAPPDATA%\PonponNative\
```

- **Shader cache:** `shader_cache_v6.bin` (~411 KB, automatically regenerated if missing or if `ponpon.hlsl` changes).
- **Safe cleanup of older caches** (if upgrading from earlier builds):
  ```powershell
  Remove-Item "$env:LOCALAPPDATA\PonponNative\shader_cache_v[2-5].bin" -ErrorAction SilentlyContinue
  ```
