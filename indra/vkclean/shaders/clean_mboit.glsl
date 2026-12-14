// vkclean -- MOMENT-BASED ORDER-INDEPENDENT TRANSPARENCY (RenderVKAlphaMBOIT; LLCleanAlphaMBOITVK).
//
// After Muenstermann, Krumpen, Klein and Peters 2018, "Moment-Based Order-Independent Transparency"
// (Proc. ACM CGIT 1(1), article 7; I3D 2018), with the reconstruction of Peters and Klein 2015
// ("Moment Shadow Mapping") / Peters et al. 2017. Implemented here from the papers' equations; no
// code was taken from the authors' release.
//
// The static (non-avatar) alpha-blend lists of one water side take four passes:
//   1. MOMENTS (clean_draw.frag -DCLEAN_MB_MOMENTS): every fragment pass 2 would keep adds its
//      optical depth od = -ln(1 - a) and od x z^k (k = 1..m) on the WARPED depth z (mbWarp) into
//      additive float targets, and its z into the NEAREST-LAYER target (MIN). No lighting: the base
//      alpha only.
//   2. CUTOFF (clean_mb_cutoff.frag): per pixel the depth beyond which the CONSERVATIVE transmittance
//      (the reconstruction's upper bound, eta = 0: the canonical distribution puts no mass of the
//      query point in front of it) is below RenderVKMBOITCutoff, written as a depth buffer -- nearer
//      of it and the opaque depth pushed back by the #731 tolerance.
//   3. SHADE (clean_draw.frag -DCLEAN_MB_SHADE): the same fragments again, depth-tested against the
//      cutoff (early fragment tests: hidden layers never launch the lit FS). A survivor rebuilds
//      T_front at its OWN depth from the moments (mbRelT: eta 0.25 -- the paper's interpolation toward
//      the upper absorbance bound -- relative to the nearest layer) and is lit at its own position,
//      tiered by its visible weight a x T:
//      two passes, -DCLEAN_MB_TIER_FULL (the sorted path's lighting) and -DCLEAN_MB_TIER_CHEAP
//      (shared pixel visibility), each adding its share k of  colour x a x T,  a x T  and the glow
//      and multiplying (1 - a)^k into the revealage (the exact prod(1 - a) of the shaded layers).
//   4. RESOLVE (clean_mb_resolve.frag): colour = sum(c a T) / sum(a T) x (1 - revealage) over the
//      scene x revealage (the paper's eq. 2 renormalisation, with the coverage taken from pass 3's
//      exact product instead of exp(-b0): glare-lifted alpha and the cutoff's dropped tail stay
//      consistent with what was actually composited).
//
// MOMENT MODES (ssr-independent: the module's params block): 1 = 4 power moments (b1..b4 in an
// RGBA32F target, b0 + the debug fragment count in RG32F), 2 = 6 power moments (b1..b4 RGBA32F,
// b0 / b5 / b6 / count RGBA32F). BIAS (supplementary, Table 1, single precision): 4 power
// beta 5e-7 toward (0, 0.375, 0, 0.375); 6 power beta 5e-6 toward (0, 0.48, 0, 0.451, 0, 0.45).
// The 16-bit quantised storage of the paper (80 / 112 bits per pixel) is a follow-up.
//
// DENSE STACKS (agents/claude_mboit_robust_report.md; dozens of nested / stacked panes, b0 in the tens to
// hundreds). T = exp(-b0 F) multiplies every error in the reconstructed fraction F by b0. Three measures:
//   - T RELATIVE TO THE NEAREST LAYER (mbRelT): the reconstruction puts absorbance F(zn) x b0 in front of the
//     nearest layer zn, where there is none (eta x the canonical weight at zn). Dense, that made EVERY layer's
//     T ~ 0: a x T underflowed the RGBA16F sums (subnormal / flushed), sum(a T) went to 0 and the resolve
//     drew black; just above it the sums kept a few subnormal steps (blocky colour). T is now taken
//     relative to F(zn): the nearest layer has T = 1, the colour renormalisation is unchanged (a per-pixel
//     factor), and the glow uses the same T. The cutoff stays the absolute conservative bound (mbCutoff).
//     Known limit: when the nearest layer is a faint pane in front of the dense stack (not part of it), the
//     stack's front layer still carries the overestimation and the pane dominates the colour -- as before.
//   - BIAS x max(1, b0 / 16) (mbBiasScale): the fp32 additive moment sums round at ~1e-7 of their magnitude;
//     at the paper's fixed beta that noise, times b0, flickered T pixel to pixel (speckle in dense stacks). A
//     stack of b0 <= 16 keeps the paper's beta exactly (two near-opaque texels, od 9.2 each, already pass it).
//   - OVERESTIMATION eta + 0.5 x clamp((b0 - 32) / 32, 0, 1) (mbEtaFor): past ~32 the front layers dominate
//     the exact result; the reconstruction leans toward the lower bound on T so they do here too. A stack of
//     b0 <= 32 keeps the paper's 0.25 exactly (one near-opaque texel is od 9.2: four of them reach 32).
#ifndef CLEAN_MBOIT_GLSL
#define CLEAN_MBOIT_GLSL

