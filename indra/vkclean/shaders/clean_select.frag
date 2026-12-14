#version 450
// vkclean — edit-mode selection outline (LL renderSilhouettes' per-face wireframe).
// Drawn with polygonMode LINE over the selected instances; the colour (LL's
// silhouette parent/child colour, alpha dimmed for occluded edges) rides in the
// draw view's last vec4 (water_fog slot, unused by this pass).
#extension GL_GOOGLE_include_directive : require
layout(location = 0) out vec4 outColor;

#include "clean_draw_view.glsl"   // #238: the view block (pc.u_*) + 16 B push
#include "clean_selection_fg.glsl"
layout(constant_id=0) const bool kSelectionLinear=false;
layout(constant_id=1) const bool kSelectionClassicHidden=false;
layout(early_fragment_tests) in;

void main()
{
    outColor = pc.u_water_fog;   // the selection colour
    if (kSelectionClassicHidden ? any(greaterThan(outColor.rgb, vec3(0.0))) : outColor.a > 0.0)
        selectionWriteDepth(uvec2(floatBitsToUint(pc.u_sun_color.x), floatBitsToUint(pc.u_sun_color.y)), ivec2(gl_FragCoord.xy), gl_FragCoord.z, false);
    if (kSelectionLinear) {
        vec3 c = clamp(outColor.rgb, vec3(0.0), vec3(1.0));
        // SRC_COLOR/ONE squares the classic hidden colour. Decode that contribution
        // once, at paper white, and take its root for the hardware multiply.
        if (kSelectionClassicHidden) c *= c;
        c = selectionLinear(c) * pc.u_sun_color.z;
        outColor.rgb = kSelectionClassicHidden ? sqrt(c) : c;
    }
}
