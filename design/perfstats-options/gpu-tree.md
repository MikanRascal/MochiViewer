# Friendly GPU feature tree

Feature taxonomy, not measured nesting. Runtime queue branches and accounting roles remain orthogonal. Every ID occurs once; see gpu-scopes.md for one-line descriptions.

## Frame / Interface and overlays — 16 IDs

- Toon outline filter · `c_cel_filter` · explicit pass pair
- Hud culling · `c_hud_cull` · explicit pass pair
- Selection cluster · `c_sel_cluster` · explicit pass pair
- Toon outline object identifiers · `g_cel_ids` · explicit pass pair
- Toon outline mask resolve · `g_cel_mask_resolve` · forwarded pass/label (runtime presence required)
- Toon outline scene · `g_cel_scene` · forwarded pass/label (runtime presence required)
- Hud · `g_hud` · explicit pass pair
- Overlay · `g_overlay` · explicit pass pair
- Physics shapes · `g_phys_shapes` · explicit pass pair
- Selection · `g_sel` · explicit pass pair
- Selection outline · `g_sel_outline` · explicit pass pair
- Selection outline hud · `g_sel_outline_hud` · explicit pass pair
- Selection wire outline · `g_sel_wire` · explicit pass pair
- Stereo text · `g_vr_text` · explicit pass pair
- Stereo overlay · `p_vr_overlay` · boundary (no pass duration)
- Stereo selection · `p_vr_sel` · boundary (no pass duration)

## Frame / Post / Image and display — 23 IDs

- To glow · `g_to_glow` · explicit pass pair
- Antialiasing · `p_aa` · explicit pass pair
- Bloom · `p_bloom` · explicit pass pair
- Bloom cross filter · `p_bloom_cross` · explicit pass pair
- Depth of field · `p_dof` · explicit pass pair
- Exposure measurement · `p_exposure` · explicit pass pair
- Final image composite · `p_final` · explicit pass pair
- Lens flare · `p_flare` · explicit pass pair
- Image effects · `p_fx` · explicit pass pair
- Image effects hdr · `p_fx_hdr` · explicit pass pair
- Glow · `p_glow` · explicit pass pair
- Lens dirt · `p_lens_dirt` · explicit pass pair
- Motion blur · `p_mblur` · explicit pass pair
- Motion blur neighbour maximum · `p_mblur_nmax` · explicit pass pair
- Motion blur tile · `p_mblur_tile` · explicit pass pair
- Preparation · `p_prelude` · boundary (no pass duration)
- Preparation screen-space reflection · `p_prelude_ssr` · explicit pass pair
- Restriction sphere effect · `p_rlvsphere` · explicit pass pair
- Scene pixel readback · `p_scene_pixel` · explicit pass pair
- Snapshot depth upscale · `p_snap_depthup` · explicit pass pair
- Snapshot accumulation · `p_snapacc` · explicit pass pair
- Tone mapping · `p_tonemap` · explicit pass pair
- Tone map lookup preparation · `p_tonemap_lut` · explicit pass pair

## Frame / Post / Upscaling — 8 IDs

- DLSS Ray Reconstruction · `p_dlssrr` · explicit pass pair
- Dlss ray reconstruction copy · `p_dlssrr_copy` · explicit pass pair
- DLSS Super Resolution · `p_dlsssr` · explicit pass pair
- Dlss super resolution copy · `p_dlsssr_copy` · explicit pass pair
- FSR upscaling · `p_fsr` · explicit pass pair
- Fsr copy · `p_fsr_copy` · explicit pass pair
- Upscaler sharpening · `p_rcas` · explicit pass pair
- Upscale blit · `p_upscale_blit` · explicit pass pair

## Frame / Queue envelopes and accounting — 20 IDs

- Unscoped async queue time · `async_wait_total` · queue gap summary (log only)
- Begin boundary · `begin` · boundary (no pass duration)
- Begin boundary · `f_begin` · boundary (no pass duration)
- Frame end boundary · `frame_end` · boundary (no pass duration)
- All probe work per frame · `probe_frame` · derived sum (not another leaf)
- Ambient occlusion · `q_ao` · queue envelope (overlaps children)
- Async segment work sum · `q_async_busy` · queue work aggregate (overlaps children)
- Async segment envelope · `q_async_span` · queue envelope (overlaps children)
- Cluster upload · `q_cluster_up` · queue envelope (overlaps children)
- Combined world lighting · `q_defer_light` · queue envelope (overlaps children)
- Pipelined front-end envelope · `q_frontend` · queue envelope (overlaps children)
- Indirect light previous-frame · `q_gi_lag` · queue envelope (overlaps children)
- Light shafts · `q_godrays` · queue envelope (overlaps children)
- Light preparation · `q_light_prep` · queue envelope (overlaps children)
- Mask ambient occlusion · `q_mask_ao` · queue envelope (overlaps children)
- After water · `q_post` · queue envelope (overlaps children)
- Reflection probes ray tracing · `q_probe_rt` · queue envelope (overlaps children)
- Ray tracing build · `q_rt_build` · queue envelope (overlaps children)
- Volumetric effects · `q_volumetrics` · queue envelope (overlaps children)
- Unscoped graphics queue time · `wait_total` · queue gap summary (log only)

## Frame / Scene / Atmosphere / Sky and weather — 20 IDs

