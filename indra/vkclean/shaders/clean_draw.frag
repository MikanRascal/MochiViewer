#version 460
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require
#define CLEAN_SKY_LUT   // (#819) skyColor() reads the sky-view LUT (draw set 0 binding 52) when valid
#if defined(CLEAN_BLEND_TOL) && !defined(CLEAN_BS_FRONT) && !defined(CLEAN_MB_MOMENTS) && !defined(CLEAN_MB_SHADE)
#extension GL_KHR_shader_subgroup_ballot : require   // #1147 the cover / list counters (blendDepthTolerance)
#define CLEAN_BLEND_TOL_FN
#endif
#if defined(CLEAN_MB_MOMENTS) || defined(CLEAN_MB_SHADE)
#extension GL_EXT_samplerless_texture_functions : require   // MBOIT: the module's targets (clean_mboit.glsl)
#elif defined(CLEAN_BLEND_SPLIT)
#extension GL_EXT_samplerless_texture_functions : require   // split transparency: the front layer (clean_bs_common.glsl)
#endif
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
#extension GL_EXT_ray_query : require   // ray-traced projector shadows (clean_draw_common.glsl)
#endif
#ifdef REZFX_WIRE
#extension GL_EXT_fragment_shader_barycentric : require   // <GMDX> the Tron rez-in wireframe (gmdx_rezfx.glsl)
#endif
#if defined(CLEAN_BLEND_TOL_FN) || (!defined(CLEAN_CAPTURE) && !defined(CLEAN_GBUFFER) && !defined(CLEAN_BLEND_SPLIT) && !defined(CLEAN_MB_MOMENTS) && !defined(CLEAN_BS_FRONT))
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
#endif
#if !defined(CLEAN_CAPTURE) && !defined(CLEAN_GBUFFER) && !defined(CLEAN_BLEND_SPLIT) && !defined(CLEAN_MB_MOMENTS) && !defined(CLEAN_BS_FRONT)
// FORWARD FROXEL WALK (clean_draw_common.glsl localLights, RenderVKForwardFroxels): the main
// view's forward lit FS reads the deferred lighting's froxel light masks through their device
// address (LightInfo.fwd.xy) and walks them OR-ed over the subgroup.
#extension GL_KHR_shader_subgroup_arithmetic : require
#define CLEAN_FWD_FROXEL
#endif
// vkclean — GPU-driven draw fragment shader (opaque / alpha-mask / alpha-blend).
//
// Reads the REAL Material SSBO layout (LLCleanMaterialStore::Material, 96 B) via
// the per-instance material_id, then samples the base-color texture. In GL the
// Material carries a GLuint64 bindless handle per map; the Vulkan-native analog
// is a descriptor-indexed sampler array — the base-color handle becomes an index
// into a runtime-sized combined-image-sampler array (VK_EXT_descriptor_indexing).
//
// ONE shader drives all three static buckets; the pipeline state differs:
//   * opaque  : blend off, depth write on  -> alpha output ignored.
//   * mask    : blend off, depth write on  -> discard where alpha < cutoff.
//   * alpha   : src-alpha blend, depth write off -> alpha output composites.
// The material's alpha_cutoff selects mask behaviour: cutoff >= 0 means the
// material is an alpha-mask (foliage/cutout) so we alpha-test; cutoff < 0 (the
// store's sentinel for "no mask") skips the test. Sun/ambient come from the draw
// push constant (real LLEnvironment day cycle).
//
// DEFERRED: decodeSurface() is the material half, lightSurface()
// (clean_surface_light.glsl) the lighting half. -DCLEAN_GBUFFER builds the G-buffer
// variant (decode + pack, clean_gbuffer.glsl); clean_deferred_light.comp lights it with
// the same lightSurface(). Forward (this file without CLEAN_GBUFFER) runs both halves.

// DEBUG SPECIALIZATION (clean_draw_common.glsl kDebugViews): constant 1. The renderer's lit
// pipelines (LIT_*, both variants) are built with it FALSE -- no RenderVKDebugView terms,
// RenderVKLitDebugMask switches, blend-tolerance tints or RT
// terminator view in the shipping code -- and their true twins are built on first use
// (LLCleanRendererVK::ensureLitDebug). The default (true) keeps every other pipeline built
// from this module (HUD, mirror, cluster, overdraw stats) exactly as before. The G-buffer
// variant decodes only (its NO_MAPS / NO_LEGACY_ENV switches stay a plain constant).
// CAPTURE FS (#829, -DCLEAN_CAPTURE; RenderVKProbeCaptureSlim): the reflection-probe faces'
// own forward lit FS (LIT_CAP_* + the probe-only rigged / alpha pipes; the planar mirror keeps
// the full FS). A face is 128 px over 90 degrees -- pixels metres wide, filtered and mipped
// afterwards -- so everything the probe draws could only spend registers on is compiled out:
// probeCapture() / mirrorPass() are CONSTANTS here (clean_draw_common.glsl), which folds the
// probe walk, SSR, the planar mirror tap, AO, the RT shadow mask taps, the distance fade and
// every RenderVKDebugView / RenderVKLitDebugMask term; kDebugViews is a plain false (no debug
// twin: Highlight Transparent tints never show in captures), no glow / reactive outputs (the
// capture attachments have neither), and the ray-query twin traces the sun with ONE hard ray
// (no terminator probe, no disc; clean_shadow_rt.glsl CLEAN_RT_SUN_HARD) and never a projector.
// Local lights: the probe's own list, nearest CAPTURE_LIGHT_CAP only (localLights).
#ifdef CLEAN_CAPTURE
#define CLEAN_DEBUG_CONST
const bool kDebugViews = false;
#define CLEAN_SPEC_SETTINGS
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
#define CLEAN_RT_SUN_HARD
#endif
#elif !defined(CLEAN_GBUFFER)
#define CLEAN_DEBUG_CONST
layout(constant_id = 1) const bool kDebugViews = true;
// SETTING SPECIALIZATION (clean_frame_info.glsl, constants 8-17): the lit pipelines of a
// spec set (LLCleanRendererVK, llcleanspecvk.cpp) carry the graphics settings; every other
// pipeline from this module keeps the defaults (-1: the run-time tests, as before).
#define CLEAN_SPEC_SETTINGS
#endif
// The main view's alpha-blend FS (render pass 2) reuses the split lighting's visibility on
// the opaque surfaces its fragments lie on (clean_draw_common.glsl CLEAN_VIS_REUSE).
#ifdef CLEAN_BLEND_TOL
#define CLEAN_VIS_REUSE
#endif
// THE BLEND LAYERS' OWN LIGHT (RenderVKBlendHitLighting, A/B; clean_draw_common.glsl blendHitOn): with ray queries,
// every alpha-blend fragment of the main view's forward lit FSs -- pass 2's blend FS (static, rigged, the WBOIT
// accumulation) and the plain lit FS that also draws the cluster-LOD rigged alpha -- is lit at its own point. Not the
// captures, the G-buffer, the WBOIT unlit accumulation (its resolve lights itself) or the placeholder tier.
#if defined(CLEAN_PROJ_SHADOW_RAYQUERY) && !defined(CLEAN_CAPTURE) && !defined(CLEAN_GBUFFER) \
    && !defined(CLEAN_BASIC)
#define CLEAN_BLEND_HIT
#endif
// Also cover generic lit alpha users (cluster alpha); opaque flags stay unchanged.
#if !defined(CLEAN_CAPTURE) && !defined(CLEAN_GBUFFER) && !defined(CLEAN_BASIC)
#define CLEAN_BLEND_SHARED
#endif
#include "clean_draw_common.glsl"
// G-BUFFER REGISTER PROBES (RenderVKGbufRegProbe, measurement only: pipelines built and
// logged by RenderVKPipelineStats, never drawn): each CLEAN_GBPROBE_* compiles one feature
// out so its register cost can be read. Production builds define none of them.
// G-BUFFER TERRAIN SPLIT (RenderVKGbufTerrainSplit): the terrain branch (instance flag bit5)
// held the G-buffer FS at 112 registers on Pascal for every surface; without it 48. The split
// draws terrain separately (clean_cull.comp TERR_COL list), so each variant is compiled for
// one side: -DCLEAN_GBUFFER_NO_TERRAIN (every non-terrain draw: its VS collapses terrain draws,
// clean_draw.vert CLEAN_VS_SKIP_TERRAIN) and -DCLEAN_GBUFFER_TERRAIN (the terrain list only).
// Each is the full FS with V_TERRAIN / V_NOT_TERRAIN constants, so a surface of its side
// decodes exactly as before (the other builds keep the flag tests, token for token). The
// cluster G-buffer FS is the NO_TERRAIN one too: terrain never takes the cluster path
// (LLCleanClusterSelectVK::kRowNever).
// TERRAIN BAKE (#811, RenderVKTerrainBake): the terrain list is drawn twice -- the live
// terrain FS above (its VS, CLEAN_VS_TERRAIN_SIDE 1, collapses the patches the bake covers;
// it crossfades to the bake in the band) and -DCLEAN_GBUFFER_TERRAIN_BAKE, the slim
// bake-only FS (VS side 2: only the patches wholly past the band with a ready bake).
// #1411 CLEAN_BASIC (the placeholder tier): no terrain material either -- in deferred frames the
// terrain draws through the G-buffer FS; the placeholders shade blended / HUD / mirror faces.
// MBOIT (CLEAN_MB_*: the static alpha-blend lists only, which never hold terrain) likewise, and the split
// transparency's front layer (CLEAN_BS_FRONT, its pick too: the same static alpha lists).
#if defined(CLEAN_GBPROBE_NO_TERRAIN) || defined(CLEAN_GBUFFER_NO_TERRAIN) || defined(CLEAN_BASIC) \
    || defined(CLEAN_MB_MOMENTS) || defined(CLEAN_MB_SHADE) || defined(CLEAN_BS_FRONT)
#define V_TERRAIN     false
#define V_NOT_TERRAIN true
#define CLEAN_NO_TERRAIN_DERIV
#elif defined(CLEAN_GBUFFER_TERRAIN) || defined(CLEAN_GBUFFER_TERRAIN_BAKE)
#define V_TERRAIN     true
#define V_NOT_TERRAIN false
#else
#define V_TERRAIN     ((v_flags & 32u) != 0u)
#define V_NOT_TERRAIN ((v_flags & 32u) == 0u)
#endif
#include "clean_normal_tex.glsl"   // BC5 normal maps: z rebuilt (#263)
#if !defined(CLEAN_CAPTURE) && !defined(CLEAN_GBUFFER) && !defined(CLEAN_BLEND_SPLIT) && !defined(CLEAN_MB_MOMENTS) && !defined(CLEAN_BS_FRONT)
// (#87) GI for the FORWARD lit surfaces (the faces this FS shades: alpha-blend, ...): the GI
// radiance cache's cell at the fragment replaces the probes' diffuse irradiance and occludes their
// specular (clean_surface_light.glsl giForwardRefl). Draw set 0 binding 53 = the GI state.
#define CLEAN_GI_FORWARD
#define GI_STATE_SET 0
#define GI_STATE_BINDING 53
#define GI_STATE_ACCESS readonly
#define GI_STATE_READONLY
#include "clean_gi_common.glsl"
#endif
#ifndef CLEAN_CAPTURE   // (#829: every debug term is gated off in captures anyway)
#define CLEAN_SURFACE_DEBUG   // RenderVKDebugView terms (vertex inputs: forward only)
#endif
#define CLEAN_MEDIUM_INLINE
#include "clean_surface_light.glsl"
#include "clean_vol_apply.glsl"     // volumetric fog consumer (#718): alpha-blend faces
#if !defined(CLEAN_CAPTURE) && !defined(CLEAN_GBUFFER) && !defined(CLEAN_MB_MOMENTS) && !defined(CLEAN_BS_FRONT)
#include "clean_pfog_apply.glsl"    // particle fog consumer (#1003): depth-ordered alpha-blend faces
#endif
// (#783 M2: the fragment's instance flags / slot for the moving objects' own snow -- the VS
// writes the instance slot into v_terrain_rec for every non-terrain draw.)
#define WEATHER_INST_FLAGS v_flags
#define WEATHER_INST_ID v_terrain_rec
#if defined(CLEAN_NO_WEATHER)
void weatherSurface(inout SurfaceLit s, vec3 P) {}
#else
// #901 REST-POSE ACCUMULATION: the avatar vertex's rest-pose position + rest normal z (w -2: none;
// every VS paired with this FS writes it -- clean_draw.vert, clean_draw_rigged.vert, the cluster tiers)
#if !defined(CLEAN_GBUFFER_TERRAIN) && !defined(CLEAN_GBUFFER_TERRAIN_BAKE)
layout(location = 15) in vec4 v_wx_rest;
#define WEATHER_REST v_wx_rest
#endif
#if defined(CLEAN_CAPTURE) || defined(CLEAN_CAPTURE_GBUF)
#define WEATHER_SNOW_ONLY   // (the probe faces: snow only -- clean_weather_surface.glsl)
#endif
#include "clean_weather_surface.glsl"   // wet surfaces (#783): weatherSurface()
#endif
#include "clean_weather_veil.glsl"      // precipitation veil consumer (#954, fog-off fallback): alpha-blend faces
#include "clean_spec_aa.h"              // specular anti-aliasing: surfaceSpecAA (below)
#ifdef CLEAN_GBUFFER
#include "clean_gbuffer.glsl"
#endif
// <GMDX> rez effects (CombatFX; ported from GunMetal-DX, LGPL 2.1, v0.3.0 cf5f1f4): the de-rez cut
// (decodeSurface) and the surface paint (shade / G-buffer main). Probe captures never paint (a
// cached cube would keep a half-rezzed object for good). No flag bit is set without an effect.
#define GMDX_REZFX_FS
#ifndef CLEAN_CAPTURE
#define GMDX_REZFX_SURFACE
#endif
#include "gmdx_rezfx.glsl"
// THE near-opaque rule for alpha-blend texels (RenderVKBlendOpaqueGBuffer): the G-buffer blend
// draws' keep (CLEAN_GBUFFER_BLEND) and pass 2's skip (the push word's BLEND_GBUF_PUSH bit).
#include "clean_blend_depth_rule.glsl"
#if defined(CLEAN_BLEND_SPLIT) || defined(CLEAN_BS_FRONT)
// SPLIT TRANSPARENCY (RenderVKBlendSplit; clean_bs_common.glsl): -DCLEAN_BS_FRONT the front-layer surface pass
// (stage B: bsFrontMain), -DCLEAN_BLEND_SPLIT (on the #1411 placeholder module: its decode, nothing of the
// forward lighting) every blend layer lit from the volume, the front layer from stage C (stage D: bsShade).
#ifdef CLEAN_BLEND_SPLIT
#define BS_READ_VOLUME
#define BS_READ_FRONT
#endif
#include "clean_bs_common.glsl"
#ifdef CLEAN_BLEND_SPLIT
bool g_bs_front = false;
vec3 g_bs_dbg_vol = vec3(0.0);   // (BSD_VOLUME: the white-diffuse volume colour)
vec3 g_bs_tc = vec3(0.0);        // cached volume grid coord shared between bsVolumeLight and bsTailApply
bool g_bs_tc_ok = false;
#endif
#ifdef CLEAN_BS_FRONT
#include "clean_gbuffer.glsl"   // (gbOctEncode)
#endif
#endif
#if defined(CLEAN_BLEND_TOL) || defined(CLEAN_BLEND_SPLIT) || defined(CLEAN_BS_FRONT)
layout(location = 18) flat in uint v_akdraw;   // the draw's place in its list (VS gl_DrawID)
#endif

// ---- DEPTH PRE-PASS variant (-DCLEAN_EARLY_Z; the main view's G-buffer FS) ----
// The G-buffer pass runs AFTER a depth-only pre-pass over the same indirect draws, with
// depth test EQUAL and depth write OFF, so the depth buffer is already final: force the
// depth test ahead of the shader so every hidden fragment is rejected before it pays
// for its material decode. This FS never writes gl_FragDepth. Its discards (water / back face /
// alpha cutoff) only drop colour now -- they no longer need to keep depth unwritten.
#ifdef CLEAN_EARLY_Z
layout(early_fragment_tests) in;
#endif

// UV for a non-base map slot: its own transform of the raw texcoord (LL per-map
// transforms), else the base-colour UV. Texture-animated faces keep v_uv for every map
// (LL applies the animation matrix first).
vec2 mapUV(int slot)
{
    if ((v_flags & 1024u) != 0u) return v_uv;
    return matMapUV(v_material_id, slot, v_uv_raw, v_uv);
}

#include "clean_terrain_mat.glsl"    // terrain material code (shared with the #811 bake)
#include "clean_terrain_bake.glsl"   // per-region terrain bakes (#811): table + sampling

// Decode this fragment's material into a SurfaceLit (clean_surface_light.glsl): every
// discard of the lit FS, the terrain / PBR / legacy / fullbright material fetches and
// normal mapping -- everything up to (not including) the lighting. Returns false for
// HUD fragments, which are finished: `hud` holds their display-space colour. `alpha` is
// the fragment's coverage (base alpha).
// HDR UI layer (#1451): the opaque / masked HUD pipelines drawing into it cover the world
// under their faces whatever the texel alpha or the rez fade (blending is off there, as on the
// swapchain; the layer's alpha is the coverage the display encode composites by). main() sets it last.
layout(constant_id = 22) const bool kHudLayerOpaque = false;

// The base-colour texel's alpha and the PBR emissive texel decodeSurface sampled (negative: not
// sampled -- terrain, no map, a debug switch, the snow mesh): the glow terms reuse them instead of
// fetching the same texel again (materialGlow, the glow coverage). Same UV, same bias: identical.
float g_base_texel_a = -1.0;
vec3  g_emis_texel   = vec3(-1.0);
#if defined(CLEAN_MB_SHADE) && defined(CLEAN_BLEND_SPLIT)
float g_mb_T = 1.0;
float g_mb_tier = 1.0;
float g_mb_k = 1.0;
vec4  g_mb_hc = vec4(3.0);
bool  g_mb_hc_ok = false;
float g_mb_vz = 0.0;
float g_mb_z = 0.0;
bool  g_mb_vz_ok = false;
bool  g_mb_low_weight = false;
bool  g_mb_skip_shade = false;
bool  g_mb_tier_dbg = false;
void  bsMbPrepareT();
#endif

