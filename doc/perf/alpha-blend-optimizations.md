# Alpha-Blend Optimization Log (Mochi Viewer)

Base version: `v1.8.4` -> `v1.8.5`.
Test profile: High RT (`3 - High RT Daily`), 1080p-class window with DLSS Quality (`--bench-loops 2`, `unfocused_frames == 0` on all timed runs).

Test captures (recorded locally, not distributed in the repo; for reproducible cross-machine tests,
use `scripts/bench/alpha_suite.py` below):
- `Crowd-77`: 77-avatar crowded plaza capture (`73,310` rows, `19,314` rigged).
- `Scene-24`: 24-avatar indoor/outdoor capture (`76,079` rows, `9,264` rigged).
- `Visual-5`: 5 close-up avatar and interior visual guardrail captures (`--set BenchFreezeStills 1`).

## Baseline Finding: Pass-2 Alpha Is Geometry-Bound at DLSS Render Resolutions

Measured baseline (`5293c2db17`) comparing full-res vs half-res AVBOIT (`RenderVKMBOITHalfRes=0` vs `1`):

| Capture | Mode | Frame p50 (ms) | Frame p95 (ms) | GPU avg (ms) | GPU p95 (ms) | Alpha passes sum (ms) | `g_p2_mb_moments_post` (ms) | `g_p2_mb_shade_post` (ms) | Peak VRAM (MB) |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Crowd-77 | Full-Res | 30.67 | 36.15 | 29.35 | 32.47 | 10.821 | 2.593 | 3.471 | 6423 |
| Crowd-77 | Half-Res | 30.25 | 34.90 | 29.59 | 32.61 | 10.982 | 2.651 | 3.477 | 6339 |
| Scene-24 | Full-Res | 25.14 | 31.33 | 24.16 | 25.76 | 9.436 | 2.658 | 3.531 | 5507 |
| Scene-24 | Half-Res | 26.39 | 31.08 | 25.31 | 27.22 | 9.782 | 2.374 | 3.880 | 5432 |

Quartering the moment rasterization pixel count produced zero speedup on `g_p2_mb_moments_post` in `Crowd-77` (`2.593` -> `2.651 ms`) and slowed `Scene-24` overall by `1.15 ms` (`g_p2_mb_cutoff_post` rose `0.129` -> `0.320 ms`, `g_p2_mb_shade_post` rose `3.531` -> `3.880 ms`). At DLSS Quality render resolution on modern RTX-class GPUs, Pass-2 rigged alpha (`g_av_alpha_depth`, `g_p2_mb_moments_post`, `g_p2_mb_shade_post`) is vertex, draw-call, and triangle-setup bound on rigged hair, clothing, and hidden mesh-body alpha-cut triangles rather than pixel-fill bound.

## Implemented and Verified Optimizations

### Wave 1A: Stage A Volume Front-Z Empty-Air Interval Culling

Status: **Implemented, timing and visually verified.**

- Upgraded `mTileOcc` (`R8_UNORM` -> `R32_SFLOAT`) in `llcleanalphamboitvk.*` and `clean_mb_tile_scan.comp` to record per-tile minimum linear alpha view depth (`vMin`) via `subgroupMin` + `atomicMin` (falls back to `0.0` for glow-only `1.5` or non-AVBOIT).
- Upgraded `mAvOcc` (`R8_UNORM` -> `R32_SFLOAT` with `VK_BLEND_OP_MIN` over `1e20` clear) and `mColFar` (`R32F` -> `RG32F` storing `[zo, zAlphaMin]`) in `llcleanblendsplitvk.*`, `clean_bs_av_occ.frag`, and `clean_bs_col_far.frag`.
- In `clean_bs_volume.frag`, skip volumetric slices where `bsSliceDepth((k + 2.0) / D) < zAlphaMin` when particle fog and cluster alpha are inactive.
- Added `if (g_mb_T < 0.002) discard;` in `clean_draw.frag` to skip 3 MRT ROP writes when `T_abs <= T_rel < 0.002`.

### Wave 2A: Pass-2 Indirect Draw Pruning + Worn-Rigid AVBOIT Unification

