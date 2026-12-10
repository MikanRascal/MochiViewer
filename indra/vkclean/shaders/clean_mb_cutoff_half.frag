#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_samplerless_texture_functions : require
// vkclean -- MBOIT HALF-RES CUTOFF PREPASS (RenderVKAlphaMBOIT + RenderVKMBOITHalfRes; LLCleanAlphaMBOITVK).
//
// Fullscreen pass at moment resolution (mMw x mMh = 1/4 render pixels): evaluates each half-res moment
// texel's conservative cutoff warped depth ONCE instead of up to 16x redundantly across overlapping 2x2
// neighbourhoods at full render resolution.
// Encoded R32F output (uMbHalfCut, read by full-res clean_mb_cutoff.frag and CLEAN_MB_SHADE):
//   3.0       : empty moment texel (Bt.x <= 1e-7) - callers skip MomA/MomB/Near fetches & cutoff
//   2.5       : single-layer moment texel (cnt <= 1.5, Bt.x > 1e-7) - T = 1.0 when all 4 neighbors >= 2.25
//   2.0       : multi-layer moment texel, no cutoff (cutoff off, absorbance below -ln(eps), or F(1,0) < need)
//   [-1, 1]   : multi-layer moment texel, conservative warped cutoff depth ct
#include "clean_draw_view.glsl"
#define MB_SET 2
#include "clean_mboit.glsl"

layout(location = 0) out float outMbHalfCut;

void main()
{
    const ivec2 t = ivec2(gl_FragCoord.xy);
    const vec4 Bt = texelFetch(uMbMomB, t, 0);
    if (!(Bt.x > 1e-7))
    {
        outMbHalfCut = 3.0;
        return;
    }
    const uint mode = mbActiveMode();
    const float cnt = (mode == 2u) ? Bt.w : Bt.y;
    if (!(cnt > 1.5))
    {
        outMbHalfCut = 2.5;
        return;
    }
    const float kz = pc.u_inv_view_proj[2][3];
    const bool doCut = mb.flags.y != 0u && (mb.flags.x & MBD_NOCUT) == 0u && mb.flags.z == 0u && abs(kz) >= 1e-12;
    if (!doCut)
    {
        outMbHalfCut = 2.0;
        return;
    }
    const float negLogEps = -log(max(mb.knobs.x, 1e-30));
    if (negLogEps >= Bt.x)
    {
        outMbHalfCut = 2.0;
        return;
    }
    const vec4 At = texelFetch(uMbMomA, t, 0);
    const float znt = texelFetch(uMbNear, t, 0).r;
    const float ibt = 1.0 / Bt.x;
    const float bkt = mbBiasScale(Bt.x);
    outMbHalfCut = mode == 2u
        ? mbCutoffFactored6(mbFactor6(At * ibt, Bt.yz * ibt, bkt), Bt.x, znt, mb.knobs.x)
        : mbCutoffFactored4(mbFactor4(At * ibt, bkt), Bt.x, znt, mb.knobs.x);
}
