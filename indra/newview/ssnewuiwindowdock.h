// #703 Docking a native panel (task 17a; decision 3, board 6, rules 2.3, 2.4, 8.7): std only, so the
// window framework (ssnewuiwindow.cpp) and its tests (scripts/check/test_newui_dock.cpp) use the same
// geometry. Units: dp from the window's top left, y down (as ssnewuiwindowlayout.h).
//
// A panel is docked by dragging it by its header against an edge or into a corner: past 3 dp the
// press is a drag (pastDrag); the pointer within 8 dp of the left, right or bottom edge (or past it,
// the mouse captured) is that edge, and within 96 dp of an edge's end its corner; at the top only the
// corners count (the top edge is the top bar's: the pointer over the top bar or 8 dp under it, near a
// side). Zones stay narrow (decision 3's cost: a drop near an edge must not dock a panel meant to float
// there): a header press is 10 dp inside the panel's edge at the least, so a panel floating flush with
// an edge is moved, not docked, until the pointer reaches the screen edge; and a zone lights only after
// the pointer has rested in it (DockDwell, round 5), so a window tossed at an edge goes off the screen.
//
// Seven spots (decision 3): the left, right and bottom edges, centred along them, and the four
// corners, the top ones under the top bar. A docked panel sits at its own size (its floating size),
// at most half the window across its edge (rule 2.4: the width on a side or in a corner, the height at
// the bottom) and never taller or wider than the room under the top bar. It never covers the bars: a
// bar out for good, a folded bar's tab (with its 4 dp of grace), the Stand up pill and the top bar at
// the bottom edge are given as Clear rects with the edge they belong to, and a panel that overlaps one
// moves off that edge (right of a left bar, above a bottom one), shortened where the room ends. At its
// own size it lies over the world (rule 2.4: only a stretched panel, task 17b, takes room from the
// world view).
//
// Room to dock: the panel at the spot is at least its minimum size and clear of the bars, and does not
// overlap a panel docked at another spot. A spot that holds panels is room for their size: two panels at
// one spot share it as tabs (rule 8.7, task 17c, below).
//
// While dragging: the spot lights up (the snap preview, the docked rect, square and borderless where
// it lies on a screen edge: flush), with a hint 8 dp above the panel's left edge naming the spot ("Let
// go to dock in the bottom-right corner"); without room the hint says so and nothing lights. The
// "where it lives" menu's Dock rows dock at the edges' spots (spotOf).
#pragma once

#include "ssnewuiwindowlayout.h"
#include "ssnewuiwindowwhere.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace sswin
{
enum class Spot : int
{
    None        = 0,
    Left        = 1, // (1-3: an earlier build's docked edges, read from saved state as these)
    Right       = 2,
    Bottom      = 3,
    TopLeft     = 4,
    TopRight    = 5,
    BottomLeft  = 6,
    BottomRight = 7
};
static_assert(int(Spot::BottomRight) + 1 == kSpots, "kSpots (ssnewuiwindowlayout.h) counts the spots");

constexpr float kDockZoneDp   = 8.f;  // the pointer this near the left, right or bottom edge (or past it): that edge
constexpr float kDockCornerDp = 96.f; // ... and this near the edge's end: its corner
constexpr float kDockDragDp   = 3.f;  // a header press moves past this: a drag (the viewer's drag threshold)
constexpr float kHintGapDp    = 8.f;  // the hint above the panel (board 6)
constexpr float kHintEdgeDp   = 4.f;  // the hint kept this far inside the window

// The edge a rect to keep clear of belongs to: a panel overlapping it moves off that edge.
enum class Side
{
    Left,
    Right,
    Bottom
};
struct Clear
{
    Rect r;
    Side side = Side::Bottom;
};

// A panel docked at `spot`, where it is.
struct Docked
{
    Spot spot = Spot::None;
    Rect r;
};

// The sides of a docked rect that lie on the screen edge: no border there and square corners.
struct Flush
{
    bool left = false, right = false, bottom = false;
};

namespace dock
{
// A finite length, else `fallback`: tested on the bits, since the Windows build's /fp:fast may fold
// `v == v` away (no "nan" anywhere).
inline bool finite(float v)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof bits);
    return (bits & 0x7f800000u) != 0x7f800000u;
}
inline float sane(float v, float fallback = 0.f) { return finite(v) && v > -1e6f && v < 1e6f ? v : fallback; }
inline bool  saneRect(const Rect& r) { return finite(r.x) && finite(r.y) && finite(r.w) && finite(r.h) && r.w > 0.f && r.h > 0.f && r.w < 1e6f && r.h < 1e6f; }
inline bool  overlaps(const Rect& a, const Rect& b) { return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom(); }
} // namespace dock

