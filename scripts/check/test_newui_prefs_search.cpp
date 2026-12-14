// Serial CPU fixture: the Settings search results page (ssnewuiprefssearch.h) over the production
// catalog -- matching, ranking, grouping, scope / Changed, the shared row builders, stable keys and
// the per-query cost. No viewer objects.
#include "ssnewuiprefssearch.h"
#include <cassert>
#include <chrono>
#include <iostream>
#include <set>
using namespace ssprefs;

namespace
{
size_t count(const std::string& text, const std::string& needle)
{
    size_t n = 0;
    for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1)) ++n;
    return n;
}
int rowOf(const char* binding)
{
    for (size_t i = 0; i < std::size(kPlacements); ++i)
        if (std::string_view(kPlacements[i].binding) == binding && !kPlacements[i].hidden) return int(i);
    return -1;
}
bool listed(const std::vector<SearchHit>& hits, int row)
{
    for (const auto& h : hits) if (int(h.row) == row) return true;
    return false;
}
size_t tierOf(const SearchHit& h) { return h.score / 1000000; }
} // namespace

int main()
{
    const size_t n = std::size(kPlacements);
    std::vector<State> states(n);
    for (size_t i = 0; i < n; ++i)
    {
        states[i].available = states[i].enabled = true;
        states[i].resettable = *kPlacements[i].binding && !isChrome(kPlacements[i]);
    }
    SearchIndex index;
    index.build(kPlacements, n);
    assert(index.built() && index.size() > 1000);

    // Empty / blank queries list nothing (the page stays).
    assert(index.find("").empty() && index.find("   ").empty());

    // Case-insensitive, every drawn row once, never hidden or chrome, inline actions as their owner.
    const auto shadow = index.find("shadow");
    assert(!shadow.empty());
    assert(shadow.size() == index.find("SHADOW").size() && shadow.front().row == index.find("ShAdOw").front().row);
    std::set<size_t> seen;
    for (const auto& h : shadow)
    {
        assert(seen.insert(h.row).second);
        assert(!kPlacements[h.row].hidden && !isChrome(kPlacements[h.row]));
        assert(actionOwner(kPlacements, n, h.row) == h.row);
    }
    // Ranked: tiers never go back up, an exact label first, label prefixes before other matches.
    for (size_t i = 1; i < shadow.size(); ++i) assert(shadow[i - 1].score <= shadow[i].score);
    assert(searchLabel(kPlacements[shadow.front().row].label) == "shadows");
    assert(tierOf(shadow.front()) == 1);                                    // a label prefix, the shortest first
    assert(tierOf(index.find("Shadows").front()) == 0 && index.find("shadows").front().row == shadow.front().row); // the exact label
    const int detail = rowOf("RenderShadowDetail"), resolution = rowOf("RenderVKShadowResolution");
    assert(detail >= 0 && resolution >= 0 && listed(shadow, resolution));
    // Settings before read-only notes / statistics; among settings, label prefixes before the rest.
    const auto note = [](size_t row) { const std::string_view k(kPlacements[row].kind); return k == "text" || k == "stat_bar" || k == "stat_view"; };
    bool notes = false, others = false;
    for (const auto& h : shadow)
    {
        if (note(h.row)) { notes = true; continue; }
        assert(!notes);
        const bool prefix = searchLabel(kPlacements[h.row].label).compare(0, 6, "shadow") == 0;
        if (!prefix) others = true;
        assert(!(prefix && others));
    }

    // Upscaling is found by what people call it (the owner could not find it, 2026-11-29), and lands on
    // Display's Resolution and upscaling card.
    {
        const int upscaler = rowOf("RenderVKUpscaler"), framegen = rowOf("RenderVKFrameGen");
        assert(upscaler >= 0 && framegen >= 0 && std::string_view(kPlacements[upscaler].tab) == "Display" && std::string_view(kPlacements[upscaler].group) == "Resolution and upscaling");
        std::vector<State> live = states;
        live[size_t(upscaler)].choices = {{"Off (native)", true, true, -1, "0"}, {"FSR Quality (1.5x)", true, false, -1, "2"}, {"DLSS Quality (1.5x)", true, false, -1, "8"}};
        assert(index.find("upscaling").front().row == size_t(upscaler));
        assert(listed(index.find("dlss", &live), upscaler) && listed(index.find("fsr", &live), upscaler));
        assert(int(index.find("frame generation").front().row) == framegen);
    }
    // Tooltip / description, control name, setting key, page and section names.
    const int clock = rowOf("SlipstreamSLTClock24Hour");
    assert(clock >= 0);
    auto hits = index.find("am/pm");                 // only in its tooltip
    assert(listed(hits, clock) && tierOf(hits.front()) == 6);
    hits = index.find("slt_clock_24h_check");        // its control name
    assert(listed(hits, clock));
    hits = index.find("SlipstreamSLTClock24Hour");   // its setting key: as good as a label prefix
    assert(!hits.empty() && int(hits.front().row) == clock && tierOf(hits.front()) == 1);
    hits = index.find("24-hour clock");              // words in any order, across label words
    assert(listed(hits, clock));
    hits = index.find("lights and shadows");         // the section name
    assert(listed(hits, detail) && listed(hits, resolution));
    hits = index.find("privacy favorite");           // page name + label words
    assert(listed(hits, rowOf("ShowFavoritesOnLogin")));
    assert(index.find("zzqx-no-such-setting").empty());
    // Short words: "ao" still finds GTAO (inside a label word), but a two-letter word must start a
    // word outside the label ("ui" is not every "build" / "guide" / "require").
    bool gtao = false;
    for (const auto& h : index.find("ao")) gtao = gtao || searchLabel(kPlacements[h.row].label) == "gtao quality";
    assert(gtao);
    for (const auto& h : index.find("ui"))
        assert(searchLabel(kPlacements[h.row].label) != "build/edit" || tierOf(h) >= 5);

    // The words people use (owner 2026-11-28: "teleport", "walk", "double click" did not find what a
    // click on land does). A combo's or radio group's choices are words of its row, a tier below
    // the label / page / name (with the tooltip): "Teleport to clicked point" is how "teleport" finds
    // Double click on land. A list's entries are not (names, other private values). A few plain
    // synonyms expand a query word: walk -> move, tp -> teleport, colour <-> color.
    {
        const auto named = [](std::string_view name) {
            for (size_t i = 0; i < std::size(kPlacements); ++i)
                if (kPlacements[i].name == name && !kPlacements[i].hidden) return int(i);
            return -1; };
        const int one = named("single_click_action_combo"), two = named("double_click_action_combo");
        assert(one >= 0 && two >= 0);
        auto live = states;
        live[size_t(one)].choices = { { "No action" }, { "Move to clicked point" } };
        live[size_t(two)].choices = { { "No action" }, { "Move to clicked point" }, { "Teleport to clicked point" } };
        const auto rows = [&](const char* q) { return resultRows(kPlacements, live, index, q, Scope::All, false); };
        const auto tierAt = [](const std::vector<SearchHit>& hs, int row) { for (const auto& h : hs) if (int(h.row) == row) return tierOf(h); return size_t(99); };
        auto found = rows("teleport");
        assert(listed(found, two) && !listed(found, one) && tierAt(found, two) == 6);
        assert(!listed(index.find("teleport"), two));          // the choices come from the live rows
        found = rows("double click");
        assert(listed(found, two) && tierAt(found, two) <= 1 && !listed(found, one));
        found = rows("click");
        assert(listed(found, one) && listed(found, two));
        found = rows("walk");                                    // walk -> move ("Move to clicked point")
        assert(listed(found, one) && listed(found, two));
        found = rows("tp");                                      // tp -> teleport
        assert(listed(found, two) && !listed(found, one));
        found = rows("teleport double");
        assert(listed(found, two));
        // Ranking otherwise his: a label hit still comes before a choice hit.
        found = rows("teleport");
        for (size_t i = 1; i < found.size(); ++i) assert(found[i - 1].score <= found[i].score);
        // colour <-> color: the Colors page's rows are found by either spelling.
        bool color = false;
        for (const auto& h : rows("colour"))
            color = color || (searchLabel(kPlacements[h.row].label).find("color") != std::string::npos &&
                              searchLabel(kPlacements[h.row].label).find("colour") == std::string::npos);
        assert(color);
        bool colour = false;
        for (const auto& h : rows("color")) colour = colour || fold(kPlacements[h.row].tooltip).find("colour") != std::string::npos;
        assert(colour);
        // The typed word ranks before its synonym in the same tier.
        size_t typed = 0, synonym = 0;
        for (const auto& h : rows("move"))
        {
            if (int(h.row) == one) synonym = h.score;
        }
        for (const auto& h : rows("walk"))
            if (int(h.row) == one) typed = h.score;
        assert(synonym && typed && synonym < typed);
        // A list's entries are never searched.
        int list = -1;
        for (size_t i = 0; i < n && list < 0; ++i)
            if (std::string_view(kPlacements[i].kind) == "scroll_list" && searchable(kPlacements[i])) list = int(i);
        assert(list >= 0);
        live[size_t(list)].choices = { { "zzqx private entry" } };
        assert(rows("zzqx").empty());
    }

    // Scope and Changed narrow the same hits; Changed alone lists every changed listed row.
    for (const auto& h : resultRows(kPlacements, states, index, "cache", Scope::Account, false))
        assert(std::string_view(kPlacements[h.row].scope) == "account");
    for (const auto& h : resultRows(kPlacements, states, index, "cache", Scope::Action, false))
        assert(!*kPlacements[h.row].binding);
    assert(resultRows(kPlacements, states, index, "", Scope::All, true).empty());
    states[size_t(clock)].modified = states[size_t(detail)].modified = true;
    auto changed = resultRows(kPlacements, states, index, "", Scope::All, true);
    assert(changed.size() == 2);
    changed = resultRows(kPlacements, states, index, "clock", Scope::All, true);
    assert(changed.size() == 1 && int(changed.front().row) == clock);

    // The page: grouped by page / section, a header that opens it, the page's own row builder,
    // every placement index once (callbacks and value-/number- ids are keyed by it).
    const auto results = resultRows(kPlacements, states, index, "shadow", Scope::All, false);
    const size_t shown = std::min(kSearchPage, results.size());
    const std::string page = searchBody(kPlacements, states, results, shown, 2, "shadow", "Interface \xe2\x80\xba Language & interface");
    const auto groups = groupResults(kPlacements, results, shown);
    assert(!groups.empty() && count(page, "class=\"pref-card search-card\"") == groups.size());
    for (const auto& g : groups)
    {
        assert(page.find("data-event-click=\"result(" + std::to_string(g.first) + ")\"") != std::string::npos);
        for (size_t row : g.rows)
        {
            const auto& p = kPlacements[row];
            assert(std::string_view(p.area) == kPlacements[g.first].area && std::string_view(p.tab) == kPlacements[g.first].tab &&
                   std::string_view(p.group) == kPlacements[g.first].group);
            assert(count(page, "id=\"pref-" + std::to_string(row) + "\"") == 1);
        }
    }
    // The same control as on its page: the row markup is ssprefs::row's.
    assert(page.find(row(size_t(resolution), kPlacements[resolution], states[size_t(resolution)], false,
                         ownedActions(size_t(resolution), kPlacements, states, false))) != std::string::npos);
    // A long list pages ("Show more"), an empty one says so and where Esc goes.
    const auto many = resultRows(kPlacements, states, index, "e", Scope::All, false);
    assert(many.size() > kSearchPage);
    const std::string first = searchBody(kPlacements, states, many, kSearchPage, 3, "e", "");
    assert(first.find("searchMore()") != std::string::npos);
    const std::string none = searchBody(kPlacements, states, {}, kSearchPage, 2, "zzqx <b>", "Graphics & Display \xe2\x80\xba Rendering");
    assert(none.find("No settings match") != std::string::npos && none.find("&lt;b&gt;") != std::string::npos &&
           none.find("Esc returns to Graphics &amp; Display") != std::string::npos);
    assert(searchSummary(1, 1, "x", false).find("1 setting matches") == 0);

    // Stable keys for the command surface: unique, and they find their placement again.
    std::set<std::string> keys;
    for (size_t i = 0; i < n; ++i)
    {
        assert(keys.insert(placementKey(kPlacements[i])).second);
    }
    assert(findPlacement(kPlacements, n, placementKey(kPlacements[size_t(clock)])) == clock);
    assert(findPlacement(kPlacements, n, "no/such#key@0") == -1);

    // The command surface's breadcrumb: the native page and section names.
    const std::string sep = " \xe2\x80\xba ";
    assert(settingsPath(kPlacements[size_t(resolution)]) == "Settings" + sep + "Graphics" + sep + "Lights and shadows");
    assert(settingsPath(kPlacements[size_t(clock)]) == "Settings" + sep + "Interface" + sep + "Top bar and inventory"); // the section names it

    // Fast across the whole catalog: a query is one pass over the folded index.
    const char* queries[] = { "s", "sh", "sha", "shad", "shado", "shadow", "shadow quality", "a", "voice", "cache size", "draw distance", "chat" };
    const auto start = std::chrono::steady_clock::now();
    size_t total = 0;
    for (int round = 0; round < 10; ++round)
        for (const char* q : queries) total += index.find(q).size();
    const double perQuery = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / (10.0 * std::size(queries));
    assert(perQuery < 25.0); // -O0 fixture; the viewer's optimised build is far below this
    std::cout << "Settings search CPU: " << index.size() << " indexed rows, " << shadow.size() << " \"shadow\" hits in " << groups.size()
              << " groups, " << perQuery << " ms/query (-O0), " << total << " hits PASS\n";
}
