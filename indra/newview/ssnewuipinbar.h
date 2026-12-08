// #703 The pin bars' pure rules (decision 2, rules 1.8, 2.1, 2.3, 2.5; boards 1, 1b, 5 and 5b), grown
// from the tool grid (ssnewuitools.cpp draws the bars and runs the pins). Standard C++ only:
// scripts/check/test_newui_pinbar.cpp tests it on the host (the newui-pinbar check).
//
// What is pinned where: the top bar (its ids per account here, mirrored to UINewTopPins for the session,
// which the Menu and the command surface read) and a pin bar on the left, bottom and right edges. A pin is an id:
// "command:<commands.xml name>" (a toolbar command), or a Menu item, a window or a native window
// ("menu:", "window:", "newui:", the command index's ids). Each id is pinned in one place at most.
// Each bar has its names switch, its style (Fit to content by default; Full width; No background) and
// whether it is kept open; each pin that opens a panel can open it on pointing (off by default).
//
// Defaults (board 1b): Speak, Inventory, Appearance and Snapshot on the bottom bar, icon and name; the
// sides empty; the top bar's Map and Upload (UINewTopPins' default). Someone whose classic toolbars were
// customised gets those the first time, edge for edge (the top toolbar's join the top bar once).
//
// Moves (the right-click menu; task 11's drag passes a place): a pin to another bar's end, a whole pin
// bar to an empty edge with its switches, or onto an occupied one (its pins appended, that bar's
// switches kept). A bar's names and style; Apply to all bars gives every bar, the top bar included,
// one style. When the pins do not fit, the last slot becomes "more"; the Add slot (its place kept while the bar is out) shows only while the
// pointer is on that bar.
//
// Saved per account (UINewPins) as "bars1|t/<sw>/|l/<sw>/<ids>|b/<sw>/<ids>|r/<sw>/<ids>|o//<ids>|tp//<ids>":
// an edge, its switches (names 1 / 0, style f / w / n, kept 1 / 0; switches it does not know are
// skipped), its ids with '%', ',', '|' and control characters escaped; "o" the pins that open their
// panel on pointing (not an edge); "tp" the top bar's ids, this account's own (final review A-I4: once
// global, they deleted pins across accounts). Read tolerantly: an unknown edge, an id that cannot be pinned, a
// duplicate or a broken escape is skipped. An empty string is the first start (the seed, written
// once); an unreadable one gives the defaults and is left alone until a pin changes.
//
// A bar folds to its edge tab (sswin::PullUp, ssnewuiwindowlayout.h). Where it sits (place,
// sidePlace) and what the Stand up pill rides on (standBelow, ssnewuistand.h) follow from that view;
// the pill and the first-login hint sit 8 dp above the bottom bar.
#pragma once

