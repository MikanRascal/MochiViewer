// The native layout shares the existing preference controls' authority and transactions.
// These registry instances are never shown. Custom actions keep their original controllers.
#pragma once
#include "ssnewuiprefsmodel.h"
#include "ssnewuiprefsreport.h"
#include "llsd.h"
#include "lluuid.h"
#include "llui.h"
#include <memory>
#include <map>
#include <set>
#include <string>
#include <vector>

class LLView;
class LLFloater;
class LLUICtrl;
class LLFloaterPreference;
class LLFloaterPreferenceProxy;
class LLFloaterPreferenceGraphicsAdvanced;
class LLFloaterPreferenceViewAdvanced;

class SSNewUIPrefsSession
{
public:
    bool begin();
    bool permitted(const ssprefs::Placement&) const;
    bool selectNativeTab(const std::string& area, const std::string& tab);
    // The next selectNativeTab selects its source page again (edits from the search results page
    // selected other source pages meanwhile).
    void forgetNativeTab() { mNativeAreaTab.clear(); }
    std::vector<ssprefs::Choice> graphicsPresets();
    bool loadGraphicsPreset(int index);
    void refresh(bool universal = false);
    // The once-a-second poll between full passes: only the floater that writes non-setting
    // output text for this area (the advanced graphics floater: video memory, region-load
    // distance, frame generation status). No other floater runs on a timer.
    void refreshExternal(const std::string& area);
    void openCrashReport();
    void selectDebugScope(const std::string& scope);
    // Report a problem's screenshot preview, polled by the page while that area is shown: asks the atlas
    // for the report's picture (its upload advances only while asked for) and logs once per shot when
    // the preview becomes available or is given up on, and why.
    ssprefs::ReportShot screenshot(double now);
    void activate(const std::string& area, const std::string& group = "");
    void pageList(const ssprefs::Placement&, int direction);
    bool avatarAction(const ssprefs::Placement&, int row, const std::string& action);
    LLView* view(const ssprefs::Placement&) const;
    void showAudioDevices(bool visible);
    void prepare(const ssprefs::Placement& placement, bool force = false);
    ssprefs::State read(const ssprefs::Placement& placement);
    bool edit(const ssprefs::Placement& placement, const std::string& value);
    bool reset(const ssprefs::Placement& placement);
    void inventoryDrop(const ssprefs::Placement& placement, bool drop, EDragAndDropType type, void* cargo, EAcceptance* accept);
    bool act(const ssprefs::Placement& placement);
    bool invertSelectedAxis(const ssprefs::Placement& placement, int row);
    bool selectCell(const ssprefs::Placement& placement, int row, int column);
    void selectControllerInput(int input);
    void configureGameControls(bool enabled);
    bool finish(bool accept, bool appQuitting = false);
    // Apply (decision 8: Cancel, Apply, OK): keep the changes as OK does -- the classic OK path, which
    // saves them -- and stay open in a new transaction, so Cancel then puts back only what changed after.
    bool apply();
    // The settings whose value differs from the last Apply (or from the opening): the footer's count and
    // what Apply has to keep. One lookup per bound setting; no floater work.
    size_t pendingChanges() const;
    LLFloater* activeTool() const;
    LLUICtrl* control(const ssprefs::Placement& placement) const;
private:
    bool selectSourcePage(const ssprefs::Placement&);
    LLView* owner(const ssprefs::Placement& placement) const;
    LLView* resolveView(const ssprefs::Placement& placement) const;
    LLFloaterPreference* mMain = nullptr;
    LLFloaterPreferenceProxy* mProxy = nullptr;
    LLFloaterPreferenceGraphicsAdvanced* mGraphics = nullptr;
    LLFloaterPreferenceViewAdvanced* mCamera = nullptr;
    std::set<LLUICtrl*> mPrepared;
    std::map<std::string,const ssprefs::Placement*> mTabSelections;
    std::map<std::string, LLHandle<LLFloater>> mMeta;   // by handle: LLFloaterReg destroys these at shutdown
    LLFloater* meta(const std::string& name) const;
    std::map<LLUICtrl*, size_t> mListOffsets;
    std::map<LLUICtrl*, LLUUID> mListSelection; // transient UI identity, never serialized
    std::string mActiveArea, mActiveGroup, mScreenshotSource, mNativeAreaTab, mPerformanceGroup = "__unselected__", mDebugScope = "all";
    LLFloater* presetLoader();
    LLHandle<LLFloater> mPresetLoader;   // a handle: LLFloaterReg destroys the floater at shutdown (exit crash 2026-11-25)
    double mNextPayload = 0;
    ssprefs::ReportShotTracker mShotTracker;
    LLSD mProxyUsername, mProxyPassword; // original field snapshot; never logged/serialized here
    std::map<std::string, LLSD> mApplied; // each bound setting's value at the opening or the last Apply
    void snapshotApplied();
    bool mOpen = false, mVoiceActive = false;
    // Resolved views by placement (view() walks the floater by name, recursively): handles, so a
    // destroyed meta floater's view is looked up again, never used.
    mutable std::map<const ssprefs::Placement*, LLHandle<LLView>> mViews;
};
