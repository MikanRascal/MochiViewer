# Mochi Viewer Changelog

## v1.10.0-matcha.1 (2026-12-16)

### Graphics Upgrades (CORTAO, Raster Point Shadows, Glossy SSR, Water Optical FX, Rain FX) & Alpha-Hair / Lighting Fixes
- **CORTAO screen-space ambient occlusion (`RenderVKAOMethod = 3`, opt-in; `clean_cortao_prepass.comp`, `clean_cortao_main.comp`, `llcleancortaolut.h`, `llcleanrenderervk.{h,cpp}`, `regen_world_spv.py`):**
  - Added barrier-free 8-mip `R32_UINT` packed `(linearDepth, octNormal)` CORTAO with precomputed LUT, aliasing `mAoZ` (`0 MB` net VRAM delta) and handling temporal ping-pong descriptor updates across live DLSS quality switches (`2.3-2.9x` faster than GTAO on Raster, `2.5x` on Ultra; `0` Vulkan core and sync validation errors).
- **Raster shadow consistency & zero-VRAM point-light cube shadows (`RenderVKPointShadowMaps`; `llcleanprojstochvk.cpp`, `llcleanrenderervk.{h,cpp}`, `clean_deferred_light.comp`, `clean_cull.comp`, `2 - Mid Fast Raster.xml`):**
  - Packed 6-face point-light cube shadow maps into the existing projector shadow atlas (`0 MB` extra VRAM), raised `RenderVKProjShadowMax` to `16` on `2 - Mid Fast Raster`, added foreground/avatar light priority scoring, and raised point-cube `near_d` clamping (`0.25 -> 0.55 m`) to match RT `SH_SPHERE` and remove rectangular floor shadow cutoffs.
- **Glossy & rough Raster SSR (`RenderVKSSRQuality = 0/1/2`; `clean_surface_light.glsl`, `clean_deferred_light.comp`, `clean_frame_info.glsl`, `llcleanrenderervk.cpp`):**
  - Added opt-in glossy and rough screen-space reflection quality tiers, gated off avatar skin when `rough > 0.10` / `gloss < 0.90`.
- **Water optical effects & shoreline rendering fixes (`RenderVKWaterOpticalFX`; `clean_water.frag`, `clean_water_fx.glsl`, `clean_draw.frag`, `clean_vis_shade.comp`, `floater_water_options.xml`):**
  - Added wave-crest subsurface scattering and shallow chromatic dispersion, replaced the solid white coastline foam band with lacy noise-broken foam, and replaced wavy chrome wet-beach reflections with smooth exponential dielectric wet sand (`F0 = 0.035`).
- **Reflective/refractive falling rain (`RenderVKWeatherRainFX = 0/1/2`) & wet avatar skin hygiene (`clean_weather.{vert,frag}`, `clean_weather_common.glsl`, `clean_weather_surface.glsl`, `clean_draw.frag`, `llcleanweathervk.{h,cpp}`):**
  - Upgraded falling rain streaks to pixel-clamped thin streaks (`1.35-2.60 px`), Garg-Nayar specular glints, and `< 15 m` dual-tap scene refraction with Fresnel reflection (`~0.043 ms` on Raster).
  - Moved `s.skin` detection before `weatherSurface()` and capped `weatherWetAvatar()` specular/wetness on avatar skin and hair to eliminate mirror sky-reflection blobs on wet faces.
- **Alpha-blended hair bangs lighting/AO parity & daytime sky GI chromatic adaptation (`llcleanrenderervk.cpp`, `clean_deferred_light.comp`, `clean_draw_common.glsl`, `clean_surface_light.glsl`, `clean_draw.frag`, `clean_bs_volume.frag`):**
  - Gated `mBsFrontNow` on RT-shadowed frames when Pass 14 `mRtFwdNow` / `blendFrontLightOn()` is unavailable so Stage C routes through ray-traced `BsVolumeRt` instead of shading unshadowed; added a relaxed closest-depth 4x4 fallback (`0.15 * vz + 0.25 m`) in `deferXluLightIn`/`deferXluLocalVis` and replaced unshadowed `1.0` XLU sun/local miss fallbacks with `0.0`.
  - Added proximity-gated `aoSampleCore` (`uAO[1]` opaque surface plane distance `< 14 cm`) shared by Stage C and Stage D so surface-hugging hair bangs, eyelashes, and decals match opaque GTAO/CORTAO occlusion while floating glass stays at `1.0`.
  - Switched Stage D cold-GI sky occlusion (`clean_bs_volume.frag`) to `RT_MASK_SHADOW` with solid-core mover blend filtering (`g_bs_mover_filter = 3u`).
  - Added energy-preserving sky-miss chromatic adaptation (`giAdaptSky`) in `clean_deferred_light.comp` and `clean_bs_volume.frag` to eliminate daytime blue/cyan tint on skin and hair.
- **Unfocused benchmark rendering, unified 11-bay synthetic suite & preferences UI (`slbench.{h,cpp}`, `llappviewer.cpp`, `scripts/bench/alpha_suite.py`, `scripts/bench/sl_capture_core.py`, `settings.xml`, preferences XUI & catalog):**
  - Bypassed background FPS throttling and pause during active `--bench` replays while flagging hidden/minimized frames as unfocused.
  - Expanded `scripts/bench/alpha_suite.py` to a single-launch 11-bay suite covering `avatar_on_light`, `gfx_upgrade` (CORTAO + SSR), `water_optical`, and `rain_fx` (`82/82` assertions passing across `raster`, `high_rt`, and `ultra`, `unfocused_frames == 0`), and wired all new graphics settings into Preferences XUI, tip cards, and the preferences catalog.

## v1.9.0 (2026-12-15)

### Rigged Pipeline, Two-Phase Hi-Z Culling, Denoiser & Shadow Overhaul, Dead Subsystem Removal
- **All-avatar held-pose pelvis-local skin cache, chunked multi-workgroup pre-skinning & RTX-Raster `skip_prev_nrm` (`llcleanrenderervk.{h,cpp}`, `clean_cull.comp`, `clean_preskin_expand.comp`, `clean_preskin.comp`, `regen_world_spv.py`):**
  - Enabled `kAvVisHeldCache` across all GPU-driven avatars (including non-rate-limited and replay avatars) with pelvis-local caching and RT BLAS refit gating on held poses.
  - Added `clean_preskin_expand.comp` (`kWorldPreskinExpandSpv`) to split large rigged meshes into `<= 2048`-vertex chunks into `mPreskinChunkList` / `mPreskinChunkState` with atomic posed-AABB merge and indirect dispatch, eliminating single-workgroup tail stalls on high-poly avatar meshes (`c_preskin` `-49%` to `-67%` on `rig_crowd`).
  - Fixed `skip_prev_nrm` (`u_flags` bit 1) to check `RenderVKRayTracing` in addition to `mMotionFormat`, skipping unused previous-frame normal/tangent skinning and cutting `prev_v` write bandwidth by `40%` on Raster presets running on RT-capable GPUs.
- **Unified static, worn-rigid, and rigged two-phase Hi-Z occlusion culling + rigged alpha-blend Hi-Z culling (`clean_occl2.comp`, `llcleanrenderervk.{h,cpp}`, `clean_vis_shade.comp`):**
  - Extended `clean_occl2.comp` to 12 rows (`static 0..3`, `rigged 4..7`, `static alpha 8..9`, `rigged alpha 10..11`), added a 1-workgroup Mode 3 (`PREP`) pass computing tight GPU indirect dispatch dimensions (`pcount[12..15]`) from active bucket counters, replaced Phase 1's 6-barrier Kogge-Stone scan with a 1-barrier `subgroupExclusiveAdd` scan (`c_occl_split` / `c_occl_p2` `-53%` to `-95%`, e.g., `0.554 -> 0.030 ms` on High RT `rig_crowd`), and updated `clean_draw_rigged.vert` `v_akdraw` to honor `pad0 & 16u` (`gl_InstanceIndex`) so rigged alpha-mask VisBuf draws (`mVisRigPipe[2..3]`) index `mOccl2Cand` properly.
  - Added main-view rigged alpha-blend Hi-Z culling (`plist[8..9]` + lockstep `cmd_alpha_pick`/`cmd_alpha_front` compaction, keeping off-main-view buffers untouched) feeding `recordAlphaPrune`, AVBOIT moments/shade, BlendSplit front/pick, and alpha depth passes.
- **Raster shadow overlay pruning & scissoring (`llcleanrenderervk.{h,cpp}`, `clean_cull.comp`):**
  - Pruned sub-texel rigged alpha-mask shadow draws on far cascades (`c >= 2`), skipped per-cascade dynamic shadow overlay copy/draw when intersecting avatars have clean poses, and scissored dynamic shadow overlays to dirty caster bounds.
- **Visible-pixel subgroup software sampler feedback (`clean_vis_shade.comp`, `clean_cull.comp`, `llcleanrenderervk.{h,cpp}`):**
  - Added subgroup-coalesced visible-pixel mip demand (`vis_tex_demand`, set 2 b12) in `clean_vis_shade.comp`, capped `clean_cull.comp` AABB pre-warm demand at `256` texels under `VISBUF_DEMAND_CULL`, and deferred `flushTexDemandReadback()`.
- **Lighting, RT noise, denoiser & volumetric particle-fog upgrades (`clean_surface_light.glsl`, `clean_draw_common.glsl`, `clean_deferred_light.comp`, `clean_dn_temporal.comp`, `clean_dn_atrous.comp`, `clean_pfog_light.comp`, `clean_pfog_march.comp`, `llcleanrenderervk.cpp`):**
  - Extended Chiang, Li & Burley bump-terminator softening (`localTerminatorG`) to shadowed local lights and projectors.
  - Lowered `PDN_RAD_FIREFLY` (`32 -> 16`), added leave-one-out specular firefly clamping in `clean_dn_temporal.comp`, fixed RT reflection `L >= 2` sparse-lattice history wipes in `clean_deferred_light.comp` Pass 13 (`rt_noise` High RT `-0.96 ms` / `+0.17 dB` PSNR, Ultra `-8.60 ms` / `+0.21 dB` PSNR), and added `dnSunRaw()` early-outs in `clean_dn_temporal.comp` (`-0.496 ms` / `-15.4%` on Ultra) and `clean_dn_atrous.comp` (`-0.303 ms` / `-8.2%` on Ultra).
  - Replaced single-octave particle-fog extinction with Wrenninge 3-octave multi-scattering transmittance and added `PFOG_RT` opaque wall occlusion (`light_part` bay dome luma parity restored across Raster, High RT, and Ultra).
  - Bound placeholder descriptors on set 5 (`mDsetRtFront`) in `mRtReflLayout` for `recordDeferRtRefl` and `flushProbeWave`, eliminating `VUID-vkCmdDispatch*-None-08600` under Vulkan validation.
- **Dead and broken subsystem removal (`llcleanrenderervk.{h,cpp}`, `regen_world_spv.py`, `settings.xml`, preferences XUI & catalog):**
  - Removed broken experimental Center-of-Rotation skinning (`RenderVKSkinningCoR`, `llcleanrigcor.{h,cpp}`, `clean_preskin_cor.comp`, and all associated UI/catalog entries) which caused cross-`inv_bind` vertex explosions on rigged avatars.
  - Removed dead legacy single-phase occlusion culling (`RenderVKOcclusionCull`, `clean_occl.comp`, `ensureOcclusion`/`recordOcclusion`) and unused `clean_sea_probe.comp` (replaced by unified two-phase Hi-Z `clean_occl2.comp`).
- **Fast parallel benchmark capture texture saving (`slbenchcapture.cpp`, `llpngwrapper.{h,cpp}`):**
  - Added a `fast` libpng encode mode (`compression_level = 1`, `PNG_FILTER_SUB`) in `LLPngWrapper::writePng`, parallelized `SLBenchCapture::writeAll()` texture encoding and disk writes across up to 12 worker threads with reusable per-thread buffers, and computed `HBXXH64` directly on the encoded in-memory PNG bytes instead of re-reading every saved file from disk.
- **Multi-preset verification (RTX-class GPU, 1080p-class window / DLSS Quality, `unfocused_frames == 0`):**
  - 77-avatar crowd (`2 - Mid Fast Raster` vs `v1.8.5` Raster baseline): frame avg `16.07 -> 13.63 ms` (`62.2 -> 73.4 FPS`, `+17.9%`), p50 `15.89 -> 13.57 ms` (`-14.6%`), p95 `21.21 -> 17.46 ms` (`-17.6%`), p99 `26.87 -> 22.00 ms` (`-18.1%`), GPU avg `15.08 -> 12.54 ms` (`-16.9%`), GPU p95 `16.34 -> 14.07 ms` (`-13.9%`), `c_preskin` `4.135 -> 0.445 ms` (`-89.2%`), `g_pre_rigged` `3.047 -> 2.183 ms` (`-28.4%`).
  - 77-avatar crowd (`5 - Crowd Events`): frame avg `12.49 ms` (`80.1 FPS`, `+28.6%` vs baseline), p50 `12.40 ms`, p95 `16.26 ms`, p99 `18.76 ms` (`-30.2%`), GPU avg `11.52 ms`, `c_preskin` `0.360 ms` (`-91.3%`), `g_pre_rigged` `2.080 ms` (`-31.7%`).
  - 77-avatar crowd (`3 - High RT Daily`): frame avg `22.09 ms` (`45.3 FPS`), p50 `22.04 ms`, GPU avg `20.75 ms`, `g_pre_rigged` `2.182 ms`.
  - Deterministic synthetic suite (`scripts/bench/alpha_suite.py`): `48/48` assertions passing across `--scenes all` (6 bays x 3 presets, including the `edge/rigged_mask_visbuf_occl2` rigged alpha-mask VisBuf + Occl2 regression guard) plus `15/15` passing across `--scenes rt_noise,rig_crowd` (`raster`, `high_rt`, `ultra`), and zero viewer-side Vulkan sync validation errors.

### Raster Contact-Shadow Stippling Fix, Rigged Pipeline Culling & Skinning Optimizations, Preset Tuning
- **Raster screen-space contact-shadow stippling fix (`clean_deferred_light.comp`):**
  - Replaced the 8-step IGN-jittered binary depth march in `deferContactShadow()` (which had no spatial/temporal denoiser on `uVisSun` or local lights and produced speckled dots on close-up face/hair shadows) with a deterministic zero-jitter screen-bounded march (`[[dont_unroll]]`, `screenLen < 1.25 px` early-out, smooth `nearFade` / `thickFade` / `tailFade` ramps, and zero-fetch `prevDelta`-interpolated crossing `tHit`): `16` steps over `14-18 px` (`<= 1.1 px/step`) for sun and `10` steps over `10-13 px` (`camDist < 14 m`) for local lights.
  - Verified on the `shadow_contact` synthetic bay (`raster`): cheek penumbra high-frequency stipple p95 dropped `7.788 -> 2.173` (`-72.1%`) at `q1_med` and `8.321 -> 2.235` (`-73.1%`) at `q3_pcss`, eliminating both stipple dots and echo arcs while cutting `c_defer_local@async` (`0.340 -> 0.284 ms`, `-16.5%`).
