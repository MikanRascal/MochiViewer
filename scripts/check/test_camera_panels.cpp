// Tests for indra/newview/sscamerapanels.h: panels from camera mode's own Menu (#703, decision 9.3,
// boards 11 / 11b). Built and run by scripts/check/checks/camera_panels.py.
#include "sscamerapanels.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

using namespace sscampanel;

static bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }
static bool same(const Rect& a, const Rect& b) { return near(a.x, b.x) && near(a.y, b.y) && near(a.w, b.w) && near(a.h, b.h); }
static bool inside(const Rect& r, const Rect& band)
{
    return r.x >= band.x - 0.01f && r.y >= band.y - 0.01f && r.right() <= band.right() + 0.01f && r.bottom() <= band.bottom() + 0.01f;
}

int main()
{
    // ---- the Menu's rows: Inventory first; no Photo Studio row; Chat only once the maintainer's chat is ready
    {
        Avail a;
        a.kitPanels = true;
        auto rows = menuRows(a);
        CHECK(rows.size() == 1);
        CHECK(rows[0].panel == Panel::Inventory && !rows[0].off && rows[0].why == Why::None);
        CHECK(!kChatReady); // the slot is kept, not listed (decision 9.3: "when the maintainer's chat is ready")
        a.chatReady = true;
        rows = menuRows(a);
        CHECK(rows.size() == 2 && rows[0].panel == Panel::Inventory && rows[1].panel == Panel::Chat);
        // no kit panels (the classic interface, or the native windows off): greyed, saying why (rule 6.2)
        Avail c;
        c.kitPanels = false;
        rows = menuRows(c);
        CHECK(rows.size() == 1 && rows[0].off && rows[0].why == Why::NoPanels);
        // RLVa @showinv: greyed, saying why; never opened
        Avail r;
        r.kitPanels = true;
        r.inventory = false;
        rows = menuRows(r);
        CHECK(rows.size() == 1 && rows[0].off && rows[0].why == Why::Blocked);
        CHECK(!allowed(r, Panel::Inventory) && allowed(a, Panel::Inventory) && !allowed(c, Panel::Inventory));
        // listed kinds: the native windows camera mode shows (others wait hidden)
        CHECK(std::strcmp(kindOf(Panel::Inventory), "inventory") == 0);
        CHECK(listedKind("inventory", false) && !listedKind("chat", false) && listedKind("chat", true));
        CHECK(!listedKind("people", true) && !listedKind("", true) && !listedKind("photo_studio", true));
        CHECK(instanceOf("inventory") == 0 && instanceOf("inventory.2") == 1 && instanceOf("inventory.x") == 0);
        float mw = 0.f, mh = 0.f;
        minSize("inventory", mw, mh);
        CHECK(mw == 280.f && mh == 260.f);
    }

    // ---- the band (decision 9.3: under the top row, above the strip, or above the bar while Controls is closed)
    {
        Layout l;
        l.W = 1280.f;
        l.H = 720.f;
        l.controlsOpen = true;
        Rect b = band(l);
        CHECK(near(b.y, 70.f) && near(b.bottom(), 720.f - 198.f) && near(b.x, 0.f) && near(b.w, 1280.f)); // board 11b: 70 .. 522
        l.controlsOpen = false;
        b = band(l);
        CHECK(near(b.y, 70.f) && near(b.bottom(), 620.f)); // above the camera bar (as the rail)
        l.barAway = true;
        l.controlsOpen = true;
        b = band(l);
        CHECK(near(b.bottom(), 620.f)); // the bar out of the frame: no strip either
        // the bar at the top edge: under the bar (and the strip and hints), above the bottom corner marks
        l.barAway = false;
        l.barTop = true;
        b = band(l);
        CHECK(near(b.y, 198.f) && near(b.bottom(), 720.f - 56.f));
        l.controlsOpen = false;
        b = band(l);
        CHECK(near(b.y, 100.f));
        // garbage sizes: an empty band, never nan
        Layout g;
        g.W = std::numeric_limits<float>::quiet_NaN();
        g.H = 720.f;
        b = band(g);
        CHECK(b.w == 0.f && b.h == 0.f && b.x == 0.f && b.y == 0.f);
        g.W = 300.f;
        g.H = 100.f; // smaller than the margins
        b = band(g);
        CHECK(b.h >= 0.f && b.w >= 0.f && std::isfinite(b.y));
    }

    // ---- the default home: on the side the rail is not on, 36 dp in, the band's height (board 11b frame 4)
    {
        Layout l;
        l.W = 1280.f;
        l.H = 720.f;
        l.controlsOpen = true;
        l.railRight = true;
        const Rect b = band(l);
        Rect h = home(l, 0);
        CHECK(same(h, Rect{ 36.f, 70.f, 300.f, 452.f }));
        l.railRight = false;
        h = home(l, 0);
        CHECK(same(h, Rect{ 1280.f - 36.f - 300.f, 70.f, 300.f, 452.f }));
        CHECK(inside(h, b));
        // a second window of the kind: stepped in, still in the band
        l.railRight = true;
        const Rect h2 = home(l, 1);
        CHECK(h2.x > 36.f && h2.y > 70.f && inside(h2, b));
        // a narrow window: kept in the band
        l.W = 320.f;
        h = home(l, 0);
        CHECK(inside(h, band(l)) && h.w > 0.f);
    }

    // ---- clamping and dragging: a drag stops at the band's edges; the size never exceeds it
    {
        Layout l;
        l.W = 1280.f;
        l.H = 720.f;
        l.controlsOpen = true;
        const Rect b = band(l);
        Rect r = clampTo(Rect{ -50.f, 10.f, 300.f, 452.f }, b, 280.f, 260.f);
        CHECK(same(r, Rect{ 0.f, 70.f, 300.f, 452.f }));
        r = clampTo(Rect{ 1200.f, 600.f, 300.f, 600.f }, b, 280.f, 260.f);
        CHECK(inside(r, b) && near(r.h, 452.f) && near(r.right(), 1280.f));
        // too small: grown to the minimum (but never past the band)
        r = clampTo(Rect{ 100.f, 100.f, 10.f, 10.f }, b, 280.f, 260.f);
        CHECK(near(r.w, 280.f) && near(r.h, 260.f));
        // nan anywhere: the home instead (a caller's guard), never nan out
        r = clampTo(Rect{ std::numeric_limits<float>::quiet_NaN(), 100.f, 300.f, 300.f }, b, 280.f, 260.f);
        CHECK(std::isfinite(r.x) && inside(r, b));
        // moves
        const Rect start{ 36.f, 70.f, 300.f, 452.f };
        r = moved(start, 100.f, 0.f, b, 280.f, 260.f);
        CHECK(same(r, Rect{ 136.f, 70.f, 300.f, 452.f }));
        r = moved(start, -500.f, -500.f, b, 280.f, 260.f);
        CHECK(same(r, Rect{ 0.f, 70.f, 300.f, 452.f })); // stops at the band's top-left
        r = moved(start, 5000.f, 5000.f, b, 280.f, 260.f);
        CHECK(near(r.right(), 1280.f) && near(r.bottom(), 522.f));
        // resizes: from the bottom-right, not past the band, not under the minimum
        r = resized(start, 100.f, 100.f, b, 280.f, 260.f);
        CHECK(near(r.x, 36.f) && near(r.y, 70.f) && near(r.w, 400.f) && near(r.h, 452.f));
        r = resized(start, -500.f, -500.f, b, 280.f, 260.f);
        CHECK(near(r.w, 280.f) && near(r.h, 260.f) && near(r.x, 36.f));
        r = moved(start, std::numeric_limits<float>::infinity(), 0.f, b, 280.f, 260.f);
        CHECK(std::isfinite(r.x) && inside(r, b));
    }

    // ---- camera mode's own places: saved apart from play's, garbage loads nothing
    {
        std::vector<Place> p;
        upsert(p, "inventory", Rect{ 36.f, 70.f, 300.f, 452.f });
        upsert(p, "inventory.2", Rect{ 400.f, 90.f, 320.f, 300.f });
        upsert(p, "inventory", Rect{ 50.f, 80.f, 310.f, 400.f });
        CHECK(p.size() == 2);
        const std::string s = encode(p);
        const std::vector<Place> q = decode(s);
        CHECK(q.size() == 2 && find(q, "inventory") && same(*find(q, "inventory"), Rect{ 50.f, 80.f, 310.f, 400.f }));
        CHECK(find(q, "inventory.2") && !find(q, "people"));
        erase(p, "inventory");
        CHECK(p.size() == 1 && !find(p, "inventory"));
        // garbage: dropped, the rest kept; a whole garbage string loads nothing
        CHECK(decode("").empty());
        CHECK(decode("nonsense").empty());
        CHECK(decode("inventory:1,2,3").empty());
        CHECK(decode("inventory:a,b,c,d").empty());
        CHECK(decode("inventory:1,2,-3,4").empty());   // no size
        CHECK(decode("inventory:nan,2,3,4").empty());
        CHECK(decode("inventory:1e30,2,3,4").empty());
        CHECK(decode("Bad Key:1,2,3,4").empty());
        const std::vector<Place> m = decode("inventory:1,2,300,400;junk;inventory.2:5,6,300,400");
        CHECK(m.size() == 2 && find(m, "inventory") && find(m, "inventory.2"));
    }

    // ---- play's layout comes back: camera placements never become play's (rule 2.8)
    {
        Session s;
        // Inventory open in play at A; another kind is not tracked
        const Rect A{ 900.f, 56.f, 360.f, 560.f };
        s.enter({ { "inventory", A } });
        CHECK(s.tracked("inventory") && s.openInPlay("inventory"));
        // shown in camera mode (at its camera place): play's rect is the one kept
        s.shown("inventory", Rect{ 36.f, 70.f, 300.f, 452.f });
        CHECK(s.isShown("inventory"));
        // closed in camera mode: hidden only (it is play's window)
        CHECK(s.close("inventory") == Close::Hide);
        CHECK(!s.isShown("inventory") && s.tracked("inventory"));
        // a second window opened in camera mode, its play place C (where the framework put it)
        const Rect C{ 880.f, 80.f, 360.f, 560.f };
        s.shown("inventory.2", C);
        CHECK(!s.openInPlay("inventory.2"));
        const std::vector<LeaveAct> acts = s.leave();
        CHECK(acts.size() == 2);
        bool sawA = false, sawC = false;
        for (const LeaveAct& a : acts)
        {
            if (a.key == "inventory")
            {
                sawA = true;
                CHECK(!a.close && same(a.play, A)); // back where play had it, open
            }
            if (a.key == "inventory.2")
            {
                sawC = true;
                CHECK(a.close && same(a.play, C)); // its play place, then closed
            }
        }
        CHECK(sawA && sawC);
        CHECK(!s.tracked("inventory") && s.leave().empty());
        // opened and closed in camera mode: closed at its play place
        s.enter({});
        s.shown("inventory", C);
        Rect play;
        CHECK(s.close("inventory", &play) == Close::Close && same(play, C));
        CHECK(!s.tracked("inventory"));
        // shown twice: the first play place stays
        s.shown("inventory", C);
        s.shown("inventory", Rect{ 36.f, 70.f, 300.f, 452.f });
        CHECK(s.close("inventory", &play) == Close::Close && same(play, C));
    }

    // ---- Esc: popover, field, panel, mode (rule 2.7)
    {
        CHECK(escape(true, true, true) == Esc::Popup);
        CHECK(escape(false, true, true) == Esc::Field);
        CHECK(escape(false, false, true) == Esc::Panel);
        CHECK(escape(false, false, false) == Esc::Mode);
    }

    // ---- the stream keeps clear of a panel on its side, moving to its inner edge (decision 9.3)
    {
        const float W = 1280.f;
        std::vector<Rect> none;
        CHECK(near(streamInset(false, none, W, 300.f, 522.f), 36.f));
        std::vector<Rect> left{ Rect{ 36.f, 70.f, 300.f, 452.f } };
        CHECK(near(streamInset(false, left, W, 300.f, 522.f), 336.f + 12.f));
        CHECK(near(streamInset(true, left, W, 300.f, 522.f), 36.f)); // the stream on the right: the left panel is not in its way
        std::vector<Rect> right{ Rect{ W - 36.f - 300.f, 70.f, 300.f, 452.f } };
        CHECK(near(streamInset(true, right, W, 300.f, 522.f), 36.f + 300.f + 12.f));
        // above the stream's lines: not in its way
        std::vector<Rect> high{ Rect{ 36.f, 70.f, 300.f, 150.f } };
        CHECK(near(streamInset(false, high, W, 300.f, 522.f), 36.f));
        std::vector<Rect> bad{ Rect{ std::numeric_limits<float>::quiet_NaN(), 70.f, 300.f, 452.f } };
        CHECK(near(streamInset(false, bad, W, 300.f, 522.f), 36.f));
    }

    // ---- the panel's "where it lives" menu in camera mode: docking greyed with its reason, Float ticked, classic greyed
    {
        const std::vector<WhereRow> rows = whereRows("inventory", "not in camera mode", "Back to its first place");
        bool sawFloat = false, sawReset = false, sawClassic = false;
        int docks = 0;
        for (const WhereRow& r : rows)
        {
            if (r.choice == sswhere::Choice::DockLeft || r.choice == sswhere::Choice::DockRight || r.choice == sswhere::Choice::DockBottom)
            {
                ++docks;
                CHECK(r.off && r.label.find("(not in camera mode)") != std::string::npos && !r.on);
            }
            if (r.choice == sswhere::Choice::Float)
            {
                sawFloat = true;
                CHECK(r.on && r.check && !r.off);
            }
            if (r.choice == sswhere::Choice::ResetPlace)
            {
                sawReset = true;
                CHECK(!r.off && r.label == "Back to its first place");
            }
            if (r.choice == sswhere::Choice::Classic)
            {
                sawClassic = true;
                CHECK(r.off && r.lineAbove && r.label.find("(not in camera mode)") != std::string::npos);
            }
        }
        CHECK(docks == 3 && sawFloat && sawReset && sawClassic);
        CHECK(rows.back().choice == sswhere::Choice::Classic); // classic last (rule 1.3)
        CHECK(runs(sswhere::Choice::ResetPlace) && runs(sswhere::Choice::Float) && !runs(sswhere::Choice::DockLeft)
              && !runs(sswhere::Choice::Classic));
    }


    // ---- a press's release (fix round 1): a move or a resize that ends normally swallows nothing after it
    {
        Presses p;
        p.dragStart();
        CHECK(p.dragging());
        CHECK(p.dragRelease());          // its own release: the panel's
        CHECK(!p.dragging());
        CHECK(!p.releaseLeft());         // the next release anywhere (the AF point, the shutter) is not swallowed
        // cancelled by a right press or Esc while the left is held: that left's release is swallowed, once
        p.dragStart();
        p.dragCancel();
        CHECK(!p.dragging());
        CHECK(p.releaseLeft());
        CHECK(!p.releaseLeft());
        // a press on the panel's body / close / more: its release is the panel's, once
        p.pressLeft();
        CHECK(p.releaseLeft());
        CHECK(!p.releaseLeft());
        p.swallowNextLeft();
        CHECK(p.releaseLeft() && !p.releaseLeft());
        // a press on a row whose item the drag tool took: the release is the drop's, not the panel's
        p.pressLeft();
        p.handedToDragTool();
        CHECK(!p.releaseLeft());
    }
    // ---- a click on the header is not a move: camera mode's place is stored only past the slop
    {
        const Rect r0{ 36.f, 70.f, 300.f, 452.f };
        CHECK(!movedPast(r0, r0, 3.f));
        CHECK(!movedPast(r0, Rect{ 38.f, 71.f, 300.f, 452.f }, 3.f));
        CHECK(movedPast(r0, Rect{ 40.f, 70.f, 300.f, 452.f }, 3.f));
        CHECK(movedPast(r0, Rect{ 36.f, 70.f, 310.f, 452.f }, 3.f)); // a resize
        CHECK(!movedPast(r0, Rect{ std::numeric_limits<float>::quiet_NaN(), 70.f, 300.f, 452.f }, 3.f));
    }
    // ---- front-most panel by raise order (Esc closes it)
    {
        Raises z;
        CHECK(z.front({ "inventory", "inventory.2" }).empty() == false);
        z.raise("inventory.2");
        z.raise("inventory");
        CHECK(z.front({ "inventory", "inventory.2" }) == "inventory");
        z.raise("inventory.2");
        CHECK(z.front({ "inventory", "inventory.2" }) == "inventory.2");
        CHECK(z.front({ "inventory" }) == "inventory");
        CHECK(z.front({}).empty());
    }

    // ---- play's window state (merge with tasks 17b / 17c): docked panels are borrowed (their group, spot, tab
    // order, shown tab, collapse and stretch untouched), floating ones float wanting no spot; all goes back as it was
    {
        Frame hidden;                 // a hidden tab of a collapsed, stretched group at the left edge
        hidden.spot      = 1;
        hidden.want      = 1;
        hidden.flt       = Rect{ 0.f, 40.f, 320.f, 500.f };
        hidden.rect      = Rect{ 0.f, 40.f, 320.f, 680.f };
        hidden.dock      = hidden.rect;
        hidden.open      = hidden.rect;
        hidden.collapsed = true;
        hidden.stretch   = true;
        hidden.minimised = true;
        hidden.order     = 2;
        hidden.front     = false;
        const Taken t = take(hidden);
        CHECK(t.how == Take::Borrow);
        CHECK(t.f.borrowed && !t.f.minimised);                   // shown, unfolded, out of its spot for a while
        CHECK(t.f.spot == 1 && t.f.want == 1 && t.f.order == 2 && !t.f.front && t.f.collapsed && t.f.stretch);
        CHECK(same(t.f.flt, hidden.flt) && same(t.f.open, hidden.open));
        CHECK(back(hidden) == Back::AtSpot);                     // back into its group, at its place
        CHECK(sameFrame(hidden, hidden) && !sameFrame(hidden, t.f));

        Frame floating;               // floating for lack of room: it wants a spot
        floating.spot = 0;
        floating.want = 2;
        floating.rect = Rect{ 400.f, 60.f, 360.f, 560.f };
        floating.order = 1;
        const Taken f = take(floating);
        CHECK(f.how == Take::Float && f.f.want == 0 && f.f.spot == 0 && !f.f.borrowed); // relayout never docks it here
        CHECK(back(floating) == Back::Rect);

        Frame out = hidden;           // docked but out beside its pin in play: put back where it was shown
        out.borrowed = true;
        CHECK(back(out) == Back::Rect);

        // a window camera mode opened (it joined its saved spot as it opened): closed as if it never opened --
        // floating, wanting that spot at its own size, not the tab showing there (closing it hands no tab on)
        Frame opened = hidden;
        opened.front     = true;
        opened.collapsed = false;
        const Frame closed = closedState(opened);
        CHECK(closed.spot == 0 && closed.want == 1 && !closed.front && !closed.borrowed);
        CHECK(same(closed.rect, opened.flt) && closed.order == 2);
        Frame plain = floating;
        plain.want = 0;
        CHECK(sameFrame(closedState(plain), plain));
    }

    // ---- fix round 2: play's layout book. Chat opened from camera mode's Menu joins Inventory's spot (Inventory
    // docked there, stretched, the tab showing, Chat closed in play): on leaving, Inventory gets its frame back, and
    // Chat, opened here, is not in the book (it closes)
    {
        Frame inv;
        inv.spot    = 1;
        inv.want    = 1;
        inv.flt     = Rect{ 0.f, 40.f, 320.f, 500.f };
        inv.rect    = Rect{ 0.f, 40.f, 320.f, 680.f };
        inv.dock    = inv.rect;
        inv.stretch = true;
        inv.front   = true;
        inv.order   = 1;
        Frame folded = inv;
        folded.spot = 2;
        folded.want = 2;
        folded.minimised = true;
        PlayBook book;
        book.enter({ { "inventory", inv }, { "people", folded } });
        CHECK(book.find("inventory") && !book.find("chat"));
        // the join: Inventory resized to the spot's joined size, unstretched, no longer the tab showing; Chat there
        Frame joined   = inv;
        joined.flt     = Rect{ 0.f, 40.f, 360.f, 560.f };
        joined.stretch = false;
        joined.front   = false;
        Frame chat     = inv;
        chat.order     = 2;
        // a relayout during a window resize unfolded People and moved its tab mark
        Frame unfolded     = folded;
        unfolded.minimised = false;
        unfolded.front     = false;
        const std::vector<std::string> back = book.toRestore({ { "inventory", joined }, { "chat", chat }, { "people", unfolded } });
        CHECK(back.size() == 2);
        CHECK(std::find(back.begin(), back.end(), "inventory") != back.end() && std::find(back.begin(), back.end(), "people") != back.end());
        CHECK(sameFrame(*book.find("inventory"), inv) && sameFrame(*book.find("people"), folded));
        CHECK(book.toRestore({ { "inventory", inv }, { "people", folded } }).empty());
    }
    // ---- fix round 2: the app loses focus mid-move (Alt+Tab): the move ends, and no later release is swallowed
    {
        Presses p;
        p.dragStart();
        p.lost();
        CHECK(!p.dragging() && !p.releaseLeft());
        p.pressLeft();
        p.lost();
        CHECK(!p.releaseLeft());
    }

    if (failures)
        std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
