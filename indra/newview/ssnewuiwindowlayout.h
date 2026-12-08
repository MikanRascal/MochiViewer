// #703 The new interface's floating windows: their geometry, std only (no viewer, no RmlUi), so the
// window framework (ssnewuiwindow.cpp) and its tests (scripts/check/test_newui_window_layout.cpp)
// use the same code.
//
// Units: UI units (dp), the window's top-left origin, y down (RmlUi's), so a rect follows the UI
// scale and the display scale. Rules:
//  - clamp: a window is never larger than the screen; a floating one may go mostly off any edge as long
//    as its grab strip stays on it (clampGrab, llgrab: its header's height and 48 dp of its width; the
//    maintainer's review, round 5); clampToScreen keeps all of it on screen (docked panels, a panel out
//    beside its pin);
//  - snap: while moved, an edge within kSnapDp of a screen edge or of another window's edge (the
//    facing edge, or the same edge to line them up) lands on it; while resized, the moving
//    right / bottom edge snaps the same way;
//  - persistence: one string for every window, "key x y w h open minimised [spot [flags [order shown]]];..."
//    (a key has no spaces or ';'; spot only while docked, ssnewuiwindowdock.h; flags collapsed / stretched;
//    order and shown: its place among the tabs at its spot and whether it is the one showing, task 17c),
//    read back tolerantly (a bad entry is skipped, never fatal; a spot this build does not know floats; a
//    field this build does not know reads as none). An older build reads the fields it knows and stops.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "../llui/llgrabstrip.h"