- **Early `VSI_BLEND_INVISIBLE` culling, identical-palette `prevSkin` skip & skin-palette tail broadcast (`llcleanrenderervk.{h,cpp}`, `clean_cull.comp`, `clean_probe_patch.comp`, `clean_preskin.comp`, `clean_skin_palette.comp`):**
  - Extended `VKCullPush`, `CullParams`, and `CullParamsP` (`224 -> 240 B`) with `vs_inst_lo/hi/count` (zeroed when Highlight Transparent is active) so `clean_cull.comp` drops hidden `VSI_BLEND_INVISIBLE` faces across all shadow/probe/mirror passes and main-view rigged draws before `c_preskin`, `g_pre_rigged`, shadows, and RT BLAS refit, while keeping static world rows in main view for `clean_pick.frag` cursor picking.
  - Added `shared uint s_prev_diff` during `clean_preskin.comp` palette staging to skip redundant `prevSkin` vertex/normal/tangent/COR skinning when previous and current `mPalEye` palettes match bit-for-bit (idle avatars and 30 Hz held-pose frames at 60+ FPS).
  - Broadcasted tail-joint matrices (`j >= clamp(jc, 1u, MAX_JOINTS)`) via shared memory in `clean_skin_palette.comp`, eliminating redundant global loads and `mat4 * mat4` multiplies on inactive bone lanes.
- **Graphics preset tuning (`1 - Low Max FPS.xml` through `6 - AFK Low Power.xml`):**
  - Switched `RenderVKMBOITHalfRes` from `1` to `0` on `2 - Mid Fast Raster.xml`, `3 - High RT Daily.xml`, and `5 - Crowd Events.xml` (faster and sharper on desktop GPUs; kept `1` on `1 - Low Max FPS.xml` and `6 - AFK Low Power.xml` for VRAM savings).
  - Enabled `RenderVKCrowdAvatarAlpha = 1` (Background Only) in `5 - Crowd Events.xml` and declared `RenderVKCrowdAvatarAlpha = 0` explicitly in the other five presets so switching presets resets it.
  - Measured combined Raster gain on a 77-avatar crowd (`2 - Mid Fast Raster`, RTX-class GPU, 1080p-class window / DLSS Quality, `unfocused_frames == 0`): `62.2 -> 68.0 FPS` (`+9.3%`), frame avg `16.07 -> 14.72 ms`, p50 `15.89 -> 14.66 ms`, p95 `21.21 -> 18.83 ms` (`-11.2%`), p99 `26.87 -> 23.49 ms` (`-12.6%`), GPU avg `15.08 -> 13.87 ms`, peak VRAM `4490 -> 4240 MB` (`-250 MB`), `c_preskin` `4.135 -> 2.366 ms` (`-42.8%`), `g_pre_rigged` `3.047 -> 1.857 ms` (`-39.1%`), `c_skin_pal` `0.280 -> 0.137 ms` (`-51.1%`, p95 `1.322 -> 0.136 ms`, `-89.7%`).
- **Synthetic suite expansion & README attribution (`scripts/bench/alpha_suite.py`, `doc/bench.md`, `doc/TODO.md`, `README.md`):**
  - Added the `shadow_contact` bay (`stipple_score` assertions at `q1_med` and `q3_pcss`, bringing `--scenes all` to 6 isolated bays / 42 assertions) and standalone `--scenes rig_crowd` 48-avatar animated stress bay, and restored explicit Slipstream Viewer LGPL 2.1 attribution in `README.md`.

## v1.8.5 (2026-12-15)

### Pass-2 Alpha-Blend Optimizations, Focus-Aware Crowd Avatar Alpha & Deterministic Synthetic Suite
- **Stage A Volume Front-Z Empty-Air Culling & Sub-Threshold ROP Discard (`llcleanalphamboitvk.*`, `llcleanblendsplitvk.*`, `clean_mb_tile_scan.comp`, `clean_bs_av_occ.frag`, `clean_bs_col_far.frag`, `clean_bs_volume.frag`, `clean_draw.frag`):**
  - Upgraded `mTileOcc` and `mAvOcc` (`R8_UNORM -> R32_SFLOAT` minimum linear alpha depth) and `mColFar` (`R32F -> RG32F` `[zo, zAlphaMin]`) so `clean_bs_volume.frag` skips empty-air slices in front of the nearest transparent geometry (`bsSliceDepth((k + 2.0) / D) < zAlphaMin`, gated off when particle fog or cluster alpha is active).
  - Added early `if (g_mb_T < 0.002) discard;` in `clean_draw.frag` to skip all 3 MRT ROP writes on buried back layers where foreground transmittance already drove revealage below `0.5/255`.
- **Pass-2 Indirect Draw Pruning, Worn-Rigid AVBOIT Unification & Hidden Alpha-Cut Elimination (`clean_alpha_prune.comp`, `clean_vs_inst.{glsl,comp}`, `llcleanrenderervk.*`, `llcleanalphamboitvk.*`, `llcleanblendsplitvk.*`, `regen_world_spv.py`):**
  - Added `clean_alpha_prune.comp` (`kWorldAlphaPruneSpv`, 40 B push, BDA-only) to zero `instanceCount = 0` in place (preserving `gl_DrawID` indexing) after Pass 1a finishes reading alpha lists across `BUCKET_ALPHA`, `mAlphaPost[0]`, `BUCKET_R_ALPHA`, `mAlphaPost[1]`, and `mAlphaAvCmd` pre/post.
  - Added `P_MOMENTS_AV` and `P_BLEND_MB_AV` to unify worn-rigid transparent attachments directly into AVBOIT over `mAvDepth`, eliminating `g_p2_pre_static_av`, `g_p2_post_static_av`, and `g_bs_av_occ`.
  - Moved `recordVsInst(cmd)` after material, skin-meta, and `mAvVisSSBO` uploads/barriers and aligned `clean_vs_inst.comp` `isGlare` / `VSI_BLEND_INVISIBLE` with `clean_draw.frag` (`glareAvatarMask` + `faceA >= 1/255`), pruning hidden mesh-body alpha-cut slices (`tint.a == 0` with diffuse + skin specular maps) out of Pass 2 before rasterization.
  - Measured default lossless gain (RTX-class GPU, 1080p-class window / DLSS Quality, `RenderVKCrowdAvatarAlpha = 0`, `unfocused_frames == 0`): 77-avatar crowd capture alpha passes `10.821 -> 4.139 ms` (`-61.8%`), GPU avg `29.35 -> 25.72 ms` (`-12.4%`), GPU p95 `32.47 -> 27.60 ms` (`-15.0%`), frame p50 `30.67 -> 27.01 ms`; 24-avatar scene capture alpha passes `9.436 -> 5.303 ms` (`-43.8%`), GPU avg `24.16 -> 22.57 ms` (`-6.6%`), frame p95 `31.33 -> 27.03 ms` (`-4.30 ms`). Visually verified lossless across 5 close-up avatar and interior guardrail captures plus the synthetic suite.
- **Opt-In Focus-Aware Crowd Avatar Alpha (`RenderVKCrowdAvatarAlpha`, `clean_vs_inst.comp`, `clean_draw*.vert`, `clean_blend_depth_rule.glsl`, `clean_prepass_blend.frag`, `clean_draw.frag`, `settings.xml`, `floater_preferences_graphics_advanced.xml`, `scripts/ui/settings_tips.py`, `ssnewuiprefscatalog.h`, `design/prefs-impl/catalog.json`):**
  - Added persisted U32 setting `RenderVKCrowdAvatarAlpha` under Preferences > Graphics > Lights and transparency (`0 = Off (full smooth)` default, `1 = Background avatars` using FOV-aware screen height with central focus cone + 12% hysteresis and automatic FlyCam zoom promotion, `2 = All other avatars` keeping own avatar full smooth AVBOIT).
  - Routes matte feathered alpha on tagged crowd avatars through Pass-1a hashed alpha (pruned from Pass 2 via `clean_alpha_prune.comp`) and skips secondary normal/ORM/specular maps on remaining translucent layers (`VSI_AV_CROWD_SIMP`), using VS-derived `v_flags` bit 15 (`VFLAG_AV_CROWD`) for exact Pass-1a / Pass-2 parity. Cuts 77-avatar crowd alpha passes further to `2.892 ms` (mode `1`) / `2.651 ms` (mode `2`).
- **Deterministic Synthetic Rendering Suite & Docs (`scripts/bench/alpha_suite.py`, `scripts/bench/sl_capture_core.py`, `doc/perf/alpha-blend-optimizations.md`, `doc/bench.md`, `doc/TODO.md`, `README.md`):**
  - Extended `sl_capture_core.py` with `FLAG_DOUBLE_SIDED`, `FLAG_WORN_RIGID`, `FLAG_SELF`, legacy specular/env material fields, and Format-v2 `KIND_PARTICLES` (`particles.bin`) export.
  - Added single-launch Z-stacked 5-bay synthetic suite `scripts/bench/alpha_suite.py` (`edge`, `light_part`, `hair_head`, `crowd`, `fill`) cycling shipping `raster`, `high_rt`, and `ultra` profiles in ~2.5 minutes (`36/36` automated assertions passing, `unfocused_frames == 0`).
  - Recorded verified measurements and shelved experiments (`P_AV_CUTOFF`, Stage B2 VisBuf, Auto Half-Res AVBOIT policy, Wave 3 candidates) in `doc/perf/alpha-blend-optimizations.md`.

## v1.8.4 (2026-12-15)

### Distant Horizon Region Proxies (Experimental), Directional Adaptive Horizon Fog & FlyCam Streaming Gate Fix
- **Distant Horizon Region Proxies & Adaptive Horizon Fog (`llcleanhorizonvk.*`, `llcleanhorizonmesh.*`, `llcleanhorizonformat.h`, `llcleanrenderervk.*`, `clean_horizon_*.{glsl,comp,vert,frag}`, `clean_atmos_common.glsl`, `clean_frame_info.glsl`, `llcachestore.*`, `slcachestore.*`):**
  - Added experimental distant region proxy rendering (`RenderVKHorizonLOD`, `512` to `4096 m`) backed by persistent `SLCacheStore` (`LLCache::Kind::HORIZON`) region blobs: `129x129` `R16_UNORM` terrain heightfields with 4-edge vertical seam skirts and baked roadbed carving, `128x128` `R8G8B8A8_SRGB` terrain albedo with PBR ORM occlusion (`.a`), per-region `512x256` `BC1_RGB_SRGB_BLOCK` (`16x8` tile, 4-mip) material atlases (`RenderVKHorizonTextures`), 32-bit indexed 3-LOD `meshopt_simplifyWithAttributes` architectural proxies (`512 m` vertical span), shared-mask `R8G8_UNORM` foliage impostors (`RenderVKHorizonFoliage`), GPU compute culling (`vkCmdDrawIndexedIndirectCount`), and an amortized `2048x2048` `D16_UNORM` distant sun/moon shadow map.
  - Added directional adaptive horizon fog (`RenderVKHorizonAdaptiveFog`), marching a `32x32` live + cached region coverage grid across 64 azimuthal bins so directions without cached regions pull horizon mist inward and dissolve exposed sim borders instead of showing sharp terrain cutoffs.
  - Added dynamic GPU-VRAM-scaled geometry arena sizing (`RenderVKHorizonVramMB`, `0 = Automatic` scaling up to `256 MB` on `10-12 GB` GPUs and `384 MB` on `>= 16 GB` GPUs, or `32` to `512 MB` manual override) with live runtime resizing and soft-allocation fallback.
  - Added the **Horizon Proxies (Experimental)** status bar and expandable inspector (`llfloaterhorizoninspector.*`, `floater_horizon_inspector.xml`, `World > Show > Horizon Proxies Status`, `Develop > Rendering > Horizon Proxies Status`) showing per-region `4x4` chunk coverage (`full`, `edge`, `streaming textures/scene`, `outside draw range`), connected sim progress, defer/drop counters, VRAM readout, and cache reset.
- **FlyCam texture & mesh network-gate fix (`llviewertexture.cpp`, `llmeshrepository.*`):**
  - Updated `LLViewerFetchedTexture::vkNetGated()` and `LLMeshRepository::netGateAllows()` to evaluate `min(dist_to_avatar, dist_to_camera)` so detached FlyCam views beyond `RenderFarClip` from the avatar body continue streaming live textures and mesh LODs around the camera.
- **DLSS Manager file read guard & release workflow (`sldlssmanager.cpp`, `.github/workflows/release.yml`):**
  - Bounded `readFileBytes()` in `sldlssmanager.cpp` to stream in `4 KiB` chunks and stop immediately past `limit + 1` bytes, and added `platforms` (`all | linux | windows`) manual selection with `SHA256SUMS.txt` merging in `.github/workflows/release.yml`.

## v1.8.3 (2026-12-14)

### Translucent Hair Coherence, Motion GI Cache Fallback & Projector Near-Plane Shadow Clip Fix
- **Projector near-plane shadow ray clip & DeferVisWalk mover-blend parity (`clean_rt_light_ray.glsl`, `clean_bs_volume.frag`, `clean_deferred_light.comp`, `clean_vis_walk.glsl`):**
  - Replaced the hardcoded `0.05 m` projector shadow-ray stop in `rtrProjRaySetup()` (and the record-less fallback in `clean_bs_volume.frag` `bsLightRayParams()`) with bounds-checked projector near-plane intersection (`pshadow[rec - 1u].params.y`, falling back to `L.proj_axis.w + max(0.01, nearD * 0.01)`), matching Pass 15 `pdnProjSample` / `shPosTmax`. Eliminates static opaque ceiling/fixture self-shadowing on Stage B/C front layers, RT reflections, and GI hits under ceiling-mounted projectors (a close-up test capture on both High and Ultra: areola dark halo `radMin 25.5 -> 117.6`, `OpaqueGBuffer=False` center `23.1 -> 114.7`, bangs `dk<65% 17.3% -> 2.1%` and `bngStd 8.8 -> 4.1`, room GI/reflections unchanged within `0.2` RGB).
  - Added zero-register `vqMoverFilter()` (`RT_WALK_MOVER_FILTER = 3u`, solid-core mover blend `a >= 0.88` only) and `rt_blend_parity` on `DeferVisWalk` `VQ_EF_FRONT` sun and local-light walks so feathered hair wisps do not self-darken layered bangs while solid hair cores continue blocking rear lights.
