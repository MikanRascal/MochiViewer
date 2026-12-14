#version 450
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_nonuniform_qualifier : require
// vkclean - distant horizon Layer 1 terrain + water surface fragment shader.
// Uses Mochi's live EEP atmosLightTerms, weather snow/storm state, horizonWaterMix, and
// adaptive atmosDistanceFade so distant terrain matches live visuals across parcel EEP changes.

#define CLEAN_SKY_LUT
#define CLEAN_HORIZON_WATER_CM
#include "clean_frame_info.glsl"
#include "clean_atmos_common.glsl"
#include "clean_probes_common.glsl"
#include "clean_horizon_common.glsl"

layout(std430, set = 0, binding = 10) readonly buffer HorizonProbes { ProbeHeader phdr; Probe probes[]; };
layout(set = 0, binding = 14) uniform samplerCubeArray uProbeIrradiance;
layout(set = 1, binding = 0) uniform sampler2D uTextures[];
layout(set = 2, binding = 0) readonly buffer Regions { HorizonRegionGpu regions[]; };
layout(set = 2, binding = 1) uniform sampler2DArray uHorizonHeight;
layout(set = 2, binding = 2) uniform sampler2DArray uHorizonAlbedo;
layout(set = 2, binding = 3) uniform HorizonShadowBlock { HorizonShadowUbo sh; };
layout(set = 2, binding = 4) uniform sampler2DShadow uHorizonShadow;

layout(push_constant) uniform HorizonDrawPush {
    mat4 view_proj_rel;
    vec4 cam_origin_far;  // xyz cam_origin, w = live_far
    vec4 cam_fwd_hfar;    // xyz cam_fwd, w = horizon_far
    vec4 misc;            // x = debug_mode, y = band_m, z = pullback_m, w = 0
} pc;

layout(location = 0) in vec3 v_rel;
layout(location = 1) in vec2 v_uv;
layout(location = 2) flat in uint v_region_idx;
layout(location = 3) in vec4 v_cur_clip;
layout(location = 4) in vec4 v_prev_clip;

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec4 outGlow;
#ifdef CLEAN_HORIZON_MOTION
layout(location = 2) out vec2 outMotion;
#endif

float ignHash(vec2 p)
{
    return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
}

float hash21(ivec2 p)
{
    uvec2 u = uvec2(p + ivec2(1 << 19));
    uint h = u.x * 0x8da6b343u + u.y * 0xd8163841u;
    h ^= h >> 16u;
    h *= 0x7feb352du;
    h ^= h >> 15u;
    return float(h & 0xFFFFu) * (1.0 / 65535.0);
}

