/**
 * @file slphotostudioeffectspage.h
 * @brief Photo Studio's Effects page on the native window (#1669): the FX stack's techniques, the selected
 *        effect's controls (made from its annotations) and ReShade presets, as rows of widgets
 *        (slphotostudiopage.h). No widgets of its own: the view (slphotostudioview.cpp) presents the rows.
 *        The logic is the classic SLPanelPhotoStudioEffects (slpanelphotostudioeffects.cpp), ported.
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

#ifndef SL_PHOTOSTUDIOEFFECTSPAGE_H
#define SL_PHOTOSTUDIOEFFECTSPAGE_H

#include "llframetimer.h"
#include "llsd.h"

#include "slfxstack.h" // SLFxTechniqueInfo, SLFxUniformInfo
#include "slphotostudiopage.h"

#include <boost/signals2.hpp>

#include <string>
#include <vector>

/**
 * The Effects section.
 *
 * Top to bottom: the master switch with Reload / Folder, the preset bar (ReShade .ini presets), the
 * technique list (tick to enable, arrows to reorder, GPU time per technique), and the selected effect's
 * controls, made from its annotations when it is selected:
 * - bool: a check box.
 * - int/float with ui_type combo, list or radio and ui_items: a dropdown.
 * - int/float with ui_type slider: a slider with its number.
 * - int/float with ui_type drag, input or none: a spinner.
 * - float2..4 (not colours): a row of spinners.
 * - color3/color4, or ui_type color: a swatch (plus an alpha spinner).
 * ui_label, ui_tooltip, ui_min/max/step become the label, tooltip and range; ui_category groups rows under
 * headers that fold (folded per session); hidden uniforms are not shown. Every row has a reset button, and
 * the effect a Reset button.
 *
 * The runtime is read on a 0.5 s poll and when it says something changed; the change notices only raise
 * flags, and the work is done on the next rows() (never inside the runtime's callback, which may be inside
 * one of our own writes). The rows are cached and rebuilt only when what they show changed.
 */
class SLPhotoStudioEffectsPage final : public slps::Page
{
public:
    SLPhotoStudioEffectsPage();
    ~SLPhotoStudioEffectsPage() override;

    SLPhotoStudioEffectsPage(const SLPhotoStudioEffectsPage&) = delete;
    SLPhotoStudioEffectsPage& operator=(const SLPhotoStudioEffectsPage&) = delete;

    void rows(std::vector<slps::Row>& out) override;
    void act(const slps::Action& a) override;

private:
    // ---- what a row the view got is (index = the row's index in the last rows()) ----
    enum RowRole
    {
        RR_TOP,         // Effects check, Reload, Folder
        RR_PRESET,      // Preset label, combo, Save, Delete
        RR_PRESET_TOOLS,// Import, Export, presets folder, Auto-save
        RR_STATUS,      // the preset status line
        RR_SEARCH,      // search field, move up, move down
        RR_LIST_HEAD,   // the list's column headings
        RR_TECH,        // a technique (R_ITEM)
        RR_FAILED,      // an effect that failed to compile (R_ITEM)
        RR_TITLE,       // the effect's title and Reset effect
        RR_MESSAGE,     // a message (empty state, compile errors)
        RR_CATEGORY,    // a ui_category header
        RR_UNIFORM,     // a uniform's row
    };
    struct RowRef
    {
        int role = RR_TOP;
        std::string key;  // RR_TECH / RR_FAILED: the list value; RR_CATEGORY: the category; RR_UNIFORM: its name
        int index = -1;   // RR_UNIFORM: the index into mCtrlRows
        int widgets = 0;  // how many widgets the row has
    };

