#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_samplerless_texture_functions : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
#define CLEAN_SKY_LUT   // (#819) skyColor() reads the sky-view LUT (draw set 0 binding 52) when valid
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
#extension GL_EXT_ray_query : require   // the ray-query twin: the sun ray + one picked local light's ray per cell
#endif
// vkclean -- SPLIT TRANSPARENCY, STAGE A: THE TRANSLUCENCY LIGHTING VOLUME (RenderVKBlendSplit; clean_bs_common.glsl
// has the grid and the cell contents; LLCleanBlendSplitVK records it).
//
// A fullscreen triangle over a 2D layout of the cells -- tile t = the grid's slice t, bs.tile.x tiles per row, each
// W x H -- with no attachments: every fragment is one cell and writes it with imageStore. A fragment shader, not a
// compute kernel, because it runs the forward lighting's own code unchanged (clean_draw_common.glsl in its
// CLEAN_COMPUTE_LIGHT form, as the WBOIT resolve does): the cascades / the traced sun, the cluster lists, the probe walk,
// the GI cache and the forward alpha tail (surfacePost). CLEAN_FRAG_XY = the cell centre's main-view pixel (the
// cluster lookups).
//
// PER CELL (its centre P on its view ray at its slice's centre depth):
//   * OPAQUE CULL: a cell whose near boundary lies beyond the FARTHEST opaque depth of its 3 x 3 cell neighbourhood
//     can hold no visible blend layer. The first such cell takes the values of the point just in front of that
//     surface (the trilinear reads of the layers right in front of it then see that surface's light, not the far
//     side of a wall); the ones behind it are written 0 and never read.
//   * SUN / MOON: the forward sunlit x visibility (sunShadowT with the light as the normal: the cascades, or one ray in
//     the ray-query twin; a traced frame without it: the clouds only) -> cell 3, the direction is global.
//   * LOCAL LIGHTS (the main view's cluster of P; the whole table when the cluster overflowed): each light's
//     irradiance at P (LL's attenuation x the cutoff fade, a projector's gobo texel inside its frustum) as a delta in
//     its direction (bsShDelta). Shadow-mapped projectors: one atlas tap. Ray-traced shadows (ray-query twin): ONE
//     weighted reservoir pick (luminance) over the traced lights takes one shadow ray and contributes positively only
//     when visible (matching clean_vol_light.comp), preventing multi-light color-clamp leaks through walls.
//   * AMBIENT: the probes' irradiance at +Z and -Z (sampleProbesEx; the sky ambient where no probe covers P), on GI
//     frames mixed with the radiance cache's (giCacheForward) as giForwardRefl mixes them -> a vertical L1 gradient.
//   * THE TAIL: lightSurface's haze, surfacePost, the froxel fog and the veil at P for colour 0 and 1 (affine:
//     offset, slope).
//   * JITTER + TEMPORAL (clean_bs_temporal.h has the rule and why): with history on (bs.knobs.z < 1) the lighting is
//     evaluated at a point JITTERED inside the cell each frame and accumulated into the cell -- a running mean, then
//     bs.knobs.z as the floor of the new frame's weight -- on EVERY frame (plain ones too: the jitter and the radiance
//     cache's cells need it), the history read at the cell centre's reprojected position over its VALID cells only
//     (cell 3's alpha: the confidence, the lighting premultiplied by it; the opaque cull writes 0). The accumulated cell
//     is the cell's average light:
//     the trilinear reads reconstruct it without the cell lattice. The sun takes ONE disc ray per frame here
//     (CLEAN_RT_RECEIVER_RAYS pins it: the accumulation integrates the disc). The tail is fresh every frame, at the
//     centre.

#include "clean_view.glsl"
#define CLEAN_MAIN_VIEW_ONLY
#define CLEAN_CLOUD_COMP_FAST_TAIL
#define CLEAN_DEBUG_CONST
const bool kDebugViews = false;
#define CLEAN_SPEC_SETTINGS       // the graphics-setting specialization constants (the live key's)
#define CLEAN_COMPUTE_LIGHT       // no vertex inputs (clean_draw_common.glsl) ...
#define CLEAN_COMPUTE_V_FLAGS 0u  // ... and the opaque rules (no blend-layer sharing / front records)
vec2 g_bs_xy = vec2(0.0);         // the cell centre's main-view pixel
#define CLEAN_FRAG_XY g_bs_xy
// The disc noise's pixel: a HASHED position per cell (constant over frames; the frame phase moves it), never the cell's
// lattice pixel -- IGN on a regular ~24 px lattice is a stripe pattern that crawled column by column (#1678).
vec2 g_bs_noise = vec2(0.0);
#define CLEAN_NOISE_XY g_bs_noise
// ONE sun disc ray per cell and frame, whatever the opaque rule allows (clean_draw_common.glsl rtReceiverRays: up to the
// RT shadow ray count, today 1 -- vkRTShadowRays): the jittered accumulation (TEMPORAL) integrates the disc over frames,
// so a higher count would only add cost here.
#define CLEAN_RT_RECEIVER_RAYS 1u
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
// Hardware opaque-first pre-ray before non-opaque alpha tests. Sun/local rays use mode 3
// (solid-core mover blend casters at alpha >= ALPHA_BLEND_SOLID shadow rear/side lights without
// feathered wisps self-darkening layered hair); sky occlusion rays use mode 1 (skip mover blend).
uint g_bs_mover_filter = 1u;
#define RT_WALK_OFIRST true
#define RT_WALK_MOVER_FILTER g_bs_mover_filter
#define RT_WALK_FIXTURE
#endif
#include "clean_draw_common.glsl"
#define CLEAN_GI_FORWARD
#define GI_STATE_SET 0
#define GI_STATE_BINDING 53
#define GI_STATE_ACCESS readonly
#define GI_STATE_READONLY
#include "clean_gi_common.glsl"
#include "clean_surface_light.glsl"   // surfacePost and the haze globals (lightSurface itself is not called)
#include "clean_vol_apply.glsl"
#include "clean_weather_veil.glsl"
#define BS_WRITE_VOLUME
#include "clean_bs_common.glsl"
#include "clean_bs_temporal.h"

