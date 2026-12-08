#include "llviewerprecompiledheaders.h"
#include "ssnewuiprefsadapter.h"
#include "llfloaterpreference.h"
#include "llfloaterpreferencesgraphicsadvanced.h"
#include "llfloaterpreferenceviewadvanced.h"
#include "llfloaterreg.h"
#include "llapp.h"
#include "llpanelpreferencegamecontrol.h"
#include "llbutton.h"
#include "llcheckboxctrl.h"
#include "llcolorswatch.h"
#include "lltexturectrl.h"
#include "llcombobox.h"
#include "llf32uictrl.h"
#include "llfocusmgr.h"
#include "lllineeditor.h"
#include "llradiogroup.h"
#include "llscrolllistctrl.h"
#include "llscrolllistitem.h"
#include "llsliderctrl.h"
#include "lltextbase.h"
#include "lltexteditor.h"
#include "lltabcontainer.h"
#include "llviewercontrol.h"
#include "llstartup.h"
#include "llagentcamera.h"
#include "llpanelvoicedevicesettings.h"
#include "llsdutil.h"
#include <map>
#include "llfloaterperformance.h"
#include "llfloaterreportbug.h"
#include "llfloatersettingsdebug.h"
#include "llfloaterlagmeter.h"
#include "llsearcheditor.h"
#include "llstatbar.h"
#include "lltextbox.h"
#include "lliconctrl.h"
#include "ssrmluiatlas.h"
#include "lltimer.h"
#include "ssnewuiprefscatalog.h"
#include "ssnewuiprefsfeatures.h"
#include "llfloaterloadprefpreset.h"
#include "llpresetsmanager.h"
#include "llviewerwindow.h"
#include "ssnewuiinterfacesize.h" // #703 decision 16: the UI size row's default is Automatic
#include "ssnewui.h"              // SSNewUIKeepKeyboard: hidden classic work keeps the keyboard where it was
#include <cmath>
#include <limits>
#include <sstream>

// The single narrow friend for validation and custom panel state. Never writes a
// settings group: even resets go through the actual widget's virtual commit path.
struct SSNewUIPrefsAccess
{
    static bool commit(LLUICtrl* ctrl, const LLSD& candidate)
    {
        if (!ctrl || !ctrl->getEnabled()) return false;
        if (auto* line = dynamic_cast<LLLineEditor*>(ctrl))
        {
            const std::string text = candidate.asString();
            if (line->mReadOnly || !line->mPrevalidator.validate(text) ||
                !line->mInputPrevalidator.validate(text) ||
                (line->mMaxLengthBytes > 0 && text.size() > size_t(line->mMaxLengthBytes)) ||
                (line->mMaxLengthChars > 0 && utf8str_to_wstring(text).size() > size_t(line->mMaxLengthChars))) return false;
        }
        if (auto* text = dynamic_cast<LLTextBase*>(ctrl); text && text->getReadOnly()) return false;
        return ssprefs::commitCandidate(*ctrl, candidate,
            [ctrl](const LLSD& value) { return !ctrl->mValidateSignal || (*ctrl->mValidateSignal)(ctrl, value); },
            [ctrl, &candidate] { if (auto* color = dynamic_cast<LLColorSwatchCtrl*>(ctrl)) color->set(LLColor4(candidate), true, false); });
    }
    static bool refreshable(LLUICtrl* ctrl)
    {
        auto* combo = dynamic_cast<LLComboBox*>(ctrl);
        return combo && (ctrl->mMouseDownSignal || combo->mPrearrangeCallback);
    }
    static void prepare(LLUICtrl* ctrl)
    {
        if (ctrl->mMouseDownSignal) (*ctrl->mMouseDownSignal)(ctrl, 0, 0, MASK_NONE);
        if (auto* combo = dynamic_cast<LLComboBox*>(ctrl)) combo->prearrangeList();
    }
    static void selectCell(LLScrollListCtrl* list, LLScrollListItem* item, int column)
    {
        list->deselectAllItems(true);
        list->selectItem(item, column);
    }
    static void gameCell(LLPanelPreferenceGameControl* panel, LLScrollListCtrl* list)
    {
        panel->onGridSelect(list, false);
    }
    static void beginProxy(LLFloaterPreferenceProxy* proxy) { proxy->onOpen(LLSD()); }
    static void quitProxy(LLFloaterPreferenceProxy* proxy) { proxy->onClose(true); }
    static void acceptProxy(LLFloaterPreferenceProxy* proxy)
    {
        // Main Preferences' close calls cancel() even after OK. Keep the accepted
        // snapshot, and let the original proxy callback securely save credentials.
        proxy->saveSettings();
        proxy->onBtnOk();
    }
    static bool password(LLLineEditor* line) { return line->mDrawAsterixes; }
    static void configuring(LLPanelPreferenceGameControl* panel, bool enabled)
    {
        if (panel) panel->mNativeConfiguring = enabled;
    }
    static void selectInput(LLPanelPreferenceGameControl* panel, int input)
    {
        if (panel && input >= 0 && input < 17) panel->selectElement(input);
    }
    static void refreshGameControl(LLPanelPreferenceGameControl* panel)
    {
        if (panel) { panel->updateCurrentModeIndicator(); panel->refreshInspector(); }
    }
};

