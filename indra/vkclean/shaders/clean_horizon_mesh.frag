#version 450
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_nonuniform_qualifier : require
// vkclean - distant horizon Layer 2 static architecture proxy fragment shader.
// Samples per-region BC1 16x8 compressed tile atlas (mip-clamped, zero bleed) with
// vertex-color fallback, live EEP lighting, distant shadows, snow, and physical-sky medium.

#define CLEAN_SKY_LUT
#define CLEAN_HORIZON_WATER_CM
#include "clean_frame_info.glsl"
#include "clean_atmos_common.glsl"
#include "clean_probes_common.glsl"
#include "clean_horizon_common.glsl"

layout(std430, set = 0, binding = 10) readonly buffer HorizonProbes { ProbeHeader phdr; Probe probes[]; };
layout(set = 0, binding = 14) uniform samplerCubeArray uProbeIrradiance;
layout(set = 1, binding = 0) uniform sampler2D uTextures[];
layout(set = 2, binding = 3) uniform HorizonShadowBlock { HorizonShadowUbo sh; };
layout(set = 2, binding = 4) uniform sampler2DShadow uHorizonShadow;
layout(set = 2, binding = 5) uniform sampler2DArray uHorizonAtlas;

layout(push_constant) uniform HorizonDrawPush {
    mat4 view_proj_rel;
    vec4 cam_origin_far;
    vec4 cam_fwd_hfar;
    vec4 misc;            // x = debug_mode, y = band_m, z = pullback_m, w = textures_enabled
} pc;

layout(location = 0) in vec3 v_rel;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec4 v_albedo_ao;
layout(location = 3) in vec3 v_emissive;
layout(location = 4) in vec4 v_cur_clip;
layout(location = 5) in vec4 v_prev_clip;
layout(location = 6) in vec2 v_uv;
layout(location = 7) flat in uvec2 v_tile_layer;

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec4 outGlow;
#ifdef CLEAN_HORIZON_MOTION
layout(location = 2) out vec2 outMotion;
#endif

float ignHash(vec2 p)
{
    return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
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

    // Complete Layer 2 fade-in slightly inside live_far so early-culled 10 m road segments never
    // leave a dithered green gap; live depth in mDepth still hides proxies behind live objects.
    const float fade_end   = max(live_far - max(band * 0.65, 5.0), 24.0);
    const float fade_start = max(fade_end - max(band * 1.35, 10.0), 12.0);
    if (r < fade_start)
        discard;
    if (r < fade_end)
    {
        const float alpha = clamp((r - fade_start) / max(fade_end - fade_start, 1e-3), 0.0, 1.0);
        if (ignHash(gl_FragCoord.xy) > alpha)
            discard;
    }

    const vec3 N = normalize(gl_FrontFacing ? v_normal : -v_normal);
    const vec3 world_pos = pc.cam_origin_far.xyz + v_rel;
    vec3 albedo = v_albedo_ao.rgb;
    const float sky_ao = v_albedo_ao.a;

    // Sample per-region 512x256 BC1 material tile atlas (16x8 tiles of 32x32, 4 mips)
    // with per-mip half-texel inset so wrapped UVs never bleed across neighbor tiles.
    const uint tileId = v_tile_layer.x;
    if (pc.misc.w > 0.5 && tileId < 128u)
    {
        const vec2 dx = dFdx(v_uv) * 32.0;
        const vec2 dy = dFdy(v_uv) * 32.0;
        const float rho = max(length(dx), length(dy));
        const float lod = clamp(log2(max(rho, 1.0)), 0.0, 3.0);
        const float inset = 0.5 * exp2(lod) * (1.0 / 32.0);
        const vec2 localUv = inset + fract(v_uv) * (1.0 - 2.0 * inset);
        const vec2 tileOrigin = vec2(float(tileId & 15u), float(tileId >> 4u));
        const vec2 atlasUv = (tileOrigin + localUv) * vec2(1.0 / 16.0, 1.0 / 8.0);
        albedo = textureLod(uHorizonAtlas, vec3(atlasUv, float(v_tile_layer.y)), lod).rgb;
    }

    const float snow = clamp(ssr.weather[5].x, 0.0, 1.0);
    if (snow > 0.0)
    {
        const float up = smoothstep(0.60, 0.88, N.z);
        albedo = mix(albedo, vec3(0.76, 0.80, 0.86), snow * up * 0.85);
    }

    if (pc.misc.x > 0.5 && pc.misc.x < 1.5)
    {
        const vec3 tint = (r < 650.0) ? vec3(0.2, 0.95, 0.4)
                        : (r < 1500.0) ? vec3(0.95, 0.85, 0.2) : vec3(0.95, 0.3, 0.25);
        albedo = mix(albedo, tint, 0.45);
    }

    vec3 sunlit, amblit, hAdd, hAtt;
    atmosLightTerms(v_rel, N, sunlit, amblit, hAdd, hAtt);
    const float ndl = max(dot(N, atmosLightDir()), 0.0);
    const float shVis = (ndl > 1e-4) ? sampleHorizonShadow(world_pos, N) : 0.0;
    const vec3 emis = v_emissive * atmosHdrScale();
    const vec3 irr = horizonSkyIrradiance(N, amblit);
    vec3 light;
    if (atmosClassic())
    {
        const float da = pow(ndl, 1.2);
        const vec3 sun_contrib = vec3(min(da, shVis));
        light = atmosSrgbToLinear(irr * sky_ao * 0.9 + atmosLinearToSrgb(sun_contrib) * (sunlit * 1.35) * 0.7);
    }
    else
    {
        light = irr * sky_ao + min(ndl, shVis) * sunlit;
    }
    vec3 lin = albedo * light + emis;
    const float keep = atmosDistanceFadeKeep(world_pos, pc.cam_origin_far.xyz, pc.cam_fwd_hfar.xyz, live_far);
    const bool cmActive = (ssr.physky[4].w > 0.5 && ssr.haze_mode.x > 0.5);
    if (!cmActive)
    {
        lin = atmosApplyRay(lin, hAdd, hAtt);
        lin = atmosDistanceFade(lin, world_pos, pc.cam_origin_far.xyz,
                                vec4(pc.cam_fwd_hfar.xyz, 0.0), live_far, hAdd, hAtt);
    }

    outColor = vec4(lin, 1.0);
    const vec3 bloom_emis = max(emis - vec3(0.55 * atmosHdrScale()), vec3(0.0));
    outGlow  = vec4(bloom_emis * (0.25 * keep), 0.0);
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