    // ---- the technique list ----
    struct ListEntry
    {
        bool failed = false;
        std::string value;      // "t:Name@File.fx" or "e:<path>"
        SLFxTechniqueInfo tech; // a technique's
        std::string path;       // a failed effect's path
        std::string label, tooltip, ms;
    };
    /// Rebuild the list if what it shows has changed (or @a force), else update its switches and times.
    void refreshList(bool force);
    void onFilterChanged(const std::string& text);
    void onListSelect(const std::string& value);
    void onToggleTechnique(const std::string& value);
    void onMove(int direction);
    const ListEntry* findEntry(const std::string& value) const;
    /// The effect the selected row belongs to, or "".
    std::string selectedEffectPath() const;

    // ---- the selected effect's controls ----
    enum CtrlKind
    {
        CK_MESSAGE,
        CK_HEADER,
        CK_CHECK,
        CK_SLIDER,
        CK_SPIN,
        CK_COMBO,
        CK_VECTOR,
        CK_COLOR
    };
    struct CtrlRow
    {
        CtrlKind kind = CK_MESSAGE;
        std::string category;
        int uniform = -1;       // index into mUniforms
        std::string text;       // a message's, a header's title
        bool error = false;     // a message shown as an error
        // a uniform's presentation
        std::string label, tooltip;
        int count = 1;
        bool isFloat = true, isInt = false;
        float minValue = 0.f, maxValue = 1.f, step = 0.01f;
        int digits = 2;
    };
    /// Show @a path's controls (rebuilding only when it changes, or @a force).
    void showEffect(const std::string& path, bool force);
    void buildControls();
    void addUniformRow(int uniform);
    /// Take values the runtime holds now (and rebuild if the effect changed shape).
    void refreshControlValues();
    bool isCollapsed(const std::string& category) const;
    void onToggleCategory(const std::string& category);
    void onUniformAction(const CtrlRow& row, int widget, int widgets, const slps::Action& a);
    void onRowReset(int ctrl_row);
    void onResetEffect();
    /// Set one uniform, for undo and for the preset.
    void commitUniform(int uniform, const LLSD& value);
    std::string captionOf(int uniform) const;
    /// A number as the uniform holds it (an int for int kinds).
    LLSD numberFor(const CtrlRow& row, double v) const;

    // ---- presets ----
    void refreshPresets();
    void refreshPresetStatus();
    void onPresetPicked(const std::string& name);
    void onPresetSave();
    void onPresetDelete();
    void onPresetImport();
    void onPresetExport();

    // ---- the rows ----
    void buildRows();

    boost::signals2::scoped_connection mRuntimeConnection;
    boost::signals2::scoped_connection mPresetsConnection;
    boost::signals2::scoped_connection mEnabledConnection;

    /// What the list last showed: every row's id and switch, in order, and the filter. A change rebuilds it.
    std::string mListSignature;
    std::string mSearchText; // the search field as typed
    std::string mFilter;     // ... lowered
    std::vector<ListEntry> mList;
    std::string mSelected;   // the selected list row's value, "" for none

    /// The effect whose controls are shown, its uniforms as last read, and its rows.
    std::string mEffectPath;
    std::string mEffectError;
    std::string mEffectTitle;
    bool mResetEnabled = false;
    std::vector<SLFxUniformInfo> mUniforms;
    std::vector<CtrlRow> mCtrlRows;

    /// The preset bar.
    std::vector<std::string> mPresetNames;
    std::string mPresetText;     // what the box holds (the active preset, or a name being typed)
    bool mPresetTyping = false;  // a name is being typed: leave it alone
    std::string mStatusText, mStatusTip, mStatusColour;
    LLFrameTimer mPresetListTimer;

    /// The setting-bound check boxes, as the rows last showed them.
    bool mShownEnabled = false;
    bool mShownAutoSave = false;

    /// The runtime said something changed: refresh on the next rows().
    bool mRuntimeChanged = true;
    bool mPresetsChanged = true;
    /// Set while this page writes to the runtime.
    bool mWriting = false;
    LLFrameTimer mPollTimer;

    /// The rows as the view last got them, and what each one is.
    bool mRowsDirty = true;
    std::vector<slps::Row> mRows;
    std::vector<RowRef> mRefs;
};

#endif // SL_PHOTOSTUDIOEFFECTSPAGE_H
