// #703 Tests for the stream's rules (indra/newview/sschatstream.h): the lines (cap, fade, the pause in
// place and its count of new lines, bursts folded into "x N"), pointing with its short grace, where the
// stream sits beside the Chat panel (decision 6.6), the moved place and its drag, and the online line's
// text. Camera mode's chat line uses the same Stream (test_camera_chat.cpp keeps its behaviour).
#include "sschatstream.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>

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
bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }
} // namespace

int main()
{
    using namespace ssstream;

    // ---- the lines: the newest five, oldest first, fading over the last second of about 15 s ----
    {
        Stream s;
        for (std::uint64_t i = 1; i <= 7; ++i)
            s.add(i);
        auto v = s.shown();
        expect(v.size() == kMaxLines, "lines: at most five");
        expect(v.front().id == 3 && v.back().id == 7, "lines: the newest, oldest first");
        expect(v.front().count == 1, "lines: a line said once has no count");
        s.tick(kLife - kFade / 2, false);
        v = s.shown();
        expect(v.size() == kMaxLines && near(v[0].alpha, 0.5f), "fade: half way through its last second");
        s.tick(kFade, false);
        expect(s.shown().empty(), "fade: gone after about 15 s");
        expect(std::fabs(kLife - 15.0) < 1e-9, "fade: the life is 15 s (decision 6.6)");
    }

    // ---- bursts: a repeat folds into its line ("x N"), in its place, its life renewed ----
    {
        Stream s;
        s.add(1, "pip\nWOOOO");
        s.add(2, "juniper\nyour loft looks lovely");
        s.tick(4.0, false);
        s.add(3, "pip\nWOOOO");
        s.add(4, "pip\nWOOOO");
        auto v = s.shown();
        expect(v.size() == 2, "fold: two repeats make no new line");
        expect(v[0].id == 1 && v[0].count == 3, "fold: the first line counts three, in its place");
        expect(v[1].id == 2 && v[1].count == 1, "fold: the line after it stays after it");
        s.tick(kLife - 1.0, false); // the second line was 4 s older: gone; the burst's life was renewed
        v = s.shown();
        expect(v.size() == 1 && v[0].id == 1, "fold: a repeat renews its line's life");
        s.tick(kFoldSec + 0.5, false);
        s.add(5, "pip\nWOOOO");
        v = s.shown();
        expect(!v.empty() && v.back().id == 5 && v.back().count == 1, "fold: a repeat after the burst is a new line");
        Stream t;
        t.add(1);
        t.add(2);
        expect(t.shown().size() == 2, "fold: lines without a key never fold (camera mode)");
        t.add(3, "a\nhi");
        t.add(4, "b\nhi");
        expect(t.shown().size() == 4, "fold: another sender's same words are a new line");
        expect(foldLabel(1).empty(), "fold label: none for one");
        expect(foldLabel(6) == "\xC3\x97 6", "fold label: the board's \"x 6\"");
    }

    // ---- the pause in place: nothing fades, moves or comes in; the pill counts the new lines ----
    {
        Stream s;
        s.add(1, "a\none");
        s.add(2, "b\ntwo");
        s.hold(true);
        s.tick(100.0, true);
        auto v = s.shown();
        expect(v.size() == 2 && near(v[0].alpha, 1.f), "pause: nothing fades while pointed at");
        s.add(3, "c\nthree");
        s.add(4, "c\nthree"); // a repeat while waiting folds among the waiting
        s.add(5, "a\none");   // a repeat of a shown line waits too: the shown line does not change
        v = s.shown();
        expect(v.size() == 2 && v[0].count == 1, "pause: what shows does not change");
        expect(s.waiting() == 2, "pause: the pill counts the new lines (a burst is one line)");
        s.hold(false);
        expect(s.waiting() == 0, "pause: let go, nothing waits");
        v = s.shown();
        expect(v.size() == 4 && v[2].id == 3 && v[2].count == 2 && v[3].id == 5, "pause: the waiting lines come in, in order");
        s.tick(kLife - 0.5, false);
        expect(s.shown().size() == 4, "pause: the held lines kept the life they had left");
        Stream w;
        w.hold(true);
        for (std::uint64_t i = 1; i <= 40; ++i)
            w.add(i);
        expect(w.waiting() == 40, "pause: the count goes past what can show");
        w.hold(false);
        expect(w.shown().size() == kMaxLines && w.shown().back().id == 40, "pause: then the newest five show");
        Stream c;
        c.add(1);
        c.hold(true);
        c.clear();
        expect(c.shown().empty() && c.waiting() == 0, "clear: nothing shows, nothing waits (the panel shows Nearby chat)");
    }
    {
        Stream e;
        e.add(1);
        e.add(2);
        e.tick(3.0, false);
        e.erase([](std::uint64_t id) { return id == 1; });
        const auto v = e.shown();
        expect(v.size() == 1 && v[0].id == 2, "erase: only the lines it names go");
        e.hold(true);
        e.add(3);
        e.erase([](std::uint64_t id) { return id == 3; });
        expect(e.waiting() == 0 && e.shown().size() == 1, "erase: a waiting line goes, and so does its count");
        e.hold(false);
        expect(e.shown().size() == 1 && e.shown()[0].id == 2, "erase: the rest keep their place");
    }

    // ---- pointing: held at once, let go a moment after the pointer left (the gaps between lines) ----
    {
        Pointing p;
        expect(!p.update(false, 0.0), "pointing: not held at rest");
        expect(p.update(true, 1.0), "pointing: held at once");
        expect(p.update(false, 1.1), "pointing: still held just after it left");
        expect(p.update(true, 1.2), "pointing: back on it");
        expect(p.update(false, 1.3) && !p.update(false, 1.3 + kLetGoSec + 0.01), "pointing: let go after the grace");
        expect(!p.update(false, std::numeric_limits<double>::quiet_NaN()), "pointing: a broken clock lets go");
    }

    // ---- opacity as a style value: steps of 1/20, never "nan" ----
    expect(alphaText(1.f) == "1", "alpha: full is 1");
    expect(alphaText(0.5f) == "0.50", "alpha: half");
    expect(alphaText(0.f) == "0.00" && alphaText(-1.f) == "0.00", "alpha: none");
    expect(alphaText(std::numeric_limits<float>::quiet_NaN()) == "0.00", "alpha: NaN is none, never \"nan\"");
    expect(alphaText(0.99f) == "1", "alpha: rounds to its step");

    // ---- new log lines ----
    expect(newCount(10, 12, 50) == 2 && newCount(12, 10, 50) == 0 && newCount(0, 500, 200) == kMaxLines, "newCount: the camera's rule");
    expect(newCount(0, 500, 200, 200) == 200, "newCount: at most what the log keeps");

    // ---- where it sits: following the Chat panel (decision 6.6), on a 1280 x 720 window ----
    {
        const Area a{ 1280.f, 720.f, 44.f };
        Spot p = follow(a, Dock::Closed, Box{}, false);
        expect(near(p.x, 24.f) && near(p.y, 48.f) && !p.right && !p.top, "place: nothing known: 24 dp in, 48 dp above the bottom edge");
        const Box def{ 24.f, 720.f - 48.f - 288.f, 428.f, 288.f }; // the Chat panel's first place (board 7a)
        p = follow(a, Dock::Closed, def, true);
        expect(near(p.x, 24.f) && near(p.y, 48.f) && !p.right && !p.top, "place: closed: in the panel's place, bottom-left");
        p = follow(a, Dock::Floating, def, true);
        expect(near(p.x, 464.f) && near(p.y, 48.f) && !p.right && !p.top, "place: the first panel: to its right, level with its bottom (board 7a)");
        const Box left{ 0.f, 100.f, 400.f, 500.f };
        p = follow(a, Dock::Left, left, true);
        expect(near(p.x, 412.f) && near(p.y, 120.f) && !p.right, "place: docked left: its inner edge, level with its bottom");
        const Box right{ 880.f, 100.f, 400.f, 500.f };
        p = follow(a, Dock::Right, right, true);
        expect(p.right && near(p.x, 412.f) && near(p.y, 120.f), "place: docked right: its inner edge from the right, level with its bottom");
        p = follow(a, Dock::Floating, Box{ 856.f, 300.f, 400.f, 300.f }, true);
        expect(p.right && near(p.x, 436.f), "place: floating at the right edge: beside it on its left");
        const Box bottom{ 0.f, 480.f, 1280.f, 240.f };
        p = follow(a, Dock::Bottom, bottom, true);
        expect(near(p.x, 24.f) && near(p.y, 252.f) && !p.top, "place: docked at the bottom: above it");
        const Box top{ 300.f, 44.f, 600.f, 260.f };
        p = follow(a, Dock::Top, top, true);
        expect(p.top && near(p.y, 316.f) && near(p.x, 300.f), "place: docked at the top: below it");
        p = follow(a, Dock::Floating, Box{ 400.f, 300.f, 400.f, 300.f }, true);
        expect(near(p.x, 400.f) && near(p.y, 432.f) && !p.top, "place: floating in the middle: above it");
        p = follow(a, Dock::Floating, Box{ 400.f, 60.f, 400.f, 300.f }, true);
        expect(p.top && near(p.y, 372.f) && near(p.x, 400.f), "place: floating with no room above: below it");
        p = follow(Area{ 600.f, 720.f, 44.f }, Dock::Left, Box{ 0.f, 300.f, 400.f, 300.f }, true);
        expect(!p.right && near(p.x, 24.f) && near(p.y, 432.f), "place: no room beside: above it, 24 dp in at least");
        const float nan = std::numeric_limits<float>::quiet_NaN();
        p = follow(a, Dock::Floating, Box{ nan, 0.f, 10.f, 10.f }, true);
        expect(near(p.x, 24.f) && near(p.y, 48.f), "place: a broken rect: the first place");
        p = follow(a, Dock::Closed, Box{ 5000.f, -900.f, 428.f, 288.f }, true);
        expect(p.x >= 0.f && p.x <= 1280.f - kKeepDp && p.y >= 0.f && p.y <= 720.f - kKeepDp, "place: kept on the window");
    }

    // ---- moved by its grip: saved per account; garbage follows the panel and is left alone ----
    {
        Moved m;
        expect(parseMoved("120 300", m) && near(m.x, 120.f) && near(m.y, 300.f), "moved: read");
        expect(!parseMoved("", m), "moved: empty follows the panel");
        expect(!parseMoved("abc", m) && !parseMoved("nan 3", m) && !parseMoved("12", m) && !parseMoved("1e9 5", m) && !parseMoved("-5 10", m),
               "moved: garbage follows the panel");
        expect(!parseMoved("12 30 junk", m), "moved: trailing junk follows the panel");
        expect(formatMoved({ 120.4f, 299.6f }) == "120 300", "moved: written in whole dp");
        const Area a{ 1280.f, 720.f, 44.f };
        Spot p = at(a, Moved{ 120.f, 300.f });
        expect(near(p.x, 120.f) && near(p.y, 300.f) && !p.right && !p.top, "moved: where it was put");
        p = at(Area{ 800.f, 600.f, 44.f }, Moved{ 1200.f, 900.f });
        expect(near(p.x, 800.f - kKeepDp) && near(p.y, 600.f - kKeepDp), "moved: a smaller window keeps it on screen");
    }

    // ---- the drag: past 3 dp it moves; up is a larger bottom ----
    {
        Drag d;
        d.press(100.f, 500.f, Spot{ 24.f, 48.f, false, false }, Area{ 1280.f, 720.f, 44.f });
        expect(!d.move(101.f, 501.f) && !d.dragging, "drag: not under 3 dp");
        expect(d.move(200.f, 400.f) && d.dragging, "drag: starts past 3 dp");
        Moved m = d.at(Area{ 1280.f, 720.f, 44.f });
        expect(near(m.x, 124.f) && near(m.y, 148.f), "drag: follows the pointer");
        d.move(-500.f, 2000.f);
        m = d.at(Area{ 1280.f, 720.f, 44.f });
        expect(near(m.x, 0.f) && near(m.y, 0.f), "drag: kept on the window");
        d.move(std::numeric_limits<float>::quiet_NaN(), 3.f);
        m = d.at(Area{ 1280.f, 720.f, 44.f });
        expect(near(m.x, 0.f) && near(m.y, 0.f), "drag: a broken pointer moves nothing");
        Drag r; // from a stream on the right or below a panel: the place it showed at, as left and bottom
        r.press(900.f, 300.f, Spot{ 412.f, 120.f, true, false }, Area{ 1280.f, 720.f, 44.f }, 300.f, 100.f);
        r.move(910.f, 300.f);
        m = r.at(Area{ 1280.f, 720.f, 44.f });
        expect(near(m.x, 1280.f - 412.f - 300.f + 10.f) && near(m.y, 120.f), "drag: a right-anchored stream starts where it showed");
    }

    // ---- review fixes: the whole stream on the window, the online line when classic would show it, the backlog ----
    {
        const Area a{ 1280.f, 720.f, 44.f };
        Spot p = at(a, Moved{ 100.f, 700.f }, 130.f);
        expect(near(p.y, 590.f), "moved: its whole height stays on the window (not only 48 dp)");
        p = at(a, Moved{ 100.f, 300.f }, 130.f);
        expect(near(p.y, 300.f), "moved: room enough, where it was put");
        p = at(Area{ 800.f, 100.f, 44.f }, Moved{ 10.f, 50.f }, 400.f);
        expect(near(p.y, 0.f), "moved: taller than the window: its bottom on the bottom edge");
        Drag d;
        d.press(100.f, 600.f, Spot{ 24.f, 48.f, false, false }, a);
        d.move(100.f, -400.f); // dragged far up
        Moved m = d.at(a, 130.f);
        expect(near(m.y, 590.f), "drag: kept with its whole height on the window");
        p = follow(a, Dock::Floating, Box{ 400.f, 200.f, 400.f, 300.f }, true, 300.f);
        expect(near(p.y, 420.f), "place: following, its whole height on the window too");
        // the online line: a chat line always; a toast's only once the startup toast showed and not in Do Not Disturb
        expect(presenceShown(false, true, false, true), "online: the chat line shows whatever the toast's state");
        expect(presenceShown(true, false, true, false), "online: the toast's reason, after login, not in Do Not Disturb");
        expect(!presenceShown(true, false, false, false), "online: friends already online at login: no line (the toast was held)");
        expect(!presenceShown(true, false, true, true), "online: Do Not Disturb: no line (the toast was held)");
        expect(!presenceShown(false, false, true, false), "online: neither: no line");
        // the backlog: skipped only when play was away, never for a long frame (a slow teleport)
        expect(skipBacklog(false, true, false, false), "backlog: before the first sync, what was said stays in the panel");
        expect(skipBacklog(true, false, false, false), "backlog: not in world");
        expect(skipBacklog(true, true, true, false), "backlog: a panel shows Nearby chat");
        expect(skipBacklog(true, true, false, true), "backlog: play was away (camera mode, Video Studio, hidden)");
        expect(!skipBacklog(true, true, false, false), "backlog: otherwise every line comes in (a hitch loses nothing)");
    }

    // ---- the online line (sentence case) ----
    expect(presenceText("Aria Moonbeam", true) == "Aria Moonbeam is online", "online: \"X is online\"");
    expect(presenceText("Aria Moonbeam", false) == "Aria Moonbeam is offline", "online: \"X is offline\"");
    expect(presenceText("", true).empty(), "online: no name, no line");

    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