- **High preset near-avatar hair patchwork fix (`clean_alpha_sort.comp`, `clean_alpha_sort_large.comp`, `clean_occl2.comp`, `clean_draw.frag`):**
  - Kept own-avatar (`flags & 8192u`) and near (`<= 6 m`) rigged/worn avatar alpha draws on Stage B/C under `RenderVKBlendSplitFront = 2` (`SORT_REFL_ONLY` / `OCCL2_REFL_ONLY`) instead of splitting hair cards per texel via `bsPickReflects()`, while keeping distant (`> 6 m`) crowd avatars on Stage D and `bsFrontReflects()` gating Pass 14 RT reflection rays.
  - Eliminated static dark-vs-white hair patchwork on `3 - High RT Daily` (a close-up test capture: High `Front = 2` matches `Front = 1` / Ultra within `0.1%`, shadowed mid-pigtail `[99..111] -> [58..62]`, crown `[156] -> [72]`) at `+0.013 ms` across `g_bs_pick/front/light` on a 77-avatar crowd capture.
- **Moving-alpha GI cache miss fallback (`clean_gi_common.glsl`, `clean_hit_wave.glsl`, `clean_surface_light.glsl`, `clean_bs_volume.frag`):**
  - Added lean 4-probe single-hit-exit `giCacheForwardFallback()` when `wf < 0.15`, ramped fallback blending with `smoothstep(0.0, 0.15, wf)`, skipped Stage D `wantSkyRay` when `wfU >= 0.15 && wfD >= 0.15`, switched `wantSkyRay` to uniform upper hemisphere `cosT = clamp(u2, 0.02, 1.0)` bounded by diffuse `Eu`, and gated `bsLocal()` on `!litDbg(LDBG_NO_LOCAL)`.
  - Eliminated ambient disocclusion flash on 35 m camera snaps (a close-up test capture, both `Front = 2` and `Front = 0`), passed all 8 visual guardrails (8 local visual guardrail captures), and kept a 77-avatar crowd capture fast (`gpu p50 = 29.83 ms`, `gpu p95 = 32.70 ms`, `g_bs_volume = 1.897 ms`).

## v1.8.2 (2026-12-14)

### Cross-GPU Vulkan Optimizations, VRAM Reductions, Auto-Tune Fixes & Translucent Hair Backlight Fix
- **Translucent hair rear-light blowout fix (`clean_bs_common.glsl`, `clean_draw.frag`, `clean_vis_walk.glsl`, `clean_bs_volume.frag`, `clean_draw_common.glsl`, `clean_rt_light_ray.glsl`):**
  - Replaced Geomerics L1 SH backlight wrap on directional local lights in `bsShIrrG()` with exact ambient + Lambert decomposition gated by the Estevez/Conty microfacet terminator (`facetGate`) against camera-oriented geometric triangle normal `Nf` (matching Pass 15 at `dot(Nf, dir) <= 0` without dimming lit surfaces where `N == Nf`), while preserving smooth Geomerics SH for pure vertical sky/ground ambient gradients (`vertAmb`).
  - Added solid-core mover-blend shadow filtering (`RT_WALK_MOVER_FILTER = 3u`, `a >= ALPHA_BLEND_SOLID = 0.88`) on sun/local rays in `clean_bs_volume.frag` and `CLEAN_BLEND_HIT` `rtrProjRay`, shadowing solid hair cores consistently with Pass 15 while skipping feathered wisps (`a < 0.88`) so layered hair cards do not self-darken into bands (sky occlusion pass keeps mode `1u`; RT reflections/GI unchanged).
  - Verified across 7 visual guardrails (a close-up test capture bangs-tip capture: `01_gbuf_off Upper_opaque_bangs_R` `35.1 -> 13.4` cutting 76% of excess over `gbuf=1`, `00_default Bangs_tips_right` `15.6 -> 11.2`, `02_sorted` `16.9 -> 9.8` `wT=0.0%`, `Right_side_hair` milky white-tinge `7.1-11.1% -> 2.7-3.3%` with pink rim intact) and a 77-avatar crowd capture (`g_bs_volume` `2.276 -> 2.051 ms` avg, zero regression).
- **Cross-GPU rendering, VRAM & frame-scheduling optimizations (`llcleanrenderervk.*`, `llcleanalphamboitvk.*`, `llcleanblendsplitvk.*`, `llcleanfsr3vk.*`, `llcleanrtvk.cpp`, `llcleanpartfogvk.*`, `llcleangivk.cpp`, `llcleanprojstochvk.cpp`, `llcleanvolfogvk.cpp`, `clean_occl2.comp`, `clean_deferred_light.comp`, `clean_dn_atrous.comp`, `clean_mb_tile_scan.comp`, `clean_pfog_*.comp`, `clean_rt_*.comp/.glsl`, `clean_shadow_core.glsl`, `clean_vol_*.comp`):**
  - Restored `RenderVKVisBuf = 1` on 1440p/4K AMD, Intel, and non-DLSS NVIDIA systems by gating auto VRS (`RenderVKOpaqueShadingRate = 0`) off when VisBuf is active; gated dead `48 MiB` ReGIR Pop 0 builds on `!mRtReflExactLights` (while keeping `RenderVKRTReflectionsExactLights = 1` and full `RenderVKAlphaMBOIT = 3` AVBOIT quality unchanged).
  - Reclaimed VRAM across upscalers, AA, RT, transparency, and fog: lazy FSR 3.1 internal targets under FSR 4, skipped SMAA targets under FXAA, stage-reused RT `mScratch` (`max()` instead of sum across barrier-separated stages), lazy dual-slot AVBOIT `mSide[1]` (freed after 600 idle frames without water split), lazy BlendSplit `mFront[*]` with non-NVIDIA `COLOR_ATTACHMENT_OPTIMAL`/`SHADER_READ_ONLY_OPTIMAL` transitions (preserving AMD DCC / Intel CCS), and 10 s idle shrink for particle-fog `mNearAlloc`.
  - Eliminated per-frame AO history image copies via descriptor parity ping-pong, replaced `vkDeviceWaitIdle` in `updateVisShadeSet()` with a 3-slot descriptor ring, replaced per-frame `mFinalUBO` `vkCmdUpdateBuffer` barriers with a persistently mapped ring, bound depth-only `mAvPreBlendPipe` on non-async fallback, skipped redundant Pass 1a HDR/glow transitions, batched `t2RecordCaptures()` barriers, raised live `kMaxCreatesPerFrame` (`4 -> 12`), and audited SPIR-V `OpRayQuery*` usage to restrict `rtWave32Flag()` to the 11 ray-query kernels (plus `mLightRtPipe` in `LLCleanVolFogVK`).
  - Added Arvo center+extent AABB and subgroup prefix scans in `clean_occl2.comp`, subgroup coalescing in `clean_rt_omm_bake.comp`, `clean_mb_tile_scan.comp`, and `clean_rt_instances.comp`, `6x6x6` shared-memory tiling in `clean_vol_temporal.comp` and `clean_pfog_light.comp`, `16`-lump cache in `clean_pfog_splat.comp`, atomic header claim in `clean_pfog_march.comp`, `!vcSegment` early-out in `clean_vol_cloud_march.comp` / `clean_vol_cloud_temporal.comp`, tighter FP16 `darkRad` band (`1e-5 < lum < 0.05`) + dead `k > 0` variance read skip in `clean_dn_atrous.comp`, and bit-exact RT/deferred micro-optimizations (`clean_deferred_light.comp`, `clean_rt_surface.glsl`, `clean_shadow_core.glsl`).
  - Clock-matched A/B (`1440p-class`, `3 - High RT Daily`): 24-avatar venue capture `frame_ms` p50 `-2.9%` (`35.96 -> 34.93 ms`), p99 `-7.8%` (`49.07 -> 45.24 ms`), `gpu_ms` p95 `-5.2%`; a 77-avatar crowd capture `frame_ms` p50 `-2.2%` (`43.00 -> 42.07 ms`), `gpu_ms` p95 `-5.2%`, peak VRAM `-45 MB`; multi-scene matrix capture peak VRAM `-378 MB` (`-6.6%`).
- **GPU tiering, Auto-Tune, CPU pacing, presets & bench harness (`llappviewer.cpp`, `llfeaturemanager.*`, `featuretable*.txt`, `llfloaterpreference.cpp`, `llvkautotune.cpp`, `llthreadaffinity.*`, `threadpool.*`, `llimageworker.cpp`, `llcleanmeshasset.cpp`, `vk_pipeline.cpp`, `slbench.cpp`, `1 - Low Max FPS.xml`, `6 - AFK Low Power.xml`):**
  - Rounded GPU VRAM `(mVRAM + 512) / 1024` during tier detection, restricted `maskFeatures("Intel")` to integrated GPUs (unbreaking discrete Intel Arc AF/AA), enabled `RenderVKOcclusion2Phase = 2` on `Low` through `MidHigh` in `featuretable*.txt`, and reset `RenderFPSLimit` + 13 Vulkan keys in `setRecommendedSettings()`.
  - Updated `LLVKAutoTune::catOf()`/`grpOf()` across all 182 observed Vulkan GPU pass scopes (excluding summary `probe_frame` from category totals) and stepped DLSS quality down inside `rrPlan()` under `renderScaleMax` caps instead of aborting DLSS.
  - Lowered Windows/Linux thread priority for shader compile and `SynthWorker` pools, clamped `ImageDecode` minimum to 4 threads on `<= 6`-core CPUs, replaced the Windows 2 ms FPS-cap `yield()` spin with `CreateWaitableTimerExW(..., CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, ...)`, fixed `RenderReflectionProbeCount` (`16 -> 32`) in `1 - Low Max FPS.xml` and `RenderReflectionProbeDetail` (`-1 -> 0`) in `6 - AFK Low Power.xml`, and fixed `slbench.cpp` `--bench-path` setting persistence (`setValue(val, false)`) and Windows report overwrites.

## v1.8.1 (2026-12-14)

### DLSS Runtime Manager & Local Shim Builder Updates
- **DLSS Runtime Manager (`sldlssmanager.*`, `llfloaterdlssmanager.*`, `floater_dlss_manager.xml`, `llappviewer.cpp`, `llviewerfloaterreg.cpp`, `llfloaterpreferencesgraphicsadvanced.cpp`, `floater_preferences_graphics_advanced.xml`, `CMakeLists.txt`):**
  - Added the license-clean in-viewer DLSS Runtime Manager floater (`Manage DLSS...` in Graphics preferences) to inspect installed DLSS libraries, query official `github.com/NVIDIA/DLSS` releases, download and stage runtime binaries into `<dlss_dir>/pending` after explicit NVIDIA RTX SDKs License acceptance, import local DLLs/folders, and roll back previous versions.
  - Added Windows Authenticode (`WinVerifyTrust` + `NVIDIA Corporation` signer) and PE version / debug-watermark checks, SHA-256 verification off the main thread, and pre-init startup swapping in `initVulkanForRealUI()` before `LLVKNeuralRecon` loads the shim.
  - Read HTTP response codes from `LLCore::HttpStatus::getType()` instead of transport `HTTP_RESULTS_STATUS` in both catalog JSON fetches and ranged chunk downloads, enforced TLS peer/host verification and private-address blocking, snapshot directory entries before mutating slots, and backed up existing libraries atomically before swap.
  - Sized the DLSS Runtime Manager floater (`640x500`) with vertically stacked component checkboxes, non-overlapping license acceptance and `View License` controls, ellipsized library status values, and multi-line wrapped pending/activity text.
- **Preferences catalog & local build tooling (`scripts/ui/settings_layout.py`, `scripts/ui/settings_tips.py`, `ssnewuiprefscatalog.h`, `design/prefs-impl/catalog.json`, `contrib/ngxshim/build.ps1`, `contrib/ngxshim/build.sh`, `scripts/winbuild.ps1`):**
  - Exposed `@DlssManagerButton` with its tip card in the preferences catalog.
  - Updated `contrib/ngxshim/build.ps1` (`-FetchTag`, `-AcceptNvidiaLicense`, Authenticode check, `%APPDATA%\MochiViewer\dlss` default) and `build.sh` default path.
  - Updated `scripts/winbuild.ps1` to stage `package\Mochi_win64` by default (pass `-NoPackage` to skip staging).

## v1.8.0 (2026-12-14)

### Minor Release Milestone: RT Reflection & Specular Stabilization, Translucent Hair Shadow Fix & CI Tip Card
Consolidates the `1.7.x` Vulkan rendering, transparency, streaming, and UI overhaul (16-slice AVBOIT default, single-pass MRT translucent shadows + async non-RT contact shadows, particle fog overhaul + offline particle replay, Soft Horizon Fog, per-texel receiver-plane Gaussian PCF, Geomerics translucent SH, Classic Interface default + Mochi Dark/Light Classic skins) together with the RT reflection/specular and alpha-hair fixes below:
- **RT reflection & front-layer glass flicker fix (`clean_deferred_light.comp`, `settings.xml`, `llcleanrenderervk.cpp`):**
  - Forced exact-light partitioning (`RT_SHADE_EXACT_BUDGET`, bit `1024u`) for primary front-layer lighting (`hitFrontLayer()` / `rfwLayerFinish`) in `rtrOpts()` and defaulted `RenderVKRTReflectionsExactLights` to `1` (`true`) so glass/reflective front layers and RT reflection hits stop dropping into 2-pick ReGIR cell flickering.
- **RT specular & local-light noise stabilization (`clean_deferred_light.comp`, `clean_dn_temporal.comp`, `clean_dn_atrous.comp`, `settings.xml`):**
  - Gated Adaptive Pass 1 `pickMix` off already-reused ReSTIR texels and tightened `penSpread` on reused lists in `pdnAdaptTexelClass()` so blind un-reused `K=8` picks stop overwriting converged multi-light ReSTIR floors.
  - Enabled `prevIds` + `PDN_SPLIT_HYST` (1.5x) split-owner hysteresis for `pdnExactSpecular()` (matching host `rtr3[2] & 8u`), added a 4x leave-one-out 3x3 neighbor + history specular firefly clamp in `clean_dn_temporal.comp`, added a dark-surface FP16 variance floor in `clean_dn_atrous.comp`, and raised `RenderVKDenoiseSpecMinHistory` (`4.0 -> 8.0`) and `RenderVKDenoiseClamp` (`1.5 -> 2.0`).
  - Verified on an indoor multi-light capture (`3 - High RT Daily`): whole-frame PSNR `22.04 -> 26.33 dB` (`+4.29 dB`), pixels `>0.05` std `-75.4%`, pixels `>0.10` std `-87.7%`, left glass wall tile std `-79.7%`, bottom-right floor tile std `-57.9%`.
