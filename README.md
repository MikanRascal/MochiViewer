# Mochi Viewer

<img src="indra/newview/icons/mochi/png/mochi-icon-128.png" width="96" alt="Mochi Viewer">

Mochi Viewer (by ReiWorks) is an independent third-party Second Life viewer running exclusively
on a GPU-driven Vulkan 1.3 renderer with legacy OpenGL removed.

> Not provided or supported by Linden Lab, the makers of Second Life.
> Beta release for Windows x64 and Linux x86_64. See [CHANGELOG.md](CHANGELOG.md) for measured
> changes per release, or report bugs on the
> [GitHub issue tracker](https://github.com/MikanRascal/MochiViewer/issues).

## Focus and Upsides

Mochi Viewer targets crowded Second Life scenes where stock viewers stall on CPU draw submission,
alpha sorting, texture decoding, or VRAM pressure:

- **Lower CPU overhead:** World geometry, LOD selection, frustum/Hi-Z occlusion culling, and
  multi-draw indirect submission stay GPU-driven with persistent buffers updated only on scene
  deltas.
- **Better frame pacing in crowds:** Visibility-buffer opaque shading, 16-slice order-independent
  transparency, and shadow/GI work reductions target p95/p99 frame times rather than only peak
  empty-sim FPS.
- **Faster texture loading and lower memory usage:** Single-shot foreground JPEG2000 decoding,
  scaled multi-threaded OpenJPEG decode pools, bounded CPU texture caching, and constant/opaque
  texture compression reduce load stalls and RAM/VRAM footprint.
- **Native Windows x64 support:** Built directly with `clang-cl`, `lld-link`, Ninja, and the
  Vulkan SDK alongside Linux x86_64 builds.

## Notable Features

### Rendering and Transparency

- **64-bit Visibility Buffer (`RenderVKVisBuf`):** Single-pass `R32G32_UINT` visibility buffer for
  static and rigged opaque geometry paired with an 8x8 compute material shade pass
  (`clean_vis_shade.comp`) using analytic perspective-correct barycentrics, `textureGrad`,
  silhouette-safe 2x2 SpecAA, fused motion vectors, and fused Hanika terminator triangles.
- **16-Slice Adaptive Volumetric Beer-Lambert OIT (`RenderVKAlphaMBOIT = 3`):** Default
  order-independent transparency path using four hardware-additive `RGBA16F` extinction slices,
  per-cell adaptive depth bounds, a 12-knot transmittance LUT, Stage A volume front-Z empty-air
  culling, Pass-2 indirect draw pruning (`clean_alpha_prune.comp`) with worn-rigid AVBOIT
  unification and hidden mesh-body alpha-cut pruning, and an optional focus-aware Crowd Avatar
  Alpha toggle (`RenderVKCrowdAvatarAlpha`) for background or non-self avatars while keeping own
  and camera-focused avatars on full smooth transparency. See
  [doc/perf/alpha-blend-optimizations.md](doc/perf/alpha-blend-optimizations.md) for measured
  results and shelved experiments.
- **Raster and Ray-Traced Shadows & GI:**
  - Non-RT path: per-texel receiver-plane Gaussian PCF cascades, single-pass MRT sun translucency
    shadows with receiver-plane tint filtering and opaque depth culling, plus async compute
    screen-space contact shadows.
  - RT path (`VK_KHR_ray_query`): converged-static shadow ray undersampling, exact-light front-layer
    and reflection partitioning (`RenderVKRTReflectionsExactLights`), ReSTIR split-owner hysteresis
    and specular firefly clamping, translucency-volume local-light ray tracing with active-column
    culling and fixture/mover rules, Geomerics ring-free translucent SH, dark-surface GI temporal
    and A-trous denoising, two-sided rigged shadow occlusion for single-sided mesh heads/hair, and
    DLSS Auto VRAM hysteresis.
- **Particle Fog and Atmosphere:** Toggleable Soft Horizon Fog (`RenderVKSoftHorizonFog`),
  volumetric particle fog with depth-ordered alpha-blend and particle compositing, 14-stop
  highlight-protected dark-room auto-exposure, skybox EEP sky preservation at altitude, and
  enclosing-skybox distance-fade suppression.
- **Upscaling and Post-Processing:** DLSS (Super Resolution, Ray Reconstruction, Frame Generation),
  FSR 3.1, SMAA, TAA, GTAO/RTAO, SSR, HDR tonemapping, and bloom.

### Texture Pipeline and Memory

- **Multi-Threaded J2C Decoding:** Adaptive 8-16 worker OpenJPEG pool with single-pass row-wise
  interleave, scaled decode backpressure, and single-shot SIZ-header target-discard decoding for
  visible foreground textures to eliminate redundant lower-resolution decodes.
- **Bounded Cache and Compression:** Capped Tier-1 CPU texture cache (`cpu-tex`) with proactive
  trimming, `1x1` constant-color collapse, and unused-alpha detection promoting opaque-alpha
  textures to BC1 and opaque ray-tracing fast paths.

### Usability and Tooling

- **Six Bundled Graphics Presets:** Live-switchable presets (`1 - Low Max FPS` through
  `6 - AFK Low Power`) seeded once without overwriting user edits, with automatic DLSS-to-FSR 3.1
  and RT-to-raster fallbacks.
- **Multi-Posture Auto Hover Height:** Per-vertex skinned shoe-sole calibration on standing poses
  and closed-form body-ellipsoid calibration for crouch, crawl, kneel, lay, and handstand poses,
  with sit reset, fine offset controls, and AO HUD RLV `@adjustheight` preservation.
- **Offline Render Benchmark (`--bench`) and Synthetic Edge-Case Suite:** Version 2 scene capture
  supporting rigged avatars, skin weights, 30 Hz pose tracks, active GPU particle emitters
  (`particles.bin`), priority-ordered texture capture, a live in-world progress and cancel window,
  and an automatic texture-settle gate before timing or still captures. Includes a single-launch
  Z-stacked synthetic test suite (`scripts/bench/alpha_suite.py`) cycling `raster`, `high_rt`, and
  `ultra` presets across 6 isolated edge-case, lighting/particle, hair-leak, crowd, fill, and
  contact-shadow bays (plus a standalone 48-avatar animated rigged-crowd stress bay); see
  [doc/bench.md](doc/bench.md).
- **UI Refinements:** Classic Interface default with Mochi Dark (default) and Mochi Light skins
  across both Classic and Modern UI, fixed Classic camera orbit bounds, online/offline People
  sorting, zoomable full-resolution profile images, compact Nearby Chat, and nametag/minimap fixes.

## Requirements

- **Windows:** Windows 10 or 11 (x64).
- **Linux:** x86_64, glibc 2.38 or newer, x86-64-v2 CPU.
- **GPU:** Vulkan 1.3 driver (NVIDIA GTX 900+ / RTX, AMD RX 400+, or Intel UHD 600+).
  Ray-traced features require `VK_KHR_ray_query` (NVIDIA RTX 20-series+ or AMD RX 6000+).

## Download

Prebuilt Windows installers, portable archives, Linux packages, and SHA-256 checksums are published
on [GitHub Releases](https://github.com/MikanRascal/MochiViewer/releases).

- **Windows installer:** run `Mochi_<version>_win64_Setup.exe`.
- **Windows portable:** extract `Mochi_<version>_win64.zip` and run `MochiViewer.exe`.
- User settings live in `%APPDATA%\MochiViewer` and cache in `%LOCALAPPDATA%\MochiViewer`.

## Building

### Native Windows x64 (`clang-cl` + `lld-link` + Ninja + Vulkan SDK)

Prerequisites: Visual Studio 2022+ (Desktop development with C++ and C++ Clang tools for Windows),
Ninja (bundled with Visual Studio CMake tools or on `PATH`), LunarG Vulkan SDK (`glslc` and
`glslangValidator`), and Python 3. NSIS 3 (`makensis.exe`) is optional and only required for
`-Installer`. Do not run `make` on Windows; `Makefile` is Linux-only.

```powershell
pwsh -NoProfile -File scripts/winbuild.ps1 -Target all -Package
```

Staged output is written to `build-windows-native/package/Mochi_win64/MochiViewer.exe`. Add
`-Installer` to also build `build-windows-native/package/Mochi_<version>_win64_Setup.exe`.

### Linux x86_64 and Windows Cross-Build

Ubuntu 24.04 / Debian prerequisites:

```sh
sudo apt-get update && sudo apt-get install -y --no-install-recommends \
  build-essential cmake ninja-build git python3 python3-venv pkg-config \
  glslc glslang-tools xz-utils libboost-dev \
  libdecor-0-0 libdecor-0-plugin-1-cairo \
  libpulse-dev libunwind-dev libxinerama-dev libxcursor-dev libxfixes-dev \
  libxft-dev libpipewire-0.3-dev libdbus-1-dev libvlc-dev \
  libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev \
  libvulkan-dev libx11-dev libxext-dev libxrandr-dev \
  libxi-dev libwayland-dev libxkbcommon-dev libgl-dev \
  libfontconfig1-dev libfreetype-dev
```

Arch / CachyOS prerequisites:

```sh
sudo pacman -S --needed base-devel cmake ninja git python pkgconf shaderc glslang vulkan-headers \
  libpulse libunwind libxinerama libxcursor libxfixes libxft \
  libpipewire dbus vlc gstreamer gst-plugins-base
```

Build commands:

```sh
make            # configure, build, and package Linux x86_64
make windows    # cross-build Windows x64 on Linux with clang-cl and xwin (see scripts/wincross/build.sh)
```

## Credits and License

Mochi Viewer is an independent LGPL 2.1 derivative built on
[Slipstream Viewer](https://slipstreamviewer.com/) (Copyright (C) 2026 Bluefast Studios, derived
under LGPL 2.1), [Linden Lab's Second Life viewer](https://github.com/secondlife/viewer), and
[Alchemy Viewer](https://github.com/AlchemyViewer/Alchemy), and includes RLVa plus features
ported from [Firestorm Viewer](https://www.firestormviewer.org/) and
[Black Dragon Viewer](https://github.com/NiranV/Black-Dragon-Viewer).

Original copyright headers are preserved in all source files. Source code is licensed under the
LGPL 2.1; see `LICENSE`, `doc/LICENSE-source.txt`, and `doc/LGPL-license.txt`. Second Life and
related marks belong to Linden Research, Inc. Mochi Viewer and ReiWorks are not affiliated with
or endorsed by Linden Lab.
