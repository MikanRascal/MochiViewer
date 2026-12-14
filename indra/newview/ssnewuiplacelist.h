// #703 The place field's pure rules (board 1c, decision 1.1): std only, tested on the host
// (scripts/check/test_newui_place.cpp). The controller (ssnewuiplace.cpp, class SSNewUIPlace in ssnewuiplace.h) feeds them
// the favourites, the landmarks it indexed, the teleport history and the grid's region names, and draws
// the rows they return in the top bar's list (ssnewuidocs.h kBarRml).
//
// Decision 1.1 (the design owner, 2026-11-23):
//   - Empty, the list is short: the favourites first, six at most and then "Show N more" (rule 1.4), then
//     the last three places that are neither a favourite nor where you are, without repeats. The
//     teleport history is never listed here.
//   - Typed, it is one ranked list of at most eight rows: favourites, then landmarks from any folder, then
//     places visited, then regions, then "Search Second Life for ...". A name that matches in full goes
//     first. The matched letters are semibold. Each row ends with where it lives.
//   - Enter takes the highlighted row, and the first row is highlighted as soon as something is typed.
//   - Region rows arrive late: a row joins under the rows already shown, above the search row, and never
//     moves the highlight. A whole region name typed and sent before the answer is back still goes to
//     the region when no row matches in full.
//   - A SLURL, pasted or typed, turns the list into one row that says where it leads, "Go to Mossbank
//     (128, 96, 24)". Region/x/y/z and plain x/y/z are read the same way.
//   - The star means Favourites: hollow, one click puts the place into the favourites (a copy of a
//     landmark it has elsewhere, else a new one); filled, a click moves the favourite to the Landmarks
//     folder, never to the Trash.
#pragma once
#include "llcommandsurface.h" // slcmd::fold, words, highlight, Part

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace ssplace
{
inline constexpr size_t kMaxFavourites = 6;   // the empty list's favourites before "Show N more" (rule 1.4)
inline constexpr size_t kRecent        = 3;   // the empty list's recent places
inline constexpr size_t kMaxRows       = 8;   // the typed list, the search row included
inline constexpr size_t kMaxPlaceRows  = 6;   // favourites, landmarks and places visited (one row kept for a region)
inline constexpr size_t kMaxQuery      = 256; // bytes of the typed text that count
inline constexpr float  kMaxCoord      = 8192.f;

inline constexpr const char* kQuoteOpen  = "\xe2\x80\x9c"; // the search row's quotes, as the command surface's
inline constexpr const char* kQuoteClose = "\xe2\x80\x9d";

enum class Kind
{
    Heading,   // "Favourites", "Recent": not a place, never highlighted
    Favourite, // a landmark in the Favorites folder
    Landmark,  // a landmark in the Landmarks folder (any folder under it)
    Recent,    // a place visited (the teleport history)
    Region,    // a region the grid named
    Search,    // "Search Second Life for ..."
    Slurl,     // "Go to ..." for a SLURL, Region/x/y/z or x/y/z
    More       // "Show N more" favourites
};

// A candidate the controller gathered.
struct Place
{
    std::string name; // as shown
    std::string path; // where it lives: "Favourites", "Landmarks > Travel", "Teleport history", "Region"
    std::string key;  // what the controller runs it by (an item id, a history index, a region name)
    bool        here = false; // where you are now (a place visited)
    std::string target;       // the place it points at (a landmark's asset): a favourite's landmarks are not listed twice
    std::string folded;       // its name folded once (foldName) when it was indexed; empty: folded when ranked
    std::string foldedPath;   // its path folded once (a landmark's folders); empty: folded when ranked
    bool        shadowed = false; // a landmark of a favourite's place (markShadowed, at index time): not listed
};

// At index time: the landmarks that point where a favourite points (the favourite's original) are marked,
// so typing does no favourites x landmarks work per key.
inline void markShadowed(const std::vector<Place>& favourites, std::vector<Place>& landmarks)
{
    std::vector<std::string> targets;
    for (const Place& f : favourites)
        if (!f.target.empty())
            targets.push_back(f.target);
    std::sort(targets.begin(), targets.end());
    for (Place& l : landmarks)
        l.shadowed = !l.target.empty() && std::binary_search(targets.begin(), targets.end(), l.target);
}

// A row of the list.
struct Row
{
    Kind                     kind = Kind::Heading;
    std::string              label, path, key;
    std::vector<slcmd::Part> parts; // the label, the matched letters apart
};

inline bool selectable(const Row& r) { return r.kind != Kind::Heading; }

// ---- small helpers ---------------------------------------------------------------------------------

// Finite by its bits: -ffast-math (/fp:fast) may fold std::isfinite away.
inline bool finite(float v)
{
    uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof bits);
    return (bits & 0x7f800000u) != 0x7f800000u;
}

