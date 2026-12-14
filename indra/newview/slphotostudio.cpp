/**
 * @file slphotostudio.cpp
 * @brief Photo Studio (#1669): what there is one of while it lives. See slphotostudio.h.
 *
 * Slipstream Photo Studio: originally alfloaterlightbox.cpp from Alchemy Viewer's Lightbox (upstream
 * Alchemy, credited); the grading, Looks, undo and day cycle logic is still Rye Mutt's (it was the classic
 * SLFloaterPhotoStudio), under the notice in slphotostudio.h.
 */

#include "llviewerprecompiledheaders.h"
#include "slphotostudio.h"

#include "slkeycommands.h"
#include "slphotostudiocatalog.h"
#include "slphotostudioview.h"

#include "llagent.h"
#include "llenvironment.h"
#include "llfloaterpopout.h"
#include "llfloaterreg.h"
#include "llframetimer.h"
#include "llnotificationsutil.h"
#include "llpresetsmanager.h"
#include "llsdutil.h"
#include "llsettingsvo.h"
#include "lltimer.h"
#include "lltoolmgr.h"
#include "lltrans.h"
#include "llviewercontrol.h"
#include "pipeline.h"
#include "rlvactions.h"
#include "slfxpresets.h"
#include "slfxstack.h"
#include "sltoolscenepicker.h"
#include "slwhitebalancesolver.h"

#include <algorithm>
#include <cctype>

namespace
{
// Everything recorded while this lives becomes a single undo step, called `label` in the history list.
struct ScopedHistoryGroup
{
    explicit ScopedHistoryGroup(SLGradeHistory& history, const std::string& label = std::string()) : mHistory(history)
    {
        mHistory.beginGroup(label);
    }
    ~ScopedHistoryGroup() { mHistory.endGroup(); }
    ScopedHistoryGroup(const ScopedHistoryGroup&) = delete;
    ScopedHistoryGroup& operator=(const ScopedHistoryGroup&) = delete;
    SLGradeHistory& mHistory;
};

struct ScopedTrue
{
    explicit ScopedTrue(bool& flag) : mFlag(flag) { mFlag = true; }
    ~ScopedTrue() { mFlag = false; }
    ScopedTrue(const ScopedTrue&) = delete;
    ScopedTrue& operator=(const ScopedTrue&) = delete;
    bool& mFlag;
};

// What a fresh Photo Studio shows: four panels, the two grading pages, the sky and the scopes.
const std::array<const char*, SLPhotoStudio::MAX_SLOTS> DEFAULT_SECTIONS = { { "look", "lens", "sky", "scopes" } };

// The window's strings (the classic floater's floater.string entries).
const std::pair<const char*, const char*> kStrings[] = {
    { "title", "Photo Studio" },
    { "title_bypassed", "Photo Studio ([COUNT] grading sections off)" },
    { "look_name_modified", "[NAME] *" },
    { "history_reset_section", "Reset [SECTION]" },
    { "history_reset_setting", "Reset [SETTING]" },
    { "history_look", "Look: [NAME]" },
    { "history_revert", "Revert to [NAME]" },
    { "history_white_balance", "White balance pick" },
    { "history_settings", "[COUNT] settings" },
    { "history_start", "Start of history" },
    { "effects_section", "Effects" },
    { "find_none", "Nothing called \"[TEXT]\"" },
    { "find_result", "[INDEX] of [COUNT]: [WHAT]" },
};

// Count of grading sections switched off for comparison.
S32 bypassedSections(U32 mask)
{
    static constexpr U32 section_bits[] = {
        LLPipeline::GRADE_BYPASS_BASIC, LLPipeline::GRADE_BYPASS_PRIMARIES, LLPipeline::GRADE_BYPASS_SPLIT,
        LLPipeline::GRADE_BYPASS_LUT,   LLPipeline::GRADE_BYPASS_CURVE,
    };
    S32 count = 0;
    for (U32 bit : section_bits)
        if (mask & bit)
            ++count;
    return count;
}

// How well `hay` matches `needle` (both lower case): 0 exact, 1 prefix, 2 a word's prefix, 3 anywhere; -1 not at all.
S32 matchScore(const std::string& hay, const std::string& needle)
{
    if (needle.empty())
        return -1;
    if (hay == needle)
        return 0;
    const size_t at = hay.find(needle);
    if (at == std::string::npos)
        return -1;
    if (at == 0)
        return 1;
    if (!isalnum((unsigned char)hay[at - 1]))
        return 2;
    return 3;
}

const std::string FX_UNIFORM_PREFIX = "fx:u:";
const std::string FX_TECHNIQUE_PREFIX = "fx:t:";

bool startsWith(const std::string& s, const std::string& prefix)
{
    return s.compare(0, prefix.size(), prefix) == 0;
}

const slpscat::Setting* catalogSetting(const std::string& key)
{
    for (const slpscat::Setting& s : slpscat::kSettings)
        if (key == s.key)
            return &s;
    return nullptr;
}
} // namespace

// ============================================================================
// Sections
// ============================================================================

