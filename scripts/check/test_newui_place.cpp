// #703 Tests for the place field's pure rules (indra/newview/ssnewuiplacelist.h; board 1c, decision 1.1): the
// short list while nothing is typed (favourites, "Show N more", three recent places), the one ranked list
// once something is typed (full match first, then favourites, landmarks, places visited, regions, the
// search row; at most eight rows), a SLURL / Region/x/y/z / x/y/z read as one "Go to" row, the highlight
// and what Enter takes, the star's state and what its click does, and when an inventory change re-indexes.
// Garbage input is safe; compiled plain and with -ffast-math (no NaN in a label).
#include "ssnewuiplacelist.h"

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
using ssplace::Kind;
using ssplace::Place;
using ssplace::Row;

Place place(const std::string& name, const std::string& path, const std::string& key, bool here)
{
    Place p;
    p.name = name;
    p.path = path;
    p.key  = key;
    p.here = here;
    return p;
}
Place fav(const std::string& name, const std::string& key = {}) { return place(name, "Favourites", key.empty() ? name : key, false); }
Place lm(const std::string& name, const std::string& path, const std::string& key = {}) { return place(name, path, key.empty() ? name : key, false); }
Place rec(const std::string& name, bool here = false) { return place(name, "Teleport history", name, here); }
Place reg(const std::string& name) { return place(name, "Region", name, false); }

std::string labels(const std::vector<Row>& rows)
{
    std::string out;
    for (const Row& r : rows)
    {
        if (!out.empty())
            out += " | ";
        out += r.label;
    }
    return out;
}
std::string hits(const Row& r)
{
    std::string out;
    for (const auto& p : r.parts)
        out += (p.hit ? "[" : "") + p.text + (p.hit ? "]" : "");
    return out;
}

// Board 1c's own data.
std::vector<Place> boardFavourites() { return { fav("Mossgate Market"), fav("Harbour Lights Club"), fav("Owlmere Library"), fav("Lanternfall Quay") }; }
std::vector<Place> boardLandmarks()
{
    return { lm("Mossgate Ferry", "Landmarks \xe2\x80\xba Travel"), lm("Mosswood Chapel", "Landmarks \xe2\x80\xba 2019 \xe2\x80\xba Weddings"),
             lm("Lantern Shop", "Landmarks") };
}
std::vector<Place> boardRecent()
{
    // newest first: the first is where you are
    return { rec("Starfall Isle", true), rec("Saltmeadow Stables"), rec("Mossgate Market"), rec("Mossgate Ferry"), rec("Saltmeadow Stables"),
             rec("Quillhaven Gallery"), rec("Mossbank Commons") };
}

void emptyListBoard1c()
{
    const auto rows = ssplace::emptyList(boardFavourites(), boardRecent(), false);
    // Favourites, the four, Recent, the last three that are neither a favourite nor here, no repeats
    expect(labels(rows) == "Favourites | Mossgate Market | Harbour Lights Club | Owlmere Library | Lanternfall Quay | Recent | "
                           "Saltmeadow Stables | Mossgate Ferry | Quillhaven Gallery",
           "empty list: board 1c (favourites, then three recent: not a favourite, not here, no repeats)");
    expect(rows.size() == 9 && rows[0].kind == Kind::Heading && rows[5].kind == Kind::Heading, "empty list: two headings");
    expect(rows[1].kind == Kind::Favourite && rows[6].kind == Kind::Recent, "empty list: kinds");
    expect(rows[1].path.empty() && rows[6].path.empty(), "empty list: no path column (board 1c step 1)");
    expect(ssplace::firstSelectable(rows) == 1, "empty list: first selectable skips the heading");
    expect(ssplace::initialHighlight(rows, false) == -1, "empty list: nothing highlighted until an arrow key");
}

