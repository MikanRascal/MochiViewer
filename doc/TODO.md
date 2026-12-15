# Mochi Viewer TODO

## Graphics and Shaders

### Local-Light Bump Shadow Terminator Softening
- **Status:** Completed
- **Summary:** Extracted Chiang, Li & Burley bump-terminator softening (`-g^3 + g^2 + g`) into shared `localTerminatorG` / `sunTerminatorG` helpers and applied it across shadowed local lights and projectors without altering unshadowed lights or feeding flat `Nf`.

### Distant Horizon Multi-Card Crossed-Plane Tree Classification
- **Status:** Open
- **Problem:** Non-`isVeg` multi-card crossed-plane mesh trees (`10-16 m` wide, dark or low-saturation olive/bark leaf atlases) can fail the `sat >= 0.14` botanical hue test in `indra/vkclean/shaders/clean_horizon_vox_compact.comp` while exceeding `minXY <= 1.25 m` single-card thickness, causing their crossed alpha cards to harvest as sparse solid triangles instead of `FoliageSample` impostor crowns.
- **Implementation scope:** Detect multi-plane intersecting foliage card geometry (high normal dispersion + high transparent cutout tap ratio across non-glass alpha meshes) in `clean_horizon_vox_compact.comp` so dark or desaturated crossed-plane trees route to foliage impostors without catching houses with window cutouts.

### Volumetric Particle-Fog Dome Darkening Under RT (`LLCleanPartFogVK`)
- **Status:** Completed
- **Summary:** Replaced single-octave extinction with Wrenninge 3-octave multi-scattering transmittance in `clean_pfog_light.comp` / `clean_pfog_march.comp` and added `PFOG_RT` opaque wall occlusion. Verified on `scripts/bench/alpha_suite.py --scenes light_part --profiles raster,high_rt,ultra` (`pfog_dome_luminous` passing on all 3 profiles).

### Alpha-Blend Future Work & Shelved Revisit Queue
- **Reference:** See `doc/perf/alpha-blend-optimizations.md` for measured baselines, shipped Wave 1A/2A/2B results, and shelved experiment data.
- **Open candidates:**
  1. **Load-time `texel.a == 0` sub-mesh empty-triangle pruning (`llcleanmeshasset.*`):** Drop triangles whose texture UV footprint is 100% transparent, with invalidation hooks for UV transforms, GPU texanim, and live texture swaps.
  2. **Fill-bound 4K / iGPU revisit of shelved `P_AV_CUTOFF`:** Revisit only if profiling shows fill-bound pixel shading dominating on native 4K or low-bandwidth iGPUs.
- **Completed:**
  - **Preset audit for `RenderVKMBOITHalfRes` and `RenderVKCrowdAvatarAlpha`:** Switched `2 - Mid Fast Raster.xml`, `3 - High RT Daily.xml`, and `5 - Crowd Events.xml` to `RenderVKMBOITHalfRes = 0` (keeping `1` on `1 - Low Max FPS.xml` and `6 - AFK Low Power.xml` for ~54 MB VRAM savings), set `RenderVKCrowdAvatarAlpha = 1` (Background Only) in `5 - Crowd Events.xml`, and declared `RenderVKCrowdAvatarAlpha = 0` explicitly in the other five presets so switching presets resets it.

## Performance Optimization Roadmap (Multi-Preset, Raster-First)

Most users run Raster presets (`2 - Mid Fast Raster`, `1 - Low Max FPS`, `5 - Crowd Events`) rather than RT (`3 - High RT Daily`, `4 - Ultra Photo`). Prioritize shared (Raster + RT) and Raster-primary wins first, and benchmark every candidate across `raster` and `high_rt` (plus `low`/`crowd`/`ultra` when relevant).