- Physical sky lookup tables · `c_physsky_lut` · explicit pass pair
- Sea floor readback · `c_sea_floor` · explicit pass pair
- Atmosphere lookup tables · `c_sky_lut` · explicit pass pair
- Snow mesh build · `c_snow_mesh_build` · boundary (no pass duration)
- Snow mesh cells · `c_snow_mesh_cells` · explicit pass pair
- Snow mesh culling · `c_snow_mesh_cull` · explicit pass pair
- Snow mesh patch · `c_snow_mesh_patch` · explicit pass pair
- Snow mesh planning · `c_snow_mesh_plan` · explicit pass pair
- Snow mesh readback · `c_snow_mesh_readback` · explicit pass pair
- Snow mesh vertices · `c_snow_mesh_vert` · explicit pass pair
- Water ripples · `c_water_ripple` · boundary (no pass duration)
- Weather accumulation · `c_weather_accum` · explicit pass pair
- Weather occlusion · `c_weather_occl` · explicit pass pair
- Weather shelter · `c_weather_shelter` · explicit pass pair
- Weather simulation · `c_weather_sim` · explicit pass pair
- Weather snow · `c_weather_snow` · explicit pass pair
- Sky · `g_sky` · explicit pass pair
- Weather · `g_weather` · explicit pass pair
- Weather veil · `g_weather_veil` · explicit pass pair
- Weather late · `p_weather_late` · explicit pass pair

## Frame / Scene / Atmosphere / Volumes — 42 IDs

- Light shafts · `c_godrays` · explicit pass pair
- Light shafts denoise spatial · `c_godrays_dn_sp` · explicit pass pair
- Light shafts denoise temporal · `c_godrays_dn_tmp` · explicit pass pair
- Light shafts ray tracing · `c_godrays_rt` · explicit pass pair
- Light shafts temporal filter · `c_godrays_temporal` · explicit pass pair
- Participating medium aerial perspective view 1 · `c_medium_ap_eye0` · forwarded pass/label (runtime presence required)
- Participating medium aerial perspective view 2 · `c_medium_ap_eye1` · forwarded pass/label (runtime presence required)
- Participating medium aerial perspective view 3 · `c_medium_ap_eye2` · forwarded pass/label (runtime presence required)
- Participating medium aerial perspective view 4 · `c_medium_ap_eye3` · forwarded pass/label (runtime presence required)
- Participating medium application begin boundary · `c_medium_apply_begin` · boundary (no pass duration)
- Participating medium application view 1 · `c_medium_apply_eye0` · forwarded pass/label (runtime presence required)
- Participating medium application view 2 · `c_medium_apply_eye1` · forwarded pass/label (runtime presence required)
- Participating medium application view 3 · `c_medium_apply_eye2` · forwarded pass/label (runtime presence required)
- Participating medium application view 4 · `c_medium_apply_eye3` · forwarded pass/label (runtime presence required)
- Participating medium begin boundary · `c_medium_begin` · forwarded pass/label (runtime presence required)
- Particle fog binning · `c_pfog_bin` · explicit pass pair
- Particle fog light · `c_pfog_light` · explicit pass pair
- Particle fog ray march · `c_pfog_march` · explicit pass pair
- Particle fog noise · `c_pfog_noise` · explicit pass pair
- Particle fog readback · `c_pfog_readback` · explicit pass pair
- Particle fog reset · `c_pfog_reset` · explicit pass pair
- Particle fog resolve · `c_pfog_resolve` · explicit pass pair
- Particle fog density splat · `c_pfog_splat` · explicit pass pair
- Particle fog temporal filter · `c_pfog_temporal` · explicit pass pair
- Particle fog texture update · `c_pfog_tex` · explicit pass pair
- Volumetric cloud ray march · `c_vcloud_march` · explicit pass pair
- Volumetric cloud panorama · `c_vcloud_pano` · explicit pass pair
- Volumetric cloud shadow · `c_vcloud_shadow` · explicit pass pair
- Volumetric cloud temporal filter · `c_vcloud_temporal` · explicit pass pair
- Volumetric cloud weather map · `c_vcloud_wx` · explicit pass pair
- Volumetric fog density injection · `c_vol_inject` · explicit pass pair
- Volumetric fog integration · `c_vol_integrate` · explicit pass pair
- Volumetric fog light · `c_vol_light` · explicit pass pair
- Volumetric fog light ray tracing · `c_vol_light_rt` · explicit pass pair
- Volumetric fog particle · `c_vol_part` · explicit pass pair
- Volumetric fog readback · `c_vol_readback` · explicit pass pair
- Volumetric fog setup · `c_vol_setup` · explicit pass pair
- Volumetric fog temporal filter · `c_vol_temporal` · explicit pass pair
- Light shafts composite · `g_godrays_comp` · explicit pass pair
- Particle fog composite · `g_pfog_comp` · explicit pass pair
- Volumetric cloud composite · `g_vcloud_comp` · explicit pass pair
- Volumetric fog application · `g_vol_apply` · explicit pass pair

## Frame / Scene / Geometry and visibility — 79 IDs

