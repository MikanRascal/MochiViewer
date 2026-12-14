#version 450
#extension GL_GOOGLE_include_directive : require
// vkclean - distant horizon Layer 1 terrain + water surface vertex shader.
// Generates grid UV directly from gl_VertexIndex (no vertex buffer needed).

#include "clean_frame_info.glsl"
#include "clean_horizon_common.glsl"

layout(set = 2, binding = 0) readonly buffer Regions { HorizonRegionGpu regions[]; };
layout(set = 2, binding = 1) uniform sampler2DArray uHorizonHeight;

layout(push_constant) uniform HorizonDrawPush {
    mat4 view_proj_rel;
    vec4 cam_origin_far;  // xyz cam_origin, w = live_far
    vec4 cam_fwd_hfar;    // xyz cam_fwd, w = horizon_far
    vec4 misc;            // x = debug_mode, y = band_m, z = pullback_m, w = 0
} pc;

layout(location = 0) out vec3 v_rel;
layout(location = 1) out vec2 v_uv;
layout(location = 2) flat out uint v_region_idx;
layout(location = 3) out vec4 v_cur_clip;
layout(location = 4) out vec4 v_prev_clip;

void main()
{
    const uint reg_idx = uint(gl_InstanceIndex);
    const HorizonRegionGpu r = regions[reg_idx];

    const uint vid = uint(gl_VertexIndex);
    uint local_v = vid;
    uint side = 65u;
    if (vid >= HRZN_TERR_LOD2_BASE_VERT)
    {
        local_v = vid - HRZN_TERR_LOD2_BASE_VERT;
        side = 17u;
    }
    else if (vid >= HRZN_TERR_LOD1_BASE_VERT)
    {
        local_v = vid - HRZN_TERR_LOD1_BASE_VERT;
        side = 33u;
    }

    bool isSkirt = false;
    uint ix = 0u;
    uint iy = 0u;
    const uint gridN = side * side;
    if (local_v < gridN)
    {
        ix = local_v % side;
        iy = local_v / side;
    }
    else
    {
        isSkirt = true;
        const uint sv   = local_v - gridN;
        const uint edge = sv / side;
        const uint k    = sv % side;
        if (edge == 0u)      { ix = k;         iy = 0u; }
        else if (edge == 1u) { ix = k;         iy = side - 1u; }
        else if (edge == 2u) { ix = 0u;        iy = k; }
        else                 { ix = side - 1u; iy = k; }
    }
    const vec2 uv = vec2(float(ix), float(iy)) / float(side - 1u);

    // Sample the 129x129 R16 heightfield (texel centers span [0..128] = [0..256 m] exact).
    const vec2 h_uv = (uv * 128.0 + 0.5) / 129.0;
    const float layer = float(r.layer_index);
    const float h01 = textureLod(uHorizonHeight, vec3(h_uv, layer), 0.0).r;
    const float h_span = r.terrain_max_z - r.terrain_min_z;
    float z = r.terrain_min_z + h01 * h_span;
    float concav_m = 0.0;
    float slope_m = 0.0;
    vec3 terr_n = vec3(0.0, 0.0, 1.0);
    if (!isSkirt)
    {
        const float step_uv = 1.0 / 129.0;
        const float hL = textureLod(uHorizonHeight, vec3(max(h_uv.x - step_uv, 0.5 * step_uv), h_uv.y, layer), 0.0).r;
        const float hR = textureLod(uHorizonHeight, vec3(min(h_uv.x + step_uv, 128.5 * step_uv), h_uv.y, layer), 0.0).r;
        const float hD = textureLod(uHorizonHeight, vec3(h_uv.x, max(h_uv.y - step_uv, 0.5 * step_uv), layer), 0.0).r;
        const float hU = textureLod(uHorizonHeight, vec3(h_uv.x, min(h_uv.y + step_uv, 128.5 * step_uv), layer), 0.0).r;
        concav_m = max(0.0, (0.25 * (hL + hR + hD + hU) - h01) * h_span);
        slope_m = 0.5 * max(abs(hR - hL), abs(hU - hD)) * h_span;
        terr_n = normalize(vec3(-(hR - hL) * h_span * 0.25, -(hU - hD) * h_span * 0.25, 1.0));
    }
    else
    {
        z -= max(32.0, h_span * 0.6);
    }

    // Leave submerged terrain at its true seabed elevation (never clamp up to water_height),
    // because Mochi's animated g_water + void ocean pass draws after g_horizon and wave troughs
    // would Z-fight against a flat water plane written into mDepth here.
    const vec3 world_pos = vec3(r.origin_xy + uv * 256.0, z);
    const vec3 rel = world_pos - pc.cam_origin_far.xyz;

    // Pure radial depth pull-back on Layer 1 terrain only (Layer 2 meshes stay at true 3D depth):
    // - Inside the live 16x16 m patch overlap zone (live_far + 18 m), keep pull-back tight (0.40 m
    //   on flat/sloped ground, expanding only in concave ditches) so Horizon terrain occludes the
    //   hanging vertical underside skirts on outer live 16x16 m terrain patches.
    // - Past live_far + 36 m, divide perpendicular clearance by max(N dot V, 0.20) so shallow
    //   grazing hillside camera angles maintain the same vertical road clearance as top-down views.
    const float dist = length(rel);
    const float live_far = pc.cam_origin_far.w;
    const float near_pb = 0.40 + min(concav_m * 2.2, 3.0);
    const float ndv = (dist > 1e-3) ? clamp(dot(terr_n, -rel * (1.0 / dist)), 0.20, 1.0) : 1.0;
    const float perp_clear = clamp(dist * 0.004 + 1.15 + slope_m * 0.90, 1.25, 4.5);
    const float far_pb = clamp(perp_clear / ndv, 2.0, 18.0);
    const float pullback = mix(near_pb, far_pb, smoothstep(live_far + 18.0, live_far + 36.0, dist));
    const vec3 rel_pos = (dist > 1e-3) ? (rel * (1.0 + pullback / dist)) : rel;

    gl_Position = pc.view_proj_rel * vec4(rel_pos, 1.0);
    v_rel = rel;
    v_uv = uv;
    v_region_idx = reg_idx;
    v_cur_clip  = ssr.views[0].taa_cur_vp  * vec4(rel, 1.0);
    v_prev_clip = ssr.views[0].taa_prev_vp * vec4(rel, 1.0);
}
