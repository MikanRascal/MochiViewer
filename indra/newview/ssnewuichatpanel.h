// #703 The Chat panel's own rules (boards 7a-7c, decision 6), on the maintainer's conversations window
// (ssnewuichat.cpp). Pure and host-tested (scripts/check/test_newui_chatpanel.cpp, the newui-chatpanel
// check). Standard headers only.
//  - the column (6.2): collapsed to pictures (47 dp, the default) or expanded to pictures and names
//    (170 dp, the width remembered); its handle toggles on a click and sets the width on a drag, a drag
//    let go under 120 dp collapsing it; never wider than 260 dp nor 60 % of the panel;
//  - its marks: the count on a row (99+), the tooltip's caption, the picture's stand-in (initials on the
//    board's two-stop hue disc);
//  - the log's selected lines as the text Copy puts on the clipboard (classic's "[time] Name: text");
//  - the emoji picker's search over the classic dictionary's short codes;
//  - Contacts (6.3): friends online, then groups (six, then "Show N more"), then friends offline
//    (folded), each by name; a filter shows the matches with every section open; "Search all
//    residents…" last.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace sschat
{
// ---- the column ----
constexpr float kColumnCollapsedDp = 47.f;
constexpr float kColumnExpandedDp  = 170.f;
constexpr float kExpandAtDp        = 120.f;
constexpr float kColumnMaxDp       = 260.f;

// Finite without std::isfinite (it folds to true under -ffast-math and MSVC /fp:fast).
inline bool finite(float v)
{
    uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof bits);
    return (bits & 0x7f800000u) != 0x7f800000u;
}

struct Column
{
    bool  expanded = false;
    float width    = kColumnExpandedDp; // the expanded width, remembered while collapsed
};

// A saved width: garbage is the default, the rest kept in [120, 260].
inline float savedWidth(float saved)
{
    if (!finite(saved) || saved <= 0.f)
        return kColumnExpandedDp;
    return std::min(std::max(saved, kExpandAtDp), kColumnMaxDp);
}

inline float columnWidth(const Column& c) { return c.expanded ? savedWidth(c.width) : kColumnCollapsedDp; }

inline bool pastDrag(float dx, float dy) { return std::fabs(dx) > 3.f || std::fabs(dy) > 3.f; }

// The handle let go: a click (not `dragged`) toggles; a drag of `dx` dp from the width shown at the press
// expands to where it was let go (past 120 dp) or collapses, the remembered width kept.
inline Column afterHandle(const Column& start, float dx, bool dragged, float panelW)
{
    Column out = start;
    out.width  = savedWidth(start.width);
    if (!dragged)
    {
        out.expanded = !start.expanded;
        return out;
    }
    if (!finite(dx))
        return out;
    const float w = columnWidth(start) + dx;
    if (w < kExpandAtDp)
    {
        out.expanded = false;
        return out;
    }
    float most = kColumnMaxDp;
    if (finite(panelW) && panelW > 0.f)
        most = std::max(kExpandAtDp, std::min(most, panelW * 3.f / 5.f));
    out.expanded = true;
    out.width    = std::min(w, most);
    return out;
}

// ---- marks ----
inline std::string countLabel(int n)
{
    if (n <= 0)
        return std::string();
    return n > 99 ? std::string("99+") : std::to_string(n);
}

inline std::string unreadCaption(int n)
{
    if (n <= 0)
        return std::string();
    return n == 1 ? std::string("1 new message") : countLabel(n) + " new messages";
}

// The first letters of the first `letters` words, ASCII upper-cased, a UTF-8 letter kept whole.
inline std::string initials(const std::string& name, int letters)
{
    std::string out;
    int         words = 0;
    for (size_t i = 0; i < name.size() && words < letters;)
    {
        const unsigned char c = static_cast<unsigned char>(name[i]);
        if (c == ' ' || c == '\t')
        {
            ++i;
            continue;
        }
        size_t len = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
        if (i + len > name.size())
            break;
        std::string letter = name.substr(i, len);
        if (len == 1 && c >= 'a' && c <= 'z')
            letter[0] = char(c - 'a' + 'A');
        out += letter;
        ++words;
        while (i < name.size() && name[i] != ' ' && name[i] != '\t')
            ++i;
    }
    return out;
}

