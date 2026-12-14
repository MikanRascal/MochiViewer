/**
 * @file slphotostudioview.cpp
 * @brief Photo Studio's native window (#1669). See slphotostudioview.h.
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
#include "slphotostudioview.h"

#include "sscameramode.h"
#include "slphotostudio.h"
#include "slphotostudiodoc.h"
#include "slphotostudioeffectspage.h"
#include "slphotostudiopage.h"
#include "slphotostudioplot.h"
#include "slphotostudioscopespage.h"
#include "slphotostudiosectionpage.h"
#include "ssnativewindows.h"
#include "slvideostudio.h"

#include "llfocusmgr.h"
#include "llframetimer.h"
#include "llmodaldialog.h"
#include "ssnewui.h"
#include "ssnewuikit.h"
#include "llrender.h"
#include "ssrmluihost.h"
#include "llstartup.h"
#include "lltimer.h"
#include "llui.h"
#include "llview.h"
#include "llviewercontrol.h"
#include "llviewermenu.h"
#include "llviewerwindow.h"
#include "llwindow.h"
#include "pipeline.h"

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <RmlUi/Core/Elements/ElementFormControlInput.h>
#include <RmlUi/Core/Input.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <vector>

namespace
{
constexpr int PANES = 5;            // 0..3 Photo Studio's panels, 4 the Scopes window's
constexpr float HEAD_DP = 32.f;     // a window's header
constexpr float MIN_SLOT_W = 416.f; // a panel's least size (the Look page's three colour wheels side by side)
constexpr float MIN_SLOT_H = 220.f;
constexpr float CHROME_W = 10.f, CHROME_H = 110.f; // Photo Studio's frame and top bar
constexpr F64 ROWS_PERIOD = 0.125;  // the rows are read again at 8 Hz (and after every action)
constexpr F64 TIP_DELAY = 0.6;

// The classic tooltips of the top bar and the panels' headers.
const std::pair<const char*, const char*> kTips[] = {
    { "looks", "Apply a saved Look (a bundle of the aesthetic settings from the Look and Lens sections). A * after the name means the settings have been changed since that Look was applied." },
    { "lsave", "Save: overwrite the current Look with the settings as they are now" },
    { "lsaveas", "Save As: save the current settings as a new Look" },
    { "ldel", "Delete a saved Look" },
    { "lrev", "Revert: discard changes and re-apply the last applied Look" },
    { "undo", "Undo the last grading change (Ctrl+Z). One drag of a control is one step." },
    { "redo", "Redo the change just undone (Ctrl+Y, or Ctrl+Shift+Z)" },
    { "hist", "History: every grading change since Photo Studio opened, by name. Double-click one to go back or forward to it." },
    { "psfind", "Type part of a setting's or section's name and press Enter. The focused panel (or the first) switches to the section that has it, and the setting is lit up. Press Enter again for the next match." },
    { "lay-1", "How many panels Photo Studio shows. Each panel has its own section dropdown; the same section may be shown twice. Remembered between sessions." },
    { "lay-2", "How many panels Photo Studio shows. Each panel has its own section dropdown; the same section may be shown twice. Remembered between sessions." },
    { "lay-4", "How many panels Photo Studio shows. Each panel has its own section dropdown; the same section may be shown twice. Remembered between sessions." },
    { "sec-", "What this panel shows (Ctrl+1 to Ctrl+4 jump to a panel's dropdown). Two panels may show the same section; they stay in step." },
    { "pop-", "Show this panel in a window of its own" },
    { "hrow-", "Double-click a step to go back or forward to it." },
    { "hgo", "Go back or forward to the selected step" },
};

struct WinState
{
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f; // dp from the screen's top left
    bool shown = false, folded = false, placed = false;
};

// What a list popup chooses for.
enum class ListFor
{
    None,
    Looks,
    Section,   // a pane's section list (`pane`)
    Widget,    // a combo's or a menu's items (`pane`, `row`, `widget`)
    Context,   // a page's context menu (`pane`, `row`, `widget`)
};

// What a drag follows.
enum class Drag
{
    None,
    Move,      // a window by its header
    Resize,    // a window by its grip
    Slider,    // a slider's track or a wheel's master (`part`)
    Plot,      // a plot or a wheel's face (A_POINTER moves)
    Colour,    // the colour editor's channel track
};

struct View
{
    Rml::Context* context = nullptr;
    Rml::ElementDocument* document = nullptr;
    Rml::DataModelHandle handle;
    slpsdoc::Model model;
    bool shown = false, changed = false, retheme = false;
    U32 theme = 0;
    float density = 0.f;
    float screenW = 0.f, screenH = 0.f; // dp
    S32 lastX = S32_MIN, lastY = S32_MIN;
    Rml::Element* lastHover = nullptr;
    std::array<WinState, SLPhotoStudioView::WIN_COUNT> wins;
    int activeWin = -1;
    std::vector<int> order; // raise order, front last
    // the pages: one per pane, for its section
    std::array<std::unique_ptr<slps::Page>, PANES> pages;
    std::array<std::string, PANES> pageIds;
    std::array<std::vector<slps::Row>, PANES> rows;
    F64 nextRows = 0.0;
    bool rowsNow = true;
    // a press and a drag
    bool pressed = false, rightPressed = false;
    Drag drag = Drag::None;
    int dragWin = -1, dragPane = -1, dragRow = -1, dragWidget = -1, dragPart = 0;
    float grabX = 0.f, grabY = 0.f;
    WinState dragFrom;
    std::string dragElement; // the track or plot element followed
    // the popups
    ListFor listFor = ListFor::None;
    int listPane = -1, listRow = -1, listWidget = -1;
    int colourPane = -1, colourRow = -1, colourWidget = -1;
    // the value editor: what it types into
    int editPane = -1, editRow = -1, editWidget = -1, editPart = 0;
    bool editField = false; // a text field (each key goes to the page)
    bool findFocused = false;
    // the tooltip
    std::string tipFor;
    F64 tipSince = 0.0;
    // History selection
    int historySel = -1;
    // Find's target: scroll to it once laid out
    int revealPane = -1, revealRow = -1;
    // deferred: Photo Studio closes after the input that asked
    bool closeStudio = false;
};
View gView;

class InputView;
InputView* gInput = nullptr;

F64 now() { return LLTimer::getTotalSeconds(); }
void markChanged() { gView.changed = true; }
void dirty(const char* variable)
{
    if (gView.handle)
        gView.handle.DirtyVariable(variable);
    markChanged();
}
template <typename T> void set(T& field, const T& value, const char* variable)
{
    if (field == value)
        return;
    field = value;
    dirty(variable);
}
int rmlModifiers(MASK mask)
{
    int m = 0;
    if (mask & MASK_CONTROL)
        m |= Rml::Input::KM_CTRL;
    if (mask & MASK_SHIFT)
        m |= Rml::Input::KM_SHIFT;
    if (mask & MASK_ALT)
        m |= Rml::Input::KM_ALT;
    return m;
}
bool startsWith(const std::string& s, const char* prefix)
{
    return s.compare(0, std::strlen(prefix), prefix) == 0;
}
// "w-1-4-2" -> 1, 4, 2 (as many numbers as there are).
int numbers(const std::string& id, size_t from, int* out, int most)
{
    int n = 0;
    const char* p = id.c_str() + from;
    while (*p && n < most)
    {
        char* end = nullptr;
        const long v = std::strtol(p, &end, 10);
        if (end == p)
            break;
        out[n++] = int(v);
        p = end;
        if (*p == '-')
            ++p;
    }
    return n;
}

// The element under the pointer that has an id, and the part classes met on the way up.
struct Hit
{
    Rml::Element* element = nullptr; // the one with the id
    std::string id;
    int part = slps::P_NONE;
    bool track = false, value = false, up = false, down = false, editValue = false, chevron = false;
};
Hit hitAt(Rml::Element* e)
{
    Hit h;
    for (; e && e != gView.document; e = e->GetParentNode())
    {
        if (e->IsClassSet("pt"))
            h.track = true;
        if (e->IsClassSet("pv"))
        {
            h.value = true;
            h.editValue = h.editValue || e->IsClassSet("edit");
        }
        if (e->IsClassSet("pu"))
            h.up = true;
        if (e->IsClassSet("pd"))
            h.down = true;
        if (e->IsClassSet("pschev"))
            h.chevron = true;
        if (h.part == slps::P_NONE)
        {
            if (e->IsClassSet("pf"))
                h.part = slps::P_FACE;
            else if (e->IsClassSet("pm"))
                h.part = slps::P_MASTER;
            else if (e->IsClassSet("pc0"))
                h.part = slps::P_R;
            else if (e->IsClassSet("pc1"))
                h.part = slps::P_G;
            else if (e->IsClassSet("pc2"))
                h.part = slps::P_B;
            else if (e->IsClassSet("pr"))
                h.part = slps::P_MENU + 100; // a wheel's reset (not a page part)
        }
        if (!e->GetId().empty())
        {
            h.element = e;
            h.id = e->GetId();
            return h;
        }
    }
    return h;
}

// ---- windows ----
float minWidth(int win)
{
    if (win == SLPhotoStudioView::WIN_MAIN)
    {
        const SLPhotoStudio* studio = SLPhotoStudio::find();
        const int cols = studio && studio->layout() == 1 ? 1 : 2;
        return CHROME_W + cols * MIN_SLOT_W + (cols - 1) * 4.f;
    }
    return win == SLPhotoStudioView::WIN_HISTORY ? 260.f : win == SLPhotoStudioView::WIN_SCOPES ? 260.f : 424.f;
}
float minHeight(int win)
{
    if (win == SLPhotoStudioView::WIN_MAIN)
    {
        const SLPhotoStudio* studio = SLPhotoStudio::find();
        const int rows = studio && studio->layout() == SLPhotoStudio::MAX_SLOTS ? 2 : 1;
        return CHROME_H + rows * MIN_SLOT_H + (rows - 1) * 4.f;
    }
    return win == SLPhotoStudioView::WIN_HISTORY ? 160.f : win == SLPhotoStudioView::WIN_SCOPES ? 200.f : 260.f;
}
const char* rectSetting(int win)
{
    // The classic floaters' saved rectangles (UI units from the bottom left), kept as they were.
    switch (win)
    {
        case SLPhotoStudioView::WIN_MAIN: return "floater_rect_photo_studio";
        case SLPhotoStudioView::WIN_HISTORY: return "floater_rect_photo_studio_history";
        case SLPhotoStudioView::WIN_SCOPES: return "floater_rect_scopes";
        default: return nullptr;
    }
}
void defaultRect(int win, WinState& w)
{
    switch (win)
    {
        case SLPhotoStudioView::WIN_MAIN: w = { 40.f, 60.f, 880.f, 700.f }; break;
        case SLPhotoStudioView::WIN_HISTORY: w = { 940.f, 60.f, 340.f, 300.f }; break;
        case SLPhotoStudioView::WIN_SCOPES: w = { 940.f, 380.f, 420.f, 340.f }; break;
        default: w = { 120.f + 30.f * win, 100.f + 30.f * win, 440.f, 520.f }; break;
    }
}
void clampWin(int win)
{
    WinState& w = gView.wins[win];
    if (gView.screenW <= 0.f || gView.screenH <= 0.f)
        return;
    w.w = llclamp(w.w, std::min(minWidth(win), gView.screenW), gView.screenW);
    w.h = llclamp(w.h, std::min(minHeight(win), gView.screenH), gView.screenH);
    w.x = llclamp(w.x, 0.f, std::max(0.f, gView.screenW - w.w));
    w.y = llclamp(w.y, 0.f, std::max(0.f, gView.screenH - (w.folded ? HEAD_DP : w.h)));
}
void loadRect(int win)
{
    WinState& w = gView.wins[win];
    defaultRect(win, w);
    const char* name = rectSetting(win);
    if (name && gSavedSettings.controlExists(name) && gView.screenH > 0.f)
    {
        const LLRect r = gSavedSettings.getRect(name);
        if (r.getWidth() > 0 && r.getHeight() > 0)
            w = { float(r.mLeft), gView.screenH - float(r.mTop), float(r.getWidth()), float(r.getHeight()) };
    }
    w.placed = true;
    clampWin(win);
}
void saveRect(int win)
{
    const char* name = rectSetting(win);
    const WinState& w = gView.wins[win];
    if (!name || gView.screenH <= 0.f)
        return;
    LLRect r;
    r.setLeftTopAndSize(S32(w.x), S32(gView.screenH - w.y), S32(w.w), S32(w.h));
    if (!gSavedSettings.controlExists(name))
        gSavedSettings.declareRect(name, r, "Photo Studio window rectangle", LLControlVariable::PERSIST_NONDFT);
    else
        gSavedSettings.setRect(name, r);
}
void raiseWin(int win)
{
    auto& o = gView.order;
    o.erase(std::remove(o.begin(), o.end(), win), o.end());
    o.push_back(win);
    if (gView.document)
        if (Rml::Element* e = gView.document->GetElementById("ps" + std::to_string(win)))
            e->SetProperty("z-index", std::to_string(int(o.size()) + 1));
    gView.activeWin = win;
}

// ---- the pages ----
slps::Page* pageOf(int pane)
{
    return (pane >= 0 && pane < PANES) ? gView.pages[pane].get() : nullptr;
}
void dropPage(int pane)
{
    if (gView.pages[pane])
        gView.pages[pane]->hidden();
    gView.pages[pane].reset();
    gView.pageIds[pane].clear();
    gView.rows[pane].clear();
}
// The page for `pane` showing section `id` (made when the section changed).
void ensurePage(int pane, const std::string& id)
{
    if (gView.pages[pane] && gView.pageIds[pane] == id)
        return;
    dropPage(pane);
    const SLPhotoStudio::SectionDef* def = SLPhotoStudio::findSection(id);
    if (!def)
        def = SLPhotoStudio::pageSection("look");
    if (!def)
        return;
    if (def->isScopes())
        gView.pages[pane] = std::make_unique<SLPhotoStudioScopesPage>();
    else if (def->isEffects())
        gView.pages[pane] = std::make_unique<SLPhotoStudioEffectsPage>();
    else
        gView.pages[pane] = std::make_unique<SLPhotoStudioSectionPage>(*def);
    gView.pageIds[pane] = id;
}
bool paneShown(int pane)
{
    if (pane == 4)
        return gView.wins[SLPhotoStudioView::WIN_SCOPES].shown;
    const SLPhotoStudio* studio = SLPhotoStudio::find();
    if (!studio || !gView.wins[SLPhotoStudioView::WIN_MAIN].shown || pane >= studio->layout())
        return false;
    return true;
}
void act(int pane, const slps::Action& a)
{
    if (slps::Page* page = pageOf(pane))
    {
        page->act(a);
        if (pane < 4)
            if (SLPhotoStudio* studio = SLPhotoStudio::find())
                studio->noteSlotUsed(pane);
    }
    gView.rowsNow = true;
}
const slps::Widget* widgetOf(int pane, int row, int widget)
{
    if (pane < 0 || pane >= PANES || row < 0 || row >= (int)gView.rows[pane].size())
        return nullptr;
    const slps::Row& r = gView.rows[pane][row];
    return (widget >= 0 && widget < (int)r.w.size()) ? &r.w[widget] : nullptr;
}

// ---- the model ----
void refreshWindows()
{
    auto& m = gView.model;
    if (m.wins.size() != SLPhotoStudioView::WIN_COUNT)
    {
        m.wins.assign(SLPhotoStudioView::WIN_COUNT, slpsdoc::VWin());
        for (int i = 0; i < SLPhotoStudioView::WIN_COUNT; ++i)
        {
            m.wins[i].head = "wh-" + std::to_string(i);
            m.wins[i].close = "wc-" + std::to_string(i);
            m.wins[i].grip = "wg-" + std::to_string(i);
            m.wins[i].left = m.wins[i].top = m.wins[i].width = m.wins[i].height = "0dp";
        }
        dirty("wins");
    }
    SLPhotoStudio* studio = SLPhotoStudio::find();
    bool any = false;
    for (int i = 0; i < SLPhotoStudioView::WIN_COUNT; ++i)
    {
        const WinState& w = gView.wins[i];
        slpsdoc::VWin v = m.wins[i];
        v.shown = w.shown;
        v.active = gView.activeWin == i;
        v.folded = w.folded;
        v.left = slpsdoc::dp(w.x);
        v.top = slpsdoc::dp(w.y);
        v.width = slpsdoc::dp(w.w);
        v.height = slpsdoc::dp(w.h);
        if (i == SLPhotoStudioView::WIN_MAIN)
            v.title = studio ? studio->title() : SLPhotoStudio::string("title");
        else if (i >= SLPhotoStudioView::WIN_PANE && i < SLPhotoStudioView::WIN_PANE + 4)
        {
            const SLPhotoStudio::SectionDef* def = studio ? SLPhotoStudio::findSection(studio->slotSection(i - 1)) : nullptr;
            v.title = "Photo Studio: " + (def ? def->mLabel : std::string());
        }
        else if (i == SLPhotoStudioView::WIN_HISTORY)
            v.title = "Photo Studio: History";
        else
            v.title = "Scopes";
        if (!(v.title == m.wins[i].title && v.shown == m.wins[i].shown && v.active == m.wins[i].active && v.folded == m.wins[i].folded &&
              v.left == m.wins[i].left && v.top == m.wins[i].top && v.width == m.wins[i].width && v.height == m.wins[i].height))
        {
            m.wins[i] = v;
            any = true;
        }
    }
    if (any)
        dirty("wins");
}

void refreshTopBar()
{
    SLPhotoStudio* studio = SLPhotoStudio::find();
    if (!studio)
        return;
    auto& m = gView.model;
    const SLPhotoStudio::LooksBar bar = studio->looksBar();
    set(m.looks, bar.label, "looks");
    set(m.canSave, bar.canSave, "canSave");
    set(m.canDelete, bar.canDelete, "canDelete");
    set(m.canRevert, bar.canRevert, "canRevert");
    set(m.canUndo, studio->canUndo(), "canUndo");
    set(m.canRedo, studio->canRedo(), "canRedo");
    set(m.layout, studio->layout(), "layout");
    set(m.findStatus, studio->findStatus(), "findStatus");
}

void refreshPanes()
{
    auto& m = gView.model;
    if (m.panes.size() != PANES)
    {
        m.panes.assign(PANES, slpsdoc::VP());
        for (int i = 0; i < PANES; ++i)
        {
            m.panes[i].slot = i;
            m.panes[i].body = "body-" + std::to_string(i);
            m.panes[i].secId = "sec-" + std::to_string(i);
            m.panes[i].popId = "pop-" + std::to_string(i);
            m.panes[i].putId = "put-" + std::to_string(i);
            m.panes[i].left = m.panes[i].top = m.panes[i].width = m.panes[i].height = "0%";
        }
        dirty("panes");
    }
    SLPhotoStudio* studio = SLPhotoStudio::find();
    const int layout = studio ? studio->layout() : 4;
    const int cols = layout == 1 ? 1 : 2, gridRows = layout == 4 ? 2 : 1;
    bool any = false;
    for (int i = 0; i < PANES; ++i)
    {
        slpsdoc::VP& p = m.panes[i];
        const bool shown = paneShown(i);
        if (!shown)
        {
            if (gView.pages[i])
                dropPage(i);
            // The rows stay in the model: the hidden pane (data-if) costs nothing, and clearing them made RmlUi
            // destroy every row's elements at once -- closing Photo Studio stalled the frame ~2.8 s, logging a
            // data-binding warning for each row widget it re-read on the way out (#1669). A pane shown again is
            // filled anew (dropPage emptied its cached rows), into elements of the same count.
            if (p.shown)
            {
                p.shown = false;
                any = true;
            }
            continue;
        }
        const std::string id = i == 4 ? std::string("scopes") : studio->slotSection(i);
        ensurePage(i, id);
        const SLPhotoStudio::SectionDef* def = SLPhotoStudio::findSection(gView.pageIds[i]);
        const std::string label = def ? def->mLabel : std::string();
        const bool popped = i < 4 && studio && studio->slotPoppedOut(i);
        std::string left = "0%", top = "0%", width = "0%", height = "0%";
        if (i < 4)
        {
            const int c = i % cols, r = i / cols;
            left = slpsdoc::percent(float(c) / cols);
            top = slpsdoc::percent(float(r) / gridRows);
            width = slpsdoc::percent(1.f / cols - (cols > 1 ? 0.004f : 0.f));
            height = slpsdoc::percent(1.f / gridRows - (gridRows > 1 ? 0.006f : 0.f));
        }
        std::vector<slps::Row> rows;
        if (slps::Page* page = pageOf(i))
            page->rows(rows);
        const bool rowsChanged = !(rows == gView.rows[i]);
        if (rowsChanged)
        {
            gView.rows[i] = rows;
            p.rows.clear();
            for (size_t r = 0; r < rows.size(); ++r)
                p.rows.push_back(slpsdoc::toView(i, int(r), rows[r]));
        }
        if (rowsChanged || p.shown != shown || p.popped != popped || p.label != label || p.left != left || p.top != top || p.width != width ||
            p.height != height)
        {
            p.shown = shown;
            p.popped = popped;
            p.label = label;
            p.left = left;
            p.top = top;
            p.width = width;
            p.height = height;
            any = true;
        }
        // the pane out in a window of its own: its window follows
        if (i < 4)
            gView.wins[SLPhotoStudioView::WIN_PANE + i].shown = popped && gView.wins[SLPhotoStudioView::WIN_MAIN].shown;
    }
    if (any)
        dirty("panes");
}

void refreshHistory()
{
    auto& m = gView.model;
    SLPhotoStudio* studio = SLPhotoStudio::find();
    std::vector<slpsdoc::VH> list;
    if (studio && gView.wins[SLPhotoStudioView::WIN_HISTORY].shown)
    {
        const std::vector<SLPhotoStudio::HistoryRow> rows = studio->getHistoryRows();
        const size_t cursor = studio->getHistory().cursor();
        if (gView.historySel < 0 || gView.historySel >= (int)rows.size())
            gView.historySel = rows.empty() ? -1 : int(std::min(cursor, rows.size() - 1));
        for (size_t i = 0; i < rows.size(); ++i)
        {
            slpsdoc::VH h;
            h.id = "hrow-" + std::to_string(i);
            h.what = rows[i].mWhat;
            h.where = rows[i].mWhere;
            h.now = i == cursor ? "(now)" : "";
            h.undone = i > cursor; // steps past the present are undone: grey, as a redo tail reads
            h.selected = int(i) == gView.historySel;
            list.push_back(std::move(h));
        }
    }
    bool same = list.size() == m.history.size();
    for (size_t i = 0; same && i < list.size(); ++i)
        same = list[i].what == m.history[i].what && list[i].where == m.history[i].where && list[i].now == m.history[i].now &&
               list[i].undone == m.history[i].undone && list[i].selected == m.history[i].selected;
    if (!same)
    {
        m.history.swap(list);
        dirty("history");
    }
    set(m.historyEmpty, m.history.empty(), "historyEmpty");
}

// An element by id that is on screen. A pane's rows are built in every window that can hold the pane, and a
// closed window keeps its markup (display: none), so a widget's id can appear twice; GetElementById returns the
// first, often the hidden twin (0x0: the scopes stayed blank, drags read the wrong track).
Rml::Element* shownById(const Rml::String& id)
{
    if (!gView.document || id.empty())
        return nullptr;
    Rml::ElementList same;
    gView.document->QuerySelectorAll(same, "#" + id);
    for (Rml::Element* e : same)
    {
        bool shown = true;
        for (Rml::Element* a = e; a && shown; a = a->GetParentNode())
            shown = a->GetComputedValues().display() != Rml::Style::Display::None;
        if (shown)
            return e;
    }
    return same.empty() ? nullptr : same.front();
}

// A widget box's shown <psplot>. Every box carries two: the wheel's (inside .pswheel) and the plot's
// (the box's own child); data-if hides the other kind's with display: none on it or its parent, and
// the hidden one lays out at 0x0 -- taking the first found left the scopes blank and curves inert.
Rml::Element* shownPlot(Rml::Element* box)
{
    Rml::ElementList plots;
    box->GetElementsByTagName(plots, "psplot");
    for (Rml::Element* e : plots)
    {
        bool shown = true;
        for (Rml::Element* a = e; a && shown; a = a == box ? nullptr : a->GetParentNode())
            shown = a->GetComputedValues().display() != Rml::Style::Display::None;
        if (shown)
            return e;
    }
    return nullptr;
}

// The plots: each pane's plot and wheel widgets get their mesh for the size they were laid out at.
// A plot measured before its rows were laid out (0x0) is retried on the next frame, when the layout has run:
// with a still scene the scopes' data stops changing and no later pass would otherwise draw them.
bool s_plotRetry = false;

void refreshPlots(bool force)
{
    if (!gView.document || gView.density <= 0.f)
        return;
    force = force || s_plotRetry;
    s_plotRetry = false;
    const float dp = gView.context->GetDensityIndependentPixelRatio();
    for (int pane = 0; pane < PANES; ++pane)
    {
        slps::Page* page = pageOf(pane);
        if (!page)
            continue;
        const bool live = page->plotsChanged();
        if (!force && !live)
            continue;
        const auto& rows = gView.rows[pane];
        for (size_t r = 0; r < rows.size(); ++r)
            for (size_t w = 0; w < rows[r].w.size(); ++w)
            {
                const int kind = rows[r].w[w].kind;
                if (kind != slps::W_PLOT && kind != slps::W_WHEEL)
                    continue;
                Rml::Element* box = shownById("w-" + std::to_string(pane) + "-" + std::to_string(r) + "-" + std::to_string(w));
                if (!box)
                    continue;
                auto* plot = dynamic_cast<slps::PlotElement*>(shownPlot(box));
                if (!plot)
                    continue;
                const float wDp = plot->GetClientWidth() / dp, hDp = plot->GetClientHeight() / dp;
                slps::Mesh mesh;
                const bool drawn = wDp > 2.f && hDp > 2.f && page->plot(int(r), int(w), wDp, hDp, mesh);
                // #1669 diagnostic (scopes stay blank in the viewer): each plot's size and mesh, every 10 s at most
                static F64 s_plotLogAt = 0.0;
                static int s_plotLogs = 0;
                if (force && (now() >= s_plotLogAt || s_plotLogs < 8))
                {
                    if (now() >= s_plotLogAt)
                    {
                        s_plotLogAt = now() + 10.0;
                        s_plotLogs = 0;
                    }
                    ++s_plotLogs;
                    LL_INFOS("PhotoStudio") << "plot pane " << pane << " row " << r << " widget " << w << " kind " << kind << " size " << wDp
                                            << "x" << hDp << " dp, drawn " << drawn << ", vertices " << mesh.vertices.size() << ", indices "
                                            << mesh.indices.size() << ", scope samples " << gPipeline.getScopeData().getSampleCount()
                                            << ", capture " << LLPipeline::sScopeCapture << LL_ENDL;
                    if (!drawn && s_plotLogs <= 2)
                    {
                        // #1669 diagnostic: the 0x0 plot's chain up to the document (which ancestor collapses or hides it)
                        Rml::ElementList same;
                        gView.document->QuerySelectorAll(same, "#" + box->GetId());
                        Rml::ElementList all;
                        box->GetElementsByTagName(all, "psplot");
                        LL_INFOS("PhotoStudio") << "plot chain: " << same.size() << " element(s) with id " << box->GetId() << ", "
                                                << all.size() << " psplot(s) in the box, chosen " << (plot ? "yes" : "none") << LL_ENDL;
                        for (Rml::Element* a = plot ? static_cast<Rml::Element*>(plot) : box; a; a = a->GetParentNode())
                        {
                            const Rml::ComputedValues& c = a->GetComputedValues();
                            const Rml::Vector2f at = a->GetAbsoluteOffset(Rml::BoxArea::Border);
                            const Rml::Vector2f sz = a->GetBox().GetSize(Rml::BoxArea::Border);
                            LL_INFOS("PhotoStudio") << "  " << a->GetTagName() << "." << a->GetClassNames() << " id=" << a->GetId() << " at "
                                                    << at.x << "," << at.y << " size " << sz.x << "x" << sz.y << " display " << int(c.display())
                                                    << " visible " << a->IsVisible(false) << " children " << a->GetNumChildren()
                                                    << " h " << a->GetAttribute<Rml::String>("style", "") << LL_ENDL;
                        }
                    }
                }
                if (!drawn && kind == slps::W_PLOT)
                    s_plotRetry = true;
                if (drawn && plot->setMesh(std::move(mesh)))
                    markChanged();
            }
    }
}

void refresh(bool rowsNow)
{
    if (gView.closeStudio)
    {
        // Asked by an input (its close button, the command): done here, never inside a page's own act().
        gView.closeStudio = false;
        SLPhotoStudio::close();
    }
    refreshWindows();
    const F64 t = now();
    if (rowsNow || gView.rowsNow || t >= gView.nextRows)
    {
        gView.nextRows = t + ROWS_PERIOD;
        gView.rowsNow = false;
        refreshTopBar();
        refreshPanes();
        refreshHistory();
        refreshWindows();
        refreshPlots(true);
    }
    else
        refreshPlots(false);
}

// ---- the popups ----
void closeList()
{
    gView.listFor = ListFor::None;
    set(gView.model.listShown, false, "listShown");
}
void openList(ListFor what, const std::vector<std::string>& items, int chosen, const std::vector<bool>& checked, Rml::Element* under, float atX = -1.f,
              float atY = -1.f)
{
    const float dp = gView.context->GetDensityIndependentPixelRatio();
    auto& m = gView.model;
    m.list.clear();
    for (size_t i = 0; i < items.size(); ++i)
    {
        slpsdoc::VL l;
        l.id = "li-" + std::to_string(i);
        l.label = items[i];
        l.chosen = int(i) == chosen;
        l.checked = i < checked.size() && checked[i];
        m.list.push_back(l);
    }
    float x = atX, y = atY, width = 180.f;
    if (under)
    {
        x = under->GetAbsoluteLeft() / dp;
        y = (under->GetAbsoluteTop() + under->GetOffsetHeight()) / dp + 2.f;
        width = std::max(160.f, under->GetOffsetWidth() / dp);
    }
    const float height = std::min(420.f, 22.f * items.size() + 10.f);
    if (y + height > gView.screenH)
        y = std::max(0.f, (under ? under->GetAbsoluteTop() / dp : y) - height - 2.f);
    x = llclamp(x, 0.f, std::max(0.f, gView.screenW - width));
    m.listLeft = slpsdoc::dp(x);
    m.listTop = slpsdoc::dp(y);
    m.listWidth = slpsdoc::dp(width);
    m.listShown = true;
    gView.listFor = what;
    dirty("list");
    dirty("listShown");
    dirty("listLeft");
    dirty("listTop");
    dirty("listWidth");
}
void closeColour()
{
    gView.colourPane = -1;
    set(gView.model.colourShown, false, "colourShown");
}
void refreshColour()
{
    const slps::Widget* w = widgetOf(gView.colourPane, gView.colourRow, gView.colourWidget);
    if (!w || w->kind != slps::W_SWATCH)
    {
        closeColour();
        return;
    }
    unsigned r = 0, g = 0, b = 0;
    std::sscanf(w->colour.c_str(), "#%02x%02x%02x", &r, &g, &b);
    auto& m = gView.model;
    set(m.colSwatch, w->colour.empty() ? std::string("#000000") : w->colour, "colSwatch");
    set(m.colR, slpsdoc::percent(r / 255.f), "colR");
    set(m.colG, slpsdoc::percent(g / 255.f), "colG");
    set(m.colB, slpsdoc::percent(b / 255.f), "colB");
    set(m.colRv, llformat("%.2f", r / 255.f), "colRv");
    set(m.colGv, llformat("%.2f", g / 255.f), "colGv");
    set(m.colBv, llformat("%.2f", b / 255.f), "colBv");
}
void openColour(int pane, int row, int widget, Rml::Element* under)
{
    const float dp = gView.context->GetDensityIndependentPixelRatio();
    gView.colourPane = pane;
    gView.colourRow = row;
    gView.colourWidget = widget;
    float x = under->GetAbsoluteLeft() / dp, y = (under->GetAbsoluteTop() + under->GetOffsetHeight()) / dp + 2.f;
    x = llclamp(x, 0.f, std::max(0.f, gView.screenW - 250.f));
    if (y + 110.f > gView.screenH)
        y = std::max(0.f, under->GetAbsoluteTop() / dp - 112.f);
    gView.model.colLeft = slpsdoc::dp(x);
    gView.model.colTop = slpsdoc::dp(y);
    gView.model.colourShown = true;
    dirty("colLeft");
    dirty("colTop");
    dirty("colourShown");
    refreshColour();
}

Rml::ElementFormControl* editor()
{
    return gView.document ? dynamic_cast<Rml::ElementFormControl*>(gView.document->GetElementById("psedit")) : nullptr;
}
Rml::ElementFormControl* findField()
{
    return gView.document ? dynamic_cast<Rml::ElementFormControl*>(gView.document->GetElementById("psfind")) : nullptr;
}
void takeKeyboard();
void endEdit(bool commit, bool submit)
{
    if (gView.editPane < 0)
        return;
    Rml::ElementFormControl* field = editor();
    const std::string text = field ? field->GetValue() : std::string();
    const int pane = gView.editPane, row = gView.editRow, widget = gView.editWidget, part = gView.editPart;
    gView.editPane = -1;
    set(gView.model.editShown, false, "editShown");
    if (field)
        field->Blur();
    if (commit)
    {
        slps::Action a;
        a.act = slps::A_TEXT;
        a.row = row;
        a.widget = widget;
        a.part = part;
        a.text = text;
        a.submit = submit;
        act(pane, a);
    }
}
void beginEdit(int pane, int row, int widget, int part, Rml::Element* over, const std::string& text, bool field)
{
    endEdit(true, false);
    Rml::ElementFormControl* input = editor();
    const float dp = gView.context->GetDensityIndependentPixelRatio();
    gView.editPane = pane;
    gView.editRow = row;
    gView.editWidget = widget;
    gView.editPart = part;
    gView.editField = field;
    auto& m = gView.model;
    m.editLeft = slpsdoc::dp(over->GetAbsoluteLeft() / dp);
    m.editTop = slpsdoc::dp(over->GetAbsoluteTop() / dp + (over->GetOffsetHeight() / dp - 22.f) * 0.5f);
    m.editWidth = slpsdoc::dp(std::max(60.f, over->GetOffsetWidth() / dp));
    m.editShown = true;
    dirty("editLeft");
    dirty("editTop");
    dirty("editWidth");
    dirty("editShown");
    gView.context->Update(); // the field exists now
    input = editor();
    if (input)
    {
        input->SetValue(text);
        input->Focus();
    }
    takeKeyboard();
}

// ---- input ----
bool refuses()
{
    // Over a classic menu or modal dialog (drawn above the layer), with the interface hidden, or under a full-screen
    // mode (camera mode, Video Studio): the pointer is theirs.
    if (!gView.shown || !gView.context || !gView.document)
        return true;
    if (gMenuHolder && gMenuHolder->hasVisibleMenu())
        return true;
    if (LLModalDialog::anyShown())
        return true;
    if (SSCameraMode::active() || SLVideoStudio::active())
        return true;
    if (LLStartUp::getStartupState() >= STATE_STARTED && !gPipeline.hasRenderDebugFeatureMask(LLPipeline::RENDER_DEBUG_FEATURE_UI))
        return true;
    return false;
}
bool toRml(S32 x, S32 y, MASK mask)
{
    View& v = gView;
    if (refuses() || v.density <= 0.f)
        return false;
    if (x != v.lastX || y != v.lastY)
    {
        v.lastX = x;
        v.lastY = y;
        const S32 rootH = LLUI::getInstance()->getRootView()->getRect().getHeight();
        v.context->ProcessMouseMove(int(float(x) * v.density), int(float(rootH - y) * v.density), rmlModifiers(mask));
    }
    Rml::Element* hover = v.context->GetHoverElement();
    if (hover != v.lastHover)
    {
        v.lastHover = hover;
        markChanged();
    }
    return hover && hover != v.document && hover->GetOwnerDocument() == v.document;
}
// The pointer in dp from the screen's top left.
void pointerDp(float& x, float& y)
{
    const LLCoordGL mouse = gViewerWindow ? gViewerWindow->getCurrentMouse() : LLCoordGL(0, 0);
    const S32 rootH = LLUI::getInstance()->getRootView()->getRect().getHeight();
    const float k = gView.density / std::max(0.01f, gView.context->GetDensityIndependentPixelRatio());
    x = float(mouse.mX) * k;
    y = float(rootH - mouse.mY) * k;
}
float fractionAt(Rml::Element* track)
{
    if (!track)
        return -1.f;
    float x, y;
    pointerDp(x, y);
    const float dp = gView.context->GetDensityIndependentPixelRatio();
    const float left = track->GetAbsoluteLeft() / dp, width = track->GetClientWidth() / dp;
    return width > 0.f ? llclamp((x - left) / width, 0.f, 1.f) : -1.f;
}
void pointerAction(int phase)
{
    Rml::Element* plot = shownById(gView.dragElement);
    if (!plot)
        return;
    Rml::Element* p = shownPlot(plot);
    if (!p)
        p = plot;
    float x, y;
    pointerDp(x, y);
    const float dp = gView.context->GetDensityIndependentPixelRatio();
    const float left = p->GetAbsoluteLeft() / dp, top = p->GetAbsoluteTop() / dp;
    const float w = p->GetClientWidth() / dp, h = p->GetClientHeight() / dp;
    if (w <= 0.f || h <= 0.f)
        return;
    slps::Action a;
    a.act = slps::A_POINTER;
    a.row = gView.dragRow;
    a.widget = gView.dragWidget;
    a.part = gView.dragPart;
    a.x = (x - left) / w;
    a.y = (y - top) / h;
    a.wDp = w;
    a.hDp = h;
    a.phase = phase;
    act(gView.dragPane, a);
}
void followDrag()
{
    View& v = gView;
    if (v.drag == Drag::None || !v.document)
        return;
    float x, y;
    pointerDp(x, y);
    switch (v.drag)
    {
        case Drag::Move:
        {
            WinState& w = v.wins[v.dragWin];
            w.x = v.dragFrom.x + (x - v.grabX);
            w.y = v.dragFrom.y + (y - v.grabY);
            clampWin(v.dragWin);
            break;
        }
        case Drag::Resize:
        {
            WinState& w = v.wins[v.dragWin];
            w.w = v.dragFrom.w + (x - v.grabX);
            w.h = v.dragFrom.h + (y - v.grabY);
            clampWin(v.dragWin);
            break;
        }
        case Drag::Slider:
        {
            Rml::Element* box = shownById(v.dragElement);
            Rml::Element* track = nullptr;
            if (box)
            {
                Rml::ElementList tracks;
                box->GetElementsByClassName(tracks, v.dragPart == slps::P_MASTER ? "pm" : "pt");
                track = tracks.empty() ? nullptr : tracks.front();
            }
            const float fraction = fractionAt(track);
            if (fraction >= 0.f)
            {
                slps::Action a;
                a.act = slps::A_FRACTION;
                a.row = v.dragRow;
                a.widget = v.dragWidget;
                a.part = v.dragPart;
                a.fraction = fraction;
                a.dragging = true;
                act(v.dragPane, a);
            }
            break;
        }
        case Drag::Plot:
            pointerAction(slps::PH_MOVE);
            break;
        case Drag::Colour:
        {
            const float fraction = fractionAt(shownById(v.dragElement));
            if (fraction >= 0.f)
            {
                slps::Action a;
                a.act = slps::A_FRACTION;
                a.row = v.colourRow;
                a.widget = v.colourWidget;
                a.part = v.dragPart;
                a.fraction = fraction;
                a.dragging = true;
                act(v.colourPane, a);
            }
            break;
        }
        default:
            break;
    }
    markChanged();
}
void endDrag()
{
    View& v = gView;
    if (v.drag == Drag::Slider || v.drag == Drag::Colour)
    {
        followDrag();
        // the last value, not dragging any more (the lens dirt plate rebuilds now)
        slps::Action a;
        a.act = slps::A_FRACTION;
        Rml::Element* box = v.document ? shownById(v.dragElement) : nullptr;
        Rml::Element* track = box;
        if (box && v.drag == Drag::Slider)
        {
            Rml::ElementList tracks;
            box->GetElementsByClassName(tracks, v.dragPart == slps::P_MASTER ? "pm" : "pt");
            track = tracks.empty() ? nullptr : tracks.front();
        }
        const float fraction = fractionAt(track);
        if (fraction >= 0.f)
        {
            a.row = v.drag == Drag::Colour ? v.colourRow : v.dragRow;
            a.widget = v.drag == Drag::Colour ? v.colourWidget : v.dragWidget;
            a.part = v.dragPart;
            a.fraction = fraction;
            a.dragging = false;
            act(v.drag == Drag::Colour ? v.colourPane : v.dragPane, a);
        }
    }
    else if (v.drag == Drag::Plot)
        pointerAction(slps::PH_UP);
    else if (v.drag == Drag::Move || v.drag == Drag::Resize)
        saveRect(v.dragWin);
    v.drag = Drag::None;
    gFocusMgr.setMouseCapture(nullptr);
}
int windowOf(Rml::Element* e)
{
    for (; e && e != gView.document; e = e->GetParentNode())
    {
        const std::string& id = e->GetId();
        if (id.size() == 3 && id[0] == 'p' && id[1] == 's' && id[2] >= '0' && id[2] <= '6')
            return id[2] - '0';
    }
    return -1;
}
void studioKey(SLPhotoStudio::Key k);

void press(Rml::Element* hover, MASK mask, bool doubleClick)
{
    View& v = gView;
    const int win = windowOf(hover);
    if (win >= 0)
        raiseWin(win);
    const Hit h = hitAt(hover);
    const std::string& id = h.id;
    SLPhotoStudio* studio = SLPhotoStudio::find();
    // a press outside the popups closes them (and the value editor commits)
    if (!startsWith(id, "li-") && v.listFor != ListFor::None)
        closeList();
    if (!startsWith(id, "ct-") && v.colourPane >= 0 && !(startsWith(id, "w-") && h.element && h.element->IsClassSet("k6")))
        closeColour();
    if (id != "psedit" && v.editPane >= 0)
        endEdit(true, false);
    v.findFocused = id == "psfind";
    if (id == "psfind" || id == "psedit")
    {
        v.context->ProcessMouseButtonDown(0, rmlModifiers(mask));
        takeKeyboard();
        return;
    }
    // frames
    int n[4] = { 0, 0, 0, 0 };
    if (startsWith(id, "wh-"))
    {
        numbers(id, 3, n, 1);
        if (doubleClick)
        {
            v.wins[n[0]].folded = !v.wins[n[0]].folded; // a double click on the header folds it (as the kit's windows)
            clampWin(n[0]);
            return;
        }
        float x, y;
        pointerDp(x, y);
        v.drag = Drag::Move;
        v.dragWin = n[0];
        v.dragFrom = v.wins[n[0]];
        v.grabX = x;
        v.grabY = y;
        return;
    }
    if (startsWith(id, "wg-"))
    {
        numbers(id, 3, n, 1);
        float x, y;
        pointerDp(x, y);
        v.drag = Drag::Resize;
        v.dragWin = n[0];
        v.dragFrom = v.wins[n[0]];
        v.grabX = x;
        v.grabY = y;
        return;
    }
    if (startsWith(id, "wc-"))
    {
        numbers(id, 3, n, 1);
        SLPhotoStudioView::hideWindow(n[0]);
        return;
    }
    // the top bar
    if (studio)
    {
        if (id == "looks")
        {
            const SLPhotoStudio::LooksBar bar = studio->looksBar();
            openList(ListFor::Looks, bar.names, bar.chosen, {}, h.element);
            return;
        }
        if (id == "lsave" && v.model.canSave) { studio->lookSave(); v.rowsNow = true; return; }
        if (id == "lsaveas") { studio->lookSaveAs(); return; }
        if (id == "ldel" && v.model.canDelete) { studio->lookDelete(); return; }
        if (id == "lrev" && v.model.canRevert) { studio->lookRevert(); v.rowsNow = true; return; }
        if (id == "undo") { studio->undo(); v.rowsNow = true; return; }
        if (id == "redo") { studio->redo(); v.rowsNow = true; return; }
        if (id == "hist") { SLPhotoStudio::showHistory(); return; }
        if (startsWith(id, "lay-"))
        {
            studio->setLayout(std::atoi(id.c_str() + 4));
            clampWin(SLPhotoStudioView::WIN_MAIN);
            v.rowsNow = true;
            return;
        }
        if (startsWith(id, "sec-"))
        {
            numbers(id, 4, n, 1);
            std::vector<std::string> labels;
            int chosen = -1;
            for (const SLPhotoStudio::SectionDef& def : SLPhotoStudio::sections())
            {
                if (def.mId == studio->slotSection(n[0]))
                    chosen = int(labels.size());
                labels.push_back(def.mLabel);
            }
            v.listPane = n[0];
            openList(ListFor::Section, labels, chosen, {}, h.element);
            return;
        }
        if (startsWith(id, "pop-"))
        {
            numbers(id, 4, n, 1);
            if (studio->slotPoppedOut(n[0]))
                studio->putBack(n[0]);
            else
            {
                studio->popOut(n[0]);
                WinState& w = v.wins[SLPhotoStudioView::WIN_PANE + n[0]];
                if (!w.placed)
                    loadRect(SLPhotoStudioView::WIN_PANE + n[0]);
                raiseWin(SLPhotoStudioView::WIN_PANE + n[0]);
            }
            v.rowsNow = true;
            return;
        }
        if (startsWith(id, "put-"))
        {
            numbers(id, 4, n, 1);
            studio->putBack(n[0]);
            v.rowsNow = true;
            return;
        }
        if (startsWith(id, "hrow-"))
        {
            numbers(id, 5, n, 1);
            v.historySel = n[0];
            if (doubleClick)
                studio->goToHistory(size_t(n[0]));
            v.rowsNow = true;
            return;
        }
        if (id == "hgo")
        {
            if (v.historySel >= 0)
                studio->goToHistory(size_t(v.historySel));
            v.rowsNow = true;
            return;
        }
    }
    // the popups
    if (startsWith(id, "li-"))
    {
        numbers(id, 3, n, 1);
        const ListFor what = v.listFor;
        const int pane = v.listPane, row = v.listRow, widget = v.listWidget;
        closeList();
        if (what == ListFor::Looks && studio)
        {
            const SLPhotoStudio::LooksBar bar = studio->looksBar();
            if (n[0] >= 0 && n[0] < (int)bar.names.size())
                studio->lookSelected(bar.names[n[0]]);
        }
        else if (what == ListFor::Section && studio)
        {
            const auto& defs = SLPhotoStudio::sections();
            if (n[0] >= 0 && n[0] < (int)defs.size())
            {
                studio->setSlotSection(pane, defs[n[0]].mId);
                studio->noteSlotUsed(pane);
            }
        }
        else if (what == ListFor::Widget || what == ListFor::Context)
        {
            slps::Action a;
            a.act = slps::A_CHOOSE;
            a.row = row;
            a.widget = widget;
            a.index = n[0];
            a.part = what == ListFor::Context ? slps::P_MENU : slps::P_NONE;
            act(pane, a);
        }
        v.rowsNow = true;
        return;
    }
    if (startsWith(id, "ct-"))
    {
        v.drag = Drag::Colour;
        v.dragElement = id;
        v.dragPart = slps::P_R + std::atoi(id.c_str() + 3);
        followDrag();
        return;
    }
    // a row's header, a list row
    if (startsWith(id, "r-"))
    {
        numbers(id, 2, n, 2);
        slps::Action a;
        a.act = slps::A_PRESS;
        a.row = n[1];
        a.widget = -1;
        act(n[0], a);
        return;
    }
    // a widget
    if (!startsWith(id, "w-") || numbers(id, 2, n, 3) < 3)
        return;
    const int pane = n[0], row = n[1], widget = n[2];
    const slps::Widget* w = widgetOf(pane, row, widget);
    if (!w || !w->enabled)
        return;
    slps::Action a;
    a.row = row;
    a.widget = widget;
    switch (w->kind)
    {
        case slps::W_SLIDER:
            if (h.value && w->editable)
            {
                // the value's own box
                Rml::ElementList values;
                h.element->GetElementsByClassName(values, "pv");
                beginEdit(pane, row, widget, slps::P_NONE, values.empty() ? h.element : values.front(), w->value, false);
                return;
            }
            v.drag = Drag::Slider;
            v.dragPane = pane;
            v.dragRow = row;
            v.dragWidget = widget;
            v.dragPart = slps::P_NONE;
            v.dragElement = id;
            followDrag();
            return;
        case slps::W_SPINNER:
            if (h.up || h.down)
            {
                a.act = slps::A_STEP;
                a.step = h.up ? 1 : -1;
                act(pane, a);
                return;
            }
            {
                Rml::ElementList values;
                h.element->GetElementsByClassName(values, "pv");
                beginEdit(pane, row, widget, slps::P_NONE, values.empty() ? h.element : values.front(), w->value, false);
            }
            return;
        case slps::W_CHECK:
        case slps::W_BUTTON:
            a.act = slps::A_PRESS;
            act(pane, a);
            return;
        case slps::W_COMBO:
        case slps::W_MENU:
            if (w->kind == slps::W_COMBO && w->editable && !h.chevron)
            {
                beginEdit(pane, row, widget, slps::P_NONE, h.element, w->value, false);
                return;
            }
            // the classic combo re-read its list as it opened: a press tells the page first
            a.act = slps::A_PRESS;
            act(pane, a);
            v.listPane = pane;
            v.listRow = row;
            v.listWidget = widget;
            openList(ListFor::Widget, w->items, w->chosen, {}, h.element);
            return;
        case slps::W_SWATCH:
            openColour(pane, row, widget, h.element);
            return;
        case slps::W_FIELD:
            beginEdit(pane, row, widget, slps::P_NONE, h.element, w->value, true);
            return;
        case slps::W_WHEEL:
            if (h.part == slps::P_MENU + 100)
            {
                a.act = slps::A_RESET;
                act(pane, a);
                return;
            }
            if (h.part == slps::P_MASTER)
            {
                v.drag = Drag::Slider;
                v.dragPane = pane;
                v.dragRow = row;
                v.dragWidget = widget;
                v.dragPart = slps::P_MASTER;
                v.dragElement = id;
                followDrag();
                return;
            }
            if (h.part >= slps::P_R && h.part <= slps::P_B)
            {
                Rml::ElementList fields;
                h.element->GetElementsByClassName(fields, "pc" + std::to_string(h.part - slps::P_R));
                const size_t c = size_t(h.part - slps::P_R);
                beginEdit(pane, row, widget, h.part, fields.empty() ? h.element : fields.front(), c < w->fields.size() ? w->fields[c] : std::string(), false);
                return;
            }
            if (h.part != slps::P_FACE)
                return;
            [[fallthrough]];
        case slps::W_PLOT:
            v.dragPane = pane;
            v.dragRow = row;
            v.dragWidget = widget;
            v.dragPart = w->kind == slps::W_WHEEL ? slps::P_FACE : slps::P_NONE;
            v.dragElement = id;
            if (doubleClick)
            {
                pointerAction(slps::PH_DOUBLE);
                return;
            }
            v.drag = Drag::Plot;
            pointerAction(slps::PH_DOWN);
            return;
        default:
            return;
    }
}

void rightPress(Rml::Element* hover)
{
    View& v = gView;
    const Hit h = hitAt(hover);
    int n[3] = { 0, 0, 0 };
    if (!startsWith(h.id, "w-") || numbers(h.id, 2, n, 3) < 3)
        return;
    const slps::Widget* w = widgetOf(n[0], n[1], n[2]);
    if (!w || w->kind != slps::W_PLOT)
        return;
    v.dragPane = n[0];
    v.dragRow = n[1];
    v.dragWidget = n[2];
    v.dragPart = slps::P_NONE;
    v.dragElement = h.id;
    pointerAction(slps::PH_RIGHT);
    slps::Page::Menu menu;
    if (slps::Page* page = pageOf(n[0]); page && page->contextMenu(menu) && !menu.items.empty())
    {
        float x, y;
        pointerDp(x, y);
        v.listPane = n[0];
        v.listRow = n[1];
        v.listWidget = n[2];
        openList(ListFor::Context, menu.items, -1, menu.checked, nullptr, x, y);
    }
}

void studioKey(SLPhotoStudio::Key k)
{
    View& v = gView;
    if (k == SLPhotoStudio::Key::Find)
    {
        // Ctrl+F: the window comes up and Find takes the keyboard, its text selected
        v.wins[SLPhotoStudioView::WIN_MAIN].folded = false;
        raiseWin(SLPhotoStudioView::WIN_MAIN);
        if (Rml::ElementFormControl* f = findField())
        {
            f->Focus();
            if (auto* input = dynamic_cast<Rml::ElementFormControlInput*>(f))
                input->Select();
            v.findFocused = true;
            takeKeyboard();
        }
        return;
    }
    if (k >= SLPhotoStudio::Key::Slot1 && k <= SLPhotoStudio::Key::Slot4)
    {
        // Ctrl+1..4: that panel's section list (in its window when it is out)
        const int slot = int(k) - int(SLPhotoStudio::Key::Slot1);
        SLPhotoStudio* studio = SLPhotoStudio::find();
        if (!studio || !v.document)
            return;
        if (studio->slotPoppedOut(slot))
            raiseWin(SLPhotoStudioView::WIN_PANE + slot);
        Rml::Element* combo = nullptr;
        Rml::ElementList found;
        const std::string want = "sec-" + std::to_string(slot);
        // the grid's and the window's lists share the id; the one shown
        v.document->QuerySelectorAll(found, "[id=" + want + "]");
        for (Rml::Element* e : found)
            if (e->IsVisible(true))
                combo = e;
        std::vector<std::string> labels;
        int chosen = -1;
        for (const SLPhotoStudio::SectionDef& def : SLPhotoStudio::sections())
        {
            if (def.mId == studio->slotSection(slot))
                chosen = int(labels.size());
            labels.push_back(def.mLabel);
        }
        v.listPane = slot;
        openList(ListFor::Section, labels, chosen, {}, combo);
    }
}

Rml::Input::KeyIdentifier rmlKey(KEY key)
{
    switch (key)
    {
        case KEY_BACKSPACE: return Rml::Input::KI_BACK;
        case KEY_DELETE: return Rml::Input::KI_DELETE;
        case KEY_LEFT: return Rml::Input::KI_LEFT;
        case KEY_RIGHT: return Rml::Input::KI_RIGHT;
        case KEY_HOME: return Rml::Input::KI_HOME;
        case KEY_END: return Rml::Input::KI_END;
        case KEY_RETURN: return Rml::Input::KI_RETURN;
        case KEY_ESCAPE: return Rml::Input::KI_ESCAPE;
        case KEY_TAB: return Rml::Input::KI_TAB;
        default: break;
    }
    if (key >= 'A' && key <= 'Z')
        return Rml::Input::KeyIdentifier(Rml::Input::KI_A + (key - 'A'));
    return Rml::Input::KI_UNKNOWN;
}

// The root view's front child: the pointer reaches Photo Studio's windows first, and the keyboard while one of its
// fields types or its window is the active one.
class InputView final : public LLView
{
public:
    InputView(const LLView::Params& p) : LLView(p) {}

    bool typing() const { return gView.editPane >= 0 || gView.findFocused; }

    bool handleHover(S32 x, S32 y, MASK mask) override
    {
        if (gView.drag != Drag::None)
        {
            toRml(x, y, mask);
            followDrag();
            if (gView.drag == Drag::Resize)
                getWindow()->setCursor(UI_CURSOR_SIZENWSE);   // the grip's cursor holds while it is dragged
            return true;
        }
        const bool over = toRml(x, y, mask);
        if (over)
            getWindow()->setCursor(ssRmlUiCursorType());
        return over;
    }
    bool handleMouseDown(S32 x, S32 y, MASK mask) override
    {
        if (!toRml(x, y, mask))
        {
            // the world or a classic floater: Photo Studio is not the active window any more
            if (gView.activeWin >= 0)
            {
                gView.activeWin = -1;
                markChanged();
            }
            if (gView.editPane >= 0)
                endEdit(true, false);
            gView.findFocused = false;
            closeList();
            closeColour();
            return false;
        }
        gView.pressed = true;
        press(gView.context->GetHoverElement(), mask, false);
        if (gView.drag != Drag::None)
            gFocusMgr.setMouseCapture(this);
        if (!typing() && gFocusMgr.getKeyboardFocus() == this)
            gFocusMgr.setKeyboardFocus(nullptr);
        if (!typing() && gView.activeWin >= 0)
            gFocusMgr.setKeyboardFocus(this); // the active window's keys (undo, Find, Ctrl+1..4)
        gView.rowsNow = true;
        markChanged();
        return true;
    }
    bool handleDoubleClick(S32 x, S32 y, MASK mask) override
    {
        if (!toRml(x, y, mask))
            return false;
        press(gView.context->GetHoverElement(), mask, true);
        gView.rowsNow = true;
        markChanged();
        return true;
    }
    bool handleMouseUp(S32 x, S32 y, MASK mask) override
    {
        if (gView.drag != Drag::None)
        {
            toRml(x, y, mask);
            endDrag();
            gView.pressed = false;
            gView.rowsNow = true;
            markChanged();
            return true;
        }
        if (!gView.pressed)
            return false;
        gView.pressed = false;
        if (gView.context)
            gView.context->ProcessMouseButtonUp(0, rmlModifiers(mask));
        markChanged();
        return true;
    }
    bool handleRightMouseDown(S32 x, S32 y, MASK mask) override
    {
        if (!toRml(x, y, mask))
            return false;
        gView.rightPressed = true;
        rightPress(gView.context->GetHoverElement());
        gView.rowsNow = true;
        markChanged();
        return true;
    }
    bool handleRightMouseUp(S32 x, S32 y, MASK mask) override
    {
        if (!gView.rightPressed)
            return false;
        gView.rightPressed = false;
        return true;
    }
    bool handleScrollWheel(S32 x, S32 y, S32 clicks) override
    {
        if (!toRml(x, y, MASK_NONE))
            return false;
        gView.context->ProcessMouseWheel(float(clicks), 0);
        markChanged();
        return true; // never the camera through a window
    }
    bool handleToolTip(S32 x, S32 y, MASK mask) override
    {
        return toRml(x, y, mask); // no world tooltip through a window (its own tooltip is the document's)
    }
    bool handleKeyHere(KEY key, MASK mask) override
    {
        View& v = gView;
        if (!v.context || refuses())
            return false;
        if (typing())
        {
            if (key == KEY_ESCAPE)
            {
                // the first Esc leaves the field (the value as it was), the second lets the window go
                if (v.editPane >= 0)
                    endEdit(false, false);
                else if (Rml::ElementFormControl* f = findField())
                    f->Blur();
                v.findFocused = false;
                markChanged();
                return true;
            }
            if (key == KEY_RETURN)
            {
                if (v.editPane >= 0)
                    endEdit(true, true);
                else if (Rml::ElementFormControl* f = findField())
                {
                    if (SLPhotoStudio* studio = SLPhotoStudio::find())
                    {
                        const SLPhotoStudio::FindTarget target = studio->runFind(f->GetValue());
                        if (target.found)
                        {
                            // the panel shows the section now (its page is made at the next refresh): reveal after it
                            v.rowsNow = true;
                            refresh(true);
                            if (slps::Page* page = pageOf(target.slot))
                            {
                                const int row = page->reveal(target.section, target.key);
                                v.revealPane = target.slot;
                                v.revealRow = row;
                                v.rowsNow = true;
                            }
                            if (studio->slotPoppedOut(target.slot))
                                raiseWin(SLPhotoStudioView::WIN_PANE + target.slot);
                        }
                    }
                }
                markChanged();
                return true;
            }
            // (a field keeps its own keys, Ctrl+Z included, as the classic line editors did)
            v.context->ProcessKeyDown(rmlKey(key), rmlModifiers(mask));
            if (v.editPane >= 0 && v.editField)
            {
                // a text field: each change goes to the page as it is typed
                if (Rml::ElementFormControl* input = editor())
                {
                    slps::Action a;
                    a.act = slps::A_TEXT;
                    a.row = v.editRow;
                    a.widget = v.editWidget;
                    a.text = input->GetValue();
                    act(v.editPane, a);
                }
            }
            markChanged();
            return true;
        }
        if (v.activeWin < 0)
            return false;
        if (key == KEY_ESCAPE && mask == MASK_NONE)
        {
            // Esc lets the active window go (it never closes it)
            if (v.listFor != ListFor::None || v.colourPane >= 0)
            {
                closeList();
                closeColour();
            }
            else
            {
                v.activeWin = -1;
                gFocusMgr.setKeyboardFocus(nullptr);
            }
            markChanged();
            return true;
        }
        if (SLPhotoStudio* studio = SLPhotoStudio::find())
        {
            const SLPhotoStudio::Key k = studio->handleKey(key, mask);
            if (k == SLPhotoStudio::Key::None)
                return false;
            if (k != SLPhotoStudio::Key::Handled)
                studioKey(k);
            v.rowsNow = true;
            markChanged();
            return true;
        }
        return false;
    }
    bool handleUnicodeCharHere(llwchar uni_char) override
    {
        View& v = gView;
        if (!v.context || !typing() || uni_char < 0x20 || uni_char == 0x7f)
            return false;
        v.context->ProcessTextInput(wstring_to_utf8str(LLWString(1, uni_char)));
        if (v.editPane >= 0 && v.editField)
            if (Rml::ElementFormControl* input = editor())
            {
                slps::Action a;
                a.act = slps::A_TEXT;
                a.row = v.editRow;
                a.widget = v.editWidget;
                a.text = input->GetValue();
                act(v.editPane, a);
            }
        markChanged();
        return true;
    }
    void onFocusLost() override
    {
        // a classic view took the keyboard: the field stops typing (its value kept)
        if (gView.editPane >= 0)
            endEdit(true, false);
        if (gView.findFocused)
            if (Rml::ElementFormControl* f = findField())
                f->Blur();
        gView.findFocused = false;
        LLView::onFocusLost();
    }
};

void takeKeyboard()
{
    if (gInput)
        gFocusMgr.setKeyboardFocus(gInput);
}

void ensureInputView()
{
    if (gInput)
        return;
    LLView* root = LLUI::getInstance()->getRootView();
    if (!root)
        return;
    LLView::Params p;
    p.name = "photo_studio_input";
    p.rect = root->getLocalRect();
    p.follows.flags = FOLLOWS_ALL;
    p.mouse_opaque = false;
    gInput = new (std::nothrow) InputView(p);
    if (gInput)
        root->addChild(gInput); // front: the first to see the mouse
}

void showTip()
{
    View& v = gView;
    if (v.drag != Drag::None || !v.lastHover || v.listFor != ListFor::None)
    {
        set(v.model.tipShown, false, "tipShown");
        v.tipFor.clear();
        return;
    }
    const Hit h = hitAt(v.lastHover);
    std::string tip;
    int n[3] = { 0, 0, 0 };
    if (startsWith(h.id, "w-") && numbers(h.id, 2, n, 3) == 3)
    {
        if (const slps::Widget* w = widgetOf(n[0], n[1], n[2]))
            tip = w->tip;
        if (h.part == slps::P_MASTER)
            tip = "Master: moves all three channels together";
        else if (h.part >= slps::P_R && h.part <= slps::P_B)
            tip = h.part == slps::P_R ? "Red channel" : h.part == slps::P_G ? "Green channel" : "Blue channel";
        else if (h.part == slps::P_MENU + 100)
            tip = "Reset to default";
        if (tip.empty())
            if (const slps::Widget* w = widgetOf(n[0], n[1], n[2]); w && w->icon == "reset")
                tip = "Reset to default";
    }
    else
        for (const auto& [prefix, text] : kTips)
            if (h.id == prefix || (prefix[std::strlen(prefix) - 1] == '-' && startsWith(h.id, prefix)))
                tip = text;
    if (startsWith(h.id, "pop-"))
    {
        int k = 0;
        numbers(h.id, 4, &k, 1);
        const SLPhotoStudio* studio = SLPhotoStudio::find();
        if (studio && studio->slotPoppedOut(k))
            tip = "Put this panel back in Photo Studio";
    }
    const std::string key = h.id + "#" + std::to_string(h.part);
    if (tip.empty())
    {
        v.tipFor.clear();
        set(v.model.tipShown, false, "tipShown");
        return;
    }
    if (key != v.tipFor)
    {
        v.tipFor = key;
        v.tipSince = now();
        set(v.model.tipShown, false, "tipShown");
        return;
    }
    if (now() - v.tipSince < TIP_DELAY || v.model.tipShown)
        return;
    float x, y;
    pointerDp(x, y);
    v.model.tip = tip;
    v.model.tipLeft = slpsdoc::dp(llclamp(x + 12.f, 0.f, std::max(0.f, v.screenW - 330.f)));
    v.model.tipTop = slpsdoc::dp(y + 20.f > v.screenH - 60.f ? std::max(0.f, y - 60.f) : y + 20.f);
    v.model.tipShown = true;
    dirty("tip");
    dirty("tipLeft");
    dirty("tipTop");
    dirty("tipShown");
}

Rml::ElementDocument* loadDocument(Rml::Context* context)
{
    View& v = gView;
    const SSNewUIKit::Theme t = SSNewUIKit::themeFromSetting(gSavedSettings.getU32("UIKitTheme"));
    v.theme = SSNewUIKit::themeSetting(t);
    const SSNewUIKit::Tokens tokens = SSNewUIKit::tokens(t, false);
    return context->LoadDocumentFromMemory(SSNewUIKit::themed(slpsdoc::rml().c_str(), tokens), "slphotostudio.rml");
}

bool createDocument(Rml::Context* context)
{
    View& v = gView;
    v.context = context;
    if (!SSNewUI::instance().active())
        SSNewUIKit::loadFonts();
    slps::registerPlotElement();
    try
    {
        Rml::DataModelConstructor m = context->CreateDataModel("pstudio");
        if (!slpsdoc::bind(m, v.model))
        {
            context->RemoveDataModel("pstudio");
            return false;
        }
        v.handle = m.GetModelHandle();
    }
    catch (const std::bad_alloc&)
    {
        context->RemoveDataModel("pstudio");
        return false;
    }
    v.model.wins.clear();
    v.model.panes.clear();
    refreshWindows();
    refreshPanes();
    v.document = loadDocument(context);
    if (!v.document)
    {
        context->RemoveDataModel("pstudio");
        v.handle = Rml::DataModelHandle();
        return false;
    }
    return true;
}
} // namespace

// ============================================================================

void SLPhotoStudioView::showWindow(int window)
{
    if (window < 0 || window >= WIN_COUNT)
        return;
    // Run by the native windows' host (ssnativewindows.h) in every interface mode; installed at the first open.
    static bool hosted = false;
    if (!hosted)
    {
        SSNativeWindows::addDocument({ &SLPhotoStudioView::wanted, &SLPhotoStudioView::active, &SLPhotoStudioView::start,
                                       &SLPhotoStudioView::stop, &SLPhotoStudioView::release, &SLPhotoStudioView::sync });
        hosted = true;
    }
    ssRmlUiRequestNativeWindows();
    View& v = gView;
    WinState& w = v.wins[window];
    if (!w.placed)
        loadRect(window);
    w.shown = true;
    w.folded = false;
    raiseWin(window);
    v.rowsNow = true;
    markChanged();
    // Photo Studio's panels that were out last time come out again with it
    if (window == WIN_MAIN)
        if (SLPhotoStudio* studio = SLPhotoStudio::find())
            for (int i = 0; i < SLPhotoStudio::MAX_SLOTS; ++i)
                if (studio->slotPoppedOut(i) && !v.wins[WIN_PANE + i].placed)
                    loadRect(WIN_PANE + i);
}

void SLPhotoStudioView::hideWindow(int window)
{
    if (window < 0 || window >= WIN_COUNT)
        return;
    View& v = gView;
    if (window == WIN_MAIN)
    {
        // Photo Studio's close button: it closes (its stack goes), after this input
        v.closeStudio = true;
        markChanged();
        return;
    }
    if (window >= WIN_PANE && window < WIN_PANE + 4)
    {
        // closing a panel's window puts the panel back
        if (SLPhotoStudio* studio = SLPhotoStudio::find())
            studio->putBack(window - WIN_PANE);
    }
    saveRect(window);
    v.wins[window].shown = false;
    if (v.activeWin == window)
        v.activeWin = -1;
    v.rowsNow = true;
    markChanged();
}

bool SLPhotoStudioView::windowShown(int window)
{
    return window >= 0 && window < WIN_COUNT && gView.wins[window].shown;
}

void SLPhotoStudioView::closeStudioWindows()
{
    View& v = gView;
    saveRect(WIN_MAIN);
    saveRect(WIN_HISTORY);
    for (int i = WIN_MAIN; i < WIN_SCOPES; ++i)
    {
        v.wins[i].shown = false;
        if (v.activeWin == i)
            v.activeWin = -1;
    }
    for (int pane = 0; pane < 4; ++pane)
        dropPage(pane);
    if (v.editPane >= 0 && v.editPane < 4)
        v.editPane = -1;
    v.drag = Drag::None;
    closeList();
    closeColour();
    v.rowsNow = true;
    markChanged();
}

bool SLPhotoStudioView::wanted()
{
    for (const WinState& w : gView.wins)
        if (w.shown)
            return true;
    return gView.closeStudio;
}

bool SLPhotoStudioView::active()
{
    return gView.shown;
}

bool SLPhotoStudioView::start(Rml::Context* context)
{
    if (!context)
        return false;
    View& v = gView;
    if (v.context != context)
        release();
    if (!v.document && !createDocument(context))
    {
        release();
        return false;
    }
    ensureInputView();
    v.lastX = v.lastY = S32_MIN;
    v.lastHover = nullptr;
    v.rowsNow = true;
    if (v.handle)
        v.handle.DirtyAllVariables();
    v.document->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    v.shown = true;
    v.changed = true;
    return true;
}

void SLPhotoStudioView::stop()
{
    View& v = gView;
    if (v.document && v.shown)
        v.document->Hide();
    if (v.drag != Drag::None)
        endDrag();
    v.shown = false;
}

void SLPhotoStudioView::release()
{
    // The host's context is gone (or poisoned): forget the document without an RmlUi call; the windows' state stays.
    View& v = gView;
    v.context = nullptr;
    v.document = nullptr;
    v.handle = Rml::DataModelHandle();
    v.model = slpsdoc::Model();
    for (auto& rows : v.rows)
        rows.clear();
    v.shown = false;
    v.drag = Drag::None;
    v.editPane = -1;
    v.findFocused = false;
    v.listFor = ListFor::None;
    v.colourPane = -1;
    v.lastHover = nullptr;
}

namespace
{
// #1669 diagnostic: what the layout made of the panes' headers, combos, labels and buttons, logged once 3 s after
// Photo Studio opens (the CPU lab draws them; the viewer showed them missing in the panes after the first).
void logLayout(Rml::Element* e, int pane, int& budget)
{
    if (!e || budget <= 0)
        return;
    if (e->IsClassSet("pspane"))
    {
        pane = 0;
        for (Rml::Element* s = e->GetPreviousSibling(); s; s = s->GetPreviousSibling())
            ++pane;
    }
    const bool wanted = e->IsClassSet("psph") || e->IsClassSet("pscombo") || e->IsClassSet("psl") || e->IsClassSet("pshead") ||
                        (e->IsClassSet("psbtn") && !e->IsClassSet("icon"));
    if (wanted && pane >= 0)
    {
        --budget;
        const Rml::Vector2f at = e->GetAbsoluteOffset(Rml::BoxArea::Border);
        const Rml::Vector2f size = e->GetBox().GetSize(Rml::BoxArea::Border);
        const Rml::ComputedValues& c = e->GetComputedValues();
        std::string text;
        for (Rml::Element* t = e; t && text.empty(); t = t->GetNumChildren() ? t->GetChild(0) : nullptr)
            text = t->GetNumChildren() ? std::string() : t->GetInnerRML();
        LL_INFOS("PhotoStudio") << "layout pane " << pane << " " << e->GetTagName() << "." << e->GetClassNames() << " id=" << e->GetId()
                                << " at " << at.x << "," << at.y << " size " << size.x << "x" << size.y << " visible " << e->IsVisible(true)
                                << " display " << int(c.display()) << " visibility " << int(c.visibility()) << " opacity " << c.opacity()
                                << " colour a " << int(c.color().alpha) << " bg a " << int(c.background_color().alpha) << " children "
                                << e->GetNumChildren() << " text '" << text.substr(0, 24) << "'" << LL_ENDL;
    }
    for (int i = 0; i < e->GetNumChildren(); ++i)
        logLayout(e->GetChild(i), pane, budget);
}
} // namespace

bool SLPhotoStudioView::sync(float density)
{
    View& v = gView;
    static F64 s_openedAt = -1.0;
    static bool s_logged = false;
    if (!v.shown || !v.document)
    {
        s_openedAt = -1.0;
        s_logged = false;
        return false;
    }
    if (s_openedAt < 0.0)
        s_openedAt = LLTimer::getTotalSeconds();
    else if (!s_logged && LLTimer::getTotalSeconds() - s_openedAt > 3.0)
    {
        s_logged = true;
        int budget = 160;
        LL_INFOS("PhotoStudio") << "layout: density " << density << " dp " << v.context->GetDensityIndependentPixelRatio() << LL_ENDL;
        logLayout(v.document, -1, budget);
    }
    if (density != v.density)
    {
        v.density = density;
        markChanged();
    }
    // a theme switch: the document again, its state kept
    static LLCachedControl<U32> s_theme(gSavedSettings, "UIKitTheme", 0);
    if (SSNewUIKit::themeSetting(SSNewUIKit::themeFromSetting(s_theme())) != v.theme)
    {
        if (Rml::ElementDocument* fresh = loadDocument(v.context))
        {
            v.document->Close();
            v.document = fresh;
            v.document->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
            v.lastHover = nullptr;
            v.lastX = v.lastY = S32_MIN;
            if (v.handle)
                v.handle.DirtyAllVariables();
            v.rowsNow = true;
            markChanged();
        }
    }
    // the screen in dp: windows are clamped to it again when it, the UI scale or the window changes
    if (LLView* root = LLUI::getInstance()->getRootView())
    {
        const float dp = std::max(0.01f, v.context->GetDensityIndependentPixelRatio());
        const float k = density / dp;
        const float sw = root->getRect().getWidth() * k, sh = root->getRect().getHeight() * k;
        if (sw != v.screenW || sh != v.screenH)
        {
            v.screenW = sw;
            v.screenH = sh;
            for (int i = 0; i < SLPhotoStudioView::WIN_COUNT; ++i)
                if (v.wins[i].placed)
                    clampWin(i);
            markChanged();
        }
    }
    followDrag();
    refresh(false);
    if (v.colourPane >= 0)
        refreshColour();
    // Find's target: scrolled into view once its row exists
    if (v.revealPane >= 0 && v.revealRow >= 0)
    {
        if (Rml::Element* e = shownById("r-" + std::to_string(v.revealPane) + "-" + std::to_string(v.revealRow)))
        {
            e->ScrollIntoView(true);
            v.revealPane = v.revealRow = -1;
            markChanged();
        }
    }
    if (gViewerWindow)
    {
        const LLCoordGL mouse = gViewerWindow->getCurrentMouse();
        toRml(mouse.mX, mouse.mY, MASK_NONE); // :hover (no hover events while another view has the mouse)
    }
    showTip();
    const bool changed = v.changed;
    v.changed = false;
    return changed;
}
