# Mochi Viewer

<img src="indra/newview/icons/slipstream/png/slipstream-icon-128.png" width="96" alt="Mochi Viewer">

Mochi Viewer (by ReiWorks) is a third-party viewer for Second Life using a GPU-driven Vulkan 1.3
renderer (legacy OpenGL removed). It is an independent fork of
[Slipstream Viewer](https://git.slipstreamviewer.org/sky_line/Slipstream) (originally derived from
Alchemy Viewer and Linden Lab's Second Life viewer) focused on crowded-scene GPU/CPU frame times,
exposure and transparency accuracy, avatar quality-of-life tools, and native Windows x64 builds.

> Not provided or supported by Linden Lab, the makers of Second Life.
> Beta release for Windows x64 and Linux x86_64. See [CHANGELOG.md](CHANGELOG.md) for measured
> benchmarks and per-version changes, or report bugs on the
> [GitHub issue tracker](https://github.com/MikanRascal/MochiViewer/issues).

## What Mochi Viewer Adds Over Upstream

- **64-bit Visibility Buffer & Compute Material Shading (`RenderVKVisBuf`):**
  Single-pass `R32G32_UINT` visibility buffer for static and rigged opaque geometry paired with
  an 8x8 compute material shade pass (`clean_vis_shade.comp`) using analytic perspective-correct
  barycentrics, `textureGrad`, silhouette-safe 2x2 SpecAA, fused motion vectors, and fused Hanika
  terminator triangles. Cuts G-buffer + motion + terminator GPU cost by ~5.7x on crowded scenes.
- **Crowded-Scene Transparency & MBOIT Optimization:**
  4-moment pipeline specialization (dead-stripping unused 6-moment Hankel paths), hardware
  bilinear / `textureGather` half-res moments and cutoff, dedicated worn-attachment rigid alpha
  indirect buffers, early `g_av_alpha_depth` overlapped with async deferred lighting, rigged hair
  early cutoff, optional UV-space hashed alpha (`RenderVKAvatarHashedAlpha`), and GI sky-miss
  fallback fixing moving-hair brightness jumps.
- **Ray Tracing, GI & DLSS Tuning:**
  Adaptive DLSS Ray Reconstruction spatial pass clamping and checkerboard GI tracing on upscaled
  desktop frames, stochastic projector shadow budget limits, point-light RT shadows in volumetric
  fog at all quality tiers, avatar RT BLAS refit cadence throttling, and UUID-staggered frame
  cadence for mid/far `#632` pelvis-local avatar skin caching.
- **Highlight-Protected & Dark-Room Auto-Exposure (`RenderVKHighlightProtection`):**
  14-stop 64-bin log2 surface luminance histogram over the existing 1024 exposure taps. Caps
  sunlit outdoor highlights (80th-94th percentile) while gating on surface midtones (30th-70th
  percentile) so bright neon signs in dark indoor venues do not crush scene exposure, plus up to
  +1.35 stops of bounded dark-room shadow lift.
- **Six-Tier Bundled Graphics Presets:**
  Live-switchable presets seeded once without overwriting user edits: `1 - Low Max FPS`,
  `2 - Mid Fast Raster`, `3 - High RT Daily`, `4 - Ultra Photo`, `5 - Crowd Events`, and
  `6 - AFK Low Power`, with automatic DLSS-to-FSR 3.1 and RT-to-raster fallbacks.
- **Multi-Posture Auto Hover Height:**
  Exact per-vertex skinned standing shoe sole calibration against Havok's contact plane, closed-form
  structural body ellipsoid calibration for crouch/crawl/kneel/lay/handstand poses (excluding tails,
  hair, wings, and props), sit reset, `Keep floating poses` clamp, fine-tuning `-` / `+` offset,
  and AO HUD RLV `@adjustheight` preservation.
- **Interface & Usability Fixes:**
  Mochi Dark and Mochi Light themes, online/offline sorting in People, full-resolution zoomable
  Profile pictures with larger About Me editor, compact Nearby Chat layout, camera-controls layout
  and minimap dot outline fixes, and nametag visibility/avatar-thumbnail fixes.

## Core Vulkan Renderer

Inherited from Slipstream and maintained with zero per-object CPU draw loops in world passes:

- **Persistent GPU scene:** visible geometry lives in persistent vertex, index, and instance buffers
  updated only on scene deltas.
- **Bindless textures and materials:** descriptor-indexed texture table with async staging,
  visibility-driven mip streaming, and VRAM budget enforcement.
- **Compute culling and multi-draw indirect:** GPU frustum/Hi-Z two-phase occlusion culling, LOD
  selection, and bucket sorting feeding `vkCmdDrawIndexedIndirectCount`.
- **Deferred lighting and ray tracing:** RT sun, moon, and projector shadows (`VK_KHR_ray_query`),
  ReSTIR temporal GI with world-space radiance cache, RT reflections, volumetric fog/clouds, and
  MBOIT / split-volume transparency.
- **GPU skinning and upscaling:** compute pre-skinning, palette evaluation, rigged vertex welding,
  HDR tonemapping, bloom, GTAO/RTAO, SSR, DLSS (SR / RR / Frame Generation), FSR 3.1, SMAA, and TAA.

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

Mochi Viewer is forked from [Slipstream Viewer](https://git.slipstreamviewer.org/sky_line/Slipstream),
built on [Linden Lab's Second Life viewer](https://github.com/secondlife/viewer) and
[Alchemy Viewer](https://github.com/AlchemyViewer/Alchemy), and includes RLVa plus features
ported from [Firestorm Viewer](https://www.firestormviewer.org/) and
[Black Dragon Viewer](https://github.com/NiranV/Black-Dragon-Viewer).

Original copyright headers are preserved in all source files. Source code is licensed under the
LGPL 2.1; see `doc/LICENSE-source.txt` and `doc/LGPL-license.txt`. Second Life and related marks
belong to Linden Research, Inc. Mochi Viewer and ReiWorks are not affiliated with or endorsed by
Linden Lab.
