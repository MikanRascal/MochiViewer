/**
 * @file slphotostudioeffectspage.cpp
 * @brief Photo Studio's Effects page on the native window (#1669): the FX stack's techniques, the selected
 *        effect's controls (made from its annotations) and ReShade presets, as rows of widgets.
 *        The logic is the classic SLPanelPhotoStudioEffects (slpanelphotostudioeffects.cpp), ported off
 *        LLView; its text is the classic panel_photo_studio_effects.xml's.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"
#include "slphotostudioeffectspage.h"

#include "lldir.h"
#include "llfile.h"
#include "llnotificationsutil.h"
#include "llviewercontrol.h"
#include "llviewermenufile.h" // LLFilePickerReplyThread
#include "slfxpresets.h"
#include "slfxstack.h"
#include "slphotostudio.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>

namespace
{
// ---- the classic page's strings (panel_photo_studio_effects.xml) ----
const char* const STR_NO_EFFECTS =
    "No effects found. Put ReShade .fx files (and their .fxh includes) in the effects folder, then press Reload.";
const char* const STR_EFFECTS_OFF = "Effects are off. Tick Effects to load them.";
const char* const STR_SELECT_EFFECT = "Select a technique to see its effect's settings.";
const char* const STR_NO_SETTINGS = "This effect has no settings.";
const char* const STR_FAILED_SUFFIX = "(failed)";
const char* const STR_FAILED_TITLE = "[FILE] failed to compile";
const char* const STR_MS_ERROR = "error";
const char* const STR_RESET_TOOLTIP = "Reset to default";
const char* const STR_RESET_EFFECT_STEP = "Reset [EFFECT]";
const char* const STR_STATUS_DIRTY = "Unsaved changes";
const char* const STR_STATUS_AUTOSAVE = "Changes are saved to this preset automatically";
const char* const STR_STATUS_BAD_NAME = "Type a preset name (no / \\ : * ? \" < > |)";
const char* const STR_CONFIRM_OVERWRITE = "Replace the preset \"[NAME]\" with the current effect settings?";

const char* const LBL_EFFECTS = "Effects";
const char* const TIP_EFFECTS =
    "Run the effects stack. Effects apply to the world only: never to name tags, HUDs or the UI. Also in "
    "Preferences > Graphics, and on a key you can set in Preferences > Controls (Toggle Effects).";
const char* const LBL_RELOAD = "Reload";
const char* const TIP_RELOAD = "Look for new or changed effect files and compile them again";
const char* const LBL_FOLDER = "Folder";
const char* const TIP_FOLDER = "Open the effects folder: .fx files go in it (subfolders are fine), with any textures they use";
const char* const LBL_PRESET = "Preset";
const char* const TIP_PRESET =
    "ReShade presets (.ini). Pick one to load it; type a new name and press Save to save the current settings under it.";
const char* const LBL_SAVE = "Save";
const char* const TIP_SAVE = "Save the current effects to the preset named in the box (a new name makes a new preset)";
const char* const LBL_DELETE = "Delete";
const char* const TIP_DELETE = "Delete the preset named in the box";
const char* const LBL_IMPORT = "Import...";
const char* const TIP_IMPORT =
    "Copy a ReShade preset (.ini) from anywhere -- a ReShade install, a download -- into your presets, and load it";
const char* const LBL_EXPORT = "Export...";
const char* const TIP_EXPORT = "Save the current effects as a ReShade preset (.ini) somewhere else";
const char* const TIP_PRESET_FOLDER = "Open the presets folder";
const char* const LBL_AUTOSAVE = "Auto-save";
const char* const TIP_AUTOSAVE =
    "Write changes to the current preset as you make them, the way ReShade does. Off: changes last until you load "
    "another preset or quit, unless you press Save.";
const char* const LBL_SEARCH = "Search techniques";
const char* const TIP_MOVE_UP = "Run the selected technique earlier";
const char* const TIP_MOVE_DOWN = "Run the selected technique later";
const char* const TIP_LIST =
    "Effects run top to bottom. Tick a technique to run it; select one to edit its effect below.";
const char* const LBL_COL_TECHNIQUE = "Technique";
const char* const LBL_COL_MS = "GPU ms";
const char* const LBL_RESET_EFFECT = "Reset effect";
const char* const TIP_RESET_EFFECT = "Put every setting of this effect back to its default";

// ---- kit icons ----
const char* const ICON_RESET = "reset";
const char* const ICON_FOLDER = "folder";
const char* const ICON_UP = "arrow_up";
const char* const ICON_DOWN = "arrow_down";

// ---- layout, dp ----
constexpr float CAPTION_W = 140.f;
constexpr float RESET_W = 18.f;
constexpr float COLOR_ROW_H = 26.f;
constexpr float CHECK_COL_W = 22.f;
constexpr float MS_COL_W = 56.f;
constexpr float SPIN_W = 100.f;     // a spinner's box beside its caption
constexpr float SWATCH_W = 50.f;
constexpr float ALPHA_W = 80.f;

/// How often GPU times and values are read back when nothing said they changed.
constexpr F32 POLL_SECONDS = 0.5f;
/// How often the presets folders are listed again (the classic combo re-read them when its list opened).
constexpr F32 PRESET_LIST_SECONDS = 2.f;

const char* const ROW_TECHNIQUE = "t:";
const char* const ROW_FAILED = "e:";

// The classic page's ERROR_COLOR (1, 0.45, 0.4) and WARNING_COLOR (1, 0.8, 0.35).
const char* const ERROR_COLOUR = "#ff7366";
const char* const WARNING_COLOUR = "#ffcc59";

// ---- the fixed rows' widget indices ----
enum : int
{
    TOP_ENABLED = 0, TOP_SPACER = 1, TOP_RELOAD = 2, TOP_FOLDER = 3,
    PRESET_LABEL = 0, PRESET_COMBO = 1, PRESET_SAVE = 2, PRESET_REMOVE = 3,
    TOOLS_IMPORT = 0, TOOLS_EXPORT = 1, TOOLS_FOLDER = 2, TOOLS_AUTOSAVE = 3,
    SEARCH_FIELD = 0, SEARCH_UP = 1, SEARCH_DOWN = 2,
    TECH_CHECK = 0, TECH_NAME = 1, TECH_MS = 2,
    TITLE_TEXT = 0, TITLE_RESET = 1,
};

/// Holds a flag true for a scope.
struct ScopedTrue
{
    explicit ScopedTrue(bool& flag) : mFlag(flag) { mFlag = true; }
    ~ScopedTrue() { mFlag = false; }
    ScopedTrue(const ScopedTrue&) = delete;
    ScopedTrue& operator=(const ScopedTrue&) = delete;
    bool& mFlag;
};

/// Folded categories, as "<effect path>|<category>"; for the session.
std::set<std::string>& collapsedCategories()
{
    static std::set<std::string> collapsed;
    return collapsed;
}

bool startsWith(const std::string& s, const char* prefix)
{
    return s.compare(0, strlen(prefix), prefix) == 0;
}

std::string lowered(std::string s)
{
    LLStringUtil::toLower(s);
    return s;
}

std::string substituted(const char* text, const char* tag, const std::string& value)
{
    std::string out(text);
    LLStringUtil::format_map_t args;
    args[tag] = value;
    LLStringUtil::format(out, args);
    return out;
}

LLSD component(const LLSD& value, S32 i)
{
    if (value.isArray())
    {
        return i < (S32)value.size() ? value[i] : LLSD();
    }
    return i == 0 ? value : LLSD();
}

/// A range annotation's first component (ReShade allows a scalar or a vector).
F32 rangeValue(const LLSD& value, F32 fallback)
{
    const LLSD v = component(value, 0);
    return v.isDefined() ? (F32)v.asReal() : fallback;
}

/// Digits enough to show one step.
S32 digitsFor(F32 step, bool is_float)
{
    if (!is_float)
    {
        return 0;
    }
    if (step <= 0.f)
    {
        return 3;
    }
    const S32 digits = (S32)std::ceil(-std::log10(step) - 1e-4f);
    return llclamp(digits, 1, 6);
}

std::string formatNumber(double v, int digits)
{
    return llformat("%.*f", digits, v);
}

/// A typed number; false when the text is not one.
bool parseNumber(const std::string& text, double& out)
{
    std::string s = text;
    LLStringUtil::trim(s);
    if (s.empty())
    {
        return false;
    }
    char* end = nullptr;
    const double v = std::strtod(s.c_str(), &end);
    if (!end || end == s.c_str() || *end != '\0' || !std::isfinite(v))
    {
        return false;
    }
    out = v;
    return true;
}

std::string hexColour(double r, double g, double b)
{
    auto channel = [](double v) { return (int)std::lround(llclamp(v, 0.0, 1.0) * 255.0); };
    return llformat("#%02x%02x%02x", channel(r), channel(g), channel(b));
}

/// The master switch, read without a warning if the runtime's setting is missing.
bool fxEnabled()
{
    const LLControlVariable* controlp = gSavedSettings.getControl("SLFxEnabled");
    return controlp && controlp->getValue().asBoolean();
}

bool autoSaveOn()
{
    const LLControlVariable* controlp = gSavedSettings.getControl("SLFxAutoSavePreset");
    return controlp && controlp->getValue().asBoolean();
}

bool isColor(const SLFxUniformInfo& uniform)
{
    return uniform.mType == "color3" || uniform.mType == "color4" ||
           (uniform.mUIType == "color" && SLFxPresets::componentKind(uniform) == SLFxPresets::COMP_FLOAT &&
            SLFxPresets::componentCount(uniform) >= 3);
}

std::string msText(const SLFxTechniqueInfo& tech)
{
    return (tech.mEnabled && tech.mGpuMs > 0.f) ? llformat("%.2f", tech.mGpuMs) : std::string();
}

// ---- widget makers ----
slps::Widget textW(const std::string& label, float width, bool fill = false, const std::string& tip = std::string())
{
    slps::Widget w;
    w.kind = slps::W_TEXT;
    w.label = label;
    w.width = width;
    w.fill = fill;
    w.tip = tip;
    return w;
}

slps::Widget buttonW(const std::string& label, float width, const std::string& tip, const char* icon = nullptr)
{
    slps::Widget w;
    w.kind = slps::W_BUTTON;
    w.label = label;
    w.width = width;
    w.tip = tip;
    if (icon)
    {
        w.icon = icon;
    }
    return w;
}

slps::Widget checkW(const std::string& label, bool on, float width, bool fill, const std::string& tip)
{
    slps::Widget w;
    w.kind = slps::W_CHECK;
    w.label = label;
    w.on = on;
    w.width = width;
    w.fill = fill;
    w.tip = tip;
    return w;
}

slps::Widget spacerW()
{
    return textW(std::string(), 0.f, true);
}

slps::Widget resetW()
{
    return buttonW(std::string(), RESET_W, STR_RESET_TOOLTIP, ICON_RESET);
}
} // namespace

SLPhotoStudioEffectsPage::SLPhotoStudioEffectsPage()
{
    // Change notices only raise flags: the work is done in rows(), never inside the runtime's callback,
    // which may be inside one of our writes.
    mRuntimeConnection = SLFxStack::instance().setChangedCallback([this]() { mRuntimeChanged = true; });
    SLFxPresets::instance().init();
    mPresetsConnection = SLFxPresets::instance().setChangedCallback([this]() { mPresetsChanged = true; });
    if (LLControlVariable* controlp = gSavedSettings.getControl("SLFxEnabled"))
    {
        mEnabledConnection = controlp->getSignal()->connect(
            [this](LLControlVariable*, const LLSD&, const LLSD&) { mRuntimeChanged = true; });
    }

    refreshPresets();
    refreshList(true);
    showEffect(std::string(), true);
}

SLPhotoStudioEffectsPage::~SLPhotoStudioEffectsPage()
{
}

// ============================================================================
// The page
// ============================================================================

void SLPhotoStudioEffectsPage::rows(std::vector<slps::Row>& out)
{
    if (mPresetsChanged)
    {
        mPresetsChanged = false;
        refreshPresets();
    }
    else if (mPresetListTimer.getElapsedTimeF32() > PRESET_LIST_SECONDS)
    {
        // A preset dropped into the folder shows up without reopening the page.
        mPresetListTimer.reset();
        const std::vector<std::string> names = SLFxPresets::instance().listPresets();
        if (names != mPresetNames)
        {
            mPresetNames = names;
            mRowsDirty = true;
        }
    }
    if (mRuntimeChanged || mPollTimer.getElapsedTimeF32() > POLL_SECONDS)
    {
        mRuntimeChanged = false;
        mPollTimer.reset();
        refreshList(false);
        refreshControlValues();
    }
    if (fxEnabled() != mShownEnabled || autoSaveOn() != mShownAutoSave)
    {
        mRowsDirty = true;
    }
    if (mRowsDirty)
    {
        buildRows();
    }
    out = mRows;
}

void SLPhotoStudioEffectsPage::buildRows()
{
    mRowsDirty = false;
    mRows.clear();
    mRefs.clear();
    mShownEnabled = fxEnabled();
    mShownAutoSave = autoSaveOn();

    auto push = [this](slps::Row& row, RowRef ref)
    {
        ref.widgets = (int)row.w.size();
        mRows.push_back(std::move(row));
        mRefs.push_back(std::move(ref));
    };
    auto ref = [](int role, const std::string& key = std::string(), int index = -1)
    {
        RowRef r;
        r.role = role;
        r.key = key;
        r.index = index;
        return r;
    };

    // ---- the master switch ----
    {
        slps::Row row;
        row.w.push_back(checkW(LBL_EFFECTS, mShownEnabled, 90.f, false, TIP_EFFECTS));
        row.w.push_back(spacerW());
        row.w.push_back(buttonW(LBL_RELOAD, 60.f, TIP_RELOAD));
        row.w.push_back(buttonW(LBL_FOLDER, 60.f, TIP_FOLDER));
        push(row, ref(RR_TOP));
    }

    // ---- the preset bar ----
    {
        slps::Row row;
        row.w.push_back(textW(LBL_PRESET, 44.f));
        slps::Widget combo;
        combo.kind = slps::W_COMBO;
        combo.value = mPresetText;
        combo.items = mPresetNames;
        const auto found = std::find(mPresetNames.begin(), mPresetNames.end(), mPresetText);
        combo.chosen = found != mPresetNames.end() ? (int)(found - mPresetNames.begin()) : -1;
        combo.fill = true;
        combo.editable = true; // a new name can be typed
        combo.tip = TIP_PRESET;
        row.w.push_back(combo);
        row.w.push_back(buttonW(LBL_SAVE, 50.f, TIP_SAVE));
        row.w.push_back(buttonW(LBL_DELETE, 50.f, TIP_DELETE));
        push(row, ref(RR_PRESET));
    }
    {
        slps::Row row;
        row.w.push_back(buttonW(LBL_IMPORT, 68.f, TIP_IMPORT));
        row.w.push_back(buttonW(LBL_EXPORT, 68.f, TIP_EXPORT));
        row.w.push_back(buttonW(std::string(), 24.f, TIP_PRESET_FOLDER, ICON_FOLDER));
        row.w.push_back(checkW(LBL_AUTOSAVE, mShownAutoSave, 90.f, false, TIP_AUTOSAVE));
        push(row, ref(RR_PRESET_TOOLS));
    }
    {
        slps::Row row;
        slps::Widget status = textW(mStatusText, 0.f, true, mStatusTip);
        status.colour = mStatusColour;
        row.w.push_back(status);
        push(row, ref(RR_STATUS));
    }

    // ---- the technique list ----
    {
        slps::Row row;
        slps::Widget search;
        search.kind = slps::W_FIELD;
        search.value = mSearchText;
        search.label = LBL_SEARCH;
        search.fill = true;
        row.w.push_back(search);
        row.w.push_back(buttonW(std::string(), 24.f, TIP_MOVE_UP, ICON_UP));
        row.w.push_back(buttonW(std::string(), 24.f, TIP_MOVE_DOWN, ICON_DOWN));
        push(row, ref(RR_SEARCH));
    }
    {
        slps::Row row;
        row.w.push_back(textW(std::string(), CHECK_COL_W, false, TIP_LIST));
        slps::Widget name = textW(LBL_COL_TECHNIQUE, 0.f, true, TIP_LIST);
        name.strong = true;
        row.w.push_back(name);
        slps::Widget ms = textW(LBL_COL_MS, MS_COL_W, false, TIP_LIST);
        ms.strong = true;
        row.w.push_back(ms);
        push(row, ref(RR_LIST_HEAD));
    }
    for (const ListEntry& entry : mList)
    {
        slps::Row row;
        row.kind = slps::R_ITEM;
        row.selected = !mSelected.empty() && entry.value == mSelected;
        if (entry.failed)
        {
            row.w.push_back(textW(std::string(), CHECK_COL_W));
            slps::Widget name = textW(entry.label, 0.f, true, entry.tooltip);
            name.colour = ERROR_COLOUR;
            row.w.push_back(name);
            slps::Widget ms = textW(entry.ms, MS_COL_W);
            ms.colour = ERROR_COLOUR;
            row.w.push_back(ms);
            push(row, ref(RR_FAILED, entry.value));
        }
        else
        {
            row.w.push_back(checkW(std::string(), entry.tech.mEnabled, CHECK_COL_W, false, std::string()));
            row.w.push_back(textW(entry.label, 0.f, true, entry.tooltip));
            row.w.push_back(textW(entry.ms, MS_COL_W));
            push(row, ref(RR_TECH, entry.value));
        }
    }

    // ---- the selected effect ----
    {
        slps::Row row;
        slps::Widget title = textW(mEffectTitle, 0.f, true, mEffectPath);
        title.strong = true;
        row.w.push_back(title);
        slps::Widget reset = buttonW(LBL_RESET_EFFECT, 84.f, TIP_RESET_EFFECT);
        reset.enabled = mResetEnabled;
        row.w.push_back(reset);
        push(row, ref(RR_TITLE));
    }
    for (size_t i = 0; i < mCtrlRows.size(); ++i)
    {
        const CtrlRow& c = mCtrlRows[i];
        if (c.kind == CK_MESSAGE)
        {
            slps::Row row;
            slps::Widget text = textW(c.text, 0.f, true);
            text.wrap = true;
            if (c.error)
            {
                text.colour = ERROR_COLOUR;
            }
            row.w.push_back(text);
            push(row, ref(RR_MESSAGE));
            continue;
        }
        if (c.kind == CK_HEADER)
        {
            slps::Row row;
            row.kind = slps::R_HEAD;
            row.title = c.text;
            row.open = !isCollapsed(c.category);
            push(row, ref(RR_CATEGORY, c.category));
            continue;
        }
        if (!c.category.empty() && isCollapsed(c.category))
        {
            continue;
        }
        if (c.uniform < 0 || c.uniform >= (int)mUniforms.size())
        {
            continue;
        }
        const SLFxUniformInfo& info = mUniforms[c.uniform];
        const LLSD& value = info.mValue;

        slps::Row row;
        switch (c.kind)
        {
            case CK_CHECK:
                row.w.push_back(checkW(c.label, component(value, 0).asBoolean(), 0.f, true, c.tooltip));
                break;
            case CK_SLIDER:
            {
                const double v = component(value, 0).asReal();
                slps::Widget slider;
                slider.kind = slps::W_SLIDER;
                slider.label = c.label;
                slider.labelW = CAPTION_W;
                slider.value = formatNumber(v, c.digits);
                const float span = c.maxValue - c.minValue;
                slider.fraction = span > 0.f ? llclamp((float)((v - c.minValue) / span), 0.f, 1.f) : 0.f;
                slider.fill = true;
                slider.editable = true; // the number can be typed
                slider.tip = c.tooltip;
                row.w.push_back(slider);
                break;
            }
            case CK_SPIN:
            {
                slps::Widget spin;
                spin.kind = slps::W_SPINNER;
                spin.label = c.label;
                spin.labelW = CAPTION_W;
                spin.value = formatNumber(component(value, 0).asReal(), c.digits);
                spin.width = CAPTION_W + SPIN_W;
                spin.tip = c.tooltip;
                row.w.push_back(spin);
                row.w.push_back(spacerW());
                break;
            }
            case CK_COMBO:
            {
                row.w.push_back(textW(c.label, CAPTION_W, false, c.tooltip));
                slps::Widget combo;
                combo.kind = slps::W_COMBO;
                combo.items = info.mItems;
                const int chosen = component(value, 0).asInteger();
                if (chosen >= 0 && chosen < (int)info.mItems.size())
                {
                    combo.chosen = chosen;
                    combo.value = info.mItems[chosen];
                }
                combo.fill = true;
                combo.tip = c.tooltip;
                row.w.push_back(combo);
                break;
            }
            case CK_VECTOR:
            {
                row.w.push_back(textW(c.label, CAPTION_W, false, c.tooltip));
                for (int k = 0; k < c.count; ++k)
                {
                    slps::Widget spin;
                    spin.kind = slps::W_SPINNER;
                    spin.value = formatNumber(component(value, k).asReal(), c.digits);
                    spin.fill = true;
                    spin.tip = c.tooltip;
                    row.w.push_back(spin);
                }
                break;
            }
            case CK_COLOR:
            {
                row.height = COLOR_ROW_H;
                row.w.push_back(textW(c.label, CAPTION_W, false, c.tooltip));
                slps::Widget swatch;
                swatch.kind = slps::W_SWATCH;
                swatch.colour = hexColour(component(value, 0).asReal(), component(value, 1).asReal(),
                                          component(value, 2).asReal());
                swatch.width = SWATCH_W;
                swatch.tip = c.tooltip;
                row.w.push_back(swatch);
                if (c.count >= 4)
                {
                    slps::Widget alpha;
                    alpha.kind = slps::W_SPINNER;
                    alpha.label = "A";
                    alpha.labelW = 12.f;
                    alpha.value = formatNumber(component(value, 3).asReal(), 2);
                    alpha.width = ALPHA_W;
                    alpha.tip = c.tooltip;
                    row.w.push_back(alpha);
                }
                row.w.push_back(spacerW());
                break;
            }
            default:
                continue;
        }
        row.w.push_back(resetW());
        push(row, ref(RR_UNIFORM, info.mName, (int)i));
    }
}

void SLPhotoStudioEffectsPage::act(const slps::Action& a)
{
    if (mWriting || a.row < 0 || a.row >= (int)mRefs.size())
    {
        return;
    }
    const RowRef ref = mRefs[a.row];
    if (a.widget >= ref.widgets)
    {
        return;
    }
    mRowsDirty = true;
    if (ref.role != RR_PRESET && mPresetTyping)
    {
        // The box lost the keyboard (the classic combo's focus): it follows the active preset again.
        mPresetTyping = false;
        mPresetsChanged = true;
    }

    switch (ref.role)
    {
        case RR_TOP:
            if (a.act != slps::A_PRESS)
            {
                break;
            }
            if (a.widget == TOP_ENABLED)
            {
                if (LLControlVariable* controlp = gSavedSettings.getControl("SLFxEnabled"))
                {
                    controlp->setValue(LLSD(!controlp->getValue().asBoolean()));
                }
            }
            else if (a.widget == TOP_RELOAD)
            {
                SLFxStack::instance().reloadAll();
                mRuntimeChanged = true;
            }
            else if (a.widget == TOP_FOLDER)
            {
                const std::string dir = SLFxStack::instance().getEffectsDir();
                if (!dir.empty())
                {
                    LLFile::mkdir(dir);
                    gDirUtilp->openDir(dir);
                }
            }
            break;

        case RR_PRESET:
            if (a.widget == PRESET_COMBO)
            {
                if (a.act == slps::A_CHOOSE)
                {
                    if (a.index >= 0 && a.index < (int)mPresetNames.size())
                    {
                        mPresetText = mPresetNames[a.index];
                        mPresetTyping = false;
                        onPresetPicked(mPresetText);
                    }
                }
                else if (a.act == slps::A_TEXT)
                {
                    mPresetText = a.text;
                    mPresetTyping = true;
                    if (a.submit)
                    {
                        onPresetPicked(mPresetText);
                    }
                }
                else if (a.act == slps::A_PRESS)
                {
                    // The list is read when it opens, so a preset dropped into the folder shows up.
                    mPresetNames = SLFxPresets::instance().listPresets();
                    mPresetListTimer.reset();
                }
            }
            else if (a.act == slps::A_PRESS && a.widget == PRESET_SAVE)
            {
                onPresetSave();
            }
            else if (a.act == slps::A_PRESS && a.widget == PRESET_REMOVE)
            {
                onPresetDelete();
            }
            break;

        case RR_PRESET_TOOLS:
            if (a.act != slps::A_PRESS)
            {
                break;
            }
            if (a.widget == TOOLS_IMPORT)
            {
                onPresetImport();
            }
            else if (a.widget == TOOLS_EXPORT)
            {
                onPresetExport();
            }
            else if (a.widget == TOOLS_FOLDER)
            {
                gDirUtilp->openDir(SLFxPresets::presetsDir());
            }
            else if (a.widget == TOOLS_AUTOSAVE)
            {
                if (LLControlVariable* controlp = gSavedSettings.getControl("SLFxAutoSavePreset"))
                {
                    controlp->setValue(LLSD(!controlp->getValue().asBoolean()));
                }
            }
            break;

        case RR_SEARCH:
            if (a.widget == SEARCH_FIELD && a.act == slps::A_TEXT)
            {
                mSearchText = a.text;
                onFilterChanged(a.text);
            }
            else if (a.act == slps::A_PRESS && a.widget == SEARCH_UP)
            {
                onMove(-1);
            }
            else if (a.act == slps::A_PRESS && a.widget == SEARCH_DOWN)
            {
                onMove(1);
            }
            break;

        case RR_TECH:
            if (a.act != slps::A_PRESS)
            {
                break;
            }
            if (a.widget == TECH_CHECK)
            {
                // As the classic list did: a tick on a row's box also selects the row.
                onToggleTechnique(ref.key);
            }
            onListSelect(ref.key);
            break;

        case RR_FAILED:
            if (a.act == slps::A_PRESS)
            {
                onListSelect(ref.key);
            }
            break;

        case RR_TITLE:
            if (a.act == slps::A_PRESS && a.widget == TITLE_RESET && mResetEnabled)
            {
                onResetEffect();
            }
            break;

        case RR_CATEGORY:
            if (a.act == slps::A_PRESS)
            {
                onToggleCategory(ref.key);
            }
            break;

        case RR_UNIFORM:
        {
            if (ref.index < 0 || ref.index >= (int)mCtrlRows.size())
            {
                break;
            }
            const CtrlRow row = mCtrlRows[ref.index];
            if (row.uniform < 0 || row.uniform >= (int)mUniforms.size() || mUniforms[row.uniform].mName != ref.key)
            {
                break; // the controls were rebuilt since the view got this row
            }
            if (a.widget == ref.widgets - 1)
            {
                if (a.act == slps::A_PRESS)
                {
                    onRowReset(ref.index);
                }
                break;
            }
            onUniformAction(row, a.widget, ref.widgets, a);
            break;
        }

        default:
            break;
    }
}

// ============================================================================
// Technique list
// ============================================================================

void SLPhotoStudioEffectsPage::onFilterChanged(const std::string& text)
{
    const std::string filter = lowered(text);
    if (filter != mFilter)
    {
        mFilter = filter;
        refreshList(true);
    }
}

void SLPhotoStudioEffectsPage::refreshList(bool force)
{
    SLFxStack& stack = SLFxStack::instance();
    const std::vector<SLFxTechniqueInfo> techs = stack.getTechniques();
    const std::vector<SLFxEffectInfo> effects = stack.getAvailableEffects();

    std::vector<const SLFxEffectInfo*> failed;
    for (const SLFxEffectInfo& effect : effects)
    {
        // Failed = an error, or not loaded once compiling is over (a pending compile is not a failure).
        if (!effect.mError.empty() || (!effect.mLoaded && !effect.mCompiling))
        {
            failed.push_back(&effect);
        }
    }

    std::string signature = mFilter + "\n";
    for (const SLFxTechniqueInfo& tech : techs)
    {
        signature += SLFxPresets::techniqueId(tech) + (tech.mEnabled ? "+" : "-") + "\n";
    }
    for (const SLFxEffectInfo* effect : failed)
    {
        signature += effect->mPath + "!" + effect->mError + "\n";
    }

    if (!force && signature == mListSignature)
    {
        // Same rows: only the times move. The list holds the techniques that pass the filter in run order,
        // so one forward walk pairs them up.
        size_t next = 0;
        for (const SLFxTechniqueInfo& tech : techs)
        {
            if (next >= mList.size() || mList[next].failed)
            {
                break;
            }
            ListEntry& entry = mList[next];
            if (entry.value != ROW_TECHNIQUE + SLFxPresets::techniqueId(tech))
            {
                continue; // filtered out
            }
            ++next;
            entry.tech = tech;
            const std::string ms = msText(tech);
            if (ms != entry.ms)
            {
                entry.ms = ms;
                mRowsDirty = true;
            }
        }
        return;
    }
    mListSignature = signature;
    mList.clear();
    mRowsDirty = true;

    auto matches = [this](const std::string& a, const std::string& b, const std::string& c)
    {
        return mFilter.empty() || lowered(a).find(mFilter) != std::string::npos ||
               lowered(b).find(mFilter) != std::string::npos || lowered(c).find(mFilter) != std::string::npos;
    };

    for (const SLFxTechniqueInfo& tech : techs)
    {
        const std::string file = SLFxPresets::effectFileName(tech.mEffectPath);
        const std::string label = tech.mLabel.empty() ? tech.mName : tech.mLabel;
        if (!matches(tech.mName, label, file))
        {
            continue;
        }
        ListEntry entry;
        entry.value = ROW_TECHNIQUE + SLFxPresets::techniqueId(tech);
        entry.tech = tech;
        entry.label = label;
        entry.tooltip = label + " (" + file + ")";
        if (!tech.mTooltip.empty())
        {
            entry.tooltip += "\n" + tech.mTooltip;
        }
        entry.ms = msText(tech);
        mList.push_back(std::move(entry));
    }

    for (const SLFxEffectInfo* effect : failed)
    {
        const std::string file = SLFxPresets::effectFileName(effect->mPath);
        if (!matches(file, effect->mName, effect->mError))
        {
            continue;
        }
        ListEntry entry;
        entry.failed = true;
        entry.value = ROW_FAILED + effect->mPath;
        entry.path = effect->mPath;
        entry.label = file + " " + STR_FAILED_SUFFIX;
        entry.tooltip = effect->mError.empty() ? file : effect->mError;
        entry.ms = STR_MS_ERROR;
        mList.push_back(std::move(entry));
    }

    // A selection the new rows no longer have (a reload, or the filter hid it) is dropped but leaves its
    // effect's controls up until something else is picked; refreshControlValues drops them if the effect
    // itself is gone.
    if (!mSelected.empty() && !findEntry(mSelected))
    {
        mSelected.clear();
    }

    if (mEffectPath.empty())
    {
        // The empty-state message depends on what there is to list.
        buildControls();
    }
}

const SLPhotoStudioEffectsPage::ListEntry* SLPhotoStudioEffectsPage::findEntry(const std::string& value) const
{
    for (const ListEntry& entry : mList)
    {
        if (entry.value == value)
        {
            return &entry;
        }
    }
    return nullptr;
}

void SLPhotoStudioEffectsPage::onListSelect(const std::string& value)
{
    if (!findEntry(value))
    {
        return;
    }
    mSelected = value;
    showEffect(selectedEffectPath(), false);
}

std::string SLPhotoStudioEffectsPage::selectedEffectPath() const
{
    const ListEntry* entry = mSelected.empty() ? nullptr : findEntry(mSelected);
    if (!entry)
    {
        return std::string();
    }
    if (startsWith(entry->value, ROW_TECHNIQUE))
    {
        return entry->tech.mEffectPath;
    }
    if (startsWith(entry->value, ROW_FAILED))
    {
        return entry->path;
    }
    return std::string();
}

void SLPhotoStudioEffectsPage::onToggleTechnique(const std::string& value)
{
    ListEntry* found = nullptr;
    for (ListEntry& entry : mList)
    {
        if (!entry.failed && entry.value == value)
        {
            found = &entry;
            break;
        }
    }
    if (!found)
    {
        return;
    }
    SLFxTechniqueInfo& tech = found->tech;
    const bool on = !tech.mEnabled;
    const std::string key = SLFxPresets::techniqueKey(tech);
    {
        ScopedTrue writing(mWriting);
        SLFxStack::instance().setTechniqueEnabled(key, on);
    }
    if (SLPhotoStudio* studio = SLPhotoStudio::find())
    {
        const std::string label = tech.mLabel.empty() ? tech.mName : tech.mLabel;
        studio->recordEffectChange(SLPhotoStudio::fxTechniqueKey(key), label, LLSD(tech.mEnabled), LLSD(on));
    }
    tech.mEnabled = on;
    SLFxPresets::instance().markDirty();
    mRuntimeChanged = true;
}

void SLPhotoStudioEffectsPage::onMove(int direction)
{
    const ListEntry* entry = mSelected.empty() ? nullptr : findEntry(mSelected);
    if (!entry || entry->failed)
    {
        return;
    }
    const std::string value = entry->value;
    const std::string id = SLFxPresets::techniqueId(entry->tech);

    // Moved past its neighbour in the whole list, filtered out or not: the order is the runtime's, and the
    // filter only hides rows.
    SLFxStack& stack = SLFxStack::instance();
    std::vector<SLFxTechniqueInfo> techs = stack.getTechniques();
    int index = -1;
    for (size_t i = 0; i < techs.size(); ++i)
    {
        if (SLFxPresets::techniqueId(techs[i]) == id)
        {
            index = (int)i;
            break;
        }
    }
    const int other = index + direction;
    if (index < 0 || other < 0 || other >= (int)techs.size())
    {
        return;
    }
    std::swap(techs[index], techs[other]);

    std::vector<std::string> order;
    for (const SLFxTechniqueInfo& tech : techs)
    {
        order.push_back(SLFxPresets::techniqueKey(tech));
    }
    {
        ScopedTrue writing(mWriting);
        stack.setTechniqueOrder(order);
    }
    SLFxPresets::instance().markDirty();
    mSelected = value;
    refreshList(true);
    mSelected = findEntry(value) ? value : std::string();
}

// ============================================================================
// Controls of the selected effect
// ============================================================================

bool SLPhotoStudioEffectsPage::isCollapsed(const std::string& category) const
{
    return collapsedCategories().count(mEffectPath + "|" + category) != 0;
}

void SLPhotoStudioEffectsPage::onToggleCategory(const std::string& category)
{
    std::set<std::string>& collapsed = collapsedCategories();
    const std::string key = mEffectPath + "|" + category;
    if (!collapsed.erase(key))
    {
        collapsed.insert(key);
    }
    mRowsDirty = true;
}

void SLPhotoStudioEffectsPage::showEffect(const std::string& path, bool force)
{
    if (path == mEffectPath && !force)
    {
        return;
    }
    mEffectPath = path;
    buildControls();
}

void SLPhotoStudioEffectsPage::buildControls()
{
    mCtrlRows.clear();
    mUniforms.clear();
    mEffectError.clear();
    mRowsDirty = true;

    SLFxStack& stack = SLFxStack::instance();

    auto add_message = [this](const std::string& text, bool error)
    {
        CtrlRow row;
        row.kind = CK_MESSAGE;
        row.text = text;
        row.error = error;
        mCtrlRows.push_back(row);
    };

    if (mEffectPath.empty())
    {
        mEffectTitle.clear();
        mResetEnabled = false;
        std::string message;
        if (!mList.empty())
        {
            message = STR_SELECT_EFFECT;
        }
        else if (!fxEnabled() && stack.getAvailableEffects().empty())
        {
            message = STR_EFFECTS_OFF;
        }
        else
        {
            message = std::string(STR_NO_EFFECTS) + "\n" + stack.getEffectsDir();
        }
        add_message(message, false);
        return;
    }

    bool loaded = false;
    bool known = false;
    for (const SLFxEffectInfo& effect : stack.getAvailableEffects())
    {
        if (effect.mPath == mEffectPath)
        {
            known = true;
            loaded = effect.mLoaded;
            mEffectError = effect.mError;
            break;
        }
    }

    const std::string file = SLFxPresets::effectFileName(mEffectPath);
    mEffectTitle = (!loaded && known) ? substituted(STR_FAILED_TITLE, "[FILE]", file) : file;

    if (!mEffectError.empty())
    {
        // Compile errors and warnings, as the compiler said them.
        add_message(mEffectError, !loaded);
    }

    if (loaded)
    {
        mUniforms = stack.getUniforms(mEffectPath);

        // Categories in the order they first appear, which is how ReShade lays them out; uniforms keep their
        // order within each.
        std::vector<std::string> categories;
        for (const SLFxUniformInfo& uniform : mUniforms)
        {
            if (!uniform.mHidden &&
                std::find(categories.begin(), categories.end(), uniform.mCategory) == categories.end())
            {
                categories.push_back(uniform.mCategory);
            }
        }
        for (const std::string& category : categories)
        {
            if (!category.empty())
            {
                CtrlRow header;
                header.kind = CK_HEADER;
                header.category = category;
                header.text = category;
                mCtrlRows.push_back(header);
            }
            for (size_t i = 0; i < mUniforms.size(); ++i)
            {
                if (!mUniforms[i].mHidden && mUniforms[i].mCategory == category)
                {
                    addUniformRow((int)i);
                }
            }
        }
        if (categories.empty() && mEffectError.empty())
        {
            add_message(STR_NO_SETTINGS, false);
        }
    }

    mResetEnabled = !mUniforms.empty();
}

void SLPhotoStudioEffectsPage::addUniformRow(int index)
{
    const SLFxUniformInfo& uniform = mUniforms[index];
    const SLFxPresets::EComponent kind = SLFxPresets::componentKind(uniform);
    const S32 count = SLFxPresets::componentCount(uniform);
    const bool is_float = kind == SLFxPresets::COMP_FLOAT;

    CtrlRow row;
    row.uniform = index;
    row.category = uniform.mCategory;
    row.count = count;
    row.isFloat = is_float;
    row.isInt = kind == SLFxPresets::COMP_INT;
    row.label = uniform.mLabel.empty() ? uniform.mName : uniform.mLabel;
    row.tooltip = uniform.mTooltip.empty() ? uniform.mName : uniform.mTooltip + "\n(" + uniform.mName + ")";

    if (kind == SLFxPresets::COMP_BOOL)
    {
        row.kind = CK_CHECK;
    }
    else if (isColor(uniform))
    {
        row.kind = CK_COLOR;
    }
    else if (count > 1)
    {
        row.kind = CK_VECTOR;
    }
    else if ((uniform.mUIType == "combo" || uniform.mUIType == "list" || uniform.mUIType == "radio") &&
             !uniform.mItems.empty())
    {
        row.kind = CK_COMBO;
    }
    else if (uniform.mUIType == "slider")
    {
        row.kind = CK_SLIDER;
    }
    else
    {
        row.kind = CK_SPIN;
    }

    // Ranges. A slider needs both ends; a spinner without them is open.
    const bool has_min = component(uniform.mMin, 0).isDefined();
    const bool has_max = component(uniform.mMax, 0).isDefined();
    F32 min_value = rangeValue(uniform.mMin, row.kind == CK_SLIDER ? 0.f : -100000.f);
    F32 max_value = rangeValue(uniform.mMax, row.kind == CK_SLIDER ? (is_float ? 1.f : 100.f) : 100000.f);
    if (max_value < min_value)
    {
        std::swap(min_value, max_value);
    }
    F32 step = rangeValue(uniform.mStep, 0.f);
    if (step <= 0.f)
    {
        if (!is_float)
        {
            step = 1.f;
        }
        else if (has_min && has_max && max_value > min_value)
        {
            step = (max_value - min_value) / 100.f;
        }
        else
        {
            step = 0.01f;
        }
    }
    row.minValue = min_value;
    row.maxValue = max_value;
    row.step = step;
    row.digits = digitsFor(step, is_float);
    mCtrlRows.push_back(row);
}

LLSD SLPhotoStudioEffectsPage::numberFor(const CtrlRow& row, double v) const
{
    return row.isInt ? LLSD((S32)llround((F32)v)) : LLSD(v);
}

void SLPhotoStudioEffectsPage::onUniformAction(const CtrlRow& row, int widget, int widgets, const slps::Action& a)
{
    const LLSD current = mUniforms[row.uniform].mValue;

    // A number from a slider's drag, a step or a typed value, with the classic ranges: clamped, a slider
    // snapped to its increment.
    auto number = [&row, &a](double now, bool slider, double& out) -> bool
    {
        double v = now;
        if (a.act == slps::A_FRACTION && slider)
        {
            v = row.minValue + llclamp((double)a.fraction, 0.0, 1.0) * (row.maxValue - row.minValue);
            if (row.step > 0.f)
            {
                v = row.minValue + std::round((v - row.minValue) / row.step) * row.step;
            }
        }
        else if (a.act == slps::A_STEP)
        {
            v = now + (double)row.step * (double)a.step;
        }
        else if (a.act == slps::A_TEXT)
        {
            if (!parseNumber(a.text, v))
            {
                return false;
            }
        }
        else
        {
            return false;
        }
        out = llclamp(v, (double)row.minValue, (double)row.maxValue);
        return true;
    };

    switch (row.kind)
    {
        case CK_CHECK:
            if (widget == 0 && a.act == slps::A_PRESS)
            {
                commitUniform(row.uniform, LLSD(!component(current, 0).asBoolean()));
            }
            break;
        case CK_SLIDER:
        case CK_SPIN:
        {
            double v = 0.0;
            if (widget == 0 && number(component(current, 0).asReal(), row.kind == CK_SLIDER, v))
            {
                commitUniform(row.uniform, numberFor(row, v));
            }
            break;
        }
        case CK_COMBO:
            if (widget == 1 && a.act == slps::A_CHOOSE && a.index >= 0 &&
                a.index < (int)mUniforms[row.uniform].mItems.size())
            {
                commitUniform(row.uniform, numberFor(row, (double)a.index));
            }
            break;
        case CK_VECTOR:
        {
            const int comp = widget - 1;
            double v = 0.0;
            if (comp >= 0 && comp < row.count && number(component(current, comp).asReal(), false, v))
            {
                LLSD out = LLSD::emptyArray();
                for (int i = 0; i < row.count; ++i)
                {
                    out.append(numberFor(row, i == comp ? v : component(current, i).asReal()));
                }
                commitUniform(row.uniform, out);
            }
            break;
        }
        case CK_COLOR:
        {
            double rgba[4] = { component(current, 0).asReal(), component(current, 1).asReal(),
                               component(current, 2).asReal(), component(current, 3).asReal() };
            bool changed = false;
            if (widget == 1)
            {
                const int channel = a.part - slps::P_R;
                if (a.act == slps::A_PRESS)
                {
                    // The swatch's own reset.
                    for (size_t i = 0; i < mCtrlRows.size(); ++i)
                    {
                        if (mCtrlRows[i].uniform == row.uniform)
                        {
                            onRowReset((int)i);
                            break;
                        }
                    }
                    break;
                }
                if (channel >= 0 && channel < 3)
                {
                    double v = 0.0;
                    if (a.act == slps::A_FRACTION)
                    {
                        rgba[channel] = llclamp((double)a.fraction, 0.0, 1.0);
                        changed = true;
                    }
                    else if (a.act == slps::A_TEXT && parseNumber(a.text, v))
                    {
                        rgba[channel] = llclamp(v, 0.0, 1.0);
                        changed = true;
                    }
                }
            }
            else if (widget == 2 && row.count >= 4 && widget < widgets - 1)
            {
                // The alpha spinner: 0..1 by 0.01.
                double v = rgba[3];
                if (a.act == slps::A_STEP)
                {
                    v += 0.01 * (double)a.step;
                    changed = true;
                }
                else if (a.act == slps::A_TEXT && parseNumber(a.text, v))
                {
                    changed = true;
                }
                rgba[3] = llclamp(v, 0.0, 1.0);
            }
            if (changed)
            {
                LLSD out = LLSD::emptyArray();
                out.append(LLSD(rgba[0]));
                out.append(LLSD(rgba[1]));
                out.append(LLSD(rgba[2]));
                if (row.count >= 4)
                {
                    out.append(LLSD(rgba[3]));
                }
                commitUniform(row.uniform, out);
            }
            break;
        }
        default:
            break;
    }
}

std::string SLPhotoStudioEffectsPage::captionOf(int uniform) const
{
    const SLFxUniformInfo& info = mUniforms[uniform];
    return SLFxPresets::effectFileName(mEffectPath) + ": " + (info.mLabel.empty() ? info.mName : info.mLabel);
}

void SLPhotoStudioEffectsPage::onRowReset(int ctrl_row)
{
    if (ctrl_row < 0 || ctrl_row >= (int)mCtrlRows.size())
    {
        return;
    }
    const int uniform = mCtrlRows[ctrl_row].uniform;
    if (uniform < 0 || uniform >= (int)mUniforms.size())
    {
        return;
    }
    commitUniform(uniform, mUniforms[uniform].mDefault);
}

void SLPhotoStudioEffectsPage::onResetEffect()
{
    if (mUniforms.empty())
    {
        return;
    }
    if (SLPhotoStudio* studio = SLPhotoStudio::find())
    {
        studio->beginHistoryGroup(substituted(STR_RESET_EFFECT_STEP, "[EFFECT]", SLFxPresets::effectFileName(mEffectPath)));
    }
    // Hidden ones too: a reset puts the effect back as its author shipped it.
    for (size_t i = 0; i < mUniforms.size(); ++i)
    {
        commitUniform((int)i, mUniforms[i].mDefault);
    }
    if (SLPhotoStudio* studio = SLPhotoStudio::find())
    {
        studio->endHistoryGroup();
    }
}

void SLPhotoStudioEffectsPage::commitUniform(int uniform, const LLSD& value)
{
    if (uniform < 0 || uniform >= (int)mUniforms.size() || !value.isDefined())
    {
        return;
    }
    SLFxUniformInfo& info = mUniforms[uniform];
    if (SLFxPresets::valuesEqual(info, value, info.mValue))
    {
        return;
    }
    const LLSD before = info.mValue;
    {
        ScopedTrue writing(mWriting);
        SLFxStack::instance().setUniform(mEffectPath, info.mName, value);
    }
    info.mValue = value;
    mRowsDirty = true;
    if (SLPhotoStudio* studio = SLPhotoStudio::find())
    {
        studio->recordEffectChange(SLPhotoStudio::fxUniformKey(mEffectPath, info.mName), captionOf(uniform), before,
                                   value);
    }
    SLFxPresets::instance().markDirty();
}

void SLPhotoStudioEffectsPage::refreshControlValues()
{
    if (mEffectPath.empty())
    {
        if (mCtrlRows.empty())
        {
            buildControls();
        }
        return;
    }

    SLFxStack& stack = SLFxStack::instance();
    std::string error;
    bool loaded = false;
    bool known = false;
    for (const SLFxEffectInfo& effect : stack.getAvailableEffects())
    {
        if (effect.mPath == mEffectPath)
        {
            known = true;
            loaded = effect.mLoaded;
            error = effect.mError;
            break;
        }
    }
    if (!known)
    {
        // Gone (deleted, or a reload renamed it).
        showEffect(std::string(), true);
        return;
    }

    const std::vector<SLFxUniformInfo> fresh = loaded ? stack.getUniforms(mEffectPath) : std::vector<SLFxUniformInfo>();
    bool same_shape = error == mEffectError && fresh.size() == mUniforms.size();
    for (size_t i = 0; same_shape && i < fresh.size(); ++i)
    {
        same_shape = fresh[i].mName == mUniforms[i].mName && fresh[i].mType == mUniforms[i].mType &&
                     fresh[i].mUIType == mUniforms[i].mUIType && fresh[i].mHidden == mUniforms[i].mHidden &&
                     fresh[i].mCategory == mUniforms[i].mCategory && fresh[i].mItems == mUniforms[i].mItems;
    }
    if (!same_shape)
    {
        // Recompiled into something else: start over.
        buildControls();
        return;
    }

    for (size_t i = 0; i < fresh.size(); ++i)
    {
        if (SLFxPresets::valuesEqual(fresh[i], fresh[i].mValue, mUniforms[i].mValue))
        {
            continue;
        }
        mUniforms[i] = fresh[i];
        mRowsDirty = true;
    }
}

// ============================================================================
// Presets
// ============================================================================

void SLPhotoStudioEffectsPage::refreshPresets()
{
    SLFxPresets& presets = SLFxPresets::instance();
    mPresetListTimer.reset();
    const std::vector<std::string> names = presets.listPresets();
    if (names != mPresetNames)
    {
        mPresetNames = names;
        mRowsDirty = true;
    }
    // Leave a name being typed alone.
    if (!mPresetTyping)
    {
        const std::string active = presets.getActive();
        if (active != mPresetText)
        {
            mPresetText = active;
            mRowsDirty = true;
        }
    }
    refreshPresetStatus();
}

void SLPhotoStudioEffectsPage::refreshPresetStatus()
{
    SLFxPresets& presets = SLFxPresets::instance();
    const SLFxPresetReport& report = presets.lastReport();

    std::string text;
    std::string colour; // the label colour
    std::string details;
    if (report.failed())
    {
        text = report.summary();
        colour = ERROR_COLOUR;
    }
    else if (report.hasWarnings())
    {
        text = report.summary();
        colour = WARNING_COLOUR;
        auto add = [&details](const std::vector<std::string>& items)
        {
            for (const std::string& item : items)
            {
                details += item + "\n";
            }
        };
        add(report.mMissingTechniques);
        add(report.mMissingEffects);
        add(report.mUnknownUniforms);
        add(report.mBadValues);
        add(report.mIgnoredDefinitions);
    }
    else if (presets.isDirty())
    {
        text = autoSaveOn() ? STR_STATUS_AUTOSAVE : STR_STATUS_DIRTY;
    }
    const std::string tip = details.empty() ? text : details;
    if (text != mStatusText || colour != mStatusColour || tip != mStatusTip)
    {
        mStatusText = text;
        mStatusColour = colour;
        mStatusTip = tip;
        mRowsDirty = true;
    }
}

void SLPhotoStudioEffectsPage::onPresetPicked(const std::string& name)
{
    SLFxPresets& presets = SLFxPresets::instance();
    if (!presets.exists(name))
    {
        // A new name being typed: Save makes it.
        return;
    }
    mPresetTyping = false;
    if (name == presets.getActive())
    {
        // Picking the preset in use again goes back to what it says.
        presets.load(name);
    }
    else
    {
        // Through the setting, so Preferences shows it and unsaved edits are auto-saved to the preset being
        // left (SLFxPresets).
        gSavedSettings.setString("SLFxActivePreset", name);
    }
    mRuntimeChanged = true;
}

void SLPhotoStudioEffectsPage::onPresetSave()
{
    std::string name = mPresetText;
    LLStringUtil::trim(name);
    mPresetTyping = false;
    SLFxPresets& presets = SLFxPresets::instance();
    if (!SLFxPresets::isValidName(name))
    {
        mStatusText = STR_STATUS_BAD_NAME;
        mStatusColour = ERROR_COLOUR;
        mStatusTip = mStatusText;
        mRowsDirty = true;
        return;
    }
    if (presets.exists(name) && name != presets.getActive())
    {
        LLNotificationsUtil::add("GenericAlertYesCancel",
                                 LLSD().with("MESSAGE", substituted(STR_CONFIRM_OVERWRITE, "[NAME]", name)), LLSD(),
                                 [name](const LLSD& notification, const LLSD& response)
        {
            if (LLNotificationsUtil::getSelectedOption(notification, response) == 0 && SLFxPresets::instanceExists())
            {
                SLFxPresets::instance().save(name);
            }
            return false;
        });
        return;
    }
    presets.save(name);
}

void SLPhotoStudioEffectsPage::onPresetDelete()
{
    const std::string name = mPresetText;
    mPresetTyping = false;
    if (!SLFxPresets::instance().exists(name))
    {
        return;
    }
    // Delete, not a generic Yes: the confirm card never makes it the default (Enter does not delete)
    LLNotificationsUtil::add("SLPhotoStudioConfirmFxDelete", LLSD().with("NAME", name), LLSD(),
                             [name](const LLSD& notification, const LLSD& response)
    {
        if (LLNotificationsUtil::getSelectedOption(notification, response) == 0 && SLFxPresets::instanceExists())
        {
            SLFxPresets::instance().remove(name);
        }
        return false;
    });
}

void SLPhotoStudioEffectsPage::onPresetImport()
{
    // No .ini filter exists in LLFilePicker; the import reads anything and says what it could not use.
    LLFilePickerReplyThread::startPicker(
        [](const std::vector<std::string>& files, LLFilePicker::ELoadFilter, LLFilePicker::ESaveFilter)
        {
            if (!files.empty() && SLFxPresets::instanceExists())
            {
                std::string name;
                SLFxPresets::instance().importFile(files.front(), name);
            }
        },
        LLFilePicker::FFLOAD_ALL, false);
}

void SLPhotoStudioEffectsPage::onPresetExport()
{
    std::string proposed = SLFxPresets::instance().getActive();
    if (!SLFxPresets::isValidName(proposed))
    {
        proposed = "ReShadePreset";
    }
    LLFilePickerReplyThread::startPicker(
        [](const std::vector<std::string>& files, LLFilePicker::ELoadFilter, LLFilePicker::ESaveFilter)
        {
            if (!files.empty() && SLFxPresets::instanceExists())
            {
                SLFxPresets::instance().exportTo(files.front());
            }
        },
        LLFilePicker::FFSAVE_ALL, proposed + ".ini");
}
