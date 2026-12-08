// Task-atlas Preferences: one native window; existing controls keep commit/validation authority.
#include "llviewerprecompiledheaders.h"
#include "llapp.h"
#include "llvkhitch.h"   // VK_UI_HITCH_SCOPE: Settings sync sub-sections
#include "ssnewui.h"   // SSNewUIKeepKeyboard
#include "ssnewuiwindow.h"
#include "ssnewuiwindowkinds.h"
#include "ssnewuiwindowdocs.h"
#include "ssnewuiprefsadapter.h"
#include "ssnewuiprefscatalog.h"
#include "ssnewuiprefsview.h"
#include "ssnewuiprefsrowbind.h"
#include "ssnewuiprefslayout.h"
#include "ssnewuiprefsreport.h"
#include "slkeycommands.h"
#include "ssnewuiprefssearch.h"
#include "ssnewuisettingspanels.h"
#include "ssnewuisettingsview.h"
#include "ssnewuimetricsexplorer.h"
#include "ssnewuimetricscatalog.h"
#include "ssnewuimetrics.h"
#include "ssnewuiholds.h"
#include "llholdbacks.h"
#include "llviewercontrol.h"
#include "llviewerwindow.h"
#include "llstartup.h"
#include "llbutton.h"
#include "llfloater.h"
#include <RmlUi/Core/Input.h>
#include "llsdutil.h"
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <array>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <set>

