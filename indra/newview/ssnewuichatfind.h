// #703 Find in a conversation: the rules of the Chat panel's find bar (ssnewuichat.cpp). A query is found in
// every message the panel holds, case-insensitively, in the sender's name and the text; the matches are
// counted from the newest ("1 of 12" is the one nearest the bottom), Enter steps to the next older and
// Shift+Enter to the next newer, wrapping. Older messages on disk come in a page at a time, never more than
// kOlderMax for a conversation. Standard headers only (tested by scripts/check/test_newui_chatfind.cpp).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ssfind
{
// ---- text ----
// UTF-8 to code points; a broken sequence is U+FFFD.
inline std::u32string fromUtf8(std::string_view s)
{
    std::u32string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();)
    {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const int extra = c < 0x80 ? 0 : (c >> 5) == 0x6 ? 1 : (c >> 4) == 0xE ? 2 : (c >> 3) == 0x1E ? 3 : -1;
        if (extra < 0 || i + size_t(extra) >= s.size())
        {
            out.push_back(U'\xFFFD'); // (a stray byte, or a sequence cut short: one replacement, its rest skipped)
            ++i;
            while (extra > 0 && i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) ++i;
            continue;
        }
        char32_t cp = extra == 0 ? c : extra == 1 ? (c & 0x1F) : extra == 2 ? (c & 0x0F) : (c & 0x07);
        bool ok = true;
        for (int k = 1; k <= extra; ++k)
        {
            const unsigned char d = static_cast<unsigned char>(s[i + size_t(k)]);
            if ((d & 0xC0) != 0x80) { ok = false; break; }
            cp = (cp << 6) | (d & 0x3F);
        }
        if (!ok) { out.push_back(U'\xFFFD'); ++i; continue; }
        out.push_back(cp);
        i += size_t(extra) + 1;
    }
    return out;
}

// One code point's lower case for the scripts chat is mostly written in (Latin, Latin-1, Latin Extended-A,
// Greek, Cyrillic); others as they are.
inline char32_t foldChar(char32_t c)
{
    if (c >= U'A' && c <= U'Z') return c + 32;
    if (c < 0xC0) return c;
    if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;           // À-Þ (not ×)
    if (c == 0x178) return 0xFF;                                         // Ÿ
    if (c >= 0x100 && c <= 0x17F && c != 0x130 && c != 0x131 && c != 0x138 && c != 0x149 && c != 0x17F)
    {
        // Latin Extended-A: pairs, capital even before Ĳ..., capital odd from Ĺ to Ň and from Ź
        const bool oddCaps = (c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E);
        if (oddCaps) return (c & 1) ? c + 1 : c;
        return (c & 1) ? c : c + 1;
    }
    if (c >= 0x391 && c <= 0x3AB && c != 0x3A2) return c + 32;        // Α-Ϋ
    if (c >= 0x410 && c <= 0x42F) return c + 32;                      // А-Я
    if (c >= 0x400 && c <= 0x40F) return c + 80;                      // Ѐ-Џ
    return c;
}

inline std::u32string fold(std::u32string s)
{
    for (char32_t& c : s) c = foldChar(c);
    return s;
}

// The folded query to look for: empty while it is only spaces (nothing to find yet); its own spaces kept.
inline std::u32string query(const std::u32string& typed)
{
    size_t a = 0, b = typed.size();
    while (a < b && typed[a] == U' ') ++a;
    while (b > a && typed[b - 1] == U' ') --b;
    return a == b ? std::u32string() : fold(typed.substr(a, b - a));
}

// Where `needle` starts in `hay` (both folded), left to right, not overlapping.
inline void occurrences(std::u32string_view hay, std::u32string_view needle, std::vector<int>& out)
{
    out.clear();
    if (needle.empty() || hay.size() < needle.size()) return;
    for (size_t at = hay.find(needle); at != std::u32string_view::npos; at = hay.find(needle, at + needle.size()))
        out.push_back(int(at));
}

// A message's matches: in its sender's name, then in its text (folded).
inline int lineHits(std::u32string_view name, std::u32string_view text, std::u32string_view needle)
{
    std::vector<int> at;
    occurrences(name, needle, at);
    int n = int(at.size());
    occurrences(text, needle, at);
    return n + int(at.size());
}

// ---- the matches ----
// A match: its message (the log's history index, and its place in the history the panel holds, 0 the oldest)
// and which match in that message it is (its name's first).
struct Hit
{
    uint64_t line = 0;
    size_t   pos  = 0;
    int      nth  = 0;
};

// The one nearest the bottom (the matches are oldest first): -1 for none.
inline int newest(const std::vector<Hit>& hits) { return hits.empty() ? -1 : int(hits.size()) - 1; }

// Enter (`older`) or Shift+Enter from `current`, wrapping; none current yet: the newest.
inline int step(int current, size_t count, bool older)
{
    if (!count) return -1;
    const int n = int(count);
    if (current < 0 || current >= n) return n - 1;
    return older ? (current + n - 1) % n : (current + 1) % n;
}

// The count beside the field: "n of N", the newest match 1; "No matches"; nothing while there is no query.
inline std::string label(int current, size_t count, bool hasQuery)
{
    if (!hasQuery) return std::string();
    if (!count) return "No matches";
    const int n = current >= 0 && size_t(current) < count ? int(count) - current : 1;
    return std::to_string(n) + " of " + std::to_string(count);
}

// The messages hidden below so the one at `pos` shows with up to `context` newer ones under it.
inline size_t backFor(size_t pos, size_t total, size_t context)
{
    if (!total || pos >= total) return 0;
    const size_t newer = total - 1 - pos;
    return newer > context ? newer - context : 0;
}

// The current match again after the matches were found anew (lines came in, the query changed): the same
// one where it still is, else the newest.
inline int keep(const std::vector<Hit>& was, int current, const std::vector<Hit>& now)
{
    if (now.empty()) return -1;
    if (current >= 0 && size_t(current) < was.size())
        for (size_t i = 0; i < now.size(); ++i)
            if (now[i].line == was[size_t(current)].line && now[i].nth == was[size_t(current)].nth)
                return int(i);
    return newest(now);
}

// After older messages came in (their history indices are below `below`): the newest match among them.
inline int newestBelow(const std::vector<Hit>& hits, uint64_t below)
{
    int found = -1;
    for (size_t i = 0; i < hits.size(); ++i)
        if (hits[i].line < below) found = int(i);
    return found;
}

// ---- older messages ----
constexpr size_t kOlderPage = 500;  // messages a "Search older messages" reads
constexpr size_t kOlderMax  = 5000; // and never more for a conversation (the panel holds them)

// How many the next page reads, `loaded` already in.
inline size_t olderPage(size_t loaded) { return loaded >= kOlderMax ? 0 : (kOlderMax - loaded < kOlderPage ? kOlderMax - loaded : kOlderPage); }

// "Search older messages" shows: the disk has older ones, none is loading, there is a query, room is left.
inline bool offerOlder(bool diskHasMore, bool loading, bool noQuery, size_t loaded)
{
    return diskHasMore && !loading && !noQuery && olderPage(loaded) > 0;
}
} // namespace ssfind