inline std::string trim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\n' || s[a] == '\r'))
        ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\n' || s[b - 1] == '\r'))
        --b;
    return s.substr(a, b - a);
}

inline std::string foldName(const std::string& name) { return slcmd::fold(trim(name)); }

// What the field's text asks for: nothing while it is still the place's name it opened with (it is
// selected, the first letter typed replaces it), else the typed text trimmed and bounded.
inline std::string queryOf(const std::string& text, const std::string& original)
{
    if (text == original)
        return std::string();
    std::string q = trim(text);
    if (q.size() > kMaxQuery)
        q.resize(kMaxQuery);
    return q;
}

inline Row plainRow(Kind kind, const std::string& label, const std::string& path = std::string(), const std::string& key = std::string())
{
    Row r;
    r.kind  = kind;
    r.label = label;
    r.path  = path;
    r.key   = key;
    r.parts = { { label, false } };
    return r;
}

// ---- the empty list (board 1c, step 1) ---------------------------------------------------------------

// `favourites` in their order, `recentNewestFirst` the teleport history newest first (here flagged).
// `showAll`: "Show N more" was taken. Rows carry no path: their heading says it.
inline std::vector<Row> emptyList(const std::vector<Place>& favourites, const std::vector<Place>& recentNewestFirst, bool showAll)
{
    std::vector<Row>         out;
    std::vector<std::string> seen; // folded names listed so far (favourites, recent)
    std::vector<const Place*> favs;
    for (const Place& f : favourites)
        if (!trim(f.name).empty())
            favs.push_back(&f);
    if (!favs.empty())
    {
        out.push_back(plainRow(Kind::Heading, "Favourites"));
        const size_t shown = showAll ? favs.size() : std::min(favs.size(), kMaxFavourites);
        for (size_t i = 0; i < favs.size(); ++i)
        {
            seen.push_back(slcmd::fold(trim(favs[i]->name)));
            if (i < shown)
                out.push_back(plainRow(Kind::Favourite, favs[i]->name, std::string(), favs[i]->key));
        }
        if (shown < favs.size())
            out.push_back(plainRow(Kind::More, "Show " + std::to_string(favs.size() - shown) + " more", std::string(), "more"));
    }
    std::vector<Row> recent;
    for (const Place& r : recentNewestFirst)
    {
        if (recent.size() >= kRecent)
            break;
        const std::string folded = slcmd::fold(trim(r.name));
        if (r.here || folded.empty() || std::find(seen.begin(), seen.end(), folded) != seen.end())
            continue;
        seen.push_back(folded);
        recent.push_back(plainRow(Kind::Recent, r.name, std::string(), r.key));
    }
    if (!recent.empty())
    {
        out.push_back(plainRow(Kind::Heading, "Recent"));
        out.insert(out.end(), recent.begin(), recent.end());
    }
    return out;
}

// ---- the typed list (board 1c, step 2) ---------------------------------------------------------------