namespace
{
std::string itemLabel(LLScrollListItem* item)
{
    std::string result;
    for (int column = 0; column < item->getNumColumns(); ++column)
    {
        auto* cell = item->getColumn(column);
        if (!cell) continue;
        const std::string text = cell->getValue().asString();
        if (!text.empty()) { if (!result.empty()) result += " | "; result += text; }
    }
    return result;
}
LLView* findBound(LLView* view, const std::string& binding)
{
    if (auto* ctrl = dynamic_cast<LLUICtrl*>(view))
        if (auto* variable = ctrl->getControlVariable(); variable && variable->getName() == binding) return ctrl;
    for (auto* child : *view->getChildList())
        if (auto* match = findBound(child, binding)) return match;
    return nullptr;
}
bool visibleInPanel(LLView* view, LLView* root)
{
    for (auto* current = view; current && current != root; current = current->getParent())
        if (!current->getVisible() && !dynamic_cast<LLTabContainer*>(current->getParent())) return false;
    return true;
}
bool enabledInPanel(LLView* view, LLView* root)
{
    for (auto* current = view; current && current != root; current = current->getParent())
        if (!current->getEnabled()) return false;
    return true;
}
}

bool SSNewUIPrefsSession::begin()
{
    if (mOpen) return true;
    mMain = LLFloaterReg::getTypedInstance<LLFloaterPreference>("preferences");
    mGraphics = LLFloaterReg::getTypedInstance<LLFloaterPreferenceGraphicsAdvanced>("prefs_graphics_advanced");
    mCamera = LLFloaterReg::getTypedInstance<LLFloaterPreferenceViewAdvanced>("prefs_view_advanced");
    mProxy = LLFloaterReg::getTypedInstance<LLFloaterPreferenceProxy>("prefs_proxy");
    if (!mMain || !mGraphics || !mCamera || !mProxy) return false;
    // (Preferences' onOpen focuses its filter line: the hidden floaters never take the keyboard, ssnewui.h)
    SSNewUIKeepKeyboard keep;
    // No openFloater/showInstance: the registry controls supply callbacks, never a second window.
    for (auto* floater : {static_cast<LLFloater*>(mMain), static_cast<LLFloater*>(mGraphics),
                          static_cast<LLFloater*>(mCamera), static_cast<LLFloater*>(mProxy)}) floater->setVisible(false);
    mGraphics->onOpen(LLSD());
    SSNewUIPrefsAccess::beginProxy(mProxy);
    mProxyUsername = mProxy->getChild<LLUICtrl>("socks5_username")->getValue();
    mProxyPassword = mProxy->getChild<LLUICtrl>("socks5_password")->getValue();
    mMain->onOpen(LLSD());
    mMain->setFocus(false);
    mMain->saveSettings();
    mOpen = true;
    snapshotApplied();
    refresh();
    return true;
}
void SSNewUIPrefsSession::snapshotApplied()
{
    mApplied.clear();
    for (const auto& p : ssprefs::kPlacements)
    {
        if (!*p.binding || ssprefs::isChrome(p)) continue;
        const bool account = std::string_view(p.scope) == "account";
        if (LLControlVariablePtr variable = (account ? gSavedPerAccountSettings : gSavedSettings).getControl(p.binding))
            mApplied.emplace(std::string(account ? "a:" : "g:") + p.binding, variable->getValue());
    }
}
size_t SSNewUIPrefsSession::pendingChanges() const
{
    size_t changed = 0;
    for (const auto& [key, value] : mApplied)
    {
        const bool account = key[0] == 'a';
        if (LLControlVariablePtr variable = (account ? gSavedPerAccountSettings : gSavedSettings).getControl(key.substr(2)))
            if (!llsd_equals(variable->getValue(), value)) ++changed;
    }
    return changed;
}
bool SSNewUIPrefsSession::apply()
{
    // The classic OK keeps and saves the changes (and closes the hidden classic floater); a new
    // transaction then snapshots what Cancel puts back from here on. Nothing is written here.
    if (!mOpen) return false;
    if (!finish(true)) return false;
    return begin();
}
LLFloater* SSNewUIPrefsSession::meta(const std::string& name) const
{
    auto found = mMeta.find(name);
    return found == mMeta.end() ? nullptr : found->second.get();
}
void SSNewUIPrefsSession::refresh(bool universal)
{
    if (!mOpen || LLApp::isExiting()) return;
    mMain->updateForDraw();
    if (auto* graphics = mMain->findChild<LLPanelPreferenceGraphics>("display", true))
    { graphics->updateForDraw(); graphics->setPresetText(); }
    if (mVoiceActive)
        if (auto* voice = mMain->findChild<LLPanelVoiceDeviceSettings>("device_settings_panel", true)) voice->refresh();
    mGraphics->updateForDraw();
    mGraphics->refreshEnabledGraphics();
    mCamera->updateCameraControl(gAgentCamera.getCameraOffsetInitial());
    mCamera->updateFocusControl(gAgentCamera.getFocusOffsetInitial());
    if (mActiveArea == "Performance" || universal)
    {
        if (auto* perf = dynamic_cast<LLFloaterPerformance*>(meta("performance"))) perf->updateForDraw();
        if (auto* lag = dynamic_cast<LLFloaterLagMeter*>(meta("lagmeter"))) lag->updateForDraw();
    }
    if (mActiveArea == "Debug settings" || universal)
        if (auto* debug = dynamic_cast<LLFloaterSettingsDebug*>(meta("settings_debug"))) debug->updateForDraw();
    // Finish an explicitly started diagnostics job even after navigating away.
    if (auto* report = dynamic_cast<LLFloaterReportBug*>(meta("report_bug")))
    {
        report->updateForDraw();
        if (mActiveArea == "Report a problem" && LLTimer::getTotalSeconds() >= mNextPayload)
        { report->refreshNativePayload(); mNextPayload = LLTimer::getTotalSeconds() + 1.; }
    }
    SSNewUIPrefsAccess::refreshGameControl(mMain->findChild<LLPanelPreferenceGameControl>("game_control", true));
}
void SSNewUIPrefsSession::refreshExternal(const std::string& area)
{
    if (!mOpen || LLApp::isExiting()) return;
    if (area == "Graphics") mGraphics->updateForDraw();   // self-throttled to 1 s
}
LLView* SSNewUIPrefsSession::owner(const ssprefs::Placement& p) const
{
    const std::string_view name(p.owner);
    if (name == "prefs_graphics_advanced") return mGraphics;
    if (name == "prefs_view_advanced") return mCamera;
    if (name == "prefs_proxy") return mProxy;
    if (name == "preferences") return mMain;
    return meta(std::string(name));
}
LLView* SSNewUIPrefsSession::view(const ssprefs::Placement& p) const
{
    if (const auto found = mViews.find(&p); found != mViews.end())
        if (LLView* cached = found->second.get())
            return cached;
    LLView* resolved = resolveView(p);
    if (resolved)
        mViews[&p] = resolved->getHandle();
    return resolved;
}
LLView* SSNewUIPrefsSession::resolveView(const ssprefs::Placement& p) const
{
    LLView* scope = owner(p);
    if (!scope) return nullptr;
    std::istringstream path(p.ancestors);
    std::string component;
    while (std::getline(path, component, '/'))
    {
        if (component.empty()) continue;
        // Filename panels take their instance name from the referring node. A
        // harmless layout wrapper may disappear on a platform; resolve within scope.
        auto* child = scope->findChildView(component, true);
        if (!child) return nullptr;
        scope = child;
    }
    if (!*p.name) return dynamic_cast<LLUICtrl*>(findBound(scope, p.binding));
    // Duplicate names exist in the source (privacy checkboxes and camera reset
    // actions). LLView's child list is reverse XUI order; preserve each placement.
    int occurrence = 0;
    for (auto it = scope->getChildList()->rbegin(); it != scope->getChildList()->rend(); ++it)
        if ((*it)->getName() == p.instanceName && occurrence++ == p.occurrence)
            return *it;
    return nullptr;
}
LLUICtrl* SSNewUIPrefsSession::control(const ssprefs::Placement& p) const
{
    return dynamic_cast<LLUICtrl*>(view(p));
}
ssprefs::State SSNewUIPrefsSession::read(const ssprefs::Placement& p)
{
    ssprefs::State state;
    LLView* source = view(p);
    if (!source) return state;
    if (std::string_view(p.kind) == "stat_bar" || std::string_view(p.kind) == "stat_view")
    { state.available = state.enabled = true; state.label = p.label; return state; }
    LLUICtrl* ctrl = dynamic_cast<LLUICtrl*>(source);
    if (!ctrl) return state;
    state.available = true;
    state.visible = ctrl->getVisible();
    state.enabled = enabledInPanel(ctrl, owner(p)) && (std::string_view(p.owner) == "performance" ? ctrl->getVisible() : visibleInPanel(ctrl, owner(p)));
    // A greyed setting row cannot be clicked, so nothing else would ever say why: name the original
    // view that greys it, once per row and state (the background-pause report).
    if (*p.binding)
    {
        static std::map<const ssprefs::Placement*, std::string> s_said;
        std::string why;
        if (!state.enabled)
            for (LLView* v = ctrl; v && v != owner(p); v = v->getParent())
            {
                if (!v->getEnabled()) { why = "disabled at " + v->getName(); break; }
                if (!v->getVisible() && !dynamic_cast<LLTabContainer*>(v->getParent())) { why = "hidden at " + v->getName(); break; }
            }
        std::string& said = s_said[&p];
        if (why != said)
        {
            if (!why.empty())
                LL_INFOS("NewUIPrefs") << "row " << p.name << " (" << p.binding << ", " << p.area << ") greyed: original control "
                                       << why << LL_ENDL;
            said = why;
        }
    }
    if (std::string_view(p.kind) == "sl_inventory_item_drop_target" || std::string_view(p.kind) == "fs_copytrans_inventory_drop_target")
        state.enabled = enabledInPanel(ctrl->getParent(), owner(p)) && visibleInPanel(ctrl, owner(p)) && LLStartUp::getStartupState() == STATE_STARTED;
    state.label = p.label;
    state.tooltip = ctrl->getToolTip();
    state.refreshable = SSNewUIPrefsAccess::refreshable(ctrl);
    LLSD value = ctrl->getValue();
    // A checkbox shows -- and the toggle flips from -- its SETTING, not the widget: the widget can lose
    // the setting's value (the background-pause report: widget off, setting on), and a toggle read from
    // the widget then writes the value the setting already holds, so nothing changes in either direction.
    if (auto* check = dynamic_cast<LLCheckBoxCtrl*>(ctrl))
        if (auto* variable = check->getControlVariable(); variable && variable->getValue().asBoolean() != value.asBoolean())
        {
            LL_WARNS("NewUIPrefs") << "checkbox " << p.name << " showed " << value.asBoolean() << " but its setting "
                                   << variable->getName() << " is " << variable->getValue().asBoolean()
                                   << ": resynced from the setting" << LL_ENDL;
            check->setValue(variable->getValue());
            value = LLSD(variable->getValue().asBoolean());
        }
    state.value = value.asString();
    state.checked = value.asBoolean();
    // A colour shows as its swatch (decision 8): its value as "#rrggbb".
    if (dynamic_cast<LLColorSwatchCtrl*>(ctrl) && value.isArray())
    {
        const LLColor4 colour(value);
        char hex[8];
        snprintf(hex, sizeof(hex), "#%02x%02x%02x", int(llclamp(colour.mV[VRED], 0.f, 1.f) * 255.f + .5f),
                 int(llclamp(colour.mV[VGREEN], 0.f, 1.f) * 255.f + .5f), int(llclamp(colour.mV[VBLUE], 0.f, 1.f) * 255.f + .5f));
        state.value = hex;
    }
    // A checkbox's or button's own label is the classic one ("View Display Names"); in English the
    // catalog's tidied form (settings_layout.py tidy_labels: sentence case, no trailing colon, plain
    // words) is that same label, so it is used. Another language keeps its translated label, and
    // the one button that relabels itself (the controller page's List view / Diagram view) its own.
    const bool english = LLUI::getLanguage().compare(0, 2, "en") == 0;
    // (A blank label -- a classic grid's checkbox, named by the grid's headings -- never replaces it.)
    const auto blank = [](const std::string& text) { return text.find_first_not_of(" \t\r\n") == std::string::npos; };
    if (auto* button = dynamic_cast<LLButton*>(ctrl); button && !blank(button->getLabelUnselected()) && (!english || std::string_view(p.name) == "view_toggle"))
        state.label = button->getLabelUnselected();
    if (auto* check = dynamic_cast<LLCheckBoxCtrl*>(ctrl); check && !blank(check->getLabel()) && !english)
        state.label = check->getLabel();
    if (auto* line = dynamic_cast<LLLineEditor*>(ctrl); line && SSNewUIPrefsAccess::password(line)) state.value.clear();
    if (auto* text = dynamic_cast<LLTextBase*>(ctrl); text && text->getReadOnly()) { state.enabled = false; state.readOnly = true; }
    if (std::string_view(p.owner) == "settings_debug")
        if (auto* label = ctrl->findChild<LLTextBox>("SpinCtrl Label", false)) state.label = label->getText();
    if (auto* number = dynamic_cast<LLF32UICtrl*>(ctrl))
    {
        state.minimum = number->getMinValue(); state.maximum = number->getMaxValue(); state.increment = number->getIncrement();
    }
    if (auto* combo = dynamic_cast<LLComboBox*>(ctrl))
        for (auto* item : combo->getAllData())
            state.choices.push_back({itemLabel(item), item->getEnabled(), item->getSelected(), -1, item->getValue().asString()});
    if (auto* radio = dynamic_cast<LLRadioGroup*>(ctrl))
    {
        int index = 0;
        for (auto it = radio->getChildList()->rbegin(); it != radio->getChildList()->rend(); ++it)
            if (auto* check = dynamic_cast<LLCheckBoxCtrl*>(*it))
            {
                std::string label = check->getLabel().empty() ? check->getName() : check->getLabel();
                if (std::string_view(p.name) == "graphics_quality") label = std::to_string(index) + (index == 0 ? " · Fastest" : index == 6 ? " · Best quality" : "");
                state.choices.push_back({label, check->getEnabled(), index++ == radio->getSelectedIndex()});
            }
    }
    if (auto* list = dynamic_cast<LLScrollListCtrl*>(ctrl))
    {
        const auto items = list->getAllData();
        if(!mListOffsets.count(ctrl))
            for(size_t i=0;i<items.size();++i)if(items[i]->getSelected()){mListOffsets[ctrl]=(i/96)*96;break;}
        size_t& first = mListOffsets[ctrl];
        if (first >= items.size()) first = 0;
        state.choiceFirst = first; state.choiceCount = items.size();
        for (size_t i = first; i < std::min(first + 96, items.size()); ++i)
            state.choices.push_back({itemLabel(items[i]), items[i]->getEnabled(), items[i]->getSelected(), int(i)});
    }
    if (auto* variable = ctrl->getControlVariable())
    {
        // A bound layout panel is a section, not an editor. Actions and code-bound
        // server settings must never acquire a misleading default marker.
        state.resettable = *p.binding && !ssprefs::isChrome(p) && std::string_view(p.kind) != "panel";
        state.modified = state.resettable && !llsd_equals(variable->getValue(), variable->getDefault());
        state.defaultValue = variable->getDefault().asString();
        if (variable->getDefault().isBoolean()) state.defaultValue = variable->getDefault().asBoolean() ? "true" : "false";
        // #703 decision 16: UIScaleFactor's default is Automatic's pick on this screen, not the declared 1.0.
        if (state.resettable && std::string_view(p.binding) == "UIScaleFactor" && gViewerWindow)
            state.modified = uisize::sliderRowModified(gSavedSettings.getS32("UIScaleMode"), (F32)variable->getValue().asReal(),
                                                       gViewerWindow->getAutomaticUIScale());
    }
    return state;
}
bool SSNewUIPrefsSession::edit(const ssprefs::Placement& p, const std::string& input)
{
    if (!permitted(p))
    {
        LL_WARNS("NewUIPrefs") << "edit refused: " << p.name << " (" << p.binding << ") is held off by another setting" << LL_ENDL;
        return false;
    }
    if (!selectSourcePage(p))
    {
        LL_WARNS("NewUIPrefs") << "edit refused: " << p.name << " (" << p.binding << "): its page in " << p.owner
                               << " could not be selected" << LL_ENDL;
        return false;
    }
    LLUICtrl* ctrl = control(p);
    if (!ctrl || (!enabledInPanel(ctrl, owner(p)) || !visibleInPanel(ctrl, owner(p))))
    {
        LL_WARNS("NewUIPrefs") << "edit refused: " << p.name << " (" << p.binding << ") "
                               << (!ctrl ? "has no original control" : !enabledInPanel(ctrl, owner(p)) ? "is disabled" : "is hidden")
                               << " in " << p.owner << LL_ENDL;
        return false;
    }
    if (auto* combo = dynamic_cast<LLComboBox*>(ctrl))
    {
        size_t consumed = 0; int index;
        try { const double value = std::stod(input, &consumed); if (!std::isfinite(value) || std::floor(value) != value || value < 0 || value > double(std::numeric_limits<int>::max())) return false; index = int(value); } catch (...) { return false; }
        auto items = combo->getAllData();
        if (consumed != input.size() || index < 0 || size_t(index) >= items.size() || !items[index]->getEnabled()) return false;
        return SSNewUIPrefsAccess::commit(ctrl, items[index]->getValue());
    }
    if (auto* radio = dynamic_cast<LLRadioGroup*>(ctrl))
    {
        size_t consumed = 0; int index;
        try { const double value = std::stod(input, &consumed); if (!std::isfinite(value) || std::floor(value) != value || value < 0 || value > double(std::numeric_limits<int>::max())) return false; index = int(value); } catch (...) { return false; }
        const auto state = read(p);
        if (consumed != input.size() || index < 0 || size_t(index) >= state.choices.size() || !state.choices[index].enabled) return false;
        const LLSD before = radio->getValue();
        if (!radio->setSelectedIndex(index, true)) return false;
        const LLSD candidate = radio->getValue();
        radio->setValue(before);
        return SSNewUIPrefsAccess::commit(ctrl, candidate);
    }
    if (auto* number = dynamic_cast<LLF32UICtrl*>(ctrl))
    {
        size_t consumed = 0; double value;
        try { value = std::stod(input, &consumed); } catch (...) { return false; }
        if (consumed != input.size() || !std::isfinite(value)) return false;
        value = std::clamp(value, double(number->getMinValue()), double(number->getMaxValue()));
        return SSNewUIPrefsAccess::commit(ctrl, LLSD(value));
    }
    if (dynamic_cast<LLCheckBoxCtrl*>(ctrl))
    {
        // Applies live: the original control's commit writes its setting. Verified -- a commit that
        // left the setting where it was (the background-pause report) writes it here and says so.
        const bool want = input == "1" || input == "true" || input == "on";
        // A checkbox the XUI left without its setting (its control_name found nothing when the floater
        // was built) only flips the widget: bind it to the row's setting first.
        if (!ctrl->getControlVariable() && *p.binding)
        {
            LLControlVariablePtr bound = (std::string_view(p.scope) == "account" ? gSavedPerAccountSettings : gSavedSettings).getControl(p.binding);
            LL_WARNS("NewUIPrefs") << "checkbox " << p.name << " had no setting bound; binding " << p.binding
                                   << (bound ? "" : " failed: no such setting") << LL_ENDL;
            if (bound) ctrl->setControlVariable(bound.get());
        }
        if (!SSNewUIPrefsAccess::commit(ctrl, LLSD(want))) return false;
        if (auto* variable = ctrl->getControlVariable(); variable && variable->getValue().asBoolean() != want)
        {
            LL_WARNS("NewUIPrefs") << "checkbox " << p.name << ": the control's commit did not reach " << variable->getName()
                                   << " (enabled " << ctrl->getEnabled() << "); set directly" << LL_ENDL;
            variable->setValue(LLSD(want));
            ctrl->setValue(variable->getValue());
        }
        return true;
    }
    if (dynamic_cast<LLLineEditor*>(ctrl) || dynamic_cast<LLTextEditor*>(ctrl) || dynamic_cast<LLSearchEditor*>(ctrl))
        return SSNewUIPrefsAccess::commit(ctrl, LLSD(input));
    return false;
}
bool SSNewUIPrefsSession::reset(const ssprefs::Placement& p)
{
    if (!permitted(p)) return false;
    if (!read(p).resettable) return false;
    auto* ctrl = control(p);
    // #703 decision 16: the UI size's reset returns to Automatic, through the Interface size row's own callback.
    if (ctrl && std::string_view(p.binding) == "UIScaleFactor")
    {
        auto* size = mMain ? mMain->findChild<LLComboBox>("ui_size_combo", true) : nullptr;
        return size && SSNewUIPrefsAccess::commit(size, LLSD("auto"));
    }
    if (auto* button = dynamic_cast<LLButton*>(ctrl); button && read(p).enabled)
        return ssprefs::clickToBoolean(*button, ctrl->getControlVariable()->getDefault().asBoolean());
    return ctrl && enabledInPanel(ctrl, owner(p)) && visibleInPanel(ctrl, owner(p)) && SSNewUIPrefsAccess::commit(ctrl, ctrl->getControlVariable()->getDefault());
}
bool SSNewUIPrefsSession::act(const ssprefs::Placement& p)
{
    if (!permitted(p)) return false;
    if (!selectSourcePage(p)) return false;
    auto* ctrl = control(p);
    if (!ctrl || (!enabledInPanel(ctrl, owner(p)) || !visibleInPanel(ctrl, owner(p)))) return false;
    if (auto* texture = dynamic_cast<LLTextureCtrl*>(ctrl)) { texture->showPicker(true); return true; }
    if (auto* swatch = dynamic_cast<LLColorSwatchCtrl*>(ctrl)) { swatch->showPicker(true); return true; }
    if (auto* icon = dynamic_cast<LLIconCtrl*>(ctrl))
    { icon->handleMouseDown(1, 1, MASK_NONE); icon->handleMouseUp(1, 1, MASK_NONE); return true; }
    if (!dynamic_cast<LLButton*>(ctrl)) return false;
    ctrl->onCommit(); // original callback, including confirmation, secure credentials and custom actions
    return true;
}
bool SSNewUIPrefsSession::selectCell(const ssprefs::Placement& p, int row, int column)
{
    if (!permitted(p)) return false;
    if (!selectSourcePage(p)) return false;
    auto* list = dynamic_cast<LLScrollListCtrl*>(control(p));
    if (!list || (!enabledInPanel(list, owner(p)) || !visibleInPanel(list, owner(p)))) return false;
    auto* item = list->getItemByIndex(row);
    if (!item || !item->getEnabled() || column < 0 || column >= item->getNumColumns()) return false;
    SSNewUIPrefsAccess::selectCell(list, item, column);
    if (std::string_view(p.kind) == "name_list") mListSelection[list] = item->getUUID();
    if (std::string_view(p.file) == "panel_preferences_game_control.xml")
    {
        auto* panel = mMain->findChild<LLPanelPreferenceGameControl>("game_control", true);
        if (!panel) return false;
        SSNewUIPrefsAccess::gameCell(panel, list);
    }
    else list->onCommit();
    return true;
}
void SSNewUIPrefsSession::selectControllerInput(int input)
{
    if (!mMain) return;
    // The native input selector replaces the controller diagram's click; its
    // existing inspector callbacks still own mappings, tuning and validation.
    SSNewUIPrefsAccess::selectInput(mMain->findChild<LLPanelPreferenceGameControl>("game_control", true), input);
}
bool SSNewUIPrefsSession::finish(bool accept, bool appQuitting)
{
    if (!mOpen) return true;
    mViews.clear();
    configureGameControls(false);
    showAudioDevices(false);
    if (!mScreenshotSource.empty()) SSRmlUiAtlas::instance().forgetViewerImageSource(mScreenshotSource);
    mScreenshotSource.clear();
    mShotTracker = {};
    if (appQuitting)
    {
        mMain->onClose(true);
        SSNewUIPrefsAccess::quitProxy(mProxy);
        mOpen = false;
        return true;
    }
    if (!accept)
    {
        mProxy->getChild<LLUICtrl>("socks5_username")->setValue(mProxyUsername);
        mProxy->getChild<LLUICtrl>("socks5_password")->setValue(mProxyPassword);
    }
    if (accept)
    {
        if (!mMain->canClose()) return false;
        SSNewUIPrefsAccess::acceptProxy(mProxy);
        mMain->onBtnOK(LLSD());
    }
    else mMain->onBtnCancel(LLSD());
    mMain->setVisible(false);
    mOpen = false;
    return true;
}

