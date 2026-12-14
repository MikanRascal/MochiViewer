/** Fixed, bounded ray-arena sizing. No allocation and no GPU dependency. */
#ifndef LL_CLEAN_RAY_ARENA_H
#define LL_CLEAN_RAY_ARENA_H
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace llcleanray
{
inline uint64_t capacity(uint64_t pixels, double fraction, bool mirror, uint64_t listCapacity)
{
    const double share = fraction > 0.0 ? std::min(fraction, 1.0) : 0.25;
    uint64_t count = (uint64_t)std::ceil((double)pixels * share);
    if (mirror) count += pixels;
    count = std::min(std::max<uint64_t>(count, 65536u), listCapacity);
    return std::min((count + 63u) & ~uint64_t(63u), listCapacity);
}
}
#endif
