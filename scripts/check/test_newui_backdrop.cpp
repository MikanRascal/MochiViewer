// #703 Tests for the shared blurred backdrop (decision 11, rules 10.2 / 10.3): one blur of the world
// per frame at reduced resolution, sampled by every glass surface inside its own shape
// (indra/newview/vkgfx/ssrmluibackdrop.h, used by ssrmluivk.cpp).
//   - plan(): the size of the blur and its radius from the target and the blur the kit asks for
//     (blur(12dp) arrives resolved at the current UI scale: 12 px at 1.0, 18 at 1.5, 24 at 2.0).
//   - isBackdropBlur(): which composites are RmlUi's backdrop-filter (they sample the shared
//     blur) and which are other filters (they keep their own path).
//   - sampleThrough(): a glass surface samples inside its own shape when its clip is its own
//     rounded border alone; anything else goes through the clip mask.
#include "ssrmluibackdrop.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>

namespace
{
int gFailures = 0;
void expect(bool ok, const std::string& what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what.c_str());
        ++gFailures;
    }
}
bool approx(float a, float b) { return std::fabs(a - b) < 1e-4f; }

void expectPlan(uint32_t w, uint32_t h, float sigmaPx, uint32_t factor, uint32_t halfW, uint32_t halfH, uint32_t outW,
                uint32_t outH, float sigma, const char* what)
{
    const ssbackdrop::Plan p = ssbackdrop::plan(w, h, sigmaPx);
    char buf[256];
    std::snprintf(buf, sizeof(buf), "%s: plan(%u, %u, %g) = factor %u, half %ux%u, out %ux%u, sigma %g; want %u, %ux%u, %ux%u, %g",
                  what, w, h, double(sigmaPx), p.factor, p.halfWidth, p.halfHeight, p.width, p.height, double(p.sigma), factor, halfW,
                  halfH, outW, outH, double(sigma));
    expect(p.factor == factor && p.halfWidth == halfW && p.halfHeight == halfH && p.width == outW && p.height == outH &&
               approx(p.sigma, sigma) && p.run() == (factor != 0),
           buf);
}

float bitsFloat(uint32_t bits)
{
    float f;
    std::memcpy(&f, &bits, sizeof(f));
    return f;
}

ssbackdrop::Composite rmluiBackdrop()
{
    // ElementEffects::RenderEffects(Enter): PushLayer() -> 2, CompositeLayers(1 -> 2, Blend, { blur })
    ssbackdrop::Composite c;
    c.lastActionIsPush = true;
    c.pushedLayer      = 2;
    c.topLayer         = 2;
    c.layerBelow       = 1;
    c.source           = 1;
    c.destination      = 2;
    c.filterCount      = 1;
    c.blurFilters      = 1;
    return c;
}
} // namespace