float valueNoise2D(vec2 p)
{
    const ivec2 i = ivec2(floor(p));
    const vec2 f = fract(p);
    const vec2 u = f * f * (3.0 - 2.0 * f);
    const float a = hash21(i);
    const float b = hash21(i + ivec2(1, 0));
    const float c = hash21(i + ivec2(0, 1));
    const float d = hash21(i + ivec2(1, 1));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

vec3 horizonSkyIrradiance(vec3 N, vec3 amblit)
{
    const bool classic = atmosClassic();
    const bool giOn = ((uint(ssr.foliage_rt.x + 0.5) & 128u) != 0u);
    if (phdr.info.w >= 0.5 && phdr.info.x >= 1.0)
    {
        const Probe p0 = probes[0];
        if (p0.idx.y != 0 && p0.idx.x >= 0)
        {
            const vec3 itx = textureLod(uProbeIrradiance, vec4(N, float(p0.idx.x)), 0.0).rgb;
            if (!any(isnan(itx)) && !any(isinf(itx)))
            {
                if (giOn)
                {
                    // Match clean_surface_light.glsl:372 (GI replaces ambient with hemisphere
                    // sky radiance in both classic and non-classic skies).
                    const vec3 giIrr = classic ? atmosLinearToSrgb(max(itx, vec3(0.0))) : max(itx, vec3(0.0));
                    return max(giIrr, amblit * 0.15);
                }
                if (!classic)
                {
                    const float amb = max(phdr.info.z, p0.params.x);
                    return mix(amblit, itx * amb, min(amb, 1.0));
                }
            }
        }
    }
    return amblit;
}

float sampleHorizonShadow(vec3 world_pos, vec3 N)
{
    if (sh.shadow_params.z <= 0.5) return 1.0;
    const vec3 P = world_pos + N * sh.shadow_params.y;
    const vec4 sc = sh.shadow_vp * vec4(P, 1.0);
    const vec2 uv = sc.xy * 0.5 + 0.5;
    if (uv.x <= 0.002 || uv.x >= 0.998 || uv.y <= 0.002 || uv.y >= 0.998 || sc.z <= 0.0 || sc.z >= 1.0)
        return 1.0;
    const float texel = sh.shadow_params.x;
    float sum = 0.0;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            sum += texture(uHorizonShadow, vec3(uv + vec2(dx, dy) * texel, sc.z));
    return sum * (1.0 / 9.0);
}

void main()
{
    const float r = length(v_rel);
    const float live_far = pc.cam_origin_far.w;
    const float band = pc.misc.y;

    // Radial Live-Sphere Mask: reach full opacity slightly inside live_far so outer live patch
    // edges never expose gaps while mDepth early-Z rejects pixels covered by live terrain.
    const float fade_end   = max(live_far - max(band * 0.5, 4.0), 24.0);
    const float fade_start = max(fade_end - max(band, 6.0), 12.0);
    if (r < fade_start)
        discard;
    if (r < fade_end)
    {
        const float alpha = clamp((r - fade_start) / max(fade_end - fade_start, 1e-3), 0.0, 1.0);
        if (ignHash(gl_FragCoord.xy) > alpha)
            discard;
    }

    const HorizonRegionGpu reg = regions[v_region_idx];
    const float layer = float(reg.layer_index);
    const vec3 world_pos = pc.cam_origin_far.xyz + v_rel;

    // Finite-difference normal from the 129x129 R16 heightfield (2 m spacing).
    const vec2 h_uv = (v_uv * 128.0 + 0.5) / 129.0;
    const float step_uv = 1.0 / 129.0;
    const float h_span = reg.terrain_max_z - reg.terrain_min_z;
    const float hL = textureLod(uHorizonHeight, vec3(vec2(max(h_uv.x - step_uv, 0.5 / 129.0), h_uv.y), layer), 0.0).r;
    const float hR = textureLod(uHorizonHeight, vec3(vec2(min(h_uv.x + step_uv, 128.5 / 129.0), h_uv.y), layer), 0.0).r;
    const float hD = textureLod(uHorizonHeight, vec3(vec2(h_uv.x, max(h_uv.y - step_uv, 0.5 / 129.0)), layer), 0.0).r;
    const float hU = textureLod(uHorizonHeight, vec3(vec2(h_uv.x, min(h_uv.y + step_uv, 128.5 / 129.0)), layer), 0.0).r;
    const float hC = textureLod(uHorizonHeight, vec3(h_uv, layer), 0.0).r;
    const float raw_z = reg.terrain_min_z + hC * h_span;

    vec3 N = normalize(vec3(-(hR - hL) * h_span * 0.25, -(hU - hD) * h_span * 0.25, 1.0));
    // clean_terrain_bake.comp stores baked PBR ORM occlusion in .a (1.0 on legacy splat terrain);
    // live PBR terrain also scales dielectric diffuse by 0.96 (1 - F0).
    const vec4 alb_ao = texture(uHorizonAlbedo, vec3(v_uv, layer));
    vec3 albedo = alb_ao.rgb * 0.96;
    float terr_ao = clamp(alb_ao.a, 0.25, 1.0);

    const bool submerged = ((reg.flags & HRZN_FLAG_WATER) != 0u && raw_z < reg.water_height);
    const float snow = clamp(ssr.weather[5].x, 0.0, 1.0);

    // Band-limited world-space turf micro-detail across [live_far, live_far + 170 m] bridges the
    // 0.25 m -> 2.0 m texel-frequency step across 16x16 m live terrain patch boundaries without shimmer.
    const float detail_dist = (!submerged ? (1.0 - snow * 0.8) : 0.0)
                            * (1.0 - smoothstep(live_far + 16.0, live_far + 170.0, r));
    const float fw = max(fwidth(world_pos.x), fwidth(world_pos.y));
    if (detail_dist > 1e-3)
    {
        const float wFine   = detail_dist * (1.0 - smoothstep(0.22, 0.65, fw));
        const float wCoarse = detail_dist * (1.0 - smoothstep(0.70, 2.00, fw));
        if (wFine + wCoarse > 1e-3)
        {
            const float n1  = valueNoise2D(world_pos.xy * 2.1);
            const float g1x = valueNoise2D((world_pos.xy + vec2(0.18, 0.0)) * 2.1) - n1;
            const float g1y = valueNoise2D((world_pos.xy + vec2(0.0, 0.18)) * 2.1) - n1;
            const float n2  = valueNoise2D(world_pos.xy * 0.68 + vec2(19.3, 41.7));
            const float micro = (n1 - 0.5) * wFine + (n2 - 0.5) * 0.65 * wCoarse;
            albedo  *= (1.0 + micro * 0.10);
            terr_ao  = clamp(terr_ao * (1.0 + micro * 0.08), 0.20, 1.0);
            N = normalize(vec3(N.x - g1x * (0.32 * wFine), N.y - g1y * (0.32 * wFine), N.z));
        }
    }

    // Subtle depth darkening on submerged seabed (real animated g_water + void ocean renders on top).
    if (submerged)
    {
        const float sub = clamp((reg.water_height - raw_z) * 0.08, 0.0, 0.75);
        albedo = mix(albedo, vec3(0.03, 0.08, 0.11), sub);
    }

    // Global weather snow coherence (ssr.weather[5].x = snow cover 0..1).
    if (snow > 0.0 && !submerged)
    {
        const float up = smoothstep(0.55, 0.85, N.z);
        albedo = mix(albedo, vec3(0.76, 0.80, 0.86), snow * up * 0.85);
    }

    if (pc.misc.x > 0.5 && pc.misc.x < 1.5)
    {
        const vec3 tint = (r < 768.0) ? vec3(0.2, 0.9, 0.3)
                        : (r < 1792.0) ? vec3(0.95, 0.8, 0.2) : vec3(0.9, 0.3, 0.2);
        albedo = mix(albedo, tint, 0.45);
    }

    vec3 sunlit, amblit, hAdd, hAtt;
    atmosLightTerms(v_rel, N, sunlit, amblit, hAdd, hAtt);
    const float ndl = max(dot(N, atmosLightDir()), 0.0);
    const float shVis = (ndl > 1e-4) ? sampleHorizonShadow(world_pos, N) : 0.0;
    const vec3 irr = horizonSkyIrradiance(N, amblit);
    vec3 light;
    if (atmosClassic())
    {
        const float da = pow(ndl, 1.2);
        const vec3 sun_contrib = vec3(min(da, shVis));
        light = atmosSrgbToLinear(irr * terr_ao * 0.9 + atmosLinearToSrgb(sun_contrib) * (sunlit * 1.35) * 0.7);
    }
    else
    {
        light = irr * terr_ao + min(ndl, shVis) * sunlit;
    }
    vec3 lin = albedo * light;
    // When physical-sky camera medium is active, clean_medium_apply.comp runs after g_horizon
    // on all depth > 0 pixels and applies aerial perspective + atmosDistanceFade identically
    // to live deferred terrain; skip inline haze/fade here to avoid double-fogging.
    const bool cmActive = (ssr.physky[4].w > 0.5 && ssr.haze_mode.x > 0.5);
    if (!cmActive)
    {
        lin = atmosApplyRay(lin, hAdd, hAtt);
        lin = atmosDistanceFade(lin, world_pos, pc.cam_origin_far.xyz,
                                vec4(pc.cam_fwd_hfar.xyz, 0.0), live_far, hAdd, hAtt);
    }

    outColor = vec4(lin, 1.0);
    outGlow  = vec4(0.0);
#ifdef CLEAN_HORIZON_MOTION
    vec2 mv = vec2(0.0);
    if (v_cur_clip.w > 1e-6 && v_prev_clip.w > 1e-6)
    {
        const vec2 cur_uv  = v_cur_clip.xy  / v_cur_clip.w  * 0.5 + 0.5;
        const vec2 prev_uv = v_prev_clip.xy / v_prev_clip.w * 0.5 + 0.5;
        mv = cur_uv - prev_uv;
    }
    outMotion = mv;
#endif
}