- Avatar animation evaluation · `c_anim` · explicit pass pair
- Audio secondary rays · `c_audio_bounce` · explicit pass pair
- Audio ray tracing · `c_audio_rt` · explicit pass pair
- Audio ray tracing begin boundary · `c_audio_rt_begin` · boundary (no pass duration)
- Cluster transparent ordering · `c_cl_alpha_order` · explicit pass pair
- Cluster vertex skinning begin boundary · `c_cl_preskin_begin` · boundary (no pass duration)
- Cluster avatar cluster structure · `c_cl_rig_clas` · explicit pass pair
- Cluster avatar skinning · `c_cl_rig_skin` · forwarded pass/label (runtime presence required)
- Cluster skinning allocation · `c_cl_sk_alloc` · explicit pass pair
- Cluster skinning application · `c_cl_sk_apply` · explicit pass pair
- Cluster skinning legacy path · `c_cl_sk_legacy` · explicit pass pair
- Cluster skinning preparation · `c_cl_sk_prep` · explicit pass pair
- Cluster skinning readback · `c_cl_sk_readback` · explicit pass pair
- Cluster skinning skinning · `c_cl_sk_skin` · explicit pass pair
- Cluster skinning sweep · `c_cl_sk_sweep` · explicit pass pair
- Cluster skinning seam weld · `c_cl_sk_weld` · explicit pass pair
- Cluster · `c_cluster` · forwarded pass/label (runtime presence required)
- Cluster avatar vertex skinning · `c_cluster_preskin` · boundary (no pass duration)
- Cluster shadow avatar culling · `c_cluster_shadow_rigcull` · explicit pass pair
- Cluster tier zero · `c_cluster_t0` · forwarded pass/label (runtime presence required)
- Cluster tier one · `c_cluster_t1` · forwarded pass/label (runtime presence required)
- Cluster tier two · `c_cluster_t2` · forwarded pass/label (runtime presence required)
- Cluster view selection · `c_cluster_view` · explicit pass pair
- Main visibility boundary · `c_cull` · boundary (no pass duration)
- Occlusion depth pyramid · `c_hiz` · explicit pass pair
- Occlusion transparency · `c_occl_p2` · explicit pass pair
- Occlusion seed · `c_occl_seed` · boundary (no pass duration)
- Occlusion split · `c_occl_split` · explicit pass pair
- Avatar vertex skinning · `c_preskin` · explicit pass pair
- Readback · `c_readback` · explicit pass pair
- Avatar seam weld · `c_rigweld` · explicit pass pair
- Avatar seam discovery · `c_rigweld_disc` · explicit pass pair
- Avatar seam weld readback · `c_rigweld_readback` · explicit pass pair
- Avatar seam weld setup · `c_rigweld_setup` · explicit pass pair
- Avatar bone matrices · `c_skin_pal` · explicit pass pair
- Scene stream geometry · `c_stream_geom` · explicit pass pair
- Scene stream instances · `c_stream_inst` · explicit pass pair
- Visibility queue begin boundary · `c_vq_begin` · boundary (no pass duration)
- Visibility queue production · `c_vq_prod` · boundary (no pass duration)
- Visibility queue setup · `c_vq_setup` · explicit pass pair
- Variable shading rate map · `c_vrs_rate` · boundary (no pass duration)
- Cluster begin boundary · `g_cl_begin` · boundary (no pass duration)
- Cluster secondary view · `g_cluster_secondary` · forwarded pass/label (runtime presence required)
- Front end wait boundary · `g_fe_wait` · boundary (no pass duration)
- Geometry buffer barrier boundary · `g_gbuf_barrier` · boundary (no pass duration)
- Transparent cluster geometry buffer · `g_gbuf_cl_alpha` · forwarded pass/label (runtime presence required)
- Geometry buffer cluster · `g_gbuf_cluster` · forwarded pass/label (runtime presence required)
- Geometry buffer cluster tier zero · `g_gbuf_cluster_t0` · forwarded pass/label (runtime presence required)
- Geometry buffer cluster tier one · `g_gbuf_cluster_t1` · forwarded pass/label (runtime presence required)
- Geometry buffer cluster tier two · `g_gbuf_cluster_t2` · forwarded pass/label (runtime presence required)
- Snow geometry boundary · `g_gbuf_pre_snow` · boundary (no pass duration)
- Avatar geometry buffer · `g_gbuf_rigged` · explicit pass pair
- Snow geometry buffer · `g_gbuf_snow` · explicit pass pair
- World geometry buffer · `g_gbuf_static` · explicit pass pair
- Geometry buffer wait boundary · `g_gbuf_wait` · boundary (no pass duration)
- Join boundary ambient occlusion and shadows · `g_join_aomask` · boundary (no pass duration)
- Join boundary deferred lighting · `g_join_defer` · boundary (no pass duration)
- Join boundary indirect light · `g_join_gi` · boundary (no pass duration)
- Join boundary indirect light previous-frame · `g_join_gi_lag` · boundary (no pass duration)
- Join boundary ray tracing build · `g_join_rt_build` · boundary (no pass duration)
- Occlusion · `g_occl` · explicit pass pair
- Opaque scene · `g_pass1` · boundary (no pass duration)
- Opaque scene begin boundary · `g_pass1_begin` · boundary (no pass duration)
- Scene boundary · `g_passes` · boundary (no pass duration)
- Transparent cluster depth prepass · `g_pre_cl_alpha` · forwarded pass/label (runtime presence required)
- Cluster depth begin boundary · `g_pre_cl_begin` · boundary (no pass duration)
- Cluster depth prepass · `g_pre_cl_end` · explicit pass pair
- Front-end depth boundary · `g_pre_fe` · boundary (no pass duration)
- Snow depth boundary · `g_pre_pre_snow` · boundary (no pass duration)
- Avatar depth prepass · `g_pre_rigged` · explicit pass pair
- Snow depth prepass · `g_pre_snow` · explicit pass pair
- World depth prepass · `g_pre_static` · explicit pass pair
- Depth prepass · `g_prepass` · forwarded pass/label (runtime presence required)
- Depth prepass transparency · `g_prepass_p2` · forwarded pass/label (runtime presence required)
- Snapshot holdout · `g_snap_holdout` · explicit pass pair
- Terrain triangle rendering · `g_term_tri` · explicit pass pair
- Visibility queue begin boundary · `g_vq_begin` · boundary (no pass duration)
- Visibility queue production · `g_vq_prod` · boundary (no pass duration)
- Stereo hidden-area mask · `g_vr_vismask` · boundary (no pass duration)

## Frame / Scene / Lighting / Direct light and occlusion — 34 IDs

