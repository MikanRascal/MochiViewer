// Serial CPU fixture: production navigation, escaping, scope and default semantics.
#include "ssnewuiprefscatalog.h"
#include "ssnewuiprefsview.h"
#include "ssnewuiprefscontrols.h"
#include <cassert>
#include <iostream>
#include <set>
using namespace ssprefs;
struct CommitFixture
{
    bool enabled = true;
    int value = 3, commits = 0, accountWrites = 0;
    bool getEnabled() const { return enabled; }
    int getValue() const { return value; }
    void setValue(int candidate) { value = std::clamp(candidate, 0, 10); }
    void onCommit() { ++commits; ++accountWrites; }
};
struct ToggleFixture
{
    bool enabled = true, value = true;
    int commits = 0;
    bool getEnabled() const { return enabled; }
    bool getToggleState() const { return value; }
    void onCommit() { value = !value; ++commits; }
};
int main()
{
    ToggleFixture button;
    assert(clickToBoolean(button, false));
    assert(!button.value && button.commits == 1);
    assert(clickToBoolean(button, false) && button.commits == 1);
    button.enabled = false;
    assert(!clickToBoolean(button, true) && !button.value && button.commits == 1);

    CommitFixture callback;
    int beforeCommits = 0;
    auto validate = [](int value) { return value <= 7; };
    auto beforeCommit = [&] { ++beforeCommits; };
    assert(!commitCandidate(callback, 9, validate, beforeCommit));
    assert(callback.value == 3 && callback.commits == 0 && beforeCommits == 0);
    callback.enabled = false;
    assert(!commitCandidate(callback, 5, validate, beforeCommit));
    assert(callback.value == 3 && callback.accountWrites == 0);
    callback.enabled = true;
    assert(commitCandidate(callback, 5, validate, beforeCommit));
    assert(callback.value == 5 && callback.commits == 1 && callback.accountWrites == 1 && beforeCommits == 1);
    assert(commitCandidate(callback, 3, validate, beforeCommit)); // row reset uses the same callback
    assert(callback.value == 3 && callback.commits == 2 && callback.accountWrites == 2);

    std::vector<State> states(std::size(kPlacements));
    std::set<std::string> keys, areas, groups;
    for (size_t i = 0; i < states.size(); ++i)
    {
        const auto& p = kPlacements[i];
        assert(*p.area && *p.group && (*p.name || *p.binding) && *p.owner);
        if (*p.binding) keys.insert(p.binding);
        areas.insert(p.area); groups.insert(std::string(p.area) + "/" + p.group);
        states[i].resettable = *p.binding && !isChrome(p);
        states[i].modified = states[i].resettable && std::string_view(p.scope) == "account";
    }
    // 1303 / 665: c957a4f44f dropped four About credit widgets; rt-plan-3 retired RenderVKProjStochastic + RenderVKRTShadowMerge.
    assert(states.size() >= 1303 && keys.size() >= 665 && areas.size() == 15);
    Filter f; f.area = kAreas[0];
    auto found = select(kPlacements, states, f);
    assert(!found.empty());
    for (auto i : found) assert(std::string_view(kPlacements[i].area) == kAreas[0]);
    f.query = "shadow";
    found = select(kPlacements, states, f); assert(!found.empty());
    for (auto i : found) assert(matches(kPlacements[i], states[i], "SHADOW"));
    f.area = "Interface";
    assert(select(kPlacements, states, f) == found); // search is universal
    f.query.clear(); f.changedOnly = true; f.scope = Scope::Account;
    found = select(kPlacements, states, f); assert(!found.empty());
    for (auto i : found) assert(std::string_view(kPlacements[i].scope) == "account" && states[i].modified);
    f.scope = Scope::Global; assert(select(kPlacements, states, f).empty());
    f.changedOnly = false; f.scope = Scope::Action; f.query = "cache";
    for (auto i : select(kPlacements, states, f)) assert(!*kPlacements[i].binding);
    assert(escape("<&\"'>") == "&lt;&amp;&quot;&#39;&gt;");
    bool addition = false;
    for (const auto& p : kPlacements)
    {
        if (std::string_view(p.name) == "SkyAutoAdjustLegacy") addition = true;
        if (std::string_view(p.binding) == "UISndRestart" || std::string_view(p.binding) == "FSFontSettingsFile" ||
            std::string_view(p.binding) == "RenderVKUpscaler") assert(!*p.restart);
        if (std::string_view(p.binding) == "RenderVKRayTracing" || std::string_view(p.binding) == "Language") assert(*p.restart);
    }
    assert(addition);
    std::set<std::string> covered;
    for (const auto* area : kAreas)
    {
        f = Filter(); f.area = area;
        auto ordered = select(kPlacements, states, f);
        assert(!ordered.empty());
        for (size_t start = 0; start < ordered.size(); start += 64)
        {
            const std::string markup = body(kPlacements, states, f, start, 64);
            assert(markup.find("pref-group") != std::string::npos);
            for (size_t position = start; position < std::min(start + 64, ordered.size()); ++position)
            {
                const size_t index = ordered[position];
                if (isChrome(kPlacements[index])) continue;
                assert(markup.find("id=\"pref-" + std::to_string(index) + "\"") != std::string::npos);
                covered.insert(std::to_string(index));
            }
        }
    }
    // Hidden placements (settings_layout.py graphics_tidy: a setting's second placement in a
    // Graphics tab, invisible XUI value holders) are not listed; layout checks their reachability.
    size_t chrome = 0, hidden = 0;
    for (const auto& p : kPlacements) if (isChrome(p)) ++chrome; else if (p.hidden) ++hidden;
    assert(hidden == 14);   // + the camera position window's four spinners beside their sliders, UI sounds' second typing and teleport switches
    assert(covered.size() + chrome + hidden == states.size());
    int cameraResets = 0, privacyChecks = 0;
    for (const auto& p : kPlacements)
    {
        if (std::string_view(p.name) == "reset_offset_rear") { assert(p.occurrence == cameraResets); ++cameraResets; }
        if (std::string_view(p.name) == "privatelookat") { assert(p.occurrence == privacyChecks); ++privacyChecks; }
        assert(std::string_view(p.label) != "log_in_to_change");
    }
    assert(cameraResets == 2 && privacyChecks == 2);
    State privateValue; privateValue.value = "private synthetic value";
    assert(!matches(kPlacements[0], privateValue, privateValue.value));

    // A listed placement by its setting.
    auto at = [&](std::string_view binding) {
        for (size_t i = 0; i < std::size(kPlacements); ++i)
            if (kPlacements[i].binding == binding && !kPlacements[i].hidden) return i;
        assert(false); return size_t(0); };
    // The Alerts tab keeps the classic headings, in the classic order (it was one unheaded card of 70 rows).
    {
        Filter alerts; alerts.area = "Chat and people"; alerts.tab = "Alerts";
        std::vector<std::string> order;
        for (auto i : select(kPlacements, states, alerts))
            if (order.empty() || order.back() != kPlacements[i].group) order.push_back(kPlacements[i].group);
        assert(order.size() >= 6 && order.front() == "New messages");
        assert(std::find(order.begin(), order.end(), "Keyword alerts") != order.end());
        assert(std::set<std::string>(order.begin(), order.end()).size() == order.size());   // each heading once
    }
    // NO ROW WITHOUT A LABEL (owner 2026-11-28, Alerts): a classic grid's checkboxes carry a blank
    // label (" "), their names live in the grid's headings. A blank live label never replaces the
    // catalog's, and every listed placement has a label of its own.
    {
        State blank; blank.available = blank.enabled = true; blank.label = "  ";
        for (size_t i = 0; i < std::size(kPlacements); ++i)
        {
            const auto& p = kPlacements[i];
            if (p.hidden || isChrome(p) || std::string_view(p.kind) == "text") continue;
            const std::string label = rowLabel(p, blank);
            if (label.find_first_not_of(" \t") == std::string::npos) { std::cerr << "row without a label: " << p.file << " " << p.name << "\n"; assert(false); }
        }
        const size_t flash = at("NotificationFriendIMFlashConversation");
        assert(row(flash, kPlacements[flash], blank, false).find(">" + escape(kPlacements[flash].label) + "<") != std::string::npos);
    }
    // DECISION 8, TABLE 8.1: eleven sections in sentence case with "and", then four pages; the long
    // tabs split; settings where the table puts them.
    {
        const std::vector<std::string> sections = {"Graphics", "Sound and voice", "Chat and people", "Camera and movement", "Controls", "Combat", "VR",
            "Privacy and safety", "Building and uploads", "Interface", "Network and updates", "Performance", "Debug settings", "Report a problem", "About Slipstream"};
        assert(std::vector<std::string>(std::begin(kAreas), std::end(kAreas)) == sections);
        const auto tabsOf = [&](const char* area) { std::vector<std::string> out; for (const auto& p : kPlacements) if (area == std::string_view(p.area) && !isChrome(p) && std::find(out.begin(), out.end(), p.tab) == out.end()) out.push_back(p.tab); return out; };
        assert((tabsOf("Camera and movement") == std::vector<std::string>{"Camera", "Mouse and clicks", "Movement", "Camera position"}));   // board 10f
        assert((tabsOf("Chat and people") == std::vector<std::string>{"Conversations", "Chat bar", "Alerts", "Groups", "Images", "Commands", "Away and replies"}));   // board 10
        assert((tabsOf("Sound and voice") == std::vector<std::string>{"Sound", "Voice", "UI sounds", "Spatial audio"}));   // board 10d
        assert((tabsOf("Graphics") == std::vector<std::string>{"Rendering", "Display", "Avatars", "Effects", "World detail"}));   // board 10b
        assert(tabsOf("Combat").size() == 1 && tabsOf("VR").size() == 1);
        const auto where = [&](std::string_view key) { for (const auto& p : kPlacements) if (!p.hidden && (p.binding == key || ("@" + std::string(p.name)) == key) && std::string_view(p.owner) != "performance") return std::string(p.area) + "/" + p.tab + "/" + p.group; return std::string(); };
        assert(where("@single_click_action_combo") == "Camera and movement/Mouse and clicks/Clicking in the world");
        assert(where("@double_click_action_combo") == "Camera and movement/Mouse and clicks/Clicking in the world");
        assert(where("NameTagShowUsernames") == "Interface/Name tags/Name tags" && where("RenderNameShowSelf") == "Interface/Name tags/Name tags");
        assert(where("AFKTimeout") == "Chat and people/Away and replies/Away" && where("DoNotDisturbModeResponse").find("Chat and people/Away and replies/") == 0);
        assert(where("FSDoubleTapADS").find("Combat/Combat/") == 0 && where("SlipstreamVRSmoothTurn").find("VR/VR/") == 0);
        assert(where("RestrainedLove") == "Privacy and safety/Privacy/RLVa" && where("UIScaleFactor").find("Interface/") == 0);
        assert(where("UISmoothScroll").find("Camera") == std::string::npos && where("SlipstreamTPSCamera").find("Camera and movement/Camera/") == 0);
        assert(where("LetterKeysFocusChatBar") == "Controls/Keyboard/Keyboard" && where("@controls_list").find("Controls/Key bindings/") == 0);
        assert(where("@usage_statistics_enabled") == "Report a problem/Usage statistics/Usage statistics");
        size_t longest = 0;
        for (const auto* area : kAreas) for (const auto& tab : tabsOf(area))
        {
            size_t rows = 0;
            // (Alerts' New messages is one table: a row per conversation type, not 23 rows.)
            for (const auto& p : kPlacements) if (!p.hidden && !isChrome(p) && area == std::string_view(p.area) && tab == p.tab && !*p.feature && !*p.actionOwner && std::string_view(p.group) != "New messages") ++rows;
            if (std::string_view(area) != "Performance" && tab != "UI sounds" && tab != "Commands") longest = std::max(longest, rows);
        }
        assert(longest <= 48);   // "a tab of more than about 40 rows is split" (Conversations: 46 with its Colours card)
        for (const auto& p : kPlacements)
            if (!isChrome(p)) assert(std::string_view(p.group).find(" & ") == std::string_view::npos && std::string_view(p.tab).find(" & ") == std::string_view::npos);
    }
    // ROWS IN THE KIT'S CONTROLS (decision 8, boards 10 to 10f).
    {
        assert(bareLabel("Spell checking...") == "Spell checking" && actionText("Spell checking...") == "Spell checking\xe2\x80\xa6");
        assert(actionText("Clear history") == "Clear history" && actionText("Reset destination folder for image uploads") == "Reset" && actionText("Import a skin from another viewer and its layout...") == "Import\xe2\x80\xa6");
        assert(costText(2.14) == "2.1 ms" && costText(0.04) == "<0.1 ms" && costText(0.1) == "0.1 ms");
        const auto named = [&](std::string_view name) { for (size_t i = 0; i < std::size(kPlacements); ++i) if (kPlacements[i].name == name && !kPlacements[i].hidden) return i; assert(false); return size_t(0); };
        const auto bound = [&](std::string_view key) { for (size_t i = 0; i < std::size(kPlacements); ++i) if (kPlacements[i].binding == key && !kPlacements[i].hidden && std::string_view(kPlacements[i].owner) != "performance") return i; assert(false); return size_t(0); };
        assert(destructive(kPlacements[named("delete_transcripts")]) && destructive(kPlacements[named("clear_log")]) && !destructive(kPlacements[named("spellcheck_showgui")]));
        State on; on.available = on.enabled = true; on.resettable = true;
        // A switch: the kit's toggle, its label, no reset until changed; changed, a dot that is the reset arrow, named by the default.
        const size_t typing = bound("FSShowTypingStateInNameTag");
        on.checked = false; on.value = "false"; on.defaultValue = "true";
        std::string markup = row(typing, kPlacements[typing], on, false);
        assert(markup.find("class=\"btn pref-toggle toggle\"") != std::string::npos && markup.find("class=\"chg\"") == std::string::npos);
        on.modified = true; markup = row(typing, kPlacements[typing], on, false);
        assert(markup.find("class=\"chg\"") != std::string::npos && markup.find("reset(" + std::to_string(typing) + ")") != std::string::npos && markup.find("title=\"Reset to On\"") != std::string::npos);
        // A dropdown names its default by its choice.
        const size_t font = bound("ChatFontSize");
        State sizes = on; sizes.value = "2"; sizes.defaultValue = "1"; sizes.choices = {{"Small", true, false, -1, "0"}, {"Medium", true, false, -1, "1"}, {"Large", true, true, -1, "2"}, {"Huge", true, false, -1, "3"}, {"Huger", true, false, -1, "4"}};
        markup = row(font, kPlacements[font], sizes, false);
        assert(markup.find("<select") != std::string::npos && markup.find("title=\"Reset to Medium\"") != std::string::npos);
        // Two to four short words: a segmented control, each part choose(row, index).
        State styles = on; styles.modified = false; styles.choices = {{"Plain", true, false, -1, "0"}, {"Bold", true, true, -1, "1"}, {"Italic", true, false, -1, "2"}};
        const size_t mod = bound("FSModNameStyle");
        assert(segmented(kPlacements[mod], styles) && !segmented(kPlacements[font], sizes));
        markup = row(mod, kPlacements[mod], styles, false);
        assert(markup.find("class=\"segmented") != std::string::npos && markup.find("choose(" + std::to_string(mod) + ", 1)") != std::string::npos && markup.find("<select") == std::string::npos);
        // An action: its name, then its button; one that destroys, in the bad colour.
        State act; act.available = act.enabled = true;
        markup = row(named("spellcheck_showgui"), kPlacements[named("spellcheck_showgui")], act, false);
        assert(markup.find(">Spell checking<") != std::string::npos && markup.find(">Spell checking\xe2\x80\xa6<") != std::string::npos);
        markup = row(named("delete_transcripts"), kPlacements[named("delete_transcripts")], act, false, ssprefs::button("Clear log\xe2\x80\xa6", "action(1)", true, "tb bad"));
        assert(markup.find("tb bad") != std::string::npos && markup.find(">Saved conversations<") != std::string::npos);
        // A colour is its swatch.
        State colour; colour.available = colour.enabled = true; colour.value = "#e2a6ff";
        const size_t me = named("user");
        markup = row(me, kPlacements[me], colour, false);
        assert(markup.find("class=\"swatch\"") != std::string::npos && markup.find("background-color: #e2a6ff") != std::string::npos);
        // An account setting says so on its second line; a spinner is a stepper.
        State account = on; account.modified = false; account.value = "3";
        const size_t save = bound("KeepConversationLogTranscripts");
        assert(row(save, kPlacements[save], account, false).find(">This account only<") != std::string::npos);
        const size_t snooze = bound("GroupSnoozeTime");
        account.minimum = 0; account.maximum = 100; account.increment = 1;
        markup = row(snooze, kPlacements[snooze], account, false);
        assert(markup.find("step(" + std::to_string(snooze) + ", -1)") != std::string::npos && markup.find("step(" + std::to_string(snooze) + ", 1)") != std::string::npos);
    }
    {
        // #703 controls pass: which control a row is (ssnewuiprefscontrols.h), the owner's "Weather quality
        // being a slider from Automatic to High to Low feels odd".
        assert(stopKind("Automatic") == Stop::Automatic && stopKind("Automatic (recommended)") == Stop::Automatic && stopKind("Same as rays per light") == Stop::Automatic);
        assert(stopKind("Off") == Stop::Off && stopKind("Off (native)") == Stop::Off && stopKind("None") == Stop::Off && stopKind("No log or transcripts") == Stop::Off);
        assert(stopKind("Normals only") == Stop::Plain && stopKind("Low") == Stop::Plain && stopKind("Nobody") == Stop::Plain && stopKind("Auto-accepted items only") == Stop::Plain);
        assert(ladderRank("Low") == 1 && ladderRank("Medium (0.5 m)") == 2 && ladderRank("High") == 3 && ladderRank("Ultra") == 4 && ladderRank("Half") == 0);
        assert(offLadderWord("Mid") && offLadderWord("Moderate") && offLadderWord("Max") && !offLadderWord("Maximum") && !offLadderWord("Medium"));
        const auto bound = [&](std::string_view key) { for (size_t i = 0; i < std::size(kPlacements); ++i) if (kPlacements[i].binding == key && !kPlacements[i].hidden && std::string_view(kPlacements[i].owner) != "performance") return i; assert(false); return size_t(0); };
        const auto labels = [](const std::vector<Choice>& c) { std::string out; for (const auto& x : c) out += (out.empty() ? "" : "|") + x.label; return out; };
        const auto tokens = [](const std::vector<Choice>& c) { std::string out; for (const auto& x : c) out += (out.empty() ? "" : ",") + std::to_string(x.token); return out; };
        State live; live.available = live.enabled = true;
        // Weather quality: Automatic first, then Low -> High, as a segmented control; each part gives the
        // original control its own index back.
        const size_t weather = bound("RenderVKWeatherVramTier");
        State w = live; w.value = "2"; w.choices = {{"Automatic", true, false, -1, "0"}, {"High", true, false, -1, "1"}, {"Low", true, true, -1, "2"}};
        auto shown = presentChoices(kPlacements[weather], w);
        assert(labels(shown) == "Automatic|Low|High" && tokens(shown) == "0,2,1");
        assert(controlKind(kPlacements[weather], shown) == ControlKind::Segmented);
        std::string markup = row(weather, kPlacements[weather], w, false);
        assert(markup.find("type=\"range\"") == std::string::npos && markup.find("class=\"segmented") != std::string::npos);
        assert(markup.find("choose(" + std::to_string(weather) + ", 2)\"><span>Low<") != std::string::npos);
        assert(markup.find("btn seg on\"") != std::string::npos);
        // Maximum video memory: Automatic and nine sizes -- a dropdown, Automatic first; never a slider.
        const size_t vram = bound("RenderMaxVideoMemoryMB");
        State v = live; v.choices = {{"Automatic", true, true, -1, "0"}};
        for (int gb : {2, 3, 4, 6, 8, 12, 16, 24, 32}) v.choices.push_back({std::to_string(gb) + " GB", true, false, -1, std::to_string(gb * 1024)});
        shown = presentChoices(kPlacements[vram], v);
        assert(shown.front().label == "Automatic" && controlKind(kPlacements[vram], shown) == ControlKind::Select);
        markup = row(vram, kPlacements[vram], v, false);
        assert(markup.find("<select") != std::string::npos && markup.find("type=\"range\"") == std::string::npos);
        // Anisotropic filtering: Off (not "Disabled"), 2x to 16x -- five choices with Off, a dropdown.
        const size_t aniso = bound("RenderAnisotropicLevel");
        State a = live; a.choices = {{"Disabled", true, false, -1, "0"}, {"2x", true, false, -1, "2"}, {"4x", true, true, -1, "4"}, {"8x", true, false, -1, "8"}, {"16x", true, false, -1, "16"}};
        shown = presentChoices(kPlacements[aniso], a);
        assert(labels(shown) == "Off|2x|4x|8x|16x" && controlKind(kPlacements[aniso], shown) == ControlKind::Select);
        // Maximum texture resolution: an ordered range of sizes, a slider, in pixels.
        const size_t texres = bound("RenderMaxTextureResolution");
        State t = live; t.choices = {{"512", true, false, -1, "512"}, {"1024", true, false, -1, "1024"}, {"2048", true, true, -1, "2048"}};
        shown = presentChoices(kPlacements[texres], t);
        assert(labels(shown) == "512 px|1024 px|2048 px" && controlKind(kPlacements[texres], shown) == ControlKind::Slider);
        assert(numericCaption(kPlacements[texres], t) == "2048 px");
        // A reversed list reads low -> high: RT shadow resolution Quarter .. Full; the slider gives back the source index.
        const size_t mask = bound("RenderVKRTShadowMaskScale");
        State m = live; m.choices = {{"Full", true, false, -1, "1.0"}, {"Three quarter", true, false, -1, "0.75"}, {"Half", true, true, -1, "0.5"}, {"Quarter", true, false, -1, "0.25"}};
        shown = presentChoices(kPlacements[mask], m);
        assert(labels(shown) == "Quarter|Half|Three quarters|Full" && tokens(shown) == "3,2,1,0");
        markup = row(mask, kPlacements[mask], m, false);
        assert(markup.find("type=\"range\"") != std::string::npos && markup.find("value=\"1\"") != std::string::npos && markup.find("stop(" + std::to_string(mask) + ", ev.value, '3,2,1,0')") != std::string::npos);
        assert(numericCaption(kPlacements[mask], m) == "Half");
        // A feature's level (Global illumination): its Off is the head's switch, so the level is Low .. High.
        const size_t gi = bound("RenderVKGI");
        State g = live; g.choices = {{"Off", true, false, -1, "0"}, {"Low", true, false, -1, "1"}, {"Medium", true, true, -1, "2"}, {"High", true, false, -1, "3"}};
        assert(controlKind(kPlacements[gi], presentChoices(kPlacements[gi], g)) == ControlKind::Segmented);   // with its Off (search, Changed)
        g.choices = levelChoices(g.choices);
        shown = presentChoices(kPlacements[gi], g);
        assert(labels(shown) == "Low|Medium|High" && tokens(shown) == "1,2,3" && controlKind(kPlacements[gi], shown) == ControlKind::Slider);
        // Two states that are not on and off: a segmented control, never a switch.
        const size_t style = bound("RenderVKAOStandard");
        State s = live; s.checked = true; s.value = "true";
        markup = row(style, kPlacements[style], s, false);
        assert(markup.find("class=\"segmented") != std::string::npos && markup.find("pref-toggle") == std::string::npos);
        assert(markup.find(">Classic<") != std::string::npos && markup.find(">Standard<") != std::string::npos && markup.find("toggle(" + std::to_string(style) + ")") != std::string::npos);
        // A limit whose 0 is "No limit": a switch, the slider only while it is on and never down to 0.
        const size_t fps = bound("RenderFPSLimit");
        State f = live; f.value = "0"; f.minimum = 0; f.maximum = 240; f.increment = 1;
        markup = row(fps, kPlacements[fps], f, false);
        assert(markup.find("type=\"range\"") == std::string::npos && markup.find("zeroToggle(" + std::to_string(fps) + ")") != std::string::npos && markup.find("toggle on") == std::string::npos);
        f.value = "60"; markup = row(fps, kPlacements[fps], f, false);
        assert(markup.find("type=\"range\"") != std::string::npos && markup.find("min=\"1\"") != std::string::npos && markup.find("toggle on") != std::string::npos && markup.find(">60 FPS<") != std::string::npos);
        // Every list in the catalog, as Settings shows it, keeps the rules.
        size_t lists = 0, sliders = 0;
        for (const auto& source : kChoiceSources)
        {
            const Placement* placement = nullptr;
            for (const auto& p : kPlacements) if (presentationId(p) == source.setting && listKind(p)) { placement = &p; break; }
            assert(placement);
            State st = live;
            const auto names = splitList(source.labels), values = splitList(source.values);
            for (size_t i = 0; i < names.size(); ++i) st.choices.push_back({names[i], true, i == 0, -1, i < values.size() ? values[i] : ""});
            const auto view = presentChoices(*placement, st);
            const auto kind = controlKind(*placement, view);
            ++lists;
            bool plainSeen = false; int lastRank = 0;
            for (const auto& c : view)
            {
                if (c.label.empty() || offLadderWord(c.label)) { std::cerr << source.setting << ": choice \"" << c.label << "\"\n"; assert(false); }
                // A setting's name never reads as a choice ("FSR Custom (RenderVKRenderScale)").
                if (c.label.find("RenderVK") != std::string::npos || c.label.find("Render") == 0) { std::cerr << source.setting << ": " << c.label << "\n"; assert(false); }
                const bool special = stopKind(c.label) != Stop::Plain;
                if (special && plainSeen) { std::cerr << source.setting << ": " << c.label << " stands after the range\n"; assert(false); }
                plainSeen = plainSeen || !special;
                if (const int rank = ladderRank(c.label)) { if (rank < lastRank) { std::cerr << source.setting << ": ladder out of order\n"; assert(false); } lastRank = rank; }
            }
            if (kind == ControlKind::Slider)
            {
                ++sliders;
                assert(view.size() >= 3);
                for (const auto& c : view) if (stopKind(c.label) != Stop::Plain) { std::cerr << source.setting << ": slider stop " << c.label << "\n"; assert(false); }
            }
        }
        assert(lists > 80 && sliders > 10);
        // The tables name real choices (the generator checks the same against the classic files).
        for (const auto& z : kZeroOff) assert(z.on > 0);
        std::cout << "Controls: " << lists << " lists (" << sliders << " sliders) keep the slider and order rules; ";
    }
    {
        // r4 tooltips: every Settings row's tip is the kit tip card (title, what, low ‹ › high, a cost line),
        // not a plain title attribute; the card finds its row by the row's id.
        const auto bound = [&](std::string_view key) { for (size_t i = 0; i < std::size(kPlacements); ++i) if (kPlacements[i].binding == key && !kPlacements[i].hidden && std::string_view(kPlacements[i].area) != "Performance") return i; assert(false); return size_t(0); };
        assert(tipRow("pref-12") == 12 && tipRow("feature-head-7") == 7);
        assert(tipRow("feature-7") == -1 && tipRow("act-3") == -1 && tipRow("pref-") == -1 && tipRow("pref-x2") == -1 && tipRow("") == -1);
        const size_t far = bound("RenderFarClip");
        const Placement& fp = kPlacements[far];
        assert(fp.tipOwn && *fp.tooltip && *fp.tipLow && *fp.tipHigh);
        State live; live.available = live.enabled = true; live.tooltip = "A long classic tooltip the classic panel keeps.";
        TipCard card = tipCard(fp, live, "Draw distance");
        assert(card.title == "Draw distance" && card.what == fp.tooltip && card.low == fp.tipLow && card.high == fp.tipHigh && card.cost == fp.tipCost);
        // A row the Settings text does not cover keeps its classic tip (the live one first).
        Placement plain = fp; plain.tipOwn = false; plain.tooltip = "Catalog tip"; plain.tipLow = plain.tipHigh = plain.tipCost = "";
        assert(tipCard(plain, live, "X").what == live.tooltip);
        live.tooltip.clear();
        assert(tipCard(plain, live, "X").what == "Catalog tip");
        plain.tooltip = "";
        assert(tipCard(plain, live, "X").title.empty());   // nothing to say: no card
        // A restart setting says so on the card's own muted line.
        const size_t language = bound("Language");
        assert(std::string(kPlacements[language].tipCost).find("restart") != std::string::npos);
        // The row carries no title attribute: the native tooltip would cover the card.
        State on; on.available = on.enabled = true; on.tooltip = "Classic";
        const std::string markup = row(far, fp, on, false);
        assert(markup.find("title=\"Classic\"") == std::string::npos && markup.find("title=\"" + std::string(fp.tooltip)) == std::string::npos);
        // Placed under the row, or over it where the window ends; inside the window; never over the row.
        for (float rowTop : {40.f, 300.f, 560.f})
        {
            const TipPlace t = tipPlace(200.f, rowTop, 600.f, 32.f, 900.f, 640.f, 90.f);
            assert(t.top >= rowTop + 32.f || t.top + 90.f <= rowTop);
            assert(t.left >= 8.f && t.left + t.width <= 900.f - 8.f && t.width == 300.f);
            assert(t.top >= 8.f && t.top + 90.f <= 640.f - 8.f);
        }
        assert(tipPlace(200.f, 40.f, 600.f, 32.f, 900.f, 640.f, 90.f).top == 76.f);   // room below: below
        assert(tipPlace(200.f, 560.f, 600.f, 32.f, 900.f, 640.f, 90.f).top == 466.f); // window ends: above
        assert(tipPlace(0.f, 40.f, 180.f, 32.f, 180.f, 640.f, 90.f).width == 164.f);  // a narrow window: narrower card
        std::cout << "Tip cards: row ids, own text over classic, restart line, no row title, placement; ";
    }
    {
        // stage 3: one row description (describe), drawn by rowMarkup and, kind by kind, by the bound templates
        size_t switches = 0, zeros = 0;
        for (size_t i = 0; i < std::size(kPlacements); ++i)
        {
            const Placement& p = kPlacements[i];
            State st; st.available = st.enabled = true; st.value = "0"; st.label = p.label;
            const std::string_view kind(p.kind);
            if (kind == "check_box" && !switchChoice(p))
            {
                const Row r = describe(i, p, st, false);
                assert(r.kind == RowKind::Switch && r.onCallback == "toggle" && r.usable && r.classes.find(" off") == std::string::npos);
                st.enabled = false;
                assert(describe(i, p, st, false).classes.find(" off") != std::string::npos && !describe(i, p, st, false).usable);
                ++switches;
            }
            else if (zeroOff(p) && kind != "check_box" && kind != "button" && kind != "panel" && kind != "color_swatch" && !switchChoice(p))
            {
                st.increment = 0.5f; st.minimum = 0.f; st.maximum = 8.f;
                assert(describe(i, p, st, false).kind == RowKind::ZeroOff && !describe(i, p, st, false).on);   // 0: No limit, the switch off
                st.value = "3";
                const Row r = describe(i, p, st, false);
                assert(r.on && r.minimum == 0.5 && r.value == 3.0 && r.onCallback == "zeroToggle");             // on: its slider from one step up
                ++zeros;
            }
            if (kind == "text")
            {
                st.value.clear();
                assert(describe(i, p, st, false).kind == RowKind::Hidden);   // an output text left empty is no line
                st.value = "Sent";
                assert(describe(i, p, st, false).kind == RowKind::Note && describe(i, p, st, false).text == "Sent");
            }
        }
        assert(switches > 100 && zeros > 0);
        // a two-state pair, bound: each part asks for its own state (toggle(i, part)), its selection read from the row
        for (size_t i = 0; i < std::size(kPlacements); ++i)
            if (switchChoice(kPlacements[i]))
            {
                State st; st.available = st.enabled = st.checked = true; st.value = "1"; st.label = kPlacements[i].label;
                RowSlots slots;
                std::string bound;
                {
                    CollectRows collect(slots);
                    bound = row(i, kPlacements[i], st, false);
                }
                const std::string n = std::to_string(i);
                assert(bound.find("toggle(" + n + ", 0)") != std::string::npos && bound.find("toggle(" + n + ", 1)") != std::string::npos);
                assert(bound.find("data-class-on=\"!rows[0].on\"") != std::string::npos && row(i, kPlacements[i], st, false).find("toggle(" + n + ", ") == std::string::npos);
                break;
            }
        // every framed row of a collected page takes a slot and its frame reads it, whether its control is bound or not
        for (size_t i = 0; i < std::size(kPlacements); ++i)
        {
            const Placement& p = kPlacements[i];
            State st; st.available = st.enabled = true; st.value = "1"; st.label = p.label; st.resettable = st.modified = true; st.defaultValue = "0";
            const Row described = describe(i, p, st, false);
            if (described.kind == RowKind::Hidden || described.kind == RowKind::Note || boundKind(described.kind))
                continue;
            RowSlots slots;
            std::string framed;
            {
                CollectRows collect(slots);
                framed = row(i, p, st, true, "", "", "", "level");
            }
            assert(slots.rows.size() == 1 && slots.rows[0].match && slots.rows[0].reset && slots.rows[0].extra == "level");
            assert(framed.find("data-rml=\"rows[0].label\"") != std::string::npos && framed.find("data-if=\"rows[0].reset\"") != std::string::npos);
            assert(framed.find("class=\"srow level\"") != std::string::npos || framed.find("class=\"srow wide level\"") != std::string::npos);
            assert(row(i, p, st, true).find("rows[") == std::string::npos);
            break;
        }
        // a bound kind inside a page build reads rows[slot] (the slot it was drawn at), outside one it is literal
        for (size_t i = 0; i < std::size(kPlacements); ++i)
            if (std::string_view(kPlacements[i].kind) == "check_box" && !switchChoice(kPlacements[i]))
            {
                State st; st.available = st.enabled = st.checked = true; st.value = "1"; st.label = kPlacements[i].label;
                const std::string literal = row(i, kPlacements[i], st, false);
                assert(literal.find("toggle on") != std::string::npos && literal.find("rows[") == std::string::npos);
                RowSlots slots;
                std::string bound;
                {
                    CollectRows collect(slots);
                    row(i, kPlacements[i], st, false);
                    bound = row(i, kPlacements[i], st, false);
                }
                assert(slots.rows.size() == 2 && slots.rows[1].on && slots.rows[1].index == i);
                assert(bound.find("data-class-on=\"rows[1].on\"") != std::string::npos && bound.find("toggle on") == std::string::npos);
                assert(bound.find("data-event-click=\"toggle(" + std::to_string(i) + ")\"") != std::string::npos);
                assert(rowSlots() == nullptr);
                break;
            }
        // each other bound kind: inside a collector its markup reads rows[slot] and the row is collected, outside it is literal
        auto boundKindReads = [](Row r, const char* needle)
        {
            r.index = 7; r.usable = true;
            const std::string literal = rowMarkup(r);
            RowSlots slots;
            std::string bound;
            {
                CollectRows collect(slots);
                bound = rowMarkup(r);
            }
            assert(literal.find("rows[") == std::string::npos);
            assert(slots.rows.size() == 1 && slots.rows[0].index == 7 && bound.find("rows[0].") != std::string::npos && bound.find(needle) != std::string::npos);
            assert(bound.find("data-event-click=\"") != std::string::npos || bound.find("data-event-change=\"") != std::string::npos);
            assert(rowSlots() == nullptr);
        };
        { Row r; r.kind = RowKind::Swatch; r.text = "#336699"; boundKindReads(r, "data-attr-style=\"rows[0].text == ''"); }
        { Row r; r.kind = RowKind::ZeroOff; r.on = true; r.onCallback = "zeroToggle"; r.sliderCallback = "edit(7, ev.value)"; boundKindReads(r, "data-attr-value=\"rows[0].value\""); }
        // a bound slider's bounds and step are its markup, only its value is bound: a value applied before a bound step
        // or bound in the same update is rounded or clamped by the old ones and stays there (the Sound mixer at full)
        for (RowKind k : { RowKind::Slider, RowKind::ZeroOff })
        {
            Row r; r.kind = k; r.index = 7; r.on = true; r.usable = true; r.minimum = 0; r.maximum = 1; r.step = 0.025; r.value = 0.5;
            r.sliderCallback = "edit(7, ev.value)";
            RowSlots slots;
            std::string bound;
            { CollectRows collect(slots); bound = rowMarkup(r); }
            assert(bound.find("data-attr-min") == std::string::npos && bound.find("data-attr-max") == std::string::npos && bound.find("data-attr-step") == std::string::npos);
            assert(bound.find(" max=\"1\" step=\"0.025\"") != std::string::npos && bound.find("data-attr-value=\"rows[0].value\"") != std::string::npos);
            assert(bound.find(" value=\"") == std::string::npos);   // (the value is the binding's alone: in the markup, every move would rebuild the rows)
        }
        { Row r; r.kind = RowKind::Stepper; r.buttons = { { "-", "step(7, -1)", "stepbtn", true }, { "+", "step(7, 1)", "stepbtn", true } }; boundKindReads(r, "data-attrif-disabled=\"!rows[0].moreOk\""); }
        { Row r; r.kind = RowKind::Segmented; r.choices = { { "Low", 1, false, true }, { "High", 2, true, true } }; boundKindReads(r, "data-for=\"c : rows[0].choices\""); }
        { Row r; r.kind = RowKind::Slider; r.sliderCallback = "stop(7, ev.value, '1,2')"; boundKindReads(r, "data-attr-value=\"rows[0].value\""); }
        for (RowKind k : { RowKind::Action, RowKind::Open, RowKind::Texture })
        { Row r; r.kind = k; r.buttons = { { "Go", "action(7)", "tb", true } }; boundKindReads(r, "data-attrif-disabled=\"!rows[0].usable\""); }
        for (RowKind k : { RowKind::Drop, RowKind::TextRead })
        {   // (no event: the words are the whole control)
            Row r; r.kind = k; r.index = 7; r.text = "words"; r.usable = true;
            const std::string literal = rowMarkup(r);
            RowSlots slots;
            std::string bound;
            { CollectRows collect(slots); bound = rowMarkup(r); }
            assert(literal.find("rows[") == std::string::npos && literal.find("words") != std::string::npos);
            assert(slots.rows.size() == 1 && slots.rows[0].index == 7 && bound.find("{{ rows[0].text }}") != std::string::npos && bound.find("words") == std::string::npos);
        }
        std::cout << "Rows described: " << switches << " switches, " << zeros << " zero-off; ";
    }
    std::cout << "Preferences CPU: " << states.size() << " placements, " << keys.size() << " keys, " << areas.size() << " areas, " << groups.size() << " groups PASS\n";
}