bool decodeSurface(Material m, out SurfaceLit s, out float alpha, out vec4 hud)
{
    s = surfaceInit();
    hud = vec4(0.0);
    // Screen gradients for the terrain branch, taken before any discard / divergent
    // branch (the PBR terrain samples with textureGrad). Compiled out on non-terrain
    // G-buffer variants; world-pos derivatives compiled out on G-buffer variants that
    // never run live PBR terrain.
#if !defined(CLEAN_NO_TERRAIN_DERIV) && !defined(CLEAN_GBUFFER_TERRAIN_BAKE)
    const vec2 t_dxy1 = dFdx(v_uv_raw), t_dxy2 = dFdy(v_uv_raw);
#else
    const vec2 t_dxy1 = vec2(0.0), t_dxy2 = vec2(0.0);
#endif
#ifndef CLEAN_GBUFFER
    const vec3 t_dp1  = dFdx(v_world_pos), t_dp2 = dFdy(v_world_pos);
    g_shadow_ng = cross(t_dp1, t_dp2);   // projector shadow map: geometric normal (#441)
    g_vz_dxy = vec2(dot(t_dp1, linfo.cam_fwd.xyz), dot(t_dp2, linfo.cam_fwd.xyz));   // (rtFwdLightIn's plane test)
    g_vz_dxy_on = true;
#elif !defined(CLEAN_GBUFFER_NO_TERRAIN) && !defined(CLEAN_GBUFFER_TERRAIN_BAKE)
    const vec3 t_dp1  = dFdx(v_world_pos), t_dp2 = dFdy(v_world_pos);
#else
    const vec3 t_dp1  = vec3(0.0), t_dp2 = vec3(0.0);
#endif
    rezfxDerivs(v_flags);                // <GMDX> the Tron wireframe's edge rate, before any discard
    // Cluster rig lists retain dead rows for the main fade; never bake them into a probe.
    if (probeCapture() && (v_flags & 0x00400000u) != 0u) discard;
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
    g_rt_face_ng = cross(t_dp1, t_dp2);   // the triangle's plane: RT shadow-ray origins
#endif

    // WATER (instance flag bit 11) is drawn by the dedicated water pipeline
    // (clean_water.frag) in render pass 2, where the solid-scene depth is available
    // for depth-fog. This shared FS runs the alpha bucket in the same pass, so it
    // must NOT also draw water — discard those fragments here to avoid double-draw.
#if !defined(CLEAN_GBUFFER_TERRAIN) && !defined(CLEAN_GBUFFER_TERRAIN_BAKE)
    if ((v_flags & 2048u) != 0u) discard;

    // WATER EXCLUSION surfaces (invisiprims, bit 16) only cut the water out, through
    // the exclusion mask (clean_water_excl.frag); they never draw visibly -- except
    // under Highlight Transparent, which shows them green like LL (PASS_INVISIBLE).
    if ((v_flags & 65536u) != 0u && ssr.ao_params2.z <= 0.5) discard;

    // BACK-FACE CULLING (LL GL_CULL_FACE). Opaque/mask pipelines cull in the
    // rasterizer; the alpha-blend pipelines draw both sides (their bucket mixes
    // single- and double-sided faces, and its order matters), so single-sided alpha
    // faces drop their back side here. Double-sided glTF (bit8) keeps both; HUD
    // pipelines cull in the rasterizer.
    if (!gl_FrontFacing && (v_flags & (256u | 8u)) == 0u && !rezfxBack(v_flags)) discard;   // <GMDX> but the printer's cut surface (gmdx_rezfx.glsl)
#endif

    // Pre-pass variant: `precise` pins the alpha product's evaluation order so the
    // cutoff compare matches clean_prepass_mask.frag bit-for-bit (no speckle of sky
    // along cutout edges from a reassociated multiply).
#ifdef CLEAN_EARLY_Z
    precise
#endif
    vec4 base = m.base_color_factor * v_tint;    // rgb color, a alpha
    vec4 texel = vec4(1.0);                      // sampled base-color texel (LINEAR)
    float a_lod = 0.0;                           // its sampled mip level (#648 maskTestAlpha)
    // PBR terrain: blended surface, consumed by the glTF branch below.
    bool tpbr = false;
    vec3 t_orm = vec3(1.0), t_emis = vec3(0.0), t_N = vec3(0.0, 0.0, 1.0);
    const bool t_rec_ok = v_terrain_rec < uint(terrain_records.length());
    // TERRAIN BAKE (#811, clean_terrain_bake.glsl): the region's baked surface, crossfaded in
    // over [d0, d0 + band] of the main camera's distance; past it the live blend is skipped.
    // The slim G-buffer variant (CLEAN_GBUFFER_TERRAIN_BAKE) only draws patches wholly past
    // d0 + band with a ready bake (its VS collapses every other draw): bake only, no live
    // code. Probe / mirror captures (forward FS, u_sun_color.w 1 / 2) take a ready bake at
    // every distance.
    // REGISTERS: only the weight crosses the live blend -- the bake is fetched AFTER it (its
    // explicit gradients make the late, conditional fetch legal), so its 12 floats are never
    // live across terrainPBR / terrainLegacy. Fetched first, they held the live nohex FS at 87
    // registers on Pascal; after it, 64 -- the same as a twin with the bake compiled out.
    float t_bake = 0.0;
    vec3 tb_col = vec3(0.0), tb_orm = vec3(1.0, 1.0, 0.0), tb_emis = vec3(0.0), tb_N = vec3(0.0, 0.0, 1.0);
    const vec3 t_Ng = gl_FrontFacing ? normalize(v_world_normal) : -normalize(v_world_normal);
    if (V_TERRAIN && t_rec_ok)
    {
#if defined(CLEAN_GBUFFER_TERRAIN_BAKE)
        t_bake = 1.0;
#else
        t_bake = terrBakeWeight(v_terrain_rec, v_world_pos);
#ifndef CLEAN_GBUFFER
        // Probe / mirror captures (u_sun_color.w 1 / 2): a ready bake at every distance --
        // their pixels are metres wide (a 128-256 px probe face over 90 deg: ~0.6-1.2 deg),
        // past any bake's parity distance, and every capture face re-shaded the full blend.
#ifdef CLEAN_CAPTURE
        if (terrBakeReady(v_terrain_rec)) t_bake = 1.0;   // (#829: always a capture)
#else
        if (pc.u_sun_color.w > 0.5 && terrBakeReady(v_terrain_rec)) t_bake = 1.0;
#endif
#elif defined(CLEAN_CAPTURE_GBUF)
        // (#833) The deferred probe capture's G-buffer FS: the capture FS's rule above.
        if (terrBakeReady(v_terrain_rec)) t_bake = 1.0;
#endif
#endif
    }
#if defined(CLEAN_GBUFFER_TERRAIN_BAKE)
    const bool t_live = false;
#else
    const bool t_live = t_bake < 1.0;
#endif
    if (V_TERRAIN && t_rec_ok && terrain_records[v_terrain_rec].misc.y == 1u)
    {
        // PBR TERRAIN (record mode 1). Paint-map regions (misc.w == 1) have no paint
        // map source yet: LL then binds black, which weights slot 1 only.
        vec3 tcol = vec3(0.0);
#if !defined(CLEAN_GBUFFER_TERRAIN_BAKE)
        if (t_live)
        {
            const vec4 w = (terrain_records[v_terrain_rec].misc.w == 1u) ? vec4(1.0, 0.0, 0.0, 0.0) : terrainWeights(v_uv.x);
            terrainPBR(v_terrain_rec, w, v_uv_raw, t_dxy1, t_dxy2, t_dp1, t_dp2, t_Ng, exp2(taaLodBias(v_flags)),
                       tcol, t_orm, t_emis, t_N);
        }
#endif
        if (t_bake > 0.0)
        {
            terrBakeFetch(v_terrain_rec, v_uv_raw, t_dxy1, t_dxy2, t_Ng, exp2(taaLodBias(v_flags)),
                          tb_col, tb_orm, tb_emis, tb_N);
            tcol   = mix(tcol, tb_col, t_bake);
            t_orm  = mix(t_orm, tb_orm, t_bake);
            t_emis = mix(t_emis, tb_emis, t_bake);
            t_N    = t_bake >= 1.0 ? tb_N : normalize(mix(t_N, tb_N, t_bake));
        }
        base = vec4(tcol, 1.0);   // alpha 1: the depth pre-pass treats terrain as opaque
        tpbr = true;
    }
    else if (V_TERRAIN)   // TERRAIN SPLAT: 4 detail textures blended by elevation
    {
        // The 4 detail textures are packed into the material's base/normal/mr/emissive
        // handle slots (detail_0..3, low->high band). v_uv.x carries the per-vertex
        // composition coord (~0..3, region->getCompositionXY). Detail UV = LL's
        // object-plane texgen: region-local XY / RenderTerrainScale + the region's
        // origin offset (record legacy.xyz), continuous across regions. Blend matches
        // LL's alpha_ramp (inverted clamp form). Ported from the GL cleanGPUF flag-32
        // branch.
        vec3 col = vec3(0.0);
#if !defined(CLEAN_GBUFFER_TERRAIN_BAKE)
        if (t_live)
        {
            const vec4 lg = t_rec_ok ? terrain_records[v_terrain_rec].legacy : vec4(0.0, 0.0, 1.0 / 12.0, 0.0);
            vec2 d_uv = v_uv_raw * lg.z + lg.xy;
            // Explicit gradients (the TAA mip bias folded in): hex tiling fetches per cell.
            const float gs = exp2(taaLodBias(v_flags));
            const vec2 dg1 = t_dxy1 * lg.z * gs, dg2 = t_dxy2 * lg.z * gs;
            col = terrainLegacy(m, v_uv.x, d_uv, dg1, dg2);
        }
#endif
        if (t_bake > 0.0)
        {
            terrBakeFetch(v_terrain_rec, v_uv_raw, t_dxy1, t_dxy2, t_Ng, exp2(taaLodBias(v_flags)),
                          tb_col, tb_orm, tb_emis, tb_N);
            col = mix(col, tb_col, t_bake);
        }
        base = vec4(col, 1.0);
    }
    else if ((m.flags & 1u) != 0u)   // has base-color texture
    {
        uint tex = m.base_color_handle.x;
        const float lb = BASE_LOD_BIAS(tex, v_uv, v_flags);   // (#1025) taaLodBias, or a live media face's mip lock
        texel = texture(uTextures[nonuniformEXT(tex)], v_uv, lb);   // same bias as the pre-pass alpha tests
        base *= texel;
        g_base_texel_a = texel.a;
        // #648 maskTestAlpha: only a material with a cutoff reads the level (the alpha-blend
        // faces, most of the forward FS's work, never do). The material and v_flags are flat per
        // primitive, so the quad stays uniform for the implicit derivatives.
#ifdef CLEAN_EARLY_Z
        if ((v_flags & 4u) != 0u && m.alpha_cutoff >= 0.0)
#else
        if (m.alpha_cutoff >= 0.0)
#endif
            a_lod = textureQueryLod(uTextures[nonuniformEXT(tex)], v_uv).y + lb;
    }

    // Alpha-mask bucket: discard cutout fragments. cutoff < 0 => not a mask.
    // Pre-pass variant: only MASK instances (flag bit 2 = 4u, the cull's mask buckets)
    // alpha-test. The pre-pass wrote depth for opaque-bucket instances without an
    // alpha test, so an opaque instance that carries a material cutoff must not
    // discard here, or the pixel would show neither it nor what it hid.
    // Highlight Transparent keeps cutouts (the pre-passes skip the same discard).
    const bool hl_alpha = ssr.ao_params2.z > 0.5;
    rezfxDiscard(v_flags);   // <GMDX> the de-rez cut (= the mask pre-pass FSs'), after the implicit-LOD fetch
#ifdef CLEAN_EARLY_Z
    if (!hl_alpha && (v_flags & 4u) != 0u && m.alpha_cutoff >= 0.0 && maskTestAlpha(base.a, a_lod, m.alpha_cutoff) < m.alpha_cutoff)
        discard;
#else
    if (!hl_alpha && m.alpha_cutoff >= 0.0 && maskTestAlpha(base.a, a_lod, m.alpha_cutoff) < m.alpha_cutoff)
        discard;
#endif
#ifdef CLEAN_GBUFFER_BLEND
    // G-BUFFER BLEND DRAWS (RenderVKBlendOpaqueGBuffer): the alpha lists, EQUAL after the
    // alpha-blend depth pre-pass -- keep exactly the texels it wrote (THE near-opaque rule at
    // margin 0 over the same `precise` alpha product), so no pixel holds a depth without a
    // surface. Everything kept is an opaque surface from here on (no alpha in the G-buffer).
    if ((v_flags & 2u) != 0u && !blendOrHashedDepthKeeps(base.a, m.alpha_cutoff, v_flags, m.flags, m.roughness_factor,
                                                         m.spec_color_gloss.a, m.emissive_factor.a, m.base_color_factor.a * v_tint.a,
                                                         v_uv, v_material_id)) discard;
#endif

    // Alpha-blend: a fully transparent texel adds nothing to the blend -- skip all of
    // the lighting below (shadow rays, clustered lights, probes). Stacked alpha-blend
    // foliage ran the full lit FS ~6 layers deep per pixel, mostly on empty card area.
    // Highlight Transparent still shows them; glowing faces keep running (a 100%
    // transparent prim with glow is a visible halo, #26 -- its glow coverage ignores the
    // face alpha).
    // Shiny legacy faces (specular / env) keep running while the FACE is visible: LL
    // materialF's glare lifts a fully transparent texel's coverage under a highlight
    // (clear glass that shows only its glints, #470; see lightSurface).
#ifndef CLEAN_GBUFFER
    const bool glareEnv = (m.flags & 16u) != 0u && m.emissive_factor.a > 0.0;
    const bool glareAvatarMask = (v_flags & (1u | 512u)) != 0u && (m.flags & 1u) != 0u && !glareEnv;
    const bool glareCapable = (m.flags & 64u) == 0u && V_NOT_TERRAIN && !glareAvatarMask
        && (m.spec_color_gloss.a > 0.0 || glareEnv)
        && m.base_color_factor.a * v_tint.a >= (1.0 / 255.0);
    // A GLOWING face keeps running only where its GLOW shows: its glow coverage is main's glow_a -- legacy: the
    // material factor's alpha x the TEXEL's alpha, NOT the face (tint) alpha (#26: a 100 % transparent prim with
    // glow is a halo where its texture is opaque); PBR: the final alpha; an emissive-mask legacy face: always. LL
    // likewise (emissiveF.glsl: glow coverage = texture alpha x glow). So a transparent texel of a glowing texture
    // -- the empty card area between the dots of a light strand -- adds neither colour nor glow: discarded with
    // the rest (ssr.blend_policy.z bit 30, RenderVKBlendGlowTexelDiscard; off: every glowing texel runs, as before).
    const bool glowing = ((m.flags >> 8u) & 0xFFu) != 0u;
    bool glowHidden = false;
    if (glowing && (ssr.blend_policy.z & 0x40000000u) != 0u)
    {
        if ((m.flags & 64u) != 0u) glowHidden = true;   // PBR: glow_a = the final alpha (< 1/255 here)
        else if ((m.flags & 128u) == 0u)
            glowHidden = m.base_color_factor.a * ((m.flags & 1u) != 0u ? texel.a : 1.0) < (1.0 / 255.0);
    }
    if (!hl_alpha && (v_flags & 2u) != 0u && base.a < (1.0 / 255.0) && (!glowing || glowHidden)
        && !glareCapable)
        discard;
#endif

    alpha = base.a;
#if !defined(CLEAN_GBUFFER) && !defined(CLEAN_CAPTURE)
    // NEAR-OPAQUE BLEND TEXELS LIT AS OPAQUE (RenderVKBlendOpaqueGBuffer): on a frame whose
    // G-buffer took the alpha lists (the push bit: pass 2's main-view draws only), this
    // fragment was lit and composed by the deferred pass at its own depth -- skip it before
    // any lighting. The margin keeps a texel the G-buffer rounded just under the threshold
    // shaded here (over itself at worst) rather than left as a hole; the fringe below the
    // threshold blends exactly as before.
    if ((v_flags & 2u) != 0u && (g_draw_push.pad0 & BLEND_GBUF_PUSH) != 0u
        && blendDepthKeeps(base.a, m.alpha_cutoff, v_flags, kBlendSkipAlpha))
        discard;
#endif

#ifndef CLEAN_GBUFFER
    // HUD (bit 3): drawn AFTER the tonemap straight onto the swapchain, so it keeps
    // LL's display-space fullbright: stored (sRGB) texel * face colour, no lighting.
    // A HUD material (flags bit16, #532) binds the texture's UNORM view: the texel is
    // already the stored value, FILTERED IN GAMMA SPACE as LL's GL HUD samples it.
    // Through the sRGB view the bilinear / trilinear blend ran in linear light and was
    // re-encoded after: a half-covered edge texel of white-on-black text came out 188
    // instead of 128 -- bolder, foggy text and haloed icons. (A HUD face on another
    // material -- glTF asset -- still re-encodes its sRGB-view sample.)
    if ((v_flags & 8u) != 0u)
    {
        const vec3 stored = (m.flags & 65536u) != 0u ? texel.rgb : srgbEncode(texel.rgb);
        hud = vec4(stored * m.base_color_factor.rgb * v_tint.rgb, base.a);
        return false;
    }
#endif

#ifdef CLEAN_BLEND_SPLIT
    // Stage D front-layer short-circuit: stage C already lit this pixel into uBsLit, so skip
    // normal/ORM/specular/emissive fetches and TBN math (only decode legacy albedo when glowing).
    if ((bs.flags.y & BSF_FRONT) != 0u && (g_draw_push.pad0 & BS_NOFRONT_PUSH) == 0u)
    {
        const uvec2 own = bsKey(v_akdraw, uint(gl_PrimitiveID), gl_FrontFacing, g_draw_push.pad0);
        if (bsKeyMatch(texelFetch(uBsKey, ivec2(gl_FragCoord.xy), 0).xy, own))
        {
            g_bs_front = true;
            if ((m.flags & 64u) == 0u && ((m.flags >> 8u) & 0xFFu) != 0u)
            {
                const vec3 tint = m.base_color_factor.rgb * v_tint.rgb;
                s.albedo = all(equal(tint, vec3(1.0))) ? clamp(texel.rgb, 0.0, 1.0)
                         : atmosSrgbToLinear(srgbEncode(texel.rgb) * tint);
            }
            return true;
        }
    }
#endif
#if defined(CLEAN_MB_SHADE) && defined(CLEAN_BLEND_SPLIT)
    // Compute MBOIT transmittance before secondary material fetches so buried back layers
    // skip normal, bump, ORM, and specular maps (and sub-0.2% non-glowing/non-glare layers
    // short-circuit shading while still writing exact revealage outReact = vec4(a)).
    bsMbPrepareT();
    const bool mbNoGlow = ((m.flags >> 8u) & 0xFFu) == 0u;
    if (mbNoGlow && !glareCapable && !(ssr.ao_params2.z > 0.5)
        && (v_flags & (REZFX_DYING | 65536u | 8u)) == 0u
        && litDebugView() == 0 && bs.flags.x == BSD_NONE && !g_mb_tier_dbg)
    {
        // T_abs <= T_rel < 0.002: foreground layers already drove revealage <= 0.002 (< 0.5/255 delta),
        // so discard completely to skip all 3 MRT ROP writes too.
        if (g_mb_T < 0.002) discard;
        if (alpha * g_mb_T < 0.002)
        {
            g_mb_skip_shade = true;
            hud = vec4(0.0, 0.0, 0.0, alpha);
            return false;
        }
    }
    g_mb_low_weight = ((alpha * g_mb_T < 0.02) || ((v_flags & 32768u) != 0u)) && mbNoGlow;
    const bool mbSkipMaps = g_mb_low_weight;
#else
    const bool mbSkipMaps = false;
#endif

    // Back faces (world pipelines don't cull) light their visible side -- decided by
    // the TRIANGLE's winding (gl_FrontFacing), exactly as LL's shaders do. The old
    // per-fragment dot(N, V) flip inverted smooth-shaded normals that legitimately
    // lean away from the camera near silhouettes (wrinkles, curved surfaces at
    // grazing angles), turning them away from the light: dark patches that swim with
    // the camera. (The GL clean pipeline had and fixed the same bug.)
    const vec3 vn = normalize(v_world_normal);
    const vec3 Ng = gl_FrontFacing ? vn : -vn;
    s.Ng = Ng;
    s.N  = Ng;

    // World fullbright (bit 12): LL fullbrightF -- sRGB texel * colour, linearized
    // (lightSurface applies sky_hdr_scale). Haze still applies (surfacePost).
    if ((v_flags & 4096u) != 0u && V_NOT_TERRAIN)
    {
        const vec3 tint = m.base_color_factor.rgb * v_tint.rgb;
        s.model  = SURF_FULLBRIGHT;
        s.albedo = all(equal(tint, vec3(1.0))) ? clamp(texel.rgb, 0.0, 1.0)
                 : atmosSrgbToLinear(srgbEncode(texel.rgb) * tint);
        // FULLBRIGHT + SHINY: opaque legacy faces only (blend 2u / mask 4u buckets
        // never take this pass in LL).
        s.env = ((m.flags & 16u) != 0u && (v_flags & 6u) == 0u) ? m.emissive_factor.a : 0.0;
        return true;
    }

    const bool terrain = V_TERRAIN;
    // PBR BRDF only for glTF materials (flag bit6). Plain faces (no material) and
    // Blinn-Phong faces shade with LL's legacy diffuse -- routing plain faces through
    // the PBR branch as a rough dielectric added GGX + Fresnel env sheen at grazing
    // angles that LL never draws.
    const bool gltf = (m.flags & 64u) != 0u;
    if (tpbr || (!terrain && gltf))
    {
        // ---- glTF metallic-roughness (PBR terrain arrives pre-blended: t_N / t_orm /
        // t_emis, no per-map samples) ----
        vec3 N = Ng;
        if (tpbr) N = t_N;
        else if (!mbSkipMaps && (m.flags & 2u) != 0u && !litDbg(LDBG_NO_MAPS))   // normal map
        {
            vec3 tn = cleanNormalTex(texture(uTextures[nonuniformEXT(m.normal_handle.x)], mapUV(MAP_NORMAL), dataLodBias(v_flags)).xyz);
            N = applyNormalMap(vn, v_world_tangent, v_world_pos, v_uv, tn, gl_FrontFacing);
        }
        float rough = tpbr ? t_orm.g : m.roughness_factor;
        float metal = tpbr ? t_orm.b : m.metallic_factor;
        float ao    = tpbr ? t_orm.r : 1.0;
        if (!mbSkipMaps && !tpbr && (m.flags & 4u) != 0u && !litDbg(LDBG_NO_MAPS))   // ORM: R = occlusion, G = roughness, B = metallic
        {
            vec3 mr = texture(uTextures[nonuniformEXT(m.mr_handle.x)], mapUV(MAP_MR), dataLodBias(v_flags)).rgb;
            ao     = mr.r;
            rough *= mr.g;
            metal *= mr.b;
        }
        vec3 emissive = tpbr ? t_emis : m.emissive_factor.rgb;
        if (atmosDropEmissive(v_flags)) emissive = vec3(0.0);   // vintage mode
        else if (!tpbr && (m.flags & 8u) != 0u && !litDbg(LDBG_NO_MAPS))
        {
            g_emis_texel = texture(uTextures[nonuniformEXT(m.emissive_handle.x)], mapUV(MAP_EMISSIVE), taaLodBias(v_flags)).rgb;
            emissive *= g_emis_texel;
        }
        s.model    = SURF_PBR;
        s.albedo   = base.rgb;
        s.N        = N;
        s.rough    = clamp(rough, 0.0, 1.0);
        s.metal    = clamp(metal, 0.0, 1.0);
        s.ao       = ao;
        s.emissive = emissive;
        return true;
    }

    // ---- legacy / Blinn-Phong: cleanSoftenF legacy branch ----
    // LL's legacy diffuse is the sRGB texel times the (sRGB) face colour, linearized.
    // Fast-path untinted faces (tint == 1) to skip 6 SFU sRGB pow() round-trip calls.
    s.model  = SURF_LEGACY;
    if (terrain)
    {
        s.albedo = base.rgb;
    }
    else
    {
        const vec3 tint = m.base_color_factor.rgb * v_tint.rgb;
        s.albedo = all(equal(tint, vec3(1.0))) ? clamp(texel.rgb, 0.0, 1.0)
                 : atmosSrgbToLinear(srgbEncode(texel.rgb) * tint);
    }
    // Legacy material normal map (LL materialF: same TBN as PBR). Terrain reuses the
    // normal slot for a detail texture, so it is excluded.
    // Normal-map alpha scales glossiness (materialF getNormal: glossiness *= vNt.a).
    float nmap_a = 1.0;
    vec3 bump_tn;
    if (!mbSkipMaps && !terrain && legacyBumpCode(m.flags) != 0u)
    {
        // Legacy bump preset (#19; LL deferred bumpF): the preset's normal through the
        // same TBN. Glossiness stays the shininess (bumpF writes vertex_color.a).
        if (!litDbg(LDBG_NO_MAPS) && legacyBumpTN(m, v_uv, dataLodBias(v_flags), bump_tn))
            s.N = applyNormalMap(vn, v_world_tangent, v_world_pos, v_uv, bump_tn, gl_FrontFacing);
    }
    else if (!mbSkipMaps && !terrain && (m.flags & 2u) != 0u && !litDbg(LDBG_NO_MAPS))
    {
        vec4 nt = texture(uTextures[nonuniformEXT(m.normal_handle.x)], mapUV(MAP_NORMAL), dataLodBias(v_flags));
        nmap_a = nt.a;
        vec3 tn = normalize(cleanNormalTex(nt.xyz));
        s.N = applyNormalMap(vn, v_world_tangent, v_world_pos, v_uv, tn, gl_FrontFacing);
    }
    // materialF getSpecular: spec = specular map texel (raw, as stored) * specular
    // colour; no map -> (specular colour, 1). softenLightF linearizes spec.rgb.
    // env = env_intensity * spec.a; glossiness = specular exponent * normal-map alpha.
    vec4 spec_tex = vec4(1.0);
    if (!mbSkipMaps && !terrain && (m.flags & 4u) != 0u && !litDbg(LDBG_NO_MAPS))
        spec_tex = texture(uTextures[nonuniformEXT(m.mr_handle.x)], mapUV(MAP_MR), dataLodBias(v_flags));
    s.gloss = m.spec_color_gloss.a * nmap_a;
    const vec3 spec_in = spec_tex.rgb * m.spec_color_gloss.rgb;
    s.spec  = (dot(spec_in, vec3(1.0)) <= 0.0) ? vec3(0.0)
            : all(equal(spec_in, vec3(1.0)))   ? vec3(1.0)
            : atmosSrgbToLinear(spec_in);
    // Legacy materials carry env intensity in emissive_factor.a (LLCleanMaterialStore).
    s.env = ((m.flags & 16u) != 0u) ? m.emissive_factor.a * spec_tex.a : 0.0;
    if (litDbg(LDBG_NO_LEGACY_ENV)) s.env = 0.0;
    // Alpha-blend legacy faces: LL materialF's glare lifts coverage under specular highlights /
    // shiny reflections on clear glass. Textured non-shiny rigged/worn avatar blend faces use
    // texel alpha as a feathered coverage mask (hair cards, skin/nipple overlays, makeup), so
    // skip glare alpha lifting there to prevent solid opaque specular disks over feathered edges.
    const bool avatarFeathered = (v_flags & (1u | 512u)) != 0u && (m.flags & 1u) != 0u && s.env == 0.0;
    if ((v_flags & 2u) != 0u && !terrain && !avatarFeathered) s.glareA = m.base_color_factor.a * v_tint.a;
    return true;
}

