// #703 the RmlUi layer's anti-aliasing decisions (indra/newview/vkgfx/ssrmluimsaa.h).
#include "ssrmluimsaa.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>

static int failures = 0;
static void expect(bool ok, const char* what)
{
    if (!ok)
    {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

static const unsigned char* B(const float* p) { return reinterpret_cast<const unsigned char*>(p); }

int main()
{
    using namespace ssrmluimsaa;
    const uint32_t all = 1u | 2u | 4u | 8u, noTwo = 1u | 4u;
    const uint64_t gb8 = 8ull << 30, gb2 = 2ull << 30, gb32 = 32ull << 30;

    // The owner's case: 1080p at UI scale 1 gets 4 samples; the 4K display at 1.5 gets 2.
    expect(samples(1920, 1080, 1.f, all, gb8) == 4, "1080p, ratio 1: 4x");
    expect(samples(1920, 1022, 1.f, all, gb8) == 4, "1080p window, ratio 1: 4x");
    expect(samples(1920, 1080, 1.25f, all, gb8) == 4, "ratio 1.25: still 4x");
    expect(samples(1920, 1080, 1.5f, all, gb8) == 2, "1080p at UI scale 1.5: 2x");
    expect(samples(3840, 2160, 1.5f, all, gb32) == 2, "4K at 1.5 (5090): 2x");
    expect(samples(3840, 2160, 2.f, all, gb32) == 2, "4K at 2: 2x");
    // 4K at ratio 1 would want 4x, but 3 x 133 MB is over the 256 MB cap: 2x.
    expect(samples(3840, 2160, 1.f, all, gb32) == 2, "4K at ratio 1: memory caps it to 2x");
    expect(samples(2560, 1440, 1.f, all, gb8) == 4, "1440p, ratio 1: 4x (177 MB)");
    // A small card: the cap is 1/32 of its heap.
    expect(samples(1920, 1080, 1.f, all, gb2) == 2, "2 GB card at 1080p: 2x");
    expect(samples(3840, 2160, 1.5f, all, gb2) == 1, "2 GB card at 4K: none");
    expect(samples(1920, 1080, 1.f, all, 0) == 1 && samples(1280, 720, 1.f, all, 0) == 2, "unknown heap: the 32 MB floor");
    // Device support: Vulkan only guarantees 1 and 4 samples.
    expect(samples(1920, 1080, 1.5f, noTwo, gb8) == 4, "2x unsupported, 4x fits: 4x");
    expect(samples(3840, 2160, 1.5f, noTwo, gb32) == 1, "2x unsupported, 4x does not fit: none");
    expect(samples(1920, 1080, 1.f, 1u, gb8) == 1, "no multisampling: none");
    // Invalid inputs.
    expect(samples(0, 1080, 1.f, all, gb8) == 1, "zero width");
    expect(samples(1920, 1080, std::numeric_limits<float>::quiet_NaN(), all, gb8) == 4, "NaN ratio: as 1");
    expect(samples(1920, 1080, std::numeric_limits<float>::infinity(), all, gb8) == 4, "infinite ratio: as 1");
    expect(samples(1920, 1080, -2.f, all, gb8) == 4, "negative ratio: as 1");
    // The lab's override.
    expect(samples(1920, 1080, 1.f, all, gb8, 1) == 1, "override 1");
    expect(samples(1920, 1080, 1.f, all, gb8, 2) == 2, "override 2");
    expect(samples(3840, 2160, 1.f, all, gb8, 8) == 8, "override 8 ignores the cap");
    expect(samples(1920, 1080, 1.f, noTwo, gb8, 2) == 1, "override of an unsupported count");
    expect(samples(1920, 1080, 1.f, all, gb8, 3) == 1, "override of a non-power of two");
    expect(cap(gb32) == kMaxCap && cap(gb2) == (64ull << 20) && cap(1ull << 20) == kMinCap, "cap clamps to [32, 256] MB");

    // flatQuads: RmlUi's GenerateQuad (TL, TR, BR, BL; 0 3 1, 1 3 2).
    const float quad[] = { 10.f, 20.f, 30.f, 20.f, 30.f, 40.f, 10.f, 40.f };
    const int   quadIdx[] = { 0, 3, 1, 1, 3, 2 };
    expect(flatQuads(B(quad), 8, 4, quadIdx, 6), "GenerateQuad is flat");
    const float frac[] = { 10.5f, 20.25f, 30.5f, 20.25f, 30.5f, 40.75f, 10.5f, 40.75f };
    expect(flatQuads(B(frac), 8, 4, quadIdx, 6), "a quad at fractional positions is flat (edges still axis-aligned)");
    // Two glyphs in one mesh.
    const float glyphs[] = { 0, 0, 8, 0, 8, 12, 0, 12, 9, 0, 15, 0, 15, 12, 9, 12 };
    const int   glyphIdx[] = { 0, 3, 1, 1, 3, 2, 4, 7, 5, 5, 7, 6 };
    expect(flatQuads(B(glyphs), 8, 8, glyphIdx, 12), "a run of glyph quads is flat");
    // The llimage decorator's scale-9 cell order (a, a+4, a+5, a, a+5, a+1) on a 4 x 4 grid.
    float grid[32];
    const float gx[4] = { 0, 4, 60, 64 }, gy[4] = { 0, 4, 20, 24 };
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 4; ++i)
        {
            grid[2 * (j * 4 + i)]     = gx[i];
            grid[2 * (j * 4 + i) + 1] = gy[j];
        }
    int nine[54], n = 0;
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i)
        {
            const int a = j * 4 + i;
            for (int k : { a, a + 4, a + 5, a, a + 5, a + 1 })
                nine[n++] = k;
        }
    expect(flatQuads(B(grid), 8, 16, nine, 54), "scale-9 image mesh is flat");
    // Not flat: a lone triangle, a slanted quad, a quad whose halves share a side, a degenerate corner.
    const int tri[] = { 0, 1, 2 };
    expect(!flatQuads(B(quad), 8, 4, tri, 3), "a lone triangle");
    const float slanted[] = { 10.f, 20.f, 30.f, 22.f, 30.f, 40.f, 10.f, 40.f };
    expect(!flatQuads(B(slanted), 8, 4, quadIdx, 6), "a slanted edge");
    const int sideShared[] = { 0, 1, 2, 0, 1, 3 };
    expect(!flatQuads(B(quad), 8, 4, sideShared, 6), "two halves sharing a side, not the diagonal");
    const float threeCorners[] = { 10.f, 20.f, 30.f, 20.f, 30.f, 40.f, 30.f, 40.f };
    expect(!flatQuads(B(threeCorners), 8, 4, quadIdx, 6), "two vertices on one corner");
    const int badIdx[] = { 0, 3, 1, 1, 3, 9 };
    expect(!flatQuads(B(quad), 8, 4, badIdx, 6), "an index out of range");
    const float nan[] = { std::nanf(""), 20.f, 30.f, 20.f, 30.f, 40.f, 10.f, 40.f };
    expect(!flatQuads(B(nan), 8, 4, quadIdx, 6), "a NaN position");
    expect(!flatQuads(B(quad), 8, 4, quadIdx, 0) && !flatQuads(B(nullptr), 8, 4, quadIdx, 6), "empty input");

    if (failures)
        return EXIT_FAILURE;
    std::puts("rmlui msaa: sample policy and flat-quad detection pass");
    return EXIT_SUCCESS;
}