// The tail at P for colour c (clean_draw.frag main's order for an alpha-blend lit face).
// Every term in the tail (haze, water fog, camera medium, froxel fog, weather veil) is affine in c;
// bsTailPrep(Pc) evaluates the ray's scatter/medium/fog/veil fetches ONCE per cell instead of twice
// (bit-identical to evaluating bsTail(0, Pc) and bsTail(1, Pc) separately, without pulling surfacePost's
// unused distance-fade sky path into this module).
vec3 g_bs_tail_o = vec3(0.0);
vec3 g_bs_tail_s = vec3(1.0);
void bsTailPrep(vec3 P)
{
    const vec3 cam = pc.u_cam_time.xyz;
    vec3 O = vec3(0.0), S = vec3(1.0);
    if (cmOn())
    {
        const vec3 origin = mainReceiverEye(P, cam);
        const CameraTransport ct = cmAt(P, CLEAN_VIEW);
        O = cmSurfaceL(ct.L);
        S = ct.T;
        if (origin.z < waterHeight())
        {
            vec3 rel = P - origin;
            if (P.z > waterHeight()) rel *= clamp((waterHeight() - origin.z) / max(rel.z, 1e-7), 0.0, 1.0);
            const vec4 wf = waterFogLL(rel, origin.z - waterHeight());
            O = O * wf.a + wf.rgb;
            S *= wf.a;
        }
    }
    else
    {
        if (!litDbg(LDBG_NO_HAZE))
        {
            if (waterFogged(P))
            {
                const vec4 wf = waterFogLL(P - cam, cam.z - waterHeight());
                O = wf.rgb;
                S = vec3(wf.a);
            }
            else if (atmosEnabled())
            {
                vec3 add, att;
                atmosScatterHaze(P - cam, add, att);
                O = atmosSrgbToLinear(add * 2.0) * atmosHdrScale();
                if (softHorizonFogOn()) O *= 1.0 - clamp(ssr.weather[9].w, 0.0, 0.9);
                S = vec3(att.r);
            }
        }
        if (volOn())
        {
            const vec4 vf = volFogAt(P);
            O = O * vf.a + vf.rgb;
            S *= vf.a;
        }
        if (ssr.weather[15].w > 0.0)
        {
            const float vt = weatherVeilT(P);
            O = O * vt + ssr.weather[15].rgb * (1.0 - vt);
            S *= vt;
        }
    }
    g_bs_tail_o = O;
    g_bs_tail_s = S;
}
vec3 bsTail(vec3 c, vec3 P)
{
    return c * g_bs_tail_s + g_bs_tail_o;
}

#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
// One weighted reservoir step on a single uniform number (clean_vol_light.comp volPickStep).
bool bsPickStep(inout float u, float p)
{
    if (u < p) { u = clamp(u / max(p, 1e-30), 0.0, 0.99999994); return true; }
    u = clamp((u - p) / max(1.0 - p, 1e-30), 0.0, 0.99999994);
    return false;
}
// Build opaque shadow ray parameters from P toward light li (point: prim sphere; projector: near plane).
bool bsLightRayParams(uint li, vec3 P, out vec3 dir, out float tmax, out bool isPoint, out vec3 fixP)
{
    dir = vec3(0.0, 0.0, 1.0);
    tmax = 0.0;
    const Light L = lights[li];
    isPoint = L.proj_origin.w < 0.5;
    fixP = L.pos_radius.xyz;
    if (isPoint)
    {
        const vec3 C = L.pos_radius.xyz;
        const float nearClip = min(clamp(L.proj_axis.x, 0.0, 0.5 * L.pos_radius.w), RS_POINT_NEAR_MAX);
        const vec3 toL = C - P;
        const float len = length(toL);
        tmax = len - nearClip - 0.002;
        if (!(tmax > 0.0)) return false;
        dir = toL / len;
        return true;
    }
    const vec3 O = L.proj_origin.xyz, A = L.proj_axis.xyz;
    const float nearD = L.proj_axis.w;
    const float nearP = (L.tex.z != 0u && L.tex.z - 1u < uint(pshadow.length()) && pshadow[L.tex.z - 1u].params.z >= 1.5)
                      ? pshadow[L.tex.z - 1u].params.y
                      : (nearD + max(0.01, nearD * 0.01));
    const vec3 toL = O - P;
    const float len = length(toL);
    if (len <= 1e-4) return false;
    dir = toL / len;
    const float da = dot(dir, A), dp = dot(P - O, A);
    tmax = (da < -1e-6) ? (nearP - dp) / da : len;
    tmax = min(tmax, len) - 0.002;
    return tmax > 0.0;
}
// The cell's rotated Weyl number of this frame: a per-cell offset from a FULL-AVALANCHE hash (bsCellHash) plus the
// golden-ratio step. The old offset (the low 16 bits of x*p1 ^ y*p2 ^ z*p3) kept the inputs' low bits almost unmixed:
// along a column the offsets formed a ramp whose sign flipped with the column's parity, so as every cell advanced by
// the same step the pick's choice crawled down one column and up the next (#1678 vertical bars). Spatially white
// offsets leave no front to move; each cell still walks a low-discrepancy sequence (the temporal blend converges it).
float bsSeq(ivec3 c, uint frame)
{
    const uint h = bsCellHash(c).x;
    // (the golden-ratio step in INTEGER (2^32 / phi): a float frame x 0.618 quantises u after ~2^20 frames)
    return float((h + frame * 0x9E3779B9u) >> 8u) * (1.0 / 16777216.0);
}
#endif