#ifdef MB_SET
// The module's set (LLCleanAlphaMBOITVK): 0 / 1 the moment targets, 2 the shade sums, 3 the glow
// sums, 4 the revealage, 6 the nearest layer's warped depth (moment resolution, R32F, cleared to 2 =
// none; all SHADER_READ_ONLY_OPTIMAL, read with texelFetch), 7 the precomputed near fraction Fn = mbNearFraction(zn)
// per render pixel (R16_UNORM / R32F, written by P_CUTOFF), 8 the half-res cutoff prepass, 5 the params (written in
// the command stream: vkCmdUpdateBuffer, never by the host while a frame may read it), 9 the active-tile list SSBO.
// Bindings 0, 1 (moments A/B) use linear-clamp sampler2D for hardware bilinear half-res reads;
// bindings 6, 8 (near depth, half-res cutoff) use nearest-clamp sampler2D for hardware textureGather.
// texelFetch() remains valid on all four in full-res mode.
layout(set = MB_SET, binding = 0) uniform sampler2D uMbMomA;
layout(set = MB_SET, binding = 1) uniform sampler2D uMbMomB;
layout(set = MB_SET, binding = 2) uniform texture2D uMbSum;
layout(set = MB_SET, binding = 3) uniform texture2D uMbGlow;
layout(set = MB_SET, binding = 4) uniform texture2D uMbReveal;
layout(set = MB_SET, binding = 6) uniform sampler2D uMbNear;
layout(set = MB_SET, binding = 7) uniform utexture2D uMbNearFn;
layout(set = MB_SET, binding = 8) uniform sampler2D uMbHalfCut;
layout(set = MB_SET, binding = 10) uniform texture2D uAvExtC;
layout(set = MB_SET, binding = 11) uniform texture2D uAvExtD;
layout(set = MB_SET, binding = 12) uniform texture2D uAvBounds;
layout(set = MB_SET, binding = 13) uniform sampler2D uAvFrontDepth;
layout(set = MB_SET, binding = 14, rg32f) writeonly uniform image2D uAvBoundsOut;
layout(std140, set = MB_SET, binding = 5) uniform MbParamsBlock
{
    vec4  warp;    // x ln zmin, y 2 / (ln zmax - ln zmin), z zmin, w zmax (view depth, m)
    vec4  knobs;   // x cutoff epsilon (transmittance), y overestimation eta, z full-tier weight, w fade band
    uvec4 sizes;   // x moment target w | h << 16, y render w | h << 16, z 0=full, 1=half manual, 2=half hw bilinear, w moment mode
    uvec4 flags;   // x debug bits (MBD_* | MB_FLAG_AV_FRONT), y 1 = cutoff on, z orthographic, w 1 = one shade pass (no tiers)
} mb;
// Optional pipeline specialization for OIT mode (0 = dynamic from mb.sizes.w, 1 = 4 moments, 2 = 6 moments, 3 = AVBOIT 16-slice):
// lets the SPIR-V / GPU compiler dead-strip unused reconstruction branches per mode.
layout(constant_id = 24) const uint kSpecMbMode = 0u;
uint mbActiveMode() { return kSpecMbMode != 0u ? kSpecMbMode : mb.sizes.w; }
#endif

// Debug and mode flags (mb.flags.x; lower 4 bits are RenderVKMBOITDebug)
const uint MBD_TIER  = 1u;   // shade: each fragment painted by its tier (green full, yellow fading, blue cheap)
const uint MBD_TRANS = 2u;   // resolve: b0 / -ln(cutoff) in grey (white: the cutoff can drop layers), red where it did
const uint MBD_COUNT = 4u;   // resolve: the culled fraction (green none .. red all), brightness log2(layer count) (64 = full)
const uint MBD_NOCUT = 8u;   // cutoff pass writes the opaque depth only (A/B of the early-Z cut)
const uint MB_FLAG_AV_FRONT = 16u;  // AVBOIT: uAvFrontDepth holds valid reversed-Z front alpha depth from g_bs_pick