inline uint32_t seedOf(const std::string& id)
{
    uint32_t h = 2166136261u;
    for (unsigned char c : id)
        h = (h ^ c) * 16777619u;
    return h;
}

// "#rrggbb" of hsl(h, s, l), h in degrees.
inline std::string hsl(float h, float s, float l)
{
    if (!finite(h))
        h = 0.f;
    h = std::fmod(h, 360.f);
    if (h < 0.f)
        h += 360.f;
    s = std::min(std::max(finite(s) ? s : 0.f, 0.f), 1.f);
    l = std::min(std::max(finite(l) ? l : 0.f, 0.f), 1.f);
    const float c = (1.f - std::fabs(2.f * l - 1.f)) * s;
    const float x = c * (1.f - std::fabs(std::fmod(h / 60.f, 2.f) - 1.f));
    const float m = l - c / 2.f;
    float       r = 0, g = 0, b = 0;
    if (h < 60.f) { r = c; g = x; }
    else if (h < 120.f) { r = x; g = c; }
    else if (h < 180.f) { g = c; b = x; }
    else if (h < 240.f) { g = x; b = c; }
    else if (h < 300.f) { r = x; b = c; }
    else { r = c; b = x; }
    const auto byte = [](float v) { return int(std::lround(std::min(std::max(v, 0.f), 1.f) * 255.f)); };
    char buf[8];
    std::snprintf(buf, sizeof buf, "#%02x%02x%02x", byte(r + m), byte(g + m), byte(b + m));
    return buf;
}

// The board's picture disc for someone with no picture yet: hue h at 42 % / 52 % to h + 35 at 45 % / 32 %.
inline std::string discDecorator(uint32_t seed)
{
    const float h = float(seed % 360u);
    return "linear-gradient(135deg, " + hsl(h, .42f, .52f) + ", " + hsl(h + 35.f, .45f, .32f) + ")";
}

// ---- the log's selection ----
struct Range
{
    size_t from = 0, to = 0;
    bool   contains(size_t i) const { return i >= from && i <= to; }
};
inline Range range(size_t anchor, size_t focus) { return { std::min(anchor, focus), std::max(anchor, focus) }; }

