#version 460
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require
// vkclean - 64-bit Visibility Buffer fragment shader (opaque / alpha-mask / near-opaque blend).
//
// Writes per-pixel triangle identity into mVisBuf (R32G32_UINT):
//   outVis.x = (stream << 28) | (gl_FrontFacing ? 0x08000000 : 0) | (v_vis_idx & 0x07FFFFFF)
//   outVis.y = uint(gl_PrimitiveID)
// Terrain (v_flags bit 5 = 32) writes the sentinel uvec2(0xFFFFFFFF) while keeping its depth so
// g_gbuf_terrain shades terrain patches directly into G0..G3 and c_vis_shade skips G-buffer writes
// for terrain/sky pixels.

#include "clean_frame_info.glsl"
#include "clean_draw_view.glsl"

#if !defined(VISBUF_MASK) && !defined(VISBUF_BLEND)
layout(early_fragment_tests) in;
#endif

layout(location = 4)  flat in uint v_flags;
layout(location = 18) flat in uint v_vis_idx;

#if defined(VISBUF_MASK) || defined(VISBUF_BLEND)
layout(location = 0) flat in uint v_material_id;
layout(location = 1)      in vec2 v_uv;
layout(location = 3) flat in vec4 v_tint;

struct Material {
    uvec2 base_color_handle;
    uvec2 normal_handle;
    uvec2 mr_handle;
    uvec2 emissive_handle;
    vec4  base_color_factor;
    vec4  emissive_factor;
    vec4  spec_color_gloss;
    float metallic_factor;
    float roughness_factor;
    float alpha_cutoff;
    uint  flags;
};
layout(std430, set = 0, binding = 1) readonly buffer Materials { Material materials[]; };
layout(set = 1, binding = 0) uniform sampler2D uTextures[];
#endif

#ifdef VISBUF_BLEND
#define GMDX_REZFX_FS
#include "gmdx_rezfx.glsl"
#include "clean_blend_depth_rule.glsl"
#endif

layout(location = 0) out uvec2 outVis;

void main()
{
#ifdef VISBUF_MASK
    if ((v_flags & 2048u) != 0u) discard;
    if (!gl_FrontFacing && (v_flags & (256u | 8u)) == 0u) discard;
    if ((v_flags & 32u) == 0u)
    {
        const Material m = materials[v_material_id];
        if (ssr.ao_params2.z <= 0.5 && m.alpha_cutoff >= 0.0)
        {
            float base_a = m.base_color_factor.a * v_tint.a;
            float a_lod = 0.0;
            if ((m.flags & 1u) != 0u)
            {
                const uint tex = m.base_color_handle.x;
                const float lb = BASE_LOD_BIAS(tex, v_uv, v_flags);
                base_a *= texture(uTextures[nonuniformEXT(tex)], v_uv, lb).a;
                a_lod = textureQueryLod(uTextures[nonuniformEXT(tex)], v_uv).y + lb;
            }
            if (maskTestAlpha(base_a, a_lod, m.alpha_cutoff) < m.alpha_cutoff)
                discard;
        }
    }
#elif defined(VISBUF_BLEND)
    if ((v_flags & 2048u) != 0u) discard;
    if (!gl_FrontFacing && (v_flags & (256u | 8u)) == 0u) discard;
    {
        const Material m = materials[v_material_id];
        const float fac_a = m.base_color_factor.a * v_tint.a;
        float base_a = fac_a;
        if ((m.flags & 1u) != 0u)
        {
            const uint tex = m.base_color_handle.x;
            const float lb = BASE_LOD_BIAS(tex, v_uv, v_flags);
            base_a *= texture(uTextures[nonuniformEXT(tex)], v_uv, lb).a;
        }
        if (!blendOrHashedDepthKeeps(base_a, m.alpha_cutoff, v_flags, m.flags, m.roughness_factor,
                                     m.spec_color_gloss.a, m.emissive_factor.a, fac_a,
                                     v_uv, v_material_id)) discard;
    }
#endif

    if ((v_flags & 32u) != 0u)
    {
        outVis = uvec2(0xFFFFFFFFu, 0xFFFFFFFFu);
        return;
    }

    const uint stream = g_draw_push.pad0 & 0xFu;
    outVis = uvec2((stream << 28u) | (gl_FrontFacing ? 0x08000000u : 0u) | (v_vis_idx & 0x07FFFFFFu),
                   uint(gl_PrimitiveID));
}
