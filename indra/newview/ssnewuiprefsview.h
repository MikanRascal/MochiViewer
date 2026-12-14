// Native Preferences row markup. Shared with the small CPU/visual fixtures.
#pragma once
#include "ssnewuiprefsmodel.h"
#include "ssnewuiprefslayoutdata.h"
#include "ssnewuiprefscontrols.h"
#include <sstream>
#include <iomanip>
#include <cmath>
namespace ssprefs
{
inline std::string button(const std::string& label, const std::string& callback, bool enabled = true, const std::string& classes = "")
{
    return "<button class=\"btn " + classes + "\"" + (enabled ? "" : " disabled=\"disabled\"") +
           " data-event-click=\"" + escape(callback) + "\"><span>" + escape(label) + "</span></button>";
}
// A setting's switch: the kit's .toggle (a 30 x 16 pill and its knob), not the words On / Off on a
// button. It stays a <button class="pref-toggle"> so focus, Enter and the click path are unchanged.
inline std::string toggleSwitch(bool on, const std::string& callback, bool enabled = true, const char* onTitle = "On", const char* offTitle = "Off")
{
    return std::string("<button class=\"btn pref-toggle toggle") + (on ? " on" : "") + "\" role=\"switch\" aria-checked=\"" + (on ? "true" : "false") +
           "\" title=\"" + (on ? onTitle : offTitle) + "\"" + (enabled ? "" : " disabled=\"disabled\"") + " data-event-click=\"" + escape(callback) +
           "\"><span class=\"knob\"></span></button>";
}
inline std::string debugScopePicker()
{
    return "<select class=\"field pref-choice\" data-value=\"debugScope\" data-event-change=\"debugScopeChanged()\"><option value=\"all\">All debug settings</option><option value=\"base\">Global debug settings</option><option value=\"account\">Account debug settings</option><option value=\"skin\">Skin debug settings</option></select>";
}
// A row's second line says, in words, what is special about it (decision 8: "A row kept for this account
// only says so on its second line"); the memory hold-back first, in the warning colour.
inline std::string accountIcon(const Placement& p)
{
    return std::string_view(p.scope)=="account"?"<span class=\"sloc\" title=\"Saved for this account, not for every account on this computer\">This account only</span>":"";
}
// A row's label: the live control's when it has one, else the catalog's. A classic grid's checkbox
// has a blank label (" ") -- its name is in the grid's headings -- and must never blank the row.
inline std::string rowLabel(const Placement& p, const State& state)
{
    if (std::string_view(p.binding) == "RenderQualityPerformance") return "Quality and speed";
    return state.label.find_first_not_of(" \t\r\n") == std::string::npos ? std::string(p.label) : state.label;
}
// The tip card a row shows on a rest (r4, the kit's .tipcard as camera mode's): the row's name, what it
// does, a low-to-high scale, a muted cost line. Settings' own text (tipOwn) before the classic control's
// live tooltip, which the classic panel keeps; an empty title is no card.
struct TipCard { std::string title, what, low, high, cost; };
inline TipCard tipCard(const Placement& p, const State& state, const std::string& title)
{
    TipCard card;
    card.what = p.tipOwn || state.tooltip.empty() ? std::string(p.tooltip) : state.tooltip;
    if (card.what.find_first_not_of(" \t\r\n") == std::string::npos) return TipCard();
    card.title = title.empty() ? rowLabel(p, state) : title;
    card.low = p.tipLow; card.high = p.tipHigh; card.cost = p.tipCost;
    return card;
}
// The row a hovered element's id names: "pref-12" (a row, a switch-led feature's head) and
// "feature-head-7" (a list-led feature's head) -> its placement; anything else -1.
inline int tipRow(std::string_view id)
{
    for (std::string_view prefix : {std::string_view("pref-"), std::string_view("feature-head-")})
        if (id.size() > prefix.size() && id.compare(0, prefix.size(), prefix) == 0)
        {
            int index = 0;
            for (char c : id.substr(prefix.size()))
            {
                if (c < '0' || c > '9' || index > 1000000) return -1;
                index = index * 10 + (c - '0');
            }
            return index;
        }
    return -1;
}
// Where the tip card stands, in dp in its offset parent's box: under the row (4 dp gap), or over it
// when the box ends first (else on the roomier side), its left edge with the row's label, inside the
// box by 8 dp; never over the row, so never over the control pointed at.
struct TipPlace { float left = 0.f, top = 0.f, width = 0.f; };
inline TipPlace tipPlace(float rowLeft, float rowTop, float rowWidth, float rowHeight, float boxWidth, float boxHeight, float cardHeight, float maxWidth = 300.f)
{
    TipPlace t;
    t.width = std::max(160.f, std::min(maxWidth, boxWidth - 16.f));
    const float right = std::min(rowLeft + rowWidth, boxWidth);
    t.left = std::clamp(rowLeft + 12.f, 8.f, std::max(8.f, right - t.width - 8.f));
    const float below = rowTop + rowHeight + 4.f, above = rowTop - 4.f - cardHeight;
    const bool belowFits = below + cardHeight <= boxHeight - 8.f, aboveFits = above >= 8.f;
    t.top = belowFits || (!aboveFits && boxHeight - below >= rowTop) ? below : above;
    return t;
}
// "Spell checking..." -> "Spell checking": an action row's name, before its button.
inline std::string bareLabel(std::string label)
{
    while (!label.empty() && (label.back() == '.' || label.back() == ' ')) label.pop_back();
    if (label.size() >= 3 && label.compare(label.size() - 3, 3, "\xe2\x80\xa6") == 0) label.resize(label.size() - 3);
    return label;
}
// An action's button says what it does, with an ellipsis when it opens a window or asks first (rule
// 8.4): "Spell checking..." -> "Spell checking…". A label too long for a button (one made from a
// classic tooltip) keeps its verb.
inline std::string actionText(const std::string& label)
{
    const std::string bare = bareLabel(label);
    const bool more = bare.size() != label.size() && label.find("..") != std::string::npos;
    const bool ellipsis = more || (label.size() >= 3 && label.compare(label.size() - 3, 3, "\xe2\x80\xa6") == 0);
    std::string text = bare;
    if (bare.size() > 28)
    {
        const std::string verb = bare.substr(0, bare.find(' '));
        static const char* verbs[] = {"Reset", "Clear", "Delete", "Remove", "Import", "Export", "Add", "Apply", "Choose", "Browse", "Check", "Test", "Block", "Unblock", "Open", "Restore"};
        text = "Change";
        for (const char* v : verbs) if (verb == v) text = verb;
        return text + (ellipsis || text == "Change" ? "\xe2\x80\xa6" : "");
    }
    return text + (ellipsis ? "\xe2\x80\xa6" : "");
}
// An action row's name, before its button ("Translation" | "Translation…"); the clear card's row
// names what its two buttons clear (board 10: "Saved conversations | Delete transcripts… | Clear log…").
inline std::string actionName(const Placement& p, const State& state)
{
    if (std::string_view(p.name) == "delete_transcripts") return "Saved conversations";
    return bareLabel(rowLabel(p, state));
}
// An action that destroys something the person made or kept (rules 6.5, 8.4): its label is in the
// bad colour. The classic action itself asks first where it destroys.
inline bool destructive(const Placement& p)
{
    static const char* names[] = {"clear_log", "delete_transcripts", "clear_cache", "reset_all", "restore_defaults", "reset_group", "Defaults", "defaults_btn",
                                  "remove_skin", "preset_delete", "PrefDeleteButton", "restore_actions_defaults", "ping_unblock_btn",
                                  "clear_autoresponse_item", "clear_new_prim_item", "clear_default_script_item"};
    if (*p.binding || std::string_view(p.kind) != "button") return false;
    for (const char* name : names) if (std::string_view(p.name) == name) return true;
    return false;
}
// A choice of two to four short words is a segmented control; a longer one a dropdown (decision 8;
// the rule is ssnewuiprefscontrols.h's controlKind).
inline bool segmented(const Placement& p, const State& state)
{
    return listKind(p) && controlKind(p, presentChoices(p, state), state.choiceCount) == ControlKind::Segmented;
}
// A numeric value in its unit (settings_layout.py UNITS): "512 m", "75%", "1.25×", "No limit".
inline std::string unitCaption(const Placement& p,const State& state,double value)
{
    const std::string id=presentationId(p);
    for(const auto& unit:kUnits)
    {
        if(id!=unit.setting)continue;
        const std::string_view format=unit.format;std::string suffix=unit.suffix;
        const double step=state.increment>0?state.increment:1;
        const int decimals=step>=1?0:std::fabs(step*10-std::round(step*10))<1e-6?1:2;   // as many as the step needs
        const auto fixed=[](double v,int places){std::ostringstream out;out<<std::fixed<<std::setprecision(places)<<v;return out.str();};
        if(format=="pct")return fixed(value*100.,0)+"%";
        if(format=="x")return fixed(value,std::max(decimals,1))+"×";
        if(format=="deg")return fixed(value*180./3.14159265358979323846,0)+"°";
        // Seconds in the largest whole unit: "30 s", "5 min", "2 h"; 0 is "Off".
        if(format=="dur")
        {
            const long s=std::lround(value);
            if(s==0)return "Off";
            if(s%3600==0)return std::to_string(s/3600)+" h";
            if(s%60==0)return std::to_string(s/60)+" min";
            return std::to_string(s)+" s";
        }
        // A sideways offset kept signed (negative is right): "0.50 m left", "0.50 m right", "Centre".
        if(format=="side")
        {
            if(std::fabs(value)<1e-6)return "Centre";
            return fixed(std::fabs(value),std::max(decimals,1))+(value<0?" m right":" m left");
        }
        if(format=="zero")
        {
            const auto bar=suffix.find('|');
            if(std::lround(value)==0)return bar==std::string::npos?"Off":suffix.substr(bar+1);
            return fixed(value,decimals)+suffix.substr(0,bar);
        }
        if(format=="max")return state.maximum>state.minimum&&value>=state.maximum-1e-6?"No limit":fixed(value,decimals)+suffix;
        if(format=="arc")
        {
            // LLAvatarComplexityControls: index 1..100 on a log scale from 20,000 to 350,000; 101 = off.
            if(value>=101-1e-6)return "No limit";
            const double arc=std::exp(std::log(20000.)+(value-1.)*(std::log(350000.)-std::log(20000.))/99.);
            const long rounded=std::lround(arc/1000.)*1000;std::string digits=std::to_string(rounded);
            for(int at=int(digits.size())-3;at>0;at-=3)digits.insert(size_t(at),",");
            return digits;
        }
        return fixed(value,decimals)+suffix;
    }
    // No unit: the value with as many decimals as its step needs ("0.4", not "0.40000000596").
    try
    {
        size_t used=0;const double parsed=std::stod(state.value,&used);(void)parsed;
        if(used==state.value.size()&&state.value.find_first_of(".eE")!=std::string::npos)
        {
            const double step=state.increment>0?state.increment:0.01;
            const int decimals=step>=1?0:step>=0.1?1:step>=0.01?2:3;
            std::ostringstream out;out<<std::fixed<<std::setprecision(decimals)<<value;return out.str();
        }
    }
    catch(...){}
    return state.value;
}
inline std::string numericCaption(const Placement& p,const State& state)
{
    double value=0;try{value=std::stod(state.value);}catch(...){}
    std::string caption=unitCaption(p,state,value);
    if(listKind(p))
    {
        // The selected choice in the words the row shows it (ssnewuiprefscontrols.h); "Off" when it is a
        // feature's level row with the feature off (its Off is the head's switch).
        const auto shown=presentChoices(p,state);
        bool any=false;
        for(size_t i=0;i<shown.size();++i)if(shown[i].selected){value=double(i);caption=shown[i].label;any=true;break;}
        if(!any&&!shown.empty())caption="Off";
    }
    if(std::string_view(p.binding)=="RenderQualityPerformance")
    {
        const char* names[]={"Low","Low–Medium","Medium","Medium–High","High","High–Ultra","Ultra"};
        caption=names[std::clamp(int(std::round(value)),0,6)]+std::string(" (")+std::to_string(int(std::round(value)))+")";
    }
    return caption;
}
// What the reset arrow puts back (board 10: "Reset to Medium"): the default's choice, its value in
// its unit, On or Off; "the default" when that cannot be said.
inline std::string defaultCaption(const Placement& p, const State& state)
{
    const std::string_view kind(p.kind);
    if (state.defaultValue.empty()) return "the default";
    if (kind == "check_box" || (kind == "button" && *p.binding)) return state.defaultValue == "true" || state.defaultValue == "1" ? "On" : "Off";
    for (const auto& c : state.choices) if (!c.value.empty() && fold(c.value) == fold(state.defaultValue)) return shownChoice(p, c.label);
    if (kind == "slider" || kind == "slider_bar" || kind == "spinner")
    {
        try { return unitCaption(p, state, std::stod(state.defaultValue)); } catch (...) {}
    }
    if (std::string_view(p.binding).compare(0, 5, "UISnd") == 0) return "the default sound";
    return "the default";
}
// The changed mark (decision 8, rule 6.1): a dot before the label; with the pointer or focus on the
// row it is the reset arrow, whose tooltip names the default.
inline std::string resetMark(size_t index, const Placement& p, const State& state, bool enabled = true)
{
    if (!state.resettable || !state.modified) return "";
    return "<span class=\"chg\"></span><button class=\"btn rst\" title=\"Reset to " + escape(defaultCaption(p, state)) + "\" data-event-click=\"reset(" +
           std::to_string(index) + ")\"" + (enabled ? "" : " disabled=\"disabled\"") + "><span>\xe2\x86\xba</span></button>";
}
// A row's second line: what is special about it, in words (a hold-back first, in the warning colour).
inline std::string rowNotes(const Placement& p, const State& state)
{
    std::vector<std::string> notes;
    if (!state.held.empty()) notes.push_back("<span class=\"held-mark\">" + escape(state.held) + "</span>");
    if (std::string_view(p.scope) == "account") notes.push_back("This account only");
    if (p.password) notes.push_back("Kept securely");
    const std::string restart = state.restart.empty() ? p.restart : state.restart;
    if (state.pendingRestart) notes.push_back("Takes effect after a restart");
    else if (!restart.empty()) notes.push_back(escape(restart));
    if (!state.available) notes.push_back("Not on this computer");
    else if (state.readOnly) notes.push_back("Read only");
    else if (!state.enabled) notes.push_back(state.disabledWhy.empty() ? std::string("Not available with the settings above") : escape(state.disabledWhy));
    std::string out;
    for (size_t n = 0; n < notes.size(); ++n) out += (n ? " \xc2\xb7 " : "") + notes[n];
    return out;
}
// A colour setting's value as its swatch draws it ("#e2a6ff"); anything else draws no colour.
inline std::string swatchColour(const std::string& value)
{
    if (value.size() == 7 && value[0] == '#' && value.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string::npos) return value;
    return "";
}
// One row as data (stage 3, decision 26: "one way to write a window"): describe() decides once what a row shows
// -- its kind of control, its words, its state -- and rowMarkup() draws it. The kinds move one at a time from the
// markup to the document's bound templates, reading this same description.
enum class RowKind
{
    Hidden,    // shown by nothing (an output text left empty, a debug row filtered out)
    Note,      // a line of text (kind "text")
    Action,    // a button that does something (a "button" with no setting); a key to press records the next key
    Panel,     // a classic section bound to a setting: its name only, its rows below
    TwoState,  // two states that are not on and off: a segmented pair (switchChoice)
    Switch,    // on and off (a check box, or a button bound to a setting: Mute)
    Swatch,    // a colour
    ZeroOff,   // a number whose 0 is "No limit" / "Never": a switch, and its slider while on
    Slider,    // a number, or a list on stops
    Stepper,   // a small count: minus, the value, plus
    Segmented, // a short list as segments
    Choice,    // a list as a select, with its paging and the list's own buttons
    Explore,   // a live signal (stat_bar / stat_view): Explore signal
    Open,      // an icon that opens something
    Texture,   // a texture picker
    Drop,      // an inventory drop target
    TextRead,  // a read-only text block
    TextEdit,  // an editable text block
    Field,     // a typed value (a password's stays empty)
};
// A row's button: its words, the document callback it runs ("listPage(12, -1)"), its classes after "btn ".
struct RowButton
{
    std::string label, callback, classes;
    bool        enabled = true;
};
// A row's choice as it stands (presentChoices): `token` is what the original control takes back.
struct RowChoice
{
    std::string label;
    int         token = 0;
    bool        selected = false, enabled = true;
};
struct Row
{
    size_t      index = 0;
    RowKind     kind = RowKind::Hidden;
    std::string label;         // markup: the escaped label, or a search result's highlighted words
    std::string notes;         // markup: the second line (rowNotes, or a search result's place)
    std::string classes;       // the row's own classes after "srow": two, wide, match, held, off and the caller's
    bool        notesWarn = false, usable = false, wide = false, action = false;
    bool        match = false;  // drawn as a match (the edited row, a search result)
    std::string extra;          // the caller's classes (a feature's level row: "level")
    bool        reset = false; // changed from its default: the mark and the reset button
    std::string resetTo;       // the default, in words (the reset button's tip)
    std::string cost, costColor, costTip;
    bool        on = false;    // a switch's state; TwoState's second part; ZeroOff's switch
    std::string onCallback;    // the switch's callback name: toggle, action, zeroToggle
    double      value = 0, minimum = 0, maximum = 1, step = 1;
    std::string caption;       // a slider's or stepper's value in words
    std::string sliderCallback; // edit(i, ev.value), or a list's stop(i, ev.value, 'tokens')
    std::vector<RowChoice> choices;
    bool        levelOff = false; // a feature's level row while the feature is off: the list says Off
    std::string parts[2];      // TwoState's words: off, on
    std::vector<RowButton> buttons; // Action's, Explore's, Open's, Texture's button; a Choice's own after the select
    bool        lessOk = false, moreOk = false; // Stepper's minus and plus are enabled
    std::string text;          // Note's, Drop's, TextRead's, TextEdit's and Field's text; Swatch's colour
    bool        password = false;
};
inline Row describe(size_t index, const Placement& p, const State& state, bool highlight, const std::string& labelMarkup = "",
                    const std::string& place = "", const std::string& extraClasses = "")
{
    Row r;
    r.index = index;
    const std::string id = std::to_string(index);
    const std::string_view kind(p.kind);
    if (state.available && !state.visible && (kind == "text" || std::string_view(p.owner) == "settings_debug"))
        return r;
    // An output text its window left empty (the report's status line before a send) is no line: the
    // catalog label it fell back to ("Status text") names the control, it is nothing to read.
    if (state.available && state.value.empty() && kind == "text")
        return r;
    if (kind == "text")
    {
        r.kind = RowKind::Note;
        r.text = state.value.empty() ? p.label : state.value;
        return r;
    }
    r.usable = state.enabled && state.available;
    // The control by the rule (ssnewuiprefscontrols.h): a list's choices as they stand, relabelled and ordered.
    const std::vector<Choice> shown = presentChoices(p, state);
    const ControlKind controlKindHere = controlKind(p, shown, state.choiceCount);
    r.wide = kind == "text_editor" || kind.find("drop_target") != std::string_view::npos || kind == "scroll_list" || kind == "name_list";
    r.action = kind == "button" && !*p.binding;
    r.label = labelMarkup.empty() ? escape(r.action ? actionName(p, state) : rowLabel(p, state)) : labelMarkup;
    r.notes = place.empty() ? rowNotes(p, state) : escape(place);
    if (!place.empty() && !rowNotes(p, state).empty() && !state.held.empty()) r.notes = rowNotes(p, state);
    r.notesWarn = !state.held.empty();
    r.match = highlight; r.extra = extraClasses;
    r.classes = std::string(r.notes.empty() ? "" : " two") + (r.wide ? " wide" : "") + (highlight ? " match" : "") + (state.held.empty() ? "" : " held") +
                (r.usable ? "" : " off") + (extraClasses.empty() ? "" : " " + extraClasses);
    r.reset = state.resettable && state.modified;
    if (r.reset) r.resetTo = defaultCaption(p, state);
    r.cost = state.cost; r.costColor = state.costColor; r.costTip = state.costTooltip;
    double value = 0;
    try { value = std::stod(state.value); } catch (...) {}
    auto rowButton = [&](const std::string& label, const std::string& callback, bool enabled, const std::string& classes)
    { r.buttons.push_back({ label, callback, classes, enabled }); };
    if (r.action)
    {
        // A key to press (Combat's ping keys): the button records the next key.
        r.kind = RowKind::Action;
        const std::string_view name(p.name);
        const bool key = name.size() > 4 && name.compare(name.size() - 4, 4, "_key") == 0;
        rowButton(key ? std::string("Set key\xe2\x80\xa6") : actionText(rowLabel(p, state)), "action(" + id + ")", r.usable, std::string("tb") + (destructive(p) ? " bad" : ""));
    }
    else if (kind == "panel")
        r.kind = RowKind::Panel;
    else if (const auto* two = switchChoice(p))
    {
        // Two states that are not on and off: each part is one state; the other part's click flips it.
        r.kind = RowKind::TwoState;
        r.on = state.checked; r.parts[0] = two->off; r.parts[1] = two->on;
    }
    else if (kind == "check_box" || kind == "button")   // a button bound to a setting is a switch (Mute)
    {
        r.kind = RowKind::Switch;
        r.on = state.checked; r.onCallback = kind == "check_box" ? "toggle" : "action";
    }
    else if (kind == "color_swatch")
    {
        r.kind = RowKind::Swatch;
        r.text = swatchColour(state.value);
    }
    else if (zeroOff(p))
    {
        // 0 is "No limit" / "Never": a switch, and the slider (from one step up) only while it is on.
        r.kind = RowKind::ZeroOff;
        r.on = std::lround(value) != 0; r.onCallback = "zeroToggle";
        r.step = state.increment > 0 ? state.increment : 1;
        r.minimum = std::max(double(state.minimum), r.step); r.maximum = state.maximum; r.value = value;
        r.caption = numericCaption(p, state); r.sliderCallback = "edit(" + id + ", ev.value)";
    }
    else if (controlKindHere == ControlKind::Slider)
    {
        r.kind = RowKind::Slider;
        r.minimum = state.minimum; r.maximum = state.maximum; r.step = state.increment > 0 ? state.increment : 1; r.value = value;
        r.sliderCallback = "edit(" + id + ", ev.value)";
        if (listKind(p) && !shown.empty())
        {
            // A list on a slider: one stop per choice as it stands; the stop gives the original control
            // its own index back (the tokens), whatever order the stops stand in.
            r.minimum = 0; r.maximum = double(shown.size() - 1); r.step = 1; r.value = 0;
            std::string tokens;
            for (size_t i = 0; i < shown.size(); ++i) { if (shown[i].selected) r.value = double(i); tokens += (i ? "," : "") + std::to_string(shown[i].token); }
            r.sliderCallback = "stop(" + id + ", ev.value, '" + tokens + "')";
        }
        r.caption = numericCaption(p, state);
    }
    else if (controlKindHere == ControlKind::Stepper)
    {
        r.kind = RowKind::Stepper;
        r.value = value; r.minimum = state.minimum; r.maximum = state.maximum;
        r.caption = unitCaption(p, state, value);
        r.lessOk = r.usable && value > state.minimum; r.moreOk = r.usable && value < state.maximum;
        rowButton("\xe2\x88\x92", "step(" + id + ", -1)", r.lessOk, "stepbtn");
        rowButton("+", "step(" + id + ", 1)", r.moreOk, "stepbtn");
    }
    else if (controlKindHere == ControlKind::Segmented || kind == "combo_box" || kind == "radio_group" || kind == "scroll_list" || kind == "name_list")
    {
        r.kind = controlKindHere == ControlKind::Segmented ? RowKind::Segmented : RowKind::Choice;
        for (size_t i = 0; i < shown.size(); ++i)
            r.choices.push_back({ shown[i].label, shown[i].token < 0 ? int(i) : shown[i].token, shown[i].selected, shown[i].enabled });
        if (r.kind == RowKind::Choice)
        {
            r.levelOff = !shown.empty() && std::none_of(shown.begin(), shown.end(), [](const Choice& c) { return c.selected; }) &&
                         extraClasses.find("level") != std::string::npos;
            if (state.choiceCount > state.choices.size())
            {
                rowButton("Earlier", "listPage(" + id + ", -1)", state.choiceFirst > 0, "tb");
                rowButton("Later", "listPage(" + id + ", 1)", state.choiceFirst + state.choices.size() < state.choiceCount, "tb");
            }
            if (kind == "name_list")
            {
                if (std::string_view(p.name) == "nearby_list")
                    for (const auto* verb : { "Always", "Never", "Default" }) rowButton(verb, "avatarAction(" + id + ", '" + fold(verb) + "')", r.usable, "tb");
                else rowButton("Detach", "avatarAction(" + id + ", 'detach')", r.usable, "tb");
            }
            if (state.refreshable) rowButton("Refresh", "prepare(" + id + ")", r.usable, "tb");
            if (std::string_view(p.name) == "action_mappings_axes") rowButton("Invert", "invert(" + id + ")", r.usable, "tb");
            // Binding columns use the existing table callback, including conflict dialogs.
            if (std::string_view(p.name) == "controls_list" || std::string_view(p.name) == "action_mappings_axes" || std::string_view(p.name) == "action_mappings_buttons")
                for (int column = 1; column <= (std::string_view(p.name) == "controls_list" ? 3 : 2); ++column)
                    rowButton("Binding " + std::to_string(column), "binding(" + id + ", " + std::to_string(column) + ")", r.usable, "tb");
        }
    }
    else if (kind == "stat_bar" || kind == "stat_view")
    {
        r.kind = RowKind::Explore;
        rowButton("Explore signal", "metricPlacement(" + id + ")", true, "tb");
    }
    else if (kind == "icon")
    {
        r.kind = RowKind::Open;
        rowButton("Open", "action(" + id + ")", r.usable, "tb");
    }
    else if (kind == "texture_picker")
    {
        r.kind = RowKind::Texture;
        rowButton("Choose texture\xe2\x80\xa6", "action(" + id + ")", r.usable, "tb");
    }
    else if (kind == "sl_inventory_item_drop_target" || kind == "fs_copytrans_inventory_drop_target")
    {
        r.kind = RowKind::Drop;
        r.text = state.value.empty() ? "Drop an item from your inventory here" : state.value;
    }
    else if (kind == "text_editor")
    {
        r.kind = state.readOnly ? RowKind::TextRead : RowKind::TextEdit;
        r.text = state.value;
    }
    else
    {
        // A field takes precise values and keyboard editing through the original control's validation.
        r.kind = RowKind::Field;
        r.password = p.password;
        r.text = p.password ? "" : state.value;
    }
    return r;
}
// The rows a page draws, bound by slot (stage 3): while a page's markup is built inside a CollectRows, a row of a
// kind the document binds adds itself here and its control reads rows[slot] -- the row as this page drew it (a
// feature's level row draws an adjusted state), so the slot, not the placement, is the key. Outside one (the
// fixtures, the tests) every row is literal markup.
struct RowSlots
{
    std::vector<Row> rows;
};
inline RowSlots*& rowSlots()
{
    static thread_local RowSlots* current = nullptr;
    return current;
}
struct CollectRows
{
    RowSlots* before;
    explicit CollectRows(RowSlots& into) : before(rowSlots()) { into.rows.clear(); rowSlots() = &into; }
    ~CollectRows() { rowSlots() = before; }
    CollectRows(const CollectRows&) = delete;
    CollectRows& operator=(const CollectRows&) = delete;
};
// The kinds the document binds (rows[slot]); the rest are still drawn as literal markup.
inline bool boundKind(RowKind kind)
{
    return kind == RowKind::Switch || kind == RowKind::TwoState || kind == RowKind::Swatch || kind == RowKind::ZeroOff || kind == RowKind::Stepper || kind == RowKind::Segmented ||
           kind == RowKind::Slider || kind == RowKind::Action || kind == RowKind::Open || kind == RowKind::Texture ||
           kind == RowKind::Drop || kind == RowKind::TextRead;
}
// A number moved by the user, as the setting now reads: its bound rows' words and value (true when it has any).
// The edit's answer, before the next refresh rebuilds the rows. The value goes with the words: "rows" made dirty
// with the last refresh's value would put the slider back there mid-drag (and its change would echo).
inline bool showNumber(std::vector<Row>& rows, size_t index, double value, const std::string& caption)
{
    bool bound = false;
    for (Row& r : rows)
        if (r.index == index && boundKind(r.kind))
        {
            r.caption = caption;
            if (r.kind == RowKind::Slider || r.kind == RowKind::ZeroOff) r.value = value;
            bound = true;
        }
    return bound;
}
// A described row's markup (decision 8): one line, the name on the left and the control on the right; every
// control ends on one right edge. `actions` are the row's own buttons (an action the setting owns).
inline std::string rowMarkup(const Row& r, const std::string& actions = "")
{
    const std::string id = std::to_string(r.index);
    if (r.kind == RowKind::Hidden)
        return "<div id=\"pref-" + id + "\" style=\"display: none;\"></div>";
    if (r.kind == RowKind::Note)
        return "<div id=\"pref-" + id + "\" class=\"snote\">" + escape(r.text) + "</div>";
    const std::string disabled = r.usable ? "" : " disabled=\"disabled\"";
    // Every framed row of a page being collected takes a slot: its frame (state classes, the reset, the label and
    // notes) reads rows[slot]; its control does too when its kind is bound (boundKind), else it is markup.
    RowSlots* collecting = rowSlots();
    size_t slot = 0;
    if (collecting) { slot = collecting->rows.size(); collecting->rows.push_back(r); }
    const std::string at = "rows[" + std::to_string(slot) + "]";
    std::string result;
    if (!collecting)
    {
        result = "<div id=\"pref-" + id + "\" class=\"srow" + r.classes + "\">";   // its tip: the card (tipCard), not a title
        if (r.reset)
            result += "<span class=\"chg\"></span><button class=\"btn rst\" title=\"Reset to " + escape(r.resetTo) + "\" data-event-click=\"reset(" + id + ")\"" +
                      disabled + "><span>\xe2\x86\xba</span></button>";
        result += "<div class=\"slab\"><span class=\"sname\">" + r.label + "</span>";
        if (!r.notes.empty()) result += "<span class=\"sloc" + std::string(r.notesWarn ? " warn" : "") + "\">" + r.notes + "</span>";
        result += "</div>";
    }
    else
    {
        // the frame bound: its classes that follow the state, the reset while changed, the label and notes as markup
        // (a search result's highlighted words, a hold-back's warning span); wide and the caller's classes are fixed
        result = "<div id=\"pref-" + id + "\" class=\"srow" + std::string(r.wide ? " wide" : "") + (r.extra.empty() ? "" : " " + r.extra) + "\" data-class-two=\"" +
                 at + ".notes != ''\" data-class-match=\"" + at + ".match\" data-class-held=\"" + at + ".notesWarn\" data-class-off=\"!" + at + ".usable\">";
        result += "<span class=\"chg\" data-if=\"" + at + ".reset\"></span><button class=\"btn rst\" data-if=\"" + at + ".reset\" data-attr-title=\"'Reset to ' + " + at +
                  ".resetTo\" data-event-click=\"reset(" + id + ")\" data-attrif-disabled=\"!" + at + ".usable\"><span>\xe2\x86\xba</span></button>";
        result += "<div class=\"slab\"><span class=\"sname\" data-rml=\"" + at + ".label\"></span><span class=\"sloc\" data-if=\"" + at + ".notes != ''\" data-class-warn=\"" + at +
                  ".notesWarn\" data-rml=\"" + at + ".notes\"></span></div>";
    }
    if (!r.cost.empty()) result += "<span id=\"cost-" + id + "\" class=\"pref-cost cost-" + escape(r.costColor) + "\" title=\"" + escape(r.costTip) + "\">" + escape(r.cost) + "</span>";
    auto buttons = [&r](size_t from = 0)
    {
        std::string out;
        for (size_t b = from; b < r.buttons.size(); ++b) out += button(r.buttons[b].label, r.buttons[b].callback, r.buttons[b].enabled, r.buttons[b].classes);
        return out;
    };
    auto slider = [&](double low)
    {
        std::ostringstream bounds; bounds << " min=\"" << low << "\" max=\"" << r.maximum << "\" step=\"" << r.step << "\" value=\"" << r.value << "\"";
        return "<span class=\"pref-number\" id=\"number-" + id + "\">" + escape(r.caption) + "</span><input type=\"range\" class=\"range pref-slider\" id=\"value-" + id + "\"" +
               bounds.str() + disabled + " data-event-change=\"" + r.sliderCallback + "\"/>";
    };
    // A bound slider: only its value is bound. Its bounds and step are markup (a change rebuilds the row): RmlUi applies
    // a model's attributes in no set order, and a value applied under the old step or bounds is rounded or clamped by
    // them and stays there (the Sound mixer's thumbs at full, 0.5 rounded by a step of 1).
    auto boundSlider = [&](const std::string& extra)
    {
        std::ostringstream bounds; bounds << " min=\"" << r.minimum << "\" max=\"" << r.maximum << "\" step=\"" << r.step << "\"";
        return "<input type=\"range\" class=\"range pref-slider\" id=\"value-" + id + "\"" + extra + bounds.str() + " data-attr-value=\"" + at + ".value\" data-attrif-disabled=\"!" +
               at + ".usable\" data-event-change=\"" + r.sliderCallback + "\"/>";
    };
    std::string control;
    // a bound kind: its control reads rows[slot], so its state changes without the markup changing
    RowSlots* slots = boundKind(r.kind) ? collecting : nullptr;
    auto switchControl = [&]
    {
        return !slots ? toggleSwitch(r.on, r.onCallback + "(" + id + ")", r.usable)
                      : "<button class=\"btn pref-toggle toggle\" data-class-on=\"" + at + ".on\" role=\"switch\" data-attr-aria-checked=\"" + at +
                            ".on ? 'true' : 'false'\" data-attr-title=\"" + at + ".on ? 'On' : 'Off'\" data-attrif-disabled=\"!" + at +
                            ".usable\" data-event-click=\"" + r.onCallback + "(" + id + ")\"><span class=\"knob\"></span></button>";
    };
    switch (r.kind)
    {
        case RowKind::Action: case RowKind::Explore: case RowKind::Open: case RowKind::Texture:
            if (slots)   // its one button greys while the row is unusable (Explore's is always enabled: it stays markup); words and callback are the markup's
            {
                for (const RowButton& b : r.buttons)
                    control += "<button class=\"btn " + b.classes + "\"" + " data-attrif-disabled=\"!" + at + ".usable\"" +
                               " data-event-click=\"" + escape(b.callback) + "\"><span>" + escape(b.label) + "</span></button>";
                break;
            }
            control = buttons();
            break;
        case RowKind::TwoState:
            if (slots)   // each part asks for its own state (toggle(i, part): the chosen part's click is no edit), its selection bound
            {
                control = "<div class=\"segmented sseg\">";
                for (int part = 0; part < 2; ++part)
                    control += "<button class=\"btn seg\" data-class-on=\"" + std::string(part ? "" : "!") + at + ".on\" data-attrif-disabled=\"!" + at +
                               ".usable\" data-event-click=\"toggle(" + id + ", " + std::to_string(part) + ")\"><span>" + escape(r.parts[part]) + "</span></button>";
                control += "</div>";
                break;
            }
            control = "<div class=\"segmented sseg\">";
            for (int part = 0; part < 2; ++part)
            {
                const bool on = (part == 1) == r.on;
                control += "<button class=\"btn seg" + std::string(on ? " on" : "") + "\"" + disabled +
                           (on ? std::string() : " data-event-click=\"toggle(" + id + ")\"") + "><span>" + escape(r.parts[part]) + "</span></button>";
            }
            control += "</div>";
            break;
        case RowKind::Switch:
            control = switchControl();
            break;
        case RowKind::Swatch:
            control = "<button class=\"btn swatchbtn\" title=\"Choose a colour\" data-event-click=\"action(" + id + ")\"" +
                      (slots ? " data-attrif-disabled=\"!" + at + ".usable\"" : disabled) + "><span class=\"swatch\"" +
                      (slots ? " data-attr-style=\"" + at + ".text == '' ? '' : 'background-color: ' + " + at + ".text + ';'\""
                             : r.text.empty() ? std::string() : " style=\"background-color: " + r.text + ";\"") + "></span></button>";
            break;
        case RowKind::ZeroOff:
            if (!slots) control = (r.on ? slider(r.minimum) : std::string()) + switchControl();
            else   // the slider is there while the switch is on: data-if, its value and words bound (its bounds are markup: boundSlider)
                control = "<span class=\"pref-number\" id=\"number-" + id + "\" data-if=\"" + at + ".on\">{{ " + at + ".caption }}</span>" +
                          boundSlider(" data-if=\"" + at + ".on\"") + switchControl();
            break;
        case RowKind::Slider:
            if (slots)   // bounds, value and words read from the row; the callback (a list's tokens) stays in the markup
            {
                control = "<span class=\"pref-number\" id=\"number-" + id + "\">{{ " + at + ".caption }}</span>" + boundSlider("");
                break;
            }
            control = slider(r.minimum);
            break;
        case RowKind::Stepper:
            if (slots)
            {
                auto stepButton = [&](const RowButton& b, const char* ok)
                {
                    return "<button class=\"btn " + b.classes + "\" data-attrif-disabled=\"!" + at + "." + ok + "\" data-event-click=\"" + escape(b.callback) + "\"><span>" +
                           escape(b.label) + "</span></button>";
                };
                control = "<div class=\"stepper\">" + stepButton(r.buttons[0], "lessOk") + "<span class=\"stepval\" id=\"number-" + id + "\">{{ " + at + ".caption }}</span>" +
                          stepButton(r.buttons[1], "moreOk") + "</div>";
                break;
            }
            control = "<div class=\"stepper\">" + button(r.buttons[0].label, r.buttons[0].callback, r.buttons[0].enabled, r.buttons[0].classes) +
                      "<span class=\"stepval\" id=\"number-" + id + "\">" + escape(r.caption) + "</span>" +
                      button(r.buttons[1].label, r.buttons[1].callback, r.buttons[1].enabled, r.buttons[1].classes) + "</div>";
            break;
        case RowKind::Segmented:
            if (slots)   // one segment per choice of the row: its selection, greying and token read from it
            {
                control = "<div class=\"segmented sseg\"><button class=\"btn seg\" data-for=\"c : " + at + ".choices\" data-class-on=\"c.selected\" "
                          "data-attrif-disabled=\"!" + at + ".usable || !c.enabled\" data-event-click=\"choose(" + id + ", c.token)\"><span>{{ c.label }}</span></button></div>";
                break;
            }
            control = "<div class=\"segmented sseg\">";
            for (const RowChoice& c : r.choices)
                control += "<button class=\"btn seg" + std::string(c.selected ? " on" : "") + "\"" + (r.usable && c.enabled ? "" : " disabled=\"disabled\"") +
                           " data-event-click=\"choose(" + id + ", " + std::to_string(c.token) + ")\"><span>" + escape(c.label) + "</span></button>";
            control += "</div>";
            break;
        case RowKind::Choice:
            control = "<select class=\"field pref-choice\"" + disabled + " data-event-change=\"edit(" + id + ", ev.value)\">";
            if (r.choices.empty()) control += "<option value=\"-1\">No choices available</option>";
            else if (r.levelOff) control += "<option value=\"-1\" selected=\"selected\" disabled=\"disabled\">Off</option>";
            for (const RowChoice& c : r.choices)
                control += "<option value=\"" + std::to_string(c.token) + "\"" + (c.selected ? " selected=\"selected\"" : "") + (c.enabled ? "" : " disabled=\"disabled\"") + ">" +
                           escape(c.label) + "</option>";
            control += "</select>" + buttons();
            break;
        case RowKind::Drop:
            control = "<div class=\"pref-drop field\"><span>" + (slots ? "{{ " + at + ".text }}" : escape(r.text)) + "</span></div>";
            break;
        case RowKind::TextRead:
            control = "<div class=\"field pref-text\">" + (slots ? "{{ " + at + ".text }}" : escape(r.text)) + "</div>";
            break;
        case RowKind::TextEdit:
            control = "<textarea class=\"field pref-text\" id=\"value-" + id + "\"" + disabled + " value=\"" + escape(r.text) + "\" data-event-change=\"edit(" + id + ", ev.value)\"></textarea>";
            break;
        case RowKind::Field:
            control = "<div class=\"field pref-value\"><input class=\"bare\" type=\"" + std::string(r.password ? "password" : "text") + "\" id=\"value-" + id + "\" value=\"" +
                      escape(r.text) + "\"" + disabled + " data-event-change=\"edit(" + id + ", ev.value)\"/></div>";
            break;
        default:
            break;
    }
    // An action the setting owns stands before its control, so the switches of a card stay in one column
    // (a wide row's field and an action row's own button come first, the actions it owns after them).
    result += "<div class=\"sctl\">" + (r.wide || r.action ? control + actions : actions + control) + "</div>";
    return result + "</div>";
}
// One row's markup: described, then drawn. `labelMarkup` replaces the escaped label (a search result's
// highlighted words), `place` adds the row's place as its second line (a search result, board 10c).
inline std::string row(size_t index, const Placement& p, const State& state, bool highlight, const std::string& actions = "",
                       const std::string& labelMarkup = "", const std::string& place = "", const std::string& extraClasses = "")
{
    return rowMarkup(describe(index, p, state, highlight, labelMarkup, place, extraClasses), actions);
}
inline std::string body(const Placement* placements, const std::vector<State>& states, const Filter& filter,
                        size_t pageStart, size_t pageSize, int highlighted = -1)
{
    auto selected = select(placements, states, filter);
    std::string result, group, area;
    size_t end = std::min(selected.size(), pageStart + pageSize);
    for (size_t position = pageStart; position < end; ++position)
    {
        const size_t i = selected[position]; const auto& p = placements[i];
        if (isChrome(p)) continue; // represented by this document's search and transaction footer
        if (group != p.group || area != p.area)
        {
            group = p.group; area = p.area;
            result += "<h2 class=\"pref-group" + std::string(int(i) == highlighted || !filter.query.empty() ? " match" : "") + "\" id=\"group-" + std::to_string(i) + "\">";
            if (!filter.query.empty() || filter.changedOnly) result += escape(area) + " / ";
            result += escape(group) + "</h2>";
        }
        result += row(i, p, states[i], int(i) == highlighted || !filter.query.empty());
    }
    if (result.empty()) result = "<div class=\"pref-empty\"><div class=\"title\">No matching settings</div><div class=\"caption\">Try another search or scope.</div></div>";
    return result;
}
} // namespace ssprefs