inline Spot validSpot(int v) { return v > 0 && v < kSpots ? Spot(v) : Spot::None; }

inline bool corner(Spot s) { return s == Spot::TopLeft || s == Spot::TopRight || s == Spot::BottomLeft || s == Spot::BottomRight; }
// The spots on the right edge (the card column keeps clear of their panels).
inline bool rightEdge(Spot s) { return s == Spot::Right || s == Spot::TopRight || s == Spot::BottomRight; }

// A header press moved (dx, dy) dp: past kDockDragDp it is a drag.
inline bool pastDrag(float dx, float dy)
{
    if (!dock::finite(dx) || !dock::finite(dy))
        return false;
    return dx * dx + dy * dy > kDockDragDp * kDockDragDp;
}

// Docking needs intent (round 5, the maintainer's review: "a lot of times I want to toss a window aside"):
// the zone under the pointer lights, and a release there docks, only once the pointer has rested in that
// zone kDockDwellSec (the pin bar's leave grace, decision 2). Arriving in a zone, leaving it or crossing into
// another starts the rest again, so a fast drag through or into an edge goes off the screen by its grab
// strip (llgrabstrip.h) and docks nothing. The framework calls update() as the pointer moves and each frame
// while pending(), so the spot lights under a pointer held still.
constexpr double kDockDwellSec = 0.3;

struct DockDwell
{
    Spot   zone  = Spot::None;
    double since = -1.0;

    // The zone under the pointer `now` (seconds): the spot lit (None until rested in it).
    Spot update(Spot z, double now)
    {
        std::uint64_t bits = 0;
        std::memcpy(&bits, &now, sizeof bits);
        if ((bits & 0x7ff0000000000000ull) == 0x7ff0000000000000ull) // not a time (the fast-math build's isfinite lies)
        {
            reset();
            return Spot::None;
        }
        if (z != zone)
        {
            zone  = z;
            since = now;
        }
        return zone != Spot::None && now - since >= kDockDwellSec - 1e-6 ? zone : Spot::None;
    }
    // In a zone, its rest still running: the caller asks again until it lights.
    bool pending(double now) const { return zone != Spot::None && now - since < kDockDwellSec - 1e-6; }
    void reset()
    {
        zone  = Spot::None;
        since = -1.0;
    }
};

// The spot under the pointer of a dragged panel. `area`: where panels go (the window under the top
// bar; its top 0 while the top bar is at the bottom edge).
inline Spot dropZone(const Screen& area, float x, float y)
{
    if (!dock::finite(x) || !dock::finite(y))
        return Spot::None;
    const bool left = x <= area.left + kDockZoneDp, right = x >= area.right - kDockZoneDp, bottom = y >= area.bottom - kDockZoneDp,
               top        = y <= area.top + kDockZoneDp;
    const bool nearLeft = x <= area.left + kDockCornerDp, nearRight = x >= area.right - kDockCornerDp,
               nearTop = y <= area.top + kDockCornerDp, nearBottom = y >= area.bottom - kDockCornerDp;
    if (left || right)
    {
        if (nearBottom || bottom)
            return left ? Spot::BottomLeft : Spot::BottomRight;
        if (nearTop || top)
            return left ? Spot::TopLeft : Spot::TopRight;
        return left ? Spot::Left : Spot::Right;
    }
    if (bottom)
        return nearLeft ? Spot::BottomLeft : nearRight ? Spot::BottomRight : Spot::Bottom;
    if (top)
        return nearLeft ? Spot::TopLeft : nearRight ? Spot::TopRight : Spot::None;
    return Spot::None;
}