// SPECULAR ANTI-ALIASING (clean_spec_aa.h): the lit models' lobe widened by the screen-space variance
// of the FINAL shading normal -- after weatherSurface, whose wet / puddle roughness and ripple normals
// it must see (applied before them, a puddle's min(rough, ...) undid it). Every lit pass calls it at
// the same point: the G-buffer write (main, -DCLEAN_GBUFFER), the split transparency's front layer
// (bsFrontMain, after its reflect test so the pick pass keeps the same pixel set) and the forward
// lit FS (shade: alpha layers, MBOIT, the planar mirror). The derivatives are taken unconditionally
// (no branch on the surface around them). KNOWN LIMIT: in a quad where decodeSurface discarded a lane
// (an alpha-mask cut-out edge) a derivative is undefined -- clean_water.frag demotes instead of
// discarding for its glint for that reason (#204) -- exactly as decodeSurface's own implicit-LOD
// texture() samples after the same discards are; the kernel's clamp (SPEC_AA_KAPPA, NaN -> 0) bounds a
// bad estimate there to at most the full widening on those edge pixels.
void surfaceSpecAA(inout SurfaceLit s)
{
    const vec3 dnx = dFdx(s.N), dny = dFdy(s.N);
    const float add = specAAKernel(dot(dnx, dnx) + dot(dny, dny));
    if (s.model == SURF_PBR)         s.rough = specAARough(s.rough, add);
    else if (s.model == SURF_LEGACY)
    {
        s.glossW = legacyGlossWeight(s);   // (the glossy env keeps the material's weight)
        s.gloss = specAAGloss(s.gloss, add);
    }
}

// CEL SHADING (#550): the VS resolved scope + per-avatar selection into v_cel bit 16
// (clean_cel_common.glsl); lit models only.
layout(location = 11) flat in uint v_cel;
bool celSurface(SurfaceLit s)
{
    return (v_cel & CEL_V_LIT) != 0u && (s.model == SURF_PBR || s.model == SURF_LEGACY);
}

// Glow factor of this fragment (material flags bits [8,16): LLCleanMaterialStore
// te->getGlow()). PBR glow (LL pbrglowF): only EMISSIVE texels glow -- factor = max
// emissive x te glow. Legacy faces glow over the whole face (LL's legacy glow pass).
// DARK GLOWS LESS: a legacy glowing face's glow strength is multiplied by its base colour's
// brightness (max channel, gamma-encoded via sqrt), so dark texels of a glowing texture (an eye's dark
// pupil on an iris set to glow) barely bloom and white texels keep their full glow. The glow
// target is the SHADED colour x glow (it takes haze, specular and ambient), so a black texel
// still bloomed; LL's own glow pass used the texture colour. PBR faces glow by their emissive
// texture already.
float g_glow_black_k = 1.0;
float glowBlackMask(Material m, SurfaceLit s)
{
    if ((m.flags & 64u) != 0u) return 1.0;
    return sqrt(clamp(max(max(s.albedo.r, s.albedo.g), s.albedo.b), 0.0, 1.0));
}
// The base-colour texel's alpha at v_uv: decodeSurface's sample when it took one.
float baseTexelA(Material m)
{
    return g_base_texel_a >= 0.0 ? g_base_texel_a
                                 : texture(uTextures[nonuniformEXT(m.base_color_handle.x)], v_uv, BASE_LOD_BIAS(m.base_color_handle.x, v_uv, v_flags)).a;
}
float materialGlow(Material m)
{
    float glow = float((m.flags >> 8u) & 0xFFu) * (1.0 / 255.0);
    if ((m.flags & 64u) != 0u && V_NOT_TERRAIN && glow > 0.0)
    {
        vec3 e = m.emissive_factor.rgb;
        if ((m.flags & 8u) != 0u)
            e *= g_emis_texel.r >= 0.0 ? g_emis_texel
               : texture(uTextures[nonuniformEXT(m.emissive_handle.x)], mapUV(MAP_EMISSIVE), taaLodBias(v_flags)).rgb;
        glow *= max(max(e.r, e.g), e.b);
    }
    // LEGACY EMISSIVE-MASK (LL DIFFUSE_ALPHA_MODE_EMISSIVE, flag bit7): the diffuse alpha is
    // not transparency, it is the emissive mask -- glow = te glow * diffuse.a (#515).
    else if ((m.flags & 128u) != 0u && (m.flags & 1u) != 0u && V_NOT_TERRAIN && glow > 0.0)
        glow *= m.base_color_factor.a * baseTexelA(m);
    return glow;
}

#ifdef CLEAN_GBUFFER
// ---- G-BUFFER variant: pass 1b's opaque / mask / rigged
// draws, EQUAL after the depth pre-pass (CLEAN_EARLY_Z: the same discards and `precise`
// alpha). Writes the decoded surface (clean_gbuffer.glsl); clean_deferred_light.comp
// lights it. Never HUD (the forward FS); alpha-blend only as -DCLEAN_GBUFFER_BLEND
// (RenderVKBlendOpaqueGBuffer): the alpha lists' near-opaque texels, EQUAL after the
// alpha-blend depth pre-pass (THE rule, clean_blend_depth_rule.glsl). The builder / debug
// views it knows per fragment go in the overlay code (clean_gbuffer.glsl GB_OV_*), drawn
// over the lit colour by the lighting.
// -DCLEAN_CAPTURE_GBUF (#833, RenderVKProbeDeferred): the reflection-probe faces' G-buffer
// (their opaque / mask / rigged draws in the capture's own states, the mask pre-pass then
// EQUAL); clean_probe_defer.comp lights it at probe resolution. Same decode -- the terrain
// takes a ready bake at every distance, as the capture FS does.
layout(location = 1) out vec4 outG1;
layout(location = 2) out vec4 outG2;
layout(location = 3) out vec4 outG3;

#ifndef CLEAN_CAPTURE_GBUF
// The RenderVKDebugView terms the lighting cannot rebuild from the G-buffer (it has no vertex
// tangent, no material record), as the forward FS draws them -- the overlay's debug codes
// (clean_gbuffer.glsl GB_OV_DBG_*), the colour in G3:
//   11 / 12 the vertex tangent / its sign (dbgTangentView), shown as is (lit models only, as
//      lightSurface's debug blocks);
//   19 the base-colour map's storage format, 23 / 24 its residency (#685; Material
//      .base_color_handle.y holds the code while the view is on, fillDbgMipCodes) -- over the lit
//      colour's brightness; 0 = dark (no texture). Their colour key: the forward FS's main().
void gbufferDebugColor(Material m, SurfaceLit s, inout uint overlay, inout vec3 c)
{
    const int dv = litDebugView();
    if (dv == 11 || dv == 12)
    {
        if (s.model == SURF_FULLBRIGHT) return;
        overlay = GB_OV_DBG_RAW;
        c = dbgTangentView(dv == 12);
    }
    else if (dv == 19)
    {
        const vec3 kFmt[10] = vec3[10](vec3(0.6), vec3(1.0, 0.15, 0.1), vec3(1.0, 0.55, 0.0), vec3(1.0, 0.95, 0.1),
                                       vec3(0.15, 0.4, 1.0), vec3(0.1, 0.9, 0.2), vec3(1.0, 0.1, 0.9),
                                       vec3(0.1, 0.9, 0.95), vec3(1.0, 0.55, 0.7), vec3(0.55, 0.33, 0.15));
        overlay = GB_OV_DBG_LUM;
        c = (m.flags & 1u) != 0u ? kFmt[min(m.base_color_handle.y, 9u)] : vec3(0.0);
    }
    else if (dv == 23 || dv == 24)
    {
        const uint h = m.base_color_handle.y;
        const vec3 kLvl[4] = vec3[4](vec3(0.1, 0.9, 0.2), vec3(1.0, 0.95, 0.1), vec3(1.0, 0.5, 0.0), vec3(1.0, 0.1, 0.08));
        vec3 col = vec3(0.6);
        if ((h & 0x80000000u) == 0u) col = vec3(0.0);
        else if ((h & 0x2000u) != 0u) col = vec3(0.6);
        else if ((h & 0x4000u) != 0u) col = vec3(1.0, 0.1, 0.9);
        else
        {
            const uint rd = h & 15u, rq = (h >> 4) & 15u, dm = (h >> 8) & 15u;
            if (dv == 23)
                col = (rd == 0u && (h & 0x1000u) != 0u) ? vec3(0.1, 0.55, 1.0) : kLvl[min(rd, 3u)];
            else if (rd > rq) col = kLvl[min(rd - rq, 3u)];
            else if (rd < rq) col = vec3(0.6, 0.8, 1.0);
            else col = rq > dm ? vec3(0.65, 0.25, 1.0) : kLvl[0];
        }
        overlay = GB_OV_DBG_LUM;
        c = col;
    }
}
#endif