bool SLPhotoStudio::SectionDef::shows(const std::string& page, const std::string& section_name) const
{
    if (page != mPage)
        return false;
    if (mSections.empty())
        return true;
    static const std::string ADV = "_adv";
    std::string base = section_name;
    if (base.size() > ADV.size() && base.compare(base.size() - ADV.size(), ADV.size(), ADV) == 0)
        base.erase(base.size() - ADV.size());
    return std::find(mSections.begin(), mSections.end(), base) != mSections.end();
}

// static
const std::vector<SLPhotoStudio::SectionDef>& SLPhotoStudio::sections()
{
    static const std::vector<SectionDef> table = {
        { "look", "look", "Look (everything)", {} },
        { "tone", "look", "Look: Exposure & Tone", { "sec_tone" } },
        { "grading", "look", "Look: Color Grading", { "sec_grading", "sec_basic", "sec_primaries", "sec_split", "sec_lut", "sec_curve" } },
        { "lens", "lens", "Lens (everything)", {} },
        { "dof", "lens", "Lens: Depth of Field", { "sec_dof", "sec_bokeh" } },
        { "bloom", "lens", "Lens: Bloom, Flare & Dirt", { "sec_bloom", "sec_crossfilter", "sec_glow", "sec_flare", "sec_lensdirt" } },
        { "film", "lens", "Lens: Film & Optics", { "sec_aberration", "sec_ca", "sec_distortion", "sec_vignette", "sec_grain", "sec_sharp" } },
        { "scene", "scene", "Scene", {} },
        { "sky", "sky", "Sky", {} },
        { "cam", "cam", "Cam", {} },
        { "scopes", "scopes", "Scopes", {} },
        { "effects", "effects", "Effects (ReShade FX)", {} },
    };
    return table;
}

// static
const SLPhotoStudio::SectionDef* SLPhotoStudio::findSection(const std::string& id)
{
    for (const SectionDef& def : sections())
        if (def.mId == id)
            return &def;
    return nullptr;
}

// static
const SLPhotoStudio::SectionDef* SLPhotoStudio::pageSection(const std::string& page)
{
    for (const SectionDef& def : sections())
        if (def.mPage == page && def.isWholePage())
            return &def;
    return nullptr;
}

// static
bool SLPhotoStudio::shownForRenderer(const std::string& section_name)
{
    // The renderer's own test: HDR bloom runs with RenderHDREnabled, the legacy glow whenever it does not. The
    // cross filter is on the HDR side with the bloom it is seeded from.
    static const std::pair<const char*, bool> bloom_sections[] = {
        { "sec_bloom", true },        { "sec_bloom_adv", true }, { "sec_crossfilter", true },
        { "sec_crossfilter_adv", true }, { "sec_glow", false },  { "sec_glow_adv", false },
    };
    for (const auto& [name, for_hdr] : bloom_sections)
        if (section_name == name)
            return for_hdr == gSavedSettings.getBOOL("RenderHDREnabled");
    return true;
}

// static
const std::string& SLPhotoStudio::string(const char* name)
{
    static std::map<std::string, std::string> table;
    if (table.empty())
        for (const auto& [n, v] : kStrings)
            table[n] = v;
    static const std::string empty;
    const auto found = table.find(name);
    return found != table.end() ? found->second : empty;
}

// static
std::string SLPhotoStudio::format(const char* name, const std::map<std::string, std::string>& args)
{
    std::string out = string(name);
    for (const auto& [key, value] : args)
        for (size_t at = out.find(key); at != std::string::npos; at = out.find(key, at + value.size()))
            out.replace(at, key.size(), value);
    return out;
}

// ============================================================================
// Lifetime and the window
// ============================================================================

// static
std::unique_ptr<SLPhotoStudio>& SLPhotoStudio::slot()
{
    static std::unique_ptr<SLPhotoStudio> studio;
    return studio;
}

// static
SLPhotoStudio* SLPhotoStudio::find()
{
    return slot().get();
}

// static
SLPhotoStudio* SLPhotoStudio::get()
{
    if (!slot())
        slot().reset(new SLPhotoStudio());
    return slot().get();
}

// static
void SLPhotoStudio::show()
{
    get();
    SLPhotoStudioView::showWindow(SLPhotoStudioView::WIN_MAIN);
}

// static
void SLPhotoStudio::toggle()
{
    if (isShown())
        close();
    else
        show();
}

// static
bool SLPhotoStudio::isShown()
{
    return find() && SLPhotoStudioView::windowShown(SLPhotoStudioView::WIN_MAIN);
}

// static
void SLPhotoStudio::close()
{
    // Remembered as they are now, popped-out panels included; their windows and the history go with it.
    if (SLPhotoStudio* studio = find())
        studio->saveState();
    SLPhotoStudioView::closeStudioWindows();
    slot().reset();
}

// static
void SLPhotoStudio::showScopes()
{
    SLPhotoStudioView::showWindow(SLPhotoStudioView::WIN_SCOPES);
}

// static
void SLPhotoStudio::toggleScopes()
{
    if (scopesShown())
        closeScopes();
    else
        showScopes();
}

