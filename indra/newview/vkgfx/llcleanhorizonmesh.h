/**
 * @file llcleanhorizonmesh.h
 * @brief Background-thread Surface Nets voxel-to-mesh extractor, baked sky-visibility AO,
 *        4x4 chunk merger, and meshoptimizer 3-LOD pyramid builder for distant horizon regions.
 */
#pragma once

#include "llcleanhorizonformat.h"

#include <cstdint>
#include <vector>

namespace LLHorizonMesh
{
    struct ChunkBuildInput
    {
        uint64_t                                 region_handle = 0;
        uint64_t                                 content_hash  = 0;
        uint32_t                                 chunk_x       = 0;   // 0..3
        uint32_t                                 chunk_y       = 0;   // 0..3
        float                                    terrain_min_z = 0.f;
        float                                    terrain_max_z = 1.f;
        float                                    water_height  = 20.f;
        float                                    mesh_z_base   = 0.f;
        uint32_t                                 flags         = 0;
        uint32_t                                 prev_chunk_mask = 0;
        uint32_t                                 lod0_tri_budget = 7500u;
        bool                                     full_coverage = false;
        bool                                     force_replace = false;
        std::vector<uint16_t>                    terrain_heights;     // 129x129
        std::vector<uint8_t>                     terrain_albedo;      // 128x128 RGBA8
        std::vector<LLHorizonFmt::BakedTri>        baked_tris;
        std::vector<LLHorizonFmt::ChunkTileEntry>  chunk_tiles;       // kChunkMaxTiles entries
        std::vector<uint32_t>                      chunk_tile_pixels; // kChunkMaxTiles * 32 * 32 RGBA8
        std::vector<LLHorizonFmt::FoliageSample>   foliage_samples;
        std::vector<LLHorizonFmt::HorizonVertex>   prev_lod_verts[LLHorizonFmt::kLodCount];
        std::vector<uint32_t>                      prev_lod_indices[LLHorizonFmt::kLodCount];
        std::vector<uint8_t>                       prev_atlas_bc1;    // 0 or kAtlasBc1Bytes
        std::vector<uint64_t>                      prev_tile_hashes;  // 0..kAtlasMaxTiles
        std::vector<LLHorizonFmt::HorizonFoliageCard> prev_foliage;
    };

    struct RegionMeshResult
    {
        uint64_t                                   region_handle   = 0;
        uint64_t                                   content_hash    = 0;
        uint32_t                                   chunk_x         = 0;
        uint32_t                                   chunk_y         = 0;
        uint32_t                                   chunk_kept_tris = 0;
        uint32_t                                   chunk_mask      = 0;
        uint32_t                                   flags           = 0;
        float                                      terrain_min_z   = 0.f;
        float                                      terrain_max_z   = 1.f;
        float                                      water_height    = 20.f;
        float                                      mesh_z_base     = 0.f;
        std::vector<uint16_t>                      terrain_heights;
        std::vector<uint8_t>                       terrain_albedo;
        std::vector<LLHorizonFmt::HorizonVertex>   lod_verts[LLHorizonFmt::kLodCount];
        std::vector<uint32_t>                      lod_indices[LLHorizonFmt::kLodCount];
        std::vector<uint8_t>                       atlas_bc1;         // 0 or kAtlasBc1Bytes
        std::vector<uint64_t>                      tile_hashes;       // 0..kAtlasMaxTiles
        std::vector<LLHorizonFmt::HorizonFoliageCard> foliage;
        std::vector<uint8_t>                       serialized_blob;   // ready for SLCacheStore::write
    };

    // Pure CPU worker entry point: extracts Surface Nets mesh for (chunk_x, chunk_y), merges
    // with prev_lod0 (preserving other baked chunks), builds LOD0/1/2 via meshoptimizer, and
    // serializes the complete HorizonBlobV1 (Layer 1 + Layer 2). Safe to run on any worker thread.
    RegionMeshResult buildRegionMesh(const ChunkBuildInput& in);
}