Status: **Implemented, timing and visually verified.**

- Added `indra/vkclean/shaders/clean_alpha_prune.comp` (`kWorldAlphaPruneSpv`, 40 B push, BDA-only). Runs after Pass-1 visibility shading completes and zeroes `instanceCount = 0` in place (preserving `gl_DrawID` indexing) across `BUCKET_ALPHA`, `mAlphaPost[0]`, `BUCKET_R_ALPHA`, `mAlphaPost[1]`, and `mAlphaAvCmd` pre/post for `VSI_BLEND_INVISIBLE`, `VSI_BLEND_OPAQUE_ALWAYS`, `VSI_AV_STOCHASTIC`, and worn-rigid entries in static world lists.
- Added `P_MOMENTS_AV` (`kWorldVertNormalSpv`, `llcleanalphamboitvk.*`) and `P_BLEND_MB_AV` (`kWorldVertGbufSpv`, `llcleanblendsplitvk.*`) so worn-rigid transparent attachments render directly into AVBOIT over `mAvDepth` alongside rigged alpha, eliminating `g_p2_pre_static_av`, `g_p2_post_static_av`, and `g_bs_av_occ`.

### Wave 2B: Hidden Mesh-Body Alpha-Cut Pruning (`VSI_BLEND_INVISIBLE` Parity) + Toggleable Focus-Aware Crowd Avatar Alpha (`RenderVKCrowdAvatarAlpha`)

Status: **Implemented, timing and visually verified (live captures + 36/36 synthetic suite assertions).**

- **Lossless default-on win (`RenderVKCrowdAvatarAlpha = 0`):**
  - Moved `recordVsInst(cmd)` after `mMaterialSSBO`, `mSkinMetaSSBO`, and `mAvVisSSBO` uploads/barriers so `clean_vs_inst.comp` always reads current-frame GPU tables.
  - Aligned `clean_vs_inst.comp` `isGlare` and `VSI_BLEND_INVISIBLE` with `clean_draw.frag` (`decodeSurface` and `mbMomentsMain`), which require `faceA >= 1/255` for `glareCapable` and mask legacy textured avatar specular (`glareAvMask`).
  - Result: hidden Second Life mesh-body alpha-cut sub-meshes (`tint.a == 0` with diffuse + skin specular maps) are now pruned at the indirect command level (`instanceCount = 0`) before `g_av_alpha_depth`, `g_p2_mb_moments_post`, and `g_p2_mb_shade_post` execute. Visual QA across all 5 visual guardrail captures confirmed zero missing hair, clothing, attachments, or body parts and zero stippling.
- **Opt-in toggle (`RenderVKCrowdAvatarAlpha`, persisted U32, Preferences -> Graphics -> Lights and transparency -> Crowd avatar alpha):**
  - `0` (default): Off (full smooth AVBOIT for all avatars).
  - `1`: Background avatars (non-self, non-protected avatars below FOV-aware viewport height threshold `22%`, or `12%` inside the central focus cone `|ndc.x| < 0.35, |ndc.y| < 0.45`, with 12% hysteresis; zooming in with FlyCam immediately promotes the avatar back to full smooth AVBOIT).
  - `2`: All other avatars (own avatar stays full smooth AVBOIT).
  - Uses `kAvVisCrowdAlpha` (`mAvVis` bit 30), `VSI_AV_CROWD_SIMP` (`VsInst.aux` bit 25), and VS-derived `v_flags` bit 15 (`VFLAG_AV_CROWD`) for exact per-instance Pass-1a <-> Pass-2 parity, gated off during Highlight Transparent, snapshots, VR, debug views, and non-TAA frames.

### Cumulative Measured Results (`base` `5293c2db17` -> Final Wave 1A + 2A + 2B, Full-Res, `unfocused_frames == 0`)

#### `Crowd-77` (`77` armatures, `19,314` rigged rows)

