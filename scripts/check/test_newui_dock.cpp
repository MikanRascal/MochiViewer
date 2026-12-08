// #703 Tests for docking a native panel by drag (task 17a; decision 3, board 6, rules 2.3, 2.4):
// indra/newview/ssnewuiwindowdock.h (the spot under the pointer, the docked rect at the panel's own
// size, the bars it keeps clear of, room to dock, the preview's shape, the hint) and the saved spot in
// ssnewuiwindowlayout.h. Plain and -ffast-math (the Windows build is /fp:fast).
#include "ssnewuiwindowdock.h"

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
bool same(const sswin::Rect& a, const sswin::Rect& b) { return a == b; }
std::string str(const sswin::Rect& r)
{
    char buf[96];
    std::snprintf(buf, sizeof(buf), "{%g %g %g %g}", r.x, r.y, r.w, r.h);
    return buf;
}
// The board's screen at 1280 x 720 dp: the top bar's pills and their gap take the top 36 dp.
const sswin::Screen kBoard{ 0.f, 36.f, 1280.f, 720.f };
} // namespace

int main()
{
    using namespace sswin;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();

    // ---- the spot under the pointer (narrow zones: decision 3's cost) ----
    {
        // (round 5) docking needs intent: the zone lights only once the pointer has rested in it kDockDwellSec;
        // a fast drag through or into an edge (a window tossed aside) lights nothing and docks nothing
        {
            DockDwell d;
            expect(d.update(Spot::Left, 10.0) == Spot::None && d.pending(10.0), "dwell: arriving at an edge lights nothing yet");
            expect(d.update(Spot::Left, 10.2) == Spot::None, "dwell: 200 ms is not a rest");
            expect(d.update(Spot::Left, 10.3) == Spot::Left && !d.pending(10.3), "dwell: 300 ms in the zone lights it");
            expect(d.update(Spot::Left, 12.0) == Spot::Left, "dwell: lit while it stays");
            expect(d.update(Spot::None, 12.1) == Spot::None && !d.pending(12.1), "dwell: leaving the zone puts it out");
            expect(d.update(Spot::Left, 12.2) == Spot::None, "dwell: back in the zone, the rest starts again");
            expect(d.update(Spot::BottomLeft, 12.45) == Spot::None, "dwell: another zone restarts the rest");
            expect(d.update(Spot::BottomLeft, 12.75) == Spot::BottomLeft, "dwell: ... and lights after its own rest");
            DockDwell f; // flung through the corner and off the screen
            expect(f.update(Spot::Right, 1.0) == Spot::None && f.update(Spot::BottomRight, 1.05) == Spot::None &&
                       f.update(Spot::Right, 1.1) == Spot::None,
                   "dwell: a fast drag through the zones lights none of them");
            d.reset();
            expect(d.update(Spot::Left, 20.0) == Spot::None, "dwell: reset (a new drag) starts over");
            DockDwell n;
            const double nan = std::nan("");
            expect(n.update(Spot::Left, nan) == Spot::None && n.update(Spot::Left, 5.0) == Spot::None, "dwell: a bad clock lights nothing");
        }
        expect(dropZone(kBoard, 4.f, 400.f) == Spot::Left, "pointer at the left edge: left");
        expect(dropZone(kBoard, -30.f, 400.f) == Spot::Left, "pointer past the left edge (captured): left");
        expect(dropZone(kBoard, 1277.f, 400.f) == Spot::Right, "pointer at the right edge: right");
        expect(dropZone(kBoard, 640.f, 716.f) == Spot::Bottom, "pointer at the bottom edge: bottom");
        expect(dropZone(kBoard, 640.f, 900.f) == Spot::Bottom, "pointer past the bottom edge: bottom");
        expect(dropZone(kBoard, 4.f, 700.f) == Spot::BottomLeft, "bottom-left corner");
        expect(dropZone(kBoard, 60.f, 716.f) == Spot::BottomLeft, "bottom edge near its left end: the corner");
        expect(dropZone(kBoard, 1276.f, 715.f) == Spot::BottomRight, "bottom-right corner");
        expect(dropZone(kBoard, 1200.f, 718.f) == Spot::BottomRight, "bottom edge near its right end: the corner");
        expect(dropZone(kBoard, 4.f, 60.f) == Spot::TopLeft, "left edge near its top: top-left corner");
        expect(dropZone(kBoard, 60.f, 20.f) == Spot::TopLeft, "over the top bar near the left: top-left corner");
        expect(dropZone(kBoard, 1278.f, 20.f) == Spot::TopRight, "top-right corner");
        expect(dropZone(kBoard, 1220.f, 40.f) == Spot::TopRight, "just under the top bar near the right: top-right corner");
        expect(dropZone(kBoard, 640.f, 20.f) == Spot::None, "the top edge is the top bar's: nothing docks there");
        expect(dropZone(kBoard, 640.f, 400.f) == Spot::None, "the middle: floats");
        expect(dropZone(kBoard, 20.f, 400.f) == Spot::None, "20 dp from the edge is not the edge (zones stay narrow)");
        expect(dropZone(kBoard, 640.f, 700.f) == Spot::None, "20 dp above the bottom: floats");
        // a panel flush under the top bar, pressed on its header (10 + 11 dp down): no corner yet
        expect(dropZone(kBoard, 60.f, 58.f) == Spot::None, "a header press under the bar is not the top-left corner");
        expect(dropZone(kBoard, nan, 400.f) == Spot::None && dropZone(kBoard, 4.f, nan) == Spot::None, "nan: nothing");
        expect(dropZone(kBoard, -inf, 400.f) == Spot::None, "infinite: nothing");
        // the zone is the window's, at UI scale 1.5 too (the screen in dp is smaller)
        const Screen s15{ 0.f, 36.f, 853.f, 480.f };
        expect(dropZone(s15, 850.f, 470.f) == Spot::BottomRight, "1.5: bottom-right");
        expect(dropZone(s15, 400.f, 476.f) == Spot::Bottom, "1.5: bottom");
    }

    // ---- the docked rect at the panel's own size ----
    {
        const std::vector<Clear> none;
        // board 6: Inventory 320 x 330 into the bottom-right corner (the bottom tab is centred, clear of it)
        const Rect br = dockedRect(kBoard, Spot::BottomRight, 320.f, 330.f, none);
        expect(same(br, { 960.f, 390.f, 320.f, 330.f }), "bottom-right at its own size: " + str(br));
        // board 6: People 320 x 376 in the top-left corner, under the top bar
        const Rect tl = dockedRect(kBoard, Spot::TopLeft, 320.f, 376.f, none);
        expect(same(tl, { 0.f, 36.f, 320.f, 376.f }), "top-left under the top bar: " + str(tl));
        expect(same(dockedRect(kBoard, Spot::TopRight, 360.f, 560.f, none), { 920.f, 36.f, 360.f, 560.f }), "top-right");
        expect(same(dockedRect(kBoard, Spot::BottomLeft, 400.f, 250.f, none), { 0.f, 470.f, 400.f, 250.f }), "bottom-left");
        expect(same(dockedRect(kBoard, Spot::Left, 320.f, 376.f, none), { 0.f, 190.f, 320.f, 376.f }), "left: centred on the edge");
        expect(same(dockedRect(kBoard, Spot::Right, 320.f, 376.f, none), { 960.f, 190.f, 320.f, 376.f }), "right: centred on the edge");
        expect(same(dockedRect(kBoard, Spot::Bottom, 600.f, 300.f, none), { 340.f, 420.f, 600.f, 300.f }), "bottom: centred along it");
        // rule 2.4: a docked panel is at most half the window (across its edge)
        expect(dockedRect(kBoard, Spot::TopRight, 900.f, 400.f, none).w == 640.f, "a side or corner panel: at most half the width");
        expect(dockedRect(kBoard, Spot::Left, 700.f, 300.f, none).w == 640.f, "left: at most half the width");
        const Rect wide = dockedRect(kBoard, Spot::Bottom, 1400.f, 500.f, none);
        expect(wide.h == 342.f && wide.w == 1280.f && wide.y == 378.f, "bottom: at most half the height, never wider than the window: " + str(wide));
        // never taller than the room under the top bar
        const Rect tall = dockedRect(kBoard, Spot::Left, 320.f, 1000.f, none);
        expect(tall.h == 684.f && tall.y == 36.f, "taller than the room: the room's height: " + str(tall));
        // whole dp
        const Rect odd = dockedRect(kBoard, Spot::Left, 320.4f, 377.f, none);
        expect(odd.y == std::round(odd.y) && odd.w == std::round(odd.w), "whole dp");
        // garbage sizes: a 1 dp panel at the spot, never nan
        const Rect bad = dockedRect(kBoard, Spot::BottomRight, nan, inf, none);
        expect(bad.w >= 1.f && bad.h >= 1.f && bad.x == bad.x && bad.y == bad.y && bad.right() <= 1280.f && bad.bottom() <= 720.f,
               "nan size: on screen, finite: " + str(bad));
        expect(same(dockedRect(kBoard, Spot::None, 320.f, 330.f, none), Rect{}), "no spot: no rect");
    }

    // ---- it never covers the bars (their tabs, a bar out for good, the Stand up pill, the top bar at the bottom) ----
    {
        // the bottom pin bar folded: its tab 88 x 12 at the bottom centre, 4 dp of grace round it
        const std::vector<Clear> tab = { { { 592.f, 704.f, 96.f, 20.f }, Side::Bottom } };
        expect(same(dockedRect(kBoard, Spot::BottomRight, 320.f, 330.f, tab), { 960.f, 390.f, 320.f, 330.f }),
               "the corner is clear of the centred tab: flush with the edges (board 6)");
        const Rect over = dockedRect(kBoard, Spot::Bottom, 600.f, 300.f, tab);
        expect(same(over, { 340.f, 404.f, 600.f, 300.f }), "the bottom spot sits above the tab: " + str(over));
        // a left pin bar kept open (Fit to content, 4 dp from the edge, centred)
        const std::vector<Clear> left = { { { 4.f, 288.f, 44.f, 180.f }, Side::Left } };
        expect(same(dockedRect(kBoard, Spot::TopLeft, 320.f, 376.f, left), { 48.f, 36.f, 320.f, 376.f }), "beside the left bar");
        expect(same(dockedRect(kBoard, Spot::TopLeft, 320.f, 200.f, left), { 0.f, 36.f, 320.f, 200.f }),
               "a short panel above the bar's span stays flush");
        // a right bar kept open
        const std::vector<Clear> right = { { { 1232.f, 288.f, 44.f, 180.f }, Side::Right } };
        expect(same(dockedRect(kBoard, Spot::Right, 320.f, 376.f, right), { 912.f, 190.f, 320.f, 376.f }), "beside the right bar");
        // the bottom bar in Full width, kept open: a strip along the whole edge
        const std::vector<Clear> strip = { { { 0.f, 692.f, 1280.f, 28.f }, Side::Bottom } };
        expect(same(dockedRect(kBoard, Spot::BottomRight, 320.f, 330.f, strip), { 960.f, 362.f, 320.f, 330.f }), "above a Full width strip");
        expect(same(dockedRect(kBoard, Spot::Left, 320.f, 684.f, strip), { 0.f, 36.f, 320.f, 656.f }),
               "a full-height panel shortens above the strip");
        // the top bar at the bottom edge: the panels' room starts at the window's top and ends above it
        const Screen top0{ 0.f, 0.f, 1280.f, 720.f };
        const std::vector<Clear> bar = { { { 0.f, 684.f, 1280.f, 36.f }, Side::Bottom } };
        expect(same(dockedRect(top0, Spot::BottomLeft, 320.f, 330.f, bar), { 0.f, 354.f, 320.f, 330.f }), "the top bar at the bottom edge");
        expect(same(dockedRect(top0, Spot::TopLeft, 320.f, 330.f, bar), { 0.f, 0.f, 320.f, 330.f }), "top-left at the window's top then");
        // garbage clear rects are ignored
        const std::vector<Clear> junk = { { { nan, nan, 50.f, 50.f }, Side::Left }, { { 0.f, 0.f, inf, 10.f }, Side::Bottom } };
        expect(same(dockedRect(kBoard, Spot::TopLeft, 320.f, 376.f, junk), { 0.f, 36.f, 320.f, 376.f }), "nan clears: ignored");
    }

    // ---- which sides lie on the screen edge (no border there, square corners) ----
    {
        const Flush br = flush(kBoard, { 960.f, 390.f, 320.f, 330.f });
        expect(!br.left && br.right && br.bottom, "bottom-right: flush right and bottom");
        const Flush tl = flush(kBoard, { 0.f, 36.f, 320.f, 376.f });
        expect(tl.left && !tl.right && !tl.bottom, "top-left: flush left only (its top is under the bar, bordered)");
        const Flush off = flush(kBoard, { 48.f, 36.f, 320.f, 376.f });
        expect(!off.left && !off.right && !off.bottom, "beside a bar: nothing flush");
        const Flush b = flush(kBoard, { 340.f, 420.f, 600.f, 300.f });
        expect(!b.left && !b.right && b.bottom, "bottom: flush bottom");
    }

    // ---- room to dock ----
    {
        const std::vector<Clear> none;
        const std::vector<Docked> people = { { Spot::TopLeft, { 0.f, 36.f, 320.f, 376.f } } };
        Rect at;
        expect(!roomToDock(kBoard, Spot::Left, 320.f, 400.f, 240.f, 160.f, people, none, &at), "left would overlap top-left's People: no room");
        expect(roomToDock(kBoard, Spot::TopLeft, 320.f, 400.f, 240.f, 160.f, people, none, &at) && at.x == 0.f && at.y == 36.f,
               "the same spot: room (two at one spot become tabs, task 17c)");
        expect(roomToDock(kBoard, Spot::BottomLeft, 320.f, 250.f, 240.f, 160.f, people, none, &at) && same(at, { 0.f, 470.f, 320.f, 250.f }),
               "bottom-left under People: room");
        expect(!roomToDock(kBoard, Spot::BottomLeft, 320.f, 400.f, 240.f, 160.f, people, none, &at), "bottom-left too tall for under People");
        expect(roomToDock(kBoard, Spot::TopRight, 320.f, 400.f, 240.f, 160.f, people, none, &at), "another corner: room");
        // a window too small for the panel's minimum
        const Screen tiny{ 0.f, 36.f, 400.f, 236.f };
        expect(!roomToDock(tiny, Spot::Left, 320.f, 400.f, 240.f, 160.f, {}, none, &at), "half of 400 dp is under 240 dp: no room");
        expect(roomToDock(tiny, Spot::Bottom, 320.f, 100.f, 240.f, 80.f, {}, none, &at), "the bottom spot fits there");
        // a spot whose panel cannot get clear of the bars
        const std::vector<Clear> bars = { { { 0.f, 36.f, 1280.f, 684.f }, Side::Bottom } };
        expect(!roomToDock(kBoard, Spot::Left, 320.f, 300.f, 240.f, 160.f, {}, bars, &at), "no room left by the bars: no room");
        expect(!roomToDock(kBoard, Spot::None, 320.f, 300.f, 240.f, 160.f, {}, none, &at), "no spot: no room");
        expect(!roomToDock(kBoard, Spot::Left, nan, 300.f, 240.f, 160.f, {}, none, &at), "nan width: the minimum is not met");
        expect(roomToDock(kBoard, Spot::Left, 320.f, 300.f, 240.f, 160.f, {}, none, nullptr), "no out rect needed");
    }

    // ---- the hint (board 6: "Let go to dock in the bottom-right corner", 8 dp above the panel's left) ----
    {
        expect(hintText(Spot::BottomRight, true) == "Let go to dock in the bottom-right corner", "the board's words");
        expect(hintText(Spot::TopLeft, true) == "Let go to dock in the top-left corner", "top-left");
        expect(hintText(Spot::TopRight, true) == "Let go to dock in the top-right corner", "top-right");
        expect(hintText(Spot::BottomLeft, true) == "Let go to dock in the bottom-left corner", "bottom-left");
        expect(hintText(Spot::Left, true) == "Let go to dock on the left", "left");
        expect(hintText(Spot::Right, true) == "Let go to dock on the right", "right");
        expect(hintText(Spot::Bottom, true) == "Let go to dock at the bottom", "bottom");
        expect(hintText(Spot::Left, false) == "No room to dock on the left", "no room says so");
        expect(hintText(Spot::None, true).empty(), "no spot: no hint");
        // board 6: the panel at 850, 364; its hint at 850, 332 (24 dp tall, 8 dp above)
        const Rect h = hintRect(kBoard, { 850.f, 364.f, 320.f, 330.f }, 230.f, 24.f);
        expect(same(h, { 850.f, 332.f, 230.f, 24.f }), "the board's hint place: " + str(h));
        const Rect below = hintRect(kBoard, { 100.f, 36.f, 320.f, 330.f }, 230.f, 24.f);
        expect(below.y == 374.f && below.x == 100.f, "no room above (under the top bar): below the panel: " + str(below));
        const Rect inside = hintRect(kBoard, { 100.f, 36.f, 320.f, 684.f }, 230.f, 24.f);
        expect(inside.y == 44.f, "no room above or below: inside its top: " + str(inside));
        const Rect clamped = hintRect(kBoard, { 1200.f, 364.f, 320.f, 330.f }, 230.f, 24.f);
        expect(clamped.right() == 1276.f, "kept 4 dp inside the right edge: " + str(clamped));
        const Rect bad = hintRect(kBoard, { nan, 364.f, 320.f, 330.f }, nan, 24.f);
        expect(bad.x == bad.x && bad.w == bad.w, "nan: finite");
    }

    // ---- the "where it lives" menu docks the same way ----
    {
        expect(spotOf(sswhere::Choice::DockLeft) == Spot::Left && spotOf(sswhere::Choice::DockRight) == Spot::Right &&
                   spotOf(sswhere::Choice::DockBottom) == Spot::Bottom && spotOf(sswhere::Choice::Float) == Spot::None,
               "menu rows: the edges' spots, Float none");
        expect(placementOf(Spot::Left) == sswhere::Placement::DockLeft && placementOf(Spot::Right) == sswhere::Placement::DockRight &&
                   placementOf(Spot::Bottom) == sswhere::Placement::DockBottom && placementOf(Spot::None) == sswhere::Placement::Floating,
               "spots tick their rows");
        for (Spot c : { Spot::TopLeft, Spot::TopRight, Spot::BottomLeft, Spot::BottomRight })
            expect(placementOf(c) == sswhere::Placement::DockCorner, "a corner ticks no row (words cannot say which corner)");
        // the panel's spot in the menu's words, so a choice of the spot it is at changes nothing
        expect(validSpot(0) == Spot::None && validSpot(7) == Spot::BottomRight && validSpot(8) == Spot::None && validSpot(-1) == Spot::None,
               "spots from a number: only the seven, else floating");
        expect(rightEdge(Spot::TopRight) && rightEdge(Spot::Right) && rightEdge(Spot::BottomRight) && !rightEdge(Spot::Bottom) &&
                   !rightEdge(Spot::TopLeft) && !rightEdge(Spot::None),
               "the right edge's spots (the card column keeps clear of them)");
    }

    // ---- the drag: past 3 dp ----
    {
        expect(!pastDrag(0.f, 0.f) && !pastDrag(3.f, 0.f) && !pastDrag(2.f, 2.f), "within 3 dp: a press, not a drag");
        expect(pastDrag(3.5f, 0.f) && pastDrag(0.f, -4.f) && pastDrag(2.5f, 2.5f), "past 3 dp: a drag");
        expect(!pastDrag(nan, 0.f) && !pastDrag(inf, 0.f), "nan: no drag");
    }

    // ---- the saved spot (UINewWindowState), garbage floats ----
    {
        std::vector<Saved> all = { { "people", { 16.f, 52.f, 320.f, 376.f }, true, false, int(Spot::TopLeft) },
                                   { "chat", { 16.f, 400.f, 400.f, 250.f }, true, false, 0 } };
        const std::string text = encode(all);
        expect(text == "people 16 52 320 376 1 0 4;chat 16 400 400 250 1 0;", "a docked entry carries its spot; floating ones as before: " + text);
        const auto back = decode(text);
        expect(back.size() == 2 && back[0].spot == int(Spot::TopLeft) && back[1].spot == 0, "round trip");
        expect(decode("people 16 52 320 376 1 0 9;")[0].spot == 0, "an unknown spot floats, its place kept");
        expect(decode("people 16 52 320 376 1 0 -3;")[0].spot == 0, "a negative spot floats");
        expect(decode("people 16 52 320 376 1 0 x;")[0].spot == 0, "garbage after the place: floats");
        expect(decode("people 16 52 320 376 1 0;")[0].spot == 0, "an older entry floats");
        expect(decode("people 16 52 320 376 1 0 2 1;")[0].spot == int(Spot::Right), "an earlier build's edge and pulled-out flag: its edge");
        expect(decode("people 16 52 320 376 1 0 2 1;")[0].rect.w == 320.f, "and its size");
    }


    // ======== task 17b: resize from the free edges, stretch, collapse to the edge tab ========

    // ---- the free edges per spot: never the screen edges it sits on ----
    {
        expect(freeEdges(Spot::TopLeft) == (kEdgeRight | kEdgeBottom), "top-left: right and bottom");
        expect(freeEdges(Spot::TopRight) == (kEdgeLeft | kEdgeBottom), "top-right: left and bottom");
        expect(freeEdges(Spot::BottomLeft) == (kEdgeRight | kEdgeTop), "bottom-left: right and top");
        expect(freeEdges(Spot::BottomRight) == (kEdgeLeft | kEdgeTop), "bottom-right: left and top");
        expect(freeEdges(Spot::Left) == (kEdgeRight | kEdgeTop | kEdgeBottom), "left: right, top and bottom");
        expect(freeEdges(Spot::Right) == (kEdgeLeft | kEdgeTop | kEdgeBottom), "right: left, top and bottom");
        expect(freeEdges(Spot::Bottom) == (kEdgeTop | kEdgeLeft | kEdgeRight), "bottom: top, left and right");
        expect(freeEdges(Spot::None) == 0u, "floating: none (the floating grip)");
        expect(innerEdge(Spot::TopLeft) == kEdgeRight && innerEdge(Spot::Left) == kEdgeRight && innerEdge(Spot::BottomLeft) == kEdgeRight,
               "a left panel's inner edge is its right");
        expect(innerEdge(Spot::TopRight) == kEdgeLeft && innerEdge(Spot::Right) == kEdgeLeft && innerEdge(Spot::BottomRight) == kEdgeLeft,
               "a right panel's inner edge is its left");
        expect(innerEdge(Spot::Bottom) == 0u && innerEdge(Spot::None) == 0u, "the bottom and a float: no inner edge to collapse by");
        expect(canCollapse(Spot::TopLeft) && canCollapse(Spot::Right) && canCollapse(Spot::BottomRight) && !canCollapse(Spot::Bottom) &&
                   !canCollapse(Spot::None),
               "a side edge or a corner collapses; the bottom does not (decision 3)");
        // the grip shows at the free corner (board 6: People top-left, its grip bottom right); none stretched
        expect(gripCorner(Spot::TopLeft, false) == (kEdgeRight | kEdgeBottom), "top-left: grip bottom right (board 6)");
        expect(gripCorner(Spot::TopRight, false) == (kEdgeLeft | kEdgeBottom), "top-right: bottom left");
        // (fix round 1) only at a bottom corner: a top corner is the header's (its title, more, close)
        expect(gripCorner(Spot::BottomLeft, false) == 0u, "bottom-left: no grip (its free corner is the header's)");
        expect(gripCorner(Spot::BottomRight, false) == 0u, "bottom-right: no grip");
        expect(gripCorner(Spot::Left, false) == (kEdgeRight | kEdgeBottom), "left: bottom right");
        expect(gripCorner(Spot::Right, false) == (kEdgeLeft | kEdgeBottom), "right: bottom left");
        expect(gripCorner(Spot::Bottom, false) == 0u, "bottom: no grip (both free corners are the header's)");
        expect(gripCorner(Spot::TopLeft, true) == 0u && gripCorner(Spot::None, false) == 0u, "stretched (board 10) or floating: no corner grip");
    }

    // ---- which free edge the pointer is on (6 dp inside; the grip's corner 20 dp, as the floating grip) ----
    {
        const Rect tl{ 0.f, 36.f, 320.f, 376.f };
        const unsigned f = freeEdges(Spot::TopLeft);
        const unsigned g = gripCorner(Spot::TopLeft, false);
        auto edgeAt = [g](const Rect& r, unsigned fr, float x, float y) { return sswin::edgeAt(r, fr, g, x, y); };
        expect(edgeAt(tl, f, 318.f, 200.f) == kEdgeRight, "on the right edge");
        expect(edgeAt(tl, f, 314.f, 200.f) == kEdgeRight && edgeAt(tl, f, 313.f, 200.f) == 0u, "6 dp inside, no more");
        expect(edgeAt(tl, f, 100.f, 410.f) == kEdgeBottom, "on the bottom edge");
        expect(edgeAt(tl, f, 306.f, 400.f) == (kEdgeRight | kEdgeBottom), "the free corner: both");
        expect(edgeAt(tl, f, 2.f, 200.f) == 0u, "the left edge lies on the screen edge: not free");
        expect(edgeAt(tl, f, 160.f, 38.f) == 0u, "the top lies under the top bar: not free");
        expect(edgeAt(tl, f, 160.f, 200.f) == 0u, "inside: nothing");
        expect(edgeAt(tl, f, 330.f, 200.f) == 0u, "outside: nothing");
        expect(edgeAt(tl, f, nan, 200.f) == 0u && edgeAt(tl, f, 318.f, inf) == 0u, "nan: nothing");
        const Rect l{ 0.f, 190.f, 320.f, 376.f };
        expect(edgeAt(l, freeEdges(Spot::Left), 318.f, 192.f) == (kEdgeRight | kEdgeTop), "left: where its top and right bands meet");
        expect(edgeAt(l, freeEdges(Spot::Left), 160.f, 192.f) == kEdgeTop, "left: its top edge");
        // (round 5: the header moves the panel) the top edge, which is the header's, resizes only on its
        // outer 3 dp; below that the header is the header
        expect(edgeAt(l, freeEdges(Spot::Left), 160.f, 193.f) == kEdgeTop, "left: the top band is 3 dp");
        expect(edgeAt(l, freeEdges(Spot::Left), 160.f, 194.f) == 0u, "left: 4 dp in, the header (a move)");
        expect(edgeAt(l, freeEdges(Spot::Left), 160.f, 195.f) == 0u && edgeAt(l, freeEdges(Spot::Left), 318.f, 195.f) == kEdgeRight,
               "left: 5 dp in, the header; the side band stays 6 dp");
        expect(edgeAt(l, freeEdges(Spot::Left), 306.f, 205.f) == 0u, "left: no corner square at the top (the close button's place)");
        // (fix round 1) the corner square only at the grip's corner, never under the header's title or buttons
        const Rect     rr{ 960.f, 190.f, 320.f, 376.f };
        const unsigned rf = freeEdges(Spot::Right), rg = gripCorner(Spot::Right, false);
        expect(sswin::edgeAt(rr, rf, rg, 975.f, 205.f) == 0u, "right: the title's start is not a corner");
        expect(sswin::edgeAt(rr, rf, rg, 962.f, 560.f) == (kEdgeLeft | kEdgeBottom), "right: its grip's corner");
        expect(sswin::edgeAt(rr, rf, rg, 975.f, 552.f) == (kEdgeLeft | kEdgeBottom), "right: the grip's 20 dp square");
        expect(sswin::edgeAt(rr, rf, rg, 975.f, 192.f) == kEdgeTop, "right: the top band, above the title");
        const Rect b{ 340.f, 420.f, 600.f, 300.f };
        expect(sswin::edgeAt(b, freeEdges(Spot::Bottom), gripCorner(Spot::Bottom, false), 925.f, 435.f) == 0u,
               "bottom: the close button's place is not a corner");
        // the collapse grip on the inner edge, its middle: 10 dp in (the border's 1 dp more), 40 dp along
        expect(onFoldGrip(tl, Spot::TopLeft, 315.f, 224.f), "the grip: the inner edge's middle");
        expect(onFoldGrip(tl, Spot::TopLeft, 311.f, 204.f) && !onFoldGrip(tl, Spot::TopLeft, 310.f, 224.f),
               "9 dp in from the edge (the pill's inset; content beyond it is the panel's)");
        expect(!onFoldGrip(tl, Spot::TopLeft, 315.f, 250.f), "20 dp along each way, no more");
        const Rect r{ 960.f, 190.f, 320.f, 376.f };
        expect(onFoldGrip(r, Spot::Right, 965.f, 378.f) && !onFoldGrip(r, Spot::Right, 1275.f, 378.f), "a right panel: its left edge");
        expect(!onFoldGrip({ 340.f, 420.f, 600.f, 300.f }, Spot::Bottom, 345.f, 570.f), "the bottom: no grip");
        expect(!onFoldGrip(tl, Spot::TopLeft, nan, 224.f), "nan: no grip");
    }

    // ---- stretched: the full height of its edge (board 10), or the full width at the bottom ----
    {
        const std::vector<Clear> none;
        expect(same(dockedRect(kBoard, Spot::Right, 392.f, 400.f, none, true), { 888.f, 36.f, 392.f, 684.f }),
               "board 10: Settings stretched on the right, 392 dp, from under the top bar to the bottom");
        expect(same(dockedRect(kBoard, Spot::TopLeft, 500.f, 300.f, none, true), { 0.f, 36.f, 426.f, 684.f }),
               "stretched: at most a third of the window until #918 (decision 13)");
        expect(same(dockedRect(kBoard, Spot::BottomLeft, 320.f, 300.f, none, true), { 0.f, 36.f, 320.f, 684.f }), "a corner stretches to the edge's height");
        expect(same(dockedRect(kBoard, Spot::Bottom, 600.f, 300.f, none, true), { 0.f, 492.f, 1280.f, 228.f }),
               "the bottom stretches to the full width, at most a third of the height");
        const std::vector<Clear> strip = { { { 0.f, 692.f, 1280.f, 28.f }, Side::Bottom } };
        expect(same(dockedRect(kBoard, Spot::Left, 320.f, 300.f, strip, true), { 0.f, 36.f, 320.f, 656.f }), "above a Full width strip");
        // it keeps the full height when the window is resized (decision 3)
        const Screen big{ 0.f, 36.f, 1920.f, 1080.f };
        expect(same(dockedRect(big, Spot::Right, 392.f, 400.f, none, true), { 1528.f, 36.f, 392.f, 1044.f }), "a bigger window: still full height");
        Rect at;
        expect(roomToDock(kBoard, Spot::TopLeft, 320.f, 300.f, 240.f, 160.f, {}, none, &at, true) && at.h == 684.f, "room, stretched");
        const std::vector<Docked> below = { { Spot::BottomLeft, { 0.f, 470.f, 320.f, 250.f } } };
        expect(!roomToDock(kBoard, Spot::TopLeft, 320.f, 300.f, 240.f, 160.f, below, none, &at, true),
               "stretched over a panel docked at another spot on its edge: no room");
        expect(roomToDock(kBoard, Spot::TopLeft, 320.f, 300.f, 240.f, 160.f, below, none, &at, false), "at its own size it fits above");
    }

    // ---- resizing a docked panel from its free edges; the stretch at the screen edge ----
    {
        const Rect     tl{ 0.f, 36.f, 320.f, 376.f };
        const DockSize own{ 320.f, 376.f, false };
        DockSize       r = dockResize(kBoard, Spot::TopLeft, tl, own, kEdgeRight, 40.f, 0.f, 240.f, 160.f, 0.f);
        expect(r.w == 360.f && r.h == 376.f && !r.stretched, "the right edge 40 dp out: 40 dp wider, its own size");
        r = dockResize(kBoard, Spot::TopLeft, tl, own, kEdgeRight, 500.f, 0.f, 240.f, 160.f, 0.f);
        expect(r.w == 640.f, "at most half the window (rule 2.4)");
        r = dockResize(kBoard, Spot::TopLeft, tl, own, kEdgeRight, -200.f, 0.f, 240.f, 160.f, 0.f);
        expect(r.w == 240.f, "at least its minimum");
        r = dockResize(kBoard, Spot::TopLeft, tl, own, kEdgeBottom, 0.f, 50.f, 240.f, 160.f, 0.f);
        expect(r.h == 426.f && !r.stretched, "the bottom edge 50 dp down: 50 dp taller");
        r = dockResize(kBoard, Spot::TopLeft, tl, own, kEdgeRight | kEdgeBottom, -40.f, -30.f, 240.f, 160.f, 0.f);
        expect(r.w == 280.f && r.h == 346.f, "the corner: both");
        // dragged to the screen edge (within 8 dp, or past it): stretched; its own size kept for later
        r = dockResize(kBoard, Spot::TopLeft, tl, own, kEdgeBottom, 0.f, 302.f, 240.f, 160.f, 0.f);
        expect(r.stretched && r.h == 376.f && r.w == 320.f, "the bottom edge to the screen's bottom: stretched, own size kept");
        r = dockResize(kBoard, Spot::TopLeft, tl, own, kEdgeBottom, 0.f, 290.f, 240.f, 160.f, 0.f);
        expect(!r.stretched && r.h == 666.f, "short of the edge: a size");
        // dragged back: a size again (8 dp of slack: it stays stretched for a twitch)
        const Rect     full{ 0.f, 36.f, 320.f, 684.f };
        const DockSize str{ 320.f, 376.f, true };
        r = dockResize(kBoard, Spot::TopLeft, full, str, kEdgeBottom, 0.f, -4.f, 240.f, 160.f, 0.f);
        expect(r.stretched && r.h == 376.f, "a twitch: still stretched");
        r = dockResize(kBoard, Spot::TopLeft, full, str, kEdgeBottom, 0.f, -100.f, 240.f, 160.f, 0.f);
        expect(!r.stretched && r.h == 584.f, "dragged back 100 dp: 100 dp short of the full height");
        const std::vector<Clear> strip = { { { 0.f, 692.f, 1280.f, 28.f }, Side::Bottom } };
        const Rect shortFull = dockedRect(kBoard, Spot::TopLeft, 320.f, 376.f, strip, true);
        r = dockResize(kBoard, Spot::TopLeft, shortFull, str, kEdgeBottom, 0.f, 0.f, 240.f, 160.f, 0.f);
        expect(r.stretched, "stretched above a strip stays stretched when the press does not move");
        // the inner edge of a stretched panel: its width, capped at a third
        r = dockResize(kBoard, Spot::TopLeft, full, str, kEdgeRight, 300.f, 0.f, 240.f, 160.f, 0.f);
        expect(r.stretched && r.w == 426.f && r.h == 376.f, "stretched: at most a third wide");
        // a centred spot grows both ways, so the dragged edge stays under the pointer
        const Rect l{ 0.f, 190.f, 320.f, 376.f };
        r = dockResize(kBoard, Spot::Left, l, own, kEdgeBottom, 0.f, 20.f, 240.f, 160.f, 0.f);
        expect(r.h == 416.f, "left: the bottom 20 dp down, 40 dp taller (centred)");
        r = dockResize(kBoard, Spot::Left, l, own, kEdgeTop, 0.f, -20.f, 240.f, 160.f, 0.f);
        expect(r.h == 416.f, "left: the top 20 dp up, 40 dp taller");
        r = dockResize(kBoard, Spot::Left, l, own, kEdgeTop, 0.f, -160.f, 240.f, 160.f, 0.f);
        expect(r.stretched, "left: the top to the top bar: stretched");
        const Rect br{ 960.f, 390.f, 320.f, 330.f };
        r = dockResize(kBoard, Spot::BottomRight, br, { 320.f, 330.f, false }, kEdgeLeft | kEdgeTop, -40.f, -30.f, 240.f, 160.f, 0.f);
        expect(r.w == 360.f && r.h == 360.f, "bottom-right: its left and top edges");
        r = dockResize(kBoard, Spot::BottomRight, br, { 320.f, 330.f, false }, kEdgeTop, 0.f, -400.f, 240.f, 160.f, 0.f);
        expect(r.stretched, "bottom-right: the top edge to the top bar stretches it");
        // rule 2.4: stretching on a side is refused when it leaves under 320 dp of world (the other side's stretched panels count)
        const Screen   s900{ 0.f, 36.f, 900.f, 720.f };
        const Rect     tr{ 620.f, 36.f, 280.f, 300.f };
        const DockSize own2{ 280.f, 300.f, false };
        expect(dockResize(s900, Spot::TopRight, tr, own2, kEdgeBottom, 0.f, 400.f, 240.f, 160.f, 0.f).stretched, "900 dp: room to stretch");
        expect(dockResize(s900, Spot::TopRight, tr, own2, kEdgeBottom, 0.f, 400.f, 240.f, 160.f, 300.f).stretched,
               "exactly 320 dp of world left: stretched");
        r = dockResize(s900, Spot::TopRight, tr, own2, kEdgeBottom, 0.f, 400.f, 240.f, 160.f, 301.f);
        expect(!r.stretched && r.h == 684.f, "less than 320 dp left: refused, a size");
        const Screen s600{ 0.f, 36.f, 600.f, 720.f };
        expect(!dockResize(s600, Spot::TopRight, { 340.f, 36.f, 260.f, 300.f }, { 260.f, 300.f, false }, kEdgeBottom, 0.f, 400.f, 240.f,
                           160.f, 0.f)
                    .stretched,
               "a third of the window under its minimum: refused");
        // the bottom: its top edge never stretches (at most half the height); its sides stretch it to the full width
        const Rect     b{ 340.f, 420.f, 600.f, 300.f };
        const DockSize ownB{ 600.f, 300.f, false };
        r = dockResize(kBoard, Spot::Bottom, b, ownB, kEdgeRight, 50.f, 0.f, 240.f, 160.f, 0.f);
        expect(r.w == 700.f && !r.stretched, "bottom: the right side 50 dp out, 100 dp wider (centred)");
        r = dockResize(kBoard, Spot::Bottom, b, ownB, kEdgeLeft, -50.f, 0.f, 240.f, 160.f, 0.f);
        expect(r.w == 700.f, "bottom: the left side the same");
        r = dockResize(kBoard, Spot::Bottom, b, ownB, kEdgeRight, 337.f, 0.f, 240.f, 160.f, 0.f);
        expect(r.stretched && r.w == 600.f && r.h == 300.f, "bottom: a side to the screen edge: the full width, own size kept");
        r = dockResize(kBoard, Spot::Bottom, b, ownB, kEdgeTop, 0.f, -500.f, 240.f, 160.f, 0.f);
        expect(!r.stretched && r.h == 342.f, "bottom: the top edge up to half the height, no stretch");
        // garbage: its own size
        r = dockResize(kBoard, Spot::TopLeft, tl, own, kEdgeRight, nan, inf, 240.f, 160.f, 0.f);
        expect(r.w == 320.f && r.h == 376.f && !r.stretched, "nan: unchanged");
        r = dockResize(kBoard, Spot::None, tl, own, kEdgeRight, 40.f, 0.f, 240.f, 160.f, 0.f);
        expect(r.w == 320.f, "floating: not this");
    }

    // ---- the edge tab: 12 x 88 flush with the edge, centred on the panel's former centre, 4 dp of grace ----
    {
        const std::vector<Clear> none;
        const Rect t = edgeTab(kBoard, Spot::TopLeft, { 0.f, 36.f, 320.f, 376.f }, none);
        expect(same(t, { 0.f, 180.f, 12.f, 88.f }), "top-left: on the left edge, centred where the panel was: " + str(t));
        expect(same(edgeTabHit(t, Spot::TopLeft), { 0.f, 176.f, 16.f, 96.f }), "its pointer area: 4 dp more on its free sides");
        const Rect r = edgeTab(kBoard, Spot::Right, { 888.f, 36.f, 392.f, 684.f }, none);
        expect(same(r, { 1268.f, 334.f, 12.f, 88.f }), "right: on the right edge: " + str(r));
        expect(same(edgeTabHit(r, Spot::Right), { 1264.f, 330.f, 16.f, 96.f }), "right: grace on its left");
        expect(same(edgeTab(kBoard, Spot::TopLeft, { 0.f, 36.f, 320.f, 60.f }, none), { 0.f, 36.f, 12.f, 88.f }), "kept under the top bar");
        const Screen s{ 0.f, 36.f, 1280.f, 720.f };
        expect(edgeTab(s, Spot::BottomLeft, { 0.f, 690.f, 320.f, 30.f }, none).bottom() == 720.f, "kept on the window");
        // off a folded side bar's tab on that edge: moved along the edge, the nearer way
        const std::vector<Clear> bar = { { { 0.f, 330.f, 16.f, 96.f }, Side::Left } };
        const Rect off = edgeTab(kBoard, Spot::TopLeft, { 0.f, 36.f, 320.f, 684.f }, bar);
        expect(same(off, { 0.f, 238.f, 12.f, 88.f }), "off the bar's tab: " + str(off));
        expect(same(edgeTab(kBoard, Spot::Bottom, { 340.f, 420.f, 600.f, 300.f }, none), Rect{}), "the bottom: no tab");
        const Rect bad = edgeTab(kBoard, Spot::Left, { nan, nan, 320.f, 300.f }, none);
        expect(bad.x == bad.x && bad.y == bad.y && bad.w == 12.f, "nan: finite");
    }

    // ---- saved: collapsed and stretched after the spot (a 9th field); older and garbage read as neither ----
    {
        std::vector<Saved> all = { { "people", { 0.f, 36.f, 320.f, 376.f }, true, false, int(Spot::TopLeft), kSavedCollapsed },
                                   { "inventory", { 0.f, 36.f, 392.f, 400.f }, true, false, int(Spot::Right), kSavedStretched },
                                   { "chat", { 16.f, 400.f, 400.f, 250.f }, true, false, 0, kSavedCollapsed } };
        const std::string text = encode(all);
        expect(text == "people 0 36 320 376 1 0 4 1;inventory 0 36 392 400 1 0 2 2;chat 16 400 400 250 1 0;",
               "flags after the spot, only while docked: " + text);
        const auto back = decode(text);
        expect(back.size() == 3 && back[0].flags == kSavedCollapsed && back[1].flags == kSavedStretched && back[2].flags == 0, "round trip");
        expect(decode("people 0 36 320 376 1 0 4 3;")[0].flags == (kSavedCollapsed | kSavedStretched), "both");
        expect(decode("people 0 36 320 376 1 0 4 7;")[0].flags == 0, "unknown bits: neither, its spot kept");
        expect(decode("people 0 36 320 376 1 0 4 7;")[0].spot == int(Spot::TopLeft), "and the spot kept");
        expect(decode("people 0 36 320 376 1 0 4 -1;")[0].flags == 0 && decode("people 0 36 320 376 1 0 4 x;")[0].flags == 0, "garbage: neither");
        expect(decode("people 0 36 320 376 1 0 4;")[0].flags == 0, "a 17a entry: neither");
        expect(decode("people 0 36 320 376 1 0 0 1;")[0].flags == 0, "floating: no flags");
        expect(decode("people 16 52 320 376 1 0 2 1;")[0].flags == kSavedCollapsed,
               "an earlier build's pulled-out edge comes back collapsed to its edge tab");
    }

    // ---- task 17c: two panels at one spot as tabs (rule 8.7, decision 3) ----
    {
        // People (1) docked top-left first, Settings (2) after it, Inventory (3) bottom-right, Chat (4) floating
        std::vector<TabMember> all = { { 1, Spot::TopLeft, 1, false }, { 2, Spot::TopLeft, 2, true }, { 3, Spot::BottomRight, 1, true },
                                       { 4, Spot::None, 0, false } };
        expect(tabsAt(all, Spot::TopLeft) == std::vector<int>({ 1, 2 }), "tabs in the order they joined the spot");
        expect(tabsAt(all, Spot::BottomRight) == std::vector<int>({ 3 }), "one panel alone at its spot");
        expect(tabsAt(all, Spot::None).empty(), "floating panels are no tabs");
        expect(tabsAt(all, Spot::Left).empty(), "an empty spot");
        expect(frontAt(all, Spot::TopLeft) == 2, "the one marked shown");
        expect(frontAt(all, Spot::Left) == 0, "nobody at an empty spot");
        // none marked (an older saved state): the first in order; two marked: the first of them in order
        all[1].front = false;
        expect(frontAt(all, Spot::TopLeft) == 1, "none marked: the first tab shows");
        all[0].front = all[1].front = true;
        expect(frontAt(all, Spot::TopLeft) == 1, "two marked: the first of them in order");
        // the same order (an earlier build's entries, no order): the opening order (id) decides
        const std::vector<TabMember> tie = { { 7, Spot::Left, 0, false }, { 5, Spot::Left, 0, false } };
        expect(tabsAt(tie, Spot::Left) == std::vector<int>({ 5, 7 }), "no order: by id");
        expect(frontAt(tie, Spot::Left) == 5, "no order, none marked: the first by id");

        // the tab shown after the shown one leaves (closed, dragged out): the next, else the one before
        expect(nextFront({ 1, 2, 3 }, 1) == 2, "the first leaves: the second shows");
        expect(nextFront({ 1, 2, 3 }, 2) == 3, "the middle leaves: the next shows");
        expect(nextFront({ 1, 2, 3 }, 3) == 2, "the last leaves: the one before shows");
        expect(nextFront({ 1 }, 1) == 0, "the only one leaves: nobody");
        expect(nextFront({ 1, 2 }, 9) == 1, "not one of them: the first");
        expect(nextFront({}, 1) == 0, "no tabs: nobody");

        // the order a panel joining takes: after every order at the spot (open or saved)
        expect(joinOrder({}) == 1, "the first at a spot: 1");
        expect(joinOrder({ 1, 4, 2 }) == 5, "after the largest");
        expect(joinOrder({ 0, -3 }) == 1, "garbage orders count as none");
        expect(joinOrder({ kTabOrderMax }) == kTabOrderMax, "capped");

        // the size a group takes when a panel joins: the spot's, grown to the newcomer's minimum
        DockSize g = joinSize({ 320.f, 376.f, false }, 240.f, 160.f);
        expect(g.w == 320.f && g.h == 376.f && !g.stretched, "the spot's size when it fits the newcomer");
        g = joinSize({ 260.f, 150.f, true }, 300.f, 200.f);
        expect(g.w == 300.f && g.h == 200.f && g.stretched, "grown to the newcomer's minimum, the stretch kept");
        g = joinSize({ nan, inf, false }, 240.f, 160.f);
        expect(g.w == 240.f && g.h == 160.f, "nan: the minimum");

        // the hint names the tab case and the panels at the spot
        expect(tabHintText(true, { "People" }) == "Let go to add as a tab beside People", "one panel there");
        expect(tabHintText(true, { "People", "Settings" }) == "Let go to add as a tab beside People and Settings", "two");
        expect(tabHintText(true, { "People", "Settings", "Chat" }) == "Let go to add as a tab beside People, Settings and Chat", "three");
        expect(tabHintText(false, { "People" }) == "No room to add as a tab beside People", "no room");
        expect(tabHintText(true, {}) == "Let go to add as a tab", "no names");
    }

    // ---- task 17c fix round 1: tab labels: two instances of one kind are told apart by their number ----
    {
        expect(tabLabels({ "People", "Inventory" }, { "people", "inventory" }) == std::vector<std::string>({ "People", "Inventory" }),
               "different titles: as they are");
        expect(tabLabels({ "Inventory", "Inventory" }, { "inventory", "inventory.2" }) == std::vector<std::string>({ "Inventory", "Inventory 2" }),
               "the same title: the later instance's number");
        expect(tabLabels({ "Inventory", "Inventory", "People" }, { "inventory.3", "inventory.2", "people" }) ==
                   std::vector<std::string>({ "Inventory 3", "Inventory 2", "People" }),
               "both numbered instances");
        expect(tabLabels({ "Chat", "Chat" }, { "chat", "chat" }) == std::vector<std::string>({ "Chat", "Chat" }), "no number: as they are");
        expect(tabLabels({ "A" }, {}) == std::vector<std::string>({ "A" }), "missing keys: as they are");
    }

    // ---- task 17c: saved placement: the tab order and the shown tab after the flags (10th, 11th fields) ----
    {
        std::vector<Saved> all = { { "people", { 0.f, 36.f, 320.f, 376.f }, true, false, int(Spot::TopLeft), 0, 1, false },
                                   { "inventory", { 0.f, 36.f, 320.f, 376.f }, true, false, int(Spot::TopLeft), kSavedCollapsed, 2, true },
                                   { "chat", { 16.f, 400.f, 400.f, 250.f }, true, false, 0, 0, 3, true },
                                   { "people.2", { 0.f, 36.f, 320.f, 376.f }, true, false, int(Spot::Left), kSavedStretched, 0, false } };
        const std::string text = encode(all);
        expect(text == "people 0 36 320 376 1 0 4 0 1 0;inventory 0 36 320 376 1 0 4 1 2 1;chat 16 400 400 250 1 0;people.2 0 36 320 376 1 0 1 2;",
               "flags written (0 too) when an order follows; order and shown only while docked: " + text);
        const auto back = decode(text);
        expect(back.size() == 4, "round trip: four");
        expect(back[0].order == 1 && !back[0].front && back[0].flags == 0, "round trip: people");
        expect(back[1].order == 2 && back[1].front && back[1].flags == kSavedCollapsed, "round trip: inventory");
        expect(back[2].order == 0 && !back[2].front && back[2].spot == 0, "round trip: chat floats");
        expect(back[3].order == 0 && back[3].flags == kSavedStretched, "round trip: no order");
        // older strings: no order, none shown
        expect(decode("people 0 36 320 376 1 0 4;")[0].order == 0, "a 17a entry: no order");
        expect(decode("people 0 36 320 376 1 0 4 1;")[0].order == 0 && !decode("people 0 36 320 376 1 0 4 1;")[0].front, "a 17b entry: none");
        expect(decode("people 16 52 320 376 1 0 2 1;")[0].order == 0, "an earlier build's edge and pulled-out flag: no order");
        expect(decode("people 16 52 320 376 1 0;")[0].order == 0, "a floating entry: no order");
        // garbage: no order, not shown, the rest kept
        const auto junk = decode("people 0 36 320 376 1 0 4 1 x 1;");
        expect(junk.size() == 1 && junk[0].order == 0 && !junk[0].front && junk[0].flags == kSavedCollapsed && junk[0].spot == 4,
               "a garbage order: none, its spot and flags kept");
        expect(decode("people 0 36 320 376 1 0 4 0 -2 1;")[0].order == 0, "a negative order: none");
        expect(decode("people 0 36 320 376 1 0 4 0 1000000 1;")[0].order == 0, "an order past the cap: none");
        expect(!decode("people 0 36 320 376 1 0 4 0 2 7;")[0].front, "shown other than 1: not shown");
        expect(decode("people 0 36 320 376 1 0 4 0 2 7;")[0].order == 2, "and its order kept");
        expect(decode("people 0 36 320 376 1 0 0 0 2 1;")[0].order == 0, "floating: no order");
        expect(decode("people 0 36 320 376 1 0 4 9 2 1;")[0].order == 2 && decode("people 0 36 320 376 1 0 4 9 2 1;")[0].flags == 0,
               "unknown flags: none, the order kept");
        // an older build reads the new strings: its fields as before (17b's decode reads 9, 17a's 8, main's 7)
        {
            char key[65] = {};
            int  x, y, w, h, open, mini, spot = 0, flags = 0;
            const int n = std::sscanf("inventory 0 36 320 376 1 0 4 1 2 1", " %64s %d %d %d %d %d %d %d %d", key, &x, &y, &w, &h, &open, &mini,
                                      &spot, &flags);
            expect(n == 9 && spot == 4 && flags == kSavedCollapsed && w == 320, "a 17b build reads its spot and flags");
        }
    }

    if (!gFailures)
        std::printf("ok\n");
    return gFailures ? 1 : 0;
}
