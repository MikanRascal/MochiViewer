# Optional NVIDIA DLSS Shim for Mochi Viewer

This folder is a standalone MIT-licensed project (see `LICENSE`). It is not part of the viewer
build and is optional. When built locally and placed in Mochi Viewer's DLSS folder alongside
NVIDIA's DLSS runtime libraries, the viewer can use:

- **DLSS Super Resolution (SR):** upscaling and DLAA anti-aliasing (with or without ray tracing).
- **DLSS Ray Reconstruction (RR):** combined denoiser and upscaler for ray-traced reflections,
  GI, and ReSTIR lighting.
- **DLSS Frame Generation (FG):** optional generated frames on supported RTX 40-series and newer
  GPUs (requires Hardware-Accelerated GPU Scheduling on Windows).

Why this folder is separate: NVIDIA's DLSS SDK license is incompatible with the viewer's LGPL 2.1
source license, so no NVIDIA headers, code, or binaries are stored or distributed in this
repository. The viewer loads `slipstream_ngx.dll` (Windows) or `libslipstream_ngx.so` (Linux)
dynamically at startup through the plain C ABI in `include/slipstream_ngx.h` (`slip_nr_*`).

**You accept NVIDIA's license when downloading the DLSS SDK or runtime libraries.** Review
`LICENSE.txt` at https://github.com/NVIDIA/DLSS before downloading or building.

## Installing DLSS on Windows

### Option 1: In-Viewer DLSS Runtime Manager (runtime DLLs)

Mochi Viewer includes a built-in **DLSS Runtime Manager** (`Preferences > Graphics > Advanced >
DLSS Manager`):

1. Inspect installed libraries in `%APPDATA%\MochiViewer\dlss` (or custom `RenderVKDlssShimPath`).
2. Query official releases from `github.com/NVIDIA/DLSS`, accept NVIDIA's license, and download
   Authenticode-verified `nvngx_dlss.dll`, `nvngx_dlssd.dll`, and `nvngx_dlssg.dll` (staged into
   `pending/` and swapped atomically on next startup with automatic backup/rollback).
3. Or import local `nvngx_dlss*.dll` / `slipstream_ngx.dll` files or folders directly.

### Option 2: One-Command Shim + Runtime Build (`build.ps1`)

To build the optional `slipstream_ngx.dll` shim locally on Windows x64 (requires Visual Studio
2022 or 2026 C++ tools, CMake 3.16+, and the Vulkan SDK):

```powershell
# Auto-fetch the latest official NVIDIA/DLSS release after license prompt:
powershell -ExecutionPolicy Bypass -File contrib\ngxshim\build.ps1 -FetchTag latest

# Or build against an existing local clone of https://github.com/NVIDIA/DLSS:
powershell -ExecutionPolicy Bypass -File contrib\ngxshim\build.ps1 C:\src\DLSS
```

The script builds `slipstream_ngx.dll` in a temporary directory, verifies NVIDIA's Authenticode
signatures on `lib\Windows_x86_64\rel\nvngx_dlss*.dll`, and atomically installs them into
`%APPDATA%\MochiViewer\dlss` (where Mochi Viewer looks by default with `RenderVKDlssShimPath`
empty). Restart Mochi Viewer and check `Mochi.log` for the `DLSS:` startup line.

## Installing DLSS on Linux (x86_64)

Prerequisites: CMake 3.16+, GCC or Clang (`c++`), Vulkan headers (`vulkan-headers` /
`libvulkan-dev`), and a local clone of `https://github.com/NVIDIA/DLSS`:

```sh
git clone https://github.com/NVIDIA/DLSS ~/DLSS
contrib/ngxshim/build.sh ~/DLSS
```

This builds `libslipstream_ngx.so` and installs it alongside `lib/Linux_x86_64/rel/libnvidia-ngx-*.so.*`
into `~/.mochiviewer/dlss`. Pass a second argument to install to a custom folder and set
`RenderVKDlssShimPath` to that path.

## Manual CMake Build

Linux:

```sh
cmake -S contrib/ngxshim -B build-ngxshim -DDLSS_SDK_DIR=$HOME/DLSS -DCMAKE_BUILD_TYPE=Release
cmake --build build-ngxshim
```

Windows (Visual Studio 2022 or 2026, x64):

```bat
cmake -S contrib\ngxshim -B build-ngxshim -G "Visual Studio 17 2022" -A x64 -DDLSS_SDK_DIR=C:\src\DLSS
rem Or VS 2026 (CMake 4.2+, using v143 toolset):
cmake -S contrib\ngxshim -B build-ngxshim -G "Visual Studio 18 2026" -A x64 -T v143 -DDLSS_SDK_DIR=C:\src\DLSS
cmake --build build-ngxshim --config Release
```

Pass `-DSLIP_NR_STATIC_CRT=ON` on Windows to link `/MT` (`nvsdk_ngx_s.lib`) instead of `/MD`
(`nvsdk_ngx_d.lib`). Always copy NVIDIA's runtime binaries from the SDK's `rel/` folder (never
`dev/`) unmodified so NGX signature checks succeed.

## Lookup Order and Diagnostics

Mochi Viewer loads the shim once before Vulkan device creation, searching in order:

1. `RenderVKDlssShimPath` (directory or full shim path), or when empty:
   - Windows: `%APPDATA%\MochiViewer\dlss`
   - Linux: `~/.mochiviewer/dlss`
2. The viewer's own application directory (`MochiViewer.exe` folder on Windows, `<install>/lib`
   on Linux).

- Set `RenderVKDlssShim` to `0` to disable shim loading completely.
- Check `Mochi.log` for `DLSS:` and `NGX` lines for availability and error reasons.

## The `slip_nr` C ABI

`include/slipstream_ngx.h` defines the versioned plain-C ABI (`SLIP_NR_ABI_VERSION`, additive
`struct_size`-prefixed structs, optional entry points):

1. `slip_nr_instance_extensions` / `slip_nr_device_extensions`
2. `slip_nr_init`
3. `slip_nr_get_caps` / `slip_nr_optimal_render_size2`
4. `slip_nr_create` / `slip_nr_evaluate` / `slip_nr_destroy`
5. `slip_nr_fg_*` (optional Frame Generation entry points)
6. `slip_nr_shutdown` / `slip_nr_last_error`

## License

Code in `contrib/ngxshim` is licensed under the MIT License (see `LICENSE`). NVIDIA's DLSS SDK
and runtime libraries are governed by NVIDIA's own license terms.
