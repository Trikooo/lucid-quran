# AGENTS.md — Lucid Quran Engineering & macOS Liquid Glass Handoff

This file is the authoritative context, architecture map, quality bar, and handoff guide for agents working on **Lucid Quran** (especially when continuing on **macOS** to build native **Liquid Glass UI**).

---

## 1. Project Overview & Current State

**Lucid Quran** is a native, fullscreen, keyboard-driven Madinah mushaf desktop reader built in **C++17 + Qt 6 (QtQuick / QML)** for **macOS (Apple Silicon)**, **Windows (x64)**, and **Linux (Arch / Flatpak)**.

- **Repository:** `https://github.com/Trikooo/lucid-quran` (`master` branch)
- **Baseline commit:** `e351235` (all 18 unit tests passing, zero compiler or QML warnings)
- **App version:** `1.0.0` (keep synced in `src/main.cpp`, `assets/Info.plist`, and `pkgbuild/PKGBUILD` when cutting a release)

### What Has Already Been Built & Verified
1. **Physically-Based 3D Mushaf Renderer & Page-Flip Engine**
   - Custom Madinah mushaf rendering using bundled QCF v4 glyph pack (`data/qcf_v4.pack`), FreeType, and Zstd (`src/mushafrenderer.*`, `src/qcffontmanager.*`, `src/bookframetextures.*`).
   - Physically-based asymmetric 3D book lighting (`src/booklighting.h`): wrapped softbox area light, Kelvin light temperature (`4900K` default), warm multi-bounce parchment shadows, directional gutter/spine occlusion, optional chiaroscuro sunlight shaft, and unified post-paint 3D cotton paper grain baked over calligraphy, Surah banners, and verse rosettes.
   - Hardware-accelerated 3D page-curl shader (`src/bookcurlitem.*`, `src/pagecurlmaterial.*`, `src/shaders/pagecurl.{vert,frag}` + compiled `.spv`) with C¹-continuous matte Oren-Nayar shading synced to the exact same light vector as the resting spread.
   - Floating 360° **Lighting Studio** (`src/LightingStudio.qml`, `F4`) with azimuth/elevation dial, sliders, JSON preset copy, and live preview.
2. **Reading, Navigation & Study Features**
   - Two-page book spread & automatic/manual single-page mode, Tajweed coloring + legend, Surah drawer (`src/SurahDrawer.qml`), omni-search Command Palette (`src/CommandPalette.qml`), page & verse bookmarks (`src/BookmarksSheet.qml`), opposite-page Tafsir panel (`src/TafsirPanel.qml`, `src/tafsirmanager.*`), audio recitation dock (`src/AudioMiniPlayer.qml`, `src/audioengine.*`), floating Quick Action HUD (`src/QuickHud.qml`), live keyboard shortcut remapping (`src/keyrouter.*`), and i18n (`en`, `ar`, `da` with full RTL mirroring via `src/translator.*`).
3. **In-App GitHub Releases Updater, About UI & Native macOS Menu Bar**
   - `src/updatemanager.{h,cpp}` queries `https://api.github.com/repos/Trikooo/lucid-quran/releases/latest`, compares semantic versions, matches OS + CPU arch assets, streams HTTPS downloads inside the app with live progress/speed, stages verified packages, and prompts **Relaunch to Update** (never opens a browser for self-updatable platforms).
   - **macOS:** Native `AppKit` menu bar bridge (`src/macosmenu.h`, `src/macosmenu.mm`) + `assets/Info.plist` wires **Lucid Quran → About Lucid Quran**, **Check for Updates…** (updates dynamically to **Update Available (vX.Y.Z)…**), and **Settings…** (`⌘,`). Clicking About opens a dedicated native popup window (`src/AboutWindow.qml`).
   - **Windows & Linux:** Dedicated **Settings → About** tab (`src/SettingsModal.qml`, Pane 5), subtle accent indicator dots in Settings & Quick HUD, and a dismissible bottom-right floating update pill (`src/Main.qml`).
   - **Dev preview flag:** `--preview-update 1.1.0` simulates the full in-app download → **Relaunch to Update** flow without touching real releases.
4. **Landing Page & Automated Releases**
   - Marketing site in `web/` with OS-aware direct download button and updated screenshots.
   - `.github/workflows/release.yml` automatically builds and publishes Arch (`x86_64`), Flatpak (`x86_64`), macOS (`arm64` `.dmg`, ad-hoc signed), and Windows (`x64` `.zip`) on every `v*` tag push.

---

## 2. Repository Structure

