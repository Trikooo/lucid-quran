# AGENTS.md — Lucid Quran Engineering Guide & Cross-Platform Overhaul

This file is the authoritative context, workflow contract, architecture map, and quality bar for any agent working on **Lucid Quran** (on Linux, macOS, Windows, or CI).

---

## 1. Mandatory Agent Workflow Rules

Follow these rules on **every** task without exception:

1. **Skills-First Rule:** Before writing code with any framework, build tool, shader language, or UI toolkit, read the installed skill under `.agents/skills/<skill>/SKILL.md` (and its key reference docs). All 14 stack skills are committed to this repository:
   - **CMake / Qt CMake:** `.agents/skills/cmake/SKILL.md`, `.agents/skills/qt-cmake-project/SKILL.md`
   - **Rust / `wgpu`:** `.agents/skills/rust-best-practices/SKILL.md`, `.agents/skills/wgpu-shaders/SKILL.md`, `.agents/skills/gamedev-wgpu-rendering/SKILL.md`
   - **macOS 27 & iOS 27 SwiftUI / Liquid Glass:** `.agents/skills/swiftui-pro/SKILL.md`, `.agents/skills/swiftui-liquid-glass/SKILL.md`
   - **Linux GPUI:** `.agents/skills/gpui-kit/SKILL.md`, `.agents/skills/gpui-kit-design-guides/SKILL.md`
   - **Windows 11 WinUI 3:** `.agents/skills/winui-app/SKILL.md`
   - **Android Jetpack Compose / JNI:** `.agents/skills/jetpack-compose-performance/SKILL.md`, `.agents/skills/jetpack-compose-adaptive/SKILL.md`, `.agents/skills/android-edge-to-edge/SKILL.md`, `.agents/skills/android-jni-security/SKILL.md`
2. **Update `docs/ROADMAP.md` on Every Commit:** Every commit MUST update [`docs/ROADMAP.md`](./docs/ROADMAP.md) — check off completed items, keep **Current Status** (`Active Phase`, `Current Focus`, `Last Updated`, `Next Action`) accurate, and prepend one line to **Progress Log**.
3. **Follow the Approved Architecture Plan:** Read [`docs/ARCHITECTURE_PLAN.md`](./docs/ARCHITECTURE_PLAN.md) before making structural decisions. Do not revisit already-rejected engines (Qt Quick 3D, Google Filament, Diligent Engine) unless a new primary-source deal-breaker arises; report deal-breakers immediately instead of hacking around them.
4. **No Code-Diff Previews Requested from User:** The user does not write C++/Rust and relies on the agent to own implementation, automated testing, and visual verification end-to-end. Still draft locally and never push, deploy, or open external PRs without user go-ahead.
5. **Never Run `sudo pacman -U`:** On Linux (Arch/Omarchy), fingerprint PAM stalls inside non-interactive terminals. Print the install command for the user instead.

---

## 2. Project Overview & Architectural Direction

**Lucid Quran** is a photorealistic, keyboard-driven Madinah mushaf reader (`https://github.com/Trikooo/lucid-quran`, `master` branch).

### Current Baseline (Phase 0 Complete)
- Monolithic C++17 + Qt 6 (QtQuick / QML) app (`quran.pro`), all **18/18 tests passing** (`./bin/test`), zero compiler/QML warnings.
- Features: QCF v4 Madinah mushaf (`data/qcf_v4.pack`), Tajweed coloring + legend, 360° Lighting Studio (`F4`), Surah drawer, Arabic + Latin fuzzy omni-search, bookmarks, Tafsir panel, Audio recitation dock + offline cache, Quick HUD, Latin + Arabic shortcut remapping, i18n (`en`, `ar`, `da` + full RTL), in-app GitHub Releases updater, native macOS menu bar (`src/macosmenu.mm`), `install.sh`, `install.ps1`, Winget manifests, and landing page (`web/`).