// Smallest coverage a moments fragment adds; the absorbance clamp (od <= -ln(1 - 0.9999) = 9.2).
const float MB_MIN_A = 1.0 / 1024.0;
const float MB_MAX_A = 0.9999;
float mbOpticalDepth(float a) { return -log(1.0 - clamp(a, 0.0, MB_MAX_A)); }

// Warped depth (paper section 3.3): logarithmic over [zmin, zmax] onto [-1, 1].
float mbWarpWith(float zv, vec4 w) { return clamp((log(max(zv, w.z)) - w.x) * w.y - 1.0, -1.0, 1.0); }

float mbSafe(float d) { return abs(d) > 1e-12 ? d : (d < 0.0 ? -1e-12 : 1e-12); }

// ---- 4 POWER MOMENTS ----
// m = (b1, b2, b3, b4) / b0. Returns A / b0 in [0, 1]: the fraction of the absorbance in front of z,
// eta the weight of the query point itself (0: lower bound on the absorbance = UPPER bound on T).
// Hankel system H c = (1, z, z^2) by LDL^T, the quadratic c2 x^2 + c1 x + c0 gives the other two
// support points of the canonical distribution through z; the quadratic interpolating
// (z, eta), (x1, [x1 < z]), (x2, [x2 < z]) has expectation a0 + a1 m1 + a2 m2 under it.
// bk: the bias scale (mbBiasScale).
// Pre-factored Hankel LDL^T (mbFactor4 / mbEval4): factor once per pixel and reuse across the
// cutoff bisection and the nearest-layer fraction Fn (clean_mb_cutoff.frag).
struct MbHankel4 { float m1, m2, l21, id1, id2; };
MbHankel4 mbFactor4(vec4 m, float bk)
{
    m = mix(m, vec4(0.0, 0.375, 0.0, 0.375), 5e-7 * bk);
    const float m1 = m.x, m2 = m.y, m3 = m.z, m4 = m.w;
    const float d1 = m2 - m1 * m1;
    const float id1 = 1.0 / mbSafe(d1);
    const float l21 = (m3 - m1 * m2) * id1;
    const float d2 = m4 - m2 * m2 - l21 * l21 * d1;
    const float id2 = 1.0 / mbSafe(d2);
    return MbHankel4(m1, m2, l21, id1, id2);
}
float mbEval4(MbHankel4 h, float z, float eta)
{
    float y1 = z - h.m1;
    float y2 = z * z - h.m2 - h.l21 * y1;
    y1 *= h.id1;
    y2 *= h.id2;
    const float c2 = y2;
    const float c1 = y1 - h.l21 * c2;
    const float c0 = 1.0 - h.m1 * c1 - h.m2 * c2;
    float x1, x2;
    if (abs(c2) < 1e-12 * max(max(abs(c1), abs(c0)), 1e-30))
    {   // (degenerate: one finite root)
        x1 = abs(c1) > 1e-30 ? -c0 / c1 : 2.0;
        x2 = 1e6;
    }
    else
    {
        const float p = c1 / c2, q = c0 / c2;
        const float r = sqrt(max(0.25 * p * p - q, 0.0));
        x1 = -0.5 * p - r;
        x2 = -0.5 * p + r;
    }
    const float f1 = x1 < z ? 1.0 : 0.0, f2 = x2 < z ? 1.0 : 0.0;
    const float f01 = (f1 - eta) / mbSafe(x1 - z);
    const float f12 = (f2 - f1) / mbSafe(x2 - x1);
    const float f012 = (f12 - f01) / mbSafe(x2 - z);
    const float a2 = f012;
    const float a1 = f01 - f012 * (z + x1);
    const float a0 = eta - f01 * z + f012 * z * x1;
    const float F = a0 + a1 * h.m1 + a2 * h.m2;
    return (F >= 0.0) ? min(F, 1.0) : 0.0;   // (NaN -> 0: nothing in front)
}
float mbFraction4(vec4 m, float z, float eta, float bk)
{
    return mbEval4(mbFactor4(m, bk), z, eta);
}