// Fast 1-tap hardware bilinear compare for the jittered/accumulated translucency volume
// (matches clean_vol_light.comp volProjShadowMap; preserves translucent tint when enabled).
vec3 bsProjShadowMap(Light L, uint idx, vec3 P)
{
    const ProjShadow s = pshadow[idx];
    if (s.params.w < 0.5) return vec3(1.0);
    const vec3  tl = L.proj_origin.xyz - P;
    const float d  = max(dot(-tl, L.proj_axis.xyz), 0.0);
    const vec3  l  = tl / max(length(tl), 1e-4);
    const vec3  Po = P + l * (s.params.x * d * s.texel.w);
    const vec4  c  = s.vp * vec4(Po - ssr.cam_origin.xyz, 1.0);   // camera-relative (#555)
    if (c.w <= 0.0) return vec3(1.0);
    const vec3 ndc = c.xyz / c.w;
    if (ndc.z >= 1.0 || ndc.z <= 0.0) return vec3(1.0);
    const vec2 uv = ndc.xy * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return vec3(1.0);
    const vec2 t = s.texel.xy;
    const vec2 lo = s.rect.xy + t * 0.5, hi = s.rect.xy + s.rect.zw - t * 0.5;
    const vec2 a = s.rect.xy + uv * s.rect.zw;
    const float vis = texture(uProjShadowAtlas, vec3(clamp(a, lo, hi), ndc.z));
    if (vis > 0.001 && specProjTransOn())
    {
        const vec2 t2 = t * 2.0;
        const vec2 tc = clamp(a, s.rect.xy + t2, s.rect.xy + s.rect.zw - t2);
        const float front = texture(uProjTransDepth, vec3(tc, ndc.z));
        if (front < 0.999) return vis * mix(texture(uProjTransColor, tc).rgb, vec3(1.0), front);
    }
    return vec3(vis);
}

// One hardware-compare cascade tap (matches clean_vol_light.comp cascadeTap).
float bsCascadeTap(int c, vec3 P)
{
    const vec4 s = shadowSpace(c, P);
    const vec2 uv = s.xy * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))) || s.z > 1.0) return 1.0;
    return texture(uShadowMap, vec4(uv, float(c), s.z - ssr.shadow_params.x));
}

// Fast 1-tap sun/moon visibility for the jittered/accumulated translucency volume (no PCSS / multi-gather
// PCF; RT twin defers its single sun ray to main()'s unified ray-query loop).
float bsSunShadowT(vec3 P, vec3 L, bool accum, out vec3 tint
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
                   , out bool needSunRay, out float sunFade, out float sunCloud
#endif
                   )
{
    tint = vec3(1.0);
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
    needSunRay = false;
    sunFade = 0.0;
    sunCloud = 1.0;
#endif
    const float cloud = cloudShadowMap(P);
    if (!specSunOn() || litDbg(LDBG_NO_SUN_SHADOW)) return cloud;
    const float vz = dot(P - linfo.cam_pos.xyz, linfo.cam_fwd.xyz);
    if (vz >= ssr.shadow_clip.w) return cloud;
    if (specSunTraced())
    {
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
        if (cloud > 1e-4)
        {
            sunFade = clamp((vz - ssr.shadow_clip.w * 0.8) / max(ssr.shadow_clip.w * 0.2, 1e-3), 0.0, 1.0);
            sunCloud = cloud;
            needSunRay = true;
        }
        return cloud;
#else
        return cloud;   // (a traced frame without this twin: unshadowed under the clouds)
#endif
    }
    int c = shadowCascade(vz);
    const float cend = ssr.shadow_clip[c];
    const float t = clamp((vz - cend * 0.8) / max(cend * 0.2, 1e-3), 0.0, 1.0);
    float s;
    if (c < 3)
    {
        if (accum && t > 0.0 && shadowIGN(g_bs_noise) < t) c += 1;
        s = bsCascadeTap(c, P);
        if (!accum && t > 0.0) s = mix(s, bsCascadeTap(c + 1, P), t);
    }
    else
    {
        s = bsCascadeTap(3, P);
        if (t > 0.0) s = mix(s, 1.0, t);
    }
    if (s > 0.001 && specTransOn()) tint = shadowTint(c, P);
    return s * cloud;
}

layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer BsFroxelRef { uint w[]; };

