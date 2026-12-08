/**
 * @file llcleanmissskyvk.h
 * @brief The miss-sky table's key comparison and deadband helpers (#1713).
 */
#pragma once

// THE MISS-SKY TABLE (llcleanmissskyvk.cpp, clean_miss_sky_lut.comp, clean_miss_sky.glsl): the sky a ray
// that leaves the scene sees in the RT reflections, GI and the probe captures (clean_medium.glsl
// cmBoundarySky, a 32-slab march of the physical air from the ray's origin) as a table by direction x
// altitude, baked when its inputs change and read with one tap (cmMissSky). A refused table (VRAM, #697)
// leaves the WindLight sky on (mPkWanted / mCameraMediumReady require mMissSky.image), so binding 74
// stays unwritten (PARTIALLY_BOUND) and unread.

// Sub-texel angular deadband (radians) for light directions (sun / moon) at elevations arcsin(zA), arcsin(zB):
// strictly below the 256 x 192 miss-sky table's local angular texel spacing (0.5x the finest horizon texel at
// the horizon, 0.05x the local elevation texel away from it, capped at 0.08 deg < 0.057 of one azimuth texel).
float vkMissSkyDirEpsRad(float zA, float zB);
// Structured comparison of two 40-float miss-sky keys (LLCleanRendererVK::mMissSkyKey): exact on discrete /
// structural parameters (mode, medium switch, water height, altitude offset, planet/phase constants), sub-texel
// angular deadband on sun / moon directions, and sub-JND (0.2%, ~2 FP16 ULPs) deadband on continuous colors /
// densities / tints so slow day-cycle 1-ULP drift skips redundant bakes without stepping in RT reflections or GI.
bool vkMissSkyKeyMatches(const float* a, const float* b);