void emptyListShowMore()
{
    std::vector<Place> many;
    for (int i = 0; i < 9; ++i)
        many.push_back(fav("Place " + std::to_string(i)));
    auto rows = ssplace::emptyList(many, {}, false);
    // six, then "Show 3 more"; no Recent heading without recent places
    expect(rows.size() == 8, "show more: heading + six + more row");
    expect(rows.back().kind == Kind::More && rows.back().label == "Show 3 more", "show more: Show 3 more (rule 1.4)");
    rows = ssplace::emptyList(many, {}, true);
    expect(rows.size() == 10 && rows.back().label == "Place 8", "show more: all nine once asked");
    // exactly six: no more row
    many.resize(6);
    rows = ssplace::emptyList(many, {}, false);
    expect(rows.size() == 7 && rows.back().kind == Kind::Favourite, "six favourites: no more row");
    // nothing at all: empty
    expect(ssplace::emptyList({}, {}, false).empty(), "no favourites, no history: empty list");
    // only here in the history: no Recent heading
    expect(ssplace::emptyList({}, { rec("Here", true) }, false).empty(), "only here: no recent");
    // case-insensitive dedupe against favourites and among themselves
    rows = ssplace::emptyList({ fav("Moss Market") }, { rec("moss market"), rec("Ferry"), rec("FERRY"), rec("Quay"), rec("Bank") }, false);
    expect(labels(rows) == "Favourites | Moss Market | Recent | Ferry | Quay | Bank", "recent: folded dedupe, three");
    // empty names never listed
    rows = ssplace::emptyList({ fav("") }, { rec(""), rec("  ") }, false);
    expect(rows.empty(), "empty names skipped");
}

void typedBoard1c()
{
    const auto rows = ssplace::typedList("moss", boardFavourites(), boardLandmarks(), boardRecent(), { reg("Mossbank") });
    expect(labels(rows) == "Mossgate Market | Mossgate Ferry | Mosswood Chapel | Mossbank Commons | Mossbank | "
                           "Search Second Life for \xe2\x80\x9cmoss\xe2\x80\x9d",
           "typed: board 1c step 2 (favourites, landmarks, visited, region, search)");
    expect(rows[0].kind == Kind::Favourite && rows[0].path == "Favourites", "typed: favourite says Favourites");
    expect(rows[1].kind == Kind::Landmark && rows[1].path == "Landmarks \xe2\x80\xba Travel", "typed: landmark says its folder");
    expect(rows[2].path == "Landmarks \xe2\x80\xba 2019 \xe2\x80\xba Weddings", "typed: landmark deep folder");
    expect(rows[3].kind == Kind::Recent && rows[3].path == "Teleport history", "typed: visited says Teleport history");
    expect(rows[4].kind == Kind::Region && rows[4].path == "Region", "typed: region says Region");
    expect(rows[5].kind == Kind::Search && rows[5].path.empty(), "typed: search row last, no path");
    expect(hits(rows[0]) == "[Moss]gate Market", "typed: matched letters marked");
    expect(hits(rows[5]) == "Search Second Life for \xe2\x80\x9cmoss\xe2\x80\x9d", "typed: search row not marked");
    expect(ssplace::initialHighlight(rows, true) == 0, "typed: first row highlighted as soon as something is typed");
}

