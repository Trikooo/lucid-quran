# Lucid Quran — Architecture Overhaul Roadmap

> **Commit Rule:** Update this file in **every commit** — check off finished items, update **Current Status**, and prepend one line to the **Progress Log**.
> **Full Specification:** [`docs/ARCHITECTURE_PLAN.md`](./ARCHITECTURE_PLAN.md)

## Current Status

- **Active Phase:** Phase 0 Complete → Ready for **Phase 1 (`liblucidcore` + CMake)**
- **Current Focus:** Architecture plan, living roadmap, and all 14 project AI skills committed; awaiting go-ahead to begin Phase 1
- **Last Updated:** 2026-12-09
- **Next Action:** Read `.agents/skills/cmake/SKILL.md` and `.agents/skills/qt-cmake-project/SKILL.md`, then bootstrap root `CMakeLists.txt` + `core/CMakeLists.txt`

---

## Phase Overview

| Phase | Milestone | Status | Primary Deliverables |
| :---: | :--- | :---: | :--- |
| **0** | Pre-Overhaul Baseline & Tooling | ✅ Done | v1.x Qt desktop app, 18/18 tests, in-app updater, installers, 14 AI skills, architecture plan |
| **1** | Qt-Free Core (`liblucidcore`) + CMake | ⬜ Next | CMake build, C++20 `liblucidcore`, FreeType2+HarfBuzz+ThorVG unlit Albedo + Material Mask rasterizer |
| **2** | 3D PBR Book Engine (`liblucidbook3d`) | ⬜ Planned | Rust `wgpu` C ABI, real 3D book/curl meshes, PBR cotton/ink/gold/leather, 2048px PCSS + 3D chiaroscuro |
| **3** | Native Apple App (macOS 27 & iOS 27) | ⬜ Planned | SwiftUI + real Liquid Glass (`.glassEffect()`, Transparency Slider, `appearsActive`) over native `MTKView` |
| **4** | Native OS Shells (Linux, Windows, Android) | ⬜ Planned | Bespoke editorial Linux GPUI, Windows 11 WinUI 3 (Mica), Android Jetpack Compose (Material 3) |
| **5** | Hardware Ray Tracing & Path Tracing | ⬜ Planned | Dynamic BLAS/TLAS, `rayQuery` soft shadows & multi-bounce GI, SVGF / MetalFX denoiser, 0% idle power |

---

## Detailed Checklist

### Phase 0 — Baseline & Tooling ✅
- [x] Complete Qt 6 desktop feature baseline (QCF v4 mushaf, Lighting Studio, Tajweed, Tafsir, Audio, Omni-Search, Shortcuts, i18n RTL, In-App Updater, 18/18 tests)
- [x] Ship macOS `install.sh`, Windows `install.ps1`, Winget PR (`microsoft/winget-pkgs#501690`), and redesigned landing page download hub
- [x] Complete engine deal-breaker audit (selected Rust `wgpu` + C++20 `liblucidcore`) and codebase decoupling audit
- [x] Install and verify all 14 project AI skills in `.agents/skills/`
- [x] Commit architecture plan (`docs/ARCHITECTURE_PLAN.md`), living roadmap (`docs/ROADMAP.md`), and updated `AGENTS.md`

### Phase 1 — Build System & Qt-Free Core (`liblucidcore`) ⬜
- [ ] Read `.agents/skills/cmake/SKILL.md` and `.agents/skills/qt-cmake-project/SKILL.md`
- [ ] Add root `CMakeLists.txt` and `core/CMakeLists.txt` keeping `./bin/build` and `./bin/test` green
- [ ] Define `core/include/lucid/core.h` and C-ABI `core/include/lucid/lucid_c.h`
- [ ] Extract `booklighting.h` (pure C++20)
- [ ] Extract `search_engine` (UTF-8 / `u32string`, Latin folding, `std::popcount`)
- [ ] Extract `qcffontmanager` (FreeType2 + Zstd + `mmap` / `MapViewOfFile`)
- [ ] Extract `quran_core` (`mushaf.json`, navigation, bookmarks, lighting state, atomic persistence) + thin Qt adapter
- [ ] Extract `shortcut_engine` (Latin + Arabic layouts, modal state, conflict swapping) + thin Qt adapter
- [ ] Extract `tafsirmanager`, `audioengine`, and SemVer/release parser behind `IHttpClient` / `IAudioPlayer`
- [ ] Extract `page_rasterizer` (FreeType2 + HarfBuzz + ThorVG) outputting **unlit Albedo (`RGBA8`) + Material Mask (`R8`)**
- [ ] Add `ctest` unit suite in `core/tests/` and verify all 18 desktop regression tests pass with zero warnings

