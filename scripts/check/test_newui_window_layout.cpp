// #703 Tests for the new interface's window geometry (indra/newview/ssnewuiwindowlayout.h): clamp on
// screen, snapping to screen and window edges, the saved-state string, z order, the bottom pin bar's fold (peek, keep, grip).
#include "ssnewuiwindowlayout.h"
#include "ssnewuihistoryscroll.h"

#include <cstdio>

namespace
{
int gFailures = 0;
void expect(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        ++gFailures;
    }
}
bool near1(float a, float b) { return std::fabs(a - b) < 0.51f; }
} // namespace

int main()
{
    using namespace sswin;
    const Screen screen{ 0, 24, 1920, 1080 };

    // The bounded history scrollbar: newest at bottom, oldest at top. Pointer delta
    // is LLView Y-up; reaching either track endpoint cannot overscroll the source.
    {
        const auto newest = historyThumb(500, 0, 15.f);
        const auto oldest = historyThumb(500, 499, 15.f);
        expect(newest.height == 8.f && newest.top == 92.f, "history: minimum-size thumb at newest");
        expect(oldest.top == 0.f, "history: oldest at track top");
        expect(historyDragBack(0, 200.f, 200.f, newest, 500) == 499, "history: drag upward to oldest, bounded");
        expect(historyDragBack(499, -200.f, 200.f, oldest, 500) == 0, "history: drag downward to newest, bounded");
        expect(historyDragBack(123, 0.f, 200.f, newest, 500) == 123, "history: zero drag retains offset");
        expect(historyThumb(0, 0, 15.f).height == 0 && historyThumb(1, 0, .5f).height == 0, "history: empty and single never divide by zero");
        expect(historyThumb(10, 0, 15.f).height == 0, "history: no scrollbar when everything fits");
        expect(historyDragBack(9999, 10.f, 0.f, newest, 500) == 499, "history: zero-height track clamps invalid offset");
        for (size_t i = 1; i < 500; ++i)
            expect(historyThumb(500, i, 15.f).top <= historyThumb(500, i - 1, 15.f).top, "history: thumb position monotonic");
    }

    // Resize targets remain reachable above any bottom-row control, at non-zero origins.
    expect(resizeCorner({100,200,340,480},435,675), "resize: bottom right corner");
    expect(!resizeCorner({100,200,340,480},410,675), "resize: does not steal the neighbouring row");
    expect(!resizeCorner({100,200,340,480},445,675), "resize: outside window is never captured");
    {
        std::array<Rect,64> pieces{}; pieces[0]={0,0,100,100}; size_t count=1;
        expect(excludeOverlay(pieces,count,{25,25,50,50}), "embedded map subtraction bounded");
        float area=0;
        for(size_t i=0;i<count;++i) { area+=pieces[i].w*pieces[i].h;
            expect(pieces[i].right()<=25 || pieces[i].x>=75 || pieces[i].bottom()<=25 || pieces[i].y>=75,
                   "embedded map never paints through foreground"); }
        expect(count==4 && near1(area,7500), "embedded map preserves all exposed area");
        expect(excludeOverlay(pieces,count,{-10,-10,120,120}) && count==0, "fully obscured map draws nothing");
        pieces.fill({0,0,100,100}); count=64;
        expect(!excludeOverlay(pieces,count,{25,25,50,50}) && count==0, "fragment capacity fails closed");
    }

    // ---- clamp ----
    // A folded window (its header alone) is kept on the screen by its header (task 17b; clampGrab since round 5): it may sit at the
    // bottom edge however tall it unfolds, so an undocked folded panel keeps its header under the pointer.
    {
        Rect r = clampGrab({ 100, 1036, 400, 300 }, 200, 120, 44, screen);
        expect(r.y == 1036 && r.h == 300, "folded at the bottom: its header stays there");
        r = clampGrab({ 100, 1060, 400, 300 }, 200, 120, 44, screen);
        expect(r.y == 1036, "its header on the screen");
        r = clampGrab({ 100, 0, 400, 300 }, 200, 120, 44, screen);
        expect(r.y == 24, "under the top");
        r = clampGrab({ 100, 500, 50, 50 }, 200, 120, 44, screen);
        expect(r.w == 200 && r.h == 120, "its size still at least the minimum");
    }
    {
        Rect r = clampToScreen({ -50, -50, 400, 300 }, 200, 120, screen);
        expect(r.x == 0 && r.y == 24, "clamp: a window off the top-left comes back on screen (below the menu bar)");
        r = clampToScreen({ 1800, 1000, 400, 300 }, 200, 120, screen);
        expect(r.right() == 1920 && r.bottom() == 1080, "clamp: a window off the bottom-right comes back on screen");
        r = clampToScreen({ 10, 30, 50, 40 }, 200, 120, screen);
        expect(r.w == 200 && r.h == 120, "clamp: never smaller than the minimum");
        r = clampToScreen({ 0, 0, 5000, 5000 }, 200, 120, screen);
        expect(r.w == 1920 && r.h == 1056 && r.x == 0 && r.y == 24, "clamp: never larger than the screen");
        const Screen tiny{ 0, 0, 150, 100 };
        r = clampToScreen({ 0, 0, 400, 300 }, 200, 120, tiny);
        expect(r.w == 150 && r.h == 100, "clamp: the screen wins over the minimum when smaller (UI scale up, small window)");
        // A smaller screen (UI scale raised): the same saved rect lands inside it.
        const Screen small{ 0, 24, 1280, 720 };
        r = clampToScreen({ 1500, 900, 400, 300 }, 200, 120, small);
        expect(r.right() <= 1280 && r.bottom() <= 720, "clamp: a saved rect from a larger screen stays on the smaller one");
    }

    // ---- off the screen by a grab strip (the maintainer's review, round 5) ----
    // A window may be pushed mostly off any edge: its full header height and at least kGrabDp of its header's
    // width stay on the screen (beside the more and close buttons when it hangs off the left), never above the
    // top (the top bar's band). The same rule keeps classic floaters (llgrab, y up there).
    {
        const float head = 44.f, keepL = llgrab::kGrabDp, keepR = llgrab::kGrabDp + llgrab::kHeadButtonsDp;
        Rect r = clampGrab({ -280, 400, 400, 300 }, 200, 120, head, screen);
        expect(r.x == -280 && r.y == 400, "grab: a window mostly off the left stays where it was put");
        r = clampGrab({ -390, 400, 400, 300 }, 200, 120, head, screen);
        expect(r.right() == keepR, "grab: off the left, the buttons and a grab strip beside them stay on screen");
        r = clampGrab({ 1900, 400, 400, 300 }, 200, 120, head, screen);
        expect(r.x == 1920 - keepL, "grab: off the right, a grab strip of its header stays on screen");
        r = clampGrab({ 1800, 400, 400, 300 }, 200, 120, head, screen);
        expect(r.x == 1800, "grab: mostly off the right is allowed");
        r = clampGrab({ 500, 1000, 400, 300 }, 200, 120, head, screen);
        expect(r.y == 1000, "grab: mostly off the bottom is allowed");
        r = clampGrab({ 500, 1070, 400, 300 }, 200, 120, head, screen);
        expect(r.y == 1080 - head, "grab: off the bottom, the full header height stays on screen");
        r = clampGrab({ 500, -100, 400, 300 }, 200, 120, head, screen);
        expect(r.y == 24, "grab: never above the top (the top bar's band)");
        r = clampGrab({ -5000, 5000, 400, 300 }, 200, 120, head, screen);
        expect(r.right() == keepR && r.y == 1080 - head, "grab: a saved place far off a corner comes back by its grab strip");
        r = clampGrab({ 10, 30, 50, 40 }, 200, 120, head, screen);
        expect(r.w == 200 && r.h == 120, "grab: never smaller than the minimum");
        r = clampGrab({ 0, 0, 5000, 5000 }, 200, 120, head, screen);
        expect(r.w == 1920 && r.h == 1056, "grab: never larger than the screen");
        // the screen shrinks (window resized, UI scale raised): the same rule, against the new edges
        const Screen small{ 0, 24, 1280, 720 };
        r = clampGrab({ 1500, 900, 400, 300 }, 200, 120, head, small);
        expect(r.x == 1280 - keepL && r.y == 720 - head, "grab: a smaller screen keeps the grab strip on it");
        // a screen narrower than the strip: the left edge wins, nothing undefined
        const Screen tiny{ 0, 0, 60, 50 };
        r = clampGrab({ 100, 100, 400, 300 }, 200, 120, head, tiny);
        expect(r.x <= 60 && r.right() >= 0 && r.y >= 0 && r.y <= 50, "grab: a tiny screen still shows part of the header");
        // one axis, as classic uses it (y up: its top kept under the area's top, its header above the bottom)
        expect(llgrab::keepAxis(-500.f, 400.f, 0.f, 1000.f, 48.f, 110.f) == 110.f - 400.f, "grab axis: off the start");
        expect(llgrab::keepAxis(990.f, 400.f, 0.f, 1000.f, 48.f, 110.f) == 952.f, "grab axis: off the end");
        expect(llgrab::keepAxis(300.f, 400.f, 0.f, 1000.f, 48.f, 110.f) == 300.f, "grab axis: inside, unchanged");
        expect(llgrab::keepAxis(300.f, 20.f, 0.f, 1000.f, 48.f, 110.f) == 300.f, "grab axis: shorter than the strip");
        expect(llgrab::keepAxis(-50.f, 20.f, 0.f, 1000.f, 48.f, 110.f) == 0.f, "grab axis: shorter than the strip stays whole");
        expect(llgrab::keepAxis(5.f, 400.f, 0.f, 30.f, 48.f, 110.f) == 0.f, "grab axis: an area narrower than the strip: its start");
    }

    // ---- snapping to the screen ----
    {
        Rect r = snapMove({ 7, 400, 300, 200 }, {}, screen);
        expect(r.x == 0, "snap: left edge within 10 dp of the screen edge lands on it");
        r = snapMove({ 1925 - 300 - 8, 400, 300, 200 }, {}, screen);
        expect(near1(r.right(), 1920), "snap: right edge lands on the screen's right edge");
        r = snapMove({ 30, 400, 300, 200 }, {}, screen);
        expect(r.x == 30, "snap: no snap farther than 10 dp");
        r = snapMove({ 500, 30, 300, 200 }, {}, screen);
        expect(r.y == 24, "snap: top edge lands under the menu bar");
    }

    // ---- snapping to windows ----
    {
        const std::vector<Rect> others = { { 100, 100, 300, 400 } };
        Rect r = snapMove({ 405, 150, 200, 200 }, others, screen);
        expect(r.x == 400, "snap: left edge against another window's right edge");
        r = snapMove({ 106, 505, 200, 100 }, others, screen);
        expect(r.x == 100 && r.y == 500, "snap: under another window, left edges lined up");
        r = snapMove({ 405, 900, 200, 100 }, others, screen);
        expect(r.x == 405, "snap: a window far away on the other axis does not attract");
        r = snapResize({ 420, 100, 296, 200 }, { { 720, 100, 200, 200 } }, screen);
        expect(r.right() == 720, "snap: a resized right edge lands on the neighbour's left edge");
        r = snapResize({ 10, 30, 300, 1046 }, {}, screen);
        expect(near1(r.bottom(), 1080), "snap: a resized bottom edge lands on the screen's bottom");
    }

    // ---- cascade ----
    {
        const std::vector<Rect> open = { { 100, 100, 300, 300 }, { 128, 128, 300, 300 } };
        Rect r = cascade({ 100, 100, 300, 300 }, open, 28, screen);
        expect(r.x == 156 && r.y == 156, "cascade: a second instance opens down-right of the first ones");
    }

    // ---- persistence ----
    {
        std::vector<Saved> all = { { "chat", { 10, 40, 420, 380 }, true, false },
                                   { "inventory", { 900, 60, 360, 600 }, false, true },
                                   { "bad key", { 1, 1, 1, 1 }, true, false } };
        const std::string text = encode(all);
        expect(text.find("bad key") == std::string::npos, "persist: a key with a space is never written");
        std::vector<Saved> back = decode(text);
        expect(back.size() == 2, "persist: both valid windows read back");
        expect(back.size() == 2 && back[0].key == "chat" && back[0].rect == Rect{ 10, 40, 420, 380 } && back[0].open && !back[0].minimised,
               "persist: chat's rect and open state round-trip");
        expect(back.size() == 2 && back[1].key == "inventory" && !back[1].open && back[1].minimised,
               "persist: inventory's closed + minimised state round-trips");
        back = decode("chat 1 2 3;junk;people 5 6 300 200 1 0;people 7 8 310 210 0 0;inventory 0 0 -5 10 1 0");
        expect(back.size() == 1 && back[0].key == "people" && back[0].rect.x == 7 && !back[0].open,
               "persist: bad entries are skipped, the later entry for a key wins");
        upsert(back, { "people", { 1, 2, 300, 300 }, true, false });
        upsert(back, { "chat", { 3, 4, 300, 300 }, true, false });
        expect(back.size() == 2 && back[0].rect.x == 1 && back[1].key == "chat", "persist: upsert replaces or appends");
        expect(decode("").empty(), "persist: an empty setting is no windows");
    }

    // ---- z order ----
    {
        std::vector<int> order = { 1, 2, 3 };
        raise(order, 1);
        expect(order == std::vector<int>({ 2, 3, 1 }), "z: raising moves a window to the front (end)");
        raise(order, 7);
        expect(order.back() == 7 && order.size() == 4, "z: a new window goes to the front");
    }

    // ---- the bottom pin bar's fold (PullUp, decision 2, board 5b): a 150 ms rest on the tab brings it
    //      out (peeking), it folds 300 ms after the pointer leaves, a click on the tab keeps it ----
    {
        auto tab = [](bool over) { PullUpIn in; in.overTab = over; return in; };
        auto bar = [](bool over) { PullUpIn in; in.overBar = over; return in; };
        PullUp p;
        expect(p.restSec == 0.15 && p.graceSec == 0.3, "fold: 150 ms rest, 300 ms grace");
        expect(!p.update(PullUpIn{}, 0.0) && !p.open, "fold: folded while not pointed at");
        PullUpView v = p.view(true);
        expect(!v.bar && v.tab && !v.grip && !v.peek, "fold: folded is the tab alone");
        expect(!p.update(tab(true), 1.0) && !p.open && p.pending(), "fold: the pointer arriving on the tab starts the rest");
        expect(!p.update(tab(true), 1.1) && !p.open, "fold: not out before 150 ms");
        expect(p.update(tab(true), 1.15) && p.open, "fold: out after a 150 ms rest");
        v = p.view(true);
        expect(v.bar && v.tab && v.peek && !v.grip, "fold: peeking: the bar beside its tab, no grip");
        expect(!p.update(bar(true), 1.3) && p.open && !p.pending(), "fold: the pointer on the bar keeps it out");
        expect(!p.update(PullUpIn{}, 1.4) && p.open && p.pending(), "fold: leaving starts the grace time");
        expect(!p.update(bar(true), 1.6) && p.open && !p.pending(), "fold: back within 300 ms: still out");
        p.update(PullUpIn{}, 2.0);
        expect(!p.update(PullUpIn{}, 2.29) && p.open, "fold: still out before 300 ms");
        expect(p.update(PullUpIn{}, 2.3) && !p.open, "fold: folds 300 ms after the pointer left");

        PullUp pass;
        pass.update(tab(true), 0.0);
        pass.update(PullUpIn{}, 0.1);
        expect(!pass.update(tab(true), 0.2) && !pass.open, "fold: a pointer passing the tab starts the rest again");
        expect(!pass.update(tab(true), 0.3) && !pass.open, "fold: ... and does not open it before its own 150 ms");

        PullUp busy;
        PullUpIn down = tab(true);
        down.buttonDown = true;
        busy.update(down, 0.0);
        expect(!busy.update(down, 1.0) && !busy.open, "fold: no peek while a mouse button is held (rule 2.5)");
        PullUpIn look = tab(true);
        look.mouselook = true;
        busy.update(look, 2.0);
        expect(!busy.update(look, 3.0) && !busy.open, "fold: no peek in mouselook (rule 2.5)");

        // Kept open (a click on the tab, Keep this bar open): out without pointing, never folds by itself.
        PullUp kept;
        PullUpIn k;
        k.kept = true;
        expect(kept.update(k, 0.0) && kept.open, "keep: out at once, without a rest");
        expect(!kept.update(k, 60.0) && kept.open && !kept.pending(), "keep: never folds by itself (rule 2.6)");
        v = kept.view(true);
        expect(v.bar && !v.tab && !v.peek && !v.grip, "keep: the bar at its place, no tab, no grip at rest");
        k.overBar = true;
        kept.update(k, 61.0);
        v = kept.view(true);
        expect(v.grip, "keep: the grip while the pointer is on the bar");
        k.buttonDown = true;
        kept.update(k, 61.1);
        expect(!kept.view(true).grip, "keep: no grip while a mouse button is held");
        // The grip folds it at once, pointer or not.
        k = PullUpIn{};
        k.overBar = true;
        kept.fold();
        expect(!kept.open && !kept.pending(), "keep: the grip folds it at once");
        expect(!kept.update(k, 62.0) && !kept.open, "keep: folded, the pointer where the bar was does not bring it back");

        // A held pin (Speak) or a menu from the bar keeps it out (rule 2.5).
        PullUp held;
        held.update(tab(true), 0.0);
        held.update(tab(true), 0.2);
        PullUpIn h;
        h.held = true;
        expect(!held.update(h, 0.5) && !held.update(h, 5.0) && held.open, "hold: a held pin keeps the peeking bar out");
        PullUpIn m;
        m.menu = true;
        expect(!held.update(m, 6.0) && !held.update(m, 9.0) && held.open, "hold: a menu from the bar keeps it out");
        held.update(PullUpIn{}, 10.0);
        expect(held.update(PullUpIn{}, 10.3) && !held.open, "hold: let go and away: folds after the grace time");

        // Clicked while peeking: kept, at its own place, the tab gone.
        PullUp click;
        click.update(tab(true), 0.0);
        click.update(tab(true), 0.2);
        PullUpIn c = tab(true);
        c.kept = true;
        click.update(c, 0.3);
        v = click.view(true);
        expect(click.open && v.bar && !v.peek && !v.tab, "keep: a click on the tab of a peeking bar keeps it, the tab goes");
        expect(!click.view(false).bar && !click.view(false).tab, "fold: not in world (or no pins): nothing");
    }
    // ---- auto-hide bars (UINewAutoHideBars) ----
    {
        PullUp p;
        expect(p.autoHide, "auto-hide: on by default");
        PullUp off;
        off.autoHide = false;
        expect(off.update(PullUpIn{}, 0.0) && off.open, "auto-hide off: out at rest, no pointing needed");
        expect(!off.update(PullUpIn{}, 5.0) && off.open && !off.pending(), "auto-hide off: the pointer away never folds it");
        PullUpIn over;
        over.overBar = true;
        off.update(over, 5.1);
        PullUpView v = off.view(true);
        expect(v.bar && !v.tab && !v.grip && !v.peek, "auto-hide off: the bar, no tab, no grip (nothing folds)");
        v = off.view(false);
        expect(!v.bar && !v.tab && !v.grip, "auto-hide off, not in world: nothing");

        // Switched back on at runtime: not kept, the pointer away, it folds after the grace time;
        // kept (the stored flag left as it was), it stays.
        off.autoHide = true;
        expect(!off.update(PullUpIn{}, 6.0) && off.open && off.pending(), "auto-hide back on: the grace time first");
        expect(off.update(PullUpIn{}, 6.3) && !off.open, "auto-hide back on, not kept: folds after the grace time");
        expect(off.view(true).tab, "auto-hide back on: the tab again");
        PullUp keptOff;
        keptOff.autoHide = false;
        PullUpIn k;
        k.kept = true;
        keptOff.update(k, 0.0);
        keptOff.autoHide = true;
        expect(!keptOff.update(k, 1.0) && keptOff.open && !keptOff.view(true).peek, "auto-hide back on, kept: stays out at its place");
    }

    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("newui window layout: all tests pass\n");
    return 0;
}