void typedRanking()
{
    // a name that matches in full goes first, whatever its kind
    auto rows = ssplace::typedList("lantern shop", boardFavourites(), boardLandmarks(), {}, {});
    expect(rows.size() == 2 && rows[0].label == "Lantern Shop", "typed: full match first");
    rows = ssplace::typedList("Quay", { fav("Lanternfall Quay") }, { lm("quay", "Landmarks") }, {}, {});
    expect(labels(rows) == "quay | Lanternfall Quay | Search Second Life for \xe2\x80\x9cQuay\xe2\x80\x9d", "typed: full landmark before partial favourite");
    // within a kind: prefix before inside, then shorter
    rows = ssplace::typedList("bay", {}, { lm("Old Bay Pier", "Landmarks"), lm("Bayside Long Name", "Landmarks"), lm("Bay Hut", "Landmarks") }, {}, {});
    expect(labels(rows) == "Bay Hut | Bayside Long Name | Old Bay Pier | Search Second Life for \xe2\x80\x9c" "bay\xe2\x80\x9d",
           "typed: prefix first, shorter first, then inside");
    // found by any part of its name and by its folder
    rows = ssplace::typedList("weddings chapel", {}, boardLandmarks(), {}, {});
    expect(rows.size() == 2 && rows[0].label == "Mosswood Chapel", "typed: words from name and folder");
    // a visited place already listed as a landmark or favourite is not repeated
    rows = ssplace::typedList("ferry", {}, boardLandmarks(), boardRecent(), {});
    expect(labels(rows) == "Mossgate Ferry | Search Second Life for \xe2\x80\x9c" "ferry\xe2\x80\x9d", "typed: visited not repeated");
    // here is still listed when typed (it is a place visited)
    rows = ssplace::typedList("starfall", {}, {}, boardRecent(), {});
    expect(rows.size() == 2 && rows[0].label == "Starfall Isle", "typed: here findable");
    // nothing matches: the search row alone
    rows = ssplace::typedList("zzz", boardFavourites(), boardLandmarks(), boardRecent(), {});
    expect(rows.size() == 1 && rows[0].kind == Kind::Search, "typed: no match, search row");
    // blank query: nothing (the empty list is the caller's)
    expect(ssplace::typedList("   ", boardFavourites(), {}, {}, {}).empty(), "typed: blank query, no rows");
}

void typedCaps()
{
    std::vector<Place> many;
    for (int i = 0; i < 20; ++i)
        many.push_back(lm("Moss " + std::to_string(i), "Landmarks"));
    auto rows = ssplace::typedList("moss", {}, many, {}, { reg("Mossbank"), reg("Mosshaven") });
    // six place rows, one region (room for it kept), the search row: eight
    expect(rows.size() == ssplace::kMaxRows, "caps: eight rows at most");
    expect(rows[5].kind == Kind::Landmark && rows[6].kind == Kind::Region && rows[7].kind == Kind::Search, "caps: 6 places, 1 region, search");
    rows = ssplace::typedList("moss", {}, many, {}, {});
    expect(rows.size() == 7, "caps: without regions six places and the search row");
    rows = ssplace::typedList("moss", {}, {}, {}, { reg("Mossbank"), reg("Mosshaven"), reg("Mossy") });
    expect(rows.size() == 4 && rows[0].label == "Mossy" && rows[2].label == "Mosshaven", "caps: regions alone, ranked (shorter first)");
}

void regionArrivesLate()
{
    const auto before = ssplace::typedList("moss", boardFavourites(), boardLandmarks(), boardRecent(), {});
    const auto after  = ssplace::typedList("moss", boardFavourites(), boardLandmarks(), boardRecent(), { reg("Mossbank") });
    // it joins under the rows shown, above the search row
    expect(after.size() == before.size() + 1 && after[4].kind == Kind::Region && after.back().kind == Kind::Search, "late region: above search");
    for (size_t i = 0; i + 1 < before.size(); ++i)
        expect(after[i].label == before[i].label, "late region: rows shown keep their places");
    // the highlight stays on its row, also on the search row (which moved down)
    expect(ssplace::keepHighlight(before, 2, after) == 2, "late region: highlight kept");
    expect(ssplace::keepHighlight(before, int(before.size()) - 1, after) == int(after.size()) - 1, "late region: search highlight follows its row");
    expect(ssplace::keepHighlight(before, -1, after) == -1, "keep: none stays none");
    expect(ssplace::keepHighlight(before, 99, after) == -1, "keep: garbage index");
    // a full-name region that arrives late does not jump ahead
    const auto full = ssplace::typedList("mossbank", {}, {}, { rec("Mossbank Commons") }, { reg("Mossbank") });
    expect(full[0].label == "Mossbank Commons" && full[1].label == "Mossbank", "late region: never moves ahead of shown rows");
}