// The rect of a panel `w` x `h` (its own size) docked at `spot`, clear of the bars (see the top).
// `stretched` (task 17b): the full height of its side edge (a corner too), or the full width at the
// bottom, at most a third of the window across its edge (decision 13: until the world view can shrink
// at the sides and the bottom, #918, a stretched panel lies over the world, capped at a third).
inline Rect dockedRect(const Screen& area, Spot spot, float w, float h, const std::vector<Clear>& clear, bool stretched = false)
{
    if (spot == Spot::None)
        return {};
    const float aw = std::max(1.f, dock::sane(area.width(), 1.f)), ah = std::max(1.f, dock::sane(area.height(), 1.f));
    const float left = dock::sane(area.left), top = dock::sane(area.top), right = left + aw, bottom = top + ah;
    w = std::max(1.f, dock::sane(w, 1.f));
    h = std::max(1.f, dock::sane(h, 1.f));
    // rule 2.4: at most half the window across its edge; never more than the room
    if (spot == Spot::Bottom)
    {
        w = stretched ? aw : std::min(w, aw);
        h = std::min(h, std::max(1.f, std::floor(ah / (stretched ? 3.f : 2.f))));
    }
    else
    {
        w = std::min(w, std::max(1.f, std::floor(aw / (stretched ? 3.f : 2.f))));
        h = stretched ? ah : std::min(h, ah);
    }
    w = std::round(w);
    h = std::round(h);
    Rect p{ 0.f, 0.f, w, h };
    switch (spot)
    {
    case Spot::Left: p.x = left; p.y = top + std::round((ah - h) / 2.f); break;
    case Spot::Right: p.x = right - w; p.y = top + std::round((ah - h) / 2.f); break;
    case Spot::Bottom: p.x = left + std::round((aw - w) / 2.f); p.y = bottom - h; break;
    case Spot::TopLeft: p.x = left; p.y = top; break;
    case Spot::TopRight: p.x = right - w; p.y = top; break;
    case Spot::BottomLeft: p.x = left; p.y = bottom - h; break;
    case Spot::BottomRight: p.x = right - w; p.y = bottom - h; break;
    case Spot::None: break;
    }
    // off the bars: each one it overlaps moves it off that bar's edge; then kept in the room, shortened
    // (narrowed) where a bar still overlaps it
    for (int pass = 0; pass < 2; ++pass)
        for (const Clear& c : clear)
        {
            if (!dock::saneRect(c.r) || !dock::overlaps(p, c.r))
                continue;
            switch (c.side)
            {
            case Side::Left: p.x = std::round(c.r.right()); break;
            case Side::Right: p.x = std::round(c.r.x - p.w); break;
            case Side::Bottom: p.y = std::round(c.r.y - p.h); break;
            }
            p.x = std::clamp(p.x, left, std::max(left, right - p.w));
            p.y = std::clamp(p.y, top, std::max(top, bottom - p.h));
            if (dock::overlaps(p, c.r))
            {
                if (c.side == Side::Bottom)
                    p.h = std::max(1.f, std::round(c.r.y - p.y));
                else if (c.side == Side::Left)
                {
                    const float r = p.right();
                    p.x           = std::round(c.r.right());
                    p.w           = std::max(1.f, r - p.x);
                }
                else
                    p.w = std::max(1.f, std::round(c.r.x - p.x));
            }
        }
    return p;
}

// Whether a panel `w` x `h` (minimum `minW` x `minH`) has room at `spot`: see the top. `at`: where it
// would sit (the preview).
inline bool roomToDock(const Screen& area, Spot spot, float w, float h, float minW, float minH, const std::vector<Docked>& others,
                       const std::vector<Clear>& clear, Rect* at, bool stretched = false)
{
    if (spot == Spot::None)
        return false;
    const Rect r = dockedRect(area, spot, w, h, clear, stretched);
    if (at)
        *at = r;
    if (!dock::finite(w) || !dock::finite(h) || r.w + 0.5f < dock::sane(minW) || r.h + 0.5f < dock::sane(minH))
        return false;
    for (const Clear& c : clear)
        if (dock::saneRect(c.r) && dock::overlaps(r, c.r))
            return false;
    for (const Docked& o : others)
        if (o.spot != Spot::None && o.spot != spot && dock::saneRect(o.r) && dock::overlaps(r, o.r))
            return false;
    return true;
}