- Base world lighting · `c_defer_base` · explicit pass pair
- Light tile classification · `c_defer_classify` · explicit pass pair
- Combined world lighting · `c_defer_light` · forwarded pass/label (runtime presence required)
- Local light shading · `c_defer_local` · explicit pass pair
- Deferred lighting preparation · `c_defer_prep` · boundary (no pass duration)
- Screen and probe reflection resolve · `c_defer_refl` · explicit pass pair
- Subsurface scattering vertical · `c_defer_sss` · explicit pass pair
- Subsurface scattering horizontal · `c_defer_sss_h` · explicit pass pair
- Light clusters · `c_light_clusters` · explicit pass pair
- Light volume cells · `c_light_froxel` · explicit pass pair
- Light grid · `c_light_grid` · explicit pass pair
- World-space light sampling grid · `c_light_regir` · explicit pass pair
- Light preparation · `c_lights` · explicit pass pair
- Ambient occlusion blur · `g_ao_blur` · explicit pass pair
- Ambient occlusion depth pyramid · `g_ao_depthmip` · explicit pass pair
- Ambient occlusion input · `g_ao_entry` · boundary (no pass duration)
- Ambient occlusion temporal filter · `g_ao_temporal` · explicit pass pair
- Base world lighting · `g_defer_base` · explicit pass pair
- Light tile classification · `g_defer_classify` · explicit pass pair
- Combined world lighting · `g_defer_light` · forwarded pass/label (runtime presence required)
- Local light shading · `g_defer_local` · explicit pass pair
- Deferred lighting preparation · `g_defer_prep` · boundary (no pass duration)
- Screen and probe reflection resolve · `g_defer_refl` · explicit pass pair
- Deferred lighting reconstruction · `g_defer_sr` · boundary (no pass duration)
- Subsurface scattering vertical · `g_defer_sss` · explicit pass pair
- Subsurface scattering horizontal · `g_defer_sss_h` · explicit pass pair
- Deferred lighting tail boundary · `g_defer_tail` · boundary (no pass duration)
- Ground-truth ambient occlusion · `g_gtao` · forwarded pass/label (runtime presence required)
- Ground-truth ambient occlusion half resolution · `g_gtao_half` · forwarded pass/label (runtime presence required)
- Light grid · `g_light_grid` · explicit pass pair
- Ray-traced ambient occlusion · `g_rtao` · forwarded pass/label (runtime presence required)
- Ray-traced ambient occlusion half resolution · `g_rtao_half` · forwarded pass/label (runtime presence required)
- Screen-space ambient occlusion · `g_ssao` · forwarded pass/label (runtime presence required)
- Screen-space ambient occlusion half resolution · `g_ssao_half` · forwarded pass/label (runtime presence required)

## Frame / Scene / Lighting / Global illumination / Denoise — 4 IDs

- Indirect lighting spatial denoise · `c_gi_dn_sp` · forwarded pass/label (runtime presence required)
- Indirect lighting temporal denoise · `c_gi_dn_tmp` · forwarded pass/label (runtime presence required)
- Indirect lighting spatial denoise · `g_gi_dn_sp` · forwarded pass/label (runtime presence required)
- Indirect lighting temporal denoise · `g_gi_dn_tmp` · forwarded pass/label (runtime presence required)

## Frame / Scene / Lighting / Global illumination / Reuse and cache — 21 IDs

- Indirect lighting world cache · `c_gi_cache` · explicit pass pair
- Indirect light changed-light tags · `c_gi_chgtag` · explicit pass pair
- Indirect light layer resolve · `c_gi_layer` · explicit pass pair
- Indirect lighting history reshade · `c_gi_reshade` · explicit pass pair
- Indirect lighting history reuse · `c_gi_reuse` · explicit pass pair
- Indirect light setup · `c_gi_setup` · explicit pass pair
- Indirect light tail boundary · `c_gi_tail` · explicit pass pair
- Indirect light stereo cache · `c_gi_vr_cache` · explicit pass pair
- Noise · `c_noise` · forwarded pass/label (runtime presence required)
- Indirect lighting world cache · `g_gi_cache` · explicit pass pair
- Indirect light changed-light tags · `g_gi_chgtag` · explicit pass pair
- Indirect light fork boundary · `g_gi_fork` · boundary (no pass duration)
- Indirect light previous-frame fork boundary · `g_gi_lag_fork` · boundary (no pass duration)
- Indirect light previous-frame overlap window boundary · `g_gi_lag_window` · boundary (no pass duration)
- Indirect light layer resolve · `g_gi_layer` · explicit pass pair
- Indirect lighting history reshade · `g_gi_reshade` · explicit pass pair
- Indirect lighting history reuse · `g_gi_reuse` · explicit pass pair
- Indirect light tail boundary · `g_gi_tail` · explicit pass pair
- Indirect light stereo cache · `g_gi_vr_cache` · explicit pass pair
- Indirect light overlap window boundary · `g_gi_window` · boundary (no pass duration)
- Noise · `g_noise` · forwarded pass/label (runtime presence required)

## Frame / Scene / Lighting / Global illumination / Trace and hit shading — 14 IDs