LLFloater* SSNewUIPrefsSession::activeTool() const
{
    auto* focus = dynamic_cast<LLView*>(gFocusMgr.getKeyboardFocus());
    auto* floater = focus && gFloaterView ? gFloaterView->getParentFloater(focus) : nullptr;
    if (!floater || !floater->getVisible() || floater == mMain || floater == mGraphics || floater == mProxy || floater == mCamera) return nullptr;
    return floater;
}

void SSNewUIPrefsSession::configureGameControls(bool enabled)
{
    if (mMain) SSNewUIPrefsAccess::configuring(mMain->findChild<LLPanelPreferenceGameControl>("game_control", true), enabled);
}

bool SSNewUIPrefsSession::invertSelectedAxis(const ssprefs::Placement& p, int row)
{
    if (!permitted(p)) return false;
    if (std::string_view(p.name) != "action_mappings_axes") return false;
    auto* list = dynamic_cast<LLScrollListCtrl*>(control(p));
    auto* panel = mMain ? mMain->findChild<LLPanelPreferenceGameControl>("game_control", true) : nullptr;
    if (!list || !panel || !read(p).enabled) return false;
    auto* item = list->getItemByIndex(row);
    auto* column = list->getColumn("invert");
    auto* cell = item && column ? item->getColumn(column->mIndex) : nullptr;
    if (!cell) return false;
    const bool before = cell->getValue().asBoolean();
    cell->handleClick(); // original embedded checkbox owns its enabled check and toggle
    if (cell->getValue().asBoolean() == before) return false;
    SSNewUIPrefsAccess::selectCell(list, item, column->mIndex);
    cell->onCommit();
    SSNewUIPrefsAccess::gameCell(panel, list);
    return true;
}