inline Flush flush(const Screen& area, const Rect& r)
{
    Flush f;
    f.left   = r.x <= area.left + 0.5f;
    f.right  = r.right() >= area.right - 0.5f;
    f.bottom = r.bottom() >= area.bottom - 0.5f;
    return f;
}

// The spot in the hint's words.
inline const char* spotWords(Spot s)
{
    switch (s)
    {
    case Spot::Left: return "on the left";
    case Spot::Right: return "on the right";
    case Spot::Bottom: return "at the bottom";
    case Spot::TopLeft: return "in the top-left corner";
    case Spot::TopRight: return "in the top-right corner";
    case Spot::BottomLeft: return "in the bottom-left corner";
    case Spot::BottomRight: return "in the bottom-right corner";
    case Spot::None: break;
    }
    return "";
}

inline std::string hintText(Spot s, bool room)
{
    if (s == Spot::None)
        return std::string();
    return std::string(room ? "Let go to dock " : "No room to dock ") + spotWords(s);
}

// The hint `w` x `h` for the dragged panel `panel`: 8 dp above its left edge (board 6), below it when
// there is no room above, else inside its top; kept 4 dp inside the window.
inline Rect hintRect(const Screen& area, const Rect& panel, float w, float h)
{
    w = std::max(1.f, dock::sane(w, 200.f));
    h = std::max(1.f, dock::sane(h, 24.f));
    const float px = dock::sane(panel.x, area.left), py = dock::sane(panel.y, area.top), ph = std::max(0.f, dock::sane(panel.h));
    Rect        r{ px, py - kHintGapDp - h, w, h };
    if (r.y < area.top)
        r.y = py + ph + kHintGapDp;
    if (r.bottom() > area.bottom)
        r.y = py + kHintGapDp;
    r.x = std::clamp(r.x, area.left + kHintEdgeDp, std::max(area.left + kHintEdgeDp, area.right - kHintEdgeDp - w));
    r.x = std::round(r.x);
    r.y = std::round(r.y);
    return r;
}

// ======== task 17b: resize from the free edges, stretch, collapse to the edge tab ========
//
// Decision 3: a docked panel "resizes from its free edges and its free corner (the grip). Dragging a free
// edge to the screen edge, a side panel's top or bottom edge for instance, stretches it to the full
// height of that edge, and it keeps the full height when the window is resized; dragging it back gives
// it a size again." The free edges are the ones that do not lie on the screen edges of its spot (a
// stretched panel keeps them: dragged back they give it a size). A press within kEdgeBandDp inside a free
// edge resizes (the top one, which is the header's, within kTopBandDp: the rest of the header moves the
// panel, round 5); within kCornerDp of the grip's corner both. The grip shows only at a free bottom corner
// (board 6), none while stretched (board 10): a top corner is the header's (its title, more and close),
// so there only the bands resize. A spot centred along its edge (left, right, bottom) grows both ways,
// so the dragged edge stays under the pointer. Rule 2.4: at most half the window across its edge;
// stretched, at most a third (decision 13), and a side stretch is refused when it would leave less than
// 320 dp of world.
//
// Collapse (decision 3, rule 2.3): a panel docked in a side edge or a corner folds to the edge tab, the
// folded pin bar's shape: 12 x 88 dp flush with the screen edge, centred on the panel's former centre,
// taking the pointer 4 dp beyond it on its free sides; one click on it restores the panel. It folds by
// the grip on its inner edge (a pill 3 x 24 dp at its middle, shown while the pointer is on the panel):
// a click on the grip collapses, a drag from it resizes. A panel docked at the bottom does not collapse.
constexpr float kEdgeBandDp   = 6.f;   // a free edge takes the pointer this far inside the panel
constexpr float kTopBandDp    = 3.f;   // ... the top one (the header's) only this far: below it the header moves the panel (round 5)
constexpr float kCornerDp     = 20.f;  // ... and two of them meeting, this square (the floating grip's)
constexpr float kWorldMinDp   = 320.f; // a side stretch leaves at least this much world (rule 2.4)
constexpr float kTabLongDp    = 88.f;  // the edge tab along its edge
constexpr float kTabDeepDp    = 12.f;  // ... and out from it
constexpr float kTabGraceDp   = 4.f;   // the pointer's beyond its free sides
constexpr float kFoldHitInDp  = 9.f;   // the collapse grip's pointer area: from the inner edge in (its 1 dp border, 3 dp inset, 3 dp pill and 2 dp)
constexpr float kFoldHitHalfDp = 20.f; // ... and along it each way from the middle (40 dp, as a pin bar's grip)

