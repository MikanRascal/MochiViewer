# Mochi Viewer TODO

## Graphics and Shaders

### Local-Light Bump Shadow Terminator Softening
- **Status:** Open
- **Problem:** Bump-terminator softening (`sunTerminatorG`, Chiang, Li & Burley 2019: `g = clamp(dot(Ng, L) / (nl * ngn), 0.0, 1.0); G' = -g^3 + g^2 + g`, controlled by `RenderVKSunTerminatorSoften`) currently applies only to the sun (`indra/vkclean/shaders/clean_surface_light.glsl:41-49,1156,1261` and `indra/vkclean/shaders/clean_draw.frag:1732`) and translucent SH (`bsShIrrG` in `indra/vkclean/shaders/clean_bs_common.glsl:179-202`). Local point lights and projectors in `localLights()` / `localLight()` (`indra/vkclean/shaders/clean_draw_common.glsl:1259-1500,1676-1817`) take only the shading normal `N`, not the smooth normal `Ng`. Under shadowed point lights and projectors (RT shadows, ReSTIR DI, point-light cube maps, SSCS), normal-mapped avatars, clothing, and world meshes can still show hard cutoffs where `Ng . L <= 0` while `N . L > 0`.
- **Available inputs:** No G-buffer format changes or extra fetches are required. `G1` already stores `xy = oct(N)` and `zw = oct(Ng)` (`indra/vkclean/shaders/clean_gbuffer.glsl:8,86,107-108`), and forward shading already holds `s.Ng`.
- **Implementation scope:**
  1. Extract `sunTerminatorG(N, Ng, L)` into a shared helper (or lift it above `localLight`) and thread `Ng` through `localLights()` / `localLight()` (plus `blendHitLocal()` in `indra/vkclean/shaders/clean_surface_light.glsl:1371`). Particles (`clean_particle.frag`, `clean_particle_light.comp`) pass `N` for both (`Ng == N`, evaluates to `1.0`).
  2. Apply the terminator factor to shadowed local light visibility (`pvd`/`pvs` on point lights, `vis`/`visS` on projectors) without altering unshadowed lights or projector ambiance where unintended.
  3. Audit the ReSTIR DI radiance path (`RenderVKReSTIRRadiance` / `CLEAN_PROJ_STOCH_RAD` / `projDirectTerms` in `indra/vkclean/shaders/clean_deferred_light.comp`) so radiance mode and ratio mode match.
  4. Verify shader compilation (`regen_world_spv.py`), register pressure / occupancy (`scripts/perf/regprobe/`), and before/after `--bench-path` still captures on normal-mapped avatars under point and projector lights.
- **Design constraints (do not regress):**
  - Keep Chiang, Li & Burley's `-g^3 + g^2 + g` polynomial rather than switching to Conty Estevez et al. (2019) GGX/Smith `G1`. Smith `G1` derives `alpha2` symmetrically from `|Ns . Nb|` and darkens oblique lit regions outside the terminator band (including bumps tilted away from the light), while `-g^3 + g^2 + g` is exact `1.0` outside the terminator band and avoids `sqrt`/`tan^2`.
  - Do not feed the flat triangle facet normal `Nf` as `Ng` into bump-terminator shading attenuation; that darkens every triangle face to zero at `Nf . L = 0` and re-introduces mesh faceting. Triangulation terminators remain owned by Hanika (2021) shadow-ray origin lift (`rtTerminatorTri` in `indra/vkclean/shaders/clean_shadow_rt.glsl:199-232` and `indra/vkclean/shaders/clean_vis_shade.comp:850`).

### Distant Horizon Multi-Card Crossed-Plane Tree Classification
- **Status:** Open
- **Problem:** Non-`isVeg` multi-card crossed-plane mesh trees (`10-16 m` wide, dark or low-saturation olive/bark leaf atlases) can fail the `sat >= 0.14` botanical hue test in `indra/vkclean/shaders/clean_horizon_vox_compact.comp` while exceeding `minXY <= 1.25 m` single-card thickness, causing their crossed alpha cards to harvest as sparse solid triangles instead of `FoliageSample` impostor crowns.
- **Implementation scope:** Detect multi-plane intersecting foliage card geometry (high normal dispersion + high transparent cutout tap ratio across non-glass alpha meshes) in `clean_horizon_vox_compact.comp` so dark or desaturated crossed-plane trees route to foliage impostors without catching houses with window cutouts.