// ---- 6 POWER MOMENTS ----
// m = (b1..b4) / b0, n = (b5, b6) / b0. Hankel 4 x 4 by LDL^T, the cubic's three real roots
// (trigonometric form of the depressed cubic), the cubic interpolant by divided differences.
vec4 mbPolyMulRoot(vec4 p, float r) { return vec4(-r * p.x, p.x - r * p.y, p.y - r * p.z, p.z - r * p.w); }
struct MbHankel6 { float b1, b2, b3, l21, l31, l32, id1, id2, id3; };
MbHankel6 mbFactor6(vec4 m, vec2 n, float bk)
{
    m = mix(m, vec4(0.0, 0.48, 0.0, 0.451), 5e-6 * bk);
    n = mix(n, vec2(0.0, 0.45), 5e-6 * bk);
    const float b1 = m.x, b2 = m.y, b3 = m.z, b4 = m.w, b5 = n.x, b6 = n.y;
    // H = [[1 b1 b2 b3] [b1 b2 b3 b4] [b2 b3 b4 b5] [b3 b4 b5 b6]] = L D L^T
    const float l10 = b1, l20 = b2, l30 = b3;
    const float d1 = b2 - b1 * b1;
    const float id1 = 1.0 / mbSafe(d1);
    const float l21 = (b3 - l20 * l10) * id1;
    const float l31 = (b4 - l30 * l10) * id1;
    const float d2 = b4 - l20 * l20 - l21 * l21 * d1;
    const float id2 = 1.0 / mbSafe(d2);
    const float l32 = (b5 - l30 * l20 - l31 * l21 * d1) * id2;
    const float d3 = b6 - l30 * l30 - l31 * l31 * d1 - l32 * l32 * d2;
    const float id3 = 1.0 / mbSafe(d3);
    return MbHankel6(b1, b2, b3, l21, l31, l32, id1, id2, id3);
}
float mbEval6(MbHankel6 h, float z, float eta)
{
    // L y = (1, z, z^2, z^3); y /= D; L^T c = y
    const float y0 = 1.0;
    float y1 = z - h.b1 * y0;
    float y2 = z * z - h.b2 * y0 - h.l21 * y1;
    float y3 = z * z * z - h.b3 * y0 - h.l31 * y1 - h.l32 * y2;
    y1 *= h.id1; y2 *= h.id2; y3 *= h.id3;
    const float c3 = y3;
    const float c2 = y2 - h.l32 * c3;
    const float c1 = y1 - h.l21 * c2 - h.l31 * c3;
    const float c0 = y0 - h.b1 * c1 - h.b2 * c2 - h.b3 * c3;
    // roots of c3 x^3 + c2 x^2 + c1 x + c0
    vec3 x;
    if (abs(c3) < 1e-12 * max(max(abs(c2), abs(c1)), max(abs(c0), 1e-30)))
    {
        const float p = c1 / mbSafe(c2), q = c0 / mbSafe(c2);
        const float r = sqrt(max(0.25 * p * p - q, 0.0));
        x = vec3(-0.5 * p - r, -0.5 * p + r, 1e6);
    }
    else
    {
        const float a = c2 / c3, b = c1 / c3, c = c0 / c3;
        const float p = b - a * a / 3.0;
        const float q = 2.0 * a * a * a / 27.0 - a * b / 3.0 + c;
        const float pn = min(p, -1e-20);   // (three real roots: p < 0; the bias keeps it there)
        const float s = 2.0 * sqrt(-pn / 3.0);
        const float arg = clamp(3.0 * q / (pn * s), -1.0, 1.0);   // = (3q / 2p) sqrt(-3 / p)
        const float th = acos(arg) / 3.0;
        x = s * vec3(cos(th), cos(th - 2.0943951), cos(th - 4.1887902)) - a / 3.0;
    }
    const float f1 = x.x < z ? 1.0 : 0.0, f2 = x.y < z ? 1.0 : 0.0, f3 = x.z < z ? 1.0 : 0.0;
    // divided differences on the nodes (z, x1, x2, x3)
    const float d01 = (f1 - eta) / mbSafe(x.x - z);
    const float d12 = (f2 - f1) / mbSafe(x.y - x.x);
    const float d23 = (f3 - f2) / mbSafe(x.z - x.y);
    const float d012 = (d12 - d01) / mbSafe(x.y - z);
    const float d123 = (d23 - d12) / mbSafe(x.z - x.x);
    const float d0123 = (d123 - d012) / mbSafe(x.z - z);
    // Newton form -> monomials: ((d0123 (x - x2) + d012) (x - x1) + d01) (x - z) + eta
    // (coefficients lowest degree first)
    vec4 P = vec4(d0123, 0.0, 0.0, 0.0);
    P = mbPolyMulRoot(P, x.y); P.x += d012;
    P = mbPolyMulRoot(P, x.x); P.x += d01;
    P = mbPolyMulRoot(P, z);   P.x += eta;
    const float F = P.x + P.y * h.b1 + P.z * h.b2 + P.w * h.b3;
    return (F >= 0.0) ? min(F, 1.0) : 0.0;
}
float mbFraction6(vec4 m, vec2 n, float z, float eta, float bk)
{
    return mbEval6(mbFactor6(m, n, bk), z, eta);
}