void enterTakes()
{
    using ssplace::Enter;
    // Board 1c's own example (review C1): "moss" typed, Mossgate Market lit, a region lookup for "moss"
    // still out: Enter goes to Mossgate Market, never to a region called "moss".
    auto rows = ssplace::typedList("moss", boardFavourites(), boardLandmarks(), boardRecent(), {});
    Enter e = ssplace::enterTarget(rows, 0, false, "moss", true);
    expect(e.row == 0 && !e.regionByName && rows[0].label == "Mossgate Market", "enter: board 1c moss -> Mossgate Market, lookup out or not");
    e = ssplace::enterTarget(rows, 0, false, "moss", false);
    expect(e.row == 0 && !e.regionByName, "enter: highlighted first row");
    e = ssplace::enterTarget(rows, 2, true, "moss", true);
    expect(e.row == 2 && !e.regionByName, "enter: a row chosen with the arrows");
    // Enter takes the lit row, full stop (review I2): a partial first row is taken even when another row
    // matches in full further down
    rows = ssplace::typedList("mossbank", {}, {}, { rec("Mossbank Commons") }, { reg("Mossbank") });
    e = ssplace::enterTarget(rows, 0, false, "mossbank", false);
    expect(e.row == 0 && !e.regionByName, "enter: the lit row, not a full match below it");
    // no place matched: the search row is lit; with the region lookup out, a whole region name typed
    // goes to that region by name
    rows = ssplace::typedList("mossbank", {}, {}, {}, {});
    e = ssplace::enterTarget(rows, 0, false, "mossbank", true);
    expect(e.row == -1 && e.regionByName, "enter: no place matched, lookup out -> region by name");
    e = ssplace::enterTarget(rows, 0, false, "mossbank", false);
    expect(e.row == 0 && !e.regionByName && rows[0].kind == Kind::Search, "enter: no place matched, answered -> the search row");
    e = ssplace::enterTarget(rows, 0, true, "mossbank", true);
    expect(e.row == 0 && !e.regionByName, "enter: the search row chosen with the arrows searches");
    // nothing: no row (empty list)
    e = ssplace::enterTarget({}, -1, false, "", false);
    expect(e.row == -1 && !e.regionByName, "enter: nothing");
    e = ssplace::enterTarget(rows, 77, true, "x", false);
    expect(e.row == -1 && !e.regionByName, "enter: garbage index takes nothing");
    // a heading can never be taken
    rows = ssplace::emptyList(boardFavourites(), {}, false);
    e = ssplace::enterTarget(rows, 0, true, "", false);
    expect(e.row == -1, "enter: a heading is not a place");
}

void droppedHighlight()
{
    // a re-index dropped the lit row (fix round 2): the light stays on a nearby place, never -1
    const auto before = ssplace::typedList("moss", boardFavourites(), boardLandmarks(), boardRecent(), {});
    std::vector<Place> fewer = boardLandmarks();
    fewer.erase(fewer.begin() + 1); // Mosswood Chapel gone
    const auto after = ssplace::typedList("moss", boardFavourites(), fewer, boardRecent(), {});
    expect(ssplace::highlightAfter(before, 2, true, after, "moss") == 2, "dropped: the row now in its place");
    expect(ssplace::highlightAfter(before, 1, true, after, "moss") == 1, "dropped: a row that stays keeps it");
    const auto shorter = ssplace::typedList("moss", {}, {}, {}, {});
    expect(ssplace::highlightAfter(before, 3, true, shorter, "moss") == 0, "dropped: past the end -> the last row");
    expect(ssplace::highlightAfter(before, -1, false, after, "moss") == -1, "dropped: none stays none");
    const auto empty = ssplace::emptyList(boardFavourites(), boardRecent(), false);
    expect(ssplace::highlightAfter(empty, 6, true, ssplace::emptyList(boardFavourites(), {}, false), "") == 4, "dropped: never a heading");
}

