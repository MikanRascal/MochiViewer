// #703 How far a window may go off the screen (the maintainer's review, round 5): mostly off any edge, as
// long as a grab strip stays on it, so it can always be dragged back. Std only: the classic floaters
// (LLFloaterView::adjustToFitScreen) and the new interface's panels (ssnewuiwindowlayout.h clampGrab) keep
// the same rule, and the newui-windows check tests it.
//
// The strip: the window's full header height, never above the area's top (the top bar's band), and at
// least kGrabDp of its header's width. Off the right edge that is the start of the header (its title);
// off the left edge it is the end, so the header's buttons there come with it and kGrabDp of plain header
// beside them stays to grab.
#pragma once

#include <algorithm>

namespace llgrab
{
constexpr float kGrabDp = 48.f; // the header's width kept on the screen to grab
// The new interface's header end: its 10 dp inset, close, a 4 dp gap, more and the gap before it (the kit's
// .whead, ssnewuikitstyle.cpp).
constexpr float kHeadButtonsDp = 10.f + 22.f + 4.f + 22.f + 4.f;

// One axis. A window from `pos` to `pos + len` in an area from `a0` to `a1` (both in one direction):
// `keepStart` of its start stays inside when it goes past `a1`, `keepEnd` of its end when it goes past `a0`.
// When both cannot hold (an area shorter than the strips), its start at `a0` wins.
inline float keepAxis(float pos, float len, float a0, float a1, float keepStart, float keepEnd)
{
    const float kS = std::max(0.f, std::min({ keepStart, len, a1 - a0 }));
    const float kE = std::max(0.f, std::min(keepEnd, len));
    pos            = std::min(pos, a1 - kS);
    pos            = std::max(pos, a0 - (len - kE));
    return pos;
}

// A window whose header runs along its top, in an area with y down (`top` < `bottom`): its new left and top.
// `headH` the header's height, `keepRight` the header's end kept when it hangs off the left (kGrabDp and the
// buttons there).
inline void keepHeader(float& x, float& y, float w, float h, float headH, float keepRight, float left, float top, float right,
                       float bottom)
{
    x = keepAxis(x, w, left, right, kGrabDp, keepRight);
    // down: the header's height above the bottom; up: never past the top, the whole window below it
    y = keepAxis(y, h, top, bottom, headH, h);
}
} // namespace llgrab