// The local lights at P as three SH channels (+ deferred picked traced light ray in ray-query twin).
void bsLocal(vec3 P, ivec3 cell, inout vec4 shR, inout vec4 shG, inout vec4 shB
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
             , out bool needLocalRay, out vec3 localDir, out float localTmax,
             out bool localIsPoint, out vec3 localFixP,
             out vec3 localPickE, out vec3 localPickL, out float localSumW
#endif
             )
{
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
    needLocalRay = false;
    localDir = vec3(0.0, 0.0, 1.0);
    localTmax = 0.0;
    localIsPoint = false;
    localFixP = vec3(0.0);
    localPickE = vec3(0.0);
    localPickL = vec3(0.0);
    localSumW = 0.0;
#endif
    const uint count = uint(linfo.cam_pos.w);
    const bool useFroxel = (linfo.fwd.x | linfo.fwd.y) != 0u;
    const uint c = useFroxel ? 0u : mainClusterProject(P);
    const uint craw = useFroxel ? 0u : cluster_count[c];
    const bool walkAll = clusterWalkAll(craw);
    const uint n = (useFroxel || walkAll) ? min(count, uint(lights.length())) : clusterLen(craw);
    BsFroxelRef fr = BsFroxelRef(linfo.fwd.xy);
    uint fb = 0u, fw = 0u, fbits = 0u;
    const uint fnWords = (min(count, FROXEL_WORDS * 32u) + 31u) >> 5u;
    if (useFroxel)
    {
        // Every volume cell lies on the main view's frustum ray through g_bs_xy; index its froxel
        // tile directly (zero mat4 multiply, no jitter-edge fallback to walking all lights).
        const uvec4 fdims = linfo.fx_dims;
        const uvec2 ft = min(uvec2(max(g_bs_xy, vec2(0.0))) >> fdims.w, fdims.xy - 1u);
        const uint fs = froxelSlice(max(dot(P - FX_EYE(linfo).xyz, linfo.cam_fwd.xyz), 0.0), linfo.fx_slices, fdims.z);
        fb = FX_VIEW_BASE(linfo) + ((fs * fdims.y + ft.y) * fdims.x + ft.x) * FROXEL_WORDS;
    }
    const uint nrec = uint(pshadow.length());
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
    const bool trace = (bs.flags.y & BSF_TRACE) != 0u;
    float u = bsSeq(cell, bs.flags.z);
    float sumW = 0.0;
    uint pick = 0xFFFFFFFFu;
    vec3 pickE = vec3(0.0), pickL = vec3(0.0);
#endif
    for (uint i = 0u; ; ++i)
    {
        uint li;
        if (useFroxel)
        {
            while (fbits == 0u && fw < fnWords) { fbits = fr.w[fb + fw]; ++fw; }
            if (fbits == 0u) break;
            li = (fw - 1u) * 32u + uint(findLSB(fbits));
            fbits &= fbits - 1u;
        }
        else
        {
            if (i >= n) break;
            li = walkAll ? i : cluster_index[c * CLUSTER_CAP + i];
        }
        if (li >= count) continue;
        const vec4 cf = lights[li].color_falloff;
        vec3 lv;
        float dist;
        const float atten = lightReach(lights[li].pos_radius, cf, P, lv, dist);
        if (atten <= 0.0) continue;
        vec3 l = lv / max(dist, 1e-4);
        vec3 E;
        bool traced = false;
        if (lights[li].proj_origin.w < 0.5)
        {
            E = cf.rgb * atten;
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
            // (points: the ray-traced shadow the forward pass gives them only through pass 15 / the mask)
            traced = trace && lights[li].proj_axis.y < 0.5;
#endif
        }
        else
        {
            const Light L = lights[li];
            vec2 ptc;
            if (!lightProjFrustum(L.proj_mat, P, ptc)) continue;
            l = normalize(L.proj_origin.xyz - P);
            E = projDiffuse(L, -dot(lv, L.proj_axis.xyz), ptc.xy) * atten;
            if (specProjOn() && L.tex.z != 0u && L.tex.z - 1u < nrec && !(pshadow[L.tex.z - 1u].params.w < 0.5))
            {
                if (pshadow[L.tex.z - 1u].params.z > 1.5)
                {
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
                    traced = trace;
#endif
                }
                else E *= bsProjShadowMap(L, L.tex.z - 1u, P);
            }
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
            else if (L.tex.z == 0u)
            {
                // Record-less projectors are ray-traced in Pass 15 ReSTIR DI and rtHitLocalLights.
                traced = trace;
            }
#endif
        }
        if (any(isnan(E)) || any(isinf(E))) continue;
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
        if (traced)
        {
            // Positive weighted reservoir sampling (matching clean_vol_light.comp): traced lights
            // contribute only when their shadow ray passes, preventing multi-light color-clamp leaks.
            const float w = dot(E, vec3(0.2126, 0.7152, 0.0722));
            if (w > 0.0)
            {
                sumW += w;
                if (bsPickStep(u, w / sumW)) { pick = li; pickE = E / w; pickL = l; }
            }
            continue;
        }
#endif
        shR += bsShDelta(E.r, l); shG += bsShDelta(E.g, l); shB += bsShDelta(E.b, l);
    }
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
    if (pick != 0xFFFFFFFFu)
    {
        if (bsLightRayParams(pick, P, localDir, localTmax, localIsPoint, localFixP))
        {
            needLocalRay = true;
            localPickE = pickE;
            localPickL = pickL;
            localSumW = sumW;
        }
        else
        {
            const vec3 Elit = pickE * sumW;
            shR += bsShDelta(Elit.r, pickL); shG += bsShDelta(Elit.g, pickL); shB += bsShDelta(Elit.b, pickL);
        }
    }
#endif
}

// Dual-normal (+Z and -Z) irradiance plus optional sky-miss radiance in ONE cluster walk
// (1x cluster lookup, 1x probeClusterFactors / probeTopNWeights, 1x probeWeight per probe;
// matches sampleProbesEx for both irradiance and GI sky-miss radiance).
void bsProbeIrrDualAccum(Probe p, vec3 P, vec3 au, vec3 ad, bool wantSkyRad, vec3 skyDir, float skyLod,
                         float w, inout vec3 isU, inout vec3 isD, inout vec3 radS)
{
    const vec3 ctr = p.sphere.xyz;
    vec3 ndU = vec3(0.0, 0.0, 1.0), ndD = vec3(0.0, 0.0, -1.0);
    if (p.params.z > 0.5)
    {
        ndU = probeBoxHit(p, P, ndU, 3.0) - ctr;
        ndD = probeBoxHit(p, P, ndD, 3.0) - ctr;
    }
    if (wantSkyRad)
    {
        vec3 rdir = skyDir;
        if (p.params.z > 0.5)
            rdir = probeBoxHit(p, P, skyDir, 1.0) - ctr;
        else if (p.idx.z != 0)
            rdir = probeSphereHit(P, skyDir, ctr, p.sphere.w) - ctr;
        radS += probeRadianceG(p, rdir, skyLod) * w;
    }
    const float amb = max(phdr.info.z, p.params.x);
    const float mixA = min(amb, 1.0);
    const vec3 itxU = textureLod(uProbeIrradiance, vec4(ndU, float(p.idx.x)), 0.0).rgb;
    const vec3 itxD = textureLod(uProbeIrradiance, vec4(ndD, float(p.idx.x)), 0.0).rgb;
    isU += mix(au, itxU * amb, mixA) * w;
    isD += mix(ad, itxD * amb, mixA) * w;
}
void bsSampleProbesDual(vec3 P, vec3 au, vec3 ad, bool wantSkyRad, vec3 skyDir,
                        inout vec3 Eu, inout vec3 Ed, out bool haveSkyProbe, out vec3 skyProbeRad)
{
    haveSkyProbe = false;
    skyProbeRad = vec3(0.0);
#ifdef CLEAN_ABL_PROBE_WALK
    return;
#endif
    if (phdr.info.w < 0.5 || probeCapture() || litDbg(LDBG_NO_PROBES)) return;
    if (uint(phdr.info.x) == 0u) return;
    const uint c = mirrorPass() ? mainClusterProject(P) : mainClusterFrag(P);
    const uint n = litDbg(LDBG_PROBE0_ONLY) ? 0u : min(probe_count[c] & 0xFFFFu, PROBE_CLUSTER_CAP);
    const uint topN = specProbeTopN();
    const float skyLod = 0.5 * phdr.info.y;
    vec3 isU = vec3(0.0), isD = vec3(0.0), radS = vec3(0.0);
    if (topN > 0u && n + 1u > topN)
    {
        uint bi[PROBE_TOPN_MAX + 1];
        float bw[PROBE_TOPN_MAX + 1];
        if (probeTopNWeights(c, n, topN, P, bi, bw) == 0u) return;
        for (uint j = 0u; j < topN; ++j)
        {
            uint id; float w;
            probeTopNPick(bi, bw, j, id, w);
            if (w <= 0.0) continue;
            bsProbeIrrDualAccum(probes[id], P, au, ad, wantSkyRad, skyDir, skyLod, w, isU, isD, radS);
        }
    }
    else
    {
        vec3 gk;
        if (!probeClusterFactors(c, n, P, gk)) return;
        for (uint k = 0u; k <= n; ++k)
        {
            const uint pi = (k == n) ? 0u : probe_index[c * PROBE_CLUSTER_CAP + k];
            if (probeIdxBad(pi)) continue;
            const Probe p = probes[pi];
            float w, dw;
            if (!probeWeight(p, P, w, dw)) continue;
            const float fw = w * probeGroupK(gk, probeGroup(pi, p));
            bsProbeIrrDualAccum(p, P, au, ad, wantSkyRad, skyDir, skyLod, fw, isU, isD, radS);
        }
    }
    Eu = lgFinite(isU, LG_PROBE);
    Ed = lgFinite(isD, LG_PROBE);
    if (wantSkyRad)
    {
        haveSkyProbe = true;
        skyProbeRad = lgFinite(radS, LG_PROBE);
    }
}

