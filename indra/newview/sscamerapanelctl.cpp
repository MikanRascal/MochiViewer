/**
 * @file sscamerapanelctl.cpp
 * @brief #703 Panels over camera mode (decision 9.3, boards 11 / 11b). See sscamerapanelctl.h.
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

#include "sscamerapanelctl.h"
#include "sscamerapanels.h"
#include "sscameraview.h"

#include "llfloaterreg.h"
#include "llfocusmgr.h"
#include "ssnewui.h"          // SSNewUI::abandoned
#include "ssnewuiwindow.h"
#include "ssnewuiwindowlayout.h" // sswin::resizeCorner (read only)
#include "ssrmluihost.h"         // ssRmlUiCursorType
#include "llselectmgr.h"         // (lltooldraganddrop.h holds selection handles)
#include "lltooldraganddrop.h"
#include "llui.h"
#include "llviewercontrol.h"
#include "llviewerwindow.h"
#include "llwindow.h"
#include "rlvactions.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Input.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace
{
namespace scp = sscampanel;

constexpr const char* kPlacesSetting = "SLCameraModePanelPlaces";
constexpr float       kSlopDp        = 3.f; // a header press that moves less is a click, not a move

enum class Drag
{
    None,
    Move,   // by the header
    Resize, // by the grip or the bottom-right corner
};

// What play had for a window camera mode shows (sscampanel::Frame: its dock spot and the spot it wants, where it
// floats and shows, its spot's and open rects, folded, collapsed, stretched, its tab order and whether it is the tab
// showing): camera mode borrows a docked one (its group untouched) and floats a floating one wanting no spot, and
// puts all of it back when it hides or closes it, or when camera mode ends. Nothing of camera mode is stored as play's.

struct State
{
    sscampanel::Session               session;
    std::vector<scp::Place>           places;  // camera mode's own places (SLCameraModePanelPlaces)
    std::map<std::string, scp::Rect>  applied; // where each shown panel was last put (dp)
    std::map<std::string, sscampanel::Frame> play; // play's state of each window camera mode shows
    sscampanel::PlayBook              book;    // every window's frame as camera mode found it (put back on leaving)
    std::vector<sswin::Saved>         saved;   // the framework's saved entries as camera mode found them
    bool                              tookSaved = false; // `saved` was taken (the windows ran at entry)
    std::vector<std::string>          others;  // windows of kinds camera mode does not list, opened meanwhile: hidden till it ends
    scp::Layout                       layout;
    scp::Rect                         band;
    bool                              changed = false, raised = false;
    // whose release a press's is (sscampanel::Presses), and the right / middle's
    sscampanel::Presses               presses;
    bool                              pressedRight = false, pressedMiddle = false, swallowRight = false;
    sscampanel::Raises                raises; // the panels' raise order (Esc closes the front-most)
    // a move or a resize by camera mode (the band's clamps; never the framework's, which would dock or remember)
    Drag                              drag = Drag::None;
    std::string                       dragKey;
    scp::Rect                         r0;
    float                             x0 = 0.f, y0 = 0.f;
};
State gState;

SSNewUIWindows& windows() { return SSNewUIWindows::instance(); }

// The windows run and their RmlUi host lives: after a poison (SSNewUI::abandon) its context is dead, so camera mode
// makes no RmlUi call through its panels (final review D-I3).
bool rmlLive() { return windows().active() && !SSNewUI::abandoned(); }

sswin::Rect toWin(const scp::Rect& r) { return sswin::Rect{ r.x, r.y, r.w, r.h }; }
scp::Rect   fromWin(const sswin::Rect& r) { return scp::Rect{ r.x, r.y, r.w, r.h }; }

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

bool within(Rml::Element* e, const char* id, Rml::Element* stop)
{
    for (; e && e != stop; e = e->GetParentNode())
        if (e->GetId() == id)
            return true;
    return false;
}

// A window UI point in the camera document's dp from the window's top left.
void toDp(S32 x, S32 y, float& xDp, float& yDp)
{
    const float k     = std::max(0.01f, SSCameraView::dpScale());
    const S32   rootH = LLUI::getInstance()->getRootView() ? LLUI::getInstance()->getRootView()->getRect().getHeight() : 0;
    xDp               = float(x) / k;
    yDp               = float(rootH - y) / k;
}

// A window camera mode shows now, under `hover` (null: none).
SSNewUIWindow* shownWindowOf(Rml::Element* hover)
{
    if (!hover || !windows().active())
        return nullptr;
    SSNewUIWindow* w = windows().windowOf(hover);
    return w && gState.session.isShown(w->key) && w->doc && w->doc->IsVisible() ? w : nullptr;
}

// The text field of a shown panel that has RmlUi's focus.
Rml::Element* panelField()
{
    Rml::Context* c = SSCameraView::rmlContext();
    Rml::Element* f = c ? c->GetFocusElement() : nullptr;
    if (!f || (f->GetTagName() != "input" && f->GetTagName() != "textarea"))
        return nullptr;
    return shownWindowOf(f) ? f : nullptr;
}

void blurField()
{
    if (Rml::Element* f = panelField())
    {
        f->Blur();
        gState.changed = true;
    }
}

void savePlaces() { gSavedSettings.setString(kPlacesSetting, scp::encode(gState.places)); }

// Where a panel shows in camera mode: its remembered place, else its home; kept in the band.
scp::Rect wanted(const SSNewUIWindow* w)
{
    float minW = 0.f, minH = 0.f;
    scp::minSize(w->kind, minW, minH);
    const scp::Rect* saved = scp::find(gState.places, w->key);
    return sscampanel::clampTo(saved ? *saved : scp::home(gState.layout, scp::instanceOf(w->key)), gState.band, minW, minH);
}

// Shown at `r` for camera mode: the framework's place without remembering it (play's place stays play's).
void putAt(SSNewUIWindow* w, const scp::Rect& r)
{
    windows().place(w, toWin(r), false);
    gState.applied[w->key] = r;
    gState.changed         = true;
}

sscampanel::Frame frameOf(const SSNewUIWindow* w)
{
    sscampanel::Frame f;
    f.spot      = int(w->mSpot);
    f.want      = int(w->mWant);
    f.flt       = fromWin(w->mFloat);
    f.rect      = fromWin(w->mRect);
    f.dock      = fromWin(w->mDockRect);
    f.open      = fromWin(w->mOpenRect);
    f.borrowed  = w->mBorrowed;
    f.minimised = w->mMinimised;
    f.collapsed = w->mCollapsed;
    f.stretch   = w->mStretch;
    f.front     = w->mTabFront;
    f.order     = w->mTabOrder;
    return f;
}

void setFrame(SSNewUIWindow* w, const sscampanel::Frame& f)
{
    w->mSpot      = sswin::Spot(f.spot);
    w->mWant      = sswin::Spot(f.want);
    w->mFloat     = toWin(f.flt);
    w->mRect      = toWin(f.rect);
    w->mDockRect  = toWin(f.dock);
    w->mOpenRect  = toWin(f.open);
    w->mBorrowed  = f.borrowed;
    w->mMinimised = f.minimised;
    w->mCollapsed = f.collapsed;
    w->mStretch   = f.stretch;
    w->mTabFront  = f.front;
    w->mTabOrder  = f.order;
}

// Camera mode takes the window (sscampanel::take): play's state recorded; docked, it is borrowed (shown elsewhere
// for a while, still one of its spot's tabs, which keep their shown tab, collapse and stretch); floating, it floats
// wanting no spot. Unfolded either way.
void takeForCamera(SSNewUIWindow* w)
{
    State& s = gState;
    if (!s.play.count(w->key))
        s.play[w->key] = frameOf(w);
    setFrame(w, sscampanel::take(s.play[w->key]).f);
}

// While it shows here, the framework's relayout or a dock elsewhere may change it: camera mode's frame again (its
// rect is camera mode's: putAt follows).
bool keepTaken(SSNewUIWindow* w)
{
    const auto it = gState.play.find(w->key);
    if (it == gState.play.end())
        return false;
    const sscampanel::Frame want = sscampanel::take(it->second).f, now = frameOf(w);
    if (now.spot == want.spot && now.want == want.want && now.borrowed == want.borrowed && now.minimised == want.minimised
        && now.front == want.front && now.order == want.order && now.collapsed == want.collapsed && now.stretch == want.stretch)
        return false;
    sscampanel::Frame f = want;
    f.rect = now.rect;
    setFrame(w, f);
    return true;
}

// Play's state back on the window (it hides, closes, or camera mode ends; sscampanel::back): docked, at its spot as
// the tab it was (its spot's rect: the framework's "back where it showed", nothing stored, no tab handed on);
// floating or out beside its pin, at the rect it showed at. Nothing is stored.
void restorePlay(SSNewUIWindow* w)
{
    State&     s  = gState;
    const auto it = s.play.find(w->key);
    s.applied.erase(w->key);
    if (it == s.play.end())
        return;
    const sscampanel::Frame p = it->second;
    s.play.erase(it);
    setFrame(w, p);
    windows().place(w, sscampanel::back(p) == sscampanel::Back::AtSpot ? w->mDockRect : toWin(p.rect), false);
}

// A window opened for camera mode joined its saved spot's tabs as it opened (the framework resizes, unfolds and
// shows the spot's tabs, and stores them so): the other windows get the frames they had (`before`) and the saved
// entries go back to what they were (`savedBefore`), so nothing of the join is in play's state, in memory or on disk.
void repairGroups(const SSNewUIWindow* opened, const std::map<std::string, sscampanel::Frame>& before,
                  const std::vector<sswin::Saved>& savedBefore)
{
    for (SSNewUIWindow* m : windows().windows())
    {
        if (m == opened)
            continue;
        const auto it = before.find(m->key);
        if (it == before.end() || sscampanel::sameFrame(frameOf(m), it->second))
            continue;
        setFrame(m, it->second);
        windows().place(m, sscampanel::back(it->second) == sscampanel::Back::AtSpot ? m->mDockRect : toWin(it->second.rect), false);
    }
    windows().restoreSaved(savedBefore);
}

// Shown in the band for camera mode (opened by its Menu or key, or a new window of a listed kind).
void showInBand(SSNewUIWindow* w)
{
    State& s = gState;
    s.session.shown(w->key, fromWin(windows().rectOf(w)));
    takeForCamera(w);
    if (w->doc && !w->doc->IsVisible())
        w->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    if (w->doc)
        windows().focus(w->doc); // raised and active (the framework's; nothing stored)
    s.raises.raise(w->key);
    putAt(w, wanted(w));
    s.raised = true;
}

void closeKey(const std::string& key)
{
    State& s = gState;
    if (!s.session.tracked(key) || !rmlLive())
        return; // not one camera mode showed
    SSNewUIWindow* w = windows().find(key);
    if (s.dragKey == key)
        s.drag = Drag::None;
    if (!w)
    {
        s.applied.erase(key);
        s.play.erase(key);
        s.session.forget(key);
        return;
    }
    if (Rml::Element* f = panelField(); f && windows().windowOf(f) == w)
        f->Blur();
    if (windows().activeWindow() == w)
        windows().deactivate();
    if (s.session.close(key) == scp::Close::Hide)
    {
        // play's own window: hidden for the rest of camera mode (the RmlUi host shows it again when it ends)
        if (w->doc)
            w->doc->Hide();
        restorePlay(w);
    }
    else
    {
        // opened in camera mode: closed with play's state, so what is remembered is play's
        restorePlay(w);
        windows().close(w);
    }
    s.changed = true;
}

void cancelDrag()
{
    State& s = gState;
    if (s.drag == Drag::None)
        return;
    if (SSNewUIWindow* w = windows().find(s.dragKey))
        putAt(w, s.r0);
    s.drag = Drag::None;
    s.presses.dragCancel(); // the left still held: its release is swallowed
}

void followDrag(S32 x, S32 y)
{
    State&         s = gState;
    SSNewUIWindow* w = windows().find(s.dragKey);
    if (!w)
    {
        s.drag = Drag::None;
        return;
    }
    float px = 0.f, py = 0.f, minW = 0.f, minH = 0.f;
    toDp(x, y, px, py);
    scp::minSize(w->kind, minW, minH);
    const float     dx = px - s.x0, dy = py - s.y0;
    const scp::Rect r  = s.drag == Drag::Move ? scp::moved(s.r0, dx, dy, s.band, minW, minH) : scp::resized(s.r0, dx, dy, s.band, minW, minH);
    const auto      at = s.applied.find(w->key);
    if (at == s.applied.end() || std::fabs(at->second.x - r.x) > 0.25f || std::fabs(at->second.y - r.y) > 0.25f
        || std::fabs(at->second.w - r.w) > 0.25f || std::fabs(at->second.h - r.h) > 0.25f)
        putAt(w, r);
}

void startDrag(SSNewUIWindow* w, Drag d, S32 x, S32 y)
{
    State& s  = gState;
    s.drag    = d;
    s.dragKey = w->key;
    toDp(x, y, s.x0, s.y0);
    const auto at = s.applied.find(w->key);
    s.r0          = at != s.applied.end() ? at->second : fromWin(windows().rectOf(w));
    s.presses.dragStart();
}

// The framework's drag of a row (an item about to be dragged) ends: the drag tool took it, or the press let go.
void endRowDrag(S32 x, S32 y)
{
    if (!windows().dragging())
        return;
    windows().mouseUp(x, y);
    if (Rml::Context* c = SSCameraView::rmlContext())
        c->ProcessMouseButtonUp(0, 0); // the row is not left pressed (:active)
    gState.changed = true;
}

std::vector<std::string> shownOfKind(const std::string& kind)
{
    std::vector<std::string> out;
    for (const std::string& key : gState.session.shownKeys())
        if (SSNewUIWindow* w = windows().find(key); w && w->kind == kind)
            out.push_back(key);
    return out;
}
} // namespace

// ---- session ----

void SSCameraPanels::enter()
{
    State& s = gState;
    s        = State();
    s.places = scp::decode(gSavedSettings.getString(kPlacesSetting)); // garbage: no places (the setting is left alone)
    if (!rmlLive())
        return;
    // Play's layout as found: every window's frame and the saved entries (put back on leaving).
    std::vector<std::pair<std::string, sscampanel::Frame>> frames;
    for (SSNewUIWindow* w : windows().windows())
        frames.push_back({ w->key, frameOf(w) });
    s.book.enter(frames);
    s.saved     = windows().savedSnapshot();
    s.tookSaved = true;
    // The listed windows play has open (the RmlUi host hides them while camera mode shows).
    std::vector<std::pair<std::string, scp::Rect>> open;
    for (SSNewUIWindow* w : windows().windows())
        if (scp::listedKind(w->kind) && w->doc && w->doc->IsVisible())
            open.push_back({ w->key, fromWin(windows().rectOf(w)) });
    s.session.enter(open);
}

void SSCameraPanels::leave()
{
    State& s = gState;
    if (dragToolActive())
        LLToolDragAndDrop::getInstance()->endDrag(); // an item still on the pointer: dropped nowhere
    if (!rmlLive())
    {
        // The RmlUi host was abandoned: no RmlUi call. Play's saved entries (pure data) go back; nothing else.
        if (windows().active() && s.tookSaved)
            windows().restoreSaved(s.saved);
        s = State();
        return;
    }
    cancelDrag();
    blurField();
    {
        // Play's layout back (rule 2.8): its windows with play's state (the host shows them again), the ones
        // opened here closed with play's state, the other windows opened meanwhile shown again.
        for (const scp::LeaveAct& a : s.session.leave())
        {
            SSNewUIWindow* w = windows().find(a.key);
            if (!w)
                continue;
            restorePlay(w);
            if (a.close)
                windows().close(w);
        }
        // Every window play still has gets the frame it had (a join, a relayout during a window resize), then
        // the saved entries as they were: nothing of camera mode stays in play's state.
        std::vector<std::pair<std::string, sscampanel::Frame>> now;
        for (SSNewUIWindow* w : windows().windows())
            now.push_back({ w->key, frameOf(w) });
        for (const std::string& key : s.book.toRestore(now))
            if (SSNewUIWindow* w = windows().find(key); w && s.book.find(key))
            {
                const sscampanel::Frame f = *s.book.find(key);
                setFrame(w, f);
                windows().place(w, sscampanel::back(f) == sscampanel::Back::AtSpot ? w->mDockRect : toWin(f.rect), false);
            }
        windows().restoreSaved(s.saved);
        // The other windows shown again. One opened during camera mode stays open in play, and is saved so (play's
        // saved entries just went back over its "open").
        for (const std::string& key : s.others)
            if (SSNewUIWindow* w = windows().find(key); w && w->doc)
            {
                w->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
                if (!s.book.find(key))
                    windows().rememberOpen(w);
            }
        windows().deactivate();
    }
    s = State();
}

sscampanel::Avail SSCameraPanels::avail()
{
    scp::Avail a;
    // The native Inventory can open (task 18): the new interface runs and its RmlUi host was not abandoned. It is
    // not routed (classic ways in open the classic Inventory); camera mode opens it directly.
    a.kitPanels = windows().nativeOn("inventory");
    // RLVa @showinv (and any other refusal of the Inventory floater): the floater registry's and the side
    // panel's checks (SSNewUIWindows::canOpen).
    a.inventory = a.kitPanels && windows().canOpen("inventory");
    return a;
}

void SSCameraPanels::open(sscampanel::Panel panel)
{
    State& s = gState;
    if (!rmlLive() || !scp::allowed(avail(), panel))
        return;
    const std::string kind = scp::kindOf(panel);
    SSNewUIWindow*    w    = nullptr;
    // Shown already: to the front.
    if (const std::string front = s.raises.front(shownOfKind(kind)); !front.empty())
        w = windows().find(front);
    // Play's own window of the kind (hidden while camera mode shows), found, never through open(): that would
    // unfold it and store it so.
    for (SSNewUIWindow* x : windows().windows())
        if (!w && x->kind == kind && s.session.openInPlay(x->key))
            w = x;
    // None: a new window (a fresh instance when any of the kind exists, so no other window is touched).
    if (!w)
    {
        bool                                     exists = false;
        std::map<std::string, sscampanel::Frame> before;
        const std::vector<sswin::Saved>          savedBefore = windows().savedSnapshot();
        for (SSNewUIWindow* x : windows().windows())
        {
            exists = exists || x->kind == kind;
            before[x->key] = frameOf(x);
        }
        w = windows().open(kind, std::string(), exists);
        if (!w)
            return;
        // what it closes as: as if it never opened (not docked, not the tab showing at its saved spot)
        s.play[w->key] = sscampanel::closedState(frameOf(w));
        if (w->mSpot != sswin::Spot::None)
        {
            setFrame(w, s.play[w->key]); // out of that spot's tabs at once
            repairGroups(w, before, savedBefore);
        }
        // Docked or not, its "open" never stays in play's saved state: a quit (or a crash) in camera mode would
        // bring it back at the next login in play (final review C-I1).
        windows().restoreSaved(savedBefore);
    }
    showInBand(w);
}

void SSCameraPanels::toggle(sscampanel::Panel panel)
{
    if (!rmlLive())
        return;
    // the front-most shown window of the kind closes; none: it opens
    const std::string front = gState.raises.front(shownOfKind(scp::kindOf(panel)));
    if (!front.empty())
        closeKey(front);
    else
        open(panel);
}

void SSCameraPanels::closeFront()
{
    if (!rmlLive())
        return;
    const std::string key = gState.raises.front(gState.session.shownKeys());
    if (!key.empty())
        closeKey(key);
}

bool SSCameraPanels::sync(float density, bool glass, const sscampanel::Layout& layout)
{
    State& s = gState;
    if (!rmlLive())
        return false;
    s.layout = layout;
    s.band   = sscampanel::band(layout);
    // The app lost focus mid-press (Alt+Tab): its release will not come. A move or resize goes back where it was,
    // a row's drag ends, and nothing waits to swallow a later release (as the framework's drag on capture loss).
    if (!gFocusMgr.getAppHasFocus() && (s.drag != Drag::None || windows().dragging() || s.presses.pressedLeft()))
    {
        cancelDrag();
        const LLCoordGL mouse = gViewerWindow ? gViewerWindow->getCurrentMouse() : LLCoordGL();
        endRowDrag(mouse.mX, mouse.mY);
        s.presses.lost();
    }
    // Windows opened while camera mode shows: a listed kind (a new Inventory window from its own button) joins the
    // band; any other waits hidden till camera mode ends (a panel joins only once checked over it, decision 9.3).
    for (SSNewUIWindow* w : windows().windows())
    {
        if (!w->doc || !w->doc->IsVisible() || s.session.isShown(w->key))
            continue;
        // Only a window opened meanwhile joins the band: play's own (a hidden tab or a folded edge tab that shows
        // because a tab changed) waits hidden like the others and is play's again at the end (final review C-M1).
        if (scp::listedKind(w->kind) && !s.book.find(w->key))
            showInBand(w);
        else
        {
            w->doc->Hide();
            if (std::find(s.others.begin(), s.others.end(), w->key) == s.others.end())
                s.others.push_back(w->key);
            s.changed = true;
        }
    }
    // RLVa @showinv starting while Inventory shows: it closes (as the classic floaters do).
    const bool showInv = !RlvActions::hasBehaviour(RLV_BHVR_SHOWINV);
    for (const std::string& key : s.session.shownKeys())
    {
        SSNewUIWindow* w = windows().find(key);
        if (!w)
        {
            s.session.forget(key); // closed by another way
            s.applied.erase(key);
            s.play.erase(key);
            continue;
        }
        if (w->kind == "inventory" && !showInv)
        {
            closeKey(key);
            continue;
        }
        // Borrowed or floating as camera mode took it (the framework's relayout may have docked or floated it).
        if (keepTaken(w))
            s.applied.erase(key);
        // In the band (it moves with Controls, the bar and the window's size), unless camera mode is moving it.
        if (s.drag != Drag::None && s.dragKey == key)
            continue;
        const scp::Rect r  = wanted(w);
        const auto      at = s.applied.find(key);
        if (at == s.applied.end() || std::fabs(at->second.x - r.x) > 0.5f || std::fabs(at->second.y - r.y) > 0.5f
            || std::fabs(at->second.w - r.w) > 0.5f || std::fabs(at->second.h - r.h) > 0.5f)
            putAt(w, r);
    }
    bool changed = s.changed;
    s.changed    = false;
    if (anyShown())
        changed |= windows().sync(density, glass); // the windows' own refresh (the new interface's sync is paused)
    return changed;
}

bool SSCameraPanels::anyShown() { return !gState.session.shownKeys().empty(); }

std::vector<sscampanel::Rect> SSCameraPanels::shownRects()
{
    std::vector<scp::Rect> out;
    for (const std::string& key : gState.session.shownKeys())
        if (const auto at = gState.applied.find(key); at != gState.applied.end())
            out.push_back(at->second);
    return out;
}

bool SSCameraPanels::typing()
{
    return rmlLive() && panelField() != nullptr;
}

bool SSCameraPanels::takeRaised()
{
    const bool r  = gState.raised;
    gState.raised = false;
    return r;
}

bool SSCameraPanels::dragToolActive()
{
    return LLToolDragAndDrop::instanceExists() && LLToolDragAndDrop::getInstance()->hasMouseCapture();
}

bool SSCameraPanels::over(S32 x, S32 y)
{
    return rmlLive() && anyShown() && shownWindowOf(SSCameraView::hoverAt(x, y, MASK_NONE)) != nullptr;
}

// ---- input ----

SSCameraPanels::Mouse SSCameraPanels::handleMouse(S32 x, S32 y, MASK mask, EMouseClickType click, bool down)
{
    State& s = gState;
    if (!rmlLive() || !SSCameraView::rmlContext())
        return Mouse::No;
    SSNewUIWindows& win  = windows();
    Rml::Context*   c    = SSCameraView::rmlContext();
    const bool      left = click == CLICK_LEFT || click == CLICK_DOUBLELEFT;
    // A move or a resize: every button is its (a right press cancels it, as in play).
    if (s.drag != Drag::None)
    {
        if (click == CLICK_RIGHT && down)
        {
            cancelDrag();
            s.swallowRight = true;
        }
        else if (left && !down)
        {
            followDrag(x, y);
            if (SSNewUIWindow* w = win.find(s.dragKey); w && s.applied.count(w->key) && sscampanel::movedPast(s.r0, s.applied[w->key], kSlopDp))
            {
                scp::upsert(s.places, w->key, s.applied[w->key]); // camera mode's own place, apart from play's
                savePlaces();
            }
            s.drag = Drag::None;
            s.presses.dragRelease(); // ends here: the next release anywhere is camera mode's
        }
        return Mouse::Taken;
    }
    // An item dragged out of a panel (the drag tool has the mouse): its left release is a drop, on the world or an
    // avatar as in play (wearing an item for a photo), or into a panel. Over camera mode's own controls it drops
    // nowhere (never on the world behind the bar). Other presses meanwhile go nowhere (no pie menu, no voice).
    if (dragToolActive())
    {
        if (left && !down)
        {
            endRowDrag(x, y);
            s.presses.handedToDragTool();
            if (SSCameraView::overDocument(x, y))
            {
                LLToolDragAndDrop::getInstance()->endDrag();
                return Mouse::Taken;
            }
            return Mouse::ToTools;
        }
        return Mouse::Taken;
    }
    if (!down)
    {
        if (left)
        {
            const bool pressed = s.presses.pressedLeft();
            if (!s.presses.releaseLeft())
                return Mouse::No;
            endRowDrag(x, y); // a row pressed but not dragged far: its own drag ends
            if (pressed)
            {
                SSCameraView::hoverAt(x, y, mask);
                c->ProcessMouseButtonUp(0, rmlModifiers(mask));
            }
            s.changed = true;
            return Mouse::Taken;
        }
        if (click == CLICK_RIGHT && (s.pressedRight || s.swallowRight))
        {
            if (s.pressedRight)
            {
                SSCameraView::hoverAt(x, y, mask);
                c->ProcessMouseButtonUp(1, rmlModifiers(mask));
            }
            s.pressedRight = s.swallowRight = false;
            s.changed = true;
            return Mouse::Taken;
        }
        if (click == CLICK_MIDDLE && s.pressedMiddle)
        {
            s.pressedMiddle = false;
            return Mouse::Taken;
        }
        return Mouse::No;
    }
    if (!anyShown())
        return Mouse::No;
    Rml::Element*  hover = SSCameraView::hoverAt(x, y, mask);
    SSNewUIWindow* w     = shownWindowOf(hover);
    if (!w)
    {
        // The picture or camera mode's own controls: the panels let go of the keys and of being active.
        if (left || click == CLICK_RIGHT)
        {
            blurField();
            if (SSNewUIWindow* a = win.activeWindow(); a && s.session.isShown(a->key))
                win.deactivate();
        }
        return Mouse::No;
    }
    s.raises.raise(w->key);
    // A popover, menu or card of camera mode is open: a press outside it closes it and goes no further.
    if (SSCameraView::popupOpen())
    {
        SSCameraView::closePopup();
        if (left)
            s.presses.swallowNextLeft();
        s.swallowRight  = click == CLICK_RIGHT;
        s.pressedMiddle = click == CLICK_MIDDLE;
        return Mouse::Taken;
    }
    if (click == CLICK_MIDDLE)
    {
        s.pressedMiddle = true; // never voice through a panel (rule 7.13)
        return Mouse::Taken;
    }
    if (click == CLICK_RIGHT)
    {
        // its context menu (the window's own, in its document); never quick settings or an orbit through it
        win.focus(hover);
        c->ProcessMouseButtonDown(1, rmlModifiers(mask));
        s.pressedRight = true;
        s.raised = s.changed = true;
        return Mouse::Taken;
    }
    if (!left)
        return Mouse::Taken; // side buttons over a panel go nowhere
    Rml::Element* stop = w->doc;
    if (within(hover, "wclose", stop))
    {
        closeKey(w->key);
        s.presses.swallowNextLeft();
        return Mouse::Taken;
    }
    if (within(hover, "wwhere", stop))
    {
        win.focus(hover);
        if (Rml::Element* b = w->doc->GetElementById("wwhere"))
        {
            const float d = c->GetDensityIndependentPixelRatio();
            if (d > 0.f)
                SSCameraView::openPanelWhere(w->key, w->kind, (b->GetAbsoluteLeft() + b->GetOffsetWidth()) / d, b->GetAbsoluteTop() / d,
                                             (b->GetAbsoluteTop() + b->GetOffsetHeight()) / d);
        }
        s.presses.swallowNextLeft();
        s.raised = s.changed = true;
        return Mouse::Taken;
    }
    // The header moves it and the grip (or the bottom-right corner) resizes it, inside the band: camera mode's own
    // drag (the framework's would dock it or store the place as play's). A double click does not fold it here.
    float px = 0.f, py = 0.f;
    toDp(x, y, px, py);
    const auto      at   = s.applied.find(w->key);
    const scp::Rect rect = at != s.applied.end() ? at->second : fromWin(win.rectOf(w));
    const bool      grip = within(hover, "wgrip", stop) || sswin::resizeCorner(toWin(rect), px, py);
    if (grip || within(hover, "whead", stop))
    {
        win.focus(hover);
        blurField();
        startDrag(w, grip ? Drag::Resize : Drag::Move, x, y);
        s.raised = s.changed = true;
        return Mouse::Taken;
    }
    // The body: rows, tabs, the search field. Raised and active; a row may start an item's drag (the framework's
    // own drag of the window: past a few dp the drag tool takes over).
    const bool framework = win.mouseDown(hover, x, y, mask, click == CLICK_DOUBLELEFT);
    if (framework && win.cancelDrag())
    {
        // (a framework resize at a corner it measured in other units: camera mode's instead)
        startDrag(w, Drag::Resize, x, y);
        return Mouse::Taken;
    }
    if (!framework)
        c->ProcessMouseButtonDown(0, rmlModifiers(mask));
    s.presses.pressLeft();
    s.raised = s.changed = true;
    return Mouse::Taken;
}

bool SSCameraPanels::handleHover(S32 x, S32 y, MASK mask)
{
    State& s = gState;
    if (!rmlLive())
        return false;
    if (s.drag != Drag::None)
    {
        followDrag(x, y);
        if (gViewerWindow)
            gViewerWindow->setCursor(s.drag == Drag::Resize ? UI_CURSOR_SIZENWSE : UI_CURSOR_ARROW);
        return true;
    }
    if (dragToolActive())
    {
        // the drag tool took the item (it hovers the world and the windows itself): the row's drag is over
        if (windows().dragging())
        {
            endRowDrag(x, y);
            s.presses.handedToDragTool();
        }
        // over camera mode's own controls the item drops nowhere: the no-drop cursor says so
        if (SSCameraView::overDocument(x, y))
        {
            if (gViewerWindow)
                gViewerWindow->setCursor(UI_CURSOR_NO);
            return true;
        }
        return false;
    }
    if (windows().dragging())
    {
        windows().mouseMove(x, y); // a row pressed: past a few dp the item's drag begins
        s.changed = true;
        return true;
    }
    if (!anyShown())
        return false;
    SSNewUIWindow* w = shownWindowOf(SSCameraView::hoverAt(x, y, mask));
    if (!w)
        return false;
    if (gViewerWindow)
    {
        float px = 0.f, py = 0.f;
        toDp(x, y, px, py);
        const auto at = s.applied.find(w->key);
        gViewerWindow->setCursor(at != s.applied.end() && sswin::resizeCorner(toWin(at->second), px, py) ? UI_CURSOR_SIZENWSE
                                                                                                        : ssRmlUiCursorType());
    }
    return true;
}

bool SSCameraPanels::handleWheel(S32 x, S32 y, S32 clicks)
{
    State& s = gState;
    if (!rmlLive() || !anyShown())
        return false;
    if (s.drag != Drag::None || windows().dragging())
        return true; // a panel moved: the wheel neither scrolls nor moves the camera
    if (!shownWindowOf(SSCameraView::hoverAt(x, y, MASK_NONE)))
        return false;
    SSCameraView::rmlContext()->ProcessMouseWheel(float(clicks), 0); // its list scrolls; never the camera through it
    s.changed = true;
    return true;
}

bool SSCameraPanels::handleKey(KEY key, MASK mask)
{
    State& s = gState;
    if (!rmlLive())
        return false;
    // Esc during an item's drag: the drag ends, the item drops nowhere (nothing closes, camera mode stays).
    if (dragToolActive() && key == KEY_ESCAPE)
    {
        LLToolDragAndDrop::getInstance()->endDrag();
        s.presses.handedToDragTool();
        return true;
    }
    if (s.drag != Drag::None && key == KEY_ESCAPE)
    {
        cancelDrag(); // back where it was
        return true;
    }
    Rml::Element* field = panelField();
    if (!field)
        return false;
    Rml::Context* c = SSCameraView::rmlContext();
    s.changed       = true;
    // Esc: camera mode's popover first, then the field lets go and the keys are camera mode's again (rule 2.7):
    // the panel is no longer the active one (its list keys, Delete among them, stop).
    if (key == KEY_ESCAPE)
    {
        if (scp::escape(SSCameraView::popupOpen(), true, true) == scp::Esc::Popup)
            SSCameraView::closePopup();
        else
        {
            field->Blur();
            if (SSNewUIWindow* a = windows().activeWindow(); a && s.session.isShown(a->key))
                windows().deactivate();
        }
        return true;
    }
    // The window's own field keys first (Up / Down move through the list from its search), then the editing keys.
    if (windows().handleKey(key, mask, field))
        return true;
    if (key == KEY_RETURN)
    {
        windows().handleReturn(field, mask); // never the shutter while typing
        return true;
    }
    Rml::Input::KeyIdentifier ki = Rml::Input::KI_UNKNOWN;
    switch (key)
    {
        case KEY_BACKSPACE: ki = Rml::Input::KI_BACK; break;
        case KEY_DELETE: ki = Rml::Input::KI_DELETE; break;
        case KEY_LEFT: ki = Rml::Input::KI_LEFT; break;
        case KEY_RIGHT: ki = Rml::Input::KI_RIGHT; break;
        case KEY_HOME: ki = Rml::Input::KI_HOME; break;
        case KEY_END: ki = Rml::Input::KI_END; break;
        case KEY_TAB: ki = (mask & (MASK_CONTROL | MASK_ALT)) ? Rml::Input::KI_UNKNOWN : Rml::Input::KI_TAB; break;
        default: break;
    }
    // select all, copy, cut, paste (the viewer's clipboard, ssrmluihost.cpp)
    static const std::pair<KEY, Rml::Input::KeyIdentifier> kEditKeys[] = {
        { 'A', Rml::Input::KI_A }, { 'C', Rml::Input::KI_C }, { 'X', Rml::Input::KI_X }, { 'V', Rml::Input::KI_V } };
    for (const auto& [letter, id] : kEditKeys)
        if (ki == Rml::Input::KI_UNKNOWN && (mask & MASK_CONTROL) && key == letter)
            ki = id;
    if (ki != Rml::Input::KI_UNKNOWN && c)
        c->ProcessKeyDown(ki, rmlModifiers(mask));
    return true; // every other key is the field's while it has the caret: no camera key, no walking
}

bool SSCameraPanels::handleChar(llwchar uni_char)
{
    if (!rmlLive() || !panelField())
        return false;
    if (uni_char >= 0x20)
    {
        SSCameraView::rmlContext()->ProcessTextInput(static_cast<Rml::Character>(uni_char));
        gState.changed = true;
    }
    return true;
}

bool SSCameraPanels::handleNavKey(KEY key, MASK mask)
{
    if (!rmlLive() || panelField() || SSCameraView::popupOpen())
        return false;
    SSNewUIWindow* a = windows().activeWindow();
    if (!a || !gState.session.isShown(a->key))
        return false;
    switch (key)
    {
        case KEY_UP:
        case KEY_DOWN:
        case KEY_PAGE_UP:
        case KEY_PAGE_DOWN:
        case KEY_LEFT:
        case KEY_RIGHT:
        case KEY_DELETE:
            if (mask != MASK_NONE)
                return false;
            break;
        case KEY_TAB:
            if (mask & (MASK_CONTROL | MASK_ALT))
                return false;
            break;
        default:
            return false; // Enter is the shutter, Esc goes through camera mode's order, letters are camera keys
    }
    if (!windows().handleKey(key, mask, nullptr))
        return false;
    gState.changed = true;
    return true;
}

void SSCameraPanels::runWhere(const std::string& key, int choice)
{
    State& s = gState;
    if (!rmlLive())
        return;
    if (sswhere::Choice(choice) != sswhere::Choice::ResetPlace)
        return; // Float: it floats already; docking and the classic window are greyed here
    scp::erase(s.places, key); // camera mode's first place again (play's is untouched)
    savePlaces();
    s.applied.erase(key); // the next sync puts it at its home
    s.changed = true;
}

void SSCameraPanels::quit()
{
    // Quitting in camera mode (LLAppViewer::cleanupSavedSettings): play's saved windows, as camera mode found them,
    // written at once, so a window shown or opened here never comes back at the next login in play (final review
    // C-I1). Pure data: no RmlUi call.
    State& s = gState;
    if (!windows().active() || !s.tookSaved)
        return;
    windows().restoreSaved(s.saved);
    windows().flushSaved();
}