#include "ssnewuistand.h"
#include "ssnewuiwindowlayout.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace sspin
{
enum class Edge : int
{
    Top = 0, // the top bar (its ids per account; UINewTopPins mirrors them)
    Left,
    Bottom,
    Right
};
constexpr int kEdges         = 4;
constexpr int kMaxPinsPerBar = 32;   // a saved bar holds at most this many
constexpr int kMaxTopPins    = 8;    // the top bar (UINewTopPins)
constexpr size_t kMaxSaved   = 16384; // a longer saved string is garbage

// A bar's look (decision 2, board 1b): Fit to content (one rounded surface round its pins, the
// default), Full width (the strip along the edge), No background (each pin its own pill).
enum class Style : int
{
    Fit = 0,
    Full,
    None
};

struct Bar
{
    std::vector<std::string> ids;
    bool                     names = true; // icon and name (off: the icon, the name on pointing)
    Style                    style = Style::Fit;
    bool                     kept  = false; // kept open (a side bar; the bottom's is UINewToolGridLocked)
    bool operator==(const Bar& o) const { return ids == o.ids && names == o.names && style == o.style && kept == o.kept; }
    bool operator!=(const Bar& o) const { return !(*this == o); }
};

struct Pins
{
    std::array<Bar, kEdges>  bars;
    std::vector<std::string> pointing; // pins that open their panel on pointing (decision 2)
    // decode: the top bar's ids came from this account's own string ("tp", final review A-I4); not
    // part of what is pinned (not compared)
    bool       topOwn = false;
    Bar&       at(Edge e) { return bars[size_t(e)]; }
    const Bar& at(Edge e) const { return bars[size_t(e)]; }
    bool operator==(const Pins& o) const { return bars == o.bars && pointing == o.pointing; }
    bool operator!=(const Pins& o) const { return !(*this == o); }
};

inline const char* edgeKey(Edge e)
{
    static const char* const keys[kEdges] = { "t", "l", "b", "r" };
    return keys[size_t(e)];
}

inline bool isSide(Edge e) { return e == Edge::Left || e == Edge::Right; }
inline bool isPinBar(Edge e) { return e == Edge::Left || e == Edge::Bottom || e == Edge::Right; }
inline int  capacity(Edge e) { return e == Edge::Top ? kMaxTopPins : kMaxPinsPerBar; }

// A bar's switches before the person changes them: names on the bottom and top bars, icons only on
// the side bars (44 dp of world, not more); every bar Fit to content, none kept open.
inline Bar emptyBar(Edge e)
{
    Bar b;
    b.names = !isSide(e);
    return b;
}
inline Pins empty()
{
    Pins p;
    for (int i = 0; i < kEdges; ++i)
        p.bars[size_t(i)] = emptyBar(Edge(i));
    return p;
}

// Ids that can be pinned: a toolbar command, a Menu item, a window or a native window.
inline bool validId(const std::string& id)
{
    static const char* const prefixes[] = { "command:", "menu:", "window:", "newui:" };
    bool                     known      = false;
    for (const char* prefix : prefixes)
    {
        const std::string p(prefix);
        if (id.size() > p.size() && id.compare(0, p.size(), p) == 0)
            known = true;
    }
    if (!known || id.size() > 512)
        return false;
    for (char c : id)
        if (static_cast<unsigned char>(c) < 0x20)
            return false;
    return true;
}

// The commands.xml name a pin runs ("" when it is not a toolbar command).
inline std::string commandName(const std::string& id)
{
    static const std::string prefix = "command:";
    return id.size() > prefix.size() && id.compare(0, prefix.size(), prefix) == 0 ? id.substr(prefix.size()) : std::string();
}

inline bool find(const Pins& p, const std::string& id, Edge& where, size_t& index)
{
    for (int e = 0; e < kEdges; ++e)
    {
        const std::vector<std::string>& ids = p.bars[size_t(e)].ids;
        for (size_t i = 0; i < ids.size(); ++i)
            if (ids[i] == id)
            {
                where = Edge(e);
                index = i;
                return true;
            }
    }
    return false;
}

inline bool pinned(const Pins& p, const std::string& id)
{
    Edge   where = Edge::Top;
    size_t index = 0;
    return find(p, id, where, index);
}

// In-game round 1: one pin per thing. The id pinned anywhere (the top bar first) that is `id` or opens
// the same thing (`opens`: the window an id opens, "" for none; a window and the toolbar command that
// opens it are one, as the top bar's Map and the world map window), else "".
inline std::string pinnedAs(const Pins& p, const std::string& id, const std::function<std::string(const std::string&)>& opens)
{
    if (pinned(p, id))
        return id;
    const std::string thing = opens ? opens(id) : std::string();
    if (thing.empty())
        return std::string();
    for (const Bar& b : p.bars)
        for (const std::string& x : b.ids)
            if (opens(x) == thing)
                return x;
    return std::string();
}

// Unpin: removed, the others keep their order. False when it was not pinned.
inline bool unpin(Pins& p, const std::string& id)
{
    Edge   where = Edge::Top;
    size_t index = 0;
    if (!find(p, id, where, index))
        return false;
    std::vector<std::string>& ids = p.at(where).ids;
    ids.erase(ids.begin() + std::ptrdiff_t(index));
    for (size_t i = 0; i < p.pointing.size(); ++i)
        if (p.pointing[i] == id)
        {
            p.pointing.erase(p.pointing.begin() + std::ptrdiff_t(i));
            break;
        }
    return true;
}

// Pins `id` at the end of `edge`; pinned already, it stays where it is.
inline bool add(Pins& p, Edge edge, const std::string& id)
{
    if (!validId(id) || pinned(p, id) || int(p.at(edge).ids.size()) >= capacity(edge))
        return false;
    p.at(edge).ids.push_back(id);
    return true;
}

// ---- the right-click menu's moves (board 1b; task 11's drag uses the same with a place) ----

// `id` can go to `to`: pinned elsewhere, and `to` has room.
inline bool canMovePin(const Pins& p, const std::string& id, Edge to)
{
    Edge   where = Edge::Top;
    size_t index = 0;
    return find(p, id, where, index) && where != to && int(p.at(to).ids.size()) < capacity(to) && (to == Edge::Top || validId(id));
}

// `id` moved to `to`, at `at` (-1: its end); its Open panel on pointing goes with it.
inline bool movePin(Pins& p, const std::string& id, Edge to, int at = -1)
{
    if (!canMovePin(p, id, to))
        return false;
    Edge   where = Edge::Top;
    size_t index = 0;
    find(p, id, where, index);
    std::vector<std::string>& from = p.at(where).ids;
    from.erase(from.begin() + std::ptrdiff_t(index));
    std::vector<std::string>& ids = p.at(to).ids;
    const size_t place = at < 0 || size_t(at) > ids.size() ? ids.size() : size_t(at);
    ids.insert(ids.begin() + std::ptrdiff_t(place), id);
    return true;
}

// A whole pin bar to another edge (left, bottom, right; the top bar does not move).
inline bool canMoveBar(const Pins& p, Edge from, Edge to)
{
    return isPinBar(from) && isPinBar(to) && from != to && !p.at(from).ids.empty();
}

// To an empty edge: the bar with its pins and switches, the edge it left back to its own defaults.
// Onto an occupied edge: its pins appended in their order (what does not fit stays), that bar's
// switches kept; the two are one bar (decision 2).
inline bool moveBar(Pins& p, Edge from, Edge to)
{
    if (!canMoveBar(p, from, to))
        return false;
    Bar& target = p.at(to);
    if (target.ids.empty())
    {
        target       = p.at(from);
        p.at(from)   = emptyBar(from);
        return true;
    }
    std::vector<std::string> rest;
    for (const std::string& id : p.at(from).ids)
        if (int(target.ids.size()) < capacity(to))
            target.ids.push_back(id);
        else
            rest.push_back(id);
    if (rest.empty())
        p.at(from) = emptyBar(from);
    else
    {
        p.at(from).ids  = rest;
        p.at(from).kept = false; // a bar that gave its pins away is not kept open
    }
    return true;
}

inline void setNames(Pins& p, Edge e, bool on) { p.at(e).names = on; }
inline void setStyle(Pins& p, Edge e, Style s) { p.at(e).style = s; }
// Apply to all bars: every bar, the top bar included, the style chosen.
inline void applyToAll(Pins& p, Style s)
{
    for (Bar& b : p.bars)
        b.style = s;
}

inline bool pointing(const Pins& p, const std::string& id)
{
    for (const std::string& x : p.pointing)
        if (x == id)
            return true;
    return false;
}
// Open panel on pointing for a pinned pin; false when it is not pinned or already so.
inline bool setPointing(Pins& p, const std::string& id, bool on)
{
    if (!pinned(p, id) || pointing(p, id) == on)
        return false;
    if (on)
        p.pointing.push_back(id);
    else
        for (size_t i = 0; i < p.pointing.size(); ++i)
            if (p.pointing[i] == id)
            {
                p.pointing.erase(p.pointing.begin() + std::ptrdiff_t(i));
                break;
            }
    return true;
}

// ---- the top bar: its ids per account (encodeAccount), UINewTopPins their mirror for the session ----

// The top bar's ids after the classic top toolbar's (the seed, in p's top edge) joined them, once:
// appended after `topIds`, at most kMaxTopPins; what does not fit goes to the bottom bar's end. The
// top edge's ids are then empty (the caller puts the result on the top bar, resolveTop).
inline std::vector<std::string> mergeClassicTop(Pins& p, const std::vector<std::string>& topIds)
{
    std::vector<std::string> out;
    auto has = [&out](const std::string& id)
    {
        for (const std::string& x : out)
            if (x == id)
                return true;
        return false;
    };
    for (const std::string& id : topIds)
        if (!has(id) && int(out.size()) < kMaxTopPins)
            out.push_back(id);
    std::vector<std::string> classic;
    classic.swap(p.at(Edge::Top).ids);
    for (const std::string& id : classic)
    {
        if (has(id))
            continue;
        if (int(out.size()) < kMaxTopPins)
            out.push_back(id);
        else if (int(p.at(Edge::Bottom).ids.size()) < kMaxPinsPerBar)
            p.at(Edge::Bottom).ids.push_back(id);
    }
    return out;
}

// The top bar's ids into the model (`ids`: this account's, or UINewTopPins as it changed): an id also on
// a pin bar stays on that bar and is skipped here (loading or polling never takes a pin off a pin bar:
// the global setting may still hold another account's top bar, final review A-I4), as are garbage and
// duplicates; at most kMaxTopPins. A local move (the Menu's Pin, a drag, the pin menu) moves the pin
// in the model itself (movePin, dropOn). True when the top bar's ids changed.
inline bool resolveTop(Pins& p, const std::vector<std::string>& ids)
{
    std::vector<std::string> top;
    for (const std::string& id : ids)
    {
        if (int(top.size()) >= kMaxTopPins || !validId(id) || std::find(top.begin(), top.end(), id) != top.end())
            continue;
        bool onBar = false;
        for (Edge e : { Edge::Left, Edge::Bottom, Edge::Right })
            onBar = onBar || std::find(p.at(e).ids.begin(), p.at(e).ids.end(), id) != p.at(e).ids.end();
        if (!onBar)
            top.push_back(id);
    }
    if (top == p.at(Edge::Top).ids)
        return false;
    p.at(Edge::Top).ids = top;
    return true;
}

// Every bar but the top bar's ids (encodeAccount stores those in their own part).
inline Pins withoutTopIds(Pins p)
{
    p.at(Edge::Top).ids.clear();
    return p;
}

// Where an account's top bar ids come from at login (final review A-I4): its own (UINewPins' "tp", `loaded`
// read with topOwn); else the old global UINewTopPins (`global`), once, for the first account that loads
// it after the change (`globalTaken` false: `takesGlobal` says it was taken now, so the caller marks it);
// else `defaults` (the setting's default: Map and Upload). Never another account's top bar.
struct AccountTop
{
    std::vector<std::string> ids;
    bool                     takesGlobal = false;
};
inline AccountTop accountTop(const Pins& loaded, const std::vector<std::string>& global, bool globalTaken,
                             const std::vector<std::string>& defaults)
{
    AccountTop t;
    if (loaded.topOwn)
        t.ids = loaded.at(Edge::Top).ids;
    else if (!globalTaken)
    {
        t.ids         = global;
        t.takesGlobal = true;
    }
    else
        t.ids = defaults;
    return t;
}

inline Pins defaults()
{
    Pins p = empty();
    p.at(Edge::Bottom).ids = { "command:speak", "command:inventory", "command:appearance", "command:snapshot" };
    return p;
}

// The commands on a person's classic toolbars (commands.xml names), edge by edge; pinned inventory
// items are not among them (their handlers need the classic button).
struct Seed
{
    std::vector<std::string> top, left, bottom, right;
    bool empty() const { return top.empty() && left.empty() && bottom.empty() && right.empty(); }
};

// The person customised their classic toolbars: a button that is not a classic default (app_settings/
// toolbars.xml) was added, or a default was moved to another edge. Removed or missing defaults do not
// count: the viewer itself drops "avatar" on a first login with outfits, and a toolbars.xml saved
// before newer defaults (lightbox, quick_prefs) lacks them; every login saves the file, so its
// existence says nothing either. A reorder on the same edge does not count. Unreadable classic
// defaults (empty): never customised, the four defaults.
inline bool customised(const Seed& now, const Seed& classicDefaults)
{
    if (classicDefaults.empty())
        return false;
    const std::pair<const std::vector<std::string>*, const std::vector<std::string>*> edges[] = {
        { &now.top, &classicDefaults.top },
        { &now.left, &classicDefaults.left },
        { &now.bottom, &classicDefaults.bottom },
        { &now.right, &classicDefaults.right } };
    for (const auto& [mine, theirs] : edges)
        for (const std::string& name : *mine)
        {
            bool there = false;
            for (const std::string& d : *theirs)
                there |= d == name;
            if (!there)
                return true; // added, or moved here from another edge
        }
    return false;
}

// The first start's pins: the defaults, or (customised toolbars) the classic ones edge for edge. A
// command on two toolbars keeps its first place (bottom, left, right, then top).
inline Pins seed(const Seed* customised)
{
    if (!customised || customised->empty())
        return defaults();
    Pins p    = empty();
    auto put  = [&p](Edge edge, const std::vector<std::string>& names)
    {
        for (const std::string& name : names)
            add(p, edge, "command:" + name);
    };
    put(Edge::Bottom, customised->bottom);
    put(Edge::Left, customised->left);
    put(Edge::Right, customised->right);
    put(Edge::Top, customised->top);
    return p;
}

namespace detail
{
inline std::string escape(const std::string& id)
{
    static const char hex[] = "0123456789ABCDEF";
    std::string       out;
    for (char ch : id)
    {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c == '%' || c == ',' || c == '|' || c < 0x20)
        {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
        else
            out += ch;
    }
    return out;
}

inline int hexValue(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

inline bool unescape(const std::string& in, std::string& out)
{
    out.clear();
    for (size_t i = 0; i < in.size(); ++i)
    {
        if (in[i] != '%')
        {
            out += in[i];
            continue;
        }
        if (i + 2 >= in.size())
            return false;
        const int hi = hexValue(in[i + 1]);
        const int lo = hexValue(in[i + 2]);
        if (hi < 0 || lo < 0)
            return false;
        out += char(hi * 16 + lo);
        i += 2;
    }
    return true;
}

inline std::vector<std::string> split(const std::string& s, char sep)
{
    std::vector<std::string> out;
    size_t                   start = 0;
    for (;;)
    {
        const size_t at = s.find(sep, start);
        out.push_back(s.substr(start, at == std::string::npos ? std::string::npos : at - start));
        if (at == std::string::npos)
            return out;
        start = at + 1;
    }
}

inline char styleKey(Style s) { return s == Style::Full ? 'w' : s == Style::None ? 'n' : 'f'; }
} // namespace detail

constexpr const char* kVersion = "bars1";

inline std::string encode(const Pins& p)
{
    std::string out = kVersion;
    for (int e = 0; e < kEdges; ++e)
    {
        const Bar& b = p.bars[size_t(e)];
        out += '|';
        out += edgeKey(Edge(e));
        out += '/';
        out += b.names ? '1' : '0';
        out += detail::styleKey(b.style);
        out += b.kept ? '1' : '0';
        out += '/';
        for (size_t i = 0; i < b.ids.size(); ++i)
        {
            if (i)
                out += ',';
            out += detail::escape(b.ids[i]);
        }
    }
    if (!p.pointing.empty())
    {
        out += "|o//";
        for (size_t i = 0; i < p.pointing.size(); ++i)
        {
            if (i)
                out += ',';
            out += detail::escape(p.pointing[i]);
        }
    }
    return out;
}

// What UINewPins stores (final review A-I4): every bar's switches and pins, and the top bar's ids as this
// account's own ("tp", written even when empty, so they are never migrated again). The "t" part keeps
// only the top bar's switches: an older build reads the string as before and skips "tp".
inline std::string encodeAccount(const Pins& p)
{
    std::string out = encode(withoutTopIds(p)) + "|tp//";
    const std::vector<std::string>& ids = p.at(Edge::Top).ids;
    for (size_t i = 0; i < ids.size(); ++i)
    {
        if (i)
            out += ',';
        out += detail::escape(ids[i]);
    }
    return out;
}

// The earlier build's saved pins (in-game round 1), "pins1|tl/<nb>/<ids>|tr/<nb>/<ids>|l/..|b/..|r/..": the
// top bar's left and right groups (tl, tr) become this account's top bar (as "tp" keeps it: at most eight,
// the rest at the bottom bar's end), the other edges their bars; the switches names (1 / 0) and background
// (1: Fit to content, 0: No background). Its ids for a native window ("newui:chat", "newui:people",
// "newui:inventory") are the toolbar commands that open them now, and its top bar's Map ("window:world_map")
// is the top bar's Map command. Read as tolerantly as "bars1".
constexpr const char* kVersionPins1 = "pins1";
inline std::string fromPins1(const std::string& id)
{
    static const char* const map[][2] = { { "newui:chat", "command:chat" },
                                          { "newui:people", "command:people" },
                                          { "newui:inventory", "command:inventory" },
                                          { "window:world_map", "newui:map" } };
    for (const auto& m : map)
        if (id == m[0])
            return m[1];
    return id;
}
inline bool decodePins1(const std::vector<std::string>& parts, Pins& out)
{
    Pins                     p    = empty();
    bool                     read = false;
    std::vector<std::string> top;
    bool                     topSwitches = false;
    for (size_t k = 1; k < parts.size(); ++k)
    {
        const std::string& part = parts[k];
        const size_t       a    = part.find('/');
        const size_t       b    = a == std::string::npos ? a : part.find('/', a + 1);
        if (b == std::string::npos)
            continue;
        const std::string key   = part.substr(0, a);
        const std::string sw    = part.substr(a + 1, b - a - 1);
        const bool        isTop = key == "tl" || key == "tr";
        const Edge        edge  = isTop ? Edge::Top : key == "l" ? Edge::Left : key == "b" ? Edge::Bottom : key == "r" ? Edge::Right : Edge::Top;
        if (!isTop && edge == Edge::Top)
            continue; // an unknown edge
        read     = true;
        Bar& bar = p.at(edge);
        if (sw.size() == 2 && (sw[0] == '0' || sw[0] == '1') && (sw[1] == '0' || sw[1] == '1') && (!isTop || !topSwitches))
        {
            bar.names   = sw[0] == '1';
            bar.style   = sw[1] == '1' ? Style::Fit : Style::None;
            topSwitches = topSwitches || isTop;
        }
        const std::string ids = part.substr(b + 1);
        if (ids.empty())
            continue;
        for (const std::string& raw : detail::split(ids, ','))
        {
            std::string id;
            if (!detail::unescape(raw, id))
                continue;
            id = fromPins1(id);
            if (!validId(id) || pinned(p, id) || std::find(top.begin(), top.end(), id) != top.end())
                continue;
            if (isTop)
            {
                if (top.size() < size_t(kMaxPinsPerBar))
                    top.push_back(id);
            }
            else if (int(bar.ids.size()) < kMaxPinsPerBar)
                bar.ids.push_back(id);
        }
    }
    if (!read)
        return false;
    // the top bar: its first eight not on a pin bar; the rest at the bottom bar's end (never lost)
    std::vector<std::string> onTop;
    for (const std::string& id : top)
    {
        if (pinned(p, id))
            continue; // (already on a pin bar: it stays there)
        if (int(onTop.size()) < kMaxTopPins)
            onTop.push_back(id);
        else if (int(p.at(Edge::Bottom).ids.size()) < kMaxPinsPerBar)
            p.at(Edge::Bottom).ids.push_back(id);
    }
    p.at(Edge::Top).ids = onTop;
    p.topOwn            = true;
    out                 = p;
    return true;
}

// False (and `out` untouched) for an empty, oversized or unreadable string (no edge readable);
// otherwise every readable bar, the rest skipped. The earlier build's "pins1" is read too (decodePins1).
inline bool decode(const std::string& text, Pins& out)
{
    if (text.empty() || text.size() > kMaxSaved)
        return false;
    const std::vector<std::string> parts = detail::split(text, '|');
    if (!parts.empty() && parts[0] == kVersionPins1)
        return decodePins1(parts, out);
    if (parts.empty() || parts[0] != kVersion)
        return false;
    Pins                     p    = empty();
    bool                     read = false; // at least one edge readable, or it is garbage
    std::vector<std::string> onPointing, topIds;
    bool                     hasTop = false;
    for (size_t k = 1; k < parts.size(); ++k)
    {
        const std::string& part = parts[k];
        const size_t       a    = part.find('/');
        const size_t       b    = a == std::string::npos ? a : part.find('/', a + 1);
        if (b == std::string::npos)
            continue;
        const std::string key  = part.substr(0, a);
        const std::string sw   = part.substr(a + 1, b - a - 1);
        int               edge = -1;
        for (int e = 0; e < kEdges; ++e)
            if (key == edgeKey(Edge(e)))
                edge = e;
        if (key == "tp") // the top bar's ids, this account's own (final review A-I4; checked once every bar is read)
        {
            hasTop = true;
            for (const std::string& raw : detail::split(part.substr(b + 1), ','))
            {
                std::string id;
                if (!raw.empty() && topIds.size() < size_t(kMaxPinsPerBar) && detail::unescape(raw, id))
                    topIds.push_back(id);
            }
            continue;
        }
        if (key == "o") // the pins that open their panel on pointing (checked once every bar is read)
        {
            for (const std::string& raw : detail::split(part.substr(b + 1), ','))
            {
                std::string id;
                if (!raw.empty() && onPointing.size() < size_t(kEdges * kMaxPinsPerBar) && detail::unescape(raw, id))
                    onPointing.push_back(id);
            }
            continue;
        }
        if (edge < 0)
            continue;
        read     = true;
        Bar& bar = p.bars[size_t(edge)];
        // names, then the style; a switch it does not know (a newer build's) is skipped
        if (sw.size() >= 1 && (sw[0] == '0' || sw[0] == '1'))
            bar.names = sw[0] == '1';
        if (sw.size() >= 2)
            bar.style = sw[1] == 'w' ? Style::Full : sw[1] == 'n' ? Style::None : sw[1] == 'f' ? Style::Fit : bar.style;
        if (sw.size() >= 3 && (sw[2] == '0' || sw[2] == '1'))
            bar.kept = sw[2] == '1';
        const std::string ids = part.substr(b + 1);
        if (ids.empty())
            continue;
        for (const std::string& raw : detail::split(ids, ','))
        {
            std::string id;
            if (int(bar.ids.size()) < kMaxPinsPerBar && detail::unescape(raw, id) && validId(id) && !pinned(p, id))
                bar.ids.push_back(id);
        }
    }
    if (!read)
        return false;
    if (hasTop)
    {
        p.at(Edge::Top).ids.clear();
        resolveTop(p, topIds); // (a pin bar's pin stays there; garbage and duplicates skipped)
        p.topOwn = true;
    }
    for (const std::string& id : onPointing)
        setPointing(p, id, true); // pinned ones only, once each
    out = p;
    return true;
}

// Where the pins came from at login.
enum class Source
{
    Saved,   // UINewPins read
    Seeded,  // the first start: the classic toolbars or the defaults (write it once)
    Defaults // UINewPins unreadable: the defaults, the saved data left alone until a pin changes
};
struct Loaded
{
    Pins   pins;
    Source from  = Source::Defaults;
    bool   write = false;
};
// `customised`: the person's classic toolbars when they were customised (else null).
inline Loaded load(const std::string& saved, const Seed* customised)
{
    Loaded l;
    if (saved.empty())
    {
        l.pins  = seed(customised);
        l.from  = Source::Seeded;
        l.write = true;
        return l;
    }
    if (decode(saved, l.pins))
    {
        l.from = Source::Saved;
        return l;
    }
    l.pins = defaults();
    l.from = Source::Defaults;
    return l;
}

// Speak is held (decision 2): the press starts it and any release, over the pin or anywhere else, the
// mouse capture lost or the bar gone, stops it, exactly once. `pin` is the caller's number for the
// pressed pin (>= 0).
struct Hold
{
    int held = -1;
};
struct Press
{
    int  stop  = -1;    // a pin held until now: stop it first (one held at a time)
    bool start = false; // run the pin's start function; its stop function runs on the release
};
inline Press onDown(Hold& h, int pin, bool hasStop)
{
    Press p;
    if (!hasStop || pin < 0)
        return p;
    p.stop  = h.held;
    h.held  = pin;
    p.start = true;
    return p;
}
// Any mouse release anywhere, the capture lost, or the bar gone: the held pin to stop, once (-1: none).
inline int onUpAnywhere(Hold& h)
{
    const int i = h.held;
    h.held      = -1;
    return i;
}
inline bool holding(const Hold& h) { return h.held >= 0; }

// A finite float, by its bits (MSVC /fp:fast and -ffast-math drop a nan == nan test).
inline bool finiteDp(float v)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof bits);
    return (bits & 0x7f800000u) != 0x7f800000u;
}