### Approved Target Architecture (Phases 1–5)
See [`docs/ARCHITECTURE_PLAN.md`](./docs/ARCHITECTURE_PLAN.md) and [`docs/ROADMAP.md`](./docs/ROADMAP.md) for full details:
- **Phase 1 — `liblucidcore` (C++20 + CMake, Zero Qt):** Extract all Quran data, search, QCF v4 font loading, shortcuts, Tafsir/Audio state machines, and an unlit FreeType2 + HarfBuzz + ThorVG page rasterizer outputting **unlit Albedo (`RGBA8`) + Material Mask (`R8`: cotton paper / carbon ink / metallic gold leaf)**.
- **Phase 2 — `liblucidbook3d` (Rust `wgpu` + `cbindgen` C ABI):** Real 3D curved book & 1–10 curling-sheet triangle meshes, PBR cotton/ink/gold/leather materials, 2048px PCSS shadow maps, real 3D chiaroscuro spotlight, and 3D raycast hit-testing (native Metal, Vulkan, DX12).
- **Phase 3 — Native Apple App (`apps/apple`):** First-party SwiftUI app for **macOS 27 (Golden Gate)** and **iOS 27** using real Liquid Glass (`.glassEffect()`, `GlassEffectContainer`, Transparency Slider, `@Environment(\.appearsActive)`) floating over native `MTKView` / `CAMetalLayer` (zero Qt, 100% App Store compliant).
- **Phase 4 — Native OS UI Shells:**
  - **Linux (`apps/linux-gpui`):** Bespoke, editorial-styled Rust **GPUI** interface tailored to the Mushaf aesthetic (deliberately independent of Omarchy desktop styling).
  - **Windows 11 (`apps/windows-winui`):** Native **WinUI 3** (Fluent / Mica) over DX12.
  - **Android (`apps/android`):** Native **Jetpack Compose** (Material 3 / Material You) over Vulkan `SurfaceView`.
- **Phase 5 (Final) — Hardware Ray Tracing & Progressive Path Tracing:** Dynamic BLAS/TLAS refitting, `EXPERIMENTAL_RAY_QUERY` soft area shadows & multi-bounce inter-page GI, temporal SVGF denoiser (optional MetalFX on Apple Silicon), and `0%` idle GPU power once converged.

---

## 3. Current Repository Structure

```text
.agents/skills/            # 14 committed AI skills (CMake, Rust/wgpu, SwiftUI/Liquid Glass, GPUI, WinUI 3, Android)
docs/
  ARCHITECTURE_PLAN.md     # Full approved 5-phase architecture plan & engine audit
  ROADMAP.md               # Living roadmap (MUST be updated on every commit)
quran.pro                  # Legacy qmake build (replaced/wrapped by root CMakeLists.txt in Phase 1)
bin/
  build                    # Linux build helper
  test                     # Offscreen automated test runner (18/18 baseline)
assets/
  Info.plist               # macOS bundle metadata (CFBundleName = "Lucid Quran")
  icon/apple-liquid-glass/ # Pre-made Apple Liquid Glass icon assets
data/
  qcf_v4.pack              # Bundled QCF v4 Zstd-compressed glyph pack (59 MB)
src/                       # Current Qt 6 desktop app (being decoupled into core/ + apps/desktop-qt/)
tests/                     # Automated test suite
web/                       # Landing page (Vite + React)
winget/                    # Windows Package Manager manifests
install.sh / install.ps1   # macOS curl and Windows PowerShell installers
```

---

## 4. Quality Thresholds & Known Traps

1. **Zero compiler warnings & zero runtime/QML warnings.**
2. **Verify everything against primary sources or live output:** Inspect real SDK headers, crate docs, compiler output, and rendered screenshots — never guess APIs or numbers.
3. **Visual verification is mandatory:** Capture real rendered screenshots and inspect them across **Cream**, **Sepia**, and **Night** paper modes plus **Arabic RTL** (`--lang ar`) and diagonal corner peels with Chiaroscuro ON/OFF.
4. **Never compromise the printed Mushaf realism:** Keep the printed book matte cotton parchment with metallic gold leaf ornaments and carbon ink. Platform glass/translucent chrome belongs strictly on floating UI controls, panels, and windows — never over the book pages themselves.
5. **Respect accessibility & system integration:** Honor Reduce Transparency / Transparency Slider / inactive window dimming (`appearsActive`) on Apple platforms, and keep keyboard shortcuts working across both Latin and Arabic keyboard layouts.
6. **Qt 6 QML strictness (while Qt desktop shell is active):**
   - `font.pixelSize` must always be an integer.
   - `theme.*` color strings are hex `QString`s — use `Qt.alpha(...)` / `Qt.rgba(...)`, never `.r`/`.g`/`.b`.
   - Objective-C++ (`*.mm`) compiled via `qmake` must guard retain/release with `#if !__has_feature(objc_arc)` and stub cleanly when `#ifndef Q_OS_MACOS`.
7. **Test suite gate:** Keep all existing 18 tests passing (`./bin/test`) plus new `ctest` (`core/tests/`) and `cargo test` (`engine3d/`) suites green on every milestone.

---

## 5. Quick Commands

```bash
# Build & run automated test suite (Linux)
./bin/build
./bin/test

# Run app locally with useful test flags
./build/quran --paper night --lang ar
./build/quran --preview-update 1.1.0
```