- **Alpha-blended hair white-tip regression fix (`clean_bs_volume.frag`):**
  - Restored `RT_MASK_SHADOW` on sun and local-light rays (`pass < 2u`) in `clean_bs_volume.frag` while retaining `RT_WALK_FIXTURE` and `RT_WALK_MOVER_FILTER = 1u` (and keeping `RT_MASK_WORLD_BLOCK` for sky occlusion). Opaque avatar bodies and heads now shadow rear/underneath local lights in the translucency lighting volume, preventing bleed-through onto downward-curled bangs tips while keeping mover alpha-blend hair cards non-self-shadowing and lamp-prim point lights unblocked.
  - Verified on a close-up hair capture.
- **Sun shadow cascade shrink loop & CI settings-tips fix (`llcleanrenderervk.*`, `scripts/ui/settings_tips.py`, `ssnewuiprefscatalog.h`, `design/prefs-impl/catalog.json`):**
  - Added shared `sunCascadesShouldShrink()` across `effectiveShadowRes()` and `configureShadows(bool live)`, eliminating the `512 -> 512 (wanted 1024)` VRAM shrink re-trigger and log spam (`5,757 -> 0` lines).
  - Added the missing tip card for `RenderVKSoftHorizonFog` in `scripts/ui/settings_tips.py` and refreshed the preferences catalog (`prefs_catalog.py --check` and `settings_tips.py --check` passing).

## v1.7.16 (2026-12-14)

### Soft Horizon Fog, Raster Shadow Fixes, Translucent SH & Classic Mochi Themes
- **Soft Horizon Fog & distance fade (`settings.xml`, `floater_preferences_graphics_advanced.xml`, `ssnewuiprefscatalog.h`, `catalog.json`, `llcleanrenderervk.*`, `clean_frame_info.glsl`, `clean_atmos_common.glsl`, `clean_medium.glsl`, `clean_medium_apply.comp`, `clean_surface_light.glsl`, `clean_water.frag`, `clean_draw.frag`, `clean_particle.frag`, `clean_pfog_composite.frag`, `clean_bs_volume.frag`, `clean_clouds.glsl`, `clean_vol_cloud_composite.frag`, `llcleanpartfogvk.cpp`):**
  - Added toggleable `RenderVKSoftHorizonFog` (default on) replacing bright legacy distance haze with soft horizon-blended fog across opaque, forward alpha, water, particles, particle fog, translucency volume, and volumetric clouds.
  - Applied distance fade consistently to `CLEAN_BLEND_SPLIT` blended-alpha surfaces so distant translucent foliage and props fade into the horizon instead of popping against the fog.
  - Fixed particle fog horizon/water compositing and near-plane straddling so clouds stay visible from top-down and horizon angles.
- **Raster Mid shadow banding & crawl fixes (`clean_draw_common.glsl`):**
  - Switched `shadowTap()` 4x4 (`q = 1`) and 6x6 (`q = 2`) Gaussian PCF to `textureGather(uShadowMapRaw, ...)` with per-texel receiver-plane depth evaluation (`rp = rb + (+-0.5*dz.x +- 0.5*dz.y)`), eliminating 2x2 block corner slope hatching on curved hair strands and skin at zero extra texture fetch cost.
  - Added `shadowTintN()` with a `1.5 / 65535.0` `R16_UNORM` quantization margin and half-res receiver-plane slope evaluation so alpha-blended hair no longer self-bands against `uShadowTransDepth`.
  - Enabled a conservative `0.15` `shadowPlaneTol` fraction and `max(k, 0.35 * sn)` normal-offset floor in Cascade 0, and widened `projShadowMap()` diagonal gather-block safety to `0.5 * (|dzt.x| + |dzt.y|)`.
- **Translucent glowing prim face shading (`clean_bs_common.glsl`):**
  - Replaced raw linear L1 SH reconstruction in `bsShIrr()` with non-linear ring-free Geomerics L1 SH reconstruction so translucent glowing prim faces match lighting direction without negative-lobe dark faces.
- **Selection outline pass refinements (`llcleanseloutlinevk.cpp`, `clean_sel_outline.frag`, `clean_selection_fg.comp`):**
  - Removed stray TAA jitter addition from unjittered foreground selection motion vectors, adjusted world visible-pass depth bias (`-2.5 / -3.5`), and smoothed outer contour falloff. Note: residual outline jitter on dense thin-mesh linksets remains tracked for a follow-up pass.
- **Classic Interface default, Mochi Dark/Light Classic skins & Camera Controls fix (`settings.xml`, `ssnewuilogin.h`, `ssnewuilogincard.cpp`, `test_newui_login.cpp`, `llfloaterpreference.cpp`, `lljoystickbutton.cpp`, `floater_camera.xml`, `skins/mochi_dark/`, `skins/mochi_light/`, `scripts/content_tools/mochi_skin_textures.py`):**
  - Defaulted fresh installs to the Classic Interface (`SLLoginInterfaceChosen = 1`, `UIRenderer = 0`).
  - Added **Mochi Dark** (`SkinCurrent = mochi_dark`, default) and **Mochi Light** (`mochi_light`) Classic UI skins synced to the Modern UI palette tokens (`#181519` / `#FAF6F2` flat surfaces, sakura-mochi `#E08AA4` / sakura-berry `#B84B6E` accents, Phosphor vector icon color overrides, WCAG AA/AAA contrast verified).
  - Fixed `LLJoystickCameraRotate` and `LLJoystickQuaternion` drawing native `78x78` textures unscaled inside the `70x70` `cam_rotate_stick` rect, removing top-edge protrusion and restoring full outer-ring click bounds.

## v1.7.15 (2026-12-13)

### Particle Fog Stability, Cloud Rendering & Particle Benchmark Replay
- **Particle fog target-resize crash fix (`llcleanpartfogvk.*`, `llcleanrenderervk.*`):**
  - Replaced reset-on-destroy `mTargetsGen` with strictly monotonic `mTargetsSerial` (`targetsGen()` returns `mMarchA.image ? mTargetsSerial : 0u`) and tracked all four bound `VkImageView` handles (`mPartFogBoundViews[4]`) in `writePartFogBinding()`, preventing stale freed-image descriptor reads (`VK_ERROR_DEVICE_LOST` / `nvoglv64.dll` AV) across near-resolution swaps and atlas rebuilds.
- **Particle fog cloud edges, lighting, silhouette & culling fixes (`clean_pfog_march.comp`, `clean_pfog_composite.frag`, `llcleanpartfogvk.cpp`):**
  - Replaced the hard binary `smoothstep` + `3.0 * rho` density override in `clean_pfog_march.comp` with continuous Schneider coverage remapping proportional to splatted density `sig`, eliminating stair-stepped cutouts and the outer `sunOD = 0` neon rim while matching `clean_pfog_light.comp` optical depth.
  - Energy-normalized multi-scatter sun octaves, capped forward phase peak (`g <= 0.45`), damped direct sun by weather sky darkening (`ssr.weather[9].w`) and EEP `cloud_shadow` when volumetric cloud shadows are inactive, and raised the ambient floor (`0.35 + 0.65 * ao`).
  - Kept surface-truncated empty march rays inside brick AABBs (`t1 >= tmax`, `entry >= PF_FAR`) closed at `+tmax` with `entry = tmax`, eliminating 1-3 px sky-leak silhouette outlines around avatars at both `0.5x` and `1.0x` march resolution.
  - Added `atmosDistanceFadeKeep` to `clean_pfog_composite.frag` so distant particle fog dissolves at `RenderFarClip` matching billboard particles.
  - Added a `2.0 m` near bypass and clip-space guard margin (`1.08 * w + 0.25`) in `boxVisible()`, and stopped cross-fading billboards out when a brick is frustum-culled (`brick == 0xFFFFFFFFu`), preventing clouds from disappearing at grazing angles.
- **Offline benchmark particle capture & replay (`slbenchscene.h`, `slbenchcapture.cpp`, `slbenchreplay.*`):**
  - Added optional `particles.bin` (`KIND_PARTICLES = 11`, format version 2) snapshotting active non-HUD GPU emitters, fog classifier descriptors, and particle textures during capture, with deterministic burst stepping in `--bench` replay so both billboards and particle fog reproduce offline.

## v1.7.14 (2026-12-13)

### Particle Fog Ordering & Halo Fixes, Non-RT Shadow Overhaul & Texture Fetch Pacing
- **Particle fog silhouette halos & depth ordering (`clean_pfog_march.comp`, `clean_pfog_composite.frag`, `clean_pfog_temporal.comp`, `clean_pfog_apply.glsl`, `clean_draw.frag`, `clean_particle.frag`, `clean_frame_info.glsl`, `llcleanpartfogvk.*`, `llcleanrenderervk.*`):**
  - Marked foreground-occluded particle-fog march rays (`farMask != 0 && mask == 0`) as closed at `tmax` (`b.x = tmax`, `b.z = +tmax`) instead of open (`b.x = PF_FAR`, `b.z = -tmax`), fixed the composite depth-mismatch fallback, and filtered the temporal 3x3 clamp neighborhood by depth/segment compatibility to eliminate bright silhouette halos around avatars, foliage, and embedded objects overlapping dark particle clouds.
  - Bound active particle-fog 2D arrays (`uPartFogA[3]`, `uPartFogB`) at draw set 0 bindings 65/66 with generation-tracked descriptor updates and applied depth-split front-segment attenuation in `clean_draw.frag` and `clean_particle.frag` (gated by `ssr.blend_policy.x` for zero cost when inactive), ordering alpha-blended surfaces and non-converted particles accurately against dense particle clouds.
- **Single-pass MRT translucent shadows, async non-RT contact shadows & bench settle gate (`clean_shadow_trans.frag`, `clean_particle_shadow.frag`, `clean_draw_common.glsl`, `clean_deferred_light.comp`, `regen_world_spv.py`, `vk_pipeline.cpp`, `llcleanclusterselectvk.cpp`, `llcleanrenderervk.*`, `llvulkancontext.*`, `slbench.cpp`):**
  - Merged non-RT sun translucency shadows into a single MRT pass (`RGBA8` multiplicative transmittance + `R16_UNORM` `MIN` depth, halving translucency depth VRAM) and reordered overlay depth cascades before translucency overlays so `clean_shadow_trans.frag` discards behind-opaque fragments via `2x2` `textureGather`.
  - Added 8-step IGN-jittered projective screen-space contact shadows on the async compute queue (`c_defer_shadow_cls@async` for non-RT sun/moon and `c_defer_local@async` for up to 2 close local lights; `0.00 ms` on the graphics critical path, gated off under RT).
  - Non-RT benchmark (1080p-class): 24-avatar venue capture `c_shadows` `3.932 -> 2.643 ms` (`-32.8%`), `frame_ms` p50 `-2.8%`, p95 `24.86 -> 22.89 ms` (`-7.9%`), p99 `-4.2%`; 77-avatar crowd capture (77 armatures) `c_shadows` `5.272 -> 3.780 ms` (`-28.3%`), `frame_ms` p50 `25.02 -> 23.88 ms` (`-4.5%`), p95 `-5.5%`, peak VRAM `-66 MB`.
  - Added `benchTexturesPending()` and an automatic warmup texture-settle gate (`36` quiet frames or `2 s` idle fallback) in `--bench` replay so timing runs and still captures wait for decoded textures to finish uploading.
- **Blended-alpha hair RT volume fix (`clean_bs_volume.frag`):**
  - Enabled `RT_WALK_SKIP_FIXTURE` and `RT_WALK_MOVER_FILTER` in `P_VOLUME_RT` local-light shadow traces, removing false darkening on blended-alpha hair across AVBOIT, MBOIT, and sorted paths while reducing `g_bs_volume` by `8.1%`.
- **Single-shot J2C decode, bounded Tier-1 `cpu-tex` & decode backpressure scaling (`lltexturefetch.*`, `llviewertexture.cpp`, `llviewertexturelist.cpp`, `llcleanrenderervk.cpp`):**
  - Added single-shot SIZ-header target-discard first decode for visible foreground textures (`>= 256 px`, non-Tier-2) to eliminate redundant low-resolution progressive decodes.
  - Capped Tier-1 `cpu-tex` at `min(allowance / 4, 512 MB)` with proactive trimming at `allowance / 2` and 3x faster Tier-2 capture drain (`cpu-tex` `-57%` on 77-avatar crowd capture, RT-ON peak VRAM `-214 MB` on 24-avatar venue capture).
  - Scaled uncollected decode backpressure (`128-384 MB`) and `releaseGovWaiters` wake batches (`4x` thread count) so multi-threaded OpenJPEG workers stay fed.
- **Documentation (`README.md`):**
  - Refreshed `README.md` to match the current Vulkan renderer, OIT, shadow, texture-streaming, and benchmark feature set.

## v1.7.13 (2026-12-13)

### 16-Slice Adaptive Volumetric Beer-Lambert OIT (AVBOIT), Dark-GI Smoothing & DLSS Stability
- **AVBOIT (`RenderVKAlphaMBOIT = 3`, now default; `llcleanalphamboitvk.*`, `llcleanrenderervk.cpp`, `clean_mboit.glsl`, `clean_draw.frag`, `clean_mb_mom_depth.frag`, `clean_mb_tile_scan.comp`, `clean_mb_cutoff*.frag`, `clean_mb_resolve.frag`, `regen_world_spv.py`, `settings.xml`):**
  - Implemented 16-slice Adaptive Volumetric Beer-Lambert OIT using four hardware-additive `RGBA16F` extinction slice MRTs and one `R32F` `MIN` nearest-depth MRT (zero atomics, zero carry overflow; glow-only fragments stamp `1.5` so `P_TILE_SCAN` reads a single `R32F` target).
  - Computed per-cell adaptive warped-depth bounds `[wLo, wHi]` inside `clean_mb_mom_depth.frag` directly from `mBlendSplit->frontDepthView()` and `uBlendSceneDepth` with zero extra geometry pass (falling back to `[-1, wOpaque]` when front depth is off).
  - Packed prefix sums into register-only `vec4` structs (`AvPrefix`, `Ta/Tb/Tc`) to avoid local-memory spills, added a bilateral depth/bounds edge-stop for half-res mode, and fed the existing 12-knot `uMbNearFn` transmittance LUT unchanged.
  - Guarded cross-module `frontDepthView` and `tileOccView` handles across `LLCleanBlendSplitVK` and `LLCleanAlphaMBOITVK` target reallocations so live upscaler and graphics setting changes never update descriptors with stale views.
  - Crowded benchmark (24-avatar venue capture, 2-loop, full-res MBOIT-1 -> AVBOIT-3): `frame_ms` p50 `24.43 -> 23.09 ms` (`-5.5%`), p95 `-1.39 ms`, p99 `-1.82 ms`, `gpu_ms` avg `23.00 -> 21.92 ms` (`-4.7%`), OIT passes `-0.88 ms` (`-13.2%`), async busy `-1.44 ms` (`-11.0%`). Eliminated MBOIT-1 faint-pane storefront extinction behind foreground alpha and reduced pixel error vs sorted reference by `2.1x-3.7x` on indoor/night hair scenes.