- Indirect hit lighting · `c_gi_hitlight` · explicit pass pair
- Indirect hit materials · `c_gi_hitmat` · explicit pass pair
- Indirect light hit requests · `c_gi_hitreq` · explicit pass pair
- Indirect light ray misses · `c_gi_miss` · explicit pass pair
- Indirect lighting ray trace · `c_gi_trace` · explicit pass pair
- Indirect light stereo ray trace · `c_gi_vr_trace` · explicit pass pair
- Indirect lighting ray walk · `c_gi_walk` · forwarded pass/label (runtime presence required)
- Indirect hit lighting · `g_gi_hitlight` · explicit pass pair
- Indirect hit materials · `g_gi_hitmat` · explicit pass pair
- Indirect light hit requests · `g_gi_hitreq` · explicit pass pair
- Indirect light ray misses · `g_gi_miss` · explicit pass pair
- Indirect lighting ray trace · `g_gi_trace` · explicit pass pair
- Indirect light stereo ray trace · `g_gi_vr_trace` · explicit pass pair
- Indirect lighting ray walk · `g_gi_walk` · forwarded pass/label (runtime presence required)

## Frame / Scene / Ray scene maintenance — 31 IDs

- Ray tracing object structures · `c_blas_build` · explicit pass pair
- Object structure compaction query · `c_blas_compact_query` · explicit pass pair
- Moving geometry structure refit · `c_blas_refit` · explicit pass pair
- Object structure terrain · `c_blas_terrain` · explicit pass pair
- Cluster object structure build · `c_cl_blas_build` · explicit pass pair
- Cluster cluster structure build · `c_cl_clas_build` · explicit pass pair
- Cluster partitioned scene structure · `c_cl_ptlas` · explicit pass pair
- Cluster avatar coverage · `c_cl_rig_coverage` · explicit pass pair
- Cluster ray tracing · `c_cl_rt` · forwarded pass/label (runtime presence required)
- Cluster ray tracing publish · `c_cl_rt_publish` · forwarded pass/label (runtime presence required)
- Cluster ray tracing readback · `c_cl_rt_readback` · explicit pass pair
- Cluster ray tracing selection · `c_cl_rt_select` · forwarded pass/label (runtime presence required)
- Cluster ray scene selection admission · `c_cl_rts_admit` · forwarded pass/label (runtime presence required)
- Cluster ray scene selection detail cut · `c_cl_rts_cut` · forwarded pass/label (runtime presence required)
- Cluster ray scene selection gather · `c_cl_rts_gather` · forwarded pass/label (runtime presence required)
- Cluster ray scene selection placement · `c_cl_rts_place` · forwarded pass/label (runtime presence required)
- Cluster ray scene selection reset · `c_cl_rts_reset` · explicit pass pair
- Cluster streamed object structure build · `c_cl_sblas_build` · explicit pass pair
- Cluster tier zero object structure · `c_cl_t0_blas` · forwarded pass/label (runtime presence required)
- Cluster tier zero avatar · `c_cl_t0_rig` · forwarded pass/label (runtime presence required)
- Opacity micromap bake · `c_omm_bake` · explicit pass pair
- Opacity micromap build · `c_omm_build` · explicit pass pair
- Avatar copy · `c_rig_copy` · explicit pass pair
- Ray tracing memory guard · `c_rt_guard` · explicit pass pair
- Ray tracing instances · `c_rt_instances` · explicit pass pair
- Ray tracing pose motion · `c_rt_pose_motion` · explicit pass pair
- Ray tracing upload · `c_rt_upload` · explicit pass pair
- Ray tracing usage readback · `c_rt_used_readback` · explicit pass pair
- Terrain copy · `c_terrain_copy` · explicit pass pair
- Ray tracing scene structure · `c_tlas` · explicit pass pair
- Scene structure preparation · `c_tlas_prepare` · explicit pass pair

## Frame / Scene / Reflections / Mirrors — 6 IDs

- Mirror · `c_mirror` · boundary (no pass duration)
- Mirror ray tracing · `c_mirror_rt` · explicit pass pair
- Mirror · `g_mirror` · explicit pass pair
- Mirror culling · `g_mirror_cull` · forwarded pass/label (runtime presence required)
- Mirror occlusion · `g_mirror_occl` · explicit pass pair
- Mirror ray tracing · `g_mirror_rt` · explicit pass pair

## Frame / Scene / Reflections / Probes — 32 IDs

- Reflection probe placement · `c_prb_place` · explicit pass pair
- Reflection probe scheduling · `c_prb_sched` · explicit pass pair
- Reflection probe upload · `c_prb_upload` · explicit pass pair
- Reflection probes · `p_probe` · boundary (no pass duration)
- Scheduled probe: Clear · `pr_clear` · explicit pass pair
- Scheduled probe: Cluster face rendering · `pr_cluster_face` · forwarded pass/label (runtime presence required)
- Scheduled probe: Cluster avatar culling · `pr_cluster_rigcull` · explicit pass pair
- Main visibility boundary · `pr_cull` · forwarded pass/label (runtime presence required)
- Scheduled probe: Early boundary · `pr_early` · boundary (no pass duration)
- Scheduled probe: Encoding · `pr_enc` · explicit pass pair
- Scheduled probe: Face rendering · `pr_face` · forwarded pass/label (runtime presence required)
- Scheduled probe: Face rendering sky · `pr_face_sky` · boundary (no pass duration)
- Scheduled probe: Filter · `pr_filter` · forwarded pass/label (runtime presence required)
- Scheduled probe: Geometry buffer · `pr_gbuf` · forwarded pass/label (runtime presence required)
- Scheduled probe: Light · `pr_light` · forwarded pass/label (runtime presence required)
- Scheduled probe: Mipmaps · `pr_mips` · forwarded pass/label (runtime presence required)
- Scheduled probe: Patch · `pr_patch` · explicit pass pair
- Scheduled probe: Avatar culling · `pr_rigcull` · forwarded pass/label (runtime presence required)
- Realtime probe: Ray tracing transparent · `pr_rt_alpha` · forwarded pass/label (runtime presence required)
- Realtime probe: Ray tracing culling · `pr_rt_cull` · forwarded pass/label (runtime presence required)
- Realtime probe: Ray tracing face rendering · `pr_rt_face` · forwarded pass/label (runtime presence required)
- Realtime probe: Ray tracing filter · `pr_rt_filter` · forwarded pass/label (runtime presence required)
- Realtime probe: Ray tracing geometry buffer · `pr_rt_gbuf` · forwarded pass/label (runtime presence required)
- Realtime probe: Ray tracing light · `pr_rt_light` · forwarded pass/label (runtime presence required)
- Realtime probe: Ray tracing mipmaps · `pr_rt_mips` · forwarded pass/label (runtime presence required)
- Realtime probe: Ray tracing patch · `pr_rt_patch` · explicit pass pair
- Realtime probe: Ray tracing avatar culling · `pr_rt_rigcull` · forwarded pass/label (runtime presence required)
- Realtime probe: Ray tracing ray trace · `pr_rt_trace` · forwarded pass/label (runtime presence required)
- Scheduled probe: Sky · `pr_sky` · explicit pass pair
- Scheduled probe: Sky begin boundary · `pr_sky_begin` · boundary (no pass duration)
- Scheduled probe: Sky boundary · `pr_sky_boundary` · boundary (no pass duration)
- Scheduled probe: Ray trace · `pr_trace` · forwarded pass/label (runtime presence required)