vec3 bsGiCacheRead(vec3 P, vec3 N, float giScale, out float wf)
{
    bool inSph;
    const vec3 E = giCacheForward(P, N, linfo.cam_pos.xyz, wf, inSph);
    return max(E, vec3(0.0)) * giScale;
}

// Prepare ambient irradiance (+Z, -Z) from probes and GI cache, deferring optional sky occlusion
// ray to main()'s unified ray-query loop so BsVolumeRt keeps a single ray-query traversal site.
void bsAmbientPrep(vec3 P, uvec3 nh, uint frame, bool accum, out vec3 Eu, out vec3 Ed,
                   out bool giOn, out vec3 EgU, out vec3 EgD, out float wfU, out float wfD, out float floorA
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
                   , out bool wantSkyRay, out vec3 skyDir, out bool haveSkyProbe, out vec3 skyProbeRad
#endif
                   )
{
    giOn = false;
    EgU = vec3(0.0); EgD = vec3(0.0);
    wfU = 0.0; wfD = 0.0;
    floorA = 0.0;
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
    wantSkyRay = false;
    skyDir = vec3(0.0, 0.0, 1.0);
    haveSkyProbe = false;
    skyProbeRad = vec3(0.0);
#endif
    if (giFrameOn() && (gi.cfg.x & GI_F_ON) != 0u)
    {
        giOn = true;
        floorA = clamp(gi.prm.y, 0.0, 1.0);
        const float giScale = max(gi.prm.x, 0.0);
        if ((gi.cfg.x & GI_F_CACHE) != 0u && giCacheSlots() != 0u)
        {
            EgU = bsGiCacheRead(P, vec3(0.0, 0.0, 1.0), giScale, wfU);
            EgD = bsGiCacheRead(P, vec3(0.0, 0.0, -1.0), giScale, wfD);
            // Vertical surfaces (walls, avatars, hair) populate +-X / +-Y cache buckets rather than +-Z.
            // When either vertical bucket has low coverage, sample one stratified horizontal bucket to fill
            // the missing share before falling back to sky-occluded ambient.
            if (wfU < 0.5 || wfD < 0.5)
            {
                const uint hi = (nh.y + (accum ? frame : 0u)) & 3u;
                const vec3 Nh = hi == 0u ? vec3(1.0, 0.0, 0.0) : hi == 1u ? vec3(-1.0, 0.0, 0.0)
                              : hi == 2u ? vec3(0.0, 1.0, 0.0) : vec3(0.0, -1.0, 0.0);
                float wfH;
                vec3 Eh = bsGiCacheRead(P, Nh, giScale, wfH);
                if (wfH > 0.0)
                {
                    if (wfU < 0.5)
                    {
                        const float wNew = clamp(wfU + (1.0 - wfU) * wfH, 0.0, 1.0);
                        EgU = (EgU * wfU + Eh * ((1.0 - wfU) * wfH)) / max(wNew, 1e-4);
                        wfU = wNew;
                    }
                    if (wfD < 0.5)
                    {
                        const float wNew = clamp(wfD + (1.0 - wfD) * wfH, 0.0, 1.0);
                        EgD = (EgD * wfD + Eh * ((1.0 - wfD) * wfH)) / max(wNew, 1e-4);
                        wfD = wNew;
                    }
                }
            }
            // Single miss-only fallback per cell (<= 4 single-cell hash probes, shared across
            // missing +Z/-Z hemispheres) so moving avatars reuse nearby converged GI without
            // multiplying probe cost on open-air sky volume cells.
            if (wfU < 0.15 || wfD < 0.15)
            {
                float wfF;
                bool spF;
                const vec3 Ef = max(giCacheForwardFallback(P, vec3(0.0, 0.0, 1.0), linfo.cam_pos.xyz, vec3(0.0), 0.0, wfF, spF), vec3(0.0)) * giScale;
                if (wfF > 0.0)
                {
                    if (wfU < 0.15)
                    {
                        const float tot = wfU + wfF;
                        EgU = (EgU * wfU + Ef * wfF) / tot;
                        wfU = min(tot, 1.0);
                    }
                    if (wfD < 0.15)
                    {
                        const float tot = wfD + wfF;
                        EgD = (EgD * wfD + Ef * wfF) / tot;
                        wfD = min(tot, 1.0);
                    }
                }
            }
        }
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
        if ((bs.flags.y & BSF_TRACE) != 0u && (wfU < 0.15 || wfD < 0.15))
        {
            const uint f = accum ? frame : 0u;
            const float u1 = float((nh.y + f * 0xC13FA9A9u) >> 8u) * (1.0 / 16777216.0);
            const float u2 = float((nh.z + f * 0x91E10DA5u) >> 8u) * (1.0 / 16777216.0);
            const float phi = 6.2831853 * u1;
            // Uniform upper-hemisphere elevation (not zenith-concentrated sqrt(u2)) so surrounding
            // walls and buildings occlude cache-miss rays proportionally to solid angle.
            const float cosT = clamp(u2, 0.02, 1.0);
            const float sinT = sqrt(max(1.0 - cosT * cosT, 0.0));
            skyDir = vec3(sinT * cos(phi), sinT * sin(phi), cosT);
            wantSkyRay = true;
        }
#endif
    }
    // (uniform sky ambient only: no redundant atmosScatterHaze per cell)
    const vec3 au = atmosAmbientTerm(vec3(0.0, 0.0, 1.0));
    const vec3 ad = atmosAmbientTerm(vec3(0.0, 0.0, -1.0));
    Eu = au; Ed = ad;
    if ((bs.flags.y & BSF_PROBES) != 0u)
    {
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
        const bool wantSkyRad = wantSkyRay && (gi.cfg.x & GI_F_MISS_PROBES) != 0u;
        bsSampleProbesDual(P, au, ad, wantSkyRad, skyDir, Eu, Ed, haveSkyProbe, skyProbeRad);
#else
        bool dummyHave;
        vec3 dummyRad;
        bsSampleProbesDual(P, au, ad, false, vec3(0.0, 0.0, 1.0), Eu, Ed, dummyHave, dummyRad);
#endif
    }
    if (atmosClassic())
    {
        // Volume SH stores linear HDR alongside bsLocal and GI; convert classic sRGB ambient once here.
        Eu = atmosSrgbToLinear(Eu * 0.9);
        Ed = atmosSrgbToLinear(Ed * 0.9);
    }
}