### Volumetric Particle-Fog Dome Darkening Under RT (`LLCleanPartFogVK`)
- **Status:** Open (flagged by `scripts/bench/alpha_suite.py` `light_part` bay)
- **Problem:** Dense volumetric particle-fog emitters (`has_fog=1`, `RenderVKParticleFog=1`) render as bright pale-blue translucent haze under `raster` (`RenderVKParticleFog=0`), but darken into a dense muddy purple dome with a hard floor cutoff under `high_rt` and `ultra` in both AVBOIT (`avboit_full`) and Sorted (`sorted_ref`) paths.
- **Implementation scope:** Profile and inspect `clean_pfog_light.comp` / `clean_pfog_march.comp` / `clean_pfog_apply.glsl` extinction and local-light / sky-ambient accumulation on `scripts/bench/alpha_suite.py --scenes light_part --profiles raster,high_rt,ultra`.

### Alpha-Blend Future Work & Shelved Revisit Queue
- **Reference:** See `doc/perf/alpha-blend-optimizations.md` for measured baselines, shipped Wave 1A/2A/2B results, and shelved experiment data.
- **Open candidates:**
  1. **Load-time `texel.a == 0` sub-mesh empty-triangle pruning (`llcleanmeshasset.*`):** Drop triangles whose texture UV footprint is 100% transparent, with invalidation hooks for UV transforms, GPU texanim, and live texture swaps.
  2. **Preset audit for `RenderVKMBOITHalfRes` and `RenderVKCrowdAvatarAlpha`:** `1 - Low Max FPS`, `2 - Mid Fast Raster`, `3 - High RT Daily`, and `5 - Crowd Events` currently set `RenderVKMBOITHalfRes = 1`, which measured net slower on RTX-class GPUs due to loosened 2x2 conservative cutoff pushing back layers into `g_p2_mb_shade_post`. Benchmark `0` vs `1` across `Low`, `Mid Fast Raster`, `Crowd Events`, and `High RT` (and evaluate tightening the 2x2 cutoff or flipping desktop presets to `0`, plus enabling `RenderVKCrowdAvatarAlpha = 1` in `5 - Crowd Events`).
  3. **Fill-bound 4K / iGPU revisit of shelved `P_AV_CUTOFF`:** Revisit only if profiling shows fill-bound pixel shading dominating on native 4K or low-bandwidth iGPUs.

## Performance Optimization Roadmap (Multi-Preset, Raster-First)

Most users run Raster presets (`2 - Mid Fast Raster`, `1 - Low Max FPS`, `5 - Crowd Events`) rather than RT (`3 - High RT Daily`, `4 - Ultra Photo`). Prioritize shared (Raster + RT) and Raster-primary wins first, and benchmark every candidate across `raster` and `high_rt` (plus `low`/`crowd`/`ultra` when relevant).

### Track 1: All-Preset Wins (Raster + RT)
1. **Early `VSI_BLEND_INVISIBLE` culling in `clean_cull.comp` (before pre-skinning, Pass 1a, shadow maps, and RT BLAS refit):**
   - **Verified gap:** `v1.8.5` pruned hidden `tint.a == 0` mesh-body alpha-cut faces in `clean_alpha_prune.comp` after Pass 1a, cutting Pass-2 alpha GPU time by `-43.8%` to `-61.8%`. However, `clean_cull.comp` does not yet check `VSI_BLEND_INVISIBLE`, so those hidden sub-meshes still emit `WorkItem`s into `c_preskin` (`2.90-3.62 ms`), `g_pre_rigged` (`2.01-2.95 ms`), `c_rig_copy` (`0.84-1.17 ms`), `c_blas_refit` (`1.69-3.09 ms`), and Raster shadow map passes.
   - **Implementation scope:** Run `recordVsInst(cmd)` (or compute the exact `VSI_BLEND_INVISIBLE` predicate) ahead of `clean_cull.comp` and drop invisible non-glowing, non-glint alpha-cut rows in `clean_cull.comp` when Highlight Transparent and selection-outline-only modes are inactive.