## Frame / Scene / Reflections / Ray reflections — 20 IDs

- Ray reflection resolve · `c_defer_rtrefl` · explicit pass pair
- Transparent reflection tracing · `c_defer_rtrefl_fwd` · explicit pass pair
- Transparent reflection selection · `c_defer_rtrefl_fwdsel` · explicit pass pair
- Reflection hit lighting · `c_defer_rtrefl_light` · explicit pass pair
- Reflection hit materials · `c_defer_rtrefl_mat` · explicit pass pair
- Combined-path reflection pretrace · `c_defer_rtrefl_pre` · explicit pass pair
- Reflection receiver selection · `c_defer_rtrefl_sel` · explicit pass pair
- Reflection ray tracing · `c_defer_rtrefl_trace` · explicit pass pair
- Deferred lighting ray reflection wait boundary · `c_defer_rtrefl_wait` · boundary (no pass duration)
- Ray reflection dispatch arguments copy · `c_rtrefl_args_copy` · explicit pass pair
- Ray reflection resolve · `g_defer_rtrefl` · explicit pass pair
- Transparent reflection tracing · `g_defer_rtrefl_fwd` · explicit pass pair
- Transparent reflection selection · `g_defer_rtrefl_fwdsel` · explicit pass pair
- Reflection hit lighting · `g_defer_rtrefl_light` · explicit pass pair
- Reflection hit materials · `g_defer_rtrefl_mat` · explicit pass pair
- Combined-path reflection pretrace · `g_defer_rtrefl_pre` · explicit pass pair
- Reflection receiver selection · `g_defer_rtrefl_sel` · explicit pass pair
- Reflection ray tracing · `g_defer_rtrefl_trace` · explicit pass pair
- Deferred lighting ray reflection wait boundary · `g_defer_rtrefl_wait` · boundary (no pass duration)
- Ray reflection dispatch arguments copy · `g_rtrefl_args_copy` · explicit pass pair

## Frame / Scene / Shadows / Caches and preparation — 56 IDs