// static
void SLPhotoStudio::closeScopes()
{
    SLPhotoStudioView::hideWindow(SLPhotoStudioView::WIN_SCOPES);
}

// static
bool SLPhotoStudio::scopesShown()
{
    return SLPhotoStudioView::windowShown(SLPhotoStudioView::WIN_SCOPES);
}

// static
void SLPhotoStudio::showHistory()
{
    // The history is Photo Studio's: it opens with it.
    if (!isShown())
        show();
    SLPhotoStudioView::showWindow(SLPhotoStudioView::WIN_HISTORY);
}

// static
bool SLPhotoStudio::historyShown()
{
    return SLPhotoStudioView::windowShown(SLPhotoStudioView::WIN_HISTORY);
}

// static
void SLPhotoStudio::closeHistory()
{
    SLPhotoStudioView::hideWindow(SLPhotoStudioView::WIN_HISTORY);
}

SLPhotoStudio::SLPhotoStudio()
{
    for (S32 i = 0; i < MAX_SLOTS; ++i)
        mSlotSections[i] = DEFAULT_SECTIONS[i];

    // Undo watches exactly the settings a Look carries: a control worth saving is a control worth undoing. The
    // signal hands over the old value as well as the new one, and llcontrol fires it only on a real change.
    std::vector<std::string> looks_controls;
    LLPresetsManager::instance().getLooksControlNames(looks_controls);
    for (const std::string& setting : looks_controls)
    {
        LLControlVariable* controlp = gSavedSettings.getControl(setting);
        if (!controlp)
            continue;
        mHistoryConnections.emplace_back(controlp->getSignal()->connect(
            [this, setting](LLControlVariable*, const LLSD& new_value, const LLSD& old_value)
            { onGradeSettingChanged(setting, old_value, new_value); }));
    }
    mLooksListConnection = LLPresetsManager::instance().setPresetListChangeLooksCallback([this]() { refreshLookNames(); });
    refreshLookNames();
    loadState();
}

SLPhotoStudio::~SLPhotoStudio()
{
    // An armed white balance picker outliving Photo Studio would leave the user holding an eyedropper with
    // nothing left to tell. Put the previous tool back instead.
    if (LLToolMgr::instanceExists() && LLToolMgr::getInstance()->getCurrentTool() == SLToolScenePicker::getInstance())
        LLToolMgr::getInstance()->clearTransientTool();

    // The bypass mask lives in the pipeline and the switches that drive it live in the panels, so closing with
    // one off would leave a section suppressed with nothing on screen to say so. The comparison ends with the tool.
    LLPipeline::sGradeBypassMask = 0;

    // Same rule for the reference still: a full-resolution target nobody can see or turn off any more.
    gSavedSettings.setS32("RenderReferenceWipeMode", 0);
    gPipeline.clearReferenceStill();
}

std::string SLPhotoStudio::title() const
{
    const S32 bypassed = bypassedSections(LLPipeline::sGradeBypassMask);
    if (bypassed > 0)
        return format("title_bypassed", { { "[COUNT]", llformat("%d", bypassed) } });
    return string("title");
}

SLPhotoStudio::Key SLPhotoStudio::handleKey(KEY key, MASK mask)
{
    SLKeyCommands& key_commands = SLKeyCommands::instance();
    if (key_commands.matches("photo_undo", key, mask))
    {
        applyHistory(false);
        return Key::Handled;
    }
    if (key_commands.matches("photo_redo", key, mask) || key_commands.matches("photo_redo_alt", key, mask))
    {
        applyHistory(true);
        return Key::Handled;
    }
    if (key_commands.matches("find_in_floater", key, mask))
        return Key::Find;
    if (key >= '1' && key <= '4' && mask == MASK_CONTROL)
    {
        const S32 index = key - '1';
        if (index >= mLayout)
            return Key::Handled;
        mLastFocusedSlot = index;
        return Key(S32(Key::Slot1) + index);
    }
    return Key::None;
}

// --- Layout and state -------------------------------------------------------

void SLPhotoStudio::loadState()
{
    const S32 layout = gSavedSettings.getS32("SLPhotoStudioLayout");
    mLayout = (layout == 1 || layout == 2) ? layout : MAX_SLOTS;
    const LLSD panels = gSavedSettings.getLLSD("SLPhotoStudioPanels");
    if (panels.isArray())
    {
        for (S32 i = 0; i < MAX_SLOTS && i < (S32)panels.size(); ++i)
        {
            const LLSD& entry = panels[i];
            const std::string id = entry["section"].asString();
            if (findSection(id))
                mSlotSections[i] = id;
            mSlotPoppedOut[i] = entry["popped"].asBoolean();
        }
    }
    // A panel the layout does not show is not out in a window either.
    for (S32 i = mLayout; i < MAX_SLOTS; ++i)
        mSlotPoppedOut[i] = false;
}

void SLPhotoStudio::saveState()
{
    LLSD panels = LLSD::emptyArray();
    for (S32 i = 0; i < MAX_SLOTS; ++i)
    {
        LLSD entry;
        entry["section"] = mSlotSections[i];
        entry["popped"] = mSlotPoppedOut[i];
        panels.append(entry);
    }
    gSavedSettings.setLLSD("SLPhotoStudioPanels", panels);
    gSavedSettings.setS32("SLPhotoStudioLayout", mLayout);
}