// THE HISTORY at grid coordinate tc (clean_bs_temporal.h): the previous build's cells, premultiplied by their
// confidence -- the plain trilinear reads divided by the filtered confidence are the confidence-weighted mean, the
// culled cells (0) dropped out. False: the history length that stands for is under BS_HIST_MIN_LEN (a disocclusion) --
// this frame alone. nPrev: that length (frames).
bool bsHistRead(vec3 tc, float aMin, out vec4 hR, out vec4 hG, out vec4 hB, out vec3 hS, out float nPrev)
{
    hR = textureLod(uBsHistR, tc, 0.0); hG = textureLod(uBsHistG, tc, 0.0); hB = textureLod(uBsHistB, tc, 0.0);
    const vec4 s = textureLod(uBsHistSun, tc, 0.0);
    nPrev = bsHistLenOf(s.a, aMin);
    hS = vec3(0.0);
    if (!(nPrev >= BS_HIST_MIN_LEN)) { nPrev = 0.0; return false; }   // (NaN fails the test)
    const float iw = 1.0 / s.a;
    hR *= iw; hG *= iw; hB *= iw; hS = s.rgb * iw;
    if (any(isnan(hR)) || any(isnan(hG)) || any(isnan(hB)) || any(isnan(hS))
        || any(isinf(hR)) || any(isinf(hG)) || any(isinf(hB)) || any(isinf(hS))) { nPrev = 0.0; return false; }
    return true;
}

// The world point at view depth vz on the main view's ray through grid uv (camera-relative ray set-up: the near
// plane (reversed-Z 1) and mid depth through the inverse view-projection, so an ORTHOGRAPHIC view's parallel rays
// start on its image plane; a perspective ray passes the camera -- #1678: the split runs there).
vec3 bsViewPoint(vec2 uv, float vz)
{
    const vec4 h0 = bs.ivp * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
    const vec4 h1 = bs.ivp * vec4(uv * 2.0 - 1.0, 0.5, 1.0);
    const vec3 o = abs(h0.w) > 1e-12 ? h0.xyz / h0.w : vec3(0.0);
    vec3 d = (abs(h1.w) > 1e-12 ? h1.xyz / h1.w : o + bs.fwd.xyz) - o;
    d = dot(d, d) > 1e-20 ? normalize(d) : bs.fwd.xyz;
    const float df = max(dot(d, bs.fwd.xyz), 1e-4);
    const float of = dot(o, bs.fwd.xyz);   // (the ray origin's view depth: ~the near distance, any projection)
    return bs.cam.xyz + o + d * ((vz - of) / df);
}

