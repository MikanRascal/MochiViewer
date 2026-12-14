/**
 * @file sscamerabarlayout.h
 * @brief Camera mode's quick-shot bar geometry (#1572), pure and host-tested
 *        (scripts/check/test_camera_bar_layout.cpp).
 *
 * [Leave] [Save to disk] [Avatars] (shutter) [Layer] [1920 x 1080 . PNG] [Controls]: fixed, mirrored
 * widths (outer 104 dp, inner 168 dp, the layer / avatars pair 108 dp), the 46 dp shutter with 12 dp
 * each side, 6 dp padding, and the shutter's centre exactly on the window's centre line. Labels that
 * do not fit shrink one type step (13 to 11 dp) before they truncate; the widths never change. A window
 * too narrow for the full bar (842 dp + a 16 dp gutter each side) shows the layer / avatars pair as
 * 52 dp icon buttons (`compact`). Standard headers only.
 */

#ifndef SL_CAMERABARLAYOUT_H
#define SL_CAMERABARLAYOUT_H

namespace sscambar
{
constexpr float kOuter = 104.f, kInner = 168.f, kShutter = 46.f, kShutterGap = 12.f, kPad = 6.f;
constexpr float kPair = 108.f, kPairCompact = 52.f, kGutter = 16.f; // the layer / avatars pair; the window edge's gutter
constexpr float kTitle = 15.f, kBody = 13.f, kCaption = 11.f; // the kit's type sizes (dp)

struct Box
{
    float x = 0.f, w = 0.f;
};
// Window pixels from the window's left edge (`dp`: pixels per UI unit).
struct Bar
{
    float left = 0.f, width = 0.f;
    Box   leave, saveTo, avatars, shutter, layer, size, controls;
    bool  compact = false; // the layer / avatars pair is icon-only (a narrow window)
};

inline Bar layoutBar(float windowW, float dp)
{
    Bar b;
    const float fullW = 2 * kPad + 2 * kOuter + 2 * kInner + 2 * kPair + kShutter + 2 * kShutterGap;
    b.compact         = windowW < (fullW + 2 * kGutter) * dp;
    const float pair  = b.compact ? kPairCompact : kPair;
    b.width           = (2 * kPad + 2 * kOuter + 2 * kInner + 2 * pair + kShutter + 2 * kShutterGap) * dp;
    // From the centre line outwards, so the shutter is centred whatever the rounding of the rest.
    const float c = windowW * 0.5f;
    b.shutter     = { c - kShutter * dp * 0.5f, kShutter * dp };
    b.avatars     = { b.shutter.x - kShutterGap * dp - pair * dp, pair * dp };
    b.saveTo      = { b.avatars.x - kInner * dp, kInner * dp };
    b.leave       = { b.saveTo.x - kOuter * dp, kOuter * dp };
    b.layer       = { b.shutter.x + b.shutter.w + kShutterGap * dp, pair * dp };
    b.size        = { b.layer.x + b.layer.w, kInner * dp };
    b.controls    = { b.size.x + b.size.w, kOuter * dp };
    b.left        = b.leave.x - kPad * dp;
    return b;
}

// Where a popover of `width` dp stands over its button (centred on `centre`, window pixels), inside
// the window with a margin: the left edge in pixels.
inline float popoverLeft(float centre, float width, float windowW, float dp, float margin = 8.f)
{
    const float lo = margin * dp, hi = windowW - (width + margin) * dp;
    const float x  = centre - width * dp * 0.5f;
    return x < lo ? lo : (x > hi ? (hi < lo ? lo : hi) : x);
}

// 0: the label fits at its size; 1: it fits one type step smaller; 2: truncate at the smaller size.
// `textW` is measured at `size` (the bar's labels: title 15 to body 13 dp; elsewhere body to caption).
inline int labelStep(float textW, float boxW, float size = kBody, float smaller = kCaption)
{
    if (textW <= boxW)
        return 0;
    return textW * smaller / size <= boxW ? 1 : 2;
}

// The hint row: for 8 s after it was shown (entering, opening Controls).
inline bool hintVisible(double now, double shownAt)
{
    const double d = now - shownAt;
    return d >= 0.0 && d < 8.0;
}
} // namespace sscambar

#endif // SL_CAMERABARLAYOUT_H
