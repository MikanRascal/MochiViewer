#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_samplerless_texture_functions : require
// vkclean -- MBOIT CUTOFF DEPTH (RenderVKAlphaMBOIT; clean_mboit.glsl, LLCleanAlphaMBOITVK).
//
// A fullscreen triangle into the cutoff depth (no colour; depth compare ALWAYS, write on), between the
// moments pass and the shade pass of one water side. Per render pixel, reversed-Z (nearer = larger):
//   opaque  -- the opaque depth pushed BACK by the #731 tolerance's widest window there (base + scale x
//              distance, x the grazing cap), so every fragment the shade FS's own tolerance test would keep
//              passes the hardware test; that FS repeats the exact test.
//   moments -- the depth beyond which the CONSERVATIVE transmittance (the reconstruction's upper bound,
//              eta = 0) is below the cutoff epsilon (mbCutoff); half-resolution moments: the FARTHEST such
//              depth over the four moment texels around the pixel (a strand one moment texel wide never
//              cuts the pixel next to it).
// The nearer of the two is written. RenderVKMBOITDebug bit 8 / the cutoff off / orthographic views: the
// opaque term only. Layout: draw sets 0 / 1 (the scene depth, the frame info, the main view entry by the
// pushed view index) + the module's set at 2.
#include "clean_frame_info.glsl"    // ssr.blend_tol
#include "clean_draw_view.glsl"     // pc: the main view (u_inv_view_proj)
#define MB_SET 2
#include "clean_mboit.glsl"
layout(set = 0, binding = 40) uniform sampler2DArray uBlendSceneDepth;
// Per-pixel precomputed near fraction Fn = mbNearFraction(mode, A, B, zn, mbEtaFor(b0, etaBase)) (R32F, render res):
// hoisted here from every shaded fragment's mbRelT so pass 3 solves the Hankel system once per fragment instead of twice.
layout(location = 0) out float outMbNearFn;