void main()
{
    // Shading-rate overlay (LDBG_VRS_VIEW): the fragment's size, as the forward FS takes it
    // (neighbouring coarse fragments sit a fragment width apart; uniform control flow).
    vec2 fsz = vec2(1.0);
    if (litDbg(LDBG_VRS_VIEW)) fsz = vec2(abs(dFdx(gl_FragCoord.x)), abs(dFdy(gl_FragCoord.y)));
    Material m = materials[v_material_id];
    SurfaceLit s;
    float alpha;
    vec4 hud;
    decodeSurface(m, s, alpha, hud);
    s.skin = (m.flags & (1u << 23)) != 0u;   // set before weatherSurface so wet skin stays soft (no mirror sheen)
    weatherSurface(s, v_world_pos);   // (#783: the G-buffer holds the wet surface)
#ifndef CLEAN_CAPTURE_GBUF
    // Shoreline capillary wet band (RenderVKWaterOpticalFX): subtle exponential darkening and
    // dielectric dampness right at the waterline (no periodic sine contour or metallic chrome spec).
    if (specWaterOpticalOn() && ssr.ao_params2.w < 0.5 && (ssr.mist_field.x | ssr.mist_field.y) != 0u
        && ssr.mist_field.z >= 2u && s.Ng.z > 0.05 && (s.model == SURF_PBR || s.model == SURF_LEGACY))
    {
        const vec3 wf = cmWaterMistField(v_world_pos.xy);
        if (wf.z > 0.0 && abs(wf.y) < 1.8)
        {
            const float hW = v_world_pos.z - wf.x;
            if (hW > -0.04 && hW < 0.30)
            {
                const float band = exp(-max(hW, 0.0) * 10.5)
                                 * (1.0 - smoothstep(0.8, 1.8, abs(wf.y))) * wf.z;
                if (band > 1e-3)
                {
                    if (s.model == SURF_PBR)
                    {
                        const float porous = 1.0 - s.metal;
                        s.albedo *= mix(1.0, 0.68, band * porous);
                        s.rough = mix(s.rough, min(s.rough, 0.32), band * 0.55);
                    }
                    else
                    {
                        s.albedo *= mix(1.0, 0.70, band);
                        s.gloss = mix(s.gloss, max(s.gloss, 0.58), band * 0.45);
                        s.spec = max(s.spec, vec3(0.035 * band));
                    }
                }
            }
        }
    }
#endif
    surfaceSpecAA(s);                 // (the G-buffer holds the anti-aliased lobe: every consumer reads it)
    s.cel = celSurface(s);
    float glow = materialGlow(m);
    const float rezGlow = rezfxSurface(v_flags, v_world_pos, s);   // <GMDX> rez effect paint
    // Glow coverage as the forward path's outGlow alpha (#751): a legacy face's glow is
    // masked by its texture alpha (the alpha-mode-None glow mask -- only the painted
    // lights of a collar glow) and the material alpha. Emissive-mask faces already fold
    // the alpha into materialGlow; PBR faces glow by their emissive texture.
    if ((m.flags & 128u) == 0u && (m.flags & 64u) == 0u && glow > 0.0)
    {
        glow *= m.base_color_factor.a;
        if ((m.flags & 1u) != 0u && V_NOT_TERRAIN)
            glow *= baseTexelA(m);
    }
    if (glow > 0.0) glow *= glowBlackMask(m, s);
    glow = max(glow, rezGlow);   // <GMDX>
    // OVERLAY (clean_gbuffer.glsl GB_OV_*). Highlight Transparent (Build > Options, Ctrl+Alt+T;
    // LL sShowDebugAlpha): alpha-mask faces red, their cutouts kept (decodeSurface), water
    // exclusion surfaces (invisiprims, bit 16) green -- the forward FS's tint on alpha-blend
    // faces. It wins over the rate overlay (mask buckets always shade at full rate).
    uint overlay = GB_OV_NONE;
    vec3 dbgColor = vec3(0.0);
#ifndef CLEAN_CAPTURE_GBUF
    if (fsz.x > 1.5 || fsz.y > 1.5)
        overlay = (fsz.x > 1.5 && fsz.y > 1.5) ? GB_OV_RATE_2X2 : (fsz.x > 1.5 ? GB_OV_RATE_2X1 : GB_OV_RATE_1X2);
    if (ssr.ao_params2.z > 0.5 && (v_flags & 8u) == 0u)
    {
        if ((v_flags & 65536u) != 0u) overlay = GB_OV_HL_GREEN;
        else if ((v_flags & 6u) != 0u) overlay = GB_OV_HL_RED;
    }
#ifndef CLEAN_GBPROBE_NO_DEBUG   // (RenderVKGbufRegProbe: the debug views' register cost)
    gbufferDebugColor(m, s, overlay, dbgColor);
#endif
#endif
    gbufferPack(s, glow, (v_flags & 16384u) != 0u, overlay, dbgColor, outColor, outG1, outG2, outG3);
#if defined(CLEAN_WEATHER_AVATAR_ONLY) && !defined(CLEAN_CAPTURE_GBUF)
    // Tag avatar / worn-rigid-attachment / moving-object pixels when deferred static weather
    // compute (clean_weather_gbuf.comp, ssr.weather[14].w bit 512) will run on the main view's
    // G-buffer, so compute skips (and untags) pixels that already ran inline weather here.
    if ((v_flags & (1u | 512u | 2097152u)) != 0u && pc.u_sun_color.w < 0.5
        && (uint(ssr.weather[14].w + 0.5) & 512u) != 0u)
        outG1.z += (outG1.z >= 0.0 ? 2.0 : -2.0);
#endif
}

#else   // forward

// Glow target (LL per-face glow): shaded color * glow, blended like color so nearer
// geometry occludes glow behind it. Blurred + composited by clean_glow.comp /
// clean_glow_combine.frag. HUD passes have no glow attachment (write discarded).
layout(location = 1) out vec4 outGlow;
// REACTIVE MASK (F5): render pass 2's third attachment (RGBA8, MAX blend, the alpha
// pipelines write R, and B on no-history faces): this fragment's coverage, which the TAA resolve reads as
// "no motion vector here, trust the history less" (clean_taa.comp). Pass 2b clears
// it before the water, so only the post-water alpha (and the particles) count -- as
// the old reactive reference (the scene re-copied after the water, #204) did. Every
// other pipeline has no attachment 2 (write discarded) or masks it.
// B (#605): the same coverage on a no-history face (live media / animated texture,
// noTemporalFace): the resolve takes this frame only there, in proportion -- the
// blended counterpart of the motion pre-pass's no-history mask for opaque faces.
layout(location = 2) out vec4 outReact;
#ifdef CLEAN_BS_FRONT
// SPLIT TRANSPARENCY stage B (bsFrontMain): locations 0-2 F0-F2 (outColor / outGlow / outReact), 3 F3, 4 the identity.
layout(location = 3) out vec4 outBsF3;
layout(location = 4) out uvec4 outBsKey;
#endif
#ifdef CLEAN_MB_AVBOIT
// AVBOIT (mode 3, 5 MRTs): loc 0-3 hold 16 optical-depth slices (4xRGBA16F ADD), loc 4 holds nearest warped depth (R32F MIN).
layout(location = 3) out vec4 outAvExtD;
layout(location = 4) out float outAvNear;
#endif

// MOMENT-BASED OIT (RenderVKAlphaMBOIT; clean_mboit.glsl has the contract, LLCleanAlphaMBOITVK records it):
// -DCLEAN_MB_MOMENTS the moments pass (locations 0 / 1 the additive moment targets), -DCLEAN_MB_SHADE the
// shade pass (0 the colour sum, 1 the glow sum, 2 the revealage), both with -DCLEAN_BLEND_TOL and MB_SET (the
// module's set: 2 in the plain layout, 3 after the RT set). The shade pass runs behind the cutoff depth with
// the depth test ahead of the shader: a layer the cutoff hides never launches it.
#if defined(CLEAN_MB_MOMENTS) || defined(CLEAN_MB_SHADE)
#include "clean_mboit.glsl"
#endif
#ifdef CLEAN_MB_SHADE
layout(early_fragment_tests) in;
#endif

#ifdef CLEAN_BLEND_TOL
// ---- ALPHA-BLEND DEPTH TOLERANCE (#731; -DCLEAN_BLEND_TOL: the main view's LIT_ALPHA,
// render pass 2 only; rigged alpha keeps the exact hardware test, #742) ----
// "Onion skin" blended layers (a baked-AO decal < 1 mm over a road) cross the surface
// under them by the vertex quantization (#573: int16 lattice per slot, ~1-2 mm on 64 m
// faces, plus the asset's own U16 positions); the jittered main view (TAA / FSR) flipped
// that near-tie pixel by pixel every frame. These pipelines therefore run WITHOUT the
// hardware depth test, and this test is the authority: a blended fragment draws unless
// it lies more than (base + scale x distance) / |N.V| (capped) BEHIND the opaque depth
// along its view ray, measured in metres. The opaque depth is pass 1's final depth (incl.
// the alpha-depth pre-pass's near-opaque blend texels), read-only in pass 2
// (DEPTH_READ_ONLY_OPTIMAL, also the water's depth source), at render size.
//
// COARSE SHADING (generic; the blend pipelines no longer use a coarse rate): one invocation
// would cover fw x fh pixels, and the hardware depth test used to keep the occlusion per pixel. The test runs per covered
// pixel and writes gl_SampleMask: with one sample per pixel the coverage index of pixel
// (px, py) of the fragment is fw * fh - 1 - (px + py * fw) (Vulkan spec, "Multisampling":
// coverage index under a fragment shading rate). A device without
// fragmentShadingRateWithShaderSampleMask clamps these draws to 1x1 (spec), which is
// equally correct.
// (#1075 LAYERED STEREO: the main depth has a layer per view -- this view's is CLEAN_VIEW; a
//  2D_ARRAY view at every view count, draw set 0 binding 40 in every shader that names it)
layout(set = 0, binding = 40) uniform sampler2DArray uBlendSceneDepth;
// AVATAR ALPHA DEPTH (clean_blend_depth_rule.glsl AVATAR DENSE LAYER): an avatar face tests the avatar
// depth instead (binding 69: pass 1's depth + every avatar's dense blend texels) while it is live --
// the worn rigid attachments in the static lists, which have no hardware test here (#731); the rigged
// faces' hardware test already ran against the same target (their own pass-2 scope), so for them this
// changes nothing. World faces keep the main depth.
layout(set = 0, binding = 69) uniform sampler2DArray uAvatarSceneDepth;
#ifdef CLEAN_BLEND_TOL_FN
// #1147 COVER CULL (clean_alpha_k.glsl; LIT_ALPHA and LIT_RIG_ALPHA, the main view's pass 2): a
// fragment the layers composited after it cover to below AK_EPS at every pixel it would write
// leaves here, before any lighting. Not under Highlight Transparent (every layer shows), and
// never a glowing face (its glow is the visible part, #26).
// The covers themselves: the cover pass's R32_UINT targets, one per water side (draw set 0 binding
// 71, LLCleanAlphaKVK; read at the fragment's own pixels only).
layout(set = 0, binding = 71) uniform usampler2D uAkCover[2];
#define AK_COVER_IMAGES
#include "clean_alpha_k.glsl"
uint g_akDbgCls = 4u;   // RenderVKAlphaCoverDebug bit 4: the fragment's cover class (AKC_*; 4 = none tested)

// Discards the fragment when every covered pixel is hidden beyond the tolerance, or covered
// by the later layers (#1147), else masks the hidden pixels. Returns true when the tolerance
// kept a pixel the strict test (in front or level) would have hidden (the debug tint).
// Uniform control flow (derivatives).
bool blendDepthTolerance()
{
    // (#1678) THE PLANAR MIRROR'S VIEW: its depth is the chain's own view target, not draw set 0's binding 40 (the main
    // view's) -- its alpha draws take the hardware depth test against it instead (recordMirror), and the main view's
    // cover lists do not apply. Uniform per draw.
    // (this function writes gl_SampleMask: an invocation that leaves without it would have an undefined mask -- full
    //  coverage here)
    if (mirrorPass()) { gl_SampleMask[0] = -1; return false; }
    const uint akPad = g_draw_push.pad0;
    const bool akAny = ssr.ao_params2.z <= 0.5 && ((materials[v_material_id].flags >> 8u) & 0xFFu) == 0u;
    const bool akOn = akAny && akBuilt(akPad);        // the K lists
    const bool akCv = akAny && akCoverBuilt(akPad);   // the near-opaque covers
    const uvec2 akOwn = akOn ? akOrder(akPad, v_akdraw, uint(gl_PrimitiveID), gl_FrontFacing) : uvec2(0u);
    const uint akOwnCv = akCv ? akCoverKey(akPad, v_akdraw, uint(gl_PrimitiveID), gl_FrontFacing) : 0u;
    const uint akS = akSide(akPad);
    bool akAll = akOn || akCv;   // every kept pixel covered so far (by a cover or the lists)
    bool akAllCv = akCv;         // ... by a near-opaque cover alone (would be: the bisect modes drop nothing)
    const bool akNoDrop = akCv && (akCoverDebug() & (AKD_COUNT_ONLY | AKD_COLOUR)) != 0u;
    uint akCls = 4u;             // the cover class at the first kept pixel (AKC_*; 4 = none tested)
    // (the bisect readout's pixel: the screen centre)
    const ivec2 akCentre = ivec2(int(ssr.alpha_cover.z & 0xFFFFu) / 2, int(ssr.alpha_cover.z >> 16u) / 2);
    // Fragment size: neighbouring coarse fragments sit a fragment width apart (see the
    // LDBG_VRS_VIEW overlay in main).
    const vec2 fsz = clamp(round(vec2(abs(dFdx(gl_FragCoord.x)), abs(dFdy(gl_FragCoord.y)))), vec2(1.0), vec2(4.0));
    // 1 / view depth: gl_FragCoord.w is 1 / clip w (= view depth in the perspective main
    // view); it and the depth gl_FragCoord.z (no depth bias on these pipelines) are affine
    // in screen space -> per pixel from their derivatives (per fragment width).
    const float iw  = gl_FragCoord.w;
    const vec2  diw = vec2(dFdx(iw), dFdy(iw)) / fsz;
    const vec2  dz  = vec2(dFdx(gl_FragCoord.z), dFdy(gl_FragCoord.z)) / fsz;
    const ivec2 fw  = ivec2(fsz);
    const ivec2 org = ivec2(floor(gl_FragCoord.xy / fsz)) * fw;   // fragments align to their size
    const ivec2 res = textureSize(uBlendSceneDepth, 0).xy;
    // Opaque 1 / view depth: along one pixel's ray 1 / w is affine in the depth, with slope
    // I[2][3] of the inverse view-projection (its w row is translation-free), and the
    // fragment's own (z, 1 / w) lies on that line -- so iwO = iwF + I[2][3] (zO - zF). Its
    // error scales with the GAP, not with the absolute depth (no x / y / constant terms of
    // a float inverse built around a ~km translation). Reversed-Z: 0 = sky, nearer = larger.
    const float kz = pc.u_inv_view_proj[2][3];
    // Metres along this ray per metre of view depth (>= 1), and the tolerance.
    const vec3  toEye = mainReceiverEye(v_world_pos, pc.u_cam_time.xyz) - v_world_pos;
    const float distF = length(toEye);
    const float k = distF * iw;
    const float nl = length(v_world_normal);
    const float ndv = (nl > 1e-6 && distF > 1e-6) ? abs(dot(v_world_normal / nl, toEye / distF)) : 1.0;
    const float graze = min(1.0 / max(ndv, 1e-4), max(ssr.blend_tol.z, 1.0));
    // Floor: float noise (a tie -- a blend texel the alpha-depth pre-pass wrote, rebuilt
    // per pixel under coarse shading -- must still pass with the tolerance off).
    const float noise = 2e-5 * distF;
    // AVATAR GEOMETRY IS EXACT (#742 / #750): worn rigid attachments (instance bit9) and
    // rigged faces (bit0; their pipelines no longer run this FS) take the noise floor only,
    // i.e. the pre-#731 strict test. Their layers sit millimetres apart on purpose (prim
    // eyes under lids, layered eye / makeup / clothing shells) -- inside a 4 mm x grazing
    // window, so hidden layers drew over the near-opaque ones the alpha-depth pre-pass had
    // made win -- and they are small, so the #573 lattice step the tolerance absorbs (~1-2 mm
    // on 64 m world faces) is microns there. World faces keep it (the #731 road decal).
    const bool exact = (v_flags & (1u | 512u)) != 0u;
    const bool avDepth = avatarDepthLive() && avatarDepthFace(v_flags);   // (uniform per draw)
    // ORTHOGRAPHIC view (ported from GunMetal-DX, squeedledorf, LGPL 2.1, v0.3.0 cf5f1f4): w is
    // 1 everywhere, so the 1 / w line above is flat (kz = 0) and could never find a fragment
    // behind the opaque surface -- every blended face drew over everything (blended floors
    // through roofs). There depth is linear: metres along the (parallel) ray per unit of depth =
    // |column 2 of the inverse view-projection|. The eye is ~1 km away, so the distance term is
    // left out (the base tolerance only).
    const bool ortho = abs(kz) < 1e-12;
    const float ortho_mpz = ortho ? length(vec3(pc.u_inv_view_proj[2].xyz)) : 0.0;
    const float tol = exact ? noise : max((ssr.blend_tol.x + (ortho ? 0.0 : ssr.blend_tol.y * distF)) * graze, noise);
    const int n = fw.x * fw.y;
    uint mask = 0u;
    bool saved = false;
    for (int py = 0; py < fw.y; ++py)
    {
        for (int px = 0; px < fw.x; ++px)
        {
            const ivec2 pix = org + ivec2(px, py);
            const vec2  c   = vec2(pix) + 0.5;
            const vec2  off = c - gl_FragCoord.xy;
            const float iwF = iw + dot(diw, off);
            const float zF  = gl_FragCoord.z + dot(dz, off);
            const ivec3 zt  = ivec3(clamp(pix, ivec2(0), res - 1), int(CLEAN_VIEW));
            const float zO  = avDepth ? texelFetch(uAvatarSceneDepth, zt, 0).r : texelFetch(uBlendSceneDepth, zt, 0).r;
            bool keep = true;
            if (ortho)   // (see above): reversed-Z, nearer = larger
            {
                if (zO > 0.0 && zO > zF)
                {
                    const float gap = (zO - zF) * ortho_mpz;
                    keep = gap <= tol;
                    saved = saved || (keep && gap > noise);
                }
            }
            else if (zO > 0.0 && iwF > 0.0)
            {
                const float iwO = iwF + kz * (zO - zF);
                if (iwO > iwF)   // the fragment is farther than the opaque surface
                {
                    const float gap = k * (1.0 / iwF - 1.0 / iwO);   // metres along the ray
                    keep = gap <= tol;
                    saved = saved || (keep && gap > noise);
                }
            }
            if (keep)
            {
                mask |= 1u << uint(n - 1 - (px + py * fw.x));
                bool cv = false;
                if (akCv)
                {
                    const uint stored = akCoverStored(pix, akS);
                    const uint cls = akCoverClass(stored, akOwnCv);
                    if (akCls == 4u) akCls = cls;
                    akAllCv = akAllCv && cls == AKC_LATER;
                    cv = cls == AKC_LATER && !akNoDrop;
                    if (pix == akCentre && !gl_HelperInvocation)
                    {   // the bisect readout: the last fragment's own key at the centre, and what the covers stored
                        atomicMax(akCoverCounters().w[6], akOwnCv);
                        akCoverCounters().w[7] = stored;
                    }
                }
                if (akAll && !cv && !(akOn && akCovered(pix, akS, akOwn))) akAll = false;
            }
        }
    }
    if (akOn)
    {   // The auto switch's saving counter (LLCleanAlphaKVK): fragments the LISTS dropped (not the
        // covers alone, which cost no list pass), one atomic per subgroup.
        const uvec4 drop = subgroupBallot(akAll && !akAllCv && mask != 0u && !gl_HelperInvocation);
        if (subgroupElect())
        {
            const uint nd = subgroupBallotBitCount(drop);
            if (nd != 0u) atomicAdd(akCounters().w[1], nd);
        }
    }
    if (akCv)
    {   // The cover self-check (LLCleanAlphaKVK::coverSample): dropped / lit, one atomic per subgroup each.
        const bool live = mask != 0u && !gl_HelperInvocation;
        const uvec4 dropB = subgroupBallot(live && akAllCv);   // (would-be drops in the bisect modes)
        const uvec4 litB  = subgroupBallot(live && !akAll);
        const uvec4 c0 = subgroupBallot(live && akCls == AKC_EQUAL), c1 = subgroupBallot(live && akCls == AKC_LATER);
        const uvec4 c2 = subgroupBallot(live && akCls == AKC_NONE),  c3 = subgroupBallot(live && akCls == AKC_EARLIER);
        if (subgroupElect())
        {
            AkWords cnt = akCoverCounters();
            const uint nd = subgroupBallotBitCount(dropB), nl = subgroupBallotBitCount(litB);
            if (nd != 0u) atomicAdd(cnt.w[0], nd);
            if (nl != 0u) atomicAdd(cnt.w[1], nl);
            const uint n0 = subgroupBallotBitCount(c0), n1 = subgroupBallotBitCount(c1);
            const uint n2 = subgroupBallotBitCount(c2), n3 = subgroupBallotBitCount(c3);
            if (n0 != 0u) atomicAdd(cnt.w[2], n0);
            if (n1 != 0u) atomicAdd(cnt.w[3], n1);
            if (n2 != 0u) atomicAdd(cnt.w[4], n2);
            if (n3 != 0u) atomicAdd(cnt.w[5], n3);
        }
        g_akDbgCls = akCls;
    }
    if (mask == 0u) discard;
    if (akAll) discard;   // #1147: covered wherever it would draw
    gl_SampleMask[0] = int(mask);
    return saved;
}
#endif
#endif