void SLPhotoStudio::setLayout(S32 count)
{
    mLayout = (count == 1 || count == 2) ? count : MAX_SLOTS;
    // Out of the layout: a window a panel was out in goes too.
    for (S32 i = mLayout; i < MAX_SLOTS; ++i)
        mSlotPoppedOut[i] = false;
    saveState();
}

const std::string& SLPhotoStudio::slotSection(S32 index) const
{
    static const std::string none;
    return (index >= 0 && index < MAX_SLOTS) ? mSlotSections[index] : none;
}

void SLPhotoStudio::setSlotSection(S32 index, const std::string& id)
{
    if (index < 0 || index >= MAX_SLOTS || !findSection(id))
        return;
    mSlotSections[index] = id;
    saveState();
}

void SLPhotoStudio::popOut(S32 index)
{
    if (index < 0 || index >= mLayout || mSlotPoppedOut[index])
        return;
    mSlotPoppedOut[index] = true;
    saveState();
}

void SLPhotoStudio::putBack(S32 index)
{
    if (index < 0 || index >= MAX_SLOTS)
        return;
    mSlotPoppedOut[index] = false;
    saveState();
}

// --- Undo ---------------------------------------------------------------------

void SLPhotoStudio::onGradeSettingChanged(const std::string& name, const LLSD& before, const LLSD& after)
{
    if (mApplyingHistory)
        return; // our own write coming back round: recording it would append the undo to its own stack
    mHistory.record(name, before, after, (F32)LLTimer::getElapsedSeconds().value());
}

bool SLPhotoStudio::applyHistory(bool redo_direction)
{
    const SLGradeHistory::Transaction* stepp = redo_direction ? mHistory.redo() : mHistory.undo();
    if (!stepp)
        return false;
    const SLGradeHistory::Transaction step = *stepp; // copied: the pointer is into the history's own stack
    ScopedTrue applying(mApplyingHistory);
    bool effects_changed = false;
    for (const SLGradeHistory::Change& change : step)
    {
        const LLSD& value = redo_direction ? change.mAfter : change.mBefore;
        if (applyEffectChange(change.mName, value))
        {
            effects_changed = true;
            continue;
        }
        if (LLControlVariable* controlp = gSavedSettings.getControl(change.mName))
            controlp->setValue(value);
    }
    if (effects_changed)
        SLFxPresets::instance().markDirty(); // the effect preset now differs from its file, as any edit does
    // Deliberately no attempt to restore which Look was active: undo restores values, and the Look stays dirty.
    return true;
}

std::vector<SLPhotoStudio::HistoryRow> SLPhotoStudio::getHistoryRows()
{
    std::vector<HistoryRow> rows;
    if (mHistory.depth() == 0)
        return rows;
    // A first row that is no step at all: where the history starts.
    rows.push_back({ string("history_start"), std::string() });
    for (size_t index = 0; index < mHistory.depth(); ++index)
    {
        const SLGradeHistory::Transaction& changes = mHistory.at(index);
        HistoryRow row;
        row.mWhat = mHistory.labelOf(index);
        if (row.mWhat.empty())
        {
            if (changes.size() == 1)
                row.mWhat = captionFor(changes.front().mName);
            else
                row.mWhat = format("history_settings", { { "[COUNT]", llformat("%d", (S32)changes.size()) } });
        }
        // Where, when every change in the step is in one section: that is what tells five Strength steps apart.
        std::string common;
        bool one_section = !changes.empty();
        for (const SLGradeHistory::Change& change : changes)
        {
            const std::string where = sectionTitleFor(change.mName);
            if (where.empty() || (!common.empty() && where != common))
            {
                one_section = false;
                break;
            }
            common = where;
        }
        if (one_section)
            row.mWhere = common;
        rows.push_back(std::move(row));
    }
    return rows;
}

void SLPhotoStudio::goToHistory(size_t cursor)
{
    // A step at a time through applyHistory, so every step is written back exactly as Ctrl+Z and Ctrl+Y write it.
    size_t guard = mHistory.depth() + 1;
    while (mHistory.cursor() > cursor && guard-- > 0)
        if (!applyHistory(false))
            break;
    while (mHistory.cursor() < cursor && guard-- > 0)
        if (!applyHistory(true))
            break;
}

// --- For the pages --------------------------------------------------------------

void SLPhotoStudio::resetSetting(const std::string& key, const std::string& caption)
{
    LLControlVariable* controlp = gSavedSettings.getControl(key);
    if (!controlp)
        return;
    // A group, though it is one control: it names the step, and a reset straight after a drag of the same control
    // is a second thing done rather than the end of the drag.
    ScopedHistoryGroup group(mHistory, format("history_reset_setting", { { "[SETTING]", caption } }));
    controlp->resetToDefault(true);
}

