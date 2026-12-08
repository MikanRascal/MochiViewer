// The Settings search results page (owner report 2026-11-28: the old search was "broken and useless").
//
// Typing in the Settings search replaces the page content with one results page: every matching
// setting as the same live control it has on its own page (ssprefs::row + ownedActions, the home
// page's builders), grouped by page / section under a header that opens that page. Std only: the
// window (ssnewuiprefs.cpp), the CPU fixture (scripts/check/test_newui_prefs_search.cpp) and the
// render fixtures use it.
//
// Matching: every query word (case-insensitive) somewhere in the label, the tooltip, the page and
// section names, the control's name / setting key or, for a combo box or radio group, its choices
// ("Teleport to clicked point" is how "teleport" finds Double click on land). Values are never
// searched (private text, credentials, paths), nor a list's entries (names, other private values).
// Ranking tiers, lower first:
//   0 the label is the query; 1 the label starts with it (or the setting key is it);
//   2 a label word starts with it; 3 all words in the label; 4 ... in the label and the page /
//   section names; 5 ... and the control name / setting key; 6 ... and the tooltip / the choices.
//   Outside tiers 0-2 a word shorter than three letters must start a word ("ui" is not found in
//   "build"), except inside the label at tier 5 ("ao" in "GTAO").
// From tier 3 on a query word also matches its plain synonyms (searchSynonyms: "walk" is "move",
// "tp" is "teleport", "colour" is "color"), a little behind the typed word in the same tier.
// Within a tier, settings before notes / statistics, then earlier hits, then shorter labels.
// The index is folded once (SearchIndex::build); a query is one pass over it, no allocation per row
// beyond the hit list. Placements that are inline actions of another row (actionOwner) are found as
// their owner row (they are drawn inside it), so a placement index appears at most once on the page.
#pragma once
#include "ssnewuiprefslayout.h"
#include <algorithm>
#include <cctype>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace ssprefs
{
inline constexpr size_t kSearchPage = 60;      // rows shown before "Show more"
inline constexpr double kSearchDebounce = 0.12; // seconds of no typing before a query applies

// "Language:", "Choose color…" -> "language", "choose color" (folded, trailing punctuation off).
inline std::string searchLabel(std::string_view label)
{
    std::string out = fold(label);
    while (!out.empty() && (out.back() == ':' || out.back() == '.' || out.back() == ' '))
        out.pop_back();
    const std::string ellipsis = "\xe2\x80\xa6";
    if (out.size() >= ellipsis.size() && out.compare(out.size() - ellipsis.size(), ellipsis.size(), ellipsis) == 0)
        out.erase(out.size() - ellipsis.size());
    return out;
}

inline std::vector<std::string> searchWords(const std::string& query)
{
    std::vector<std::string> out;
    const std::string q = fold(query);
    size_t i = 0;
    while (i < q.size())
    {
        while (i < q.size() && (q[i] == ' ' || q[i] == '\t'))
            ++i;
        size_t j = i;
        while (j < q.size() && q[j] != ' ' && q[j] != '\t')
            ++j;
        if (j > i)
            out.push_back(q.substr(i, j - i));
        i = j;
    }
    return out;
}

// The words people use for what a label calls something else (owner 2026-11-28: "walk" for the
// click-on-land choices, which say "Move to clicked point"). The typed word comes first.
inline std::vector<std::string> searchSynonyms(const std::string& word)
{
    static const std::pair<const char*, const char*> table[] = {
        { "walk", "move" }, { "walking", "move" }, { "run", "move" }, { "tp", "teleport" }, { "colour", "color" }, { "color", "colour" },
        { "volume", "sound" }, { "mute", "silence" }, { "fps", "frame" }, { "framerate", "frame" }, { "lod", "detail" }, { "ui", "interface" },
        { "im", "instant" }, { "dnd", "disturb" }, { "afk", "away" }, { "cam", "camera" }, { "zoom", "camera" }, { "chat", "conversation" } };
    std::vector<std::string> out{ word };
    for (const auto& [from, to] : table)
        if (word == from) out.push_back(to);
    return out;
}

// Whether the row takes part in a search at all: listed rows only (not chrome, not hidden value
// holders). Inline actions take part through their owner (SearchIndex maps them).
// Static text placements (captions, notes) are not settings: they are never listed.
inline bool searchable(const Placement& p) { return !p.hidden && !isChrome(p) && std::string_view(p.kind) != "text"; }

// The scope filter (All / Global / Account / Commands), as the home page applies it.
inline bool scopeAccepts(Scope scope, const Placement& p)
{
    if (scope == Scope::Global && std::string_view(p.scope) != "global") return false;
    if (scope == Scope::Account && std::string_view(p.scope) != "account") return false;
    if (scope == Scope::Action && *p.binding) return false;
    return true;
}

struct SearchHit
{
    size_t row = 0;   // the placement drawn (an inline action's owner)
    size_t score = 0; // lower is better
};

class SearchIndex
{
public:
    void build(const Placement* placements, size_t count)
    {
        mEntries.clear();
        mEntries.reserve(count);
        for (size_t i = 0; i < count; ++i)
        {
            const Placement& p = placements[i];
            if (!searchable(p))
                continue;
            Entry e;
            e.source = i;
            e.row = actionOwner(placements, count, i);
            e.label = searchLabel(p.label);
            // The page (tab) and section names; not the sidebar area: "voice" or "graphics" would
            // otherwise list every row of Audio & Voice / Graphics & Display (the old search did).
            e.page = fold(std::string(p.tab) + " \x1f " + p.group);
            e.ident = fold(std::string(p.binding) + " \x1f " + p.name);
            e.binding = fold(p.binding);
            e.tip = fold(p.tooltip);
            // The words Settings shows for a two-state choice and for relabelled choices (#703 controls pass).
            if (const auto* two = switchChoice(p)) e.tip += " \x1f " + fold(std::string(two->off) + " " + two->on);
            if (const auto* view = choiceView(p))
                for (const auto& pair : splitList(view->relabel))
                    if (const size_t tab = pair.find('\t'); tab != std::string::npos) e.tip += " \x1f " + fold(pair.substr(tab + 1));
            const std::string_view kind(p.kind);
            e.note = kind == "text" || kind == "stat_bar" || kind == "stat_view";
            e.choices = kind == "combo_box" || kind == "radio_group";
            mEntries.push_back(std::move(e));
        }
        mBuilt = true;
    }
    bool built() const { return mBuilt; }
    size_t size() const { return mEntries.size(); }

    // Ranked hits for `query` (empty for an empty query), best first, each drawn row once.
    // `states` (the live rows, by placement index) give the combo boxes' and radio groups' choices.
    std::vector<SearchHit> find(const std::string& query, const std::vector<State>* states = nullptr) const
    {
        std::vector<SearchHit> out;
        const std::vector<std::string> ws = searchWords(query);
        if (ws.empty())
            return out;
        std::string q;
        std::vector<std::vector<std::string>> alts; // each query word, then its synonyms
        for (const auto& w : ws)
        {
            q += (q.empty() ? "" : " ") + w;
            alts.push_back(searchSynonyms(w));
        }
        std::map<size_t, size_t> best; // drawn row -> score
        std::string labelPage, labelIdent, all;
        for (const Entry& e : mEntries)
        {
            size_t tier = 7, cost = 0;
            if (e.label == q)
                tier = 0;
            else if (e.label.compare(0, q.size(), q) == 0 || e.binding == q)
                tier = 1;
            else if (const size_t at = e.label.find(" " + q); at != std::string::npos)
            {
                tier = 2;
                cost = at;
            }
            else if (allIn(e.label, alts, cost, true))
                tier = 3;
            else
            {
                // Beyond the label a short word ("ao", "ui") must start a word: inside identifiers
                // and sentences two letters match nearly everything.
                labelPage = e.label + " \x1f " + e.page;
                if (allIn(labelPage, alts, cost, true))
                    tier = 4;
                else
                {
                    labelIdent = labelPage + " \x1f " + e.ident;
                    if (allIn(labelIdent, alts, cost, true) || allIn(e.label, alts, cost))
                        tier = 5;
                    else
                    {
                        const bool choices = e.choices && states && e.source < states->size() && !(*states)[e.source].choices.empty();
                        if (!e.tip.empty() || choices)
                        {
                            all = labelIdent + " \x1f " + e.tip;
                            if (choices)
                                for (const Choice& c : (*states)[e.source].choices)
                                {
                                    all += " \x1f ";
                                    for (const char ch : c.label)
                                        all += char(std::tolower(static_cast<unsigned char>(ch)));
                                }
                            if (allIn(all, alts, cost, true))
                                tier = 6;
                        }
                    }
                }
            }
            if (tier == 7)
                continue;
            // Settings first; notes and statistics (Performance's read-only rows) after all of them.
            const size_t score = (e.note ? 7 : 0) * 1000000 + tier * 1000000 + std::min<size_t>(cost, 999) * 64 +
                                 std::min<size_t>(e.label.size(), 63);
            auto found = best.find(e.row);
            if (found == best.end())
                best.emplace(e.row, score);
            else if (score < found->second)
                found->second = score;
        }
        out.reserve(best.size());
        for (const auto& [row, score] : best)
            out.push_back({ row, score });
        std::stable_sort(out.begin(), out.end(), [](const SearchHit& a, const SearchHit& b) { return a.score < b.score; });
        return out;
    }

private:
    struct Entry
    {
        size_t source = 0, row = 0;
        std::string label, page, ident, binding, tip;
        bool note = false, choices = false; // choices: a combo box / radio group (its choices are searched)
    };
    static bool wordStart(const std::string& text, size_t at)
    {
        if (at == 0) return true;
        const unsigned char before = static_cast<unsigned char>(text[at - 1]);
        return !std::isalnum(before);
    }
    static size_t findWord(const std::string& text, const std::string& w, bool shortAtWordStart)
    {
        size_t at = text.find(w);
        if (shortAtWordStart && w.size() < 3)
            while (at != std::string::npos && !wordStart(text, at))
                at = text.find(w, at + 1);
        return at;
    }
    // Every query word (or one of its synonyms, which costs a little more) somewhere in `text`.
    static bool allIn(const std::string& text, const std::vector<std::vector<std::string>>& alts, size_t& cost, bool shortAtWordStart = false)
    {
        constexpr size_t kSynonymCost = 256;
        cost = 0;
        for (const auto& words : alts)
        {
            size_t at = std::string::npos;
            for (size_t k = 0; k < words.size() && at == std::string::npos; ++k)
                if ((at = findWord(text, words[k], shortAtWordStart)) != std::string::npos && k > 0)
                    at += kSynonymCost;
            if (at == std::string::npos)
                return false;
            cost += at;
        }
        return true;
    }
    std::vector<Entry> mEntries;
    bool mBuilt = false;
};

// The rows a results page lists, in order: the query's hits (or, for Changed alone, every listed
// changed row in catalog order), narrowed by scope and, with Changed on, to changed settings.
inline std::vector<SearchHit> resultRows(const Placement* placements, const std::vector<State>& states, const SearchIndex& index,
                                         const std::string& query, Scope scope, bool changedOnly)
{
    std::vector<SearchHit> hits;
    if (!searchWords(query).empty())
        hits = index.find(query, &states);
    else if (changedOnly)
    {
        for (size_t i = 0; i < states.size(); ++i)
            if (searchable(placements[i]) && actionOwner(placements, states.size(), i) == i)
                hits.push_back({ i, i });
    }
    std::vector<SearchHit> out;
    out.reserve(hits.size());
    for (const auto& hit : hits)
    {
        if (hit.row >= states.size())
            continue;
        const Placement& p = placements[hit.row];
        if (!scopeAccepts(scope, p))
            continue;
        if (changedOnly && (!states[hit.row].resettable || !states[hit.row].modified))
            continue;
        out.push_back(hit);
    }
    return out;
}

struct SearchGroup
{
    size_t first = 0;         // its first (best) row: the header opens the page there
    std::vector<size_t> rows; // best first
};

// The shown rows (the first `shown` results) grouped by page / section; a group sits where its best
// row ranks.
inline std::vector<SearchGroup> groupResults(const Placement* placements, const std::vector<SearchHit>& hits, size_t shown)
{
    std::vector<SearchGroup> groups;
    std::map<std::string, size_t> at;
    for (size_t n = 0; n < hits.size() && n < shown; ++n)
    {
        const Placement& p = placements[hits[n].row];
        const std::string key = std::string(p.area) + "\x1f" + p.tab + "\x1f" + p.group;
        auto found = at.find(key);
        if (found == at.end())
        {
            found = at.emplace(key, groups.size()).first;
            groups.push_back({ hits[n].row, {} });
        }
        groups[found->second].rows.push_back(hits[n].row);
    }
    return groups;
}

// "Graphics & Display › Rendering" (the page) and its section, when it names more than the page.
inline std::string pageCrumb(const Placement& p)
{
    std::string out = std::string(p.area);
    if (*p.tab)
        out += " \xe2\x80\xba " + std::string(p.tab);
    return out;
}
inline std::string sectionName(const Placement& p)
{
    return std::string_view(p.group) == p.tab ? std::string() : std::string(p.group);
}

// The results page's body. `highlighted` marks one row (the last edited / the Ctrl+K target).
// `extra` is appended after the groups (the Performance signal matches).
inline std::string searchBody(const Placement* placements, const std::vector<State>& states, const std::vector<SearchHit>& hits,
                              size_t shown, int columns, const std::string& query, const std::string& returnTo,
                              int highlighted = -1, const std::string& extra = "")
{
    if (hits.empty())
    {
        const std::string what = !searchWords(query).empty() ? "No settings match \xe2\x80\x9c" + escape(query) + "\xe2\x80\x9d"
                                                             : std::string("No changed settings");
        std::string hint = !searchWords(query).empty()
                               ? "Search looks in setting names and choices, descriptions, page and section names and setting keys. Try fewer or shorter words."
                               : "Every setting in this scope has its default value.";
        if (!returnTo.empty())
            hint += " Esc returns to " + escape(returnTo) + ".";
        return "<div class=\"pref-empty search-empty\"><div class=\"title\">" + what + "</div><div class=\"caption\">" + hint + "</div></div>" + extra;
    }
    const auto groups = groupResults(placements, hits, shown);
    std::vector<std::string> cards;
    std::vector<size_t> heights;
    for (const auto& group : groups)
    {
        const Placement& head = placements[group.first];
        const std::string section = sectionName(head);
        std::string card = "<div class=\"pref-card search-card\"><div class=\"search-head\" id=\"group-" + std::to_string(group.first) + "\">";
        card += "<button class=\"btn search-page\" title=\"Open " + escape(pageCrumb(head)) + "\" data-event-click=\"result(" + std::to_string(group.first) + ")\"><span>" +
                escape(pageCrumb(head)) + "</span></button>";
        if (!section.empty())
            card += "<span class=\"search-section\">" + escape(section) + "</span>";
        card += "<span class=\"caption search-count\">" + std::to_string(group.rows.size()) + (group.rows.size() == 1 ? " setting" : " settings") + "</span></div>";
        std::string body;
        for (size_t row : group.rows)
            body += ssprefs::row(row, placements[row], states[row], int(row) == highlighted,
                                 ownedActions(row, placements, states, !states[row].enabled));
        card += "<div class=\"pref-card-body\">" + body + "</div></div>";
        heights.push_back(cardHeight(body));
        cards.push_back(std::move(card));
    }
    std::string out = packLanes(cards, heights, columns);
    if (hits.size() > shown)
        out += "<div class=\"search-more\">" +
               button("Show " + std::to_string(std::min(kSearchPage, hits.size() - shown)) + " more of " + std::to_string(hits.size() - shown), "searchMore()") +
               "</div>";
    return out + extra;
}

// The heading's caption: "14 settings match “shadow”", "3 changed settings · Account".
inline std::string searchSummary(size_t count, size_t shown, const std::string& query, bool changedOnly)
{
    std::string out = std::to_string(count) + (count == 1 ? " setting" : " settings");
    if (!searchWords(query).empty())
        out += (count == 1 ? " matches" : " match") + std::string(" \xe2\x80\x9c") + query + "\xe2\x80\x9d";
    if (changedOnly)
        out += !searchWords(query).empty() ? " · changed only" : " changed from default";
    if (count > shown)
        out += " · showing " + std::to_string(shown);
    out += " · Esc returns";
    return out;
}

// The command surface's breadcrumb of a native setting: "Settings › Graphics & Display › Lights &
// shadows" -- the area, then the section the setting sits in (its tab's name when the section is the
// whole tab). Short enough that the palette row keeps the label whole.
inline std::string settingsPath(const Placement& p)
{
    const std::string sep = " \xe2\x80\xba ";
    std::string out = "Settings" + sep + p.area;
    if (*p.group) out += sep + p.group;
    else if (*p.tab) out += sep + p.tab;
    return out;
}
// A stable name for a placement across sessions and catalog regenerations (the command surface's
// "open at this setting"): its owner floater, file, control name, occurrence and area (one control
// can be placed in two areas: the FPS limits in Graphics and in Performance).
inline std::string placementKey(const Placement& p)
{
    return std::string(p.owner) + "/" + p.file + "#" + p.name + "@" + std::to_string(p.occurrence) + "|" + p.area;
}
inline int findPlacement(const Placement* placements, size_t count, const std::string& key)
{
    for (size_t i = 0; i < count; ++i)
        if (placementKey(placements[i]) == key)
            return int(i);
    return -1;
}
} // namespace ssprefs
