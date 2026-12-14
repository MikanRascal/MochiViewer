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
layout(set = 0, binding = 69) uniform sampler2DArray uAvDepth;

void main()
{
    const ivec2 px = ivec2(gl_FragCoord.xy);
    const bool avMode = (g_draw_push.pad0 & AVD_PREPASS_PUSH) != 0u;
    const bool avboitBounds = !avMode && mbActiveMode() == 3u;
    const ivec2 res = avMode ? textureSize(uAvDepth, 0).xy : textureSize(uBlendSceneDepth, 0).xy;
    float zO;
    vec2 uvGather = vec2(0.0);
    if (mb.sizes.z != 0u)
    {
        uvGather = (vec2(px * 2) + 1.0) / vec2(res);
        const vec3 uv = vec3(uvGather, 0.0);
        const vec4 z4 = avMode ? textureGather(uAvDepth, uv, 0) : textureGather(uBlendSceneDepth, uv, 0);
        zO = min(min(z4.x, z4.y), min(z4.z, z4.w));
    }
    else
    {
        const ivec3 tc = ivec3(clamp(px, ivec2(0), res - 1), 0);
        zO = avMode ? texelFetch(uAvDepth, tc, 0).r : texelFetch(uBlendSceneDepth, tc, 0).r;
    }
    const float kz = pc.u_inv_view_proj[2][3];
    const float i33 = pc.u_inv_view_proj[3][3];
    if (avboitBounds)
    {
        float vO = mb.warp.w;
        float wO = 1.0;
        if (zO > 0.0 && mb.flags.z == 0u && abs(kz) >= 1e-12)
        {
            vO = 1.0 / max(kz * zO + i33, 1e-12);
            wO = mbWarpWith(vO * 1.02 + 0.05, mb.warp);
        }
        float wLo = -1.0;
        float wHi = max(wO, -0.98);
        if ((mb.flags.x & MB_FLAG_AV_FRONT) != 0u && mb.flags.z == 0u && abs(kz) >= 1e-12)
        {
            float fNearZ = 0.0;
            float fFarZ = 2.0;
            if (mb.sizes.z != 0u)
            {
                const vec4 f4 = textureGather(uAvFrontDepth, uvGather, 0);
                fNearZ = max(max(f4.x, f4.y), max(f4.z, f4.w));
                fFarZ = min(min(f4.x > 0.0 ? f4.x : 2.0, f4.y > 0.0 ? f4.y : 2.0),
                            min(f4.z > 0.0 ? f4.z : 2.0, f4.w > 0.0 ? f4.w : 2.0));
            }
            else
            {
                fNearZ = texelFetch(uAvFrontDepth, clamp(px, ivec2(0), res - 1), 0).r;
                fFarZ = fNearZ > 0.0 ? fNearZ : 2.0;
            }
            if (fNearZ > 0.0)
            {
                const float vFNear = 1.0 / max(kz * fNearZ + i33, 1e-12);
                const float vFFar = (fFarZ <= 1.0) ? (1.0 / max(kz * fFarZ + i33, 1e-12)) : vFNear;
                const float vLo = max(mb.warp.z, vFNear * 0.90 - 0.04);
                const float vHi = min(vO * 1.02 + 0.05, max(vFFar * 1.35 + 0.6, vFNear * 2.2 + 1.5));
                wLo = mbWarpWith(vLo, mb.warp);
                wHi = min(max(mbWarpWith(vHi, mb.warp), wLo + 0.02), 1.0);
                wLo = min(wLo, wHi - 0.01);
            }
        }
        imageStore(uAvBoundsOut, px, vec4(wLo, wHi, 0.0, 0.0));
    }
    if (zO > 0.5)
    {
        // Near-plane guard: steep alpha triangles crossing the near plane can fail half-res
        // depth tests while passing full-res shade, so disable early-Z culling on near texels.
        gl_FragDepth = 0.0;
        return;
    }
    if (avMode)
    {
        // Conservative view-space push-back for half-res rigged moments over mAvDepth:
        // prevents steep/grazing triangles visible at full-res from failing half-res early-Z.
        float zOut = 0.0;
        if (zO > 0.0)
        {
            if (mb.flags.z != 0u || abs(kz) < 1e-12)
            {
                const float mpz = max(length(vec3(pc.u_inv_view_proj[2].xyz)), 1e-12);
                zOut = max(zO - 0.02 / mpz, 0.0);
            }
            else
            {
                const float vO = 1.0 / max(kz * zO + i33, 1e-12);
                const float push = max(0.02, 0.01 * vO);
                zOut = max((1.0 / (vO + push) - i33) / kz, 0.0);
            }
        }
        gl_FragDepth = zOut;
        return;
    }
    float zOut = 0.0;
    if (zO > 0.0)
    {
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