// The bottom bar's sizes (boards 1, 1b, 5b; decision 2), in dp: the UI scale applies them.
constexpr float kBarDp       = 28.f; // the bar (Fit to content: one rounded surface, corners 14)
constexpr float kBarGapDp    = 4.f;  // between the open bar and its edge
constexpr float kPinDp       = 22.f; // a pin, 3 dp inside the bar (corners 11, concentric)
constexpr float kIconDp      = 15.f;
constexpr float kTabLongDp   = 88.f; // the edge tab, flush with the edge, rounded toward the world
constexpr float kTabDeepDp   = 12.f;
constexpr float kTabGraceDp  = 4.f;  // the tab takes the pointer this far beyond its drawn shape
constexpr float kGripLongDp  = 24.f; // the grip mark, in the tab and on the open bar's inner edge
constexpr float kGripThickDp = 3.f;

// Where the bar and its tab sit, dp above `floorDp` (the window's bottom edge, or the top bar's top
// when the top bar is at the bottom): open, 4 dp above the edge; peeking, 12 dp further in, beside
// its tab, so the tab stays under the pointer; folded, the tab alone flush with the edge.
struct Place
{
    bool  bar = false, tab = false, grip = false;
    float barBottomDp = 0.f, barTopDp = 0.f, tabBottomDp = 0.f, tabTopDp = 0.f;
};
// Full width: the strip flush with the edge (its gap 0). `heightDp` the bar's height: kBarDp, or its
// rows' (decision 17: bottomBox), growing upward from its edge.
inline Place place(const sswin::PullUpView& v, float floorDp, Style style = Style::Fit, float heightDp = kBarDp)
{
    Place p;
    const float gap = style == Style::Full ? 0.f : kBarGapDp;
    p.bar         = v.bar;
    p.tab         = v.tab;
    p.grip        = v.grip;
    p.tabBottomDp = floorDp;
    p.tabTopDp    = floorDp + kTabDeepDp;
    p.barBottomDp = floorDp + (v.peek ? kTabDeepDp + gap : gap);
    p.barTopDp    = p.barBottomDp + (finiteDp(heightDp) && heightDp > 0.f ? std::min(heightDp, 1e4f) : kBarDp);
    return p;
}

