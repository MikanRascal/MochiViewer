// #703 The login card's last-screen backdrop, prepared once on the CPU (ssnewuiloginbackdrop.cpp): the account's
// screen_last scaled down by area average to kWidth px across, a Gaussian blur in float, then written as 8 bits with an
// ordered dither. Owner, 2026-11-29: the RmlUi blur of the full
// picture was too sharp and banded (posterised); small + float + dither has no bands and the GPU's bilinear upscale
// smooths it further, with no per-frame filter. Pure (std only): scripts/check/test_newui_login.cpp tests it.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ssblur
{
// Owner, 2026-11-29 (the tuned browser demo): the blur is 6 CSS px at 1600 px across (much less than before), in full
// colour (Classic too, owner 2026-12-02). 640 px across keeps a 6 px blur from showing the
// prepared pixels when scaled up (2.4 px at this size; 1 px is ~4 px on a 2560 px screen).
inline constexpr int   kWidth     = 640;                     // px across
inline constexpr float kSigma     = 6.f * float(kWidth) / 1600.f; // the demo's 6 px at 1600 across (2.4 px)

struct Size
{
    int w = 0, h = 0;
};
// The prepared size: kWidth across in the picture's own shape; never larger than the picture.
inline Size target(int w, int h)
{
    if (w <= 0 || h <= 0)
        return {};
    if (w <= kWidth)
        return { w, h };
    return { kWidth, std::max(1, int(std::lround(double(h) * kWidth / w))) };
}

struct Image
{
    int                w = 0, h = 0;
    std::vector<float> px; // rgb, 0..1 (as encoded: the interface's sRGB values)
    Image() = default;
    Image(int width, int height) : w(width), h(height), px(size_t(std::max(0, width)) * size_t(std::max(0, height)) * 3u, 0.f) {}
    float& at(int x, int y, int c) { return px[(size_t(y) * size_t(w) + size_t(x)) * 3u + size_t(c)]; }
    float  at(int x, int y, int c) const { return px[(size_t(y) * size_t(w) + size_t(x)) * 3u + size_t(c)]; }
};

// Area average of an 8-bit picture (`comps` 3 or 4; rows top first) to tw x th.
inline Image downscale(const unsigned char* src, int w, int h, int comps, int tw, int th)
{
    Image out(tw, th);
    if (!src || w <= 0 || h <= 0 || tw <= 0 || th <= 0 || comps < 3)
        return Image();
    for (int y = 0; y < th; ++y)
    {
        const int y0 = int(int64_t(y) * h / th), y1 = std::max(y0 + 1, int(int64_t(y + 1) * h / th));
        for (int x = 0; x < tw; ++x)
        {
            const int x0 = int(int64_t(x) * w / tw), x1 = std::max(x0 + 1, int(int64_t(x + 1) * w / tw));
            double    sum[3] = { 0, 0, 0 };
            for (int sy = y0; sy < y1 && sy < h; ++sy)
                for (int sx = x0; sx < x1 && sx < w; ++sx)
                {
                    const unsigned char* p = src + (size_t(sy) * size_t(w) + size_t(sx)) * size_t(comps);
                    sum[0] += p[0], sum[1] += p[1], sum[2] += p[2];
                }
            const double n = double(std::min(y1, h) - y0) * double(std::min(x1, w) - x0) * 255.0;
            for (int c = 0; c < 3; ++c)
                out.at(x, y, c) = float(sum[c] / n);
        }
    }
    return out;
}

// A separable Gaussian (3 sigma each side), edges clamped.
inline void gaussian(Image& img, float sigma)
{
    if (img.w <= 0 || img.h <= 0 || sigma <= 0.f)
        return;
    const int          r = std::max(1, int(std::ceil(sigma * 3.f)));
    std::vector<float> k(size_t(2 * r + 1));
    float              total = 0.f;
    for (int i = -r; i <= r; ++i)
        total += k[size_t(i + r)] = std::exp(-float(i * i) / (2.f * sigma * sigma));
    for (float& v : k)
        v /= total;
    Image tmp(img.w, img.h);
    for (int y = 0; y < img.h; ++y)
        for (int x = 0; x < img.w; ++x)
            for (int c = 0; c < 3; ++c)
            {
                float s = 0.f;
                for (int i = -r; i <= r; ++i)
                    s += k[size_t(i + r)] * img.at(std::clamp(x + i, 0, img.w - 1), y, c);
                tmp.at(x, y, c) = s;
            }
    for (int y = 0; y < img.h; ++y)
        for (int x = 0; x < img.w; ++x)
            for (int c = 0; c < 3; ++c)
            {
                float s = 0.f;
                for (int i = -r; i <= r; ++i)
                    s += k[size_t(i + r)] * tmp.at(x, std::clamp(y + i, 0, img.h - 1), c);
                img.at(x, y, c) = s;
            }
}

// 8-bit RGBA (opaque) with a 4x4 ordered dither: a level's fraction becomes a pattern, never a band.
inline std::vector<unsigned char> quantize(const Image& img)
{
    static const float bayer[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
    std::vector<unsigned char> out(size_t(std::max(0, img.w)) * size_t(std::max(0, img.h)) * 4u);
    for (int y = 0; y < img.h; ++y)
        for (int x = 0; x < img.w; ++x)
        {
            const float d = (bayer[(y & 3) * 4 + (x & 3)] + 0.5f) / 16.f;
            unsigned char* o = &out[(size_t(y) * size_t(img.w) + size_t(x)) * 4u];
            for (int c = 0; c < 3; ++c)
                o[c] = (unsigned char)std::clamp(int(std::floor(img.at(x, y, c) * 255.f + d)), 0, 255);
            o[3] = 255;
        }
    return out;
}
} // namespace ssblur
