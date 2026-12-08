// Selection's exact display-pixel coverage/depth, shared by lines, physics and
// screen-space contours. No descriptor-layout change to the draw families.
// Read packed float address lanes with separate scalar floatBitsToUint calls:
// glslc 2026.4 misoptimizes a vector float-to-uvec2-to-pointer bitcast.
#ifndef CLEAN_SELECTION_FG_GLSL
#define CLEAN_SELECTION_FG_GLSL
#extension GL_EXT_buffer_reference2 : require
#extension GL_EXT_buffer_reference_uvec2 : require
layout(buffer_reference, std430, buffer_reference_align=16) buffer SelectionDepth {
    uvec4 dims; // display width/height, remaining lanes reserved
    uint depths[]; // selection coverage/depth, then outline mask depth
};
void selectionWriteDepth(uvec2 address, ivec2 pixel, float z, bool maskDepth)
{
    if (all(equal(address, uvec2(0))) || isnan(z) || isinf(z)) return;
    SelectionDepth guide = SelectionDepth(address);
    if (any(lessThan(pixel, ivec2(0))) || any(greaterThanEqual(pixel, ivec2(guide.dims.xy)))) return;
    uint i = uint(pixel.x) + uint(pixel.y) * guide.dims.x;
    if (maskDepth) i += guide.dims.x * guide.dims.y;
    // Reverse-Z: nearest selected fragment wins deterministically, including
    // overlapping hidden/visible passes. Zero is uncovered (infinite far plane).
    atomicMax(guide.depths[i], floatBitsToUint(clamp(z, 0.0, 1.0)));
}
vec3 selectionLinear(vec3 c)
{
    return mix(c/12.92, pow((c+0.055)/1.055,vec3(2.4)), greaterThan(c,vec3(0.04045)));
}
#endif
