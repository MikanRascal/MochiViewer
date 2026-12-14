// vkclean -- SPECULAR ANTI-ALIASING: the lobe widening a surface's roughness / glossiness takes from
// the variance of its normal inside the pixel. Shared by clean_draw.frag (surfaceSpecAA: the G-buffer
// write, the split-transparency front layer and the forward lit FS -- the planar mirror, the alpha
// layers) and the CPU fixture scripts/check/test_spec_aa.cpp (scripts/check/checks/spec_aa.py), so the
// maths the check runs is the maths the GPU runs.
//
// THE PROBLEM: a normal map's detail near the pixel's Nyquist rate turns the normal over from pixel to
// pixel. A glossy lobe (GGX at low roughness, Blinn-Phong at exponents up to 368) maps those small
// turns onto large intensity steps: the highlight is point-sampled at a rate below the normal's
// frequency, and the far-field pattern folds into large swirling blotches (moire) that shift with
// every jitter phase. Filtering the normal (the mip chain) does not help: the averaged normal is
// still one direction, and the lobe around it is as narrow as before.
//
// THE FIX (standard practice): widen the lobe by the normal's variance over the pixel footprint.
//  * GEOMETRIC / SCREEN-SPACE term (Kaplanyan, Hill, Patney, Lefohn 2016, "Filtering Distributions of
//    Normals for Shading Antialiasing"; Tokuyoshi, Kaplanyan 2019, "Improved Geometric Specular
//    Antialiasing"): the screen-space derivatives of the FINAL shading normal (normal map, bump
//    preset, weather ripples, curvature -- all at once, every texture format). The kernel is
//    2 sigma^2 (|dN/dx|^2 + |dN/dy|^2), sigma^2 = 0.25 (a pixel-wide filter), added to alpha^2 and
//    clamped to kappa = 0.18 (the papers' threshold: the derivative is a quad-wide estimate, the
//    clamp bounds its error at silhouettes and triangle edges). clean_water.frag's glint used the same
//    kernel already (#204); it shares this one now.
//  * NO TEXTURE-SPACE (Toksvig) term: a filtered texel's length r < 1 would measure the variance the
//    mip filter averaged away, but alpha-less normal maps are stored BC5 by default (two channels, z
//    rebuilt -- unit length by construction, clean_normal_tex.glsl), and SL content is full of
//    normal maps authored short at level 0 (a "weaker" map painted with a lower blue): Toksvig on
//    those would turn a whole surface matte at every distance. The screen-space term sees the
//    sampled level's variation in every format.
//
// The widened value is what the G-buffer stores (G2.x), so every consumer -- the deferred lighting,
// the RT reflections' roughness, SSR, the probe LOD, the split transparency's stage C -- reads the AA'd
// lobe without code of its own.
#ifndef CLEAN_SPEC_AA_H
#define CLEAN_SPEC_AA_H
#ifdef __cplusplus
#define SAA_FN inline
#else
#define SAA_FN
#endif

#define SPEC_AA_SIGMA2_X2      0.5    // 2 sigma^2, sigma^2 = 0.25 (Tokuyoshi-Kaplanyan 2019)
#define SPEC_AA_KAPPA          0.18   // the screen-space kernel's clamp (alpha^2)
#define SPEC_AA_LEGACY_EXP     368.0  // LL RenderSpecularExponent: n = gloss^2 x 368 (clean_brdf.glsl)
#define SPEC_AA_LEGACY_FLOOR   0.15   // legacy gloss keeps at least this fraction (see specAAGloss)

// Screen-space kernel (alpha^2 to add). dn2 = dot(dN/dx, dN/dx) + dot(dN/dy, dN/dy). A NaN / negative
// estimate adds nothing; anything past the clamp adds the clamp.
SAA_FN float specAAKernel(float dn2)
{
    const float k = SPEC_AA_SIGMA2_X2 * dn2;
    if (!(k > 0.0)) return 0.0;
    return k < SPEC_AA_KAPPA ? k : SPEC_AA_KAPPA;
}

// PBR perceptual roughness (alpha = rough^2) widened by `add` (alpha^2). Never sharper than the input.
SAA_FN float specAARough(float rough, float add)
{
    if (!(add > 0.0)) return rough;
    const float r = rough > 0.0 ? rough : 0.0;
    float a2 = r * r * r * r + add;
    a2 = a2 < 1.0 ? a2 : 1.0;
    const float w = sqrt(sqrt(a2));
    return w > rough ? w : rough;
}

// Legacy glossiness widened by `add` (alpha^2), through the Blinn-Phong exponent it drives
// (n = gloss^2 x 368, clean_brdf.glsl legacyLightFunc) and the Beckmann / Phong correspondence
// n = 2 / alpha^2 - 2 (Walter et al. 2007). Never glossier than the input; gloss 0 (no specular) stays
// 0. LL's legacy gloss is also the glossy env's WEIGHT (lightSurface: fresnel x gloss): that weight
// does NOT take the widened value -- SurfaceLit.glossW / G2.y keep the material's (legacyGlossWeight),
// so the reflection keeps its strength while its lobe widens. A gloss > 0 never reaches 0 (every
// "gloss > 0" gate would drop the specular outright): the result keeps SPEC_AA_LEGACY_FLOOR of the
// input (alpha^2 0.19 at gloss 1, just past the kernel's clamp) and at least one 8-bit G2.x step.
SAA_FN float specAAGloss(float gloss, float add)
{
    if (!(gloss > 0.0) || !(add > 0.0)) return gloss;
    const float n = gloss * gloss * SPEC_AA_LEGACY_EXP;
    float a2 = 2.0 / (n + 2.0) + add;
    a2 = a2 < 1.0 ? a2 : 1.0;
    float nw = 2.0 / a2 - 2.0;
    nw = nw > 0.0 ? nw : 0.0;
    float g = sqrt(nw / SPEC_AA_LEGACY_EXP);
    float lo = gloss * SPEC_AA_LEGACY_FLOOR;
    const float step8 = gloss < (1.0 / 255.0) ? gloss : (1.0 / 255.0);
    lo = lo > step8 ? lo : step8;
    g = g > lo ? g : lo;
    return g < gloss ? g : gloss;
}
#endif
