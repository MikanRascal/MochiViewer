// vkclean — THE NEAR-OPAQUE RULE for alpha-blend texels (RenderVKAlphaDepthPrepass,
// RenderVKBlendOpaqueGBuffer). One function decides, for every pass that asks, whether a
// blend fragment counts as opaque this frame:
//   - the alpha-blend depth pre-pass (clean_prepass_blend.frag; the depth + normal / + motion /
//     motion-only flavours of clean_prepass_normal.frag and clean_prepass_motion.frag,
//     PREPASS_BLEND) writes its depth (+ the attachment set in force);
//   - the G-buffer's blend draws (clean_draw.frag CLEAN_GBUFFER_BLEND, EQUAL after it) take
//     it, so the deferred lighting lights it as any opaque surface: AO, the denoised shadow
//     masks, SSR, GI, motion vectors -- a blended mesh body looks like a masked one;
//   - pass 2's lit FS (the push word's BLEND_GBUF_PUSH bit, only on frames whose G-buffer took
//     the lists) skips it before any lighting, with a margin over the threshold: a texel the
//     G-buffer rounded just under 0.99 is still shaded and blended here (over itself at worst),
//     never left as a hole. The soft fringe below the threshold blends exactly as before.
// Not a rule of its own anywhere else: the three includers keep no copy of the threshold.
// Includers provide ssr (clean_frame_info.glsl: Highlight Transparent, alphaKeeps) and the
// rez-fx helpers (gmdx_rezfx.glsl GMDX_REZFX_FS: rezfxFadeOpacity, REZFX_DYING) first.
//
// AVATAR DENSE LAYER (RenderVKAvatarAlphaDepthThreshold, LLCleanRendererVK kPushAvDepthPre): the same
// rule at the avatar threshold T writes an avatar's dense blend texels into the AVATAR depth
// (mAvDepth: a copy of pass 1's final depth + these texels), which only the avatars' own blend draws
// test: per pixel only the nearest dense surface of an avatar shades and blends, over the opaque
// scene behind it (the avatar's own opaque body / face included -- they are in the copy, lit
// underneath, and blend-under exactly as today) and over the world's blend layers (which keep the
// main depth). Never the main depth: nothing that lights or reads it sees a ghost as opaque.
// T lives in ssr.history_time.y (-1: off this frame). The rule only REMOVES blend-over-blend within
// an avatar (and, through the one shared target, behind another avatar's dense surface).
// AVATAR GLASS (#1684): a SMOOTH PBR layer (roughness factor below kAvatarGlassRough) is glass -- a visor,
// a lens, a cornea -- made to be seen through at any alpha, with a layer of the same avatar under it (a
// face display under a helmet visor, an iris under the cornea). It never writes the avatar depth, so the
// layer under it blends behind it as in every other viewer; it still tests the avatar depth itself. Only
// the factor is read (no ORM fetch in the pre-pass): the map only lowers the roughness, so a face the
// factor calls rough stays dense. Skin, hair and cloth are rough; legacy faces are never glass here.
const float kAvatarGlassRough = 0.2;
bool avatarGlass(uint matFlags, float roughFactor)
{
    return (matFlags & 64u) != 0u && roughFactor < kAvatarGlassRough;
}
#ifndef CLEAN_BLEND_DEPTH_RULE_GLSL
#define CLEAN_BLEND_DEPTH_RULE_GLSL
const float kBlendDepthAlpha = 0.99;    // faded alpha at or above this: near-opaque
const float kBlendSkipMargin = 0.005;   // pass 2 skips only this far above it (rounding guard)
const float kBlendSkipAlpha  = kBlendDepthAlpha + kBlendSkipMargin;   // pass 2's skip threshold
// Draw push pad0: this frame's G-buffer took the alpha lists. Bit 31: clear of the VISR_* bits
// (0-2) and of the cluster path's view index, which its draws carry in the same word.
const uint  BLEND_GBUF_PUSH  = 0x80000000u;
// The avatar alpha depth is live this recording (mAvDepth built; its readers test avatar faces
// against it), and its threshold.
bool  avatarDepthLive()      { return ssr.history_time.y > 0.0; }
float avatarDepthThreshold() { return ssr.history_time.y; }
// base_a: the face's alpha product (material factor x tint x texel, the lit FS's evaluation
// order); alpha_cutoff: the material's (< 0 = none); flags: the instance flags; threshold: the
// faded alpha a dense texel reaches -- kBlendDepthAlpha for the passes that write the near-opaque
// texels, kBlendSkipAlpha for pass 2's skip, avatarDepthThreshold() for the avatar pre-pass.
// The pre-pass flavours may discard a single-sided back face before sampling (cheaper); it is
// still this rule that says so, so pass 2 agrees on a rez-fx cut surface's back (rezfxBack).
bool blendDepthKeeps(float base_a, float alpha_cutoff, uint flags, float threshold)
{
    if (!gl_FrontFacing && (flags & (256u | 8u)) == 0u) return false;    // single-sided back face (the lit FS may still draw a rez-fx cut)
    if ((flags & 65536u) != 0u) return false;                              // water exclusion surface: never a surface (the lit FS drops it too)
    if (ssr.ao_params2.z > 0.5) return false;                              // Highlight Transparent: everything shows through
    if ((flags & REZFX_DYING) != 0u) return false;                         // <GMDX> dying (rez effects): blends only
    if (base_a * rezfxFadeOpacity(flags) < threshold) return false;
    // the lit FS's cutoff (blend faces may carry one): THE rule unscaled (clean_alpha_rule.glsl -- a
    // strict subset of what the lit FS keeps: the coverage scale only raises the tested alpha)
    return alpha_cutoff < 0.0 || alphaKeeps(base_a, alpha_cutoff, 0.0, 0.0);
}