void main()
{
    const uvec2 fp = uvec2(gl_FragCoord.xy);
    const uint W = uint(bs.grid.x + 0.5), H = uint(bs.grid.y + 0.5), D = uint(bs.grid.z + 0.5);
    const uint k = (fp.y / H) * max(bs.tile.x, 1u) + fp.x / W;
    if (k >= D || fp.x / W >= max(bs.tile.x, 1u)) return;
    const ivec3 cell = ivec3(int(fp.x % W), int(fp.y % H), int(k));
    // OPAQUE + FRONT-Z INTERVAL CULL: read the column's precomputed 3x3 farthest opaque view depth
    // and nearest alpha view depth (uBsColFar.rg, written once per (x, y) column by stage A0).
    const float zNear = bsSliceDepth(float(k) / float(D));
    const vec2 colZ = texelFetch(uBsColFar, cell.xy, 0).rg;
    const float zo = colZ.x;
    const float zAlphaMin = colZ.y;
    const bool frontCulled = (zAlphaMin > 0.0) && (bsSliceDepth((float(k) + 2.0) / float(D)) < zAlphaMin);
    if (zo < 0.0 || frontCulled || zNear > zo)
    {
        const float zPrev = k > 0u ? bsSliceDepth((float(k) - 1.0) / float(D)) : 0.0;
        if (zo < 0.0 || frontCulled || (k > 0u && zPrev > zo))
        {   // (empty alpha column, empty front air, or one full slice past opaque depth: trilinear never reaches this cell)
            imageStore(uBsOutShR, cell, vec4(0.0)); imageStore(uBsOutShG, cell, vec4(0.0));
            imageStore(uBsOutShB, cell, vec4(0.0)); imageStore(uBsOutSun, cell, vec4(0.0));
            return;
        }
    }
    const vec2 rs = vec2(float(bs.flags.w & 0xFFFFu), float(bs.flags.w >> 16u));
    const vec2 uv = (vec2(cell.xy) + 0.5) / vec2(W, H);
    // THE JITTER (header): with history on, this frame's point inside the cell -- xy across its footprint, z through its
    // slice -- and a per-frame disc-noise position; history off (bs.knobs.z 1): the centre, the hashed constant noise.
    const float aMin = clamp(bs.knobs.z, 0.0, 1.0);
    const bool accum = aMin < 1.0;
    const uvec3 nh = bsCellHash(cell);
    const uint frame = bs.flags.z;
    vec3 jit = vec3(0.5);
    if (accum) jit = vec3(bsJitterAxis(nh.x, frame, BS_JIT_X), bsJitterAxis(nh.y, frame, BS_JIT_Y), bsJitterAxis(nh.z, frame, BS_JIT_Z));
    const vec2 uvj = (vec2(cell.xy) + jit.xy) / vec2(W, H);
    g_bs_xy = uvj * rs;
    {
        // (#1678: no screen-lattice structure; accumulating: a fresh position every frame, so the disc converges)
        const uvec3 fh = accum ? bsCellHash(ivec3(cell.xy, cell.z + int(D) * int(frame & 1023u) + 1)) : nh;
        g_bs_noise = vec2(float(fh.y & 0xFFFu), float(fh.z & 0xFFFu));
    }
    const float zMid = bsSliceDepth((float(k) + 0.5) / float(D));
    float vz = zMid;                                              // (the centre: the tail, the reprojection)
    float vzj = bsSliceDepth((float(k) + jit.z) / float(D));      // (the jittered point: the lighting)
    if (zNear > zo)
    {
        vz = max(zo - 0.02, 0.0);   // (the first one behind: the point just in front of the surface)
        vzj = vz;
    }
    else vzj = min(vzj, max(zo - 0.02, zNear));   // (a slice the surface cuts: its jitter stays in front of it)
    const vec3 Pc = bsViewPoint(uv, vz);
    const vec3 P = accum ? bsViewPoint(uvj, vzj) : Pc;

    // SUN / MOON (uniform sunlit term directly: no unused atmosScatterHaze per cell)
    const vec3 L = atmosLightDir();
    vec3 sunlit = ssr.atmos_k[5].rgb;
    if (atmosClassic()) sunlit = atmosSrgbToLinear(sunlit * (1.35 * 0.7));
    float vis = 1.0;
    vec3 tint = vec3(1.0);
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
    bool needSunRay = false;
    float sunFade = 0.0, sunCloud = 1.0;
    if (L.z > -0.2)
        vis = bsSunShadowT(P, L, accum, tint, needSunRay, sunFade, sunCloud);
#else
    if (L.z > -0.2)
        vis = bsSunShadowT(P, L, accum, tint);
#endif

    // LOCAL LIGHTS + AMBIENT SETUP
    vec4 shR = vec4(0.0), shG = vec4(0.0), shB = vec4(0.0);
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
    bool needLocalRay = false, localIsPoint = false;
    vec3 localDir = vec3(0.0, 0.0, 1.0), localFixP = vec3(0.0), localPickE = vec3(0.0), localPickL = vec3(0.0);
    float localTmax = 0.0, localSumW = 0.0;
    if ((bs.flags.y & BSF_LOCAL) != 0u && !litDbg(LDBG_NO_LOCAL))
        bsLocal(P, cell, shR, shG, shB, needLocalRay, localDir, localTmax, localIsPoint, localFixP, localPickE, localPickL, localSumW);
    vec3 Eu, Ed, EgU, EgD, skyDir, skyProbeRad;
    float wfU, wfD, floorA;
    bool giOn, wantSkyRay, haveSkyProbe;
    bsAmbientPrep(P, nh, frame, accum, Eu, Ed, giOn, EgU, EgD, wfU, wfD, floorA,
                  wantSkyRay, skyDir, haveSkyProbe, skyProbeRad);

    // Unified single ray-query loop for sun, picked local light, and sky occlusion (1 traversal
    // site instead of 4 inlined ray queries). Sun and local-light rays trace RT_MASK_SHADOW with
    // solid-core mover blend filtering (mode 3) so opaque avatars and solid hair cores shadow
    // rear/side lights (preventing bleed-through onto front alpha hair tips) without feathered
    // wisps self-darkening layered hair; RT_WALK_FIXTURE skips enclosing lamp prims. Sky occlusion
    // keeps RT_MASK_WORLD_BLOCK with mode 1 (skip all mover blend casters).
    float localVis = 1.0;
    float occSky = 1.0;
    if (needSunRay || needLocalRay || wantSkyRay)
    {
        const float fixMax = float((linfo.fwd.w >> 8u) & 0x3FFFFFu) * 0.001;
        rt_blend_parity = (rtBlendOpts() & 1u) != 0u;
        for (uint pass = 0u; pass < 3u; ++pass)
        {
            const bool runPass = (pass == 0u) ? needSunRay
                               : (pass == 1u) ? needLocalRay
                               : wantSkyRay;
            if (!runPass) continue;
            const vec3 rdir = (pass == 0u) ? L : (pass == 1u) ? localDir : skyDir;
            const float rtmax = (pass == 0u) ? ssr.shadow_clip.w
                              : (pass == 1u) ? localTmax
                              : max(gi.prm.z, 32.0);
            rt_fix_on = (pass == 1u) && localIsPoint && fixMax > 0.0;
            rt_fix_P = localFixP;
            rt_fix_max = fixMax;
            // Use solid-core mover blend filtering (mode 3) for sky occlusion too so cold GI cells
            // near avatars do not shoot through opaque heads or solid hair cores into open sky.
            g_bs_mover_filter = 3u;
            if (pass < 2u) rtFacingCullSet(ssr.foliage_rt);
            const uint rmask = RT_MASK_SHADOW;
            const float hitVis = rtVisTrace(P, rdir, rtmax, rmask, RT_WALK_GREY).x;
            if (pass < 2u) rtFoliageEnd();
            rt_fix_on = false;
            if (pass == 0u) vis = mix(hitVis, 1.0, sunFade) * sunCloud;
            else if (pass == 1u) localVis = hitVis;
            else occSky = hitVis;
        }
        g_bs_mover_filter = 1u;
        rt_blend_parity = false;
    }
    if (needLocalRay && localVis > 0.0)
    {
        const vec3 Elit = localPickE * (localSumW * localVis);
        shR += bsShDelta(Elit.r, localPickL); shG += bsShDelta(Elit.g, localPickL); shB += bsShDelta(Elit.b, localPickL);
    }
    if (giOn)
    {
        const float giScale = max(gi.prm.x, 0.0);
        vec3 missU = Eu * (occSky * min(giScale, 1.0));
        vec3 missD = Ed * (occSky * 0.25 * min(giScale, 1.0));
        if (wantSkyRay)
        {
            if (occSky > 0.5)
            {
                // Match opaque giShadeMiss chromatic adaptation while capping directional probe radiance
                // by diffuse probe irradiance Eu so a single zenith ray cannot spike or tint alpha hair cyan.
                vec3 skyE = haveSkyProbe ? min(max(skyProbeRad, vec3(0.0)) * giScale, Eu * min(giScale, 1.0))
                                         : max(cmOn() ? physkyRolloff(cmMissSky(P, skyDir)) : skyColor(skyDir), vec3(0.0)) * giScale;
                {
                    const float sy = dot(skyE, vec3(0.2126, 0.7152, 0.0722));
                    if (sy > 1e-6)
                    {
                        const float cold = clamp((max(skyE.b, skyE.g) - skyE.r) / max(sy, 1e-4), 0.0, 1.0);
                        skyE = mix(vec3(sy), skyE, mix(0.68, 0.28, cold));
                    }
                }
                missU = skyE;
                missD = skyE * 0.2;
            }
            else
            {
                missU = vec3(0.0);
                missD = vec3(0.0);
            }
        }
        const float floorK = floorA * min(giScale, 1.0);
        const float wU = smoothstep(0.0, 0.15, wfU);
        const float wD = smoothstep(0.0, 0.15, wfD);
        Eu = max(mix(missU, EgU, wU), Eu * floorK);
        Ed = max(mix(missD, EgD, wD), Ed * floorK);
    }
#else
    if ((bs.flags.y & BSF_LOCAL) != 0u && !litDbg(LDBG_NO_LOCAL))
        bsLocal(P, cell, shR, shG, shB);
    vec3 Eu, Ed, EgU, EgD;
    float wfU, wfD, floorA;
    bool giOn;
    bsAmbientPrep(P, nh, frame, accum, Eu, Ed, giOn, EgU, EgD, wfU, wfD, floorA);
    if (giOn)
    {
        const float wU = smoothstep(0.0, 0.15, wfU);
        const float wD = smoothstep(0.0, 0.15, wfD);
        Eu = max(mix(Eu, EgU, wU), Eu * floorA);
        Ed = max(mix(Ed, EgD, wD), Ed * floorA);
    }
#endif
    vec4 sun = vec4(sunlit * tint * vis, vis);
    shR += bsShVertical(Eu.r, Ed.r); shG += bsShVertical(Eu.g, Ed.g); shB += bsShVertical(Eu.b, Ed.b);

    // TEMPORAL (header; clean_bs_temporal.h): the cell CENTRE's reprojected position in the previous build, its valid
    // cells only; cell 3's alpha carries the history length
    float nPrev = 0.0;
    if (accum && (bs.flags.y & BSF_HISTORY) != 0u)
    {
        const vec3 rel = Pc - bs.cam.xyz;
        const vec4 pc4 = bs.pvp * vec4(rel, 1.0);
        const float pvz = dot(rel, bs.pfwd.xyz) + bs.pfwd.w;
        if (pc4.w > 1e-4 && pvz > 0.0)
        {
            const vec2 puv = pc4.xy / pc4.w * 0.5 + 0.5;
            const float pw = log(max(pvz, bs.cam.w) / bs.cam.w) / max(bs.fwd.w, 1e-4);
            vec4 hR, hG, hB;
            vec3 hS;
            if (all(greaterThanEqual(puv, vec2(0.0))) && all(lessThanEqual(puv, vec2(1.0))) && pw <= 1.0
                && bsHistRead(vec3(puv, clamp(pw, 0.0, 1.0)), aMin, hR, hG, hB, hS, nPrev))
            {
                const float a = bsTemporalAlpha(nPrev, aMin);
                shR = mix(hR, shR, a); shG = mix(hG, shG, a); shB = mix(hB, shB, a);
                sun.rgb = mix(hS, sun.rgb, a);
            }
        }
    }
    // (stored premultiplied by the confidence, cell 3's alpha: > 0 for every lit cell -- bsVolumeRead divides)
    const float aW = accum ? aMin : 1.0;
    const float conf = bsConfidence(bsHistLenNext(nPrev, aW), aW);
    const vec4 lim = vec4(60000.0);
    imageStore(uBsOutShR, cell, clamp(shR, -lim, lim) * conf);
    imageStore(uBsOutShG, cell, clamp(shG, -lim, lim) * conf);
    imageStore(uBsOutShB, cell, clamp(shB, -lim, lim) * conf);
    imageStore(uBsOutSun, cell, vec4(clamp(sun.rgb, vec3(0.0), lim.rgb) * conf, conf));

    // THE TAIL (offset, slope): evaluated once at Pc via bsTailPrep, then applied as affine map
    vec3 O = vec3(0.0), S = vec3(1.0);
    if ((bs.flags.y & BSF_POST) != 0u)
    {
        bsTailPrep(Pc);
        vec3 t[2];
        for (int i = 0; i < 2; ++i) t[i] = bsTail(vec3(float(i)), Pc);
        O = t[0];
        S = t[1] - t[0];
    }
    imageStore(uBsOutPostO, cell, vec4(clamp(O, vec3(-60000.0), vec3(60000.0)), 1.0));
    imageStore(uBsOutPostS, cell, vec4(clamp(S, vec3(-60000.0), vec3(60000.0)), 1.0));
}