// Combined cutoff bisection (eta = 0, absolute conservative bound) + nearest-layer fraction Fn (at zn, eta)
// on ONE already-factored Hankel system and ONE mbEval4 / mbEval6 call site:
//   i = -2: Fn at (zn, eta) when wantNear
//   i = -1: cutoff test at (1.0, 0.0) when wantCut (returns zc = 2.0 when F(1, 0) < need)
//   i = 0..13: 14 bisection steps at (0.5 * (lo + hi), 0.0)
void mbCutoffAndNear4(MbHankel4 h, float b0, float zn, bool doCut, float eps, bool wantNear, float eta,
                      out float zc, out float nearFn)
{
    zc = 2.0;
    nearFn = 0.0;
    const float need = doCut ? -log(max(eps, 1e-30)) / b0 : 2.0;
    const bool wantCut = doCut && need < 1.0;
    const bool doNear = wantNear && zn <= 1.0;
    if (!doNear && !wantCut) return;
    float lo = clamp(zn, -1.0, 1.0), hi = 1.0;
    for (int i = doNear ? -2 : -1; i < 14; ++i)
    {
        const float z = (i == -2) ? zn : ((i == -1) ? 1.0 : 0.5 * (lo + hi));
        const float e = (i == -2) ? eta : 0.0;
        const float F = mbEval4(h, z, e);
        if (i == -2) { nearFn = F; if (!wantCut) break; }
        else if (i == -1) { if (F < need) break; }
        else
        {
            if (F >= need) hi = z; else lo = z;
            if (i == 13) zc = hi;
        }
    }
}
void mbCutoffAndNear6(MbHankel6 h, float b0, float zn, bool doCut, float eps, bool wantNear, float eta,
                      out float zc, out float nearFn)
{
    zc = 2.0;
    nearFn = 0.0;
    const float need = doCut ? -log(max(eps, 1e-30)) / b0 : 2.0;
    const bool wantCut = doCut && need < 1.0;
    const bool doNear = wantNear && zn <= 1.0;
    if (!doNear && !wantCut) return;
    float lo = clamp(zn, -1.0, 1.0), hi = 1.0;
    for (int i = doNear ? -2 : -1; i < 14; ++i)
    {
        const float z = (i == -2) ? zn : ((i == -1) ? 1.0 : 0.5 * (lo + hi));
        const float e = (i == -2) ? eta : 0.0;
        const float F = mbEval6(h, z, e);
        if (i == -2) { nearFn = F; if (!wantCut) break; }
        else if (i == -1) { if (F < need) break; }
        else
        {
            if (F >= need) hi = z; else lo = z;
            if (i == 13) zc = hi;
        }
    }
}
float mbCutoffFactored4(MbHankel4 h, float b0, float zn, float eps)
{
    float zc, dummy;
    mbCutoffAndNear4(h, b0, zn, true, eps, false, 0.0, zc, dummy);
    return zc;
}
float mbCutoffFactored6(MbHankel6 h, float b0, float zn, float eps)
{
    float zc, dummy;
    mbCutoffAndNear6(h, b0, zn, true, eps, false, 0.0, zc, dummy);
    return zc;
}

// DENSE-STACK SCALES (the header): the bias grows with b0 past 16, the overestimation past 32.
const float MB_BIAS_B0 = 16.0;
const float MB_ETA_B0  = 32.0;
float mbBiasScale(float b0) { return max(1.0, b0 * (1.0 / MB_BIAS_B0)); }
float mbEtaFor(float b0, float eta) { return eta + 0.5 * clamp((b0 - MB_ETA_B0) * (1.0 / MB_ETA_B0), 0.0, 1.0); }

// The fraction of b0 in front of warped depth z (mode 1: momB unused but b0 in momB.x elsewhere).
float mbFraction(uint mode, vec4 momA, vec4 momB, float z, float eta)
{
    const float b0 = momB.x;
    if (!(b0 > 1e-7)) return 0.0;
    const float ib = 1.0 / b0;
    const float bk = mbBiasScale(b0);
    return mode == 2u ? mbFraction6(momA * ib, momB.yz * ib, z, eta, bk) : mbFraction4(momA * ib, z, eta, bk);
}
// The fraction in front of the NEAREST layer zn (2 or more: none) at the pixel's eta: the reference every T is
// taken relative to.
float mbNearFraction(uint mode, vec4 momA, vec4 momB, float zn, float eta)
{
    return zn <= 1.0 ? mbFraction(mode, momA, momB, zn, eta) : 0.0;
}
// T in front of z RELATIVE TO THE NEAREST LAYER: exp(-b0 max(F(z) - Fn, 0)) at the dense-stack eta of the
// base overestimation etaBase, with Fn = mbNearFraction(mode, momA, momB, zn, eta) precomputed once per render
// pixel in the cutoff pass (uMbNearFn). The nearest layer has T = 1; deeper ones keep the reconstruction's shape.
float mbRelT(uint mode, vec4 momA, vec4 momB, float Fn, float z, float etaBase)
{
    const float b0 = momB.x;
    if (!(b0 > 1e-7)) return 1.0;
    const float eta = mbEtaFor(b0, etaBase);
    return exp(-b0 * max(mbFraction(mode, momA, momB, z, eta) - Fn, 0.0));
}

