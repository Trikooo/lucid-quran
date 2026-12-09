# Lucid Quran — Photorealistic 3D Engine & Cross-Platform Architecture Plan

> **Living Status:** Track current progress and active checkboxes in [`docs/ROADMAP.md`](./ROADMAP.md).
> **Skills-First Rule:** Every framework/tool in this plan has an installed skill under [`.agents/skills/`](../.agents/skills/). Read the relevant `SKILL.md` before writing code for any phase.

## 1. Goal Description

Lucid Quran originally rendered the Madinah mushaf using a hand-written 2D analytic page-curl shader (`src/shaders/pagecurl.frag`) and baked CPU page lighting (`src/booklighting.h`) inside a monolithic Qt 6 application. As exposed by diagonal corner peels and chiaroscuro sunlight beams, faking 3D shadows and multi-bounce light transport in 2D breaks down at edge cases and hits a hard ceiling far short of true photorealism.

This plan defines a **full, no-compromise architectural overhaul** to achieve five goals simultaneously:
1. **True Photorealistic 3D Mushaf:** Replace all 2D lighting/shadow approximations with a real 3D curved book & page-curl triangle mesh, real PBR materials (matte cotton paper, absorbed carbon ink, shimmering metallic gold leaf ornaments, pebbled leather cover), real shadow maps on all GPUs, and **hardware ray tracing / progressive path tracing** on capable hardware (Apple Silicon M3/M4, iPhone 15 Pro+, NVIDIA RTX, AMD RDNA2+, modern Android Vulkan).
2. **Qt Independence:** Extract all domain logic, search, typography, state, audio/tafsir engines, and shortcuts into a portable, zero-Qt C++20 core library (`liblucidcore`) so the project is never locked into Qt or its licensing.
3. **Genuine Native Liquid Glass on macOS 27 & iOS 27:** Ship a first-party **SwiftUI + Metal (`MTKView`)** app for **macOS 27 (Golden Gate)** and **iOS 27** using Apple's real `.glassEffect()`, `GlassEffectContainer`, system Liquid Glass Transparency Slider integration, and `@Environment(\.appearsActive)` window focus dimming floating directly over the live 3D Metal book — 100% Apple App Store compliant.
4. **Native UI Per OS + Bespoke Linux GPUI:** Ship true platform-native UI on Apple (SwiftUI), Windows 11 (WinUI 3), and Android (Jetpack Compose Material 3), plus a **bespoke, editorial-styled GPUI interface on Linux** tailored specifically to the Mushaf aesthetic (deliberately independent of Omarchy desktop styling).
5. **Zero Regressions:** Preserve every existing reading feature, Tajweed, Tafsir, Audio, Offline Cache, Bookmarks, Omni-Search, Lighting Studio, In-App Updater, and full Latin + Arabic keyboard shortcut remapping across all phases.

---

## 2. Deal-Breaker Research & Engine Selection

Every major cross-platform 3D engine was audited against primary documentation for **PBR + Hardware Ray/Path Tracing + Permissive License (iOS App Store safe) + Native Apple Metal + Linux/Windows/Android**:

| Engine | License | Real 3D PBR + Shadow Maps | Hardware Ray / Path Tracing | Native Apple Metal | Verdict |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Qt Quick 3D** | **GPLv3 only** (open source) | Yes | No | Yes (Metal) | **REJECTED (Deal-Breaker):** GPLv3 is legally incompatible with Apple's iOS App Store terms without a paid Qt Commercial license. |
| **Google Filament** | Apache 2.0 | Yes (excellent) | **No (explicitly excluded from roadmap)** | Yes (Metal) | **REJECTED (Deal-Breaker):** Maintainers ruled out hardware RT/path tracing; Linux prebuilts also use Clang+`libc++` (ABI clash with GCC) and Windows prebuilts require MSVC. |
| **Diligent Engine** | Apache 2.0 (core) / **Commercial (Metal)** | Yes (`DiligentFX`) | Vulkan & DX12 only in OSS | **Closed-source / Commercial only** | **REJECTED (Deal-Breaker):** Public OSS repo forces MoltenVK on macOS/iOS (no native Metal 3/4 RT). |
| **The Forge** | Apache 2.0 (PC/Mobile) | Yes | Yes (Vulkan, DX12, Metal) | Yes | **Runner-Up:** Solid C++ RT, but relies on custom FSL shader syntax, no official CMake, heavy game-engine boilerplate, and awkward embedding inside SwiftUI/Qt UI lifecycles. |
| **Rust `wgpu` (`liblucidbook3d`)** | **MIT / Apache 2.0** | **Yes** (custom WGSL PBR + PCSS) | **Yes** (`VK_KHR_ray_query`, `MTLAccelerationStructure`, `DXR`) | **Yes (100% OSS native Metal)** | **SELECTED:** Single unified WGSL codebase targeting native Metal, Vulkan, DX12, and WebGPU; zero C++ ABI clashes via C FFI; embeds cleanly in SwiftUI `MTKView`, Qt 6, GPUI, WinUI 3, and Android `SurfaceView`. |

**Why `wgpu` wins — and its honest caveat:**
`wgpu` is the only 100% permissive open-source stack providing **native Metal (macOS/iOS) + native Vulkan (Linux/Android/Windows) + native DX12 (Windows)** with **hardware ray queries** across all three backends from a single shading language (`WGSL`) and a clean `extern "C"` boundary (zero `libc++` vs `libstdc++` or MSVC vs MinGW ABI issues).

*Caveat:* `wgpu`'s hardware ray-query features (`EXPERIMENTAL_RAY_QUERY`, `EXPERIMENTAL_RAY_TRACING_ACCELERATION_STRUCTURE`) are flagged experimental and pin to exact `wgpu` crate versions via `Cargo.lock`. On Apple M3/M4 & iPhone Pro hardware, unlocking Apple's neural **MetalFX Denoiser** (Metal 4) uses an optional ~100-line native Metal interop hook (otherwise the portable WGSL temporal SVGF denoiser runs identically on every GPU).

---

## 3. Approved Architecture & Phase Order

1. **Toolchain:** C++20 + CMake (`liblucidcore`), Rust + `wgpu` (`liblucidbook3d`), SwiftUI (`macOS 27 / iOS 27`), GPUI (bespoke Linux UI), WinUI 3 (Windows 11), Jetpack Compose (Android).
2. **Phase Order:**
   - **Phase 1:** Qt-free C++20 `liblucidcore` + CMake (hosted inside Qt 6 desktop shell with 0 regressions).
   - **Phase 2:** Real 3D PBR + PCSS Shadow Maps `liblucidbook3d` (Rust `wgpu` + C ABI, hosted in Qt 6 desktop shell).
   - **Phase 3:** Native Apple App (`apps/apple` — macOS 27 Golden Gate & iOS 27 SwiftUI Liquid Glass over `MTKView`).
   - **Phase 4:** Native OS UI Shells (bespoke editorial Linux GPUI, Windows 11 WinUI 3, Android Jetpack Compose).
   - **Phase 5 (Final):** Hardware Ray Tracing & Progressive Path Tracing (`VK_KHR_ray_query` / `MTLAccelerationStructure` / `DXR` + SVGF / MetalFX denoiser).
3. **2D Hotfix:** Skipped — go straight into the full overhaul.
4. **Skills-First Rule:** Read the corresponding installed skill in `.agents/skills/` before implementing each phase.

