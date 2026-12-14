// Specular anti-aliasing fixture (scripts/check/checks/spec_aa.py): the lobe widening clean_draw.frag's
// surfaceSpecAA applies before the G-buffer write (indra/vkclean/shaders/clean_spec_aa.h, included as-is).
//   IDENTITY  a flat / constant normal (zero derivatives) leaves roughness and glossiness bit-exact;
//   NEVER SHARPER  over a sweep of inputs the widened roughness is >= the input and the widened gloss <= it;
//   CLAMP     the screen-space kernel never adds more than kappa (0.18) to alpha^2, whatever the derivative
//             (huge, inf, NaN, negative);
//   MONOTONE  more normal variance never gives a sharper lobe;
//   G-BUFFER  after 8-bit UNORM quantization (G2.x) the widened value still never rounds below the original;
//   LEGACY    gloss > 0 never reaches 0 (keeps SPEC_AA_LEGACY_FLOOR and one 8-bit step), gloss 0 stays 0; the
//             exponent mapping agrees with the PBR mapping on alpha^2 (n = 2 / alpha^2 - 2);
//   ALIASING  a near-Nyquist sinusoidal normal: the pixel-to-pixel highlight contrast drops (printed);
//   DOOR      the owner's case (#spec-aa): a glossy normal-mapped surface whose normal turns ~0.5 rad between
//             neighbouring pixels gets its full kernel (alpha^2 >= 0.18) -- the swirl's highlight spreads
//             instead of switching on and off between pixels; a smooth curved surface (0.01 rad / px) is
//             nearly untouched.
//   WATER     the glint's old inline kernel (clean_water.frag before the shared header) equals the shared one.
#include <cmath>
#include <cstdio>
#include <limits>

using std::sqrt;
#include "clean_spec_aa.h"

static int g_fail = 0;
#define CHECK(cond, ...) do { if (!(cond)) { std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); ++g_fail; } } while (0)

static float q8(float v) { v = v < 0.f ? 0.f : (v > 1.f ? 1.f : v); return std::floor(v * 255.f + 0.5f) / 255.f; }
static float alpha2OfRough(float r) { return r * r * r * r; }
static float alpha2OfGloss(float g) { const float n = g * g * (float)SPEC_AA_LEGACY_EXP; return 2.f / (n + 2.f); }

// (the derivative sum of a normal that turns by `rad` per pixel in x and y: |dN|^2 ~ rad^2 each)
static float dn2OfTurn(float rad) { return 2.f * rad * rad; }

