#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_samplerless_texture_functions : require
// vkclean -- MBOIT HALF-RES CUTOFF PREPASS (RenderVKAlphaMBOIT + RenderVKMBOITHalfRes; LLCleanAlphaMBOITVK).
//
// Fullscreen pass at moment resolution (mMw x mMh = 1/4 render pixels): evaluates each half-res moment
// texel's conservative cutoff warped depth ONCE instead of up to 16x redundantly across overlapping 2x2
// neighbourhoods at full render resolution.
// Encoded R32F output (uMbHalfCut, read by full-res clean_mb_cutoff.frag):
//   3.0       : empty moment texel (Bt.x <= 1e-7) -- full-res skips MomA/MomB/Near fetches & cutoff
//   2.0       : non-empty moment texel, no cutoff (cutoff off, absorbance below -ln(eps), or F(1,0) < need)
//   [-1, 1]   : non-empty moment texel, conservative warped cutoff depth ct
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
    const float cnt = (mb.sizes.w == 2u) ? Bt.w : Bt.y;
    const float kz = pc.u_inv_view_proj[2][3];
    const bool doCut = mb.flags.y != 0u && (mb.flags.x & MBD_NOCUT) == 0u && mb.flags.z == 0u && abs(kz) >= 1e-12;
    if (!doCut || !(cnt > 1.5))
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
    outMbHalfCut = mb.sizes.w == 2u
        ? mbCutoffFactored6(mbFactor6(At * ibt, Bt.yz * ibt, bkt), Bt.x, znt, mb.knobs.x)
        : mbCutoffFactored4(mbFactor4(At * ibt, bkt), Bt.x, znt, mb.knobs.x);
}