| Pass / Metric | `base` | `w2a` | `w2b mode 0` (Default, Lossless) | `w2b mode 1` (Background) | `w2b mode 2` (All Other) | `base -> mode 0` Delta |
|---|---:|---:|---:|---:|---:|---:|
| `g_bs_volume` (ms) | 1.886 | 1.076 | 1.307 | 1.169 | 1.132 | -30.7% |
| `g_av_alpha_depth` (ms) | 1.193 | 1.051 | 0.213 | 0.086 | 0.073 | -82.1% |
| `g_p2_mb_moments` + `post` (ms) | 2.749 | 2.413 | 0.787 | 0.302 | 0.259 | -71.4% |
| `g_p2_mb_shade` + `post` (ms) | 4.095 | 3.847 | 1.443 | 0.927 | 0.806 | -64.8% |
| `g_p2_pre_static_av` + `post` (ms) | 0.559 | 0.000 | 0.000 | 0.000 | 0.000 | -100% |
| **Alpha passes sum (ms)** | **10.821** | **8.795** | **4.139** | **2.892** | **2.651** | **-6.682 ms (-61.8%)** |
| Frame p50 / p95 / p99 (ms) | 30.67 / 36.15 / 40.95 | 29.44 / 34.36 / 40.86 | 27.01 / 32.97 / 36.68 | 26.94 / 31.96 / 36.27 | 26.72 / 30.53 / 34.24 | -3.66 / -3.18 / -4.27 |
| GPU avg / p95 (ms) | 29.35 / 32.47 | 28.15 / 30.33 | 25.72 / 27.60 | 25.67 / 27.41 | 25.34 / 27.21 | -3.63 (-12.4%) / -4.87 (-15.0%) |
| Peak VRAM (MB) | 6423 | 6447 | 6458 | 6456 | 6439 | +35 |

#### `Scene-24` (`24` armatures, `9,264` rigged rows)

| Pass / Metric | `base` | `w2a` | `w2b mode 0` (Default, Lossless) | `w2b mode 1` (Background) | `w2b mode 2` (All Other) | `base -> mode 0` Delta |
|---|---:|---:|---:|---:|---:|---:|
| `g_bs_volume` (ms) | 1.118 | 0.951 | 0.978 | 0.994 | 0.987 | -12.5% |
| `g_av_alpha_depth` (ms) | 1.009 | 0.783 | 0.312 | 0.289 | 0.254 | -69.1% |
| `g_p2_mb_moments` + `post` (ms) | 2.705 | 2.352 | 0.861 | 0.878 | 0.813 | -68.2% |
| `g_p2_mb_shade` + `post` (ms) | 3.777 | 3.615 | 2.552 | 2.425 | 2.186 | -32.4% |
| `g_p2_pre_static_av` + `post` (ms) | 0.197 | 0.000 | 0.000 | 0.000 | 0.000 | -100% |
| **Alpha passes sum (ms)** | **9.436** | **8.348** | **5.303** | **5.237** | **4.849** | **-4.133 ms (-43.8%)** |
| Frame p50 / p95 / p99 (ms) | 25.14 / 31.33 / 41.07 | 24.78 / 30.33 / 39.16 | 23.17 / 27.03 / 34.44 | 23.32 / 27.41 / 35.61 | 23.22 / 28.16 / 38.07 | -1.97 / -4.30 / -6.63 |
| GPU avg / p95 (ms) | 24.16 / 25.76 | 24.09 / 25.44 | 22.57 / 23.83 | 22.59 / 23.98 | 22.51 / 23.84 | -1.59 (-6.6%) / -1.93 (-7.5%) |
| Peak VRAM (MB) | 5507 | 5404 | 5465 | 5446 | 5388 | -42 |

## Shelved Experiments (Retained for Future Revisit, Not Permanently Rejected)

### 1. Wave 1B: Hardware Early-Z Rigged AVBOIT Cutoff Depth (`P_AV_CUTOFF` / `s.avDepth`)