namespace
{
constexpr size_t kPageSize = 64; // page feature/group roots; expand only visible configurations
constexpr char kAreaSetting[] = "UINewPreferencesArea";
std::map<std::string, LLSD> gStartupValues;
int gStartupProjectorCapacity = 16;
ssprefs::SearchIndex sSearchIndex; // the catalog folded once for the Settings search (ssnewuiprefssearch.h)

class PreferencesWindow final : public SSNewUIWindow
{
public:
    PreferencesWindow()
    {
        mFilter.area = ssprefs::kAreas[0];
        if (LLStartUp::getStartupState() == STATE_STARTED)
        {
            const auto previous = gSavedPerAccountSettings.getString(kAreaSetting);
            for (const auto* area : ssprefs::kAreas) if (previous == area) mFilter.area = previous;
        }
        mStates.resize(std::size(ssprefs::kPlacements));
        chooseArea(mFilter.area);
    }
    ~PreferencesWindow() override { mSession.finish(false); }
    const char* rml() const override { static const std::string source=sssettings::document(SSNewUIWindowDocs::kPrefsRml);return source.c_str(); }
    const char* model() const override { return "prefs"; }
    bool bind(Rml::DataModelConstructor& m) override
    {
        if (!mSession.begin()) return false;
        m.Bind("search", &mSearch);
        m.Bind("scope", &mScope);
        m.Bind("changedOnly", &mFilter.changedOnly);
        m.Bind("heading", &mHeading);
        m.Bind("summary", &mSummary);
        m.Bind("status", &mStatus);
        m.Bind("footer", &mFooter);
        m.Bind("pending", &mPending);
        m.Bind("changedCount", &mChangedCount);
        m.Bind("graphics", &mGraphics);
        m.Bind("preset", &mPreset);
        m.Bind("debugScope", &mDebugScope);
        m.Bind("tip", &mTip);   // the tip card (syncTip)
        m.Bind("tipWhat", &mTipWhat);
        m.Bind("tipLow", &mTipLow);
        m.Bind("tipHigh", &mTipHigh);
        m.Bind("tipCost", &mTipCost);
        ssprefs::bindRows(m, mRows); // stage 3: the rows the page drew, read by their bound controls as rows[slot]
        m.BindEventCallback("debugScopeChanged", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
            if (mBuildingMarkup) return;   // (a rebuilt select's first option, not a choice: sync)
            mSession.selectDebugScope(mDebugScope); mResultAreas.erase("Debug settings"); mFirst = 0; requestRefresh();
        });
        m.BindEventCallback("area", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
        {
            if (a.empty()) return;
            const int index = a[0].Get<int>();
            if (index < 0 || index >= int(std::size(ssprefs::kAreas))) return;
            const std::string previousArea=mFilter.area,previousTab=mFilter.tab;
            chooseArea(ssprefs::kAreas[index]);if(mFilter.area!="Debug settings")mSession.activate(mFilter.area,mExplorer.page);
            if(!mSession.selectNativeTab(mFilter.area,mFilter.tab))
            {chooseArea(previousArea,previousTab);mSession.activate(previousArea,mExplorer.page);mStatus="Resolve the current value before switching areas.";dirty("status");return;}
            mControllerConfiguring = false;
            clearSearch(); mFilter.changedOnly = false; mFirst = 0; mHighlighted = -1;
            dirty("changedOnly");
            if (LLStartUp::getStartupState() == STATE_STARTED) gSavedPerAccountSettings.setString(kAreaSetting, mFilter.area);
            requestRefresh();
        });
        m.BindEventCallback("changedFilter", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
        {
            mFilter.changedOnly = !mFilter.changedOnly; mFirst = 0; dirty("changedOnly"); requestRefresh();
        });
        m.BindEventCallback("scopeChanged", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
        {
            mFirst = 0; requestRefresh();
        });
        m.BindEventCallback("page", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
        {
            if (a.empty()) return;
            auto selected = ssprefs::layoutUnits(ssprefs::kPlacements, mStates, mFilter);
            if (a[0].Get<int>() < 0) mFirst = mFirst > kPageSize ? mFirst - kPageSize : 0;
            else if (mFirst + kPageSize < selected.size()) mFirst += kPageSize;
            mScrollTop = true; requestRefresh();
        });
        m.BindEventCallback("tab", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a) {
            if(!a.empty())activateTab(a[0].Get<int>());
        });
        // A results group's header: leave the results for that page, at that setting.
        m.BindEventCallback("result", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a) {
            const int index=rowIndex(a);if(index<0)return;
            clearSearch();mFilter.changedOnly=false;dirty("changedOnly");mSession.forgetNativeTab();jump(index);
        });
        // A segmented control's part (two to four short choices): the choice's index, as the dropdown sends it.
        m.BindEventCallback("choose", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a) {
            const int index=rowIndex(a);if(index<0||a.size()<2)return;
            changedRow(index,mSession.edit(ssprefs::kPlacements[index],std::to_string(a[1].Get<int>())));
        });
        // A list on a slider (ssnewuiprefscontrols.h): the stop's position, and the source index of each
        // stop in the order they stand ("3,2,1,0" when a list runs high -> low in the classic files).
        m.BindEventCallback("stop", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& a) {
            if(!ssprefs::userChange(event))return;   // (a bound slider's own value moving, not the user)
            const int index=rowIndex(a);if(index<0||a.size()<3)return;
            int position=-1;try{position=int(std::lround(std::stod(event.GetParameter<Rml::String>("value",""))));}catch(const std::exception&){return;}
            std::vector<std::string> tokens;std::stringstream list(a[2].Get<Rml::String>());for(std::string t;std::getline(list,t,',');)tokens.push_back(t);
            if(position<0||size_t(position)>=tokens.size())return;
            const auto& p=ssprefs::kPlacements[index];
            const auto now=ssprefs::presentChoices(p,mSession.read(p));
            for(const auto& choice:now)if(choice.selected&&std::to_string(choice.token)==tokens[size_t(position)])return;   // already there
            changedRow(index,mSession.edit(p,tokens[size_t(position)]));
        });
        // A limit whose 0 is "No limit" / "Never" (ssnewuiprefscontrols.h zeroOff): its switch sets 0, or puts
        // back the last limit (the table's value the first time).
        m.BindEventCallback("zeroToggle", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a) {
            const int index=rowIndex(a);if(index<0)return;
            const auto& p=ssprefs::kPlacements[index];const auto* zero=ssprefs::zeroOff(p);if(!zero)return;
            const auto now=mSession.read(p);double value=0;try{value=std::stod(now.value);}catch(const std::exception&){}
            const std::string key=std::string("@zero:")+p.binding;
            if(std::lround(value)!=0){mFeatureValues[key]=now.value;changedRow(index,mSession.edit(p,"0"));return;}
            const auto kept=mFeatureValues.find(key);
            std::ostringstream on;on<<zero->on;
            changedRow(index,mSession.edit(p,kept!=mFeatureValues.end()&&ssprefs::numberValue(kept->second)!=0?kept->second:on.str()));
        });
        // A stepper's minus and plus: one step of the original control, through its validation.
        m.BindEventCallback("step", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a) {
            const int index=rowIndex(a);if(index<0||a.size()<2)return;
            const auto& p=ssprefs::kPlacements[index];const auto now=mSession.read(p);
            double value=0;try{value=std::stod(now.value);}catch(const std::exception&){}
            const double step=now.increment>0?now.increment:1.;
            value=std::clamp(value+step*a[1].Get<int>(),double(now.minimum),double(now.maximum));
            std::ostringstream text;text<<value;changedRow(index,mSession.edit(p,text.str()));
        });
        m.BindEventCallback("searchMore", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
            mSearchShown+=ssprefs::kSearchPage;requestRefresh();
        });
        m.BindEventCallback("expand", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a) {
            // A feature's rows by its id; a sound's UUID field by the sound's name (board 10d).
            const int index=rowIndex(a);if(index<0)return;const auto& p=ssprefs::kPlacements[index];
            const std::string id=ssprefs::soundSetting(p)||!*p.feature?"@"+std::string(p.name):std::string(p.feature);
            if(!mExpanded.erase(id))mExpanded.insert(id);
            requestRefresh();
        });
        m.BindEventCallback("featureToggle", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a) {
            const int index=rowIndex(a);if(index>=0)toggleFeature(index);
        });
        m.BindEventCallback("graphicsPreset", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
            if (mBuildingMarkup) return;   // (a rebuilt select's first option, not a choice: sync)
            try
            {
                const int index=std::stoi(event.GetParameter<Rml::String>("value","-1"));
                if(index>=0){mSession.loadGraphicsPreset(index);requestRefresh();return;}
                // The preset list's own actions (board 10b keeps Preset one dropdown): save, load, delete.
                const char* name=index==-2?"PrefSaveButton":index==-3?"PrefLoadButton":index==-4?"PrefDeleteButton":nullptr;
                if(name)for(size_t i=0;i<std::size(ssprefs::kPlacements);++i)
                    if(std::string_view(ssprefs::kPlacements[i].name)==name&&ssprefs::qualityPlacement(ssprefs::kPlacements[i])){changedRow(int(i),mSession.act(ssprefs::kPlacements[i]));break;}
            } catch(const std::exception&){}
        });
        m.BindEventCallback("liveCosts", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {mLiveCosts=!mLiveCosts;requestRefresh();});
        m.BindEventCallback("toggle", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
        {
            // Flip what the setting holds NOW (read at the click), not the last refresh's state: a
            // value changed elsewhere since (another window, a script, test control) must not make
            // the click write the value the setting already has.
            if (auto index = rowIndex(a); index >= 0)
            {
                const auto& p = ssprefs::kPlacements[index];
                const bool was = mSession.read(p).checked;
                // toggle(i, want): a part of a two-state pair asks for its own state; the part already chosen is no edit
                if (a.size() > 1 && (a[1].Get<int>(-1) != 0) == was && a[1].Get<int>(-1) >= 0) return;
                const bool accepted = mSession.edit(p, was ? "false" : "true");
                LL_INFOS("NewUIPrefs") << "toggle " << p.name << " (" << p.binding << ", " << p.area << "): " << was << " -> "
                                       << !was << (accepted ? "" : " refused") << ", now " << mSession.read(p).checked << LL_ENDL;
                changedRow(index, accepted);
            }
        });
        m.BindEventCallback("prepare", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
        {
            if (auto index = rowIndex(a); index >= 0) { mSession.prepare(ssprefs::kPlacements[index], true); requestRefresh(); }
        });
        m.BindEventCallback("edit", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& a)
        {
            if (mBuildingMarkup) return;   // (a rebuilt select's first option or a field's value, not an edit: sync)
            if (!ssprefs::userChange(event)) return;   // (a bound slider's own value moving -- its min clamping it -- not the user)
            const int index = rowIndex(a);
            if (index < 0) return;
            const auto value = event.GetParameter<Rml::String>("value", "");
            // A change event that is not the user's -- the empty list's "No choices available" (-1),
            // or a list rebuilt with the value it already shows -- is not an edit: it used to leave
            // "This value is unavailable or did not pass validation." in the footer with nothing touched.
            if ((std::string_view(ssprefs::kPlacements[index].kind) == "scroll_list" || std::string_view(ssprefs::kPlacements[index].kind) == "name_list"))
            {
                int entry = -1;
                try { entry = std::stoi(value); } catch (const std::exception&) {}
                if (entry < 0) return;
                mSelectedLists[index] = entry; changedRow(index, mSession.selectCell(ssprefs::kPlacements[index], mSelectedLists[index], 0));
            }
            else
            {
                const auto& shown = mStates[size_t(index)];
                for (size_t i = 0; i < shown.choices.size(); ++i)
                    if (shown.choices[i].selected && std::to_string(shown.choices[i].token < 0 ? int(i) : shown.choices[i].token) == value) return;
                // A bound slider (a number, or a zero-is-off row's) is given its value by the document, which a change event
                // echoes: the value the setting already has is no edit, whatever kind of placement the slider stands for.
                // (The setting as it reads now: mid-drag the last refresh's state lags the slider.)
                if (auto* target = event.GetTargetElement(); target && target->GetAttribute<Rml::String>("type", "") == "range")
                    try { if (std::fabs(std::stod(value) - std::stod(mSession.read(ssprefs::kPlacements[index]).value)) < 1e-5) return; } catch (const std::exception&) {}
                changedRow(index,mSession.edit(ssprefs::kPlacements[index],value));
                showNumber(index,mSession.read(ssprefs::kPlacements[index]));
            }
        });
        m.BindEventCallback("reset", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
        {
            if (auto index = rowIndex(a); index >= 0) changedRow(index, mSession.reset(ssprefs::kPlacements[index]));
        });
        m.BindEventCallback("action", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
        {
            if (auto index = rowIndex(a); index >= 0)
            {
                const auto& p = ssprefs::kPlacements[index];
                // Existing action callbacks also use the central registry routing.
                if (std::string_view(p.owner) == "performance" && std::string_view(p.name) == "back_btn") mExplorer.page = "Overview";
                const bool accepted = mSession.act(p);
                if (accepted && std::string_view(p.owner) == "report_bug" && std::string_view(p.name) == "close_btn") { finish(true); return; }
                changedRow(index, accepted);
            }
        });
        m.BindEventCallback("invert", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
        {
            const int index = rowIndex(a);
            if (index < 0) return;
            auto selected = mSelectedLists.find(index);
            if (selected == mSelectedLists.end()) { mStatus = "Select an axis action first."; dirty("status"); return; }
            changedRow(index, mSession.invertSelectedAxis(ssprefs::kPlacements[index], selected->second));
        });
        m.BindEventCallback("binding", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
        {
            const int index = rowIndex(a);
            if (index < 0 || a.size() < 2) return;
            auto found = mSelectedLists.find(index);
            if (found == mSelectedLists.end()) { mStatus = "Select a command first."; dirty("status"); return; }
            const auto& placement = ssprefs::kPlacements[index];
            const int column = a[1].Get<int>();
            changedRow(index, mSession.selectCell(placement, found->second, column));
            if (std::string_view(placement.file) == "panel_preferences_game_control.xml")
            {
                const std::string selector = std::string(std::string_view(placement.name) == "action_mappings_axes" ? "axis_input_" : "button_input_") + (column == 1 ? "glyph_selector" : "selector");
                for (size_t i = 0; i < mStates.size(); ++i) if (selector == ssprefs::kPlacements[i].name) { jump(int(i)); break; }
            }
        });
        m.BindEventCallback("controllerInput", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&)
        {
            if (mBuildingMarkup) return;   // (a rebuilt select's first option, not a choice: sync)
            try { mControllerConfiguring = true; mSession.configureGameControls(true); mSession.selectControllerInput(std::stoi(event.GetParameter<Rml::String>("value", "-1"))); requestRefresh(); }
            catch (const std::exception&) {}
        });
        m.BindEventCallback("presetAction", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
        {
            if (a.empty()) return;
            const std::string name = a[0].Get<Rml::String>();
            for (const auto& p : ssprefs::kPlacements)
                if (name == p.name && std::string_view(p.owner) == "preferences") { mSession.act(p); yieldForTool(); requestRefresh(); break; }
        });
        m.BindEventCallback("done", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { finish(true); });
        m.BindEventCallback("apply", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
            if(mSession.apply()){mStatus.clear();dirty("status");}
            else{mStatus="Resolve the current value before applying.";dirty("status");}
            mSettingsDirty=true;requestRefresh();
        });
        // Search's "Debug settings in search" line: Debug settings, filtered by the same words.
        m.BindEventCallback("debugSearch", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
            const std::string words=mAppliedSearch;clearSearch();mFilter.changedOnly=false;dirty("changedOnly");
            chooseArea("Debug settings");mRound3.debugQuery(words);mFirst=0;requestRefresh();
        });
        m.BindEventCallback("cancel", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { finish(false); });
        mExplorer.bind(m, this, [this] { mFirst = 0; requestRefresh(); });
        m.BindEventCallback("listPage", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a) {
            const int index = rowIndex(a); if (index >= 0 && a.size() > 1) { mSession.pageList(ssprefs::kPlacements[index], a[1].Get<int>()); requestRefresh(); }
        });
        m.BindEventCallback("avatarAction", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a) {
            const int index = rowIndex(a); if (index < 0 || a.size() < 2 || !mSelectedLists.count(index)) return;
            changedRow(index, mSession.avatarAction(ssprefs::kPlacements[index], mSelectedLists[index], a[1].Get<Rml::String>()));
        });
        m.BindEventCallback("metricPlacement", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a) {
            const int index = rowIndex(a); if (index < 0) return;
            const auto& p = ssprefs::kPlacements[index]; mExplorer.selectPlacement(p.owner, p.name);
            chooseArea("Performance",performanceTab(mExplorer.page)); clearSearch(); mFilter.changedOnly = false;
            dirty("changedOnly"); mFirst = 0; requestRefresh();
        });
        m.BindEventCallback("metricMatch", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a) {
            if (a.empty()) return;
            const int index = a[0].Get<int>(); const auto& definitions = SSNewUIMetrics::instance().definitions();
            if (index >= 0 && size_t(index) < definitions.size())
            { mExplorer.signal = definitions[index].id; mExplorer.page = definitions[index].page; mExplorer.search(""); }
            else { mExplorer.page = "Overview"; mExplorer.search(mAppliedSearch); }
            chooseArea("Performance",performanceTab(mExplorer.page)); clearSearch(); mFilter.changedOnly = false;
            dirty("changedOnly"); mFirst = 0; requestRefresh();
        });
        mRound3.bind(m,this,&mSession,[this]{requestRefresh();});
        if (!arg.empty()) reveal(arg);
        return true;
    }
    void reveal(const std::string& target) override
    {
        if (target.compare(0, 6, "group:") == 0)
        {
            const auto split = target.find('|', 6);
            if (split != std::string::npos) { chooseArea(target.substr(6, split - 6)); mDesiredGroup = target.substr(split + 1); clearSearch(); mFilter.changedOnly = false; mFirst = 0; dirty("changedOnly"); }
        }
        else if (target.compare(0, 6, "debug:") == 0)
        {
            chooseArea("Debug settings"); mDebugScope = target.substr(6); mRound3.debugScope(mDebugScope);
            clearSearch(); mFilter.changedOnly = false; mFirst = 0; dirty("changedOnly"); dirty("debugScope");
        }
        else if (target == "report:crash")
        {
            chooseArea("Report a problem"); clearSearch(); mFilter.changedOnly = false; mFirst = 0; mSession.openCrashReport();
            dirty("changedOnly");
        }
        else if (target.compare(0, 5, "perf:") == 0)
        {
            mExplorer.page = target.substr(5); chooseArea("Performance",performanceTab(mExplorer.page));
            clearSearch(); mFilter.changedOnly = false; mFirst = 0; dirty("changedOnly");
        }
        else if (target.compare(0, 4, "row:") == 0)
        {
            // One row (a command surface result, ssnewuisearchroute.h): jumped to once the states are read.
            const int row = std::atoi(target.c_str() + 4);
            if (row >= 0 && size_t(row) < std::size(ssprefs::kPlacements))
            {
                mDesiredRow = row; mFilter.query.clear(); mFilter.changedOnly = false; mFirst = 0; dirty("query"); dirty("changedOnly");
            }
        }
        else if (target.compare(0, 6, "query:") == 0)
        {
            // The results page for this text at once (no debounce: nobody is typing).
            mSearch = mTypedSearch = mAppliedSearch = target.substr(6, 200); mSearchPending = false;
            mFilter.changedOnly = false; dirty("search"); dirty("changedOnly");
        }
        else if (target.compare(0, 8, "setting:") == 0)
        {
            // The command surface's setting (ssprefs::placementKey): its page, scrolled to it, highlighted.
            const int index = ssprefs::findPlacement(ssprefs::kPlacements, mStates.size(), target.substr(8));
            clearSearch(); mFilter.changedOnly = false; dirty("changedOnly");
            if (index >= 0 && isDedicated(ssprefs::kPlacements[index].area))
            {
                // A page of its own (Performance, About, Debug) has no rows to scroll to: the results
                // page filtered to this setting, the setting highlighted.
                mSearch = mTypedSearch = mAppliedSearch = ssprefs::searchLabel(ssprefs::kPlacements[index].label).substr(0, 200);
                mSearchPending = false; mRevealRow = mHighlighted = index; mSearchMarkup.clear(); dirty("search");
            }
            else if (index >= 0) { mSession.forgetNativeTab(); jump(index); }
        }
        else if (target.compare(0, 5, "page:") == 0)
        {
            // page:Area|Tab|Section (the command surface's native pages and sections).
            const std::string rest = target.substr(5);
            const auto first = rest.find('|'), second = first == std::string::npos ? first : rest.find('|', first + 1);
            const std::string area = rest.substr(0, first);
            const std::string tab = first == std::string::npos ? std::string() : rest.substr(first + 1, second == std::string::npos ? std::string::npos : second - first - 1);
            const std::string group = second == std::string::npos ? std::string() : rest.substr(second + 1);
            for (const auto* candidate : ssprefs::kAreas)
                if (area == candidate)
                {
                    clearSearch(); mFilter.changedOnly = false; mFirst = 0; mHighlighted = -1; dirty("changedOnly");
                    if (!tab.empty() && !mSession.selectNativeTab(area, tab)) { mStatus = "Resolve the current value before switching tabs."; dirty("status"); break; }
                    chooseArea(area, tab); mScrollTop = true;
                    if (!group.empty()) mDesiredGroup = group;
                    if (LLStartUp::getStartupState() == STATE_STARTED) gSavedPerAccountSettings.setString(kAreaSetting, mFilter.area);
                }
        }
        else if (target.compare(0, 4, "tab:") == 0)
        {
            const std::string component = "/" + target.substr(4) + "/";
            for (const auto& p : ssprefs::kPlacements)
                if (("/" + std::string(p.ancestors) + "/").find(component) != std::string::npos)
                {
                    chooseArea(p.area,p.tab); mDesiredGroup = p.group;
                    clearSearch(); mFilter.changedOnly = false; mFirst = 0;
                    dirty("changedOnly"); break;
                }
        }
        else
        {
            const std::string area = target.compare(0, 5, "area:") == 0 ? target.substr(5) : target;
            for (const auto* candidate : ssprefs::kAreas)
                if (area == candidate) { chooseArea(area); clearSearch(); mFilter.changedOnly = false; mFirst = 0; dirty("changedOnly"); }
        }
        requestRefresh();
    }
    bool sync(F64 now) override
    {
        // Everything a sync does to the hidden classic floaters (opened for a results page, refreshed, their lists
        // prepared) keeps the keyboard where it was: the search field keeps its focus, caret and selection while
        // its results come in (2026-12: focus lost after the first letter, ssnewui.h SSNewUIKeepKeyboard).
        SSNewUIKeepKeyboard keep;
        const bool page = syncPage(now);
        return syncTip(now) || page;
    }
    // The tip card (r4): the row under a resting pointer, after the kit's rest, beside it inside the window
    // -- under the row, or over it where the window ends -- never over the row's own control. A part of
    // the row with a tip of its own (a reset arrow, a cost badge, a button) keeps that one instead.
    bool syncTip(F64 now)
    {
        int index = -1;
        Rml::Element* rowElement = nullptr;
        Rml::Element* hover = doc && doc->IsVisible() && !(gViewerWindow && gViewerWindow->getLeftMouseDown()) ? doc->GetContext()->GetHoverElement() : nullptr;
        if (hover && hover->GetOwnerDocument() == doc)
            for (Rml::Element* e = hover; e && e != doc; e = e->GetParentNode())
            {
                if (e->GetTagName() == "select" || e->GetTagName() == "option" || !e->GetAttribute<Rml::String>("title", "").empty()) break;
                const std::string& id = e->GetId();
                index = id == "quality-upscaling" ? upscalingRow() : ssprefs::tipRow(id);
                if (index >= 0) { rowElement = e; break; }
            }
        if (index >= int(mStates.size())) index = -1;
        auto* wrap = doc ? doc->GetElementById("prefsTip") : nullptr;
        auto* rows = doc ? doc->GetElementById("prefsRows") : nullptr;
        if (index != mTipRow) { mTipRow = index; mTipSince = now; }
        ssprefs::TipCard card;
        if (index >= 0 && now - mTipSince >= kTipRest && wrap && rows)
        {
            // Over the rows' visible part only (a row scrolled under the header has no card).
            const float rowTop = rowElement->GetAbsoluteTop(), rowBottom = rowTop + rowElement->GetOffsetHeight();
            const float viewTop = rows->GetAbsoluteTop(), viewBottom = viewTop + rows->GetClientHeight();
            if (rowBottom > viewTop && rowTop < viewBottom)
                card = ssprefs::tipCard(ssprefs::kPlacements[index], mStates[size_t(index)], tipTitle(rowElement));
        }
        bool changed = false;
        const auto put = [&](std::string& field, const std::string& value, const char* name) { if (field != value) { field = value; dirty(name); changed = true; } };
        put(mTip, card.title, "tip"); put(mTipWhat, card.what, "tipWhat"); put(mTipLow, card.low, "tipLow");
        put(mTipHigh, card.high, "tipHigh"); put(mTipCost, card.cost, "tipCost");
        if (!wrap) return changed;
        if (card.title.empty())
        {
            if (wrap->IsClassSet("shown")) { wrap->SetClass("shown", false); changed = true; }
            mTipShownFor = -1;
            return changed;
        }
        // Placed in the card's offset parent's dp, from the row's box; the card's height is its last layout's
        // (the first frame lays it out unseen, so it never shows in the wrong place).
        const float density = doc->GetContext()->GetDensityIndependentPixelRatio();
        Rml::Element* parent = wrap->GetOffsetParent() ? wrap->GetOffsetParent() : doc;
        const float originX = parent->GetAbsoluteLeft(), originY = parent->GetAbsoluteTop();
        // (down to the rows' visible end: the card never covers the footer's buttons)
        const float width = parent->GetClientWidth() / density, height = std::min(parent->GetClientHeight(), rows->GetAbsoluteTop() + rows->GetClientHeight() - originY) / density;
        const float rowLeft = (rowElement->GetAbsoluteLeft() - originX) / density, rowWidth = rowElement->GetOffsetWidth() / density;
        const float rowTop = (rowElement->GetAbsoluteTop() - originY) / density, rowBottom = rowTop + rowElement->GetOffsetHeight() / density;
        const auto place = ssprefs::tipPlace(rowLeft, rowTop, rowWidth, rowBottom - rowTop, width, height, wrap->GetOffsetHeight() / density, kTipWidth);
        const std::array<int, 3> at = {int(place.width), int(place.left), int(place.top)};
        if (at != mTipAt)
        {
            mTipAt = at; changed = true;
            wrap->SetProperty("width", std::to_string(at[0]) + "dp");
            wrap->SetProperty("left", std::to_string(at[1]) + "dp");
            wrap->SetProperty("top", std::to_string(at[2]) + "dp");
        }
        const bool ready = mTipShownFor == index;   // laid out once with this row's text
        if (wrap->IsClassSet("shown") != ready) { wrap->SetClass("shown", ready); changed = true; }
        mTipShownFor = index;
        return changed;   // captured again only when the card moved, changed or showed
    }
    // The row's name as it reads on the page (a feature's head names the feature, a sound its sound).
    static std::string tipTitle(Rml::Element* row)
    {
        Rml::ElementList names;
        row->GetElementsByClassName(names, "sname");
        if (names.empty()) return std::string();
        std::string text;
        std::function<void(Rml::Element*)> gather = [&](Rml::Element* e) {
            if (auto* t = dynamic_cast<Rml::ElementText*>(e)) text += t->GetText();
            for (int i = 0; i < e->GetNumChildren(); ++i) gather(e->GetChild(i));
        };
        gather(names.front());
        return text;
    }
    int upscalingRow() const
    {
        for (size_t i = 0; i < mStates.size(); ++i)
            if (std::string_view(ssprefs::kPlacements[i].area) == "Graphics" && std::string_view(ssprefs::kPlacements[i].binding) == "RenderVKUpscaler" && !ssprefs::kPlacements[i].hidden) return int(i);
        return -1;
    }
    bool syncPage(F64 now)
    {
        // Markup rebuilt here creates selects: RmlUi selects each one's FIRST option as it is parsed and fires a
        // change for it (Upscaling's "Off (native)") before the option marked selected arrives. Those changes are
        // not edits: the select callbacks ignore them while this runs (it turned upscaling off ~10 s after the
        // Graphics page opened, whenever its rows were rebuilt).
        struct Building { bool& b; explicit Building(bool& v) : b(v) { b = true; } ~Building() { b = false; } } building(mBuildingMarkup);
        // Never touch the classic floaters once the app is quitting: LLFloaterReg destroys them during
        // shutdown and this sync still runs from the overlay draw (exit crash, 2026-11-25).
        if (!doc || LLApp::isExiting()) return false;
        // Original pickers and key/preset tools stay usable above this editor.
        // Yield its document while such a tool is open; never open classic Preferences.
        if (auto* tool = mTool.get(); tool && tool->getVisible())
        {
            mSession.configureGameControls(false); mSession.showAudioDevices(false);
            if (doc->IsVisible()) { doc->Hide(); return true; }
            return false;
        }
        if (mToolYielded)
        {
            mToolYielded = false; mTool = LLHandle<LLFloater>();
            doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None); mRefresh = true; mSelectedLists.clear();
        }
        const bool newDocument = mRenderedDoc != doc;
        // A search (or Changed) shows the results page instead of the page; the page itself (area,
        // tab, its scroll) is left as it was, so clearing the query or Esc comes back to it.
        const bool searchApplied = applyTypedSearch(now);
        if (!mAppliedSearch.empty() || mFilter.changedOnly) return syncResults(now, newDocument) || searchApplied;
        if (mInResults) leaveResults();
        bool updated = newDocument || mRefresh || searchApplied;
        if (!newDocument && !mRefresh && now < mNextPoll && mLastScope == mScope && mJump < 0 && mRestoreScroll < 0) return false;
        const bool searchChanged = mLastScope != mScope;
        if (searchChanged)
        {
            mFirst = 0; mHighlighted = -1; mScrollTop = true;
        }
        mLastScope = mScope;
        mFilter.scope = scopeFilter();
        mNextPoll = now + (mFilter.area=="Performance"?.1:.25);
        mSession.configureGameControls(mControllerConfiguring && active);
        mSession.showAudioDevices(mFilter.area == "Sound and voice" && mExpanded.count("voice-test")>0);
        const bool dedicated=mFilter.area=="About Slipstream"||mFilter.area=="Debug settings"||mFilter.area=="Performance";
        if(dedicated)
        {
            const bool entering=newDocument||mDedicatedArea!=mFilter.area;
            if(entering)
            {
                mDedicatedArea=mFilter.area;
                if(mFilter.area!="Debug settings")mSession.activate(mFilter.area,mFilter.area=="Performance"?"Auto tuning":"");
                syncSidebar(true);
                mHeading=mFilter.area;mSummary.clear();
                dirty("heading");dirty("summary");mGraphics=false;dirty("graphics");
                for(const char* id:{"prefsPresets","prefsGroups","prefsNote","prefsMetricSearch","prefsPerfNav","prefsPrevious","prefsNext"})if(auto* e=doc->GetElementById(id))e->SetProperty("display","none");
            }
            // The full session refresh walks every legacy Preferences floater (updateForDraw of the
            // main, graphics, camera, performance and lag floaters): ~10 ms. It ran 4x a second on
            // About and Performance, whose own controls are bound to their settings and read live
            // (owner HITCH lines 2026-11-25, vk_uiSyncSettings). Once on entering is enough.
            if(mFilter.area!="Debug settings"&&entering){VK_UI_HITCH_SCOPE("vk_uiSettingsSession");mSession.refresh();}
            { VK_UI_HITCH_SCOPE("vk_uiSettingsHolds"); syncHolds(doc,""); }   // the Graphics banner; Performance has its own alert
            // (a page of its own: a jump or a scroll to restore has no rows here to go to)
            mJump=-1;mRestoreScroll=-1;
            syncCounts();
            mRound3.sync(mFilter.area,now);mRenderedDoc=doc;mRefresh=false;return true;
        }
        bool leftDedicated=false;
        if(mRound3.leave())
        {
            leftDedicated=true;
            mMarkup.clear();mGroups.clear();mRenderedDoc=nullptr;mDedicatedArea.clear();
            for(const char* id:{"prefsPresets","prefsGroups","prefsNote","prefsPrevious","prefsNext"})if(auto* e=doc->GetElementById(id))e->RemoveProperty("display");
            if(auto* rows=doc->GetElementById("prefsRows"))rows->RemoveProperty("overflow-y");
        }
        bool exploring = mFilter.area == "Performance";
        mFilter.group.clear();
        if (exploring)
        {
            // Metric pages replace stat bars with the explorer; control pages retain
            // the complete original controller rows under their own group header.
            const std::string& page = mExplorer.page;
            if (page == "Graphics quick settings" || page == "Auto tuning" || page == "Nearby avatars" || page == "Avatar complexity" || page == "HUDs" || page == "Capture" || page == "Lag diagnostics") mFilter.group = page;
            else mFilter.group = "__metric_page__";
        }
        // EVENT-DRIVEN (owner HITCH 2026-11-25): the full pass below -- the legacy floaters'
        // updateForDraw, a read of every placement through its original control, the tab's whole
        // markup -- cost ~10 ms and ran 4x a second on every normal tab. It now runs only when
        // something it shows can have changed: a user action or navigation (mRefresh), a search
        // edit, a jump, a new document, a bound setting committed anywhere (presets, Debug, the
        // tuner: watchSettings' commit signals), or a hold-back change (LLHoldBacks generation).
        // Between those, the poll refreshes only the live cost badges and the hold banner.
        watchSettings(now);
        const uint64_t holdGeneration=LLHoldBacks::generation();
        // (a resize can change the column count of the tab's markup)
        const int columns=[&]{auto* rows=doc->GetElementById("prefsRows");return ssprefs::columnsFor(rows?rows->GetClientWidth():900.f);}();
        const bool full=newDocument||mRefresh||searchChanged||mJump>=0||mRestoreScroll>=0||leftDedicated||mSettingsDirty||!mDesiredGroup.empty()||mDesiredRow>=0
            ||holdGeneration!=mHoldGeneration||mFullArea!=mFilter.area||mFullTab!=mFilter.tab||columns!=mFullColumns;
        if(!full && now>=mExternalNext)
        {
            // The few shown values that are not settings (output text such as the video memory
            // line, written by its floater; lists filled by their owners): once a second, that one
            // floater's update and a read of the shown tab's text and list placements only; any
            // difference -> full pass.
            VK_UI_HITCH_SCOPE("vk_uiSettingsExternal");
            mExternalNext=now+1.;
            mSession.refreshExternal(mFilter.area);
            for(size_t i=0;i<mStates.size()&&!mSettingsDirty;++i)
            {
                const auto& p=ssprefs::kPlacements[i];
                const std::string_view kind=p.kind;
                if(mFilter.area!=p.area||mFilter.tab!=p.tab||(kind!="text"&&kind!="scroll_list"&&kind!="name_list"))continue;
                const auto now_state=mSession.read(p);   // output text and lists filled by their owners
                if(now_state.value!=mStates[i].value||now_state.choices.size()!=mStates[i].choices.size()||now_state.choiceCount!=mStates[i].choiceCount)mSettingsDirty=true;
            }
        }
        // The report's screenshot preview: asked for on every poll while it is shown (its picture uploads
        // to the GPU only while asked for, and is released when not asked for), the page rebuilt when what
        // it shows changes -- taken, on the GPU, retaken (Retake, the interface box), given up.
        if(!full && !mSettingsDirty && ssprefs::showsReportShot(mFilter) && mSession.screenshot(now)!=mShot)mSettingsDirty=true;
        if(!full && !mSettingsDirty)
        {
            VK_UI_HITCH_SCOPE("vk_uiSettingsLight");
            // Only the shown area's cost rows (found by the last full pass), each with the on/off
            // state that pass derived: no dependency or setting-value scan between passes.
            const auto costSnapshot=SSNewUIMetrics::instance().existingGpuCosts(mLiveCosts);
            for(const auto& [i,on]:mCostRows)
            {
                ssprefs::applyCost(mStates[i],ssprefs::kPlacements[i],costSnapshot,on);
                for(const char* prefix:{"cost-","feature-cost-"})if(auto* badge=doc->GetElementById(std::string(prefix)+std::to_string(i)))
                {
                    const auto& state=mStates[i];
                    if(auto* text=dynamic_cast<Rml::ElementText*>(badge->GetFirstChild());text && text->GetText()!=state.cost)text->SetText(state.cost);
                    if(badge->GetAttribute<Rml::String>("class","")!="pref-cost cost-"+state.costColor)badge->SetAttribute("class","pref-cost cost-"+state.costColor);
                    if(badge->GetAttribute<Rml::String>("title","")!=state.costTooltip)badge->SetAttribute("title",state.costTooltip);
                }
            }
            mRenderedDoc=doc;
            return false;
        }
        VK_UI_HITCH_SCOPE("vk_uiSettingsFull");
        mExternalNext=now+1.;
        mSettingsDirty=false;mHoldGeneration=holdGeneration;mFullArea=mFilter.area;mFullTab=mFilter.tab;mFullColumns=columns;
        mSession.activate(mFilter.area, mExplorer.page);
        mSession.selectNativeTab(mFilter.area,mFilter.tab);
        mSession.refresh();
        std::set<std::string> pending;
        for (size_t i = 0; i < mStates.size(); ++i)
        {
            // Only the shown area is read through its original controls; other areas keep their
            // last state until they are opened (or a search lists them).
            // (UI sounds shows Alerts' sound switches: those are read with it)
            if (mFilter.area == ssprefs::kPlacements[i].area || !mReadOnce || std::string_view(ssprefs::kPlacements[i].binding).compare(0, 9, "PlaySound") == 0) readState(i);
            if (mStates[i].pendingRestart) pending.insert(*ssprefs::kPlacements[i].binding ? ssprefs::kPlacements[i].binding : "SkinCurrent");
        }
        mReadOnce = true;
        if(!mDesiredGroup.empty())
        {
            for(size_t i=0;i<mStates.size();++i)if(mFilter.area==ssprefs::kPlacements[i].area && mDesiredGroup==ssprefs::kPlacements[i].group){jump(int(i));break;}
            mDesiredGroup.clear();
        }
        if(mDesiredRow>=0){const int row=mDesiredRow;mDesiredRow=-1;jump(row);}
        exploring=mFilter.area=="Performance";
        auto selected=ssprefs::select(ssprefs::kPlacements,mStates,mFilter);
        const auto units=ssprefs::layoutUnits(ssprefs::kPlacements,mStates,mFilter);
        if(mFirst>=units.size())mFirst=0;
        // Previous / Next page a tab of more than kPageSize groups (UI sounds); on every other tab
        // they did nothing, so they show only when there is another page.
        for(const char* id:{"prefsPrevious","prefsNext"})if(auto* e=doc->GetElementById(id))e->SetProperty("display",units.size()>kPageSize?"inline-block":"none");
        // Prepare the actual visible roots/configurations, rather than indexing
        // raw controls with a root-page offset. Original list callbacks run once
        // until explicitly refreshed; collapsed features do not start device tests.
        std::set<size_t> preparing;
        for(size_t position=mFirst;position<std::min(mFirst+kPageSize,units.size());++position)
        {
            const auto& unit=units[position];preparing.insert(unit.row);
            if(!unit.feature.empty() && mExpanded.count(unit.feature)>0)
                for(size_t i=0;i<mStates.size();++i)
                    if(mFilter.area==ssprefs::kPlacements[i].area && unit.feature==ssprefs::kPlacements[i].feature)preparing.insert(i);
        }
        for(size_t index:preparing)
        {
            mSession.prepare(ssprefs::kPlacements[index]);
            const bool wasPending=mStates[index].pendingRestart;
            const std::string restart=mStates[index].restart;
            mStates[index]=mSession.read(ssprefs::kPlacements[index]);
            mStates[index].pendingRestart=wasPending;mStates[index].restart=restart;
        }
        ssprefs::applyDependencies(ssprefs::kPlacements,mStates);
        const auto costSnapshot=SSNewUIMetrics::instance().existingGpuCosts(mLiveCosts);
        ssprefs::applyCosts(ssprefs::kPlacements,mStates,costSnapshot);
        mCostRows.clear();
        for(size_t i=0;i<mStates.size();++i)
            if(!mStates[i].cost.empty()&&mFilter.area==ssprefs::kPlacements[i].area)mCostRows.emplace_back(i,mStates[i].cost!="off");
        // Memory hold-backs: the note beside each held setting, the banner over the Graphics tabs.
        {
            const auto holds=LLHoldBacks::visible();
            ssholds::apply(ssprefs::kPlacements,mStates,holds);
            const bool browsingGraphics=mFilter.area==ssprefs::kAreas[0];
            if(syncHolds(doc,browsingGraphics?ssholds::banner(ssprefs::kPlacements,mStates.size(),holds):std::string()))updated=true;
        }
        const std::string previousHeading = mHeading, previousSummary = mSummary, previousPreset = mPreset;
        const bool previousGraphics = mGraphics;
        // The page's heading is its section (board 10); restarts and changes not applied are the footer's.
        mHeading = mFilter.area;
        mSummary.clear();
        if(units.size()>kPageSize)mSummary="groups "+std::to_string(mFirst+1)+"–"+std::to_string(std::min(mFirst+kPageSize,units.size()))+" of "+std::to_string(units.size());
        mGraphics = mFilter.area == ssprefs::kAreas[0];
        mPreset = gSavedSettings.getString("PresetGraphicActive");
        if (mPreset.empty()) mPreset = "Modified";
        mRestarts = pending.size();
        if (mHeading != previousHeading) { dirty("heading"); updated = true; }
        if (mSummary != previousSummary) { dirty("summary"); updated = true; }
        if (mGraphics != previousGraphics) { dirty("graphics"); updated = true; }
        if (mPreset != previousPreset) { dirty("preset"); updated = true; }
        if (syncSidebar(newDocument)) updated = true;
        // Tabs: none for a section of one tab (Combat, VR, Privacy and safety: the heading names it).
        const auto tabNames=ssprefs::tabs(ssprefs::kPlacements,mStates.size(),mFilter.area);
        std::string groups=tabNames.size()>1?ssprefs::tabStrip(tabNames,mFilter.tab):std::string();
        if (mFilter.area == "Controls" && mFilter.tab == "Controller mappings")
        {
            groups += "<select class=\"field\" data-event-change=\"controllerInput()\"><option value=\"-1\">Controller input…</option>";
            const char* inputs[] = {"South", "East", "West", "North", "Back", "Guide", "Start", "Left stick", "Right stick", "Left shoulder", "Right shoulder", "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Left trigger", "Right trigger"};
            for (size_t i = 0; i < std::size(inputs); ++i) groups += "<option value=\"" + std::to_string(i) + "\">" + inputs[i] + "</option>";
            groups += "</select>";
        }
        if (auto* element = doc->GetElementById("prefsGroups"); element && (newDocument || groups != mGroups))
        { element->SetInnerRML(groups); element->SetClass("none", groups.empty()); updated = true; }
        mGroups = std::move(groups);
        // A tab's one line of help above its cards (board 10d).
        if (auto* note = doc->GetElementById("prefsNote"))
        {
            const std::string text = mFilter.area == "Sound and voice" && mFilter.tab == "UI sounds"
                ? "Click a sound\xe2\x80\x99s name to give it another sound by its UUID. Its switch silences that sound alone." : "";
            if (newDocument || text != mNote) { note->SetInnerRML(ssprefs::escape(text)); mNote = text; updated = true; }
        }
        if(mFocusTab>=0)
        {
            if(auto* tab=doc->GetElementById("settings-tab-"+std::to_string(mFocusTab)))tab->Focus();
            mFocusTab=-1;
        }
        if (auto* rail = doc->GetElementById("prefsPerfNav"))
        {
            rail->SetProperty("display", exploring ? "block" : "none");
            const std::string navigation = exploring ? mExplorer.navigation(mFilter.tab) : "";
            if (newDocument || navigation != mPerfNavigation) rail->SetInnerRML(navigation);
            mPerfNavigation = navigation;
        }
        if (auto* search = doc->GetElementById("prefsMetricSearch")) search->SetProperty("display", exploring ? "block" : "none");
        std::string chart = exploring ? mExplorer.render(now) : "";
        // Report a problem: the screenshot attachment preview, on the tabs whose sends carry it (polled
        // between full passes too, above: its picture arrives after the page is built).
        mShot = ssprefs::showsReportShot(mFilter) ? mSession.screenshot(now) : ssprefs::ReportShot{};
        chart += ssprefs::screenshotPreview(mFilter, mShot);
        // Keep rapidly changing timer text out of structural markup. Only the
        // retained badge text/class/tooltip changes between live observations.
        auto markupStates=mStates;
        for(auto& state:markupStates)if(!state.cost.empty()){state.cost="-";state.costColor="unavailable";state.costTooltip="Existing observed GPU work";}
        if(auto* quality=doc->GetElementById("prefsPresets"))
        {
            const std::string qualityMarkup=mGraphics?ssprefs::qualityArea(ssprefs::kPlacements,markupStates,mSession.graphicsPresets(),mPreset,mLiveCosts):"";
            bool editingQuality=false;
            for(auto* focus=doc->GetContext()->GetFocusElement();focus&&focus!=doc;focus=focus->GetParentNode())if(focus==quality)editingQuality=true;
            if(newDocument || (!editingQuality && qualityMarkup!=mQualityMarkup)){quality->SetInnerRML(qualityMarkup);mQualityMarkup=qualityMarkup;updated=true;}
        }
        if(auto* costs=doc->GetElementById("costsButton"))
            if(auto* span=costs->GetFirstChild())
                if(auto* label=dynamic_cast<Rml::ElementText*>(span->GetFirstChild()))
                {
                    const std::string text=mLiveCosts?"Live costs On":costSnapshot.running?"Live costs Shared":"Enable live costs";
                    if(label->GetText()!=text)label->SetText(text);
                }
        float width=900;if(auto* rows=doc->GetElementById("prefsRows"))width=rows->GetClientWidth();
        ssprefs::RowSlots slots;
        const std::string markup=[&]{ssprefs::CollectRows collect(slots);return chart+(exploring && selected.empty()?"":ssprefs::compactBody(ssprefs::kPlacements,markupStates,mFilter,mFirst,kPageSize,mExpanded,ssprefs::columnsFor(width),mHighlighted));}();
        syncCounts();
        // Preserve uncommitted input/caret during periodic external-state refreshes.
        auto* focused = doc->GetContext()->GetFocusElement();
        bool editing = false;
        for (auto* element = focused; element && element != doc; element = element->GetParentNode())
            if (element->GetId().compare(0, 6, "value-") == 0 || element->GetTagName() == "select") editing = true;
        bool rebuiltRows = false;
        if (auto* element = doc->GetElementById("prefsRows"); element && (newDocument || (!editing && markup != mMarkup)))
        {
            element->SetInnerRML(markup); mMarkup = markup; updated = true; rebuiltRows = true;
            if ((mScrollTop || newDocument) && mRestoreScroll < 0) element->SetScrollTop(0);
        }
        if (markup == mMarkup) syncRows(slots);   // (markup kept while an edit is in progress keeps its rows too)
        // The preview's picture arriving while a report field is typed in: the rows are kept (the caret),
        // so only its frame changes, in place.
        if (auto* frame = doc->GetElementById("reportShotFrame"))
        {
            const std::string inner = ssprefs::screenshotFrame(mShot);
            if (!rebuiltRows && inner != mShotFrame) { frame->SetInnerRML(inner); updated = true; }
            mShotFrame = inner;
        }
        for(size_t i=0;i<mStates.size();++i)if(!mStates[i].cost.empty())
            for(const char* prefix:{"cost-","feature-cost-"})if(auto* badge=doc->GetElementById(std::string(prefix)+std::to_string(i)))
            {
                const auto& state=mStates[i];
                if(auto* text=dynamic_cast<Rml::ElementText*>(badge->GetFirstChild());text && text->GetText()!=state.cost)text->SetText(state.cost);
                if(badge->GetAttribute<Rml::String>("class","")!="pref-cost cost-"+state.costColor)badge->SetAttribute("class","pref-cost cost-"+state.costColor);
                if(badge->GetAttribute<Rml::String>("title","")!=state.costTooltip)badge->SetAttribute("title",state.costTooltip);
            }
        // Newly inserted boxes acquire geometry at the host's next layout update.
        // Keep the request for the next sync before using their positions.
        if (mJump >= 0 && !rebuiltRows)
        {
            auto* target = doc->GetElementById("pref-" + std::to_string(mJump));
            if (!target) target = doc->GetElementById("act-" + std::to_string(mJump));
            if (!target) target = doc->GetElementById("group-" + std::to_string(mJump));
            auto* rows = doc->GetElementById("prefsRows");
            if (target && rows) rows->SetScrollTop(rows->GetScrollTop() + target->GetAbsoluteTop() - rows->GetAbsoluteTop());
            mJump = -1; updated = true;
        }
        // Back from the results page: where the page was scrolled (once its rows have geometry).
        if (mRestoreScroll >= 0 && !rebuiltRows)
        {
            if (auto* rows = doc->GetElementById("prefsRows")) rows->SetScrollTop(mRestoreScroll);
            mRestoreScroll = -1; updated = true;
        }
        mRenderedDoc = doc; mRefresh = false; mScrollTop = false;
        return updated;
    }
    void inventoryDrop(bool drop, EDragAndDropType type, void* cargo, EAcceptance* accept) override
    {
        *accept = ACCEPT_NO;
        if (!doc) return;
        for (auto* element = doc->GetContext()->GetHoverElement(); element && element != doc; element = element->GetParentNode())
            if (element->GetId().compare(0, 5, "pref-") == 0)
            {
                try
                {
                    const int index = std::stoi(element->GetId().substr(5));
                    if (index < 0 || size_t(index) >= mStates.size()) return;
                    mSession.inventoryDrop(ssprefs::kPlacements[index], drop, type, cargo, accept);
                    if (drop && *accept != ACCEPT_NO) requestRefresh();
                }
                catch (const std::exception&) {}
                return;
            }
    }
    bool onFieldKey(Rml::Element* field,KEY key,MASK mask) override
    {
        // Esc in the search field: the query goes and the page comes back (a second Esc, Changed off).
        if(key==KEY_ESCAPE && mask==MASK_NONE && field && field->GetId()=="prefsSearch" && leaveResultsByKey())return true;
        return mRound3.key(key,mask,field);
    }
    bool onReturn(Rml::Element* field, MASK mask) override
    {
        if (!field) return false;
        if(mRound3.key(KEY_RETURN,mask,field))return true;
        if (field->GetTagName() == "textarea" && !(mask & MASK_CONTROL))
        {
            doc->GetContext()->ProcessTextInput(Rml::String("\n")); changed = true; return true;
        }
        if (field->GetId() == "prefsSearch") { mSearchPending = mSearchNow = true; requestRefresh(); return true; }
        if (field->GetId().compare(0, 6, "value-") != 0) return false;
        try
        {
            int index = std::stoi(field->GetId().substr(6));
            if (index < 0 || size_t(index) >= mStates.size()) return false;
            if (auto* input = dynamic_cast<Rml::ElementFormControl*>(field))
                changedRow(index, mSession.edit(ssprefs::kPlacements[index], input->GetValue()));
        }
        catch (const std::exception&) { return false; }
        return true;
    }
    bool onKey(KEY key, MASK mask) override
    {
        // Ctrl+F (board 10's hint): the search field, through the rebindable "find_in_floater" command.
        if (doc && SLKeyCommands::instance().matches("find_in_floater", key, mask))
            if (auto* field = doc->GetElementById("prefsSearch")) { field->Focus(); changed = true; return true; }
        if (!doc || (mask & (MASK_CONTROL | MASK_ALT))) return false;
        if (key == KEY_ESCAPE && leaveResultsByKey()) return true;   // the results page lets go before the window
        if(mRound3.key(key,mask))return true;
        auto* focus = doc->GetContext()->GetFocusElement();
        if(focus && focus->GetId().compare(0,13,"settings-tab-")==0 && (key==KEY_LEFT||key==KEY_RIGHT||key==KEY_HOME||key==KEY_END))
        {
            const auto names=ssprefs::tabs(ssprefs::kPlacements,mStates.size(),mFilter.area);
            const auto active=std::find(names.begin(),names.end(),mFilter.tab);
            int index=active==names.end()?0:int(active-names.begin());
            if(key==KEY_HOME)index=0;else if(key==KEY_END)index=int(names.size())-1;else index=(index+(key==KEY_RIGHT?1:-1)+int(names.size()))%int(names.size());
            activateTab(index);return true;
        }
        bool choice = false;
        for (auto* element = focus; element && element != doc; element = element->GetParentNode())
            if (element->GetTagName() == "select") choice = true;
        if (!choice) return mFilter.area == "Performance" && mExplorer.onKey(key);
        Rml::Input::KeyIdentifier identifier = Rml::Input::KI_UNKNOWN;
        switch (key)
        {
            case KEY_UP: identifier = Rml::Input::KI_UP; break;
            case KEY_DOWN: identifier = Rml::Input::KI_DOWN; break;
            case KEY_HOME: identifier = Rml::Input::KI_HOME; break;
            case KEY_END: identifier = Rml::Input::KI_END; break;
            default: return false;
        }
        doc->GetContext()->ProcessKeyDown(identifier, (mask & MASK_SHIFT) ? Rml::Input::KM_SHIFT : 0);
        changed = true;
        return true;
    }
    void onClosed() override { mSession.finish(false, LLApp::isQuitting()); }
    // More (board 10's "..."): the scope of the settings shown, and the debug settings in search
    // (decision 8), above the window's own place rows.
    std::vector<WhereRow> whereRows() override
    {
        const std::weak_ptr<char> life=mLifetime;
        std::vector<WhereRow> rows(3);
        rows[0].label="All settings";rows[0].check=true;rows[0].on=mScope!="account";
        rows[0].run=[this,life]{if(life.expired())return;mScope="all";requestRefresh();};
        rows[1].label="This account\xe2\x80\x99s settings only";rows[1].check=true;rows[1].on=mScope=="account";
        rows[1].run=[this,life]{if(life.expired())return;mScope="account";requestRefresh();};
        rows[2].label="Debug settings in search";rows[2].check=true;rows[2].on=mDebugInSearch;rows[2].lineAbove=true;
        rows[2].run=[this,life]{if(life.expired())return;mDebugInSearch=!mDebugInSearch;mSearchMarkup.clear();requestRefresh();};
        return rows;
    }