- **Dark-surface GI denoising (`clean_dn_temporal.comp`, `clean_dn_atrous.comp`):**
  - Added `DN_AGE_NARROW` steady-state variance spread, FP16 dark-surface variance floor (`L < 0.05`), active dark-GI A-trous gating, and a `5x5` final A-trous kernel (`k >= 2`), reducing dark-floor temporal variance by `20%` and peak dark pixel variance by `2.48x` with zero graphics critical-path cost.
- **DLSS Auto VRAM hysteresis & bench capture priority (`llcleanrenderervk.*`, `slbenchcapture.*`, `settings.xml`):**
  - Added asymmetric `768 / 1408 MB` VRAM hysteresis with a 5 s re-enable hold in `dlssAutoTrack()`, eliminating 1-second DLSS SR/RR recreate loops near the VRAM margin.
  - Replaced alphabetical UUID texture truncation in `SLBenchCapture` with `(tier, closest-AABB distance, uuid)` priority sorting (near alpha and environment maps first) and raised `BenchCaptureBudgetMB` default from `2048` to `4096`.

## v1.7.12 (2026-12-13)

### Crowded-Scene Rendering, VRAM, J2C Decode & Benchmark UX
- **Blend-split & MBOIT optimizations (`clean_bs_av_occ.frag`, `clean_bs_col_far.frag`, `clean_bs_volume.frag`, `clean_mb_tile_scan.comp`, `clean_mb_cutoff.frag`, `clean_mboit.glsl`, `clean_draw.frag`, `llcleanalphamboitvk.*`, `llcleanblendsplitvk.*`, `llcleanrenderervk.cpp`):**
  - Restored safe MBOIT Early-Z and wired active-column culling (`mTileOcc` + worn-rigid `mAvOcc`) across both early and late `bsFrame` volume passes (`-49%` `g_bs_volume` on crowded avatar benchmarks).
  - Replaced per-fragment Hankel solves in `P_SHADE` with a 12-knot 1D transmittance LUT (`RGBA32UI`) packed once per active multi-layer pixel in `P_CUTOFF`.
- **Ray-traced shadows, visibility buffer & BRDF (`clean_deferred_light.comp`, `clean_vs_inst.comp`, `clean_brdf.glsl`, `clean_draw_common.glsl`):**
  - Added VRRT converged-static shadow undersampling (`K = 2 -> 1` on static non-mover pixels with converged prior visibility), cutting Pass-1 adaptive extra rays (`c_defer_pstochxvis@async`) by ~72% and primary shadow visibility passes by 26-39%.
  - Collapsed purely semi-transparent alpha-blend instances (`maxAlpha <= 245`) out of `VISBUF_BLEND` (`f8 = 4`) in `clean_vs_inst.comp` via a per-texture bitset.
  - Added Fdez-Aguera / Turquin multi-scattering GGX energy compensation and SSR IGN step jitter.
- **Texture VRAM, UGC mesh & fetch pacing (`llvktextureprepworker.cpp`, `llcleanrenderervk.cpp`, `llcleanmeshasset.*`, `llcleanqvertex.h`, `llcleanrtvk.cpp`, `llcleanrigweldvk.cpp`, `llcleanrigdecimate.cpp`, `llcleanterrainbakevk.cpp`, `lltexturefetch.*`, `settings.xml`):**
  - Restored `LLVKTexturePrepWorker` constant-color `1x1` collapse (`F_CONST_FULL`) and unused-alpha detection (`F_ALPHA_UNUSED` -> BC1 + RT `mTexOpaque` fast-path), cutting peak VRAM by ~107 MB and GI/RTR trace cost by 22-35%.
  - Added UGC `meshopt` vertex cache/fetch optimization, `< 2%` bone weight pruning, decoupled `mRtHero` RT protection, 2x `VKRigWeld` pair pool (`262144`), `128 MB` uncollected decode backpressure + orphaned `WAIT_HTTP_RESOURCE2` recovery, `32768` rig decimation copy cap, and `192 MB` `VKTerrBake` VRAM cap with 30 s dwell.
- **OpenJPEG decode throughput & benchmark progress UX (`llimageworker.cpp`, `llimagej2coj.cpp`, `slbench.*`, `slbenchcapture.*`, `llviewerwindow.cpp`):**
  - Scaled `ImageDecode` thread pool adaptively (`8-16` workers based on CPU core count) and replaced OpenJPEG's 4-pass strided planar copy with contiguous single-pass row-wise RGBA/RGB interleave.
  - Added a live in-world **Render Benchmark** progress and `Stop`/`Close` window for scene capture and PNG saving (with immediate cancel support), plus window-title progress and `Esc` abort for offline `--bench` replay.

## v1.7.11 (2026-12-12)

### Ray-Traced Avatar Shadow & Packaging Fixes
- **Open-mouth rigged head shadow holes (`settings.xml`, `llcleanrtvk.cpp`, `llcleanrenderervk.cpp`):**
  - Disabled `RenderVKRTRiggedFacingParity` by default (`0` / `false`) so single-sided rigged meshes and worn attachments occlude ray-traced shadows from both sides, closing light holes punched through open-mouth mesh heads onto the neck and collar and restoring shadow casting on single-sided bangs and clothing. Inverted-hull cel outlines remain excluded from ray tracing by `RenderVKRTOutlineHullExclude`.
- **Faster Windows installer builds (`mochi_installer.nsi`, `scripts/winbuild.ps1`):**
  - Switched the NSIS Windows installer from single-threaded `/SOLID lzma` to `zlib` for ~20 s packaging and faster user extraction.
  - Added automatic CMake reconfiguration in `scripts/winbuild.ps1` whenever `VIEWER_VERSION.txt` changes.

## v1.7.10 (2026-12-12)

### Alpha-Blend Motion Stability
- **Stage D volume GI cache-miss stability (`clean_bs_volume.frag`):**
  - Matched opaque `giShadeMiss` (`skyColor` / `cmMissSky`, overridden by `sampleProbesEx` radiance only when a reflection probe covers `P`) on GI cache misses instead of falling back to `legacy_haze.ambient`, preventing alpha-blended hair bangs from brightening during avatar or camera movement.
  - Kept GI sky occlusion active when `GI_F_CACHE` is off and scaled the GI floor clamp by `min(giScale, 1.0)`.
  - Added a volume-local `level + 2` coarse GI cache fallback (`bsGiCacheRead`) so moving avatars and shifting camera clipmap levels reuse nearby converged GI bounce (`g_bs_volume` reduced from `0.91 ms` to `0.51 ms` on an outdoor night capture while keeping `AuxBase` under its 160k SPIR-V word ceiling).

## v1.7.9 (2026-12-12)

### Alpha-Blend Lighting & Shadow Fixes
- **Stage D translucency volume local-light shadows (`clean_bs_volume.frag`):**
  - Replaced the subtractive clamped local-light reservoir with unbiased positive weighted reservoir sampling (matching `clean_vol_light.comp`), eliminating multi-light color leaks through walls and floors onto feathered alpha hair and translucent meshes.
  - Enabled static `RT_MASK_BLEND` shadow tracing with `RT_WALK_GREY`, blend-shadow parity, and `RT_WALK_OFIRST` hardware opaque-first pre-rays, while passing over moving avatar blend layers (`RT_WALK_MOVER_FILTER = 1u`) so opaque-alpha curtains, frosted walls, and blinds shadow translucent hair without self-shadowing inside coarse volume cells.
  - Respected `GI_F_MISS_PROBES` on GI cache misses instead of falling back to unoccluded zenith sky radiance.
- **Stage C front-layer local lights & glossy RT reflections (`clean_hit_wave.glsl`, `clean_deferred_light.comp`, `clean_draw_common.glsl`, `clean_surface_light.glsl`):**
  - Packed shadowed local RGB chromaticity (`sh / sum(sh)`) into `RFW_ROW_NG` instead of dividing by the stochastic 2-pick NEE denominator `vqHitLocalSum()`, resolving luminance-weighted chromaticity with temporally accumulated `ve.g` so blocked colored lights no longer bias or tint alpha-blend overlays.
  - Split incident diffuse irradiance and specular luminance in `AuxLocal`, damping blocked-light specular highlights and legacy glare alpha lift by `visL`.
  - Applied opaque `GIX_CACHE_SPEC` roughness cutoff and legacy `glossenv` strength fade to forward PBR and legacy RT reflection weights so glossy alpha overlays match adjacent opaque surfaces.

### Offline Render Benchmark (v2 Rigged Captures)
- **Rigged avatars, skins, poses, and worn attachments (`slbenchcapture.h/.cpp`, `slbenchreplay.cpp`, `slbench.h/.cpp`, `llcleanskinstore.h/.cpp`, `llcleananimstore.cpp`):**
  - Extended `--bench` scene capture to format version 2, serializing rigged meshes (`kFlagRigged`), skin weight mirrors, joint palettes, 30 Hz armature pose deltas, and rigid worn attachments for deterministic offline replay of avatar rendering bugs.

## v1.7.8 (2026-12-12)

### Sky, Horizon & Draw Distance Fixes
- **High-altitude skybox EEP sky preservation (`slspacealt.h`, `llcleanphysskyvk.cpp`, `llcleanvolcloudsvk.cpp`, `settings.xml`):**
  - Added `RenderVKSpaceAtAltitude` (default off) so high-altitude skyboxes (1500-4096 m) retain their parcel EEP sky and 2D clouds instead of being overridden into dark starry space with 99% cloud fade-out.
  - Added `slSkyEffectiveAltitudeOffset()` (10 m quantized steps) to anchor physical sky atmosphere and volumetric clouds near ground level for skyboxes above 250 m unless `RenderVKSpaceAtAltitude` or a larger manual `RenderVKSkyAltitudeOffset` is set.
- **Horizon seam fixes (`clean_sky.frag`, `clean_atmos_common.glsl`, `clean_clouds.glsl`):**
  - Applied weather sky darkening (`ssr.weather[9].w`) consistently to `horizonWater()` and `atmosFadeTarget()`, and blended lightning flashes across the horizon join so rain/overcast skies no longer split at `d.z = 0`.
  - Faded 2D clouds smoothly over the bottom 2.3 degrees above the horizon (`smoothstep(0.0, 0.04, d.y)`) and sampled `horizonWater()` at `z = 1e-4` to avoid straddling the `v = 0.5` sky LUT seam.
- **Draw distance & fade tuning (`clean_atmos_common.glsl`, `llappviewer.cpp`, `settings.xml`, `app_settings/graphic/*.xml`):**
  - Raised `RenderFarClip` in `3 - High RT Daily` (`128 -> 256 m`) and `2 - Mid Fast Raster` (`128 -> 192 m`).
  - Changed outdoor distance fade from cubic `x^3` at `0.15` to quadratic `x^2` at `0.25` (retaining enclosing skybox suppression).
  - Disabled experimental `RenderVKSkinningCoR` in `4 - Ultra Photo` so all shipping presets default to standard linear blend skinning.

### Transparency, GI & Crash Fixes
- **MBOIT zoom-collision tile dropouts (`llcleanalphamboitvk.cpp`, `llcleanrenderervk.cpp`, `clean_draw.frag`):**
  - Removed `bsMbRiggedCutoffKeep()` and half-res moments early-Z depth passes (`mMomDepth` / `mMomAvDepth`) so rigged moments use exact `#731`-tolerant `mbDepthKeep()` and rigged shade uses full-res `mAvDepth` without 16x16 tile dropouts on near-plane alpha collision.
- **Alpha-blend local-light shadow & GI sky-leak fixes (`clean_vis_queue.glsl`, `clean_deferred_light.comp`, `clean_hit_wave.glsl`, `clean_bs_volume.frag`, `clean_rt_light_ray.glsl`, `clean_surface_light.glsl`, `settings.xml`):**
  - Included `RT_MASK_BLEND` casters via `VQ_EF_FRONT` on front-layer local-light shadow rays, packed per-channel RGB local visibility ratios, fixed back-facing/missing defaults, lowered `RenderVKBlendSplitFrontAlpha` to `0.1`, removed the far-field `0.5 * L` open-sky occlusion ramp on indoor blockers, and defaulted missing `uRtFwd` GI occlusion records to `0.0`.
- **Inventory, shutdown, and instance-marker stability (`llinventorymodelbackgroundfetch.cpp`, `llfocusmgr.cpp`, `llviewerwindow.cpp`, `llappviewer.cpp`):**
  - Null-guarded `LLInventoryModelBackgroundFetch::recoverModelReads()` when parent/child entries are absent from `mCategoryMap` / `mItemMap`.
  - Cleared `mDefaultKeyboardFocus` / `mLastKeyboardFocus` during teardown and destroyed `LLChannelManager` before `mRootView` / `LLUI` shutdown to prevent `std::terminate` on exit.
  - Deferred `exec_marker` truncation until `apr_file_lock` succeeds so a second viewer instance cannot truncate the active instance's crash marker to 0 bytes.
  - Added tip card text for `RenderVKDistanceFade` and updated the generated Preferences catalog (`ssnewuiprefscatalog.h`, `design/prefs-impl/catalog.json`).

## v1.7.7 (2026-12-10)

### Enclosing Skybox Lighting & UI Stability
- **Enclosing skybox fade, RT reflection, GI, and probe reach (`clean_cull.comp`, `clean_hit_wave.glsl`, `clean_surface_light.glsl`, `llcleanrenderervk.h/.cpp`, `llcleangivk.cpp`, `floater_preferences_graphics_advanced.xml`):**
  - Detected 3D opaque static instances enclosing the camera (`R_ENCLOSE_DIST`) to suppress sky-color distance fade inside skybox domes and extend RT reflection, GI, and reflection probe reach up to `min(2 * mEncloseReach, 512 m)`.
  - Exposed the `Distance fade` slider under Advanced Graphics > Atmosphere.
- **RmlUi command deferral & shader check (`ssnewuimenu.cpp`, `scripts/check/`):**
  - Deferred RmlUi menu, pin, and palette commands to the next idle tick and added the `bindless-nonuniform` CI source regression check.