#if defined(CLEAN_MB_MOMENTS) || defined(CLEAN_MB_SHADE)
// ---- MBOIT DEPTH RULE (clean_mboit.glsl): the #731 tolerance test of blendDepthTolerance, per pixel (these
// pipelines shade every pixel: no coarse rate) and without the cover lists / glow-subset split (off while
// MBOIT runs). Both passes keep exactly the same fragments: the moments are those of the layers the shade
// pass composites. Half-resolution moments: the fragment covers 2 x 2 render pixels -- kept when it lies in
// front (within the tolerance) of the FARTHEST of their opaque depths (it is visible in at least one; a
// layer hidden at the others only adds absorbance behind their opaque surface, where nothing is shaded).
// Avatars never draw here (clean_draw.vert CLEAN_VS_MB_WORLD collapses them): the world tolerance only.
bool mbDepthKeep()
{
    const float iwF = gl_FragCoord.w;
    const float zF  = gl_FragCoord.z;
    const ivec2 res = textureSize(uBlendSceneDepth, 0).xy;
    float zO;
#ifdef CLEAN_MB_MOMENTS
    if (mb.sizes.z != 0u)
    {
        const vec4 z4 = textureGather(uBlendSceneDepth, vec3((vec2(ivec2(gl_FragCoord.xy) * 2) + 1.0) / vec2(res), 0.0), 0);
        zO = min(min(z4.x, z4.y), min(z4.z, z4.w));
    }
    else
#endif
    zO = texelFetch(uBlendSceneDepth, ivec3(clamp(ivec2(gl_FragCoord.xy), ivec2(0), res - 1), 0), 0).r;
    if (!(zO > 0.0) || !(iwF > 0.0) || !(zO > zF)) return true;   // sky or in front of / level with opaque surface
    const float kz = pc.u_inv_view_proj[2][3];
    const bool ortho = abs(kz) < 1e-12;
    const float iwO = ortho ? 0.0 : (iwF + kz * (zO - zF));
    if (!ortho && !(iwO > iwF)) return true;   // in front of (or level with) the opaque surface
    const vec3  toEye = pc.u_cam_time.xyz - v_world_pos;
    const float distF = length(toEye);
    const float nl = length(v_world_normal);
    const float ndv = (nl > 1e-6 && distF > 1e-6) ? abs(dot(v_world_normal / nl, toEye / distF)) : 1.0;
    const float graze = min(1.0 / max(ndv, 1e-4), max(ssr.blend_tol.z, 1.0));
    const float noise = 2e-5 * distF;
    const float tol = max((ssr.blend_tol.x + (ortho ? 0.0 : ssr.blend_tol.y * distF)) * graze, noise);
    if (ortho)
        return (zO - zF) * length(vec3(pc.u_inv_view_proj[2].xyz)) <= tol;
    return distF * iwF * (1.0 / iwF - 1.0 / iwO) <= tol;   // metres along the ray behind it
}
// The moments at this render pixel: the texel itself, or (half resolution) bilinear over the four
// moment texels around it -- a mix of distributions is the mix of their moments. (The nearest layer's
// fraction Fn = mbNearFraction(zn) is precomputed once per render pixel in P_CUTOFF -> uMbNearFn.)
// Half-resolution moment fetch with single-layer fast path via L1-cached R32F uMbHalfCut:
// returns false when all 4 neighbor moment texels are empty (3.0) or single-layer (2.5),
// skipping all 8 MomA/MomB fetches, uMbNearFn, log(), and the Hankel solve (T = 1.0).
bool mbMomentsHalfNeedSolve(ivec2 px, out vec4 A, out vec4 B)
{
    const ivec2 ms = ivec2(mb.sizes.x & 0xFFFFu, mb.sizes.x >> 16u);
    A = vec4(0.0); B = vec4(0.0);
    if (mb.sizes.z >= 2u)
    {
        const vec2 uv = (vec2(px) + 0.5) * 0.5 / vec2(ms);
#if defined(CLEAN_MB_SHADE) && defined(CLEAN_BLEND_SPLIT)
        const vec4 hc = g_mb_hc_ok ? g_mb_hc : textureGather(uMbHalfCut, uv, 0);
#else
        const vec4 hc = textureGather(uMbHalfCut, uv, 0);
#endif
        if (min(min(hc.x, hc.y), min(hc.z, hc.w)) >= 2.25) return false;
        A = textureLod(uMbMomA, uv, 0.0);
        B = textureLod(uMbMomB, uv, 0.0);
        return B.x > 1e-7;
    }
    const vec2 u = (vec2(px) + 0.5) * 0.5 - 0.5;
    const ivec2 b = ivec2(floor(u));
    const ivec2 t0 = clamp(b, ivec2(0), ms - 1);
    const ivec2 t1 = clamp(b + ivec2(1, 0), ivec2(0), ms - 1);
    const ivec2 t2 = clamp(b + ivec2(0, 1), ivec2(0), ms - 1);
    const ivec2 t3 = clamp(b + ivec2(1, 1), ivec2(0), ms - 1);
#if defined(CLEAN_MB_SHADE) && defined(CLEAN_BLEND_SPLIT)
    const float c0 = g_mb_hc_ok ? g_mb_hc.x : texelFetch(uMbHalfCut, t0, 0).r;
    const float c1 = g_mb_hc_ok ? g_mb_hc.y : texelFetch(uMbHalfCut, t1, 0).r;
    const float c2 = g_mb_hc_ok ? g_mb_hc.z : texelFetch(uMbHalfCut, t2, 0).r;
    const float c3 = g_mb_hc_ok ? g_mb_hc.w : texelFetch(uMbHalfCut, t3, 0).r;
#else
    const float c0 = texelFetch(uMbHalfCut, t0, 0).r;
    const float c1 = texelFetch(uMbHalfCut, t1, 0).r;
    const float c2 = texelFetch(uMbHalfCut, t2, 0).r;
    const float c3 = texelFetch(uMbHalfCut, t3, 0).r;
#endif
    if (min(min(c0, c1), min(c2, c3)) >= 2.25) return false;
    const vec2 f = u - vec2(b);
    const float w0 = (1.0 - f.x) * (1.0 - f.y);
    const float w1 = f.x * (1.0 - f.y);
    const float w2 = (1.0 - f.x) * f.y;
    const float w3 = f.x * f.y;
    if (c0 < 2.75) { A += w0 * texelFetch(uMbMomA, t0, 0); B += w0 * texelFetch(uMbMomB, t0, 0); }
    if (c1 < 2.75) { A += w1 * texelFetch(uMbMomA, t1, 0); B += w1 * texelFetch(uMbMomB, t1, 0); }
    if (c2 < 2.75) { A += w2 * texelFetch(uMbMomA, t2, 0); B += w2 * texelFetch(uMbMomB, t2, 0); }
    if (c3 < 2.75) { A += w3 * texelFetch(uMbMomA, t3, 0); B += w3 * texelFetch(uMbMomB, t3, 0); }
    return B.x > 1e-7;
}
void mbMomentsAt(ivec2 px, out vec4 A, out vec4 B)
{
    if (mb.sizes.z == 0u)
    {
        A = texelFetch(uMbMomA, px, 0);
        B = texelFetch(uMbMomB, px, 0);
        return;
    }
    const ivec2 ms = ivec2(mb.sizes.x & 0xFFFFu, mb.sizes.x >> 16u);
    const vec2 u = (vec2(px) + 0.5) * 0.5 - 0.5;
    const ivec2 b = ivec2(floor(u));
    const vec2 f = u - vec2(b);
    A = vec4(0.0); B = vec4(0.0);
    for (int k = 0; k < 4; ++k)
    {
        const ivec2 o = ivec2(k & 1, k >> 1);
        const ivec2 t = clamp(b + o, ivec2(0), ms - 1);
        const float wk = (o.x == 1 ? f.x : 1.0 - f.x) * (o.y == 1 ? f.y : 1.0 - f.y);
        A += wk * texelFetch(uMbMomA, t, 0);
        B += wk * texelFetch(uMbMomB, t, 0);
    }
}
#endif
#ifdef CLEAN_MB_MOMENTS
// ---- MBOIT PASS 1: the moments (clean_mboit.glsl). Direct alpha-only evaluation mirroring every discard
// and alpha rule of decodeSurface without SurfaceLit / normal / ORM / spec / emissive / weather decoding,
// reading Material fields directly from materials[v_material_id] and fusing rezfxBack + rezfxDiscard +
// rezfxFadeOpacity into one slot lookup (no duplicate rzPieceTime Voronoi loop).
// Location 0 += od (z, z^2, z^3, z^4); location 1 += (od, mode 2: od z^5, od z^6; the fragment count in .y
// (mode 1) / .w (mode 2) for the layer-count view); location 2 = min(z) (the nearest layer, clean_mboit.glsl).
void mbMomentsMain()
{
    if ((v_flags & (2048u | 8u)) != 0u) discard;                       // water, HUD (never MBOIT)
    const bool hl_alpha = ssr.ao_params2.z > 0.5;
    if ((v_flags & 65536u) != 0u && !hl_alpha) discard;                // invisiprim unless Highlight Transparent
    const bool backNeedRez = !gl_FrontFacing && (v_flags & 256u) == 0u;
    const uint rzSlot = rezfxSlotOf(v_flags);
    // Single-sided back face: only dying static disintegrate/shatter fragments can survive rezfxBack().
    if (backNeedRez && ((v_flags & (REZFX_DYING | 1u)) != REZFX_DYING || rzSlot == 0u || v_rez_box.w < 0.5))
        discard;

    const uint mid = v_material_id;
    const uint mflags = materials[mid].flags;
    const float factor_a = materials[mid].base_color_factor.a;
    const float face_a = factor_a * v_tint.a;
    const float cutoff = materials[mid].alpha_cutoff;
    float texel_a = 1.0;
    float a_lod = 0.0;
    if ((mflags & 1u) != 0u)
    {
        const uint tex = materials[mid].base_color_handle.x;
        const float lb = BASE_LOD_BIAS(tex, v_uv, v_flags);
        texel_a = texture(uTextures[nonuniformEXT(tex)], v_uv, lb).a;
        if (cutoff >= 0.0)
            a_lod = textureQueryLod(uTextures[nonuniformEXT(tex)], v_uv).y + lb;
    }
    const float base_a = face_a * texel_a;
    // Exact transparent-texel parity with decodeSurface: discard invisible texels early,
    // while keeping glowing and glare-capable fragments even when base_a < MB_MIN_A so they
    // still increment count (od = 0, near = 2.0) for active-tile detection.
    if (!hl_alpha && (v_flags & 2u) != 0u && base_a < (1.0 / 255.0))
    {
        const bool glareEnv = (mflags & 16u) != 0u && materials[mid].emissive_factor.a > 0.0;
        const bool glareAvatarMask = (v_flags & (1u | 512u)) != 0u && (mflags & 1u) != 0u && !glareEnv;
        const bool glareCapable = (mflags & 64u) == 0u && !glareAvatarMask
            && (materials[mid].spec_color_gloss.a > 0.0 || glareEnv)
            && face_a >= (1.0 / 255.0);
        const bool glowing = ((mflags >> 8u) & 0xFFu) != 0u;
        bool glowHidden = false;
        if (glowing && (ssr.blend_policy.z & 0x40000000u) != 0u)
        {
            if ((mflags & 64u) != 0u) glowHidden = true;
            else if ((mflags & 128u) == 0u)
                glowHidden = factor_a * texel_a < (1.0 / 255.0);
        }
        if ((!glowing || glowHidden) && !glareCapable) discard;
    }

    // Single combined rezfx check (rezfxBack + rezfxDiscard + rezfxFadeOpacity; main-view alpha lists only).
    float fade = 1.0;
    if (rzSlot != 0u && v_rez_box.w >= 0.5)
    {
        if (!rezfxSlotOk(rzSlot))
        {
            if (backNeedRez) discard;
        }
        else
        {
            const uint sIdx = rzSlot - 1u;
            const uint fx = rezfx_slots[sIdx].effect;
            const float p = rezfx_slots[sIdx].progress;
            if (fx == REZFX_FADE_IN) fade = clamp(p, 0.0, 1.0);
            else if (fx == REZFX_FADE_OUT) fade = 1.0 - clamp(p, 0.0, 1.0);
            if ((v_flags & REZFX_DYING) == 0u)
            {
                if ((v_flags & REZFX_HIDE_POOL) != 0u && rezfxHidden(v_flags, false)) discard;
            }
            else if (fx == REZFX_DISINTEGRATE || fx == REZFX_SHATTER)
            {
                precise float tc = rzPieceTime(fx, v_flags, rezfx_slots[sIdx].aux0);
                if (backNeedRez && !(p >= tc)) discard;
                const bool span = abs(v_rez.w - v_rez_box.x) > 1e-4 || abs(tc - v_rez_box.x) > 1e-4;
                if (span ? p >= min(min(tc, v_rez_box.x), v_rez.w) : p >= 0.995) discard;
            }
            else
            {
                if (backNeedRez) discard;
                if (fx == REZFX_EMBER)
                {
                    precise float n = rzBurnNoise(v_rez.xyz);
                    precise float cut = mix(-0.08, 1.02, p);
                    if (n < cut) discard;
                }
                else if (fx == REZFX_TRON_OUT)
                {
                    precise float cs = rzToutCell(v_rez_box.y);
                    precise vec3 cell = floor(v_rez.xyz / cs);
                    if (v_rez.w > rzToutGone(p, cell)) discard;
                }
                else if (fx == REZFX_ASH)
                {
                    precise float v = rzAshValue(v_rez.xyz, v_rez.w);
                    if (v < rzAshCut(p)) discard;
                }
                else if (fx == REZFX_GLITCH)
                {
                    if (p > 0.6)
                    {
                        precise float k = (p - 0.6) / 0.4;
                        const float st = rzGlitchStep(rezfx_slots[sIdx].time);
                        if (rzHash13(vec3(st, 11.0, 13.0)) < k) discard;
                        precise vec3 blk = floor(v_rez.xyz / rzGlitchSlab(v_rez_box.y));
                        if (rzHash13(vec3(blk.xy + st, blk.z)) < k * k + 0.1 * k) discard;
                    }
                }
                else if (fx == REZFX_IMPLODE)
                {
                    if (p >= 0.99) discard;
                }
            }
        }
    }

    if (!hl_alpha && cutoff >= 0.0 && maskTestAlpha(base_a, a_lod, cutoff) < cutoff)
        discard;
    // Near-opaque blend texels already lit by the deferred G-buffer (mirrors blendDepthKeeps at kBlendSkipAlpha).
    if ((v_flags & 2u) != 0u && (g_draw_push.pad0 & BLEND_GBUF_PUSH) != 0u && !hl_alpha
        && (v_flags & (65536u | REZFX_DYING)) == 0u && !backNeedRez
        && base_a * fade >= kBlendSkipAlpha
        && (cutoff < 0.0 || alphaKeeps(base_a, cutoff, 0.0, 0.0)))
        discard;

    const float a = clamp(base_a * fade, 0.0, 1.0);
    const bool hasOd = a >= MB_MIN_A;
#ifdef CLEAN_MB_AVBOIT
    // Glow/glare-only fragments write 1.5 (< 1.75) to outAvNear so P_TILE_SCAN activates their tile
    // without adding extinction; empty texels remain at the 2.0 clear value.
    const float z = hasOd ? mbWarpWith(dot(v_world_pos - linfo.cam_pos.xyz, linfo.cam_fwd.xyz), mb.warp) : 1.5;
    vec4 s03 = vec4(0.0), s47 = vec4(0.0), s8b = vec4(0.0), scf = vec4(0.0);
    if (hasOd)
    {
        const float od = mbOpticalDepth(a);
        const vec2 bnd = texelFetch(uAvBounds, ivec2(gl_FragCoord.xy), 0).rg;
        const float u = clamp((z - bnd.x) / max(bnd.y - bnd.x, 1e-4), 0.0, 1.0);
        const float f = u * 15.0;
        const int i0 = min(int(floor(f)), 14);
        const float w1 = f - float(i0);
        const float o0 = od * (1.0 - w1);
        const float o1 = od * w1;
        const ivec4 k0 = ivec4(0, 1, 2, 3);
        const ivec4 k1 = ivec4(4, 5, 6, 7);
        const ivec4 k2 = ivec4(8, 9, 10, 11);
        const ivec4 k3 = ivec4(12, 13, 14, 15);
        s03 = vec4(equal(k0, ivec4(i0))) * o0 + vec4(equal(k0, ivec4(i0 + 1))) * o1;
        s47 = vec4(equal(k1, ivec4(i0))) * o0 + vec4(equal(k1, ivec4(i0 + 1))) * o1;
        s8b = vec4(equal(k2, ivec4(i0))) * o0 + vec4(equal(k2, ivec4(i0 + 1))) * o1;
        scf = vec4(equal(k3, ivec4(i0))) * o0 + vec4(equal(k3, ivec4(i0 + 1))) * o1;
    }
    outColor  = s03;
    outGlow   = s47;
    outReact  = s8b;
    outAvExtD = scf;
    outAvNear = z;
#else
    // Glow/glare-only pixels (a < MB_MIN_A) still increment count (od = 0, near = 2.0) so active-tile
    // detection never drops glow/glare-only transparent surfaces.
    const float z = hasOd ? mbWarpWith(dot(v_world_pos - linfo.cam_pos.xyz, linfo.cam_fwd.xyz), mb.warp) : 2.0;
    const float od = hasOd ? mbOpticalDepth(a) : 0.0;
    const float z2 = z * z;
    outColor = hasOd ? (od * vec4(z, z2, z2 * z, z2 * z2)) : vec4(0.0);
    outGlow = mbActiveMode() == 2u
        ? (hasOd ? vec4(od, od * z2 * z2 * z, od * z2 * z2 * z2, 1.0) : vec4(0.0, 0.0, 0.0, 1.0))
        : vec4(od, 1.0, 0.0, 0.0);
    outReact = vec4(z);
#endif
}
#endif
#if defined(CLEAN_MB_SHADE) && !defined(CLEAN_BLEND_SPLIT)
float g_mb_T = 1.0;      // the fragment's reconstructed transmittance in front of it
float g_mb_tier = 1.0;   // 1 full lighting, 0 cheap, between: the cross-fade
float g_mb_k = 1.0;      // this tier pass's share of the fragment (full: tier, cheap: 1 - tier)
#endif