void SSNewUIPrefsSession::showAudioDevices(bool visible)
{
    auto* voice = mMain ? mMain->findChild<LLPanelVoiceDeviceSettings>("device_settings_panel", true) : nullptr;
    bool voiceEnabled=true;
    if(mMain)if(LLUICtrl* toggle=mMain->findChild<LLUICtrl>("enable_voice_check",true))voiceEnabled=toggle->getValue().asBoolean();
    const bool wanted = voice && visible && voiceEnabled && voice->getVisible();
    if (wanted != mVoiceActive)
    {
        mVoiceActive = wanted;
        voice->onVisibilityChange(wanted); // original tuning initialise/cleanup and device callbacks
    }
}
void SSNewUIPrefsSession::prepare(const ssprefs::Placement& p, bool force)
{
    auto* ctrl = control(p);
    if (!ctrl || !dynamic_cast<LLComboBox*>(ctrl)) return;
    const auto state = read(p);
    if (!state.enabled || !state.refreshable) return;
    if (force || mPrepared.insert(ctrl).second) SSNewUIPrefsAccess::prepare(ctrl);
}

void SSNewUIPrefsSession::inventoryDrop(const ssprefs::Placement& p, bool drop, EDragAndDropType type, void* cargo, EAcceptance* accept)
{
    *accept = ACCEPT_NO;
    if (!permitted(p)) return;
    const std::string_view kind(p.kind);
    if (kind != "texture_picker" && kind != "sl_inventory_item_drop_target" && kind != "fs_copytrans_inventory_drop_target") return;
    auto* ctrl = control(p);
    if (!ctrl || !read(p).enabled) return;
    std::string tooltip;
    // The original drop widget performs asset-type, ownership and permission checks
    // and invokes its original callback. Native code never assigns the backing key.
    ctrl->handleDragAndDrop(ctrl->getRect().getWidth()/2, ctrl->getRect().getHeight()/2,
                           MASK_NONE, drop, type, cargo, accept, tooltip);
}