## v1.7.6 (2026-12-10)

### Multi-Posture Auto Hover Height
- **Vertex-skinned standing & structural ground-pose auto hover (`llvoavatarself.h/.cpp`, `llviewercontrol.cpp`, `llviewerregion.cpp`, `rlvhandler.cpp`, `slaoengine.cpp`, `llfloaterhoverheight.h/.cpp`, `settings_per_account.xml`, `floater_edit_hover_height.xml`, `floater_quick_prefs.xml`):**
  - Added per-account `AvatarAutoHoverHeight` (`Auto hover (shoes)`), `AvatarAutoHoverResetOnSit` (`Reset when sitting`), `AvatarAutoHoverGroundPoses` (`Auto crouch / crawl`, default on), `AvatarAutoHoverKeepFloating` (`Keep floating poses`, default off), `AvatarAutoHoverBias` (`Auto offset`, `-0.250` to `+0.250 m` slider with `-0.005 m` / `+0.005 m` / `0` buttons), `AvatarAutoHoverStandingZ`, and `AvatarAutoHoverDisableOnManual` (default off) in Hover Height and Quick Preferences.
  - Standing calibration evaluates exact per-vertex skinned Z (`mBindShapeMatrix * mInvBindMatrix * jointWorld`) on opaque foot/shoe faces against Havok's contact surface (`mFootPlane - 0.05 m` / terrain / capsule fallback), rehydrating released foot volumes once and rebuilding `mJointRiggingInfoTab`, then locks `stand_base_z` until attachments or shape height change (`0.000 ms` GPU, `~50 ns/frame` idle).
  - Non-upright ground poses (crouch, crawl, kneel, lay, handstand) compute closed-form minimum Z across structural body ellipsoids (`PELVIS`, `BUTT`, `BELLY`, `CHEST`, `HEAD`, `L/R_LOWER_LEG`, `L/R_LOWER_ARM`, `L/R_HAND`) plus knee/elbow/wrist/hand/skull joints and shoe soles, excluding tails, hair, wings, skirts, and props.
  - Preserved Auto Hover across AO HUD RLV `@adjustheight` and built-in `SLAOEngine::selectSet()` changes (re-calibrating instead of disabling), fixed `LLFloaterHoverHeight::onOpen()` reconnecting `mRegionChangedSlot`, and added `AgentPreferences` capability fallback in `LLViewerRegion::avatarHoverHeightEnabled()` when transient login HTTP 503 exhausts `SimulatorFeatures` retries.

### Exposure & Rendering Fixes
- **Dark-room highlight-aware auto-exposure (`clean_exposure.comp`):**
  - Expanded the existing 64-bin log2 surface histogram from `[-4, +4]` EV to `[-10, +4]` EV (`0.001` to `16.0` linear) and computed the 30th-70th percentile surface midtone (`L_mid`) alongside `L_hi` (80th-94th percentile).
  - Gated `RenderVKHighlightProtection` by `smoothstep(0.06, 0.24, L_mid)` so sunlit outdoor scenes keep full highlight capping while bright neon signs or emissive screens in dark rooms no longer crush room exposure.
  - In dark rooms (`L_mid < 0.16`), blended highlight-poisoned linear mean toward `L_mid` and applied up to `+1.35` stops of bounded dark-room lift above `exp_max` (bypassed on empty black sky/void, physical night, and `RenderVKInteriorExposure`).

## v1.7.5 (2026-12-10)

### Bundled Graphics Preset Suite
- **Six live-switchable hardware and workload presets (`llpresetsmanager.h/.cpp`, `viewer_manifest.py`, `CMakeLists.txt`, `app_settings/graphic/*.xml`):**
  - Added once-per-filename preset seeding (`copyDefaultGraphics()`, tracked in `graphic_presets_seeded.xml` so user edits and deletions persist while new presets reach upgrading users) and deterministic alphabetical ordering in `LLPresetsManager::loadPresetNamesFromDir()` while keeping `Default` pinned per `EDefaultOptions`.
  - Shipped six symmetrical 84-key presets that switch live without restart and leave monitor HDR calibration, VSync, frame generation, VRAM cap, color grading, and rez effects untouched:
    - `1 - Low Max FPS`: integrated GPUs / 4 GB laptops (pure raster, shadows/SSAO/SSR/volumetrics off, `64 m` draw, `1024 px` BC1/BC3 textures, DLSS/FSR Performance).
    - `2 - Mid Fast Raster`: mid-range 6-8 GB GPUs (pure raster, sun + projector shadow maps, medium GTAO, SSR, physical sky, `128 m` draw, adaptive BC7/BC1 compression, DLSS/FSR Balanced).
    - `3 - High RT Daily`: high-end RT GPUs (RT sun + stochastic projector shadows at `0.5x` mask scale / `0.03` softness, ReSTIR temporal GI checkerboard, hybrid RT reflections, DLSS Super Resolution Quality with FSR Quality fallback, low volumetric fog with point-light RT shadows, mirrors, `128 m` draw).
    - `4 - Ultra Photo`: flagship GPUs and snapshots (native DLAA / FSR Native AA, Auto DLSS Ray Reconstruction, `1.0x` RT shadow mask, full-rate temporal + spatial GI, RTAO, raytraced probes, high volumetric fog + volumetric clouds, CoR skinning, full-res MBOIT, `256 m` draw, BC7 HQ).
    - `5 - Crowd Events`: packed clubs and shopping events (pure raster, sun-only opaque-avatar shadows, `96 m` draw, 10 full avatars, low-res particles, compact split-blend volume, DLSS/FSR Balanced).
    - `6 - AFK Low Power`: idle / background (`15 FPS` cap, `48 m` draw, 3 full avatars, `512 px` textures, shadows/reflections/SSAO/water off, DLSS/FSR Ultra Performance).
  - DLSS upscaler presets (`7-11`) fall back automatically to the matching AMD FSR 3.1 mode (`1-5`) on non-DLSS GPUs, and RT lighting switches fall back to raster shadow maps, probes, and GTAO on non-RT GPUs.

### Exposure & Rendering Fixes
- **Highlight-protected auto-exposure (`clean_exposure.comp`, `llcleanrenderervk.cpp`, `settings.xml`, `floater_preferences_graphics_advanced.xml`, `ssnewuiprefscatalog.h`):**
  - Added `RenderVKHighlightProtection` (default on) using a 64-bin log2 surface luminance histogram over the existing 1024 exposure taps; meters the geometric mean of the 80th-94th percentile non-sky surface band (`target = 0.95` linear) so bright signs, sunlit walls, and dark-background neon do not blow out scene exposure.
- **Visibility-buffer foliage flicker fix (`llcleanrenderervk.cpp`):**
  - Gated `mVisPipe[4]` in `g_pre_static` on `mBlendGbufNow && !occl2Now` and moved `mVisPipe[4]` (`mCmd[BUCKET_ALPHA]` stream 5 and `mAlphaPost[0]` stream 6) into `g_prepass_p2` after `recordOcclusion2Test` finishes compacting both static alpha command buffers in place, eliminating stale-index white flashes and mis-sampled textures on near-opaque alpha foliage under VisBuf + Occl2.
- **Off-axis `F_FOLLOW_VELOCITY` particle alignment (`clean_particle.vert`):**
  - Projected particle velocity orthogonal to the per-particle view ray `normalize(p.pos_age.xyz - pc.u_cam_time.xyz)` on perspective views instead of screen-center `cam_fwd`, fixing diagonally elongated particle fans at steep or off-axis angles.

### Crowded-Scene Transparency Performance
- **Worn-attachment static alpha split & early `g_av_alpha_depth` (`clean_alpha_sort.comp`, `clean_alpha_sort_large.comp`, `clean_occl2.comp`, `clean_mb_mom_depth.frag`, `clean_draw.frag`, `llcleanalphamboitvk.h/.cpp`, `llcleanrenderervk.h/.cpp`):**
  - Added dedicated worn-attachment rigid alpha indirect buffers (`mAlphaAvCmd`, slots `19`/`20`, `NUM_COUNTERS = 21`) preserving `gl_DrawID` and filtering water/HUD/invisible draws from `drawMayReflect()`.
  - Fixed `avDepthEarlyWant` evaluation timing so `g_av_alpha_depth` overlaps async deferred lighting and builds half-res `mMomAvDepth` (`min(2x2)` without `#731` push-back) for hardware Early-Z on `P_MOMENTS_RIG` before MBOIT moments; gated `bsDepthKeep()` discard in `clean_draw.frag` to `CLEAN_BS_PICK`.
  - Verified on RTX-class GPU (`25` avatars, `74-241` lights, `Daily` preset): frame GPU total dropped from `31.6-36.1 ms` to `24.7 ms`, `g_av_alpha_depth` dropped from `1.32 ms` to `0.80-0.87 ms` running ahead of `g_p2_mb_moments`, and `g_p2_post_static_av` dropped to `0.000 ms`.

## v1.7.4 (2026-12-10)

### Bug Fixes
- **Moving-hair GI ambient jump (`clean_bs_volume.frag`):**
  - Replaced the GI-cache-miss fallback (`Eu * occSky` / `Ed * occSky`, which fell back to desaturated `atmosAmbientTerm` and applied upward sky visibility to the downward `-Z` hemisphere) with exact GI sky-miss radiance (`cmMissSky` / `skyColor(skyDir) * gi.prm.x`) for `+Z` and `0.2x` ground bounce for `-Z` (zero under ceilings, floored by `RenderVKGIMinAmbient`).
- **Point-light volumetric fog spill behind geometry (`llcleanvolfogvk.cpp`, `settings.xml`):**
  - Removed the `RenderVKVolumetricFogQuality == 0` kill-switch on `mPointShadows` so world point lights join the existing 1-pick ray-traced shadow reservoir at all volumetric fog quality tiers (`c_vol_light_rt = 0.195 ms` median at `128x72x48`).

### MBOIT Transparency Performance
- **Hardware bilinear + `textureGather` for half-res moments and cutoff (`llcleanalphamboitvk.h/.cpp`, `llcleanrenderervk.cpp`, `clean_mboit.glsl`, `clean_draw.frag`, `clean_mb_cutoff.frag`, `clean_mb_mom_depth.frag`):**
  - Switched MBOIT bindings `0`, `1`, `6`, `8` (`uMbMomA`, `uMbMomB`, `uMbNear`, `uMbHalfCut`) to `COMBINED_IMAGE_SAMPLER` with runtime `VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT` probing (`mb.sizes.z == 2`), replacing `12 texelFetch + 4 branches` with `3` hardware texture ops in half-res `mbMomentsHalfNeedSolve()` and `clean_mb_cutoff.frag`.
  - Replaced 4 full-res `uBlendSceneDepth` `texelFetch`es with 1 `textureGather` in half-res `mbDepthKeep()` and `clean_mb_mom_depth.frag`.
- **4-moment pipeline specialization (`clean_mboit.glsl`, `clean_draw.frag`, `clean_mb_cutoff*.frag`, `clean_mb_resolve.frag`, `llcleanalphamboitvk.cpp`, `llcleanblendsplitvk.h/.cpp`, `llcleanrenderervk.cpp`):**
  - Added `kSpecMbMode` (`constant_id = 24`) to MBOIT and split-MBOIT pipelines so mode-1 pipelines dead-strip the unused 6-moment cubic Hankel solver (`mbFraction6`/`mbFactor6`/`mbEval6`).
- **Rigged hair early cutoff, hoisted `g_mb_T`, and VS collapse (`clean_draw_view.glsl`, `clean_vs_inst.glsl`, `clean_vs_inst.comp`, `clean_draw.vert`, `clean_draw_rigged.vert`, `clean_draw.frag`, `llcleanrenderervk.cpp`):**
  - Added `MB_EXACT_DEPTH_PUSH` (`0x00800000`) when rigged MBOIT shade runs over `mAvDepth`: skips redundant `mbDepthKeep()` and rejects buried back hair layers against `uMbHalfCut` before `decodeSurface()`.
  - Hoisted `g_mb_T` before secondary material fetches in `decodeSurface()` so non-glowing layers with `alpha * T < 0.02` skip normal, bump, ORM, specular maps, and `surfaceSpecAA` while preserving albedo, alpha, and `revealage`; reused `g_mb_vz` + screen UV in `bsVolumeLight()` and gated `atmosLinearToSrgb` on `glow_amt > 0.0`.
  - Added `VSI_BLEND_INVISIBLE` and `VSI_BLEND_OPAQUE_ALWAYS` VS collapse (guarded against `CLEAN_VS_PICK` and Highlight Transparent) and stripped dead `encloses-camera` AABB reads from `CLEAN_VS_MB_WORLD`.

## v1.7.3 (2026-12-10)

### Rendering & RT Performance
- **64-bit Visibility Buffer + Compute Material Shading (`clean_visbuf.frag`, `clean_vis_shade.comp`, `clean_draw.vert`, `clean_draw_rigged.vert`, `clean_occl2.comp`, `regen_world_spv.py`, `llcleanrenderervk.h/.cpp`, `settings.xml`):**
  - Added `RenderVKVisBuf` (live A/B, default on) for deferred mono frames: pass 1a writes `{stream|front|idx, primId}` into `R32G32_UINT` `mVisBuf` in a single pass per static and rigged bucket (eliminating `f8=5/6` static double-draw and rigged prepass normal-map overdraw).
  - Populated `mOccl2Cand[firstInstance]` in `clean_occl2.comp` `SPLIT` phase 2 so two-phase occlusion P1 and P2 draws resolve through stream `0`.
  - Replaced `g_gbuf_static`, `g_gbuf_rigged`, `c_static_motion`, and `g_term_tri` with slim `g_gbuf_terrain` plus 8x8 compute `c_vis_shade` using exact analytic perspective-correct barycentrics and UV gradients (`textureGrad`), shared-memory silhouette-safe 2x2 SpecAA, fused motion vectors reusing normal-map `tn` for `receiverPreviousShadingNormal`, `mNoTemporal`, and fused Hanika `mTermTri`.
  - Optimized `clean_vis_shade.comp` to skip `prev_vs_inst` / `prevM` loads on static non-movers (`VSI_DYNAMIC == 0`), defer `prevM3`/`prevCof` into `if (attached && needPrevNrm)`, and skip tangent decode/inversion when a material has no normal or bump map.
  - Measured on RTX-class GPU (1080p-class DLSS RR + 2x FG, 24k-27.7k instances, 7-8 avatars): G-buffer + TermTri + motion dropped from `1.99 ms` to `0.35 ms` (`5.7x` faster, `c_vis_shade = 0.29 ms`), `pass1` dropped from `11.51 ms` to `8.96 ms` (`-2.55 ms`), `q_async_busy` dropped from `11.09 ms` to `9.79 ms` (`-1.30 ms`), total GPU dropped from `20.60 ms` to `18.53 ms` (`-2.07 ms`), and wall frame time dropped from `24.25 ms` (`41.2` / `82.5` FPS) to `20.93 ms` (`47.8` / `95.6` FPS, `+15.9%`).