// CUTOFF: the smallest warped depth (in [-1, 1]) at which the upper-bound transmittance is <= eps,
// or 2.0 when none (the bound is monotone in z). Bisection; the returned depth is the FAR end of
// the final bracket, so every depth in front of it has an upper bound above eps. ABSOLUTE and eta = 0
// on purpose, not mbRelT: a culled layer also leaves the revealage, so only a layer whose TRUE
// transmittance is provably under eps may go (a cut on the relative T dropped a whole dense stack behind
// one faint pane, and the background showed through it). The bracket starts at the nearest layer zn:
// nothing lies in front of it, and there fp32 F is not reliably monotone (a spurious bump would cut
// every layer).
float mbCutoff(uint mode, vec4 momA, vec4 momB, float zn, float eps)
{
    const float b0 = momB.x;
    if (!(b0 > 1e-7)) return 2.0;
    const float need = -log(max(eps, 1e-30)) / b0;   // the fraction of b0 that must lie in front
    if (need >= 1.0) return 2.0;                      // (even everything in front keeps T above eps)
    if (mbFraction(mode, momA, momB, 1.0, 0.0) < need) return 2.0;
    float lo = clamp(zn, -1.0, 1.0), hi = 1.0;
    for (int i = 0; i < 14; ++i)
    {
        const float mid = 0.5 * (lo + hi);
        if (mbFraction(mode, momA, momB, mid, 0.0) >= need) hi = mid; else lo = mid;
    }
    return hi;
}

// 12-knot 1D transmittance LUT over [zn, zEnd] (RGBA32UI, packed once per multi-layer pixel in P_CUTOFF):
// .x = packUnorm2x16((z0, z1) mapped from [-1,1] to [0,1]), or 0 for single-layer/empty (T = 1.0);
// .y/.z/.w = 12 x 8-bit knots of T_rel(z) at k/12 (k = 1..12; k = 0 is implicitly 1.0).
uvec4 mbPackTransLut4(MbHankel4 h, float b0, float zn, float zEnd, float eta)
{
    if (!(b0 > 1e-7) || zn > 0.9995) return uvec4(0u);
    const float z0 = clamp(zn, -1.0, 0.9995);
    const float z1 = clamp(max(zEnd, z0 + 1e-3), z0 + 1e-3, 1.0);
    const uint hdr = packUnorm2x16(vec2(z0 * 0.5 + 0.5, z1 * 0.5 + 0.5));
    const vec2 zz = unpackUnorm2x16(hdr) * 2.0 - 1.0;
    if (hdr == 0u || zz.y <= zz.x + 1e-5) return uvec4(0u);
    const float fn0 = mbEval4(h, zz.x, eta);
    uint w1 = 0u, w2 = 0u, w3 = 0u;
    for (uint k = 1u; k <= 12u; ++k)
    {
        const float zk = mix(zz.x, zz.y, float(k) * (1.0 / 12.0));
        const float tk = exp(-b0 * max(mbEval4(h, zk, eta) - fn0, 0.0));
        const uint q = uint(clamp(tk * 255.0 + 0.5, 0.0, 255.0));
        const uint sh = ((k - 1u) & 3u) * 8u;
        if (k <= 4u) w1 |= q << sh;
        else if (k <= 8u) w2 |= q << sh;
        else w3 |= q << sh;
    }
    return uvec4(hdr, w1, w2, w3);
}
uvec4 mbPackTransLut6(MbHankel6 h, float b0, float zn, float zEnd, float eta)
{
    if (!(b0 > 1e-7) || zn > 0.9995) return uvec4(0u);
    const float z0 = clamp(zn, -1.0, 0.9995);
    const float z1 = clamp(max(zEnd, z0 + 1e-3), z0 + 1e-3, 1.0);
    const uint hdr = packUnorm2x16(vec2(z0 * 0.5 + 0.5, z1 * 0.5 + 0.5));
    const vec2 zz = unpackUnorm2x16(hdr) * 2.0 - 1.0;
    if (hdr == 0u || zz.y <= zz.x + 1e-5) return uvec4(0u);
    const float fn0 = mbEval6(h, zz.x, eta);
    uint w1 = 0u, w2 = 0u, w3 = 0u;
    for (uint k = 1u; k <= 12u; ++k)
    {
        const float zk = mix(zz.x, zz.y, float(k) * (1.0 / 12.0));
        const float tk = exp(-b0 * max(mbEval6(h, zk, eta) - fn0, 0.0));
        const uint q = uint(clamp(tk * 255.0 + 0.5, 0.0, 255.0));
        const uint sh = ((k - 1u) & 3u) * 8u;
        if (k <= 4u) w1 |= q << sh;
        else if (k <= 8u) w2 |= q << sh;
        else w3 |= q << sh;
    }
    return uvec4(hdr, w1, w2, w3);
}
float mbLutKnot(uvec4 lut, uint k)
{
    const uint idx = k - 1u;
    const uint w = (idx < 4u) ? lut.y : ((idx < 8u) ? lut.z : lut.w);
    return float((w >> ((idx & 3u) * 8u)) & 0xFFu) * (1.0 / 255.0);
}
float mbSampleTransLut(uvec4 lut, float z)
{
    if (lut.x == 0u) return 1.0;
    const vec2 zz = unpackUnorm2x16(lut.x) * 2.0 - 1.0;
    const float u = clamp((z - zz.x) / max(zz.y - zz.x, 1e-5), 0.0, 1.0) * 12.0;
    const uint i0 = min(uint(u), 11u);
    const float f = u - float(i0);
    const float t0 = (i0 == 0u) ? 1.0 : mbLutKnot(lut, i0);
    const float t1 = mbLutKnot(lut, i0 + 1u);
    return mix(t0, t1, f);
}

