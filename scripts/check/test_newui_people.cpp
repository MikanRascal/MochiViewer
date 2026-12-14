// #703 Tests for the People panel's pure rules (indra/newview/ssnewuipeoplelist.h, task 21, board 9):
// the default view (Nearby), the view order and the routing words, the range groups, by distance within each,
// the counts and the distance text (checked by bits: never "nan").
#include "ssnewuipeoplelist.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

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
sspeople::Item person(bool isFriend, float dist, const char* id = "")
{
    sspeople::Item i;
    i.isFriend = isFriend;
    i.dist     = dist;
    i.id       = id;
    return i;
}
// Someone in this region (and, with `parcel`, on this parcel); `region` false: a nearby region.
sspeople::Item here(bool isFriend, float dist, const char* id, bool parcel = false, bool region = true)
{
    sspeople::Item i = person(isFriend, dist, id);
    i.onParcel       = parcel;
    i.inRegion       = region;
    return i;
}
std::string ids(const std::vector<sspeople::Item>& v, const std::vector<size_t>& o)
{
    std::string s;
    for (size_t i : o)
        s += v[i].id + ",";
    return s;
}
} // namespace

int main()
{
    using namespace sspeople;

    // The default view and the board's order: Nearby, Friends, Groups, Recent, Blocked.
    expect(kDefaultView == int(ViewId::Nearby), "the default view is Nearby");
    expect(std::strcmp(viewName(0), "Nearby") == 0 && std::strcmp(viewName(1), "Friends") == 0 &&
               std::strcmp(viewName(2), "Groups") == 0 && std::strcmp(viewName(3), "Recent") == 0 &&
               std::strcmp(viewName(4), "Blocked") == 0,
           "view names in board 9's order");
    expect(clampView(0) == 0 && clampView(4) == 4, "a good view stays");
    expect(clampView(-1) == kDefaultView && clampView(5) == kDefaultView && clampView(1000000) == kDefaultView,
           "a garbage saved view loads the default (Nearby)");
    expect(viewFromArg("nearby_panel") == int(ViewId::Nearby) && viewFromArg("friends_panel") == int(ViewId::Friends) &&
               viewFromArg("groups_panel") == int(ViewId::Groups) && viewFromArg("recent_panel") == int(ViewId::Recent) &&
               viewFromArg("blocked_panel") == int(ViewId::Blocked),
           "the classic tab names pick their view");
    expect(viewFromArg("nearby") == 0 && viewFromArg("friends") == 1 && viewFromArg("people:groups_panel") == 2,
           "short names and people:<tab> too");
    expect(viewFromArg("") == -1 && viewFromArg("bogus") == -1, "no view named: none (a plain open keeps its view)");

    // Decision 19: the place groups, first fit: within chat range (the edge counts), on this parcel, in this
    // region, in nearby regions.
    expect(placeOf(3.f, 20.f, false, false) == 0 && placeOf(20.f, 20.f, false, false) == 0, "chat range first, edge inclusive");
    expect(placeOf(20.1f, 20.f, true, true) == 1, "out of chat range on this parcel: On this parcel");
    expect(placeOf(3.f, 20.f, true, true) == 0, "in chat range and on the parcel: Within chat range (first fit)");
    expect(placeOf(40.f, 20.f, false, true) == 2, "in the region, another parcel: In this region");
    expect(placeOf(40.f, 20.f, false, false) == 3, "another region: In nearby regions");
    expect(placeOf(40.f, 20.f, true, false) == 3, "a parcel test outside the region counts for nothing");
    const float nan = std::numeric_limits<float>::quiet_NaN();
    expect(placeOf(nan, 20.f, true, true) == 1, "an unknown distance is never in chat range; the parcel still places them");
    expect(placeOf(nan, 20.f, false, false) == 3, "unknown distance in another region: nearby regions");
    expect(placeOf(5.f, nan, false, true) == 2, "an unknown chat range: nobody is within it");
    expect(std::strcmp(groupLabel(0), "Within chat range") == 0 && std::strcmp(groupLabel(1), "On this parcel") == 0 &&
               std::strcmp(groupLabel(2), "In this region") == 0 && std::strcmp(groupLabel(3), "In nearby regions") == 0 &&
               std::strcmp(groupLabel(4), "") == 0 && std::strcmp(groupLabel(-1), "") == 0,
           "the board's group words, nothing for a bad group");
    expect(kPlaces == 4, "four place groups");

    // Ordering (decision 19, owner 2026-11-30): by group, then by distance; friends are not put first.
    {
        std::vector<Item> v = { here(false, 8.f, "pip"), here(true, 31.f, "fern", true), here(false, 52.f, "hollis", false),
                                here(true, 3.f, "wren"), here(false, 140.f, "rowan", false, false), here(false, 19.f, "tamsin"),
                                here(true, 12.f, "juniper"), here(false, 24.f, "otto", true) };
        expect(ids(v, order(v, 20.f)) == "wren,pip,juniper,tamsin,otto,fern,hollis,rowan,",
               "groups by place, then nearest; a friend is not put before a nearer stranger");
    }
    // Stable on a tie (names were sorted before).
    {
        std::vector<Item> v = { person(false, 5.f), person(false, 5.f), person(false, 5.f) };
        v[0].sortName = "a"; v[1].sortName = "b"; v[2].sortName = "c";
        const auto o = order(v, 20.f);
        expect(o.size() == 3 && o[0] == 0 && o[1] == 1 && o[2] == 2, "equal distance keeps the incoming (name) order");
    }
    // NaN distance sorts last in its group, never breaks the sort.
    {
        std::vector<Item> v = { here(false, nan, "u1"), here(false, 4.f, "k"), here(false, nan, "u2"), here(false, 30.f, "r") };
        expect(ids(v, order(v, 20.f)) == "k,r,u1,u2,", "within: 4 m; region: 30 m, then the unknown distances in their order");
    }

    // Lines: a header per non-empty group with its count, then its people.
    {
        std::vector<Item> v = { here(true, 3.f, "a"), here(false, 8.f, "b"), here(false, 30.f, "c", true), here(false, 52.f, "d"),
                                here(false, 140.f, "e", false, false) };
        const auto        ls = lines(v, 20.f);
        expect(ls.size() == 9, "four headers and five people");
        expect(ls[0].header && ls[0].group == 0 && ls[0].count == 2, "Within chat range, 2");
        expect(!ls[1].header && ls[1].item == 0 && !ls[2].header && ls[2].item == 1, "its people in order");
        expect(ls[3].header && ls[3].group == 1 && ls[3].count == 1 && ls[4].item == 2, "On this parcel, 1");
        expect(ls[5].header && ls[5].group == 2 && ls[5].count == 1 && ls[6].item == 3, "In this region, 1");
        expect(ls[7].header && ls[7].group == 3 && ls[7].count == 1 && ls[8].item == 4, "In nearby regions, 1");
    }
    // An empty group has no header; nobody: no lines.
    {
        std::vector<Item> v = { here(false, 100.f, "x") };
        const auto        ls = lines(v, 20.f);
        expect(ls.size() == 2 && ls[0].header && ls[0].group == 2 && ls[0].count == 1, "only In this region when nobody is nearer");
        expect(lines({}, 20.f).empty(), "nobody: no lines");
    }
    // Other views are plain lists (no headers).
    {
        std::vector<Item> v = { person(false, 0.f), person(true, 0.f) };
        const auto        ls = plainLines(v.size());
        expect(ls.size() == 2 && !ls[0].header && ls[1].item == 1, "plain lines have no headers");
    }

    // Distance text: whole metres, "3 m"; nothing for a value that is not a distance.
    expect(distText(3.f) == "3 m" && distText(12.4f) == "12 m" && distText(12.6f) == "13 m", "whole metres");
    expect(distText(0.f) == "0 m", "zero");
    expect(distText(-1.f).empty() && distText(nan).empty() && distText(std::numeric_limits<float>::infinity()).empty(),
           "negative, nan and infinity read as nothing (never \"nan\")");
    expect(distText(4096.f) == "4096 m" && distText(1e9f) == "99999 m", "huge is capped");

    // The picture's stand-in: the name's first letter (a whole UTF-8 letter; a cut one is nothing).
    expect(firstLetter("Pip Larkspur") == "P" && firstLetter("wren") == "W" && firstLetter("  Fern") == "F", "first letter, upper-cased");
    expect(firstLetter("\xC3\xA9lan") == "\xC3\xA9" && firstLetter("\xE6\x97\xA5\xE6\x9C\xAC") == "\xE6\x97\xA5", "a UTF-8 letter whole");
    expect(firstLetter("").empty() && firstLetter("   ").empty() && firstLetter("\xC3").empty(), "none, blank, cut: nothing");

    // Fix round 1: the order is steady. A first build sorts; a later one keeps the order people were in.
    {
        std::vector<Item> v = { person(false, 10.f, "a"), person(false, 12.f, "b"), person(false, 14.f, "c") };
        const std::vector<std::string> prev = { "a", "b", "c" };
        // b is now nearer than a by 1 m: no move (hysteresis: past a neighbour by more than 2 m only)
        v[0].dist = 11.f; v[1].dist = 10.f;
        expect(ids(v, arrange(v, prev, 35.f, false)) == "a,b,c,", "1 m past a neighbour: no move");
        v[0].dist = 15.f; v[1].dist = 10.f; v[2].dist = 14.f;
        expect(ids(v, arrange(v, prev, 35.f, false)) == "b,a,c," || ids(v, arrange(v, prev, 35.f, false)) == "b,c,a,",
               "past a neighbour by more than 2 m: moves");
        // frozen (the pointer is over the list): never moves, whatever the distances
        v[0].dist = 30.f; v[1].dist = 1.f; v[2].dist = 2.f;
        expect(ids(v, arrange(v, prev, 35.f, true)) == "a,b,c,", "frozen: same order");
        // no previous order: sorted
        expect(ids(v, arrange(v, {}, 35.f, false)) == "b,c,a,", "no previous order: sorted");
    }
    {
        // arrivals at the end of their range group while frozen; departures dropped
        std::vector<Item> v = { person(false, 5.f, "a"), person(false, 40.f, "z"), person(false, 1.f, "new"), person(false, 50.f, "far") };
        const std::vector<std::string> prev = { "a", "gone", "z" };
        expect(ids(v, arrange(v, prev, 20.f, true)) == "a,new,z,far,", "frozen: arrivals end their range group, departures leave");
        // a person crossing the chat range while frozen: groups stay contiguous
        std::vector<Item> w = { person(false, 30.f, "a"), person(false, 5.f, "b") };
        expect(ids(w, arrange(w, { "a", "b" }, 20.f, true)) == "b,a,", "frozen: range still outranks (contiguous groups)");
        // by distance in the steady order too: friendship doesn't move anyone
        std::vector<Item> f = { person(false, 5.f, "a"), person(true, 9.f, "f") };
        expect(ids(f, arrange(f, { "a" }, 20.f, false)) == "a,f,", "an arriving friend takes its place by distance");
        expect(ids(f, arrange(f, { "a" }, 20.f, true)) == "a,f,", "frozen: an arriving friend waits at the end of its group");
        std::vector<Item> g = { person(false, 9.f, "a"), person(true, 15.f, "f") };
        expect(ids(g, arrange(g, { "a", "f" }, 20.f, false)) == "a,f,", "a friend further away stays after a nearer stranger");
        std::vector<Item> h = { person(true, 9.f, "f"), person(false, 1.f, "a") };
        expect(ids(h, arrange(h, { "f", "a" }, 20.f, false)) == "a,f,", "a clearly nearer stranger passes a friend");
        std::vector<Item> k = { person(true, 9.f, "f1"), person(true, 8.f, "f2") };
        expect(ids(k, arrange(k, { "f1", "f2" }, 20.f, false)) == "f1,f2,", "between friends: the 2 m hysteresis");
        // a friend in a further group stays in that group
        std::vector<Item> m = { here(false, 5.f, "a"), here(true, 40.f, "f", true) };
        expect(ids(m, arrange(m, { "f", "a" }, 20.f, false)) == "a,f,", "groups before friends");
        // a person moving to another place group while frozen: the groups stay whole
        std::vector<Item> w2 = { here(false, 40.f, "x", false), here(false, 30.f, "y", true) };
        expect(ids(w2, arrange(w2, { "x", "y" }, 20.f, true)) == "y,x,", "frozen: On this parcel stays before In this region");
    }
    {
        // an unknown distance sorts last in its group and never breaks the arrangement
        std::vector<Item> v = { person(false, nan, "u"), person(false, 4.f, "k") };
        expect(ids(v, arrange(v, { "u", "k" }, 20.f, false)) == "k,u,", "unknown distance last (further away)");
    }

    expect(!known(unknownDist()) && placeOf(unknownDist(), 20.f, false, true) == 2 && distText(unknownDist()).empty(),
           "unknownDist: no distance, never in chat range");

    // Decision 19: the marks after the name, at most two, the live ones first (speaking, typing, notes).
    expect(marksShown(false, false, false) == 0u, "no marks");
    expect(marksShown(true, false, false) == kMarkSpeaking && marksShown(false, true, false) == kMarkTyping &&
               marksShown(false, false, true) == kMarkNotes,
           "each mark alone");
    expect(marksShown(true, true, false) == (kMarkSpeaking | kMarkTyping), "speaking and typing");
    expect(marksShown(false, true, true) == (kMarkTyping | kMarkNotes), "typing and notes");
    expect(marksShown(true, false, true) == (kMarkSpeaking | kMarkNotes), "speaking and notes");
    expect(marksShown(true, true, true) == (kMarkSpeaking | kMarkTyping), "all three: the live two win, notes wait");

    // The new account's chip: its age in words while it is no older than the classic age alert's value (7).
    expect(ageChip(2, 7) == "2 days" && ageChip(1, 7) == "1 day" && ageChip(7, 7) == "7 days", "days in words, the threshold included");
    expect(ageChip(0, 7) == "under a day", "a first day");
    expect(ageChip(8, 7).empty() && ageChip(4000, 7).empty(), "older: no chip");
    expect(ageChip(-1, 7).empty() && ageChip(-2, 7).empty(), "unknown or hidden age: no chip");
    expect(ageChip(3, -1).empty() && ageChip(0, -5).empty(), "a garbage threshold: no chip");
    expect(ageChip(30, 30) == "30 days", "the threshold is the setting's");

    // The account's age in the tooltip.
    expect(accountAge(-1).empty(), "unknown: nothing");
    expect(accountAge(-2) == "account age hidden", "hidden by its owner");
    expect(accountAge(0) == "account under a day old" && accountAge(1) == "account 1 day old" && accountAge(2) == "account 2 days old",
           "days");
    expect(accountAge(30) == "account 30 days old" && accountAge(31) == "account 1 month old" && accountAge(200) == "account 6 months old",
           "months after a month");
    expect(accountAge(364) == "account 12 months old" && accountAge(365) == "account 1 year old" && accountAge(1500) == "account 4 years old",
           "years after a year");

    // When they arrived (the radar's first sight of them).
    expect(arrived(-1).empty(), "unknown: nothing");
    expect(arrived(0) == "Arrived just now" && arrived(59) == "Arrived just now", "under a minute");
    expect(arrived(60) == "Arrived 1 min ago" && arrived(12 * 60 + 5) == "Arrived 12 min ago", "minutes");
    expect(arrived(3600) == "Arrived 1 h ago" && arrived(3 * 3600 + 1800) == "Arrived 3 h ago", "hours");

    // The first line of your notes, cut whole (UTF-8) with an ellipsis.
    expect(notesLine("lent me the bunting") == "lent me the bunting", "short notes whole");
    expect(notesLine("\n  first line  \nsecond") == "first line", "the first line with words, trimmed");
    expect(notesLine("").empty() && notesLine(" \n\t ").empty(), "no notes");
    expect(notesLine(std::string(80, 'x'), 10) == "xxxxxxxxxx\xE2\x80\xA6", "a long line cut with an ellipsis");
    expect(notesLine("\xC3\xA9\xC3\xA9\xC3\xA9", 2) == "\xC3\xA9\xC3\xA9\xE2\x80\xA6", "cut between letters, never inside one");

    // The row's tooltip, laid out (rule 3.6): the name, the group and distance, sitting, arrival and age, notes.
    {
        Tip t;
        t.name = "Otto Brindle"; t.group = 1; t.dist = "24 m"; t.sitting = true; t.arrivedSecs = 12 * 60; t.ageDays = 1500;
        t.notes = "lent me the bunting";
        expect(tipText(t) == "Otto Brindle\nOn this parcel, 24 m \xC2\xB7 sitting\nArrived 12 min ago \xC2\xB7 account 4 years old\n"
                             "Your notes: lent me the bunting",
               "board 19's tooltip");
        Tip u;
        u.name = "Rowan Pike"; u.group = 3;
        expect(tipText(u) == "Rowan Pike\nIn nearby regions", "no distance, nothing known: the name and the group");
        u.arrivedSecs = 30;
        expect(tipText(u) == "Rowan Pike\nIn nearby regions\nArrived just now", "arrival alone");
        u.arrivedSecs = -1; u.ageDays = 3;
        expect(tipText(u) == "Rowan Pike\nIn nearby regions\naccount 3 days old", "age alone");
    }

    // Lines of two heights (a range's line 28 dp, a person 22 dp): what fits, the last first line, reveal.
    {
        std::vector<Line> ls(6);
        ls[0].header = true; ls[3].header = true;
        expect(lineHeight(ls[0]) == 28.f && lineHeight(ls[1]) == 22.f, "28 dp lines, 22 dp rows");
        expect(fitFrom(ls, 0, 100.f) == 4, "28+22+22 = 72, +28 = 100: four fit");
        expect(fitFrom(ls, 0, 99.f) == 3, "a line that does not whole fit is not counted");
        expect(fitFrom(ls, 0, 1.f) == 1, "at least one");
        expect(fitFrom(ls, 6, 100.f) == 0, "nothing past the end");
        // anchored at the end: lines 5, 4, 3(28) = 72; + 2 = 94; + 1 = 116 > 100
        expect(lastFirst(ls, 100.f) == 2, "the first line that still shows the last");
        expect(lastFirst(ls, 1000.f) == 0, "all fit: first is 0");
        expect(revealFirst(ls, 0, 5, 100.f) == 2, "revealing the last line scrolls just enough");
        expect(revealFirst(ls, 4, 1, 100.f) == 1, "revealing above scrolls up to it");
        expect(revealFirst(ls, 0, 2, 100.f) == 0, "already visible: unchanged");
    }

    if (gFailures)
        return 1;
    std::printf("ok\n");
    return 0;
}
