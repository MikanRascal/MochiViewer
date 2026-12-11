# Mochi Viewer Changelog

## v1.7.11 (2026-12-12)

### Ray-Traced Avatar Shadow & Packaging Fixes
- **Open-mouth rigged head shadow holes (`settings.xml`, `llcleanrtvk.cpp`, `llcleanrenderervk.cpp`):**
  - Disabled `RenderVKRTRiggedFacingParity` by default (`0` / `false`) so single-sided rigged meshes and worn attachments occlude ray-traced shadows from both sides, closing light holes punched through open-mouth mesh heads onto the neck and collar and restoring shadow casting on single-sided bangs and clothing. Inverted-hull cel outlines remain excluded from ray tracing by `RenderVKRTOutlineHullExclude`.
- **Faster Windows installer builds (`slipstream_installer.nsi`, `scripts/winbuild.ps1`):**
  - Switched the NSIS Windows installer from single-threaded `/SOLID lzma` to `zlib` for ~20 s packaging and faster user extraction.
  - Added automatic CMake reconfiguration in `scripts/winbuild.ps1` whenever `VIEWER_VERSION.txt` changes.

## v1.7.10 (2026-12-12)

### Alpha-Blend Motion Stability
- **Stage D volume GI cache-miss stability (`clean_bs_volume.frag`):**
  - Matched opaque `giShadeMiss` (`skyColor` / `cmMissSky`, overridden by `sampleProbesEx` radiance only when a reflection probe covers `P`) on GI cache misses instead of falling back to `legacy_haze.ambient`, preventing alpha-blended hair bangs from brightening during avatar or camera movement.
  - Kept GI sky occlusion active when `GI_F_CACHE` is off and scaled the GI floor clamp by `min(giScale, 1.0)`.
  - Added a volume-local `level + 2` coarse GI cache fallback (`bsGiCacheRead`) so moving avatars and shifting camera clipmap levels reuse nearby converged GI bounce (`g_bs_volume` reduced from `0.91 ms` to `0.51 ms` on the rooftop capture while keeping `AuxBase` under its 160k SPIR-V word ceiling).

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
  - Verified on RTX 4080 Laptop (`25` avatars, `74-241` lights, `Daily` preset): frame GPU total dropped from `31.6-36.1 ms` to `24.7 ms`, `g_av_alpha_depth` dropped from `1.32 ms` to `0.80-0.87 ms` running ahead of `g_p2_mb_moments`, and `g_p2_post_static_av` dropped to `0.000 ms`.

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
  - Measured on RTX 4080 Laptop (`1280x705 -> 1920x1057` DLSS RR + 2x FG, 24k-27.7k instances, 7-8 avatars): G-buffer + TermTri + motion dropped from `1.99 ms` to `0.35 ms` (`5.7x` faster, `c_vis_shade = 0.29 ms`), `pass1` dropped from `11.51 ms` to `8.96 ms` (`-2.55 ms`), `q_async_busy` dropped from `11.09 ms` to `9.79 ms` (`-1.30 ms`), total GPU dropped from `20.60 ms` to `18.53 ms` (`-2.07 ms`), and wall frame time dropped from `24.25 ms` (`41.2` / `82.5` FPS) to `20.93 ms` (`47.8` / `95.6` FPS, `+15.9%`).
- **DLSS Ray Reconstruction denoiser/ray-budget trim and frame-cadence `#632` avatar skinning (`llcleangivk.cpp`, `llcleanprojstochvk.cpp`, `llvoavatar.cpp`, `settings.xml`):**
  - Clamped internal GI spatial a-trous passes to `1` (`mGiAtrous = 1`) under active DLSS Ray Reconstruction (`dlssRrFrame()`) and elevated upscaled desktop DLSS RR GI tracing to 2x checkerboard (`everyLog >= 1`, keeping native DLAA `Photo Ultra` full-rate).
  - Capped local RT shadow samples at `mPdnK <= 2` and disabled adaptive pass splitting (`mPdnAdapt = 0`) on upscaled DLSS RR radiance frames; enabled `RenderVKDenoiseCombined = 1` by default and lowered `RenderVKRTReflectionsRayBudget` from `0.25` to `0.15`.
  - Aligned hero avatar animation thresholds (`RenderVKAvatarAnimScreenMinM = 4.5`, `RenderVKAvatarAnimFullPx = 380.0`, `NearM = 16.0`, `FarM = 36.0`), added a UUID-phase-staggered frame-cadence floor (`2/3/4` frames) in `LLVOAvatar::vkRateSkipAnim()` so mid-range and far avatars continue entering the `#632` pelvis-local skin cache and RT BLAS `held_skip` at 30-50 FPS, and guarded first-eval (`mVKAnimBucket == -1`) and active `mAppearanceAnimating` frames from being skipped.
- **Optional UV-space Hashed Alpha for Avatar Hair (`clean_vs_inst.glsl`, `clean_vs_inst.comp`, `clean_blend_depth_rule.glsl`, `clean_draw.vert`, `clean_draw_rigged.vert`, `clean_visbuf.frag`, `clean_prepass_motion.frag`, `clean_prepass_normal.frag`, `clean_draw.frag`, `llcleanrenderervk.cpp`, `settings.xml`):**
  - Added `RenderVKAvatarHashedAlpha` (live A/B, default off) and `VSI_AV_STOCHASTIC` (`0x10000000`) to route non-glass, non-glow, non-glare avatar alpha-blend meshes through Wyman & McGuire 2017 scale-adaptive UV-space hashed alpha in the visibility buffer / G-buffer on TAA/DLSS frames.

### Packaging & Release CI
- **Windows NSIS Installer (`scripts/make_installer.ps1`, `scripts/winbuild.ps1`, `scripts/wincross/make_installer.sh`, `indra/newview/installers/windows/slipstream_installer.nsi`, `.github/workflows/release.yml`):**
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
  - Live-tested on RTX 4080 Laptop (crowded plaza, 10k+ frames): `0` `vk_prestep_rig` resize stalls (COW pools active with 6 spares), Raster Fast frame average improved from `17.42 ms` (~57 FPS) to `14.92 ms` (~67 FPS), and Daily RT held `~20.2 ms` (~50 FPS).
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