void SSNewUIPrefsSession::activate(const std::string& area, const std::string& group)
{
    mActiveArea = area; mActiveGroup = group;
    // The meta floaters' onOpen is written for a floater the user opened: Report a problem's focuses its summary.
    // Built here out of sight -- by the first search results page that lists one of their rows, too -- they never
    // take the keyboard from the field being typed in (ssnewui.h SSNewUIKeepKeyboard).
    SSNewUIKeepKeyboard keep;
    std::vector<std::string> wanted;
    if (area == "Performance") wanted = {"performance", "stats", "scene_load_stats", "lagmeter"};
    else if (area == "About Slipstream") wanted = {"about"};
    else if (area == "Report a problem") wanted = {"report_bug", "sl_telemetry"};
    else if (area == "Debug settings") wanted = {"settings_debug"};
    for (const auto& name : wanted)
        if (!meta(name))
        {
            auto* instance = LLFloaterReg::getInstance(name == "about" ? "sl_about" : name, name == "settings_debug" ? LLSD(mDebugScope) : LLSD());
            if (!instance) continue;
            mMeta[name] = instance->getHandle();
            instance->setVisible(false);
            instance->onOpen(LLSD());
            instance->setFocus(false);
        }
    if (area == "Performance" && meta("performance") && mPerformanceGroup != group)
    {
        mPerformanceGroup = group;
        auto* perf = dynamic_cast<LLFloaterPerformance*>(meta("performance"));
        const std::map<std::string, std::string> pages = {{"Graphics quick settings", "panel_performance_preferences"},
            {"Auto tuning", "panel_performance_autoadjustments"}, {"Nearby avatars", "panel_performance_nearby"},
            {"Avatar complexity", "panel_performance_complexity"}, {"HUDs", "panel_performance_huds"}, {"Capture", "panel_performance_timings"}};
        auto found = pages.find(group);
        if (found != pages.end())
        { if (auto* panel = perf->findChild<LLPanel>(found->second, true)) perf->showSelectedPanel(panel); }
        else perf->showMainPanel();
    }
}
bool SSNewUIPrefsSession::selectSourcePage(const ssprefs::Placement& p)
{
    activate(p.area, std::string_view(p.owner) == "performance" ? p.group : mActiveGroup);
    auto* source = view(p);
    // Preserve original tab callbacks (report consent/payload and follow-up refresh).
    for (auto* current = source; current; current = current->getParent())
        if (auto* tabs = dynamic_cast<LLTabContainer*>(current->getParent()))
            if (auto* panel = dynamic_cast<LLPanel*>(current); panel && tabs->getCurrentPanel()!=panel && !tabs->selectTabPanel(panel)) return false;
    mTabSelections[std::string(p.area)+"/"+p.tab]=&p;
    return source != nullptr;
}
void SSNewUIPrefsSession::pageList(const ssprefs::Placement& p, int direction)
{
    if (auto* ctrl = control(p))
    {
        size_t& first = mListOffsets[ctrl];
        if (direction < 0) first = first >= 96 ? first - 96 : 0;
        else if (auto* list = dynamic_cast<LLScrollListCtrl*>(ctrl); list && first + 96 < size_t(list->getItemCount())) first += 96;
    }
}
bool SSNewUIPrefsSession::avatarAction(const ssprefs::Placement& p, int /*row*/, const std::string& action)
{
    if (std::string_view(p.owner) != "performance") return false;
    if (!selectSourcePage(p)) return false;
    auto* list = dynamic_cast<LLScrollListCtrl*>(control(p));
    const auto selected = mListSelection.find(list);
    auto* perf = dynamic_cast<LLFloaterPerformance*>(meta("performance"));
    if (!list || !perf || selected == mListSelection.end() || !read(p).enabled) return false;
    // Lists can reorder between refresh and click. Resolve the selected identity,
    // never a stale visible row number, before the original custom action.
    bool present = false;
    for (auto* item : list->getAllData()) if (item->getUUID() == selected->second && item->getEnabled()) { present = true; break; }
    if (!present) return false;
    if (action == "detach" && std::string_view(p.name) != "nearby_list") perf->detachObject(selected->second);
    else if (std::string_view(p.name) == "nearby_list" && (action == "always" || action == "never" || action == "default")) perf->onCustomAction(LLSD(action), selected->second);
    else return false;
    return true;
}