- **DLSS Ray Reconstruction denoiser/ray-budget trim and frame-cadence `#632` avatar skinning (`llcleangivk.cpp`, `llcleanprojstochvk.cpp`, `llvoavatar.cpp`, `settings.xml`):**
  - Clamped internal GI spatial a-trous passes to `1` (`mGiAtrous = 1`) under active DLSS Ray Reconstruction (`dlssRrFrame()`) and elevated upscaled desktop DLSS RR GI tracing to 2x checkerboard (`everyLog >= 1`, keeping native DLAA `Photo Ultra` full-rate).
  - Capped local RT shadow samples at `mPdnK <= 2` and disabled adaptive pass splitting (`mPdnAdapt = 0`) on upscaled DLSS RR radiance frames; enabled `RenderVKDenoiseCombined = 1` by default and lowered `RenderVKRTReflectionsRayBudget` from `0.25` to `0.15`.
  - Aligned hero avatar animation thresholds (`RenderVKAvatarAnimScreenMinM = 4.5`, `RenderVKAvatarAnimFullPx = 380.0`, `NearM = 16.0`, `FarM = 36.0`), added a UUID-phase-staggered frame-cadence floor (`2/3/4` frames) in `LLVOAvatar::vkRateSkipAnim()` so mid-range and far avatars continue entering the `#632` pelvis-local skin cache and RT BLAS `held_skip` at 30-50 FPS, and guarded first-eval (`mVKAnimBucket == -1`) and active `mAppearanceAnimating` frames from being skipped.
- **Optional UV-space Hashed Alpha for Avatar Hair (`clean_vs_inst.glsl`, `clean_vs_inst.comp`, `clean_blend_depth_rule.glsl`, `clean_draw.vert`, `clean_draw_rigged.vert`, `clean_visbuf.frag`, `clean_prepass_motion.frag`, `clean_prepass_normal.frag`, `clean_draw.frag`, `llcleanrenderervk.cpp`, `settings.xml`):**
  - Added `RenderVKAvatarHashedAlpha` (live A/B, default off) and `VSI_AV_STOCHASTIC` (`0x10000000`) to route non-glass, non-glow, non-glare avatar alpha-blend meshes through Wyman & McGuire 2017 scale-adaptive UV-space hashed alpha in the visibility buffer / G-buffer on TAA/DLSS frames.

### Packaging & Release CI
- **Windows NSIS Installer (`scripts/make_installer.ps1`, `scripts/winbuild.ps1`, `scripts/wincross/make_installer.sh`, `indra/newview/installers/windows/mochi_installer.nsi`, `.github/workflows/release.yml`):**
  - Added per-user NSIS 3 installer packaging (`Mochi_<ver>_win64_Setup.exe`, no admin prompt, installs to `%LOCALAPPDATA%\Programs\Mochi`, Start Menu + optional Desktop shortcut + optional `secondlife://` handler, tracked uninstaller preserving `%APPDATA%\MochiViewer` unless selected).
  - Updated `release.yml` to build and publish both `*_win64_Setup.exe` and portable `*_win64.zip` alongside `*_linux_x86_64.tar.xz` and `SHA256SUMS.txt`.
- **Linux CI reliability (`.github/workflows/release.yml`, `.github/workflows/ci.yml`):**
  - Freed unused runner SDKs on `ubuntu-24.04`, enabled `DEBUG_LEVEL=1` (`-g1`, ~4x smaller objects/debug info), added `ccache` caching, and capped `CMAKE_BUILD_PARALLEL_LEVEL=3` to prevent runner RAM/disk exhaustion during full Linux release builds.
  - Added `avatar-alpha-depth`, `blend-glow-layers`, and `spec-aa` to CI source regression checks.

## v1.7.2 (2026-12-09)

### Performance Optimizations
- **GPU critical-path overlap, descriptor-set COW resize fix, and shader fast paths (`vk_common.h`, `vk_device.cpp`, `llcleanrenderervk.h/.cpp`, `llcleanrigsizing.h`, `llcleanprojstochvk.cpp`, `clean_preskin.comp`, `clean_deferred_light.comp`, `clean_draw.vert`, `clean_draw.frag`, `settings.xml`):**
  - Raised descriptor-set COW tracking capacity from `64` to `128` bindings (`kVkCowMaxBindings = 128`, with compile-time `static_assert(kDb0Slots <= kVkCowMaxBindings)`) and bumped `kCowSpares` from `3` to `6`. Draw set 0 has 75 bindings, which previously overflowed `CowMask::el[64]` on frame 0 and forced `vkDeviceWaitIdle` on every rigged buffer resize (`0` `vk_prestep_rig` stalls in live 10k-frame plaza testing).
  - Increased calm rigged-buffer growth headroom (`+target / 4` in `dynCapacityFor` / `cacheCapacityFor`, `+work_count / 2` min `1024` in `mWorkCap`) to cut resize churn in crowded scenes.
  - Decoupled early `g_av_alpha_depth` and early MBOIT moments/cutoff overlap from `mDeferTail.pending` so Raster Fast (`!mGiNow`) overlaps them with async `q_defer_light`, and moved `recordLateParticles()`, `recordVolFogCompute(cmd, false)`, `recordSkyPrefixEyes(cmd)`, and (when `!mGiNow || mDeferTail.giLag`) `giFwdCopy(cmd)` + `g_bs_volume` inline onto the graphics queue inside the `q_defer_light` wait window.
  - Hoisted LVC reach-map maintenance (`c_lvc`) from `recordProjStoch` (`q_defer_light_a`) into `recordLightPrep` (`q_light_prep`, async-guarded behind `q_rt_build`).
  - Wired `mAvPreBlendPipe[0..1]` into `depthVsSlots()` (`kDepthVsSlots = 69`) with `+depthMaskNoRzVS` and reordered `g_pre_rigged` to draw double-sided opaque (bucket 8) before alpha-mask (buckets 4, 9) for Early-Z rejection.
  - Added `shared vec4 s_prev_pal[MAX_JOINTS * 3]` staging on `u_prev == 1` motion frames in `clean_preskin.comp` and lowered `RenderVKPreskinSharedPalette` default from `256` to `128`.
  - Slimmed `pdnVisRecv()` in `clean_deferred_light.comp` to skip `uG0`, `uG3`, and duplicate `uDepthG` fetches in `SH_STAGE_VIS` / `SH_STAGE_SUNVIS`.
  - Hoisted `inst.flags` / `inst.aux` early-collapse checks above `QV_LOAD_HEADER` and 48 B matrix loads in `clean_draw.vert`.
  - Hoisted register-only water/HUD/invisiprim/backface discards above `mbDepthKeep()`, short-circuited stage D `bsKeyMatch` front-layer hits before normal/ORM/specular/emissive fetches + TBN + `surfaceSpecAA`, cached `bsGridCoord` between `bsVolumeLight` and `bsTailApply`, and replaced `1.0 - pow(1.0 - a, k)` with `a` under `CLEAN_BLEND_SPLIT` in `clean_draw.frag`.
  - Live-tested on RTX-class GPU (crowded plaza, 10k+ frames): `0` `vk_prestep_rig` resize stalls (COW pools active with 6 spares), Raster Fast frame average improved from `17.42 ms` (~57 FPS) to `14.92 ms` (~67 FPS), and Daily RT held `~20.2 ms` (~50 FPS).
- **Linux GCC 13 compatibility (`llcleanacoustics.cpp`, `fsyspath.h`):**
  - Replaced `std::sort` on the 4-element `sf[kSrcFar]` array in `LLCleanAcoustics::fillRequest` with an insertion sort to eliminate GCC 13's `-Werror=array-bounds` false positive in libstdc++ `std::__final_insertion_sort`, and renamed constructor parameters in `fsyspath.h` to clear `-Wshadow` warnings.
- **Avatar RT BLAS, refit cadence, and VRAM relief (`llcleanrtvk.h`, `llcleanrtvk.cpp`, `llcleanrenderervk.cpp`, `clean_rt_instances.comp`, `settings.xml`):**
  - Eliminated false texture OOM drops and 30 s upload blackouts when `TexCompactScope` returns null due to no fuller VMA pool block (marks the source block `noroom` and clears the ticket without calling `texOomNote`). Raised the approaching-budget compaction trigger from `texCalm` to `grow` with a 64 MB reclaimable floor.
  - Reduced rigged BLAS arena fragmentation and peak scratch memory: 32 MB rig pool chunks (`> 16 MB` dedicated), `kRigRebuildFrames` raised `90 -> 300`, `mRigPos` over-allocation tightened (`+25%` / `2x` shrink), and rigged refit batches `> 32 MB` split into two scratch-reusing waves (~45-50 MB peak scratch reduction).
  - Decoupled RT refit hero protection from broad raster `mRigProtect` into a compact `mRtHero` set (own avatar plus up to 3 closest avatars within 4 m or >= 500 px), tightened refit cadence defaults (`RenderVKRigRefitFarMeters` `24 -> 12 m`, `RenderVKRigRefitFullPx` `200 -> 360 px`), and weighted `poseMotion` rotational levers by SL skeleton joint class (eyes/face `0.1x`, Bento ears `0.3x`, fingers `0.15x`) so eye blinks and finger twitches do not break pose-skip.
- **GPU ray budget, GI micro-light filtering, and DLSS RR guards (`clean_deferred_light.comp`, `llcleanrenderervk.cpp`, `llcleandlssrrvk.cpp`, `settings.xml`):**
  - Filtered non-projector lights `< 0.25 m` radius from GI change tracking and raised the GI move floor to `2 cm` (DI `mRsMoved` unchanged at `1 mm`), cutting steady-state `GI changed lights` from `1.7-5.8` to `0.0 moved/frame`.
  - Deduplicated identical NEE light picks in `vqBudgetOut`, added a conservative `< 0.001` / `< 1.5%` secondary reflection shadow ray gate in `vqHitRequests`, defaulted `RenderVKRTReflectionsExactLights` to `false` (enabling ReGIR on crowded light sets), and defaulted `RenderVKRTReflectionsHitShadowRays` to `2` (mirrors keep `4`), cutting RT reflection vis-queue requests from `55k-78k` to `~36k/frame`.
  - Gated adaptive projector `pickMix` on temporal disagreement (`abs(now - prior) > 0.12`), honored `PDN_AD_ONE_PASS` (`4` rays) and `PDN_AD_TWO_PASS_FLAG` (`6` rays) under single-pass `Adaptive = 1`, and lowered default `RenderVKProjStochasticAdaptiveSamples` `12 -> 8`.
  - Dropped `VK_IMAGE_USAGE_TRANSFER_SRC_BIT` on DLSS RR guide/overlay/responsivity targets to keep hardware compression enabled, added `< 768 MB` / `< 1024 MB` VRAM-headroom step-downs for Auto RR and dense RR reflections, and added `vk_dlssEval`, `vk_gbufPass`, and `vk_deferPass` hitch scopes.
  - Verified on RTX-class GPU (1080p-class, 19-20 avatars, 117 lights, 64 RT projectors): RT + DLSS RR Quality rose from `23-33 FPS` (256 hitches) to `43.0-53.5 FPS` (`22.8-23.2 ms` GPU, `c_blas_refit = 1.12 ms`, 0 `vk_recordWorld` stalls, 0 texture OOM drops).
- **Slim `g_term_tri` vertex shaders (`clean_draw.vert`, `clean_draw_rigged.vert`, `regen_world_spv.py`, `llcleanrenderervk.cpp`):** Added dedicated `-DCLEAN_VS_TERM_TRI` static (`kWorldVertTermTriSpv`, -40% SPIR-V) and rigged (`kWorldRiggedVertTermTriSpv`, -43% SPIR-V) vertex shader pipelines that drop unused UVs, tangents, material IDs, and previous-frame motion attributes without altering G-buffer VGPR/occupancy or VRS.
- **Dual-slot MBOIT async overlap (`llcleanalphamboitvk.h`, `llcleanalphamboitvk.cpp`, `llcleanrenderervk.cpp`):** Split per-side MBOIT moments/cutoff targets into two slots (`mSide[0..1]`, with `SoftAllocScope` single-slot fallback on OOM) so both pre-water and post-water MBOIT moments and active-tile cutoff overlap inside the `g_gi_fork` async deferred lighting wait even when water is in view.
- **GPU compute and fragment shader optimizations:**
  - `clean_rt_common.glsl`: Removed `coherent` from the host-coherent `RtGuard` SSBO (atomics remain coherent) so `rtdGate()` and `rtGuardTexCount()` stay L1-cached and hoistable across RT ray/walk/candidate loops.
  - `clean_dn_common.glsl`, `clean_dn_atrous.comp`: Added `dnTapSurf()` to cut dead 16 B/tap `uDnGeom` loads on neighbor taps, hoisted sky early-out before 8+ global loads, deferred `dnAges()` behind weight cutoffs, gated `dnSrc` fetches on geometric weight thresholds, and hoisted duplicate `uDnMot.w` reads.
  - `clean_dn_temporal.comp`: Eliminated duplicate `dnGeom()` calls in `dnFetchHistory` (up to 28 fewer `imageLoad`s/px) and reused the 10x10 shared tile `s_dnTileNZ` in `dnSunTemporal` (24 fewer `imageLoad`s/px) and at the centre pixel with early sky exit.
  - `clean_draw.frag`: Added fast paths for untinted legacy albedo (`tint == 1`) and zero/unit specular (`spec_in == 0 / 1`) to skip 12-18 SFU `pow()` ops/fragment, gated `textureQueryLod` on the mask bucket under `CLEAN_EARLY_Z`, and computed `normalize(v_world_normal)` once.
  - `clean_preskin.comp`, `clean_cluster_preskin.comp`: Guarded zero-weight joint fetches on current and previous poses, hoisted workgroup-uniform `bind_shape`, `bs_n`, and `QvHeader` into `shared`, replaced per-lane shared bounds atomics with `subgroupMin`/`subgroupMax` + `subgroupElect()`, and skipped unused world normal/tangent packing when `to_local && u_prev <= 1`.
  - `clean_deferred_light.comp`: Removed the duplicate 32 B `giResPick()` reload in `GI_STAGE_REUSE` (reuses `yr`), read `uDnSurf` in `giViewZ`/`giGrad` when `dncGi()` is active, deduplicated `giCacheRead()` in `giReuseFinish`, and replaced 3x `pow(cn, 8.0)` with multiply chains (`kWorldDeferAuxBaseSpv` down to 151k words).
