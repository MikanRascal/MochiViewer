/**
 * @file llcleanvisqueuelayout.h
 * @brief THE VISIBILITY QUEUE's region layout and sizing (#1039; #1678 round 8; visq-entry 2026-11-24): the host side
 *        of indra/vkclean/shaders/clean_vis_queue.glsl's word offsets (the `vis-queue-layout` check pins the two
 *        together and executes these functions against the shader's).
 *
 * A region: a 256-byte header, one 4-byte REQUEST per ray an entry can ask for (reqPer), and one ENTRY per consumer
 * entry (a GI texel of every view / an RT ray record): the hit's ray set-up once (P, the lift height, the oct Ng word,
 * the cones, the flags, the picks' light indices) + its results (the sun's, the unshadowed local-light sum, each
 * pick's blocked share; the RT region's occlusion ray + result; the layer composite where LAYERS runs). The old
 * layout carried a self-contained 48-byte request per ray and 16-byte result slots (192 B per GI texel at K 1).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
 * $/LicenseInfo$
 */
#ifndef LL_LLCLEANVISQUEUELAYOUT_H
#define LL_LLCLEANVISQUEUELAYOUT_H

#include <cstdint>

namespace llcleanvq
{
constexpr uint32_t kHdrBytes = 16u * 16u;   // VQ_HDR_WORDS uvec4
constexpr uint32_t kKMax = 4u;              // VQ_K_MAX
// the layout bits (header q[2].w; VQ_L_*)
constexpr uint32_t kLayoutOcc = 1u;         // the occlusion ray + its result (the RT region)
constexpr uint32_t kLayoutLayers = 2u;      // LAYERS' composite (the RT region; the GI's with gi-glass)
// the entry's words (VQ_E_* .. VQ_LAYER_WORDS)
constexpr uint32_t kSetupWords = 10u;       // P 3, lift, Ng, foot, width0, spread, aniso, flags (then K light indices)
constexpr uint32_t kSunWords = 4u;
constexpr uint32_t kSumWords = 3u;
constexpr uint32_t kPickWords = 4u;
constexpr uint32_t kOccWords = 8u;
constexpr uint32_t kLayerWords = 8u;
// entries < 2^26: a request word holds entry << 3 | the ray (clean_vis_queue.glsl VQ_SEL_*)
constexpr uint64_t kMaxEntries = 1ull << 26;

// the most requests an entry makes: the sun / moon ray, (occlusion) the occlusion ray, K budget picks
constexpr uint32_t reqPer(uint32_t K, uint32_t layout)
{
    return 1u + ((layout & kLayoutOcc) != 0u ? 1u : 0u) + K;
}
// an entry's words (vqStrideWords)
constexpr uint32_t strideWords(uint32_t K, uint32_t layout)
{
    return kSetupWords + K + kSunWords + kSumWords + kPickWords * K + ((layout & kLayoutOcc) != 0u ? kOccWords : 0u)
         + ((layout & kLayoutLayers) != 0u ? kLayerWords : 0u);
}
// bytes per consumer entry: its requests' capacity + the entry itself
constexpr uint64_t entryBytes(uint32_t K, uint32_t layout)
{
    return 4ull * ((uint64_t)reqPer(K, layout) + strideWords(K, layout));
}
constexpr uint64_t regionBytes(uint64_t entries, uint32_t K, uint32_t layout)
{
    return kHdrBytes + entries * entryBytes(K, layout);
}
// The shader indexes the region in 32-bit words: every word of it must have an index below 2^32.
constexpr bool wordIndexable(uint64_t entries, uint32_t K, uint32_t layout)
{
    return entries <= kMaxEntries && regionBytes(entries, K, layout) / 4u <= 0xFFFFFFFFull;
}

// The 2026-11-24 owner case (RTX 5090, DLAA 3840 x 2088, GI scale 1, K 1): 8,017,920 GI texels.
static_assert(entryBytes(1u, 0u) == 96u, "GI entry at K 1 without gi-glass");
static_assert(regionBytes(8017920u, 1u, 0u) < (1024ull << 20), "the owner's 4K DLAA GI region fits the 1024 MB default");
static_assert(entryBytes(4u, kLayoutOcc | kLayoutLayers) == 236u, "RT entry (K 4, occlusion + layers)");
} // namespace llcleanvq

#endif
