// Fixtures for the shared alpha classifier (indra/llimage/llimagealphaclass.h), run by
// scripts/check/checks/image_alpha_class.py (host C++ compiler, no viewer build).
//   CLASS    fully opaque, 99% opaque with a few soft texels, 99.5% opaque with alpha-0 holes,
//            binary mask, soft-edged mask, real gradient blend, faint ghost, all clear,
//            uniform near-opaque, alpha-only images (single channel, RGBA with black RGB),
//            no alpha channel.
//   PARITY   LLImageAlpha::analyze's llMask / partial against a verbatim copy of the old
//            LLTextureData math (vk_alpha_is_mask) on random images, even and odd sizes and
//            1xN strips: the renderer's mask / gradient verdicts must not move.
#include "llimagealphaclass.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

using namespace LLImageAlpha;

static int g_fail = 0;
#define CHECK(cond, ...) do { if (!(cond)) { std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); ++g_fail; } } while (0)

// The pre-refactor LLTextureData worker test, verbatim (types renamed to std ones).
static bool old_vk_alpha_is_mask(const uint8_t* data_in, uint32_t w, uint32_t h, uint32_t alpha_offset, uint32_t alpha_stride,
                                 uint32_t& partial)
{
    partial = 0;
    auto is_partial = [](uint32_t a) -> uint32_t { return (a > 16 && a < 240) ? 1u : 0u; };
    uint32_t length = w * h;
    uint32_t alphatotal = 0;
    uint32_t sample[16];
    memset(sample, 0, sizeof(uint32_t) * 16);
    if (w >= 2 && h >= 2 && (w % 2) == 0 && (h % 2) == 0)
    {
        const uint8_t* rowstart = data_in + alpha_offset;
        for (uint32_t y = 0; y < h; y += 2)
        {
            const uint8_t* current = rowstart;
            for (uint32_t x = 0; x < w; x += 2)
            {
                const uint32_t s1 = current[0];             alphatotal += s1;
                const uint32_t s2 = current[w * alpha_stride]; alphatotal += s2;
                current += alpha_stride;
                const uint32_t s3 = current[0];             alphatotal += s3;
                const uint32_t s4 = current[w * alpha_stride]; alphatotal += s4;
                current += alpha_stride;
                ++sample[s1 / 16]; ++sample[s2 / 16]; ++sample[s3 / 16]; ++sample[s4 / 16];
                partial += is_partial(s1) + is_partial(s2) + is_partial(s3) + is_partial(s4);
                const uint32_t asum = (s1 + s2 + s3 + s4);
                alphatotal += asum;
                sample[asum / (16 * 4)] += 4;
            }
            rowstart += 2 * w * alpha_stride;
        }
        length *= 2;
    }
    else
    {
        const uint8_t* current = data_in + alpha_offset;
        for (uint32_t i = 0; i < length; i++)
        {
            const uint32_t s1 = *current;
            alphatotal += s1;
            ++sample[s1 / 16];
            partial += is_partial(s1);
            current += alpha_stride;
        }
    }
    uint32_t midrangetotal = 0, lowerhalftotal = 0, upperhalftotal = 0;
    for (uint32_t i = 2; i < 13; i++) midrangetotal += sample[i];
    for (uint32_t i = 0; i < 8; i++)  lowerhalftotal += sample[i];
    for (uint32_t i = 8; i < 16; i++) upperhalftotal += sample[i];
    return !(midrangetotal > length / 48 ||
             (lowerhalftotal == length && alphatotal != 0) ||
             (upperhalftotal == length && alphatotal != 255 * length));
}

// An RGBA image whose alpha comes from f(x, y); RGB is a fixed colour.
template <typename F>
static std::vector<uint8_t> rgba(uint32_t w, uint32_t h, F f)
{
    std::vector<uint8_t> img((size_t)w * h * 4);
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x)
        {
            uint8_t* p = &img[((size_t)y * w + x) * 4];
            p[0] = 200; p[1] = 120; p[2] = 40; p[3] = (uint8_t)f(x, y);
        }
    return img;
}

