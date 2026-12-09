# Mochi Viewer Changelog

## Unreleased

### Performance Optimizations
- **Avatar RT BLAS, refit cadence, and VRAM relief (`llcleanrtvk.h`, `llcleanrtvk.cpp`, `llcleanrenderervk.cpp`, `clean_rt_instances.comp`, `settings.xml`):**
  - Eliminated false texture OOM drops and 30 s upload blackouts when `TexCompactScope` returns null due to no fuller VMA pool block (marks the source block `noroom` and clears the ticket without calling `texOomNote`). Raised the approaching-budget compaction trigger from `texCalm` to `grow` with a 64 MB reclaimable floor.
  - Reduced rigged BLAS arena fragmentation and peak scratch memory: 32 MB rig pool chunks (`> 16 MB` dedicated), `kRigRebuildFrames` raised `90 -> 300`, `mRigPos` over-allocation tightened (`+25%` / `2x` shrink), and rigged refit batches `> 32 MB` split into two scratch-reusing waves (~45-50 MB peak scratch reduction).
  - Decoupled RT refit hero protection from broad raster `mRigProtect` into a compact `mRtHero` set (own avatar plus up to 3 closest avatars within 4 m or >= 500 px), tightened refit cadence defaults (`RenderVKRigRefitFarMeters` `24 -> 12 m`, `RenderVKRigRefitFullPx` `200 -> 360 px`), and weighted `poseMotion` rotational levers by SL skeleton joint class (eyes/face `0.1x`, Bento ears `0.3x`, fingers `0.15x`) so eye blinks and finger twitches do not break pose-skip.
- **GPU ray budget, GI micro-light filtering, and DLSS RR guards (`clean_deferred_light.comp`, `llcleanrenderervk.cpp`, `llcleandlssrrvk.cpp`, `settings.xml`):**
  - Filtered non-projector lights `< 0.25 m` radius from GI change tracking and raised the GI move floor to `2 cm` (DI `mRsMoved` unchanged at `1 mm`), cutting steady-state `GI changed lights` from `1.7-5.8` to `0.0 moved/frame`.
  - Deduplicated identical NEE light picks in `vqBudgetOut`, added a conservative `< 0.001` / `< 1.5%` secondary reflection shadow ray gate in `vqHitRequests`, defaulted `RenderVKRTReflectionsExactLights` to `false` (enabling ReGIR on crowded light sets), and defaulted `RenderVKRTReflectionsHitShadowRays` to `2` (mirrors keep `4`), cutting RT reflection vis-queue requests from `55k-78k` to `~36k/frame`.
  - Gated adaptive projector `pickMix` on temporal disagreement (`abs(now - prior) > 0.12`), honored `PDN_AD_ONE_PASS` (`4` rays) and `PDN_AD_TWO_PASS_FLAG` (`6` rays) under single-pass `Adaptive = 1`, and lowered default `RenderVKProjStochasticAdaptiveSamples` `12 -> 8`.
  - Dropped `VK_IMAGE_USAGE_TRANSFER_SRC_BIT` on DLSS RR guide/overlay/responsivity targets to keep hardware compression enabled, added `< 768 MB` / `< 1024 MB` VRAM-headroom step-downs for Auto RR and dense RR reflections, and added `vk_dlssEval`, `vk_gbufPass`, and `vk_deferPass` hitch scopes.
  - Verified on RTX 4080 Laptop (`1280x705 -> 1920x1057`, 19-20 avatars, 117 lights, 64 RT projectors): RT + DLSS RR Quality rose from `23-33 FPS` (256 hitches) to `43.0-53.5 FPS` (`22.8-23.2 ms` GPU, `c_blas_refit = 1.12 ms`, 0 `vk_recordWorld` stalls, 0 texture OOM drops).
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

Forked from Slipstream Viewer `1.7.0` (`8fbad18ce7`). Scope: 150+ files changed across the Vulkan C++ backend, GLSL compute/raster shaders, native Windows x64 build pipeline, and Mochi/ReiWorks branding.

All GPU and CPU numbers below were measured on an NVIDIA GeForce RTX 4080 Laptop GPU (12 GB VRAM, Vulkan 1.4.351) + Intel Core i9-13900HX at `1920x1057` output (`1280x705` DLSS Quality internal render resolution) in crowded Second Life plazas (49-68 avatars, 61k+ instances, 135+ lights).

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
