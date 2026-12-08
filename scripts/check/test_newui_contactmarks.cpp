// Tests for indra/newview/ssnewuicontactmarks.h: Contacts and permissions (#703, decision 21 A, board 21).
// A friend's row marks what they let you do (a pin: find them on the map; a pencil: edit their objects),
// packed at the right, nothing for a stranger, a group or a name RLVa hides; each mark names itself. The
// person card opens on a half-second rest on a friend's row, closes after a grace off the row and the card,
// stays when a click pinned it, never opens while a button is held, and is not reopened at once on the row
// it was closed under. Built and run by scripts/check/checks/newui_contactmarks.py.
#include "ssnewuicontactmarks.h"

#include <cstdio>
#include <limits>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

using sscontact::Mark;
using sscontact::Rest;

static void marks()
{
    // board 21: pin then pencil; packed (a lone pencil is the only mark, at the right end)
    CHECK((sscontact::marks(true, true, { true, true }) == std::vector<Mark>{ Mark::Map, Mark::Edit }));
    CHECK((sscontact::marks(true, true, { true, false }) == std::vector<Mark>{ Mark::Map }));
    CHECK((sscontact::marks(true, true, { false, true }) == std::vector<Mark>{ Mark::Edit }));
    CHECK(sscontact::marks(true, true, {}).empty());
    // a stranger or a group has none; nor a friend whose name RLVa hides
    CHECK(sscontact::marks(false, true, { true, true }).empty());
    CHECK(sscontact::marks(true, false, { true, true }).empty());
    // each names itself; the set's icons
    CHECK(std::string(sscontact::tip(Mark::Map)) == "Lets you find them on the map");
    CHECK(std::string(sscontact::tip(Mark::Edit)) == "Lets you edit their objects");
    CHECK(std::string(sscontact::icon(Mark::Map)) == "NewUI_Place_Icon");
    CHECK(std::string(sscontact::icon(Mark::Edit)) == "NewUI_EditObjects_Icon");
    const sscontact::MarkTips t = sscontact::markTips({ Mark::Edit });
    CHECK(t.map.empty() && t.edit == "Lets you edit their objects");
}

static void rest()
{
    Rest r;
    // half a second on Wren's row: her card
    CHECK(r.update("wren", false, false, false, 10.0) == Rest::Do::None);
    CHECK(r.update("wren", false, false, false, 10.4) == Rest::Do::None);
    CHECK(r.update("wren", false, false, false, 10.5) == Rest::Do::Open && r.shown == "wren");
    // onto the card: stays; back to the row: stays
    CHECK(r.update("", true, false, true, 11.0) == Rest::Do::None);
    CHECK(r.update("wren", false, false, true, 12.0) == Rest::Do::None);
    // off both: a grace, then closed
    CHECK(r.update("", false, false, true, 13.0) == Rest::Do::None);
    CHECK(r.update("", false, false, true, 13.2) == Rest::Do::None);
    CHECK(r.update("", true, false, true, 13.25) == Rest::Do::None); // (back on the card within the grace: kept)
    CHECK(r.update("", false, false, true, 13.3) == Rest::Do::None);
    CHECK(r.update("", false, false, true, 13.7) == Rest::Do::Close && r.shown.empty());

    // crossing the list on the way elsewhere: nothing opens
    Rest c;
    CHECK(c.update("a", false, false, false, 1.0) == Rest::Do::None);
    CHECK(c.update("b", false, false, false, 1.2) == Rest::Do::None);
    CHECK(c.update("c", false, false, false, 1.4) == Rest::Do::None);
    CHECK(c.update("", false, false, false, 1.6) == Rest::Do::None && c.shown.empty());

    // a button held (a press, a drag): no card, and the rest starts when it is up
    Rest h;
    CHECK(h.update("wren", false, true, false, 1.0) == Rest::Do::None);
    CHECK(h.update("wren", false, true, false, 2.0) == Rest::Do::None);
    CHECK(h.update("wren", false, false, false, 2.3) == Rest::Do::None);
    CHECK(h.update("wren", false, false, false, 2.5) == Rest::Do::Open);

    // resting on another friend's row while a rested card shows: theirs instead
    Rest m;
    m.update("a", false, false, false, 0.0);
    CHECK(m.update("a", false, false, false, 0.5) == Rest::Do::Open);
    CHECK(m.update("b", false, false, true, 0.6) == Rest::Do::None);
    CHECK(m.update("b", false, false, true, 1.1) == Rest::Do::Open && m.shown == "b");

    // a click inside the card pinned it: the pointer leaving does not close it
    Rest p;
    p.update("wren", false, false, false, 0.0);
    p.update("wren", false, false, false, 0.6);
    p.pin("wren");
    CHECK(p.update("", false, false, true, 1.0) == Rest::Do::None);
    CHECK(p.update("", false, false, true, 5.0) == Rest::Do::None && p.shown == "wren");
    // closed by its own rules (a press elsewhere, Esc) under the pointer: not reopened until the row is left
    Rest q;
    q.update("wren", false, false, false, 0.0);
    CHECK(q.update("wren", false, false, false, 0.5) == Rest::Do::Open);
    CHECK(q.update("wren", false, false, false, 0.6) == Rest::Do::None); // (the card closed: cardShown false)
    CHECK(q.shown.empty());
    CHECK(q.update("wren", false, false, false, 3.0) == Rest::Do::None);
    q.update("", false, false, false, 3.1);
    q.update("wren", false, false, false, 3.2);
    CHECK(q.update("wren", false, false, false, 3.7) == Rest::Do::Open);

    // a garbage clock changes nothing
    Rest g;
    CHECK(g.update("wren", false, false, false, std::numeric_limits<double>::quiet_NaN()) == Rest::Do::None);
    CHECK(g.update("wren", false, false, false, std::numeric_limits<double>::infinity()) == Rest::Do::None);
}

int main()
{
    marks();
    rest();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("contact marks tests pass\n");
    return 0;
}
