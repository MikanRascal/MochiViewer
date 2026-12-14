/**
 * @file llcleanhorizonformat.h
 * @brief Binary cache format and GPU record layouts shared by distant horizon region
 *        baking, SLCacheStore (Kind::HORIZON), and Vulkan horizon rendering.
 */
#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

#include "lluuid.h"

namespace LLHorizonFmt
{
    static constexpr uint32_t kMagic           = 0x4E5A5248u; // 'HRZN'
    static constexpr uint32_t kVersion         = 1u;
    static constexpr uint32_t kHeightRes       = 129u;        // 129x129 R16 heightfield (2 m + E/N seam)
    static constexpr uint32_t kAlbedoRes       = 128u;        // 128x128 RGBA8 sRGB terrain albedo
    static constexpr uint32_t kMaxRegions      = 256u;        // max concurrent resident horizon regions
    static constexpr uint32_t kLodCount        = 3u;
    static constexpr uint32_t kChunksPerSide   = 4u;          // 4x4 grid of 64 m chunks per 256 m region

    static constexpr uint32_t kFlagHasTerrain  = 1u << 0;
    static constexpr uint32_t kFlagHasWater    = 1u << 1;
    static constexpr uint32_t kFlagHasMesh     = 1u << 2;
    static constexpr uint32_t kFlagHasAtlas    = 1u << 3;
    static constexpr uint32_t kFlagHasFoliage  = 1u << 4;
    static constexpr uint32_t kFlagZSpan512    = 1u << 5; // 512 m vertical quantization span (legacy 0 = 256 m)

    // Per-region BC1 compressed material tile atlas: 16x8 = 128 tiles of 32x32 with 4 mips
    // (512x256 -> 256x128 -> 128x64 -> 64x32; every mip is exact 4x4 BC1 block aligned per tile).
    static constexpr uint32_t kAtlasCols       = 16u;
    static constexpr uint32_t kAtlasRows       = 8u;
    static constexpr uint32_t kAtlasMaxTiles   = kAtlasCols * kAtlasRows; // 128
    static constexpr uint32_t kAtlasTileRes    = 32u;
    static constexpr uint32_t kAtlasW          = kAtlasCols * kAtlasTileRes; // 512
    static constexpr uint32_t kAtlasH          = kAtlasRows * kAtlasTileRes; // 256
    static constexpr uint32_t kAtlasMips       = 4u;
    static constexpr uint32_t kAtlasMip0Bytes  = (kAtlasW / 4u) * (kAtlasH / 4u) * 8u;     // 65536
    static constexpr uint32_t kAtlasMip1Bytes  = (kAtlasW / 8u) * (kAtlasH / 8u) * 8u;     // 16384
    static constexpr uint32_t kAtlasMip2Bytes  = (kAtlasW / 16u) * (kAtlasH / 16u) * 8u;   //  4096
    static constexpr uint32_t kAtlasMip3Bytes  = (kAtlasW / 32u) * (kAtlasH / 32u) * 8u;   //  1024
    static constexpr uint32_t kAtlasBc1Bytes   = kAtlasMip0Bytes + kAtlasMip1Bytes + kAtlasMip2Bytes + kAtlasMip3Bytes; // 87040

    static constexpr uint32_t kChunkMaxTiles       = 64u;   // open-addressed material table per 64 m chunk
    static constexpr uint32_t kHarvestMaxFoliage   = 512u;  // max raw foliage samples per 64 m chunk
    static constexpr uint32_t kMaxFoliagePerRegion = 512u;  // max clustered foliage impostors per region
    static constexpr uint32_t kFoliageMaskRes      = 256u;  // 2x2 shared procedural 128x128 foliage masks (R8G8)

    // 24-byte packed vertex for Layer 2 distant architecture (supports both BC1 tile atlas and vertex color).
    struct HorizonVertex
    {
        uint16_t px, py, pz;        // quantized [0..65535] over [0..256m] x [0..256m] x [z_base..z_base+256m]
        uint16_t oct_normal;        // 8+8 snorm octahedral normal
        uint8_t  r, g, b, ao;       // sRGB fallback albedo + 8-bit sky-visibility AO
        uint8_t  er, eg, eb, em;    // RGBE shared-exponent HDR emissive (0 = non-emissive)
        int16_t  u, v;              // fixed-point UV (1/512 -> [-64, +64) tiling range)
        uint8_t  tile_id;           // 0..127 = atlas tile index, 255 = untextured (use vertex rgb)
        uint8_t  flags;             // bit 7 = valid chunk owner tag, bits 0..3 = owning chunk_y*4 + chunk_x
        uint16_t _pad;
    };
    static_assert(sizeof(HorizonVertex) == 24, "HorizonVertex must stay 24 bytes");

