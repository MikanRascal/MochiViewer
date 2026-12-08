#version 450
#extension GL_GOOGLE_include_directive : require
// vkclean -- MBOIT ACTIVE-TILE QUAD VS (LLCleanAlphaMBOITVK: P_CUTOFF, P_CUTOFF_HALF, P_RESOLVE).
// One 6-vertex screen-aligned quad per active 16x16 render tile (or 8x8 moment tile under -DMB_TILE_HALF),
// driven by vkCmdDrawIndirect from clean_mb_tile_scan.comp. Exact integer pixel-edge alignment: zero gaps
// and zero double-shading between adjacent tiles.
#define MB_SET 2
#include "clean_mboit.glsl"

layout(std430, set = 2, binding = 9) readonly buffer MbTileBuf
{
    uint vertexCount;
    uint instanceCount;
    uint firstVertex;
    uint firstInstance;
    uint tiles[];
} mb_tiles;

void main()
{
    const uint packed = mb_tiles.tiles[gl_InstanceIndex];
    const ivec2 tile = ivec2(packed & 0xFFFFu, packed >> 16u);
#ifdef MB_TILE_HALF
    const vec2 dims = vec2(float(mb.sizes.x & 0xFFFFu), float(mb.sizes.x >> 16u));
    const int kTile = 8;
#else
    const vec2 dims = vec2(float(mb.sizes.y & 0xFFFFu), float(mb.sizes.y >> 16u));
    const int kTile = 16;
#endif
    // Two triangles: (0,0) (1,0) (0,1) and (1,0) (1,1) (0,1).
    const int v = gl_VertexIndex;
    const ivec2 c = ivec2((v == 1 || v == 3 || v == 4) ? 1 : 0, (v == 2 || v == 4 || v == 5) ? 1 : 0);
    const vec2 px = min(vec2((tile + c) * kTile), dims);
    gl_Position = vec4((px / dims) * 2.0 - 1.0, 0.0, 1.0);
}
