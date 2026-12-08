// #703 The shared blurred backdrop (decision 11, rules 10.2 / 10.3): every glass surface of the new
// interface and camera mode (backdrop-filter: $blur, 12 dp) samples ONE blur of the world per frame,
// made at reduced resolution before the UI pass, inside its own shape. Std only: the pure decisions
// of SSRmlUiVK (ssrmluivk.cpp), tested by scripts/check/test_newui_backdrop.cpp.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace ssbackdrop
{
// A finite float, from its exponent bits: MSVC /fp:fast folds x != x and isfinite away.
inline bool finite(float x) noexcept
{
    uint32_t bits = 0;
    std::memcpy(&bits, &x, sizeof(bits));
    return (bits & 0x7f800000u) != 0x7f800000u;
}

// The blur pass's own range, in its texels (clean_rmlui_post.frag clamps the same way).
constexpr float kMinSigma = 0.5f, kMaxSigma = 16.f;
// From this radius (px at full size) the blur runs at a quarter of the size, below at half.
// The kit's 12 dp is 12 px at UI scale 1.0, 18 at 1.5, 24 at 2.0: a quarter-size blur of 3..6 texels.
constexpr float    kQuarterFromPx = 8.f;
constexpr uint32_t kMaxExtent     = 8192; // the UI images' own limit (SSRmlUiVK::State::image)

// What the frame's one blur runs at. factor 0: nothing to blur (no pass, no textures).
//   factor 2: the world is box-filtered once into width x height (= half) and blurred there.
//   factor 4: box-filtered into half (halfWidth x halfHeight), then into width x height (a quarter).
struct Plan
{
    uint32_t factor = 0, halfWidth = 0, halfHeight = 0, width = 0, height = 0;
    float    sigma = 0; // the Gaussian's sigma in the blurred texture's texels
    bool     run() const noexcept { return factor != 0; }
    bool     operator==(const Plan& o) const noexcept
    {
        return factor == o.factor && halfWidth == o.halfWidth && halfHeight == o.halfHeight && width == o.width && height == o.height &&
               sigma == o.sigma;
    }
};

// The plan for a target of width x height pixels and the blur the kit asks for: sigmaPx is
// RmlUi's blur(12dp) resolved at the current UI scale (pixels at full size).
inline Plan plan(uint32_t width, uint32_t height, float sigmaPx) noexcept
{
    Plan p;
    if (!width || !height || width > kMaxExtent || height > kMaxExtent || !finite(sigmaPx) || sigmaPx <= 0.f)
        return p;
    p.factor     = sigmaPx >= kQuarterFromPx ? 4u : 2u;
    p.halfWidth  = (width + 1u) / 2u;
    p.halfHeight = (height + 1u) / 2u;
    p.width      = p.factor == 4u ? (p.halfWidth + 1u) / 2u : p.halfWidth;
    p.height     = p.factor == 4u ? (p.halfHeight + 1u) / 2u : p.halfHeight;
    const float s = sigmaPx / float(p.factor);
    p.sigma       = s < kMinSigma ? kMinSigma : s > kMaxSigma ? kMaxSigma : s;
    return p;
}

// The world the blur reads directly must be display-referred: on SDR output the swapchain image
// (8-bit B8G8R8A8 / R8G8B8A8, UNORM or SRGB; vk_swapchain.cpp). With HDR output the provider hands
// the linear-nits R16F image (llvulkancontext.cpp, sceneFormat): blitted straight into the 8-bit blur
// those nits clamp to white (1.0 is one nit). That world takes the HDR path (source(), below).
// VkFormat values (ssrmluivk.cpp static_asserts them).
constexpr uint32_t kFormatR16G16B16Sfloat = 90, kFormatR16G16B16A16Sfloat = 97, kFormatR32G32B32Sfloat = 106,
                   kFormatR32G32B32A32Sfloat = 109, kFormatB10G11R11Ufloat = 122, kFormatE5B9G9R9Ufloat = 123;
inline bool displayReferred(uint32_t vkFormat) noexcept
{
    switch (vkFormat)
    {
    case 0: // VK_FORMAT_UNDEFINED: no scene
    case kFormatR16G16B16Sfloat:
    case kFormatR16G16B16A16Sfloat:
    case kFormatR32G32B32Sfloat:
    case kFormatR32G32B32A32Sfloat:
    case kFormatB10G11R11Ufloat:
    case kFormatE5B9G9R9Ufloat:
        return false;
    default:
        return true;
    }
}

// Which path the frame's blur reads the world through (the owner's call of 2026-11-29: the glass
// blurs under HDR output too):
//   Display  a display-referred world: blitted into the 8-bit targets as it is (SDR);
//   Hdr      a linear-nits world with its paper white (sceneWhiteNits): blitted at half size into a
//            float image (the nits kept), then encoded as the SDR swapchain shows a world at paper white
//            (encode(): above white clips, as in SDR and as the interface's coverage hides the HDR
//            headroom, clean_display_common.glsl) into the 8-bit targets, and blurred there as in SDR;
//   None     anything else: no blur, the surfaces stay their 92 / 94 % (rule 10.3).
enum class Source : uint8_t
{
    None,
    Display,
    Hdr
};
inline Source source(uint32_t vkFormat, float sceneWhiteNits) noexcept
{
    if (vkFormat == 0)
        return Source::None;
    if (displayReferred(vkFormat))
        return Source::Display;
    return finite(sceneWhiteNits) && sceneWhiteNits > 0.f ? Source::Hdr : Source::None;
}
// Paper white as the display output clamps it (vk_display_limits.h: 80 .. 1000 nits).
inline float hdrWhite(float nits) noexcept
{
    return !finite(nits) ? 203.f : nits < 80.f ? 80.f : nits > 1000.f ? 1000.f : nits;
}
// One channel of the HDR world as the blur sees it: sRGB-encoded min(nits / white, 1). Mirrors the
// encode pass, clean_rmlui_post.frag mode 5. NaN and negative are black.
inline float encode(float nits, float whiteNits) noexcept
{
    if (!finite(nits) || !(nits > 0.f))
        return 0.f;
    float x = nits / hdrWhite(whiteNits);
    x       = x > 1.f ? 1.f : x;
    return x <= 0.0031308f ? 12.92f * x : 1.055f * std::pow(x, 1.f / 2.4f) - 0.055f;
}
// The float image the HDR path adds: the plan's half size (the 2x2 box of the world), bytesPerTexel
// each (4 for R11G11B10, 8 for RGBA16F). Nothing without a blur.
inline uint64_t hdrBytes(const Plan& p, uint32_t bytesPerTexel) noexcept
{
    return p.run() ? uint64_t(p.halfWidth) * p.halfHeight * bytesPerTexel : 0;
}

// A CompositeLayers call as the capture sees it. RmlUi's backdrop-filter (ElementEffects, Enter
// stage) is: PushLayer() -> T, CompositeLayers(the layer under T -> T, Blend, { blur }), the
// element's clip, CompositeLayers(T -> that layer, Blend, {}), PopLayer(). Only the first
// composite carries the filter.
struct Composite
{
    bool     lastActionIsPush = false; // the action just before this one is a PushLayer
    uint32_t pushedLayer      = 0;     // ...which pushed this layer
    uint32_t topLayer         = 0;     // the current top layer
    uint32_t layerBelow       = 0;     // the layer under the top one
    uint32_t source = 0, destination = 0;
    uint32_t filterCount = 0, blurFilters = 0;
};

// The backdrop's blur: replaced by the shared blur, the temporary layer never exists.
// filter: blur() (Exit stage: top -> next) and every other composite keep their own path.
inline bool isBackdropBlur(const Composite& c) noexcept
{
    return c.lastActionIsPush && c.pushedLayer == c.topLayer && c.destination == c.topLayer && c.source == c.layerBelow &&
           c.source != c.destination && c.filterCount == 1 && c.blurFilters == 1;
}

// How a glass surface samples the shared blur, from the clip RmlUi set for it (force_clip_self):
//   Shape    its own rounded border box alone (the clip mask is one Set): that geometry is drawn
//            sampling the blur at its screen position, a draw in the UI batch (no mask, no pass);
//   Scissor  no rounded corners (no mask): one composite inside the scissor rectangle;
//   Mask     an ancestor's rounded clip intersects it: one composite through the clip mask.
enum class Sample : uint8_t
{
    Shape,
    Scissor,
    Mask
};
inline Sample sampleThrough(uint32_t maskOperations, bool firstIsSet) noexcept
{
    if (maskOperations == 0)
        return Sample::Scissor;
    return maskOperations == 1 && firstIsSet ? Sample::Shape : Sample::Mask;
}
} // namespace ssbackdrop