void SLPhotoStudio::resetSettings(const std::set<std::string>& keys, const std::string& title)
{
    ScopedHistoryGroup group(mHistory, format("history_reset_section", { { "[SECTION]", title } }));
    for (const std::string& key : keys)
        if (LLControlVariable* controlp = gSavedSettings.getControl(key))
            controlp->resetToDefault(true);
}

void SLPhotoStudio::pickWhiteBalance()
{
    // Picking belongs to main's world view; the next click there supplies the scene coordinates.
    LLFloaterPopout::showWorldView();
    SLToolScenePicker* picker = SLToolScenePicker::getInstance();
    // Through find(), not `this`: the tool stays armed until something is clicked and the sample arrives a frame
    // after the click, so Photo Studio can be closed in between.
    picker->setPickCallback([](const LLColor3& sample)
    {
        if (SLPhotoStudio* self = SLPhotoStudio::find())
            self->onWhiteBalancePicked(sample);
    });
    LLToolMgr::getInstance()->setTransientTool(picker);
}

void SLPhotoStudio::onWhiteBalancePicked(const LLColor3& sample)
{
    // The ratios of three near-zero numbers are noise, and a sample in shadow is where a missed click lands.
    constexpr F32 MIN_LUMA = 1e-3f;
    const F32 luma = sample.mV[0] * 0.2126f + sample.mV[1] * 0.7152f + sample.mV[2] * 0.0722f;
    if (luma < MIN_LUMA)
    {
        LLNotificationsUtil::add("PhotoStudioWhiteBalanceTooDark");
        return;
    }
    const SLWhiteBalanceSolver::Result solved = SLWhiteBalanceSolver::solveForColor(sample);
    // Past this the sliders cannot express what was asked for: a coloured surface, not a neutral one.
    constexpr F32 MAX_RESIDUAL = 0.02f;
    if (solved.mResidual > MAX_RESIDUAL)
    {
        LLNotificationsUtil::add("PhotoStudioWhiteBalanceUnreachable");
        return;
    }
    ScopedHistoryGroup group(mHistory, string("history_white_balance"));
    gSavedSettings.setF32("RenderColorGradeWhiteBalanceCCT", solved.mCCTOffset);
    gSavedSettings.setF32("RenderColorGradeWhiteBalanceDuv", solved.mDuv);
}

// --- Day cycle ------------------------------------------------------------------
// Nothing here pauses a clock: the cycle position is computed from wall time every frame. Freezing samples the
// running cycle at one position and installs the result as a fixed local environment (as @setenv_daytime and the
// day cycle editor do).

std::shared_ptr<LLSettingsDay> SLPhotoStudio::getScrubbableDay() const
{
    static const LLEnvironment::EnvSelection_t sources[] = { LLEnvironment::ENV_LOCAL, LLEnvironment::ENV_PUSH,
                                                             LLEnvironment::ENV_PARCEL, LLEnvironment::ENV_REGION };
    for (LLEnvironment::EnvSelection_t env : sources)
        if (LLSettingsDay::ptr_t day = LLEnvironment::instance().getEnvironmentDay(env))
            return day;
    return {};
}

bool SLPhotoStudio::isSkyFrozen() const
{
    // A fixed personal sky. A personal day cycle also answers getEnvironmentFixedSky (its current sky), but it runs.
    LLEnvironment& env = LLEnvironment::instance();
    return !env.getEnvironmentDay(LLEnvironment::ENV_LOCAL) && (bool)env.getEnvironmentFixedSky(LLEnvironment::ENV_LOCAL);
}

bool SLPhotoStudio::holdsSky() const
{
    return mDayFreezeIsOurs && isSkyFrozen();
}

void SLPhotoStudio::releaseDayHold()
{
    mPreFreezeDay.reset();
    mPreFreezeSky.reset();
    mPreFreezeWater.reset();
    mDayFreezeIsOurs = false;
    mDayStateValid = false;
}

const SLPhotoStudio::DayCycleState& SLPhotoStudio::getDayCycleState()
{
    const U32 frame = LLFrameTimer::getFrameCount();
    if (mDayStateValid && mDayStateFrame == frame)
        return mDayState;
    mDayStateValid = true;
    mDayStateFrame = frame;

    mDayState.mCanChange = RlvActions::canChangeEnvironment();
    mDayState.mFrozen = isSkyFrozen();
    mDayState.mHasDay = (bool)getScrubbableDay();
    // While the sky runs, the position tracks the live one, so ticking Freeze holds the moment being looked at.
    if (!mDayState.mFrozen)
    {
        const F32 live = LLEnvironment::instance().getProgress();
        if (live >= 0.f)
            mDayState.mPosition = live;
        // A sky frozen by something else, then cleared by it, leaves no restore point of ours to keep.
        mDayFreezeIsOurs = false;
    }
    mDayState.mCloudsPaused = LLEnvironment::instance().isCloudScrollPaused(); // the World menu can pause them too
    if (mDayState.mCanChange && mDayState.mHasDay)
        refreshDayLandmarks(); // presets cost a search: only when the row is usable
    mDayState.mPresent = { { mDayLandmarks.has_sunrise, mDayLandmarks.has_noon, mDayLandmarks.has_sunset, mDayLandmarks.has_midnight } };
    return mDayState;
}

