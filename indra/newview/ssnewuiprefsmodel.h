// Preferences navigation and presentation state. No viewer dependencies; CPU fixture uses it too.
#pragma once
#include <algorithm>
#include <cctype>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ssprefs
{
struct Placement
{
    const char *file, *name, *kind, *label, *binding, *scope, *area, *group;
    const char *owner, *ancestors, *tooltip, *restart, *instanceName;
    bool password;
    int occurrence;
    const char *tab = "", *feature = "", *actionOwner = "";
    bool numeric = false;
    // A second placement of a setting already shown in the same tab, or an invisible XUI
    // value holder: kept for its original control, never listed (settings_layout.py).
    bool hidden = false;
    // The Settings tip card (settings_tips.py): its scale's two ends and its muted cost line. With
    // tipOwn the card's text is the tooltip above, written for Settings (the classic panel keeps its own).
    const char *tipLow = "", *tipHigh = "", *tipCost = "";
    bool tipOwn = false;
};
struct Choice
{
    std::string label;
    bool enabled = true, selected = false;
    int token = -1; // original row index when a large source list is paged
    std::string value = ""; // actual combo payload; slider indices still commit through its callback
};
struct State
{
    std::string value, label, tooltip, restart;
    std::string defaultValue;   // the setting's default, as its value reads (the reset arrow names it)
    std::string cost, costColor, costTooltip;
    // A memory hold-back on this setting (ssnewuiholds.h): what actually runs, in words.
    std::string held;
    std::string disabledWhy;   // why another setting greys this one (settings_layout.py DISABLED_BY)
    bool heldOff = false;
    std::vector<Choice> choices;
    bool available = false, enabled = false, visible = true, modified = false;
    bool readOnly = false;
    bool refreshable = false;
    size_t choiceFirst = 0, choiceCount = 0;
    bool resettable = false, pendingRestart = false, checked = false;
    float minimum = 0.f, maximum = 1.f, increment = 1.f;
};
// Where a row lives, as search results and the command surface name it (board 10c): "Graphics › Rendering ›
// Lights and shadows". A tab named as its section (a section of one tab) or a card named as its tab is said once.
inline std::string place(const Placement& p, const char* separator = " \xe2\x80\xba ")
{
    std::string out = p.area;
    if (*p.tab && std::string_view(p.tab) != p.area) out += separator + std::string(p.tab);
    if (*p.group && std::string_view(p.group) != p.tab) out += separator + std::string(p.group);
    return out;
}
// A GPU cost in the frame rate's terms (board 10b): "2.1 ms", "<0.1 ms".
inline std::string costText(double ms)
{
    if (ms < 0.1) return "<0.1 ms";
    std::ostringstream out; out.setf(std::ios::fixed); out.precision(1); out << ms << " ms";
    return out.str();
}
inline std::string fold(std::string_view value)
{
    std::string result(value);
    for (char& c : result) c = char(std::tolower(static_cast<unsigned char>(c)));
    return result;
}
inline std::string escape(std::string_view value)
{
    std::string result;
    for (char c : value)
        switch (c)
        {
            case '&': result += "&amp;"; break;
            case '<': result += "&lt;"; break;
            case '>': result += "&gt;"; break;
            case '"': result += "&quot;"; break;
            case '\'': result += "&#39;"; break;
            default: result += c;
        }
    return result;
}
// The page filter's query (Filter::query): all query words match across the human label, canonical
// group and setting name. Values are deliberately excluded (account text, credentials, paths and
// device IDs). The Settings search results page ranks with its own index (ssnewuiprefssearch.h).
inline bool matches(const Placement& p, const State& state, const std::string& query)
{
    const std::string haystack = fold(std::string(p.area) + " " + p.group + " " + p.label + " " +
                                     state.label + " " + p.binding + " " + p.tooltip);
    const std::string words = fold(query);
    size_t position = 0;
    while (position < words.size())
    {
        const size_t start = words.find_first_not_of(" \t\r\n", position);
        if (start == std::string::npos) break;
        const size_t end = words.find_first_of(" \t\r\n", start);
        if (haystack.find(words.substr(start, end - start)) == std::string::npos) return false;
        if (end == std::string::npos) break;
        position = end;
    }
    return true;
}
// The actual widget owns conversion, validation, commit callbacks and side effects.
// Shared with the CPU fixture so rejected and disabled edits cannot bypass that path.
template<class Control, class Value, class Validate, class BeforeCommit>
bool commitCandidate(Control& control, const Value& candidate, Validate validate, BeforeCommit beforeCommit)
{
    if (!control.getEnabled()) return false;
    const Value original = control.getValue();
    control.setValue(candidate);
    if (!validate(control.getValue())) { control.setValue(original); return false; }
    beforeCommit();
    control.onCommit();
    return true;
}
// Toggle buttons toggle in onCommit(), unlike checkbox/text setters. Reset by
// their click path only when needed; setting the default first would invert it.
template<class Button>
bool clickToBoolean(Button& button, bool desired)
{
    if (!button.getEnabled()) return false;
    if (button.getToggleState() != desired) button.onCommit();
    return button.getToggleState() == desired;
}
enum class Scope { All, Global, Account, Action };
struct Filter
{
    std::string area, query, tab;
    std::string group; // page inside Performance, ignored by universal search/Changed
    Scope scope = Scope::All;
    bool changedOnly = false;
    bool accepts(const Placement& p, const State& state) const
    {
        if (p.hidden) return false;
        if (!tab.empty() && (area != p.area || tab != p.tab)) return false;
        // Search and Changed are universal. Browsing always opens a real area.
        if (query.empty() && !changedOnly && (area != p.area || (!group.empty() && group != p.group))) return false;
        if (changedOnly && (!state.resettable || !state.modified)) return false;
        if (scope == Scope::Global && std::string_view(p.scope) != "global") return false;
        if (scope == Scope::Account && std::string_view(p.scope) != "account") return false;
        if (scope == Scope::Action && *p.binding) return false;
        return matches(p, state, query);
    }
};
inline std::vector<size_t> select(const Placement* placements, const std::vector<State>& states, const Filter& filter)
{
    std::vector<size_t> result;
    for (size_t i = 0; i < states.size(); ++i)
        if (filter.accepts(placements[i], states[i])) result.push_back(i);
    // The catalog is written in the sections' order -- section, tab, card, then the classic order
    // (scripts/ui/settings_sections.py order()) -- so the rows need no sorting here.
    return result;
}
inline bool isChrome(const Placement& p)
{
    return (std::string_view(p.owner) == "performance" && (std::string_view(p.name) == "back_btn" || std::string_view(p.name) == "back_lbl")) ||
           std::string_view(p.file) == "floater_preferences.xml" ||
           ((std::string_view(p.name) == "OK" || std::string_view(p.name) == "Cancel") &&
            std::string_view(p.file).substr(0, 20) == "floater_preferences_");
}
} // namespace ssprefs
