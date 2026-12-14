// #703 Tests for the bottom pin bar's pure rules (indra/newview/ssnewuipinbar.h; decision 2, boards
// 1, 1b and 5b): the default pins and the first start's seed from customised classic toolbars, the
// saved string (round trip, garbage gives the defaults and is left alone), unpinning, the hold of
// Speak, the bar's and the tab's place in each state, what the Stand up pill rides on, and the
// first-login hint. Built and run by scripts/check/checks/newui_pinbar.py.
#include "ssnewuipinbar.h"
#include "ssnewuipindrag.h"

#include <cstdio>
#include <cmath>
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
bool same(float a, float b) { return std::fabs(a - b) < 0.001f; }
} // namespace

int main()
{
    using namespace sspin;
    using Ids = std::vector<std::string>;

    // ---- defaults: Speak, Inventory, Appearance and Snapshot at the bottom, icon and name, Fit to content ----
    {
        const Pins d = defaults();
        expect(d.at(Edge::Bottom).ids == Ids({ "command:speak", "command:inventory", "command:appearance", "command:snapshot" }),
               "defaults: the four pins in the board's order");
        expect(d.at(Edge::Left).ids.empty() && d.at(Edge::Right).ids.empty() && d.at(Edge::Top).ids.empty(),
               "defaults: the side edges empty (the top bar's own pins are UINewTopPins)");
        expect(d.at(Edge::Bottom).names && d.at(Edge::Bottom).style == Style::Fit, "defaults: bottom bar with names, Fit to content");
        expect(!d.at(Edge::Left).names && d.at(Edge::Left).style == Style::Fit, "defaults: side bars icons only, Fit to content");
        expect(commandName("command:speak") == "speak" && commandName("window:x").empty() && commandName("command:").empty(),
               "ids: the command a pin runs");
    }

    // ---- the first start: customised classic toolbars, edge for edge ----
    {
        expect(seed(nullptr) == defaults(), "seed: no customised toolbars: the defaults");
        Seed empty;
        expect(seed(&empty) == defaults(), "seed: customised but empty toolbars: the defaults");
        Seed c;
        c.bottom = { "chat", "speak", "map" };
        c.left   = { "build", "chat" }; // chat already at the bottom: its first place stays
        c.right  = { "search" };
        c.top    = { "preferences" };
        const Pins p = seed(&c);
        expect(p.at(Edge::Bottom).ids == Ids({ "command:chat", "command:speak", "command:map" }), "seed: the bottom toolbar's buttons at the bottom");
        expect(p.at(Edge::Left).ids == Ids({ "command:build" }), "seed: the left toolbar's on the left, a duplicate keeps its first place");
        expect(p.at(Edge::Right).ids == Ids({ "command:search" }), "seed: the right toolbar's on the right");
        expect(p.at(Edge::Top).ids == Ids({ "command:preferences" }), "seed: the top toolbar's kept for the top bar (task 10)");
        Seed classic; // the classic default toolbars (app_settings/toolbars.xml)
        classic.bottom = { "chat", "speak", "people" };
        classic.left   = { "avatar", "appearance", "inventory", "lightbox", "quick_prefs" };
        Seed same = classic;
        expect(!customised(same, classic), "customised: the classic defaults as they came: not customised");
        same.left = { "appearance", "inventory", "lightbox", "quick_prefs" };
        expect(!customised(same, classic), "customised: defaults minus avatar (a first login with outfits): not customised");
        same.left = { "avatar", "appearance", "inventory" };
        expect(!customised(same, classic), "customised: an older defaults subset (no lightbox / quick_prefs): not customised");
        same = classic;
        same.bottom = { "speak", "chat", "people" };
        expect(!customised(same, classic), "customised: defaults reordered on their own edge: not customised");
        same = classic;
        same.right = { "map" };
        expect(customised(same, classic), "customised: a button that is not a default added: customised");
        same = classic;
        same.left.erase(same.left.begin() + 2); // inventory
        same.bottom.push_back("inventory");
        expect(customised(same, classic), "customised: a default moved to another edge: customised");
        expect(!customised(same, Seed{}), "customised: the classic defaults unreadable: never (the four defaults)");
        Seed sides;
        sides.left  = { "build" };
        sides.right = { "map" };
        sides.top   = { "search" };
        const Pins sp = seed(&sides);
        expect(sp.at(Edge::Bottom).ids.empty() && sp.at(Edge::Left).ids == Ids({ "command:build" }) &&
                   sp.at(Edge::Right).ids == Ids({ "command:map" }),
               "seed: no bottom toolbar: edge for edge, each bar shows its own (the side bars are drawn)");
    }

    // ---- the saved string ----
    {
        Pins p = defaults();
        p.at(Edge::Left).ids = { "command:build", "menu:World/Odd, name|here%" };
        p.at(Edge::Left).style = Style::None;
        p.at(Edge::Right).names = true;
        const std::string text = encode(p);
        Pins back;
        expect(decode(text, back) && back == p, "saved: round trip, escapes and switches included");
        Pins keep = defaults();
        keep.at(Edge::Left).ids = { "command:x" };
        const Pins before = keep;
        expect(!decode("", keep) && keep == before, "saved: empty is refused, the pins untouched");
        expect(!decode("garbage", keep) && keep == before, "saved: garbage is refused, the pins untouched");
        expect(!decode(std::string(20000, 'x'), keep) && keep == before, "saved: an oversized string is refused");
        expect(!decode("bars1", keep) && keep == before, "saved: the version alone is refused");
        expect(!decode("bars1|zz/1f/command:x|garbage", keep) && keep == before, "saved: no readable edge is refused");
        expect(load("bars1|nothing", nullptr).from == Source::Defaults, "load: no readable edge: the defaults, the data left alone");
        Pins emptied = defaults();
        emptied.at(Edge::Bottom).ids.clear();
        expect(decode(encode(emptied), keep) && keep.at(Edge::Bottom).ids.empty(), "saved: an emptied bar (all edges written) reads");
        keep = before;
        Pins t;
        expect(decode("bars1|b/1f/command:speak,bogus,command:speak,command:inventory|q/1f/command:x|l/zz/command:build", t),
               "saved: a partly readable string reads");
        expect(t.at(Edge::Bottom).ids == Ids({ "command:speak", "command:inventory" }), "saved: invalid and duplicate ids skipped");
        expect(t.at(Edge::Left).ids == Ids({ "command:build" }) && !t.at(Edge::Left).names, "saved: bad switches keep the bar's own");
        Pins many;
        std::string lots = "bars1|b/1f/";
        for (int i = 0; i < 200; ++i)
            lots += (i ? "," : "") + std::string("command:c") + std::to_string(i);
        expect(decode(lots, many) && many.at(Edge::Bottom).ids.size() == size_t(kMaxPinsPerBar), "saved: a bar holds at most kMaxPinsPerBar");
        Pins w;
        expect(decode("bars1|b/1w/command:speak|r/0n/command:map", w) && w.at(Edge::Bottom).style == Style::Full &&
                   w.at(Edge::Right).style == Style::None,
               "saved: the bar styles read");
        expect(decode("bars1|b/1f9/command:speak", w) && w.at(Edge::Bottom).ids == Ids({ "command:speak" }),
               "saved: a newer switch it does not know is skipped, the bar reads");
    }

    // ---- loading: empty seeds (written once), readable loads, garbage gives the defaults and is left alone ----
    {
        Seed c;
        c.bottom = { "map" };
        Loaded l = load("", &c);
        expect(l.from == Source::Seeded && l.write && l.pins.at(Edge::Bottom).ids == Ids({ "command:map" }), "load: empty: seeded and written");
        l = load("", nullptr);
        expect(l.from == Source::Seeded && l.write && l.pins == defaults(), "load: empty, toolbars not customised: the defaults, written");
        Pins mine = defaults();
        mine.at(Edge::Bottom).ids = { "command:map" };
        l = load(encode(mine), &c);
        expect(l.from == Source::Saved && !l.write && l.pins == mine, "load: saved pins as they are");
        l = load("bars9|nonsense", &c);
        expect(l.from == Source::Defaults && !l.write && l.pins == defaults(), "load: unreadable: the defaults, the data left alone");
        Pins none = defaults();
        none.at(Edge::Bottom).ids.clear();
        l = load(encode(none), nullptr);
        expect(l.from == Source::Saved && l.pins.at(Edge::Bottom).ids.empty(), "load: a bar the person emptied stays empty");
    }

    // ---- unpin ----
    {
        Pins p = defaults();
        expect(unpin(p, "command:inventory") && p.at(Edge::Bottom).ids == Ids({ "command:speak", "command:appearance", "command:snapshot" }),
               "unpin: removed, the others keep their order");
        expect(!unpin(p, "command:inventory"), "unpin: not pinned: nothing");
    }

    // ---- Speak is held: the press starts it, any release (or the capture lost, or the bar gone) stops it, once ----
    {
        Hold h;
        Press p = onDown(h, 2, false);
        expect(!p.start && p.stop < 0 && !holding(h), "hold: a pin without a stop function is a click");
        p = onDown(h, 0, true);
        expect(p.start && p.stop < 0 && holding(h), "hold: Speak starts on the press");
        p = onDown(h, 1, true);
        expect(p.start && p.stop == 0, "hold: one held at a time (the first stops)");
        expect(onUpAnywhere(h) == 1 && !holding(h), "hold: any release stops it");
        expect(onUpAnywhere(h) < 0, "hold: ... exactly once");
    }

    // ---- where the bar and its tab sit (dp above the floor: the window's edge, or the top bar at the bottom) ----
    {
        sswin::PullUpView folded;
        folded.tab = true;
        sswin::PullUpView peek;
        peek.bar = peek.tab = peek.peek = true;
        sswin::PullUpView open;
        open.bar = true;
        Place f = place(folded, 0.f);
        expect(!f.bar && f.tab && same(f.tabBottomDp, 0.f), "place: folded: the tab flush with the bottom edge");
        Place k = place(open, 0.f);
        expect(k.bar && !k.tab && same(k.barBottomDp, 4.f) && same(k.barTopDp, 32.f), "place: open: 28 dp, 4 dp above the edge");
        Place pk = place(peek, 0.f);
        expect(pk.bar && pk.tab && same(pk.barBottomDp, 16.f) && same(pk.barTopDp, 44.f),
               "place: peeking: 12 dp further in, beside its tab; its top edge at 44 dp");
        Place up = place(open, 32.f);
        expect(same(up.barBottomDp, 36.f) && same(place(folded, 32.f).tabBottomDp, 32.f), "place: on the top bar when it is at the bottom");
        expect(kTabLongDp == 88.f && kTabDeepDp == 12.f && kGripLongDp == 24.f && kGripThickDp == 3.f && kTabGraceDp == 4.f,
               "place: the tab 88 x 12 dp with its 24 x 3 grip, 4 dp of grace");
        expect(kBarDp == 28.f && kPinDp == 22.f && kIconDp == 15.f, "place: the bar 28 dp, its pins 22 dp, icons 15 dp");
    }

    // ---- the Stand up pill rides on the bar: 8 dp above the folded tab, above the bar while out ----
    {
        sswin::PullUpView folded;
        folded.tab = true;
        sswin::PullUpView peek;
        peek.bar = peek.tab = peek.peek = true;
        sswin::PullUpView open;
        open.bar = true;
        expect(same(ssstand::pillBottomDp(ssstand::edgeDp(standBelow(folded, true, 0.f))), 20.f), "stand: 8 dp above the folded tab (board 1)");
        expect(same(ssstand::pillBottomDp(ssstand::edgeDp(standBelow(open, true, 0.f))), 40.f), "stand: 8 dp above the open bar");
        expect(same(ssstand::pillBottomDp(ssstand::edgeDp(standBelow(peek, true, 0.f))), 52.f), "stand: 8 dp above the peeking bar");
        expect(same(ssstand::pillBottomDp(ssstand::edgeDp(standBelow(sswin::PullUpView{}, false, 0.f))), 8.f),
               "stand: no pins: 8 dp above the edge");
        expect(same(ssstand::pillBottomDp(ssstand::edgeDp(standBelow(folded, true, 32.f))), 52.f), "stand: on the top bar's tab at the bottom");
    }

    // ---- the first-login hint: once, eight seconds, above the tab (and above the pill when it shows) ----
    {
        Hint h;
        expect(!h.update(false, true, false, 0.0), "hint: already shown on this account: never");
        Hint n;
        expect(!n.update(true, false, false, 0.0), "hint: not before the tab shows");
        expect(n.update(true, true, false, 1.0) && n.started(), "hint: the tab shows: it shows (the caller stores that it did)");
        expect(n.update(true, true, false, 8.9), "hint: still there before eight seconds");
        expect(!n.update(true, true, false, 9.0) && n.done, "hint: gone after eight seconds");
        expect(!n.update(true, true, false, 20.0), "hint: once");
        Hint o;
        o.update(true, true, false, 0.0);
        expect(!o.update(true, true, true, 1.0) && o.done, "hint: the bar out: its job is done");
        expect(same(hintBottomDp(standBelow(sswin::PullUpView{ false, true, false, false }, true, 0.f), false), 20.f),
               "hint: 8 dp above the tab");
        expect(same(hintBottomDp(standBelow(sswin::PullUpView{ false, true, false, false }, true, 0.f), true), 56.f),
               "hint: above the Stand up pill when it shows");
        expect(std::strcmp(kHintText, "Your buttons are here. Point at the tab to show them, click to keep them open.") == 0,
               "hint: the decided words");
    }

    // ---- each bar remembers whether it is kept open; Open panel on pointing per pin ----
    {
        Pins p = defaults();
        p.at(Edge::Left).ids  = { "command:build" };
        p.at(Edge::Left).kept = true;
        expect(setPointing(p, "command:inventory", true) && pointing(p, "command:inventory") && !pointing(p, "command:speak"),
               "pointing: switched on for one pin, off for the others (off by default)");
        expect(!setPointing(p, "command:nothere", true), "pointing: only a pinned pin has it");
        Pins back;
        expect(decode(encode(p), back) && back == p && back.at(Edge::Left).kept && !back.at(Edge::Bottom).kept,
               "saved: kept open and Open panel on pointing round trip");
        Pins old;
        expect(decode("bars1|b/1f/command:speak", old) && !old.at(Edge::Bottom).kept && old.pointing.empty(),
               "saved: an older string (no kept switch, no pointing list) reads, nothing kept, nothing on pointing");
        expect(decode("bars1|o//command:speak", old) == false, "saved: the pointing list alone is no readable edge (garbage)");
        expect(decode("bars1|b/1f/command:speak|o//command:speak,command:map", old) && old.pointing == Ids({ "command:speak" }),
               "saved: the pointing list keeps only pinned ids");
        Pins q = p;
        expect(unpin(q, "command:inventory") && !pointing(q, "command:inventory"), "pointing: unpinning drops the switch");
    }

    // ---- move a pin (the menu's Move this pin to; drag in task 11 passes a place) ----
    {
        Pins p = defaults();
        expect(movePin(p, "command:inventory", Edge::Left) && p.at(Edge::Left).ids == Ids({ "command:inventory" }) &&
                   p.at(Edge::Bottom).ids == Ids({ "command:speak", "command:appearance", "command:snapshot" }),
               "move pin: to the end of another edge, gone from its own");
        expect(!movePin(p, "command:inventory", Edge::Left), "move pin: already there: nothing");
        expect(!movePin(p, "command:nothere", Edge::Right), "move pin: not pinned: nothing");
        expect(movePin(p, "command:snapshot", Edge::Left, 0) && p.at(Edge::Left).ids == Ids({ "command:snapshot", "command:inventory" }),
               "move pin: at a place (the drag's seam)");
        expect(movePin(p, "command:speak", Edge::Top) && p.at(Edge::Top).ids == Ids({ "command:speak" }), "move pin: to the top bar");
        Pins full = defaults();
        for (int i = 0; i < kMaxTopPins; ++i)
            full.at(Edge::Top).ids.push_back("menu:m" + std::to_string(i));
        expect(!canMovePin(full, "command:speak", Edge::Top) && !movePin(full, "command:speak", Edge::Top) &&
                   full.at(Edge::Bottom).ids.size() == 4,
               "move pin: the top bar holds at most eight: refused, the pin stays");
        expect(canMovePin(full, "menu:m0", Edge::Right) && movePin(full, "menu:m0", Edge::Right) && full.at(Edge::Top).ids.size() == size_t(kMaxTopPins - 1),
               "move pin: from the top bar to an edge");
        expect(capacity(Edge::Top) == 8 && capacity(Edge::Left) == kMaxPinsPerBar, "capacity: eight on the top bar, 32 on a pin bar");
    }

    // ---- move a bar: to an empty edge with its switches; onto an occupied one its pins appended, that bar's switches kept ----
    {
        Pins p = defaults();
        p.at(Edge::Bottom).style = Style::None;
        expect(canMoveBar(p, Edge::Bottom, Edge::Left) && !canMoveBar(p, Edge::Bottom, Edge::Top) && !canMoveBar(p, Edge::Top, Edge::Left) &&
                   !canMoveBar(p, Edge::Left, Edge::Right) && !canMoveBar(p, Edge::Bottom, Edge::Bottom),
               "move bar: a pin bar with pins to another side or bottom edge (never the top bar, never an empty bar)");
        expect(moveBar(p, Edge::Bottom, Edge::Left) && p.at(Edge::Left).ids.size() == 4 && p.at(Edge::Left).style == Style::None &&
                   p.at(Edge::Left).names && p.at(Edge::Bottom).ids.empty() && p.at(Edge::Bottom).style == Style::Fit,
               "move bar: to an empty edge with its pins and switches; the edge it left back to its own defaults");
        Pins m = defaults();
        m.at(Edge::Right).ids   = { "command:map", "command:build" };
        m.at(Edge::Right).style = Style::Full;
        expect(moveBar(m, Edge::Bottom, Edge::Right) &&
                   m.at(Edge::Right).ids == Ids({ "command:map", "command:build", "command:speak", "command:inventory", "command:appearance",
                                                  "command:snapshot" }) &&
                   m.at(Edge::Right).style == Style::Full && !m.at(Edge::Right).names && m.at(Edge::Bottom).ids.empty(),
               "move bar: onto an occupied edge: appended in order, that bar's switches kept (merge)");
        Pins pt = defaults();
        movePin(pt, "command:speak", Edge::Left);
        setPointing(pt, "command:speak", true);
        moveBar(pt, Edge::Left, Edge::Right);
        expect(pointing(pt, "command:speak"), "move bar: its pins keep Open panel on pointing");
        Pins k = defaults();
        k.at(Edge::Left).ids  = { "command:build" };
        k.at(Edge::Left).kept = true;
        k.at(Edge::Right).ids = { "command:map" };
        moveBar(k, Edge::Left, Edge::Right);
        expect(!k.at(Edge::Left).kept && !k.at(Edge::Right).kept, "move bar: merged: neither edge stays kept open (the target keeps its own)");
        Pins k2 = defaults();
        k2.at(Edge::Left).ids  = { "command:build" };
        k2.at(Edge::Left).kept = true;
        moveBar(k2, Edge::Left, Edge::Right);
        expect(k2.at(Edge::Right).kept && !k2.at(Edge::Left).kept, "move bar: to an empty edge: kept open goes with it, the old edge is not");
    }

    // ---- names switch, bar style, Apply to all bars ----
    {
        Pins p = defaults();
        setNames(p, Edge::Bottom, false);
        setNames(p, Edge::Left, true);
        expect(!p.at(Edge::Bottom).names && p.at(Edge::Left).names, "names: each bar its own switch");
        setStyle(p, Edge::Left, Style::Full);
        expect(p.at(Edge::Left).style == Style::Full && p.at(Edge::Bottom).style == Style::Fit && p.at(Edge::Top).style == Style::Fit,
               "style: one bar only");
        applyToAll(p, Style::None);
        bool all = true;
        for (const Bar& b : p.bars)
            all = all && b.style == Style::None;
        expect(all, "style: Apply to all bars gives every bar, the top bar included, the chosen style");
        expect(empty().at(Edge::Top).names && empty().at(Edge::Top).style == Style::Fit, "style: the top bar starts Fit to content with names");
    }

    // ---- the top bar's pins: UINewTopPins, the classic top toolbar's carried over once ----
    {
        Pins p = defaults();
        p.at(Edge::Top).ids = { "command:search", "command:build" }; // a customised classic top toolbar (the seed)
        p.at(Edge::Left).ids = { "newui:map" };                      // also on the top bar (an older build): the top bar's
        const Ids top = mergeClassicTop(p, { "newui:map", "newui:upload" });
        expect(top == Ids({ "newui:map", "newui:upload", "command:search", "command:build" }) && p.at(Edge::Top).ids.empty(),
               "top: the classic top toolbar's buttons join the top bar's pins once");
        resolveTop(p, top);
        expect(p.at(Edge::Top).ids == Ids({ "newui:upload", "command:search", "command:build" }) && p.at(Edge::Left).ids == Ids({ "newui:map" }),
               "top: the top bar's ids; one place per pin, a pin bar's pin never taken off it (A-I4)");
        Pins s = withoutTopIds(p);
        expect(s.at(Edge::Top).ids.empty() && s.at(Edge::Bottom) == p.at(Edge::Bottom), "top: UINewPins stores the top bar's switches, not its ids");
        Pins f = defaults();
        for (int i = 0; i < 7; ++i)
            f.at(Edge::Top).ids.push_back("command:c" + std::to_string(i));
        const Ids t2 = mergeClassicTop(f, { "newui:map", "newui:upload" });
        expect(t2.size() == size_t(kMaxTopPins) && f.at(Edge::Bottom).ids.size() == 4 + 1 && f.at(Edge::Top).ids.empty(),
               "top: what does not fit on the top bar goes to the bottom bar's end (nothing lost)");
    }

    // ---- the top bar's ids per account (final review A-I4): UINewPins carries them ("tp"); the old
    // global UINewTopPins migrates once, to the first account that loads it; load and poll never take a
    // pin off a pin bar ----
    {
        const Ids defaultsTop = { "newui:map", "newui:upload" };
        Pins      a           = defaults();
        a.at(Edge::Top).ids   = { "newui:map", "command:snapshot" };
        a.at(Edge::Bottom).ids = { "command:speak", "command:inventory" };
        Pins back;
        expect(decode(encodeAccount(a), back) && back.topOwn && back.at(Edge::Top).ids == a.at(Edge::Top).ids && back.at(Edge::Bottom) == a.at(Edge::Bottom),
               "account top: the account's own top bar ids round-trip through UINewPins");
        Pins none = defaults();
        expect(decode(encodeAccount(none), back) && back.topOwn && back.at(Edge::Top).ids.empty(),
               "account top: an emptied top bar is still the account's own (not migrated again)");
        expect(decode(encode(withoutTopIds(a)), back) && !back.topOwn && back.at(Edge::Top).ids.empty(),
               "account top: an older string has no own top bar ids");
        Pins dup;
        expect(decode("bars1|t/1f0/|b/1f0/command:snapshot|tp//newui:map,command:snapshot,newui:map,bogus", dup) && dup.topOwn &&
                   dup.at(Edge::Top).ids == Ids({ "newui:map" }) && dup.at(Edge::Bottom).ids == Ids({ "command:snapshot" }),
               "account top: a saved top id also on a pin bar, a duplicate or garbage is skipped (the pin bar keeps it)");

        AccountTop t = accountTop(back /* not own */, { "newui:map", "command:build" }, false, defaultsTop);
        expect(t.ids == Ids({ "newui:map", "command:build" }) && t.takesGlobal, "account top: the first account takes the old global value");
        t = accountTop(back, { "newui:map", "command:build" }, true, defaultsTop);
        expect(t.ids == defaultsTop && !t.takesGlobal, "account top: a later account without its own gets the defaults, not the global value");
        Pins own = a;
        own.topOwn = true;
        t = accountTop(own, { "newui:map", "command:build" }, false, defaultsTop);
        expect(t.ids == a.at(Edge::Top).ids && !t.takesGlobal, "account top: an account's own top bar ids win, the global value untouched");

        Pins r = defaults();
        Ids  nine;
        for (int i = 0; i < 9; ++i)
            nine.push_back("command:c" + std::to_string(i));
        nine.insert(nine.begin(), "command:snapshot");
        nine.insert(nine.begin(), "command:c0");
        expect(resolveTop(r, nine) && r.at(Edge::Top).ids.size() == size_t(kMaxTopPins) && r.at(Edge::Top).ids.front() == "command:c0" &&
                   r.at(Edge::Bottom).ids.size() == 4,
               "account top: resolveTop keeps the bottom bar's Snapshot, skips duplicates, at most eight");
        expect(!resolveTop(r, r.at(Edge::Top).ids), "account top: nothing changed, false");

        // Two accounts on one computer: A moves Snapshot to the top bar; B logs in and keeps its own.
        Ids  global = defaultsTop;
        bool taken  = false;
        // A logs in (an older UINewPins: Snapshot on the bottom bar)
        Pins acc;
        expect(decode(encode(withoutTopIds(defaults())), acc), "two accounts: A's older string reads");
        t = accountTop(acc, global, taken, defaultsTop);
        taken = taken || t.takesGlobal;
        resolveTop(acc, t.ids);
        expect(movePin(acc, "command:snapshot", Edge::Top), "two accounts: A moves Snapshot to the top bar");
        const std::string savedA = encodeAccount(acc);
        global                   = acc.at(Edge::Top).ids; // the session's mirror
        // B logs in on the same computer (its older UINewPins: Snapshot on its bottom bar)
        Pins b;
        expect(decode(encode(withoutTopIds(defaults())), b), "two accounts: B's older string reads");
        t = accountTop(b, global, taken, defaultsTop);
        resolveTop(b, t.ids);
        expect(b.at(Edge::Top).ids == defaultsTop && pinned(b, "command:snapshot") &&
                   std::find(b.at(Edge::Bottom).ids.begin(), b.at(Edge::Bottom).ids.end(), "command:snapshot") != b.at(Edge::Bottom).ids.end(),
               "two accounts: B keeps Snapshot on its bottom bar and gets the default top bar");
        // a poll that still sees A's global value (before B's mirror was written) takes nothing off B's bars
        resolveTop(b, { "newui:map", "newui:upload", "command:snapshot" });
        expect(std::find(b.at(Edge::Bottom).ids.begin(), b.at(Edge::Bottom).ids.end(), "command:snapshot") != b.at(Edge::Bottom).ids.end(),
               "two accounts: a poll of the global value never takes a pin off B's bars");
        Pins b2;
        expect(decode(encodeAccount(b), b2) && b2.topOwn && b2.at(Edge::Bottom) == b.at(Edge::Bottom), "two accounts: B's own pins saved as they are");
        // A logs in again: its own top bar, Snapshot on it, not on its bottom bar
        Pins a2;
        expect(decode(savedA, a2) && a2.topOwn, "two accounts: A's string has its own top bar");
        t = accountTop(a2, b.at(Edge::Top).ids, taken, defaultsTop);
        resolveTop(a2, t.ids);
        expect(std::find(a2.at(Edge::Top).ids.begin(), a2.at(Edge::Top).ids.end(), "command:snapshot") != a2.at(Edge::Top).ids.end() &&
                   std::find(a2.at(Edge::Bottom).ids.begin(), a2.at(Edge::Bottom).ids.end(), "command:snapshot") == a2.at(Edge::Bottom).ids.end(),
               "two accounts: A's Snapshot is still on its top bar");
    }

    // ---- "more": the last slot lists what does not fit; the Add slot keeps its room ----
    {
        const std::vector<float> w4 = { 80.f, 100.f, 120.f, 100.f };
        Overflow o = overflow(w4, 1000.f, 30.f, 60.f);
        expect(o.shown == 4 && !o.more, "more: everything fits: no more slot");
        o = overflow(w4, 400.f, 30.f, 60.f);
        expect(o.shown == 3 && o.more, "more: 400 dp, the more slot's 30 and the Add slot's 60 kept: three pins, the rest in more");
        o = overflow(w4, 460.f, 30.f, 60.f);
        expect(o.shown == 4 && !o.more, "more: exactly fits with the Add slot: no more");
        o = overflow(w4, 20.f, 30.f, 60.f);
        expect(o.shown == 0 && o.more, "more: no room: every pin in more");
        o = overflow({}, 0.f, 30.f, 60.f);
        expect(o.shown == 0 && !o.more, "more: nothing pinned: nothing");
        o = overflow(w4, std::nanf(""), 30.f, 60.f);
        expect(o.shown == 0 && o.more, "more: an unmeasured length (nan): everything in more, never garbage");
        // in-game round 2: a pin that cannot be measured (built while the bar is folded: no box yet) keeps
        // its last length; it must not grow by the 2 dp gap every frame until all four go to "more"
        float len = 0.f;
        for (int frame = 0; frame < 3600; ++frame)
            len = slotLength(0.f, len, 104.f, 2.f);
        expect(len > 105.9f && len < 106.1f, "slot: unmeasured for a minute (folded at login): the default and its gap, no growth");
        float seen = slotLength(79.f, len, 104.f, 2.f);
        for (int frame = 0; frame < 3600; ++frame)
            seen = slotLength(0.f, seen, 104.f, 2.f);
        expect(seen > 80.9f && seen < 81.1f, "slot: a measured pin keeps its own length while hidden");
        expect(slotLength(std::nanf(""), 0.f, 30.f, 2.f) > 31.9f && slotLength(std::nanf(""), 0.f, 30.f, 2.f) < 32.1f,
               "slot: a garbage measure is the default");
        std::vector<float> peek(4, 0.f);
        for (int frame = 0; frame < 3600; ++frame)
            for (float& w : peek)
                w = slotLength(0.f, w, 104.f, 2.f);
        o = overflow(peek, 2560.f - 16.f - 2.f * (kSideDp + 8.f), 30.f, 64.f);
        expect(o.shown == 4 && !o.more, "more: four pins folded a minute, then peeking on 2560 dp: all on the bar, no more");
        const std::vector<float> side(7, kSidePinDp);
        o = overflow(side, 7 * kSidePinDp + 2 * kSidePadDp, kSidePinDp, kSidePinDp);
        expect(o.shown == 5 && o.more, "more: a side bar one slot short of seven pins and its +: five, the sixth slot is more");
    }

    // ---- the Add slot: only while the pointer is on that bar (rule 2.1) ----
    {
        sswin::PullUpView out;
        out.bar = true;
        sswin::PullUpView folded;
        folded.tab = true;
        sswin::PullUpView peek;
        peek.bar = peek.tab = peek.peek = true;
        expect(!addShown(out, false, 4, Edge::Bottom), "add: at rest: not shown");
        expect(addShown(out, true, 4, Edge::Bottom), "add: the pointer on the open bar: shown");
        expect(addShown(peek, true, 3, Edge::Left), "add: on a peeking bar too (board 5b)");
        expect(!addShown(folded, true, 4, Edge::Bottom), "add: a folded bar (only its tab): not shown");
        expect(!addShown(out, true, 4, Edge::Bottom, false, true), "add: not while a pin or a bar is dragged");
        expect(!addShown(out, true, size_t(kMaxPinsPerBar), Edge::Bottom), "add: a full bar: not shown");
        expect(!addShown(out, true, 2, Edge::Top), "add: the top bar has none");
        // Pointing never changes a bar's size or moves its pins (the owner, 2026-11-29): the slot's place
        // is kept whenever the bar is out, drawn only while shown.
        expect(addKept(out, 4, Edge::Bottom) && !addShown(out, false, 4, Edge::Bottom), "add: an open bar at rest keeps the slot's place, not drawn");
        expect(addKept(out, 4, Edge::Bottom) == addKept(out, 4, Edge::Bottom) && addKept(peek, 3, Edge::Left), "add: kept on a peeking bar too");
        for (bool pointed : { false, true })
            for (bool menu : { false, true })
                for (bool dragging : { false, true })
                    for (const auto& view : { out, peek, folded })
                        expect(!addShown(view, pointed, 4, Edge::Bottom, menu, dragging) || addKept(view, 4, Edge::Bottom),
                               "add: shown only where its place is kept (drawing it never grows the bar)");
        expect(addKept(out, 4, Edge::Left) && addKept(out, 4, Edge::Right), "add: side bars and grids keep it too");
        expect(!addKept(folded, 4, Edge::Bottom), "add: a folded bar keeps no place");
        expect(!addKept(out, size_t(kMaxPinsPerBar), Edge::Bottom), "add: a full bar keeps none");
        expect(!addKept(out, 2, Edge::Top), "add: the top bar keeps none");
    }

    // ---- Open panel on pointing: 150 ms rest on the pin, 300 ms after leaving the pin and the panel, a click keeps it ----
    {
        sswin::PullUp t = pointingTimer();
        expect(same(float(t.restSec), 0.15f) && same(float(t.graceSec), 0.3f), "pointing: the peek's numbers (rule 2.3)");
        sswin::PullUpIn on;
        on.overTab = true; // the pointer on the pin
        t.update(on, 0.0);
        expect(!t.open, "pointing: not at once");
        t.update(on, 0.1);
        expect(!t.open, "pointing: not before 150 ms");
        t.update(on, 0.15);
        expect(t.open, "pointing: open after a 150 ms rest");
        sswin::PullUpIn panel;
        panel.overBar = true; // on the panel
        t.update(panel, 0.5);
        t.update(panel, 2.0);
        expect(t.open, "pointing: stays while the pointer is on the panel");
        t.update(sswin::PullUpIn{}, 2.1);
        t.update(sswin::PullUpIn{}, 2.3);
        expect(t.open, "pointing: still out before 300 ms");
        t.update(sswin::PullUpIn{}, 2.4);
        expect(!t.open, "pointing: goes 300 ms after the pointer left the pin and the panel");
        sswin::PullUpIn used;
        used.menu = true; // in use (rule 2.5)
        t.update(on, 3.0);
        t.update(on, 3.2);
        t.update(used, 4.0);
        expect(t.open, "pointing: never goes while in use");
        sswin::PullUpIn clicked;
        clicked.kept = true;
        t.update(clicked, 5.0);
        t.update(sswin::PullUpIn{}, 9.0);
        expect(t.open, "pointing: a click on the pin keeps it");
    }

    // ---- Open panel on pointing: the panel beside its pin at its own size, against the bar's edge ----
    {
        const sswin::Screen screen{ 0.f, 32.f, 1280.f, 720.f }; // under the top bar
        const sswin::Rect   pin{ 4.f, 340.f, 44.f, 44.f };      // a left bar's pin; the bar's inner edge at 50
        sswin::Rect r = besidePin(Edge::Left, pin, 50.f, 320.f, 400.f, screen);
        expect(same(r.x, 50.f + kBesideGapDp) && same(r.y + r.h * 0.5f, 362.f) && same(r.w, 320.f) && same(r.h, 400.f),
               "beside: a left bar's pin: right of the bar, centred on the pin, its own size");
        r = besidePin(Edge::Left, sswin::Rect{ 4.f, 40.f, 44.f, 44.f }, 50.f, 320.f, 400.f, screen);
        expect(same(r.y, 32.f), "beside: kept on the screen (not over the top bar)");
        r = besidePin(Edge::Right, sswin::Rect{ 1232.f, 340.f, 44.f, 44.f }, 1230.f, 320.f, 400.f, screen);
        expect(same(r.x + r.w, 1230.f - kBesideGapDp), "beside: a right bar's pin: left of the bar");
        r = besidePin(Edge::Bottom, sswin::Rect{ 600.f, 690.f, 90.f, 22.f }, 688.f, 320.f, 400.f, screen);
        expect(same(r.y + r.h, 688.f - kBesideGapDp) && same(r.x + r.w * 0.5f, 645.f), "beside: a bottom bar's pin: above the bar, centred on it");
        r = besidePin(Edge::Top, sswin::Rect{ 1200.f, 7.f, 60.f, 22.f }, 32.f, 320.f, 400.f, screen);
        expect(same(r.y, 32.f + kBesideGapDp) && same(r.x + r.w, 1280.f), "beside: a top bar pin: under the bar, kept inside the window");
        r = besidePin(Edge::Left, pin, 50.f, std::nanf(""), 400.f, screen);
        expect(finiteDp(r.x) && finiteDp(r.w), "beside: an unmeasured panel: never nan");
    }

    // ---- a panel opened by pointing: in use only by the person's doing (rule 2.5; fix round 2) ----
    {
        PanelUse u;
        u.opened(true); // opening gave it the keyboard (a floater that focuses itself)
        expect(!u.update(false, true, false, false), "use: the focus its opening took is not use");
        // the pointer leaves the pin and the panel: it goes 300 ms later
        sswin::PullUp t = pointingTimer();
        sswin::PullUpIn on;
        on.overTab = true;
        t.update(on, 0.0);
        t.update(on, 0.15);
        sswin::PullUpIn away;
        away.held = u.update(false, true, false, false);
        t.update(away, 1.0);
        away.held = u.update(false, true, false, false);
        t.update(away, 1.3);
        expect(!t.open, "use: opened by pointing, untouched: it goes 300 ms after the pointer leaves");
        // opened while another window was active: whatever focus the panel shows right after it
        // opened (the controller measures it then, after giving the keyboard back) is not use
        PanelUse o;
        const bool focusAtOpen = true; // e.g. the other window's field still typing
        o.opened(focusAtOpen);
        sswin::PullUp t2 = pointingTimer();
        t2.update(on, 0.0);
        t2.update(on, 0.15);
        sswin::PullUpIn left;
        left.held = o.update(false, focusAtOpen, false, false);
        t2.update(left, 1.0);
        left.held = o.update(false, focusAtOpen, false, false);
        t2.update(left, 1.3);
        expect(!t2.open, "use: opened while another window was active, untouched: it goes 300 ms after the pointer leaves");
        PanelUse c;
        c.opened(false);
        expect(c.update(true, false, false, true), "use: a press that started in it (a click, a drag)");
        expect(c.update(false, true, false, true), "use: the focus that press gave it (typing in its search)");
        expect(!c.update(false, false, false, true), "use: focus gone (a click in the world): not in use");
        PanelUse g;
        g.opened(true);
        g.update(false, false, false, false); // the opening focus went
        expect(g.update(false, true, false, false), "use: focus it gains afterwards is the person's");
        PanelUse m;
        m.opened(false);
        expect(!m.update(false, false, true, false), "use: a menu that is not its own: not in use");
        expect(m.update(false, false, true, true), "use: its own menu (opened by a press in it) open");
    }

    // ---- the pointed panel slides out from its pin's bar and back (the bar's slide: 0.14 s, cubic out) ----
    {
        const sswin::Rect to{ 54.f, 100.f, 380.f, 520.f };
        expect(same(slideStart(Edge::Left, to).x, 54.f - kSlideDp) && same(slideStart(Edge::Right, to).x, 54.f + kSlideDp) &&
                   same(slideStart(Edge::Bottom, to).y, 100.f + kSlideDp) && same(slideStart(Edge::Top, to).y, 100.f - kSlideDp),
               "slide: starts 24 dp toward its bar");
        const sswin::Rect from = slideStart(Edge::Left, to);
        expect(same(slideAt(from, to, 0.f).x, from.x) && same(slideAt(from, to, 1.f).x, to.x) && same(slideAt(from, to, 2.f).x, to.x),
               "slide: from its start to its place, clamped");
        expect(slideAt(from, to, 0.5f).x > from.x + 0.5f * (to.x - from.x), "slide: cubic ease-out (ahead of linear halfway)");
        expect(same(slideAt(from, to, std::nanf("")).x, to.x), "slide: a bad time lands it, never nan");
        expect(same(float(kPanelSlideSec), 0.14f), "slide: the bar's 0.14 s");
    }

    // ---- side bars: 44 dp, centred along the edge; the tab on the bar's centre; Full width runs the edge ----
    {
        sswin::PullUpView out;
        out.bar = true;
        sswin::PullUpView folded;
        folded.tab = true;
        sswin::PullUpView peek;
        peek.bar = peek.tab = peek.peek = true;
        const float len = sideLength(3, false);
        expect(same(len, 3 * kSidePinDp + 2 * kSidePadDp) && same(kSideDp, 44.f) && same(kSidePinDp, 44.f),
               "side: 44 dp wide, 44 dp pins, padded at both ends");
        SidePlace s = sidePlace(out, Style::Fit, 720.f, 32.f, 0.f, len);
        expect(s.bar && !s.tab && same(s.barInsetDp, 4.f) && same(s.barTopDp + len * 0.5f, 360.f), "side: open, 4 dp in, centred on the edge");
        SidePlace f = sidePlace(folded, Style::Fit, 720.f, 32.f, 0.f, len);
        expect(!f.bar && f.tab && same(f.tabTopDp + kTabLongDp * 0.5f, 360.f), "side: folded, the 12 x 88 tab on the bar's centre");
        SidePlace k = sidePlace(peek, Style::Fit, 720.f, 32.f, 0.f, len);
        expect(k.bar && k.tab && same(k.barInsetDp, 16.f), "side: peeking, 12 dp further in, beside its tab");
        SidePlace w = sidePlace(out, Style::Full, 720.f, 32.f, 28.f, len);
        expect(same(w.barInsetDp, 0.f) && same(w.barTopDp, 32.f) && same(w.barLenDp, 720.f - 32.f - 28.f),
               "side: Full width, the strip from the top bar to what is below it, flush with the edge");
        SidePlace tall = sidePlace(out, Style::Fit, 200.f, 32.f, 40.f, 400.f);
        expect(tall.barTopDp >= 32.f + 4.f - 0.001f, "side: never over the top bar");
        expect(same(sideLength(3, true), 3 * kSidePinDp + kSidePinDp + 2 * kSidePadDp), "side: the + grows the surface at its end");
        Place b = place(out, 0.f, Style::Full);
        expect(same(b.barBottomDp, 0.f) && same(b.barTopDp, 28.f), "bottom: Full width, flush with the edge");
    }

    // ---- the menu's rows (board 1b): what shows for a pin, a bar's space, the top bar ----
    {
        MenuShape pin = menuShape(Edge::Left, true, true, true);
        expect(pin.movePin && pin.pointing && pin.moveBar && pin.names && pin.style && pin.keep && pin.unpin, "menu: a side pin: every row");
        MenuShape space = menuShape(Edge::Bottom, false, false, true);
        expect(!space.movePin && !space.pointing && space.moveBar && space.names && space.style && space.keep && !space.unpin,
               "menu: a bar's empty space: the bar's rows");
        MenuShape top = menuShape(Edge::Top, true, false, true);
        expect(top.movePin && !top.pointing && !top.moveBar && top.names && top.style && !top.keep && top.unpin,
               "menu: a top bar pin: no Move this bar to, no Keep this bar open (it is always shown)");
        MenuShape off = menuShape(Edge::Right, true, false, false);
        expect(!off.keep && !off.pointing, "menu: Auto-hide bars off: no Keep this bar open; a pin with no panel: no Open panel on pointing");
    }

    // ---- drag and drop (task 11; decision 2, rules 1.8, 7.13; board 5): the threshold ----
    {
        expect(!pastThreshold(0.f, 0.f) && !pastThreshold(3.f, 0.f) && !pastThreshold(0.f, -3.f),
               "drag: a press that moves 3 dp or less is a click (the viewer's DRAG_N_DROP_DISTANCE_THRESHOLD)");
        expect(pastThreshold(3.01f, 0.f) && pastThreshold(0.f, -3.5f) && pastThreshold(2.2f, 2.2f), "drag: past 3 dp it is a drag (any direction)");
        const float nan = std::nanf(""), inf = std::numeric_limits<float>::infinity();
        expect(!pastThreshold(nan, 0.f) && !pastThreshold(0.f, nan) && !pastThreshold(inf, 0.f), "drag: an unmeasured pointer never starts a drag");
    }

    // ---- drag: the press -> drag -> drop / cancel machine, and the click that follows ----
    {
        Grab g;
        g.kind = DragKind::Pin;
        g.pin  = "command:snapshot";
        g.from = Edge::Bottom;
        Drag d;
        expect(d.press(g, 100.f, 700.f, false) && d.phase == Drag::Phase::Pressed && !d.dragging(), "drag: a press arms it");
        expect(!d.move(102.f, 701.f) && !d.dragging(), "drag: within the threshold: still a press");
        expect(!d.release() && d.phase == Drag::Phase::Idle && d.clicked(), "drag: let go without moving: a click (the pin runs)");
        d.done();
        expect(d.press(g, 100.f, 700.f, false) && d.move(100.f, 690.f) && d.dragging(), "drag: past the threshold it starts, once");
        expect(!d.move(80.f, 600.f) && d.dragging() && same(d.x, 80.f) && same(d.y, 600.f), "drag: then follows the pointer");
        expect(d.release() && !d.dragging() && !d.clicked(), "drag: let go: a drop, and the click that follows is not a click");
        d.done();
        expect(d.clicked(), "drag: the next press clicks again");
        expect(!d.press(g, 10.f, 10.f, true) && d.phase == Drag::Phase::Idle,
               "drag: a held pin (Speak) never drags: holding it and moving off the bar keeps Speak on (rule 2.5)");
        expect(!d.move(200.f, 200.f) && !d.dragging(), "drag: a held pin: moving does nothing");
        d.press(g, 0.f, 0.f, false);
        d.move(50.f, 0.f);
        expect(d.cancel() && !d.dragging() && !d.clicked(), "drag: Esc / capture lost: cancelled, and the release is not a click");
        expect(!d.release(), "drag: the release after a cancel drops nothing");
        d.done();
        d.press(g, 0.f, 0.f, false);
        expect(!d.cancel() && d.phase == Drag::Phase::Idle, "drag: a press cancelled before it moved: nothing was dragged");
        const float nan = std::nanf("");
        d.press(g, 0.f, 0.f, false);
        expect(!d.move(nan, nan) && !d.dragging(), "drag: nan pointer: no drag");
        d.cancel();
        d.done();
    }

    // ---- drag: which edge is under the pointer ----
    {
        Zones z;
        z.w   = 1280.f;
        z.h   = 720.f;
        z.top = { 8.f, 4.f, 320.f, 28.f }; // the top bar's left pill
        expect(targetAt(z, 100.f, 18.f) == int(Edge::Top), "target: on the top bar's pill: the top bar");
        expect(targetAt(z, 100.f, 38.f) == int(Edge::Top), "target: within 8 dp of it: the top bar");
        expect(targetAt(z, 20.f, 400.f) == int(Edge::Left) && targetAt(z, 1270.f, 400.f) == int(Edge::Right) &&
                   targetAt(z, 640.f, 700.f) == int(Edge::Bottom),
               "target: near an edge: that edge");
        expect(targetAt(z, 640.f, 400.f) == -1 && targetAt(z, 70.f, 400.f) == -1, "target: in the world, past 64 dp from an edge: none (the pin goes back)");
        expect(targetAt(z, 10.f, 715.f) == int(Edge::Bottom) && targetAt(z, 2.f, 690.f) == int(Edge::Left),
               "target: in a corner: the nearer edge");
        Zones up  = z;
        up.floorDp = 36.f; // the top bar at the bottom: the bottom pin bar's edge is its top
        up.top     = { 8.f, 688.f, 320.f, 28.f };
        expect(targetAt(up, 100.f, 700.f) == int(Edge::Top) && targetAt(up, 640.f, 650.f) == int(Edge::Bottom),
               "target: the top bar at the bottom: its pill, and the bottom bar's band above it");
        const float nan = std::nanf("");
        expect(targetAt(z, nan, 400.f) == -1 && targetAt(z, 10.f, nan) == -1, "target: nan: none");
        Zones none = z;
        none.top   = sswin::Rect();
        expect(targetAt(none, 400.f, 18.f) == -1, "target: no top bar measured: not the top bar");
    }

    // ---- drag: what lights up (every bar that can take it, the one under the pointer most) ----
    {
        Pins p = defaults();
        p.at(Edge::Left).ids  = { "command:outfits", "command:gestures" };
        p.at(Edge::Right).ids = { "command:map" }; // folded on board 5, it can still take the pin
        p.at(Edge::Top).ids   = { "newui:map", "newui:upload" };
        Grab pin;
        pin.kind = DragKind::Pin;
        pin.pin  = "command:snapshot";
        pin.from = Edge::Bottom;
        expect(litLevel(p, pin, Edge::Left, int(Edge::Left)) == 2 && litLevel(p, pin, Edge::Bottom, int(Edge::Left)) == 1 &&
                   litLevel(p, pin, Edge::Right, int(Edge::Left)) == 1 && litLevel(p, pin, Edge::Top, int(Edge::Left)) == 1,
               "lit: board 5: the left bar under the pointer most, the bottom (its own: reorder), the right and the top bar lit");
        expect(litLevel(p, pin, Edge::Bottom, int(Edge::Bottom)) == 2, "lit: along its own bar: lit most (a reorder)");
        Pins full = p;
        for (int i = 2; i < kMaxTopPins; ++i)
            full.at(Edge::Top).ids.push_back("menu:m" + std::to_string(i));
        expect(litLevel(full, pin, Edge::Top, int(Edge::Top)) == 0, "lit: the top bar holds 8: not lit, not even under the pointer");
        Pins none = p;
        none.at(Edge::Right).ids.clear();
        expect(litLevel(none, pin, Edge::Right, -1) == 1, "lit: an empty edge can take it (its outline shows)");
        Grab top;
        top.kind = DragKind::Pin;
        top.pin  = "newui:map";
        top.from = Edge::Top;
        expect(litLevel(p, top, Edge::Top, int(Edge::Top)) == 2 && litLevel(p, top, Edge::Left, -1) == 1, "lit: a top bar pin: along the top bar, onto a pin bar");
        Pins odd = p;
        odd.at(Edge::Top).ids.push_back("weird:thing"); // a top bar id a pin bar cannot hold
        Grab w = top;
        w.pin  = "weird:thing";
        expect(litLevel(odd, w, Edge::Left, int(Edge::Left)) == 0 && litLevel(odd, w, Edge::Top, -1) == 1,
               "lit: an id only the top bar holds: the pin bars stay dark");
        Grab bar;
        bar.kind = DragKind::Bar;
        bar.from = Edge::Bottom;
        expect(litLevel(p, bar, Edge::Bottom, int(Edge::Bottom)) == 0 && litLevel(p, bar, Edge::Top, int(Edge::Top)) == 0,
               "lit: a whole bar: never its own edge, never the top bar (it takes pins one at a time)");
        expect(litLevel(p, bar, Edge::Left, int(Edge::Left)) == 2 && litLevel(p, bar, Edge::Right, int(Edge::Left)) == 1 &&
                   litLevel(none, bar, Edge::Right, -1) == 1,
               "lit: a whole bar: occupied edges (a merge) and empty ones (its outline)");
        Grab gone = pin;
        gone.pin  = "command:nothere";
        expect(litLevel(p, gone, Edge::Left, int(Edge::Left)) == 0, "lit: a pin unpinned meanwhile: nothing lights");
        expect(litLevel(p, pin, Edge::Left, 7) == 1 && litLevel(p, pin, Edge::Left, -1) == 1, "lit: under nothing: lit, not most");
    }

    // ---- drag: the drop slot along a bar, the gap, and where that is in the bar's ids ----
    {
        const std::vector<float> centres = { 10.f, 50.f, 90.f }; // the other pins' centres, at rest
        expect(dropSlot(centres, 0.f) == 0 && dropSlot(centres, 30.f) == 1 && dropSlot(centres, 70.f) == 2 && dropSlot(centres, 95.f) == 3,
               "slot: before the first centre past the pointer");
        expect(dropSlot(centres, 50.f) == 1, "slot: on a centre: before it");
        expect(dropSlot(centres, std::nanf("")) == 3 && dropSlot({}, 5.f) == 0, "slot: nan: the end; an empty bar: 0");
        GapView a = gapView(4, -1, 2);
        expect(a.before == 2 && !a.liftedIsGap, "gap: on another bar, before the slot's cell");
        GapView e = gapView(4, -1, 9);
        expect(e.before == 4, "gap: past the end: at the end");
        GapView own = gapView(4, 3, 3);
        expect(own.before == -1 && own.liftedIsGap, "gap: its own place: the lifted slot is where it lands");
        GapView up = gapView(4, 3, 1);
        expect(up.before == 1 && !up.liftedIsGap, "gap: on its own bar, before its place");
        GapView down = gapView(4, 0, 2);
        expect(down.before == 3, "gap: on its own bar, after its place (the lifted slot still counts)");
        expect(gapView(4, -1, -1).before == -1 && !gapView(4, -1, -1).liftedIsGap, "gap: no slot: none");
        const Ids ids   = { "a", "hidden", "b", "c", "d" }; // "hidden" cannot run now; "d" is in "more"
        const Ids shown = { "a", "b", "c" };
        expect(modelIndex(ids, shown, 0, "x") == 0 && modelIndex(ids, shown, 1, "x") == 2 && modelIndex(ids, shown, 3, "x") == 4,
               "ids: the slot before a shown pin, or just after the last shown one (before \"more\")");
        expect(modelIndex(ids, shown, 1, "a") == 2, "ids: the dragged pin's own place does not count");
        expect(modelIndex(ids, {}, 0, "x") == 5 && modelIndex({}, {}, 0, "x") == 0, "ids: nothing shown: the end");
        Pins p = defaults();
        expect(placePin(p, "command:snapshot", Edge::Bottom, 0) &&
                   p.at(Edge::Bottom).ids == Ids({ "command:snapshot", "command:speak", "command:inventory", "command:appearance" }),
               "drop: along its own bar: reordered");
        expect(!placePin(p, "command:snapshot", Edge::Bottom, 0), "drop: back in its own place: nothing changes");
        expect(placePin(p, "command:speak", Edge::Bottom, -1) && p.at(Edge::Bottom).ids.back() == "command:speak", "drop: at the end");
        expect(placePin(p, "command:inventory", Edge::Left, 0) && p.at(Edge::Left).ids == Ids({ "command:inventory" }),
               "drop: onto another bar (an empty edge: the bar it gets)");
        expect(!placePin(p, "command:nothere", Edge::Left, 0), "drop: a pin no longer pinned: nothing");
    }

    // ---- drag: a whole bar dropped: moved to an empty edge, merged onto an occupied one ----
    {
        Pins p = defaults();
        p.at(Edge::Left).ids   = { "command:outfits" };
        p.at(Edge::Left).style = Style::Full;
        Grab bar;
        bar.kind = DragKind::Bar;
        bar.from = Edge::Bottom;
        Pins merged = p;
        expect(dropOn(merged, bar, Edge::Left, 0) &&
                   merged.at(Edge::Left).ids ==
                       Ids({ "command:outfits", "command:speak", "command:inventory", "command:appearance", "command:snapshot" }) &&
                   merged.at(Edge::Left).style == Style::Full && merged.at(Edge::Bottom).ids.empty(),
               "drop bar: onto an occupied edge: its pins added at the end in order, that bar's style kept; one bar");
        Pins moved = p;
        expect(dropOn(moved, bar, Edge::Right, 0) && moved.at(Edge::Right).ids.size() == 4 && moved.at(Edge::Right).names &&
                   moved.at(Edge::Bottom) == emptyBar(Edge::Bottom),
               "drop bar: onto an empty edge: with its pins and switches");
        Pins stay = p;
        expect(!dropOn(stay, bar, Edge::Bottom, 0) && !dropOn(stay, bar, Edge::Top, 0) && stay == p,
               "drop bar: on its own edge or the top bar: nothing moves");
        Grab pin;
        pin.kind = DragKind::Pin;
        pin.pin  = "command:snapshot";
        pin.from = Edge::Bottom;
        Pins one = p;
        expect(dropOn(one, pin, Edge::Left, 1) && one.at(Edge::Left).ids == Ids({ "command:outfits", "command:snapshot" }),
               "drop pin: at its slot on the target bar");
        Pins top = p;
        expect(dropOn(top, pin, Edge::Top, 0) && top.at(Edge::Top).ids == Ids({ "command:snapshot" }), "drop pin: onto the top bar");
        Pins cancelled = p;
        expect(!dropOn(cancelled, pin, Edge::Bottom, 3) && cancelled == p, "drop pin: where it was: nothing changes");
    }

    // ---- drag: the outline an empty edge shows (the bar it would get) ----
    {
        const float w = 1280.f, h = 720.f, top = 36.f;
        sswin::Rect l = ghostRect(Edge::Left, Style::Fit, sideLength(1, false), w, h, top, 0.f);
        expect(same(l.x, 0.f) && same(l.w, kSideBarDp) && same(l.h, sideLength(1, false)) && same(l.y + l.h * 0.5f, h * 0.5f),
               "outline: a side edge, Fit to content: flush with the edge (the mockup's .ghostbar), 46 dp deep, as long as its pins, centred");
        sswin::Rect r = ghostRect(Edge::Right, Style::Fit, 100.f, w, h, top, 0.f);
        expect(same(r.x + r.w, w) && same(r.w, kSideBarDp), "outline: the right edge, flush");
        sswin::Rect f = ghostRect(Edge::Right, Style::Full, 100.f, w, h, top, 0.f);
        expect(same(f.x + f.w, w) && same(f.y, top) && same(f.y + f.h, h - kTabDeepDp),
               "outline: Full width: flush, from the top bar down to the bottom bar's tab room (as sidePlace runs it)");
        sswin::Rect b = ghostRect(Edge::Bottom, Style::Fit, 200.f, w, h, top, 0.f);
        expect(same(b.w, 200.f) && same(b.x, 540.f) && same(b.y + b.h, h) && same(b.h, kBarDp), "outline: the bottom, Fit: centred, flush, 28 dp");
        sswin::Rect bf = ghostRect(Edge::Bottom, Style::Full, 200.f, w, h, top, 36.f);
        expect(same(bf.x, 0.f) && same(bf.w, w) && same(bf.y + bf.h, h - 36.f), "outline: the bottom, Full width, on the floor (the top bar at the bottom)");
        sswin::Rect n = ghostRect(Edge::Left, Style::Fit, std::nanf(""), w, h, top, 0.f);
        expect(finiteDp(n.x) && finiteDp(n.y) && finiteDp(n.h), "outline: nan length: no nan");
        expect(ghostRect(Edge::Top, Style::Fit, 100.f, w, h, top, 0.f).w == 0.f, "outline: the top bar is never empty-edged (no outline)");
    }

    // ---- in-game round 1: the earlier build's saved pins ("pins1": the top bar's two groups, its ids) read ----
    {
        const std::string v3 = "pins1|tl/11/window:world_map,newui:chat|tr/11/window:preferences|l/01/command:appearance,command:search,"
                               "command:stats,command:performance,command:quick_prefs,command:lightbox|b/11/command:map,command:howto,"
                               "command:personal_lighting|r/01/";
        Pins p;
        expect(decode(v3, p), "v3: the earlier build's saved pins are read (not unreadable)");
        expect(p.topOwn && p.at(Edge::Top).ids == Ids({ "newui:map", "command:chat", "window:preferences" }),
               "v3: its top-left and top-right pins are this account's top bar, the ids mapped (world_map -> the top bar's Map, newui:chat -> command:chat)");
        expect(p.at(Edge::Left).ids == Ids({ "command:appearance", "command:search", "command:stats", "command:performance",
                                             "command:quick_prefs", "command:lightbox" }) &&
                   !p.at(Edge::Left).names && p.at(Edge::Left).style == Style::Fit && !p.at(Edge::Left).kept,
               "v3: the left bar, icons only, Fit to content");
        expect(p.at(Edge::Bottom).ids == Ids({ "command:map", "command:howto", "command:personal_lighting" }) && p.at(Edge::Bottom).names,
               "v3: the bottom bar with its names");
        expect(p.at(Edge::Right).ids.empty() && !p.at(Edge::Right).names, "v3: the empty right bar keeps its switch");
        Pins back;
        expect(decode(encodeAccount(p), back) && back == p && back.topOwn, "v3: written back as bars1 it reads the same");
        Loaded l = load(v3, nullptr);
        expect(l.from == Source::Saved, "v3: load reads it as saved, not the defaults");

        Pins q;
        expect(decode("pins1|tl/10/newui:people|b/01/newui:inventory,command:speak|zz/11/command:x", q) &&
                   q.at(Edge::Top).ids == Ids({ "command:people" }) && q.at(Edge::Top).style == Style::None &&
                   q.at(Edge::Bottom).ids == Ids({ "command:inventory", "command:speak" }) && q.at(Edge::Bottom).style == Style::Fit && !q.at(Edge::Bottom).names,
               "v3: native-window ids become their toolbar commands; background off is No background; an unknown edge skipped");
        std::string many = "pins1|tl/11/";
        for (int i = 0; i < 6; ++i)
            many += (i ? "," : "") + std::string("command:a") + std::to_string(i);
        many += "|tr/11/";
        for (int i = 0; i < 6; ++i)
            many += (i ? "," : "") + std::string("command:b") + std::to_string(i);
        many += "|b/11/command:speak";
        Pins m;
        expect(decode(many, m) && m.at(Edge::Top).ids.size() == size_t(kMaxTopPins) &&
                   m.at(Edge::Bottom).ids == Ids({ "command:speak", "command:b2", "command:b3", "command:b4", "command:b5" }),
               "v3: at most eight on the top bar; the rest go to the bottom bar's end, never lost");
        Pins d;
        expect(decode("pins1|tl/11/window:world_map|b/11/window:world_map,command:map", d) &&
                   d.at(Edge::Top).ids == Ids({ "newui:map" }) && d.at(Edge::Bottom).ids == Ids({ "command:map" }),
               "v3: an id pinned twice after mapping stays where it came first");
        Pins keep = defaults();
        const Pins before = keep;
        expect(!decode("pins1", keep) && keep == before, "v3: the version alone is refused");
        expect(!decode("pins1|zz/11/command:x|garbage", keep) && keep == before, "v3: no readable edge is refused");
        expect(!decode("pins2|b/11/command:speak", keep) && keep == before, "v3: an unknown version is refused");
        expect(load("pins1|garbage", nullptr).from == Source::Defaults, "v3: garbage still gives the defaults (left alone)");
    }

    // ---- in-game round 1: one pin per thing (a window and the toolbar command that opens it are one) ----
    {
        auto opens = [](const std::string& id) -> std::string
        {
            if (id == "command:appearance" || id == "window:appearance")
                return "appearance";
            if (id == "newui:map" || id == "command:map" || id == "window:world_map")
                return "world_map";
            return "";
        };
        Pins p = defaults();
        expect(pinnedAs(p, "window:appearance", opens) == "command:appearance", "one pin: the Appearance window is the pinned Appearance command");
        expect(pinnedAs(p, "command:speak", opens) == "command:speak", "one pin: an id pinned as itself");
        expect(pinnedAs(p, "window:snapshot", opens).empty(), "one pin: a thing not pinned");
        expect(pinnedAs(p, "menu:x", opens).empty(), "one pin: an id that opens nothing is only itself");
        p.at(Edge::Top).ids = { "newui:map" };
        expect(pinnedAs(p, "window:world_map", opens) == "newui:map", "one pin: the top bar's Map is the world map window");
    }

    // ---- in-game round 1: the bar peeks whole (pins, Add, more), a press or its menu never takes the Add away ----
    {
        sswin::PullUpView peek, out;
        peek.bar = peek.tab = peek.peek = true;
        out.bar  = true;
        expect(addShown(peek, false, 4, Edge::Bottom), "add: a peeking bar shows it while out (its grace too), with the bar");
        expect(addShown(out, false, 4, Edge::Bottom, true), "add: its menu (more, a pin's) open: still shown");
        expect(addShown(out, true, 4, Edge::Bottom), "add: a press (the more slot's click) does not take it away (no button rule)");
        expect(!addShown(out, false, 4, Edge::Bottom), "add: a kept bar at rest: not shown (rule 2.1)");
    }

    // ---- decision 17 (board 17): a side bar grows into a grid ----
    {
        const float nan = std::nanf("");
        // a column's places: as many pins as fit in half the window's height, at most the room along the edge
        expect(sideRows(720.f, 600.f, false) == 8, "grid: half of a 720 dp edge holds 8 pins (board 17)");
        expect(sideRows(1080.f, 960.f, false) == 12, "grid: half of a 1080 dp edge holds 12");
        expect(sideRows(720.f, 200.f, false) == 4, "grid: never more than the room along the edge holds");
        expect(sideRows(720.f, 600.f, true) == 13, "grid: names on: one column as long as the room (as built)");
        expect(sideRows(nan, nan, false) == 1 && sideRows(-5.f, 0.f, false) == 1 && sideRows(60.f, 600.f, false) == 1,
               "grid: garbage or a tiny window: one place a column, no nan");
        expect(kSideMaxCols == 3, "grid: at most three columns");

        // which pins show: all while they and the Add slot (kept even at rest) fit 3 columns, else the last place More
        Overflow o = sideFit(5, 8, false);
        expect(o.shown == 5 && !o.more, "grid fit: five pins shown");
        o = sideFit(11, 8, false);
        expect(o.shown == 11 && !o.more, "grid fit: eleven pins shown (board 17, 2)");
        o = sideFit(23, 8, false);
        expect(o.shown == 23 && !o.more, "grid fit: twenty-three pins and the Add slot fill the 24 places (board 17, 3)");
        o = sideFit(24, 8, false);
        expect(o.shown == 22 && o.more, "grid fit: past 24 places the last place is More, the Add slot kept (as built)");
        o = sideFit(32, 8, false);
        expect(o.shown == 22 && o.more, "grid fit: many pins: 22 shown, the rest in More");
        o = sideFit(13, 14, true);
        expect(o.shown == 13 && !o.more, "grid fit: names on: one column");
        o = sideFit(14, 14, true);
        expect(o.shown == 12 && o.more, "grid fit: names on: a single column overflows to More (decision 17)");
        o = sideFit(0, 8, false);
        expect(o.shown == 0 && !o.more, "grid fit: no pins");
        expect(sideFit(3, 1, false).shown == 1 && sideFit(3, 1, false).more && !sideFit(2, 1, false).more,
               "grid fit: one place a column: three places, the last More past two");
        // the same as the column's fit as built (sspin::overflow on 44 dp slots), names on
        for (int n = 1; n < 20; ++n)
        {
            const Overflow a = sideFit(n, 9, true);
            const Overflow b = overflow(std::vector<float>(size_t(n), kSidePinDp), 9.f * kSidePinDp + 1.f, kSidePinDp, kSidePinDp);
            expect(a.shown == b.shown && a.more == b.more, "grid fit: names on is the column's fit as built");
        }

        // the grid round the cells (the shown pins, More, the Add slot, a drag's gap)
        SideBox g = sideBox(5, 8, false, Style::Fit);
        expect(g.cols == 1 && g.rows == 5 && same(g.lengthDp, sideLength(5, false)) && same(g.widthDp, 46.f) && !g.grid,
               "grid box: five pins: one column, as built (46 dp, as long as its pins)");
        g = sideBox(8, 8, false, Style::Fit);
        expect(g.cols == 1 && same(g.lengthDp, 8.f * 44.f + 8.f), "grid box: eight pins on a 720 dp window: still one column");
        g = sideBox(9, 8, false, Style::Fit);
        expect(g.cols == 2 && g.rows == 8 && same(g.lengthDp, 8.f * 44.f + 8.f) && same(g.widthDp, 90.f) && g.grid,
               "grid box: the ninth place starts a second column; the surface keeps the first column's length");
        g = sideBox(12, 8, false, Style::Fit);
        expect(g.cols == 2 && same(g.widthDp, 2.f * 44.f + 2.f), "grid box: eleven pins and the Add slot: two columns (board 17, 2)");
        g = sideBox(24, 8, false, Style::Fit);
        expect(g.cols == 3 && same(g.widthDp, 3.f * 44.f + 2.f) && same(g.lengthDp, 8.f * 44.f + 8.f),
               "grid box: twenty-four places: three columns (board 17, 3)");
        g = sideBox(20, 14, true, Style::Fit);
        expect(g.cols == 1 && g.rows == 20 && !g.grid, "grid box: names on: one column whatever the count");
        g = sideBox(0, 8, false, Style::Fit);
        expect(g.cols == 1 && g.rows == 0 && same(g.lengthDp, sideLength(0, false)), "grid box: an empty bar");
        g = sideBox(12, 8, false, Style::None);
        expect(g.cols == 2 && same(g.widthDp, 2.f * 48.f) && same(g.lengthDp, 8.f * 48.f),
               "grid box: No background: each pill its own, 4 dp between them both ways");
        g = sideBox(5, 8, false, Style::None);
        expect(!g.grid && same(g.lengthDp, sideLength(5, false)), "grid box: No background, one column: as built");

        // adding a pin never moves the pins already there: once a second column starts, the surface's
        // length (and so its place along the edge) stays, and each pin keeps its column and row
        const SideBox at9 = sideBox(9, 8, false, Style::Fit);
        for (int cells = 10; cells <= 24; ++cells)
        {
            const SideBox more = sideBox(cells, 8, false, Style::Fit);
            expect(same(more.lengthDp, at9.lengthDp), "grid: a pin added past the first column keeps the surface's length");
        }
        int col = -1, row = -1;
        sideCell(0, 8, col, row);
        expect(col == 0 && row == 0, "grid cell: the first pin nearest the edge, at the top");
        sideCell(7, 8, col, row);
        expect(col == 0 && row == 7, "grid cell: a column filled before the next starts");
        sideCell(8, 8, col, row);
        expect(col == 1 && row == 0, "grid cell: the ninth pin heads the second column (board 17, 2)");
        sideCell(22, 8, col, row);
        expect(col == 2 && row == 6, "grid cell: the 23rd pin in the third column");
        sideCell(-3, 0, col, row);
        expect(col == 0 && row == 0, "grid cell: garbage: the first place");

        // the surface as laid out: Fit (and its 1 dp border), Full width (the strip; the grid centred in it), No background
        SideShape s = sideShape(sideBox(12, 8, false, Style::Fit), Style::Fit, 0.f);
        expect(s.grid && same(s.widthDp, 90.f) && same(s.heightDp, 8.f * 44.f + 8.f + 2.f + kGridSlackDp) && same(s.padDp, kSidePadDp),
               "grid shape: Fit to content: the rectangle round the columns (and the slack that keeps a column whole at 1.5)");
        s = sideShape(sideBox(5, 8, false, Style::Fit), Style::Fit, 0.f);
        expect(!s.grid && s.widthDp == 0.f && s.heightDp == 0.f, "grid shape: one column: as built (the stylesheet's own size)");
        s = sideShape(sideBox(12, 8, false, Style::Full), Style::Full, 600.f);
        expect(s.grid && same(s.heightDp, 600.f) && same(s.padDp, 123.f) && same(s.widthDp, 90.f) &&
                   600.f - 2.f * s.padDp >= 8.f * 44.f + kGridSlackDp,
               "grid shape: Full width: the strip, its grid centred in it by whole dp, a column whole");
        s = sideShape(sideBox(5, 8, false, Style::Full), Style::Full, 600.f);
        expect(!s.grid && same(s.heightDp, 600.f), "grid shape: Full width, one column: the strip as built");
        s = sideShape(sideBox(12, 8, false, Style::Full), Style::Full, nan);
        expect(finiteDp(s.heightDp) && finiteDp(s.padDp) && s.padDp >= 0.f, "grid shape: an unmeasured strip: no nan");
        s = sideShape(sideBox(12, 8, false, Style::None), Style::None, 0.f);
        expect(s.grid && same(s.widthDp, 96.f) && same(s.heightDp, 8.f * 48.f + kGridSlackDp) && same(s.padDp, 0.f), "grid shape: No background");

        // what the bar takes from the edge (the card column, the bottom bar's L, an outline, the drop band)
        expect(same(sideWidth(1), 46.f) && same(sideWidth(2), 90.f) && same(sideWidth(3), 134.f) && same(sideWidth(0), 46.f),
               "grid: the surface's width grows a column at a time (46, 90, 134 dp)");
        expect(same(sideWidth(1), kSideBarDp), "grid: one column is the side bar's surface as built");
        expect(sideReachDp(4.f, sideBox(24, 8, false, Style::Fit), false, 0.f) == 4 + 134,
               "grid: a three-column bar out 4 dp from the edge keeps 138 dp of the edge");
        expect(sideReachDp(4.f, sideBox(5, 8, false, Style::Fit), false, 0.f) == 4 + 46, "grid: one column: 50 dp");
        expect(sideReachDp(4.f, sideBox(5, 8, true, Style::Fit), true, 132.4f) == 4 + 133, "grid: names on: its measured width");
        expect(sideReachDp(nan, sideBox(5, 8, false, Style::Fit), false, nan) == 0, "grid: unplaced: nothing kept");

        // an outline for a whole grid dragged to an empty edge: as wide as its columns
        sswin::Rect gl = ghostRect(Edge::Left, Style::Fit, 8.f * 44.f + 8.f, 1280.f, 720.f, 36.f, 0.f, sideWidth(3));
        expect(same(gl.w, 134.f) && same(gl.x, 0.f), "grid outline: as wide as the columns it would get");
        sswin::Rect gr = ghostRect(Edge::Right, Style::Fit, 8.f * 44.f + 8.f, 1280.f, 720.f, 36.f, 0.f, sideWidth(2));
        expect(same(gr.x + gr.w, 1280.f) && same(gr.w, 90.f), "grid outline: the right edge, flush");

        // the drop band reaches over the whole grid (a pin dropped on its third column lands there)
        Zones z;
        z.w = 1280.f;
        z.h = 720.f;
        z.leftBandDp = 4.f + 134.f + 8.f;
        expect(targetAt(z, 120.f, 400.f) == int(Edge::Left), "grid target: over the third column: the left bar");
        expect(targetAt(z, 1230.f, 400.f) == int(Edge::Right) && targetAt(z, 1200.f, 400.f) == -1,
               "grid target: the right edge keeps its own band");
        z.rightBandDp = nan;
        expect(targetAt(z, 1270.f, 400.f) == int(Edge::Right), "grid target: a nan band is the 64 dp band");

        // the drop slot in a grid: columns nearest the edge first, then down the column
        // (left bar: columns at x 26, 70, 114; rows at y 200 + 44 r; the dragged pin left out)
        std::vector<Point> c;
        for (int i = 0; i < 11; ++i)
            c.push_back({ 26.f + 44.f * float(i / 8), 222.f + 44.f * float(i % 8) });
        expect(dropSlotGrid(c, 26.f, 210.f, false) == 0, "grid slot: above the first pin: first");
        expect(dropSlotGrid(c, 30.f, 300.f, false) == 2, "grid slot: down the first column");
        expect(dropSlotGrid(c, 70.f, 200.f, false) == 8, "grid slot: the head of the second column");
        expect(dropSlotGrid(c, 72.f, 280.f, false) == 10, "grid slot: inside the second column");
        expect(dropSlotGrid(c, 72.f, 600.f, false) == 11, "grid slot: below the last pin: the end");
        expect(dropSlotGrid(c, 130.f, 210.f, false) == 8, "grid slot: past the last column: in the last column, by height");
        expect(dropSlotGrid(c, 2.f, 300.f, false) == 2, "grid slot: nearer the edge than the first column: the first column");
        expect(dropSlotGrid(c, nan, 300.f, false) == 11 && dropSlotGrid({}, 30.f, 300.f, false) == 0, "grid slot: nan: the end; empty: first");
        std::vector<Point> one = { { 26.f, 222.f }, { 26.f, 266.f }, { 26.f, 310.f } };
        expect(dropSlotGrid(one, 60.f, 250.f, false) == dropSlot({ 222.f, 266.f, 310.f }, 250.f),
               "grid slot: one column: the column's slot as built, wherever the pointer is across it");
        std::vector<Point> rc; // the right bar: the first column at the right edge
        for (int i = 0; i < 10; ++i)
            rc.push_back({ 1254.f - 44.f * float(i / 8), 222.f + 44.f * float(i % 8) });
        expect(dropSlotGrid(rc, 1210.f, 250.f, true) == 9, "grid slot: the right bar's second column is to the left");
        expect(dropSlotGrid(rc, 1254.f, 250.f, true) == 1, "grid slot: the right bar's first column at the edge");
    }

    // ---- decision 17, the design owner 2026-11-29: the bottom bar keeps its names while they fit, then rows ----
    {
        const float nan = std::nanf("");
        // the names: while the row with them and "+ Add" fits in half the window's width
        const std::vector<float> starter = { 81.f, 97.f, 107.f, 99.f }; // Speak, Inventory, Appearance, Snapshot (their 2 dp gap in)
        expect(bottomNamesFit(starter, 64.f, 1280.f), "bottom: the starter set keeps its names on a 1280 dp window (about 450 of 640 dp)");
        expect(!bottomNamesFit(std::vector<float>(7, 95.f), 64.f, 1280.f), "bottom: seven named pins pass half the width: no names");
        expect(!bottomNamesFit(starter, 64.f, 800.f), "bottom: a narrow window: the starter set's names do not fit in 400 dp");
        expect(!bottomNamesFit(starter, 64.f, nan) && !bottomNamesFit(starter, 64.f, -1.f), "bottom: an unmeasured window: no names");
        expect(!bottomNamesFit({ 81.f, nan, nan, nan, nan, nan }, 64.f, 1280.f), "bottom: an unmeasured pin counts as a wide named pin, not as none");
        expect(bottomNamesFit({}, 64.f, 1280.f), "bottom: no pins: names (nothing to drop)");

        // a row of icons: 36 dp a place (34 dp and its 2 dp gap), the bar's 6 dp ends, in half the window's width
        expect(bottomPerRow(1280.f, Style::Fit) == 17, "bottom row: 17 icons on a 1280 dp window (design: board 17, crop 5)");
        expect(bottomPerRow(1920.f, Style::Fit) == 26, "bottom row: 26 on a 1920 dp window");
        expect(bottomPerRow(1280.f, Style::None) == 16, "bottom row: No background: 38 dp a pill");
        expect(bottomPerRow(1280.f, Style::Full) == 17, "bottom row: Full width: as Fit");
        expect(bottomPerRow(60.f, Style::Fit) == 1 && bottomPerRow(nan, Style::Fit) == 1, "bottom row: tiny or garbage: one place");

        BottomFit f = bottomFit(4, starter, 64.f, 1280.f, true, Style::Fit);
        expect(f.names && f.shown == 4 && !f.more, "bottom fit: the starter set: icon and name, as today");
        f = bottomFit(4, starter, 64.f, 1280.f, false, Style::Fit);
        expect(!f.names && f.shown == 4 && !f.more, "bottom fit: names switched off: icons");
        f = bottomFit(12, std::vector<float>(12, 95.f), 64.f, 1280.f, true, Style::Fit);
        expect(!f.names && f.shown == 12 && !f.more && f.perRow == 17, "bottom fit: twelve pins: the names go on their own (board 17, crop 5)");
        f = bottomFit(50, std::vector<float>(50, 95.f), 64.f, 1280.f, true, Style::Fit);
        expect(f.shown == 50 && !f.more, "bottom fit: fifty pins and the Add slot fill three rows of 17");
        f = bottomFit(51, std::vector<float>(51, 95.f), 64.f, 1280.f, true, Style::Fit);
        expect(f.shown == 49 && f.more, "bottom fit: past 51 places the last place is More, the Add slot kept");
        f = bottomFit(80, std::vector<float>(80, 95.f), 64.f, 1280.f, true, Style::Fit);
        expect(f.shown == 49 && f.more, "bottom fit: many pins: the rest in More");
        f = bottomFit(0, {}, 64.f, 1280.f, true, Style::Fit);
        expect(f.shown == 0 && !f.more, "bottom fit: no pins");

        // the rows: the bottom row first, growing upward 24 dp a row (28, 52, 76 dp)
        BottomBox b = bottomBox(12, 17, false, Style::Fit, 0.f);
        expect(b.icons && b.rows == 1 && b.cols == 12 && same(b.widthDp, 12.f * 36.f + 6.f) && same(b.heightDp, 28.f),
               "bottom box: twelve icons: one row, as tall as the bar");
        b = bottomBox(18, 17, false, Style::Fit, 0.f);
        expect(b.rows == 2 && b.cols == 17 && same(b.widthDp, 618.f) && same(b.heightDp, 52.f), "bottom box: the 18th place starts a second row");
        b = bottomBox(51, 17, false, Style::Fit, 0.f);
        expect(b.rows == 3 && same(b.heightDp, 76.f), "bottom box: three rows: 76 dp");
        for (int cells = 18; cells <= 51; ++cells)
            expect(same(bottomBox(cells, 17, false, Style::Fit, 0.f).widthDp, 618.f), "bottom box: past one row a pin added keeps the bar's width");
        b = bottomBox(4, 17, true, Style::Fit, 0.f);
        expect(!b.icons && b.rows == 1 && same(b.heightDp, kBarDp) && b.widthDp == 0.f, "bottom box: names: the bar as built (its own width)");
        b = bottomBox(20, 16, false, Style::None, 0.f);
        expect(b.rows == 2 && same(b.widthDp, 16.f * 38.f) && same(b.heightDp, 64.f), "bottom box: No background: pills 4 dp apart both ways");
        b = bottomBox(20, 17, false, Style::Full, 1280.f);
        expect(b.rows == 2 && b.widthDp == 0.f && same(b.padLeftDp, 334.f) && same(b.heightDp, 52.f),
               "bottom box: Full width: the strip, its rows centred in it by whole dp");
        b = bottomBox(5, 17, false, Style::Full, nan);
        expect(finiteDp(b.padLeftDp) && b.padLeftDp >= 0.f, "bottom box: an unmeasured strip: no nan");
        b = bottomBox(0, 17, false, Style::Fit, 0.f);
        expect(b.rows == 1 && same(b.heightDp, 28.f), "bottom box: an empty bar: one row");
        int row = -1, col = -1;
        bottomCell(16, 17, row, col);
        expect(row == 0 && col == 16, "bottom cell: the bottom row fills left to right");
        bottomCell(17, 17, row, col);
        expect(row == 1 && col == 0, "bottom cell: the 18th pin heads the row above (board 17, crop 6)");

        // the bar's place grows upward from its edge; the Stand up pill and the hint ride on its top
        sswin::PullUpView open;
        open.bar = true;
        expect(same(place(open, 0.f, Style::Fit, 52.f).barTopDp, 4.f + 52.f), "bottom place: two rows: the top 52 dp above the bar's bottom");
        expect(same(place(open, 0.f, Style::Fit).barTopDp, 4.f + kBarDp), "bottom place: one row as built");
        expect(same(place(open, 0.f, Style::Fit, nan).barTopDp, 4.f + kBarDp), "bottom place: a nan height is one row");
        expect(same(standBelow(open, true, 0.f, 76.f).gridTopDp, 4.f + 76.f), "bottom stand: the pill rides on a three-row bar");

        // what it keeps clear while out for good (classic windows, the HUD strip in Full width)
        expect(bottomReachDp(0.f, Style::Fit, 52.f) == 56, "bottom reach: two rows, 4 dp off the edge: 56 dp");
        expect(bottomReachDp(36.f, Style::Fit, 28.f) == 68, "bottom reach: on the top bar at the bottom edge");
        expect(bottomReachDp(0.f, Style::Full, 76.5f) == 77, "bottom reach: Full width, rounded up");
        expect(bottomReachDp(nan, Style::Fit, 28.f) == 0 && bottomReachDp(0.f, Style::Fit, nan) == 4 + int(kBarDp),
               "bottom reach: garbage: nothing, or one row");

        // a drop on the rows: the bottom row first, then up; along a row by x
        std::vector<Point> c;
        for (int i = 0; i < 20; ++i)
            c.push_back({ 350.f + 36.f * float(i % 17), 704.f - 24.f * float(i / 17) });
        expect(dropSlotRows(c, 340.f, 704.f) == 0, "rows slot: left of the first pin: first");
        expect(dropSlotRows(c, 400.f, 700.f) == 2, "rows slot: along the bottom row");
        expect(dropSlotRows(c, 340.f, 680.f) == 17, "rows slot: the head of the row above");
        expect(dropSlotRows(c, 420.f, 682.f) == 19, "rows slot: inside the row above");
        expect(dropSlotRows(c, 900.f, 650.f) == 20, "rows slot: above the top row, past its end: the end");
        expect(dropSlotRows(c, 400.f, 719.f) == 2, "rows slot: below the bottom row: the bottom row");
        expect(dropSlotRows(std::vector<Point>(c.begin(), c.begin() + 3), 380.f, 690.f) == dropSlot({ 350.f, 386.f, 422.f }, 380.f),
               "rows slot: one row is the row's slot as built");
        expect(dropSlotRows(c, nan, 700.f) == 20, "rows slot: nan: the end");

        // the drop band reaches over the rows
        Zones z;
        z.w = 1280.f;
        z.h = 720.f;
        z.bottomBandDp = 4.f + 76.f + 8.f;
        expect(targetAt(z, 640.f, 720.f - 70.f) == int(Edge::Bottom), "rows target: over the third row: the bottom bar");
        expect(targetAt(z, 640.f, 720.f - 100.f) == -1, "rows target: above it: none");
    }

    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("newui pin bar: all tests pass\n");
    return 0;
}
