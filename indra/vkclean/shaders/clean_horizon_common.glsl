// vkclean - shared GPU structs for distant horizon region LODs (set 2).
// Mirrors indra/newview/vkgfx/llcleanhorizonformat.h byte-for-byte.

#define HRZN_FLAG_TERRAIN  1u
#define HRZN_FLAG_WATER    2u
#define HRZN_FLAG_MESH     4u
#define HRZN_FLAG_ATLAS    8u
#define HRZN_FLAG_FOLIAGE  16u
#define HRZN_FLAG_ZSPAN512 32u

float horizonMeshZSpan(uint flags)
{
    return ((flags & HRZN_FLAG_ZSPAN512) != 0u) ? 512.0 : 256.0;
}

#define HRZN_TERR_LOD0_BASE_VERT 0u
#define HRZN_TERR_LOD1_BASE_VERT 4485u
#define HRZN_TERR_LOD2_BASE_VERT 5706u

#define HRZN_TERR_LOD0_FIRST_IDX 0u
#define HRZN_TERR_LOD0_IDX_COUNT 26112u
#define HRZN_TERR_LOD1_FIRST_IDX 26112u
#define HRZN_TERR_LOD1_IDX_COUNT 6912u
#define HRZN_TERR_LOD2_FIRST_IDX 33024u
#define HRZN_TERR_LOD2_IDX_COUNT 1920u

struct HorizonRegionGpu {
    vec2  origin_xy;
    float terrain_min_z;
    float terrain_max_z;
    float water_height;
    float mesh_z_base;
    uint  layer_index;
    uint  flags;
    vec4  aabb_min;       // xyz min, w = max_z_occ
    vec4  aabb_max;       // xyz max, w = fade_alpha
    uvec4 lod_vert_base;
    uvec4 lod_idx_first;
    uvec4 lod_idx_count;
};

struct HorizonDrawCmd {
    uint indexCount;
    uint instanceCount;
    uint firstIndex;
    int  vertexOffset;
    uint firstInstance;
};

struct HorizonFoliageCmd {
    uint vertexCount;
    uint instanceCount;
    uint firstVertex;
    uint firstInstance;
};

struct HorizonFoliageCard {
    uvec4 data; // x = cx|(cy<<16), y = cz|(rx_ry<<16), z = rgba_kind, w = ao_lo|(ao_hi<<8)|(seed<<16)
};

struct HorizonShadowUbo {
    mat4 shadow_vp;
    vec4 shadow_params;   // x = inv_res, y = normal_bias_m, z = valid (>0.5), w = 0
};