// UV-space Hashed Alpha Testing for avatar hair/eyelashes/lace (Wyman & McGuire 2017, I3D).
// Spatially deterministic in surface UV space (scale-adaptive via fwidth(uv)) with zero per-frame
// randomization so DLSS RR and TAA resolve subpixel coverage without guide flickering.
const uint BLEND_HASHED_AV_BIT = 0x20000000u;
const uint VFLAG_AV_CROWD      = 32768u; // VS-derived bit 15: Pass 1a (f8==4) = hashed avatar alpha; Pass 2 = crowd-simplified alpha
bool avHashedAlphaLive() { return (ssr.blend_policy.z & BLEND_HASHED_AV_BIT) != 0u; }
bool avHashedEligible(uint matFlags, float roughFactor, float specGloss, float envA, float faceA, uint flags)
{
    const bool isAvFace = (flags & 8u) == 0u
        && ((((flags & 1u) != 0u) && (flags & 524288u) == 0u) || (flags & 512u) != 0u);
    const bool isGlowing = ((matFlags >> 8u) & 0xFFu) != 0u;
    const bool isGlare = (matFlags & 64u) == 0u
        && (specGloss > 0.0 || ((matFlags & 16u) != 0u && envA > 0.0));
    return (flags & 2u) != 0u && isAvFace && (flags & (2048u | 65536u | REZFX_DYING)) == 0u
        && !avatarGlass(matFlags, roughFactor) && !isGlowing && !isGlare && faceA >= (1.0 / 255.0);
}
float avHash2(vec2 p)
{
    return fract(1.0e4 * sin(17.0 * p.x + p.y * 0.1) * (0.1 + abs(sin(p.y * 13.0 + p.x))));
}
float avHash3(vec3 p)
{
    return avHash2(vec2(avHash2(p.xy), p.z));
}
float avHashedThreshold(vec2 uv, float maxDeriv, uint seed)
{
    const float pixScale = 1.0 / max(maxDeriv, 1e-6);
    const float pixScaleLog = log2(pixScale);
    const vec2 pixScales = vec2(exp2(floor(pixScaleLog)), exp2(ceil(pixScaleLog)));
    const float z = float(seed & 1023u) * 0.0009765625;
    const vec2 alpha = vec2(avHash3(vec3(floor(pixScales.x * uv), z)),
                            avHash3(vec3(floor(pixScales.y * uv), z)));
    const float lerpFactor = fract(pixScaleLog);
    const float x = (1.0 - lerpFactor) * alpha.x + lerpFactor * alpha.y;
    const float a = min(lerpFactor, 1.0 - lerpFactor);
    const vec3 cases = vec3(x * x / max(2.0 * a * (1.0 - a), 1e-5),
                            (x - 0.5 * a) / max(1.0 - a, 1e-5),
                            1.0 - ((1.0 - x) * (1.0 - x) / max(2.0 * a * (1.0 - a), 1e-5)));
    const float t = (x < (1.0 - a)) ? ((x < a) ? cases.x : cases.y) : cases.z;
    return clamp(t, 1.0e-4, 1.0 - 1.0e-4);
}
bool blendOrHashedDepthKeeps(float base_a, float alpha_cutoff, uint flags,
                             uint matFlags, float roughFactor, float specGloss, float envA, float faceA,
                             vec2 uv, uint matId)
{
    // VS sets VFLAG_AV_CROWD (bit 15) on Pass 1a (f8 == 4) for the exact VSI_AV_STOCHASTIC instances
    // pruned from Pass 2, keeping Pass 1a and Pass 2 in per-instance parity.
    const bool hashed = avHashedAlphaLive() && ((flags & VFLAG_AV_CROWD) != 0u);
    // Compute derivatives in flat-uniform control flow before per-texel alpha branching.
    const float maxDeriv = hashed ? max(length(dFdx(uv)), length(dFdy(uv))) : 0.0;
    if (blendDepthKeeps(base_a, alpha_cutoff, flags, kBlendDepthAlpha)) return true;
    if (!hashed) return false;
    if (!gl_FrontFacing && (flags & (256u | 8u)) == 0u) return false;
    if (ssr.ao_params2.z > 0.5) return false;
    const float faded = base_a * rezfxFadeOpacity(flags);
    if (faded < (1.0 / 255.0)) return false;
    if (alpha_cutoff >= 0.0 && !alphaKeeps(base_a, alpha_cutoff, 0.0, 0.0)) return false;
    return faded >= avHashedThreshold(uv, maxDeriv, matId);
}
#endif
