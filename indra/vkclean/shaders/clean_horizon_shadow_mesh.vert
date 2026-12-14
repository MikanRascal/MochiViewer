#version 450
#extension GL_GOOGLE_include_directive : require
// vkclean - depth-only vertex shader rendering Layer 2 horizon proxy meshes into the amortized
// 2048x2048 D16 distant sun/moon shadow map.

#include "clean_horizon_common.glsl"

layout(location = 0) in uvec4 a_pos_nrm;

layout(set = 0, binding = 0) readonly buffer Regions { HorizonRegionGpu regions[]; };

layout(push_constant) uniform HorizonShadowPush {
    mat4 shadow_vp;
    vec4 origin_pad;
} pc;

void main()
{
    const HorizonRegionGpu r = regions[uint(gl_InstanceIndex)];
    const vec3 uvw = vec3(a_pos_nrm.xyz) * (1.0 / 65535.0);
    const vec3 world_pos = vec3(r.origin_xy + uvw.xy * 256.0, r.mesh_z_base + uvw.z * horizonMeshZSpan(r.flags));
    gl_Position = pc.shadow_vp * vec4(world_pos, 1.0);
}
