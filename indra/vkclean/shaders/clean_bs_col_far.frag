#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_samplerless_texture_functions : require
// vkclean -- SPLIT TRANSPARENCY, STAGE A0: COLUMN FAR OPAQUE DEPTH (LLCleanBlendSplitVK).
//
// Fullscreen pass at the volume's XY grid resolution (W x H, e.g. 160 x 90 = 14,400 px): computes the
// view depth of the farthest opaque surface over each cell's 3 x 3 neighbourhood ONCE per (x, y) column
// instead of redundantly across all D (64) slices in clean_bs_volume.frag (64x fewer depth fetches and
// inverse-VP projections, bit-identical opaque culling).
#define BS_SET 2
#include "clean_bs_common.glsl"

layout(set = 0, binding = 40) uniform sampler2DArray uBsSceneDepth;
layout(set = BS_SET, binding = 25) uniform texture2D uBsTileOcc;
layout(set = BS_SET, binding = 26) uniform texture2D uBsAvOcc;
layout(location = 0) out vec2 outColFar;

void main()
{
    const ivec2 cell = ivec2(gl_FragCoord.xy);
    const vec2 grid = vec2(float(uint(bs.grid.x + 0.5)), float(uint(bs.grid.y + 0.5)));
    const vec2 rs = vec2(float(bs.flags.w & 0xFFFFu), float(bs.flags.w >> 16u));
    float zAlphaMin = 0.0;
    // Active-column + front-Z culling: when early MBOIT tile min-depth and worn-rigid avatar min-depth
    // are populated (bs.tile.y bit 0), skip any cell whose 3x3 neighborhood has zero alpha fragments
    // and (when bit 1 is set) record the conservative minimum alpha view depth across the 3x3 neighborhood.
    if ((bs.tile.y & 1u) != 0u)
    {
        bool any = false;
        float zMin = 1e30;
        const ivec2 occSz = textureSize(uBsTileOcc, 0);
        if (occSz.x > 0 && occSz.y > 0)
        {
            const vec2 pxLo = floor(max(vec2(cell - 1), vec2(0.0)) / grid * rs);
            const vec2 pxHi = max(ceil(min(vec2(cell + 2), grid) / grid * rs) - 1.0, pxLo);
            const ivec2 tLo = clamp(ivec2(pxLo) >> 4, ivec2(0), occSz - 1);
            const ivec2 tHi = clamp(ivec2(pxHi) >> 4, ivec2(0), occSz - 1);
            for (int ty = tLo.y; ty <= tHi.y; ++ty)
                for (int tx = tLo.x; tx <= tHi.x; ++tx)
                {
                    const float tv = texelFetch(uBsTileOcc, ivec2(tx, ty), 0).r;
                    if (tv >= 0.0)
                    {
                        any = true;
                        zMin = min(zMin, tv);
                    }
                }
        }
        // uBsAvOcc is 2W x 2H R32F (cleared to 1e20, MIN blend of worn-rigid view depth).
        // Only sampled when bs.tile.y bit 2 is set (g_bs_av_occ ran; skipped when worn-rigid is in AVBOIT).
        const ivec2 avSz = textureSize(uBsAvOcc, 0);
        if ((bs.tile.y & 4u) != 0u && avSz.x > 0 && avSz.y > 0)
        {
            const ivec2 aLo = clamp((cell - 1) * 2, ivec2(0), avSz - 1);
            const ivec2 aHi = clamp((cell + 2) * 2 - 1, ivec2(0), avSz - 1);
            for (int ay = aLo.y; ay <= aHi.y; ++ay)
                for (int ax = aLo.x; ax <= aHi.x; ++ax)
                {
                    const float av = texelFetch(uBsAvOcc, ivec2(ax, ay), 0).r;
                    if (av < 1e19)
                    {
                        any = true;
                        zMin = min(zMin, av * 0.9);
                    }
                }
        }
        if (!any)
        {
            outColFar = vec2(-1.0, 0.0);
            return;
        }
        zAlphaMin = ((bs.tile.y & 2u) != 0u && zMin < 1e29) ? zMin : 0.0;
    }
    const vec2 lo = vec2(cell) / grid * rs;
    const vec2 hi = (vec2(cell) + 1.0) / grid * rs;
    const ivec2 res = textureSize(uBsSceneDepth, 0).xy;
    const vec2 cs = hi - lo;
    float zmin = 1.0;
    for (int k = 0; k < 13; ++k)
    {
        vec2 f;
        if (k < 4) f = vec2(k & 1, k >> 1) * 0.9 + 0.05;
        else if (k == 4) f = vec2(0.5);
        else { const int n = k - 5 + (k - 5 >= 4 ? 1 : 0); f = vec2(n % 3 - 1, n / 3 - 1) + 0.5; }
        const ivec2 p = clamp(ivec2(lo + f * cs), ivec2(0), res - 1);
        zmin = min(zmin, texelFetch(uBsSceneDepth, ivec3(p, 0), 0).r);
    }
    if (!(zmin > 0.0))
    {
        outColFar = vec2(1e30, zAlphaMin);
        return;
    }
    const vec2 uv = (lo + hi) * 0.5 / vec2(res);
    const vec4 h = bs.ivp * vec4(uv * 2.0 - 1.0, zmin, 1.0);
    const float zo = abs(h.w) > 1e-12 ? dot(h.xyz / h.w, bs.fwd.xyz) : 1e30;
    outColFar = vec2(zo, zAlphaMin);
}
