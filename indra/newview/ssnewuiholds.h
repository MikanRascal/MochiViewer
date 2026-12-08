// Memory hold-backs in the native Settings window: the Graphics banner, the note beside each held
// setting and the Performance page's list. Pure (std only + generated phrases), shared by the
// window, the CPU check and the offscreen render fixture. Entries: llholdbackmodel.h (the
// registry, llholdbacks.h); fixed words: settings_layout.py HOLD_TEXT (kHoldPhrases).
#pragma once
#include "llholdbackmodel.h"
#include "ssnewuiprefsmodel.h"
#include "ssnewuiprefslayoutdata.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>
namespace ssholds
{
using llholdback::Entry;
using llholdback::Reason;
inline std::string phrase(const char* key)
{
    for (const auto& p : ssprefs::kHoldPhrases)
        if (std::string_view(p.key) == key)
            return p.text;
    return key;
}
inline std::string fill(std::string text, const std::string& slot, const std::string& value)
{
    const std::string token = "{" + slot + "}";
    for (size_t at = text.find(token); at != std::string::npos; at = text.find(token, at + value.size()))
        text.replace(at, token.size(), value);
    return text;
}
inline std::string reasonText(Reason r, bool brief = false)
{
    const char* tail = r == Reason::Ram ? "ram" : r == Reason::Allocation ? "alloc" : "vram";
    return phrase(((brief ? std::string("reason_short_") : std::string("reason_")) + tail).c_str());
}
// The note beside a held setting: what runs now, never the user's value (the control keeps it).
//   "Held off for now: low video memory"   "Reduced to 1/2 resolution for now (video memory)"
//   "Restoring: low video memory"
inline std::string note(const Entry& e)
{
    if (e.released())
        return phrase("restoring") + ": " + reasonText(e.reason);
    if (e.off)
        return phrase("off") + ": " + reasonText(e.reason);   // board 10b: "Held off for now: low video memory"
    return fill(phrase("reduced"), "value", e.effective) + " (" + reasonText(e.reason, true) + ")";
}
inline size_t heldCount(const std::vector<Entry>& entries)
{
    size_t n = 0;
    for (const auto& e : entries)
        n += e.released() ? 0 : 1;
    return n;
}
// "Saving video memory: 2 features are running reduced".
inline std::string headline(const std::vector<Entry>& entries)
{
    bool vram = false, ram = false;
    for (const auto& e : entries)
        (e.reason == Reason::Ram ? ram : vram) = true;
    const std::string title = phrase(vram && ram ? "title_mixed" : ram ? "title_ram" : "title_vram");
    const size_t n = heldCount(entries);
    if (n == 0)
        return title + ": " + phrase("restoring_only");
    return title + ": " + (n == 1 ? phrase("count_one") : fill(phrase("count_many"), "n", std::to_string(n)));
}
// Mark every placement of a held setting. The first entry naming a setting wins (held first).
inline void apply(const ssprefs::Placement* placements, std::vector<ssprefs::State>& states, const std::vector<Entry>& entries)
{
    for (size_t i = 0; i < states.size(); ++i)
    {
        states[i].held.clear();
        states[i].heldOff = false;
        if (!*placements[i].binding)
            continue;
        for (const auto& e : entries)
        {
            bool named = false;
            for (const auto& s : e.settings)
                named = named || s == placements[i].binding;
            if (!named)
                continue;
            states[i].held = note(e);
            states[i].heldOff = e.off && !e.released();
            break;
        }
    }
}
// The first listed Graphics placement of an entry's settings (-1: none on these tabs).
inline int target(const ssprefs::Placement* placements, size_t count, const Entry& e)
{
    for (const auto& s : e.settings)
        for (size_t i = 0; i < count; ++i)
            if (!placements[i].hidden && std::string_view(placements[i].area) == "Graphics" && s == placements[i].binding)
                return int(i);
    return -1;
}
// The Graphics area banner: headline, one line per hold-back (a button that opens its setting),
// and a reminder that the saved settings are untouched. "" when nothing is held.
inline std::string banner(const ssprefs::Placement* placements, size_t count, const std::vector<Entry>& entries)
{
    if (entries.empty())
        return "";
    std::string out = "<div id=\"holdBanner\" class=\"hold-banner\" role=\"status\"><div class=\"hold-title\">" +
                      ssprefs::escape(headline(entries)) + "</div><div class=\"hold-items\">";
    for (const auto& e : entries)
    {
        const int at = target(placements, count, e);
        const std::string words = e.feature + ": " + (e.released() ? phrase("restoring") : e.off ? phrase("off") : e.effective);
        if (at >= 0)
            out += "<button class=\"btn hold-item" + std::string(e.released() ? " restoring" : "") + "\" data-event-click=\"result(" +
                   std::to_string(at) + ")\" title=\"" + ssprefs::escape(note(e)) + "\"><span>" + ssprefs::escape(words) + "</span></button>";
        else
            out += "<span class=\"hold-item plain" + std::string(e.released() ? " restoring" : "") + "\" title=\"" + ssprefs::escape(note(e)) +
                   "\">" + ssprefs::escape(words) + "</span>";
    }
    return out + "</div><div class=\"caption hold-caption\">" + ssprefs::escape(phrase("banner_note")) + "</div></div>";
}

// ---- Performance page ------------------------------------------------------------------------
struct Row
{
    std::string name, state, reason, duration, restore;
    bool restoring = false;
};
inline std::vector<Row> rows(const std::vector<Entry>& entries, double now)
{
    std::vector<Row> out;
    for (const auto& e : entries)
    {
        Row r;
        r.name = e.feature;
        r.state = e.off ? phrase("off") : e.effective;
        r.reason = reasonText(e.reason);
        r.restore = e.restore;
        r.restoring = e.released();
        r.duration = r.restoring ? phrase("perf_restoring")
                                 : fill(phrase("perf_since"), "duration", [&] {
                                       const long s = std::lround(std::max(0.0, now - e.since));
                                       if (s < 60) return std::to_string(s) + " s";
                                       if (s < 3600) return std::to_string(s / 60) + " min";
                                       return std::to_string(s / 3600) + " h " + std::to_string((s % 3600) / 60) + " min";
                                   }());
        out.push_back(r);
    }
    return out;
}
inline std::string gigabytes(double bytes)
{
    const double gb = bytes / (1024. * 1024. * 1024.);
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, gb >= 10 ? "%.1f GB" : "%.2f GB", gb);
    return buffer;
}
// The VRAM budget against the card.
struct Budget
{
    double heap = 0;       // the main device-local heap's size (the card)
    double osBudget = 0;   // what VK_EXT_memory_budget grants this process (0: unknown)
    double userCap = 0;    // "Maximum video memory" (0 = Auto)
    unsigned peers = 0;    // other Slipstream viewers sharing the card
    bool uma = false;      // integrated GPU: the "card" is shared system memory
    bool grantTracksOthers = false;   // the platform's grant is "ours + what is free" (Linux)
};
inline Budget platformBudget()
{
    Budget b;
#if defined(__linux__)
    b.grantTracksOthers = true;   // Windows keeps each process's grant near the card size
#endif
    return b;
}
// Says why the budget is what it is: the user's cap, other Slipstream viewers, or -- where the
// grant tracks free memory and is well short of the card -- other programs using video memory.
inline std::string budgetLine(const Budget& b)
{
    if (!(b.heap > 0) || !(b.osBudget > 0))
        return "";
    const auto base = [&](const char* key, double budget) {
        return fill(fill(phrase(key), "budget", gigabytes(budget)), "heap", gigabytes(b.heap));
    };
    if (b.userCap > 0 && b.userCap < b.osBudget)
        return base("budget_user", b.userCap);
    if (b.peers > 0)
        return fill(base("budget_peers", b.osBudget), "peers", std::to_string(b.peers));
    const double others = b.heap - b.osBudget;   // the grant is "ours + what is free"
    if (b.grantTracksOthers && !b.uma && others > std::max(1024. * 1024. * 1024., b.heap * 0.1))
        return fill(base("squeeze", b.osBudget), "others", gigabytes(others));
    return base("budget_line", b.osBudget);
}
// What the Performance page shows (the alert, the budget line, the list); show = false hides all.
struct PerfView
{
    bool show = false;
    std::string title, items, budget;
    std::vector<Row> rows;
};
inline PerfView perfView(const std::vector<Entry>& entries, double now, const Budget& card)
{
    PerfView v;
    v.show = !entries.empty();
    if (!v.show)
        return v;
    v.title = headline(entries);
    for (const auto& e : entries)
        v.items += (v.items.empty() ? "" : " · ") + e.feature + ": " +
                   (e.released() ? phrase("restoring") : e.off ? phrase("off") : e.effective);
    bool vram = false;
    for (const auto& e : entries)
        vram = vram || e.reason != Reason::Ram;
    if (vram)
        v.budget = budgetLine(card);
    v.rows = rows(entries, now);
    return v;
}
// Retained Performance markup: an alert at the top and a pooled list in the Memory card.
constexpr size_t rowSlots = 12;
inline std::string alertShell()
{
    return "<div id=\"holdAlert\" class=\"hold-banner\" role=\"status\" style=\"display:none;\"><div id=\"holdAlertTitle\" class=\"hold-title\"> </div>"
           "<div id=\"holdAlertItems\" class=\"hold-alert-items\"> </div><div id=\"holdAlertBudget\" class=\"caption hold-caption\"> </div></div>";
}
inline std::string listShell()
{
    std::string out = "<div id=\"holdList\" class=\"hold-list\" style=\"display:none;\"><div class=\"memory-heading\">" +
                      ssprefs::escape(phrase("perf_heading")) + "</div>";
    for (size_t i = 0; i < rowSlots; ++i)
    {
        const std::string id = std::to_string(i);
        out += "<div id=\"hold-row-" + id + "\" class=\"hold-row\" style=\"display:none;\"><span id=\"hold-name-" + id +
               "\" class=\"hold-name\"> </span><span id=\"hold-state-" + id + "\" class=\"hold-state\"> </span><span id=\"hold-reason-" + id +
               "\" class=\"hold-reason caption\"> </span><sllive id=\"hold-time-" + id + "\" class=\"hold-time caption\"></sllive></div>";   // ticks each second: no layout
    }
    return out + "<div id=\"holdListBudget\" class=\"caption memory-note\"> </div><div class=\"caption memory-note\">" +
           ssprefs::escape(phrase("perf_note")) + "</div></div>";
}
} // namespace ssholds
