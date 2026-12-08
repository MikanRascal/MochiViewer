#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_samplerless_texture_functions : require
// Conservative reversed-Z opaque depth bound at MBOIT moment resolution (pushed back by the
// max #731 tolerance) so P_MOMENTS / P_MOMENTS_RIG reject occluded transparent geometry in
// hardware early-Z before running mbMomentsMain().
#include "clean_frame_info.glsl"
#include "clean_draw_view.glsl"
#define MB_SET 2
#include "clean_mboit.glsl"
layout(set = 0, binding = 40) uniform sampler2DArray uBlendSceneDepth;

void main()
{
    const ivec2 px = ivec2(gl_FragCoord.xy);
    const ivec2 res = textureSize(uBlendSceneDepth, 0).xy;
    float zO;
    if (mb.sizes.z != 0u)
    {
        const ivec2 b = px * 2;
        const ivec2 hi = res - 1;
        zO = min(min(texelFetch(uBlendSceneDepth, ivec3(clamp(b, ivec2(0), hi), 0), 0).r,
                     texelFetch(uBlendSceneDepth, ivec3(clamp(b + ivec2(1, 0), ivec2(0), hi), 0), 0).r),
                 min(texelFetch(uBlendSceneDepth, ivec3(clamp(b + ivec2(0, 1), ivec2(0), hi), 0), 0).r,
                     texelFetch(uBlendSceneDepth, ivec3(clamp(b + ivec2(1, 1), ivec2(0), hi), 0), 0).r));
    }
    else
    {
        zO = texelFetch(uBlendSceneDepth, ivec3(clamp(px, ivec2(0), res - 1), 0), 0).r;
    }
    float zOut = 0.0;
    if (zO > 0.0)
    {
        const float kz = pc.u_inv_view_proj[2][3];
        const float i33 = pc.u_inv_view_proj[3][3];
        const float graze = max(ssr.blend_tol.z, 1.0);
        if (mb.flags.z != 0u || abs(kz) < 1e-12)
        {
            const float mpz = max(length(vec3(pc.u_inv_view_proj[2].xyz)), 1e-12);
            zOut = max(zO - ssr.blend_tol.x * graze * 1.01 / mpz, 0.0);
        }
        else
        {
            const float vO = 1.0 / max(kz * zO + i33, 1e-12);
            const float d = 3.0 * vO;
            const float tol = max((ssr.blend_tol.x + ssr.blend_tol.y * d) * graze, 2e-5 * d) * 1.01;
            zOut = max((1.0 / (vO + tol) - i33) / kz, 0.0);
        }
    }
    gl_FragDepth = zOut;
}