namespace detail
{
struct Ranked
{
    size_t       tier = 0, cost = 0, length = 0, order = 0;
    const Place* place = nullptr;
};

// Tiers: 0 the whole name, 1 the name's start, 2 every word in the name, 3 every word in the name and
// where it lives (a landmark's folders). False: no match.
inline bool rankPlace(const Place& p, bool byPath, const std::string& q, const std::vector<std::string>& ws, Ranked& out)
{
    const std::string name = p.folded.empty() ? foldName(p.name) : p.folded;
    if (name.empty())
        return false;
    size_t cost = 0, tier = 4;
    if (name == q)
        tier = 0;
    else if (name.compare(0, q.size(), q) == 0)
        tier = 1;
    else if (slcmd::allIn(name, ws, cost))
        tier = 2;
    else if (byPath && slcmd::allIn(name + " " + (p.foldedPath.empty() ? slcmd::fold(p.path) : p.foldedPath), ws, cost))
        tier = 3;
    if (tier == 4)
        return false;
    out.tier   = tier;
    out.cost   = cost;
    out.length = name.size();
    out.place  = &p;
    return true;
}

inline std::vector<Ranked> rankAll(const std::vector<Place>& places, bool byPath, const std::string& q, const std::vector<std::string>& ws)
{
    std::vector<Ranked> out;
    for (size_t i = 0; i < places.size(); ++i)
    {
        if (places[i].shadowed)
            continue;
        Ranked r;
        if (rankPlace(places[i], byPath, q, ws, r))
        {
            r.order = i;
            out.push_back(r);
        }
    }
    std::stable_sort(out.begin(), out.end(),
                     [](const Ranked& a, const Ranked& b)
                     {
                         if (a.tier != b.tier)
                             return a.tier < b.tier;
                         if (a.cost != b.cost)
                             return a.cost < b.cost;
                         if (a.length != b.length)
                             return a.length < b.length;
                         return a.order < b.order;
                     });
    return out;
}
} // namespace detail

// `query` as typed (queryOf). Favourites, landmarks (outside Favorites), places visited newest first and
// the regions the grid named so far. Places visited already listed by name are not repeated; a landmark
// that points where a favourite points (the favourite's original) is left to the favourite.
inline std::vector<Row> typedList(const std::string& query, const std::vector<Place>& favourites, const std::vector<Place>& landmarks,
                                  const std::vector<Place>& recent, const std::vector<Place>& regions)
{
    std::vector<Row>               out;
    const std::string              typed = trim(query);
    const std::vector<std::string> ws    = slcmd::words(typed);
    if (ws.empty())
        return out;
    const std::string q = slcmd::join(ws, " ");
    const auto        kindRows = { std::make_pair(Kind::Favourite, detail::rankAll(favourites, false, q, ws)),
                                   std::make_pair(Kind::Landmark, detail::rankAll(landmarks, true, q, ws)),
                                   std::make_pair(Kind::Recent, detail::rankAll(recent, false, q, ws)) };
    std::vector<std::string> seen;
    const auto add = [&](Kind kind, const detail::Ranked& r, const char* path)
    {
        const std::string folded = slcmd::fold(trim(r.place->name));
        if (kind == Kind::Recent && std::find(seen.begin(), seen.end(), folded) != seen.end())
            return;
        // the same name in the same place once (a landmark listed twice in one folder)
        for (const Row& o : out)
            if (o.kind == kind && slcmd::fold(trim(o.label)) == folded && o.path == (path ? path : r.place->path))
                return;
        seen.push_back(folded);
        Row row;
        row.kind  = kind;
        row.label = r.place->name;
        row.path  = path ? path : r.place->path;
        row.key   = r.place->key;
        row.parts = slcmd::highlight(row.label, typed);
        out.push_back(std::move(row));
    };
    const auto pathOf = [](Kind kind) -> const char*
    { return kind == Kind::Favourite ? "Favourites" : kind == Kind::Recent ? "Teleport history" : nullptr; };
    // a name that matches in full first, in the kinds' order; then the rest
    for (int pass = 0; pass < 2; ++pass)
        for (const auto& [kind, ranked] : kindRows)
            for (const detail::Ranked& r : ranked)
                if ((r.tier == 0) == (pass == 0) && out.size() < kMaxPlaceRows)
                    add(kind, r, pathOf(kind));
    for (const detail::Ranked& r : detail::rankAll(regions, false, q, ws))
        if (out.size() < kMaxRows - 1)
        {
            Row row;
            row.kind  = Kind::Region;
            row.label = r.place->name;
            row.path  = "Region";
            row.key   = r.place->key;
            row.parts = slcmd::highlight(row.label, typed);
            out.push_back(std::move(row));
        }
    out.push_back(plainRow(Kind::Search, std::string("Search Second Life for ") + kQuoteOpen + typed + kQuoteClose, std::string(), "search"));
    return out;
}