```mermaid
flowchart TB
    subgraph Core["Shared Portable Core (Zero Qt, MIT / Apache 2.0)"]
        LC["liblucidcore (C++20 / C ABI)\n• mushaf.json model, navigation, bookmarks, state\n• QuranSearchEngine (Arabic + Latin fuzzy)\n• QcfFontManager (FreeType2 + Zstd)\n• Unlit Page Rasterizer (FreeType2 + HarfBuzz + ThorVG)\n• ShortcutEngine (key tables & modal state)\n• Tafsir & Audio state machines (IHttpClient / IAudioPlayer)"]
        LB["liblucidbook3d (Rust wgpu / C ABI)\n• Real 3D Book & Curl Mesh Simulator\n• PBR Materials: Cotton Paper, Carbon Ink, Gold Foil, Leather\n• Tier 1: 2048px PCSS Shadow Maps + 3D Chiaroscuro Projector\n• Tier 2: Hardware Ray-Traced Shadows + Progressive Path-Traced GI\n• Temporal SVGF Denoiser (optional MetalFX on Apple)"]
    end

    subgraph Shells["Native Platform UI Shells"]
        Apple["macOS 27 Golden Gate & iOS 27\nSwiftUI + Liquid Glass\n(.glassEffect, GlassEffectContainer, appearsActive)\nHosts native MTKView / CAMetalLayer"]
        Linux["Linux\nBespoke GPUI (editorial Mushaf UI)\n(Qt 6 hosts liblucidbook3d during transition)"]
        Windows["Windows 11\nWinUI 3 (Fluent / Mica)\n(Qt 6 hosts liblucidbook3d during transition)"]
        Android["Android\nJetpack Compose (Material 3)\nHosts Vulkan SurfaceView"]
    end

    LC -->|"Unlit Albedo + Material Mask RGBA\n(zero baked lighting!)"| LB
    Apple --> LC
    Apple --> LB
    Linux --> LC
    Linux --> LB
    Windows --> LC
    Windows --> LB
    Android --> LC
    Android --> LB
```

### Key Architectural Breakthrough: Unlit Albedo + Material Mask Textures

Previously, `MushafRenderer` baked calligraphy, paper grain, spine shadows, and chiaroscuro into a single flat bitmap — causing baked shadows to move unnaturally when pages curled.

In the new architecture:
- **`liblucidcore` outputs pure, unlit, razor-sharp page maps:**
  - **Albedo Texture (`RGBA8`):** Pure pigment color (warm cotton base, matte carbon ink, Tajweed pigments, gold ornament pigment) with **zero baked lighting or shadows**.
  - **Material Mask Texture (`R8`):**
    - `0` = **Cotton paper** (Oren-Nayar / Sheen diffuse, `roughness = 0.88`, high-frequency 3D cotton fiber normal map, subtle backlit subsurface translucency).
    - `1` = **Printed carbon ink** (micro-recessed into fiber texture, `roughness = 0.72`, zero plastic glare).
    - `2` = **Metallic gold leaf** on Surah banners & Ayah rosettes (`metallic = 0.86`, `roughness = 0.28`) — catches warm metallic glints as pages turn under light.
- **`liblucidbook3d` owns 100% of lighting, shadows, and paper relief in real 3D space.**

---

## 4. Photorealistic 3D Book & Ray/Path Tracing Design

### Real 3D Geometry (Zero 2D Fakes)
- **Hardcover Boards & Leather Spine:** Beveled 3D meshes with procedural/baked pebble-grain leather normal & roughness maps and stitched headband accents.
- **Page Block & Fore-Edge Stacks:** 3D extruded left/right paper blocks whose heights dynamically shift with reading progress (`page 1` → thick left stack; `page 604` → thick right stack) with layered micro-sheet normal stripes.
- **Resting Curved Spread Meshes:** Dynamic `64 × 48` subdivided grids per page deformed by the exact physical gull-wing spine arch profile (`pageArchHeight(u)`).
- **Curling Sheet Meshes (1 to 10 simultaneous sheets for wind riffles):** Real `72 × 56` double-sided 3D triangle meshes deformed continuously by the exact conical/cylindrical curl kinematics (preserving all existing drag-to-peel, mid-air catch, keyboard flip, and wind-riffle physics). Vertices carry analytical smooth normals and UVs for both front and back faces.