- **Main-thread CPU crowd and Vulkan submission:**
  - `llvoavatar.cpp`, `lldrawable.h`, `lldrawable.cpp`: Skipped per-frame `updateMoveDampedAsync` / `mMovedList` churn on settled rigged-only attachments without CPU world-matrix consumers, and skipped `LLFace::updateCenterAgent()` loops on worn attachments in `moveUpdatePipeline()`.
  - `llcleanrenderervk.h`, `llcleanrenderervk.cpp`: Maintained incremental `mRiggedInstIds` / `mRiggedInstPos` in `updateInstDynAuxCounts()`, replacing the 65k-131k full `Instance` table scan in `buildRiggedFrame()`.
  - `llcleanrtvk.h`, `llcleanrtvk.cpp`: Keyed `updateSets()` on monotonic `GpuBuffer::serial` and `mTlasSerial` (keeping `guardPrepare(s)` unconditional) to avoid 46 redundant descriptor writes per frame; gated ClusterLOD `mRigClHead`/`mClCov` scans on `clsw_n > 0`; folded `mAvRtBand` accounting and `RigBuild::as` into the single group pass; skipped redundant `texOpaqueUpdate()` host copies.
  - `llcleanskinstore.cpp`, `llhudnametag.h`, `llhudnametag.cpp`, `llcleananimstore.h`, `llcleananimstore.cpp`: Lock-free atomic fast path in `headSet()` with empty-slot skip and relaxed resolved skin revalidation; dirty-cached `LLHUDNameTag::updateSize()` eliminating double per-frame layout passes; 7-word `want_active` bitmask and duplicate-joint fast path in `LLCleanAnimStore::buildFrame()`.

## v1.7.1 (2026-12-09)

### UI, Theme & Usability Fixes
- **Mochi Dark & Mochi Light themes (`UIKitTheme`):** Added `Mochi Dark` (`UIKitTheme = 2`, default) and `Mochi Light` (`UIKitTheme = 3`) themes across all RmlUi windows and exposed a live Interface theme selector in `Preferences > Interface > Skins`.
- **Camera controls floater (`floater_camera.xml`, `panel_camera_item.xml`, `llfloatercamera.cpp`):** Rebuilt the collapsed camera bar layout (`422x104`), replaced the three duplicate solid-white preset icons with authored `cam-front.svg`, `cam-side.svg`, and `cam-back.svg` stroke icons, fixed `LLPanelCameraItem` bottom-up icon positioning, cleared the `[X]` close button overlap, and widened the `0 deg` / `90 deg` roll buttons.
- **Minimap avatar markers (`llworldmapview.cpp`, `llnetmap.cpp`):** Added dark contrasting outlines behind radar dots, above/below markers, and the self arrow so clustered avatars remain distinct on green terrain.
- **People list sorting (`ssnewuipeople.cpp`, `ssnewuipeoplelist.h`):** Sorted Friends into explicit `Online` and `Offline` sections with counts while preserving alphabetical ordering within each group.
- **Profile panel & texture preview (`ssnewuiprofile.cpp`, `ssnewuiprofiledocs.h`, `ssnewuiimagepreview.cpp`):** Replaced the circular 88dp `BOOST_ICON` profile thumbnail with a rounded-square 512dp `BOOST_PREVIEW` photo, added click-to-zoom full texture preview for profile, first-life, and pick images, stopped username truncation at scaled UI densities, and expanded the `About you` (`240dp`) and `First life` (`200dp`) bio editors.
- **Chat panel & hover-card image quality (`ssnewuiavatar.cpp`, `ssnewuichatcards.cpp`, `ssnewuiwindowdocs.h`):** Switched avatar hover cards, person cards, and inline chat/place image previews from 32x32-downscaled `BOOST_ICON` to `BOOST_PREVIEW` (`512x512` demand with resident-icon loading fallback), made `#avatarHoverCard` opaque (`$solidRaised`), and tightened New UI Chat outer padding, rail gutter, line-height, group headers, compose bar, and Contacts row density.
- **Avatar nametag visibility (`llhudnametag.cpp`, `llvoavatar.cpp`, `llvoavatar.h`):** Removed the permanent `mLOD >= 3` visibility death latch, fixed the `mPositionOffset` off-screen frustum latch and invalid behind-camera screen-projection clamping, kept offset damping active during fast camera movement, fixed delayed display-name fallback before UDP NV pairs arrive, passed `new_name` by reference to `idleUpdateNameTagText` for alpha sync, and guarded against stale zero drawable extents hiding nearby tags.

### CI & Release Automation
- Added `.github/workflows/ci.yml` (source regression checks and Vulkan GLSL SPIR-V compile verification on pushes and PRs) and `.github/workflows/release.yml` (automated Windows x64 and Linux x86_64 tagged builds with SHA256SUMS published to GitHub Releases).

## v1.7.0-mochi.1 (2026-12-09)

Initial Mochi Viewer Vulkan release (derived under LGPL 2.1). Scope: 150+ files changed across the Vulkan C++ backend, GLSL compute/raster shaders, native Windows x64 build pipeline, and Mochi/ReiWorks branding.

All GPU and CPU numbers below were measured on an RTX-class GPU at 1080p-class output (DLSS Quality internal render resolution) in crowded Second Life plazas (49-68 avatars, 61k+ instances, 135+ lights).

### Measured Performance Impact Summary

| Area | Primary Changes | Measured Delta |
| :--- | :--- | :--- |
| **Split Transparency Volume** (Wave 14) | `clean_bs_volume.frag`, `llcleanblendsplitvk.cpp` reduced per-cell probe/lighting work | `g_bs_volume`: `1.92 -> 0.33 ms` (`-1.59 ms`, `5.8x` faster) |
| **GI Ray Walk & Cache** (Wave 15) | `clean_vis_walk.glsl`, `clean_gi_common.glsl`, `llcleangivk.cpp` 524k radiance cache + trimmed walk | `c_gi_walk`: `1.83 -> 0.77 ms` (`-1.06 ms`, `2.4x` faster); `c_gi_trace`: `1.71 -> 1.40 ms`; GI cache `table full` drops: `7,382 -> 0`; `q_gi_lag`: `4.23 -> 3.50 ms` |
| **RT Build & Main-Thread CPU** (Waves 9-15) | Probe recapture throttling, texture residency lap time-slicing, incremental material/UV SSBO streaming, self-heal `memcmp` gate, ClusterLOD off | `q_rt_build`: `5.28 -> 1.57 ms`; CPU frame time: `22.9-28.9 -> 15.2-16.8 ms` |
| **Async Overlap & MBOIT** (Wave 16) | `g_av_alpha_depth` overlapped into async lighting wait (`mAvPreBlendPipe`), half-res MBOIT early-Z depth prepass (`clean_mb_mom_depth.frag`, 0.9 MB) + single-layer cutoff fast path | `before_g_defer_base` stall: `3.75 -> 3.06 ms` (`-0.69 ms`); `q_defer_light_a`: `2.87 -> 2.40 ms` (`-0.47 ms`); `g_p2_mb_cutoff_post`: `0.058 -> 0.030 ms` (`2x` faster) |
| **GPU Pre-Skinning & Rigged Raster** (Wave 17) | `clean_preskin.comp` `local_size_x` `64 -> 256`, subgroup box reduction, zero-weight bone skip, single octahedral encode; `clean_draw_rigged.vert` `f8=4` collapse, held-cache prev-pos skip, slim MBOIT/motion/normal variants (`-DCLEAN_NO_WEATHER`) | `c_preskin`: `2.19 -> 1.61 ms` (`-0.59 ms` raw, `-36%` per avatar at 68 vs 59 avatars); `g_pre_rigged`: `-20%` per avatar; `g_gbuf_rigged`: `1.52 -> 1.28 ms` (`-27%` per avatar); `compute` phase: `3.22 -> 2.49-2.82 ms` |
| **Raster-Only & Submit Overhead** (Wave 4) | Removed phantom motion-vector redraws when TAA/upscaler/RT are off, fixed async deferred lighting gate (`p1aEarly`), merged RmlUi semaphore into main `vkQueueSubmit2`, empty-skip gates for particle compute/bitonic sort and empty avatar alpha depth | `1.5-3.5 ms` GPU saved on raster-only configs; `1.0-3.0 ms` async lighting bubble recovered; 1 fewer standalone Windows WDDM `vkQueueSubmit2` per frame |

### Major Engineering Changes

#### 1. Vulkan GPU Pipeline & Shader Optimizations (Waves 1-17)
- **Pre-skinning & rigged geometry:**
  - `clean_preskin.comp`: raised `local_size_x` from `64` to `256`, added subgroup AABB reduction, skipped zero-weight bone fetches, removed duplicate octahedral normal encoding, and added zero-copy history normal/tangent passthrough.
  - `clean_draw_rigged.vert` & `llcleanrenderervk.cpp`: added `f8=4` (`VSI_BLEND_OPAQUE_SKIP`) vertex-stage collapse for rigged alpha lists in `g_pre_rigged`, `g_gbuf_rigged`, and `g_term_tri`; skipped `prev_skinned[]` loads/unpacks on held skin-cache avatars; stripped dead normal/tangent math from `kWorldRiggedVertMotionSpv`.
  - `llcleanalphamboitvk.cpp` & `llcleanblendsplitvk.cpp`: switched rigged MBOIT moments to slim `kWorldRiggedVertMbMomentsSpv` and rigged MBOIT/split shade to `kWorldRiggedVertNormalSpv` with `-DCLEAN_NO_WEATHER` (eliminates per-vertex `cel_skin_meta` and bind-pose weather loads).
- **MBOIT transparency & async compute overlap:**
  - Added half-resolution conservative depth prepass (`clean_mb_mom_depth.frag`) with hardware `early_fragment_tests` and reversed-Z depth test on `P_MOMENTS` / `P_MOMENTS_RIG`, plus single-layer fast paths in `clean_mb_cutoff.frag` and `clean_mb_cutoff_half.frag`.
  - Added depth-only `mAvPreBlendPipe[2]` so `mDepth -> mAvDepth` copies before `DEPTH_READ_ONLY` and `g_av_alpha_depth` overlaps with async deferred lighting inside `g_gi_fork`.
- **Deferred lighting, denoiser, GI, ReGIR, and volumetric fog:**
  - Register-pressure and occupancy reductions across `clean_deferred_light.comp`, `clean_dn_atrous.comp`, `clean_dn_temporal.comp`, `clean_vol_light.comp` (single unified ray-query loop and single `localLightsInscatter` call site), `clean_regir_build.comp`, `clean_alpha_sort.comp`, `clean_alpha_sort_large.comp`, `clean_ao.comp`, `clean_weather_accum.comp`, and `clean_weather_shelter.comp`.
  - Expanded GI world radiance cache capacity (`llcleangivk.cpp`) to eliminate cache table overflow in dense plazas.
- **Hostile-UGC protections:**
  - `llmeshrepository.cpp` & `llcleanmeshasset.cpp`: `RenderVKProtectBadMeshLODs` plus async `meshopt` locked-border index-only LOD synthesis for high-poly static meshes with zeroed-out `LOD 1`/`LOD 2` cliffs.
  - `clean_cull.comp` & `llcleanrtvk.cpp`: GPU projected-pixel culling for sub-pixel clutter and non-self micro-accessories, plus RT TLAS exclusion for tiny distant attachments while preserving own avatar and close-up views.
- **CPU frame-pacing & VRAM management:**
  - Incremental dirty-run streaming for material and material-UV SSBOs (`mPrevUploadedMaterials`, `mPrevMatUV`).
  - `LLCleanInstanceStore::copyDirtyVK`: `memcmp` gate on rolling self-heal slices so unchanged rows skip PCIe staging and prev-instance copies.
  - Throttled reflection probe recapture cadence, time-sliced texture residency laps (`llvktextureprepservice.cpp`), and tuned VRAM budget ladder thresholds (`llvrambudgetvk.cpp`).

#### 2. Bug Fixes (Teleport, Rendering, Stability)
- **Teleport parcel EEP race (`llenvironment.cpp`):** `LLEnvironment::onParcelChange()` now defers onto `LLViewerRegion::setCapabilitiesReceivedCallback` when capabilities have not arrived yet (matching `onRegionChange()`), and both callbacks verify `gAgent.getRegion() == regionp`. Prevents parcel environment settings from being silently dropped on region teleport (which left destination snow/fog lit by the wrong region sky).
- **Teleport glTF PBR material fetch failures (`llgltfmateriallist.cpp`, `llgltfmateriallist.h`, `llfetchedgltfmaterial.h`):** Transient `AT_MATERIAL` fetch failures during teleport handoffs now execute up to 2 bounded retries (2 s, 6 s) gated on `capabilitiesReceived()` and live object references while keeping `mFetching` and completion callbacks active, instead of permanently caching an opaque single-sided default material until relog.
- **Fresh material/UV SSBO rebuild reset (`llcleanrenderervk.cpp`):** `buildBuffers()` clears `mPrevUploadedMaterials` and `mPrevMatUV` and sets `mMatUVDirty = true` on non-copy fresh buffer allocations so incremental streaming cannot skip rows in a new device-local buffer.
- **Particle fog additive sprite exclusion (`llcleanpartfogvk.cpp`):** Excluded `VK_BLEND_FACTOR_ONE` additive emissive sprites from volumetric particle-fog brick conversion.
- **Static ClusterLOD stability & defaults (`clean_cluster_draw.task`, `settings.xml`):** Fixed static ClusterLOD alpha routing and kept `RenderVKClusterLOD` / `RenderVKClusterStatic` disabled by default after benchmarking showed `+3.0-5.4 ms` GPU, `+2.0 GB` VRAM, and static BLAS `VK_ERROR_DEVICE_LOST` faults under dense SL avatar crowds.

#### 3. Native Windows Build & Branding
- Added `scripts/winbuild.ps1` and the `windows-native` preset in `indra/CMakePresets.json` (`clang-cl` + `lld-link` + Ninja + Vulkan SDK, no WSL2 required).
- Rebranded application metadata, data directories (`%APPDATA%\MochiViewer`, `%LOCALAPPDATA%\MochiViewer`), installer manifests, and vector/raster icon assets to **Mochi Viewer** (**ReiWorks**), preserving upstream LGPL 2.1 copyright and attribution notices.
- Fixed `indra/newview/CMakeLists.txt` `OBJECT_DEPENDS` on `viewerRes.rc` so Ninja recompiles `viewerRes.rc.res` whenever `.ico` files change, and updated the Windows splash resource string in `indra/newview/res/viewerRes.rc`.
