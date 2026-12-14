// #703 The People panel's pure rules (task 21; board 9, decision 7, rules 6.5 and 8.9; decision 19, board
// 19), std only so the tests can compile them (scripts/check/test_newui_people.cpp): the views and the
// words that open them, Nearby's place groups (Within chat range, On this parcel, In this region, In
// nearby regions; first fit), then by distance (decision 19; friends not first, owner 2026-11-30), the lines the
// list draws (a header with its count, then its people), the distance text, the marks after a name, the
// new account's age chip and the row's tooltip. Distances are read by bits (a NaN never compares, and
// MSVC /fp:fast would fold a test of it away): an unknown distance is never in chat range, last in its
// group, and has no text.
#pragma once

#include "ssnewuiparts.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace sspeople
{
// Board 9's order. A plain open opens the last one used (UINewPeopleView), the first time Nearby.
enum class ViewId { Nearby, Friends, Groups, Recent, Blocked };
constexpr int kViews       = 5;
constexpr int kDefaultView = int(ViewId::Nearby);

inline const char* viewName(int v)
{
    static const char* const names[kViews] = { "Nearby", "Friends", "Groups", "Recent", "Blocked" };
    return v >= 0 && v < kViews ? names[v] : "";
}

// A saved view number: a good one stays, anything else (garbage in the setting) is Nearby.
inline int clampView(long long v) { return v >= 0 && v < kViews ? int(v) : kDefaultView; }

// What a way in names: the classic People tab ("nearby_panel"), a short word, or "people:<tab>" (the
// routing table's words). -1: none named (a plain open keeps its view).
inline int viewFromArg(const std::string& arg)
{
    std::string a = arg;
    if (a.compare(0, 7, "people:") == 0)
        a.erase(0, 7);
    static const char* const words[kViews][2] = { { "nearby", "nearby_panel" }, { "friends", "friends_panel" },
                                                  { "groups", "groups_panel" }, { "recent", "recent_panel" },
                                                  { "blocked", "blocked_panel" } };
    for (int v = 0; v < kViews; ++v)
        if (a == words[v][0] || a == words[v][1])
            return v;
    return -1;
}

// A distance the list can use: finite and not negative-infinite, by bits.
inline bool known(float d)
{
    std::uint32_t bits;
    std::memcpy(&bits, &d, sizeof bits);
    return ((bits >> 23) & 0xFFu) != 0xFFu;
}
// An avatar whose distance is not known (unknown altitude, the radar's rule): sorts last, further away,
// and has no distance text. Built from its bits (not a computed NaN).
inline float unknownDist()
{
    const std::uint32_t bits = 0x7FC00000u;
    float               f;
    std::memcpy(&f, &bits, sizeof f);
    return f;
}
constexpr float kFar = 3.0e38f; // where an unknown distance sorts

struct Item
{
    bool        isFriend = false;
    float       dist     = 0.f;
    bool        onParcel = false, inRegion = false; // on the agent's parcel; in the agent's region
    std::string sortName; // the name order within equal distances is the caller's (a stable sort)
    std::string id;       // who (the order a person keeps is by id)
};

// Decision 19's place groups, in order. Each person is in the first that fits: within the region's chat
// range (the edge counts; an unknown distance never is), on this parcel, in this region, in nearby
// regions. A parcel test outside the agent's region counts for nothing.
enum class Place { ChatRange, Parcel, Region, NearbyRegions };
constexpr int kPlaces = 4;

inline int placeOf(float dist, float chatRange, bool onParcel, bool inRegion)
{
    if (known(dist) && known(chatRange) && dist <= chatRange)
        return int(Place::ChatRange);
    if (inRegion)
        return onParcel ? int(Place::Parcel) : int(Place::Region);
    return int(Place::NearbyRegions);
}
inline int groupOf(const Item& i, float chatRange) { return placeOf(i.dist, chatRange, i.onParcel, i.inRegion); }

inline float sortDist(float d) { return known(d) ? d : kFar; }

// The order within the list: by group, then by distance (owner 2026-11-30: plain distance; friends stand out
// by their colour, not by being moved first). Within a group everyone is one class.
inline int classOf(const Item& i, float chatRange) { return groupOf(i, chatRange); }

// The display order. Stable, so people at equal distance keep the order they came in (by name).
inline std::vector<size_t> order(const std::vector<Item>& items, float chatRange)
{
    std::vector<size_t> out(items.size());
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = i;
    std::stable_sort(out.begin(), out.end(), [&](size_t a, size_t b) {
        const int ca = classOf(items[a], chatRange), cb = classOf(items[b], chatRange);
        if (ca != cb)
            return ca < cb;
        return sortDist(items[a].dist) < sortDist(items[b].dist);
    });
    return out;
}

// The steady order (Nearby is redrawn every second; a list that moves under the pointer is never clicked
// right). `prev` is the ids in the order last shown. A first build (no prev) sorts as `order`. Later:
// people who left drop out, people who arrived join, and the rest keep their places. Frozen (the pointer
// is over the list, or a card or menu is open): arrivals go at the end of their place group and nothing
// else moves, except that the place groups stay whole (a person crossing the chat range changes group).
// Not frozen: a person moves only when past a neighbour of their own group by more than 2 m, so a one-metre wobble never swaps rows.
constexpr float kHysteresisM = 2.f;

inline std::vector<size_t> arrange(const std::vector<Item>& items, const std::vector<std::string>& prev, float chatRange, bool frozen)
{
    if (prev.empty())
        return order(items, chatRange);
    std::vector<size_t> seq;
    std::vector<bool>   used(items.size(), false);
    for (const std::string& id : prev)
        for (size_t i = 0; i < items.size(); ++i)
            if (!used[i] && items[i].id == id)
            {
                used[i] = true;
                seq.push_back(i);
                break;
            }
    std::stable_sort(seq.begin(), seq.end(), [&](size_t x, size_t y) { return groupOf(items[x], chatRange) < groupOf(items[y], chatRange); });
    for (size_t i = 0; i < items.size(); ++i)
    {
        if (used[i])
            continue;
        if (frozen)
        {
            const int g  = groupOf(items[i], chatRange);
            size_t    at = 0; // (after the last of its group, or of an earlier group)
            for (size_t k = 0; k < seq.size(); ++k)
                if (groupOf(items[seq[k]], chatRange) <= g)
                    at = k + 1;
            seq.insert(seq.begin() + std::ptrdiff_t(at), i);
        }
        else
            seq.push_back(i);
    }
    if (!frozen)
    {
        const auto after = [&](size_t x, size_t y) {
            const int cx = classOf(items[x], chatRange), cy = classOf(items[y], chatRange);
            return cx != cy ? cx > cy : sortDist(items[x].dist) > sortDist(items[y].dist) + kHysteresisM;
        };
        for (size_t i = 1; i < seq.size(); ++i)
            for (size_t j = i; j > 0 && after(seq[j - 1], seq[j]); --j)
                std::swap(seq[j - 1], seq[j]);
    }
    return seq;
}

inline const char* groupLabel(int group)
{
    static const char* const labels[kPlaces] = { "Within chat range", "On this parcel", "In this region", "In nearby regions" };
    return group >= 0 && group < kPlaces ? labels[group] : "";
}

inline const char* friendGroupLabel(int group)
{
    return group == 0 ? "Online" : group == 1 ? "Offline" : "";
}

// One line of the list: a group's header (with how many people it holds) or a person (an index into the
// items, in display order).
struct Line
{
    bool   header = false;
    int    group  = 0, count = 0;
    size_t item   = 0;
};

// The lines for items already in display order: a header before each group that has people.
inline std::vector<Line> lines(const std::vector<Item>& items, float chatRange)
{
    std::vector<Line> out;
    int               last = -1;
    for (size_t i = 0; i < items.size(); ++i)
    {
        const int g = groupOf(items[i], chatRange);
        if (g != last)
        {
            int n = 0;
            for (size_t j = i; j < items.size() && groupOf(items[j], chatRange) == g; ++j)
                ++n;
            Line h;
            h.header = true;
            h.group  = g;
            h.count  = n;
            out.push_back(h);
            last = g;
        }
        Line l;
        l.item = i;
        out.push_back(l);
    }
    return out;
}

// The other views: one line per person, no headers.
inline std::vector<Line> plainLines(size_t n)
{
    std::vector<Line> out(n);
    for (size_t i = 0; i < n; ++i)
        out[i].item = i;
    return out;
}

// Friends view lines: Online header with count, then Offline header with count (input already online-first).
inline std::vector<Line> friendLines(const std::vector<bool>& online)
{
    std::vector<Line> out;
    int               last = -1;
    for (size_t i = 0; i < online.size(); ++i)
    {
        const int g = online[i] ? 0 : 1;
        if (g != last)
        {
            int n = 0;
            for (size_t j = i; j < online.size() && (online[j] ? 0 : 1) == g; ++j)
                ++n;
            Line h;
            h.header = true;
            h.group  = g;
            h.count  = n;
            out.push_back(h);
            last = g;
        }
        Line l;
        l.item = i;
        out.push_back(l);
    }
    return out;
}

// Lines are not all one height: a range's line is 28 dp (board 9), a person 22 dp.
constexpr float kRowDp = 22.f, kHeadDp = 28.f;
inline float    lineHeight(const Line& l) { return l.header ? kHeadDp : kRowDp; }

// The list's measure is the window parts' one (decision 26, ssnewuiparts.h), with People's line heights.
inline int fitFrom(const std::vector<Line>& ls, int first, float h) { return ssparts::fitFrom(ls, first, h, lineHeight); }
inline int lastFirst(const std::vector<Line>& ls, float h) { return ssparts::lastFirst(ls, h, lineHeight); }
inline int revealFirst(const std::vector<Line>& ls, int first, int i, float h) { return ssparts::revealFirst(ls, first, i, h, lineHeight); }

// "3 m": whole metres, at the right of a row. Nothing for what is not a distance.
inline std::string distText(float m)
{
    if (!known(m) || m < 0.f)
        return std::string();
    const float capped = m > 99999.f ? 99999.f : m;
    char        buf[16];
    std::snprintf(buf, sizeof buf, "%d m", int(capped + 0.5f));
    return buf;
}

// The picture's stand-in: the name's first letter, an ASCII one upper-cased, a UTF-8 letter whole (a cut
// one, or no letter, is nothing).
inline std::string firstLetter(const std::string& name)
{
    size_t i = 0;
    while (i < name.size() && (name[i] == ' ' || name[i] == '\t'))
        ++i;
    if (i >= name.size())
        return std::string();
    const unsigned char c   = static_cast<unsigned char>(name[i]);
    const size_t        len = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
    if (i + len > name.size())
        return std::string();
    std::string out = name.substr(i, len);
    if (len == 1 && out[0] >= 'a' && out[0] <= 'z')
        out[0] = char(out[0] - 'a' + 'A');
    return out;
}

// Decision 19's marks after a name, each an icon saying its word on pointing: Speaking, Typing, Your
// notes. At most two show; the live ones (speaking, typing) win.
constexpr unsigned kMarkSpeaking = 1u, kMarkTyping = 2u, kMarkNotes = 4u;
inline unsigned marksShown(bool speaking, bool typing, bool notes)
{
    unsigned out = 0u;
    int      n   = 0;
    if (speaking) { out |= kMarkSpeaking; ++n; }
    if (typing) { out |= kMarkTyping; ++n; }
    if (notes && n < 2) out |= kMarkNotes;
    return out;
}

// "2 days" for one day or more, "under a day" for less.
inline std::string daysText(int days)
{
    return days <= 0 ? std::string("under a day") : days == 1 ? std::string("1 day") : std::to_string(days) + " days";
}

// The new account's chip: its age in words while it is no older than `alertDays` (the classic age
// alert's RadarAvatarAgeAlertValue, 7, the same test). Unknown (-1) or hidden (-2) ages, and a garbage
// threshold, show nothing.
inline std::string ageChip(int days, int alertDays)
{
    if (days < 0 || alertDays < 0 || days > alertDays)
        return std::string();
    return daysText(days);
}

// The account's age in the tooltip: days, months after 30 days, years after 364. -2: hidden by its
// owner; other negatives: not known yet.
inline std::string accountAge(int days)
{
    if (days == -2)
        return "account age hidden";
    if (days < 0)
        return std::string();
    if (days <= 30)
        return "account " + daysText(days) + " old";
    if (days < 365)
    {
        const int m = days / 30;
        return "account " + std::to_string(m) + (m == 1 ? " month old" : " months old");
    }
    const int y = days / 365;
    return "account " + std::to_string(y) + (y == 1 ? " year old" : " years old");
}

// When they arrived (seconds since the radar first saw them); negative: not known.
inline std::string arrived(long long secs)
{
    if (secs < 0)
        return std::string();
    if (secs < 60)
        return "Arrived just now";
    if (secs < 3600)
        return "Arrived " + std::to_string(secs / 60) + " min ago";
    return "Arrived " + std::to_string(secs / 3600) + " h ago";
}

// The first line of your notes that has words, trimmed, cut after `most` letters (never inside a UTF-8
// letter) with an ellipsis.
inline std::string notesLine(const std::string& notes, size_t most = 60)
{
    size_t at = 0;
    while (at < notes.size())
    {
        size_t end = notes.find('\n', at);
        if (end == std::string::npos)
            end = notes.size();
        size_t a = at, b = end;
        while (a < b && (notes[a] == ' ' || notes[a] == '\t' || notes[a] == '\r'))
            ++a;
        while (b > a && (notes[b - 1] == ' ' || notes[b - 1] == '\t' || notes[b - 1] == '\r'))
            --b;
        if (a < b)
        {
            size_t letters = 0, i = a;
            while (i < b && letters < most)
            {
                const unsigned char c = static_cast<unsigned char>(notes[i]);
                i += c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
                ++letters;
            }
            if (i >= b)
                return notes.substr(a, b - a);
            return notes.substr(a, i - a) + "\xE2\x80\xA6";
        }
        at = end + 1;
    }
    return std::string();
}

// The row's tooltip (rule 3.6, board 19), laid out a line at a time: the name; the group, the distance
// and sitting; when they arrived and the account's age; the first line of your notes. What is not
// known is left out.
struct Tip
{
    std::string name, dist, notes;
    int         group       = 0;
    bool        sitting     = false;
    long long   arrivedSecs = -1;
    int         ageDays     = -1;
};
inline std::string tipText(const Tip& t)
{
    static const char kDot[] = " \xC2\xB7 ";
    std::string        out   = t.name + "\n" + groupLabel(t.group);
    if (!t.dist.empty())
        out += ", " + t.dist;
    if (t.sitting)
        out += std::string(kDot) + "sitting";
    const std::string when = arrived(t.arrivedSecs), age = accountAge(t.ageDays);
    if (!when.empty() || !age.empty())
        out += "\n" + when + (!when.empty() && !age.empty() ? kDot : "") + age;
    const std::string note = notesLine(t.notes);
    if (!note.empty())
        out += "\nYour notes: " + note;
    return out;
}
} // namespace sspeople
