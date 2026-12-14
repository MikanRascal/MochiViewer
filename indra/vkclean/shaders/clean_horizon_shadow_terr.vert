#version 450
#extension GL_GOOGLE_include_directive : require
// vkclean - depth-only vertex shader rendering Layer 1 horizon terrain into the amortized
// 2048x2048 D16 distant sun/moon shadow map.

#include "clean_horizon_common.glsl"

layout(set = 0, binding = 0) readonly buffer Regions { HorizonRegionGpu regions[]; };
layout(set = 0, binding = 1) uniform sampler2DArray uHorizonHeight;

layout(push_constant) uniform HorizonShadowPush {
    mat4 shadow_vp;
    vec4 origin_pad;
} pc;

void main()
{
    const HorizonRegionGpu r = regions[uint(gl_InstanceIndex)];
    const uint vid = uint(gl_VertexIndex);
    uint local_v = vid;
    uint side = 65u;
    if (vid >= HRZN_TERR_LOD2_BASE_VERT)      { local_v = vid - HRZN_TERR_LOD2_BASE_VERT; side = 17u; }
    else if (vid >= HRZN_TERR_LOD1_BASE_VERT) { local_v = vid - HRZN_TERR_LOD1_BASE_VERT; side = 33u; }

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
    const vec2 h_uv = (uv * 128.0 + 0.5) / 129.0;
    const float h01 = textureLod(uHorizonHeight, vec3(h_uv, float(r.layer_index)), 0.0).r;
    float z = mix(r.terrain_min_z, r.terrain_max_z, h01);
    if (isSkirt)
        z -= max(32.0, (r.terrain_max_z - r.terrain_min_z) * 0.6);
    const vec3 world_pos = vec3(r.origin_xy + uv * 256.0, z);
    gl_Position = pc.shadow_vp * vec4(world_pos, 1.0);
}