int main()
{
    // ---- plan: quarter resolution for the kit's 12 dp (12..24 px), half below 8 px ----
    // 2560 x 1440 at UI scale 1.0: blur(12dp) = 12 px -> a quarter-size blur of radius 3 there.
    expectPlan(2560, 1440, 12.f, 4, 1280, 720, 640, 360, 3.f, "1440p, scale 1.0");
    // UI scale 1.5: 18 px; the radius follows the scale.
    expectPlan(2560, 1440, 18.f, 4, 1280, 720, 640, 360, 4.5f, "1440p, scale 1.5");
    // 4K at 2.0: 24 px.
    expectPlan(3840, 2160, 24.f, 4, 1920, 1080, 960, 540, 6.f, "2160p, scale 2.0");
    // A small UI scale: under 8 px the blur runs at half size (a quarter would leave < 2 texels).
    expectPlan(1920, 1080, 6.f, 2, 960, 540, 960, 540, 3.f, "1080p, scale 0.5");
    expectPlan(1920, 1080, 8.f, 4, 960, 540, 480, 270, 2.f, "the quarter starts at 8 px");
    // Odd sizes round up (no column lost at the right edge).
    expectPlan(2561, 1441, 12.f, 4, 1281, 721, 641, 361, 3.f, "odd extent");
    expectPlan(1, 1, 12.f, 4, 1, 1, 1, 1, 3.f, "one pixel");
    // The blur pass's range (clean_rmlui_post.frag clamps to 0.5 .. 16 texels).
    expectPlan(2560, 1440, 200.f, 4, 1280, 720, 640, 360, 16.f, "huge radius clamps");
    expectPlan(2560, 1440, 0.2f, 2, 1280, 720, 1280, 720, 0.5f, "tiny radius clamps");
    // Nothing to blur: no pass, no textures.
    expectPlan(0, 1440, 12.f, 0, 0, 0, 0, 0, 0.f, "no width");
    expectPlan(2560, 0, 12.f, 0, 0, 0, 0, 0, 0.f, "no height");
    expectPlan(2560, 1440, 0.f, 0, 0, 0, 0, 0, 0.f, "blur none (sigma 0)");
    expectPlan(2560, 1440, -12.f, 0, 0, 0, 0, 0, 0.f, "negative sigma");
    // Never "nan" (MSVC /fp:fast folds x != x): the check is on the bits.
    expectPlan(2560, 1440, bitsFloat(0x7fc00000u), 0, 0, 0, 0, 0, 0.f, "NaN sigma");
    expectPlan(2560, 1440, bitsFloat(0x7f800000u), 0, 0, 0, 0, 0, 0.f, "infinite sigma");
    expect(!ssbackdrop::finite(bitsFloat(0xffc00000u)) && !ssbackdrop::finite(bitsFloat(0xff800000u)) && ssbackdrop::finite(12.f) &&
               ssbackdrop::finite(-0.f),
           "finite() reads the exponent bits");
    // Larger than any target the UI images take (8192): refused.
    expectPlan(16384, 1440, 12.f, 0, 0, 0, 0, 0, 0.f, "beyond 8192");
    // The plan changes only with the target or the radius, so textures are kept frame to frame.
    expect(ssbackdrop::plan(2560, 1440, 12.f) == ssbackdrop::plan(2560, 1440, 12.f), "same inputs, same plan");
    expect(!(ssbackdrop::plan(2560, 1440, 12.f) == ssbackdrop::plan(2560, 1440, 18.f)), "another radius, another plan");

    // ---- which worlds the blur may read: display-referred only ----
    // SDR: the swapchain image (B8G8R8A8 / R8G8B8A8, UNORM or SRGB; the frame generator's SDR layer
    // too). HDR output: the linear-nits R16F image; blitted into the 8-bit blur it clamps to white
    // and every glass surface would show an 8 % white lift. No blur there (rule 10.3).
    for (uint32_t f : { 44u /* B8G8R8A8_UNORM */, 50u /* B8G8R8A8_SRGB */, 37u /* R8G8B8A8_UNORM */, 43u /* R8G8B8A8_SRGB */,
                        64u /* A2B10G10R10_UNORM */ })
        expect(ssbackdrop::displayReferred(f), "an SDR scene format (" + std::to_string(f) + ") is blurred");
    for (uint32_t f : { ssbackdrop::kFormatR16G16B16A16Sfloat, ssbackdrop::kFormatR16G16B16Sfloat, ssbackdrop::kFormatR32G32B32A32Sfloat,
                        ssbackdrop::kFormatR32G32B32Sfloat, ssbackdrop::kFormatB10G11R11Ufloat, ssbackdrop::kFormatE5B9G9R9Ufloat })
        expect(!ssbackdrop::displayReferred(f), "a float (linear-nits, HDR) scene format (" + std::to_string(f) + ") is not blurred");
    expect(ssbackdrop::kFormatR16G16B16A16Sfloat == 97u, "the HDR world's format is VK_FORMAT_R16G16B16A16_SFLOAT (97)");
    expect(!ssbackdrop::displayReferred(0u), "no scene format (UNDEFINED): no blur");

    // ---- HDR output (the owner, 2026-11-29): the linear-nits world blurred through its own path ----
    // The world is blitted at half size into a float image (nits kept), encoded as the SDR swapchain
    // shows a world at paper white (sRGB of min(nits / white, 1): above white clips, as SDR does, and
    // as the interface's coverage hides the headroom), then blurred in the 8-bit targets as in SDR.
    using ssbackdrop::Source;
    expect(ssbackdrop::source(44u, 0.f) == Source::Display, "SDR swapchain world: the display-referred path");
    expect(ssbackdrop::source(44u, 203.f) == Source::Display, "a display-referred world never takes the HDR path");
    expect(ssbackdrop::source(ssbackdrop::kFormatR16G16B16A16Sfloat, 203.f) == Source::Hdr, "HDR world with its paper white: the HDR path");
    expect(ssbackdrop::source(ssbackdrop::kFormatR16G16B16A16Sfloat, 0.f) == Source::None, "a float world without a paper white: no blur");
    expect(ssbackdrop::source(ssbackdrop::kFormatR16G16B16A16Sfloat, std::nanf("")) == Source::None, "NaN paper white: no blur");
    expect(ssbackdrop::source(ssbackdrop::kFormatR16G16B16A16Sfloat, -5.f) == Source::None, "negative paper white: no blur");
    expect(ssbackdrop::source(0u, 203.f) == Source::None, "no scene: no blur");
    expect(approx(ssbackdrop::hdrWhite(203.f), 203.f) && approx(ssbackdrop::hdrWhite(20.f), 80.f) && approx(ssbackdrop::hdrWhite(5000.f), 1000.f),
           "paper white clamped to the display's 80..1000 nits");
    expect(approx(ssbackdrop::encode(0.f, 203.f), 0.f), "black stays black");
    expect(approx(ssbackdrop::encode(203.f, 203.f), 1.f), "paper white is white");
    expect(approx(ssbackdrop::encode(4.f * 203.f, 203.f), 1.f), "a highlight above white clips to white, as SDR shows it");
    expect(std::fabs(ssbackdrop::encode(0.18f * 203.f, 203.f) - 0.4614f) < 2e-3f, "mid grey: the sRGB curve (0.18 -> 0.461)");
    expect(approx(ssbackdrop::encode(std::nanf(""), 203.f), 0.f) && approx(ssbackdrop::encode(-1.f, 203.f), 0.f), "NaN / negative nits: black");
    // The float image is the half-size box filter only (the blur still runs in the plan's 8-bit
    // targets): a few MB, none while SDR.
    {
        const ssbackdrop::Plan p = ssbackdrop::plan(2560, 1440, 12.f);
        expect(ssbackdrop::hdrBytes(p, 4) == 1280ull * 720ull * 4ull, "1440p: a 1280 x 720 R11G11B10 image (3.7 MB)");
        expect(ssbackdrop::hdrBytes(ssbackdrop::plan(3840, 2160, 18.f), 4) == 1920ull * 1080ull * 4ull, "4K: 8.3 MB");
        expect(ssbackdrop::hdrBytes(ssbackdrop::Plan{}, 8) == 0, "no blur: nothing");
    }

    // ---- which composites sample the shared blur ----
    expect(ssbackdrop::isBackdropBlur(rmluiBackdrop()), "RmlUi's backdrop-filter: blur() is the shared backdrop");
    {
        ssbackdrop::Composite c = rmluiBackdrop();
        c.layerBelow = c.source = 0; // the base layer (the world under the UI)
        c.pushedLayer = c.topLayer = c.destination = 1;
        expect(ssbackdrop::isBackdropBlur(c), "a backdrop over the base layer is the shared backdrop");
    }
    {
        ssbackdrop::Composite c = rmluiBackdrop();
        c.lastActionIsPush      = false;
        expect(!ssbackdrop::isBackdropBlur(c), "a composite that does not follow its own PushLayer is not a backdrop");
    }
    {
        // ElementEffects::RenderEffects(Exit): filter: blur() composites the top layer onto the next one.
        ssbackdrop::Composite c = rmluiBackdrop();
        c.source                = 2;
        c.destination           = 1;
        expect(!ssbackdrop::isBackdropBlur(c), "filter: blur (top -> next) keeps its own path");
    }
    {
        ssbackdrop::Composite c = rmluiBackdrop();
        c.source                = 0; // not the layer under the pushed one
        expect(!ssbackdrop::isBackdropBlur(c), "a composite from another layer is not a backdrop");
    }
    {
        ssbackdrop::Composite c = rmluiBackdrop();
        c.pushedLayer           = 3;
        expect(!ssbackdrop::isBackdropBlur(c), "a composite into a layer other than the one just pushed is not a backdrop");
    }
    {
        ssbackdrop::Composite c = rmluiBackdrop();
        c.blurFilters           = 0; // backdrop-filter: opacity() / drop-shadow()
        expect(!ssbackdrop::isBackdropBlur(c), "a backdrop without a blur keeps its own path");
    }
    {
        ssbackdrop::Composite c = rmluiBackdrop();
        c.filterCount           = 2; // blur() plus another filter
        expect(!ssbackdrop::isBackdropBlur(c), "a backdrop with more than the blur keeps its own path");
    }
    {
        ssbackdrop::Composite c = rmluiBackdrop();
        c.filterCount = c.blurFilters = 0;
        expect(!ssbackdrop::isBackdropBlur(c), "a plain layer composite is not a backdrop");
    }

    // ---- how a glass surface samples: its own shape, or through the clip mask ----
    using ssbackdrop::Sample;
    expect(ssbackdrop::sampleThrough(1, true) == Sample::Shape, "its own rounded border alone: drawn as its shape (no mask, no pass)");
    expect(ssbackdrop::sampleThrough(0, false) == Sample::Scissor, "no rounded corners: the scissor rectangle");
    expect(ssbackdrop::sampleThrough(2, true) == Sample::Mask, "inside a rounded clip of an ancestor: through the clip mask");
    expect(ssbackdrop::sampleThrough(1, false) == Sample::Mask, "an intersecting clip: through the clip mask");

    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("shared backdrop tests pass\n");
    return 0;
}