### Two-Tier Real-Time Lighting Pipeline (Automatic Hardware Detection)

| Feature | Tier 1 — Universal PBR + Shadow Maps (Every GPU) | Tier 2 — Hardware Ray Tracing & Progressive Path Tracing (M3/M4, iPhone 15 Pro+, RTX, RDNA2+, Vulkan RT) |
| :--- | :--- | :--- |
| **Shadows** | 2048×2048 PCF / **PCSS** (Percentage-Closer Soft Shadows: sharp near contact, softly blurred far from page) | **Hardware Ray-Traced Soft Area Shadows** (`rayQuery` jittered over the real 3D area light disk — pixel-exact umbra & penumbra at every corner peel angle) |
| **Chiaroscuro Window Beam** | Real 3D spotlight with window-frame gobo cookie projected through the 3D scene onto both flat and curling meshes | Real 3D area light positioned behind a literal virtual window frame aperture in the acceleration structure |
| **Inter-Page Warm Bounce (GI)** | Analytic hemisphere irradiance + screen-space warm radiosity bounce between facing left/right pages & inside the spine valley | **Real 2-to-3 Bounce Path-Traced Global Illumination** — light physically reflects off the sunlit cream page into the shadowed spine crease and under the curling sheet |
| **Idle vs. Motion Quality** | Constant 60–120 fps | **Interactive flips:** 1–2 spp ray-traced shadows + GI with real-time **temporal SVGF denoiser** (60–120 fps). **Resting book (idle):** Progressive multi-frame path-trace accumulation (`1 → 64+ spp` in <0.5 s), then pauses GPU to **0% idle power** once converged |

---

## 5. Phased Implementation Details

### Phase 1: Build System & Qt-Free Core Extraction (`liblucidcore`)
- **Skills to read first:** `.agents/skills/cmake/SKILL.md`, `.agents/skills/qt-cmake-project/SKILL.md`
- Migrate build orchestration to **CMake** (`CMakeLists.txt` + `core/CMakeLists.txt`), keeping `./bin/build` and `./bin/test` working cleanly.
- Create pure C/C++20 public boundary (`core/include/lucid/core.h`, `core/include/lucid/lucid_c.h`).
- Extract modules in audited order (easiest → hardest):
  1. `src/booklighting.h` → `core/src/booklighting.h` (remove unused `<QtGlobal>`).
  2. `src/search_engine.{h,cpp}` → `core/src/search_engine.{h,cpp}` (UTF-8 `std::string` + `std::u32string`, 384-entry Latin folding table, `std::popcount`).
  3. `src/qcffontmanager.{h,cpp}` → `core/src/qcffontmanager.{h,cpp}` (FreeType2 + Zstd + POSIX `mmap` / Win32 `MapViewOfFile`, `PixelBufferView`, injected `qcf_v4.pack` path).
  4. `src/backend.{h,cpp}` → `core/src/quran_core.{h,cpp}` + thin Qt adapter (`nlohmann::json` / `yyjson`, `std::filesystem` atomic writes, injected asset paths).
  5. `src/keyrouter.{h,cpp}` → `core/src/shortcut_engine.{h,cpp}` (platform-neutral `KeyCode`, `ModMask`, `ActionId`, `ModalState`, Latin + Arabic layout tables) + thin Qt adapter.
  6. `src/tafsirmanager.{h,cpp}`, `src/audioengine.{h,cpp}`, and SemVer/Release parser from `src/updatemanager.{h,cpp}` behind `IHttpClient` & `IAudioPlayer`.
  7. `src/mushafrenderer.{h,cpp}` → `core/src/page_rasterizer.{h,cpp}` using **FreeType2 + HarfBuzz + ThorVG**, outputting **unlit Albedo (`RGBA8`) + Material Mask (`R8`)**.
- Keep existing Qt 6 desktop shell passing 100% of all 18 tests with zero warnings.

