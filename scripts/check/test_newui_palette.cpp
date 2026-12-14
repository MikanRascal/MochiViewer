// #703 Tests for the command surface's pure rules (indra/newview/llcommandsurface.h): the browse
// path of each kind of result (board 4, rule 1.7), the matched letters, the ranking with landmarks
// (decision 1.1), which results pin, and what the arrow keys do to a setting.
#include "llcommandsurface.h"

#include <cstdio>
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
std::string join(const std::vector<slcmd::Part>& parts)
{
    std::string out;
    for (const auto& p : parts)
        out += (p.hit ? "[" : "") + p.text + (p.hit ? "]" : "");
    return out;
}
slcmd::RankFields fields(const std::string& label, const std::string& path, slcmd::Group g, const std::string& alias = {},
                         const std::string& setting = {}, const std::string& tip = {})
{
    return { slcmd::fold(label), slcmd::fold(path), slcmd::fold(alias), slcmd::fold(setting), slcmd::fold(tip), g };
}
bool score(const slcmd::RankFields& f, const std::string& query, size_t& s)
{
    const auto ws = slcmd::words(query);
    return slcmd::rank(f, f.group, slcmd::join(ws, " "), ws, s);
}
} // namespace

int main()
{
    using namespace slcmd;
    const std::string sep = " \xe2\x80\xba ";

    // ---- the browse path (rule 1.7): where to click to reach the same thing ----
    expect(browsePath(Kind::Menu, "Build", {}) == "Menu" + sep + "Build", "path: a menu item is under Menu, its menu");
    expect(browsePath(Kind::Menu, "World" + sep + "Chat", {}) == "Menu" + sep + "World" + sep + "Chat", "path: a submenu keeps its chain");
    expect(browsePath(Kind::Menu, "", {}) == "Menu", "path: a top-level item with no menu is just Menu");
    expect(browsePath(Kind::Window, "Window", "Build" + sep + "Build") == "Menu" + sep + "Build" + sep + "Build",
           "path: a window is where the Menu opens it");
    expect(browsePath(Kind::Window, "Window", {}) == "Menu" + sep + "Windows", "path: a window with no menu item is under Windows");
    expect(browsePath(Kind::Setting, "Preferences" + sep + "Graphics" + sep + "Shadows", {}) == "Menu" + sep + "Settings" + sep + "Graphics",
           "path: a setting is under Settings, its section only");
    expect(browsePath(Kind::Panel, "Preferences", {}) == "Menu" + sep + "Settings", "path: Preferences itself is Settings");
    // The new interface's native Settings: its own page and section names, every level.
    expect(browsePath(Kind::Setting, "Settings" + sep + "Graphics & Display" + sep + "Lights & shadows", {}) ==
               "Settings" + sep + "Graphics & Display" + sep + "Lights & shadows",
           "path: a native setting shows its native area and section");
    expect(browsePath(Kind::Panel, "Settings", {}) == "Settings", "path: a native area is under Settings");
    expect(browsePath(Kind::Setting, "Settings log" + sep + "Options", {}) == "Menu" + sep + "Windows" + sep + "Settings log" + sep + "Options",
           "path: only the Settings level itself is native");
    expect(browsePath(Kind::Setting, "Snapshot" + sep + "Options", {}) == "Menu" + sep + "Windows" + sep + "Snapshot" + sep + "Options",
           "path: a setting of another window is under Windows");
    expect(browsePath(Kind::Landmark, "Landmarks" + sep + "Travel", {}) == "Landmarks" + sep + "Travel", "path: a landmark keeps its folder path");
    expect(browsePath(Kind::Search, "Preferences", {}).empty(), "path: a search row has none");
    expect(landmarkPath({ "Travel" }, false) == "Landmarks" + sep + "Travel", "landmark path: a folder");
    expect(landmarkPath({ "2019", "Weddings" }, false) == "Landmarks" + sep + "2019" + sep + "Weddings", "landmark path: nested folders");
    expect(landmarkPath({}, false) == "Landmarks", "landmark path: at the top");
    expect(landmarkPath({ "Anything" }, true) == "Favourites", "landmark path: a favourite is Favourites");
    expect(landmarkPath({ "A", "B", "C", "D", "E", "F", "G", "H" }, false) == "Landmarks" + sep + "A" + sep + "B" + sep + "C" + sep + "D",
           "landmark path: at most four folders, from the top");

    // ---- the matched letters (rule 5.5: semibold, never accent) ----
    expect(join(highlight("Show the build grid", "build")) == "Show the [build] grid", "match: a word inside the label");
    expect(join(highlight("Build", "BUILD")) == "[Build]", "match: case does not matter, the label keeps its case");
    expect(join(highlight("Mossgate Market", "moss mar")) == "[Moss]gate [Mar]ket", "match: each word");
    expect(join(highlight("Show the build grid", "grid build")) == "Show the [build] [grid]", "match: words in any order");
    expect(join(highlight("abcdef", "bc cd")) == "a[bcd]ef", "match: overlapping words are one run");
    expect(join(highlight("abcdef", "ab cd")) == "[abcd]ef", "match: touching words are one run");
    expect(join(highlight("Edit Linked Parts", "zzz")) == "Edit Linked Parts", "match: none leaves one plain part");
    expect(join(highlight("Edit Linked Parts", "")) == "Edit Linked Parts", "match: an empty query leaves one plain part");
    expect(highlight("", "x").empty(), "match: an empty label has no parts");
    expect(join(highlight("Caf\xc3\xa9 Mossgate", "\xc3\xa9")) == "Caf[\xc3\xa9] Mossgate", "match: a letter beyond ASCII stays whole");
    expect(join(highlight("aaa", "a")) == "[aaa]", "match: repeated hits are one run");

    // ---- the ranking, with landmarks (decision 1.1) ----
    size_t exactLandmark = 0, exactMenu = 0, partMenu = 0, partLandmark = 0, partSetting = 0, none = 0;
    expect(score(fields("Home", "Landmarks" + sep + "Travel", Group::Landmark), "home", exactLandmark), "rank: an exact landmark matches");
    expect(score(fields("Teleport Home", "World", Group::Everyday), "home", partMenu), "rank: a menu item with the word matches");
    expect(exactLandmark < partMenu, "rank: an exact landmark name beats a partial menu match");
    expect(score(fields("Home Sweet Home", "Landmarks", Group::Landmark), "home", partLandmark), "rank: a landmark with the word matches");
    expect(score(fields("Home Page", "World", Group::Everyday), "home", exactMenu), "rank: a menu item with the word at its start matches");
    expect(exactMenu < partLandmark, "rank: at the same tier a menu item comes before a landmark");
    expect(score(fields("Home settings", "Preferences", Group::Other), "home", partSetting), "rank: a setting matches");
    expect(partSetting > exactMenu, "rank: at the same tier a setting comes after a menu item");
    expect(!score(fields("Gate", "Landmarks" + sep + "Travel", Group::Landmark, {}, {}, "moss"), "moss", none),
           "rank: a landmark is matched by name and folder only");
    expect(score(fields("Mossgate", "Landmarks" + sep + "Travel", Group::Landmark), "travel", none), "rank: a landmark matches by its folder");
    expect(score(fields("Mossgate", "Landmarks" + sep + "Travel", Group::Landmark), "travel", none) &&
               none >= 3000000, "rank: a folder match is tier 3");
    size_t first = 0, second = 0;
    score(fields("Mossgate", "", Group::Landmark), "mossgate", first);
    score(fields("Mossgate Ferry", "", Group::Landmark), "mossgate", second);
    expect(first < second, "rank: the exact name before the longer one");

    // ---- bounded landmarks in the merged list ----
    expect(kMaxLandmarkRows == 4, "bound: four landmark rows at most");
    std::vector<std::pair<size_t, int>> a = { { 10, 1 }, { 30, 2 }, { 50, 3 } }, b = { { 10, 100 }, { 20, 101 }, { 40, 102 } };
    const auto m = mergeByScore(a, b, 5);
    expect(m.size() == 5, "merge: at most max rows");
    expect(m[0] == 1 && m[1] == 100 && m[2] == 101 && m[3] == 2 && m[4] == 102, "merge: by score, the first list wins a tie");
    expect(mergeByScore(a, b, 0).empty(), "merge: none asked, none given");
    expect(mergeByScore(a, std::vector<std::pair<size_t, int>>{}, 12).size() == 3, "merge: one list may be empty");

    // ---- which results pin (rule 1.8: menu items, windows) ----
    expect(canPin(Kind::Menu) && canPin(Kind::Window) && canPin(Kind::Command), "pin: menu items, windows and commands");
    expect(!canPin(Kind::Setting) && !canPin(Kind::Panel) && !canPin(Kind::Landmark) && !canPin(Kind::Search), "pin: not settings, panels, landmarks, searches");

    // ---- in-game round 2: a pin bar's "+ Add" opens the surface in its pin mode: choosing pins ----
    expect(choose(false, true, false) == Choose::Run && choose(false, false, false) == Choose::Run,
           "choose: Ctrl+K's surface runs what is chosen, as before");
    expect(choose(true, true, false) == Choose::Pin, "choose: from + Add, a row that pins is pinned to that bar, nothing runs");
    expect(choose(true, true, true) == Choose::Nothing, "choose: from + Add, a row already pinned (here or as its window) does nothing");
    expect(choose(true, false, false) == Choose::Nothing, "choose: from + Add, a setting or a place never runs");
    expect(std::string(addPrompt(2)) == "Add to the bottom bar" && std::string(addPrompt(1)) == "Add to the left bar" &&
               std::string(addPrompt(3)) == "Add to the right bar",
           "prompt: the field says which bar it adds to");
    expect(std::string(addPrompt(0)).find("Search") == 0 && std::string(addPrompt(99)).find("Search") == 0,
           "prompt: the top bar or garbage: the ordinary search prompt");

    // ---- the arrow keys on a setting ----
    bool next = false;
    expect(arrowSets(false, +1, next) && next, "arrows: right turns an off setting on");
    expect(!arrowSets(true, +1, next), "arrows: right on an on setting changes nothing");
    expect(arrowSets(true, -1, next) && !next, "arrows: left turns an on setting off");
    expect(!arrowSets(false, -1, next), "arrows: left on an off setting changes nothing");
    expect(!arrowSets(false, 0, next), "arrows: no direction, no change");

    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