static EClass cls(const std::vector<uint8_t>& img, uint32_t w, uint32_t h, uint32_t comps = 4)
{
    return classifyImage(img.data(), w, h, comps);
}

static void testClasses()
{
    const uint32_t W = 128, H = 128;   // 16384 texels; 1% = 163

    {   // fully opaque: every alpha 255
        auto img = rgba(W, H, [](uint32_t, uint32_t) { return 255; });
        CHECK(cls(img, W, H) == EClass::AC_OPAQUE_EXACT, "all-255 alpha: %s", className(cls(img, W, H)));
    }
    {   // ~99% opaque, a few soft texels (100 texels at 200 = 0.6%): near-opaque
        auto img = rgba(W, H, [](uint32_t x, uint32_t y) { return (y == 7 && x < 100) ? 200 : 255; });
        CHECK(cls(img, W, H) == EClass::AC_OPAQUE_NEAR, "99%% opaque + soft texels: %s", className(cls(img, W, H)));
    }
    {   // uniform 245 (0.96): effectively opaque everywhere
        auto img = rgba(W, H, [](uint32_t, uint32_t) { return 245; });
        CHECK(cls(img, W, H) == EClass::AC_OPAQUE_NEAR, "uniform 245: %s", className(cls(img, W, H)));
    }
    {   // too many soft texels (2% at 220): no longer near-opaque (still a mask by the gradient rule)
        auto img = rgba(W, H, [](uint32_t x, uint32_t y) { return (y < 3 && x < 110) ? 220 : 255; });
        const EClass c = cls(img, W, H);
        CHECK(c != EClass::AC_OPAQUE_NEAR && c != EClass::AC_OPAQUE_EXACT, "2%% soft texels counted opaque: %s", className(c));
    }
    {   // 99.5% opaque with alpha-0 holes (80 texels): a hole is a mask, never stripped
        auto img = rgba(W, H, [](uint32_t x, uint32_t y) { return (y == 64 && x >= 20 && x < 100) ? 0 : 255; });
        CHECK(cls(img, W, H) == EClass::AC_MASK, "opaque with holes: %s", className(cls(img, W, H)));
    }
    {   // one alpha-0 texel in an otherwise opaque image: still a hole
        auto img = rgba(W, H, [](uint32_t x, uint32_t y) { return (x == 5 && y == 5) ? 0 : 255; });
        CHECK(cls(img, W, H) == EClass::AC_MASK, "single hole: %s", className(cls(img, W, H)));
    }
    {   // binary mask: a disc, 0 / 255 only
        auto img = rgba(W, H, [](uint32_t x, uint32_t y)
        {
            const int dx = (int)x - 64, dy = (int)y - 64;
            return dx * dx + dy * dy < 40 * 40 ? 255 : 0;
        });
        Stats st;
        const EClass c = classifyImage(img.data(), W, H, 4, kDefaultMaskMaxGradientPct, &st);
        CHECK(c == EClass::AC_MASK, "binary mask: %s", className(c));
        CHECK(st.llMask, "binary mask fails LL's strict test");
    }
    {   // soft-edged mask: the disc with a 3-texel anti-aliased ramp at its edge
        auto img = rgba(W, H, [](uint32_t x, uint32_t y)
        {
            const int dx = (int)x - 64, dy = (int)y - 64;
            const float d = std::sqrt((float)(dx * dx + dy * dy));
            const float t = (40.f - d) / 3.f;   // 1 inside, 0 outside, ramp over 3 texels
            return (int)(255.f * (t < 0.f ? 0.f : t > 1.f ? 1.f : t) + 0.5f);
        });
        Stats st;
        const EClass c = classifyImage(img.data(), W, H, 4, kDefaultMaskMaxGradientPct, &st);
        CHECK(c == EClass::AC_MASK, "soft-edged mask: %s (gradient %u%%)", className(c), (unsigned)st.gradientPct);
        CHECK(st.gradientPct > 0 && st.gradientPct <= kDefaultMaskMaxGradientPct, "soft edge gradient %u%%", (unsigned)st.gradientPct);
    }
    {   // real gradient: a horizontal 0..255 ramp
        auto img = rgba(W, H, [](uint32_t x, uint32_t) { return (int)(x * 255 / 127); });
        CHECK(cls(img, W, H) == EClass::AC_BLEND, "gradient ramp: %s", className(cls(img, W, H)));
    }
    {   // uniform translucency (glass at 50%)
        auto img = rgba(W, H, [](uint32_t, uint32_t) { return 128; });
        CHECK(cls(img, W, H) == EClass::AC_BLEND, "uniform 128: %s", className(cls(img, W, H)));
    }
    {   // faint ghost (alpha 10 everywhere): a mask would erase it
        auto img = rgba(W, H, [](uint32_t, uint32_t) { return 10; });
        CHECK(cls(img, W, H) == EClass::AC_BLEND, "faint ghost: %s", className(cls(img, W, H)));
    }
    {   // all clear (alpha 0 everywhere): invisible either way; the cheaper mask
        auto img = rgba(W, H, [](uint32_t, uint32_t) { return 0; });
        CHECK(cls(img, W, H) == EClass::AC_MASK, "all clear: %s", className(cls(img, W, H)));
    }
    {   // alpha-only, single channel judged as alpha (analyze directly): a binary stencil
        std::vector<uint8_t> a((size_t)W * H);
        for (uint32_t i = 0; i < W * H; ++i) a[i] = ((i / W) % 16) < 8 ? 255 : 0;
        const EClass c = classify(analyze(a.data(), W, H, 0, 1));
        CHECK(c == EClass::AC_MASK, "single-channel stencil: %s", className(c));
        // ...and a single-channel ramp
        for (uint32_t i = 0; i < W * H; ++i) a[i] = (uint8_t)((i % W) * 2);
        CHECK(classify(analyze(a.data(), W, H, 0, 1)) == EClass::AC_BLEND, "single-channel ramp not blend");
        // a single channel through classifyImage is luminance: no alpha channel
        CHECK(classifyImage(a.data(), W, H, 1) == EClass::AC_NO_ALPHA, "1 component judged as alpha");
    }
    {   // alpha-only RGBA: black RGB, the shape lives only in alpha
        std::vector<uint8_t> img((size_t)W * H * 4, 0);
        for (uint32_t i = 0; i < W * H; ++i) img[i * 4 + 3] = ((i % W) < 64) ? 255 : 0;
        CHECK(cls(img, W, H) == EClass::AC_MASK, "black RGB + binary alpha: %s", className(cls(img, W, H)));
        for (uint32_t i = 0; i < W * H; ++i) img[i * 4 + 3] = (uint8_t)((i % W) * 2);
        CHECK(cls(img, W, H) == EClass::AC_BLEND, "black RGB + ramp alpha: %s", className(cls(img, W, H)));
    }
    {   // luminance + alpha (2 components)
        std::vector<uint8_t> img((size_t)W * H * 2, 255);
        CHECK(classifyImage(img.data(), W, H, 2) == EClass::AC_OPAQUE_EXACT, "LA all-255 not opaque");
        img[1] = 0;
        CHECK(classifyImage(img.data(), W, H, 2) == EClass::AC_MASK, "LA with one hole not a mask");
    }
    {   // no alpha channel
        std::vector<uint8_t> img((size_t)W * H * 3, 77);
        CHECK(classifyImage(img.data(), W, H, 3) == EClass::AC_NO_ALPHA, "RGB judged");
    }
    {   // the live gradient threshold is honoured: ~10% of texels at 100 (the rest a binary
        // stripe pattern) fails LL's strict test, so it is a mask at 15% and a blend at 5%
        auto img = rgba(W, H, [](uint32_t x, uint32_t y) { return (y < 13) ? 100 : ((x & 1) ? 255 : 0); });
        const Stats st = analyze(img.data(), W, H, 3, 4);
        CHECK(!st.llMask, "10%% mid-range passed LL's strict test");
        CHECK(st.gradientPct == 10, "gradient %u%% (want 10)", (unsigned)st.gradientPct);
        CHECK(classify(st, 15) == EClass::AC_MASK, "10%% partial not a mask at 15%%");
        CHECK(classify(st, 5) == EClass::AC_BLEND, "10%% partial a mask at 5%%");
    }
    {   // empty input
        CHECK(classify(analyze(nullptr, 0, 0, 0, 4)) == EClass::AC_UNKNOWN, "empty not unknown");
    }
}

