// #703 Drag and drop of pins and whole pin bars (decision 2, rules 1.8, 7.13, 8.8; board 5): the pure
// rules. ssnewuitools.cpp runs them (the press, the pointer, the drop), ssnewui.cpp feeds it the top
// bar. Standard C++ only: scripts/check/test_newui_pinbar.cpp tests it (the newui-pinbar check).
//
// A left press on a pin, on a pin bar's own space (Full width and Fit to content have one; No
// background is only its pills) or on its grip arms a drag; the drag starts only past kDragDp, so a
// click stays a click (the pin runs, the grip folds, the space does nothing). A pin that the press
// holds (Speak) never becomes a drag: holding Speak and moving the pointer off the bar keeps Speak on
// (rule 2.5's test). Speak moves with its bar, by its right-click menu, or as the pins around it are
// dragged. A top bar pin drags the same way; the top bar itself never does (rule 8.8).
//
// While a pin is dragged, every bar that can take it is lit (level 1) and the one under the pointer
// most (level 2): its own bar too (a reorder), the top bar while it holds fewer than 8, a folded bar
// as its tab (nothing opens while a button is held, rule 2.5). An empty edge shows the outline of the
// bar it would get (ghostRect), and a gap opens where the pin will land (dropSlot, gapView). A whole
// bar lights the other pin bar edges: an occupied one merges (its pins appended, that bar's switches
// kept), an empty one shows the bar's outline. Let go on a lit target and it lands (dropOn); let go
// anywhere else, or Esc, the mouse capture lost, mouselook: nothing moves.
#pragma once

#include "ssnewuipinbar.h"

#include <cmath>

namespace sspin
{
// A drag starts only past this distance from the press, in dp: the viewer's drag threshold
// (DRAG_N_DROP_DISTANCE_THRESHOLD, llui.h: 3 UI units), the one the classic toolbar's button drag
// (lltoolbar.cpp) and camera mode's right-drag (sscameramode.cpp kSlop) use.
constexpr float kDragDp = 3.f;

// Past the threshold: strictly more than kDragDp away; an unmeasured pointer never is.
inline bool pastThreshold(float dxDp, float dyDp)
{
    if (!finiteDp(dxDp) || !finiteDp(dyDp))
        return false;
    return dxDp * dxDp + dyDp * dyDp > kDragDp * kDragDp;
}

enum class DragKind
{
    Pin, // one pin (any bar, the top bar included)
    Bar  // a whole pin bar (its space or its grip)
};

// What a press grabbed.
struct Grab
{
    DragKind    kind = DragKind::Pin;
    std::string pin; // the pin's id (a pin)
    Edge        from = Edge::Bottom;
};

// The press -> drag -> drop / cancel machine. Positions in dp from the window's top left.
struct Drag
{
    enum class Phase
    {
        Idle,
        Pressed, // armed: a click until it moves past the threshold
        Dragging
    };
    Phase phase = Phase::Idle;
    Grab  grab;
    float x0 = 0.f, y0 = 0.f, x = 0.f, y = 0.f;
    bool  swallow = false; // the release that ends a drag (or a cancelled one) is not a click

