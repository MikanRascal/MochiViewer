/**
 * @file llcleanskyprefixvk.h
 * @brief The sky-prefix LUT's module selection (#1713 A3-A5).
 */
#pragma once

#include <cstddef>
#include <cstdint>

// THE SKY-PREFIX LUT (llcleanskyprefixvk.cpp, clean_sky_prefix_lut.comp): the camera medium's sky
// prefix -- the part of the physical sky the per-pixel cmSkyPrefix / cmCachedSkyPrefix evaluated
// (an eight-slab march outside the froxel grid, inlined at every skyColor() of the six modules
// below) -- baked per frame by direction as raw * A + B and read with two taps. A refused table
// (VRAM, #697) leaves the WindLight sky on (mPkWanted / mCameraMediumReady require mSkyPrefix.image),
// so binding 73 stays unwritten (PARTIALLY_BOUND) and unread.
enum VKSkyPrefixModule
{
    SPM_SKY,            // clean_sky.frag -DCLEAN_SKY_MAIN
    SPM_SKY_MIRROR,     // clean_sky.frag -DCLEAN_SKY_MIRROR
    SPM_WATER,          // clean_water.frag
    SPM_WATER_CAP,      // clean_water.frag -DWATER_OPAQUE
    SPM_PART,           // clean_particle.frag -DCLEAN_MIRROR_ONLY
    SPM_PART_LIT,       // clean_particle.frag -DPART_VERTEX_LIGHT -DCLEAN_MAIN_VIEW_ONLY
    SPM_MEDIUM_APPLY,   // clean_medium_apply.comp
    SPM_COUNT
};

struct VKSkyPrefixSpv
{
    const uint32_t* code;
    size_t bytes;
    const char* symbol;   // the header symbol (moduleFromSpv's / vkNoteShaderModule's name)
    const char* name;     // the short name (spec sets, upgrade recipes, the respin table)
};

VKSkyPrefixSpv vkSkyPrefixSpv(VKSkyPrefixModule m);
// The SPIR-V of a module by its short name (the respin table). False for any other name.
bool vkSkyPrefixSpvByName(const char* name, const uint32_t*& code, size_t& bytes);