float g_rezGlow = 0.0;   // <GMDX> the rez effect's glow factor (shade -> main)

#ifdef CLEAN_BS_FRONT
// 1x1 opaque-depth tolerance test for split transparency stages B1 / B2 (P_PICK / P_FRONT never use coarse
// shading or AlphaK cover lists, and P_PICK must have zero shader side effects / no gl_SampleMask so hardware
// Early-Z / Hi-Z rejects back layers in front-to-back order). The 1x1 form of blendDepthTolerance() against the MAIN
// depth for every face, avatar faces included (rt-front-split): stage B runs in the BASE wait (LLCleanRendererVK
// recordBsFront), before the avatar alpha depth (g_av_alpha_depth) and the alpha-depth pre-pass exist this frame. The
// pick is the same: a texel those passes would have written (an avatar's dense layer, alpha >=
// RenderVKAvatarAlphaDepthThreshold, 0.5; a world blend texel >= 0.99) covers >= the front threshold itself, so GREATER
// keeps it over every layer it hides. Stage D still tests the avatar depth: a layer the pick took behind such a texel (a
// reflective-only front mode, a threshold under the front alpha) is never drawn, its stage-C colour unused.
bool bsDepthKeep()
{
    if (mirrorPass()) return true;
    const float iwF = gl_FragCoord.w;
    const float zF  = gl_FragCoord.z;
    const ivec2 res = textureSize(uBlendSceneDepth, 0).xy;
    const ivec3 zt  = ivec3(clamp(ivec2(gl_FragCoord.xy), ivec2(0), res - 1), int(CLEAN_VIEW));
    const float zO  = texelFetch(uBlendSceneDepth, zt, 0).r;
    if (!(zO > 0.0) || !(zO > zF)) return true;   // sky or in front of / level with opaque surface
    const float kz = pc.u_inv_view_proj[2][3];
    const bool ortho = abs(kz) < 1e-12;
    if (!ortho && !(iwF > 0.0)) return true;
    const float iwO = ortho ? 0.0 : (iwF + kz * (zO - zF));
    if (!ortho && !(iwO > iwF)) return true;
    const vec3  toEye = mainReceiverEye(v_world_pos, pc.u_cam_time.xyz) - v_world_pos;
    const float distF = length(toEye);
    const float nl = length(v_world_normal);
    const float ndv = (nl > 1e-6 && distF > 1e-6) ? abs(dot(v_world_normal / nl, toEye / distF)) : 1.0;
    const float graze = min(1.0 / max(ndv, 1e-4), max(ssr.blend_tol.z, 1.0));
    const float noise = 2e-5 * distF;
    const bool exact = (v_flags & (1u | 512u)) != 0u;
    const float tol = exact ? noise : max((ssr.blend_tol.x + (ortho ? 0.0 : ssr.blend_tol.y * distF)) * graze, noise);
    if (ortho)
        return (zO - zF) * length(vec3(pc.u_inv_view_proj[2].xyz)) <= tol;
    return distF * iwF * (1.0 / iwF - 1.0 / iwO) <= tol;
}
// ---- SPLIT TRANSPARENCY, STAGE B: THE FRONT LAYER (clean_bs_common.glsl; LLCleanBlendSplitVK) ----
// The static alpha lists of both water sides into the front surface, the hardware depth test keeping the NEAREST
// QUALIFYING layer (reversed-Z GREATER, depth written). The fragments are exactly the sorted pass's (the same VS,
// bsDepthKeep in main, decodeSurface's discards, the near-opaque skip). A layer qualifies when it covers
// enough (alpha x the rez fade >= bs.knobs.x) or, not glowing, it REFLECTS (PBR roughness < 0.5 or metallic > 0.5;
// legacy env or a visible specular colour; fullbright shiny) and covers >= bs.knobs.y -- so a faint wisp in front of
// a window does not take the window's slot, the window's glass does. Writes the decoded surface (F0-F3) and its
// identity (bsKey: the draw, primitive, face and water side stage D compares).
//
// TWO PASSES (the 2026-11-22 GTX 1080 A/B: one pass that wrote F0-F4 for every qualifying layer cost 36-38 ms at Moochie,
// ~31 blended fragments per pixel, the lists drawn back to front so nearly every layer passed GREATER and decoded +
// wrote 32 B): -DCLEAN_BS_PICK finds the nearest qualifying layer's DEPTH alone in front-to-back order (bsPickMain:
// bsFrontRule + lightweight material-table reflective test without decodeSurface / weatherSurface / rezfxSurface;
// depth written, no colour, zero side effects so Hi-Z / Early-Z rejects layers behind the nearest qualifying layer),
// then B2 (-DCLEAN_BS_FRONT) draws the lists again EQUAL against it with early_fragment_tests: one decode + one MRT
// write per pixel.
uint bsFrontRule(out float cover, out float texelA)
{
    cover = 0.0;
    texelA = 1.0;
    const uint OUT = 0u, YES = 1u, BAND = 2u;
    if ((v_flags & 2048u) != 0u) return OUT;
    if ((v_flags & 65536u) != 0u && ssr.ao_params2.z <= 0.5) return OUT;
    if (!gl_FrontFacing && (v_flags & (256u | 8u)) == 0u && !rezfxBack(v_flags)) return OUT;
    const uint mid = v_material_id;
    const uint mflags = materials[mid].flags;
    float a0 = materials[mid].base_color_factor.a * v_tint.a;
    if ((mflags & 1u) != 0u && V_NOT_TERRAIN)
    {
        const uint tex = materials[mid].base_color_handle.x;
        texelA = texture(uTextures[nonuniformEXT(tex)], v_uv, BASE_LOD_BIAS(tex, v_uv, v_flags)).a;
        g_base_texel_a = texelA;
        a0 *= texelA;
    }
    const float cutoff = materials[mid].alpha_cutoff;
    // a blend face's own cutoff (decodeSurface's mask test keeps a superset of this: its coverage scale only raises the
    // tested alpha) -- so the pick never keeps a texel the surface pass then discards
    if (cutoff >= 0.0 && a0 < cutoff) return OUT;
    // Near avatar alpha draws surviving SORT_REFL_ONLY / OCCL2_REFL_ONLY (own avatar or <= 6 m)
    // take full Stage B/C lighting instead of per-texel bsPickReflects splitting across hair cards,
    // while bsFrontReflects still gates BSK_REFLECT so matte hair casts zero RT reflection rays.
    const bool avFront = (g_draw_push.pad0 & BS_RIG_PUSH) != 0u
                      || (v_flags & (512u | 8192u)) != 0u
                      || ((v_flags & 1u) != 0u && (v_flags & 524288u) == 0u);
    const bool reflOnly = (bs.flags.y & BSF_REFL_ONLY) != 0u && !avFront;
    const float minTh = reflOnly ? bs.knobs.y : min(bs.knobs.x, bs.knobs.y);
    // FAINT LAYERS (the willow's thousands of wisps): rezfxFadeOpacity <= 1.0 can only lower cover, so reject early.
    if (!(a0 >= minTh)) return OUT;
    const float fade = rezfxFadeOpacity(v_flags);
    cover = clamp(a0 * fade, 0.0, 1.0);
    if (cover < minTh) return OUT;
    if ((g_draw_push.pad0 & BLEND_GBUF_PUSH) != 0u && a0 * fade >= kBlendSkipAlpha
        && blendDepthKeeps(a0, cutoff, v_flags, kBlendSkipAlpha))
        return OUT;   // (lit by the deferred pass at its own depth; pass 2 skips it too)
    if (!reflOnly && cover >= bs.knobs.x) return YES;
    return BAND;
}
// The reflective test of the band: PBR roughness < 0.5 or metallic > 0.5; legacy env or a visible specular colour;
// fullbright shiny -- and not glowing.
bool bsFrontReflects(Material m, SurfaceLit s)
{
    if (materialGlow(m) > 0.0) return false;
    if (s.model == SURF_PBR) return s.rough < 0.5 || s.metal > 0.5;
    if (s.model == SURF_LEGACY) return s.env > 0.0 || (s.gloss > 0.0 && dot(s.spec, vec3(0.2126, 0.7152, 0.0722)) > 0.02);
    return s.env > 0.0;
}
#ifdef CLEAN_BS_PICK
// Lightweight reflective-band test for stage B1 (the pick): direct material-table flags / scalars plus (only when an
// ORM or specular map can flip the decision) a single map tap, avoiding decodeSurface (normal maps, bump presets, TBN,
// AO), weatherSurface (~60k SPIR-V words) and rezfxSurface (~23k words). Reads materials[v_material_id] fields directly
// and reuses bsFrontRule's base texel alpha (no duplicate base-color texture fetch / textureQueryLod).
bool bsPickReflects(float texelA)
{
    if ((v_flags & 8u) != 0u) return false;
    const uint mid = v_material_id;
    const uint mflags = materials[mid].flags;
    const uint glowByte = (mflags >> 8u) & 0xFFu;
    if (glowByte != 0u)
    {
        if ((mflags & 64u) != 0u)
        {
            vec3 e = materials[mid].emissive_factor.rgb;
            if (max(max(e.r, e.g), e.b) > 0.0)
            {
                if ((mflags & 8u) != 0u)
                    e *= texture(uTextures[nonuniformEXT(materials[mid].emissive_handle.x)], mapUV(MAP_EMISSIVE), taaLodBias(v_flags)).rgb;
                if (max(max(e.r, e.g), e.b) > 0.0) return false;
            }
        }
        else if ((mflags & 128u) != 0u && (mflags & 1u) != 0u)
        {
            if (materials[mid].base_color_factor.a * texelA > 0.0) return false;
        }
        else return false;
    }
    if ((v_flags & 4096u) != 0u)
        return (mflags & 16u) != 0u && (v_flags & 6u) == 0u && materials[mid].emissive_factor.a > 0.0;
    if ((mflags & 64u) != 0u)
    {
        float rough = materials[mid].roughness_factor;
        float metal = materials[mid].metallic_factor;
        if (rough < 0.5) return true;   // ORM G <= 1 can only keep rough < 0.5 (no tap needed)
        if ((mflags & 4u) != 0u && !litDbg(LDBG_NO_MAPS))
        {
            const vec2 gb = texture(uTextures[nonuniformEXT(materials[mid].mr_handle.x)], mapUV(MAP_MR), dataLodBias(v_flags)).gb;
            rough *= gb.x;
            metal *= gb.y;
        }
        return rough < 0.5 || metal > 0.5;
    }
    float env = ((mflags & 16u) != 0u && !litDbg(LDBG_NO_LEGACY_ENV)) ? materials[mid].emissive_factor.a : 0.0;
    const vec4 scg = materials[mid].spec_color_gloss;
    float gloss = scg.a;
    vec3 spec = scg.rgb;
    const bool specCould = gloss > 0.0 && dot(atmosSrgbToLinear(spec), vec3(0.2126, 0.7152, 0.0722)) > 0.02;
    if (!(env > 0.0) && !specCould) return false;
    if ((mflags & 4u) != 0u && !litDbg(LDBG_NO_MAPS))
    {
        const vec4 st = texture(uTextures[nonuniformEXT(materials[mid].mr_handle.x)], mapUV(MAP_MR), dataLodBias(v_flags));
        env *= st.a;
        spec *= st.rgb;
    }
    if (env > 0.0) return true;
    if (!(gloss > 0.0 && dot(atmosSrgbToLinear(spec), vec3(0.2126, 0.7152, 0.0722)) > 0.02)) return false;
    // Match decodeSurface's legacy normal-map alpha gloss mask (s.gloss = m.spec_color_gloss.a * nt.a) so matte
    // gloss-masked texels (nt.a == 0) are never accepted by B1 only to be discarded by B2 after full decode.
    if ((mflags & 2u) != 0u && legacyBumpCode(mflags) == 0u && !litDbg(LDBG_NO_MAPS))
        gloss *= texture(uTextures[nonuniformEXT(materials[mid].normal_handle.x)], mapUV(MAP_NORMAL), dataLodBias(v_flags)).a;
    return gloss > 0.0;
}
void bsPickMain()
{
    float cover, texelA;
    const uint rule = bsFrontRule(cover, texelA);
    if (rule == 0u) discard;
    if (rule == 1u) return;   // (depth written)
    if (!bsPickReflects(texelA)) discard;
}
#else
layout(early_fragment_tests) in;   // (EQUAL against the pick, depth write off: only the picked layer launches)
void bsFrontMain(Material m)
{
    float cover, texelA;
    const uint rule = bsFrontRule(cover, texelA);
    if (rule == 0u) discard;
    SurfaceLit s;
    float alpha;
    vec4 hud;
    if (!decodeSurface(m, s, alpha, hud)) discard;   // (HUD faces never take this pipeline)
    // Decide reflectivity on the dry decoded surface (matching bsPickReflects in B1) before weather / rezfx paint.
    // (rt-front-split: the result rides in the identity, BSK_REFLECT -- RT FRONT reflects only such a layer)
    const bool reflects = bsFrontReflects(m, s);
    if (rule != 1u && !reflects) discard;
    s.skin = (m.flags & (1u << 23)) != 0u;
    weatherSurface(s, v_world_pos);   // (#783)
    s.cel = celSurface(s);
    rezfxSurface(v_flags, v_world_pos, s);   // <GMDX> rez effect paint
    surfaceSpecAA(s);   // (after weatherSurface and the reflect test: wet / puddle lobes widened, B1 saw dry)
    // F0-F3 IN THE G-BUFFER'S ENCODING (clean_gbuffer.glsl gbufferPack: the same formats): stage C is the deferred uber
    // kernel itself (clean_deferred_light.comp DEFER_FLAG_XLU), which decodes them as it decodes the opaque G-buffer.
    // The glow slot (G2.z) carries the legacy glare coverage instead (stage D draws the layer's glow itself; the kernel
    // reads it back as s.glareA). Never a debug overlay or the no-fade bit here.
    vec4 g0, g1, g2, g3;
    gbufferPack(s, s.model == SURF_LEGACY ? s.glareA : 0.0, false, GB_OV_NONE, vec3(0.0), g0, g1, g2, g3);
    outColor = g0;
    outGlow  = g1;
    outReact = g2;
    outBsF3  = g3;
    const uvec2 k = bsKey(v_akdraw, uint(gl_PrimitiveID), gl_FrontFacing, g_draw_push.pad0);
    outBsKey = uvec4(k.x | (reflects ? BSK_REFLECT : 0u), k.y, 0u, 0u);
}
#endif   // CLEAN_BS_PICK
#endif