void lateHighlight()
{
    // a late region that matches in full takes the light while the arrows were not used (review I2), so
    // what Enter does is always what is lit
    const auto before = ssplace::typedList("mossbank", {}, {}, { rec("Mossbank Commons") }, {});
    const auto after  = ssplace::typedList("mossbank", {}, {}, { rec("Mossbank Commons") }, { reg("Mossbank") });
    expect(ssplace::highlightAfter(before, 0, false, after, "mossbank") == 1, "late full region: lit");
    expect(ssplace::highlightAfter(before, 0, true, after, "mossbank") == 0, "late full region: the arrows' choice stays");
    // a partial region keeps the light where it was
    const auto partial = ssplace::typedList("moss", boardFavourites(), boardLandmarks(), boardRecent(), { reg("Mossbank") });
    const auto was     = ssplace::typedList("moss", boardFavourites(), boardLandmarks(), boardRecent(), {});
    expect(ssplace::highlightAfter(was, 0, false, partial, "moss") == 0, "late partial region: light stays");
    // a full-name place first already keeps it
    const auto lm  = ssplace::typedList("lantern shop", {}, boardLandmarks(), {}, {});
    const auto lm2 = ssplace::typedList("lantern shop", {}, boardLandmarks(), {}, { reg("Lantern Shop") });
    expect(ssplace::highlightAfter(lm, 0, false, lm2, "lantern shop") == 0, "late full region: a full place match keeps the light");
}

void arrows()
{
    const auto rows = ssplace::emptyList(boardFavourites(), boardRecent(), false);
    expect(ssplace::step(rows, -1, +1) == 1, "down from none: first place");
    expect(ssplace::step(rows, -1, -1) == 8, "up from none: last place");
    expect(ssplace::step(rows, 4, +1) == 6, "down skips the Recent heading");
    expect(ssplace::step(rows, 6, -1) == 4, "up skips the Recent heading");
    expect(ssplace::step(rows, 8, +1) == 1, "down wraps past the first heading");
    expect(ssplace::step(rows, 1, -1) == 8, "up wraps");
    expect(ssplace::step({}, -1, +1) == -1, "no rows: none");
    expect(ssplace::step(rows, 1000, +1) == 1, "garbage index: from the top");
}

