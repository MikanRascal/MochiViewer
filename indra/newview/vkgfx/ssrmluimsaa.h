// #703 The RmlUi layer's anti-aliasing (ssrmluivk.cpp). RmlUi tessellates rounded boxes, borders,
// circles and paths into plain triangles and leaves edge anti-aliasing to the backend (its GL3
// reference renders its layers multisampled and resolves them). The pure decisions live here, std
// only, tested by scripts/check/test_rmlui_msaa.cpp:
//   samples()  how many samples the layer's targets get, from the device, the target size, the pixel
//              density and the memory it would cost (no setting);
//   flatQuads() whether a mesh is only axis-aligned rectangles (text, images, square boxes), which
//              rasterise exactly the same with or without multisampling: a display list of those alone
//              draws single-sampled and pays nothing.
#pragma once

#include <cstdint>
#include <cstring>

namespace ssrmluimsaa
{
// Multisampled targets the budget is planned for: the base layer, the clip mask, one pushed layer.
constexpr uint32_t kTargets = 3;
// Their memory is capped at 1/32 of the device-local heap, within [32 MB, 256 MB].
constexpr uint64_t kMinCap = 32ull << 20, kMaxCap = 256ull << 20;
// Up to this many framebuffer pixels per UI unit (UI scale x display scale) a UI edge is one pixel
// wide and 4 samples are wanted; above it the edges are already finer and 2 are enough.
constexpr float kFourUpTo = 1.25f;

inline uint64_t cap(uint64_t heapBytes) noexcept
{
    const uint64_t c = heapBytes / 32u;
    return c < kMinCap ? kMinCap : c > kMaxCap ? kMaxCap : c;
}
// The multisampled targets' bytes at `samples` (RGBA8).
inline uint64_t bytes(uint32_t width, uint32_t height, uint32_t samples) noexcept
{
    return uint64_t(width) * height * 4u * samples * kTargets;
}
// A finite float, from its exponent bits (MSVC /fp:fast folds x != x away).
inline bool finite(float x) noexcept
{
    uint32_t bits = 0;
    std::memcpy(&bits, &x, sizeof(bits));
    return (bits & 0x7f800000u) != 0x7f800000u;
}

// The sample count of the layer's targets. supported: the device's VkSampleCountFlags for an RGBA8
// colour attachment (bit n = 2^n samples). pixelRatio: framebuffer pixels per UI unit (0 / invalid: 1).
// override (the lab's --msaa): that count when supported, 1 otherwise; 0 = automatic.
inline uint32_t samples(uint32_t width, uint32_t height, float pixelRatio, uint32_t supported, uint64_t heapBytes,
                        uint32_t override = 0) noexcept
{
    if (!width || !height)
        return 1;
    if (override)
        return (override == 2 || override == 4 || override == 8) && (supported & override) ? override : 1;
    const float    ratio = finite(pixelRatio) && pixelRatio > 0.f ? pixelRatio : 1.f;
    const uint32_t want  = ratio <= kFourUpTo ? 4u : 2u;
    const uint64_t limit = cap(heapBytes);
    for (uint32_t s = want; s >= 2u; s /= 2u)
        if ((supported & s) && bytes(width, height, s) <= limit)
            return s;
    // 2 wanted but not supported (Vulkan only guarantees 1 and 4): 4 when it fits.
    if (want == 2u && !(supported & 2u) && (supported & 4u) && bytes(width, height, 4u) <= limit)
        return 4;
    return 1;
}

// A mesh that is only axis-aligned rectangles, each two consecutive triangles (6 indices) over four
// distinct vertices with two x and two y values: RmlUi's GenerateQuad (glyphs, images, lines) and the
// scale-9 image meshes. Its edges are all horizontal or vertical, so multisampling changes nothing
// a viewer sees. vertices: vertex i's x, y (floats) at vertices + i * stride. Anything else (a lone triangle, a
// slanted or curved edge): false.
inline bool flatQuads(const unsigned char* vertices, uint32_t stride, uint32_t vertexCount, const int* indices,
                      uint32_t indexCount) noexcept
{
    if (!vertices || stride < 8u || !indices || !indexCount || indexCount % 6u)
        return false;
    auto px = [&](int v)
    {
        float x = 0;
        std::memcpy(&x, vertices + size_t(v) * stride, sizeof(x));
        return x;
    };
    auto py = [&](int v)
    {
        float y = 0;
        std::memcpy(&y, vertices + size_t(v) * stride + 4u, sizeof(y));
        return y;
    };
    for (uint32_t i = 0; i < indexCount; i += 6u)
    {
        int distinct[6];
        uint32_t n = 0;
        for (uint32_t j = 0; j < 6u; ++j)
        {
            const int v = indices[i + j];
            if (v < 0 || uint32_t(v) >= vertexCount)
                return false;
            bool seen = false;
            for (uint32_t k = 0; k < n; ++k)
                seen |= distinct[k] == v;
            if (!seen)
                distinct[n++] = v;
        }
        if (n != 4u)
            return false;
        float xs[2], ys[2];
        uint32_t nx = 0, ny = 0;
        for (uint32_t k = 0; k < 4u; ++k)
        {
            const float x = px(distinct[k]), y = py(distinct[k]);
            if (!finite(x) || !finite(y))
                return false;
            if (!(nx > 0 && xs[0] == x) && !(nx > 1 && xs[1] == x))
            {
                if (nx == 2u)
                    return false;
                xs[nx++] = x;
            }
            if (!(ny > 0 && ys[0] == y) && !(ny > 1 && ys[1] == y))
            {
                if (ny == 2u)
                    return false;
                ys[ny++] = y;
            }
        }
        if (nx != 2u || ny != 2u)
            return false;
        // Four distinct corners (each x / y combination once), as corner bits: 1 = the second x, 2 = the second y.
        auto corner = [&](int v) -> uint32_t
        {
            return (px(v) == xs[1] ? 1u : 0u) | (py(v) == ys[1] ? 2u : 0u);
        };
        uint32_t seenCorners = 0;
        for (uint32_t k = 0; k < 4u; ++k)
            seenCorners |= 1u << corner(distinct[k]);
        if (seenCorners != 0xFu)
            return false;
        // The two triangles are the rectangle's halves: each has three distinct vertices and the two they
        // share are opposite corners (the diagonal is inside; every outer edge is a side).
        const int* t0 = indices + i;
        const int* t1 = indices + i + 3u;
        if (t0[0] == t0[1] || t0[1] == t0[2] || t0[0] == t0[2] || t1[0] == t1[1] || t1[1] == t1[2] || t1[0] == t1[2])
            return false;
        int      shared[3];
        uint32_t ns = 0;
        for (uint32_t a = 0; a < 3u; ++a)
            for (uint32_t b = 0; b < 3u; ++b)
                if (t0[a] == t1[b])
                    shared[ns++] = t0[a];
        if (ns != 2u || (corner(shared[0]) ^ corner(shared[1])) != 3u)
            return false;
    }
    return true;
}
} // namespace ssrmluimsaa
