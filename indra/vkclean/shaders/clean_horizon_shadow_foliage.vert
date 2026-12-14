#version 450
#extension GL_GOOGLE_include_directive : require
// vkclean - distant horizon foliage impostor shadow map vertex shader.

#include "clean_horizon_common.glsl"

layout(set = 0, binding = 0) readonly buffer Regions      { HorizonRegionGpu  regions[]; };
layout(set = 0, binding = 2) readonly buffer FoliageCards { HorizonFoliageCard cards[]; };

layout(push_constant) uniform HorizonShadowPush {
    mat4 shadow_vp;
    vec4 origin_pad;
} pc;

layout(location = 0) out vec2 v_mask_uv;

void main()
{
    const HorizonRegionGpu r = regions[uint(gl_InstanceIndex)];
    const uint cardLocal = uint(gl_VertexIndex) / 18u;
    const uint vInCard   = uint(gl_VertexIndex) % 18u;
    const uint quadIdx   = vInCard / 6u;
    const uint triV      = vInCard % 6u;

    const HorizonFoliageCard card = cards[r.lod_vert_base.w + cardLocal];
    const float cx = float(card.data.x & 0xFFFFu) * (256.0 / 65535.0);
    const float cy = float(card.data.x >> 16u)    * (256.0 / 65535.0);
    const float cz = r.mesh_z_base + float(card.data.y & 0xFFFFu) * (horizonMeshZSpan(r.flags) / 65535.0);
    const uint  rxry = card.data.y >> 16u;
    const float radXY = max(float(rxry & 0xFFu) * 0.125, 0.75);
    const float halfH = max(float(rxry >> 8u)   * 0.125, 0.75);
    const uint kind   = (card.data.z >> 24u) & 3u;
    const uint seed   = card.data.w >> 16u;

    const vec2 qCorner[6] = vec2[6](
        vec2(-1.0, -1.0), vec2( 1.0, -1.0), vec2( 1.0,  1.0),
        vec2(-1.0, -1.0), vec2( 1.0,  1.0), vec2(-1.0,  1.0)
    );
    const vec2 corner = qCorner[triV];
    const vec2 localUv = corner * 0.5 + 0.5;
    const float baseAngle = float(seed & 1023u) * (3.14159265 / 1024.0);
    const float ang = baseAngle + float(quadIdx) * 1.04719755;
    const vec3 right = vec3(cos(ang), sin(ang), 0.0);

    const vec3 world_pos = vec3(r.origin_xy + vec2(cx, cy), cz)
                         + right * (corner.x * radXY * 1.08)
                         + vec3(0.0, 0.0, corner.y * halfH * 1.05);
    gl_Position = pc.shadow_vp * vec4(world_pos, 1.0);

    const vec2 tileOrig = vec2(float(kind & 1u), float((kind >> 1u) & 1u)) * 0.5;
    const vec2 flipUv = vec2(((seed + quadIdx) & 1u) != 0u ? (1.0 - localUv.x) : localUv.x, 1.0 - localUv.y);
    v_mask_uv = tileOrig + (0.015 + flipUv * 0.97) * 0.5;
}