void slurls()
{
    ssplace::Slurl s;
    expect(ssplace::parseSlurl("secondlife://Mossbank/128/96/24", s) && s.region == "Mossbank" && s.hasPos && s.x == 128.f && s.y == 96.f &&
               s.z == 24.f && !s.here,
           "slurl: secondlife://");
    expect(ssplace::slurlLabel(s, "Here") == "Go to Mossbank (128, 96, 24)", "slurl: board 1c step 3 label");
    expect(ssplace::parseSlurl("  Mossbank/128/96/24 ", s) && s.region == "Mossbank" && s.z == 24.f, "slurl: Region/x/y/z");
    expect(ssplace::parseSlurl("https://maps.secondlife.com/secondlife/Moss%20Bank/10/20/30?title=x", s) && s.region == "Moss Bank" &&
               s.x == 10.f && s.z == 30.f,
           "slurl: maps URL, %20, query dropped");
    expect(ssplace::parseSlurl("secondlife:///app/teleport/Mossbank/1/2/3", s) && s.region == "Mossbank" && s.y == 2.f, "slurl: app/teleport");
    expect(ssplace::parseSlurl("hop://grid.example:8002/Moss/5/6/7", s) && s.region == "Moss" && s.x == 5.f, "slurl: hop://");
    expect(ssplace::parseSlurl("SECONDLIFE://Mossbank", s) && s.region == "Mossbank" && !s.hasPos, "slurl: region only, any case");
    expect(ssplace::slurlLabel(s, "Here") == "Go to Mossbank", "slurl: label without coordinates");
    expect(ssplace::parseSlurl("128/96/24", s) && s.here && s.region.empty() && s.x == 128.f, "slurl: plain x/y/z is here");
    expect(ssplace::slurlLabel(s, "Starfall Isle") == "Go to Starfall Isle (128, 96, 24)", "slurl: x/y/z label names here");
    expect(ssplace::parseSlurl("12.6/0.4/99.5", s) && ssplace::slurlLabel(s, "R") == "Go to R (13, 0, 100)", "slurl: rounded in the label");
    expect(ssplace::parseSlurl("Moss Bank/128/64", s) && s.hasPos && s.x == 128.f && s.y == 64.f && s.z == 0.f, "slurl: missing z default");
    expect(ssplace::parseSlurl("secondlife://Moss Bank/128", s) && s.x == 128.f && s.y == 128.f && s.z == 0.f, "slurl: scheme, missing y z default");
    // a name with one slash and a number stays a name (review m7)
    expect(!ssplace::parseSlurl("Club 24/7", s), "slurl: Club 24/7 is a name");
    expect(!ssplace::parseSlurl("Moss Bank/128", s), "slurl: without a scheme, Region/x is a name");
    // clamped, never NaN
    expect(ssplace::parseSlurl("Moss/99999/-0/1e999", s) == false, "slurl: exponent / sign not a number");
    expect(ssplace::parseSlurl("Moss/99999/5/5", s) && s.x == ssplace::kMaxCoord, "slurl: clamped");
    // not SLURLs: plain names and junk
    expect(!ssplace::parseSlurl("moss", s), "slurl: a name is not one");
    expect(!ssplace::parseSlurl("moss bank", s), "slurl: words are not one");
    expect(!ssplace::parseSlurl("Moss/abc", s), "slurl: a word after the slash");
    expect(!ssplace::parseSlurl("1/2", s), "slurl: two numbers");
    expect(!ssplace::parseSlurl("1/2/3/4", s), "slurl: four numbers");
    expect(!ssplace::parseSlurl("/1/2/3", s), "slurl: no region before the slash");
    expect(!ssplace::parseSlurl("secondlife://", s), "slurl: scheme alone");
    expect(!ssplace::parseSlurl("secondlife:///app/agent/0000/about", s), "slurl: app link is not a place");
    expect(!ssplace::parseSlurl("http://example.com/page", s), "slurl: a web page is not one");
    expect(!ssplace::parseSlurl(std::string("Mo\x01ss/1/2/3"), s), "slurl: control characters");
    expect(!ssplace::parseSlurl(std::string(5000, 'a') + "/1/2/3", s), "slurl: absurdly long");
    expect(!ssplace::parseSlurl("", s), "slurl: empty");
    expect(ssplace::parseSlurl("secondlife://Moss%2/1/2/3", s) && s.region == "Moss%2", "slurl: bad escape kept literally");
    // the list for a SLURL is one row
    const auto rows = ssplace::slurlList(s, "Here");
    expect(rows.size() == 1 && rows[0].kind == Kind::Slurl && rows[0].label == "Go to Moss%2 (1, 2, 3)", "slurl: one Go to row");
}

void finiteLabels()
{
    // -ffast-math must not turn a guard off: coordinates are checked by their bits
    ssplace::Slurl s;
    s.hasPos = true;
    s.region = "R";
    s.x      = std::numeric_limits<float>::quiet_NaN();
    s.y      = std::numeric_limits<float>::infinity();
    s.z      = -5.f;
    const std::string label = ssplace::slurlLabel(s, "R");
    expect(label.find("nan") == std::string::npos && label.find("inf") == std::string::npos, "finite: no nan / inf in a label");
    expect(label == "Go to R (128, 128, 0)", "finite: bad coordinates read as the defaults");
    expect(!ssplace::finite(std::numeric_limits<float>::quiet_NaN()) && !ssplace::finite(-std::numeric_limits<float>::infinity()) &&
               ssplace::finite(1.f),
           "finite by bits");
}

void query()
{
    expect(ssplace::queryOf("Starfall Isle \xc2\xb7 Tower Loft", "Starfall Isle \xc2\xb7 Tower Loft").empty(), "query: the name untouched is no query");
    expect(ssplace::queryOf("moss", "Starfall Isle") == "moss", "query: typed");
    expect(ssplace::queryOf("  moss  ", "Starfall Isle") == "moss", "query: trimmed");
    expect(ssplace::queryOf("   ", "Starfall Isle").empty(), "query: blank");
    expect(ssplace::queryOf(std::string(3000, 'x'), "A").size() == ssplace::kMaxQuery, "query: bounded");
}