    // 16-byte clustered foliage impostor card stored per region (drawn as 3 crossed vertical quads = 18 verts).
    struct HorizonFoliageCard
    {
        uint16_t cx, cy, cz;        // quantized canopy center in region space
        uint16_t rx_ry;             // low 8 bits: radius_xy (0.125 m step), high 8 bits: half_height (0.125 m step)
        uint8_t  r, g, b, kind;     // sRGB canopy color + kind (0=broadleaf, 1=conifer, 2=bush, 3=columnar)
        uint8_t  ao_lo, ao_hi;      // bottom/top vertical AO
        uint16_t seed;              // deterministic yaw/variation seed
    };
    static_assert(sizeof(HorizonFoliageCard) == 16, "HorizonFoliageCard must stay 16 bytes");

    // 16-byte chunk material palette entry populated by clean_horizon_vox_compact.comp.
    struct ChunkTileEntry
    {
        uint32_t key;               // non-zero open-addressed hash key (0 = empty)
        uint32_t tex_handle;        // bindless uTextures[] index
        uint32_t tint_rgba8;        // packed tint RGBA8
        uint32_t is_gltf;           // 1 = glTF PBR linear tint, 0 = legacy sRGB tint
    };
    static_assert(sizeof(ChunkTileEntry) == 16, "ChunkTileEntry must stay 16 bytes");

    // 32-byte raw foliage canopy sample read back from clean_horizon_vox_compact.comp.
    struct FoliageSample
    {
        float    cx, cy, cz;        // region-local canopy center (m)
        uint32_t kind;              // 0=broadleaf, 1=conifer, 2=bush, 3=columnar
        float    hx, hy, hz;        // half-extents (m)
        uint32_t srgb_rgba8;        // packed sRGB color
    };
    static_assert(sizeof(FoliageSample) == 32, "FoliageSample must stay 32 bytes");

    // 96-byte on-disk blob header (followed by R16 heightfield, RGBA8 albedo, then optional Layer 2 LOD meshes).
    struct BlobHeader
    {
        uint32_t magic;
        uint32_t version;
        uint64_t region_handle;
        uint64_t content_hash;
        float    terrain_min_z;
        float    terrain_max_z;
        float    water_height;
        float    mesh_z_base;
        uint32_t flags;             // kFlagHasTerrain | kFlagHasWater | kFlagHasMesh
        uint32_t chunk_mask;        // bits 0..15: baked 4x4 chunks; bits 16..31: full-VOCache-coverage chunks
        uint32_t height_res;        // kHeightRes (129)
        uint32_t albedo_res;        // kAlbedoRes (128)
        uint32_t lod_vert_count[kLodCount];
        uint32_t lod_idx_count[kLodCount];
        uint32_t reserved[4];
    };
    static_assert(sizeof(BlobHeader) == 96, "BlobHeader layout pinned for on-disk compatibility");

    // 16-byte compact metadata stored in LLCache::RecordInfo::meta for zero-I/O staleness checks.
    struct CacheMeta
    {
        uint64_t content_hash;
        uint32_t flags;
        uint32_t chunk_mask;
    };
    static_assert(sizeof(CacheMeta) == 16, "CacheMeta fits inside LLCacheStoreFormat::MAX_META (32 B)");