### Phase 2: Real 3D Photorealistic Book Engine (`liblucidbook3d` in Rust `wgpu`)
- **Skills to read first:** `.agents/skills/rust-best-practices/SKILL.md`, `.agents/skills/wgpu-shaders/SKILL.md`, `.agents/skills/gamedev-wgpu-rendering/SKILL.md`
- Create `engine3d/` Rust crate exporting a C ABI via `cbindgen` (`lucidbook3d.h`):
  - Native surface creation (`CAMetalLayer`, Wayland/X11, Win32, Android `ANativeWindow`) + offscreen/shared-texture render target for Qt Quick transition.
  - `upload_page_textures(slot, albedo_rgba, material_mask_r8, width, height)`
  - `set_lighting_config(const LucidLightingConfig*)` (1:1 match with Lighting Studio sliders & JSON presets)
  - `set_book_state(progress, single_page, curls[], curl_count)`
  - `render_frame()` + `hit_test_book(screen_x, screen_y) -> (page, u, v)` (true 3D raycast)
- Build 3D mesh generator (`mesh.rs`), GPU-computed procedural cotton-paper & leather normal/roughness maps (`textures.rs`), `shadow.wgsl` (2048px PCSS), `book_pbr.wgsl` (Oren-Nayar + Charlie Sheen cotton, matte ink, metallic gold leaf, 3D chiaroscuro spotlight, Kelvin temperature, warm inter-page bounce, ACES/AgX tone mapping), and optional `motion_blur.wgsl`.
- Wire `BookCurlItem` in the Qt desktop shell to drive `liblucidbook3d` and verify zero ghost shadows on diagonal peels and chiaroscuro flips.

### Phase 3: Native Apple App (`apps/apple` — macOS 27 Golden Gate & iOS 27 Liquid Glass)
- **Skills to read first:** `.agents/skills/swiftui-pro/SKILL.md`, `.agents/skills/swiftui-liquid-glass/SKILL.md`
- Multiplatform SwiftUI app linking `liblucidcore` + `liblucidbook3d` directly via C interop (zero Qt, App Store compliant).
- `MetalBookView.swift` (`NSViewRepresentable` / `UIViewRepresentable`) hosting `MTKView` / `CAMetalLayer` at 120Hz ProMotion with native trackpad/mouse/touch peel and 3D hit-testing.
- Native Liquid Glass overlays (`QuickHudView`, `AudioMiniPlayerView`, `TafsirPanelView`, `SettingsView`, `CommandPaletteView`, `SurahDrawerView`, `BookmarksView`, `LightingStudioView`, `AboutView`) using `.glassEffect()`, `GlassEffectContainer`, system Liquid Glass Transparency Slider, and `@Environment(\.appearsActive)`.
- Native macOS menu bar, unified transparent titlebar, Liquid Glass app icon (`assets/icon/apple-liquid-glass/`), `KeyboardBridge.swift` wired to `ShortcutEngine` (Latin + Arabic), `NSURLSession` (`IHttpClient`), and `AVPlayer` (`IAudioPlayer`).

### Phase 4: Native OS UI Shells (Linux GPUI, Windows 11 WinUI 3, Android Jetpack Compose)
- **Linux (`apps/linux-gpui`):** Read `gpui-kit` & `gpui-kit-design-guides` first. Bespoke editorial GPUI UI tailored to the Mushaf aesthetic (not Omarchy desktop styling), verified for Arabic RTL/BiDi and Vulkan sharing with `liblucidbook3d`.
- **Windows 11 (`apps/windows-winui`):** Read `winui-app` first. Native WinUI 3 (Fluent / Mica) over DX12 `liblucidbook3d`.
- **Android (`apps/android`):** Read `jetpack-compose-performance`, `jetpack-compose-adaptive`, `android-edge-to-edge`, `android-jni-security` first. Native Jetpack Compose (Material 3 / Material You) over Vulkan `SurfaceView`.
- Update `.github/workflows/release.yml` as each native shell reaches full feature parity.