#if defined(MB_SET) && !defined(CLEAN_STAGE_VERT)
// ---- AVBOIT (mode 3): 16-slice adaptive volumetric Beer-Lambert OIT ----
// Four RGBA16F additive MRTs hold optical depth across 16 slices spanning each cell's adaptive
// warped-depth bounds (uAvBounds: wLo, wHi). Prefix sums live in four vec4 registers (AvPrefix)
// rather than a dynamically indexed float[17] array so drivers never spill to local memory.
struct AvPrefix { vec4 p0, p1, p2, p3; };

void avLoadPrefix(ivec2 cell, out vec2 bnd, out AvPrefix P)
{
    bnd = texelFetch(uAvBounds, cell, 0).rg;
    const vec4 e0 = clamp(texelFetch(uMbMomA, cell, 0), vec4(0.0), vec4(1024.0));
    const vec4 e1 = clamp(texelFetch(uMbMomB, cell, 0), vec4(0.0), vec4(1024.0));
    const vec4 e2 = clamp(texelFetch(uAvExtC, cell, 0), vec4(0.0), vec4(1024.0));
    const vec4 e3 = clamp(texelFetch(uAvExtD, cell, 0), vec4(0.0), vec4(1024.0));
    float s = e0.x; P.p0.x = s;
    s += e0.y;      P.p0.y = s;
    s += e0.z;      P.p0.z = s;
    s += e0.w;      P.p0.w = s;
    s += e1.x;      P.p1.x = s;
    s += e1.y;      P.p1.y = s;
    s += e1.z;      P.p1.z = s;
    s += e1.w;      P.p1.w = s;
    s += e2.x;      P.p2.x = s;
    s += e2.y;      P.p2.y = s;
    s += e2.z;      P.p2.z = s;
    s += e2.w;      P.p2.w = s;
    s += e3.x;      P.p3.x = s;
    s += e3.y;      P.p3.y = s;
    s += e3.z;      P.p3.z = s;
    s += e3.w;      P.p3.w = s;
}

float avReadPrefix(AvPrefix P, int idx)
{
    // S[0] = 0, S[1..4] = p0, S[5..8] = p1, S[9..12] = p2, S[13..16] = p3.
    if (idx <= 0) return 0.0;
    const int k = idx - 1;
    const vec4 v = (k < 4) ? P.p0 : ((k < 8) ? P.p1 : ((k < 12) ? P.p2 : P.p3));
    const int c = k & 3;
    return (c == 0) ? v.x : ((c == 1) ? v.y : ((c == 2) ? v.z : v.w));
}