static void testParity()
{
    std::mt19937 rng(1234567u);
    const uint32_t sizes[][2] = {{1, 1}, {1, 7}, {7, 1}, {2, 2}, {3, 5}, {4, 4}, {16, 8}, {17, 9}, {32, 32},
                                 {1, 64}, {64, 1}, {33, 32}, {128, 64}, {255, 3}, {256, 256}};
    const uint32_t strides[] = {1, 2, 4};
    int cases = 0;
    for (const auto& sz : sizes)
    {
        for (uint32_t stride : strides)
        {
            for (int kind = 0; kind < 6; ++kind)
            {
                const uint32_t w = sz[0], h = sz[1];
                std::vector<uint8_t> img((size_t)w * h * stride);
                for (size_t i = 0; i < img.size(); ++i)
                {
                    const uint32_t r = rng();
                    switch (kind)
                    {
                        case 0: img[i] = (uint8_t)r; break;                                   // noise
                        case 1: img[i] = (r & 1) ? 255 : 0; break;                            // binary
                        case 2: img[i] = (r % 100) ? 255 : (uint8_t)(r >> 8); break;          // mostly opaque
                        case 3: img[i] = (r % 50) ? ((r & 2) ? 255 : 0) : (uint8_t)(r >> 8); break; // soft mask
                        case 4: img[i] = (uint8_t)(200 + (r % 56)); break;                    // upper half
                        default: img[i] = (uint8_t)(r % 100); break;                          // lower half
                    }
                }
                const uint32_t off = stride - 1;
                uint32_t old_partial = 0;
                const bool old_mask = old_vk_alpha_is_mask(img.data(), w, h, off, stride, old_partial);
                const Stats st = analyze(img.data(), w, h, off, stride);
                CHECK(st.llMask == old_mask, "llMask parity %ux%u stride %u kind %d: new %d old %d", w, h, stride, kind,
                      (int)st.llMask, (int)old_mask);
                CHECK(st.partial == old_partial, "partial parity %ux%u stride %u kind %d: new %llu old %u", w, h, stride, kind,
                      (unsigned long long)st.partial, old_partial);
                ++cases;
            }
        }
    }
    // Huge image: the U32 wrap-around of alphatotal / 255 * length must match too (4096^2,
    // all 254 -> upper half, not all 255).
    {
        const uint32_t w = 4096, h = 4096;
        std::vector<uint8_t> img((size_t)w * h, 254);
        uint32_t old_partial = 0;
        const bool old_mask = old_vk_alpha_is_mask(img.data(), w, h, 0, 1, old_partial);
        const Stats st = analyze(img.data(), w, h, 0, 1);
        CHECK(st.llMask == old_mask, "4096^2 llMask parity: new %d old %d", (int)st.llMask, (int)old_mask);
        CHECK(st.partial == old_partial, "4096^2 partial parity");
        ++cases;
    }
    std::printf("parity: %d cases\n", cases);
}

int main()
{
    testClasses();
    testParity();
    if (g_fail)
    {
        std::printf("%d failure(s)\n", g_fail);
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
