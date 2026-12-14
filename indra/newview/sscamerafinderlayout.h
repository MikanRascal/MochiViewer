/**
 * @file sscamerafinderlayout.h
 * @brief Camera mode's viewfinder placement (#703), pure and host-tested
 *        (scripts/check/test_camera_tilt_label.cpp).
 *
 * The "Tilt n°" pill beside the tilt knob: right of the knob, as long as nothing is there. When the
 * Photo Studio rail (docked right, z-index above the finder) or another panel is, it moves to the
 * knob's left: level with the knob, else under the "Looking up / down" pitch pill (which sits left of
 * the knob at the frame's centre line), else over it, else just under or over the knob. Every place
 * keeps clear of the arc and its marks, the knob, the pitch pill, the panels and the window's edge.
 * All in dp from the window's top-left. Standard headers only.
 */

#ifndef SL_CAMERAFINDERLAYOUT_H
#define SL_CAMERAFINDERLAYOUT_H

#include <cmath>
#include <cstddef>

namespace sscamfinder
{
constexpr float kKnobGap = 14.f; // the pill's near edge from the knob's centre (knob radius 9)
constexpr float kArcGap  = 6.f;  // from the ring's centre line: the ring (1.6) and its 10-degree marks (4.5)
constexpr float kGap     = 4.f;  // between the pill and another pill or a panel
constexpr float kEdge    = 8.f;  // from the window's edges
constexpr float kSlide   = 40.f; // how far left of its place a pill may move to clear the arc

struct Rect
{
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    bool  empty() const { return w <= 0.f || h <= 0.f; }
};

// The tilt ring: its centre, radius, and how far it runs either side of level (radians).
struct Arc
{
    float cx = 0.f, cy = 0.f, r = 0.f, lim = 0.f;
};

// Do `a` and `b` come closer than `gap`? (An empty rect overlaps nothing.)
inline bool overlaps(const Rect& a, const Rect& b, float gap)
{
    if (a.empty() || b.empty())
        return false;
    return a.x < b.x + b.w + gap && b.x < a.x + a.w + gap && a.y < b.y + b.h + gap && b.y < a.y + a.h + gap;
}

inline bool inside(const Rect& p, float windowW, float windowH, float margin = kEdge)
{
    return p.x >= margin && p.y >= margin && p.x + p.w <= windowW - margin && p.y + p.h <= windowH - margin;
}

inline float distance(float px, float py, const Rect& p)
{
    const float dx = std::fmax(std::fmax(p.x - px, 0.f), px - (p.x + p.w));
    const float dy = std::fmax(std::fmax(p.y - py, 0.f), py - (p.y + p.h));
    return std::sqrt(dx * dx + dy * dy);
}

// Clear of the ring (sampled every half degree) and of the knob at (kx, ky).
inline bool clearOfArc(const Rect& p, const Arc& a, float kx, float ky)
{
    if (distance(kx, ky, p) < kKnobGap - 0.01f)
        return false;
    const int steps = 160;
    for (int i = 0; i <= steps; ++i)
    {
        const float t = -a.lim + 2.f * a.lim * (float)i / (float)steps;
        if (distance(a.cx + a.r * std::cos(t), a.cy - a.r * std::sin(t), p) < kArcGap)
            return false;
    }
    return true;
}

// Where the `w` x `h` tilt pill goes for the knob at (kx, ky). `pitch`: the pitch pill (empty when it
// is not shown); `others`: panels and bars to keep clear of (the rail, the value strip).
inline Rect placeTiltLabel(const Arc& arc, float kx, float ky, float w, float h, const Rect& pitch, const Rect* others,
                           size_t count, float windowW, float windowH)
{
    auto clear = [&](const Rect& p)
    {
        if (!inside(p, windowW, windowH) || overlaps(p, pitch, kGap) || !clearOfArc(p, arc, kx, ky))
            return false;
        for (size_t i = 0; i < count; ++i)
            if (overlaps(p, others[i], kGap))
                return false;
        return true;
    };
    const Rect right = { kx + kKnobGap, ky - h * 0.5f, w, h };
    if (clear(right))
        return right;
    // The knob's left: at these heights, in order, moved left (up to kSlide) where the arc bends under it.
    float      ys[5];
    size_t     n = 0;
    ys[n++] = ky - h * 0.5f;
    if (!pitch.empty())
    {
        ys[n++] = pitch.y + pitch.h + kGap;
        ys[n++] = pitch.y - kGap - h;
    }
    ys[n++] = ky + 9.f + kGap;
    ys[n++] = ky - 9.f - kGap - h;
    for (size_t i = 0; i < n; ++i)
        for (float slide = 0.f; slide <= kSlide; slide += 1.f)
        {
            const Rect left = { kx - kKnobGap - w - slide, ys[i], w, h };
            if (clear(left))
                return left;
        }
    return right; // nowhere clear: where it always was
}
} // namespace sscamfinder

#endif // SL_CAMERAFINDERLAYOUT_H