// #1704 Selecting part of a text (ssnewuitextselect.h measures it): a point of the log's selection is a
// line (its history index) and a character of its message; kHead is before the line's time and name, so a
// selection from there takes them too.
constexpr int kHead = -1;
struct TextPoint
{
    uint64_t line = 0;
    int      at   = 0;
};
inline bool before(const TextPoint& a, const TextPoint& b) { return a.line < b.line || (a.line == b.line && a.at < b.at); }
// What a selection between `a` and `b` (either order) holds of `line`, whose message is `length` characters:
// [from, to), `from` kHead when its time and name are in it too. False when nothing of the line is.
inline bool covers(TextPoint a, TextPoint b, uint64_t line, int length, int& from, int& to)
{
    if (before(b, a))
        std::swap(a, b);
    if (line < a.line || line > b.line)
        return false;
    from = line == a.line ? std::min(a.at, length) : kHead;
    to   = line == b.line ? std::min(b.at, length) : length;
    return from < to;
}
// The caret place nearest `x`: `edges[i]` is where character i starts, the last edge where the text ends.
inline size_t nearestEdge(const std::vector<float>& edges, float x)
{
    size_t best = 0;
    for (size_t i = 1; i < edges.size(); ++i)
        if (std::fabs(edges[i] - x) < std::fabs(edges[best] - x))
            best = i;
    return best;
}
// The word a double click at character `at` takes: [from, to) of letters and digits (any non-ASCII letter,
// ' and _ inside a word), else the run of spaces or the one mark there.
inline void wordAround(const std::u32string& text, size_t at, size_t& from, size_t& to)
{
    from = to = 0;
    if (text.empty())
        return;
    if (at >= text.size())
        at = text.size() - 1;
    const auto kind = [](char32_t c) -> int
    {
        if (c == U' ' || c == U'\t' || c == U'\n' || c == 0xA0)
            return 0;
        if ((c >= U'0' && c <= U'9') || (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || c == U'_' || c == U'\'' || c >= 0x80)
            return 1;
        return 2;
    };
    const int k = kind(text[at]);
    from = at;
    to   = at + 1;
    if (k == 2)
        return;
    while (from > 0 && kind(text[from - 1]) == k)
        --from;
    while (to < text.size() && kind(text[to]) == k)
        ++to;
}

struct CopyLine
{
    std::string time, from, text; // `from` as the line shows it ("Name: ", or the emote's "Name")
};

inline std::string copyText(const std::vector<CopyLine>& lines, bool times)
{
    std::string out;
    for (size_t i = 0; i < lines.size(); ++i)
    {
        if (i)
            out += '\n';
        if (times && !lines[i].time.empty())
            out += "[" + lines[i].time + "] ";
        out += lines[i].from + lines[i].text;
    }
    return out;
}

// The text of a line's rich markup (ssnewuichatmarkup.h): tags dropped, the escapes undone.
inline std::string plainText(const std::string& rich)
{
    std::string out;
    out.reserve(rich.size());
    for (size_t i = 0; i < rich.size();)
    {
        if (rich[i] == '<')
        {
            const size_t end = rich.find('>', i);
            i = end == std::string::npos ? rich.size() : end + 1;
            continue;
        }
        if (rich[i] == '&')
        {
            static const char* const kFrom[] = { "&amp;", "&lt;", "&gt;", "&quot;", "&#39;", "&apos;", "&#123;", "&#125;" };
            static const char        kTo[]   = { '&', '<', '>', '"', '\'', '\'', '{', '}' };
            bool                     done    = false;
            for (size_t k = 0; k < 8 && !done; ++k)
                if (rich.compare(i, std::strlen(kFrom[k]), kFrom[k]) == 0)
                {
                    out += kTo[k];
                    i += std::strlen(kFrom[k]);
                    done = true;
                }
            if (done)
                continue;
        }
        out += rich[i++];
    }
    return out;
}

// ---- emoji ----
struct Emoji
{
    std::string              glyph; // UTF-8
    std::vector<std::string> codes; // short codes, lower case, without colons
    std::string              category;
};

inline std::string lowerAscii(std::string s)
{
    for (char& c : s)
        if (c >= 'A' && c <= 'Z')
            c = char(c - 'A' + 'a');
    return s;
}

// Indices into `all`, best first: a code equal to the query, a code starting with it, a word of a code
// starting with it, then a code holding it; the dictionary's order within each. ":smile:" is "smile".
// An empty query lists `all` in order. At most `limit`.
// ---- shortcodes typed in the field (the classic field's): ":hea" suggests, ":heart:" becomes the glyph ----
inline bool shortcodeChar(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '+';
}
// The code being typed at the end of `line` (without its colon), or "" when there is none: a colon at the
// start or after a space, then 2+ code characters to the end.
inline std::string emojiToken(const std::string& line)
{
    const size_t colon = line.find_last_of(':');
    if (colon == std::string::npos || (colon > 0 && line[colon - 1] != ' ') || line.size() - colon - 1 < 2)
        return {};
    for (size_t i = colon + 1; i < line.size(); ++i)
        if (!shortcodeChar(line[i]))
            return {};
    return lowerAscii(line.substr(colon + 1));
}
// `line` with a finished ":code:" at its end replaced by the emoji whose code it is; otherwise as typed.
inline std::string replaceShortcode(const std::string& line, const std::vector<Emoji>& all)
{
    if (line.size() < 3 || line.back() != ':')
        return line;
    const size_t open = line.find_last_of(':', line.size() - 2);
    if (open == std::string::npos || (open > 0 && line[open - 1] != ' ') || open + 1 >= line.size() - 1)
        return line;
    for (size_t i = open + 1; i + 1 < line.size(); ++i)
        if (!shortcodeChar(line[i]))
            return line;
    const std::string code = lowerAscii(line.substr(open + 1, line.size() - open - 2));
    for (const Emoji& e : all)
        for (const std::string& c : e.codes)
            if (c == code)
                return line.substr(0, open) + e.glyph;
    return line;
}

inline std::vector<size_t> emojiSearch(const std::vector<Emoji>& all, const std::string& query, size_t limit)
{
    std::string q = lowerAscii(query);
    while (!q.empty() && (q.front() == ':' || q.front() == ' '))
        q.erase(q.begin());
    while (!q.empty() && (q.back() == ':' || q.back() == ' '))
        q.pop_back();
    std::vector<size_t> rank[4];
    for (size_t i = 0; i < all.size(); ++i)
    {
        if (q.empty())
        {
            rank[0].push_back(i);
            continue;
        }
        int best = 4;
        for (const std::string& code : all[i].codes)
        {
            const size_t at = code.find(q);
            if (at == std::string::npos)
                continue;
            int r = 3;
            if (code == q)
                r = 0;
            else if (at == 0)
                r = 1;
            else
                for (size_t p = code.find_first_of("_-"); p != std::string::npos; p = code.find_first_of("_-", p + 1))
                    if (code.compare(p + 1, q.size(), q) == 0)
                    {
                        r = 2;
                        break;
                    }
            best = std::min(best, r);
        }
        if (best < 4)
            rank[best].push_back(i);
    }
    std::vector<size_t> out;
    for (const auto& r : rank)
        for (size_t i : r)
        {
            if (out.size() >= limit)
                return out;
            out.push_back(i);
        }
    return out;
}

// ---- Contacts ----
struct Person
{
    std::string id, name, key; // key: more to match a filter against (the user name); may be empty
    bool        online = false;
    int         unread = 0;
    std::string sortKey{};     // the classic list's order (FSFriendListSortOrder: user or display name); empty: name
};

// ---- the conversations' order: the classic Sort by (ConversationSortOrder), as LLConversationSort ----
// `type` as classic numbers sessions: 2 nearby, 3 one-to-one, 4 ad hoc, 5 group. `time` the last activity
// (hasTime false: none), `opened` the order the session was opened in.
struct Session
{
    int           type = 3;
    std::string   name;
    double        time    = 0.0;
    bool          hasTime = false;
    std::uint64_t opened  = 0;
};
inline unsigned sessionOrderOf(unsigned conversationSortOrder) { return (conversationSortOrder >> 16) & 0xFFFFu; }
// 0 by name, 1 by date (most recent first), 2 by type, 4 by opening order; nearbyTop: ConversationsNearbyChatAtTop.
inline bool sessionBefore(const Session& a, const Session& b, unsigned by, bool nearbyTop)
{
    const bool na = a.type == 2, nb = b.type == 2;
    if (nearbyTop && na != nb)
        return na;
    if (by == 4)
    {
        if (na != nb)
            return nb;
        if (a.opened != b.opened)
            return a.opened < b.opened;
    }
    if (by == 1)
    {
        if (a.hasTime && b.hasTime && a.time != b.time)
            return a.time > b.time;
        if (a.hasTime != b.hasTime)
            return a.hasTime;
    }
    else
    {
        if (by != 4 && na != nb)
            return nb;
        if (by == 2 && a.type != b.type)
            return a.type < b.type;
    }
    const std::string la = lowerAscii(a.name), lb = lowerAscii(b.name);
    return la != lb ? la < lb : a.name < b.name;
}
struct Group
{
    std::string id, name, key;
    int         unread = 0;
};

enum class RowKind { Header, Friend, Group, More, Search };
enum class Section { Online, Groups, Offline, None };

struct ContactRow
{
    RowKind     kind = RowKind::Header;
    Section     section = Section::None;
    std::string label, count;
    size_t      index = 0; // a friend's or group's index into its source list
    bool        open  = true; // a header: its section shows
};

struct ContactsView
{
    bool   onlineOpen = true, groupsOpen = true, offlineOpen = false; // decision 6.3: offline friends folded
    bool   allGroups  = false; // "Show N more" pressed
    size_t groupsShown = 6;
};

inline std::vector<ContactRow> contactRows(const std::vector<Person>& friends, const std::vector<Group>& groups,
                                           const std::string& query, const ContactsView& view)
{
    const std::string q        = lowerAscii(query);
    const bool        filtered = !q.empty();
    const auto        matches  = [&](const std::string& name, const std::string& key)
    { return !filtered || lowerAscii(name).find(q) != std::string::npos || lowerAscii(key).find(q) != std::string::npos; };
    const auto byName = [](const std::string& a, const std::string& b)
    {
        const std::string la = lowerAscii(a), lb = lowerAscii(b);
        return la != lb ? la < lb : a < b;
    };
    std::vector<size_t> online, offline, grp;
    for (size_t i = 0; i < friends.size(); ++i)
        if (matches(friends[i].name, friends[i].key))
            (friends[i].online ? online : offline).push_back(i);
    for (size_t i = 0; i < groups.size(); ++i)
        if (matches(groups[i].name, groups[i].key))
            grp.push_back(i);
    const auto keyOf = [&](size_t i) -> const std::string& { return friends[i].sortKey.empty() ? friends[i].name : friends[i].sortKey; };
    std::stable_sort(online.begin(), online.end(), [&](size_t a, size_t b) { return byName(keyOf(a), keyOf(b)); });
    std::stable_sort(offline.begin(), offline.end(), [&](size_t a, size_t b) { return byName(keyOf(a), keyOf(b)); });
    std::stable_sort(grp.begin(), grp.end(), [&](size_t a, size_t b) { return byName(groups[a].name, groups[b].name); });

    std::vector<ContactRow> out;
    const auto header = [&](Section s, const char* label, const std::string& count, bool open)
    {
        ContactRow r;
        r.kind    = RowKind::Header;
        r.section = s;
        r.label   = label;
        r.count   = count;
        r.open    = open;
        out.push_back(r);
    };
    const auto people = [&](Section s, const std::vector<size_t>& list)
    {
        for (size_t i : list)
        {
            ContactRow r;
            r.kind    = RowKind::Friend;
            r.section = s;
            r.label   = friends[i].name;
            r.index   = i;
            out.push_back(r);
        }
    };
    if (!online.empty())
    {
        const bool open = filtered || view.onlineOpen;
        header(Section::Online, "Friends online", std::to_string(online.size()), open);
        if (open)
            people(Section::Online, online);
    }
    if (!grp.empty())
    {
        const bool open = filtered || view.groupsOpen;
        header(Section::Groups, "Groups", filtered ? std::to_string(grp.size()) + " of " + std::to_string(groups.size()) : std::to_string(groups.size()), open);
        if (open)
        {
            const size_t shown = filtered || view.allGroups ? grp.size() : std::min(grp.size(), view.groupsShown);
            for (size_t k = 0; k < shown; ++k)
            {
                ContactRow r;
                r.kind    = RowKind::Group;
                r.section = Section::Groups;
                r.label   = groups[grp[k]].name;
                r.index   = grp[k];
                out.push_back(r);
            }
            if (shown < grp.size())
            {
                ContactRow r;
                r.kind    = RowKind::More;
                r.section = Section::Groups;
                r.label   = "Show " + std::to_string(grp.size() - shown) + " more";
                out.push_back(r);
            }
        }
    }
    if (!offline.empty())
    {
        const bool open = filtered || view.offlineOpen;
        header(Section::Offline, "Friends offline", std::to_string(offline.size()), open);
        if (open)
            people(Section::Offline, offline);
    }
    ContactRow search;
    search.kind  = RowKind::Search;
    search.label = "Search all residents\xE2\x80\xA6";
    out.push_back(search);
    return out;
}

// Which of `rows` Contacts rows show their picture: the rows in view (first..last, from the list's last
// layout) and `margin` rows either side, at most `cap` from the first of those; with no layout yet
// (first < 0, or last < first) the first `cap` rows. A picture is a profile request and an image slot, so
// rows far out of view never ask -- but a row scrolled into view always does (in-game, a cap by list
// position left offline friends past the 48th row without a picture for good).
inline std::vector<bool> contactPictureRows(size_t rows, int first, int last, size_t margin, size_t cap)
{
    std::vector<bool> on(rows, false);
    if (!rows || !cap)
        return on;
    size_t from = 0, to = std::min(rows, cap); // [from, to)
    if (first >= 0 && last >= first)
    {
        const size_t f = size_t(first), l = size_t(last);
        from = f > margin ? f - margin : 0;
        to   = std::min(rows, l + margin + 1);
        if (from >= rows) // a stale layout past the end (the list just got shorter): its last rows
            from = rows > cap ? rows - cap : 0, to = rows;
        to = std::min(to, from + cap);
    }
    for (size_t i = from; i < to; ++i)
        on[i] = true;
    return on;
}
// ---- typing ----

// Nearby: restart the typing animation now. LLAgent stops it on its own TYPING_TIMEOUT_SECS (5 s) after
// the last start, so every keystroke restarts it, as the classic chat bar does: `line` the field now,
// `lastSent` the field at the last start. Nothing for an empty field (that is the stop) or a command
// line ("/...": the animation runs on channel 0 only).
inline bool typingRestart(const std::string& line, const std::string& lastSent)
{
    return !line.empty() && line[0] != '/' && line != lastSent;
}

// A one-to-one IM's "is typing" (classic LLFloaterIMSession): a start when typing begins and again every
// kTypingResend seconds while keys keep coming (the other side clears it 9 s after the last one), a stop
// when the field empties or no key came for kTypingIdle seconds. `typing` the field asks for it, `sent`
// a start is standing, `sentAt` / `keyAt` the last start and the last key (seconds).
constexpr double kTypingResend = 4.0; // ME_TYPING_TIMEOUT
constexpr double kTypingIdle   = 5.0; // LLAgent::TYPING_TIMEOUT_SECS
enum class TypingSend { None, Start, Stop };
inline TypingSend imTyping(bool typing, bool sent, double now, double sentAt, double keyAt)
{
    if (!typing || now - keyAt > kTypingIdle)
        return sent ? TypingSend::Stop : TypingSend::None;
    if (!sent || now - sentAt > kTypingResend)
        return TypingSend::Start;
    return TypingSend::None;
}
// ---- requests ----

// Whether a request shows in the Chat panel as a line with its answers (the owner's ruling: a person's
// request belongs in the chat, an object's or a script's does not). `classic` the panel's own rule (offers,
// forms logged to a conversation, permission questions, ...), which holds alone while the cards do not run;
// while they run (`cardsRun`) what they take (`card`: it routes as a card, a group notice too) is theirs,
// and the details of a debit permission are the classic modal answering the person's own click.
inline bool requestInChat(bool classic, bool cardsRun, bool card, const std::string& name)
{
    if (!classic)
        return false;
    if (!cardsRun)
        return true;
    return !card && name != "GroupNotice" && name != "DebitPermissionDetails";
}
// ---- the log's scrolling (#1709, as the classic conversation log) ----
// A selection held above or below the log scrolls it (LLScrollContainer::autoScroll): 100 dp/s at
// first, +120 dp/s for each second held, at most 1000 dp/s; whole lines, the rest carried.
constexpr float kAutoScrollMinDp   = 100.f;
constexpr float kAutoScrollAccelDp = 120.f;
constexpr float kAutoScrollMaxDp   = 1000.f;
struct AutoScroll
{
    float rate = kAutoScrollMinDp, carry = 0.f;
};
// pointerDp from the log's top, the log heightDp high, dt the frame time: lines to scroll back
// (+ older, above the log; - newer, below it; 0 inside, which resets the rate)
inline int autoScrollLines(AutoScroll& a, float pointerDp, float heightDp, float dt, float lineDp)
{
    const int dir = pointerDp < 0.f ? 1 : pointerDp > heightDp ? -1 : 0;
    if (dir == 0 || !(lineDp > 0.f))
    {
        a = AutoScroll{};
        return 0;
    }
    dt      = std::clamp(dt, 0.f, 0.1f); // a hitch is not a jump
    a.carry += a.rate * dt;
    a.rate  = std::min(a.rate + kAutoScrollAccelDp * dt, kAutoScrollMaxDp);
    const int lines = int(a.carry / lineDp);
    a.carry -= float(lines) * lineDp;
    return dir * lines;
}
// Scrolled back, new lines leave the view where it is; at the bottom it follows them.
inline size_t backAfterNew(size_t back, uint64_t added) { return back ? back + size_t(added) : 0; }
// The wheel moves the log a distance, not a message: classic's three lines a notch, so a message with a
// picture (about 180 dp) scrolls through in steps as a line does. The place is `back` whole messages hidden
// below, then `px` dp of the next one up (the newest shown) hidden under the log's bottom edge.
constexpr float kWheelDp = 54.f;
struct LogPlace { size_t back = 0; float px = 0.f; float deficit = 0.f; };
// Moves the place `dp` (positive: older). `fromBottom` is the shown messages' heights, the newest first.
// Going newer past the newest shown one needs the height of the one under it, not laid out yet: the
// place then stops one message newer with `deficit` (< 0) left, settled by settlePlace once it is.
inline LogPlace movePlace(LogPlace p, float dp, const std::vector<float>& fromBottom, size_t limit)
{
    p.deficit = 0.f;
    p.px += dp;
    for (size_t i = 0; p.px > 0.f && i < fromBottom.size() && fromBottom[i] > 0.f && p.px >= fromBottom[i]; ++i)
    {
        if (p.back >= limit) break;
        p.px -= fromBottom[i];
        ++p.back;
    }
    if (p.back >= limit) p.px = std::min(p.px, 0.f); // the oldest: no further
    if (p.px < 0.f)
    {
        if (p.back == 0) p.px = 0.f; // the newest: no further
        else { --p.back; p.deficit = p.px; p.px = 0.f; }
    }
    return p;
}
// The newest shown message's height is laid out: the rest of a move newer goes into it.
inline LogPlace settlePlace(LogPlace p, float newestHeight, size_t limit)
{
    if (p.deficit >= 0.f) return p;
    const float rest = p.deficit;
    p.deficit = 0.f;
    return movePlace(LogPlace{ p.back, std::max(0.f, newestHeight), 0.f }, rest, {}, limit);
}
// The gesture triggers the line could become (the classic field completes them, ChatAutocompleteGestures):
// only for one word starting with '/', none when the word is itself a trigger (it plays as typed), else the
// triggers it begins, case-insensitive, shortest first, at most `most`, each once.
inline std::vector<std::string> gestureMatches(const std::string& line, const std::vector<std::string>& triggers, size_t most)
{
    std::vector<std::string> out;
    if (line.size() < 2 || line[0] != '/' || line.find(' ') != std::string::npos)
        return out;
    auto fold = [](std::string s)
    {
        for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        return s;
    };
    const std::string typed = fold(line);
    for (const std::string& t : triggers)
        if (fold(t) == typed)
            return {};
    for (const std::string& t : triggers)
    {
        const std::string f = fold(t);
        if (t.size() > line.size() && f.compare(0, typed.size(), typed) == 0
            && std::none_of(out.begin(), out.end(), [&](const std::string& o) { return fold(o) == f; }))
            out.push_back(t);
    }
    std::stable_sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) { return a.size() < b.size(); });
    if (out.size() > most) out.resize(most);
    return out;
}
inline float wheelDp(float wheelDeltaY) { return -wheelDeltaY * kWheelDp; } // up (negative delta) is older
// The wheel: a message a notch (the classic log moves about a line), up older, down newer.
inline int wheelBack(float wheelDeltaY)
{
    if (wheelDeltaY == 0.f) return 0;
    const int notches = std::max(1, int(std::lround(std::fabs(wheelDeltaY))));
    return wheelDeltaY > 0.f ? -notches : notches;
}

