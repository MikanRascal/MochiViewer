# Mochi Viewer

<img src="indra/newview/icons/slipstream/png/slipstream-icon-128.png" width="96" alt="Mochi Viewer">

Mochi Viewer (by ReiWorks) is a third-party viewer for Second Life powered by a GPU-driven Vulkan
renderer. It is an independent fork of [Slipstream Viewer](https://git.slipstreamviewer.org/sky_line/Slipstream)
(originally forked from Alchemy Viewer and Linden Lab's Second Life viewer), focused on Vulkan
GPU/CPU frame-time optimization, native Windows x64 builds, and crowded-scene performance.

> This software is not provided or supported by Linden Lab, the makers of Second Life.

> **Status:** beta. Windows x64 and Linux x86_64. See [CHANGELOG.md](CHANGELOG.md) for measured
> Vulkan performance changes and bug fixes, and report issues on the
> [GitHub issue tracker](https://github.com/MikanRascal/MochiViewer/issues).

## Render Engine

The Vulkan renderer owns the scene on the GPU; per-frame CPU work is bounded to streaming deltas
and recording compute/indirect draw dispatches (legacy OpenGL is removed):

- **Persistent GPU scene:** visible faces live in persistent instance, vertex, and index buffers
  updated only when objects change.
- **Bindless materials and textures:** descriptor-indexed texture table with async staging,
  visibility-driven streaming, and VRAM budget enforcement.
- **Compute culling and multi-draw indirect:** GPU frustum culling, LOD selection, and bucket
  sorting feeding `vkCmdDrawIndexedIndirectCount`.
- **Deferred lighting and ray tracing:** hardware ray-traced sun, moon, and projector shadows,
  global illumination with world-space radiance caching, RT reflections, volumetric fog, and
  moment-based order-independent transparency (MBOIT) with split transparency lighting.
- **GPU skinning and animation:** compute pre-skinning, palette evaluation, and rigged vertex
  welding on the GPU.
- **Post-processing and upscaling:** HDR tonemapping, bloom, GTAO/SSAO, SSR, DLSS, FSR 3.1,
  SMAA, and TAA.

## Requirements

- **Windows:** Windows 10 or 11 (x64).
- **Linux:** x86_64, glibc 2.38 or newer, x86-64-v2 CPU.
- **GPU:** Vulkan 1.3 driver (NVIDIA GTX 900+ / RTX, AMD RX 400+, or Intel UHD 600+).
  Ray-traced features require `VK_KHR_ray_query` (NVIDIA RTX 20-series+ or AMD RX 6000+).

## Download

Prebuilt packages and SHA-256 checksums are published on
[GitHub Releases](https://github.com/MikanRascal/MochiViewer/releases).

- **Windows:** unzip `Mochi_<version>_win64.zip` and run `MochiViewer.exe`.
- User data is stored in `%APPDATA%\MochiViewer` and cache in `%LOCALAPPDATA%\MochiViewer`.

## Building

### Native Windows x64 (`clang-cl` + `lld-link` + Ninja + Vulkan SDK)

```powershell
pwsh -NoProfile -File scripts/winbuild.ps1 -Target all -Package
```

Staged output is written to `build-windows-native/package/Mochi_win64/MochiViewer.exe`.

### Linux and Windows Cross-Build

```sh
make            # configure, build, and package Linux x86_64
make windows    # cross-build Windows x64 with clang-cl and xwin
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
