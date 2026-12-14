// #703 Tests for the panel frame's "where it lives" menu (indra/newview/ssnewuiwindowwhere.h):
// the rows per panel and their order, the classic link last and set apart, what each choice does.
#include "ssnewuiwindowwhere.h"

#include <cstdio>
#include <cstring>
#include <set>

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
} // namespace

int main()
{
    using namespace sswhere;

    // Floating, docking not built: Float (ticked), the way back to the first place, classic last.
    {
        Context c;
        c.kind = "inventory";
        const auto r = rows(c);
        expect(r.size() == 3, "inventory floating: three rows");
        expect(r.size() == 3 && r[0].choice == Choice::Float && r[0].check && r[0].on, "Float first, ticked");
        expect(r.size() == 3 && r[1].choice == Choice::ResetPlace && !r[1].lineAbove, "reset second");
        expect(!r.empty() && r.back().choice == Choice::Classic, "classic is the last row");
        expect(!r.empty() && r.back().lineAbove, "classic is set apart by a line");
        expect(!r.empty() && std::strcmp(r.back().label, "Open classic Inventory") == 0, "classic label names the classic window");
        for (const auto& row : r)
            if (row.choice == Choice::DockLeft || row.choice == Choice::DockRight || row.choice == Choice::DockBottom)
                expect(false, "no dock rows until docking exists");
    }
    // Docking built: the decision's four rows in its order, then classic.
    {
        Context c;
        c.kind = "people";
        c.canDock = true;
        c.now     = Placement::DockRight;
        const auto r = rows(c);
        expect(r.size() == 5, "docking: four placements and classic");
        const Choice order[] = { Choice::DockLeft, Choice::DockRight, Choice::DockBottom, Choice::Float, Choice::Classic };
        for (size_t i = 0; i < r.size() && i < 5; ++i)
            expect(r[i].choice == order[i], "decision 3's order");
        expect(r.size() == 5 && !r[0].on && r[1].on && !r[2].on && !r[3].on, "only the current placement is ticked");
        expect(r.size() == 5 && r[4].lineAbove && !r[3].lineAbove, "only classic has a line above");
        c.now = Placement::Floating;
        const auto f = rows(c);
        expect(f.size() == 5 && f[3].on && !f[0].on && !f[1].on && !f[2].on, "floating ticks Float");
    }
    // Docked in a corner: no row is ticked (words cannot say which corner; task 17a).
    {
        Context c;
        c.kind    = "inventory";
        c.canDock = true;
        c.now     = Placement::DockCorner;
        const auto r = rows(c);
        bool ticked = false;
        for (const auto& row : r)
            ticked = ticked || row.on;
        expect(r.size() == 5 && !ticked, "a corner ticks no row");
    }
    // No room on an edge: its row greyed, with the reason in its words (rule 6.2); the spot it is at
    // is never greyed.
    {
        Context c;
        c.kind      = "people";
        c.canDock   = true;
        c.roomLeft  = false;
        c.roomRight = true;
        c.roomBottom = false;
        const auto r = rows(c);
        expect(r.size() == 5 && r[0].off && std::strcmp(r[0].label, "Dock left (no room)") == 0, "no room on the left: greyed, says why");
        expect(r.size() == 5 && !r[1].off && std::strcmp(r[1].label, "Dock right") == 0, "room on the right: as it is");
        expect(r.size() == 5 && r[2].off && std::strcmp(r[2].label, "Dock at the bottom (no room)") == 0, "no room at the bottom");
        expect(r.size() == 5 && !r[3].off && !r[4].off, "Float and classic never greyed");
        c.now = Placement::DockLeft;
        const auto at = rows(c);
        expect(at.size() == 5 && !at[0].off && at[0].on, "the spot it is at: ticked, not greyed");
    }
    // Docked to a side edge or in a corner: "Collapse to the edge" after Float (decision 3, rule 2.3);
    // absent from the menu of a panel that is not (rule 2.10).
    {
        Context c;
        c.kind        = "people";
        c.canDock     = true;
        c.now         = Placement::DockCorner;
        c.canCollapse = true;
        const auto r = rows(c);
        expect(r.size() == 6 && r[4].choice == Choice::Collapse && std::strcmp(r[4].label, "Collapse to the edge") == 0,
               "collapse after Float, in the decision's words");
        expect(r.size() == 6 && !r[4].check && !r[4].on && !r[4].off && !r[4].lineAbove, "an action: no tick, never greyed");
        expect(r.size() == 6 && r[5].choice == Choice::Classic, "classic still last");
        c.canCollapse = false;
        bool has = false;
        for (const auto& row : rows(c))
            has = has || row.choice == Choice::Collapse;
        expect(!has, "not docked to a side edge: no collapse row");
        expect(placementOf(Choice::Collapse, Placement::DockLeft) == Placement::DockLeft, "collapse leaves the placement");
    }
    // A panel with no classic counterpart ends with its placements; nothing set apart.
    {
        Context c;
        c.kind = "settings";
        const auto r = rows(c);
        expect(!r.empty() && r.back().choice != Choice::Classic, "no classic row without a classic window");
        bool line = false;
        for (const auto& row : r)
            line = line || row.lineAbove;
        expect(!line, "no line when classic is absent");
    }
    // #1013 decision 3's third placement: "Own window" right after Float where the panel can pop out (the
    // native-only windows); out, it is the ticked row and no in-viewer placement is; absent elsewhere.
    {
        Context c;
        c.canOwnWindow = true;
        const auto in = rows(c);
        expect(in.size() == 3 && in[0].choice == Choice::Float && in[0].on, "in the viewer: Float ticked");
        expect(in.size() == 3 && in[1].choice == Choice::OwnWindow && in[1].check && !in[1].on && !in[1].off &&
                   std::strcmp(in[1].label, "Own window") == 0,
               "Own window after Float, a placement (tick column), the glossary's words");
        expect(in.size() == 3 && in[2].choice == Choice::ResetPlace, "the way back to the first place last");
        c.ownWindow = true;
        const auto out = rows(c);
        expect(out.size() == 3 && !out[0].on && out[1].on, "out: Own window ticked, Float not");
        Context d;
        d.kind         = "people";
        d.canDock      = true;
        d.canCollapse  = true;
        d.now          = Placement::DockLeft;
        d.canOwnWindow = true;
        d.ownWindow    = true;
        const auto docked = rows(d);
        bool ticked = false, collapse = false;
        for (const auto& row : docked)
        {
            ticked   = ticked || (row.on && row.choice != Choice::OwnWindow);
            collapse = collapse || row.choice == Choice::Collapse;
        }
        expect(docked.size() == 6 && docked[4].choice == Choice::OwnWindow && docked[4].on, "docking menus: after Float");
        expect(!ticked && !collapse, "out: no dock row ticked, nothing to collapse");
        expect(docked.back().choice == Choice::Classic, "classic still last");
        Context none;
        for (const auto& row : rows(none))
            expect(row.choice != Choice::OwnWindow, "not offered where it cannot pop out");
        expect(placementOf(Choice::OwnWindow, Placement::DockRight) == Placement::DockRight, "its in-viewer placement is kept");
    }
    // Every row has a label and a choice appears once; classic never anywhere but last.
    {
        const char* kinds[] = { "chat", "people", "inventory", "settings", "" };
        for (const char* k : kinds)
            for (int dock = 0; dock < 2; ++dock)
            {
                Context c;
                c.kind    = k;
                c.canDock = dock != 0;
                const auto r = rows(c);
                std::set<int> seen;
                for (size_t i = 0; i < r.size(); ++i)
                {
                    expect(r[i].label && r[i].label[0], "row has a label");
                    expect(seen.insert(int(r[i].choice)).second, "no repeated choice");
                    expect(r[i].choice != Choice::Classic || i + 1 == r.size(), "classic only last");
                }
            }
    }
    // Classic windows the panels stand for.
    expect(std::strcmp(classicFloater("chat"), "im_container") == 0, "chat: conversations");
    expect(std::strcmp(classicFloater("people"), "people") == 0, "people");
    expect(std::strcmp(classicFloater("inventory"), "inventory") == 0, "inventory");
    expect(classicFloater("settings")[0] == 0 && classicFloater("")[0] == 0, "unknown: none");
    expect(std::strcmp(classicLabel("chat"), "Open classic Conversations") == 0, "chat label");
    expect(std::strcmp(classicLabel("people"), "Open classic People") == 0, "people label");
    expect(std::strcmp(classicFloater("profile"), "profile") == 0, "profile");
    expect(std::strcmp(classicLabel("profile"), "Open classic profile") == 0, "profile label (board 9b's words)");
    expect(std::strcmp(classicFloater("group"), "group_profile") == 0 && std::strcmp(classicLabel("group"), "Open classic group") == 0,
           "group: the classic group floater, board 25's words");
    expect(std::strcmp(classicFloater("outfits"), "appearance") == 0 && std::strcmp(classicFloater("outfit_editor"), "appearance") == 0,
           "the outfit panels: classic Appearance (decision 22)");
    expect(std::strcmp(classicLabel("outfits"), "Open classic Appearance") == 0 &&
               std::strcmp(classicLabel("outfit_editor"), "Open classic Appearance") == 0,
           "the outfit panels' label");
    // the chat image preview: its ⋯ menu's last row opens the classic window for the same link
    expect(std::strcmp(classicFloater("image"), "chat_image_preview") == 0, "image");
    expect(std::strcmp(classicLabel("image"), "Open classic image preview") == 0, "image label");
    // What a choice does.
    expect(placementOf(Choice::DockLeft, Placement::Floating) == Placement::DockLeft, "dock left");
    expect(placementOf(Choice::DockRight, Placement::DockLeft) == Placement::DockRight, "dock right");
    expect(placementOf(Choice::DockBottom, Placement::Floating) == Placement::DockBottom, "dock bottom");
    expect(placementOf(Choice::Float, Placement::DockRight) == Placement::Floating, "float");
    expect(placementOf(Choice::ResetPlace, Placement::Floating) == Placement::Floating, "reset floats");
    expect(placementOf(Choice::Classic, Placement::DockRight) == Placement::DockRight, "classic leaves placement");
    expect(movesPanel(Choice::Float) && movesPanel(Choice::DockLeft) && movesPanel(Choice::ResetPlace) && !movesPanel(Choice::Classic),
           "only classic does not move the panel");
    // Menu position: right edge under the header button, flipped above when no room below, kept on screen.
    {
        const MenuAt a = menuAt(1000.f, 40.f, 62.f, 232.f, 120.f, 1280.f, 720.f);
        expect(a.x == 768.f && a.y == 66.f && !a.above, "under the button, right edges aligned");
        const MenuAt b = menuAt(1000.f, 600.f, 622.f, 232.f, 120.f, 1280.f, 720.f);
        expect(b.above && b.y == 596.f, "no room below: above the button");
        const MenuAt c = menuAt(100.f, 40.f, 62.f, 232.f, 120.f, 1280.f, 720.f);
        expect(c.x == 4.f, "kept inside the window's left edge");
    }
    if (!gFailures)
        std::printf("ok\n");
    return gFailures ? 1 : 0;
}