// A side pin bar (decision 2, board 5; the mockup's .pside): 44 dp wide, icons only, each pin 44 dp
// along the edge, the surface 4 dp past the first and the last; centred along the edge, the world
// above and below it. Its tab is the same tab turned, 12 x 88 dp on the bar's centre.
constexpr float kSideDp    = 44.f;
constexpr float kSidePinDp = 44.f;
constexpr float kSidePadDp = 4.f;
constexpr float kSideIconDp = 18.f;

// Its length along the edge: `pins` slots (the "more" slot is one), and the Add slot while it shows.
inline float sideLength(int pins, bool add) { return float(std::max(pins, 0) + (add ? 1 : 0)) * kSidePinDp + 2.f * kSidePadDp; }

struct SidePlace
{
    bool  bar = false, tab = false, grip = false;
    float barInsetDp = 0.f; // from the screen edge
    float barTopDp = 0.f, barLenDp = 0.f, tabTopDp = 0.f;
};
// `windowHDp` the window's height, `topDp` what the top bar takes, `bottomDp` what is below the
// side bars (the bottom bar in Full width, for the L), `lengthDp` the bar's length (sideLength).
// Fit to content and No background: centred on the window, never over the top bar or below the
// bottom; open 4 dp from the edge, peeking 12 dp further in beside its tab. Full width: the strip
// from the top bar to what is below it, flush with the edge.
inline SidePlace sidePlace(const sswin::PullUpView& v, Style style, float windowHDp, float topDp, float bottomDp, float lengthDp)
{
    SidePlace s;
    s.bar  = v.bar;
    s.tab  = v.tab;
    s.grip = v.grip;
    const bool full = style == Style::Full;
    const float gap = full ? 0.f : kBarGapDp;
    s.barInsetDp = v.peek ? kTabDeepDp + gap : gap;
    if (full)
    {
        s.barTopDp = topDp;
        s.barLenDp = std::max(0.f, windowHDp - topDp - bottomDp);
    }
    else
    {
        const float lo = topDp + kBarGapDp;
        const float hi = std::max(lo, windowHDp - bottomDp - kBarGapDp - lengthDp);
        s.barTopDp     = std::clamp((windowHDp - lengthDp) * 0.5f, lo, hi);
        s.barLenDp     = lengthDp;
    }
    if (!finiteDp(s.barTopDp) || !finiteDp(s.barLenDp)) // an unmeasured window: at the top bar
    {
        s.barTopDp = topDp;
        s.barLenDp = finiteDp(lengthDp) ? lengthDp : 0.f;
    }
    s.tabTopDp = s.barTopDp + s.barLenDp * 0.5f - kTabLongDp * 0.5f;
    return s;
}