```text
quran.pro                  # qmake project (C++17, Qt 6, platform blocks: linux / macx / win32)
bin/
  build                    # Linux build helper (on macOS, use qmake6 + make or brew Qt path)
  test                     # Builds & runs offscreen QtTest suite (18 tests)
assets/
  Info.plist               # macOS bundle metadata (CFBundleName = "Lucid Quran")
  icon/
    quran.icns / quran.ico # Desktop icons
    apple-liquid-glass/    # Pre-made Liquid Glass icon variants (ClearLight/Dark, Tinted, Default)
src/
  main.cpp                 # Entry point, CLI flags, QML context registration, screenshot capture
  resources.qrc            # Embedded QML, fonts, SVGs (incl. assets/app_icon.svg), SPIR-V shaders
  backend.{h,cpp}          # Mushaf data, navigation, bookmarks, lighting state persistence
  booklighting.h           # Shared 3D book lighting math & user-tuned defaults
  mushafrenderer.{h,cpp}   # Page & spread rasterization + unified cotton paper grain pass
  bookframetextures.{h,cpp}# Leather cover, page stack edges, spine shadows
  bookcurlitem.{h,cpp}     # Interactive 3D page flip physics & scene graph node
  pagecurlmaterial.{h,cpp} # Qt RHI material binding compiled SPIR-V shaders
  keyrouter.{h,cpp}        # Global shortcut router (Latin + Arabic layout safe) & live capture
  theme.{h,cpp}            # Paper palettes (Cream, Sepia, Night) & UI tokens
  translator.{h,cpp}       # Runtime JSON i18n + RTL state
  tafsirmanager.{h,cpp}    # Online + offline cached Tafsir reader
  audioengine.{h,cpp}      # Recitation playback + offline cache
  updatemanager.{h,cpp}    # GitHub Releases checker + in-app download + OS in-place swapper
  macosmenu.{h,mm}         # Native AppKit menu bar bridge (compiled only on macx; inline stub elsewhere)
  Main.qml                 # Root ApplicationWindow, book view, overlays, toasts, update pill
  AboutWindow.qml          # Native standalone About popup window (macOS menu bar target)
  SettingsModal.qml        # 6-tab Settings modal (Appearance, Reading, Offline, Shortcuts, System, About)
  QuickHud.qml             # Floating bottom quick action pill (Ctrl+. / right-click)
  AudioMiniPlayer.qml      # Floating bottom audio dock
  CommandPalette.qml       # Omni-search modal
  SurahDrawer.qml          # Surah & Juz navigation drawer
  BookmarksSheet.qml       # Saved bookmarks sheet
  ShortcutsModal.qml       # Keyboard shortcuts overview
  TafsirPanel.qml          # Opposite-page / split scholarly Tafsir panel
  LightingStudio.qml       # Floating 360° lighting debug & tuning studio (F4)
  UiIcon.qml / Kbd.qml     # Vector canvas icons & keycap badges
tests/
  quran_tests.pro          # Test project (must stay synced with new C++ sources)
  quran_tests.cpp          # 18 automated tests covering data, nav, shortcuts, updater, QML flips
```

---

## 3. Working Style & User Preferences

- **Do not ask the user to preview or approve code diffs.** The user does not write C++ and relies on the agent to own implementation, verification, and polish end-to-end.
- **Draft locally before pushing/deploying.** Commit and push only when asked (or after showing a brief summary of what will be pushed).
- **Be concise and honest.** Front-load answers with short sentences and active voice. Never guess APIs, numbers, or behavior — verify against primary docs or actual build/runtime output.
- **Keep cross-platform builds green.** Changes for macOS must never break Linux (`qmake6` / Arch / Flatpak) or Windows (`MSYS2 UCRT64` in `.github/workflows/release.yml`).

---

## 4. Quality Thresholds & Known Traps

Every change MUST meet these thresholds before handoff:

1. **Zero compiler warnings & zero QML runtime warnings.**
   - Watch for QML binding loops (never bind `minimumHeight: height` when `height` is computed dynamically).
2. **Qt 6 QML strictness:**
   - `font.pixelSize` MUST always be an integer (never `11.5`).
   - `theme.surface`, `theme.accent`, etc. are hex `QString`s — NEVER read `.r`/`.g`/`.b` on them. Always use `Qt.alpha(theme.surface, alpha)` or `Qt.rgba(...)`.
3. **Visual verification is mandatory.**
   - Never assume UI looks right from code alone. Capture real rendered screenshots (on macOS, capture the live window or use `--screenshot` where supported) and inspect them visually across **Cream**, **Sepia**, and **Night** paper modes, plus **RTL Arabic** (`--lang ar`).