namespace sswin
{
constexpr float kSnapDp = 10.f;

struct Rect
{
    float x = 0, y = 0, w = 0, h = 0;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    bool  operator==(const Rect& o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
    bool  operator!=(const Rect& o) const { return !(*this == o); }
};

// The screen area windows may use (UI units): the whole window, less the menu bar on top.
struct Screen
{
    float left = 0, top = 0, right = 0, bottom = 0;
    float width() const { return right - left; }
    float height() const { return bottom - top; }
};

// Reachable resizing even if an overlapping row is the DOM hover target.
inline bool resizeCorner(const Rect& r, float x, float y)
{
    return x >= r.right()-20.f && x <= r.right() && y >= r.bottom()-20.f && y <= r.bottom();
}

// Subtract opaque window coverage from a classic embedded view. Fixed stack capacity;
// on overflow, suppress the overlay rather than drawing through a foreground window.
inline bool excludeOverlay(std::array<Rect,64>& pieces, size_t& count, const Rect& cover)
{
    std::array<Rect,64> next{};
    size_t used = 0;
    const auto add = [&](Rect r) { if (r.w <= 0 || r.h <= 0) return true;
        if (used == next.size()) return false;
        next[used++] = r; return true; };
    for (size_t i = 0; i < count; ++i)
    {
        const Rect a = pieces[i];
        const float l = std::max(a.x, cover.x), t = std::max(a.y, cover.y);
        const float r = std::min(a.right(), cover.right()), b = std::min(a.bottom(), cover.bottom());
        if (l >= r || t >= b) { if (!add(a)) { count=0; return false; } continue; }
        if (!add({a.x,a.y,a.w,t-a.y}) || !add({a.x,b,a.w,a.bottom()-b})
            || !add({a.x,t,l-a.x,b-t}) || !add({r,t,a.right()-r,b-t})) { count=0; return false; }
    }
    pieces = next; count = used; return true;
}

// Smaller than the screen, at least the minimum (the screen wins when it is smaller still), and
// all of it on the screen.
inline Rect clampToScreen(Rect r, float minW, float minH, const Screen& s)
{
    r.w = std::max(r.w, minW);
    r.h = std::max(r.h, minH);
    r.w = std::min(r.w, std::max(1.f, s.width()));
    r.h = std::min(r.h, std::max(1.f, s.height()));
    r.x = std::clamp(r.x, s.left, s.right - r.w);
    r.y = std::clamp(r.y, s.top, s.bottom - r.h);
    r.x = std::round(r.x);
    r.y = std::round(r.y);
    r.w = std::round(r.w);
    r.h = std::round(r.h);
    return r;
}

// A floating window: its size as clampToScreen keeps it, its place anywhere that leaves its grab strip on
// the screen (llgrabstrip.h): its header's full height (`headH`), never above the top, and kGrabDp of the
// header's width (beside its buttons off the left). Folded or not, the same strip: a folded panel may sit
// with its header at the bottom edge however tall it unfolds.
inline Rect clampGrab(Rect r, float minW, float minH, float headH, const Screen& s)
{
    r.w = std::max(r.w, minW);
    r.h = std::max(r.h, minH);
    r.w = std::min(r.w, std::max(1.f, s.width()));
    r.h = std::min(r.h, std::max(1.f, s.height()));
    llgrab::keepHeader(r.x, r.y, r.w, r.h, std::max(1.f, headH), llgrab::kGrabDp + llgrab::kHeadButtonsDp, s.left, s.top, s.right,
                       s.bottom);
    r.x = std::round(r.x);
    r.y = std::round(r.y);
    r.w = std::round(r.w);
    r.h = std::round(r.h);
    return r;
}

namespace detail
{
// The best (nearest within kSnapDp) shift that puts `edge` on one of `targets`; 0 when none.
inline float bestShift(float edge, const std::vector<float>& targets, float& best)
{
    float shift = 0.f;
    for (float t : targets)
    {
        const float d = t - edge;
        if (std::fabs(d) <= kSnapDp && std::fabs(d) < best)
        {
            best  = std::fabs(d);
            shift = d;
        }
    }
    return shift;
}
// Another window is near enough on the other axis for its edges to count (overlapping, or
// within the snap distance).
inline bool spans(float a0, float a1, float b0, float b1) { return a0 <= b1 + kSnapDp && b0 <= a1 + kSnapDp; }
} // namespace detail

// A window being moved to `r`: its edges snap to the screen's and the other windows' edges.
inline Rect snapMove(Rect r, const std::vector<Rect>& others, const Screen& s)
{
    std::vector<float> xs = { s.left, s.right }, ys = { s.top, s.bottom };
    std::vector<float> xsR = xs, ysB = ys; // targets for the right / bottom edges
    for (const Rect& o : others)
    {
        if (detail::spans(r.y, r.bottom(), o.y, o.bottom()))
        {
            xs.push_back(o.right()); // left edge against its right edge
            xs.push_back(o.x);       // left edges lined up
            xsR.push_back(o.x);      // right edge against its left edge
            xsR.push_back(o.right());
        }
        if (detail::spans(r.x, r.right(), o.x, o.right()))
        {
            ys.push_back(o.bottom());
            ys.push_back(o.y);
            ysB.push_back(o.y);
            ysB.push_back(o.bottom());
        }
    }
    float bestX = kSnapDp + 1.f, bestY = kSnapDp + 1.f;
    float dx  = detail::bestShift(r.x, xs, bestX);
    float dxR = detail::bestShift(r.right(), xsR, bestX);
    if (dxR != 0.f)
        dx = dxR;
    float dy  = detail::bestShift(r.y, ys, bestY);
    float dyB = detail::bestShift(r.bottom(), ysB, bestY);
    if (dyB != 0.f)
        dy = dyB;
    r.x += dx;
    r.y += dy;
    return r;
}

// A window being resized (its right / bottom edge moving) to `r`: that edge snaps.
inline Rect snapResize(Rect r, const std::vector<Rect>& others, const Screen& s)
{
    std::vector<float> xs = { s.right }, ys = { s.bottom };
    for (const Rect& o : others)
    {
        if (detail::spans(r.y, r.bottom(), o.y, o.bottom()))
        {
            xs.push_back(o.x);
            xs.push_back(o.right());
        }
        if (detail::spans(r.x, r.right(), o.x, o.right()))
        {
            ys.push_back(o.y);
            ys.push_back(o.bottom());
        }
    }
    float bx = kSnapDp + 1.f, by = kSnapDp + 1.f;
    r.w += detail::bestShift(r.right(), xs, bx);
    r.h += detail::bestShift(r.bottom(), ys, by);
    return r;
}

// Where a new window goes when it has no saved place: its default, moved down-right by one title
// height per window already open there (cascade), within the screen.
inline Rect cascade(Rect r, const std::vector<Rect>& open, float step, const Screen& s)
{
    for (int i = 0; i < 16; ++i)
    {
        const bool taken = std::any_of(open.begin(), open.end(),
                                       [&](const Rect& o) { return std::fabs(o.x - r.x) < 2.f && std::fabs(o.y - r.y) < 2.f; });
        if (!taken || r.right() + step > s.right || r.bottom() + step > s.bottom)
            break;
        r.x += step;
        r.y += step;
    }
    return r;
}

// One window's saved state. Docked (task 17a), `rect` is still where it floats again, at its own
// size, and `spot` is where it is docked (sswin::Spot, ssnewuiwindowdock.h; 0 floating).
struct Saved
{
    std::string key;
    Rect        rect;
    bool        open = false, minimised = false;
    int         spot = 0;
    int         flags = 0; // docked (task 17b): kSavedCollapsed, kSavedStretched
    int         order = 0; // docked (task 17c): its place among the tabs at its spot (1 ..), 0 none
    bool        front = false; // ... and the one showing there
};

constexpr int kSpots = 8; // sswin::Spot's values, None included
// A docked panel's state after its spot (task 17b), a 9th field written only while it is docked and
// not 0. An earlier build's 9th field (1: pulled out from its edge) reads as collapsed to its edge tab;
// any other value as neither.
constexpr int kSavedCollapsed = 1, kSavedStretched = 2, kSavedFlags = kSavedCollapsed | kSavedStretched;
// The tab order at a spot (task 17c), a 10th field, and the shown tab, an 11th (1 shown); both written
// only while docked and with an order (the flags field then written even when 0). An order outside
// 1 .. kTabOrderMax reads as none; a shown field other than 1 as not shown.
constexpr int kTabOrderMax = 999999;

inline bool validKey(const std::string& key)
{
    return !key.empty() && key.size() <= 64 && key.find_first_of(" ;\t\n") == std::string::npos;
}

inline std::string encode(const std::vector<Saved>& all)
{
    std::string out;
    char        buf[160];
    for (const Saved& s : all)
    {
        if (!validKey(s.key))
            continue;
        std::snprintf(buf, sizeof(buf), " %d %d %d %d %d %d", int(std::lround(s.rect.x)), int(std::lround(s.rect.y)),
                      int(std::lround(s.rect.w)), int(std::lround(s.rect.h)), s.open ? 1 : 0, s.minimised ? 1 : 0);
        out += s.key;
        out += buf;
        // docked: its spot; floating as before (an older build reads the entry unchanged)
        if (s.spot > 0 && s.spot < kSpots)
        {
            out += " " + std::to_string(s.spot);
            const bool ordered = s.order > 0 && s.order <= kTabOrderMax;
            const int  flags   = s.flags > 0 && s.flags <= kSavedFlags ? s.flags : 0;
            if (flags || ordered)
                out += " " + std::to_string(flags);
            if (ordered)
                out += " " + std::to_string(s.order) + (s.front ? " 1" : " 0");
        }
        out += ';';
    }
    return out;
}

inline std::vector<Saved> decode(const std::string& text)
{
    std::vector<Saved> out;
    size_t             from = 0;
    while (from < text.size() && out.size() < 256)
    {
        size_t end = text.find(';', from);
        if (end == std::string::npos)
            end = text.size();
        const std::string entry = text.substr(from, end - from);
        from                    = end + 1;
        char key[65]            = {};
        int  x, y, w, h, open, mini, spot = 0, flags = 0, order = 0, front = 0;
        const int fields = std::sscanf(entry.c_str(), " %64s %d %d %d %d %d %d %d %d %d %d", key, &x, &y, &w, &h, &open, &mini, &spot,
                                       &flags, &order, &front);
        if (fields < 7)
            continue;
        if (w <= 0 || h <= 0 || w > 100000 || h > 100000 || std::abs(x) > 100000 || std::abs(y) > 100000)
            continue;
        Saved s;
        s.key       = key;
        s.rect      = { float(x), float(y), float(w), float(h) };
        s.open      = open != 0;
        s.minimised = mini != 0;
        // a spot this build does not know (garbage, a later build's) floats, its place kept
        s.spot = fields >= 8 && spot > 0 && spot < kSpots ? spot : 0;
        // collapsed / stretched: only with a spot, only the bits this build knows
        s.flags = s.spot && fields >= 9 && flags > 0 && flags <= kSavedFlags ? flags : 0;
        // its tab order and whether it shows (task 17c): only with a spot
        s.order = s.spot && fields >= 10 && order > 0 && order <= kTabOrderMax ? order : 0;
        s.front = s.order && fields >= 11 && front == 1;
        if (!validKey(s.key))
            continue;
        // a later entry for the same key wins
        auto same = std::find_if(out.begin(), out.end(), [&](const Saved& o) { return o.key == s.key; });
        if (same != out.end())
            *same = s;
        else
            out.push_back(s);
    }
    return out;
}

// Replaces (or adds) one window's entry.
inline void upsert(std::vector<Saved>& all, const Saved& s)
{
    auto it = std::find_if(all.begin(), all.end(), [&](const Saved& o) { return o.key == s.key; });
    if (it != all.end())
        *it = s;
    else
        all.push_back(s);
}

// Z order: front last. Raising moves `id` to the end; unknown ids are added there.
inline void raise(std::vector<int>& order, int id)
{
    order.erase(std::remove(order.begin(), order.end(), id), order.end());
    order.push_back(id);
}

// The bottom pin bar's fold (decision 2, rules 1.8, 2.5, 2.6; board 5b), grown from the tool grid's
// pull-up (ssnewuitools.cpp). Folded, the bar is its edge tab. A rest of 150 ms on the tab brings it
// out over the world (peeking, beside its tab); it folds 300 ms after the pointer has left the bar
// and the tab. A click on the tab keeps it open (UINewToolGridLocked): then it never folds by itself,
// and its grip, shown while the pointer is on it, folds it at once (fold()). It never folds while a
// pin on it is held (Speak) or a menu from it is open, and nothing opens on pointing while a mouse
// button is held or in mouselook. Auto-hide bars off (UINewAutoHideBars): always out, no tab, no
// grip; the kept flag is left as it was, so turning auto-hide on again restores it.

// What the pointer and the bar are doing this frame.
struct PullUpIn
{
    bool overTab    = false; // on the folded tab (its 4 dp of grace included)
    bool overBar    = false; // on the bar while out (or on what rides on it: the Stand up pill)
    bool kept       = false; // kept open (a click on the tab, Keep this bar open)
    bool held       = false; // a pin on it held (Speak)
    bool menu       = false; // a menu opened from it is open
    bool buttonDown = false; // a mouse button held
    bool mouselook  = false;
};

// What shows; `peek`: out on pointing, 12 dp further in beside its tab (the tab stays under it).
struct PullUpView
{
    bool bar = false, tab = false, grip = false, peek = false;
};

struct PullUp
{
    static constexpr double kSlack = 1e-6; // a frame time of exactly 150 / 300 ms counts
    double   restSec   = 0.15;
    double   graceSec  = 0.3;
    double   restSince = -1.0; // the pointer arrived on the tab (or -1)
    double   leftAt    = -1.0; // the pointer left the peeking bar (or -1: on it)
    bool     open      = false;
    bool     autoHide  = true;
    PullUpIn last;

