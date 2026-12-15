#!/usr/bin/env python3
# Generate vk_world_shaders_spv.h, vk_fsr3_shaders_spv.h and vk_world_shaders_hash.h from the
# vkclean GLSL sources via glslc --target-env=vulkan1.3 -O. CMake runs this at build time
# (indra/newview/CMakeLists.txt, target vk_shaders) into the build tree; the headers are not
# in git. By hand: regen_world_spv.py --out-dir <dir>. Compiles are parallel and cached
# (spvbuild.py), so an edit to one shader recompiles only the variants it changes.
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))   # push_budget.py, spvbuild.py
import spvbuild

HERE = os.path.dirname(os.path.abspath(__file__))
SRC  = os.path.join(HERE, "shaders")

# Shader stages this script compiles (glslc -fshader-stage names). task / mesh (#743,
# VK_EXT_mesh_shader; the cluster LOD mesh-shader tier): SPIR-V 1.6 under vulkan1.3, so the
# same flags work; the embedded module is only used where LLCleanClusterCaps reports the tier.
STAGES = ("comp", "vert", "frag", "task", "mesh")

# (glsl file, stage, array symbol)
SHADERS = [
    ("clean_rmlui.vert", "vert", "kWorldRmlUiVertSpv"),
    ("clean_rmlui.frag", "frag", "kWorldRmlUiFragSpv"),
    ("clean_rmlui_post.vert", "vert", "kWorldRmlUiPostVertSpv"),
    ("clean_rmlui_post.frag", "frag", "kWorldRmlUiPostFragSpv"),
    ("clean_cull.comp",        "comp", "kWorldCullSpv"),
    # Hi-Z pyramid + two-phase occlusion (RenderVKOcclusion2Phase): split (P1 list) + Hi-Z test / compaction.
    ("clean_hiz.comp",         "comp", "kWorldHizSpv"),
    ("clean_occl2.comp",       "comp", "kWorldOccl2Spv"),
    ("clean_draw.vert",        "vert", "kWorldVertSpv"),
    ("clean_water.frag",       "frag", "kWorldWaterFragSpv"),
    # Opaque capture water (#36): reflection-probe faces + planar mirror; no set 2.
    ("clean_water.frag",       "frag", "kWorldWaterCapFragSpv", ["-DWATER_OPAQUE"]),
    # Water exclusion mask (invisiprims, #27): R8, sampled by clean_water.frag.
    ("clean_water_excl.frag",  "frag", "kWorldWaterExclFragSpv"),
    # The wave surface (#1020): the main view's water as a procedural camera-centred grid
    # displaced by the sea state (no vertex input; clean_sea_state.glsl), with clean_water.frag.
    ("clean_water_waves.vert", "vert", "kWorldWaterWavesVertSpv"),
    # Water interaction (#1019, LLCleanWaterFxVK): the camera-centred ripple height field.
    ("clean_water_ripple.comp", "comp", "kWorldWaterRippleSpv"),
    ("clean_sky.vert",         "vert", "kWorldSkyVertSpv"),
    ("clean_sky.frag",         "frag", "kWorldSkyFragSpv", ["-DCLEAN_SKY_MAIN"]),
    # (#819) the sky-view LUT bake (RenderVKSkyLUT; recordSkyLut)
    ("clean_sky_lut.comp",     "comp", "kWorldSkyLutSpv"),
    # (#1713) the sky-prefix LUT bake (recordSkyPrefixEyes / recordSkyPrefixMirror): the camera
    # medium's sky prefix as raw * A + B by direction, read by physkySky in every module below.
    ("clean_sky_prefix_lut.comp", "comp", "kWorldSkyPrefixLutSpv"),
    ("clean_preskin.comp",     "comp", "kWorldPreskinSpv"),
    # Rigged vertex welding (#574, RenderVKRigWeld): insert / weld / apply after the pre-skin.
    ("clean_rig_weld.comp",    "comp", "kWorldRigWeldSpv"),
    ("clean_skin_palette.comp","comp", "kWorldSkinPaletteSpv"),
    ("clean_anim.comp",        "comp", "kWorldAnimSpv"),
    ("clean_draw_rigged.vert", "vert", "kWorldRiggedVertSpv"),
    # DEPTH-ONLY VS variants (RenderVKDepthOnlyVS): the static / rigged world VS reduced to the
    # position chain (no-FS depth pipes: shadow / projector casters, the opaque pre-pass) and
    # + the alpha test's inputs (mask / alpha-depth / translucency FS pipes). Same source lines
    # as the full VS for gl_Position (invariant), so the EQUAL passes after them still match.
    ("clean_draw.vert",        "vert", "kWorldVertDepthSpv",           ["-DCLEAN_DEPTH_ONLY"]),
    ("clean_draw.vert",        "vert", "kWorldVertDepthMaskSpv",       ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK"]),
    ("clean_draw_rigged.vert", "vert", "kWorldRiggedVertDepthSpv",     ["-DCLEAN_DEPTH_ONLY"]),
    ("clean_draw_rigged.vert", "vert", "kWorldRiggedVertDepthMaskSpv", ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK"]),
    # SLIM PRE-PASS VS variants (RenderVKDepthOnlyVS twins of the normal / motion pre-pass
    # pipelines): the MASK depth flavour + the motion chain (5 / 10: clean_prepass_motion.frag,
    # deferred temporal frames) / + the normal frame (2 / 5 / 7 / 8: clean_prepass_normal.frag,
    # forward AO frames) / + both (forward temporal frames). Same gl_Position (invariant).
    ("clean_draw.vert",        "vert", "kWorldVertMotionSpv",          ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_DEPTH_MOTION", "-DCLEAN_NO_REZFX"]),
    ("clean_draw.vert",        "vert", "kWorldVertNormalSpv",          ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_DEPTH_NORMAL"]),
    ("clean_draw.vert",        "vert", "kWorldVertNormalMotionSpv",    ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_DEPTH_NORMAL", "-DCLEAN_DEPTH_MOTION"]),
    ("clean_draw_rigged.vert", "vert", "kWorldRiggedVertMotionSpv",    ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_DEPTH_MOTION"]),
    ("clean_draw_rigged.vert", "vert", "kWorldRiggedVertNormalSpv",    ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_DEPTH_NORMAL"]),
    ("clean_draw_rigged.vert", "vert", "kWorldRiggedVertNormalMotionSpv", ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_DEPTH_NORMAL", "-DCLEAN_DEPTH_MOTION"]),
    ("clean_glow.comp",         "comp", "kWorldGlowSpv"),
    ("clean_glow_combine.vert", "vert", "kWorldGlowCombineVertSpv"),
    ("clean_glow_combine.frag", "frag", "kWorldGlowCombineFragSpv"),
    ("clean_lights.comp",       "comp", "kWorldLightsSpv"),
    # Froxel light masks (RenderVKLightCulling 2): per light, its covered froxels' 256-bit masks.
    ("clean_light_froxel.comp", "comp", "kWorldLightFroxelSpv"),
    # (#869) World-space light reservoir grid (RenderVKLightGrid; clean_regir.glsl): per cell of a
    # camera clipmap, RIS light samples read by the RT reflection hits.
    ("clean_regir_build.comp",  "comp", "kWorldRegirBuildSpv"),
    ("clean_probe_sky.vert",    "vert", "kWorldProbeSkyVertSpv"),
    ("clean_probe_sky.frag",    "frag", "kWorldProbeSkyFragSpv"),
    ("clean_probe_filter.comp", "comp", "kWorldProbeFilterSpv"),
    # RenderVKProbeFormat (#565): the filter writing RGB9E5 / R11G11B10 through an r32ui
    # alias, and the BC6H encoder (format 3: scratch cube -> BC6H array / live cubes).
    ("clean_probe_filter.comp", "comp", "kWorldProbeFilterRgb9e5Spv", ["-DPROBE_PACK=1"]),
    ("clean_probe_filter.comp", "comp", "kWorldProbeFilterR11g11b10Spv", ["-DPROBE_PACK=2"]),
    ("clean_probe_bc6h.comp",   "comp", "kWorldProbeBc6hSpv"),
    ("clean_probe_cluster.comp","comp", "kWorldProbeClusterSpv"),
    # GPU-driven reflection probes (#478): placement / residency / scheduling, and the
    # capture's ring-entry camera patch.
    ("clean_probe_gpu.comp",    "comp", "kWorldProbeGpuSpv"),
    ("clean_probe_patch.comp",  "comp", "kWorldProbePatchSpv"),
    # #568 render-world frame: a region crossing's agent shift on the GPU instance rows.
    ("clean_inst_shift.comp",   "comp", "kWorldInstShiftSpv"),
    # #1033 slim vertex-shader instance records derived from the Instance rows each frame.
    ("clean_vs_inst.comp",      "comp", "kWorldVsInstSpv"),
    ("clean_selection_fg.comp", "comp", "kWorldSelectionFgSpv"),
    ("clean_select.frag",       "frag", "kWorldSelectFragSpv"),
    # Selection outline (RenderVKSelectionStyle 1, vkgfx/llcleanseloutlinevk.cpp; GunMetal-DX port):
    # the filled selection mask + tile marks, and the tile-quad edge pass over the finished frame.
    ("clean_sel_mask.frag",     "frag", "kWorldSelMaskFragSpv"),
    ("clean_sel_outline.vert",  "vert", "kWorldSelOutlineVertSpv"),
    ("clean_sel_outline.frag",  "frag", "kWorldSelOutlineFragSpv"),
    # Instant replay (vkgfx/llcleanreplayvk.cpp; GunMetal-DX port): the captured frame -> the
    # encoder's 4:2:0 input.
    ("clean_replay_nv12.comp",  "comp", "kWorldReplayNv12Spv"),
    ("clean_tonemap.frag",      "frag", "kWorldTonemapFragSpv"),
    # (#1328) the transparent avatar layer's tonemap: premultiplied HDR + coverage in, straight
    # colour + alpha out (llcleansnapmattevk.cpp).
    ("clean_tonemap.frag",      "frag", "kWorldTonemapAlphaFragSpv", ["-DTONEMAP_STRAIGHT_ALPHA"]),
    # (#820) the tonemap / grade tail baked into a 3D LUT (RenderVKTonemapLut; recordTonemapLut).
    ("clean_tonemap_lut.comp",  "comp", "kWorldTonemapLutSpv"),
    ("clean_exposure.comp",     "comp", "kWorldExposureSpv"),
    ("clean_alpha_sort.comp",   "comp", "kWorldAlphaSortSpv"),
    # Alpha sort past the single-workgroup cap (B9): multi-workgroup bitonic.
    ("clean_alpha_sort_large.comp", "comp", "kWorldAlphaSortLargeSpv"),
    # #238: 2048-draw single-workgroup variants (~20 KiB shared) for devices whose
    # maxComputeSharedMemorySize can't hold the 4096 one (~36 KiB; AMD GCN / Polaris).
    ("clean_alpha_sort.comp",       "comp", "kWorldAlphaSortSmallSmemSpv",      ["-DALPHA_SORT_MAXS=2048u"]),
    ("clean_alpha_sort_large.comp", "comp", "kWorldAlphaSortLargeSmallSmemSpv", ["-DALPHA_SORT_MAXS=2048u"]),
    # Dynamic probe faces: rigged draws culled per face by wearer bounds.
    ("clean_probe_rigcull.comp","comp", "kWorldProbeRigCullSpv"),
    # Shadow views (#564): rigged casters culled per cascade / projector tile by wearer bounds.
    ("clean_shadow_rigcull.comp","comp", "kWorldShadowRigCullSpv"),
    ("clean_sel_rig.comp",      "comp", "kWorldSelRigSpv"),
    # Show Physics Shape When Editing (#1176): each physics-shape row's draw, or an empty one.
    ("clean_phys_shape.comp",   "comp", "kWorldPhysShapeSpv"),
    ("clean_shadow_mask.frag",  "frag", "kWorldShadowMaskFragSpv"),
    ("clean_shadow_trans.frag", "frag", "kWorldShadowTransDepthFragSpv"),
    # #85 phase 2: the diffuse / specular lighting denoiser (LLCleanDenoiserVK): temporal + a-trous.
    ("clean_dn_temporal.comp",      "comp", "kWorldDnTemporalSpv"),
    ("clean_dn_atrous.comp",        "comp", "kWorldDnAtrousSpv"),
    # ... the GI instance's pair (THE NARROW AGE, clean_dn_common.glsl: AGE r32ui; no sun / split / mover record).
    ("clean_dn_temporal.comp",      "comp", "kWorldDnTemporalGiSpv", ["-DDN_AGE_NARROW"]),
    ("clean_dn_atrous.comp",        "comp", "kWorldDnAtrousGiSpv",   ["-DDN_AGE_NARROW"]),
    # #771 Phase 2 sun exposure certificates (SXC): the per-frame table maintenance kernel.
    ("clean_sun_cert.comp",         "comp", "kWorldSunCertSpv"),
    ("clean_shadow_trans.frag", "frag", "kWorldShadowTransColorFragSpv", ["-DTRANS_COLOR"]),
    ("clean_shadow_trans.frag", "frag", "kWorldShadowTransMergedFragSpv", ["-DTRANS_MERGED"]),
    # Planar-mirror occlusion-query proxy box (36 verts from gl_VertexIndex, no outputs).
    ("clean_occ_box.vert",      "vert", "kWorldOccBoxVertSpv"),
    ("clean_occ_box.frag",      "frag", "kWorldOccBoxFragSpv"),
    # (#1075) VR visibility mask: each eye's hidden-area mesh into its depth layer at the near plane.
    ("clean_vr_vismask.vert",   "vert", "kWorldVrVisMaskVertSpv"),
    # (#1594) VR space warp: a shown frame reprojected from the newest real one (LLVRSpaceWarpVK).
    ("clean_vr_spacewarp.comp", "comp", "kWorldVrSpaceWarpSpv"),
    ("clean_particle_sim.comp",      "comp", "kWorldPartSimSpv"),
    ("clean_particle_emit.comp",     "comp", "kWorldPartEmitSpv"),
    ("clean_particle_compact.comp",  "comp", "kWorldPartCompactSpv"),
    ("clean_particle_sort.comp",     "comp", "kWorldPartSortSpv"),
    ("clean_particle_indirect.comp", "comp", "kWorldPartIndirectSpv"),
    ("clean_particle.vert",          "vert", "kWorldPartVertSpv"),
    ("clean_particle.frag",          "frag", "kWorldPartFragSpv", ["-DCLEAN_MIRROR_ONLY"]),
    # Per-particle lighting (RenderVKParticleLighting 1): the compute that lights every
    # live particle once (plain + ray-query sun / projector shadows), and the main-view
    # draw VS / FS that only forward / apply its record.
    ("clean_particle_light.comp",    "comp", "kWorldPartLightSpv"),
    ("clean_particle_light.comp",    "comp", "kWorldPartLightRtSpv", ["-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=3"]),
    ("clean_particle.vert",          "vert", "kWorldPartVertLitSpv", ["-DPART_VERTEX_LIGHT"]),
    ("clean_particle.frag",          "frag", "kWorldPartFragLitSpv", ["-DPART_VERTEX_LIGHT"]),
    # Reduced-resolution particles (RenderVKParticleLowRes): farthest-depth 2x2 downsample
    # and the depth-aware (nearest-depth) upsample composite (llcleanpartlowresvk.cpp).
    ("clean_part_lowres.frag",       "frag", "kWorldPartLowResDepthFragSpv", ["-DPART_LR_DEPTH"]),
    ("clean_part_lowres.frag",       "frag", "kWorldPartLowResCompFragSpv"),
    # Particle sun-shadow casters (#39): alpha-tested depth, translucency depth / colour.
    ("clean_particle_shadow.frag",   "frag", "kWorldPartShadowFragSpv"),
    ("clean_particle_shadow.frag",   "frag", "kWorldPartShadowTransDepthFragSpv", ["-DTRANS_DEPTH"]),
    ("clean_particle_shadow.frag",   "frag", "kWorldPartShadowTransColorFragSpv", ["-DTRANS_COLOR"]),
    ("clean_particle_shadow.frag",   "frag", "kWorldPartShadowTransMergedFragSpv", ["-DTRANS_MERGED"]),
    # Post-process AA (LL RenderFSAAType 1 = FXAA, 2 = SMAA; RenderFSAASamples 0..3 = preset).
    ("fxaa.frag",            "frag", "kWorldFxaaFragSpv0", ["-DFXAA_QUALITY__PRESET=12", "-w"]),
    ("fxaa.frag",            "frag", "kWorldFxaaFragSpv1", ["-DFXAA_QUALITY__PRESET=23", "-w"]),
    ("fxaa.frag",            "frag", "kWorldFxaaFragSpv2", ["-DFXAA_QUALITY__PRESET=28", "-w"]),
    ("fxaa.frag",            "frag", "kWorldFxaaFragSpv3", ["-DFXAA_QUALITY__PRESET=39", "-w"]),
    ("smaa_edge.vert",       "vert", "kWorldSmaaEdgeVertSpv"),
    ("smaa_edge.frag",       "frag", "kWorldSmaaEdgeFragSpv0",  ["-DSMAA_PRESET_LOW"]),
    ("smaa_edge.frag",       "frag", "kWorldSmaaEdgeFragSpv1",  ["-DSMAA_PRESET_MEDIUM"]),
    ("smaa_edge.frag",       "frag", "kWorldSmaaEdgeFragSpv2",  ["-DSMAA_PRESET_HIGH"]),
    ("smaa_edge.frag",       "frag", "kWorldSmaaEdgeFragSpv3",  ["-DSMAA_PRESET_ULTRA"]),
    ("smaa_blend.vert",      "vert", "kWorldSmaaBlendVertSpv0", ["-DSMAA_PRESET_LOW"]),
    ("smaa_blend.vert",      "vert", "kWorldSmaaBlendVertSpv1", ["-DSMAA_PRESET_MEDIUM"]),
    ("smaa_blend.vert",      "vert", "kWorldSmaaBlendVertSpv2", ["-DSMAA_PRESET_HIGH"]),
    ("smaa_blend.vert",      "vert", "kWorldSmaaBlendVertSpv3", ["-DSMAA_PRESET_ULTRA"]),
    ("smaa_blend.frag",      "frag", "kWorldSmaaBlendFragSpv0", ["-DSMAA_PRESET_LOW"]),
    ("smaa_blend.frag",      "frag", "kWorldSmaaBlendFragSpv1", ["-DSMAA_PRESET_MEDIUM"]),
    ("smaa_blend.frag",      "frag", "kWorldSmaaBlendFragSpv2", ["-DSMAA_PRESET_HIGH"]),
    ("smaa_blend.frag",      "frag", "kWorldSmaaBlendFragSpv3", ["-DSMAA_PRESET_ULTRA"]),
    ("smaa_neighbor.vert",   "vert", "kWorldSmaaNeighborVertSpv"),
    ("smaa_neighbor.frag",   "frag", "kWorldSmaaNeighborFragSpv"),
    # Ray tracing foundation (LLCleanRTVK): TLAS-instance / rig-copy compute and the
    # ray-query acceptance debug views (DEV_SHADERS: kWorldRtDebugFragSpv). Only created when the RT extensions are enabled.
    ("clean_rt_instances.comp", "comp", "kWorldRtInstancesSpv"),
    ("clean_rt_omm_test.comp",  "comp", "kWorldRtOmmTestSpv"),
    ("clean_rt_omm_bake.comp",  "comp", "kWorldRtOmmBakeSpv"),
    # Ray-traced reflection-probe capture (RenderReflectionProbeDetail 3): the capture
    # cube's faces traced against the TLAS (clean_rt_surface / clean_rt_shade hit shading).
    # (#1678 rt-plan-4, step 8) the ray-traced capture faces' store: a mode of the probe kernel (clean_probe_gpu.comp
    # -DCLEAN_PROBE_SCATTER) on the capture trace layout; the faces trace and shade on the shared hit wavefront (RT PROBE)
    ("clean_probe_gpu.comp",    "comp", "kWorldProbeScatterSpv", ["-DCLEAN_PROBE_SCATTER"]),
    # Acoustics probe (#683 phase 0, AudioAcoustics): listener room rays + one occlusion
    # ray per traced sound source against the TLAS (set 0 = the RT consumer set).
    ("clean_audio_rt.comp",     "comp", "kWorldAudioRtSpv"),
    # #930: + LYING SNOW (set 2 = the weather's published snow grids, read only); used only
    # while snow lies (AudioAcousticsSnowAbsorb > 0), else the plain probe above runs.
    ("clean_audio_rt.comp",     "comp", "kWorldAudioRtSnowSpv", ["-DAC_SNOW"]),
    # GPU raster cursor pick (#702 / #704): the candidates along any ray (the main cull's
    # snapshot + HUD rows), the fragment list of their 1x1 draw (the world VS modules), and
    # the count-then-fill window narrowing between its two draw rounds.
    ("clean_pick_select.comp",  "comp", "kWorldPickSelectSpv"),
    ("clean_pick.frag",         "frag", "kWorldPickFragSpv"),
    ("clean_pick_window.comp",  "comp", "kWorldPickWindowSpv"),
    # Drawn-geometry queries (#704): normal sum / first vertex frame / screen-rect test of
    # instances' drawn slots, for the build tools.
    ("clean_pick_query.comp",   "comp", "kWorldPickQuerySpv"),
    # GPU cursor pick of particles (#481): the pick segment vs every live particle quad.
    ("clean_pick_particle.comp", "comp", "kWorldPickParticleSpv"),
    # Ray-query variants of the lit world / particle FS (ray-traced projector shadows,
    # RenderVKProjectorShadows 2). RT set at set 2 (draw layout) / set 3 (particles).
    # <GMDX> REZ EFFECTS: the lit FS twins with the Tron rez-in wireframe (gmdx_rezfx.glsl; they read
    # VK_KHR_fragment_shader_barycentric, so the renderer binds them only on a device that has it:
    # vkgfx/gmdxrezfxvk.cpp GMDXRezFx::wireModule swaps them in by module name).
    ("clean_draw.frag", "frag", "kWorldFragGbufWireSpv",   ["-DREZFX_WIRE", "-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_WEATHER_AVATAR_ONLY"]),
    ("clean_draw.frag", "frag", "kWorldFragGbufNtWireSpv", ["-DREZFX_WIRE", "-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_GBUFFER_NO_TERRAIN", "-DCLEAN_WEATHER_AVATAR_ONLY"]),
    ("clean_draw.frag", "frag", "kWorldFragGbufBlendWireSpv", ["-DREZFX_WIRE", "-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_GBUFFER_NO_TERRAIN", "-DCLEAN_GBUFFER_BLEND", "-DCLEAN_WEATHER_AVATAR_ONLY"]),
    # Reflection-probe CAPTURE FS (#829): probeCapture() constant, no probes / SSR / mirror /
    # AO / debug / glow / RezFX; plain only (FragCapRt retired: opaque probes shade in ProbeDeferRt).
    ("clean_draw.frag",     "frag", "kWorldFragCapSpv",    ["-DCLEAN_CAPTURE", "-DCLEAN_NO_REZFX"]),
    # DEFERRED PROBE CAPTURE (#833, RenderVKProbeDeferred): the probe faces' G-buffer FS (capture
    # states, a ready terrain bake at every distance, no RezFX) and the probe-resolution lighting
    # kernel (plain + ray-query E1 single alpha-mask sun ray, RT set 3).
    ("clean_draw.frag",        "frag", "kWorldFragGbufCapSpv",  ["-DCLEAN_GBUFFER", "-DCLEAN_CAPTURE_GBUF", "-DCLEAN_NO_REZFX"]),
    ("clean_probe_defer.comp", "comp", "kWorldProbeDeferSpv"),
    ("clean_probe_defer.comp", "comp", "kWorldProbeDeferRtSpv", ["-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=3"]),
    # #1147 alpha-blend cover lists (LLCleanAlphaKVK): the list pass's FS (64-bit atomics) and the
    # dirty-tile clear.
    ("clean_alpha_kvis.frag",   "frag", "kWorldAlphaKVisFragSpv"),
    ("clean_alpha_k_clear.comp", "comp", "kWorldAlphaKClearSpv"),
    # ... and the near-opaque cover pass's FS (R32_UINT key, last writer by rasterization order).
    ("clean_alpha_cover.frag",  "frag", "kWorldAlphaCoverFragSpv"),
    # Depth pre-pass: the alpha-test FS for the mask buckets (opaque buckets pre-pass with no
    # FS) and the alpha-blend depth pass's.
    # #1411 DEFERRED PLACEHOLDER TIER (LLCleanRendererVK mUpgradeJob): the lit FS family with basic
    # lighting only (clean_surface_light.glsl basicLight) -- the first frames of a cold-cache login
    # draw with these while the full ones compile.
    ("clean_draw.frag",         "frag", "kWorldFragBasicSpv",      ["-DCLEAN_BASIC"]),
    ("clean_draw.frag",         "frag", "kWorldFragBlendBasicSpv", ["-DCLEAN_BLEND_TOL", "-DCLEAN_BASIC"]),
    ("clean_prepass_mask.frag", "frag", "kWorldPrepassMaskFragSpv", ["-DCLEAN_NO_REZFX"]),
    ("clean_prepass_blend.frag", "frag", "kWorldPrepassBlendFragSpv", ["-DCLEAN_NO_REZFX"]),
    # #664: the RT terminator triangle pass (EQUAL after the pre-pass; Hanika lift of the
    # exact rasterized triangle, VK_KHR_fragment_shader_barycentric).
    ("clean_term_tri.frag", "frag", "kWorldTermTriFragSpv"),
    # SSAO + depth-aware blur (RenderDeferredSSAO) into the shared AO target; one
    # variant per storage format (the image2D format qualifier must match the view).
    ("clean_ao.comp", "comp", "kWorldAoR8Spv",  ["-DAO_FORMAT=r8"]),
    ("clean_ao.comp", "comp", "kWorldAoR16Spv", ["-DAO_FORMAT=r16f"]),
    ("clean_ao.comp", "comp", "kWorldAoR32Spv", ["-DAO_FORMAT=r32f"]),
    # #86 RAY-TRACED AO (RenderVKAOMethod 2): the AO kernel stage over the TLAS, one variant
    # per AO storage format (as clean_ao.comp); sets: AO set, draw set 1, RT set, draw set 0.
    ("clean_rtao.comp", "comp", "kWorldRtaoR8Spv",  ["-DAO_FORMAT=r8",   "-DRT_SET=2"]),
    ("clean_rtao.comp", "comp", "kWorldRtaoR16Spv", ["-DAO_FORMAT=r16f", "-DRT_SET=2"]),
    ("clean_rtao.comp", "comp", "kWorldRtaoR32Spv", ["-DAO_FORMAT=r32f", "-DRT_SET=2"]),
    # CORTAO (ARCH-18, RenderVKAOMethod = 3): prepass + 8/16-sample main pass variants
    ("clean_cortao_prepass.comp", "comp", "kWorldCortaoPreSpv",      []),
    ("clean_cortao_main.comp",    "comp", "kWorldCortao8R8Spv",      ["-DAO_FORMAT=r8",   "-DCORTAO_SAMPLES=8"]),
    ("clean_cortao_main.comp",    "comp", "kWorldCortao8R16Spv",     ["-DAO_FORMAT=r16f", "-DCORTAO_SAMPLES=8"]),
    ("clean_cortao_main.comp",    "comp", "kWorldCortao8R32Spv",     ["-DAO_FORMAT=r32f", "-DCORTAO_SAMPLES=8"]),
    ("clean_cortao_main.comp",    "comp", "kWorldCortao16R8Spv",     ["-DAO_FORMAT=r8",   "-DCORTAO_SAMPLES=16"]),
    ("clean_cortao_main.comp",    "comp", "kWorldCortao16R16Spv",    ["-DAO_FORMAT=r16f", "-DCORTAO_SAMPLES=16"]),
    ("clean_cortao_main.comp",    "comp", "kWorldCortao16R32Spv",    ["-DAO_FORMAT=r32f", "-DCORTAO_SAMPLES=16"]),
    # #648: the AO linear view-depth MIP chain (XeGTAO prefilter).
    ("clean_ao_depth.comp", "comp", "kWorldAoDepthSpv"),
    # #828 (RenderVKAODepthSPD): the same chain, 64 x 64 tile per workgroup (SPD-style).
    ("clean_ao_depth_spd.comp", "comp", "kWorldAoDepthSpdSpv"),
    # Depth + normal pre-pass FS (AO frames): opaque buckets and the mask buckets.
    ("clean_prepass_normal.frag", "frag", "kWorldPrepassNormalFragSpv"),
    ("clean_prepass_normal.frag", "frag", "kWorldPrepassNormalMaskFragSpv", ["-DPREPASS_MASK"]),
    ("clean_prepass_normal.frag", "frag", "kWorldPrepassNormalBlendFragSpv", ["-DPREPASS_BLEND"]),
    # Depth + normal + MOTION pre-pass FS (temporal #84): RG16F motion vectors at attachment 1.
    ("clean_prepass_normal.frag", "frag", "kWorldPrepassMotionFragSpv", ["-DPREPASS_MOTION"]),
    ("clean_prepass_normal.frag", "frag", "kWorldPrepassMotionMaskFragSpv", ["-DPREPASS_MOTION", "-DPREPASS_MASK"]),
    ("clean_prepass_normal.frag", "frag", "kWorldPrepassMotionBlendFragSpv", ["-DPREPASS_MOTION", "-DPREPASS_BLEND"]),
    # Depth + MOTION pre-pass FS, no normals (RenderVKPrepassDepthOnlyDeferred: deferred
    # temporal frames; the G-buffer carries the normals): motion at 0, no-history mask at 1.
    ("clean_prepass_motion.frag", "frag", "kWorldPrepassMotionOnlyFragSpv", ["-DCLEAN_NO_PREV_NORMAL"]),
    ("clean_prepass_motion.frag", "frag", "kWorldPrepassMotionOnlyMaskFragSpv", ["-DPREPASS_MASK", "-DCLEAN_NO_REZFX"]),
    # (the *Blend* flavours: RenderVKBlendOpaqueGBuffer -- the alpha lists' near-opaque texels into
    # the pre-pass, clean_blend_depth_rule.glsl; the depth-only one is kWorldPrepassBlendFragSpv)
    ("clean_prepass_motion.frag", "frag", "kWorldPrepassMotionOnlyBlendFragSpv", ["-DPREPASS_BLEND", "-DCLEAN_NO_REZFX"]),
    # Depth of field (RenderDepthOfField): LL cofF -> postDeferredF -> dofCombineF.
    ("clean_dof_cof.frag",     "frag", "kWorldDofCofFragSpv"),
    ("clean_dof_gather.frag",  "frag", "kWorldDofGatherFragSpv"),
    ("clean_dof_gather.frag",  "frag", "kWorldDofGatherShapedFragSpv", ["-DDOF_SHAPED=1"]),
    ("clean_dof_combine.frag", "frag", "kWorldDofCombineFragSpv"),
    # Lightbox final display-space effects (distortion, vignette, CVD, grain, dither, preview).
    ("clean_final.frag",       "frag", "kWorldFinalFragSpv"),
    ("clean_display_output.frag", "frag", "kWorldDisplayOutputFragSpv"),
    # RLVa @setsphere vision restriction (display space, ahead of the final pass).
    ("clean_rlv_sphere.frag",  "frag", "kWorldRlvSphereFragSpv"),
    # Lightbox HDR bloom pyramid (extract / downsample / upsample by push mode).
    ("clean_bloom.frag",       "frag", "kWorldBloomFragSpv"),
    ("clean_cross.frag",       "frag", "kWorldCrossFragSpv"),
    ("clean_lensdirt.frag",    "frag", "kWorldLensDirtFragSpv"),
    ("clean_flarestate.frag",  "frag", "kWorldFlareStateFragSpv"),
    # (perf-4k60 r2) the glow's own temporal resolve at the render resolution, on upscaler frames.
    ("clean_glow_temporal.comp", "comp", "kWorldGlowTemporalSpv"),
    # Render scale (#181): unjittered display-size depth for the display-space passes.
    ("clean_depth_up.frag",    "frag", "kWorldDepthUpFragSpv"),
    # Sharpening (#183; RenderCASSharpness): AMD RCAS on the resolved HDR scene.
    ("clean_rcas.comp",        "comp", "kWorldRcasSpv"),
    # Snapshot supersampling (#417; RenderSnapshotTemporalFrames): equal-weight running
    # mean of N jittered offscreen frames (scene + glow).
    ("clean_snap_accum.comp",  "comp", "kWorldSnapAccumSpv"),
    # Transparent avatar layer (#1328; llcleansnapmattevk.cpp): the warm-up's opaque depth, the
    # per-recording world occluder + holdout of the opaque scene, and the occluder merged into the
    # depth for the transparent layers' own holdout (VS: kWorldGlowCombineVertSpv).
    ("clean_snap_holdout.comp", "comp", "kWorldSnapWarmSpv", ["-DSNAP_WARM"]),
    ("clean_snap_holdout.comp", "comp", "kWorldSnapHoldoutSpv"),
    ("clean_snap_holdout_depth.frag", "frag", "kWorldSnapHoldoutDepthFragSpv"),
    # Live snapshots (#873; llcleansnapshotvk.h): the live frame / depth resampled to the shot
    # size (Lanczos H / V, depth), and the jittered accumulation of upscaled shots (acc / resolve).
    ("clean_snap_live.comp",   "comp", "kWorldSnapLiveHSpv",       ["-DSNAP_MODE=0"]),
    ("clean_snap_live.comp",   "comp", "kWorldSnapLiveVSpv",       ["-DSNAP_MODE=1"]),
    ("clean_snap_live.comp",   "comp", "kWorldSnapLiveHDRSpv",    ["-DSNAP_MODE=1", "-DSNAP_HDR_RGBE=1"]),
    ("clean_snap_live.comp",   "comp", "kWorldSnapLiveDepthSpv",   ["-DSNAP_MODE=2"]),
    ("clean_snap_live.comp",   "comp", "kWorldSnapLiveAccSpv",     ["-DSNAP_MODE=3"]),
    ("clean_snap_live.comp",   "comp", "kWorldSnapLiveResolveSpv", ["-DSNAP_MODE=4"]),
    ("clean_snap_live.comp",   "comp", "kWorldSnapLiveHDRResolveSpv", ["-DSNAP_MODE=4", "-DSNAP_HDR_RGBE=1"]),
    # Physical sky (RenderVKPhysicalSky, vkgfx/llcleanphysskyvk.cpp): Hillaire's transmittance,
    # multiple-scattering and sky-view lookup tables. Ported from GunMetal-DX (squeedledorf,
    # LGPL 2.1), v0.3.0 cf5f1f4.
    ("clean_physky_lut.comp",         "comp", "kWorldPhysSkyTransSpv",   ["-DPK_PASS_TRANS"]),
    ("clean_physky_lut.comp",         "comp", "kWorldPhysSkyMsSpv",      ["-DPK_PASS_MS"]),
    ("clean_physky_lut.comp",         "comp", "kWorldPhysSkyViewSpv",    ["-DPK_PASS_SKYVIEW"]),
    # God rays / volumetric sun shafts (#208; RenderVKGodRays): cascade march at reduced
    # resolution + depth-aware upsample / additive composite in pass 2a.
    ("clean_godrays.comp",            "comp", "kWorldGodRaysSpv"),
    ("clean_godrays.comp",            "comp", "kWorldGodRaysRtSpv", ["-DGODRAYS_RT", "-DRT_SET=2"]),
    ("clean_godrays_temporal.comp",   "comp", "kWorldGodRaysTemporalSpv"),
    ("clean_godrays_composite.frag",  "frag", "kWorldGodRaysCompFragSpv"),
    # God rays denoiser (#657; RenderVKGodRaysDenoise): the RT march with moving-caster
    # tracking (clean_rt_moving_caster.glsl), the RT-shadow-style temporal pass and the
    # a-trous spatial / finalize pass (shared helpers: clean_denoise_common.glsl).
    ("clean_godrays.comp",            "comp", "kWorldGodRaysRtDnSpv", ["-DGODRAYS_RT", "-DGODRAYS_TRACK_MOVERS", "-DRT_SET=2"]),
    ("clean_godrays_dn_temporal.comp","comp", "kWorldGodRaysDnTemporalSpv"),
    ("clean_godrays_atrous.comp",     "comp", "kWorldGodRaysAtrousSpv"),
    # Volumetric fog (#718; RenderVKVolumetricFog, vkgfx/llcleanvolfogvk.cpp): the froxel
    # passes (density inject, light per cell, temporal reprojection, front-to-back
    # integration) and the opaque + sky apply at the start of pass 2.
    ("clean_vol_inject.comp",         "comp", "kWorldVolInjectSpv"),
    ("clean_vol_light.comp",          "comp", "kWorldVolLightSpv"),
    # (+ ray-traced projector shadows in the fog: the RT consumer set at 3, above the own set)
    ("clean_vol_light.comp",          "comp", "kWorldVolLightRtSpv", ["-DVOL_RT", "-DRT_SET=3"]),
    ("clean_vol_temporal.comp",       "comp", "kWorldVolTemporalSpv"),
    ("clean_vol_integrate.comp",      "comp", "kWorldVolIntegrateSpv"),
    ("clean_medium_apply.comp",       "comp", "kWorldMediumApplySpv"),
    ("clean_vol_apply.frag",          "frag", "kWorldVolApplyFragSpv"),
    # (+ volumetric particles #721, RenderVKVolumetricParticles: the pool -> per-distance
    # classify + capped selection / screen-tile binning pass, before the inject)
    ("clean_vol_part.comp",           "comp", "kWorldVolPartSpv"),
    # Particle fog (#1003; RenderVKParticleFog, vkgfx/llcleanpartfogvk.cpp): fog-like particle
    # systems become dense local density bricks -- per-texture stats, bin + mass-conserving
    # splat, resolve, in-brick light grid, the noise volume, the reduced-resolution march, its
    # temporal accumulation and the composite after the froxel fog's apply in pass 2
    # (VS: kWorldGlowCombineVertSpv).
    ("clean_pfog_texstats.comp",      "comp", "kWorldPFogTexStatsSpv"),
    ("clean_pfog_bin.comp",           "comp", "kWorldPFogBinSpv"),
    ("clean_pfog_splat.comp",         "comp", "kWorldPFogSplatSpv"),
    ("clean_pfog_resolve.comp",       "comp", "kWorldPFogResolveSpv"),
    ("clean_pfog_light.comp",         "comp", "kWorldPFogLightSpv"),
    ("clean_pfog_light.comp",         "comp", "kWorldPFogLightRtSpv", ["-DPFOG_RT", "-DRT_SET=3"]),
    ("clean_pfog_noise.comp",         "comp", "kWorldPFogNoiseSpv"),
    ("clean_pfog_march.comp",         "comp", "kWorldPFogMarchSpv"),
    ("clean_pfog_temporal.comp",      "comp", "kWorldPFogTemporalSpv"),
    ("clean_pfog_composite.frag",     "frag", "kWorldPFogCompFragSpv"),
    # Volumetric sky clouds (#719; RenderVKVolumetricClouds, llcleanvolcloudsvk.cpp): the
    # tiling 3D noises (once), the EEP weather map, the cloud shadow map, the probe / mirror
    # panorama, the quarter-res partial march, its temporal reconstruction and the
    # depth-aware composite (VS: kWorldGlowCombineVertSpv).
    ("clean_vol_cloud_noise.comp",     "comp", "kWorldVolCloudNoiseBaseSpv"),
    ("clean_vol_cloud_noise.comp",     "comp", "kWorldVolCloudNoiseDetailSpv", ["-DNOISE_DETAIL"]),
    ("clean_vol_cloud_weather.comp",   "comp", "kWorldVolCloudWeatherSpv"),
    ("clean_vol_cloud_weather.comp",   "comp", "kWorldVolCloudWeatherMipSpv", ["-DWEATHER_MIP"]),
    ("clean_vol_cloud_shadowmap.comp", "comp", "kWorldVolCloudShadowSpv"),
    ("clean_vol_cloud_pano.comp",      "comp", "kWorldVolCloudPanoSpv"),
    ("clean_vol_cloud_march.comp",     "comp", "kWorldVolCloudMarchSpv"),
    ("clean_vol_cloud_temporal.comp",  "comp", "kWorldVolCloudTemporalSpv"),
    ("clean_vol_cloud_composite.frag", "frag", "kWorldVolCloudCompFragSpv"),
    # Weather (#783; WeatherEnabled, vkgfx/llcleanweathervk.cpp): the precipitation simulation +
    # visible-list compaction around the camera and its streak / flake draw in pass 2b. (The wet
    # surfaces are clean_draw.frag's weatherSurface, clean_weather_surface.glsl.)
    ("clean_weather_sim.comp",         "comp", "kWorldWeatherSimSpv"),
    ("clean_weather.vert",             "vert", "kWorldWeatherVertSpv"),
    ("clean_weather.frag",             "frag", "kWorldWeatherFragSpv"),
    # #1517 frame generation: on a frame that feeds the generator the same particles go late, into the
    # UI layer (unjittered, through the scene's own tonemap tail)
    ("clean_weather.vert",             "vert", "kWorldWeatherLateVertSpv", ["-DWEATHER_LATE"]),
    ("clean_weather.frag",             "frag", "kWorldWeatherLateFragSpv", ["-DWEATHER_LATE"]),
    # #954 the precipitation veil (opaque + sky; the fullscreen glow-combine VS): llcleanweathervk.cpp
    ("clean_weather_veil.frag",        "frag", "kWorldWeatherVeilFragSpv"),
    # M2 persistent snow: the cover grid's integration and the moving objects' own snow
    # (clean_weather_snow.comp; RenderVKWeatherSnowCover / RenderVKWeatherSnowMovers).
    ("clean_weather.vert",             "vert", "kWorldWeatherSplashVertSpv", ["-DWEATHER_SPLASH"]),
    ("clean_weather.frag",             "frag", "kWorldWeatherSplashFragSpv", ["-DWEATHER_SPLASH"]),
    ("clean_weather_snow.comp",        "comp", "kWorldWeatherSnowCoverSpv"),
    ("clean_weather_snow.comp",        "comp", "kWorldWeatherSnowInstSpv", ["-DWX_SNOW_INST"]),
    # M3: the avatars' own snow + their footprints' stamp list, the stamps; the snow surface
    # mesh's build (one compute) and its draw (G-buffer + the sun cascades' depth-only VS).
    ("clean_weather_snow.comp",        "comp", "kWorldWeatherSnowAvatarSpv", ["-DWX_SNOW_AVATAR"]),
    ("clean_weather_snow.comp",        "comp", "kWorldWeatherSnowStampSpv", ["-DWX_SNOW_STAMP"]),
    # M5 mover tracks: the berm gather after the cover pass (the displaced share of what the presses removed).
    ("clean_weather_snow.comp",        "comp", "kWorldWeatherSnowBermSpv", ["-DWX_SNOW_BERM"]),
    ("clean_weather_snow.comp",        "comp", "kWorldWeatherSnowRingSpv", ["-DWX_SNOW_RING"]),
    # #901 per-avatar shelter maps (clean_weather_shelter.comp; llcleanweathervk_shelter.cpp): the
    # layers' frames + per-slot rows, the work list from the main cull's candidates, the due tiles'
    # clear, the top-down raster of the avatars' skinned / worn geometry, the atlas publish.
    ("clean_weather_shelter.comp",     "comp", "kWorldWeatherShelterPrepSpv", ["-DWX_SH_PREP"]),
    ("clean_weather_shelter.comp",     "comp", "kWorldWeatherShelterFilterSpv", ["-DWX_SH_FILTER"]),
    ("clean_weather_shelter.comp",     "comp", "kWorldWeatherShelterClearSpv", ["-DWX_SH_CLEAR"]),
    ("clean_weather_shelter.comp",     "comp", "kWorldWeatherShelterRasterSpv", ["-DWX_SH_RASTER"]),
    ("clean_weather_shelter.comp",     "comp", "kWorldWeatherShelterPublishSpv", ["-DWX_SH_PUBLISH"]),
    ("clean_weather_shelter.comp",     "comp", "kWorldWeatherShelterMeshSpv", ["-DWX_SH_MESH"]),
    # #901 rest-pose accumulation (clean_weather_accum.comp; llcleanweathervk_accum.cpp): the shelter
    # layout, after the shelter chain.
    ("clean_weather_accum.comp",       "comp", "kWorldWeatherAccumPrepSpv", ["-DWX_AC_PREP"]),
    ("clean_weather_accum.comp",       "comp", "kWorldWeatherAccumSpv", ["-DWX_AC_ACCUM"]),
    ("clean_weather_accum.comp",       "comp", "kWorldWeatherAccumStageSpv", ["-DWX_AC_STAGE"]),
    ("clean_weather_accum.comp",       "comp", "kWorldWeatherAccumResolveSpv", ["-DWX_AC_RESOLVE"]),
    # #901 / #909 follow-up: the CLUSTER LOD avatars in the shelter maps and the grids (the skinned
    # arena; layout {draw set 0, shelter set, cluster set}: llcleanweathervk_shelter.cpp
    # ensureShelterCluster).
    ("clean_weather_shelter.comp",     "comp", "kWorldWeatherShelterClFilterSpv", ["-DWX_SH_CL_FILTER"]),
    ("clean_weather_shelter.comp",     "comp", "kWorldWeatherShelterClRasterSpv", ["-DWX_SH_CL_RASTER"]),
    ("clean_weather_accum.comp",       "comp", "kWorldWeatherAccumClSpv", ["-DWX_AC_ACCUM_CL"]),
    ("clean_weather_snowmesh.comp",    "comp", "kWorldWeatherSnowMeshSpv"),
    ("clean_weather_snowmesh.vert",    "vert", "kWorldWeatherSnowMeshVertSpv"),
    ("clean_weather_snowmesh.vert",    "vert", "kWorldWeatherSnowMeshDepthSpv", ["-DWX_MESH_DEPTH"]),
    ("clean_weather_snowmesh.frag",    "frag", "kWorldWeatherSnowMeshFragSpv"),
    # Its DEPTH PRE-PASS twins (RenderVKWeatherSnowMeshPrepass): one per pre-pass attachment set
    # (LLCleanRendererVK mPreDescCl: depth only, + AO normal, + normal / motion / no-history,
    # motion / no-history only).
    ("clean_weather_snowmesh.frag",    "frag", "kWorldWeatherSnowMeshPre0Spv", ["-DWX_MESH_PRE=0"]),
    ("clean_weather_snowmesh.frag",    "frag", "kWorldWeatherSnowMeshPre1Spv", ["-DWX_MESH_PRE=1"]),
    ("clean_weather_snowmesh.frag",    "frag", "kWorldWeatherSnowMeshPre2Spv", ["-DWX_MESH_PRE=2"]),
    ("clean_weather_snowmesh.frag",    "frag", "kWorldWeatherSnowMeshPre3Spv", ["-DWX_MESH_PRE=3"]),
    # #1496 THE TILE CACHE (RenderVKWeatherSnowMeshTiles): the camera-free tile build (scan / vertices /
    # band / cells), its plan / compaction / cull kernels, and the draws' tile-mode VS / FS twins (the LOD
    # from the live camera; the FS's per-fragment band / fade culls). The avatar snow mesh keeps the above.
    ("clean_weather_snowmesh.comp",    "comp", "kWorldWeatherSnowMeshTilesSpv", ["-DWX_MESH_TILES"]),
    ("clean_weather_snowmesh_tiles.comp", "comp", "kWorldWeatherSnowMeshTileMgrSpv"),
    ("clean_weather_snowmesh.vert",    "vert", "kWorldWeatherSnowMeshTileVertSpv", ["-DWX_MESH_TILES"]),
    ("clean_weather_snowmesh.vert",    "vert", "kWorldWeatherSnowMeshTileDepthSpv", ["-DWX_MESH_TILES", "-DWX_MESH_DEPTH"]),
    ("clean_weather_snowmesh.frag",    "frag", "kWorldWeatherSnowMeshTileFragSpv", ["-DWX_MESH_TILES"]),
    ("clean_weather_snowmesh.frag",    "frag", "kWorldWeatherSnowMeshTilePre0Spv", ["-DWX_MESH_TILES", "-DWX_MESH_PRE=0"]),
    ("clean_weather_snowmesh.frag",    "frag", "kWorldWeatherSnowMeshTilePre1Spv", ["-DWX_MESH_TILES", "-DWX_MESH_PRE=1"]),
    ("clean_weather_snowmesh.frag",    "frag", "kWorldWeatherSnowMeshTilePre2Spv", ["-DWX_MESH_TILES", "-DWX_MESH_PRE=2"]),
    ("clean_weather_snowmesh.frag",    "frag", "kWorldWeatherSnowMeshTilePre3Spv", ["-DWX_MESH_TILES", "-DWX_MESH_PRE=3"]),
    # M4 run-off: the flow build (clean_weather_runoff.comp, one pipeline, a pass per push),
    # the drips' spawn kernel and the streams' ribbon draw.
    ("clean_weather_runoff.comp",      "comp", "kWorldWeatherRunoffSpv"),
    ("clean_weather_sim.comp",         "comp", "kWorldWeatherRunoffSpawnSpv", ["-DWX_RUNOFF_SPAWN"]),
    ("clean_weather.vert",             "vert", "kWorldWeatherStreamVertSpv", ["-DWEATHER_STREAM"]),
    ("clean_weather.frag",             "frag", "kWorldWeatherStreamFragSpv", ["-DWEATHER_STREAM"]),
    # Motion blur (#118; RenderVKMotionBlur): velocity + TileMax, NeighborMax, the
    # reconstruction gather and its write-back into the render-size scene (before TAA / FSR).
    ("clean_mblur_tile.comp",         "comp", "kWorldMblurTileSpv"),
    ("clean_mblur_neighbor.comp",     "comp", "kWorldMblurNeighborSpv"),
    ("clean_mblur_recon.comp",        "comp", "kWorldMblurReconSpv"),
    ("clean_mblur_writeback.frag",    "frag", "kWorldMblurWritebackFragSpv"),
    # Opaque variable-rate shading (VRS tier 2; RenderVKOpaqueShadingRate): the rate image.
    ("clean_vrs_rate.comp",           "comp", "kWorldVrsRateSpv"),
    # #1137: its layered-stereo twin (VR, N > 1 views only): 2D-array inputs + the foveation map.
    ("clean_vrs_rate.comp",           "comp", "kWorldVrsRateStereoSpv", ["-DCLEAN_VRS_STEREO"]),
    # Deferred lighting: pass 1b's G-buffer variant of the lit FS
    # (EQUAL after the pre-pass, decode + pack) and the compute that lights it.
    # Static weather runs in clean_weather_gbuf.comp when active; avatar weather & rezfx bind lazy twins.
    ("clean_draw.frag",               "frag", "kWorldFragGbufSpv", ["-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_NO_WEATHER", "-DCLEAN_NO_REZFX"]),
    # G-buffer terrain split (RenderVKGbufTerrainSplit): the terrain-free FS (buckets 0 1 6 7)
    # with the VS that collapses terrain draws, and the terrain-only FS (the cull's terrain
    # list; hex tiling as specialization constant 2).
    ("clean_draw.frag",  "frag", "kWorldFragGbufNtSpv",   ["-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_GBUFFER_NO_TERRAIN", "-DCLEAN_NO_WEATHER", "-DCLEAN_NO_REZFX"]),
    ("clean_draw.frag",  "frag", "kWorldFragGbufTerrSpv", ["-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_GBUFFER_TERRAIN", "-DCLEAN_NO_WEATHER", "-DCLEAN_NO_REZFX"]),
    # G-buffer blend draws (RenderVKBlendOpaqueGBuffer): the alpha lists' near-opaque texels, EQUAL
    # after the alpha-blend depth pre-pass (terrain never blends: the terrain-free build).
    ("clean_draw.frag", "frag", "kWorldFragGbufBlendSpv", ["-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_GBUFFER_NO_TERRAIN", "-DCLEAN_GBUFFER_BLEND", "-DCLEAN_NO_WEATHER", "-DCLEAN_NO_REZFX"]),
    # Slim G-buffer VS (RenderVKGbufSlimVS): only what the G-buffer FS reads (no previous-frame
    # pose, no pick outputs); same gl_Position source lines (invariant). + the split's
    # terrain-collapsing twin.
    ("clean_draw.vert",        "vert", "kWorldVertGbufSpv",          ["-DCLEAN_GBUFFER_VS", "-DCLEAN_NO_REZFX"]),
    ("clean_draw.vert",        "vert", "kWorldVertGbufSkipTerrSpv",  ["-DCLEAN_GBUFFER_VS", "-DCLEAN_VS_SKIP_TERRAIN", "-DCLEAN_NO_REZFX"]),
    ("clean_draw_rigged.vert", "vert", "kWorldRiggedVertGbufSpv",    ["-DCLEAN_GBUFFER_VS"]),
    # Terrain bake (#811, RenderVKTerrainBake): the per-region bake compute, the slim bake-only
    # terrain G-buffer FS, and the terrain list's two VS sides (1: live terrain FS -- drops the
    # patches the bake covers; 2: bake-only FS -- keeps only those).
    ("clean_terrain_bake.comp", "comp", "kWorldTerrainBakeSpv"),
    # Distant horizon region LODs (Layer 1 terrain/water, Layer 2 voxelizer + meshes, distant shadows).
    ("clean_horizon_cull.comp",          "comp", "kWorldHorizonCullSpv"),
    ("clean_horizon_terrain.vert",       "vert", "kWorldHorizonTerrVertSpv"),
    ("clean_horizon_terrain.frag",       "frag", "kWorldHorizonTerrFragSpv"),
    ("clean_horizon_terrain.frag",       "frag", "kWorldHorizonTerrMotionFragSpv", ["-DCLEAN_HORIZON_MOTION"]),
    ("clean_horizon_vox_cull.comp",      "comp", "kWorldHorizonVoxCullSpv"),
    ("clean_horizon_vox_compact.comp",   "comp", "kWorldHorizonVoxCompactSpv"),
    ("clean_horizon_tile_bake.comp",     "comp", "kWorldHorizonTileBakeSpv"),
    ("clean_horizon_mesh.vert",          "vert", "kWorldHorizonMeshVertSpv"),
    ("clean_horizon_mesh.frag",          "frag", "kWorldHorizonMeshFragSpv"),
    ("clean_horizon_mesh.frag",          "frag", "kWorldHorizonMeshMotionFragSpv", ["-DCLEAN_HORIZON_MOTION"]),
    ("clean_horizon_foliage.vert",       "vert", "kWorldHorizonFoliageVertSpv"),
    ("clean_horizon_foliage.frag",       "frag", "kWorldHorizonFoliageFragSpv"),
    ("clean_horizon_foliage.frag",       "frag", "kWorldHorizonFoliageMotionFragSpv", ["-DCLEAN_HORIZON_MOTION"]),
    ("clean_horizon_shadow_terr.vert",   "vert", "kWorldHorizonShadowTerrVertSpv"),
    ("clean_horizon_shadow_mesh.vert",   "vert", "kWorldHorizonShadowMeshVertSpv"),
    ("clean_horizon_shadow_foliage.vert","vert", "kWorldHorizonShadowFoliageVertSpv"),
    ("clean_horizon_shadow_foliage.frag","frag", "kWorldHorizonShadowFoliageFragSpv"),
    ("clean_draw.frag",  "frag", "kWorldFragGbufTerrBakeSpv", ["-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_GBUFFER_TERRAIN_BAKE", "-DCLEAN_NO_WEATHER", "-DCLEAN_NO_REZFX"]),
    ("clean_draw.vert",  "vert", "kWorldVertGbufTerrLiveSpv", ["-DCLEAN_GBUFFER_VS", "-DCLEAN_VS_TERRAIN_SIDE=1", "-DCLEAN_NO_REZFX"]),
    ("clean_draw.vert",  "vert", "kWorldVertGbufTerrBakeSpv", ["-DCLEAN_GBUFFER_VS", "-DCLEAN_VS_TERRAIN_SIDE=2", "-DCLEAN_NO_REZFX"]),
    # #1411 AuxBase's startup placeholder: basic lighting (clean_surface_light.glsl basicLight, 8x8, no local lights).
    # (The deferred uber kernel, kWorldDeferredLightSpv, is retired -- replaced by kWorldDeferAuxBaseSpv + kWorldDeferAuxLocalSpv.)
    ("clean_deferred_light.comp",     "comp", "kWorldDeferBasicSpv", ["-DCLEAN_DEFER_BASIC"]),
    # Split deferred lighting (the main view's only lighting, #1713): shadow resolve -> visibility buffer,
    # reflection resolve -> reflection buffer, then the feature split's BASE + LOCAL (below; the plain
    # combine, pass 3, is retired).
    ("clean_deferred_light.comp",     "comp", "kWorldDeferShadowSpv",     ["-DCLEAN_DEFER_PASS=1"]),
    # The reflections: half resolution per 2 x 2 block, + the sharp pixels (the only path: rt-plan-2 deleted pass 2).
    ("clean_deferred_light.comp",     "comp", "kWorldDeferReflectHalfSpv",  ["-DCLEAN_DEFER_PASS=4"]),
    ("clean_deferred_light.comp",     "comp", "kWorldDeferReflectSharpSpv", ["-DCLEAN_DEFER_PASS=5"]),
    # Light grid (RenderVKLightCulling 1): the per-16x16-tile light masks the uber kernel walks.
    ("clean_deferred_light.comp",     "comp", "kWorldLightGridSpv",         ["-DCLEAN_DEFER_PASS=6"]),
    # Feature split (#827, the split's lighting step): BASE (no local lights) +
    # LOCAL (local lights over the listed tiles) + the tile classification (grid build + tile list).
    ("clean_deferred_light.comp",     "comp", "kWorldDeferBaseSpv",      ["-DCLEAN_DEFER_PASS=7"]),
    ("clean_deferred_light.comp",     "comp", "kWorldDeferLocalSpv",     ["-DCLEAN_DEFER_PASS=8"]),
    # Skin subsurface scattering (RenderVKSkinSSS): pass 17 on the split layout, after the lighting --
    # separable: the horizontal pass, then the vertical one (CLEAN_SSS_VERTICAL) onto the lit output.
    ("clean_deferred_light.comp",     "comp", "kWorldDeferSkinSssSpv",      ["-DCLEAN_DEFER_PASS=17"]),
    ("clean_deferred_light.comp",     "comp", "kWorldDeferSkinSssVSpv",     ["-DCLEAN_DEFER_PASS=17", "-DCLEAN_SSS_VERTICAL"]),
    ("clean_deferred_light.comp",     "comp", "kWorldDeferTileClassifySpv", ["-DCLEAN_DEFER_PASS=9"]),
    # #831 (RenderVKDeferClassifyFused): the shadow resolve with the tile classification as its prologue.
    ("clean_deferred_light.comp",     "comp", "kWorldDeferShadowClassifySpv", ["-DCLEAN_DEFER_PASS=10"]),
    # #859 (RenderVKRTReflections 1): hybrid RT reflections -- the trace over the RT tile list
    # (RT set 4) and its resolve (glossy filter + splice) between REFLECT and BASE / COMBINE; the
    # forward / water layer's reflections (RT set 4). (#1713: the uber frames' pre-trace, pass 12, is retired.)
    # #859 perf (RenderVKRTReflectionsRayList): the RAY LIST -- the per-tile ray selection (pass 16,
    # no trace) appends the rays, the list trace (pass 11 -DCLEAN_RT_LIST) runs one lane per ray.
    ("clean_deferred_light.comp",     "comp", "kWorldDeferRtSelectSpv",    ["-DCLEAN_DEFER_PASS=16"]),
    # (#1036, RenderVKRTReflectionsShadeSplit) the list trace as TRACE / MAT / LIGHT over per-ray records.
    ("clean_deferred_light.comp",     "comp", "kWorldDeferRtSplitTraceSpv", ["-DCLEAN_DEFER_PASS=11", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_RT_LIST", "-DCLEAN_RT_STAGE=1"]),
    # (#1039) the visibility queue's walk kernel every consumer's requests run through
    # (#87) the ray-traced GI trace (RenderVKGI; clean_gi_common.glsl): pass 11's layout + hit shading.
    # (#87 GI-4) the GI radiance cache's resolve (RenderVKGICache): the GI trace's layout, one slot per lane.
    ("clean_deferred_light.comp",     "comp", "kWorldDeferGiResolveSpv", ["-DCLEAN_DEFER_PASS=11", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_GI_TRACE", "-DCLEAN_GI_RESOLVE"]),
    # ((#1713 A7) the GI layer receivers -- RenderVKGILayerFill -- ride the shared hit wavefront: the GI split's TRACE in
    #  layer mode, the shared stages, CHG-TAG's layer finish; the fused GI LAYER kernel is gone)
    # (#1139, SlipstreamVRGI) VR GI, the world-cache tier: traces on the shared split GI wavefront (GIX_VR_CACHE)
    # and the split's stereo BASE reads the cache per eye (#1713). Created only in a stereo session (llcleangivk.cpp):
    # the desktop binds none.
    ("clean_deferred_light.comp",     "comp", "kWorldDeferBaseGiVrSpv", ["-DCLEAN_DEFER_PASS=7", "-DCLEAN_GI_STEREO_READ"]),
    # (#1031, GI split) the GI trace as stages over per-texel records (clean_deferred_light.comp
    # THE GI KERNEL SPLIT): the walk, the hit shading, the reservoir reuse (+ its TAIL mode), the re-shade.
    ("clean_deferred_light.comp",     "comp", "kWorldDeferGiSplitTraceSpv",   ["-DCLEAN_DEFER_PASS=11", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_GI_TRACE", "-DCLEAN_GI_STAGE=1"]),
    ("clean_deferred_light.comp",     "comp", "kWorldDeferGiSplitReuseSpv",   ["-DCLEAN_DEFER_PASS=11", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_GI_TRACE", "-DCLEAN_GI_STAGE=3"]),
    ("clean_deferred_light.comp",     "comp", "kWorldDeferGiSplitReshadeSpv",["-DCLEAN_DEFER_PASS=11", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_GI_TRACE", "-DCLEAN_GI_STAGE=4"]),
    # (#1039) CHG-TAG: the reservoirs' changed / hot-light tags REUSE's taps read (while lights changed; bits 0-2,
    # in the light prep ahead of the lighting -- bit 3, the fresh hit's, is set by HIT-LIGHT / SHADE)
    ("clean_deferred_light.comp",     "comp", "kWorldDeferGiSplitChgTagSpv", ["-DCLEAN_DEFER_PASS=11", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_GI_TRACE", "-DCLEAN_GI_STAGE=9"]),
    # #860 (RenderVKRTMirrors): the hero mirror image ray traced (pass 12's layout + set 4: the image).
    ("clean_deferred_light.comp",     "comp", "kWorldDeferRtResolveSpv",  ["-DCLEAN_DEFER_PASS=13"]),
    # (#1678 rt-plan-4, step 6) RT FRONT's RESOLVE (pass 14, no ray query): the front blend / water layer's reflection, GI
    # and light, resolved over the same-layer 3 x 3 and their histories. The layer and its rays run on the shared hit
    # wavefront (RT TRACE's front modes + the shared stages): the fused RT FORWARD (575k) and its tile selection are gone.
    ("clean_deferred_light.comp",     "comp", "kWorldDeferRtFrontSpv",    ["-DCLEAN_DEFER_PASS=14", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4"]),
    # (#1031) the generic shadow core split (THE SHADOW CORE SPLIT): SELECT (the sample list + its gate -> per-texel
    # descriptors, no ray; plain and merged), SUNVIS (merged: the sun channel), VIS (the light samples' walks ->
    # visibilities) and SHADE (terms x visibilities, no ray) -- VIS / SHADE carry no sun and serve both passes.
    # (The fused pass-15 shadow/projector fallbacks are retired.)
    ("clean_deferred_light.comp",     "comp", "kWorldDeferProjStochSelectSpv",   ["-DCLEAN_DEFER_PASS=15", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_SHADOW_CORE", "-DCLEAN_SHADOW_STAGE=1"]),
    ("clean_deferred_light.comp",     "comp", "kWorldDeferShadowMergeSelectSpv", ["-DCLEAN_DEFER_PASS=15", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_SHADOW_MERGE", "-DCLEAN_SHADOW_CORE", "-DCLEAN_SHADOW_STAGE=1"]),
    # (RenderVKProjStochasticSamples / RenderVKProjStochasticAdaptiveSamples 5-16) the HIGH-K SELECT, plain and merged:
    # streams 4..15 + exact candidates 5..16 in shared memory (the K <= 4 SELECT above keeps neither)
    ("clean_deferred_light.comp",     "comp", "kWorldDeferProjStochSelectHkSpv",   ["-DCLEAN_DEFER_PASS=15", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_SHADOW_CORE", "-DCLEAN_SHADOW_STAGE=1", "-DPDN_HIGH_K"]),
    ("clean_deferred_light.comp",     "comp", "kWorldDeferShadowMergeSelectHkSpv", ["-DCLEAN_DEFER_PASS=15", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_SHADOW_MERGE", "-DCLEAN_SHADOW_CORE", "-DCLEAN_SHADOW_STAGE=1", "-DPDN_HIGH_K"]),
    ("clean_deferred_light.comp",     "comp", "kWorldDeferShadowMergeSunVisSpv", ["-DCLEAN_DEFER_PASS=15", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_SHADOW_MERGE", "-DCLEAN_SHADOW_CORE", "-DCLEAN_SHADOW_STAGE=4"]),
    ("clean_deferred_light.comp",     "comp", "kWorldDeferShadowSplitVisSpv",    ["-DCLEAN_DEFER_PASS=15", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_SHADOW_CORE", "-DCLEAN_SHADOW_STAGE=3"]),
    # (#1031, RenderVKShadowIsoLod) the two walk kernels with the isotropic alpha-test LOD (no footprint path)
    ("clean_deferred_light.comp",     "comp", "kWorldDeferShadowMergeSunVisIsoSpv", ["-DCLEAN_DEFER_PASS=15", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_SHADOW_MERGE", "-DCLEAN_SHADOW_CORE", "-DCLEAN_SHADOW_STAGE=4", "-DCLEAN_SHADOW_ISO_LOD"]),
    ("clean_deferred_light.comp",     "comp", "kWorldDeferShadowSplitVisIsoSpv",    ["-DCLEAN_DEFER_PASS=15", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_SHADOW_CORE", "-DCLEAN_SHADOW_STAGE=3", "-DCLEAN_SHADOW_ISO_LOD"]),
    # (LVC stage 3, RenderVKShadowReachMap) the reach maps' maintenance kernel (assign / dirty / plan / build / finalize)
    ("clean_deferred_light.comp",     "comp", "kWorldDeferLvcBuildSpv", ["-DCLEAN_DEFER_PASS=15", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_LVC_BUILD"]),
    ("clean_deferred_light.comp",     "comp", "kWorldDeferShadowSplitShadeSpv",  ["-DCLEAN_DEFER_PASS=15", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_SHADOW_CORE", "-DCLEAN_SHADOW_STAGE=2"]),
    # (RenderVKProjStochasticAdaptive) THE NEEDS-RAYS MASK + the adaptive tile list (no ray; the split core's layout)
    ("clean_deferred_light.comp",     "comp", "kWorldDeferShadowSplitMaskSpv",   ["-DCLEAN_DEFER_PASS=15", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_SHADOW_CORE", "-DCLEAN_SHADOW_STAGE=5"]),
    # (#91 / #869) the emissive triangle lights (RenderVKReSTIREmissive): pass 15's layout, before it.
    ("clean_deferred_light.comp",     "comp", "kWorldDeferRsEmissiveSpv", ["-DCLEAN_DEFER_PASS=15", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_RS_EMISSIVE_BUILD"]),
    # GPU block-compression encoder for sampled textures (RenderVKTextureCompression, #263):
    # BC1 / BC3 / BC4 / BC5 / BC7 (fast + HQ) and the BC -> RGBA8 decode copy, by push mode.
    ("clean_texenc.comp",             "comp", "kWorldTexEncSpv"),
    # Avatar mask (#549, vkgfx/llcelshadevk.cpp): the avatar-id pass FS (opaque / mask draws
    # EQUAL, alpha-blend hair LEQUAL + alpha threshold), the static buckets' worn-attachment
    # compaction, and the id target's display-res resolve (FX) / debug view.
    ("clean_avatar_id.frag",          "frag", "kWorldAvatarIdFragSpv"),
    ("clean_avatar_id.frag",          "frag", "kWorldAvatarIdAlphaFragSpv", ["-DID_ALPHA"]),
    ("clean_cel_filter.comp",         "comp", "kWorldCelFilterSpv"),
    ("clean_avatar_id_view.frag",     "frag", "kWorldAvatarIdResolveFragSpv", ["-DID_RESOLVE"]),
    ("clean_avatar_id_view.frag",     "frag", "kWorldAvatarIdDebugFragSpv"),
    # Cel shading outlines (#550): id / depth / crease edges into the render-res scene HDR.
    ("clean_cel_outline.frag",        "frag", "kWorldCelOutlineFragSpv"),
    # CLUSTER LOD selection / emission (#745, vkgfx/llcleanclusterselectvk.cpp): per-view cut
    # selection + culling + draw records, the per-view finalize (counts, dispatch / task args),
    # the cluster VS per MDI raster tier (1 uint8 indexed, 0 vertex pulling), the mesh-shader
    # tier's task + mesh stages, the G-buffer FS without the pre-pass EQUAL assumption (the
    # cluster draws write their own depth) and the debug-view G-buffer FS.
    ("clean_draw.vert", "vert", "kWorldClusterOverlayFullVertSpv", ["-DCLEAN_CLUSTER", "-DCLEAN_CLUSTER_PULL", "-DCLEAN_CLUSTER_OVERLAY"]),
    ("clean_avatar_id.frag", "frag", "kWorldClusterAvatarIdSpv", ["-DID_ALPHA", "-DID_CLUSTER"]),
    ("clean_cluster_selection.comp", "comp", "kWorldClusterSelectionSpv"),
    ("clean_cluster_selection.vert", "vert", "kWorldClusterSelectionVertSpv"),
    ("clean_sel_mask.frag", "frag", "kWorldClusterSelectionMaskSpv", ["-DSEL_MASK_SET=3"]),
    ("clean_cluster_select.comp",          "comp", "kWorldClusterSelectSpv"),
    ("clean_cluster_select_finalize.comp", "comp", "kWorldClusterFinalizeSpv"),
    ("clean_draw.vert",                    "vert", "kWorldClusterVertU8Spv",   ["-DCLEAN_CLUSTER"]),
    ("clean_draw.vert",                    "vert", "kWorldClusterVertPullSpv", ["-DCLEAN_CLUSTER", "-DCLEAN_CLUSTER_PULL"]),
    ("clean_cluster_draw.task",            "task", "kWorldClusterTaskSpv"),
    ("clean_cluster_draw.mesh",            "mesh", "kWorldClusterMeshSpv"),
    # RenderVKDepthOnlyVS: the cluster tiers' depth passes (pre-pass, sun / projector, alpha-blend
    # depth, translucency) all alpha-test, so the MASK depth flavour only (task stage shared).
    ("clean_draw.vert",                    "vert", "kWorldClusterVertU8DepthSpv",   ["-DCLEAN_CLUSTER", "-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK"]),
    ("clean_draw.vert",                    "vert", "kWorldClusterVertPullDepthSpv", ["-DCLEAN_CLUSTER", "-DCLEAN_CLUSTER_PULL", "-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK"]),
    ("clean_cluster_draw.mesh",            "mesh", "kWorldClusterMeshDepthSpv",     ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK"]),
    # ... and the slim pre-pass flavours (the normal / motion / normal + motion pre-pass twins).
    ("clean_draw.vert",                    "vert", "kWorldClusterVertU8MotionSpv",         ["-DCLEAN_CLUSTER", "-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_DEPTH_MOTION"]),
    ("clean_draw.vert",                    "vert", "kWorldClusterVertU8NormalSpv",         ["-DCLEAN_CLUSTER", "-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_DEPTH_NORMAL"]),
    ("clean_draw.vert",                    "vert", "kWorldClusterVertU8NormalMotionSpv",   ["-DCLEAN_CLUSTER", "-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_DEPTH_NORMAL", "-DCLEAN_DEPTH_MOTION"]),
    ("clean_draw.vert",                    "vert", "kWorldClusterVertPullMotionSpv",       ["-DCLEAN_CLUSTER", "-DCLEAN_CLUSTER_PULL", "-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_DEPTH_MOTION"]),
    ("clean_draw.vert",                    "vert", "kWorldClusterVertPullNormalSpv",       ["-DCLEAN_CLUSTER", "-DCLEAN_CLUSTER_PULL", "-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_DEPTH_NORMAL"]),
    ("clean_draw.vert",                    "vert", "kWorldClusterVertPullNormalMotionSpv", ["-DCLEAN_CLUSTER", "-DCLEAN_CLUSTER_PULL", "-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_DEPTH_NORMAL", "-DCLEAN_DEPTH_MOTION"]),
    ("clean_cluster_draw.mesh",            "mesh", "kWorldClusterMeshMotionSpv",           ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_DEPTH_MOTION"]),
    ("clean_cluster_draw.mesh",            "mesh", "kWorldClusterMeshNormalSpv",           ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_DEPTH_NORMAL"]),
    ("clean_cluster_draw.mesh",            "mesh", "kWorldClusterMeshNormalMotionSpv",     ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_DEPTH_NORMAL", "-DCLEAN_DEPTH_MOTION"]),
    ("clean_draw.frag",                    "frag", "kWorldFragGbufClusterSpv", ["-DCLEAN_GBUFFER", "-DCLEAN_GBUFFER_NO_TERRAIN", "-DCLEAN_NO_WEATHER", "-DCLEAN_NO_REZFX"]),   # (terrain never takes the cluster path)
    ("clean_cluster_draw_debug.frag",      "frag", "kWorldClusterDebugFragSpv"),
    # The same draw stages with the cluster set at 3, for the captures' RAY-QUERY lit variant
    # ({draw0, draw1, RT consumer set, cluster}; FS kWorldFragCapRtSpv, RT_SET=2): probe
    # faces draw the switched avatars in ray-query lit frames too (legacy-skin skip).
    ("clean_draw.vert",                    "vert", "kWorldClusterVertU8RtSpv",   ["-DCLEAN_CLUSTER", "-DCLUSTER_SET=3"]),
    ("clean_draw.vert",                    "vert", "kWorldClusterVertPullRtSpv", ["-DCLEAN_CLUSTER", "-DCLEAN_CLUSTER_PULL", "-DCLUSTER_SET=3"]),
    ("clean_cluster_draw.task",            "task", "kWorldClusterTaskRtSpv", ["-DCLUSTER_SET=3"]),
    ("clean_cluster_draw.mesh",            "mesh", "kWorldClusterMeshRtSpv", ["-DCLUSTER_SET=3"]),
    # Cluster GPU pick (#702 for cluster-drawn objects): the main view's selected entries the
    # pick ray crosses -> tier-0 records; the pull VS with the pick outputs; the pick FS with its
    # output set at 3 (the cluster set takes 2 in {draw0, draw1, cluster, pick out}).
    ("clean_cluster_pick.comp",            "comp", "kWorldClusterPickSpv"),
    # #748 perf pass: the MDI tiers' per-view rig-list cull (the mesh tier culls in its task stage).
    ("clean_cluster_rigcull.comp",         "comp", "kWorldClusterRigCullSpv"),
    # Rigged ALPHA-BLEND on the cluster path: the alpha lists' order (prep / scatter, and the
    # one-workgroup sort + prefix variant), vkgfx/llcleanclusterselectvk.cpp recordAlphaOrder.
    ("clean_cluster_alpha.comp",           "comp", "kWorldClusterAlphaSpv"),
    ("clean_cluster_alpha.comp",           "comp", "kWorldClusterAlphaOrderSpv", ["-DCL_ALPHA_ORDER"]),
    ("clean_draw.vert",                    "vert", "kWorldClusterVertPickSpv", ["-DCLEAN_CLUSTER", "-DCLEAN_CLUSTER_PULL", "-DCLEAN_PICK"]),
    ("clean_pick.frag",                    "frag", "kWorldPickFragClusterSpv", ["-DPICK_OUT_SET=3"]),
    # CLUSTER LOD skinning (#747, vkgfx/llcleanclusterskinvk.cpp): joint-stretch table, posed-
    # bound margins, legacy stats and the pre-skin args (prep modes 0..3), the cluster pre-skin
    # of the main view's selected rigged clusters (+ weld insert), the weld / apply on the cut.
    ("clean_cluster_preskin_prep.comp",    "comp", "kWorldClusterPreskinPrepSpv"),
    ("clean_cluster_preskin.comp",         "comp", "kWorldClusterPreskinSpv"),
    ("clean_cluster_preskin_weld.comp",    "comp", "kWorldClusterPreskinWeldSpv"),
    # ---- 2b (#748, vkgfx/llcleanclusterrtvk.cpp): CLUSTER LOD RAY TRACING -- the RT cut, CLAS
    # residency / decode / build arguments, cluster BLAS arguments, override rows, tier-0 cut
    # expansion; and the partitioned-TLAS diff alone (no cluster set: it runs in every RT frame
    # of a PTLAS session).
    # One pipeline per occupancy class (2026-11-05): shared memory and registers are per pipeline, so
    # the light modes do not run at the select's / admission's footprint (llcleanclusterrtvk.h).
    ("clean_cluster_rt.comp",              "comp", "kWorldClusterRtSpv", ["-DCL_RT_LITE"]),
    ("clean_cluster_rt.comp",              "comp", "kWorldClusterRtSelSpv", ["-DCL_RT_ONLY_SELECT"]),
    ("clean_cluster_rt.comp",              "comp", "kWorldClusterRtAdmitSpv", ["-DCL_RT_ONLY_ADMIT"]),
    ("clean_cluster_rt.comp",              "comp", "kWorldClusterRtPtlasSpv", ["-DCL_RT_PTLAS_ONLY"]),
    # ---- end 2b ----
    # #1596 the VR login room (vkgfx/llxrsession.cpp recordLobbyEye): the doorway, its light, the
    # fog and the glare, ray-cast into each eye image (with clean_glow_combine.vert).
    ("clean_vr_lobby.frag",                "frag", "kWorldVrLobbyFragSpv"),
]

# (#1128, RenderVKRTHangBeacon) THE HANG BEACON TWINS of the ray-query kernels: the same flags +
# -DCLEAN_RT_HANG_BEACON -DCLEAN_RT_BC_KERNEL=k (k = position here + 1 = LLCleanRendererVK kRtBcKernel*,
# llcleanrenderervk.cpp rtBcTable -- keep the three in step). Each records every ray query's inputs in
# host-visible memory before it starts (clean_deferred_light.comp THE HANG BEACON); built in the background
# only while the setting is on -- the default kernels stay as they are.
# One shared hit-wave program set. Consumer/quality are runtime data.
# (round 8, #1678 REVISION rule 1) MISS and LIGHT are the RESOLVE: built with the visibility queue (no ray query in
# them); REQ (4), LAYERS (5) and the walk are appended at the end of the manifest (RT_DIAG_K: an insertion renumbers).
_HIT_FLAGS = ["-DCLEAN_DEFER_PASS=11","-DCLEAN_PROJ_SHADOW_RAYQUERY","-DRT_SET=4","-DCLEAN_GI_TRACE","-DCLEAN_RT_LIST"]
_HIT_VQ = ["-DCLEAN_VIS_QUEUE","-DCLEAN_VIS_QUEUE_M2"]
for _stage,_gi,_name in [(1,5,"Miss"),(2,6,"Mat"),(3,7,"Light")]:
    SHADERS.append(("clean_deferred_light.comp","comp","kWorldHit"+_name+"Spv",
        _HIT_FLAGS + ["-DCLEAN_GI_STAGE=%d"%_gi,"-DCLEAN_SHARED_HIT=%d"%_stage] + (_HIT_VQ if _stage != 2 else [])))

# (round 8, #1678 REVISION rule 1) THE SHARED HIT WAVEFRONT'S RAY PATH: REQ (the LIGHT's picks -> requests), LAYERS (the
# blend layers along the consumer's ray: a tracing pass) and the walk (DeferVisWalk: the one kernel that traces the
# requests). Appended at the END of the manifest (RT_DIAG_K: an insertion renumbers); defined here so the beacon twins
# below can name them.
_HIT_TAIL = [
    ("clean_deferred_light.comp", "comp", "kWorldHitReqSpv",
     _HIT_FLAGS + ["-DCLEAN_GI_STAGE=7", "-DCLEAN_SHARED_HIT=4"] + _HIT_VQ),
    ("clean_deferred_light.comp", "comp", "kWorldHitLayersSpv",
     _HIT_FLAGS + ["-DCLEAN_GI_STAGE=7", "-DCLEAN_SHARED_HIT=5"] + _HIT_VQ),
    ("clean_deferred_light.comp", "comp", "kWorldDeferVisWalkSpv",
     ["-DCLEAN_DEFER_PASS=11", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_RT_LIST", "-DCLEAN_VIS_WALK"]),
]

RT_BC_KERNELS = [
    "kWorldHitLayersSpv",                # 1  the shared hit wavefront's LAYERS (the blend layers; GI stamps 9 dynamically)
    None,                                # 2  (retired, rt-plan-4: the fused RT forward pass -- RT TRACE's front modes, 4)
    "kWorldDeferVisWalkSpv",             # 3  the visibility queue's walk (every shared hit ray: GI + RT reflections)
    "kWorldDeferRtSplitTraceSpv",         # 4  RT reflections, the split's TRACE (the walk)
    "kWorldDeferShadowMergeSunVisSpv",    # 5  the shadow core's sun visibility
    "kWorldDeferShadowMergeSunVisIsoSpv", # 6  ... iso LOD
    "kWorldDeferShadowSplitVisSpv",       # 7  the shadow core's light-sample visibility
    "kWorldDeferShadowSplitVisIsoSpv",    # 8  ... iso LOD
    None,                                # 9  GI LAYERS (the shared LAYERS beacon twin stamps 9 for the GI consumer)
    "kWorldDeferGiSplitTraceSpv",         # 10 the GI split's TRACE
    None,                                # 11 (retired, rt-plan-4: the forward tile selection -- RT TRACE's front-layer mode, 4)
]
_rt_bc_src = {e[2]: e for e in SHADERS + _HIT_TAIL}
for _k, _sym in enumerate(RT_BC_KERNELS, 1):
    if _sym is None: continue # 9: GI LAYERS stamps 9 in the shared LAYERS beacon; 2 / 11: retired (rt-plan-4)
    _e = _rt_bc_src[_sym]
    SHADERS.append((_e[0], _e[1], _sym[:-3] + "BcSpv",
                    list(_e[3]) + ["-DCLEAN_RT_HANG_BEACON", "-DCLEAN_RT_BC_KERNEL=%d" % _k]))


# MOMENT-BASED OIT (RenderVKAlphaMBOIT), appended LAST: every entry's position is its RT_DIAG_K (variant() above), so an
# insertion higher up would renumber -- and change the SPIR-V of -- every kernel after it:
SHADERS += [
    # MOMENT-BASED OIT (RenderVKAlphaMBOIT, llcleanalphamboitvk.cpp; clean_mboit.glsl): the world VS without the
    # avatar faces, the moments FS (base alpha only), the fullscreen VS, the cutoff-depth FS and the resolve. (#1678: the
    # shade is the split transparency's D under MBOIT -- kWorldFragBsBlendMbSpv; MBOIT's own lit shade tiers -- full,
    # its ray-query twin, cheap -- are gone.)
    ("clean_draw.vert",     "vert", "kWorldVertMbWorldSpv",    ["-DCLEAN_VS_MB_WORLD", "-DCLEAN_GBUFFER_VS"]),
    ("clean_draw.frag",     "frag", "kWorldFragMbMomentsSpv",  ["-DCLEAN_BLEND_TOL", "-DCLEAN_MB_MOMENTS", "-DMB_SET=2"]),
    ("clean_mb_fullscreen.vert", "vert", "kWorldMbFullscreenVertSpv"),
    ("clean_mb_cutoff.frag",     "frag", "kWorldMbCutoffFragSpv"),
    ("clean_mb_resolve.frag",    "frag", "kWorldMbResolveFragSpv"),
]

# SPLIT TRANSPARENCY (RenderVKBlendSplit), appended LAST for the same reason (RT_DIAG_K: an insertion renumbers):
SHADERS += [
    # SPLIT TRANSPARENCY (RenderVKBlendSplit, llcleanblendsplitvk.cpp; clean_bs_common.glsl): stage D, every blend layer
    # -- the placeholder module's decode (CLEAN_BASIC) + one volume sample, the front layer's stage-C colour; no ray
    # query, light loop, probe walk or GI read (the bs-blend check reads the SPIR-V) -- sorted (the module's set at 2)
    # and as the MBOIT shade pass (MBOIT's set at 2, the module's at 3); stage B, the front surface (decode only);
    # stage A, the volume (plain + ray-query; RT set 3); stage C, the front layer's light (plain + ray-query); the
    # volume slice view.
    ("clean_draw.frag",      "frag", "kWorldFragBsBlendSpv",   ["-DCLEAN_BLEND_TOL", "-DCLEAN_BASIC", "-DCLEAN_BLEND_SPLIT", "-DCLEAN_NO_WEATHER", "-DBS_SET=2"]),
    ("clean_draw.frag",      "frag", "kWorldFragBsBlendMbSpv", ["-DCLEAN_BLEND_TOL", "-DCLEAN_MB_SHADE", "-DCLEAN_MB_TIER_FULL", "-DCLEAN_BASIC", "-DCLEAN_BLEND_SPLIT", "-DCLEAN_NO_WEATHER", "-DMB_SET=2", "-DBS_SET=3"]),
    ("clean_draw.frag",      "frag", "kWorldFragBsFrontSpv",   ["-DCLEAN_BLEND_TOL", "-DCLEAN_BS_FRONT", "-DBS_SET=2"]),
    ("clean_bs_volume.frag", "frag", "kWorldBsVolumeSpv",      ["-DBS_SET=2"]),
    ("clean_bs_volume.frag", "frag", "kWorldBsVolumeRtSpv",    ["-DBS_SET=2", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=3"]),
    ("clean_bs_debug.frag",  "frag", "kWorldBsDebugSpv"),
]

# THE COMBINED DENOISER (RenderVKDenoiseCombined), appended LAST for the same reason (RT_DIAG_K: an insertion renumbers):
SHADERS += [
    # RenderVKDenoiseCombined (live A/B): THE COMBINED LAYOUT's denoiser passes (clean_dn_common.glsl DN_COMBINED: the
    # shared surface stage's guides, the packed GEOM / AGE, SUNAGE) -- the projector instance's, the GI instance's, the
    # probe's -- and the shared surface stage itself (clean_deferred_light.comp pass 15 CLEAN_DN_SURF). The setting off binds the
    # variants above, byte-identical.
    ("clean_dn_temporal.comp",             "comp", "kWorldDnTemporalCombSpv",   ["-DDN_COMBINED"]),
    ("clean_dn_atrous.comp",               "comp", "kWorldDnAtrousCombSpv",     ["-DDN_COMBINED"]),
    ("clean_dn_temporal.comp",             "comp", "kWorldDnTemporalGiCombSpv", ["-DDN_AGE_NARROW", "-DDN_COMBINED"]),
    ("clean_dn_atrous.comp",               "comp", "kWorldDnAtrousGiCombSpv",   ["-DDN_AGE_NARROW", "-DDN_COMBINED"]),
    ("clean_deferred_light.comp",          "comp", "kWorldDeferDnSurfSpv",      ["-DCLEAN_DEFER_PASS=15", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_DN_SURF"]),
]

# (#1713 A7) THE GI LAYER RECEIVERS' TRACE, appended before the split transparency follow-up (it and the shared hit ray path stay last: the blend-split check): the GI split's TRACE built
# over the layer source (clean_deferred_light.comp GI LAYER RECEIVERS) -- a binary of its own, so the texels' TRACE keeps
# its code; RenderVKGILayerFill, llcleangivk.cpp recordGI.
SHADERS += [
    ("clean_deferred_light.comp", "comp", "kWorldDeferGiSplitTraceLayerSpv",
     ["-DCLEAN_DEFER_PASS=11", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_GI_TRACE", "-DCLEAN_GI_STAGE=1",
      "-DCLEAN_GI_LAYER_TRACE"]),
]

# SPLIT TRANSPARENCY FOLLOW-UP, appended LAST (RT_DIAG_K: an insertion renumbers): stage B1, the front layer's pick --
# the nearest qualifying layer's depth alone (clean_draw.frag bsPickMain; stage B2, kWorldFragBsFrontSpv, then draws
# EQUAL against it with the test ahead of the shader).
SHADERS += [
    ("clean_draw.frag",      "frag", "kWorldFragBsPickSpv",    ["-DCLEAN_BLEND_TOL", "-DCLEAN_BS_FRONT", "-DCLEAN_BS_PICK", "-DBS_SET=2"]),
]

# (round 8) THE SHARED HIT WAVEFRONT'S RAY PATH (_HIT_TAIL, defined beside the shared stages): appended here, LAST.
SHADERS += _HIT_TAIL

# (#1713) THE MISS-SKY TABLE, appended LAST (RT_DIAG_K: an insertion renumbers). The bake (recordMissSky,
# llcleanmissskyvk.cpp): the RT / GI / capture misses' physical-air sky (cmBoundarySky) by direction x altitude,
# read with one tap (cmMissSky) by every module that marched it per ray.
SHADERS += [("clean_miss_sky_lut.comp", "comp", "kWorldMissSkyLutSpv")]

# (occ-wave B4) THE FUSED MAT + REQ (clean_deferred_light.comp MATREQ 6), appended LAST (RT_DIAG_K: an insertion renumbers):
# GI / RT reflections / RT probe faces bind it in place of MAT -> REQ; the layer cam and RT FRONT keep the pair.
SHADERS += [("clean_deferred_light.comp", "comp", "kWorldHitMatReqSpv",
             _HIT_FLAGS + ["-DCLEAN_GI_STAGE=7", "-DCLEAN_SHARED_HIT=6"] + _HIT_VQ)]

# Lightweight spatial upscaler (RenderVKUpscaler 12..16; AMD FSR 1 EASU), appended LAST (preserves all prior RT_DIAG_K).
SHADERS += [("clean_upscale_spatial.comp", "comp", "kWorldUpscaleSpatialSpv")]

# Wave water GPU patch culler (RenderVKWaterCull): indexed 8x8 clipmap patch culling, appended LAST.
SHADERS += [("clean_water_cull.comp", "comp", "kWorldWaterCullSpv")]

# Pass-2 fixed-overhead trim: split front-depth empty-skip/bounds scan, volume XY column far-depth prepass,
# and half-res MBOIT cutoff prepass, appended LAST (preserves all prior RT_DIAG_K).
SHADERS += [
    ("clean_bs_front_scan.comp",  "comp", "kWorldBsFrontScanSpv"),
    ("clean_bs_col_far.frag",     "frag", "kWorldBsColFarSpv"),
    ("clean_mb_cutoff_half.frag", "frag", "kWorldMbCutoffHalfFragSpv"),
]

# Shadow-only VS variants (-DCLEAN_SHADOW_VS): stripped static / rigged shadow & projector caster VS
# (no rezfx / headless / mirror clip / f8 / AVD / invariant-precise lock), appended LAST (preserves all prior RT_DIAG_K).
SHADERS += [
    ("clean_draw.vert",        "vert", "kWorldVertShadowSpv",           ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_SHADOW_VS"]),
    ("clean_draw.vert",        "vert", "kWorldVertShadowMaskSpv",       ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_SHADOW_VS"]),
    ("clean_draw_rigged.vert", "vert", "kWorldRiggedVertShadowSpv",     ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_SHADOW_VS"]),
    ("clean_draw_rigged.vert", "vert", "kWorldRiggedVertShadowMaskSpv", ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_SHADOW_VS"]),
]

# Split clean_cull.comp per-phase kernels (Phase 0 cull+ballot rank, Phase 1 parallel per-column scan,
# Phase 2 emit), appended LAST (preserves all prior RT_DIAG_K).
SHADERS += [
    ("clean_cull.comp", "comp", "kWorldCullPhase0Spv", ["-DCULL_PHASE=0"]),
    ("clean_cull.comp", "comp", "kWorldCullPhase1Spv", ["-DCULL_PHASE=1"]),
    ("clean_cull.comp", "comp", "kWorldCullPhase2Spv", ["-DCULL_PHASE=2"]),
]

# Deferred static weather compute + lazy avatar-weather / RezFX G-buffer & prepass twins,
# appended LAST (preserves all prior RT_DIAG_K).
SHADERS += [
    ("clean_weather_gbuf.comp",   "comp", "kWorldWeatherGbufSpv"),
    ("clean_draw.frag",           "frag", "kWorldFragGbufWxSpv",        ["-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_NO_REZFX"]),
    ("clean_draw.frag",           "frag", "kWorldFragGbufNtWxSpv",      ["-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_GBUFFER_NO_TERRAIN", "-DCLEAN_WEATHER_AVATAR_ONLY", "-DCLEAN_NO_REZFX"]),
    ("clean_draw.frag",           "frag", "kWorldFragGbufBlendWxSpv",   ["-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_GBUFFER_NO_TERRAIN", "-DCLEAN_GBUFFER_BLEND", "-DCLEAN_WEATHER_AVATAR_ONLY", "-DCLEAN_NO_REZFX"]),
    ("clean_draw.frag",           "frag", "kWorldFragGbufClusterWxSpv", ["-DCLEAN_GBUFFER", "-DCLEAN_GBUFFER_NO_TERRAIN", "-DCLEAN_WEATHER_AVATAR_ONLY", "-DCLEAN_NO_REZFX"]),
    ("clean_draw.frag",           "frag", "kWorldFragGbufRezFxSpv",     ["-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_WEATHER_AVATAR_ONLY"]),
    ("clean_draw.frag",           "frag", "kWorldFragGbufNtRezFxSpv",   ["-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_GBUFFER_NO_TERRAIN", "-DCLEAN_WEATHER_AVATAR_ONLY"]),
    ("clean_draw.frag",           "frag", "kWorldFragGbufBlendRezFxSpv",["-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_GBUFFER_NO_TERRAIN", "-DCLEAN_GBUFFER_BLEND", "-DCLEAN_WEATHER_AVATAR_ONLY"]),
    ("clean_prepass_mask.frag",   "frag", "kWorldPrepassMaskRezFxFragSpv"),
    ("clean_prepass_blend.frag",  "frag", "kWorldPrepassBlendRezFxFragSpv"),
    ("clean_prepass_motion.frag", "frag", "kWorldPrepassMotionOnlyMaskRezFxFragSpv",  ["-DPREPASS_MASK"]),
    ("clean_prepass_motion.frag", "frag", "kWorldPrepassMotionOnlyBlendRezFxFragSpv", ["-DPREPASS_BLEND"]),
]

# Prepass motion VS/FS slimming + 2x Z-only static prepass + static camera-motion compute,
# appended LAST (preserves all prior RT_DIAG_K).
SHADERS += [
    ("clean_draw.vert",           "vert", "kWorldVertMotionOpaqueSpv",       ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MOTION", "-DCLEAN_NO_PREV_NORMAL", "-DCLEAN_NO_REZFX"]),
    ("clean_draw.vert",           "vert", "kWorldVertDepthNoRezFxSpv",       ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_NO_REZFX"]),
    ("clean_prepass_motion.frag", "frag", "kWorldPrepassMotionOnlyRtFragSpv"),
    ("clean_static_motion.comp",  "comp", "kWorldStaticMotionSpv"),
    ("clean_static_motion.comp",  "comp", "kWorldStaticMotionRg16fSpv",      ["-DMOTION_RG16F"]),
    ("clean_draw.vert",           "vert", "kWorldVertDepthMaskNoRezFxSpv",   ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_NO_REZFX"]),
    ("clean_draw.vert",           "vert", "kWorldVertGbufRezFxSpv",          ["-DCLEAN_GBUFFER_VS"]),
    ("clean_draw.vert",           "vert", "kWorldVertGbufSkipTerrRezFxSpv",  ["-DCLEAN_GBUFFER_VS", "-DCLEAN_VS_SKIP_TERRAIN"]),
    ("clean_draw.vert",           "vert", "kWorldVertMotionRezFxSpv",        ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_DEPTH_MOTION"]),
]

# Post-chain trim: fused compute LDS bloom downsample (R11G11B10F), lean tonemap fast path,
# and post-AA LDR spatial EASU upscaler, appended LAST (preserves all prior RT_DIAG_K).
SHADERS += [
    ("clean_bloom_down.comp",      "comp", "kWorldBloomDownSpv"),
    ("clean_tonemap.frag",         "frag", "kWorldTonemapLeanFragSpv",    ["-DTONEMAP_LEAN"]),
    ("clean_upscale_spatial.comp", "comp", "kWorldUpscaleSpatialLdrSpv",  ["-DUPSCALE_LDR"]),
]

# Mirror-only sky FS (-DCLEAN_SKY_MIRROR): main view binds kWorldSkyFragSpv (-DCLEAN_SKY_MAIN),
# planar mirror binds kWorldSkyMirrorFragSpv (volCloudSkyApply + cmFinite, no cmAt).
# Appended LAST (preserves all prior RT_DIAG_K).
SHADERS += [
    ("clean_sky.frag",             "frag", "kWorldSkyMirrorFragSpv",      ["-DCLEAN_SKY_MIRROR"]),
]

# MBOIT active-tile scan + indirect tile-quad VS (full-res 16x16 and half-res 8x8),
# appended LAST (preserves all prior RT_DIAG_K).
SHADERS += [
    ("clean_mb_tile_scan.comp", "comp", "kWorldMbTileScanSpv"),
    ("clean_mb_tile.vert",      "vert", "kWorldMbTileVertSpv"),
    ("clean_mb_tile.vert",      "vert", "kWorldMbTileHalfVertSpv", ["-DMB_TILE_HALF"]),
]

# GI-only specialized hit-wavefront MAT+REQ and LIGHT variants (CLEAN_HIT_GI_ONLY folds hitConsumerGi()=true
# and skips normal/bump/legacy-spec fetches + reflection/probe/haze/snow paths), appended LAST.
SHADERS += [
    ("clean_deferred_light.comp", "comp", "kWorldHitMatReqGiSpv",
     _HIT_FLAGS + ["-DCLEAN_GI_STAGE=7", "-DCLEAN_SHARED_HIT=6", "-DCLEAN_HIT_GI_ONLY"] + _HIT_VQ),
    ("clean_deferred_light.comp", "comp", "kWorldHitLightGiSpv",
     _HIT_FLAGS + ["-DCLEAN_GI_STAGE=7", "-DCLEAN_SHARED_HIT=3", "-DCLEAN_HIT_GI_ONLY"] + _HIT_VQ),
]

# Unified slim 2-pass auxiliary deferred lighting (replaces the retired 575 KB deferred uber kernel):
# AuxBase (pass 18, 8x8, zero shared memory: sun/moon + probes/ambient + XLU resolved GI/RT refl or SSR)
# + AuxLocal (pass 19, 16x16: froxel / grid / tiled local & projector direct light; skipped when 0 lights).
# Shared by split transparency stage C (DEFER_FLAG_XLU), planar mirrors, and debug/fallback frames. Appended LAST.
SHADERS += [
    ("clean_deferred_light.comp", "comp", "kWorldDeferAuxBaseSpv",  ["-DCLEAN_DEFER_PASS=18"]),
    ("clean_deferred_light.comp", "comp", "kWorldDeferAuxLocalSpv", ["-DCLEAN_DEFER_PASS=19"]),
]

# MBOIT moments-pass conservative early-Z depth prepass, slim rigged moments VS, and slim term-tri VSs (appended LAST to preserve RT_DIAG_K).
SHADERS += [
    ("clean_mb_mom_depth.frag",   "frag", "kWorldMbMomDepthFragSpv"),
    ("clean_draw_rigged.vert",    "vert", "kWorldRiggedVertMbMomentsSpv", ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_VS_MB_MOMENTS"]),
    ("clean_draw.vert",           "vert", "kWorldVertTermTriSpv",         ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_VS_TERM_TRI"]),
    ("clean_draw_rigged.vert",    "vert", "kWorldRiggedVertTermTriSpv",   ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_VS_TERM_TRI"]),
    # 64-bit Visibility Buffer + compute material shading (appended LAST to preserve RT_DIAG_K).
    ("clean_visbuf.frag",         "frag", "kWorldVisBufOpaqueFragSpv"),
    ("clean_visbuf.frag",         "frag", "kWorldVisBufMaskFragSpv",      ["-DVISBUF_MASK"]),
    ("clean_visbuf.frag",         "frag", "kWorldVisBufBlendFragSpv",     ["-DVISBUF_BLEND"]),
    ("clean_draw.vert",           "vert", "kWorldVertVisOpaqueSpv",       ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_VISBUF"]),
    ("clean_draw.vert",           "vert", "kWorldVertVisMaskSpv",         ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_DEPTH_MASK", "-DCLEAN_VISBUF"]),
    ("clean_draw_rigged.vert",    "vert", "kWorldRiggedVertVisOpaqueSpv", ["-DCLEAN_DEPTH_ONLY", "-DCLEAN_VISBUF"]),
    ("clean_vis_shade.comp",      "comp", "kWorldVisShadeSpv"),
    ("clean_vis_shade.comp",      "comp", "kWorldVisShadeRg16fSpv",       ["-DMOTION_RG16F"]),
    ("clean_bs_av_occ.frag",      "frag", "kWorldBsAvOccSpv"),
    ("clean_draw.frag",           "frag", "kWorldFragAvboitMomentsSpv",   ["-DCLEAN_BLEND_TOL", "-DCLEAN_MB_MOMENTS", "-DCLEAN_MB_AVBOIT", "-DMB_SET=2"]),
    ("clean_alpha_prune.comp",    "comp", "kWorldAlphaPruneSpv"),
    ("clean_preskin_expand.comp", "comp", "kWorldPreskinExpandSpv"),
]

# AMD FidelityFX Super Resolution 3.1 upscaler (RenderVKUpscaler 1-6): the SDK's
# own Vulkan pass entry points (third_party/fidelityfx, MIT; see its README for the
# version and the local patches), one permutation fixed to this renderer's inputs, plus
# our input-preparation pass. Written to a separate header (vk_fsr3_shaders_spv.h).
FFX = os.path.join(HERE, "third_party", "fidelityfx")
FFX_PASS = os.path.join("..", "third_party", "fidelityfx", "shaders", "fsr3upscaler")
FFX_DEFS = [
    "-I" + os.path.join(FFX, "gpu"), "-I" + os.path.join(FFX, "gpu", "fsr3upscaler"),
    "-DFFX_GPU=1", "-DFFX_GLSL=1",
    "-DFFX_FSR3UPSCALER_OPTION_UPSAMPLE_SAMPLERS_USE_DATA_HALF=0",
    "-DFFX_FSR3UPSCALER_OPTION_ACCUMULATE_SAMPLERS_USE_DATA_HALF=0",
    "-DFFX_FSR3UPSCALER_OPTION_REPROJECT_SAMPLERS_USE_DATA_HALF=0",
    "-DFFX_FSR3UPSCALER_OPTION_POSTPROCESSLOCKSTATUS_SAMPLERS_USE_DATA_HALF=0",
    "-DFFX_FSR3UPSCALER_OPTION_UPSAMPLE_USE_LANCZOS_TYPE=2",     # the SDK's fixed choice
    "-DFFX_FSR3UPSCALER_OPTION_REPROJECT_USE_LANCZOS_TYPE=0",    # reference (no LUT; the SDK's non-AMD path)
    "-DFFX_FSR3UPSCALER_OPTION_HDR_COLOR_INPUT=1",               # linear HDR scene
    "-DFFX_FSR3UPSCALER_OPTION_LOW_RESOLUTION_MOTION_VECTORS=1", # render-size motion
    "-DFFX_FSR3UPSCALER_OPTION_JITTERED_MOTION_VECTORS=0",       # our motion is unjittered
    "-DFFX_FSR3UPSCALER_OPTION_INVERTED_DEPTH=1",                # reversed-Z
    "-DFFX_FSR3UPSCALER_UPSCALED_OUTPUT_FORMAT=rgba16f",         # local patch 2: mHdr's format
    "-w",
]
FFX_SHARP0 = FFX_DEFS + ["-DFFX_FSR3UPSCALER_OPTION_APPLY_SHARPENING=0"]
FFX_SHARP1 = FFX_DEFS + ["-DFFX_FSR3UPSCALER_OPTION_APPLY_SHARPENING=1"]
FFX_NOWAVE = FFX_SHARP0 + ["-DFFX_SPD_NO_WAVE_OPERATIONS"]
def ffx(name): return os.path.join(FFX_PASS, f"ffx_fsr3upscaler_{name}_pass.glsl")
FSR_SHADERS = [
    ("clean_fsr_inputs.comp", "comp", "kFsrInputsSpv"),
    ("clean_fsr_probe.comp",  "comp", "kFsrProbeSpv"),   # RenderVKFSRDebugProbe (debug readback)
    ("clean_rr_guides.comp",  "comp", "kRrGuidesSpv"),   # #870 guide buffers (LLCleanDlssRRVK)
    ("clean_rr_unexpose.comp", "comp", "kRrUnexposeSpv"),   # #870 divide the exposure back out
    ("clean_rr_debug.comp",   "comp", "kRrDebugSpv"),      # #870 RenderVKDlssDebug (one network input on screen)
    ("clean_sr_color.comp",   "comp", "kSrColorSpv"),      # #962 DLSS Super Resolution colour + bias mask
    (ffx("prepare_inputs"),         "comp", "kFsrPrepareInputsSpv",        FFX_SHARP0),
    # SPD passes: subgroup-quad (wave) variant + an LDS-only fallback for devices without
    # subgroup quad operations in compute.
    (ffx("luma_pyramid"),           "comp", "kFsrLumaPyramidSpv",          FFX_SHARP0),
    (ffx("luma_pyramid"),           "comp", "kFsrLumaPyramidNoWaveSpv",    FFX_NOWAVE),
    (ffx("shading_change_pyramid"), "comp", "kFsrShadingPyramidSpv",       FFX_SHARP0),
    (ffx("shading_change_pyramid"), "comp", "kFsrShadingPyramidNoWaveSpv", FFX_NOWAVE),
    (ffx("shading_change"),         "comp", "kFsrShadingChangeSpv",        FFX_SHARP0),
    (ffx("prepare_reactivity"),     "comp", "kFsrPrepareReactivitySpv",    FFX_SHARP0),
    (ffx("luma_instability"),       "comp", "kFsrLumaInstabilitySpv",      FFX_SHARP0),
    (ffx("accumulate"),             "comp", "kFsrAccumulateSpv",           FFX_SHARP0),
    (ffx("accumulate"),             "comp", "kFsrAccumulateSharpenSpv",    FFX_SHARP1),
    (ffx("rcas"),                   "comp", "kFsrRcasSpv",                 FFX_SHARP0),
    (ffx("debug_view"),             "comp", "kFsrDebugViewSpv",            FFX_SHARP0),
]

# #1544 FSR 3.1 frame generation (RenderVKFrameGenGenerator / the automatic choice): the SDK's own Vulkan
# entry points for frame interpolation and optical flow (third_party/fidelityfx, same SDK commit as the
# upscaler; see its README), one permutation fixed to frame generation's inputs, driven by our host code
# (llvkframegenfsr.cpp). The SDK's base arguments, render-size (low-resolution) unjittered motion vectors,
# reversed-Z depth, fp32. Optical flow has no compile-time options this build needs (its HDR handling is the
# run-time transfer function).
FFX_FI_PASS = os.path.join("..", "third_party", "fidelityfx", "shaders", "frameinterpolation")
FFX_OF_PASS = os.path.join("..", "third_party", "fidelityfx", "shaders", "opticalflow")
FFX_FI_DEFS = [
    "-I" + os.path.join(FFX, "gpu"), "-I" + os.path.join(FFX, "gpu", "frameinterpolation"),
    "-DFFX_GPU=1", "-DFFX_GLSL=1", "-DFFX_HALF=0",
    "-DFFX_FRAMEINTERPOLATION_OPTION_UPSAMPLE_SAMPLERS_USE_DATA_HALF=0",
    "-DFFX_FRAMEINTERPOLATION_OPTION_ACCUMULATE_SAMPLERS_USE_DATA_HALF=0",
    "-DFFX_FRAMEINTERPOLATION_OPTION_REPROJECT_SAMPLERS_USE_DATA_HALF=0",   # (the SDK: 1; fp32 here, FFX_HALF=0)
    "-DFFX_FRAMEINTERPOLATION_OPTION_POSTPROCESSLOCKSTATUS_SAMPLERS_USE_DATA_HALF=0",
    "-DFFX_FRAMEINTERPOLATION_OPTION_UPSAMPLE_USE_LANCZOS_TYPE=2",           # the SDK's fixed choice
    "-DFFX_FRAMEINTERPOLATION_OPTION_LOW_RES_MOTION_VECTORS=1",             # render-size motion
    "-DFFX_FRAMEINTERPOLATION_OPTION_JITTER_MOTION_VECTORS=0",              # (the SDK's CMake spelling)
    "-DFFX_FRAMEINTERPOLATION_OPTION_JITTERED_MOTION_VECTORS=0",            # (the GLSL callbacks' spelling)
    "-DFFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH=1",                     # reversed-Z
    "-w",
]
FFX_FI_NOWAVE = FFX_FI_DEFS + ["-DFFX_SPD_NO_WAVE_OPERATIONS"]
FFX_FI_OUT10 = FFX_FI_DEFS + ["-DFFX_FRAMEINTERPOLATION_OUTPUT_FORMAT=rgb10_a2"]   # local patch: HDR10's scratch
FFX_FI_OUT8 = FFX_FI_DEFS + ["-DFFX_FRAMEINTERPOLATION_OUTPUT_FORMAT=rgba8"]       # SDR's scratch (no BGRA storage)
FFX_OF_DEFS = [
    "-I" + os.path.join(FFX, "gpu"), "-I" + os.path.join(FFX, "gpu", "opticalflow"),
    "-DFFX_GPU=1", "-DFFX_GLSL=1", "-DFFX_HALF=0", "-w",
]
FFX_OF_NOWAVE = FFX_OF_DEFS + ["-DFFX_SPD_NO_WAVE_OPERATIONS"]
def ffx_fi(name): return os.path.join(FFX_FI_PASS, f"ffx_frameinterpolation_{name}_pass.glsl" if name else "ffx_frameinterpolation_pass.glsl")
def ffx_of(name): return os.path.join(FFX_OF_PASS, f"ffx_opticalflow_{name}.glsl")
FSR_SHADERS += [
    # optical flow, in the SDK's dispatch order (ffx_opticalflow.cpp)
    (ffx_of("prepare_luma_pass"),                        "comp", "kFsrFgOfPrepareLumaSpv",             FFX_OF_DEFS),
    (ffx_of("compute_luminance_pyramid_pass"),           "comp", "kFsrFgOfLuminancePyramidSpv",        FFX_OF_DEFS),
    (ffx_of("compute_luminance_pyramid_pass"),           "comp", "kFsrFgOfLuminancePyramidNoWaveSpv",  FFX_OF_NOWAVE),
    (ffx_of("generate_scd_histogram_pass"),              "comp", "kFsrFgOfScdHistogramSpv",            FFX_OF_DEFS),
    (ffx_of("compute_scd_divergence_pass"),              "comp", "kFsrFgOfScdDivergenceSpv",           FFX_OF_DEFS),
    (ffx_of("compute_optical_flow_advanced_pass_v5"),    "comp", "kFsrFgOfSearchSpv",                  FFX_OF_DEFS),
    (ffx_of("filter_optical_flow_pass_v5"),              "comp", "kFsrFgOfFilterSpv",                  FFX_OF_DEFS),
    (ffx_of("scale_optical_flow_advanced_pass_v5"),      "comp", "kFsrFgOfScaleSpv",                   FFX_OF_DEFS),
    # frame interpolation, in the SDK's dispatch order (ffx_frameinterpolation.cpp)
    (ffx_fi("setup"),                                    "comp", "kFsrFgSetupSpv",                     FFX_FI_DEFS),
    (ffx_fi("reconstruct_and_dilate"),                   "comp", "kFsrFgReconstructDilateSpv",         FFX_FI_DEFS),
    (ffx_fi("reconstruct_previous_depth"),               "comp", "kFsrFgReconstructPrevDepthSpv",      FFX_FI_DEFS),
    (ffx_fi("game_motion_vector_field"),                 "comp", "kFsrFgGameVectorFieldSpv",           FFX_FI_DEFS),
    (ffx_fi("optical_flow_vector_field"),                "comp", "kFsrFgOpticalFlowVectorFieldSpv",    FFX_FI_DEFS),
    (ffx_fi("disocclusion_mask"),                        "comp", "kFsrFgDisocclusionMaskSpv",          FFX_FI_DEFS),
    (ffx_fi("compute_game_vector_field_inpainting_pyramid"), "comp", "kFsrFgGameVectorPyramidSpv",     FFX_FI_DEFS),
    (ffx_fi("compute_game_vector_field_inpainting_pyramid"), "comp", "kFsrFgGameVectorPyramidNoWaveSpv", FFX_FI_NOWAVE),
    (ffx_fi(""),                                         "comp", "kFsrFgInterpolate10Spv",             FFX_FI_OUT10),
    (ffx_fi(""),                                         "comp", "kFsrFgInterpolate8Spv",              FFX_FI_OUT8),
    (ffx_fi("compute_inpainting_pyramid"),               "comp", "kFsrFgInpaintingPyramidSpv",         FFX_FI_DEFS),
    (ffx_fi("compute_inpainting_pyramid"),               "comp", "kFsrFgInpaintingPyramidNoWaveSpv",   FFX_FI_NOWAVE),
    (ffx_fi("inpainting"),                               "comp", "kFsrFgInpainting10Spv",              FFX_FI_OUT10),
    (ffx_fi("inpainting"),                               "comp", "kFsrFgInpainting8Spv",               FFX_FI_OUT8),
    (ffx_fi("debug_view"),                               "comp", "kFsrFgDebugView10Spv",               FFX_FI_OUT10),
    (ffx_fi("debug_view"),                               "comp", "kFsrFgDebugView8Spv",                FFX_FI_OUT8),
]

# DIAGNOSTIC VARIANTS (developer builds only: --dev-shaders, set by CMake when SLIPSTREAM_TESTCTL=ON / make TESTCTL=1).
# Emitted into their own header, vk_world_dev_shaders_spv.h, never into a production build's
# vk_world_shaders_spv.h; the C++ that names them sits behind SL_DEV_BUILD (llcleanspecvk.cpp,
# llappviewer.cpp). They carry no RT_DIAG_K index (the RT candidate diagnostic counts them as "other").
DEV_SHADERS = [
    # More measurement-only kernels (never in a production build): the G-buffer register probes
    # (RenderVKGbufRegProbe / RenderVKGbufProbeDraw), the LVC statistics VIS (RenderVKReSTIROcclusionCull 3),
    # the denoisers' noise probe (RenderVKNoiseStats) and the deliberate GPU hang (RenderVKDebugGpuHang).
    # RenderVKNoiseStats: the denoisers' noise probe (measurement only; LLCleanDenoiserVK::recordNoise).
    ("clean_dn_noise.comp",         "comp", "kWorldDnNoiseSpv"),
    # G-buffer register probes (RenderVKGbufRegProbe: built + logged, never drawn)
    ("clean_draw.frag", "frag", "kWorldFragGbufProbeTerrSpv",  ["-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_GBPROBE_NO_TERRAIN"]),
    ("clean_draw.frag", "frag", "kWorldFragGbufProbeHexSpv",   ["-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_GBPROBE_NO_HEX"]),
    ("clean_draw.frag", "frag", "kWorldFragGbufProbeDbgSpv",   ["-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_GBPROBE_NO_DEBUG"]),
    ("clean_draw.frag", "frag", "kWorldFragGbufProbeBumpSpv",  ["-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_GBPROBE_NO_BUMP"]),
    ("clean_draw.frag", "frag", "kWorldFragGbufProbeAllSpv",   ["-DCLEAN_EARLY_Z", "-DCLEAN_GBUFFER", "-DCLEAN_GBPROBE_NO_TERRAIN", "-DCLEAN_GBPROBE_NO_HEX", "-DCLEAN_GBPROBE_NO_DEBUG", "-DCLEAN_GBPROBE_NO_BUMP"]),
    # (#821) SLIM G-BUFFER VS REGISTER PROBES (RenderVKGbufRegProbe; clean_draw.vert CLEAN_VSPROBE_*):
    # the slim VS with one per-vertex feature compiled out per variant (+ all six), never drawn
    # unless RenderVKGbufProbeDraw 11..17 asks.
    ("clean_draw.vert", "vert", "kWorldVertGbufProbeTexAnimSpv", ["-DCLEAN_GBUFFER_VS", "-DCLEAN_VSPROBE_NO_TEXANIM"]),
    ("clean_draw.vert", "vert", "kWorldVertGbufProbeTangentSpv", ["-DCLEAN_GBUFFER_VS", "-DCLEAN_VSPROBE_NO_TANGENT"]),
    ("clean_draw.vert", "vert", "kWorldVertGbufProbeEncloseSpv", ["-DCLEAN_GBUFFER_VS", "-DCLEAN_VSPROBE_NO_ENCLOSE"]),
    ("clean_draw.vert", "vert", "kWorldVertGbufProbeRestSpv",    ["-DCLEAN_GBUFFER_VS", "-DCLEAN_VSPROBE_NO_REST"]),
    ("clean_draw.vert", "vert", "kWorldVertGbufProbeCelSpv",     ["-DCLEAN_GBUFFER_VS", "-DCLEAN_VSPROBE_NO_CEL"]),
    ("clean_draw.vert", "vert", "kWorldVertGbufProbePoseSpv",    ["-DCLEAN_GBUFFER_VS", "-DCLEAN_VSPROBE_NO_POSE"]),
    ("clean_draw.vert", "vert", "kWorldVertGbufProbeAllSpv",     ["-DCLEAN_GBUFFER_VS", "-DCLEAN_VSPROBE_NO_TEXANIM", "-DCLEAN_VSPROBE_NO_TANGENT",
                                                                   "-DCLEAN_VSPROBE_NO_ENCLOSE", "-DCLEAN_VSPROBE_NO_REST", "-DCLEAN_VSPROBE_NO_CEL",
                                                                   "-DCLEAN_VSPROBE_NO_POSE"]),
    # (LVC stage 0, RenderVKReSTIROcclusionCull 3) VIS's statistics variant: the light-visibility counters + a static-only
    # second walk on mover-blocked samples (its own kernel: the production VIS keeps its registers)
    ("clean_deferred_light.comp",     "comp", "kWorldDeferShadowSplitVisLvcSpv", ["-DCLEAN_DEFER_PASS=15", "-DCLEAN_PROJ_SHADOW_RAYQUERY", "-DRT_SET=4", "-DCLEAN_SHADOW_CORE", "-DCLEAN_SHADOW_STAGE=3", "-DLVC_VIS_STATS"]),
    # #1547 testing aid (RenderVKDebugGpuHang): one invocation spinning on a word that never changes.
    ("clean_debug_gpu_hang.comp",     "comp", "kWorldDebugGpuHangSpv"),
    # The RT debug views' FS (LLCleanRTVK::ensureDebugPipe: RenderVKDebugView 13 / 14 / 15 / 18 / 30 and the
    # RenderVKGIDebug 11 / 12 speck overlay, view 41): developer builds only (~131k words; shader audit 2).
    ("clean_rt_debug.frag",           "frag", "kWorldRtDebugFragSpv"),
    ("clean_dn_noise.comp",                "comp", "kWorldDnNoiseCombSpv",      ["-DDN_COMBINED"]),
    # Lighting register probes (RenderVKLightRegProbe: built with the live spec constants, logged, never bound)
    ("clean_deferred_light.comp", "comp", "kWorldLightProbeLocalSpv", ["-DCLEAN_DEFER_PASS=18", "-DCLEAN_LPROBE_NO_LOCAL"]),
    ("clean_deferred_light.comp", "comp", "kWorldLightProbeReflSpv",  ["-DCLEAN_DEFER_PASS=18", "-DCLEAN_LPROBE_NO_REFL"]),
    ("clean_deferred_light.comp", "comp", "kWorldLightProbeAtmosSpv", ["-DCLEAN_DEFER_PASS=18", "-DCLEAN_LPROBE_NO_ATMOS"]),
    ("clean_deferred_light.comp", "comp", "kWorldLightProbeOnlyLocalSpv", ["-DCLEAN_DEFER_PASS=18", "-DCLEAN_LPROBE_NO_REFL", "-DCLEAN_LPROBE_NO_ATMOS"]),
    ("clean_deferred_light.comp", "comp", "kWorldLightProbeOnlyReflSpv",  ["-DCLEAN_DEFER_PASS=18", "-DCLEAN_LPROBE_NO_LOCAL", "-DCLEAN_LPROBE_NO_ATMOS"]),
    ("clean_deferred_light.comp", "comp", "kWorldLightProbeOnlyAtmosSpv", ["-DCLEAN_DEFER_PASS=18", "-DCLEAN_LPROBE_NO_LOCAL", "-DCLEAN_LPROBE_NO_REFL"]),
    ("clean_deferred_light.comp", "comp", "kWorldLightProbeAllSpv",   ["-DCLEAN_DEFER_PASS=18", "-DCLEAN_LPROBE_NO_LOCAL", "-DCLEAN_LPROBE_NO_REFL", "-DCLEAN_LPROBE_NO_ATMOS"]),
    # Shader-clock twins of every lighting kernel (RenderVKShaderClockLighting, restart; needs
    # VK_KHR_shader_clock shaderSubgroupClock): per-stage cycle counters (clean_shader_clock.glsl).
    ("clean_deferred_light.comp",     "comp", "kWorldDeferShadowClockSpv",      ["-DCLEAN_SHADER_CLOCK", "-DCLEAN_DEFER_PASS=1"]),
    ("clean_deferred_light.comp",     "comp", "kWorldDeferReflectHalfClockSpv", ["-DCLEAN_SHADER_CLOCK", "-DCLEAN_DEFER_PASS=4"]),
    ("clean_deferred_light.comp",     "comp", "kWorldDeferReflectSharpClockSpv",["-DCLEAN_SHADER_CLOCK", "-DCLEAN_DEFER_PASS=5"]),
    ("clean_deferred_light.comp",     "comp", "kWorldLightGridClockSpv",        ["-DCLEAN_SHADER_CLOCK", "-DCLEAN_DEFER_PASS=6"]),
    ("clean_deferred_light.comp",     "comp", "kWorldDeferBaseClockSpv",     ["-DCLEAN_SHADER_CLOCK", "-DCLEAN_DEFER_PASS=7"]),
    ("clean_deferred_light.comp",     "comp", "kWorldDeferLocalClockSpv",    ["-DCLEAN_SHADER_CLOCK", "-DCLEAN_DEFER_PASS=8"]),
    ("clean_deferred_light.comp",     "comp", "kWorldDeferTileClassifyClockSpv",["-DCLEAN_SHADER_CLOCK", "-DCLEAN_DEFER_PASS=9"]),
    ("clean_deferred_light.comp",     "comp", "kWorldDeferShadowClassifyClockSpv", ["-DCLEAN_SHADER_CLOCK", "-DCLEAN_DEFER_PASS=10"]),
]

# (#1713) THE VIEW KINDS AS CONSTANTS (clean_draw_common.glsl probeCapture() / mirrorPass()): the lighting modules
# dispatched only for the MAIN VIEW fold both tests (-DCLEAN_MAIN_VIEW_ONLY); the auxiliary deferred family, which the
# planar mirror also binds (recordMirror -> recordAuxDeferOnSet, sun_color.w = 2), folds the probe-capture test alone
# (-DCLEAN_NO_PROBE_CAPTURE). Probe faces bind none of them (ProbeDefer / the capture FS: CLEAN_CAPTURE). A dev twin
# (clock, register probe) takes the define of the module it measures. scripts/check main-view-modules pins both lists.
MAIN_VIEW_ONLY = frozenset((
    "kWorldDeferShadowSpv", "kWorldDeferReflectHalfSpv", "kWorldDeferReflectSharpSpv", "kWorldLightGridSpv",
    "kWorldDeferBaseSpv", "kWorldDeferLocalSpv", "kWorldDeferTileClassifySpv", "kWorldDeferShadowClassifySpv",
    "kWorldDeferSkinSssSpv", "kWorldDeferSkinSssVSpv", "kWorldDeferBaseGiVrSpv",
    "kWorldPartFragLitSpv", "kWorldPartLightSpv", "kWorldPartLightRtSpv",
    "kWorldDeferShadowClockSpv", "kWorldDeferReflectHalfClockSpv", "kWorldDeferReflectSharpClockSpv",
    "kWorldLightGridClockSpv", "kWorldDeferBaseClockSpv", "kWorldDeferLocalClockSpv",
    "kWorldDeferTileClassifyClockSpv", "kWorldDeferShadowClassifyClockSpv"))
NO_PROBE_CAPTURE = frozenset((
    "kWorldDeferAuxBaseSpv", "kWorldDeferAuxLocalSpv", "kWorldDeferBasicSpv",
    "kWorldLightProbeLocalSpv", "kWorldLightProbeReflSpv", "kWorldLightProbeAtmosSpv", "kWorldLightProbeOnlyLocalSpv",
    "kWorldLightProbeOnlyReflSpv", "kWorldLightProbeOnlyAtmosSpv", "kWorldLightProbeAllSpv"))

def variant(entry):
    fname, stage = entry[0], entry[1]
    if stage not in STAGES:
        raise SystemExit(f"{fname}: unknown stage '{stage}' (expected one of {', '.join(STAGES)})")
    # #1075: every variant names its stage (-DCLEAN_STAGE_COMP / VERT / FRAG / TASK / MESH):
    # clean_view.glsl derives CLEAN_VIEW from it (GLSL has no stage macro of its own). A shader
    # that does not include clean_view.glsl compiles to the same SPIR-V as without it.
    # (RenderVKRTCandidateDiag) every world variant names its index in SHADERS: the RT candidate
    # diagnostic counts per kernel by it (clean_rt_common.glsl RT_DIAG_K; kWorldShaderNames below).
    k = _diag_index().get(entry[2])
    diag = ("-DRT_DIAG_K=%du" % k,) if k is not None else ()
    view = (("-DCLEAN_MAIN_VIEW_ONLY",) if entry[2] in MAIN_VIEW_ONLY
            else ("-DCLEAN_NO_PROBE_CAPTURE",) if entry[2] in NO_PROBE_CAPTURE else ())
    return (os.path.join(SRC, fname), stage,
            (tuple(entry[3]) if len(entry) > 3 else ()) + ("-DCLEAN_STAGE_" + stage.upper(),) + view + diag)

# RT_DIAG_K SLOTS KEPT BY MODULES THAT LEFT SHADERS (name -> the production entry they followed): a move to
# DEV_SHADERS must not renumber every later variant (each one's bytes would change by its RT_DIAG_K constant).
# The slot keeps its name in kWorldShaderNames; a developer build compiles the module with the same index.
_DIAG_KEPT = {"kWorldRtDebugFragSpv": "kWorldRtOmmBakeSpv", "kWorldDeferredLightSpv": "kWorldVertGbufTerrBakeSpv"}
def _diag_order():
    names = []
    for e in SHADERS:
        names.append(e[2])
        names += [k for k, after in _DIAG_KEPT.items() if after == e[2]]
    return names

_DIAG = None
def _diag_index():
    global _DIAG
    if _DIAG is None:
        _DIAG = {n: i for i, n in enumerate(_diag_order())}
    return _DIAG

# SHADER CONTENT HASH (vk_world_shaders_hash.h): 64-bit BLAKE2b over every embedded SPIR-V word
# (world + FSR headers, in table order). The viewer appends it to the pipeline-cache build
# tag (llappviewer.cpp, vk_pipecache.h): a shader change starts the disk caches fresh
# instead of piling the old binaries up under one viewer version (the 225 MB file).
import hashlib
_hasher = hashlib.blake2b(digest_size=8)
def hash_words(words):
    _hasher.update(struct.pack(f"<{len(words)}I", *words))

HEADER = ["#pragma once", "#include <cstddef>", "#include <cstdint>", ""]

def main():
    a = spvbuild.args("Generate the embedded world / FSR SPIR-V headers", "world",
                      lambda p: p.add_argument("--dev-shaders", action="store_true",
                                               help="also emit vk_world_dev_shaders_spv.h (the diagnostic clock / light-probe variants)"))
    dev = DEV_SHADERS if a.dev_shaders else []
    jobs = [variant(e) for e in FSR_SHADERS] + [variant(e) for e in SHADERS] + [variant(e) for e in dev]
    words_all = spvbuild.compile_many(jobs, a.cache_dir)
    fsr_words = words_all[:len(FSR_SHADERS)]
    world_words = words_all[len(FSR_SHADERS):len(FSR_SHADERS) + len(SHADERS)]
    dev_words = words_all[len(FSR_SHADERS) + len(SHADERS):]

    # #238: every push block <= 128 B (the Vulkan minimum maxPushConstantsSize).
    import push_budget
    push_budget.check([(p, st, fl, e[2]) for (p, st, fl), e in zip(jobs, FSR_SHADERS + SHADERS + dev)], a.cache_dir)

    body = ["// AUTO-GENERATED at build time: AMD FidelityFX Super Resolution 3.1 upscaler passes",
            "// (indra/vkclean/third_party/fidelityfx, MIT -- see its LICENSE.txt / README.md) and",
            "// indra/vkclean/shaders/clean_fsr_{inputs,probe}.comp + clean_rr_{guides,unexpose,debug}.comp + clean_sr_color.comp, via glslc --target-env=vulkan1.3 -O",
            "// (indra/vkclean/regen_world_spv.py). Not in git."] + HEADER
    for entry, words in zip(FSR_SHADERS, fsr_words):
        hash_words(words)
        body.append(spvbuild.emit_array(entry[2], words))
    spvbuild.write_if_changed(os.path.join(a.out_dir, "vk_fsr3_shaders_spv.h"), "\n".join(body) + "\n")

    body = ["// AUTO-GENERATED at build time from indra/vkclean/shaders via glslc --target-env=vulkan1.3 -O",
            "// (indra/vkclean/regen_world_spv.py). Embedded so the viewer VK world path needs no runtime",
            "// shader files/packaging. Not in git."] + HEADER
    comp_words, task_words, mesh_words = [], [], []
    for entry, words in zip(SHADERS, world_words):
        sym, stage = entry[2], entry[1]
        hash_words(words)
        body.append(spvbuild.emit_array(sym, words))
        if stage == "comp": comp_words.append((sym, words))
        if stage == "task": task_words.append((sym, words))
        if stage == "mesh": mesh_words.append((sym, words))
    # #238: workgroup shared memory <= 32 KiB (AMD GCN), or a gated fallback that fits.
    push_budget.check_shared(comp_words, {"kWorldAlphaSortSpv": "kWorldAlphaSortSmallSmemSpv"})
    # #743: task / mesh shared memory against their own spec minimums (mesh: 28 KiB).
    if task_words: push_budget.check_shared(task_words, budget=push_budget.TASK_SMEM_BUDGET, what="task")
    if mesh_words: push_budget.check_shared(mesh_words, budget=push_budget.MESH_SMEM_BUDGET, what="mesh")
    # (RenderVKRTCandidateDiag) the variants' names by RT_DIAG_K
    body.append("static const char* const kWorldShaderNames[] = {")
    order = _diag_order()
    body += ['    "%s",' % n for n in order]
    body.append("};")
    body.append("static constexpr size_t kWorldShaderNameCount = %d;" % len(order))
    spvbuild.write_if_changed(os.path.join(a.out_dir, "vk_world_shaders_spv.h"), "\n".join(body) + "\n")
    print(f"{len(SHADERS)} world + {len(FSR_SHADERS)} FSR shader variants")

    # The developer-only header (diagnostic variants). A production run removes a stale one, so a
    # reused build tree cannot leave it for an include to find.
    dev_path = os.path.join(a.out_dir, "vk_world_dev_shaders_spv.h")
    if dev:
        dbody = ["// AUTO-GENERATED at build time (developer builds only: SLIPSTREAM_TESTCTL=ON): the diagnostic",
                 "// shader-clock and lighting-register-probe variants (regen_world_spv.py DEV_SHADERS).",
                 "// Never part of a production build. Not in git."] + HEADER
        for entry, words in zip(dev, dev_words):
            hash_words(words)
            dbody.append(spvbuild.emit_array(entry[2], words))
        spvbuild.write_if_changed(dev_path, "\n".join(dbody) + "\n")
        print(f"{len(dev)} developer-only diagnostic variants")
    elif os.path.exists(dev_path):
        os.remove(dev_path)

    spvbuild.write_if_changed(os.path.join(a.out_dir, "vk_world_shaders_hash.h"),
        "// AUTO-GENERATED by indra/vkclean/regen_world_spv.py: 64-bit BLAKE2b of every embedded SPIR-V\n"
        "// word (vk_world_shaders_spv.h + vk_fsr3_shaders_spv.h). Keys the persistent pipeline\n"
        "// caches (llappviewer.cpp pipeline-cache build tag): a shader change starts them fresh.\n"
        "#pragma once\n#include <cstdint>\n\n"
        f"static constexpr uint64_t kVkWorldShadersHash = 0x{_hasher.hexdigest()}ull;\n")
    spvbuild.prune_cache(a.cache_dir)

if __name__ == "__main__":
    main()