private:
    static bool isDedicated(const std::string& area) { return area == "About Slipstream" || area == "Debug settings" || area == "Performance"; }
    ssprefs::Scope scopeFilter() const
    {
        return mScope == "account" ? ssprefs::Scope::Account : mScope == "global" ? ssprefs::Scope::Global :
               mScope == "action" ? ssprefs::Scope::Action : ssprefs::Scope::All;
    }
    void clearSearch()
    {
        mSearch.clear(); mTypedSearch.clear(); mAppliedSearch.clear(); mSearchPending = mSearchNow = false;
        dirty("search");
    }
    // The field's text becomes the shown query once typing pauses (kSearchDebounce), at once on
    // Enter or when it is emptied. True when the shown query changed.
    bool applyTypedSearch(F64 now)
    {
        if (mSearch != mTypedSearch) { mTypedSearch = mSearch; mSearchEditedAt = now; mSearchPending = true; }
        if (!mSearchPending) return false;
        std::string wanted = mSearch.substr(0, 200);
        const auto notSpace = [](unsigned char c) { return c != ' ' && c != '\t'; };
        wanted.erase(wanted.begin(), std::find_if(wanted.begin(), wanted.end(), notSpace));
        wanted.erase(std::find_if(wanted.rbegin(), wanted.rend(), notSpace).base(), wanted.end());
        if (!wanted.empty() && !mSearchNow && now - mSearchEditedAt < ssprefs::kSearchDebounce) return false;
        mSearchPending = mSearchNow = false;
        if (wanted == mAppliedSearch) return false;
        mAppliedSearch = wanted;
        return true;
    }
    // One placement through its original control, with the restart markers the page shows.
    void readState(size_t i)
    {
        const auto& p = ssprefs::kPlacements[i];
        mStates[i] = mSession.read(p);
        auto original = gStartupValues.find(p.binding);
        if (*p.restart && original != gStartupValues.end())
            if (auto* ctrl = mSession.control(p); ctrl && ctrl->getControlVariable())
                mStates[i].pendingRestart = !llsd_equals(original->second, ctrl->getControlVariable()->getValue());
        if (std::string_view(p.binding) == "RenderVKProjShadowMax")
            if (auto* ctrl = mSession.control(p); ctrl && ctrl->getValue().asInteger() > gStartupProjectorCapacity)
            {
                mStates[i].restart = "Viewer restart (above startup capacity)";
                mStates[i].pendingRestart = true;
            }
        if (std::string_view(p.name) == "apply_skin")
        {
            auto skin = gStartupValues.find("SkinCurrent");
            if (skin != gStartupValues.end()) mStates[i].pendingRestart = !llsd_equals(skin->second, LLSD(gSavedSettings.getString("SkinCurrent")));
        }
    }
    // The side list (board 10): sections, a line, the pages that are not settings; none marked while
    // results replace the page (board 10c).
    bool syncSidebar(bool newDocument)
    {
        const std::string sidebar = ssprefs::sidebar(mInResults ? std::string() : mFilter.area);
        bool updated = false;
        if (auto* element = doc->GetElementById("prefsSidebar"); element && (newDocument || sidebar != mSidebar)) { element->SetInnerRML(sidebar); updated = true; }
        mSidebar = std::move(sidebar);
        return updated;
    }
    // Esc: the query first, then Changed. False when neither was on (Esc then lets the window go).
    // A number's words and value at once, as its slider moves: into its bound rows (their {{caption}} must not be
    // overwritten, their value must not lag the slider), or the literal span's text while its kind is still markup.
    void showNumber(int index, const ssprefs::State& state)
    {
        double value = 0;
        try { value = std::stod(state.value); } catch (const std::exception&) {}
        const std::string caption = ssprefs::numericCaption(ssprefs::kPlacements[index], state);
        if (ssprefs::showNumber(mRows, size_t(index), value, caption)) dirty("rows");
        else if (auto* label = doc->GetElementById("number-" + std::to_string(index))) label->SetInnerRML(ssprefs::escape(caption));
    }
    // The rows the shown markup drew become the bound rows (rows[slot]); only from markup that is shown, so a slot
    // always names the row its control stands in.
    void syncRows(ssprefs::RowSlots& slots)
    {
        mRows.swap(slots.rows);
        dirty("rows");
    }
    bool leaveResultsByKey()
    {
        if (!mSearch.empty() || !mAppliedSearch.empty()) { clearSearch(); requestRefresh(); return true; }
        if (mFilter.changedOnly) { mFilter.changedOnly = false; dirty("changedOnly"); requestRefresh(); return true; }
        return false;
    }
    // The page again, as it was: its markup is rebuilt by the next pass and, when nothing navigated
    // meanwhile, scrolled back to where it was.
    void leaveResults()
    {
        mInResults = false; mResultsRead = false; mSearchMarkup.clear(); mResultsKey.clear(); mMarkup.clear();
        mRefresh = true; changed = true;
        for (const char* id : {"prefsGroups", "prefsNote", "prefsPrevious", "prefsNext", "prefsHolds"})
            if (auto* e = doc->GetElementById(id)) e->RemoveProperty("display");
        if (auto* presets = doc->GetElementById("prefsPresets"))
        {
            if (mGraphics) presets->RemoveProperty("display");
            else presets->SetProperty("display", "none");
        }
        mRestoreScroll = (mJump < 0 && mReturnArea == mFilter.area && mReturnTab == mFilter.tab) ? mReturnScroll : -1.f;
        mSession.forgetNativeTab();   // edits in the results selected other source pages
        mSession.activate(mFilter.area, mExplorer.page);
        mDedicatedArea.clear();       // a page of its own mounts again
    }
    // The results page (a search, Changed, or both): every listed match as the control it has on its
    // page, from the same builders (ssprefs::row / ownedActions) and the same callbacks.
    bool syncResults(F64 now, bool newDocument)
    {
        bool updated = newDocument;
        auto* rows = doc->GetElementById("prefsRows");
        if (!rows) return false;
        if (!mInResults || newDocument)
        {
            if (!mInResults)
            {
                mReturnArea = mFilter.area; mReturnTab = mFilter.tab;
                mReturnScroll = mDedicatedArea.empty() ? rows->GetScrollTop() : 0.f;
            }
            mInResults = true; mResultsRead = false; mSearchMarkup.clear(); mResultsKey.clear();
            if (mRound3.leave()) rows->RemoveProperty("overflow-y");
            mDedicatedArea.clear(); mJump = -1; mRestoreScroll = -1.f;
            for (const char* id : {"prefsPresets", "prefsGroups", "prefsNote", "prefsPerfNav", "prefsMetricSearch", "prefsPrevious", "prefsNext", "prefsHolds"})
                if (auto* e = doc->GetElementById(id)) e->SetProperty("display", "none");
            if (!sSearchIndex.built()) sSearchIndex.build(ssprefs::kPlacements, mStates.size());
            syncSidebar(newDocument);
            updated = true;
        }
        watchSettings(now);
        mLastScope = mScope;
        mFilter.scope = scopeFilter();
        const std::string key = mAppliedSearch + "\x1f" + mScope + (mFilter.changedOnly ? "\x1f" "changed" : "");
        const bool queryChanged = key != mResultsKey;
        const bool fullRead = !mResultsRead || mSettingsDirty;
        if (!fullRead && !mRefresh && !queryChanged && !newDocument && now < mNextPoll) { mRenderedDoc = doc; return updated; }
        VK_UI_HITCH_SCOPE("vk_uiSettingsSearch");
        mNextPoll = now + 1.;   // edits and setting commits refresh at once; this only catches owner-written text / lists
        if (fullRead)
        {
            // Once on entering (and after a setting changed anywhere): every placement's state, so
            // dependencies, Changed and greying match the pages. Typing re-ranks without this.
            // Changed lists every changed setting: the meta areas' controllers must exist to say so
            // (as the former universal pass did).
            if (mFilter.changedOnly)
            {
                bool built = false;
                for (const char* area : {"Performance", "About Slipstream", "Debug settings"})
                    if (mResultAreas.insert(area).second) { mSession.activate(area); built = true; }
                if (built) mSession.activate(mFilter.area, mExplorer.page);
            }
            mSession.refresh(true);
            for (size_t i = 0; i < mStates.size(); ++i) readState(i);
            mResultsRead = mReadOnce = true; mSettingsDirty = false;
        }
        auto hits = ssprefs::resultRows(ssprefs::kPlacements, mStates, sSearchIndex, mAppliedSearch, mFilter.scope, mFilter.changedOnly);
        if (queryChanged) { mSearchShown = ssprefs::kSearchPage; mResultsKey = key; mResultsTop = true; mHighlighted = mRevealRow; mRevealRow = -1; }
        const size_t shown = std::min(mSearchShown, hits.size());
        // Meta areas construct their controllers only when one of their rows is shown (opening a
        // search never collects diagnostics it does not list).
        bool constructed = false;
        for (size_t n = 0; n < shown; ++n)
        {
            const std::string area = ssprefs::kPlacements[hits[n].row].area;
            if ((area == "Performance" || area == "About Slipstream" || area == "Debug settings" || area == "Report a problem") && mResultAreas.insert(area).second)
            { mSession.activate(area); constructed = true; }
        }
        if (constructed) mSession.activate(mFilter.area, mExplorer.page);
        // The shown rows (and their inline actions) again through their original controls: values
        // edited here or elsewhere since, lists prepared once as on their page.
        std::set<size_t> shownRows;
        for (size_t n = 0; n < shown; ++n) shownRows.insert(hits[n].row);
        if (!fullRead || constructed)   // controllers constructed just now: their rows read for the first time
        {
            for (size_t i = 0; i < mStates.size(); ++i)
                if (shownRows.count(i) || (*ssprefs::kPlacements[i].actionOwner && shownRows.count(ssprefs::actionOwner(ssprefs::kPlacements, mStates.size(), i))))
                    readState(i);
        }
        for (size_t row : shownRows)
        {
            mSession.prepare(ssprefs::kPlacements[row]);
            if (std::string_view(ssprefs::kPlacements[row].kind) == "combo_box") readState(row);
        }
        ssprefs::applyDependencies(ssprefs::kPlacements, mStates);
        ssholds::apply(ssprefs::kPlacements, mStates, LLHoldBacks::visible());
        // Cost badges stay on their pages (live timer text is kept out of structural markup there).
        auto view = mStates;
        for (auto& state : view) if (!state.cost.empty()) { state.cost = "-"; state.costColor = "unavailable"; state.costTooltip.clear(); }
        // The explorer's compatibility path: matching Performance signals, after the settings.
        std::string extra;
        if (!ssprefs::searchWords(mAppliedSearch).empty() && !mFilter.changedOnly)
        {
            size_t count = 0; std::string matches;
            const auto words = ssprefs::searchWords(mAppliedSearch);
            const auto& definitions = SSNewUIMetrics::instance().definitions();
            for (size_t i = 0; i < definitions.size(); ++i)
            {
                const auto& d = definitions[i];
                const std::string text = ssprefs::fold(d.id + " " + d.label + " " + d.page + " " + d.description);
                if (std::any_of(words.begin(), words.end(), [&text](const std::string& w) { return text.find(w) == std::string::npos; })) continue;
                if (count++ < 12) matches += ssprefs::button(d.label, "metricMatch(" + std::to_string(i) + ")");
            }
            if (count)
                extra = "<div class=\"pref-card search-card search-signals\"><div class=\"search-head\"><span class=\"search-section\">Performance signals</span><span class=\"caption search-count\">" +
                        std::to_string(count) + (count == 1 ? " signal" : " signals") + "</span></div><div class=\"metric-toolbar\">" + matches +
                        ssprefs::button("Explore all in Performance", "metricMatch(-1)") + "</div></div>";
        }
        // The debug settings are not in these results (decision 8); with "Debug settings in search" on
        // (More), a line opens them filtered by the same words.
        if (mDebugInSearch && !ssprefs::searchWords(mAppliedSearch).empty())
            extra += "<div class=\"search-more\">" + ssprefs::button("Search the debug settings for \xe2\x80\x9c" + ssprefs::escape(mAppliedSearch) + "\xe2\x80\x9d", "debugSearch()", true, "tb") + "</div>";
        const std::string returnTo = mReturnTab.empty() ? mReturnArea : mReturnArea + " \xe2\x80\xba " + mReturnTab;
        ssprefs::RowSlots slots;
        const std::string markup = [&] { ssprefs::CollectRows collect(slots); return ssprefs::searchBody(ssprefs::kPlacements, view, hits, shown, ssprefs::columnsFor(rows->GetClientWidth()),
                                                       mAppliedSearch, returnTo, mHighlighted, extra); }();
        const std::string heading = !mAppliedSearch.empty() ? std::string("Settings that match") : std::string("Changed settings");   // board 10c
        const std::string summary = ssprefs::searchSummary(hits.size(), shown, mAppliedSearch, mFilter.changedOnly);
        if (heading != mHeading) { mHeading = heading; dirty("heading"); updated = true; }
        if (summary != mSummary) { mSummary = summary; dirty("summary"); updated = true; }
        // An edit in progress keeps its caret / open list until it commits.
        bool editing = false;
        for (auto* element = doc->GetContext()->GetFocusElement(); element && element != doc; element = element->GetParentNode())
            if (element->GetId().compare(0, 6, "value-") == 0 || element->GetTagName() == "select") editing = true;
        if (markup != mSearchMarkup && (!editing || queryChanged))
        {
            rows->SetInnerRML(markup); mSearchMarkup = markup; updated = true;
            if (mResultsTop) rows->SetScrollTop(0);
            mResultsTop = false;
        }
        if (markup == mSearchMarkup) syncRows(slots);
        syncCounts();
        mRenderedDoc = doc; mRefresh = false;
        return updated;
    }
    // The header's Changed count (settings changed from their defaults, each once) and the footer's
    // (changes not yet applied, restarts waiting, or a refused change in words).
    void syncCounts()
    {
        std::set<std::string> changedKeys;
        for(size_t i=0;i<mStates.size();++i)
            if(mStates[i].resettable&&mStates[i].modified&&*ssprefs::kPlacements[i].binding&&!ssprefs::kPlacements[i].hidden)changedKeys.insert(ssprefs::kPlacements[i].binding);
        const std::string count=changedKeys.empty()?std::string():std::to_string(changedKeys.size());
        if(count!=mChangedCount){mChangedCount=count;dirty("changedCount");}
        const int pendingNow=int(mSession.pendingChanges());
        if(pendingNow!=mPending){mPending=pendingNow;dirty("pending");}
        std::string footer=!mStatus.empty()?mStatus:mPending==1?"1 change not applied":mPending>1?std::to_string(mPending)+" changes not applied":"";
        if(mRestarts)footer+=std::string(footer.empty()?"":" \xc2\xb7 ")+(mRestarts==1?"1 change takes effect after a restart":std::to_string(mRestarts)+" changes take effect after a restart");
        if(footer!=mFooter){mFooter=footer;dirty("footer");}
    }
    int rowIndex(const Rml::VariantList& args) const
    {
        if (args.empty()) return -1;
        const int index = args[0].Get<int>();
        return index >= 0 && size_t(index) < mStates.size() ? index : -1;
    }
    void yieldForTool()
    {
        if (auto* tool = mSession.activeTool()) { mTool = tool->getHandle(); mToolYielded = true; }
    }
    void changedRow(int index, bool accepted)
    {
        yieldForTool();
        mControllerConfiguring = std::string_view(ssprefs::kPlacements[index].file) == "panel_preferences_game_control.xml";
        // The footer speaks only when a change was refused, and names the setting; it clears when
        // another section or tab opens.
        mHighlighted = index;
        mStatus = accepted ? std::string() : ssprefs::rowLabel(ssprefs::kPlacements[index], mStates[size_t(index)]) + " was not changed: that value is not available here.";
        dirty("status"); requestRefresh();
    }
    void requestRefresh() { mRefresh = true; changed = true; }
    // One commit-signal connection per bound setting (global and per-account): any change made
    // anywhere -- this window, a preset, Debug settings, the tuner, a script -- marks the next
    // poll for a full pass. Settings that do not exist yet (per-account before login) are looked
    // up again every 5 s until they resolve; a lookup is a map find, no floater work.
    void watchSettings(double now)
    {
        if(mWatchComplete||now<mWatchRetry)return;
        mWatchRetry=now+5.;
        bool complete=true;
        for(const auto& p:ssprefs::kPlacements)
        {
            if(!*p.binding||mWatched.count(p.binding))continue;
            LLControlVariablePtr control=(std::string_view(p.scope)=="account"?gSavedPerAccountSettings:gSavedSettings).getControl(p.binding);
            if(!control){complete=false;continue;}
            mWatched.insert(p.binding);
            mSettingWatch.emplace_back(control->getSignal()->connect([this](LLControlVariable*,const LLSD&,const LLSD&){mSettingsDirty=true;changed=true;}));
        }
        mWatchComplete=complete;
    }
    // The hold-back banner lives outside the rows (it survives row rebuilds and paging). Returns
    // true when it changed; "" empties it (an empty container takes no height).
    bool syncHolds(Rml::ElementDocument* doc,const std::string& markup)
    {
        auto* holds=doc->GetElementById("prefsHolds");
        if(!holds||(markup==mHoldMarkup&&mHoldDoc==doc))return false;
        holds->SetInnerRML(markup);mHoldMarkup=markup;mHoldDoc=doc;
        return true;
    }
    void activateTab(int index)
    {
        const auto names=ssprefs::tabs(ssprefs::kPlacements,mStates.size(),mFilter.area);
        if(index<0 || size_t(index)>=names.size())return;
        if(!mSession.selectNativeTab(mFilter.area,names[size_t(index)])){mStatus="Resolve the current value before switching tabs.";dirty("status");return;}
        chooseArea(mFilter.area,names[size_t(index)]);clearSearch();mFilter.changedOnly=false;
       dirty("changedOnly");mFirst=0;mHighlighted=-1;mScrollTop=true;mFocusTab=index;
        mSession.selectNativeTab(mFilter.area,mFilter.tab);requestRefresh();
    }
    static std::string performanceTab(const std::string& page)
    {
        if(page=="Capture")return "Capture";
        if(page=="Graphics quick settings"||page=="Auto tuning"||page=="Nearby avatars"||page=="Avatar complexity"||page=="HUDs"||page=="Lag diagnostics")return "Controls";
        return "Metrics";
    }
    void chooseArea(const std::string& area,const std::string& requested="")
    {
        if(mStatus.find(" was not changed")!=std::string::npos){mStatus.clear();dirty("status");}
        if(!mFilter.tab.empty())mRememberedTabs[mFilter.area]=mFilter.tab;
        mFilter.area=area;
        const auto names=ssprefs::tabs(ssprefs::kPlacements,mStates.empty()?std::size(ssprefs::kPlacements):mStates.size(),area);
        const std::string choice=requested.empty()?mRememberedTabs[area]:requested;
        mFilter.tab=std::find(names.begin(),names.end(),choice)!=names.end()?choice:names.empty()?"":names.front();
        mRememberedTabs[area]=mFilter.tab;
        if(area=="Performance" && performanceTab(mExplorer.page)!=mFilter.tab)
            mExplorer.page=mFilter.tab=="Capture"?"Capture":mFilter.tab=="Controls"?"Auto tuning":"Overview";
    }
    void jump(int index)
    {
        if(index<0 || size_t(index)>=mStates.size())return;
        const auto& p=ssprefs::kPlacements[index];
        mSession.activate(p.area,p.group);
        if(!mSession.selectNativeTab(p.area,p.tab)){mStatus="Resolve the current value before switching tabs.";dirty("status");return;}
        chooseArea(p.area,p.tab);
        if(*p.feature)mExpanded.insert(p.feature);
        mSession.activate(mFilter.area,mExplorer.page);mSession.selectNativeTab(mFilter.area,mFilter.tab);
        const auto units=ssprefs::layoutUnits(ssprefs::kPlacements,mStates,mFilter);
        for(size_t n=0;n<units.size();++n)
            if(units[n].row==ssprefs::actionOwner(ssprefs::kPlacements,mStates.size(),size_t(index)) || (*p.feature && units[n].feature==p.feature)){mFirst=(n/kPageSize)*kPageSize;break;}
        mHighlighted=mJump=index;requestRefresh();
    }
    void toggleFeature(int index)
    {
        const auto& p=ssprefs::kPlacements[index];const auto* feature=ssprefs::featureFor(p);if(!feature)return;
        const auto source=mSession.read(p);const bool wasOn=feature->inverted?!ssprefs::numberValue(source.value):ssprefs::numberValue(source.value)!=0;
        const bool on=!wasOn;
        if(wasOn)mFeatureValues[feature->id]=source.value;
        if(std::string_view(p.kind)=="button"){changedRow(index,mSession.act(p));return;}
        std::string input;
        if(std::string_view(p.kind)=="check_box")input=(feature->inverted?!on:on)?"true":"false";
        else if(std::string_view(p.kind)=="combo_box"||std::string_view(p.kind)=="radio_group")
        {
            int selected=-1;
            for(size_t i=0;i<source.choices.size();++i)
            {
                const auto& choice=source.choices[i];const double value=choice.value.empty()?double(i):ssprefs::numberValue(choice.value);
                if(!choice.enabled)continue;
                if(!on && value==0){selected=int(i);break;}
                if(on && value!=0){if(selected<0)selected=int(i);if(choice.value==mFeatureValues[feature->id]){selected=int(i);break;}}
            }
            if(selected<0)return;
            input=std::to_string(selected);
        }
        else input=on?(ssprefs::numberValue(mFeatureValues[feature->id])!=0?mFeatureValues[feature->id]:"1"):"0";
        changedRow(index,mSession.edit(p,input));
    }
    void finish(bool accept)
    {
        // A field may still own the current edit when Done is clicked: the normal
        // change event commits on blur before this button's click.
        if (mSession.finish(accept)) SSNewUIWindows::instance().close(this);
        else { mStatus = "Resolve the current value before closing."; dirty("status"); }
    }
    std::set<std::string> mExpanded;
    // The tip card (syncTip): the row under the pointer, since when, the row it was laid out for, its parts.
    static constexpr F64 kTipRest = 0.3;      // the kit's rest (camera mode's, the status bar's)
    static constexpr float kTipWidth = 300.f; // dp
    int mTipRow = -1, mTipShownFor = -1;
    std::array<int, 3> mTipAt = {0, 0, 0};   // the card's width, left and top as last set (dp)
    F64 mTipSince = 0;
    std::string mTip, mTipWhat, mTipLow, mTipHigh, mTipCost;
    std::map<std::string,std::string> mRememberedTabs,mFeatureValues;
    std::string mQualityMarkup;
    // Live costs start on (board 10b; the owner, 2026-11-29): they read the pass timers the viewer already
    // has (GPU timestamps, a few microseconds a frame), only while Graphics is shown, held 2 s after.
    bool mLiveCosts=true;
    // The search (ssnewuiprefssearch.h): mSearch is the field (bound), mAppliedSearch what the results
    // page shows (after kSearchDebounce of no typing, at once on Enter); the index is folded once.
    std::vector<ssprefs::Row> mRows; // stage 3: the bound rows (syncRows)
    std::string mSearch, mTypedSearch, mAppliedSearch, mResultsKey, mSearchMarkup, mReturnArea, mReturnTab;
    F64 mSearchEditedAt = 0;
    int mRevealRow = -1;   // a Ctrl+K setting on a page of its own: highlighted on its results page
    bool mSearchPending = false, mSearchNow = false, mInResults = false, mResultsRead = false, mResultsTop = false;
    size_t mSearchShown = ssprefs::kSearchPage;
    float mReturnScroll = -1.f, mRestoreScroll = -1.f;
    std::set<std::string> mResultAreas;   // meta areas whose controllers a results page constructed
    int mFocusTab=-1;
    SSNewUIPrefsSession mSession;
    SSNewUISettingsPanels mRound3;
    std::string mDedicatedArea;
    std::vector<boost::signals2::scoped_connection> mSettingWatch;   // disconnected with this window
    std::set<std::string> mWatched;
    bool mSettingsDirty=true,mWatchComplete=false,mReadOnce=false;double mWatchRetry=0,mExternalNext=0;
    uint64_t mHoldGeneration=~uint64_t(0);std::string mFullArea,mFullTab;int mFullColumns=0;
    std::vector<std::pair<size_t,bool>> mCostRows;   // shown area's cost badges: placement, feature on
    SSNewUIMetricExplorer mExplorer;
    std::string mPerfNavigation;
    ssprefs::Filter mFilter;
    std::vector<ssprefs::State> mStates;
    std::map<int, int> mSelectedLists;
    std::string mScope = "all", mDebugScope = "all", mLastScope = "all", mHeading, mSummary, mPreset;
    std::string mStatus;   // a refused change or a value to resolve; the footer says it in place of the count
    std::string mMarkup, mSidebar, mGroups, mDesiredGroup, mNote, mFooter, mChangedCount;
    int mPending = 0;
    size_t mRestarts = 0;
    bool mDebugInSearch = false;
    bool mBuildingMarkup = false;   // sync() is rebuilding markup: select changes in it are not edits
    std::shared_ptr<char> mLifetime = std::make_shared<char>();   // More's rows run after a menu closes
    int mDesiredRow = -1; // a "row:" reveal, jumped to on the next full pass
    std::string mHoldMarkup;
    ssprefs::ReportShot mShot;   // the screenshot preview the page shows (Report a problem)
    std::string mShotFrame;      // its frame's content as last applied
    Rml::ElementDocument* mHoldDoc = nullptr;
    size_t mFirst = 0;
    int mHighlighted = -1, mJump = -1;
    bool mGraphics = true, mRefresh = true, mScrollTop = true;
    F64 mNextPoll = 0;
    LLHandle<LLFloater> mTool;
    bool mToolYielded = false, mControllerConfiguring = false;
    Rml::ElementDocument* mRenderedDoc = nullptr;
};
} // namespace