- Light preparation setup · `c_light_prep_setup` · explicit pass pair
- Local visibility cache · `c_lvc` · explicit pass pair
- Local visibility cache assignment · `c_lvc_assign` · forwarded pass/label (runtime presence required)
- Local visibility cache build · `c_lvc_build` · forwarded pass/label (runtime presence required)
- Local visibility cache invalidation · `c_lvc_dirty` · forwarded pass/label (runtime presence required)
- Local visibility cache finalization · `c_lvc_finalize` · forwarded pass/label (runtime presence required)
- Local visibility cache noise · `c_lvc_noise` · explicit pass pair
- Local visibility cache planning · `c_lvc_plan` · forwarded pass/label (runtime presence required)
- Local visibility cache setup · `c_lvc_setup` · boundary (no pass duration)
- Light reservoirs emitter admission · `c_rs_em_admit` · explicit pass pair
- Light reservoirs emitter blocks · `c_rs_em_blocks` · explicit pass pair
- Light reservoirs emitter count · `c_rs_em_count` · forwarded pass/label (runtime presence required)
- Light reservoirs emitter diagnostic begin boundary · `c_rs_em_diag_begin` · boundary (no pass duration)
- Light reservoirs emitter diagnostic copy · `c_rs_em_diag_copy` · explicit pass pair
- Light reservoirs emitter discovery · `c_rs_em_discover` · explicit pass pair
- Light reservoirs emitter emitter lists · `c_rs_em_emitters` · explicit pass pair
- Light reservoirs emitter fill · `c_rs_em_fill` · forwarded pass/label (runtime presence required)
- Light reservoirs emitter input · `c_rs_em_input` · forwarded pass/label (runtime presence required)
- Light reservoirs emitter input begin boundary · `c_rs_em_input_begin` · boundary (no pass duration)
- Light reservoirs emitter long lists · `c_rs_em_long` · explicit pass pair
- Light reservoirs emitter records · `c_rs_em_records` · explicit pass pair
- Light reservoirs emitter prefix scan · `c_rs_em_scan` · forwarded pass/label (runtime presence required)
- Light reservoirs emitter short lists · `c_rs_em_short` · forwarded pass/label (runtime presence required)
- Light reservoirs emitter block sums · `c_rs_em_sums` · forwarded pass/label (runtime presence required)
- Light sampling occupancy · `c_rs_occ` · explicit pass pair
- Sun visibility cache · `c_sxc` · explicit pass pair
- Sun visibility cache readback · `c_sxc_readback` · explicit pass pair
- Sun visibility cache setup · `c_sxc_setup` · explicit pass pair
- Light preparation · `g_light_prep` · boundary (no pass duration)
- Local visibility cache · `g_lvc` · explicit pass pair
- Local visibility cache assignment · `g_lvc_assign` · forwarded pass/label (runtime presence required)
- Local visibility cache build · `g_lvc_build` · forwarded pass/label (runtime presence required)
- Local visibility cache invalidation · `g_lvc_dirty` · forwarded pass/label (runtime presence required)
- Local visibility cache finalization · `g_lvc_finalize` · forwarded pass/label (runtime presence required)
- Local visibility cache noise · `g_lvc_noise` · explicit pass pair
- Local visibility cache planning · `g_lvc_plan` · forwarded pass/label (runtime presence required)
- Local visibility cache setup · `g_lvc_setup` · boundary (no pass duration)
- Light reservoirs emitter admission · `g_rs_em_admit` · explicit pass pair
- Light reservoirs emitter blocks · `g_rs_em_blocks` · explicit pass pair
- Light reservoirs emitter count · `g_rs_em_count` · forwarded pass/label (runtime presence required)
- Light reservoirs emitter debug · `g_rs_em_debug` · boundary (no pass duration)
- Light reservoirs emitter debug begin boundary · `g_rs_em_debug_begin` · boundary (no pass duration)
- Light reservoirs emitter diagnostic begin boundary · `g_rs_em_diag_begin` · boundary (no pass duration)
- Light reservoirs emitter diagnostic copy · `g_rs_em_diag_copy` · explicit pass pair
- Light reservoirs emitter discovery · `g_rs_em_discover` · explicit pass pair
- Light reservoirs emitter emitter lists · `g_rs_em_emitters` · explicit pass pair
- Light reservoirs emitter fill · `g_rs_em_fill` · forwarded pass/label (runtime presence required)
- Light reservoirs emitter long lists · `g_rs_em_long` · explicit pass pair
- Light reservoirs emitter records · `g_rs_em_records` · explicit pass pair
- Light reservoirs emitter prefix scan · `g_rs_em_scan` · forwarded pass/label (runtime presence required)
- Light reservoirs emitter short lists · `g_rs_em_short` · forwarded pass/label (runtime presence required)
- Light reservoirs emitter block sums · `g_rs_em_sums` · forwarded pass/label (runtime presence required)
- Light sampling occupancy · `g_rs_occ` · explicit pass pair
- Sun visibility cache · `g_sxc` · explicit pass pair
- Sun visibility cache readback · `g_sxc_readback` · explicit pass pair
- Sun visibility cache setup · `g_sxc_setup` · explicit pass pair

## Frame / Scene / Shadows / Denoise — 6 IDs

- Shadow spatial denoise · `c_dn_sp` · forwarded pass/label (runtime presence required)
- Shadow surface preparation · `c_dn_surf` · explicit pass pair
- Shadow temporal denoise · `c_dn_tmp` · forwarded pass/label (runtime presence required)
- Shadow spatial denoise · `g_dn_sp` · forwarded pass/label (runtime presence required)
- Shadow surface preparation · `g_dn_surf` · explicit pass pair
- Shadow temporal denoise · `g_dn_tmp` · forwarded pass/label (runtime presence required)

## Frame / Scene / Shadows / Projector maps — 7 IDs

- Projector shadow culling · `c_proj_cull` · forwarded pass/label (runtime presence required)
- Projector shadow dynamic caster culling · `c_proj_dyncull` · forwarded pass/label (runtime presence required)
- Projector shadow records · `c_proj_records` · boundary (no pass duration)
- Projector shadows · `c_projshadow` · explicit pass pair
- Projector shadow copy · `g_proj_copy` · boundary (no pass duration)
- Projector shadow dynamic · `g_proj_dyn` · boundary (no pass duration)
- Projector shadow world geometry · `g_proj_static` · boundary (no pass duration)

## Frame / Scene / Shadows / Sample and resolve — 18 IDs

- Projector lighting resolve · `c_defer_pstoch` · explicit pass pair
- Projector receiver mask · `c_defer_pstochmask` · explicit pass pair
- Projector sample selection · `c_defer_pstochsel` · explicit pass pair
- Extra projector lighting resolve · `c_defer_pstochx` · explicit pass pair
- Extra projector sample selection · `c_defer_pstochxsel` · explicit pass pair
- Shadow visibility resolve · `c_defer_shadow` · explicit pass pair
- Shadows and light tile classification · `c_defer_shadow_cls` · explicit pass pair
- Shared shadow lighting resolve · `c_defer_shadowmerge` · explicit pass pair
- Shared shadow sample selection · `c_defer_shadowsel` · explicit pass pair
- Projector lighting resolve · `g_defer_pstoch` · explicit pass pair
- Projector receiver mask · `g_defer_pstochmask` · explicit pass pair
- Projector sample selection · `g_defer_pstochsel` · explicit pass pair
- Extra projector lighting resolve · `g_defer_pstochx` · explicit pass pair
- Extra projector sample selection · `g_defer_pstochxsel` · explicit pass pair
- Shadow visibility resolve · `g_defer_shadow` · explicit pass pair
- Shadows and light tile classification · `g_defer_shadow_cls` · explicit pass pair
- Shared shadow lighting resolve · `g_defer_shadowmerge` · explicit pass pair
- Shared shadow sample selection · `g_defer_shadowsel` · explicit pass pair

## Frame / Scene / Shadows / Sun maps — 10 IDs

