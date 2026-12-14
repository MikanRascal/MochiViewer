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
    const uint mode = mbActiveMode();
    if (mode == 3u)
    {
        const float znt = texelFetch(uMbNear, t, 0).r;
        if (znt > 1.75) { outMbHalfCut = 3.0; return; }
        if (znt > 1.0)  { outMbHalfCut = 2.5; return; }
        vec2 bnd;
        AvPrefix P;
        avLoadPrefix(t, bnd, P);
        if (!(P.p3.w > 1e-7)) { outMbHalfCut = 2.5; return; }
        // Single-layer fast path: no extinction lies past the frontmost slice pair.
        const float uNear = clamp((znt - bnd.x) / max(bnd.y - bnd.x, 1e-4), 0.0, 1.0);
        const int sNear = min(int(floor(uNear * 15.0)) + 2, 16);
        if (P.p3.w - avReadPrefix(P, sNear) <= 1e-5) { outMbHalfCut = 2.5; return; }
        const float kz = pc.u_inv_view_proj[2][3];
        const bool doCut = mb.flags.y != 0u && (mb.flags.x & MBD_NOCUT) == 0u && mb.flags.z == 0u && abs(kz) >= 1e-12;
        if (!doCut || znt <= -0.95) { outMbHalfCut = 2.0; return; }
        outMbHalfCut = avCellCutoff(P, bnd, znt, mb.knobs.x, true);
        return;
    }
    const vec4 Bt = texelFetch(uMbMomB, t, 0);
    if (!(Bt.x > 1e-7))
    {
        outMbHalfCut = 3.0;
        return;
    }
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
    if (znt <= -0.95)
    {
        // Near-plane warp clamp guard: disable cutoff when nearest layer sits at the near plane.
        outMbHalfCut = 2.0;
        return;
    }
    const float ibt = 1.0 / Bt.x;
    const float bkt = mbBiasScale(Bt.x);
    const float ct = mode == 2u
        ? mbCutoffFactored6(mbFactor6(At * ibt, Bt.yz * ibt, bkt), Bt.x, znt, mb.knobs.x)
        : mbCutoffFactored4(mbFactor4(At * ibt, bkt), Bt.x, znt, mb.knobs.x);
    outMbHalfCut = (ct <= znt + 0.02) ? 2.0 : ct;
}