2. **Static prepass & VisBuf geometry front-end triage (`g_pre_static` / `c_vis_shade` / `RenderVKClusterLOD`):**
   - **Verified gap:** After `v1.8.5`, `g_pre_static` is the single largest graphics-queue pass in crowded scenes (`4.95 ms` on a 77-avatar crowd, `2.61 ms` on a 24-avatar scene), and G-buffer/VisBuf runs on every preset (`4.13 ms` on Pascal non-RT). Meanwhile `RenderVKClusterLOD` carries an unresolved ~`2 ms` overhead from prior tests and remains decoupled from `RenderVKVisBuf`.
   - **Implementation scope:** Profile `g_pre_static` (alpha-mask overdraw, double-sided UGC waste, Hi-Z 2-phase re-draws, micro-triangle density), isolate the ~`2 ms` Cluster LOD overhead, unify `RenderVKClusterLOD` output into `mVisBuf`, and evaluate 2-tier homogeneous-tile VisBuf shading (`c_vis_shade`).
3. **Visible-pixel subgroup software sampler feedback (`tex_demand[mid]` in `clean_vis_shade.comp`):**
   - **Verified gap:** `clean_cull.comp` estimates mip demand from face-on instance AABB distance even for occluded interiors and covered avatar body parts, inflating VRAM and J2C/BCn streaming churn on 6-8 GB mainstream Raster GPUs.
   - **Implementation scope:** Compute exact screen-space mip demand from winning pixels' `duv_dx`/`duv_dy` in `clean_vis_shade.comp` using `subgroupAllEqual(mid)` + `subgroupMax`, demoting `clean_cull.comp` AABB demand to a low-mip pre-warm cap.
4. **Outfit-level hidden body cluster pruning (Fast Generalized Winding Numbers) & single-visibility water compute shading:**
   - Prune opaque-clothed body geometry non-destructively in rest space (cuts `c_preskin`, `g_pre_rigged`, shadows, and RT BLAS across all presets) and move `clean_water.frag` shading to a single-visibility compute pass to eliminate wave-grid quad overdraw.

### Track 2: Raster-Primary Wins (`1 - Low Max FPS`, `2 - Mid Fast Raster`, `5 - Crowd Events`)
1. **Raster deferred lighting pass (`clean_deferred_light.comp` / `c_defer_local` / shadow PCF / SSR):**
   - **Verified gap:** In non-RT profiles, `Deferred graphics` is the single largest pass on both Pascal (`22.43 ms` of `57.55 ms`, `39%`) and AMD (`4.56 ms` of `13.93 ms`, `33%`), and `q_defer_light` is the top non-upscaler pass on synthetic `raster`.
   - **Implementation scope:** Profile `clean_deferred_light.comp` on `2 - Mid Fast Raster` in multi-light indoor and crowded outdoor scenes; split sun-only / zero-light tiles from dense local-light tiles, audit register pressure / SM occupancy on non-RT variants, tighten light-grid frustum/depth bounds (eliminating occluded behind-wall local light work where possible), and profile CSM/projector shadow PCF and SSR ray-march cost.
2. **Raster shadow-map & reflection-probe overhead (`RenderVKSunShadows=1`, `RenderVKProjectorShadows=1`, `RenderReflectionProbeCount=64`):**
   - Audit static/dynamic shadow cascade split reuse, avatar shadow detail cost in crowds, projector shadow map update cadence, and hero/local reflection probe amortization on `2 - Mid Fast Raster`.

### Track 3: RT-Specific Wins (`3 - High RT Daily`, `4 - Ultra Photo`)
1. **Octahedral max-mip Light Visibility Cache (LVC) + occlusion-aware ReGIR + `RenderVKPerfRadianceLightMask` promotion:**
   - Replace cube-face LVC (`open-map` seam bailouts on dense occluded indoor point lights) with border-wrapped octahedral max-mip LVC and schedule before `clean_regir_build.comp`.
2. **Asynchronous BLAS compaction (`VK_COPY_ACCELERATION_STRUCTURE_MODE_COMPACT_KHR`) & 2-stage compute ray-query hit binning (Software SER):**
   - Reclaim `25-45%` static `VKMEM_RT_AS` VRAM and improve GI / rough RT reflection hit-shader coherence across NVIDIA, AMD, and Intel without migrating off compute `rayQueryEXT`.
3. **Static linkset compound BLAS coalescing:** Reduce overlapping TLAS AABB traversal in kit-built interiors.