- Shadow avatar culling · `c_shadow_rigcull` · explicit pass pair
- Shadow avatar preparation · `c_shadow_rigprep` · explicit pass pair
- Sun shadow maps · `c_shadows` · explicit pass pair
- Sun shadow caster lists · `c_sun_casters` · boundary (no pass duration)
- Sun shadow culling · `c_sun_cull` · forwarded pass/label (runtime presence required)
- Sun shadow dynamic caster culling · `c_sun_dyncull` · forwarded pass/label (runtime presence required)
- Sun shadow preparation · `c_sun_prep` · boundary (no pass duration)
- Sun shadow draw · `g_sun_draw` · boundary (no pass duration)
- Sun shadow overlay · `g_sun_overlay` · boundary (no pass duration)
- Sun shadow snow · `g_sun_snow` · boundary (no pass duration)

## Frame / Scene / Shadows / Visibility rays — 12 IDs

- Projector visibility rays · `c_defer_pstochvis` · explicit pass pair
- Additional visibility evaluation · `c_defer_pstochvisx` · explicit pass pair
- Extra projector visibility rays · `c_defer_pstochxvis` · explicit pass pair
- Sun visibility rays · `c_defer_shadowsun` · explicit pass pair
- Shared shadow visibility rays · `c_defer_shadowvis` · explicit pass pair
- Additional shared visibility rays · `c_defer_shadowvisx` · explicit pass pair
- Projector visibility rays · `g_defer_pstochvis` · explicit pass pair
- Additional visibility evaluation · `g_defer_pstochvisx` · explicit pass pair
- Extra projector visibility rays · `g_defer_pstochxvis` · explicit pass pair
- Sun visibility rays · `g_defer_shadowsun` · explicit pass pair
- Shared shadow visibility rays · `g_defer_shadowvis` · explicit pass pair
- Additional shared visibility rays · `g_defer_shadowvisx` · explicit pass pair

## Frame / Scene / Transparency / Moment transparency — 8 IDs

- Transparency cutoff before water · `g_p2_mb_cutoff` · explicit pass pair
- Transparency cutoff after water · `g_p2_mb_cutoff_post` · explicit pass pair
- Transparency moments before water · `g_p2_mb_moments` · explicit pass pair
- Transparency moments after water · `g_p2_mb_moments_post` · explicit pass pair
- Transparency resolve before water · `g_p2_mb_resolve` · explicit pass pair
- Transparency resolve after water · `g_p2_mb_resolve_post` · explicit pass pair
- Transparency shading before water · `g_p2_mb_shade` · explicit pass pair
- Transparency shading after water · `g_p2_mb_shade_post` · explicit pass pair

## Frame / Scene / Transparency / Split volume and front layer — 5 IDs

- Transparent front layer · `g_bs_front` · explicit pass pair
- Transparent front lighting · `g_bs_light` · explicit pass pair
- Transparent front selection · `g_bs_pick` · explicit pass pair
- Transparent volume slice debug · `g_bs_slice` · explicit pass pair
- Transparent volume lighting · `g_bs_volume` · explicit pass pair

## Frame / Scene / Transparency / Water and sorted alpha — 32 IDs

- Transparent list clear · `c_alpha_k_clear` · explicit pass pair
- Transparent sort · `c_alpha_sort` · explicit pass pair
- Transparent sort large lists · `c_alpha_sort_large` · explicit pass pair
- Particle indirect draw arguments · `c_part_indirect` · explicit pass pair
- Particle light · `c_part_light` · explicit pass pair
- Particle simulation · `c_part_sim` · explicit pass pair
- Particle sort · `c_part_sort` · explicit pass pair
- Particle upload · `c_part_upload` · explicit pass pair
- Particles · `c_particles` · explicit pass pair
- Transparent coverage · `g_alpha_covers` · explicit pass pair
- Transparent depth · `g_alpha_depth` · explicit pass pair
- Transparent list lists · `g_alpha_k_lists` · explicit pass pair
- Avatar transparent depth · `g_av_alpha_depth` · explicit pass pair
- Avatar depth copy · `g_av_depth_copy` · explicit pass pair
- Transparency barrier boundary · `g_p2_barrier` · boundary (no pass duration)
- Transparency exclusive debug · `g_p2_excl_debug` · forwarded pass/label (runtime presence required)
- Transparency particle low resolution depth · `g_p2_part_lowres_depth` · explicit pass pair
- Transparency particles · `g_p2_particles` · boundary (no pass duration)
- Transparency particles composite · `g_p2_particles_comp` · explicit pass pair
- Transparency after water avatar · `g_p2_post_rig` · forwarded pass/label (runtime presence required)
- Transparency after water world geometry · `g_p2_post_static` · forwarded pass/label (runtime presence required)
- Transparency after water world geometry avatar · `g_p2_post_static_av` · forwarded pass/label (runtime presence required)
- Transparency before water particles · `g_p2_pre_particles` · boundary (no pass duration)
- Transparency before water particles composite · `g_p2_pre_particles_comp` · explicit pass pair
- Transparency before water avatar · `g_p2_pre_rig` · forwarded pass/label (runtime presence required)
- Transparency before water world geometry · `g_p2_pre_static` · forwarded pass/label (runtime presence required)
- Transparency before water world geometry avatar · `g_p2_pre_static_av` · forwarded pass/label (runtime presence required)
- Transparency refraction exclusive · `g_p2_refract_excl` · explicit pass pair
- Transparency water · `g_p2_water` · explicit pass pair
- Particle shadow · `g_part_shadow` · explicit pass pair
- Particles · `g_particles` · explicit pass pair
- Transparent scene · `g_pass2` · boundary (no pass duration)