void SLPhotoStudio::applyDayPosition(F32 position)
{
    LLSettingsDay::ptr_t day = getScrubbableDay();
    if (!day)
        return;
    mDayState.mPosition = llclamp(position, 0.f, 1.f);
    // A day cycle carries up to four sky tracks and which one you see depends on height: sample the agent's.
    // Track 0 is water, sampled too: a frozen sky over a moving sea is not frozen.
    const S32 track = LLEnvironment::instance().calculateSkyTrackForAltitude(gAgent.getPositionAgent().mV[VZ]);
    LLSettingsSky::ptr_t sky = LLSettingsVOSky::buildDefaultSky();
    LLSettingsWater::ptr_t water = LLSettingsVOWater::buildDefaultWater();
    std::make_shared<LLTrackBlenderLoopingManual>(sky, day, track)->setPosition(mDayState.mPosition);
    std::make_shared<LLTrackBlenderLoopingManual>(water, day, (S32)LLSettingsDay::TRACK_WATER)->setPosition(mDayState.mPosition);
    LLEnvironment::instance().setEnvironment(LLEnvironment::ENV_LOCAL, sky, water);
    LLEnvironment::instance().setSelectedEnvironment(LLEnvironment::ENV_LOCAL, LLEnvironment::TRANSITION_INSTANT);
    LLEnvironment::instance().updateEnvironment(LLEnvironment::TRANSITION_INSTANT);
}

void SLPhotoStudio::freezeSkyAt(F32 position)
{
    if (!mDayFreezeIsOurs)
    {
        // Whatever is here now is about to be covered up, and unticking Freeze has to give it back.
        LLEnvironment& env = LLEnvironment::instance();
        mPreFreezeDay = env.getEnvironmentDay(LLEnvironment::ENV_LOCAL);
        if (mPreFreezeDay)
        {
            mPreFreezeDayLength = env.getEnvironmentDayLength(LLEnvironment::ENV_LOCAL).value();
            mPreFreezeDayOffset = env.getEnvironmentDayOffset(LLEnvironment::ENV_LOCAL).value();
        }
        const LLEnvironment::fixedEnvironment_t fixed = env.getEnvironmentFixed(LLEnvironment::ENV_LOCAL);
        mPreFreezeSky = fixed.first;
        mPreFreezeWater = fixed.second;
        mDayFreezeIsOurs = true;
    }
    applyDayPosition(position);
    mDayStateValid = false;
}

void SLPhotoStudio::thawSky()
{
    LLEnvironment& env = LLEnvironment::instance();
    if (mDayFreezeIsOurs && mPreFreezeDay)
        env.setEnvironment(LLEnvironment::ENV_LOCAL, mPreFreezeDay, LLSettingsDay::Seconds(mPreFreezeDayLength),
                           LLSettingsDay::Seconds(mPreFreezeDayOffset));
    else if (mDayFreezeIsOurs && (mPreFreezeSky || mPreFreezeWater))
        env.setEnvironment(LLEnvironment::ENV_LOCAL, mPreFreezeSky, mPreFreezeWater);
    else
        env.clearEnvironment(LLEnvironment::ENV_LOCAL); // nothing to give back: the parcel or region
    env.setSelectedEnvironment(LLEnvironment::ENV_LOCAL, LLEnvironment::TRANSITION_INSTANT);
    env.updateEnvironment(LLEnvironment::TRANSITION_INSTANT);
    mPreFreezeDay.reset();
    mPreFreezeSky.reset();
    mPreFreezeWater.reset();
    mDayFreezeIsOurs = false;
    mDayStateValid = false;
}

void SLPhotoStudio::refreshDayLandmarks()
{
    LLSettingsDay::ptr_t day = getScrubbableDay();
    if (day == mLandmarkDay)
        return;
    mLandmarkDay = day;
    mDayLandmarks = SLDayCycleLandmarks::Landmarks();
    if (!day)
        return;
    // One scratch sky, re-blended at each sample. The sun direction's Z is its height above the horizon.
    const S32 track = LLEnvironment::instance().calculateSkyTrackForAltitude(gAgent.getPositionAgent().mV[VZ]);
    LLSettingsSky::ptr_t scratch = LLSettingsVOSky::buildDefaultSky();
    auto blender = std::make_shared<LLTrackBlenderLoopingManual>(scratch, day, track);
    mDayLandmarks = SLDayCycleLandmarks::find([&blender, &scratch](F32 position)
    {
        blender->setPosition(position);
        return scratch->getSunDirection().mV[VZ];
    });
}

void SLPhotoStudio::setDayFrozen(bool frozen)
{
    if (frozen)
        freezeSkyAt(getDayCycleState().mPosition);
    else
        thawSky();
}

void SLPhotoStudio::scrubDay(F32 position)
{
    // Through freezeSkyAt: "frozen" can mean a fixed sky somebody else installed, which the first scrub covers up.
    freezeSkyAt(position);
}