    // True when `open` changed.
    bool update(const PullUpIn& in, double now)
    {
        last              = in;
        const bool before = open;
        if (!autoHide || in.kept || in.held || in.menu)
        {
            open      = true;
            restSince = -1.0;
            leftAt    = -1.0;
        }
        else if (open)
        {
            restSince = -1.0;
            if (in.overTab || in.overBar)
                leftAt = -1.0;
            else if (leftAt < 0.0)
                leftAt = now;
            else if (now - leftAt >= graceSec - kSlack)
            {
                open   = false;
                leftAt = -1.0;
            }
        }
        else
        {
            leftAt = -1.0;
            if (in.overTab && !in.buttonDown && !in.mouselook)
            {
                if (restSince < 0.0)
                    restSince = now;
                if (now - restSince >= restSec - kSlack)
                {
                    open      = true;
                    restSince = -1.0;
                }
            }
            else
                restSince = -1.0;
        }
        return open != before;
    }
    // The grip (or Keep this bar open unticked): folded at once, whatever the pointer does.
    void fold()
    {
        open      = false;
        restSince = -1.0;
        leftAt    = -1.0;
    }
    // Still counting (the rest or the grace): the caller keeps refreshing until it has run.
    bool pending() const { return open ? leftAt >= 0.0 : restSince >= 0.0; }
    // `shown`: in world, with pins to show (else nothing).
    PullUpView view(bool shown) const
    {
        PullUpView v;
        v.bar  = shown && open;
        v.peek = v.bar && autoHide && !last.kept;
        v.tab  = shown && autoHide && (!open || v.peek);
        v.grip = v.bar && !v.peek && autoHide && last.overBar && !last.buttonDown && !last.mouselook;
        return v;
    }
};
} // namespace sswin