// ---- "more" and the Add slot ----


// A pin's length along its bar for the fit, with the `gapDp` after it: as laid out last frame
// (`measuredDp`), else its last length (`previousDp`, which holds its gap already), else `defaultDp`. In-game
// round 2: a pin built while its bar is folded has no box; adding the gap to its last length each frame
// grew it 2 dp a frame until every pin went to "more" and stayed there (none shown, none measured).
inline float slotLength(float measuredDp, float previousDp, float defaultDp, float gapDp)
{
    if (finiteDp(measuredDp) && measuredDp > 0.f)
        return measuredDp + gapDp;
    if (finiteDp(previousDp) && previousDp > 0.f)
        return previousDp;
    return defaultDp + gapDp;
}

// When the pins do not fit, the last slot becomes "more" (decision 2). `widths` each pin's length
// along the bar, `lengthDp` the room, `moreDp` the more slot's, `addDp` the Add slot's (kept even at
// rest, so that pointing at the bar never pushes a pin into more). Unmeasured room (nan): all in more.
struct Overflow
{
    int  shown = 0;
    bool more  = false;
};
inline Overflow overflow(const std::vector<float>& widths, float lengthDp, float moreDp, float addDp)
{
    Overflow o;
    if (widths.empty())
        return o;
    if (!finiteDp(lengthDp) || !(lengthDp > 0.f))
    {
        o.more = true;
        return o;
    }
    float all = 0.f;
    for (float w : widths)
        all += w;
    if (all + addDp <= lengthDp + 1e-3f)
    {
        o.shown = int(widths.size());
        return o;
    }
    o.more    = true;
    float sum = moreDp + addDp;
    for (float w : widths)
    {
        if (sum + w > lengthDp + 1e-3f)
            break;
        sum += w;
        ++o.shown;
    }
    return o;
}

