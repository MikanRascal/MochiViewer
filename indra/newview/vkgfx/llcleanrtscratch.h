// RT scratch diagnostic: one allocation and disjoint, immutable client regions.
// These are admitted limits, not a request to grow every normal arena to this size.
#pragma once
#include <cstdint>
namespace llcleanrtscratch
{
constexpr uint64_t align(uint64_t n) { return (n + 255u) & ~uint64_t(255u); }
constexpr uint32_t pixels = 4u * 1024u * 1024u; // sum of all 1..4 views, GI/PDN extents included
constexpr uint32_t rays = 2u * pixels;         // dense mirror plus ordinary ray at every admitted pixel
// (#1713 A7) the GI layer receivers past the texels: LLCleanRendererVK::kGiLayerCap (a fixed number)
constexpr uint32_t layers = 4096u;
constexpr uint64_t giEntries = uint64_t(pixels) + layers;
constexpr uint64_t gi = 16u * (8u + 7u * ((giEntries + 3u) / 4u) + 1u + 2u * uint64_t(layers)) + giEntries * 96u;
constexpr uint64_t sel = uint64_t(pixels) * 160u; // K up to 16
// At most 21 slots (16 picks + 4 split + probe), plus adaptive header/list/classes/histogram.
// Number of nonempty 8px tiles <= number of texels, including narrow extents and four views.
constexpr uint64_t vis = 16u + uint64_t(pixels) * 21u * 8u + (16u + 2u * uint64_t(pixels) + 64u) * 4u;
constexpr uint64_t selOff = align(gi), visOff = align(selOff + sel);
constexpr uint64_t rayOff = align(visOff + vis);
// (rtrefl-merge) 13 headers + 13 lists (LLCleanRendererVK::rtRayBytes / kRtRecLists), then 128 B per record
constexpr uint64_t rayBytes = 208u + 208u * ((uint64_t(rays) + 3u) / 4u) + uint64_t(rays) * 128u;
constexpr uint64_t total = rayOff + rayBytes;
static_assert(gi <= selOff && selOff + sel <= visOff && visOff + vis <= rayOff);
}