void SLPhotoStudio::goToDayPreset(const std::string& which)
{
    refreshDayLandmarks();
    const SLDayCycleLandmarks::Landmarks& marks = mDayLandmarks;
    F32 position = 0.f;
    if (which == "sunrise" && marks.has_sunrise)
        position = marks.sunrise;
    else if (which == "noon" && marks.has_noon)
        position = marks.noon;
    else if (which == "sunset" && marks.has_sunset)
        position = marks.sunset;
    else if (which == "midnight" && marks.has_midnight)
        position = marks.midnight;
    else
        return;
    // A preset moves the slider and freezes there; the region's own idea of noon is what you get.
    freezeSkyAt(position);
}

void SLPhotoStudio::restoreEnvironment()
{
    // Unconditional, unlike unticking Freeze: the way back to the parcel or region whatever we hold.
    mDayFreezeIsOurs = false;
    mPreFreezeDay.reset();
    mPreFreezeSky.reset();
    mPreFreezeWater.reset();
    thawSky();
}

// --- For the Effects page -----------------------------------------------------

// static
std::string SLPhotoStudio::fxUniformKey(const std::string& effect_path, const std::string& uniform)
{
    return FX_UNIFORM_PREFIX + effect_path + "|" + uniform; // '|' cannot be in an FX identifier
}

// static
std::string SLPhotoStudio::fxTechniqueKey(const std::string& technique)
{
    return FX_TECHNIQUE_PREFIX + technique;
}

void SLPhotoStudio::recordEffectChange(const std::string& key, const std::string& caption, const LLSD& before, const LLSD& after)
{
    if (mApplyingHistory)
        return;
    mFxCaptions[key] = caption;
    mHistory.record(key, before, after, (F32)LLTimer::getElapsedSeconds().value());
}

void SLPhotoStudio::beginHistoryGroup(const std::string& label)
{
    mHistory.beginGroup(label);
}

void SLPhotoStudio::endHistoryGroup()
{
    mHistory.endGroup();
}

bool SLPhotoStudio::applyEffectChange(const std::string& key, const LLSD& value)
{
    if (startsWith(key, FX_UNIFORM_PREFIX))
    {
        const std::string rest = key.substr(FX_UNIFORM_PREFIX.size());
        const size_t bar = rest.rfind('|');
        if (bar != std::string::npos)
            SLFxStack::instance().setUniform(rest.substr(0, bar), rest.substr(bar + 1), value);
        return true;
    }
    if (startsWith(key, FX_TECHNIQUE_PREFIX))
    {
        SLFxStack::instance().setTechniqueEnabled(key.substr(FX_TECHNIQUE_PREFIX.size()), value.asBoolean());
        return true;
    }
    return false;
}

std::string SLPhotoStudio::captionFor(const std::string& key)
{
    if (startsWith(key, "fx:"))
    {
        const auto found = mFxCaptions.find(key);
        return found != mFxCaptions.end() ? found->second : key.substr(FX_UNIFORM_PREFIX.size());
    }
    const slpscat::Setting* setting = catalogSetting(key);
    return setting ? std::string(setting->caption) : key;
}

std::string SLPhotoStudio::sectionTitleFor(const std::string& key)
{
    if (startsWith(key, "fx:"))
        return string("effects_section");
    const slpscat::Setting* setting = catalogSetting(key);
    return (setting && setting->section >= 0 && setting->section < slpscat::kSectionCount)
               ? std::string(slpscat::kSections[setting->section].title) : std::string();
}

// --- Find ---------------------------------------------------------------------------