int main()
{
    // IDENTITY
    for (int i = 0; i <= 255; ++i)
    {
        const float v = (float)i / 255.f;
        CHECK(specAARough(v, specAAKernel(0.f)) == v, "rough %g changed with zero variance", v);
        CHECK(specAAGloss(v, specAAKernel(0.f)) == v, "gloss %g changed with zero variance", v);
    }
    // CLAMP (+ NaN / inf / negative)
    const float inf = std::numeric_limits<float>::infinity();
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(specAAKernel(inf) == (float)SPEC_AA_KAPPA, "inf derivative: kernel %g", specAAKernel(inf));
    CHECK(specAAKernel(nan) == 0.f, "NaN derivative must add nothing: %g", specAAKernel(nan));
    CHECK(specAAKernel(-1.f) == 0.f, "negative estimate must add nothing");
    CHECK(specAAKernel(1e6f) == (float)SPEC_AA_KAPPA, "huge derivative: kernel %g", specAAKernel(1e6f));
    CHECK(std::fabs(specAAKernel(0.1f) - 0.05f) < 1e-7f, "kernel scale: 2 sigma^2 = 0.5 (got %g for 0.1)", specAAKernel(0.1f));
    // NEVER SHARPER, MONOTONE, G-BUFFER quantization
    for (int i = 0; i <= 255; ++i)
    {
        const float v = (float)i / 255.f;
        float prevR = v, prevG = v;
        for (int k = 0; k <= 64; ++k)
        {
            const float add = specAAKernel(0.01f * (float)k * (float)k);
            const float r = specAARough(v, add), g = specAAGloss(v, add);
            CHECK(r >= v && r <= 1.f, "rough %g -> %g (add %g)", v, r, add);
            CHECK(g <= v && g >= 0.f, "gloss %g -> %g (add %g)", v, g, add);
            CHECK(r >= prevR, "rough not monotone in variance: %g after %g", r, prevR);
            CHECK(g <= prevG, "gloss not monotone in variance: %g after %g", g, prevG);
            CHECK(q8(r) >= q8(v), "G2.x: widened rough %g stores below %g", r, v);
            CHECK(q8(g) <= q8(v), "G2.x: widened gloss %g stores above %g", g, v);
            // the alpha^2 actually added is the kernel's (PBR, until alpha^2 saturates at 1)
            if (alpha2OfRough(v) + add < 1.f)
                CHECK(std::fabs(alpha2OfRough(r) - (alpha2OfRough(v) + add)) < 2e-5f,
                      "rough %g: alpha^2 %g, want %g", v, alpha2OfRough(r), alpha2OfRough(v) + add);
            prevR = r; prevG = g;
        }
    }
    // LEGACY: never to 0, the floor, the exponent mapping
    for (int i = 1; i <= 255; ++i)
    {
        const float v = (float)i / 255.f;
        const float g = specAAGloss(v, (float)SPEC_AA_KAPPA);
        CHECK(g > 0.f && g >= v * (float)SPEC_AA_LEGACY_FLOOR - 1e-6f, "gloss %g fell to %g", v, g);
        CHECK(q8(g) > 0.f, "gloss %g widened to %g stores as 0 in G2.x", v, g);
        CHECK(specAAGloss(v, 1.f) > 0.f && q8(specAAGloss(v, 1.f)) > 0.f, "gloss %g: a saturated alpha^2 must not zero it", v);
        const float gs = specAAGloss(v, 0.01f);
        if (v >= 0.05f && gs > v * (float)SPEC_AA_LEGACY_FLOOR + 1e-4f && gs < v - 1e-4f)   // (below: n ~ 0, float noise)
            CHECK(std::fabs(alpha2OfGloss(gs) - (alpha2OfGloss(v) + 0.01f)) < 1e-4f,
                  "gloss %g: alpha^2 %g, want %g", v, alpha2OfGloss(gs), alpha2OfGloss(v) + 0.01f);
    }
    CHECK(specAAGloss(0.f, (float)SPEC_AA_KAPPA) == 0.f, "gloss 0 must stay 0");
    // DOOR: glossy PBR (rough 0.15) and legacy (gloss 0.8 ~ n 235) under a fast-turning normal map
    {
        const float add = specAAKernel(dn2OfTurn(0.5f));
        CHECK(add == (float)SPEC_AA_KAPPA, "a 0.5 rad / px normal map must take the full kernel (got %g)", add);
        const float r = specAARough(0.15f, add);
        CHECK(alpha2OfRough(r) >= 0.18f, "door PBR: alpha^2 %g", alpha2OfRough(r));
        const float g = specAAGloss(0.8f, add);
        CHECK(alpha2OfGloss(g) >= alpha2OfGloss(0.8f) + 0.18f - 1e-4f,
              "door legacy: alpha^2 %g, want the full kernel over %g", alpha2OfGloss(g), alpha2OfGloss(0.8f));
        // gloss 1 (n 368) takes the full kernel too: the floor sits just past it
        CHECK(alpha2OfGloss(specAAGloss(1.f, add)) >= alpha2OfGloss(1.f) + 0.18f - 1e-4f,
              "gloss 1: the floor clips the kernel (alpha^2 %g)", alpha2OfGloss(specAAGloss(1.f, add)));
        // a smooth curved surface: 0.01 rad / px
        const float addC = specAAKernel(dn2OfTurn(0.01f));
        CHECK(addC < 1.5e-4f, "curved surface kernel %g", addC);
        CHECK(specAARough(0.5f, addC) - 0.5f < 1e-3f, "rough 0.5 on a curve: %g", specAARough(0.5f, addC));
    }
    // WATER: the glint's former inline form
    for (int i = 0; i <= 255; ++i)
    {
        const float rough = (float)i / 255.f;
        for (int k = 0; k <= 40; ++k)
        {
            const float dn2 = 0.02f * (float)k * (float)k;
            const float a = std::fmax(rough, 8.f / 255.f);
            const float kvar = std::fmin(0.5f * dn2, 0.18f);
            const float old = std::sqrt(std::sqrt(std::fmin(a * a * a * a + kvar, 1.f)));
            const float now = specAARough(a, specAAKernel(dn2));
            CHECK(std::fabs(old - now) < 1e-6f, "water rough %g dn2 %g: old %g new %g", rough, dn2, old, now);
        }
    }
    // ALIASING: a pixel grid over a near-Nyquist normal map that bumps in both directions (slopes
    // A sin(2 pi f x) and A sin(2 pi f y + 1)), lit with the half vector tilted by phi (swept over the
    // highlight's core and edge). The REFERENCE is each pixel's box-filtered (8x8 supersampled) highlight --
    // what anti-aliasing converges to; the error is the RMS of point-sampled shading against it, relative to
    // the reference's mean, without and with the widening (dn2: the finite differences a fine dFdx / dFdy
    // take). The lobes: clean_brdf.glsl legacyLightFunc (normalized Blinn-Phong) and GGX D.
    {
        const float PI_ = 3.14159265f;
        auto blinn = [&](float nh, float g) {
            const float n = g * g * 368.f;
            return std::pow(std::fmax(nh, 0.f), n) * ((n + 2.f) * (n + 4.f)) / (8.f * PI_ * (std::exp2(-n * 0.5f) + n));
        };
        auto ggx = [&](float nh, float rough) {
            const float a = rough * rough, a2 = a * a;
            const float d = nh * nh * (a2 - 1.f) + 1.f;
            return a2 / (PI_ * d * d);
        };
        struct V3 { float x, y, z; };
        struct Case { float amp, freq; };
        const Case cases[] = {{0.05f, 0.45f}, {0.15f, 0.40f}, {0.30f, 0.47f}};
        for (const Case& c : cases)
        {
            const int W = 48, SS = 8, PH = 6;
            auto normal = [&](float x, float y) {
                const float sx = c.amp * std::sin(2.f * PI_ * c.freq * x), sy = c.amp * std::sin(2.f * PI_ * c.freq * y + 1.f);
                const float l = std::sqrt(sx * sx + sy * sy + 1.f);
                return V3{-sx / l, -sy / l, 1.f / l};
            };
            auto d2 = [](V3 a, V3 b) { return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z); };
            auto err = [&](bool aa, bool legacy, float mat) {
                double e2 = 0.0, ref = 0.0;
                for (int ph = 0; ph < PH; ++ph)
                {
                    const float phi = c.amp * 1.5f * (float)ph / (PH - 1);
                    const V3 H{std::sin(phi), 0.f, std::cos(phi)};
                    auto nh = [&](V3 n) { return n.x * H.x + n.y * H.y + n.z * H.z; };
                    for (int y = 0; y < W; ++y)
                        for (int x = 0; x < W; ++x)
                        {
                            double r = 0.0;
                            for (int j = 0; j < SS; ++j)
                                for (int i = 0; i < SS; ++i)
                                {
                                    const float h = nh(normal((float)x - 0.5f + ((float)i + 0.5f) / SS,
                                                              (float)y - 0.5f + ((float)j + 0.5f) / SS));
                                    r += legacy ? blinn(h, mat) : ggx(h, mat);
                                }
                            r /= SS * SS;
                            const V3 n0 = normal((float)x, (float)y);
                            const float dn2 = d2(normal((float)x + 1.f, (float)y), n0) + d2(normal((float)x, (float)y + 1.f), n0);
                            const float add = aa ? specAAKernel(dn2) : 0.f;
                            const float I = legacy ? blinn(nh(n0), specAAGloss(mat, add)) : ggx(nh(n0), specAARough(mat, add));
                            e2 += (I - r) * (I - r);
                            ref += r;
                        }
                }
                const double n = (double)PH * W * W;
                return std::sqrt(e2 / n) / (ref / n);
            };
            const double l0 = err(false, true, 0.8f), l1 = err(true, true, 0.8f);
            const double p0 = err(false, false, 0.15f), p1 = err(true, false, 0.15f);
            std::printf("aliasing amp %.2f f %.2f/px: rel. RMS error vs supersampled -- legacy gloss 0.8 %.3f -> %.3f, "
                        "PBR rough 0.15 %.3f -> %.3f\n", c.amp, c.freq, l0, l1, p0, p1);
            // where the point-sampled highlight aliases (error > 0.5 of the mean) the widening must bring it
            // closer to the supersampled one; where it barely aliases (a lobe already wider than the bumps:
            // the legacy gloss 0.8 under 0.05-rad bumps) the isotropic kernel over-softens -- bounded.
            if (l0 > 0.5) CHECK(l1 < 0.75 * l0, "legacy: error %g -> %g, not reduced", l0, l1);
            else          CHECK(l1 < 0.35, "legacy: a barely aliasing lobe over-softened: error %g -> %g", l0, l1);
            if (p0 > 0.5) CHECK(p1 < 0.8 * p0, "PBR: error %g -> %g, not reduced", p0, p1);
            else          CHECK(p1 < 0.35, "PBR: a barely aliasing lobe over-softened: error %g -> %g", p0, p1);
        }
    }
    if (g_fail) { std::printf("%d failure(s)\n", g_fail); return 1; }
    std::printf("spec-aa fixture: ok\n");
    return 0;
}