#ifdef CLEAN_BLEND_SPLIT
// ---- SPLIT TRANSPARENCY, STAGE D: EVERY BLEND LAYER (clean_bs_common.glsl) ----
// The front layer (its identity matches stage B's at this pixel) takes stage C's lit colour -- the tail already
// applied (g_bs_front: main skips it). Every other layer: ONE trilinear read of the volume at its position --
// irradiance at its normal from the SH (ambient + local lights), the sun / moon from its cell's sunlit x visibility
// with the surface's own N.L and specular lobe, the environment as the SH radiance along R (a blurry L1 stand-in for
// the probes / SSR / RT reflections: deep layers have no sharp reflections), emissive; then the cell's tail (main).
// No ray query, light loop, probe walk, GI read or froxel walk here.
#ifdef CLEAN_MB_SHADE
bool bsMbRiggedCutoffKeep()
{
    if (mb.flags.y != 0u && (mb.flags.x & MBD_NOCUT) == 0u && mb.sizes.z != 0u)
    {
        const ivec2 px = ivec2(gl_FragCoord.xy);
        const ivec2 ms = ivec2(mb.sizes.x & 0xFFFFu, mb.sizes.x >> 16u);
        if (mb.sizes.z >= 2u)
        {
            const vec2 uv = (vec2(px) + 0.5) * 0.5 / vec2(ms);
            g_mb_hc = textureGather(uMbHalfCut, uv, 0);
        }
        else
        {
            const vec2 u = (vec2(px) + 0.5) * 0.5 - 0.5;
            const ivec2 b = ivec2(floor(u));
            g_mb_hc = vec4(
                texelFetch(uMbHalfCut, clamp(b, ivec2(0), ms - 1), 0).r,
                texelFetch(uMbHalfCut, clamp(b + ivec2(1, 0), ivec2(0), ms - 1), 0).r,
                texelFetch(uMbHalfCut, clamp(b + ivec2(0, 1), ivec2(0), ms - 1), 0).r,
                texelFetch(uMbHalfCut, clamp(b + ivec2(1, 1), ivec2(0), ms - 1), 0).r);
        }
        g_mb_hc_ok = true;
        const float zc = max(max(g_mb_hc.x, g_mb_hc.y), max(g_mb_hc.z, g_mb_hc.w));
        if (zc <= 1.0)
        {
            g_mb_vz = dot(v_world_pos - linfo.cam_pos.xyz, linfo.cam_fwd.xyz);
            g_mb_z = mbWarpWith(g_mb_vz, mb.warp);
            g_mb_vz_ok = true;
            if (g_mb_z > zc + 0.01) return false;
        }
    }
    return true;
}
void bsMbPrepareT()
{
    // Sample the 12-knot 1D transmittance LUT packed per active multi-layer pixel in P_CUTOFF (uMbNearFn):
    // single texelFetch + linear interpolation replaces per-fragment MomA/MomB reads and Hankel solves.
    const ivec2 px = ivec2(gl_FragCoord.xy);
    const uvec4 lut = texelFetch(uMbNearFn, px, 0);
    if (lut.x == 0u)
    {
        g_mb_T = 1.0;
    }
    else
    {
        if (!g_mb_vz_ok)
        {
            g_mb_vz = dot(v_world_pos - linfo.cam_pos.xyz, linfo.cam_fwd.xyz);
            g_mb_z = mbWarpWith(g_mb_vz, mb.warp);
            g_mb_vz_ok = true;
        }
        g_mb_T = mbSampleTransLut(lut, g_mb_z);
    }
    g_mb_tier = 1.0;
    g_mb_k = 1.0;
    g_mb_tier_dbg = (mb.flags.x & MBD_TIER) != 0u;
}
#endif
vec4 bsVolumeLight(SurfaceLit s, vec3 P, float alpha)
{
    if (s.model == SURF_FULLBRIGHT) return vec4(s.albedo * atmosHdrScale(), alpha);
    float vz;
#ifdef CLEAN_MB_SHADE
    vec3 tc;
    if (g_mb_vz_ok)
    {
        vz = g_mb_vz;
        const vec2 rs = vec2(float(bs.flags.w & 0xFFFFu), float(bs.flags.w >> 16u));
        const vec2 uv = gl_FragCoord.xy / max(rs, vec2(1.0));
        const float w = log(max(vz, bs.cam.w) / bs.cam.w) / max(bs.fwd.w, 1e-4);
        tc = vec3(clamp(uv, vec2(0.0), vec2(1.0)), clamp(w, 0.0, 1.0));
    }
    else tc = bsGridCoord(P, vz);
#else
    const vec3 tc = bsGridCoord(P, vz);
#endif
    g_bs_tc = tc;
    g_bs_tc_ok = true;
    vec4 cr, cg, cb;
    vec3 sun;
    bsVolumeRead(tc, cr, cg, cb, sun);   // (premultiplied cells: the confidence-weighted mean)
    sun = max(sun, vec3(0.0));
    const vec3 V = mainViewDirection(P, pc.u_cam_time.xyz);
    const vec3 N = s.N;
    const vec3 L = atmosLightDir();
    const float fng2 = dot(g_shadow_ng, g_shadow_ng);
    vec3 Nf = fng2 > 1e-30 ? g_shadow_ng * inversesqrt(fng2) : s.Ng;
    if (dot(Nf, V) < 0.0) Nf = -Nf;
    const vec3 irr = bsShIrradianceG(cr, cg, cb, N, Nf);
    const float sunTerm = sunTerminatorG(N, s.Ng, L);
    const float nl = clamp(dot(N, L), 0.0, 1.0) * sunTerm;
    g_bs_dbg_vol = irr + nl * sun;
    const vec3 R = reflect(-V, N);
    // Roughness-blended dominant reflection direction bounded per channel by hemisphere irradiance:
    // stops backlit local lights (irr == 0) from leaking grazing Fresnel rim glow without nonlinear SH steps.
    const float rRough = (s.model == SURF_PBR) ? s.rough : (s.env > 0.0 ? 0.0 : clamp(1.0 - s.gloss, 0.0, 1.0));
    const vec3 rdRaw = mix(R, N, rRough * rRough);
    const vec3 Rd = dot(rdRaw, rdRaw) > 1e-8 ? normalize(rdRaw) : N;
    const vec3 env = min(BS_A0 * bsShRadiance(cr, cg, cb, Rd), irr * mix(2.0, 1.0, rRough));
    float ambocc = 1.0;
#ifdef CLEAN_MB_SHADE
    if (!g_mb_low_weight) ambocc = aoSampleNear(P, s.Ng);
#else
    ambocc = aoSampleNear(P, s.Ng);
#endif
    const vec3 irrAo = adjustIrradiance(irr, ambocc);
    vec3 color;
    if (s.model == SURF_PBR)
    {
        const vec3 diffuseColor = s.albedo * (1.0 - 0.04) * (1.0 - s.metal);
        const vec3 specularColor = mix(vec3(0.04), s.albedo, s.metal);
        const float NdotV = clamp(abs(dot(N, V)), 0.001, 1.0);
        float nlp; vec3 df, sp;
        llPunctual(diffuseColor, specularColor, s.rough, N, V, L, nlp, df, sp);
        color = irrAo * diffuseColor * s.ao
              + clamp(nlp * (df + sp), vec3(0.0), vec3(10.0)) * (sun * (3.0 * sunTerm))
              + env * EnvBRDFApprox(specularColor, s.rough, NdotV) * s.ao * specularOcclusion(NdotV, ambocc, s.rough)
              + s.emissive;
        return vec4(color, alpha);
    }
    // legacy (lightSurface's legacy branch with the volume's terms)
    color = (irrAo + nl * sun) * s.albedo;
    float glare = 0.0;
    if (s.gloss > 0.0)
    {
        float slit;
        const float ss = legacySpecular(N, V, L, s.gloss, slit);
        color += (slit * ss * sunTerm) * sun * s.spec;
        float fresnel = clamp(1.0 + dot(-V, N), 0.3, 1.0);
        fresnel *= fresnel * legacyGlossWeight(s);
        color += env * 0.5 * s.spec * fresnel * max(vec3(1.0) - color, vec3(0.0)) * 0.5;
    }
    if (s.env > 0.0)
    {
        float fresnel = 1.0 + dot(-V, N);
        fresnel *= fresnel;
        fresnel = min(fresnel + s.env, 1.0);
        color = mix(color, env * (s.env * fresnel) * 0.5, s.env);
        glare += clamp(max(max(env.r, env.g), env.b), 0.0, 1.0) * s.env;
    }
    color += s.emissive;
    if (s.glareA > 0.0) alpha = max(alpha, min(glare, 1.0) * s.glareA);
    return vec4(color, alpha);
}
vec4 bsShade(Material m, SurfaceLit s, float alpha)
{
    // (no weatherSurface and no rez effect paint here: the wet / snow surface is ~60k SPIR-V words, the paint ~23k
    //  -- the deep layers stay dry and unpainted (the rez fade and the de-rez cut still apply); the front layer's
    //  surface took both in stage B)
    if (g_bs_front)
    {
#ifdef CLEAN_MB_SHADE
        // Front-layer short-circuit returned from decodeSurface before bsMbPrepareT().
        bsMbPrepareT();
#endif
        // (stage C, the deferred uber kernel: rgb the lit colour without the tail -- main applies the volume's, as for
        //  every other layer -- a the legacy glare coverage, which lifts the layer's own alpha as lightSurface would)
        const vec4 c = texelFetch(uBsLit, ivec2(gl_FragCoord.xy), 0);
        return vec4(c.rgb, max(alpha, c.a));
    }
#ifdef CLEAN_MB_SHADE
    if (!g_mb_low_weight) surfaceSpecAA(s);   // (the deep layers' sun lobe)
#else
    surfaceSpecAA(s);   // (the deep layers' sun lobe)
#endif
    return bsVolumeLight(s, v_world_pos, alpha);
}
// The cell's tail (clean_bs_common.glsl cells 4 / 5).
vec3 bsTailApply(vec3 c, vec3 P)
{
    vec3 tc;
    if (g_bs_tc_ok) tc = g_bs_tc;
    else { float vz; tc = bsGridCoord(P, vz); }
    return c * textureLod(uBsPostS, tc, 0.0).rgb + textureLod(uBsPostO, tc, 0.0).rgb;
}
#endif

vec4 shade(Material m)
{
    SurfaceLit s;
    float alpha;
    vec4 hud;
    if (!decodeSurface(m, s, alpha, hud)) return hud;
#ifdef CLEAN_BLEND_TOL
    // NO-HIT BLEND LAYER (clean_draw_common.glsl g_blend_cheap): a glowing or faint alpha-blend layer of pass 2
    // skips the per-layer ray-traced hit lighting (the forward lighting as before it, in full).
    g_blend_cheap = (v_flags & 2u) != 0u && (materialGlow(m) > 0.0 || alpha < BLEND_CHEAP_ALPHA);
    // BLENDED LAYERS' LIGHT CAP (RenderVKBlendMaxLights; clean_draw_common.glsl g_light_cap): at most 8 for a
    // glowing / faint layer.
    if ((v_flags & 2u) != 0u)
    {
        const uint userCap = (ssr.blend_policy.z >> 16u) & 0xFFu;
        g_light_cap = userCap == 0u ? 0xFFFFFFFFu : userCap;
        if (g_blend_cheap) g_light_cap = min(g_light_cap, BLEND_CHEAP_LIGHTS);
    }
#endif
#ifdef CLEAN_BASIC
    // #1411 placeholder tier: albedo / alpha / emissive decoded as always, basic lighting only.
    g_glow_black_k = glowBlackMask(m, s);
#ifdef CLEAN_BLEND_SPLIT
    return bsShade(m, s, alpha);   // (split transparency: the volume / the front layer's stage-C colour)
#else
    return basicLight(s, v_world_pos, alpha);
#endif
#else
    {   // (the surface paint)
        s.skin = (m.flags & (1u << 23)) != 0u;
        weatherSurface(s, v_world_pos);   // (#783)
        surfaceSpecAA(s);                 // (alpha layers, MBOIT, the planar mirror: as the G-buffer write)
        s.cel = celSurface(s);
#ifdef GMDX_REZFX_SURFACE
        g_rezGlow = rezfxSurface(v_flags, v_world_pos, s);   // <GMDX> rez effect paint
#endif
    }
    g_glow_black_k = glowBlackMask(m, s);
#ifdef CLEAN_MB_SHADE
    // MBOIT VISIBLE-WEIGHT TIERS (clean_mboit.glsl): T in front of this fragment from the moments at its own
    // depth, its visible weight w = alpha x T (glow plays no part). w >= full: the full tier (the sorted path's
    // lighting with RenderVKBlendFrontLight's shared visibility overridden: the layer's own visibility -- front
    // records or its own rays in a ray-query frame); w <= full / 2: the cheap tier (shared pixel visibility: the
    // front-light records / RT mask / split-lighting visibility, no per-layer ray, at most 8 lights); between,
    // both, cross-faded linearly. The tiers are TWO MODULES drawn as two passes over the same list
    // (-DCLEAN_MB_TIER_FULL / -DCLEAN_MB_TIER_CHEAP): each adds its share k of the fragment (full: tier, cheap:
    // 1 - tier) to the additive sums and (1 - a)^k to the revealage, and leaves where k = 0. One lighting body
    // per module: the optimiser sees the ordinary lit FS (a loop over both tiers took spirv-opt past its id
    // bound in the ray-query twin).
    {
        const ivec2 px = ivec2(gl_FragCoord.xy);
        const uvec4 lut = texelFetch(uMbNearFn, px, 0);
        if (lut.x == 0u)
            g_mb_T = 1.0;
        else
        {
            const float z = mbWarpWith(dot(v_world_pos - linfo.cam_pos.xyz, linfo.cam_fwd.xyz), mb.warp);
            g_mb_T = mbSampleTransLut(lut, z);
        }
    }
    const float mbW = clamp(alpha * rezfxFadeOpacity(v_flags), 0.0, 1.0) * g_mb_T;
    const float band = mb.knobs.w;
    g_mb_tier = band > 1e-4 ? clamp((mbW - (mb.knobs.z - band)) / band, 0.0, 1.0) : (mbW >= mb.knobs.z ? 1.0 : 0.0);
#ifdef CLEAN_MB_TIER_CHEAP
    g_mb_k = 1.0 - g_mb_tier;
    g_blend_cheap = true;
    g_light_cap = min(g_light_cap, BLEND_CHEAP_LIGHTS);
#else
    g_mb_k = mb.flags.w != 0u ? 1.0 : g_mb_tier;   // (one shade pass: no tiers -- this module takes every layer)
#endif
    if (!(g_mb_k > 0.0)) discard;   // (the other tier pass shades it)
#endif
    return lightSurface(s, v_world_pos, alpha);
#endif
}