void SSNewUIPrefsSession::openCrashReport()
{
    activate("Report a problem");
    if (auto* report = dynamic_cast<LLFloaterReportBug*>(meta("report_bug"))) report->openCrashReport();
}
ssprefs::ReportShot SSNewUIPrefsSession::screenshot(double now)
{
    // The preview used to be asked for once, in the page's full pass: the first ask finds the picture
    // not on the GPU yet (it uploads only while asked for, ssrmluiwaiting.h), and nothing asked again,
    // so it never appeared. The page now asks on every poll while the report tabs are shown.
    ssprefs::ReportShot shot;
    std::string source;
    auto* report = dynamic_cast<LLFloaterReportBug*>(meta("report_bug"));
    if (report)
    {
        LLViewerTexture* texture = report->nativeScreenshot();   // (takes the shot a hidden open left wanted)
        shot.attach = report->nativeScreenshotAttached();
        const bool capturing = report->nativeScreenshotCapturing();
        mShotTracker.observe(report->nativeScreenshotGeneration(), now);   // a new shot: its own clock
        if (mShotTracker.ask(texture != nullptr))
            source = SSRmlUiAtlas::instance().viewerImageSource(texture, 320.f * 180.f);
        using Outcome = ssprefs::ReportShotTracker::Outcome;
        switch (mShotTracker.settle(shot.attach, capturing, texture != nullptr, !source.empty(), now))
        {
            case Outcome::Shown:
                LL_INFOS("ReportBug") << "Screenshot preview available in Settings after "
                                      << std::lround((now - mShotTracker.since) * 1000.) << " ms (shot "
                                      << mShotTracker.generation << ")" << LL_ENDL;
                break;
            case Outcome::GaveUp:
                LL_WARNS("ReportBug") << "Screenshot preview given up after " << ssprefs::ReportShotTracker::kGiveUp
                                      << " s (shot " << mShotTracker.generation << "): the picture never became resident "
                                      << "for the interface (atlas upload or its viewer-image pool refused it); "
                                      << "the screenshot itself is still attached" << LL_ENDL;
                break;
            case Outcome::None:
                LL_WARNS("ReportBug") << "Screenshot preview given up (shot " << mShotTracker.generation
                                      << "): no picture was captured (see 'Screenshot capture failed' above)" << LL_ENDL;
                break;
            case Outcome::Pending:
                break;
        }
        if (mShotTracker.outcome == Outcome::GaveUp)
            shot.problem = "The preview could not be shown (the picture did not reach the graphics card). The screenshot is still attached.";
        else if (mShotTracker.outcome == Outcome::None)
            shot.problem = "No screenshot was captured. Retake to try again.";
        shot.waiting = shot.attach && source.empty() && shot.problem.empty();
    }
    if (!shot.attach) source.clear();
    shot.source = source;
    if (source != mScreenshotSource)
    {
        if (!mScreenshotSource.empty()) SSRmlUiAtlas::instance().forgetViewerImageSource(mScreenshotSource);
        mScreenshotSource = source;
    }
    return shot;
}