    // A press: armed, unless it holds its pin (Speak). True when armed.
    bool press(const Grab& g, float xDp, float yDp, bool held)
    {
        swallow = false;
        if (held)
        {
            phase = Phase::Idle;
            return false;
        }
        grab  = g;
        phase = Phase::Pressed;
        x0 = x = xDp;
        y0 = y = yDp;
        return true;
    }
    // The pointer moved: true when the drag started now.
    bool move(float xDp, float yDp)
    {
        if (phase == Phase::Idle || !finiteDp(xDp) || !finiteDp(yDp))
            return false;
        x = xDp;
        y = yDp;
        if (phase == Phase::Pressed && pastThreshold(xDp - x0, yDp - y0))
        {
            phase   = Phase::Dragging;
            swallow = true;
            return true;
        }
        return false;
    }
    bool dragging() const { return phase == Phase::Dragging; }
    bool pressed() const { return phase != Phase::Idle; }
    // Let go: true when it was a drag (the caller drops it).
    bool release()
    {
        const bool was = phase == Phase::Dragging;
        phase          = Phase::Idle;
        return was;
    }
    // Esc, the capture lost, the bar gone, mouselook: true when a drag was cancelled (nothing moves).
    bool cancel()
    {
        const bool was = phase == Phase::Dragging;
        phase          = Phase::Idle;
        return was;
    }
    // The click the release makes is a click (not the end of a drag).
    bool clicked() const { return !swallow; }
    // After the release's click: the next press clicks again.
    void done() { swallow = false; }
};

// ---- the targets ----

constexpr float kDropBandDp  = 64.f; // a pin bar's edge takes a drop this far in from the screen edge
constexpr float kDropReachDp = 8.f;  // the top bar takes it this far around its pill
constexpr float kSideBarDp   = kSideDp + 2.f; // a side bar's surface (.pinbar.side: 44 dp and its border)

// Where things are, dp from the window's top left.
struct Zones
{
    float       w = 0.f, h = 0.f; // the window
    float       floorDp = 0.f;    // the bottom pin bar's floor above the bottom edge (the top bar at the bottom)
    sswin::Rect top;              // the top bar's pill with the pins (w 0: not measured)
    // a side edge's band: kDropBandDp, or (decision 17) as far as its grid reaches and 8 dp beyond, so a
    // pin let go over a second or third column lands on that bar (nan or less: kDropBandDp)
    float       leftBandDp = kDropBandDp, rightBandDp = kDropBandDp;
    float       bottomBandDp = kDropBandDp; // the bottom bar's rows (decision 17, 2026-11-29)
};

// The edge whose target is under the pointer (an Edge as int), or -1: the top bar's pill (8 dp
// around it), else the nearest of the left, bottom and right edges within 64 dp.
inline int targetAt(const Zones& z, float x, float y)
{
    if (!finiteDp(x) || !finiteDp(y))
        return -1;
    const sswin::Rect& t = z.top;
    if (t.w > 0.f && t.h > 0.f && x >= t.x - kDropReachDp && x <= t.right() + kDropReachDp && y >= t.y - kDropReachDp &&
        y <= t.bottom() + kDropReachDp)
        return int(Edge::Top);
    const float dist[3] = { x, z.h - z.floorDp - y, z.w - x };
    const Edge  edge[3] = { Edge::Left, Edge::Bottom, Edge::Right };
    auto        band    = [](float b) { return finiteDp(b) && b > kDropBandDp ? std::min(b, 1e5f) : kDropBandDp; };
    const float reach[3] = { band(z.leftBandDp), band(z.bottomBandDp), band(z.rightBandDp) };
    int         best    = -1;
    for (int i = 0; i < 3; ++i)
        if (finiteDp(dist[i]) && dist[i] <= reach[i] && (best < 0 || dist[i] < dist[best]))
            best = i;
    return best < 0 ? -1 : int(edge[best]);
}

// How lit the edge `e` is while `g` is dragged: 0 it cannot take it, 1 it can (lit), 2 it can and is
// under the pointer (`under`, an Edge as int or -1).
inline int litLevel(const Pins& p, const Grab& g, Edge e, int under)
{
    bool can = false;
    if (g.kind == DragKind::Pin)
    {
        Edge   where = Edge::Top;
        size_t index = 0;
        can = find(p, g.pin, where, index) && (where == e || canMovePin(p, g.pin, e));
    }
    else
        can = canMoveBar(p, g.from, e);
    return !can ? 0 : under == int(e) ? 2 : 1;
}

// The slot along a bar where the pointer would land a pin: before the first of the other pins whose
// centre (along the bar, at rest) is past the pointer. Nan: at the end.
inline int dropSlot(const std::vector<float>& centres, float along)
{
    if (!finiteDp(along))
        return int(centres.size());
    int n = 0;
    for (float c : centres)
        if (c < along)
            ++n;
    return n;
}

// The slot in a side bar's grid (decision 17) where the pointer would land a pin: the other pins'
// centres at rest (`centres`, in their order), the columns counted from the edge (`rightEdge`: the
// right bar's first column is at the right). The pointer's column is the one nearest it (one nearer
// the edge than the first: the first; past the last: the last); the slot is after every pin in an
// earlier column and before the first pin of its column whose centre is below the pointer. One column
// is dropSlot along it. Nan: at the end.
struct Point
{
    float x = 0.f, y = 0.f;
};
inline int dropSlotGrid(const std::vector<Point>& centres, float x, float y, bool rightEdge, float cellDp = kSidePinDp)
{
    if (!finiteDp(x) || !finiteDp(y))
        return int(centres.size());
    if (centres.empty())
        return 0;
    const float cell = finiteDp(cellDp) && cellDp > 1.f ? cellDp : kSidePinDp;
    auto        out  = [rightEdge](float px) { return rightEdge ? -px : px; }; // grows away from the edge
    float       d0   = out(centres.front().x);
    for (const Point& c : centres)
        d0 = std::min(d0, out(c.x));
    auto colOf = [&](float px)
    {
        const float f = (out(px) - d0) / cell;
        return int(std::floor(std::max(-1e4f, std::min(f, 1e4f)) + 0.5f));
    };
    int last = 0;
    for (const Point& c : centres)
        last = std::max(last, colOf(c.x));
    const int at = std::max(0, std::min(colOf(x), last));
    int       n  = 0;
    for (const Point& c : centres)
    {
        const int col = colOf(c.x);
        if (col < at || (col == at && c.y < y))
            ++n;
    }
    return n;
}

// The slot in the bottom bar's rows (decision 17, 2026-11-29): the rows counted from the bottom edge,
// then along a row by x; dropSlotGrid turned a quarter (a row is a column of the side grid). One row is
// dropSlot along it. `pitchDp` a row's height (bottomPitchY).
inline int dropSlotRows(const std::vector<Point>& centres, float x, float y, float pitchDp = kBarDp - 4.f)
{
    std::vector<Point> turned;
    turned.reserve(centres.size());
    for (const Point& c : centres)
        turned.push_back({ c.y, c.x });
    return dropSlotGrid(turned, y, x, true, pitchDp);
}

// The gap on a bar of `count` shown cells (the lifted pin included, at `own`, -1 when it is not on
// this bar) for a slot `dropAt` counted without the dragged pin (-1: none): the cell it opens before
// (`count`: at the end), or the lifted slot itself when the pin would land back where it was.
struct GapView
{
    int  before      = -1;
    bool liftedIsGap = false;
};
inline GapView gapView(int count, int own, int dropAt)
{
    GapView g;
    if (dropAt < 0 || count < 0)
        return g;
    if (own < 0)
    {
        g.before = std::min(dropAt, count);
        return g;
    }
    if (dropAt == own)
    {
        g.liftedIsGap = true;
        return g;
    }
    g.before = std::min(dropAt < own ? dropAt : dropAt + 1, count);
    return g;
}

// Where a slot among the shown pins (`shown`, in order) is in the bar's ids, both without the dragged
// pin: before the shown pin at the slot, or just after the last shown one (a pin that cannot run now
// or sits in "more" keeps its place). Nothing shown: the end.
inline int modelIndex(const std::vector<std::string>& ids, const std::vector<std::string>& shown, int dropAt, const std::string& dragged)
{
    std::vector<std::string> rest, seen;
    for (const std::string& id : ids)
        if (id != dragged)
            rest.push_back(id);
    for (const std::string& id : shown)
        if (id != dragged)
            seen.push_back(id);
    auto indexOf = [&rest](const std::string& id)
    {
        for (size_t i = 0; i < rest.size(); ++i)
            if (rest[i] == id)
                return int(i);
        return -1;
    };
    if (seen.empty())
        return int(rest.size());
    if (dropAt >= 0 && size_t(dropAt) < seen.size())
    {
        const int i = indexOf(seen[size_t(dropAt)]);
        return i < 0 ? int(rest.size()) : i;
    }
    const int last = indexOf(seen.back());
    return last < 0 ? int(rest.size()) : last + 1;
}

// A pin to `to` at `at` (-1: the end): along its own bar a reorder, else a move (movePin). True when
// something changed.
inline bool placePin(Pins& p, const std::string& id, Edge to, int at)
{
    Edge   where = Edge::Top;
    size_t index = 0;
    if (!find(p, id, where, index))
        return false;
    if (where != to)
        return movePin(p, id, to, at);
    std::vector<std::string>& ids = p.at(to).ids;
    ids.erase(ids.begin() + std::ptrdiff_t(index));
    const size_t place = at < 0 || size_t(at) > ids.size() ? ids.size() : size_t(at);
    ids.insert(ids.begin() + std::ptrdiff_t(place), id);
    return place != index;
}

// The drop on `to`: a pin at `at` (an index in the target's ids without the pin: modelIndex), or a
// whole bar (moveBar: to an empty edge with its switches, merged onto an occupied one). True when
// something moved.
inline bool dropOn(Pins& p, const Grab& g, Edge to, int at)
{
    if (litLevel(p, g, to, -1) == 0)
        return false;
    return g.kind == DragKind::Pin ? placePin(p, g.pin, to, at) : moveBar(p, g.from, to);
}

// The outline an empty pin bar edge shows (the mockup's .ghostbar): the bar it would get, `lengthDp`
// along the edge and the bar's depth, flush with the screen edge and rounded only toward the world;
// placed along the edge as that bar would be (sidePlace: centred; Full width: the whole edge). `topDp`
// what the top bar takes at the top, `floorDp` the bottom bar's floor. The top bar never shows one.
// A side outline is `sideWDp` across (kSideBarDp; a grid's columns, sideWidth).
inline sswin::Rect ghostRect(Edge e, Style style, float lengthDp, float windowW, float windowH, float topDp, float floorDp,
                             float sideWDp = kSideBarDp)
{
    sswin::Rect r;
    if (!isPinBar(e))
        return r;
    const float len = finiteDp(lengthDp) && lengthDp > 0.f ? lengthDp : 0.f;
    sswin::PullUpView open;
    open.bar = true;
    if (isSide(e))
    {
        const SidePlace s = sidePlace(open, style, windowH, topDp, floorDp + kTabDeepDp, len);
        r.w               = finiteDp(sideWDp) && sideWDp > 0.f ? std::min(sideWDp, 1e4f) : kSideBarDp;
        r.x               = e == Edge::Left ? 0.f : windowW - r.w;
        r.y               = s.barTopDp;
        r.h               = s.barLenDp;
    }
    else
    {
        r.h = kBarDp;
        r.y = windowH - floorDp - kBarDp;
        r.w = style == Style::Full ? windowW : len;
        r.x = style == Style::Full ? 0.f : (windowW - len) * 0.5f;
    }
    r.x = finiteDp(r.x) ? r.x : 0.f;
    r.y = finiteDp(r.y) ? r.y : 0.f;
    return r;
}
} // namespace sspin