void main()
{
#if defined(CLEAN_MB_MOMENTS) || defined(CLEAN_MB_SHADE)
    // Register-only early discards before fetching uBlendSceneDepth in mbDepthKeep().
    if ((v_flags & (2048u | 8u)) != 0u) discard;
    if ((v_flags & 65536u) != 0u && !(ssr.ao_params2.z > 0.5)) discard;
    if (!gl_FrontFacing && (v_flags & 256u) == 0u
        && ((v_flags & (REZFX_DYING | 1u)) != REZFX_DYING || rezfxSlotOf(v_flags) == 0u || v_rez_box.w < 0.5))
        discard;
    // MBOIT: static passes enforce #731 tolerance in mbDepthKeep(); rigged / worn-rigid shade over
    // mAvDepth (MB_EXACT_DEPTH_PUSH) enforces exact depth in hardware early-Z and uses conservative
    // near-plane-guarded uMbHalfCut rejection before decodeSurface().
    if ((g_draw_push.pad0 & MB_EXACT_DEPTH_PUSH) == 0u)
    {
        if (!mbDepthKeep()) discard;
    }
#if defined(CLEAN_MB_SHADE) && defined(CLEAN_BLEND_SPLIT)
    else if (!bsMbRiggedCutoffKeep()) discard;
#endif
    const bool blendSaved = false;
#ifdef CLEAN_MB_MOMENTS
    mbMomentsMain();
    return;
#endif
#elif defined(CLEAN_BS_FRONT)
    // Split transparency stages B1 / B2 (1x1 rate, no AlphaK): exact 1x1 opaque-depth tolerance without
    // gl_SampleMask or AlphaK atomics so stage B1 (pick) keeps hardware Early-Z / Hi-Z rejection.
    // Stage B2 already passed early_fragment_tests EQUAL against B1's mFrontDepth, so bsDepthKeep is B1-only.
    const bool blendSaved = false;
#ifdef CLEAN_BS_PICK
    if (!bsDepthKeep()) discard;
    bsPickMain();    // (split transparency stage B1: the nearest qualifying layer's depth)
#else
    bsFrontMain(materials[v_material_id]);   // (split transparency stage B2: the front surface, no lighting)
#endif
    return;
#elif defined(CLEAN_BLEND_TOL_FN)
    // First: hidden blended fragments leave before any shading
    // (they used to fail the early hardware depth test).
    const bool blendSaved = blendDepthTolerance();
#endif
    // Shading-rate overlay (LDBG_VRS_VIEW): neighbouring coarse fragments sit a fragment
    // width apart, so the gl_FragCoord derivative IS the fragment size (no shading-rate
    // capability needed in this module). Uniform control flow (the switch is uniform).
    vec2 fsz = vec2(1.0);
    if (litDbg(LDBG_VRS_VIEW)) fsz = vec2(abs(dFdx(gl_FragCoord.x)), abs(dFdy(gl_FragCoord.y)));
    Material m = materials[v_material_id];
    outColor = shade(m);
#if defined(CLEAN_MB_SHADE) && defined(CLEAN_BLEND_SPLIT)
    if (g_mb_skip_shade)
    {
        const float rf = (v_flags & 2u) != 0u ? rezfxFadeOpacity(v_flags) : 1.0;
        const float a = clamp(outColor.a * rf, 0.0, 1.0);
        outColor = vec4(0.0);
        outGlow  = vec4(0.0, 0.0, 0.0, 1.0);
        outReact = vec4(a);
        return;
    }
#endif
    const float rez_fade = (v_flags & 2u) != 0u ? rezfxFadeOpacity(v_flags) : 1.0;
    outColor.a *= rez_fade;
    const bool hud = (v_flags & 8u) != 0u;
    float pfogGlowT = 1.0;
    vec3 pfogTailPos = v_world_pos;
#if !defined(CLEAN_CAPTURE) && !defined(CLEAN_GBUFFER) && !defined(CLEAN_MB_MOMENTS) && !defined(CLEAN_BS_FRONT)
    // Particle fog (#1003) front-segment attenuation: apply raw (L_front, T_front) before haze /
    // froxel fog so alpha-blend surfaces inside or behind a dense cloud order accurately against it.
    if (!hud && (v_flags & 2u) != 0u && !probeCapture() && !mirrorPass() && litDebugView() == 0 && pfogActive())
    {
        const vec2 rdim = max(vec2(float(ssr.blend_policy.y & 0xFFFFu), float(ssr.blend_policy.y >> 16u)), vec2(1.0));
        const vec3 rel = v_world_pos - pc.u_cam_time.xyz;
        const float d = length(rel);
        vec3 pfL;
        float pfT, pfMean;
        pfogSegmentAt(gl_FragCoord.xy / rdim, d, int(CLEAN_VIEW), pfL, pfT, pfMean);
        if (pfT < 0.9995 || dot(pfL, vec3(1.0)) > 1e-5)
        {
            outColor.rgb = outColor.rgb * pfT + pfL;
            pfogGlowT = pfT;
            if (pfMean < 64000.0 && d > 1e-4)
            {
                pfogTailPos = mix(v_world_pos, pc.u_cam_time.xyz + rel * (pfMean / d), 1.0 - pfT);
#ifdef CLEAN_BLEND_SPLIT
                g_bs_tc_ok = false;
#endif
            }
        }
    }
#endif
    // World fragments are LINEAR HDR (the tonemap pass displays them). Fullbright
    // world faces still take the haze (they skipped the lit branches above).
    if (!hud && litDebugView() == 0)
    {
        const uint model = ((v_flags & 4096u) != 0u && V_NOT_TERRAIN) ? SURF_FULLBRIGHT : SURF_LEGACY;
        g_medium_inline=(v_flags & 2u)!=0u;
#ifdef CLEAN_BASIC
#ifdef CLEAN_BLEND_SPLIT
        // (split transparency: the volume cell's tail -- haze, water fog, froxel fog, veil -- as an
        //  affine map; then per-fragment distance fade matching clean_medium_apply.comp so blended
        //  alpha surfaces and Pass-2 blend-gbuffer fringes dissolve identically to opaque geometry)
        outColor.rgb = bsTailApply(outColor.rgb, pfogTailPos);
        if ((v_flags & 16384u) == 0u && !probeCapture() && !mirrorPass())
        {
            const vec3 fadeOrigin = cmOn() ? mainReceiverEye(pfogTailPos, pc.u_cam_time.xyz) : pc.u_cam_time.xyz;
            const bool aboveWater = cmOn() ? (fadeOrigin.z >= waterHeight()) : !waterFogged(pfogTailPos);
            if (aboveWater)
            {
                if (cmOn()) { g_cm_sky_prefix = true; g_cm_sky_origin = fadeOrigin; }
                const float fadeFar = cmOn() ? ssr.haze_mode.w : linfo.zinfo.y;
                outColor.rgb = atmosDistanceFade(outColor.rgb, pfogTailPos, fadeOrigin, linfo.cam_fwd, fadeFar);
                pfogGlowT *= atmosDistanceFadeKeep(pfogTailPos, fadeOrigin, linfo.cam_fwd.xyz, fadeFar);
            }
        }
#else
        // #1411 placeholder tier: the sky's haze only (surfacePost's water fog / distance fade /
        // media paths are ~120k SPIR-V words of the full FS).
        if (model != SURF_FULLBRIGHT) outColor.rgb = atmosApply(outColor.rgb, pfogTailPos, pc.u_cam_time.xyz);
#endif
#else
        outColor.rgb = surfacePost(model, (v_flags & 16384u) != 0u, outColor.rgb, pfogTailPos);
#endif
    }
#if !defined(CLEAN_CAPTURE) && !defined(CLEAN_BASIC)
    // VOLUMETRIC FOG (#718, clean_vol_apply.glsl): ALPHA-BLENDED world faces (render pass 2)
    // take the froxel fog over their LL-hazed colour, as clean_vol_apply.frag gave the opaque
    // scene behind them. Opaque / mask faces never do here (the fullscreen apply covers the
    // deferred lighting); probe / mirror captures neither
    // (the grid is the main view's).
    if (!cmOn() && !hud && (v_flags & 2u) != 0u && volOn() && !probeCapture() && !mirrorPass() && litDebugView() == 0)
        outColor.rgb = volFogApply(outColor.rgb, pfogTailPos);
    // PRECIPITATION VEIL (#954, clean_weather_veil.glsl): likewise over the alpha-blended faces (the
    // fullscreen veil gave the opaque scene behind them its own distance's).
    if (!hud && (v_flags & 2u) != 0u && !probeCapture() && !mirrorPass() && litDebugView() == 0)
        outColor.rgb = weatherVeilApply(outColor.rgb, pfogTailPos);
#endif
#ifdef CLEAN_BLEND_SPLIT
    // RenderVKBlendSplitDebug (clean_bs_common.glsl BSD_*; BSD_SLICE is the overlay pass's)
    if (!hud && bs.flags.x != BSD_NONE)
    {
        const uint dv = bs.flags.x;
        if (dv == BSD_VOLUME)
        {
            float vz;
            const vec3 tc = bsGridCoord(v_world_pos, vz);
            const vec3 Nd = gl_FrontFacing ? normalize(v_world_normal) : -normalize(v_world_normal);
            vec4 vr, vg, vb;
            vec3 vs;
            bsVolumeRead(tc, vr, vg, vb, vs);
            const vec3 w = bsShIrradiance(vr, vg, vb, Nd) + clamp(dot(Nd, atmosLightDir()), 0.0, 1.0) * vs;
            outColor = vec4(bsTailApply(w, v_world_pos), max(outColor.a, 0.35));
        }
        else if (dv == BSD_FRONT)
            outColor = vec4((g_bs_front ? vec3(0.1, 1.0, 0.15) : vec3(0.15, 0.3, 1.0)) * atmosHdrScale(), max(outColor.a, 0.3));
        else if (dv == BSD_C_ONLY && !g_bs_front) outColor.rgb = vec3(0.0);
        else if (dv == BSD_V_ONLY && g_bs_front) outColor.rgb = vec3(0.0);
        else if (dv == BSD_HEAT) outColor = vec4(vec3(1.0, 0.45, 0.1) * atmosHdrScale(), 0.15);
    }
#endif
    // LIT GUARD (clean_draw_common.glsl lgFinite): nothing non-finite or beyond the HDR
    // target's range leaves the lit FS (forward passes, probe / mirror captures).
    outColor.rgb = lgFinite(outColor.rgb, LG_OUT);
    if (!(outColor.a >= 0.0)) outColor.a = 0.0;
#ifdef CLEAN_CAPTURE
    // (#829) The capture attachments are colour + depth only (no glow, no reactive mask):
    // the glow factor's texture fetches and the debug tints below are skipped outright.
    outGlow = vec4(0.0);
    outReact = vec4(0.0);
    return;
#endif
    // DEBUG VIEW 27 (lit guards): the scene's luminance, dimmed, with every guard that
    // tripped at this fragment painted over it: red = a local light's contribution was
    // non-finite / out of range, green = the probe blend, blue = an SSR hit, white = the
    // final colour, magenta = a light / probe list entry past this frame's count. Clean
    // frames show grey only. (Forward: debug views take the forward pass.)
    if (!hud && litDebugView() == 27)
    {
        const float lum = clamp(dot(outColor.rgb, vec3(0.2126, 0.7152, 0.0722)), 0.0, 1.0);
        vec3 c = vec3(0.15 + 0.35 * sqrt(lum));
        if ((g_lgBits & (1u << LG_LOCAL)) != 0u) c = vec3(1.0, 0.1, 0.1);
        if ((g_lgBits & (1u << LG_PROBE)) != 0u) c = mix(c, vec3(0.1, 1.0, 0.1), 0.85);
        if ((g_lgBits & (1u << LG_SSR)) != 0u)   c = mix(c, vec3(0.2, 0.3, 1.0), 0.85);
        if ((g_lgBits & (1u << LG_OUT)) != 0u)   c = vec3(1.0);
        if ((g_lgBits & ((1u << LG_PROBE_IDX) | (1u << LG_LIGHT_IDX))) != 0u) c = vec3(1.0, 0.0, 1.0);
        outColor.rgb = c;
    }
    // DEBUG VIEW 19 (RenderVKTextureCompression, #263): how the base-colour map is stored
    // (Material.base_color_handle.y, patched per frame while the view is on), over the
    // surface's brightness: grey RGBA8, red BC1, orange BC3, yellow BC4, blue BC5, green
    // BC7, magenta one texel (constant colour); Adaptive's BC1 / BC3: cyan = chosen by the
    // content rule (measured good), pink = at a reduced residency level; brown = RGBA8
    // below RenderVKTexCompressMinDim (uncompressed by design); dark = no base texture.
    if (!hud && litDebugView() == 19)
    {
        const vec3 kFmt[10] = vec3[10](vec3(0.6), vec3(1.0, 0.15, 0.1), vec3(1.0, 0.55, 0.0), vec3(1.0, 0.95, 0.1),
                                       vec3(0.15, 0.4, 1.0), vec3(0.1, 0.9, 0.2), vec3(1.0, 0.1, 0.9),
                                       vec3(0.1, 0.9, 0.95), vec3(1.0, 0.55, 0.7), vec3(0.55, 0.33, 0.15));
        const float lum = sqrt(clamp(dot(outColor.rgb, vec3(0.2126, 0.7152, 0.0722)), 0.02, 1.0));
        outColor.rgb = (m.flags & 1u) != 0u ? kFmt[min(m.base_color_handle.y, 9u)] * (0.35 + 0.65 * lum)
                                            : vec3(0.08) * lum;
    }
    // DEBUG VIEWS 23 / 24 (#685, texture mip level): the selected map's (RenderVKDebugMipMap)
    // residency code, written into Material.base_color_handle.y per frame while the view is on
    // (LLCleanRendererVK::fillDbgMipCodes): bits 0-3 resident levels below full, 4-7 the
    // requested (demand + budget bias) level, 8-11 the demand-only level, 12 small asset,
    // 13 own-slot image (media), 14 constant 1x1, 15 pinned, 31 valid. Over the surface's
    // brightness like view 19; dark = no texture.
    //   23 resident vs full: green full, yellow -1, orange -2, red -3 or more; blue = a small
    //      asset (<= RenderVKDebugMipSmallDim) at its full size; magenta constant colour (1x1);
    //      grey media / own-slot image.
    //   24 requested vs resident: green = the request is met (demand alone); purple = met but
    //      the budget / pressure bias lowered the request; yellow / orange / red = resident 1 /
    //      2 / 3+ levels below the request (streaming backlog); pale blue = resident above the
    //      request (downgrade pending); magenta / grey as 23.
    {
        const int dv = litDebugView();
        if (!hud && (dv == 23 || dv == 24))
        {
            const uint c = m.base_color_handle.y;
            const float lum = sqrt(clamp(dot(outColor.rgb, vec3(0.2126, 0.7152, 0.0722)), 0.02, 1.0));
            const vec3 kLvl[4] = vec3[4](vec3(0.1, 0.9, 0.2), vec3(1.0, 0.95, 0.1), vec3(1.0, 0.5, 0.0), vec3(1.0, 0.1, 0.08));
            vec3 col = vec3(0.6);
            if ((c & 0x80000000u) == 0u) col = vec3(-1.0);
            else if ((c & 0x2000u) != 0u) col = vec3(0.6);
            else if ((c & 0x4000u) != 0u) col = vec3(1.0, 0.1, 0.9);
            else
            {
                const uint rd = c & 15u, rq = (c >> 4) & 15u, dm = (c >> 8) & 15u;
                if (dv == 23)
                    col = (rd == 0u && (c & 0x1000u) != 0u) ? vec3(0.1, 0.55, 1.0) : kLvl[min(rd, 3u)];
                else if (rd > rq) col = kLvl[min(rd - rq, 3u)];
                else if (rd < rq) col = vec3(0.6, 0.8, 1.0);
                else col = rq > dm ? vec3(0.65, 0.25, 1.0) : kLvl[0];
            }
            outColor.rgb = col.r < 0.0 ? vec3(0.08) * lum : col * (0.35 + 0.65 * lum);
        }
    }
    // Glow byte: LL extracts glow from the post-tonemap (display) image, so the glow
    // source is the display-encoded colour.
    float glow = materialGlow(m);
    // Highlight Transparent (Build > Options, Ctrl+Alt+T; LL sShowDebugAlpha): every
    // alpha-blend or alpha-mask face shows red, fully transparent ones included --
    // the way builders find invisible prims. Water exclusion surfaces (invisiprims,
    // bit 16) show green instead (LL's PASS_INVISIBLE highlight colour).
    // Alpha rejection above already follows the live toggle in every pipeline. The
    // matching tint must do so too: debug twins compile asynchronously and may be
    // unavailable, but builders still need transparent faces to become visible now.
#ifdef CLEAN_CAPTURE
    const bool hl_tint = false; // dedicated probe capture never includes UI highlights
#else
    const bool hl_tint = ssr.ao_params2.z > 0.5 && (v_flags & 8u) == 0u;
#endif
    if (hl_tint && (v_flags & 65536u) != 0u)
        outColor = vec4(mix(outColor.rgb, vec3(0.0, 1.0, 0.0), 0.65), max(outColor.a, 0.45));
    else if (hl_tint && (v_flags & 6u) != 0u)
        outColor = vec4(mix(outColor.rgb, vec3(1.0, 0.0, 0.0), 0.65), max(outColor.a, 0.45));
    if (!hud && (fsz.x > 1.5 || fsz.y > 1.5))
        outColor.rgb = mix(outColor.rgb, (fsz.x > 1.5 && fsz.y > 1.5) ? vec3(0.1, 0.3, 1.0)
                                       : (fsz.x > 1.5 ? vec3(1.0, 0.15, 0.1) : vec3(0.1, 1.0, 0.15)), 0.45);
#ifdef CLEAN_BLEND_TOL_FN
    // RenderVKBlendDepthTolDebug: magenta = a pixel of this fragment lay behind the opaque
    // surface and drew only because of the tolerance.
    if (kDebugViews && blendSaved && ssr.blend_tol.w > 0.5)
        outColor = vec4(mix(outColor.rgb, vec3(1.0, 0.0, 1.0), 0.7), max(outColor.a, 0.6));
    // RenderVKAlphaCoverDebug bit 4 (#1147 bisect): each fragment tested against the near-opaque
    // covers, opaque, by what the cover pass stored at its first kept pixel against its own key:
    // GREEN the same key (the last cover itself), RED a later one (it would be dropped), BLUE none,
    // YELLOW an earlier one (normal for non-cover layers drawn after the last cover; clean_alpha_k.glsl
    // AKC_EARLIER). The last-drawn layer shows.
    if ((ssr.alpha_cover.w & 16u) != 0u && g_akDbgCls < 4u)
    {
        const vec3 kCls[4] = vec3[4](vec3(0.0, 1.0, 0.0), vec3(1.0, 0.0, 0.0), vec3(0.0, 0.2, 1.0), vec3(1.0, 1.0, 0.0));
        outColor = vec4(kCls[g_akDbgCls] * atmosHdrScale(), 1.0);
    }
#endif
    // Glow coverage: the fragment's alpha, EXCEPT legacy faces take it from the texture
    // (and material) alone, not the face transparency -- LL's legacy glow pass ignores
    // the TE alpha, so a 100%-transparent prim with glow is a visible halo (#26); with
    // the face alpha here the blended glow write was multiplied by zero.
    float glow_a = outColor.a;
    if ((m.flags & 128u) != 0u && (m.flags & 64u) == 0u && !hud)
        glow_a = rez_fade;   // emissive mask: alpha already folded into the glow factor (#515)
    else if ((m.flags & 64u) == 0u && glow > 0.0 && !hud)
    {
        glow_a = m.base_color_factor.a;
        if ((m.flags & 1u) != 0u && V_NOT_TERRAIN)
            glow_a *= baseTexelA(m);
        glow_a *= rez_fade;
    }
    float glow_amt = glow * (hud ? 1.0 : g_glow_black_k) * pfogGlowT;
    if (g_rezGlow > glow_amt) { glow_amt = g_rezGlow; glow_a = 1.0; }   // <GMDX> rez effect glow
    const vec3 glow_src = (glow_amt > 0.0) ? (hud ? outColor.rgb : atmosLinearToSrgb(outColor.rgb)) : vec3(0.0);
    outGlow = vec4(glow_src * glow_amt, glow_a);
    const float cov = clamp(outColor.a, 0.0, 1.0);
    outReact = vec4(cov, 0.0, noTemporalFace(v_flags) ? cov : 0.0, 0.0);
    if(cmOn() && !hud && (v_flags & 2u)==0u && !probeCapture() && !mirrorPass())
        outColor.a=(v_flags & 16384u)!=0u ? 0.0 : 1.0;
    if (kHudLayerOpaque && hud) outColor.a = 1.0;
#ifdef CLEAN_MB_SHADE
    // MBOIT PASS 3 (clean_mboit.glsl), this tier pass's share k: 0 += k (c a T, a T), 1 += k (glow x glow coverage
    // x T, 1: the shaded-layer count), 2 (the revealage, multiplicative) *= (1 - a)^k. a: the lit coverage (legacy
    // glare included).
    {
        const float a = clamp(outColor.a, 0.0, 1.0);
        const float T = g_mb_T, k = g_mb_k;
        vec3 c = min(outColor.rgb, vec3(4096.0));
#ifdef CLEAN_MB_TIER_CHEAP
        if ((mb.flags.x & MBD_TIER) != 0u) c = vec3(0.15, 0.3, 1.0) * atmosHdrScale();   // (blue; the band: a mix with green)
#else
        if ((mb.flags.x & MBD_TIER) != 0u) c = vec3(0.1, 1.0, 0.1) * atmosHdrScale();    // (green)
#endif
        outColor = vec4(c * (a * T * k), a * T * k);
        outGlow  = vec4(min(outGlow.rgb, vec3(4096.0)) * (clamp(outGlow.a, 0.0, 1.0) * T * k), k);
#ifdef CLEAN_BLEND_SPLIT
        outReact = vec4(a);   // g_mb_k == 1.0 in single-pass split MBOIT: 1 - (1 - a)^1 == a
#else
        outReact = vec4(1.0 - pow(1.0 - a, k));   // (the revealage: dst *= (1 - a)^k, the two passes' product 1 - a)
#endif
    }
#endif

}
#endif   // CLEAN_GBUFFER