void SSNewUIPrefsSession::selectDebugScope(const std::string& scope)
{
    if (scope != "all" && scope != "base" && scope != "account" && scope != "skin") return;
    if (scope != mDebugScope) { mDebugScope = scope; mMeta.erase("settings_debug"); }
    activate("Debug settings");
}

bool SSNewUIPrefsSession::permitted(const ssprefs::Placement& p) const
{
    return ssprefs::dependencyAllowed(p,[this](const std::string& key) {
        for (const auto& candidate : ssprefs::kPlacements)
            if (ssprefs::settingId(candidate) == key)
                if (LLUICtrl* ctrl = control(candidate)) return ssprefs::numberValue(ctrl->getValue().asString());
        return 0.;
    });
}
bool SSNewUIPrefsSession::selectNativeTab(const std::string& area,const std::string& tab)
{
    const std::string key=area+"/"+tab;
    if(mNativeAreaTab==key)return true;
    if(const auto previous=mTabSelections.find(key); previous!=mTabSelections.end())
    {
        if(!selectSourcePage(*previous->second))return false;
        mNativeAreaTab=key;return true;
    }
    std::map<std::string,size_t> populations;
    for(const auto& p:ssprefs::kPlacements)if(area==p.area&&tab==p.tab)++populations[p.file];
    const ssprefs::Placement* selected=nullptr;size_t weight=0;
    for(const auto& p:ssprefs::kPlacements)
        if(area==p.area && tab==p.tab && control(p) && populations[p.file]>weight){selected=&p;weight=populations[p.file];}
    if(!selected)return true; // metric-only collections use the numeric model, not LLUICtrl
    if(!selectSourcePage(*selected))return false;
    mNativeAreaTab=key;return true;
}
// The hidden "load preset" floater the presets list is read from. Held by handle: LLFloaterReg destroys it
// during shutdown, and a raw pointer here was called through after that (exit crash, 2026-11-25). Never
// (re)created once the app is quitting.
LLFloater* SSNewUIPrefsSession::presetLoader()
{
    if (LLFloater* f = mPresetLoader.get()) return f;
    if (LLApp::isExiting()) return nullptr;
    SSNewUIKeepKeyboard keep;   // (a hidden floater's onOpen never takes the keyboard from the field being typed in)
    LLFloaterLoadPrefPreset* f = LLFloaterReg::getTypedInstance<LLFloaterLoadPrefPreset>("load_pref_preset", LLSD(PRESETS_GRAPHIC));
    if (!f) return nullptr;
    f->setVisible(false); f->onOpen(LLSD(PRESETS_GRAPHIC));
    mPresetLoader = f->getHandle();
    return f;
}

std::vector<ssprefs::Choice> SSNewUIPrefsSession::graphicsPresets()
{
    LLFloater* loader = presetLoader();
    if (!loader) return {};
    std::vector<ssprefs::Choice> result;
    if (LLComboBox* combo = loader->findChild<LLComboBox>("preset_combo",true))
        for (LLScrollListItem* item : combo->getAllData()) result.push_back({itemLabel(item),item->getEnabled(),item->getSelected()});
    return result;
}
bool SSNewUIPrefsSession::loadGraphicsPreset(int index)
{
    LLFloater* loader = presetLoader(); if (!loader) return false;
    LLComboBox* combo = loader->findChild<LLComboBox>("preset_combo",true);
    if (!combo || index < 0) return false;
    const auto items = combo->getAllData();
    if (size_t(index) >= items.size() || !items[size_t(index)]->getEnabled()) return false;
    if (!SSNewUIPrefsAccess::commit(combo,items[size_t(index)]->getValue())) return false;
    loader->getChild<LLButton>("ok")->onCommit(); // original load/validation path
    return true;
}