// ---- a side bar that grows into a grid (decision 17, board 17; rule 1.8) ----
// One column while the pins fit in half the edge (eight on a 720 dp window), then a second column
// beside the first and a third, then the last place is "more" (as built). Pins fill a column before the
// next starts, nearest the edge first, so adding a pin never moves the pins already there, and the Add
// slot takes the next free place. With the bar's names on a pin is too wide for a grid: one column that
// overflows to "more" as built. The surface is the rectangle round the columns, centred on the edge.
constexpr int kSideMaxCols = 3;

// A column's places: as many pins as fit in half the window's height, at least one, and no more than
// the bar's room along the edge (`roomDp`) holds. Names on: as many as the room holds (as built).
inline int sideRows(float windowHDp, float roomDp, bool names)
{
    const int byRoom = finiteDp(roomDp) && roomDp > 0.f ? int(std::min(roomDp, 1e5f) / kSidePinDp) : 0;
    if (names)
        return std::max(1, byRoom);
    const int byHalf = finiteDp(windowHDp) && windowHDp > 0.f ? int(std::min(windowHDp, 1e5f) * 0.5f / kSidePinDp) : 0;
    return std::max(1, std::min(byHalf, byRoom));
}

// Which of `pins` show on a grid of `rows` a column: all while they and the Add slot (kept even at rest,
// so pointing never pushes a pin into "more") fit its places, else the last places are "more" and Add.
inline Overflow sideFit(int pins, int rows, bool names)
{
    Overflow o;
    pins = std::max(pins, 0);
    if (pins == 0)
        return o;
    const int places = std::max(rows, 1) * (names ? 1 : kSideMaxCols);
    if (pins + 1 <= places)
    {
        o.shown = pins;
        return o;
    }
    o.more  = true;
    o.shown = std::max(0, places - 2);
    return o;
}

// The surface's width round `cols` columns of 44 dp (and its 1 dp border): 46, 90, 134 dp.
inline float sideWidth(int cols) { return float(std::max(cols, 1)) * kSidePinDp + 2.f; }

// Where the `index`th cell sits: its column (0 nearest the edge) and its row (0 at the top).
inline void sideCell(int index, int rows, int& col, int& row)
{
    index = std::max(index, 0);
    rows  = std::max(rows, 1);
    col   = index / rows;
    row   = index % rows;
}

// The grid round `cells` places (the shown pins, "more", the Add slot, a drag's gap), `rows` a column.
// One column is as built (as long as its cells, sideLength); from the second on the surface keeps a whole
// column's length. No background spaces its pills 4 dp apart both ways (a 48 dp pitch, no padding).
struct SideBox
{
    int   cols = 1, rows = 0; // rows: the longest column's cells
    bool  grid = false;       // more than one column
    float lengthDp = 0.f;     // along the edge (sidePlace's length)
    float widthDp  = 0.f;     // across it
};
inline SideBox sideBox(int cells, int rows, bool names, Style style)
{
    SideBox b;
    cells        = std::max(cells, 0);
    rows         = std::max(rows, 1);
    b.cols       = names ? 1 : std::max(1, (cells + rows - 1) / rows);
    b.grid       = b.cols > 1;
    b.rows       = b.grid ? rows : cells;
    const bool none  = style == Style::None;
    const float pitch = b.grid && none ? kSidePinDp + 4.f : kSidePinDp;
    b.lengthDp   = b.grid && none ? float(b.rows) * pitch : sideLength(b.rows, false);
    b.widthDp    = b.grid && none ? float(b.cols) * pitch : sideWidth(b.cols);
    return b;
}

// The bar's own size for a grid (0: the stylesheet's, one column as built): Fit to content the rectangle
// round the columns (its 4 dp ends and 1 dp border); Full width the strip `barLenDp` long, the grid
// centred in it by its padding (whole dp); No background the pills alone. A column wraps where the bar's
// inside ends, so the inside is kGridSlackDp longer than the column: the border's pixel rounding at a UI
// scale of 1.5 would otherwise wrap the last pin of each column into the next.
constexpr float kGridSlackDp = 1.f;
struct SideShape
{
    bool  grid = false;
    float widthDp = 0.f, heightDp = 0.f, padDp = kSidePadDp; // padDp: at either end along the edge
};
inline SideShape sideShape(const SideBox& b, Style style, float barLenDp)
{
    SideShape s;
    const float len = finiteDp(barLenDp) && barLenDp > 0.f ? barLenDp : 0.f;
    if (style == Style::Full)
        s.heightDp = len;
    if (!b.grid)
        return s;
    s.grid    = true;
    s.widthDp = b.widthDp;
    if (style == Style::Full)
        s.padDp = std::floor(std::max(0.f, (len - float(b.rows) * kSidePinDp - kGridSlackDp) * 0.5f));
    else if (style == Style::None)
    {
        s.padDp    = 0.f;
        s.heightDp = b.lengthDp + kGridSlackDp;
    }
    else
        s.heightDp = b.lengthDp + 2.f + kGridSlackDp;
    return s;
}

// How far from its screen edge a side bar out `insetDp` from it reaches (dp, rounded up so nothing kept
// clear of it slips a pixel under it): its columns, or with its names on its measured width. 0 unplaced.
inline int sideReachDp(float insetDp, const SideBox& b, bool names, float measuredWDp)
{
    if (!finiteDp(insetDp) || insetDp < 0.f)
        return 0;
    const float w = names && finiteDp(measuredWDp) && measuredWDp > 0.f ? measuredWDp : b.widthDp;
    const float reach = std::min(insetDp + w, 1e5f);
    const int   whole = int(reach);
    return float(whole) < reach ? whole + 1 : whole;
}