void star()
{
    using ssplace::Star;
    using ssplace::StarDo;
    expect(ssplace::starOf(false, true) == Star::Hidden, "star: hidden while RLVa hides the location");
    expect(ssplace::starOf(true, false) == Star::Hollow, "star: hollow");
    expect(ssplace::starOf(true, true) == Star::Filled, "star: filled for a favourite here");
    expect(ssplace::starClick(false, false, false, true) == StarDo::Nothing, "star: nothing under RLVa");
    expect(ssplace::starClick(true, false, false, true) == StarDo::MakeFavourite, "star: new favourite here");
    expect(ssplace::starClick(true, false, true, true) == StarDo::CopyLandmark, "star: copy the landmark into Favourites");
    expect(ssplace::starClick(true, false, true, false) == StarDo::MakeFavourite, "star: a landmark that cannot be copied: a new one");
    expect(ssplace::starClick(true, true, true, true) == StarDo::MoveToLandmarks, "star: filled -> moved to Landmarks, never Trash");
    // a second click while the first one's result is held (review I3): never a second favourite
    ssplace::StarHeld held;
    held.on = true;
    held.filled = true;
    held.itemKnown = false;
    expect(ssplace::starClick(true, false, false, true, held) == StarDo::Nothing, "star held filled, item not there yet: ignored");
    expect(ssplace::starClick(true, false, true, true, held) == StarDo::Nothing, "star held filled, item not there yet: no copy either");
    held.itemKnown = true;
    expect(ssplace::starClick(true, false, false, true, held) == StarDo::MoveToLandmarks, "star held filled, item there: unstar it");
    held.filled = false;
    expect(ssplace::starClick(true, false, true, true, held) == StarDo::MoveBack, "star held hollow after an unstar: it comes back, no copy");
    held.itemKnown = false;
    expect(ssplace::starClick(true, false, true, true, held) == StarDo::Nothing, "star held hollow, nothing known: ignored");
    expect(ssplace::starClick(false, false, true, true, held) == StarDo::Nothing, "star held under RLVa: nothing");
    // unstar moves only the nearest favourite (review I4); ties: the first in the favourites' order
    expect(ssplace::nearestIndex({ 9.0, 4.0, 4.0, 16.0 }) == 1, "nearest: smallest, first of a tie");
    expect(ssplace::nearestIndex({}) == -1, "nearest: none");
    expect(ssplace::nearestIndex({ std::numeric_limits<double>::quiet_NaN(), 3.0 }) == 1, "nearest: NaN never wins");
    // the gate: a place change looks at once; a mark no sooner than the gap; else the period
    ssplace::StarGate g;
    expect(g.due(0.0, false), "gate: first look");
    g.looked(10.0);
    expect(!g.due(10.5, false) && g.due(10.5, true), "gate: place change at once");
    g.mark();
    expect(!g.due(11.0, false) && g.due(10.0 + ssplace::kStarDirtyGap, false), "gate: a mark waits for the gap");
    g.looked(20.0);
    expect(!g.due(20.0 + ssplace::kStarDirtyGap, false) && g.due(20.0 + ssplace::kStarPeriod, false), "gate: else the period");
}

void mayMoveRules()
{
    // fix round 2: what the star and its Undo may move. An unstar moves only a favourite (in Favorites or
    // a folder under it); an Undo / a return only what is still exactly where the unstar put it (the
    // Landmarks folder itself); nothing in the Trash, ever.
    using ssplace::Move;
    expect(ssplace::mayMove(Move::Unstar, true, false, false), "move: unstar a favourite");
    expect(!ssplace::mayMove(Move::Unstar, false, true, false), "move: never unstar what is in Landmarks already");
    expect(!ssplace::mayMove(Move::Unstar, false, false, false), "move: never unstar what the user filed elsewhere");
    expect(!ssplace::mayMove(Move::Unstar, true, false, true), "move: never from the Trash");
    expect(!ssplace::mayMove(Move::Unstar, false, false, true), "move: never from the Trash (2)");
    expect(ssplace::mayMove(Move::Back, false, true, false), "move: back from where the unstar put it");
    expect(!ssplace::mayMove(Move::Back, false, false, false), "move: not back when the user moved it on (Trips)");
    expect(!ssplace::mayMove(Move::Back, false, false, true), "move: not back out of the Trash");
    expect(!ssplace::mayMove(Move::Back, true, false, false), "move: not back when it is a favourite again");
}

