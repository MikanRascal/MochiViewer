#version 450
// vkclean -- (ported from GunMetal-DX, squeedledorf, LGPL 2.1, v0.3.0 cf5f1f4) SELECTION OUTLINE edge pass (RenderVKSelectionStyle 1,
// vkgfx/llcleanseloutlinevk.cpp). Reads the selection mask (clean_sel_mask.frag) and draws, blended
// over the finished frame:
//   * the outer contour: a pixel outside every selected face that has a selected pixel within
//     the line width -- coloured by that neighbour's kind, a visible one preferred, dimmed if
//     only occluded ones are near (and dropped then unless hidden selections are shown, or it
//     is the hover preview, which always shows through);
//   * face edges: where the face id changes between two VISIBLE selected pixels, on one side
//     only (the lower key), in the pixel's own kind colour -- so a selected box shows all its
//     visible edges, as LL's silhouette does. Occluded pixels carry no reliable face (the
//     hidden pass has no depth order), so they only add to the contour.
// The occluded bit never makes an edge by itself: where a wall cuts across an object, no line.
#extension GL_GOOGLE_include_directive : require
#include "clean_sel_outline_common.glsl"
#include "clean_selection_fg.glsl"
layout(constant_id=0) const bool kSelectionLinear=false;

layout(set = 0, binding = 0) uniform usampler2D uSelMask;
layout(location = 0) out vec4 outColor;

void main()
{
    const ivec2 px = ivec2(gl_FragCoord.xy);
    const ivec2 pmax = ivec2(p.dims.zw) - 1;
    const uint c = texelFetch(uSelMask, px, 0).r;
    const uint c_key = c & ~4u;
    const bool c_vis = (c & 4u) == 0u;
    const int r = int(p.params.x);
    const int r2 = r * r + r;   // a round-ish disc
    uint best = 0u;
    int bestD2 = r2 + 1;
    ivec2 bestPixel = px;
    bool interior = false;
    if (c != 0u)
    {
        // Interior face/kind edges: test 1-px 4-neighbours only so curved meshes with narrow
        // faces do not flood into thick boiling bands across the r-pixel disc.
        if (c_vis)
        {
            const ivec2 offs[4] = ivec2[4](ivec2(-1, 0), ivec2(1, 0), ivec2(0, -1), ivec2(0, 1));
            for (int i = 0; i < 4; ++i)
            {
                const uint n = texelFetch(uSelMask, clamp(px + offs[i], ivec2(0), pmax), 0).r;
                if (n != 0u && (n & 4u) == 0u && (n & ~4u) > c_key)
                {
                    best = c;
                    bestPixel = px;
                    bestD2 = 1;
                    interior = true;
                    break;
                }
            }
        }
    }
    else
    {
        for (int dy = -r; dy <= r; ++dy)
        {
            for (int dx = -r; dx <= r; ++dx)
            {
                const int d2 = dx * dx + dy * dy;
                if (d2 == 0 || d2 > r2) continue;
                const ivec2 np = clamp(px + ivec2(dx, dy), ivec2(0), pmax);
                const uint n = texelFetch(uSelMask, np, 0).r;
                if (n == 0u) continue;
                const bool n_vis = (n & 4u) == 0u;
                const bool b_vis = best != 0u && (best & 4u) == 0u;
                // Outer contour: prefer a visible neighbour; within equal visibility pick closest.
                if (best == 0u || (!b_vis && n_vis) || (b_vis == n_vis && d2 < bestD2))
                {
                    best = n;
                    bestD2 = d2;
                    bestPixel = np;
                }
            }
        }
    }
    if (best == 0u) discard;
    const uint kind = best & 3u;
    const bool occluded = (best & 4u) != 0u;
    if (occluded && p.params.y < 0.5 && kind != 3u) discard;
    vec4 col = p.colors[kind - 1u];
    if (interior) col.a *= 0.45;
    else col.a *= smoothstep(float(r) + 0.65, max(float(r) - 0.35, 0.95), sqrt(float(bestD2)));
    if (occluded) col.a *= p.params.z;
    const uvec2 address = uvec2(floatBitsToUint(p.fg.x), floatBitsToUint(p.fg.y));
    if (col.a > 0.0 && any(notEqual(address, uvec2(0)))) {
        SelectionDepth guide = SelectionDepth(address);
        uint index = uint(bestPixel.x) + uint(bestPixel.y) * guide.dims.x;
        float z = uintBitsToFloat(guide.depths[guide.dims.x * guide.dims.y + index]);
        selectionWriteDepth(address, px, z, false);
    }
    if (kSelectionLinear) col.rgb = selectionLinear(clamp(col.rgb, vec3(0.0), vec3(1.0))) * p.fg.z;
    outColor = col;
}