// ---- the highlight and Enter --------------------------------------------------------------------------

inline int firstSelectable(const std::vector<Row>& rows)
{
    for (size_t i = 0; i < rows.size(); ++i)
        if (selectable(rows[i]))
            return int(i);
    return -1;
}

// Nothing is highlighted on the short list (the field still names the place); the first row as soon as
// something is typed.
inline int initialHighlight(const std::vector<Row>& rows, bool typed) { return typed ? firstSelectable(rows) : -1; }

// The arrow keys: the next place up or down (`direction` -1 / +1), past the headings, round the ends.
inline int step(const std::vector<Row>& rows, int index, int direction)
{
    const int n = int(rows.size());
    if (n == 0 || firstSelectable(rows) < 0)
        return -1;
    if (index < 0 || index >= n)
        index = direction > 0 ? -1 : n;
    for (int k = 0; k < n; ++k)
    {
        index += direction > 0 ? 1 : -1;
        if (index >= n)
            index = 0;
        if (index < 0)
            index = n - 1;
        if (selectable(rows[size_t(index)]))
            return index;
    }
    return -1;
}

// The list again (a region came, the index changed): the highlighted row where it is now, found by what
// it is; -1 when it is gone or nothing was highlighted.
inline int keepHighlight(const std::vector<Row>& before, int index, const std::vector<Row>& after)
{
    if (index < 0 || size_t(index) >= before.size())
        return -1;
    const Row& was = before[size_t(index)];
    for (size_t i = 0; i < after.size(); ++i)
        if (after[i].kind == was.kind && after[i].key == was.key && after[i].label == was.label)
            return int(i);
    return -1;
}

struct Enter
{
    int  row          = -1;    // the row to take, -1 none
    bool regionByName = false; // go to the typed text as a region name (the classic location field's way)
};

inline bool isPlace(Kind k) { return k == Kind::Favourite || k == Kind::Landmark || k == Kind::Recent || k == Kind::Region; }

// What Enter takes: the lit row, always (rule 7.3). The one exception is the region asked for by name:
// when no place matched (the search row is lit and was not chosen with the arrows) and the grid has not
// answered yet, the typed text goes to the region of that name, as the classic location field does.
inline Enter enterTarget(const std::vector<Row>& rows, int highlighted, bool chosen, const std::string& query, bool regionPending)
{
    Enter e;
    if (highlighted < 0 || size_t(highlighted) >= rows.size() || !selectable(rows[size_t(highlighted)]))
        return e;
    if (rows[size_t(highlighted)].kind == Kind::Search && !chosen && regionPending && !slcmd::words(query).empty())
    {
        bool anyPlace = false;
        for (const Row& r : rows)
            anyPlace = anyPlace || isPlace(r.kind);
        if (!anyPlace)
        {
            e.regionByName = true;
            return e;
        }
    }
    e.row = highlighted;
    return e;
}

// The light kept through a change (keepHighlight); when its row is gone (a re-index dropped it), the row
// now at its index, or the nearest place above it, never a heading; -1 only when nothing was lit.
inline int keepOrNear(const std::vector<Row>& before, int index, const std::vector<Row>& after)
{
    const int kept = keepHighlight(before, index, after);
    if (kept >= 0 || index < 0 || size_t(index) >= before.size() || after.empty())
        return kept;
    for (int i = std::min(index, int(after.size()) - 1); i >= 0; --i)
        if (selectable(after[size_t(i)]))
            return i;
    return firstSelectable(after);
}