void ssNewUIRegisterPreferences(SSNewUIWindows& windows)
{
    if (gStartupValues.empty())
    {
        gStartupProjectorCapacity = std::max(16, gSavedSettings.getS32("RenderVKProjShadowMax"));
        gStartupValues.emplace("SkinCurrent", gSavedSettings.getString("SkinCurrent"));
        for (const auto& p : ssprefs::kPlacements)
            if (*p.restart && *p.binding)
                if (LLControlVariablePtr variable = (std::string_view(p.scope) == "account" ? gSavedPerAccountSettings : gSavedSettings).getControl(p.binding))
                    gStartupValues.emplace(p.binding, variable->getValue());
    }
    SSNewUIWindows::Kind k;
    k.kind = "preferences"; k.title = "Settings";
    k.place = {60.f, 56.f, 1280.f, 860.f};
    if(gViewerWindow && gViewerWindow->getWindowWidthScaled()>=2800)
    {k.place.w=float(std::min(3200,gViewerWindow->getWindowWidthScaled()-120));k.place.h=float(std::min(1560,gViewerWindow->getWindowHeightScaled()-120));} k.minW = 780.f; k.minH = 480.f;
    k.make = [](const std::string&) -> std::unique_ptr<SSNewUIWindow> { return std::make_unique<PreferencesWindow>(); };
    k.restore = false; // account/server transaction begins only when explicitly opened
    windows.registerKind(k);
}