### Track 1: All-Preset Wins (Raster + RT)
1. **Completed: Early `VSI_BLEND_INVISIBLE` culling, identical-palette `prevSkin` skip, and skin-palette tail broadcast (`clean_cull.comp`, `clean_probe_patch.comp`, `clean_preskin.comp`, `clean_skin_palette.comp`, `llcleanrenderervk.*`):**
   - Drops hidden `VSI_BLEND_INVISIBLE` rigged faces in main view and all `VSI_BLEND_INVISIBLE` faces in shadow/probe/mirror passes before `c_preskin`, `g_pre_rigged`, shadows, and RT BLAS refit (keeping static world rows in main view for `clean_pick.frag` poseball picking and disabling under Highlight Transparent / selection-only).
   - Skips redundant `prevSkin` normal/tangent/COR skinning when `s_prev_diff == 0u` during palette staging, and broadcasts tail-joint matrices via shared memory in `clean_skin_palette.comp`.
   - Verified on a 77-avatar crowd (`2 - Mid Fast Raster`, RTX-class GPU, 1080p-class window / DLSS Quality): `c_preskin` `4.135 -> 2.366 ms` (`-42.8%`), `g_pre_rigged` `3.047 -> 1.857 ms` (`-39.1%`), `c_skin_pal` `0.280 -> 0.137 ms` (`-51.1%`, p95 `1.322 -> 0.136 ms`), peak VRAM `4490 -> 4240 MB` (`-250 MB`), frame p50 `15.89 -> 14.66 ms`, p95 `21.21 -> 18.83 ms`, p99 `26.87 -> 23.49 ms` (`62.2 -> 68.0 FPS`, `+9.3%`).
2. **Static prepass & VisBuf geometry front-end triage (`g_pre_static` / `c_vis_shade` / `RenderVKClusterLOD`):**
   - **Verified gap:** After `v1.8.5`, `g_pre_static` is the single largest graphics-queue pass in crowded scenes (`4.95 ms` on a 77-avatar crowd, `2.61 ms` on a 24-avatar scene), and G-buffer/VisBuf runs on every preset (`4.13 ms` on Pascal non-RT). Meanwhile `RenderVKClusterLOD` carries an unresolved ~`2 ms` overhead from prior tests and remains decoupled from `RenderVKVisBuf`.
   - **Implementation scope:** Profile `g_pre_static` (alpha-mask overdraw, double-sided UGC waste, Hi-Z 2-phase re-draws, micro-triangle density), isolate the ~`2 ms` Cluster LOD overhead, unify `RenderVKClusterLOD` output into `mVisBuf`, and evaluate 2-tier homogeneous-tile VisBuf shading (`c_vis_shade`).
3. **Completed: Visible-pixel subgroup software sampler feedback (`tex_demand[mid]` in `clean_vis_shade.comp`), all-avatar held-pose skin caching + chunked multi-WG pre-skinning (`clean_preskin_expand.comp`), unified rigged + rigged-alpha two-phase Hi-Z occlusion culling (`clean_occl2.comp` indirect + subgroup scan), Raster shadow overlay pruning/scissoring, `dnSunRaw()` denoiser fast-paths, and removal of dead single-phase occlusion + broken CoR skinning:**
   - Verified on a 77-avatar crowd (`2 - Mid Fast Raster`, RTX-class GPU, 1080p-class window / DLSS Quality, `unfocused_frames == 0`): `c_preskin` `4.135 -> 0.445 ms` (`-89.2%`), `g_pre_rigged` `3.047 -> 2.183 ms` (`-28.4%`), frame avg `16.07 -> 13.63 ms` (`62.2 -> 73.4 FPS`, `+17.9%`), p95 `21.21 -> 17.46 ms` (`-17.6%`), p99 `26.87 -> 22.00 ms` (`-18.1%`); `5 - Crowd Events` reaches `80.1 FPS` (`12.49 ms`, `c_preskin` `0.360 ms`).
   - Verified on `alpha_suite.py`: `45/45` (`--scenes all`) + `15/15` (`rt_noise,rig_crowd`) passing across `raster`, `high_rt`, `ultra`, with `c_occl_split`/`c_occl_p2` `-53%` to `-95%` and Ultra `c_dn_tmp`/`c_dn_sp` `-0.80 ms`.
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