    // 112-byte per-region GPU record (mirrors clean_horizon_common.glsl HorizonRegionGpu).
    struct HorizonRegionGpu
    {
        float    origin_xy[2];      // SW corner in agent space (m)
        float    terrain_min_z;
        float    terrain_max_z;
        float    water_height;
        float    mesh_z_base;
        uint32_t layer_index;       // 2D array slice in mHeightArr / mAlbedoArr
        uint32_t flags;             // kFlagHasTerrain | kFlagHasWater | kFlagHasMesh
        float    aabb_min[4];       // xyz world AABB min, w = max_z_occ
        float    aabb_max[4];       // xyz world AABB max, w = fade_alpha (0..1)
        uint32_t lod_vert_base[4];  // [0..2] Layer 2 arena vertex bases, [3] reserved
        uint32_t lod_idx_first[4];  // [0..2] Layer 2 arena index starts, [3] reserved
        uint32_t lod_idx_count[4];  // [0..2] Layer 2 arena index counts, [3] reserved
    };
    static_assert(sizeof(HorizonRegionGpu) == 112, "HorizonRegionGpu = clean_horizon_common.glsl (std430, 112 B)");

    // 128-byte push constants for clean_horizon_cull.comp.
    struct HorizonCullPush
    {
        float planes[6][4];         // 96 B: frustum planes (far plane = horizon_far)
        float cam_origin_cnt[4];    // 16 B: xyz cam_origin, w = bitcast(region_count)
        float dist_params[4];       // 16 B: x = live_far, y = horizon_far, z = lod0_dist, w = lod1_dist
    };
    static_assert(sizeof(HorizonCullPush) == 128, "HorizonCullPush fits 128 B push constant budget");

    // 72-byte baked authored triangle read back from clean_horizon_vox_compact.comp.
    struct BakedTri
    {
        HorizonVertex v[3];
    };
    static_assert(sizeof(BakedTri) == 72, "BakedTri = 3 x HorizonVertex (72 B)");

    // 32-byte per-instance harvest job emitted by clean_horizon_vox_cull.comp.
    struct HarvestJob
    {
        uint32_t inst_id;
        uint32_t first_index;
        uint32_t tri_count;
        int32_t  base_vertex;
        uint32_t flags;
        uint32_t _pad0;
        uint32_t _pad1;
        uint32_t _pad2;
    };
    static_assert(sizeof(HarvestJob) == 32, "HarvestJob = clean_horizon_vox_cull.comp (32 B)");

    static constexpr uint32_t kHarvestMaxJobs  = 8192u;   // max large static faces/slices per 64 m chunk
    static constexpr uint32_t kHarvestMaxTris  = 131072u; // max baked authored triangles per 64 m chunk (~9.44 MB)
    static constexpr uint32_t kShadowRes       = 2048u;  // amortized 4 km x 4 km D16 sun/moon shadow map
    static constexpr float    kShadowSpanM     = 4096.f; // 2.0 m texels

    // 112-byte push constants for clean_horizon_terrain.vert/.frag and clean_horizon_mesh.vert/.frag.
    struct HorizonDrawPush
    {
        float view_proj_rel[16];    // 64 B: camera-relative projection (jittered if TAA on)
        float cam_origin_far[4];    // 16 B: xyz cam_origin, w = live_far (RenderFarClip)
        float cam_fwd_hfar[4];      // 16 B: xyz cam_fwd, w = horizon_far
        float misc[4];              // 16 B: x = debug_mode, y = band_m, z = pullback_m, w = shadow_valid (>0.5)
    };
    static_assert(sizeof(HorizonDrawPush) == 112, "HorizonDrawPush fits 128 B push constant budget");

    // 80-byte push constants for clean_horizon_shadow_*.vert (distant sun/moon shadow map).
    struct HorizonShadowPush
    {
        float shadow_vp[16];        // 64 B: agent-space ortho light view-projection
        float origin_pad[4];        // 16 B: xyz shadow_origin, w = 0
    };
    static_assert(sizeof(HorizonShadowPush) == 80, "HorizonShadowPush fits 128 B push constant budget");

    // 48-byte push constants for clean_horizon_vox_cull.comp (large-object chunk filter).
    struct HorizonVoxCullPush
    {
        float    chunk_min[4];      // 16 B: xyz agent-space chunk min, w = bitcast(inst_count)
        float    chunk_max[4];      // 16 B: xyz agent-space chunk max, w = bitcast(max_jobs)
        uint32_t flags[4];          // 16 B: x = max_slots, y = max_groups, z = min_extent_mm, w = 0
    };
    static_assert(sizeof(HorizonVoxCullPush) == 48, "HorizonVoxCullPush fits 128 B push constant budget");