// ---- the bottom bar: names while they fit, then rows (decision 17, the design owner 2026-11-29) ----
// Icon and name while the row with its names and "+ Add" fits in half the window's width; past that
// icons alone, 34 dp each and 2 dp apart (36 dp a place), as many to a row as half the width holds (17
// on a 1280 dp window); when they fill it, a second row above the first and a third, then the last
// place is "more" (as built, the Add slot kept). The bottom row fills left to right before the row above
// starts, so a pin added never moves the others; past one row the bar keeps a full row's width. The
// names switch means "show names while they fit". No background: 34 x 28 dp pills, 4 dp apart.
constexpr int   kBottomMaxRows = 3;
constexpr float kRowPinDp      = 34.f; // an icon pin's width in a row
constexpr float kNamedPinDp    = 104.f; // a named pin not measured yet (with its gap)

inline float bottomPitchX(Style s) { return s == Style::None ? kRowPinDp + 4.f : kRowPinDp + 2.f; }
inline float bottomPitchY(Style s) { return s == Style::None ? kBarDp + 4.f : kBarDp - 4.f; } // 32 / 24
inline float bottomEndsX(Style s) { return s == Style::Fit ? 6.f : 0.f; } // its border and padding across
inline float bottomEndsY(Style s) { return s == Style::None ? 0.f : 4.f; }

// The names fit: `namedDp` each pin's length with its name and the 2 dp after it (unmeasured: a wide
// named pin), `addNamedDp` the "+ Add" slot's, the bar's ends, within half of `windowWDp`.
inline bool bottomNamesFit(const std::vector<float>& namedDp, float addNamedDp, float windowWDp)
{
    if (!finiteDp(windowWDp) || !(windowWDp > 0.f))
        return false;
    float sum = 6.f + (finiteDp(addNamedDp) && addNamedDp > 0.f ? std::min(addNamedDp, 1e4f) : 0.f);
    for (float w : namedDp)
        sum += finiteDp(w) && w > 0.f ? std::min(w, 1e4f) : kNamedPinDp;
    return sum <= std::min(windowWDp, 1e6f) * 0.5f + 1e-3f;
}

// Icons to a row: as many places as half the window's width holds after the bar's ends, at least one.
inline int bottomPerRow(float windowWDp, Style style)
{
    const float half = finiteDp(windowWDp) && windowWDp > 0.f ? std::min(windowWDp, 1e6f) * 0.5f : 0.f;
    return std::max(1, int((half - bottomEndsX(style)) / bottomPitchX(style)));
}

struct BottomFit
{
    bool names  = true;  // the pins show their names
    int  perRow = 1;     // icons to a row (names: the one row holds them all)
    int  shown  = 0;     // the first this many show; the rest are in "more"
    bool more   = false;
};
inline BottomFit bottomFit(int pins, const std::vector<float>& namedDp, float addNamedDp, float windowWDp, bool namesOn, Style style)
{
    BottomFit f;
    pins     = std::max(pins, 0);
    f.perRow = bottomPerRow(windowWDp, style);
    f.names  = namesOn && bottomNamesFit(namedDp, addNamedDp, windowWDp);
    if (f.names)
    {
        f.perRow = std::max(pins, 1);
        f.shown  = pins;
        return f;
    }
    const int places = f.perRow * kBottomMaxRows;
    if (pins + 1 <= places || pins == 0)
    {
        f.shown = pins;
        return f;
    }
    f.more  = true;
    f.shown = std::max(0, places - 2);
    return f;
}

// The rows round `cells` places (the shown pins, "more", the Add slot, a drag's gap), `perRow` a row.
// Names: the bar as built (icons false, its own width, kBarDp). Icons: the width round the longest row
// (Fit and No background; Full width is the strip, the rows centred in it by `padLeftDp`, whole dp, in
// `stripWDp`) and the height of its rows.
struct BottomBox
{
    bool  icons = false;
    int   rows = 1, cols = 0;
    float widthDp = 0.f, heightDp = kBarDp, padLeftDp = 0.f;
};
inline BottomBox bottomBox(int cells, int perRow, bool names, Style style, float stripWDp)
{
    BottomBox b;
    if (names)
        return b;
    cells      = std::max(cells, 0);
    perRow     = std::max(perRow, 1);
    b.icons    = true;
    b.rows     = std::max(1, (cells + perRow - 1) / perRow);
    b.cols     = b.rows > 1 ? perRow : cells;
    b.heightDp = float(b.rows) * bottomPitchY(style) + bottomEndsY(style);
    const float row = float(b.cols) * bottomPitchX(style);
    if (style == Style::Full)
    {
        const float strip = finiteDp(stripWDp) && stripWDp > 0.f ? std::min(stripWDp, 1e5f) : 0.f;
        b.padLeftDp       = std::floor(std::max(0.f, (strip - row) * 0.5f));
    }
    else
        b.widthDp = row + bottomEndsX(style);
    return b;
}

// Where the `index`th cell sits: its row (0 at the bottom edge) and its place along the row.
inline void bottomCell(int index, int perRow, int& row, int& col)
{
    index  = std::max(index, 0);
    perRow = std::max(perRow, 1);
    row    = index / perRow;
    col    = index % perRow;
}

// How far above the window's bottom edge the bar reaches while out for good, `floorDp` its floor (the
// top bar at the bottom), rounded up: what classic windows and the HUD keep clear of. Garbage: 0, or
// one row for a garbage height.
inline int bottomReachDp(float floorDp, Style style, float heightDp)
{
    if (!finiteDp(floorDp) || floorDp < 0.f)
        return 0;
    const float h     = finiteDp(heightDp) && heightDp > 0.f ? std::min(heightDp, 1e4f) : kBarDp;
    const float reach = std::min(floorDp, 1e5f) + (style == Style::Full ? 0.f : kBarGapDp) + h;
    const int   whole = int(reach);
    return float(whole) < reach ? whole + 1 : whole;
}

// The Add slot ("+ Add" on the bottom bar, "+" on a side bar) shows only while the pointer is on that
// bar, out (open or peeking), and the bar has room; the top bar has none (rule 2.1).
// In-game round 1: a peeking bar is out whole, its Add slot with its pins and "more", for as long as it
// is out (its 300 ms grace too), and so is a bar whose menu (more, a pin's) is open; a press does not
// take it away (the click on "more" or a pin); only a drag of a pin or a bar does.
inline bool addShown(const sswin::PullUpView& v, bool pointed, size_t count, Edge e, bool menu = false, bool dragging = false)
{
    return isPinBar(e) && v.bar && (v.peek || pointed || menu) && !dragging && int(count) < capacity(e);
}
// Pointing never changes a bar's size or moves its pins (the owner, 2026-11-29: a kept-open bottom bar
// widened by "+ Add" and, centred, shifted every pin): the Add slot's place is kept whenever the bar is
// out and has room, at rest too, and the slot is drawn there only while addShown. The bar's length,
// its grid's columns and the bottom bar's rows count the kept place.
inline bool addKept(const sswin::PullUpView& v, size_t count, Edge e)
{
    return isPinBar(e) && v.bar && int(count) < capacity(e);
}