constexpr unsigned kEdgeLeft = 1u, kEdgeRight = 2u, kEdgeTop = 4u, kEdgeBottom = 8u;

inline bool leftSide(Spot s) { return s == Spot::Left || s == Spot::TopLeft || s == Spot::BottomLeft; }
inline bool canCollapse(Spot s) { return s != Spot::None && s != Spot::Bottom; }

inline unsigned freeEdges(Spot s)
{
    switch (s)
    {
    case Spot::Left: return kEdgeRight | kEdgeTop | kEdgeBottom;
    case Spot::Right: return kEdgeLeft | kEdgeTop | kEdgeBottom;
    case Spot::Bottom: return kEdgeTop | kEdgeLeft | kEdgeRight;
    case Spot::TopLeft: return kEdgeRight | kEdgeBottom;
    case Spot::TopRight: return kEdgeLeft | kEdgeBottom;
    case Spot::BottomLeft: return kEdgeRight | kEdgeTop;
    case Spot::BottomRight: return kEdgeLeft | kEdgeTop;
    case Spot::None: break;
    }
    return 0u;
}

// The edge toward the world, where the collapse grip shows (none at the bottom).
inline unsigned innerEdge(Spot s) { return canCollapse(s) ? (leftSide(s) ? kEdgeRight : kEdgeLeft) : 0u; }

// The corner the resize grip shows at (two edge bits): the free bottom corner (board 6's People: bottom
// right); a spot whose free corners are all at its top (the bottom ones, the bottom edge) shows none, as
// none shows while stretched (board 10).
inline unsigned gripCorner(Spot s, bool stretched)
{
    if (stretched)
        return 0u;
    switch (s)
    {
    case Spot::TopLeft:
    case Spot::Left: return kEdgeRight | kEdgeBottom;
    case Spot::TopRight:
    case Spot::Right: return kEdgeLeft | kEdgeBottom;
    default: break;
    }
    return 0u;
}

// The free edges of `r` (of `free`) the pointer (x, y) is on, `grip` the grip's corner (gripCorner): see
// above.
inline unsigned edgeAt(const Rect& r, unsigned free, unsigned grip, float x, float y)
{
    if (!dock::finite(x) || !dock::finite(y) || !dock::saneRect(r) || x < r.x || x > r.right() || y < r.y || y > r.bottom())
        return 0u;
    const float l = x - r.x, rt = r.right() - x, t = y - r.y, b = r.bottom() - y;
    // the grip's corner square first
    grip &= free;
    const bool cl = (grip & kEdgeLeft) && l <= kCornerDp, cr = (grip & kEdgeRight) && rt <= kCornerDp,
               ct = (grip & kEdgeTop) && t <= kCornerDp, cb = (grip & kEdgeBottom) && b <= kCornerDp;
    if ((cl || cr) && (ct || cb))
        return (cl ? kEdgeLeft : kEdgeRight) | (ct ? kEdgeTop : kEdgeBottom);
    unsigned e = 0u;
    if ((free & kEdgeLeft) && l <= kEdgeBandDp)
        e |= kEdgeLeft;
    else if ((free & kEdgeRight) && rt <= kEdgeBandDp)
        e |= kEdgeRight;
    if ((free & kEdgeTop) && t <= kTopBandDp)
        e |= kEdgeTop;
    else if ((free & kEdgeBottom) && b <= kEdgeBandDp)
        e |= kEdgeBottom;
    return e;
}

// The pointer (x, y) on the collapse grip of the panel `r` docked at `s`: its inner edge's middle.
inline bool onFoldGrip(const Rect& r, Spot s, float x, float y)
{
    const unsigned in = innerEdge(s);
    if (!in || !dock::finite(x) || !dock::finite(y) || !dock::saneRect(r))
        return false;
    const float cy = r.y + r.h / 2.f;
    if (y < cy - kFoldHitHalfDp || y > cy + kFoldHitHalfDp)
        return false;
    return in == kEdgeRight ? x >= r.right() - kFoldHitInDp && x <= r.right() : x >= r.x && x <= r.x + kFoldHitInDp;
}