void main()
{
    const ivec2 px = ivec2(gl_FragCoord.xy);
    const float zO = texelFetch(uBlendSceneDepth, ivec3(px, 0), 0).r;
    const float kz = pc.u_inv_view_proj[2][3];
    const float i33 = pc.u_inv_view_proj[3][3];
    const float graze = max(ssr.blend_tol.z, 1.0);
    float zOut = 0.0;   // (sky: nothing opaque -- everything passes)
    if (zO > 0.0)
    {
        if (mb.flags.z != 0u || abs(kz) < 1e-12)
        {   // orthographic: depth is linear (metres per unit of depth: |column 2|), the base tolerance only
            const float mpz = max(length(vec3(pc.u_inv_view_proj[2].xyz)), 1e-12);
            zOut = max(zO - ssr.blend_tol.x * graze * 1.01 / mpz, 0.0);
        }
        else
        {
            const float vO = 1.0 / max(kz * zO + i33, 1e-12);   // view depth of the opaque surface
            // (the widest window: distance along the ray <= 2 x view depth inside any sane field of view)
            const float d = 2.0 * vO;
            const float tol = max((ssr.blend_tol.x + ssr.blend_tol.y * d) * graze, 2e-5 * d) * 1.01;
            zOut = max((1.0 / (vO + tol) - i33) / kz, 0.0);
        }
    }
    const uint mode = mbActiveMode();
    const bool doCut = mb.flags.y != 0u && (mb.flags.x & MBD_NOCUT) == 0u && mb.flags.z == 0u && abs(kz) >= 1e-12;
    if (mb.sizes.z == 0u)
    {
        // Full-resolution moments: fetch B first and exit immediately on empty or single-layer pixels
        // (no A/Near fetch, no Hankel work: a single layer has T = 1 and nothing behind it to cut).
        const vec4 B = texelFetch(uMbMomB, px, 0);
        const float b0 = B.x;
        const float cnt = (mode == 2u) ? B.w : B.y;
        if (!(b0 > 1e-7) || !(cnt > 1.5))
        {
            outMbNearFn = 0.0;
            gl_FragDepth = zOut;
            return;
        }
        const vec4 A = texelFetch(uMbMomA, px, 0);
        const float zn = texelFetch(uMbNear, px, 0).r;
        const float ib = 1.0 / b0;
        const float bk = mbBiasScale(b0);
        const float eta = mbEtaFor(b0, mb.knobs.y);
        float zc = 2.0;
        float nearFn = 0.0;
        // Factor the Hankel LDL^T once and reuse it for both the cutoff bisection (eta = 0) and Fn (zn, eta)
        // through a single evaluation site (keeps SPIR-V / SASS compact while matching exact fp32 results).
        if (mode == 2u)
        {
            const MbHankel6 h = mbFactor6(A * ib, B.yz * ib, bk);
            mbCutoffAndNear6(h, b0, zn, doCut, mb.knobs.x, true, eta, zc, nearFn);
        }
        else
        {
            const MbHankel4 h = mbFactor4(A * ib, bk);
            mbCutoffAndNear4(h, b0, zn, doCut, mb.knobs.x, true, eta, zc, nearFn);
        }
        if (doCut && zc <= 1.0)
        {
            // warped depth -> view depth (inverse of mbWarpWith) -> reversed-Z depth along the pixel's ray
            const float vC = exp((zc + 1.0) / mb.warp.y + mb.warp.x);
            const float zC = (1.0 / vC - i33) / kz;
            zOut = max(zOut, clamp(zC, 0.0, 1.0));
        }
        outMbNearFn = nearFn;
        gl_FragDepth = zOut;
        return;
    }
    // Half-resolution moments: read the 4 precomputed half-res cutoffs from uMbHalfCut (R32F, L1-cached;
    // 3.0 = empty, 2.5 = single-layer, 2.0 = active without cutoff, [-1, 1] = conservative warped cutoff depth).
    const ivec2 ms = ivec2(mb.sizes.x & 0xFFFFu, mb.sizes.x >> 16u);
    vec4 A = vec4(0.0), B = vec4(0.0);
    float zn = 2.0;
    float zc = 3.0;
    if (mb.sizes.z >= 2u)
    {
        const vec2 uv = (vec2(px) + 0.5) * 0.5 / vec2(ms);
        const vec4 hc = textureGather(uMbHalfCut, uv, 0);
        if (min(min(hc.x, hc.y), min(hc.z, hc.w)) >= 2.25)
        {
            outMbNearFn = 0.0;
            gl_FragDepth = zOut;
            return;
        }
        zc = max(max(hc.x, hc.y), max(hc.z, hc.w));
        A = textureLod(uMbMomA, uv, 0.0);
        B = textureLod(uMbMomB, uv, 0.0);
        const vec4 nr = textureGather(uMbNear, uv, 0);
        zn = min(min(nr.x, nr.y), min(nr.z, nr.w));
    }
    else
    {
        const vec2 u = (vec2(px) + 0.5) * 0.5 - 0.5;
        const ivec2 b = ivec2(floor(u));
        const ivec2 t0 = clamp(b, ivec2(0), ms - 1);
        const ivec2 t1 = clamp(b + ivec2(1, 0), ivec2(0), ms - 1);
        const ivec2 t2 = clamp(b + ivec2(0, 1), ivec2(0), ms - 1);
        const ivec2 t3 = clamp(b + ivec2(1, 1), ivec2(0), ms - 1);
        const float c0 = texelFetch(uMbHalfCut, t0, 0).r;
        const float c1 = texelFetch(uMbHalfCut, t1, 0).r;
        const float c2 = texelFetch(uMbHalfCut, t2, 0).r;
        const float c3 = texelFetch(uMbHalfCut, t3, 0).r;
        if (min(min(c0, c1), min(c2, c3)) >= 2.25)
        {
            outMbNearFn = 0.0;
            gl_FragDepth = zOut;
            return;
        }
        const vec2 f = u - vec2(b);
        zc = max(max(c0, c1), max(c2, c3));
        const float w0 = (1.0 - f.x) * (1.0 - f.y);
        const float w1 = f.x * (1.0 - f.y);
        const float w2 = (1.0 - f.x) * f.y;
        const float w3 = f.x * f.y;
        if (c0 < 2.75) { A += w0 * texelFetch(uMbMomA, t0, 0); B += w0 * texelFetch(uMbMomB, t0, 0); zn = min(zn, texelFetch(uMbNear, t0, 0).r); }
        if (c1 < 2.75) { A += w1 * texelFetch(uMbMomA, t1, 0); B += w1 * texelFetch(uMbMomB, t1, 0); zn = min(zn, texelFetch(uMbNear, t1, 0).r); }
        if (c2 < 2.75) { A += w2 * texelFetch(uMbMomA, t2, 0); B += w2 * texelFetch(uMbMomB, t2, 0); zn = min(zn, texelFetch(uMbNear, t2, 0).r); }
        if (c3 < 2.75) { A += w3 * texelFetch(uMbMomA, t3, 0); B += w3 * texelFetch(uMbMomB, t3, 0); zn = min(zn, texelFetch(uMbNear, t3, 0).r); }
    }
    const float b0 = B.x;
    if (!(b0 > 1e-7))
    {
        outMbNearFn = 0.0;
        gl_FragDepth = zOut;
        return;
    }
    if (doCut && zc <= 1.0)
    {
        // warped depth -> view depth (inverse of mbWarpWith) -> reversed-Z depth along the pixel's ray
        const float vC = exp((zc + 1.0) / mb.warp.y + mb.warp.x);
        const float zC = (1.0 / vC - i33) / kz;
        zOut = max(zOut, clamp(zC, 0.0, 1.0));
    }
    outMbNearFn = mbNearFraction(mode, A, B, zn, mbEtaFor(b0, mb.knobs.y));
    gl_FragDepth = zOut;
}