4. **Test suite gate:**
   - All tests in `tests/quran_tests.cpp` must pass (`18/18` baseline + new tests for new logic).
   - Keep `tests/quran_tests.pro` updated whenever adding C++ files used by QML/backend.
5. **Objective-C++ (`*.mm`) discipline:**
   - `qmake` does **not** enable `-fobjc-arc` by default. Guard all retain/release/autorelease calls with `#if !__has_feature(objc_arc)` so files compile cleanly under both MRC and ARC.
   - Always compile macOS Objective-C++ files strictly inside `macx { OBJECTIVE_SOURCES += ... }` with clean C++ stubs in headers for `#ifndef Q_OS_MACOS`.
6. **Do not regress the physical Mushaf realism:**
   - Keep the printed book itself matte cotton parchment with the user's tuned lighting defaults in `src/booklighting.h`. Liquid Glass belongs strictly on **floating UI chrome, overlays, panels, and windows** — never over the printed Mushaf pages themselves.

---

## 5. Research Methodology

Follow this workflow before implementing non-trivial macOS / Liquid Glass features:

1. **Primary sources first:** Inspect the actual installed macOS Xcode SDK headers on the machine (e.g., `xcrun --show-sdk-path`, `AppKit/NSGlassEffectView.h`, `AppKit/NSVisualEffectView.h`, Qt 6 macOS platform headers in `$(brew --prefix qt)/include`) and Apple's official macOS 26 Tahoe Human Interface Guidelines & AppKit Liquid Glass docs. Never invent selectors or private APIs.
2. **Audit existing files first:** Read `src/theme.*`, `src/Main.qml`, and each overlay before introducing shared styling primitives so tokens stay unified.
3. **Prototype & measure one surface first:** Build the reusable glass bridge/component on a single high-impact surface (e.g., `QuickHud.qml` or `AboutWindow.qml`), visually inspect it live over Cream, Sepia, and Night pages, verify 60/120Hz frame pacing during 3D page flips, and only then roll it cleanly across the remaining surfaces.
4. **Verify packaging & deployment:** Test `macdeployqt` and check how `.github/workflows/release.yml` builds it (`macos-15` runner vs local macOS 26 SDK — see Section 6).

---

## 6. Next Milestone: Native macOS Liquid Glass UI (Maintainability-First)

### Step 0 — Verify Current macOS Baseline First
Before writing any Liquid Glass code, build and run `HEAD` on macOS:
1. Build locally with Homebrew Qt 6 (`qmake6`, `make`, verify `data/qcf_v4.pack` path inside `quran.app/Contents/Resources/`).
2. Verify `src/macosmenu.mm` + `assets/Info.plist`:
   - Top menu bar reads **Lucid Quran** (not `quran`).
   - **Lucid Quran → About Lucid Quran** pops up `AboutWindow.qml` centered cleanly.
   - **Lucid Quran → Check for Updates…** triggers update check & opens About.
   - **Lucid Quran → Settings…** (`⌘,`) opens Settings.
3. Verify `--preview-update 1.1.0` in-app download progress + **Relaunch to Update**.
4. Verify OpenGL RHI 3D page-curl shader (`src/main.cpp` sets `QSGRendererInterface::OpenGL` on macOS) and check whether Metal RHI + SPIR-V (`pagecurl.*.spv` is already compiled with Qt QSB!) works even better on macOS or if OpenGL should remain untouched. (Test carefully — do not break page-flip rendering!)

### Architectural Goal: Maintainable, Cross-Platform Liquid Glass
We want **real, unmistakable native macOS Liquid Glass** without turning the codebase into two diverging UIs:

1. **Single QML UI, Pluggable Surface Material (No Forked QML Files!)**
   - Create one reusable QML surface component (e.g., `src/GlassSurface.qml` or `src/OverlaySurface.qml`) used by all floating pills, panels, modals, and windows.
   - On **Linux & Windows**, `GlassSurface` renders the existing crisp themed `Rectangle` (`theme.surface`, `theme.surfaceBorder`, `theme.panelRadius`). Zero visual regression on Linux/Windows!
   - On **macOS**, `GlassSurface` binds into native macOS Liquid Glass / backdrop vibrancy cleanly (or coordinates with a lightweight `MacOSGlassBridge` C++/ObjC++ helper in `src/macosglass.{h,mm}`).