// A docked panel's own size and whether it is stretched.
struct DockSize
{
    float w = 0.f, h = 0.f;
    bool  stretched = false;
};

// Resizing the panel docked at `spot`, shown at `shown` at the press, its own size `own` then: the free
// edges `edges` dragged (dx, dy) dp (y down), at least `minW` x `minH`. `otherW`: how far the stretched
// panels on the other side edge reach in (the 320 dp of world). Its new own size and stretch; while
// stretched the dimension along the edge keeps its own size (dragged back it is a size again).
inline DockSize dockResize(const Screen& area, Spot spot, const Rect& shown, DockSize own, unsigned edges, float dx, float dy, float minW,
                           float minH, float otherW)
{
    own.w = std::max(1.f, dock::sane(own.w, 1.f));
    own.h = std::max(1.f, dock::sane(own.h, 1.f));
    if (spot == Spot::None || !dock::finite(dx) || !dock::finite(dy) || !dock::saneRect(shown) || dock::sane(dx, 1e7f) > 1e5f ||
        dock::sane(dy, 1e7f) > 1e5f || dx < -1e5f || dy < -1e5f)
        return own;
    const float aw = std::max(1.f, dock::sane(area.width(), 1.f)), ah = std::max(1.f, dock::sane(area.height(), 1.f));
    const float left = dock::sane(area.left), top = dock::sane(area.top), right = left + aw, bottom = top + ah;
    minW            = std::max(1.f, dock::sane(minW, 1.f));
    minH            = std::max(1.f, dock::sane(minH, 1.f));
    const bool bottomSpot = spot == Spot::Bottom, centredV = spot == Spot::Left || spot == Spot::Right;
    DockSize   out        = own;
    float      w = own.w, h = own.h;
    if (edges & (kEdgeLeft | kEdgeRight))
        w = shown.w + ((edges & kEdgeRight) ? dx : -dx) * (bottomSpot ? 2.f : 1.f);
    if (edges & (kEdgeTop | kEdgeBottom))
        h = shown.h + ((edges & kEdgeBottom) ? dy : -dy) * (centredV ? 2.f : 1.f);
    // the stretch: the edge along the screen edge dragged to it (8 dp of slack either way)
    if (!bottomSpot && (edges & (kEdgeTop | kEdgeBottom)))
        out.stretched = (edges & kEdgeTop) ? shown.y + dy <= top + kDockZoneDp || (own.stretched && dy <= kDockZoneDp)
                                           : shown.bottom() + dy >= bottom - kDockZoneDp || (own.stretched && dy >= -kDockZoneDp);
    else if (bottomSpot && (edges & (kEdgeLeft | kEdgeRight)))
        out.stretched = (edges & kEdgeLeft) ? shown.x + dx <= left + kDockZoneDp || (own.stretched && dx <= kDockZoneDp)
                                            : shown.right() + dx >= right - kDockZoneDp || (own.stretched && dx >= -kDockZoneDp);
    // the dimensions dragged within their bounds; the other keeps its own size (shown within them)
    const bool across = (edges & (kEdgeLeft | kEdgeRight)) != 0, along = (edges & (kEdgeTop | kEdgeBottom)) != 0;
    if (bottomSpot)
    {
        const float maxH = std::floor(ah / (out.stretched ? 3.f : 2.f));
        out.h            = along ? std::round(std::clamp(h, minH, std::max(minH, maxH))) : own.h;
        out.w            = across && !out.stretched ? std::round(std::clamp(w, minW, std::max(minW, aw))) : own.w;
        return out;
    }
    if (out.stretched)
    {
        // rule 2.4: a stretch is refused when it would leave under 320 dp of world, or when a third of the
        // window is under its minimum; once stretched, its width stays within both
        const float third = std::floor(aw / 3.f), maxW = std::min(third, aw - kWorldMinDp - std::max(0.f, dock::sane(otherW)));
        if (third < minW || (!own.stretched && aw - std::clamp(w, minW, third) - std::max(0.f, dock::sane(otherW)) < kWorldMinDp))
            out.stretched = false;
        else
        {
            out.w = across ? std::round(std::clamp(w, minW, std::max(minW, maxW))) : own.w;
            out.h = own.h;
            return out;
        }
    }
    out.w = across ? std::round(std::clamp(w, minW, std::max(minW, std::floor(aw / 2.f)))) : own.w;
    out.h = along ? std::round(std::clamp(h, minH, std::max(minH, ah))) : own.h;
    return out;
}