### Phase 2 — Real 3D Book Engine (`liblucidbook3d` in Rust `wgpu`) ⬜
- [ ] Read `rust-best-practices`, `wgpu-shaders`, and `gamedev-wgpu-rendering` skills
- [ ] Scaffold `engine3d/` crate (`wgpu` + `cbindgen` → `lucidbook3d.h`) and integrate into CMake
- [ ] Implement 3D geometry (`mesh.rs`): beveled leather cover/spine, dynamic page blocks, curved spread meshes, 1–10 animated curling sheet meshes
- [ ] Implement GPU-generated cotton-fiber & leather normal/roughness maps (`textures.rs`)
- [ ] Implement Tier 1 shaders: `shadow.wgsl` (2048px PCSS), `book_pbr.wgsl` (Oren-Nayar/Sheen cotton, carbon ink, metallic gold leaf, 3D chiaroscuro spotlight, warm bounce, ACES/AgX)
- [ ] Implement 3D camera raycast `hit_test_book(screen_x, screen_y) -> (page, u, v)`
- [ ] Wire Qt desktop `BookCurlItem` to `liblucidbook3d` and verify golden-frame renders (zero ghost shadows on diagonal peels) + `cargo test` + `./bin/test`

### Phase 3 — Native Apple App (`apps/apple` — macOS 27 & iOS 27) ⬜
- [ ] Read `swiftui-pro` and `swiftui-liquid-glass` skills
- [ ] Scaffold multiplatform Xcode project (`macOS 27 Golden Gate` + `iOS 27`) linking `liblucidcore` + `liblucidbook3d`
- [ ] Build `MetalBookView.swift` (`MTKView` / `CAMetalLayer`, 120Hz ProMotion, trackpad/mouse/touch peel & 3D verse hit-testing)
- [ ] Build native Liquid Glass overlays (`.glassEffect()`, `GlassEffectContainer`, Transparency Slider, `appearsActive`, Reduce Transparency fallback): Quick HUD, Audio Dock, Tafsir Panel, Settings, Command Palette, Surah Drawer, Bookmarks, Lighting Studio, About
- [ ] Wire `KeyboardBridge.swift` (Latin + Arabic shortcuts), native macOS menu bar, `NSURLSession`, `AVPlayer`, and Liquid Glass app icon
- [ ] Visually verify Cream / Sepia / Night + Arabic RTL on macOS 27 and iOS 27

### Phase 4 — Native OS UI Shells (Linux, Windows 11, Android) ⬜
- [ ] **Linux (`apps/linux-gpui`):** Read `gpui-kit` & `gpui-kit-design-guides`; build bespoke editorial Mushaf GPUI shell (RTL/BiDi verified, Vulkan surface sharing)
- [ ] **Windows 11 (`apps/windows-winui`):** Read `winui-app`; build native WinUI 3 (Fluent / Mica) shell over DX12 `liblucidbook3d`
- [ ] **Android (`apps/android`):** Read all 4 Android Compose/JNI skills; build native Jetpack Compose (Material 3) shell over Vulkan `SurfaceView`
- [ ] Update `.github/workflows/release.yml` for all native platform targets

### Phase 5 (Final) — Hardware Ray Tracing & Progressive Path Tracing ⬜
- [ ] Implement adapter RT detection (`EXPERIMENTAL_RAY_TRACING_ACCELERATION_STRUCTURE` + `EXPERIMENTAL_RAY_QUERY`) + quality setting (`Auto` / `Raster PBR` / `Hybrid RT` / `Path Traced`)
- [ ] Implement static cover BLAS + per-frame dynamic page BLAS/TLAS refitting (<0.15 ms)
- [ ] Implement Hybrid RT mode (G-buffer + jittered area-light shadow rays + warm bounce + temporal SVGF / optional MetalFX denoiser)
- [ ] Implement Progressive Path-Traced idle accumulation (`32–64 spp` → `0%` idle GPU power)
- [ ] Visually verify Tier 1 vs. Tier 2 side-by-side renders and frame-time budgets across platforms

---

## Progress Log

- **2026-12-09** — Committed all 14 project AI skills (`.agents/skills/`), architecture overhaul plan (`docs/ARCHITECTURE_PLAN.md`), living roadmap (`docs/ROADMAP.md`), and updated `AGENTS.md`. Ready for Phase 1.
- **2026-12-09 (`d74e3ce`)** — Fixed 3D chiaroscuro projection & curl lighting in legacy 2D Qt shader before pivoting to full 3D engine overhaul.
- **2026-12-09 (`e351235`–`4c051fb`)** — Shipped in-app GitHub Releases updater, native macOS menu bar, `install.sh` / `install.ps1`, Winget PR #501690, and redesigned landing page download hub.