// ---- Esc in the chat (decision 26, rule 2.7): one level at a time ----
// The field the keyboard is in.
enum class EscField
{
    None,
    Find,     // the find bar's
    Contacts, // the contacts' filter
    Emoji,    // the emoji picker's search
    Line      // the chat line
};
enum class ChatEsc
{
    ClosePicker,   // the emoji picker closes
    ClearSuggest,  // the suggestions (":hea", a name) go
    ClearField,    // a search's text empties (the framework's ClearField, .wsearch)
    CloseFind,     // the empty find bar closes
    LeaveContacts, // the empty contacts filter goes back to the conversation
    Line,          // the chat line's own Esc (sschatfeed::lineKey)
    LetGo          // nothing of the chat's: the window lets go
};
inline ChatEsc chatEsc(bool pickerOpen, bool suggestOpen, EscField field, bool hasText)
{
    if (pickerOpen)
        return ChatEsc::ClosePicker;
    if (suggestOpen)
        return ChatEsc::ClearSuggest;
    switch (field)
    {
        case EscField::Find: return hasText ? ChatEsc::ClearField : ChatEsc::CloseFind;
        case EscField::Contacts: return hasText ? ChatEsc::ClearField : ChatEsc::LeaveContacts;
        case EscField::Emoji: return hasText ? ChatEsc::ClearField : ChatEsc::ClosePicker;
        case EscField::Line: return ChatEsc::Line;
        case EscField::None: break;
    }
    return ChatEsc::LetGo;
}

} // namespace sschat