// The edge tab of a panel collapsed from `was` at `spot` (a side spot or a corner; none at the bottom):
// see above. Kept on the window and moved along its edge off the rects to keep clear of (a folded side
// bar's tab, a bar strip), the nearer way.
inline Rect edgeTab(const Screen& area, Spot spot, const Rect& was, const std::vector<Clear>& clear)
{
    if (!canCollapse(spot))
        return {};
    const float aw = std::max(1.f, dock::sane(area.width(), 1.f)), ah = std::max(1.f, dock::sane(area.height(), 1.f));
    const float left = dock::sane(area.left), top = dock::sane(area.top), right = left + aw, bottom = top + ah;
    const float lo = top, hi = std::max(top, bottom - kTabLongDp);
    const float cy = dock::sane(was.y, top) + dock::sane(was.h, 0.f) / 2.f;
    Rect        t{ leftSide(spot) ? left : right - kTabDeepDp, std::round(std::clamp(cy - kTabLongDp / 2.f, lo, hi)), kTabDeepDp, kTabLongDp };
    for (int pass = 0; pass < 2; ++pass)
        for (const Clear& c : clear)
        {
            const Rect hit{ t.x - kTabGraceDp, t.y - kTabGraceDp, t.w + 2.f * kTabGraceDp, t.h + 2.f * kTabGraceDp };
            if (!dock::saneRect(c.r) || !dock::overlaps(hit, c.r))
                continue;
            const float above = std::round(c.r.y - kTabGraceDp - kTabLongDp), below = std::round(c.r.bottom() + kTabGraceDp);
            const bool  upOk = above >= lo, downOk = below <= hi;
            if (upOk && (!downOk || t.y - above <= below - t.y))
                t.y = above;
            else if (downOk)
                t.y = below;
        }
    return t;
}

// The edge tab's pointer area: kTabGraceDp beyond it on its free sides (the document's rect).
inline Rect edgeTabHit(const Rect& tab, Spot spot)
{
    if (!canCollapse(spot))
        return {};
    return { leftSide(spot) ? tab.x : tab.x - kTabGraceDp, tab.y - kTabGraceDp, tab.w + kTabGraceDp, tab.h + 2.f * kTabGraceDp };
}

// ======== task 17c: two panels at one spot as tabs; saved placement ========
//
// Decision 3: "Two panels docked at one spot become tabs (rule 8.7), as People and Settings do on board 6";
// rule 8.7: "One panel showing per spot. Panels docked at the same spot, an edge or a corner, share it as
// tabs." The tabs sit in the shared header (board 6's People | Settings), in the order the panels joined the
// spot; the one showing is full strength, and the header's more and close act on it. A panel dropped on a
// spot that holds panels joins them as the shown tab, at the spot's size (grown to its own minimum), and the
// spot's stretch, collapse and size are the group's. Closing or dragging out the shown tab shows the next
// (the one before when it was the last). The order and the shown tab are saved with each panel (its 10th and
// 11th fields, ssnewuiwindowlayout.h), so the tabs come back as they were at the next login.

// A docked (or floating: spot None) panel for the tab rules: `order` its place among the tabs at its spot
// (0 none: an older saved state), `front` marked as the one showing.
struct TabMember
{
    int  id    = 0;
    Spot spot  = Spot::None;
    int  order = 0;
    bool front = false;
};

// The panels docked at `spot`, ids in tab order (their order, then their id: the opening order).
inline std::vector<int> tabsAt(const std::vector<TabMember>& all, Spot spot)
{
    std::vector<TabMember> at;
    if (spot != Spot::None)
        for (const TabMember& m : all)
            if (m.spot == spot)
                at.push_back(m);
    std::stable_sort(at.begin(), at.end(), [](const TabMember& a, const TabMember& b)
                     { return std::max(0, a.order) != std::max(0, b.order) ? std::max(0, a.order) < std::max(0, b.order) : a.id < b.id; });
    std::vector<int> out;
    for (const TabMember& m : at)
        out.push_back(m.id);
    return out;
}

