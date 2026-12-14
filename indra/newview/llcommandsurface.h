// #703 The command surface's pure rules (board 4, decision 1, rules 1.7, 5.5, 7.4): std only, tested
// on the host (scripts/check/test_newui_palette.cpp). The index ranks with them (llcommandindex.cpp),
// the surface writes each result's browse path and matched letters with them (ssnewui.cpp).
#pragma once
#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace slcmd
{
inline constexpr const char* kSep = " \xe2\x80\xba "; // " > "

// What a result is, for its browse path and what it can do.
enum class Kind
{
    Menu,     // a classic menu item
    Window,   // a window
    Panel,    // a tab / section inside a window
    Setting,  // a control bound to a setting
    Command,  // the new interface's own command
    Landmark, // an inventory landmark (decision 1.1): run = teleport
    Search    // a "search for ..." row
};

// How many landmark rows one query shows: a long inventory must not crowd out the commands.
inline constexpr size_t kMaxLandmarkRows = 4;

inline std::string fold(std::string s)
{
    for (char& c : s)
        if (c >= 'A' && c <= 'Z')
            c = char(c - 'A' + 'a');
    return s;
}

inline std::vector<std::string> words(const std::string& query)
{
    std::vector<std::string> out;
    const std::string        q = fold(query);
    size_t                   i = 0;
    while (i < q.size())
    {
        while (i < q.size() && q[i] == ' ')
            ++i;
        size_t j = i;
        while (j < q.size() && q[j] != ' ')
            ++j;
        if (j > i)
            out.push_back(q.substr(i, j - i));
        i = j;
    }
    return out;
}

inline std::string join(const std::vector<std::string>& parts, const char* sep)
{
    std::string out;
    for (const std::string& p : parts)
    {
        if (p.empty())
            continue;
        if (!out.empty())
            out += sep;
        out += p;
    }
    return out;
}

// ---- ranking ------------------------------------------------------------------------------------

enum class Group { Everyday, Other, Landmark }; // menu items, windows, commands | sections, settings, debug menus | landmarks

struct RankFields
{
    std::string foldedLabel, foldedPath, foldedAlias, foldedSetting, foldedTip;
    Group       group = Group::Everyday; // for the caller: rank() takes the group as its own argument
};

// Every word somewhere in `text` (any order); the sum of positions (earlier is better).
inline bool allIn(const std::string& text, const std::vector<std::string>& ws, size_t& cost)
{
    cost = 0;
    for (const std::string& w : ws)
    {
        const size_t at = text.find(w);
        if (at == std::string::npos)
            return false;
        cost += at;
    }
    return true;
}

// Tiers: 0 exact label, 1 label prefix, 2 all words in the label, 3 in label + path, 4 in the
// setting name, 5 in the tooltip. Lower is better; within a tier the everyday kinds come first, then
// the others and the landmarks, then earlier and shorter. A landmark is found by its name and its
// folder only.
// `e` is anything with the folded texts (RankFields, the index's Entry): no copies per entry.
template <class E>
bool rank(const E& e, Group group, const std::string& q, const std::vector<std::string>& ws, size_t& score)
{
    size_t cost = 0;
    size_t tier = 6;
    const bool landmark = group == Group::Landmark;
    if (e.foldedLabel == q)
        tier = 0;
    else if (e.foldedLabel.compare(0, q.size(), q) == 0)
        tier = 1;
    else if (allIn(e.foldedLabel, ws, cost))
        tier = 2;
    else if (allIn(e.foldedLabel + " " + e.foldedPath, ws, cost))
        tier = 3;
    else if (!landmark && !e.foldedAlias.empty() && allIn(" " + e.foldedAlias + " ", ws, cost))
        tier = 3;
    else if (!landmark && !e.foldedSetting.empty() && allIn(e.foldedSetting, ws, cost))
        tier = 4;
    else if (!landmark && !e.foldedTip.empty() && allIn(e.foldedTip, ws, cost))
        tier = 5;
    if (tier == 6)
        return false;
    const size_t kindCost = group == Group::Everyday ? 0 : 1;
    score = tier * 1000000 + kindCost * 100000 + std::min<size_t>(cost, 999) * 64 + std::min<size_t>(e.foldedLabel.size(), 63);
    return true;
}

// Two lists of (score, payload), each sorted by score: the best `max` of both, in score order. The
// first list wins a tie.
template <class T>
std::vector<T> mergeByScore(const std::vector<std::pair<size_t, T>>& a, const std::vector<std::pair<size_t, T>>& b, size_t max)
{
    std::vector<T> out;
    size_t         i = 0, j = 0;
    while (out.size() < max && (i < a.size() || j < b.size()))
    {
        if (j >= b.size() || (i < a.size() && a[i].first <= b[j].first))
            out.push_back(a[i++].second);
        else
            out.push_back(b[j++].second);
    }
    return out;
}

// ---- the browse path (rule 1.7) -----------------------------------------------------------------

// A landmark's path: its folders under Landmarks (at most four, from the top), a favourite is
// "Favourites".
inline std::string landmarkPath(const std::vector<std::string>& folders, bool favourite)
{
    if (favourite)
        return "Favourites";
    std::string out = "Landmarks";
    for (size_t i = 0; i < folders.size() && i < 4; ++i)
        out += std::string(kSep) + folders[i];
    return out;
}

// Where to click to reach the result: "Menu > Build", "Menu > Settings > Graphics". `path` is the
// index's own path; `windowMenuPath` is where the classic menu opens a window ("Build > Build"), if
// it does.
inline std::string browsePath(Kind kind, const std::string& path, const std::string& windowMenuPath)
{
    const std::string menu = "Menu";
    switch (kind)
    {
        case Kind::Menu:
            return path.empty() ? menu : menu + kSep + path;
        case Kind::Window:
            return windowMenuPath.empty() ? menu + kSep + "Windows" : menu + kSep + windowMenuPath;
        case Kind::Panel:
        case Kind::Setting:
        {
            // The new interface's native Settings (its catalog): every level is a native page or
            // section name, so the path shows as it is ("Settings > Graphics & Display > Lights & shadows";
            // no "Menu >": long breadcrumbs cut the label short in the palette row).
            const std::string native = "Settings";
            if (path.compare(0, native.size(), native) == 0 && (path.size() == native.size() || path.compare(native.size(), 5, kSep) == 0))
                return path;
            const std::string prefs = "Preferences";
            if (path.compare(0, prefs.size(), prefs) == 0 && (path.size() == prefs.size() || path.compare(prefs.size(), 5, kSep) == 0))
            {
                if (path.size() == prefs.size())
                    return menu + kSep + "Settings";
                const size_t from = prefs.size() + std::string(kSep).size();
                const size_t to   = path.find(kSep, from);
                return menu + kSep + "Settings" + kSep + path.substr(from, to == std::string::npos ? std::string::npos : to - from);
            }
            return path.empty() ? menu + kSep + "Windows" : menu + kSep + "Windows" + kSep + path;
        }
        case Kind::Command:
            return path.empty() ? menu : menu + kSep + path;
        case Kind::Landmark:
            return path;
        case Kind::Search:
            break;
    }
    return std::string();
}

// ---- the matched letters (rule 5.5) -------------------------------------------------------------

struct Part
{
    std::string text;
    bool        hit = false;
};

// The label in runs, the query's words (any case) marked: touching and overlapping hits are one run.
inline std::vector<Part> highlight(const std::string& label, const std::string& query)
{
    std::vector<Part> out;
    if (label.empty())
        return out;
    std::vector<bool>        mark(label.size(), false);
    const std::string        folded = fold(label);
    for (const std::string& w : words(query))
        for (size_t at = folded.find(w); at != std::string::npos; at = folded.find(w, at + 1))
            for (size_t k = at; k < at + w.size(); ++k)
                mark[k] = true;
    size_t start = 0;
    for (size_t i = 1; i <= label.size(); ++i)
        if (i == label.size() || mark[i] != mark[start])
        {
            out.push_back({ label.substr(start, i - start), mark[start] });
            start = i;
        }
    return out;
}

// ---- what a result can do -----------------------------------------------------------------------

// The Pin button and Shift+Enter: menu items, windows and the interface's commands (rule 1.8).
inline bool canPin(Kind kind)
{
    return kind == Kind::Menu || kind == Kind::Window || kind == Kind::Command;
}

// What choosing a result (a click on its row, Enter) does. The surface Ctrl+K opens runs it. Opened from a
// pin bar's "+ Add" (in-game round 2) it is that bar's pin mode: a result that pins is pinned at the bar's
// end and the surface closes; nothing runs. One pinned already (anywhere, or as the window it opens) and one
// that cannot pin (a setting, a place) do nothing. `pinned` comes from sspin::pinnedAs.
enum class Choose
{
    Run,
    Pin,
    Nothing
};
inline Choose choose(bool pinMode, bool canPin, bool pinned)
{
    if (!pinMode)
        return Choose::Run;
    return canPin && !pinned ? Choose::Pin : Choose::Nothing;
}

// The field's prompt: in a pin bar's pin mode, which bar it adds to (`edge`: sspin::Edge, 1 left,
// 2 bottom, 3 right); else the ordinary search prompt.
inline const char* addPrompt(int edge)
{
    switch (edge)
    {
        case 1: return "Add to the left bar";
        case 2: return "Add to the bottom bar";
        case 3: return "Add to the right bar";
        default: return "Search menus, windows, settings and places";
    }
}

// Left turns a boolean setting off, right on: true when that changes it (`next` is the new value).
inline bool arrowSets(bool value, int direction, bool& next)
{
    if (direction == 0)
        return false;
    next = direction > 0;
    return next != value;
}
} // namespace slcmd