### Phase 5 (Final): Hardware Ray Tracing & Progressive Path Tracing (Tier 2)
- Runtime adapter check for `EXPERIMENTAL_RAY_TRACING_ACCELERATION_STRUCTURE` + `EXPERIMENTAL_RAY_QUERY` with quality selector (`Auto`, `Raster PBR`, `Hybrid Ray Traced`, `Path Traced`).
- Static BLAS for cover/desk + per-frame refitted dynamic BLAS for resting and curling page meshes (<0.15 ms for ~4,500 triangles).
- **Hybrid RT Mode (motion, 60–120 fps):** G-buffer + jittered hardware shadow rays + cosine-weighted inter-page bounce + temporal SVGF denoiser (optional native MetalFX denoiser on Apple Silicon).
- **Progressive Path-Traced Mode (idle):** Multi-bounce path accumulation (`32–64 spp` in ~0.4 s) → `0%` GPU draw once converged.
- Upgrades all 5 platforms simultaneously via shared `liblucidbook3d`.

---

## 6. Installed Project Skills Map (`.agents/skills/`)

| Phase / Domain | Skill Path |
| :--- | :--- |
| Phase 1 — CMake & Qt CMake | `.agents/skills/cmake/SKILL.md`, `.agents/skills/qt-cmake-project/SKILL.md` |
| Phase 2 & 5 — Rust & `wgpu` | `.agents/skills/rust-best-practices/SKILL.md`, `.agents/skills/wgpu-shaders/SKILL.md`, `.agents/skills/gamedev-wgpu-rendering/SKILL.md` |
| Phase 3 — macOS 27 & iOS 27 | `.agents/skills/swiftui-pro/SKILL.md`, `.agents/skills/swiftui-liquid-glass/SKILL.md` |
| Phase 4 — Linux GPUI | `.agents/skills/gpui-kit/SKILL.md`, `.agents/skills/gpui-kit-design-guides/SKILL.md` |
| Phase 4 — Windows WinUI 3 | `.agents/skills/winui-app/SKILL.md` |
| Phase 4 — Android Compose & JNI | `.agents/skills/jetpack-compose-performance/SKILL.md`, `.agents/skills/jetpack-compose-adaptive/SKILL.md`, `.agents/skills/android-edge-to-edge/SKILL.md`, `.agents/skills/android-jni-security/SKILL.md` |

---

## 7. Verification Plan

1. **Core C++20 Unit Tests (`ctest` in `core/tests/`):** 604-page / 6,236-verse integrity, navigation, Arabic + Latin fuzzy search, bookmarks, shortcuts (Latin + Arabic), Tafsir/Audio cache, SemVer parser, and `page_rasterizer` pixel parity.
2. **3D Engine Rust Tests (`cargo test` in `engine3d/`):** C¹ mesh continuity, zero NaN vertices, spine-pin invariants, 3D raycast UV error `< 0.5 px`, headless GPU render tests (Tier 1 + Tier 2 RT).
3. **Desktop Regression Suite (`./bin/test`):** All 18 existing tests passing with `0` failures and `0` compiler/QML warnings.
4. **Visual & Performance Verification:**
   - Golden-frame headless renders across Cream, Sepia, and Night: resting spread, diagonal top-left peel (`t = 0.25, 0.42, 0.65`) with Chiaroscuro ON/OFF (zero ghost shadows), 5-sheet wind riffle, and Tier 1 vs. Tier 2 side-by-side.
   - Budgets: `0%` idle GPU draw after convergence; `< 8 ms` (`120 Hz`) active flip on Apple Silicon/desktop; `< 16 ms` (`60 Hz`) on mobile.
   - Manual check on **macOS 27 (Golden Gate) / iOS 27**: native Liquid Glass refraction over Cream/Sepia/Night, Transparency Slider response, `appearsActive` dimming, native menu bar, Arabic RTL, and Reduce Transparency fallback.
