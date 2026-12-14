#version 450
#extension GL_GOOGLE_include_directive : require
// vkclean - distant horizon shared-mask foliage impostor vertex shader.
// Generates 3 crossed vertical quads (18 verts) per clustered HorizonFoliageCard from gl_VertexIndex.

#include "clean_frame_info.glsl"
#include "clean_horizon_common.glsl"

layout(set = 2, binding = 0) readonly buffer Regions      { HorizonRegionGpu  regions[]; };
layout(set = 2, binding = 6) readonly buffer FoliageCards { HorizonFoliageCard cards[]; };

layout(push_constant) uniform HorizonDrawPush {
    mat4 view_proj_rel;
    vec4 cam_origin_far;  // xyz cam_origin, w = live_far
    vec4 cam_fwd_hfar;    // xyz cam_fwd, w = horizon_far
    vec4 misc;            // x = debug_mode, y = band_m, z = pullback_m, w = textures_enabled
} pc;

layout(location = 0) out vec3 v_rel;
layout(location = 1) out vec3 v_bent_normal;
layout(location = 2) out vec4 v_albedo_ao;
layout(location = 3) out vec2 v_mask_uv;
layout(location = 4) out vec4 v_cur_clip;
layout(location = 5) out vec4 v_prev_clip;

vec3 srgbToLin(vec3 c)
{
    return mix(c * (1.0 / 12.92), pow((c + 0.055) * (1.0 / 1.055), vec3(2.4)), step(vec3(0.04045), c));
}

void main()
{
    const HorizonRegionGpu r = regions[uint(gl_InstanceIndex)];
    const uint cardLocal = uint(gl_VertexIndex) / 18u;
    const uint vInCard   = uint(gl_VertexIndex) % 18u;
    const uint quadIdx   = vInCard / 6u;     // 0, 1, 2 (0, 60, 120 deg)
    const uint triV      = vInCard % 6u;     // 0..5

    const HorizonFoliageCard card = cards[r.lod_vert_base.w + cardLocal];
    const float cx = float(card.data.x & 0xFFFFu) * (256.0 / 65535.0);
    const float cy = float(card.data.x >> 16u)    * (256.0 / 65535.0);
    const float cz = r.mesh_z_base + float(card.data.y & 0xFFFFu) * (horizonMeshZSpan(r.flags) / 65535.0);
    const uint  rxry = card.data.y >> 16u;
    const float radXY = max(float(rxry & 0xFFu) * 0.125, 0.75);
    const float halfH = max(float(rxry >> 8u)   * 0.125, 0.75);

    const vec3 srgb = vec3(float(card.data.z & 0xFFu),
                           float((card.data.z >> 8u) & 0xFFu),
                           float((card.data.z >> 16u) & 0xFFu)) * (1.0 / 255.0);
    const uint kind = (card.data.z >> 24u) & 3u;
    const float aoLo = float(card.data.w & 0xFFu) * (1.0 / 255.0);
    const float aoHi = float((card.data.w >> 8u) & 0xFFu) * (1.0 / 255.0);
    const uint seed  = card.data.w >> 16u;

    const vec2 qCorner[6] = vec2[6](
        vec2(-1.0, -1.0), vec2( 1.0, -1.0), vec2( 1.0,  1.0),
        vec2(-1.0, -1.0), vec2( 1.0,  1.0), vec2(-1.0,  1.0)
    );
    const vec2 corner = qCorner[triV];
    const vec2 localUv = corner * 0.5 + 0.5;

    const float baseAngle = float(seed & 1023u) * (3.14159265 / 1024.0);
    const float ang = baseAngle + float(quadIdx) * 1.04719755; // 60 deg steps
    const vec3 right = vec3(cos(ang), sin(ang), 0.0);

    const vec3 centerW = vec3(r.origin_xy + vec2(cx, cy), cz);
    const vec3 offsetW = right * (corner.x * radXY * 1.08) + vec3(0.0, 0.0, corner.y * halfH * 1.05);
    const vec3 world_pos = centerW + offsetW;
    const vec3 rel = world_pos - pc.cam_origin_far.xyz;

    const float dist = length(rel);
    const float live_far = pc.cam_origin_far.w;
    const float pb_weight = 1.0 - smoothstep(live_far + 8.0, live_far + 28.0, dist);
    const vec3 rel_pos = (dist > 1e-3) ? (rel * (1.0 + (pc.misc.z * pb_weight) / dist)) : rel;

    gl_Position = pc.view_proj_rel * vec4(rel_pos, 1.0);
    v_rel = rel;

    // Outward spherical canopy normal (biased upward) for smooth volumetric foliage shading.
    const vec3 nOff = vec3(right.xy * (corner.x * 0.75), corner.y * 0.70 + 0.55);
    v_bent_normal = normalize(nOff);

    // Subtle per-card hue/brightness jitter for natural forest variation.
    const float jitter = 0.90 + 0.20 * fract(float(seed) * 0.0137);
    const float ao = mix(aoLo, aoHi, localUv.y);
    v_albedo_ao = vec4(srgbToLin(clamp(srgb * jitter, 0.0, 1.0)), ao);

    // 2x2 shared foliage mask atlas: 0=broadleaf, 1=conifer, 2=bush, 3=columnar.
    const vec2 tileOrig = vec2(float(kind & 1u), float((kind >> 1u) & 1u)) * 0.5;
    const vec2 flipUv = vec2(((seed + quadIdx) & 1u) != 0u ? (1.0 - localUv.x) : localUv.x, 1.0 - localUv.y);
    v_mask_uv = tileOrig + (0.015 + flipUv * 0.97) * 0.5;

    v_cur_clip  = ssr.views[0].taa_cur_vp  * vec4(rel, 1.0);
    v_prev_clip = ssr.views[0].taa_prev_vp * vec4(rel, 1.0);
}