// The panel showing at `spot`: the first in tab order marked as showing, else the first tab; 0 nobody.
inline int frontAt(const std::vector<TabMember>& all, Spot spot)
{
    const std::vector<int> tabs = tabsAt(all, spot);
    for (int id : tabs)
        for (const TabMember& m : all)
            if (m.id == id && m.front)
                return id;
    return tabs.empty() ? 0 : tabs.front();
}

// The tab that shows after `gone` (showing) leaves the tabs `tabs` (in order): the next, else the one
// before; 0 when none is left. `gone` not among them: the first.
inline int nextFront(const std::vector<int>& tabs, int gone)
{
    const auto it = std::find(tabs.begin(), tabs.end(), gone);
    if (it == tabs.end())
        return tabs.empty() ? 0 : tabs.front();
    if (it + 1 != tabs.end())
        return *(it + 1);
    return it == tabs.begin() ? 0 : *(it - 1);
}

// The order a panel joining a spot takes: after every order there (the open panels' and the saved ones').
inline int joinOrder(const std::vector<int>& orders)
{
    int most = 0;
    for (int o : orders)
        if (o > 0 && o <= kTabOrderMax)
            most = std::max(most, o);
    return std::min(most + 1, kTabOrderMax);
}

// The size of a spot's tabs once a panel with the minimum `minW` x `minH` joins: the spot's, grown to it.
inline DockSize joinSize(DockSize spot, float minW, float minH)
{
    minW = std::max(1.f, dock::sane(minW, 1.f));
    minH = std::max(1.f, dock::sane(minH, 1.f));
    spot.w = std::round(std::max(dock::sane(spot.w, minW), minW));
    spot.h = std::round(std::max(dock::sane(spot.h, minH), minH));
    return spot;
}

// The tabs' labels at a spot: each panel's title (`titles`), and where two have the same title (two instances
// of one kind) the instance's number from its key ("inventory.2": "Inventory 2"); the first instance has none.
inline std::vector<std::string> tabLabels(const std::vector<std::string>& titles, const std::vector<std::string>& keys)
{
    std::vector<std::string> out = titles;
    for (size_t i = 0; i < titles.size() && i < keys.size(); ++i)
    {
        const bool twin = std::count(titles.begin(), titles.end(), titles[i]) > 1;
        const size_t dot = keys[i].rfind('.');
        if (twin && dot != std::string::npos && dot + 1 < keys[i].size() &&
            keys[i].find_first_not_of("0123456789", dot + 1) == std::string::npos)
            out[i] += " " + keys[i].substr(dot + 1);
    }
    return out;
}

// The hint while a panel is dragged onto a spot that holds panels (`names`, their titles in tab order).
inline std::string tabHintText(bool room, const std::vector<std::string>& names)
{
    std::string out = room ? "Let go to add as a tab" : "No room to add as a tab";
    for (size_t i = 0; i < names.size(); ++i)
        out += (i == 0 ? " beside " : i + 1 == names.size() ? " and " : ", ") + names[i];
    return out;
}

// The "where it lives" menu (ssnewuiwindowwhere.h): its Dock rows dock at the edges' spots; a panel's
// spot ticks its row (a corner none).
inline Spot spotOf(sswhere::Choice c)
{
    switch (c)
    {
    case sswhere::Choice::DockLeft: return Spot::Left;
    case sswhere::Choice::DockRight: return Spot::Right;
    case sswhere::Choice::DockBottom: return Spot::Bottom;
    default: break;
    }
    return Spot::None;
}

inline sswhere::Placement placementOf(Spot s)
{
    switch (s)
    {
    case Spot::None: return sswhere::Placement::Floating;
    case Spot::Left: return sswhere::Placement::DockLeft;
    case Spot::Right: return sswhere::Placement::DockRight;
    case Spot::Bottom: return sswhere::Placement::DockBottom;
    default: break;
    }
    return sswhere::Placement::DockCorner;
}
} // namespace sswin