- **Hypothesis:** Generate a dedicated rigged cutoff depth image (`s.avDepth = max(mAvDepth, s.depth)`) in `P_AV_CUTOFF` so `g_p2_mb_shade_post` gets hardware Early-Z rejection for rigged fragments occluded by front hair/clothing layers.
- **Measured Result (`w1a_zinterval` -> `w1b_avcut`, DLSS Quality):**
  - `Crowd-77`: `g_p2_mb_shade_post` `3.451` -> `3.371 ms` (`-0.080 ms`), `g_p2_mb_cutoff_post` `0.047` -> `0.059 ms` (`+0.012 ms`), total GPU avg `28.06` -> `28.28 ms` (`+0.22 ms`).
  - `Scene-24`: `g_p2_mb_shade_post` `3.461` -> `3.485 ms` (`+0.024 ms`), `g_p2_mb_cutoff_post` `0.133` -> `0.159 ms` (`+0.026 ms`), total GPU avg `23.36` -> `23.52 ms` (`+0.16 ms`).
  - VRAM cost: `+7 MB` at 720p-class internal res, `+16 MB` at `1920x1080`, `+32 MB` at `3840x2160`.
- **Action Taken:** Reverted `clean_mb_av_cutoff.frag` and `P_AV_CUTOFF` / `s.avDepth`; kept `if (g_mb_T < 0.002) discard;` in `clean_draw.frag`.
- **Revisit Condition:** Re-test only on native 4K / fill-bound GPUs where pixel-shade occupancy dominates over vertex/triangle setup.

### 2. Stage B2: Single-Pass Front-Alpha Visibility Buffer (`g_bs_front` Replacement)

- **Measured Ceiling:** Under shipping `RenderVKBlendSplitFront = 2` (Reflective-Only), `g_bs_pick` is `0.070-0.077 ms`, `g_bs_front` is `0.105-0.138 ms`, and `g_bs_light` is `0.095-0.264 ms`.
- **Action Taken:** Shelved without implementing. High shader/synchronization complexity for `< 0.14 ms` theoretical ceiling.
- **Revisit Condition:** Revisit only if `RenderVKBlendSplitFront` is broadened beyond reflective-only faces or a target scene shows `g_bs_front > 1.0 ms`.

### 3. Auto Half-Res AVBOIT Policy (`RenderVKMBOITHalfRes = 1`) on RTX-Class GPUs

- **Measured Result:**
  - At DLSS Quality internal resolution, half-res AVBOIT was slower than full-res in both `Crowd-77` (`29.35` -> `29.59 ms`) and `Scene-24` (`24.16` -> `25.31 ms`).
  - On the synthetic `fill` bay (`24` full-screen translucent layers, `48` triangles) under Ultra native 1080p-class DLAA: Half-Res cut `g_p2_mb_moments_post` (`2.426` -> `1.338 ms`, `-1.088 ms`), but conservative 2x2 cutoff rejection raised `g_p2_mb_cutoff_post` (`0.227` -> `0.678 ms`) and `g_p2_mb_shade_post` (`5.820` -> `7.015 ms`, `+1.195 ms`), making Half-Res net slower (`11.907` -> `13.118 ms` alpha, `46.06` -> `48.98 ms` GPU avg).
- **Action Taken:** Flipped `2 - Mid Fast Raster.xml`, `3 - High RT Daily.xml`, and `5 - Crowd Events.xml` to `RenderVKMBOITHalfRes = 0` while keeping `1` on `1 - Low Max FPS.xml` and `6 - AFK Low Power.xml` for ~54 MB VRAM savings. Do not auto-enable on RTX-class GPUs.
- **Revisit Condition:** Re-test on low-bandwidth iGPUs or if conservative half-res cutoff rejection is tightened without causing edge cutouts.

### 4. Wave 3 Candidates Shelved After Source Audit

- **Stripping `v_world_normal` from `kWorldRiggedVertMbMomentsSpv`:** `FragAvboitMoments` (`clean_draw.frag`) is shared by static and rigged moments pipelines and calls `mbDepthKeep()`, which statically declares `in vec3 v_world_normal`. Removing location 2 from the rigged VS would violate `VUID-RuntimeSpirv-OpEntryPoint-08743` unless a separate rigged-only moments FS variant is added (not worth extra SPIR-V variants after Wave 2B reduced `g_p2_mb_moments_post` to `0.70 ms`).
- **Load-time `texel.a == 0` sub-mesh empty-triangle pruning (`llcleanmeshasset.*`):** Deferred to a separate mesh-ingest wave; requires UV-transform/texanim/texture-swap invalidation handling.
- **Cluster LOD (`RenderVKClusterLOD`):** Prior tests showed approximately `+2 ms` overhead; kept out of scope until that overhead is profiled and isolated.

