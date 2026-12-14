/**
 * @file llimagealphaclass.h
 * @brief The one alpha-channel classifier (opaque / mask / blend) shared by uploads, the
 *        build tools' face defaults and the renderer's alpha analysis.
 *
 * Dependency free (standard headers only) so scripts/check/test_image_alpha_class.cpp
 * compiles it with the host compiler.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * $/LicenseInfo$
 */

#ifndef LL_LLIMAGEALPHACLASS_H
#define LL_LLIMAGEALPHACLASS_H

#include <cstdint>
#include <cstring>

namespace LLImageAlpha
{

// Levels (0..255 alpha). Shared with the renderer's gradient metric (LLTextureData,
// RenderCleanAutoMaskMaxGradient): a texel is "partial" when kClearLevel < a < kOpaqueLevel.
constexpr uint32_t kClearLevel  = 16;   // a <= 16: effectively transparent
constexpr uint32_t kOpaqueLevel = 240;  // a >= 240: effectively opaque (0.94)

// Near-opaque ("we would count it as opaque"): at most 1% of the texels below kOpaqueLevel
// and none below kNearOpaqueFloor. The floor is the default mask cutoff (0.5): a texel a
// mask would cut out is a hole, so a texture with any real hole is a mask, never opaque
// (stripping its alpha would fill the hole with whatever colour sits under it).
constexpr uint32_t kNearOpaqueSoftPermille = 10;   // 1.0%
constexpr uint32_t kNearOpaqueFloor        = 128;

// Mask: LL's strict histogram test (analyzeAlpha: < ~2% mid-range samples), or the partial
// fraction at or below this percent -- the renderer's auto-mask demotion threshold
// (RenderCleanAutoMaskMaxGradient default 0.15). Callers that can read settings pass the
// live value; llimage cannot.
constexpr uint32_t kDefaultMaskMaxGradientPct = 15;

enum class EClass : uint8_t
{
    AC_UNKNOWN = 0,     // not analysed (no pixels yet)
    AC_NO_ALPHA,        // no alpha channel (1 or 3 components, or nothing to judge)
    AC_OPAQUE_EXACT,    // every alpha is 255: the channel carries nothing; always stripped
    AC_OPAQUE_NEAR,     // effectively opaque (see kNearOpaque*): default opaque, alpha stripped
                        // where the user sees the choice
    AC_MASK,            // binary-ish alpha: alpha mask with the usual cutoff
    AC_BLEND,           // real translucency: alpha blending
};

inline const char* className(EClass c)
{
    switch (c)
    {
        case EClass::AC_NO_ALPHA:     return "no-alpha";
        case EClass::AC_OPAQUE_EXACT: return "opaque";
        case EClass::AC_OPAQUE_NEAR:  return "near-opaque";
        case EClass::AC_MASK:         return "mask";
        case EClass::AC_BLEND:        return "blend";
        default:                      return "unknown";
    }
}

inline bool isOpaqueClass(EClass c)
{
    return c == EClass::AC_NO_ALPHA || c == EClass::AC_OPAQUE_EXACT || c == EClass::AC_OPAQUE_NEAR;
}

struct Stats
{
    uint64_t pixels    = 0;
    uint64_t at255     = 0;   // a == 255
    uint64_t opaque    = 0;   // a >= kOpaqueLevel
    uint64_t belowFloor = 0;  // a <  kNearOpaqueFloor
    uint64_t partial   = 0;   // kClearLevel < a < kOpaqueLevel
    uint64_t zero      = 0;   // a == 0
    uint8_t  alphaMin  = 255;
    uint8_t  alphaMax  = 0;
    bool     llMask    = false;  // LL's analyzeAlpha histogram verdict (identical math)
    uint8_t  gradientPct = 255;  // floor(partial * 100 / pixels), as LLTextureData stores it
};

// One pass over the alpha channel: data + alpha_offset is the first texel's alpha, texels
// are alpha_stride bytes apart, rows tightly packed (w * alpha_stride bytes).
//
// llMask reproduces LLTextureData's histogram test exactly (the worker's vk_alpha_is_mask,
// including its U32 wrap-around on huge images): a 16-bin histogram of the texels plus a
// 2x2 box-filtered copy (even sizes only), mask unless more than 1/48 of the samples are
// mid-range (bins 2..12) or every sample sits in one half without being all 0 / all 255.
inline Stats analyze(const uint8_t* data, uint32_t w, uint32_t h, uint32_t alpha_offset, uint32_t alpha_stride)
{
    Stats s;
    if (!data || !w || !h || !alpha_stride) return s;
    s.pixels = (uint64_t)w * (uint64_t)h;

    uint32_t length = w * h;
    uint32_t alphatotal = 0;
    uint32_t sample[16];
    std::memset(sample, 0, sizeof(sample));

    auto count = [&s](uint32_t a)
    {
        s.at255      += (a == 255u);
        s.opaque     += (a >= kOpaqueLevel);
        s.belowFloor += (a < kNearOpaqueFloor);
        s.partial    += (a > kClearLevel && a < kOpaqueLevel);
        s.zero       += (a == 0u);
        if (a < s.alphaMin) s.alphaMin = (uint8_t)a;
        if (a > s.alphaMax) s.alphaMax = (uint8_t)a;
    };

    if (w >= 2 && h >= 2 && (w % 2) == 0 && (h % 2) == 0)
    {
        const uint8_t* rowstart = data + alpha_offset;
        for (uint32_t y = 0; y < h; y += 2)
        {
            const uint8_t* current = rowstart;
            for (uint32_t x = 0; x < w; x += 2)
            {
                const uint32_t s1 = current[0];                alphatotal += s1;
                const uint32_t s2 = current[w * alpha_stride]; alphatotal += s2;
                current += alpha_stride;
                const uint32_t s3 = current[0];                alphatotal += s3;
                const uint32_t s4 = current[w * alpha_stride]; alphatotal += s4;
                current += alpha_stride;
                ++sample[s1 / 16]; ++sample[s2 / 16]; ++sample[s3 / 16]; ++sample[s4 / 16];
                count(s1); count(s2); count(s3); count(s4);
                const uint32_t asum = (s1 + s2 + s3 + s4);
                alphatotal += asum;
                sample[asum / (16 * 4)] += 4;
            }
            rowstart += 2 * w * alpha_stride;
        }
        length *= 2;   // everything was sampled twice
    }
    else
    {
        const uint8_t* current = data + alpha_offset;
        for (uint32_t i = 0; i < length; i++)
        {
            const uint32_t s1 = *current;
            alphatotal += s1;
            ++sample[s1 / 16];
            count(s1);
            current += alpha_stride;
        }
    }

    uint32_t midrangetotal = 0, lowerhalftotal = 0, upperhalftotal = 0;
    for (uint32_t i = 2; i < 13; i++) midrangetotal += sample[i];
    for (uint32_t i = 0; i < 8; i++)  lowerhalftotal += sample[i];
    for (uint32_t i = 8; i < 16; i++) upperhalftotal += sample[i];
    s.llMask = !(midrangetotal > length / 48 ||
                 (lowerhalftotal == length && alphatotal != 0) ||
                 (upperhalftotal == length && alphatotal != 255 * length));

    const uint64_t pct = (s.partial * 100u) / (s.pixels ? s.pixels : 1u);
    s.gradientPct = (uint8_t)(pct > 100u ? 100u : pct);
    return s;
}

// Opaque / mask / blend from the stats (see the constants above).
inline EClass classify(const Stats& s, uint32_t mask_max_gradient_pct = kDefaultMaskMaxGradientPct)
{
    if (!s.pixels) return EClass::AC_UNKNOWN;
    if (s.at255 == s.pixels) return EClass::AC_OPAQUE_EXACT;
    const uint64_t soft = s.pixels - s.opaque;   // texels below kOpaqueLevel
    if (s.belowFloor == 0 && soft * 1000u <= s.pixels * kNearOpaqueSoftPermille)
        return EClass::AC_OPAQUE_NEAR;
    // Faint everywhere (nothing a mask would keep) but not fully clear: intentional ghosting,
    // which a mask would erase entirely. LL's test rejects it too; the gradient test would not.
    if (s.belowFloor == s.pixels && s.zero != s.pixels) return EClass::AC_BLEND;
    if (s.llMask) return EClass::AC_MASK;
    if ((uint32_t)s.gradientPct <= mask_max_gradient_pct) return EClass::AC_MASK;
    return EClass::AC_BLEND;
}

// The classifier for an interleaved 8-bit image: components 2 (luminance + alpha) or 4
// (RGBA) carry alpha in the last byte. 1 or 3 components have no alpha channel (a single
// channel is luminance in every upload path; pass it to analyze() directly to judge it as
// alpha).
inline EClass classifyImage(const uint8_t* data, uint32_t w, uint32_t h, uint32_t components,
                            uint32_t mask_max_gradient_pct = kDefaultMaskMaxGradientPct, Stats* stats_out = nullptr)
{
    if (components != 2 && components != 4) return EClass::AC_NO_ALPHA;
    const Stats s = analyze(data, w, h, components - 1, components);
    if (stats_out) *stats_out = s;
    return classify(s, mask_max_gradient_pct);
}

} // namespace LLImageAlpha

#endif // LL_LLIMAGEALPHACLASS_H