    // 48-byte push constants for clean_horizon_vox_compact.comp (GPU authored-triangle baker).
    struct HorizonHarvestPush
    {
        float    region_origin_zbase[4]; // 16 B: xy = region_origin_agent, z = mesh_z_base, w = bitcast(max_tris)
        float    chunk_bounds[4];        // 16 B: xy = chunk_min.xy, zw = chunk_max.xy
        uint32_t params[4];              // 16 B: x = max_jobs, y = ibo_words, z = vbo_words, w = 0
    };
    static_assert(sizeof(HorizonHarvestPush) == 48, "HorizonHarvestPush fits 128 B push constant budget");

    // 80-byte uniform block holding the distant shadow matrix for horizon terrain + mesh shading.
    struct HorizonShadowUbo
    {
        float shadow_vp[16];        // 64 B: agent-space ortho light view-projection (z in [0,1])
        float shadow_params[4];     // 16 B: x = inv_res (1/2048), y = bias_m, z = valid (>0.5), w = 0
    };
    static_assert(sizeof(HorizonShadowUbo) == 80, "HorizonShadowUbo std140 layout");

    // Deterministic 128-bit UUID from (grid_hash, region_handle) for zero-I/O cache index lookup.
    inline LLUUID makeRegionKey(uint64_t grid_hash, uint64_t region_handle) noexcept
    {
        auto mix64 = [](uint64_t x) noexcept -> uint64_t {
            x ^= x >> 30;
            x *= 0xbf58476d1ce4e5b9ull;
            x ^= x >> 27;
            x *= 0x94d049bb133111ebull;
            x ^= x >> 31;
            return x;
        };
        const uint64_t lo = mix64(region_handle ^ (grid_hash * 0x9e3779b97f4a7c15ull) ^ 0x48525A4E31303031ull);
        const uint64_t hi = mix64(grid_hash ^ (region_handle * 0x517cc1b727220a95ull) ^ 0x5631484F52495A4Eull);
        LLUUID id;
        std::memcpy(id.mData,     &lo, 8);
        std::memcpy(id.mData + 8, &hi, 8);
        return id;
    }

    inline uint64_t hashString64(const char* s, size_t len) noexcept
    {
        uint64_t h = 14695981039346656037ull;
        for (size_t i = 0; i < len; ++i)
        {
            h ^= (uint64_t)(uint8_t)s[i];
            h *= 1099511628211ull;
        }
        return h;
    }

    // Terrain grid + 4-edge vertical skirt index layout in mTerrainIbo:
    //   LOD0: 64x64 + 4*64 skirts (4225 + 260 = 4485 verts, 26112 indices), base vert = 0
    //   LOD1: 32x32 + 4*32 skirts (1089 + 132 = 1221 verts,  6912 indices), base vert = 4485
    //   LOD2: 16x16 + 4*16 skirts ( 289 +  68 =  357 verts,  1920 indices), base vert = 5706
    static constexpr uint32_t kTerrLod0Quads     = 64u;
    static constexpr uint32_t kTerrLod1Quads     = 32u;
    static constexpr uint32_t kTerrLod2Quads     = 16u;
    static constexpr uint32_t kTerrLod0BaseVert  = 0u;
    static constexpr uint32_t kTerrLod1BaseVert  = 4485u; // 65*65 + 4*65
    static constexpr uint32_t kTerrLod2BaseVert  = 5706u; // 4485 + 33*33 + 4*33
    static constexpr uint32_t kTerrLod0FirstIdx  = 0u;
    static constexpr uint32_t kTerrLod0IdxCount  = (64u * 64u + 4u * 64u) * 6u; // 26112
    static constexpr uint32_t kTerrLod1FirstIdx  = kTerrLod0FirstIdx + kTerrLod0IdxCount;
    static constexpr uint32_t kTerrLod1IdxCount  = (32u * 32u + 4u * 32u) * 6u; //  6912
    static constexpr uint32_t kTerrLod2FirstIdx  = kTerrLod1FirstIdx + kTerrLod1IdxCount;
    static constexpr uint32_t kTerrLod2IdxCount  = (16u * 16u + 4u * 16u) * 6u; //  1920
    static constexpr uint32_t kTerrTotalIdxCount = kTerrLod2FirstIdx + kTerrLod2IdxCount;
}