// The light after the list changed under it (a region came late, the index changed): on its row; but a
// region that came late and matches the typed text in full takes it while the arrows were not used and
// the lit row is not a full match itself, so what Enter does is always what is lit.
inline int highlightAfter(const std::vector<Row>& before, int index, bool chosen, const std::vector<Row>& after, const std::string& query)
{
    const int kept = keepOrNear(before, index, after);
    if (chosen)
        return kept;
    const std::string q = slcmd::join(slcmd::words(query), " ");
    if (q.empty())
        return kept;
    if (kept >= 0 && isPlace(after[size_t(kept)].kind) && foldName(after[size_t(kept)].label) == q)
        return kept;
    for (size_t i = 0; i < after.size(); ++i)
        if (after[i].kind == Kind::Region && foldName(after[i].label) == q)
            return int(i);
    return kept;
}

// ---- SLURLs (board 1c, step 3) ---------------------------------------------------------------------------

struct Slurl
{
    std::string region;      // empty with `here`
    bool        here   = false; // plain x/y/z: the region you are in
    bool        hasPos = false;
    float       x = 128.f, y = 128.f, z = 0.f;
};

namespace detail
{
inline bool startsWithFolded(const std::string& s, const char* prefix)
{
    const size_t n = std::strlen(prefix);
    return s.size() >= n && slcmd::fold(s.substr(0, n)) == prefix;
}

// A coordinate: digits with at most one point, nothing else (no sign, no exponent), clamped.
inline bool number(const std::string& s, float& out)
{
    if (s.empty() || s.size() > 16)
        return false;
    double v = 0.0, scale = 0.0;
    bool   digits = false;
    for (char c : s)
    {
        if (c >= '0' && c <= '9')
        {
            digits = true;
            if (scale == 0.0)
                v = v * 10.0 + (c - '0');
            else
            {
                v += (c - '0') * scale;
                scale *= 0.1;
            }
        }
        else if (c == '.' && scale == 0.0)
            scale = 0.1;
        else
            return false;
    }
    if (!digits)
        return false;
    out = float(std::min(v, double(kMaxCoord)));
    return finite(out);
}

inline int hex(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

// %XX decoded; a broken escape kept as it is.
inline std::string unescape(const std::string& s)
{
    std::string out;
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == '%' && i + 2 < s.size() && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0)
        {
            out += char(hex(s[i + 1]) * 16 + hex(s[i + 2]));
            i += 2;
        }
        else
            out += s[i];
    }
    return out;
}

inline std::vector<std::string> split(const std::string& s)
{
    std::vector<std::string> out;
    size_t                   start = 0;
    for (size_t i = 0; i <= s.size(); ++i)
        if (i == s.size() || s[i] == '/')
        {
            out.push_back(s.substr(start, i - start));
            start = i + 1;
        }
    return out;
}
} // namespace detail