## Shipped Deterministic Synthetic Benchmark & Edge-Case Suite

Implemented in `scripts/bench/alpha_suite.py` with Format-v2 extensions in `scripts/bench/sl_capture_core.py` (`FLAG_DOUBLE_SIDED`, `FLAG_WORN_RIGID`, `FLAG_SELF`, legacy specular/env material fields, and `KIND_PARTICLES` / `particles.bin` export).

Architecture:
- **Single-launch Z-stacked skybox mega-capture (`--scenes all`, default):** Packs 6 isolated test bays at `Z = 50, 700, 1350, 2000, 2650, 3300 m` (`650 m` vertical spacing, `2.5x` beyond `RenderFarClip = 256 m`, with closed matte indoor studios on lighting/leak bays). One viewer launch per render profile runs all 6 bays, captures frozen stills, extracts full per-segment GPU timers, and evaluates 42 automated visual assertions.
- **Standalone rigged-crowd stress bay (`--scenes rig_crowd`):** 48 animated 6-bone rigged avatars (~1.21M verts, 50% idle / 50% 30 Hz posed), 480 hidden `tint.a=0` alpha-cut faces, and 12 local lights. Kept separate from `all` so animated replay armatures do not affect static bay timings.
- **Render profile cycling (`--profiles raster,high_rt,ultra`):** Parses shipping settings directly from `indra/newview/app_settings/graphic/{2 - Mid Fast Raster, 3 - High RT Daily, 4 - Ultra Photo}.xml`, with `RenderDynamicExposureEnabled=0` and `BenchFreezeStills=1`.

Covered bays:
1. `edge`: 16-tile 4x4 SL UGC alpha/material matrix (legacy matte hair, legacy specular-sheen hair, PBR rough hair + normal map, smooth PBR glass over hair, 16 stacked panes, untextured opaque-always blend, hidden `tint.a=0` legacy-spec body alpha-cut, zero-alpha cyan glow halo, clear legacy glint glass, worn-rigid over hair, alpha-mask vs alpha-blend lace, `FLAG_SELF` hero, `0.99` near-opaque fringe seam, fullbright neon alpha, single-vs-double backface cull, chrome mirror + glass).
2. `light_part`: Opaque pillar casting gobo + alpha-mask shadows across frosted/clear alpha panes, 12-light cluster strip, sealed opaque alcove red-lamp leak test, and all 7 SL particle classes (lit smoke, emissive additive sparks, velocity streaks, mitered ribbon, target-linear beam piercing opaque + glass, custom multiply blend, and dense volumetric particle-fog). Compares AVBOIT FullRes, HalfRes, Full Front-Split, and Sorted fallback (`RenderVKAlphaMBOIT=0`).
3. `hair_head`: 3 curved-skull avatar busts inside near-black matte studio baffles testing rear backlight skull leak, matched-albedo opaque vs blended hair patchwork seam, and 90-degree side-grazing light leak.
4. `crowd`: Front-lit 50-avatar rigged crowd (`1` own `FLAG_SELF` + `1` close focused other + `48` background rigged avatars) testing `RenderVKCrowdAvatarAlpha` modes `0 / 1 / 2` and FlyCam zoom focus promotion.
5. `fill`: 24 low-triangle stepped translucent layers over color checkerboard isolating pure pixel-fill / ROP cost.
6. `shadow_contact`: Close-up portrait bust under raking sun with opaque bangs and side locks verifying Raster screen-space contact shadow smoothness (`stipple_score` at `q1_med` and `q3_pcss`).

### Follow-Up Issue Flagged by Synthetic Suite
- In `light_part`, the dense volumetric particle-fog dome (`has_fog=1`, `LLCleanPartFogVK`) renders pale translucent blue in `raster` (`RenderVKParticleFog=0`), but darkens into a dense muddy purple dome in `high_rt` and `ultra` on both `avboit_full` and `sorted_ref`. Track and fix in a dedicated particle-fog lighting pass.
