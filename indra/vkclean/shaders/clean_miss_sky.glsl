// THE MISS-SKY TABLE (#1713; clean_miss_sky_lut.comp bakes it, llcleanmissskyvk.cpp records it).
// Included by clean_medium.glsl right after cmBoundarySky.
//
// The RT reflections', GI's and the probe captures' sky (cmBoundarySky: what a ray that leaves the
// scene sees, and cmCaptureSky's boundary) was physical air only, marched from the ray's origin to the
// sky boundary in 32 slabs: ~4-6k SPIR-V words per inlined call, 18 RT / GI / capture modules. It depends
// on the origin's ALTITUDE and the ray's DIRECTION alone -- the rest is the frame's: the physical
// sky's parameters and tables (ssr.physky, uPkTrans, uPkMs), the sun and the moon (direction, light,
// ssr.atmos[11], ssr.night[0].x), the altitude offset and the water height (ssr.haze_mode.z, where
// the march stops / starts). No xy input: no water mist, weather, haze layer or local medium.
//
// So it is a table: azimuth x elevation x altitude, 256 x 192 x 24 RGBA16F (alpha unused, 9 MB), read
// with ONE trilinear tap. Rebuilt when one of those frame inputs changes (LLCleanRendererVK::recordMissSky).
//   u = world azimuth / 2 pi + 0.5 (repeat): two lights, no symmetry axis;
//   v = 0.5 + 0.5 sign(e) sqrt(|e| / (pi / 2)), e the elevation: texels crowd toward the horizon (the
//       water cut below it, the twilight arch above it), the horizon on the texel edge v = 0.5;
//   w = layer k at the altitude water + MISS_SKY_TOP (k / (N - 1))^2.5 above the water (0, 1.6, 9, 25 ...
//       4096 m: dense near the water and the ground), interpolated LINEARLY IN ALTITUDE between the two
//       layers (the sub-layer position is set so the hardware's w weight is (h - h_k) / (h_k+1 - h_k)): a
//       downward ray's sky grows ~linearly with the height above the water it stops at.
// The origin is clamped to [water, water + MISS_SKY_TOP]: under the water the march sees the water
// level's upward half (and nothing downward), as the table's layer 0 does; above 4096 m the top layer.
// cmMissSky is that read; every former cmBoundarySky caller calls it (rtShadeRawSky, rtrRawSky,
// giShadeMiss, cmCaptureSky). cmBoundarySky itself is unchanged: the bake marches it.
#ifndef CLEAN_MISS_SKY_GLSL
#define CLEAN_MISS_SKY_GLSL
#define MISS_SKY_W 256
#define MISS_SKY_H 192
#define MISS_SKY_LAYERS 24
#define MISS_SKY_TOP 4096.0
#define MISS_SKY_P_UP 0.5     // the elevation mapping's exponent above the horizon
#define MISS_SKY_P_DOWN 0.5   // ... below it
#define MISS_SKY_ALT 2.5      // the layers' spacing exponent
#ifndef CLEAN_MISS_SKY_BAKE
layout(set = 0, binding = 74) uniform sampler3D uMissSkyLut;
#endif
// Height above the water of layer k (k may be fractional).
float cmMissSkyLayerHeight(float k)
{
    return MISS_SKY_TOP * pow(k / float(MISS_SKY_LAYERS - 1), MISS_SKY_ALT);
}
// The elevation mapping g(x) = x^p, x = |e| / (pi / 2) (scripts/check/test_miss_sky_lut.py Design.g; its sweep
// also tries logarithmic and blended maps below the horizon: none beat sqrt over every altitude).
float cmMissSkyG(float x, float p) { return pow(x, p); }
float cmMissSkyGInv(float y, float p) { return pow(y, 1.0 / p); }
vec2 cmMissSkyUv(vec3 d)
{
    const float e = asin(clamp(d.z, -1.0, 1.0));
    const float az = (abs(d.x) + abs(d.y)) > 0.0 ? atan(d.y, d.x) : 0.0;
    const float x = abs(e) * (2.0 / PK_PI);
    const float g = e >= 0.0 ? cmMissSkyG(x, MISS_SKY_P_UP) : cmMissSkyG(x, MISS_SKY_P_DOWN);
    return vec2(az * (0.5 / PK_PI) + 0.5, 0.5 + 0.5 * sign(e) * g);
}
// The direction of table coordinate uv (the bake's texel centres): cmMissSkyUv's inverse.
vec3 cmMissSkyDir(vec2 uv)
{
    const float s = uv.y * 2.0 - 1.0;
    const float x = s >= 0.0 ? cmMissSkyGInv(abs(s), MISS_SKY_P_UP) : cmMissSkyGInv(abs(s), MISS_SKY_P_DOWN);
    const float e = sign(s) * x * (0.5 * PK_PI);
    const float az = (uv.x - 0.5) * (2.0 * PK_PI);
    return vec3(cos(e) * cos(az), cos(e) * sin(az), sin(e));
}
vec3 cmMissSky(vec3 O, vec3 V)
{
#ifdef CLEAN_MISS_SKY_BAKE
    return vec3(0.0);   // (unreachable in the bake: keeps cmCaptureSky parseable without declaring binding 74)
#else
    const float h = clamp(O.z - ssr.haze_mode.z, 0.0, MISS_SKY_TOP);
    const float k = min(floor(pow(h / MISS_SKY_TOP, 1.0 / MISS_SKY_ALT) * float(MISS_SKY_LAYERS - 1)), float(MISS_SKY_LAYERS - 2));
    const float h0 = cmMissSkyLayerHeight(k), h1 = cmMissSkyLayerHeight(k + 1.0);
    const float f = clamp((h - h0) / (h1 - h0), 0.0, 1.0);
    return textureLod(uMissSkyLut, vec3(cmMissSkyUv(V), (k + f + 0.5) / float(MISS_SKY_LAYERS)), 0.0).rgb;
#endif
}
#endif
