#include "llviewerprecompiledheaders.h"
#include "ssnewuisettingspanels.h"
#include "llcontrol.h"
#include "llf32uictrl.h"
#include "llholdbacks.h"
#include "ssnewuimetrics.h"
#include "ssnewuiprefsadapter.h"
#include "ssnewuiprefscatalog.h"
#include "ssnewuisettingsdom.h"
#include "ssnewuisettingsretained.h"
#include "ssnewuigraphelement.h"
#include "llvkhitch.h"
#include "ssnewuisettingsview.h"
#include "ssnewuisettingsranges.h"
#include "ssnewuiwindow.h"
#include "llsdserialize.h"
#include "llsdutil.h"
#include "lltimer.h"
#include "llviewercontrol.h"
#include "slbackgroundpause.h"   // the Performance page's "Paused (not focused)"
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <RmlUi/Core/Event.h>
#include <array>
#include <limits>

struct SSNewUISettingsPanels::Impl
{
    sssettings::ReadonlyText readonlyText;
    sssettings::CallbackGate callbacks;
    SSNewUIWindow* window = nullptr;
    SSNewUIPrefsSession* session = nullptr;
    std::function<void()> refresh;
    Rml::ElementDocument* document = nullptr;
    std::string area, monitor;
    std::map<std::string, std::string> cache;
    sssettings::DebugIndex index;
    std::vector<LLControlVariablePtr> variables;
    std::string selection;
    bool refilter = true, forceValue = true, paused = false, treeOpen = false, treeDirty = true;
    bool holdsShown = false;   // the hold-back alert / list are on screen
    bool bgPaused = false;     // rendering is paused in the background (slbackgroundpause.h)
    std::map<std::string, sssettings::Scale> scales;
    std::map<std::string, ssmetrics::Series> held;
    std::map<std::string, ssmetrics::Reading> heldReadings;
    double heldAt = 0, nextText = 0;
    std::set<std::string> expanded;
    sssettings::DescriptionFolds folds;   // Debug: the descriptions the user opened (Show more)
    std::vector<sssettings::TreeNode> treeRows;
    size_t treeFirst = 0;
    double lastNow = 0, nextTreeOrder = 0;
    // Lookups cached, unchanged writes skipped before any lookup (ssnewuisettingsretained.h).
    sssettings::RetainedDom dom;
    Rml::Element* element(const std::string& id) { return dom.document == document ? dom.element(id) : nullptr; }
    bool property(const std::string& id, const std::string& key, const std::string& value)
    {
        return dom.document == document && dom.property(id, key, value);
    }
    bool text(const std::string& id, const std::string& value)
    {
        return dom.document == document && dom.text(id, value);
    }
    static void attribute(Rml::Element* e, const char* name, const std::string& value)
    {
        if (e->GetAttribute<Rml::String>(name, "") != value)
            e->SetAttribute(name, value);
    }
    bool editing(const std::string& id)
    {
        for (auto* e = document->GetContext()->GetFocusElement(); e; e = e->GetParentNode())
            if (e->GetId() == id)
                return true;
        return false;
    }
    void value(const std::string& id, const std::string& val)
    {
        auto* input = dynamic_cast<Rml::ElementFormControl*>(element(id));
        if (input && (forceValue || !editing(id)) && input->GetValue() != val)
            input->SetValue(val);
    }
    void check(const std::string& id, bool on)
    {
        if (auto* e = element(id); e && e->HasAttribute("checked") != on)
        {
            if (on)
                e->SetAttribute("checked", true);
            else
                e->RemoveAttribute("checked");
        }
    }
    void display(const std::string& id, bool on, const std::string& mode = "block")
    {
        property(id, "display", on ? mode : "none");
    }
    const ssprefs::Placement* placement(const std::string& owner, const std::string& name)
    {
        for (const auto& p : ssprefs::kPlacements)
            if (owner == p.owner && name == p.name)
                return &p;
        return nullptr;
    }
    LLControlVariable* selected()
    {
        if (index.matches.empty() || index.selected >= index.matches.size())
            return nullptr;
        const size_t at = index.matches[index.selected];
        if (at >= variables.size() || variables[at]->isHiddenFromSettingsEditor())
            return nullptr;
        return variables[at].get();
    }
    void buildIndex()
    {
        if (!variables.empty())
            return;
        struct Collect final : LLControlGroup::ApplyFunctor
        {
            Impl* owner;
            std::string scope;
            Collect(Impl* o, std::string s)
                : owner(o)
                , scope(std::move(s))
            {
            }
            void apply(const std::string& name, LLControlVariable* ctrl) override
            {
                if (ctrl->isHiddenFromSettingsEditor())
                    return;
                owner->variables.emplace_back(ctrl);
                owner->index.keys.push_back({ name, ctrl->getComment(), scope,
                    LLControlGroup::typeEnumToString(ctrl->type()), ssprefs::fold(name + " " + ctrl->getComment()),
                    owner->variables.size() - 1, !ctrl->isDefault() });
            }
        };
        for (auto pair : { std::pair<LLControlGroup*, std::string> { &gSavedSettings, "base" },
                 { &gSavedPerAccountSettings, "account" }, { &gSkinSettings, "skin" } })
        {
            Collect collect(this, pair.second);
            pair.first->applyToAll(&collect);
        }
        // Keep tokens into the owning variable vector while sorting only the lightweight index.
        std::stable_sort(index.keys.begin(), index.keys.end(),
            [](const auto& a, const auto& b) { return a.name == b.name ? a.scope < b.scope : a.name < b.name; });
        std::vector<LLControlVariablePtr> sorted;
        for (const auto& key : index.keys)
            sorted.push_back(variables[key.token]);
        variables = std::move(sorted);
        index.filter();
        refilter = true;
    }
    std::string notationText(const LLSD& val)
    {
        std::ostringstream stream;
        LLSDSerialize::toPrettyNotation(val, stream);
        return stream.str();
    }
    // Editors only ever hold a pending edit. Nothing reaches the setting until apply().
    bool pending = false;
    static std::string numberText(LLControlVariable* ctrl, const LLSD& current, int component)
    {
        return ctrl->type() == TYPE_U32 ? std::to_string(U32(current.asInteger()))
                                        : serial(current.isArray() ? current[component] : current);
    }
    static int componentCount(const LLSD& current)
    {
        return current.isArray() ? int(std::min(size_t(4), current.size())) : 1;
    }
    static std::string serial(const LLSD& val)
    {
        if (val.isArray() || val.isMap())
        {
            std::ostringstream stream;
            LLSDSerialize::toPrettyNotation(val, stream);
            return stream.str();
        }
        return val.asString();
    }
    std::string fieldValue(const std::string& id)
    {
        auto* input = dynamic_cast<Rml::ElementFormControl*>(element(id));
        return input ? input->GetValue() : std::string();
    }
    // The text each visible editor field would hold if nothing were pending.
    std::vector<std::pair<int, std::string>> editedFields(LLControlVariable* ctrl, bool onlyChanged)
    {
        std::vector<std::pair<int, std::string>> out;
        const auto type = ctrl->type();
        const LLSD current = ctrl->getValue();
        if (type == TYPE_BOOLEAN)
            return out;
        if (type == TYPE_STRING || type == TYPE_UUID || type == TYPE_LLSD)
        {
            const std::string id = type == TYPE_LLSD ? "debugNotation" : "debugString";
            const std::string typed = fieldValue(id);
            if (!onlyChanged || typed != (type == TYPE_LLSD ? notationText(current) : current.asString()))
                out.emplace_back(-1, typed);
            return out;
        }
        const int components = componentCount(current);
        for (int i = 0; i < components; ++i)
        {
            const std::string typed = fieldValue("debug-number-" + std::to_string(i));
            if (!onlyChanged || typed != numberText(ctrl, current, i))
                out.emplace_back(components == 1 ? -1 : i, typed);
        }
        return out;
    }
    void showPending()
    {
        if (auto* apply = element("debugApply"))
        {
            apply->SetClass("off", !pending);
            if (pending)
                apply->RemoveAttribute("disabled");
            else
                apply->SetAttribute("disabled", "disabled");
        }
        if (auto* card = element("debugApplyRow"); card && card->GetParentNode())
            card->GetParentNode()->SetClass("pending", pending);
        text("debugPending", pending ? "Edited, not applied. Enter applies, Esc reverts." : "");
    }
    void showError(const std::string& message, bool bad)
    {
        text("debugError", message);
        if (auto* e = element("debugError"))
            e->SetClass("debug-error", bad);
    }
    // Field edits (typing, slider moves) only recompute whether the editor differs from the setting.
    void edited()
    {
        auto* ctrl = selected();
        const bool now = ctrl && !editedFields(ctrl, true).empty();
        if (now && !pending)
            showError("", false);
        pending = now;
        showPending();
    }
    // Leaving the editor without applying drops the edit. The Apply button is exempt while
    // the pointer is on it, since the press moves focus before the click lands.
    void abandonPending()
    {
        if (!pending || forceValue || !document || !document->GetContext())
            return;
        const auto within = [](Rml::Element* e, const char* cls)
        {
            for (; e; e = e->GetParentNode())
                if (e->IsClassSet(cls) || e->GetId() == cls)
                    return true;
            return false;
        };
        auto* context = document->GetContext();
        if (within(context->GetFocusElement(), "debug-editor") || within(context->GetHoverElement(), "debugApply"))
            return;
        pending = false;
        forceValue = true;
        showError("", false);
        showPending();
    }
    void revert()
    {
        if (!pending)
            return;
        pending = false;
        forceValue = true;
        showError("", false);
        showPending();
        refresh();
    }
    void apply()
    {
        auto* ctrl = selected();
        if (!ctrl || !pending)
            return;
        const auto fields = editedFields(ctrl, true);
        if (fields.empty())
        {
            pending = false;
            showPending();
            return;
        }
        if (!change(fields))
            return;
        pending = false;
        forceValue = true;
        showPending();
        refresh();
    }
    // Parse and range-check every edited component, then set the setting once. False leaves
    // the setting and the typed text alone and shows why.
    bool change(const std::vector<std::pair<int, std::string>>& inputs)
    {
        LLControlVariable* ctrl = selected();
        if (!ctrl)
            return false;
        LLSD candidate = ctrl->getValue();
        std::string reason;
        const auto type = ctrl->type();
        std::string original;
        for (const auto& [component, input] : inputs)
        {
            original = input;
            try
            {
                if (type == TYPE_BOOLEAN)
                    candidate = LLSD(input == "true");
                else if (type == TYPE_STRING)
                    candidate = LLSD(input);
                else if (type == TYPE_UUID)
                {
                    LLUUID id;
                    if (!LLUUID::parseUUID(input, &id))
                        reason = "Not a valid UUID.";
                    else
                        candidate = LLSD(id);
                }
                else if (type == TYPE_LLSD)
                {
                    std::istringstream stream(input);
                    if (LLSDSerialize::fromNotation(candidate, stream, input.size()) <= 0)
                        reason = "Not valid LLSD notation.";
                }
                else
                {
                    size_t consumed = 0;
                    const double numeric = std::stod(input, &consumed);
                    const bool whole = type == TYPE_S32 || type == TYPE_U32 || type == TYPE_RECT;
                    if (consumed != input.size() || !std::isfinite(numeric))
                        reason = "Not a complete number.";
                    else if (whole && std::floor(numeric) != numeric)
                        reason = "Whole numbers only.";
                    else if ((type == TYPE_F32 || type == TYPE_VEC3 || type == TYPE_VEC4 || type == TYPE_QUAT)
                        && std::fabs(numeric) > std::numeric_limits<F32>::max())
                        reason = "Out of range for a 32-bit float.";
                    else if (type == TYPE_U32 && (numeric < 0 || numeric > 4294967295.))
                        reason = "Out of range: 0 to 4294967295.";
                    else if ((type == TYPE_S32 || type == TYPE_RECT) && (numeric < double(S32_MIN) || numeric > double(S32_MAX)))
                        reason = "Out of range: -2147483648 to 2147483647.";
                    else if ((type == TYPE_COL3 || type == TYPE_COL4) && (numeric < 0 || numeric > 1))
                        reason = "Colour channels run from 0 to 1.";
                    if (reason.empty())
                    {
                        if (candidate.isArray() && component >= 0 && component < candidate.size())
                            candidate[component] = type == TYPE_RECT                          ? LLSD(S32(numeric))
                                : type == TYPE_VEC3 || type == TYPE_VEC4 || type == TYPE_QUAT ? LLSD(F32(numeric))
                                                                                              : LLSD(numeric);
                        else if (type == TYPE_S32)
                            candidate = S32(numeric);
                        else if (type == TYPE_U32)
                            candidate = LLSD::Integer(U32(numeric));
                        else
                            candidate = type == TYPE_F32 ? LLSD(F32(numeric)) : LLSD(numeric);
                    }
                }
            }
            catch (const std::exception&)
            {
                reason = "Not a complete number.";
            }
            if (!reason.empty())
                break;
        }
        if (reason.empty())
        {
            const LLSD expected = candidate;
            if (!llsd_equals(ctrl->getValue(), expected))
            {
                // TYPE_LLSD's own setter parses notation. Pass the original notation
                // once so a literal LLSD string such as "i1" is not parsed twice.
                ctrl->setValue(type == TYPE_LLSD ? LLSD(original) : candidate);
                if (!llsd_equals(ctrl->getValue(), expected))
                    reason = "The setting rejected that value.";
            }
        }
        if (reason.empty())
        {
            showError("Applied.", false);
            refilter = index.nondefault;
        }
        else
            showError(reason + " The setting was not changed.", true);
        return reason.empty();
    }
    void about()
    {
        document->RemoveEventListener("keydown", &readonlyText, true);
        document->RemoveEventListener("textinput", &readonlyText, true);
        document->AddEventListener("keydown", &readonlyText, true);
        document->AddEventListener("textinput", &readonlyText, true);
        std::string body = "<div id=\"aboutCards\">";
        const std::pair<const char*, const char*> sections[] = { { "support_editor", "Version and support" },
            { "slipstream_contributor_names", "Slipstream contributors" }, { "tpv_names", "Other viewers" },
            { "licenses_editor", "Licences" } };
        for (const auto& section : sections)
        {
            const auto* p = placement("about", section.first);
            if (!p)
                continue;
            const auto state = session->read(*p);
            std::string commands;
            if (std::string_view(section.first) == "support_editor")
                for (const char* action : { "copy_btn", "update_btn", "discord_icon" })
                    if (const auto* button = placement("about", action); button)
                    {
                        const auto s = session->read(*button);
                        if (s.visible)
                            commands += ssprefs::button(
                                std::string_view(action) == "discord_icon" ? "Community" : s.label,
                                "aboutAction('" + std::string(action) + "')",
                                s.available && session->control(*button) && session->control(*button)->getEnabled());
                    }
            body += sssettings::aboutCard(section.first, section.second, state.value, commands);
            cache["about:" + std::string(section.first)] = state.value;
        }
        body += "</div>";
        element("prefsRows")->SetInnerRML(body);
    }
    void refreshAbout()
    {
        for (const char* id : { "support_editor", "slipstream_contributor_names", "tpv_names", "licenses_editor" })
            if (const auto* p = placement("about", id))
            {
                const std::string content = session->read(*p).value;
                if (content != cache["about:" + std::string(id)] && !editing(id))
                {
                    value(id, content);
                    text("about-measure-" + std::string(id), content + "\n");
                    cache["about:" + std::string(id)] = content;
                }
            }
    }
    void debug()
    {
        buildIndex();
        const bool nondefault = gSavedSettings.getBOOL("DebugSettingsHideDefault");
        if (nondefault != index.nondefault)
        {
            index.nondefault = nondefault;
            refilter = true;
        }
        check("debugNondefault", index.nondefault);
        if (auto* viewport = element("debugViewport"))
            index.pageSize = std::clamp(
                size_t(viewport->GetClientHeight() / document->GetContext()->GetDensityIndependentPixelRatio() / 25.f),
                size_t(1), sssettings::DebugIndex::visible);
        for (size_t i = 0; i < variables.size(); ++i)
        {
            const bool hiding = variables[i]->isHiddenFromSettingsEditor();
            if (hiding != index.keys[i].hidden)
            {
                index.keys[i].hidden = hiding;
                refilter = true;
            }
            const bool changed = !variables[i]->isDefault();
            if (changed != index.keys[i].changed)
            {
                index.keys[i].changed = changed;
                if (index.nondefault)
                    refilter = true;
            }
        }
        if (refilter)
        {
            index.filter();
            refilter = false;
        }
        text("debugCount", std::to_string(index.matches.size()) + " matches");
        text("debugPosition",
            std::to_string(index.matches.empty() ? 0 : index.first + 1) + "–"
                + std::to_string(std::min(index.first + index.pageSize, index.matches.size())));
        for (size_t slot = 0; slot < sssettings::DebugIndex::visible; ++slot)
        {
            const std::string id = std::to_string(slot);
            const size_t at = index.first + slot;
            const bool used = slot < index.pageSize && at < index.matches.size();
            display("debug-row-" + id, used, "flex");
            if (!used)
                continue;
            const auto& key = index.keys[index.matches[at]];
            text("debug-name-" + id, key.name);
            text("debug-mark-" + id, key.changed ? "*" : " ");
            if (auto* row = element("debug-row-" + id))
            {
                if (row->IsClassSet("selected") != (at == index.selected))
                    row->SetClass("selected", at == index.selected);
                attribute(row, "aria-selected", at == index.selected ? "true" : "false");
                attribute(row, "title", key.name + " · " + key.scope);
            }
        }
        LLControlVariable* ctrl = selected();
        if (!ctrl)
        {
            text("debugName", "No matching setting");
            for (const char* id : { "debugType", "debugComment", "debugDefault", "debugError" })
                text(id, "");
            display("debugMore", false);
            for (const auto* id : { "debugBoolean", "debugNumbers", "debugString", "debugNotation", "debugRange",
                     "debugSwatch", "debugReset", "debugApplyRow" })
                display(id, false);
            pending = false;
            return;
        }
        const std::string identity = index.keys[index.matches[index.selected]].scope + "/" + ctrl->getName();
        if (selection != identity)
        {
            selection = identity;
            forceValue = true;
            pending = false;
            showError("", false);
        }
        text("debugName", ctrl->getName());
        if (auto* name = element("debugName"))
            attribute(name, "title", ctrl->getName());
        text("debugType",
            LLControlGroup::typeEnumToString(ctrl->type()) + " · " + index.keys[index.matches[index.selected]].scope);
        const bool newComment = text("debugComment", ctrl->getComment());
        text("debugDefault",
            "Default: "
                + (ctrl->type() == TYPE_U32         ? std::to_string(U32(ctrl->getDefault().asInteger()))
                        : ctrl->type() == TYPE_LLSD ? notationText(ctrl->getDefault())
                                                    : serial(ctrl->getDefault())));
        const auto type = ctrl->type();
        const LLSD current = ctrl->getValue();
        const bool boolean = type == TYPE_BOOLEAN, string = type == TYPE_STRING || type == TYPE_UUID,
                   notation = type == TYPE_LLSD;
        const bool color = type == TYPE_COL3 || type == TYPE_COL4;
        const bool numeric = !boolean && !string && !notation;
        display("debugBoolean", boolean, "flex");
        display("debugNumbers", numeric, "flex");
        display("debugString", string);
        display("debugNotation", notation);
        display("debugSwatch", color);
        display("debugReset", true);
        if (boolean)
        {
            check("debugBool", current.asBoolean());
            text("debugBoolText", current.asBoolean() ? "On" : "Off");
        }
        // A pending edit owns the editor until it is applied or reverted.
        const bool hold = pending && !forceValue;
        const auto editor = [&](const std::string& id, const std::string& val)
        {
            if (!hold)
                value(id, val);
        };
        if (string)
            editor("debugString", current.asString());
        if (notation)
            editor("debugNotation", notationText(current));
        display("debugApplyRow", !boolean, "flex");
        showPending();
        const int components = componentCount(current);
        const char* vectorLabels[] = { "X", "Y", "Z", "W" };
        const char* colorLabels[] = { "Red", "Green", "Blue", "Alpha" };
        const char* rectLabels[] = { "Left", "Top", "Right", "Bottom" };
        for (int i = 0; i < 4; ++i)
        {
            display("debug-component-" + std::to_string(i), numeric && i < components);
            if (i < components)
            {
                text("debug-component-label-" + std::to_string(i),
                    components == 1         ? "Value"
                        : color             ? colorLabels[i]
                        : type == TYPE_RECT ? rectLabels[i]
                                            : vectorLabels[i]);
                editor("debug-number-" + std::to_string(i), numberText(ctrl, current, i));
            }
        }
        bool ranged = false;
        if (numeric && components == 1 && session)
            for (const auto& p : ssprefs::kPlacements)
                if (std::string_view(p.binding) == ctrl->getName())
                    if (auto* n = dynamic_cast<LLF32UICtrl*>(session->control(p)))
                    {
                        auto* slider = element("debugRange");
                        slider->SetAttribute("min", n->getMinValue());
                        slider->SetAttribute("max", n->getMaxValue());
                        slider->SetAttribute("step", n->getIncrement());
                        editor("debugRange", type == TYPE_U32 ? std::to_string(U32(current.asInteger())) : current.asString());
                        ranged = true;
                        break;
                    }
        if (numeric && components == 1 && !ranged)
            for (const auto& range : sssettings::numericRanges)
                if (ctrl->getName() == range.key)
                {
                    auto* slider = element("debugRange");
                    slider->SetAttribute("min", range.low);
                    slider->SetAttribute("max", range.high);
                    slider->SetAttribute("step", range.step > 0 ? range.step : type == TYPE_F32 ? (range.high - range.low) / 1000. : 1.);
                    editor("debugRange", type == TYPE_U32 ? std::to_string(U32(current.asInteger())) : current.asString());
                    ranged = true;
                    break;
                }
        display("debugRange", ranged);
        if (color)
        {
            const int r = int(std::clamp(current[0].asReal(), 0., 1.) * 255),
                      g = int(std::clamp(current[1].asReal(), 0., 1.) * 255),
                      b = int(std::clamp(current[2].asReal(), 0., 1.) * 255);
            property("debugSwatch", "background-color",
                "rgb(" + std::to_string(r) + "," + std::to_string(g) + "," + std::to_string(b) + ")");
        }
        foldDescription(newComment);
        forceValue = false;
    }
    // DEBUG DESCRIPTION FOLD (owner r6), sssettings::descriptionFold: measured, not guessed -- the
    // text's laid-out height against its own line height, so the card's width and the font decide.
    // A new description is laid out here once (UpdateDocument), last in debug(), so its link is
    // right on the first frame it shows; otherwise the last frame's layout is current, and a resize
    // is picked up on the next refresh. The fold is a class on the retained box: nothing rebuilds.
    void foldDescription(bool relayout)
    {
        auto* comment = element("debugComment");
        if (!comment)
            return;
        if (relayout)
            document->UpdateDocument();
        const auto fold = sssettings::descriptionFold(comment->GetClientHeight(), comment->GetLineHeight(), folds.expanded(selection));
        if (auto* box = element("debugCommentFold"); box && box->IsClassSet("folded") != fold.folded)
            box->SetClass("folded", fold.folded);
        display("debugMore", fold.link, "inline-block");
        if (!fold.link)
            return;
        text("debugMore", fold.label);
        if (auto* more = element("debugMore"))
            attribute(more, "aria-expanded", fold.folded ? "false" : "true");
    }
    void graphs(double now, bool textDue)
    {
        // Debug selection may force its editor values; graph polling never
        // replaces a focused, partially typed tuning field.
        forceValue = false;
        auto& service = SSNewUIMetrics::instance();
        lastNow = now;
        { VK_UI_HITCH_SCOPE("vk_uiPerfMetrics"); service.requestFamilies(now, monitor); }
        VK_UI_HITCH_SCOPE("vk_uiPerfGraphs");
        const auto read = [&](const char* id) { return paused ? heldReadings[id] : service.reading(id); };
        const auto history
            = [&](const char* id) -> const ssmetrics::Series& { return paused ? held[id] : service.history(id); };
        const double end = paused ? heldAt : now;
        for (const auto& f : sssettings::families)
        {
            if (!monitor.empty() && monitor != f.id)
                continue;
            auto* plot = element("plot-" + std::string(f.id));
            if (!plot)
                continue;
            const std::string id = f.id;
            // One window for both traces, the time labels and the buckets: it fills from the
            // left until 60 s are retained, then scrolls.
            double first = sssettings::firstSampleAt(history(f.first), end);
            if (*f.second)
                first = std::min(first, sssettings::firstSampleAt(history(f.second), end));
            const auto window = sssettings::window(first, end);
            std::vector<sssettings::Point> points[2];
            double top = 0;
            for (int trace = 0; trace < (*f.second ? 2 : 1); ++trace)
            {
                points[trace] = sssettings::buckets(history(trace ? f.second : f.first), window);
                top = std::max(top, sssettings::plottedTop(points[trace]));
            }
            auto& scale = scales[f.id];
            if (!paused || scale.ceiling <= 0)
                scale.update(top, f.floor, now);
            const float density = document->GetContext()->GetDensityIndependentPixelRatio();
            const float width = plot->GetClientWidth() / density, height = plot->GetClientHeight() / density;
            // One <slgraph> mesh per graph (ssnewuigraphelement.h): no per-segment nodes, no layout.
            if (auto* graph = dynamic_cast<sssettings::GraphElement*>(element("graph-" + id)))
                graph->setStrokes(sssettings::graphStrokes(f, points, scale.ceiling, width, height,
                    [&](const char* key) { auto* e = element("key-" + id + "-" + key); return e ? e->GetComputedValues().background_color() : Rml::Colourb(); }));
            const auto axis = sssettings::timeAxis(window);
            // "Now" moves by transform (no layout): left edge + nowX of the plot, then its own width back.
            property("time-now-" + id, "transform", "translateX(" + ssmetrics::number(axis.nowX * width, 1) + "dp)"
                + (axis.nowX > .12 ? " translateX(-100%)" : ""));
            if (textDue)
            {
                const auto words = sssettings::familyText(f, read, history(f.first), end, bgPaused);
                text("reading-" + id, words.first);
                if (*f.second)
                    text("reading-" + id + "-second", words.second);
                text("axis-" + id, sssettings::format(f.unit, scale.ceiling, true));
                text("time-left-" + id, axis.showLeft ? axis.left : "");
                text("extra-" + id, words.extra);
                text("validity-" + id, words.note);
            }
        }
        if (textDue && monitor.empty())
        {
            display("pauseAlert", bgPaused, "block");
            { VK_UI_HITCH_SCOPE("vk_uiPerfMemory"); memory(); }
            {
            VK_UI_HITCH_SCOPE("vk_uiPerfTuning");
            static const auto continuous = placement("performance", "AutoTuneContinuous"),
                       target = placement("performance", "target_fps"),
                       strategy = placement("performance", "TuningFPSStrategy");
            if (session && continuous)
                check("tuneOn", session->read(*continuous).checked);
            if (session && target)
                value("tuneTarget", session->read(*target).value);
            if (session && strategy)
            {
                const auto state = session->read(*strategy);
                for (size_t i = 0; i < state.choices.size(); ++i)
                    if (state.choices[i].selected)
                        value("tuneStrategy", std::to_string(i));
            }
            }
            { VK_UI_HITCH_SCOPE("vk_uiPerfTree"); tree(); }
        }
    }
    // Retained rows: one pooled row per slot, label / bar width / size rewritten in place.
    void memory()
    {
        if (paused)
            return;
        auto& service = SSNewUIMetrics::instance();
        holds(service.vram().card);
        const std::pair<const char*, sssettings::MemoryList> lists[]
            = { { "vram", sssettings::vramList(service.vram()) }, { "ram", sssettings::ramList(service.ram()) } };
        for (const auto& [side, list] : lists)
        {
            text(std::string("mem-") + side + "-heading", list.heading);
            text(std::string("mem-") + side + "-note", list.note);
            const double largest = list.rows.empty() ? 0 : list.rows.front().bytes;
            for (size_t i = 0; i < sssettings::memoryRowSlots; ++i)
            {
                const std::string id = std::string(side) + "-" + std::to_string(i);
                const bool used = i < list.rows.size();
                display("mem-row-" + id, used, "flex");
                if (!used)
                    continue;
                text("mem-name-" + id, list.rows[i].label);
                dom.indent("mem-name-" + id, list.rows[i].depth ? 16.f : 0.f);
                text("mem-size-" + id, sssettings::bytesText(list.rows[i].bytes));
                property("mem-bar-" + id, "transform",
                    "scaleX(" + ssmetrics::number(largest > 0 ? std::clamp(list.rows[i].bytes / largest, .01, 1.) : 0., 3) + ")");
            }
        }
    }
    // Memory hold-backs: the alert over the page and the pooled list in the memory card. Nothing
    // held: one atomic load, then both stay hidden (shown only after something was held).
    void holds(const ssholds::Budget& card)
    {
        if (!LLHoldBacks::active() && !holdsShown)
            return;
        const auto view = ssholds::perfView(LLHoldBacks::visible(), LLHoldBacks::now(), card);
        holdsShown = view.show;
        display("holdAlert", view.show, "block");
        display("holdList", view.show, "block");
        if (!view.show)
            return;
        text("holdAlertTitle", view.title);
        text("holdAlertItems", view.items);
        text("holdAlertBudget", view.budget.empty() ? std::string(" ") : view.budget);
        text("holdListBudget", view.budget.empty() ? std::string(" ") : view.budget);
        for (size_t i = 0; i < ssholds::rowSlots; ++i)
        {
            const std::string id = std::to_string(i);
            const bool used = i < view.rows.size();
            display("hold-row-" + id, used, "flex");
            if (!used)
                continue;
            const auto& row = view.rows[i];
            text("hold-name-" + id, row.name);
            text("hold-state-" + id, row.state);
            text("hold-reason-" + id, row.reason);
            text("hold-time-" + id, row.duration);
            if (auto* e = element("hold-row-" + id))
            {
                e->SetClass("restoring", row.restoring);
                std::string when = row.restore;   // when it is lifted, as its owner says
                if (!when.empty())
                    when[0] = char(std::toupper(static_cast<unsigned char>(when[0])));
                if (e->GetAttribute<Rml::String>("title", "") != when)
                    e->SetAttribute("title", when);
            }
        }
    }
    void tree()
    {
        const auto passes = SSNewUIMetrics::instance().activePasses();
        auto rows = sssettings::passTree(passes, expanded);
        text("activeGpuEmpty",
            rows.empty() ? "No timed passes ran in the last 0.75 s (raw capture or disabled timers show none)." : "");
        display("activeGpuEmpty", rows.empty());
        const auto envelopes = sssettings::excludedPasses(passes);
        text("activeGpuEnvelopes", envelopes);   // live line: no layout
        display("activeGpuEnvelopesNote", !envelopes.empty());
        display("activeGpuRows", treeOpen);
        text("treeToggleText", treeOpen ? "Collapse tree" : "Expand tree");
        if (!treeOpen)
            return;
        bool hovering = false;
        for (auto* e = document->GetContext()->GetHoverElement(); e; e = e->GetParentNode())
            if (e->GetId() == "activeGpuRows")
                hovering = true;
        for (auto* e = document->GetContext()->GetFocusElement(); e; e = e->GetParentNode())
            if (e->GetId() == "activeGpuRows")
                hovering = true;
        // Sibling order follows the values, but re-sorting every refresh swaps near-equal
        // passes (each swap rewrites row labels and re-lays out the page). The order is kept
        // for 2 s while the values update in place; toggles and hover rules as before.
        if ((!hovering && lastNow >= nextTreeOrder) || treeDirty)
        {
            treeRows = rows;
            treeDirty = false;
            nextTreeOrder = lastNow + 2.;
        }
        if (treeFirst >= treeRows.size())
            treeFirst = 0;
        for (size_t slot = 0; slot < 96; ++slot)
        {
            const std::string id = std::to_string(slot);
            const size_t position = treeFirst + slot;
            bool used = position < treeRows.size();
            const sssettings::TreeNode* node = used ? &treeRows[position] : nullptr;
            if (node)
            {
                auto found = std::find_if(rows.begin(), rows.end(), [&](const auto& n) { return n.id == node->id; });
                if (found == rows.end())
                    used = false;
                else
                    treeRows[position].ms = found->ms;
            }
            display("gpu-row-" + id, used, "flex");
            if (!used)
                continue;
            // Depth by transform and glyph inset: no layout when rows re-order.
            property("gpu-toggle-" + id, "transform", "translateX(" + std::to_string(node->depth * 14) + "dp)");
            dom.indent("gpu-name-" + id, float(node->depth * 14));
            text("gpu-name-" + id, node->label);
            text("gpu-ms-" + id, ssmetrics::number(node->ms) + " ms");
            text("gpu-glyph-" + id, node->leaf ? "·" : expanded.count(node->id) ? "−" : "+");   // live glyph: no layout
            if (auto* toggle = element("gpu-toggle-" + id))
            {
                if (node->leaf != toggle->HasAttribute("disabled"))
                {
                    if (node->leaf) toggle->SetAttribute("disabled", true);
                    else toggle->RemoveAttribute("disabled");
                }
                // Attributes only when they changed: every attribute write re-styles the element.
                attribute(toggle, "aria-expanded", expanded.count(node->id) ? "true" : "false");
                attribute(toggle, "title", node->leaf ? node->label : (expanded.count(node->id) ? "Collapse " : "Expand ") + node->label);
            }
            if (auto* name = element("gpu-name-" + id))
                attribute(name, "title",
                    node->leaf ? node->pass + " · average GPU time of this pass over recent frames"
                               : node->label + " · sum of the passes below");
        }
    }
};
SSNewUISettingsPanels::SSNewUISettingsPanels()
    : m(std::make_unique<Impl>())
{
}
SSNewUISettingsPanels::~SSNewUISettingsPanels() = default;
bool SSNewUISettingsPanels::bind(Rml::DataModelConstructor& model, SSNewUIWindow* window, SSNewUIPrefsSession* session,
    std::function<void()> refresh, const std::string& monitor)
{
    m->window = window;
    m->session = session;
    m->refresh = std::move(refresh);
    m->monitor = monitor;
    const auto bind = [&](const char* name, auto callback)
    {
        model.BindEventCallback(name, m->callbacks.accept(std::move(callback)));
    };
    const auto input = [](Rml::Event& e)
    {
        if (auto* f = dynamic_cast<Rml::ElementFormControl*>(e.GetTargetElement()))
            return f->GetValue();
        return e.GetParameter<Rml::String>("value", "");
    };
    bind("debugQuery",
        [this, input](Rml::DataModelHandle, Rml::Event& e, const Rml::VariantList&)
        {
            if (m->index.query == input(e)) return;
            m->index.query = input(e);
            m->refilter = true;
            m->refresh();
        });
    bind("debugScope",
        [this, input](Rml::DataModelHandle, Rml::Event& e, const Rml::VariantList&)
        {
            if (m->index.scope == input(e)) return;
            m->index.scope = input(e);
            m->refilter = true;
            m->refresh();
        });
    bind("debugNondefault",
        [this](Rml::DataModelHandle, Rml::Event& e, const Rml::VariantList&)
        {
            const bool checked = e.GetTargetElement()->HasAttribute("checked");
            if (checked == m->index.nondefault) return;
            if (LLControlVariablePtr control = gSavedSettings.getControl("DebugSettingsHideDefault"))
                control->setValue(checked);
            m->index.nondefault = gSavedSettings.getBOOL("DebugSettingsHideDefault");
            m->refilter = true;
            m->refresh();
        });
    bind("debugSelect",
        [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
        {
            if (a.empty())
                return;
            const size_t at = m->index.first + size_t(std::max(0, a[0].Get<int>()));
            if (at < m->index.matches.size())
            {
                m->index.selected = at;
                m->forceValue = true;
                m->refresh();
            }
        });
    bind("debugScroll",
        [this](Rml::DataModelHandle, Rml::Event& e, const Rml::VariantList& a)
        {
            if (a.empty())
                return;
            const int delta = a[0].Get<float>() < 0 ? -3 : 3;
            const int count = int(m->index.matches.size());
            m->index.first
                = size_t(std::clamp(int(m->index.first) + delta, 0, std::max(0, count - int(m->index.pageSize))));
            e.StopPropagation();
            m->refresh();
        });
    // Show more / Show less: that one description, in place. The click goes no further (never to
    // a value control), and nothing is rebuilt, so the card keeps its scroll and its edits.
    bind("debugMore",
        [this](Rml::DataModelHandle, Rml::Event& e, const Rml::VariantList&)
        {
            e.StopPropagation();
            if (m->selection.empty())
                return;
            m->folds.toggle(m->selection);
            m->foldDescription(false);
        });
    // One click is one deliberate value, so a checkbox applies at once.
    bind("debugBool",
        [this](Rml::DataModelHandle, Rml::Event& e, const Rml::VariantList&)
        {
            m->change({ { -1, e.GetTargetElement()->HasAttribute("checked") ? "true" : "false" } });
            m->refilter = m->index.nondefault;
            m->forceValue = true;
            m->refresh();
        });
    // Typing, and every slider step, only marks the edit pending; Enter, Apply or slider
    // release applies it.
    bind("debugEdited", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { m->edited(); });
    bind("debugRangeMoved",
        [this](Rml::DataModelHandle, Rml::Event& e, const Rml::VariantList&)
        {
            auto* ctrl = m->selected();
            auto* slider = dynamic_cast<Rml::ElementFormControl*>(e.GetTargetElement());
            if (!ctrl || !slider)
                return;
            double stepped = 0;
            try { stepped = std::stod(slider->GetValue()); } catch (const std::exception&) { return; }
            const auto type = ctrl->type();
            const std::string shown = type == TYPE_S32 || type == TYPE_U32 ? std::to_string(std::llround(stepped))
                                                                           : LLSD(stepped).asString();
            {
                sssettings::CallbackGate::Update mirror(m->callbacks);
                const bool forced = std::exchange(m->forceValue, true);
                m->value("debug-number-0", shown);
                m->forceValue = forced;
            }
            m->edited();
        });
    bind("debugApply", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { m->apply(); });
    bind("debugReset",
        [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
        {
            if (auto* c = m->selected())
            {
                c->resetToDefault(true);
                m->pending = false;
                m->refilter = true;
                m->forceValue = true;
                m->refresh();
            }
        });
    bind("aboutAction",
        [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
        {
            if (!a.empty() && m->session)
                if (const auto* p = m->placement("about", a[0].Get<Rml::String>()))
                    m->session->act(*p);
        });
    for (const auto& mapping : { std::pair<const char*, const char*> { "tuneOn", "AutoTuneContinuous" },
             { "tuneTarget", "target_fps" }, { "tuneStrategy", "TuningFPSStrategy" } })
        bind(mapping.first,
            [this, input, name = std::string(mapping.second)](
                Rml::DataModelHandle, Rml::Event& e, const Rml::VariantList&)
            {
                if (m->session)
                    if (const auto* p = m->placement("performance", name))
                    {
                        const auto current = m->session->read(*p);
                        const std::string desired = name == "AutoTuneContinuous"
                            ? (e.GetTargetElement()->HasAttribute("checked") ? "true" : "false") : input(e);
                        // Native selects can finish their selection on the next layout.
                        // That delayed mirror event is still not a user edit.
                        if (name == "AutoTuneContinuous" && (desired == "true") == current.checked) return;
                        if (name == "target_fps" && desired == current.value) return;
                        if (name == "TuningFPSStrategy")
                            for (size_t i = 0; i < current.choices.size(); ++i)
                                if (current.choices[i].selected && desired == std::to_string(current.choices[i].token < 0 ? int(i) : current.choices[i].token)) return;
                        m->session->edit(*p, desired);
                        m->refresh();
                    }
            });
    bind("graphsPause",
        [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
        {
            m->paused = !m->paused;
            if (m->paused)
            {
                m->heldAt = LLTimer::getTotalSeconds();
                auto& service = SSNewUIMetrics::instance();
                for (const auto& f : sssettings::families)
                    for (const char* id : { f.first, f.second })
                        if (*id)
                        {
                            m->held[id] = service.history(id);
                            m->heldReadings[id] = service.reading(id);
                        }
                for (const char* id : { "net:loss", "present", "sleep", "budget", "available" })
                    m->heldReadings[id] = service.reading(id);
            }
            m->text("pauseGraphsText", m->paused ? "Resume graphs" : "Pause graphs");
            m->refresh();
        });
    bind("familyPop",
        [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
        {
            if (!a.empty())
                SSNewUIWindows::instance().open("settings_monitor", a[0].Get<Rml::String>(), true);
        });
    bind("treeToggle",
        [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
        {
            if (a.empty())
                return;
            const int slot = a[0].Get<int>();
            if (slot < 0)
                m->treeOpen = !m->treeOpen, m->treeDirty = true;
            else if (m->treeFirst + size_t(slot) < m->treeRows.size())
            {
                const auto id = m->treeRows[m->treeFirst + size_t(slot)].id;
                if (!m->expanded.erase(id))
                    m->expanded.insert(id);
                m->treeDirty = true;
            }
            m->refresh();
            m->nextText = 0;
        });
    bind("treePage",
        [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
        {
            if (a.empty())
                return;
            if (a[0].Get<int>() < 0)
                m->treeFirst = m->treeFirst >= 96 ? m->treeFirst - 96 : 0;
            else if (m->treeFirst + 96 < m->treeRows.size())
                m->treeFirst += 96;
            m->refresh();
            m->nextText = 0;
        });
    return true;
}
bool SSNewUISettingsPanels::sync(const std::string& area, double now)
{
    auto* document = m->window->doc;
    if (!document)
        return false;
    sssettings::CallbackGate::Update updating(m->callbacks);
    if (m->document != document || m->area != area
        || !document->GetElementById(area == "About Slipstream" ? "aboutCards"
                : area == "Debug settings"         ? "debugPanel"
                                             : "family-" + (m->monitor.empty() ? std::string("frame") : m->monitor)))
    {
        if (m->area != area)
            m->folds.clear();   // a new visit; a rebuilt document keeps what the user opened
        m->document = document;
        m->area = area;
        m->cache.clear();
        m->dom.reset(document);
        m->nextTreeOrder = 0;
        m->nextText = 0;
        m->selection.clear();
        auto* root = m->element(m->monitor.empty() ? "prefsRows" : "monitorContent");
        if (!root)
            return false;
        if (m->monitor.empty())
            root->SetProperty("overflow-y", sssettings::rowsOverflow(area));
        if (area == "About Slipstream")
            m->about();
        else if (area == "Debug settings")
        {
            // Refresh the registry on entry (including settings declared after login),
            // then retain this index and the widgets throughout the visit.
            m->variables.clear();
            m->index.keys.clear();
            m->index.matches.clear();
            m->refilter = m->forceValue = true;
            root->SetInnerRML(sssettings::debugShell());
            m->value("debugSearch", m->index.query);
            m->value("debugScope", m->index.scope);
            m->check("debugNondefault", m->index.nondefault);
        }
        else
        {
            root->SetInnerRML(sssettings::performanceShell(m->monitor));
            if (m->monitor.empty())
            {
                std::string rows;
                for (int i = 0; i < 96; ++i)
                {
                    const auto id = std::to_string(i);
                    rows += "<div id=\"gpu-row-" + id
                        + "\" class=\"gpu-tree-row\" style=\"display:none;\"><button id=\"gpu-toggle-" + id
                        + "\" class=\"btn\" data-event-click=\"treeToggle(" + id + ")\"><sllive id=\"gpu-glyph-" + id + "\" class=\"gpu-glyph\"></sllive></button><sllive id=\"gpu-name-"
                        + id + "\" class=\"gpu-tree-name\"></sllive><sllive id=\"gpu-ms-" + id
                        + "\" class=\"gpu-tree-value\"></sllive></div>";
                }
                rows += ssprefs::button("Earlier passes", "treePage(-1)")
                    + ssprefs::button("Later passes", "treePage(1)");
                m->element("activeGpuRows")->SetInnerRML(rows);
            }
        }
    }
    // BACKGROUND PAUSE: the last frame before the pause refreshes the text, so the image the
    // window keeps says "Paused (not focused)"; the first frame back clears it.
    if (SLBackgroundPause::state().showPaused() != m->bgPaused)
    {
        m->bgPaused = !m->bgPaused;
        m->nextText = 0;
    }
    const bool due = now >= m->nextText;
    if (due)
        m->nextText = now + .25;
    if (area == "Debug settings")
    {
        m->abandonPending();
        if (due || m->refilter || m->forceValue)
            m->debug();
    }
    else if (area == "About Slipstream")
    {
        if (due)
            m->refreshAbout();
    }
    else
        m->graphs(now, due);
    return true;
}
bool SSNewUISettingsPanels::leave()
{
    if (m->area.empty())
        return false;
    m->area.clear();
    m->document = nullptr;
    return true;
}
void SSNewUISettingsPanels::debugScope(const std::string& scope)
{
    m->index.scope = scope;
    m->refilter = true;
}
void SSNewUISettingsPanels::debugQuery(const std::string& query)
{
    m->index.query = query;
    m->refilter = true;
}
bool SSNewUISettingsPanels::key(KEY key, MASK mask, Rml::Element* field)
{
    if (m->area != "Debug settings")
        return false;
    const std::string id = field ? field->GetId() : std::string();
    // Enter applies a pending edit. A multi-line notation box keeps plain Enter for newlines
    // and applies on Ctrl+Enter.
    if (key == KEY_RETURN && (id.compare(0, 13, "debug-number-") == 0 || id == "debugString" || id == "debugRange"
                                 || (id == "debugNotation" && (mask & MASK_CONTROL))))
    {
        m->apply();
        return true;
    }
    if (mask & (MASK_CONTROL | MASK_ALT))
        return false;
    if (key == KEY_ESCAPE)
    {
        if (m->pending)
        {
            m->revert();
            return true;
        }
        if (m->index.query.empty())
            return false;
        m->index.query.clear();
        m->value("debugSearch", "");
        if (auto* search = m->element("debugSearch"))
            search->SetAttribute("value", "");
        m->refilter = true;
        m->refresh();
        return true;
    }
    if (key == KEY_UP || key == KEY_DOWN)
    {
        m->index.move(key == KEY_UP ? -1 : 1);
        m->forceValue = true;
        m->refresh();
        return true;
    }
    if (key == KEY_RETURN && (!field || field->GetId() == "debugSearch"))
    {
        const char* candidates[] = { "debugBool", "debug-number-0", "debugString", "debugNotation" };
        for (const char* id : candidates)
            if (auto* e = m->element(id); e && e->IsVisible(true))
            {
                e->Focus();
                return true;
            }
    }
    return false;
}