float avEvalOpticalDepth(AvPrefix P, vec2 bnd, float z)
{
    // Half-slice left shift zeroes self-attenuation across the lower half of each slice and caps
    // worst-case self-attenuation at 0.0625 * od; clamping f at 15.0 applies full slices 0..14
    // to any fragment behind bnd.y without self-attenuating slice 15.
    const float u = (z - bnd.x) / max(bnd.y - bnd.x, 1e-4);
    const float f = clamp(u * 15.0 - 0.5, 0.0, 15.0);
    const int i0 = min(int(floor(f)), 14);
    const float s0 = avReadPrefix(P, i0);
    const float s1 = avReadPrefix(P, i0 + 1);
    return mix(s0, s1, f - float(i0));
}

// Conservative warped cutoff depth for one AVBOIT cell: first integer slice boundary k in [1..15]
// with S[k] >= -ln(eps). Integer ceiling bin k cannot self-cull any fragment regardless of od.
float avCellCutoff(AvPrefix P, vec2 bnd, float zn, float eps, bool halfRes)
{
    const float need = -log(max(eps, 1e-30));
    if (P.p3.z < need) return 2.0;   // S[15] < need
    int kCut;
    if (P.p1.w >= need)
    {
        if (P.p0.w >= need)
            kCut = (P.p0.x >= need) ? 1 : ((P.p0.y >= need) ? 2 : ((P.p0.z >= need) ? 3 : 4));
        else
            kCut = (P.p1.x >= need) ? 5 : ((P.p1.y >= need) ? 6 : ((P.p1.z >= need) ? 7 : 8));
    }
    else
    {
        if (P.p2.w >= need)
            kCut = (P.p2.x >= need) ? 9 : ((P.p2.y >= need) ? 10 : ((P.p2.z >= need) ? 11 : 12));
        else
            kCut = (P.p3.x >= need) ? 13 : ((P.p3.y >= need) ? 14 : 15);
    }
    const float kPos = halfRes ? min(float(kCut) + 0.25, 15.0) : float(kCut);
    const float zc = mix(bnd.x, bnd.y, kPos * (1.0 / 15.0));
    return (zc <= zn + 1e-4) ? 2.0 : clamp(zc, -1.0, 1.0);
}

uvec4 avPackTransLutSingle(AvPrefix P, vec2 bnd, float zn, float zEnd)
{
    if (!(P.p3.w > 1e-7) || zn > 0.9995) return uvec4(0u);
    const float z0 = clamp(zn, -1.0, 0.9995);
    const float z1 = clamp(max(zEnd, z0 + 1e-3), z0 + 1e-3, 1.0);
    const uint hdr = packUnorm2x16(vec2(z0 * 0.5 + 0.5, z1 * 0.5 + 0.5));
    const vec2 zz = unpackUnorm2x16(hdr) * 2.0 - 1.0;
    if (hdr == 0u || zz.y <= zz.x + 1e-5) return uvec4(0u);
    const float od0 = avEvalOpticalDepth(P, bnd, zz.x);
    const float dz = (zz.y - zz.x) * (1.0 / 12.0);
    const float negLog2E = -1.44269504;
    const vec4 ta = exp2(max(vec4(
        avEvalOpticalDepth(P, bnd, zz.x + dz * 1.0),
        avEvalOpticalDepth(P, bnd, zz.x + dz * 2.0),
        avEvalOpticalDepth(P, bnd, zz.x + dz * 3.0),
        avEvalOpticalDepth(P, bnd, zz.x + dz * 4.0)) - od0, vec4(0.0)) * negLog2E);
    const vec4 tb = exp2(max(vec4(
        avEvalOpticalDepth(P, bnd, zz.x + dz * 5.0),
        avEvalOpticalDepth(P, bnd, zz.x + dz * 6.0),
        avEvalOpticalDepth(P, bnd, zz.x + dz * 7.0),
        avEvalOpticalDepth(P, bnd, zz.x + dz * 8.0)) - od0, vec4(0.0)) * negLog2E);
    const vec4 tc = exp2(max(vec4(
        avEvalOpticalDepth(P, bnd, zz.x + dz * 9.0),
        avEvalOpticalDepth(P, bnd, zz.x + dz * 10.0),
        avEvalOpticalDepth(P, bnd, zz.x + dz * 11.0),
        avEvalOpticalDepth(P, bnd, zz.x + dz * 12.0)) - od0, vec4(0.0)) * negLog2E);
    return uvec4(hdr, packUnorm4x8(ta), packUnorm4x8(tb), packUnorm4x8(tc));
}
#endif

#endif   // CLEAN_MBOIT_GLSL