// Open panel on pointing (decision 2, rule 2.3): the peek's numbers. The pin is the tab (a 150 ms
// rest opens), the panel the bar (300 ms after the pointer left both it goes), a click keeps it;
// never while in use (held, its menu open).
inline sswin::PullUp pointingTimer()
{
    sswin::PullUp t;
    t.restSec  = 0.15;
    t.graceSec = 0.3;
    t.autoHide = true;
    return t;
}

// Where a panel opened on pointing goes (decision 2 and 3): beside its pin at its own size (`w` x
// `h`), against the bar's inner edge (`barEdge`: the x of a side bar's inner edge, the y of the
// bottom bar's top or the top bar's bottom), centred on the pin where the screen allows; kept inside
// `screen`. UI units (dp) from the window's top left. An unmeasured size counts as none.
constexpr float kBesideGapDp = 4.f;
inline sswin::Rect besidePin(Edge edge, const sswin::Rect& pin, float barEdge, float w, float h, const sswin::Screen& screen)
{
    sswin::Rect r;
    r.w = finiteDp(w) && w > 0.f ? w : 0.f;
    r.h = finiteDp(h) && h > 0.f ? h : 0.f;
    const float cx = pin.x + pin.w * 0.5f, cy = pin.y + pin.h * 0.5f;
    auto fit = [](float v, float lo, float hi) { return std::max(lo, std::min(v, std::max(lo, hi))); };
    if (isSide(edge))
    {
        r.x = edge == Edge::Left ? barEdge + kBesideGapDp : barEdge - kBesideGapDp - r.w;
        r.y = fit(cy - r.h * 0.5f, screen.top, screen.bottom - r.h);
    }
    else
    {
        r.y = edge == Edge::Top ? barEdge + kBesideGapDp : barEdge - kBesideGapDp - r.h;
        r.x = fit(cx - r.w * 0.5f, screen.left, screen.right - r.w);
    }
    r.x = finiteDp(r.x) ? r.x : screen.left;
    r.y = finiteDp(r.y) ? r.y : screen.top;
    return r;
}

// Whether a panel opened by pointing is in use (rule 2.5), so that it does not go when the pointer
// leaves: pointing never gives it the keyboard, and the focus its opening took is not use. In use: a
// press that started in it (a click, a drag of its own), the keyboard focus the person gave it (by a
// press in it, or gained after it opened), a menu opened by a press in it.
struct PanelUse
{
    bool openFocus = false; // the focus it had when it opened (not the person's)
    bool own       = false; // its focus is the person's
    void opened(bool focused)
    {
        openFocus = focused;
        own       = false;
    }
    // `pressIn` a button held that went down in it; `focused` it has the keyboard; `menuOpen` a
    // menu is open; `lastPressIn` the last press went down in it.
    bool update(bool pressIn, bool focused, bool menuOpen, bool lastPressIn)
    {
        if (!focused)
            openFocus = false;
        if (pressIn || (focused && !openFocus))
            own = true;
        else if (!focused)
            own = false;
        return pressIn || (focused && own) || (menuOpen && lastPressIn);
    }
};

// Its slide (decision 2 and 3): out from its pin's bar to its place beside the pin, and back when it
// goes, as the bar slides (0.14 s, cubic ease-out); it starts 24 dp toward the bar.
constexpr double kPanelSlideSec = 0.14;
constexpr float  kSlideDp       = 24.f;
inline sswin::Rect slideStart(Edge edge, sswin::Rect to)
{
    switch (edge)
    {
        case Edge::Left: to.x -= kSlideDp; break;
        case Edge::Right: to.x += kSlideDp; break;
        case Edge::Bottom: to.y += kSlideDp; break;
        case Edge::Top: to.y -= kSlideDp; break;
    }
    return to;
}
// Where it is `t` of the way (0..1 of the slide's time; outside or nan: at `to`).
inline sswin::Rect slideAt(const sswin::Rect& from, const sswin::Rect& to, float t)
{
    if (!finiteDp(t) || t >= 1.f)
        return to;
    const float u = t <= 0.f ? 0.f : t;
    const float k = 1.f - (1.f - u) * (1.f - u) * (1.f - u); // cubic ease-out
    sswin::Rect r = to;
    r.x = from.x + (to.x - from.x) * k;
    r.y = from.y + (to.y - from.y) * k;
    return r;
}

// ---- the right-click menu (board 1b) ----

// Which rows a pin's menu (or a bar's empty space's) has: Move this pin to, Open panel on pointing
// (a pin that opens a panel), Move this bar to (a pin bar), Show names on this bar, Bar style, Keep
// this bar open (a pin bar while Auto-hide bars is on), Unpin.
struct MenuShape
{
    bool movePin = false, pointing = false, moveBar = false, names = true, style = true, keep = false, unpin = false;
};
inline MenuShape menuShape(Edge e, bool onPin, bool opensPanel, bool autoHide)
{
    MenuShape m;
    m.movePin  = onPin;
    m.pointing = onPin && opensPanel;
    m.moveBar  = isPinBar(e);
    m.keep     = isPinBar(e) && autoHide;
    m.unpin    = onPin;
    return m;
}

// What the Stand up / Stop flying pill rides on (rule 2.1, decision 5): the folded tab, the bar while
// out, the floor when the bar has no pins.
inline ssstand::Below standBelow(const sswin::PullUpView& v, bool hasPins, float floorDp, float heightDp = kBarDp)
{
    const Place    p = place(v, floorDp, Style::Fit, heightDp);
    ssstand::Below b;
    b.grid      = hasPins && (v.bar || v.tab);
    b.out       = v.bar;
    b.floorDp   = floorDp;
    b.tabTopDp  = p.tabTopDp;
    b.gridTopDp = p.barTopDp;
    return b;
}

// The first-login hint (decision 2, board 5b; rules 3.5, 8.1): once on an account, for a hint's eight
// seconds, just above the tab (above the Stand up pill when that shows), until the bar comes out.
constexpr const char* kHintText = "Your buttons are here. Point at the tab to show them, click to keep them open.";
constexpr double      kHintSec  = 8.0;
struct Hint
{
    double since = -1.0; // when it showed (or -1)
    bool   done  = false;
    bool   started() const { return since >= 0.0; }
    // `pending`: never shown on this account (or asked for again); `folded`: the tab shows; `out`:
    // the bar is out. True while it shows; the first true is when the caller stores that it did.
    bool update(bool pending, bool folded, bool out, double now)
    {
        if (done)
            return false;
        if (since < 0.0)
        {
            if (!pending || !folded || out)
                return false;
            since = now;
            return true;
        }
        if (out || now - since >= kHintSec - 1e-6)
        {
            done = true;
            return false;
        }
        return true;
    }
};
// Its bottom, dp above the window's bottom edge: 8 dp above what is below it.
inline float hintBottomDp(const ssstand::Below& below, bool standShown)
{
    const float edge = ssstand::edgeDp(below);
    return standShown ? ssstand::pillBottomDp(edge) + kBarDp + ssstand::kGapDp : ssstand::pillBottomDp(edge);
}
} // namespace sspin
