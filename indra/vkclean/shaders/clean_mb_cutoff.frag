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
// Per-pixel 12-knot 1D transmittance LUT (RGBA32UI, render res): evaluated once per active multi-layer pixel
// here using the already-factored Hankel system so P_SHADE replaces per-fragment Hankel solves with one LUT fetch.
layout(location = 0) out uvec4 outMbNearFn;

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
    if (mode == 3u)
    {
        if (mb.sizes.z == 0u)
        {
            const float zn = texelFetch(uMbNear, px, 0).r;
            if (zn > 1.0)
            {
                outMbNearFn = uvec4(0u);
                gl_FragDepth = zOut;
                return;
            }
            vec2 bnd;
            AvPrefix P;
            avLoadPrefix(px, bnd, P);
            if (!(P.p3.w > 1e-7))
            {
                outMbNearFn = uvec4(0u);
                gl_FragDepth = zOut;
                return;
            }
            const float uNear = clamp((zn - bnd.x) / max(bnd.y - bnd.x, 1e-4), 0.0, 1.0);
            const int sNear = min(int(floor(uNear * 15.0)) + 2, 16);
            if (P.p3.w - avReadPrefix(P, sNear) <= 1e-5)
            {
                outMbNearFn = uvec4(0u);
                gl_FragDepth = zOut;
                return;
            }
            const float zc = (doCut && zn > -0.95) ? avCellCutoff(P, bnd, zn, mb.knobs.x, false) : 2.0;
            if (doCut && zc <= 1.0)
            {
                const float vC = exp((zc + 1.0) / mb.warp.y + mb.warp.x);
                const float zC = (1.0 / vC - i33) / kz;
                zOut = max(zOut, clamp(zC, 0.0, 1.0));
            }
            const float bndHi = min(bnd.y + (bnd.y - bnd.x) * (1.0 / 15.0), 1.0);
            const float zEnd = (zc <= 1.0 && zc > zn + 1e-4) ? min(zc, bndHi) : bndHi;
            outMbNearFn = avPackTransLutSingle(P, bnd, zn, zEnd);
            gl_FragDepth = zOut;
            return;
        }
        // Half-resolution AVBOIT: register-only per-cell transmittance evaluation (zero local-memory arrays)
        // using hardware textureGather for uMbHalfCut and uMbNear, then active-cell bilinear weighting.
        const ivec2 ms = ivec2(mb.sizes.x & 0xFFFFu, mb.sizes.x >> 16u);
        const vec2 uv = (vec2(px) + 0.5) * 0.5 / vec2(ms);
        const vec4 hcG = textureGather(uMbHalfCut, uv, 0);
        // textureGather order: w=(0,0), z=(1,0), x=(0,1), y=(1,1)
        const float hc0 = hcG.w, hc1 = hcG.z, hc2 = hcG.x, hc3 = hcG.y;
        if (min(min(hc0, hc1), min(hc2, hc3)) >= 2.25)
        {
            outMbNearFn = uvec4(0u);
            gl_FragDepth = zOut;
            return;
        }
        const float zc = max(max(hc0, hc1), max(hc2, hc3));
        if (doCut && zc <= 1.0)
        {
            const float vC = exp((zc + 1.0) / mb.warp.y + mb.warp.x);
            const float zC = (1.0 / vC - i33) / kz;
            zOut = max(zOut, clamp(zC, 0.0, 1.0));
        }
        const vec4 nrG = textureGather(uMbNear, uv, 0);
        const float zn = min(min(nrG.x, nrG.y), min(nrG.z, nrG.w));
        if (zn > 0.9995)
        {
            outMbNearFn = uvec4(0u);
            gl_FragDepth = zOut;
            return;
        }
        const vec2 u = (vec2(px) + 0.5) * 0.5 - 0.5;
        const ivec2 b = ivec2(floor(u));
        const ivec2 t0 = clamp(b, ivec2(0), ms - 1);
        const ivec2 t1 = clamp(b + ivec2(1, 0), ivec2(0), ms - 1);
        const ivec2 t2 = clamp(b + ivec2(0, 1), ivec2(0), ms - 1);
        const ivec2 t3 = clamp(b + ivec2(1, 1), ivec2(0), ms - 1);
        const vec2 bn0 = (hc0 < 2.75) ? texelFetch(uAvBounds, t0, 0).rg : vec2(-1.0);
        const vec2 bn1 = (hc1 < 2.75) ? texelFetch(uAvBounds, t1, 0).rg : vec2(-1.0);
        const vec2 bn2 = (hc2 < 2.75) ? texelFetch(uAvBounds, t2, 0).rg : vec2(-1.0);
        const vec2 bn3 = (hc3 < 2.75) ? texelFetch(uAvBounds, t3, 0).rg : vec2(-1.0);
        float maxBndHi = -1.0;
        if (hc0 < 2.75) maxBndHi = max(maxBndHi, min(bn0.y + (bn0.y - bn0.x) * (1.0 / 15.0), 1.0));
        if (hc1 < 2.75) maxBndHi = max(maxBndHi, min(bn1.y + (bn1.y - bn1.x) * (1.0 / 15.0), 1.0));
        if (hc2 < 2.75) maxBndHi = max(maxBndHi, min(bn2.y + (bn2.y - bn2.x) * (1.0 / 15.0), 1.0));
        if (hc3 < 2.75) maxBndHi = max(maxBndHi, min(bn3.y + (bn3.y - bn3.x) * (1.0 / 15.0), 1.0));
        const float z0 = clamp(zn, -1.0, 0.9995);
        const float zLim = (zc <= 1.0 && zc > z0 + 1e-4) ? min(zc, maxBndHi) : maxBndHi;
        const float z1 = clamp(max(zLim, z0 + 1e-3), z0 + 1e-3, 1.0);
        const uint hdr = packUnorm2x16(vec2(z0 * 0.5 + 0.5, z1 * 0.5 + 0.5));
        const vec2 zz = unpackUnorm2x16(hdr) * 2.0 - 1.0;
        if (hdr == 0u || zz.y <= zz.x + 1e-5)
        {
            outMbNearFn = uvec4(0u);
            gl_FragDepth = zOut;
            return;
        }
        const vec2 f = u - vec2(b);
        const ivec2 tc = clamp(px >> 1, ivec2(0), ms - 1);
        const float hcC = (tc == t0) ? hc0 : ((tc == t1) ? hc1 : ((tc == t2) ? hc2 : hc3));
        const float nrC = (tc == t0) ? nrG.w : ((tc == t1) ? nrG.z : ((tc == t2) ? nrG.x : nrG.y));
        const vec2  bnC = (tc == t0) ? bn0 : ((tc == t1) ? bn1 : ((tc == t2) ? bn2 : bn3));
        const bool cutC = hcC <= 1.0;
        const bool cActive = hcC < 2.75;
        // Bilateral edge-stop: reject neighbor cells whose front depth, adaptive bounds, or cutoff
        // regime disagree with the pixel's own half-res cell so thin dark mullions/decals behind
        // foreground alpha do not blur into bright neighboring panes.
        float wt0 = (1.0 - f.x) * (1.0 - f.y);
        float wt1 = f.x * (1.0 - f.y);
        float wt2 = (1.0 - f.x) * f.y;
        float wt3 = f.x * f.y;
        if (cActive)
        {
            if (tc != t0 && (hc0 >= 2.75 || (hc0 <= 1.0) != cutC || abs(nrG.w - nrC) > 0.03 || abs(bn0.x - bnC.x) > 0.03 || abs(bn0.y - bnC.y) > 0.05)) wt0 = 0.0;
            if (tc != t1 && (hc1 >= 2.75 || (hc1 <= 1.0) != cutC || abs(nrG.z - nrC) > 0.03 || abs(bn1.x - bnC.x) > 0.03 || abs(bn1.y - bnC.y) > 0.05)) wt1 = 0.0;
            if (tc != t2 && (hc2 >= 2.75 || (hc2 <= 1.0) != cutC || abs(nrG.x - nrC) > 0.03 || abs(bn2.x - bnC.x) > 0.03 || abs(bn2.y - bnC.y) > 0.05)) wt2 = 0.0;
            if (tc != t3 && (hc3 >= 2.75 || (hc3 <= 1.0) != cutC || abs(nrG.y - nrC) > 0.03 || abs(bn3.x - bnC.x) > 0.03 || abs(bn3.y - bnC.y) > 0.05)) wt3 = 0.0;
        }
        const float dz = (zz.y - zz.x) * (1.0 / 12.0);
        const float negLog2E = -1.44269504;
        float T0_acc = 0.0;
        vec4 Ta = vec4(0.0), Tb = vec4(0.0), Tc = vec4(0.0);
        for (int n = 0; n < 4; ++n)
        {
            const float wn = (n == 0) ? wt0 : ((n == 1) ? wt1 : ((n == 2) ? wt2 : wt3));
            const float hcn = (n == 0) ? hc0 : ((n == 1) ? hc1 : ((n == 2) ? hc2 : hc3));
            if (wn <= 0.0 || hcn >= 2.75) continue;
            const ivec2 tn = (n == 0) ? t0 : ((n == 1) ? t1 : ((n == 2) ? t2 : t3));
            vec2 bn;
            AvPrefix P;
            avLoadPrefix(tn, bn, P);
            T0_acc += wn * exp2(avEvalOpticalDepth(P, bn, zz.x) * negLog2E);
            Ta += wn * exp2(vec4(
                avEvalOpticalDepth(P, bn, zz.x + dz * 1.0),
                avEvalOpticalDepth(P, bn, zz.x + dz * 2.0),
                avEvalOpticalDepth(P, bn, zz.x + dz * 3.0),
                avEvalOpticalDepth(P, bn, zz.x + dz * 4.0)) * negLog2E);
            Tb += wn * exp2(vec4(
                avEvalOpticalDepth(P, bn, zz.x + dz * 5.0),
                avEvalOpticalDepth(P, bn, zz.x + dz * 6.0),
                avEvalOpticalDepth(P, bn, zz.x + dz * 7.0),
                avEvalOpticalDepth(P, bn, zz.x + dz * 8.0)) * negLog2E);
            Tc += wn * exp2(vec4(
                avEvalOpticalDepth(P, bn, zz.x + dz * 9.0),
                avEvalOpticalDepth(P, bn, zz.x + dz * 10.0),
                avEvalOpticalDepth(P, bn, zz.x + dz * 11.0),
                avEvalOpticalDepth(P, bn, zz.x + dz * 12.0)) * negLog2E);
        }
        const float invT0 = 1.0 / max(T0_acc, 1e-6);
        outMbNearFn = uvec4(
            hdr,
            packUnorm4x8(clamp(Ta * invT0, vec4(0.0), vec4(1.0))),
            packUnorm4x8(clamp(Tb * invT0, vec4(0.0), vec4(1.0))),
            packUnorm4x8(clamp(Tc * invT0, vec4(0.0), vec4(1.0))));
        gl_FragDepth = zOut;
        return;
    }
    if (mb.sizes.z == 0u)
    {
        // Full-resolution moments: fetch B first and exit immediately on empty or single-layer pixels
        // (no A/Near fetch, no Hankel work: a single layer has T = 1 and nothing behind it to cut).
        const vec4 B = texelFetch(uMbMomB, px, 0);
        const float b0 = B.x;
        const float cnt = (mode == 2u) ? B.w : B.y;
        if (!(b0 > 1e-7) || !(cnt > 1.5))
        {
            outMbNearFn = uvec4(0u);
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
        uvec4 transLut = uvec4(0u);
        // Factor the Hankel LDL^T once and reuse it for cutoff bisection (eta = 0) and the 12-knot transmittance LUT.
        if (mode == 2u)
        {
            const MbHankel6 h = mbFactor6(A * ib, B.yz * ib, bk);
            mbCutoffAndNear6(h, b0, zn, doCut, mb.knobs.x, false, eta, zc, nearFn);
            const float zEnd = (zc <= 1.0 && zc > zn + 1e-4) ? zc : 1.0;
            transLut = mbPackTransLut6(h, b0, zn, zEnd, eta);
        }
        else
        {
            const MbHankel4 h = mbFactor4(A * ib, bk);
            mbCutoffAndNear4(h, b0, zn, doCut, mb.knobs.x, false, eta, zc, nearFn);
            const float zEnd = (zc <= 1.0 && zc > zn + 1e-4) ? zc : 1.0;
            transLut = mbPackTransLut4(h, b0, zn, zEnd, eta);
        }
        if (doCut && zc <= 1.0 && zn > -0.95 && zc > zn + 0.02)
        {
            // warped depth -> view depth (inverse of mbWarpWith) -> reversed-Z depth along the pixel's ray
            const float vC = exp((zc + 1.0) / mb.warp.y + mb.warp.x);
            const float zC = (1.0 / vC - i33) / kz;
            zOut = max(zOut, clamp(zC, 0.0, 1.0));
        }
        outMbNearFn = transLut;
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
            outMbNearFn = uvec4(0u);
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
            outMbNearFn = uvec4(0u);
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
        outMbNearFn = uvec4(0u);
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
    const float ib = 1.0 / b0;
    const float bk = mbBiasScale(b0);
    const float eta = mbEtaFor(b0, mb.knobs.y);
    const float zEnd = (zc <= 1.0 && zc > zn + 1e-4) ? zc : 1.0;
    outMbNearFn = (mode == 2u)
        ? mbPackTransLut6(mbFactor6(A * ib, B.yz * ib, bk), b0, zn, zEnd, eta)
        : mbPackTransLut4(mbFactor4(A * ib, bk), b0, zn, zEnd, eta);
    gl_FragDepth = zOut;
}
