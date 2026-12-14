#version 450
#extension GL_GOOGLE_include_directive : require
// vkclean - distant horizon Layer 2 static architecture proxy vertex shader.
// Reads 24-byte HorizonVertex stream with fixed-point UVs and compressed atlas tile index.

#include "clean_frame_info.glsl"
#include "clean_horizon_common.glsl"

layout(location = 0) in uvec4 a_pos_nrm;    // R16G16B16A16_UINT: xyz quantized pos, w packed oct normal
layout(location = 1) in vec4  a_col_ao;     // R8G8B8A8_UNORM: rgb sRGB fallback albedo, a = sky-visibility AO
layout(location = 2) in uvec4 a_emis_rgbe;  // R8G8B8A8_UINT: RGBE shared-exponent HDR emissive
layout(location = 3) in ivec2 a_uv;         // R16G16_SINT: fixed-point UV (1/512)
layout(location = 4) in uvec4 a_tile_flags; // R8G8B8A8_UINT: x = tile_id (0..127, 255=untextured)

layout(set = 2, binding = 0) readonly buffer Regions { HorizonRegionGpu regions[]; };

layout(push_constant) uniform HorizonDrawPush {
    mat4 view_proj_rel;
    vec4 cam_origin_far;  // xyz cam_origin, w = live_far
    vec4 cam_fwd_hfar;    // xyz cam_fwd, w = horizon_far
    vec4 misc;            // x = debug_mode, y = band_m, z = pullback_m, w = textures_enabled
} pc;

layout(location = 0) out vec3 v_rel;
layout(location = 1) out vec3 v_normal;
layout(location = 2) out vec4 v_albedo_ao;
layout(location = 3) out vec3 v_emissive;
layout(location = 4) out vec4 v_cur_clip;
layout(location = 5) out vec4 v_prev_clip;
layout(location = 6) out vec2 v_uv;
layout(location = 7) flat out uvec2 v_tile_layer; // x = tile_id, y = region layer_index (or 0xFFFFFFFF if no atlas)

vec3 decodeOct8(uint packed)
{
    const int ix = int(bitfieldExtract(packed, 0, 8));
    const int iy = int(bitfieldExtract(packed, 8, 8));
    vec2 e = clamp(vec2(float(ix), float(iy)) * (1.0 / 127.0), -1.0, 1.0);
    vec3 v = vec3(e.x, e.y, 1.0 - abs(e.x) - abs(e.y));
    if (v.z < 0.0)
    {
        v.xy = (1.0 - abs(v.yx)) * vec2(v.x >= 0.0 ? 1.0 : -1.0, v.y >= 0.0 ? 1.0 : -1.0);
    }
    return normalize(v);
}

vec3 unpackRgbe(uvec4 rgbe)
{
    if (rgbe.a == 0u) return vec3(0.0);
    const float scale = exp2(float(int(rgbe.a) - 128)) * (1.0 / 255.0);
    return vec3(rgbe.rgb) * scale;
}

vec3 srgbToLin(vec3 c)
{
    return mix(c * (1.0 / 12.92), pow((c + 0.055) * (1.0 / 1.055), vec3(2.4)), step(vec3(0.04045), c));
}

void main()
{
    const HorizonRegionGpu r = regions[uint(gl_InstanceIndex)];
    const vec3 uvw = vec3(a_pos_nrm.xyz) * (1.0 / 65535.0);
    const vec3 world_pos = vec3(r.origin_xy + uvw.xy * 256.0, r.mesh_z_base + uvw.z * horizonMeshZSpan(r.flags));
    const vec3 rel = world_pos - pc.cam_origin_far.xyz;

    // Keep exact Euclidean relative depth across all Layer 2 vertices (never apply per-vertex
    // height-above-terrain pull-forward, which inverts depth ordering between stacked flat
    // surfaces such as tennis courts over roofs or asphalt over concrete roadbeds).
    const float dist = length(rel);
    const float live_far = pc.cam_origin_far.w;
    const float pb_weight = 1.0 - smoothstep(live_far - 2.0, live_far + 12.0, dist);
    const vec3 rel_pos = (dist > 1e-3) ? (rel * (1.0 + (pc.misc.z * pb_weight) / dist)) : rel;

    gl_Position = pc.view_proj_rel * vec4(rel_pos, 1.0);
    v_rel = rel;
    v_normal = decodeOct8(a_pos_nrm.w);

    v_albedo_ao = vec4(srgbToLin(a_col_ao.rgb), max(a_col_ao.a, 0.15));
    v_emissive  = unpackRgbe(a_emis_rgbe);
    v_cur_clip  = ssr.views[0].taa_cur_vp  * vec4(rel, 1.0);
    v_prev_clip = ssr.views[0].taa_prev_vp * vec4(rel, 1.0);
    v_uv        = vec2(a_uv) * (1.0 / 512.0);
    const uint hasAtlas = ((r.flags & HRZN_FLAG_ATLAS) != 0u) ? 1u : 0u;
    v_tile_layer = uvec2(hasAtlas != 0u ? a_tile_flags.x : 255u, r.layer_index);
}