void dedupeAndFold()
{
    // a favourite and the landmark it was copied from point at the same place: one row, the favourite
    // (review m6)
    std::vector<Place> favs = { fav("Mossgate Market", "f1") };
    favs[0].target = "asset-1";
    std::vector<Place> lms = { lm("Mossgate Market", "Landmarks", "l1"), lm("Mossgate Market (old)", "Landmarks", "l2"), lm("Moss Pier", "Landmarks", "l3") };
    lms[0].target = "asset-1";
    lms[1].target = "asset-1";
    lms[2].target = "asset-2";
    ssplace::markShadowed(favs, lms); // at index time, not per key (fix round 2)
    expect(lms[0].shadowed && lms[1].shadowed && !lms[2].shadowed, "dedupe: shadowed marked once at index time");
    const auto rows = ssplace::typedList("moss", favs, lms, {}, {});
    expect(labels(rows) == "Mossgate Market | Moss Pier | Search Second Life for \xe2\x80\x9cmoss\xe2\x80\x9d", "dedupe: landmarks of a favourite's place hidden");
    expect(rows[0].kind == Kind::Favourite, "dedupe: the favourite row kept");
    // names folded once at index time are used as they are
    Place p = lm("Mossgate Ferry", "Landmarks", "x");
    p.folded = ssplace::foldName(p.name);
    expect(p.folded == "mossgate ferry", "fold: once");
    const auto r2 = ssplace::typedList("ferry", {}, { p }, {}, {});
    expect(r2.size() == 2 && r2[0].label == "Mossgate Ferry", "fold: a pre-folded place is found");
    // the folder path folded once too: a landmark found by its folder with the pre-folded path
    Place q = lm("Chapel", "Landmarks \xe2\x80\xba Weddings", "y");
    q.folded     = ssplace::foldName(q.name);
    q.foldedPath = ssplace::foldName(q.path);
    const auto r3 = ssplace::typedList("weddings chapel", {}, { q }, {}, {});
    expect(r3.size() == 2 && r3[0].label == "Chapel", "fold: a pre-folded path is searched");
}

void reindex()
{
    using ssplace::indexMayChange;
    expect(indexMayChange(true, false, false, false, false), "index: a landmark added / moved");
    expect(indexMayChange(true, false, false, true, false), "index: a landmark renamed");
    expect(indexMayChange(false, true, false, true, false), "index: a folder under Landmarks renamed (its path)");
    expect(indexMayChange(false, false, true, false, false), "index: something removed");
    expect(!indexMayChange(false, false, true, true, false), "index: a label change of something gone is not a removal");
    expect(!indexMayChange(false, false, false, false, false), "index: an outfit change");
    expect(!indexMayChange(true, true, true, false, true), "index: internal only");
}

void garbage()
{
    // nothing breaks on hostile names
    std::vector<Place> junk = { fav(std::string("\xff\xfe")), lm(std::string(4000, 'z'), ""), rec(std::string(1, '\0')), reg("%%%") };
    auto rows = ssplace::typedList("z", junk, junk, junk, junk);
    expect(!rows.empty() && rows.size() <= ssplace::kMaxRows, "garbage: bounded list");
    rows = ssplace::emptyList(junk, junk, false);
    expect(rows.size() <= 1 + ssplace::kMaxFavourites + 1 + 1 + ssplace::kRecent, "garbage: bounded empty list");
}
} // namespace

int main()
{
    emptyListBoard1c();
    emptyListShowMore();
    typedBoard1c();
    typedRanking();
    typedCaps();
    regionArrivesLate();
    enterTakes();
    lateHighlight();
    droppedHighlight();
    mayMoveRules();
    dedupeAndFold();
    arrows();
    slurls();
    finiteLabels();
    query();
    star();
    reindex();
    garbage();
    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("place field: all pass\n");
    return 0;
}