// A SLURL (secondlife://, secondlife:///app/teleport/, hop://, the maps and slurl.com web forms),
// Region/x/y/z, or plain x/y/z (the region you are in). False for anything else: a name, an app link,
// a web page, a broken one.
inline bool parseSlurl(const std::string& text, Slurl& out)
{
    out = Slurl();
    std::string s = trim(text);
    if (s.empty() || s.size() > 1024)
        return false;
    for (char c : s)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f)
            return false;
    bool scheme = false;
    static const char* const kPrefixes[] = { "secondlife:///app/teleport/", "http://maps.secondlife.com/secondlife/",
                                             "https://maps.secondlife.com/secondlife/", "maps.secondlife.com/secondlife/",
                                             "http://slurl.com/secondlife/", "https://slurl.com/secondlife/" };
    for (const char* p : kPrefixes)
        if (detail::startsWithFolded(s, p))
        {
            s      = s.substr(std::strlen(p));
            scheme = true;
            break;
        }
    if (!scheme && detail::startsWithFolded(s, "secondlife:///"))
        return false; // an app link (an agent, a group, ...), not a place
    if (!scheme && detail::startsWithFolded(s, "secondlife://"))
    {
        s      = s.substr(std::strlen("secondlife://"));
        scheme = true;
    }
    if (!scheme && detail::startsWithFolded(s, "hop://"))
    {
        s                = s.substr(std::strlen("hop://"));
        const size_t cut = s.find('/');
        if (cut == std::string::npos)
            return false;
        s      = s.substr(cut + 1); // the grid's host
        scheme = true;
    }
    if (!scheme && (s.find("://") != std::string::npos))
        return false; // a web page
    if (scheme)
    {
        const size_t cut = s.find_first_of("?#");
        if (cut != std::string::npos)
            s.resize(cut);
        while (!s.empty() && s.back() == '/')
            s.pop_back();
    }
    std::vector<std::string> parts = detail::split(s);
    if (parts.empty() || parts.size() > 4)
        return false;
    float c[3] = { 0.f, 0.f, 0.f };
    // plain x/y/z: three numbers, the region you are in
    if (!scheme && parts.size() == 3 && detail::number(parts[0], c[0]) && detail::number(parts[1], c[1]) && detail::number(parts[2], c[2]))
    {
        out.here   = true;
        out.hasPos = true;
        out.x      = c[0];
        out.y      = c[1];
        out.z      = c[2];
        return true;
    }
    const std::string region = trim(detail::unescape(parts[0]));
    float             numeric = 0.f;
    if (region.empty() || region.size() > 128 || detail::number(region, numeric))
        return false; // (a number is a coordinate: 1/2 and 1/2/3/4 are not places)
    for (char ch : region)
        if (static_cast<unsigned char>(ch) < 0x20 || ch == 0x7f)
            return false;
    if (!scheme && parts.size() < 3)
        return false; // a bare name, or one slash and a number ("Club 24/7"), is a name: Region/x/y at least
    const size_t n = parts.size() - 1;
    for (size_t i = 0; i < n; ++i)
        if (!detail::number(parts[i + 1], c[i]))
            return false;
    out.region = region;
    out.hasPos = n > 0;
    if (n > 0)
        out.x = c[0];
    if (n > 1)
        out.y = c[1];
    if (n > 2)
        out.z = c[2];
    return true;
}

// "Go to Mossbank (128, 96, 24)": the coordinates rounded; bad ones read as the defaults.
inline std::string slurlLabel(const Slurl& s, const std::string& hereRegion)
{
    const std::string name = s.here ? (hereRegion.empty() ? std::string("this region") : hereRegion) : s.region;
    std::string       out  = "Go to " + name;
    if (s.hasPos)
    {
        const auto whole = [](float v, float fallback)
        {
            if (!finite(v) || v < 0.f)
                v = fallback;
            v = std::min(v, kMaxCoord);
            return std::to_string(long(v + 0.5f));
        };
        out += " (" + whole(s.x, 128.f) + ", " + whole(s.y, 128.f) + ", " + whole(s.z, 0.f) + ")";
    }
    return out;
}

inline std::vector<Row> slurlList(const Slurl& s, const std::string& hereRegion)
{
    return { plainRow(Kind::Slurl, slurlLabel(s, hereRegion), std::string(), "slurl") };
}

// ---- the star ------------------------------------------------------------------------------------------

enum class Star { Hidden, Hollow, Filled };
// Hidden while RLVa hides the location (as built); filled while this place is a favourite.
inline Star starOf(bool locationShown, bool favouriteHere)
{
    return !locationShown ? Star::Hidden : favouriteHere ? Star::Filled : Star::Hollow;
}