SLPhotoStudio::FindTarget SLPhotoStudio::runFind(const std::string& raw_text)
{
    FindTarget target;
    std::string text = raw_text;
    LLStringUtil::trim(text);
    LLStringUtil::toLower(text);
    if (text.empty())
    {
        mFindStatus.clear();
        mLastFindText.clear();
        return target;
    }
    // Sections as well as settings: "bloom" should reach the Bloom section though none of its rows says bloom. A
    // section the renderer's mode hides is nowhere to go, and neither is anything in it.
    struct Match
    {
        S32 mScore;
        S32 mSection;
        std::string mKey;
        std::string mLabel;
    };
    std::vector<Match> matches;
    for (S32 i = 0; i < slpscat::kSectionCount; ++i)
    {
        const slpscat::Section& section = slpscat::kSections[i];
        if (!shownForRenderer(section.name))
            continue;
        std::string title = section.title;
        LLStringUtil::toLower(title);
        const S32 score = matchScore(title, text);
        if (score >= 0)
            matches.push_back({ score, i, std::string(), section.title });
    }
    for (const slpscat::Setting& setting : slpscat::kSettings)
    {
        if (setting.section < 0 || setting.section >= slpscat::kSectionCount ||
            !shownForRenderer(slpscat::kSections[setting.section].name))
            continue;
        std::string caption = setting.caption;
        LLStringUtil::toLower(caption);
        const S32 score = matchScore(caption, text);
        if (score >= 0)
            matches.push_back({ score, setting.section, setting.key,
                                std::string(setting.caption) + " (" + slpscat::kSections[setting.section].title + ")" });
    }
    std::stable_sort(matches.begin(), matches.end(), [](const Match& a, const Match& b) { return a.mScore < b.mScore; });
    if (matches.empty())
    {
        mFindStatus = format("find_none", { { "[TEXT]", raw_text } });
        mLastFindText.clear();
        return target;
    }
    // Enter again on the same text is the next match.
    if (text == mLastFindText)
        mLastFindIndex = (mLastFindIndex + 1) % matches.size();
    else
    {
        mLastFindText = text;
        mLastFindIndex = 0;
    }
    const Match& match = matches[mLastFindIndex];
    const slpscat::Section& section = slpscat::kSections[match.mSection];
    mFindStatus = format("find_result", { { "[INDEX]", llformat("%d", (S32)mLastFindIndex + 1) },
                                          { "[COUNT]", llformat("%d", (S32)matches.size()) },
                                          { "[WHAT]", match.mLabel } });

    // The panel Find works in: the one last used, else the first shown in the main window, else the first.
    S32 slot_index = (mLastFocusedSlot >= 0 && mLastFocusedSlot < mLayout) ? mLastFocusedSlot : -1;
    for (S32 i = 0; slot_index < 0 && i < mLayout; ++i)
        if (!mSlotPoppedOut[i])
            slot_index = i;
    if (slot_index < 0)
        slot_index = 0;

    // The panel keeps its section when that already shows the target; else the finest section that does, else
    // the whole page.
    const SectionDef* current = findSection(mSlotSections[slot_index]);
    const SectionDef* def = nullptr;
    if (current && current->shows(section.page, section.name))
        def = current;
    else
    {
        for (const SectionDef& candidate : sections())
            if (!candidate.isWholePage() && candidate.shows(section.page, section.name))
            {
                def = &candidate;
                break;
            }
        if (!def)
            def = pageSection(section.page);
    }
    if (!def)
        return target;
    if (def->mId != mSlotSections[slot_index])
        setSlotSection(slot_index, def->mId);
    target.found = true;
    target.slot = slot_index;
    target.section = section.name;
    target.key = match.mKey;
    return target;
}

// --- Looks ------------------------------------------------------------------------

void SLPhotoStudio::refreshLookNames()
{
    LLPresetsManager::preset_name_list_t names;
    LLPresetsManager::getInstance()->loadPresetNamesFromDir(PRESETS_LOOKS, names, DEFAULT_HIDE);
    mLookNames.assign(names.begin(), names.end());
}

SLPhotoStudio::LooksBar SLPhotoStudio::looksBar() const
{
    LooksBar bar;
    bar.names = mLookNames;
    static LLCachedControl<std::string> s_active(gSavedSettings, "PresetLooksActive", "");
    static LLCachedControl<std::string> s_last(gSavedSettings, "PresetLooksLastApplied", "");
    const std::string active = s_active;
    const std::string last = s_last;
    const bool modified = active.empty() && !last.empty();
    if (!active.empty())
    {
        const auto found = std::find(bar.names.begin(), bar.names.end(), active);
        bar.chosen = found != bar.names.end() ? int(found - bar.names.begin()) : -1;
        bar.label = active;
    }
    else if (!last.empty())
        // The modified marker rides the name, so it says which Look has been changed. Display only.
        bar.label = format("look_name_modified", { { "[NAME]", last } });
    if (bar.names.empty() && bar.label.empty())
        bar.label = LLTrans::getString("preset_combo_label");
    bar.canSave = !active.empty() || !last.empty();
    bar.canDelete = !bar.names.empty();
    bar.canRevert = modified;
    return bar;
}

void SLPhotoStudio::lookSelected(const std::string& name)
{
    if (name.empty())
        return;
    // Applying a Look writes every whitelisted key it carries: one choice, one undo step.
    ScopedHistoryGroup group(mHistory, format("history_look", { { "[NAME]", name } }));
    LLPresetsManager::getInstance()->loadLooksPreset(name);
}

void SLPhotoStudio::lookSave()
{
    std::string name = gSavedSettings.getString("PresetLooksActive");
    if (name.empty())
        name = gSavedSettings.getString("PresetLooksLastApplied");
    if (name.empty())
    {
        lookSaveAs(); // nothing to overwrite yet: the name dialog
        return;
    }
    LLPresetsManager::getInstance()->savePreset(PRESETS_LOOKS, name);
}

void SLPhotoStudio::lookSaveAs()
{
    LLFloaterReg::showInstance("save_pref_preset", LLSD(PRESETS_LOOKS));
}

void SLPhotoStudio::lookDelete()
{
    LLFloaterReg::showInstance("delete_pref_preset", LLSD(PRESETS_LOOKS));
}

void SLPhotoStudio::lookRevert()
{
    const std::string last = gSavedSettings.getString("PresetLooksLastApplied");
    if (!last.empty())
    {
        // A revert throws away every edit since the Look was applied: that had better be one Ctrl+Z.
        ScopedHistoryGroup group(mHistory, format("history_revert", { { "[NAME]", last } }));
        LLPresetsManager::getInstance()->loadLooksPreset(last);
    }
}