2. **Real Native AppKit Integration & Graceful SDK Fallbacks**
   - Check the local SDK & runtime macOS version carefully (`@available(macOS 26, *)` / `NSClassFromString(@"NSGlassEffectView")`):
     - **macOS 26 (Tahoe) runtime:** Use genuine `NSGlassEffectView` / `NSGlassEffectContainerView` where native AppKit windows/views apply (e.g., `AboutWindow`, full-bleed transparent unified titlebar, native vibrancy behind Qt Quick windows or native NSPanel/NSWindow chrome) and high-fidelity real-time backdrop glass refraction inside Qt Quick overlays hovering over the 3D Mushaf canvas.
     - **macOS 12–15 runtime (and GitHub Actions `macos-15` CI!):** Gracefully fall back to `NSVisualEffectView` (`NSVisualEffectMaterialHUDWindow` / `popover` / `sidebar`) so the app **compiles cleanly on `macos-15` CI without `#error`s** AND still looks natively translucent on Sequoia/Sonoma!
   - *Important technical note on Qt Quick + `NSGlassEffectView`:* Qt Quick draws the Mushaf inside a single GPU-backed `NSView` (`QNSView`). An AppKit `NSGlassEffectView` placed *behind* the window refracts the **desktop wallpaper**, whereas floating overlays *inside* the window (`QuickHud`, `SettingsModal`, `CommandPalette`, `TafsirPanel`, `AudioMiniPlayer`, `LightingStudio`) sit **above the Mushaf canvas**! Research the best hybrid approach on macOS:
     - **Window-level native glass** (`AboutWindow`, unified transparent macOS titlebar/toolbar, window corners & native drop shadows) via native AppKit `NSGlassEffectView` / `NSWindow` styling.
     - **In-canvas floating overlays over the Mushaf** via either native child `NSGlassEffectView` / Metal-backed backdrop capture (`ShaderEffectSource` + real refraction/lensing/dispersion/specular-rim Qt RHI shader matching Apple's Liquid Glass material physics!), keeping interaction, focus, keyboard routing (`KeyRouter`), and RTL layout 100% unified in Qt Quick.
     - Evaluate both approaches on live macOS 26 hardware before committing, prioritizing **visual authenticity**, **60/120fps performance**, and **clean, low-maintenance code**.
3. **Target Surfaces (Prioritized)**
   - **Window chrome & icon:** Native macOS unified transparent titlebar (traffic lights floating cleanly over the reading margin when windowed), native window corners/shadow, and integrating the macOS Liquid Glass app icon assets from `assets/icon/apple-liquid-glass/` if appropriate.
   - **Floating pills & bars (highest visual impact):** `QuickHud.qml`, `AudioMiniPlayer.qml`, bottom-right update pill, whisper toast pill.
   - **Standalone native popup:** `AboutWindow.qml` (true native macOS Liquid Glass panel!).
   - **Sheets, drawers & modals:** `SettingsModal.qml` (translucent glass sidebar + crisp content pane), `CommandPalette.qml`, `SurahDrawer.qml`, `BookmarksSheet.qml`, `TafsirPanel.qml`, `ShortcutsModal.qml`, `LightingStudio.qml`.
4. **Maintainability Rules for Liquid Glass**
   - Centralize all glass material tokens (tint, rim highlight, blur/refraction strength, contrast boost for Cream vs. Sepia vs. Night) in `Theme` / `GlassSurface.qml` — never scatter magic opacity constants across 10 QML files.
   - Respect macOS accessibility settings (`NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceTransparency` → cleanly fall back to opaque `theme.surface`!).
   - Keep `KeyRouter` focus, mouse hit-testing, and `quran_tests` offscreen tests 100% intact.
   - Update `.github/workflows/release.yml` only if needed (and verify CI still succeeds on `macos-15` or whatever runner version is targeted).

---

## 7. Quick Commands Reference

```bash
# macOS local build (with Homebrew Qt 6)
export PATH="$(brew --prefix qt)/bin:$PATH"
mkdir -p build && cd build
qmake6 ../quran.pro
make -j$(sysctl -n hw.ncpu)
mkdir -p quran.app/Contents/Resources
cp ../data/qcf_v4.pack quran.app/Contents/Resources/qcf_v4.pack

# Run locally on macOS (normal / update preview / About window / Night mode / Arabic RTL)
./quran.app/Contents/MacOS/quran
./quran.app/Contents/MacOS/quran --preview-update 1.1.0
./quran.app/Contents/MacOS/quran --overlay about-window --preview-update 1.1.0
./quran.app/Contents/MacOS/quran --paper night --lang ar

# Run tests (Linux / macOS)
./bin/test
```