enum class StarDo
{
    Nothing,
    MakeFavourite,  // a new landmark for this place in Favorites, named as classic names one
    CopyLandmark,   // a copy of this place's landmark from another folder, under its name
    MoveToLandmarks, // the favourite moves to the Landmarks folder (never the Trash)
    MoveBack         // the favourite just moved to Landmarks goes back where it was (a click while held)
};
// The star's last click, while its result is held (the inventory and the landmark's position catch up):
// `filled` what the star shows, `itemKnown` the favourite it made, or the one it moved, is known.
struct StarHeld
{
    bool on = false, filled = false, itemKnown = false;
};
// While held, a click acts on what the star shows: filled, it unstars the favourite just made once it
// exists (ignored until then); hollow, the favourite just moved comes back. Never a second favourite.
inline StarDo starClick(bool locationShown, bool favouriteHere, bool landmarkElsewhere, bool canCopy, const StarHeld& held = StarHeld())
{
    if (!locationShown)
        return StarDo::Nothing;
    if (held.on)
        return !held.itemKnown ? StarDo::Nothing : held.filled ? StarDo::MoveToLandmarks : StarDo::MoveBack;
    if (favouriteHere)
        return StarDo::MoveToLandmarks;
    return landmarkElsewhere && canCopy ? StarDo::CopyLandmark : StarDo::MakeFavourite;
}

// What the star and its Undo may move (fix round 2): an unstar only a favourite (in Favorites or a folder
// under it); a return (Undo, a click on the held hollow star) only what is still exactly where the unstar
// put it, the Landmarks folder itself. Nothing in the Trash, ever: a landmark the person filed or deleted
// meanwhile stays where they put it.
enum class Move { Unstar, Back };
inline bool mayMove(Move move, bool inFavourites, bool directlyInLandmarks, bool inTrash)
{
    if (inTrash)
        return false;
    return move == Move::Unstar ? inFavourites : directlyInLandmarks && !inFavourites;
}

// The favourite an unstar moves: the nearest to where you stand (squared distances in the favourites'
// order); a tie goes to the first. -1 for none; a distance that is not a number never wins.
inline int nearestIndex(const std::vector<double>& distances)
{
    int best = -1;
    for (size_t i = 0; i < distances.size(); ++i)
    {
        const double d = distances[i];
        // (the bits, not d == d: the viewer builds with fast math, which folds a self-compare to true)
        std::uint64_t bits = 0;
        std::memcpy(&bits, &d, sizeof bits);
        const bool not_a_number = (bits & 0x7FF0000000000000ULL) == 0x7FF0000000000000ULL
                               && (bits & 0x000FFFFFFFFFFFFFULL) != 0;
        if (not_a_number || d < 0.0)
            continue;
        if (best < 0 || d < distances[size_t(best)])
            best = int(i);
    }
    return best;
}

// When the star looks again (its look loads landmarks' positions): at once when the place changed, no
// sooner than kStarDirtyGap after the last look when an inventory change marked it, else every
// kStarPeriod (a landmark's position can load after the inventory listed it).
inline constexpr double kStarDirtyGap = 2.0; // s
inline constexpr double kStarPeriod   = 5.0; // s
struct StarGate
{
    double last  = -1.0;
    bool   dirty = true;
    void   mark() { dirty = true; }
    bool   due(double now, bool placeChanged) const
    {
        if (placeChanged || last < 0.0)
            return true;
        return now - last >= (dirty ? kStarDirtyGap : kStarPeriod);
    }
    void looked(double now)
    {
        last  = now;
        dirty = false;
    }
};

// Whether an inventory change can change the landmark index or the star: a landmark item, or a folder
// under Landmarks or Favorites, added, removed, moved or renamed (its name or path); something removed
// and gone (it may have been one). Never a change that is internal only (the outfit's links refreshed).
inline bool indexMayChange(bool landmarkItem, bool landmarkFolder, bool goneOnRemove, bool labelOnly, bool internalOnly)
{
    if (internalOnly)
        return false;
    if (labelOnly)
        return landmarkItem || landmarkFolder;
    return landmarkItem || landmarkFolder || goneOnRemove;
}
} // namespace ssplace
