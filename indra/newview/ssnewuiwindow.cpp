// #703 The new interface's floating windows (see ssnewuiwindow.h).
#include "llviewerprecompiledheaders.h"
#include "ssnewuiwindow.h"
#include "ssnewuifieldfocus.h" // leaving a field as a click elsewhere does
#include "ssnewuipartsbind.h"
#include <RmlUi/Core/Elements/ElementFormControl.h>   // decision 26: a question asked in the window
#include "llvkhitch.h"
#include "ssnewuidropdown.h"

#include "ssnewuiwindowkinds.h"
#include "ssnewuisettingsroutes.h"
#include "ssnewuiwindowdocs.h"
#include "ssnewuiwindowhead.h"
#include "ssnewuiwindowwhere.h"
#include "ssnewuiwindowroute.h"
#include "ssnewui.h"
#include "llcommandindex.h"
#include "ssnewuikitstyle.h"
#include "ssnewuimenus.h"
#include "llfloaterreg.h"
#include "llfloatersidepanelcontainer.h"
#include "ssrmluiatlas.h"
#include "ssnewuiavatar.h"
#include "ssnewuichatcards.h"
#include "ssnewuiimagegeometry.h"
#include "llmenugl.h"
#include "llstartup.h"
#include "llui.h"
#include "llview.h"
#include "llrender.h"
#include "lllocalcliprect.h"
#include "llviewercontrol.h"
#include "llviewermenu.h"
#include "ssnewuistatus.h"
#include "ssnewuitools.h"
#include "lleventapi.h"
#include "llsdutil.h"
#include "llfocusmgr.h"
#include "lltrans.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Input.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <new>

namespace
{
constexpr char kStateSetting[] = "UINewWindowState";
constexpr float kHeadDp        = 44.f; // folded: .whead (10 + 22 + 10 dp) + the window's 1 dp borders (ssnewuikitstyle.cpp)
constexpr float kWhereMenuDp   = 232.f; // SSNewUIMenus::showActions' width
constexpr float kCascadeDp     = 28.f;

enum class Drag
{
    None,
    Move,
    Resize,
    Own
};

std::vector<SSNewUIWindows::Kind>& kinds()
{
    static std::vector<SSNewUIWindows::Kind> k;
    return k;
}

// The docking overlay (newui-dock.rml, data model "dock"): the snap preview where a dragged panel
// will dock, the dashed outline where it was, and the hint naming the spot (board 6).
struct DockView
{
    bool        snap = false, fl = false, fr = false, fb = false, ghost = false, hint = false, noRoom = false;
    int         sx = 0, sy = 0, sw = 0, sh = 0, gx = 0, gy = 0, gw = 0, gh = 0, hx = 0, hy = 0;
    std::string text;
    bool operator==(const DockView& o) const
    {
        return snap == o.snap && fl == o.fl && fr == o.fr && fb == o.fb && ghost == o.ghost && hint == o.hint && noRoom == o.noRoom &&
               sx == o.sx && sy == o.sy && sw == o.sw && sh == o.sh && gx == o.gx && gy == o.gy && gw == o.gw && gh == o.gh &&
               hx == o.hx && hy == o.hy && text == o.text;
    }
};

const SSNewUIWindows::Kind* kindOf(const std::string& kind)
{
    for (const auto& k : kinds())
        if (k.kind == kind)
            return &k;
    return nullptr;
}

// The tabs at each spot (task 17c), worked out once while the panels' spots, orders and shown marks stay as
// they were (tabsNow): what was read, each spot's panels in tab order, and the one showing there.
struct TabsMemo
{
    std::vector<sswin::TabMember>                          in;
    std::array<std::vector<SSNewUIWindow*>, sswin::kSpots> at;
    std::array<int, sswin::kSpots>                         front{};
};

struct State
{
    Rml::Context*                               context = nullptr;
    SSNewUIWindows::DocumentLoader              load;
    std::vector<std::unique_ptr<SSNewUIWindow>> wins;
    std::vector<std::unique_ptr<SSNewUIWindow>> closing; // documents closed; models removed next frame
    std::vector<int>                            order;   // z order, front last
    std::vector<sswin::Saved>                   saved;
    int                                         nextId   = 1;
    bool                                        savedDirty = false, restored = false, glass = false, changed = true;
    float                                       density  = 1.f;
    sswin::Screen                               screen;
    SSNewUIWindow*                              activeWin = nullptr;
    std::string                                 restoreKey; // the saved key a restored instance takes
    // dragging
    Drag           drag    = Drag::None;
    SSNewUIWindow* dragWin = nullptr;
    S32            x0 = 0, y0 = 0;
    sswin::Rect    r0;
    // a header drag (task 17a): past the threshold (moved); its spot and float rect at the press (a
    // cancel puts them back); the spot under the pointer and whether there is room there
    bool           moved   = false;
    sswin::Spot    spot0   = sswin::Spot::None, drop = sswin::Spot::None;
    sswin::Rect    float0, home0; // home0: where it showed at the press (the outline; a cancel goes back)
    bool           dropRoom = false;
    // docking needs intent (round 5): the zone lights after the pointer rests in it (sswin::DockDwell); the
    // pointer's last place, so a pointer held still lights it on a later frame
    sswin::DockDwell dwell;
    float            dropX = 0.f, dropY = 0.f;
    // a docked panel resized (task 17b): the free edges dragged (sswin::kEdge*), the press on its collapse
    // grip (a click collapses it), its stretch and collapse at the press (a cancel puts them back)
    unsigned       edges = 0;
    bool           foldPress = false, stretch0 = false, collapsed0 = false;
    bool           front0 = false; // the tab showing at its spot at the press (task 17c: a cancel shows it again)
    int            shown0 = 0;     // a tab press: the id of the tab showing before it (a drag-out hands the spot back)
    mutable TabsMemo tabs;         // tabsNow's
    // the spot whose panels were just restored from their tab or unfolded: they keep it, another dock over
    // them floats (relayout), though they still need room of their own (task 17b's re-review)
    sswin::Spot keepSpot = sswin::Spot::None;
    // a tab restore or a grip collapse (by a press): the double click it starts is swallowed until then
    F64 swallowAt = -1.0;
    // docking: what docked panels keep clear of (setKeepClear), the overlay
    std::vector<sswin::Clear> clear;
    bool                      clearDirty = false, layoutDirty = false; // layoutDirty: a dock let go or a panel closed
    Rml::ElementDocument*     dockDoc = nullptr;
    Rml::DataModelHandle      dockModel;
    DockView                  dock, dockShown;
    // the "where it lives" menu (the header's more button): the menu's serial and its panel
    unsigned    whereSerial = 0;
    std::string whereKey;
};
State* gState = nullptr;
// Set around the classic row's open of a classic floater: the open-request handler lets it through.
bool gClassicBypass = false;
} // namespace

SSNewUIClassicProfile::SSNewUIClassicProfile() : was(gClassicBypass) { gClassicBypass = true; }
SSNewUIClassicProfile::~SSNewUIClassicProfile() { gClassicBypass = was; }
SSNewUIClassicWindow::SSNewUIClassicWindow() : was(gClassicBypass) { gClassicBypass = true; }
SSNewUIClassicWindow::~SSNewUIClassicWindow() { gClassicBypass = was; }

namespace
{

// ---- Routing (task 18, decision 12; the table: ssnewuiwindowroute.h) ----
// UINewWindowsDev as read when the windows started (the routing table's development gate; no panel uses it
// since the native chat follows the new interface, 2026-11-27).
bool gChatDevFlag = false;

// The classic floater `floater` could show now with `key` (RLVa's validate signal: @showinv ...; a
// side panel container's canShowPanel). Asked only for routed floaters (it may notify the refusal).
bool classicAllowed(const std::string& floater, const LLSD& key)
{
    if (floater.empty() || !LLFloaterReg::canShowInstance(floater, key))
        return false;
    if ((floater == "people" || floater == "inventory") && !LLFloaterSidePanelContainer::canShowPanel(floater, key))
        return false;
    return true;
}

// The classic nearby chat floater, built but never shown. Classic code that writes into nearby chat
// (system lines such as "X is online", LLHandlerUtil::logToNearbyChat, the chat log) looks it up with
// findTypedInstance and drops the line when it does not exist; classic builds it when Conversations
// restores at login, which does not happen when the native chat stands for it.
void ensureClassicNearbyChat()
{
    if (!LLFloaterReg::findInstance("nearby_chat"))
        LLFloaterReg::getInstance("nearby_chat"); // builds it; nothing is shown
}

// "Append (username) to display names" in the command surface whenever a native panel shows names (People;
// the native chat registers the same command, ssnewuichat.cpp; the index keeps one per id).
void registerNamesCommand()
{
    LLCommandIndex::Entry names;
    names.id        = "newui:display-names";
    names.label     = "Append (username) to display names";
    names.path      = "New interface / Names";
    names.action    = []() { gSavedSettings.setBOOL("UINewShowUsernames", !gSavedSettings.getBOOL("UINewShowUsernames")); };
    names.isChecked = []() { return gSavedSettings.getBOOL("UINewShowUsernames"); };
    LLCommandIndex::addCommand(std::move(names));
}

// Once in world (each frame from sync until then).
void keepClassicNearbyChat()
{
    static bool sDone = false;
    if (sDone || LLStartUp::getStartupState() < STATE_STARTED)
        return;
    sDone = true;
    ensureClassicNearbyChat();
}
// ---- end routing ----

std::string dp(float v) { return std::to_string(int(std::lround(v))) + "dp"; }

sswin::Screen currentScreen()
{
    sswin::Screen s;
    LLView*       root = LLUI::getInstance()->getRootView();
    if (!root)
        return s;
    s.right  = float(root->getRect().getWidth());
    s.bottom = float(root->getRect().getHeight());
    // Under the menu bar while it shows (the status bar is part of it).
    if (gMenuBarView && gMenuBarView->getVisible())
        s.top = std::max(0.f, s.bottom - float(gMenuBarView->calcScreenRect().mBottom));
    // Under the new status bar's row while it shows (the classic row hidden, ssnewuistatus.h).
    if (SSNewUIStatus::instance().active())
        s.top = std::max(s.top, float(SSNewUIStatus::instance().bottomDp()));
    return s;
}

// A kind's default place on the screen (negative x / y count from the right / bottom).
sswin::Rect firstPlace(const State* s, const SSNewUIWindows::Kind* k)
{
    sswin::Rect r = k->place;
    r.x           = r.x < 0 ? s->screen.right + r.x - r.w : s->screen.left + r.x;
    r.y           = r.y < 0 ? s->screen.bottom + r.y - r.h : s->screen.top + r.y;
    return r;
}

// ---- tabs at one spot (task 17c; rule 8.7, decision 3, board 6; the rules in ssnewuiwindowdock.h) ----

std::vector<sswin::TabMember> tabMembers(const State* s)
{
    std::vector<sswin::TabMember> out;
    for (const auto& w : s->wins)
        out.push_back({ w->mId, w->mSpot, w->mTabOrder, w->mTabFront });
    return out;
}

// The tabs at every spot, worked out again only when a panel's spot, order or shown mark (or the set of
// panels) changed since the last call: a compare per panel otherwise, no sort, nothing allocated. Read it
// and let go: a change to a panel's tab state makes the next call work it out again.
const TabsMemo& tabsNow(const State* s)
{
    TabsMemo& m    = s->tabs;
    bool      same = m.in.size() == s->wins.size();
    for (size_t i = 0; same && i < s->wins.size(); ++i)
    {
        const SSNewUIWindow& w = *s->wins[i];
        const sswin::TabMember& t = m.in[i];
        same = t.id == w.mId && t.spot == w.mSpot && t.order == w.mTabOrder && t.front == w.mTabFront;
    }
    if (same)
        return m;
    m.in = tabMembers(s);
    for (int spot = 0; spot < sswin::kSpots; ++spot)
    {
        m.at[size_t(spot)].clear();
        m.front[size_t(spot)] = 0;
        if (spot == 0)
            continue;
        for (int id : sswin::tabsAt(m.in, sswin::Spot(spot)))
            for (const auto& w : s->wins)
                if (w->mId == id)
                    m.at[size_t(spot)].push_back(w.get());
        m.front[size_t(spot)] = sswin::frontAt(m.in, sswin::Spot(spot));
    }
    return m;
}

// The panels docked at `spot`, in tab order (a copy: callers change their tab state while they walk it).
std::vector<SSNewUIWindow*> groupAt(const State* s, sswin::Spot spot)
{
    if (int(spot) <= 0 || int(spot) >= sswin::kSpots)
        return {};
    return tabsNow(s).at[size_t(spot)];
}

// The tabs the shared header at `spot` lists: its panels but a peek (opened by pointing at its pin and not
// kept: it shows beside its pin, and goes; fix round 2).
std::vector<SSNewUIWindow*> stripAt(const State* s, sswin::Spot spot)
{
    std::vector<SSNewUIWindow*> out = groupAt(s, spot);
    out.erase(std::remove_if(out.begin(), out.end(), [](const SSNewUIWindow* m) { return m->mPeek; }), out.end());
    return out;
}

// Docked and the tab showing at its spot (a panel alone there is).
bool isFront(const State* s, const SSNewUIWindow* w)
{
    return s && int(w->mSpot) > 0 && int(w->mSpot) < sswin::kSpots && tabsNow(s).front[size_t(w->mSpot)] == w->mId;
}

// Docked at its spot behind the tab showing there (out beside its pin it shows).
bool tabHidden(const SSNewUIWindow* w)
{
    return gState && w->mSpot != sswin::Spot::None && !w->mBorrowed && tabsNow(gState).front[size_t(w->mSpot)] != w->mId;
}

// Docked, folded to its edge tab and shown there (not out beside its pin): task 17b; of a spot's tabs the
// one showing carries the edge tab.
bool showsTab(const SSNewUIWindow* w)
{
    return w->mSpot != sswin::Spot::None && w->mCollapsed && !w->mBorrowed && (!gState || isFront(gState, w));
}

// It shows now: not folded, not collapsed to its edge tab, not behind another tab (a question takes keys only then).
bool showingNow(const SSNewUIWindow* w)
{
    return !w->mMinimised && !showsTab(w) && !tabHidden(w);
}

// How a panel came to its spot, for joinGroup: dropped there (by drag or menu), opened by the person, brought
// back at login, docked again once there was room, or opened by pointing at its pin.
enum class Join
{
    Drop,
    Open,
    Restore,
    Return,
    Peek // opened by pointing at its pin: behind the shown tab, the spot's state untouched (fix round 1)
};
void showTab(State* s, SSNewUIWindow* w);
void handOff(State* s, SSNewUIWindow* w);
void joinGroup(State* s, SSNewUIWindow* w, Join how);

void apply(SSNewUIWindow* w)
{
    if (!w->doc)
        return;
    const sswin::Rect& r   = w->mRect;
    const bool         tab = showsTab(w);
    w->doc->SetProperty("left", dp(r.x));
    w->doc->SetProperty("top", dp(r.y));
    w->doc->SetProperty("width", dp(r.w));
    // folded: its header alone, at its spot; out beside its pin it shows whole (task 17c fix round 1: a folded
    // spot's tab pointed at comes out with its content)
    const bool folded = w->mMinimised && !tab && !w->mBorrowed;
    w->doc->SetProperty("height", dp(folded ? kHeadDp : r.h));
    w->doc->SetClass("min", folded);
    // docked (board 6): the surface, no border and square corners where it lies on a screen edge
    const bool        docked = w->mSpot != sswin::Spot::None && gState;
    const sswin::Flush f      = docked ? sswin::flush(gState->screen, r) : sswin::Flush{};
    w->doc->SetClass("docked", docked);
    w->doc->SetClass("edge-l", f.left);
    w->doc->SetClass("edge-r", f.right);
    w->doc->SetClass("edge-b", f.bottom);
    // task 17b: at its spot and open, its free edges resize it, the grip shows at its free corner and the
    // collapse grip on its inner edge (the kit's wf-*, wc-*, wfold-*); folded, it is its edge tab
    const bool     atSpot = docked && !w->mBorrowed && !tab && !w->mMinimised;
    const unsigned free   = atSpot ? sswin::freeEdges(w->mSpot) : 0u;
    const unsigned corner = atSpot ? sswin::gripCorner(w->mSpot, w->mStretch) : 0u;
    const unsigned inner  = atSpot ? sswin::innerEdge(w->mSpot) : 0u;
    w->doc->SetClass("wf-l", (free & sswin::kEdgeLeft) != 0);
    w->doc->SetClass("wf-r", (free & sswin::kEdgeRight) != 0);
    w->doc->SetClass("wf-t", (free & sswin::kEdgeTop) != 0);
    w->doc->SetClass("wf-b", (free & sswin::kEdgeBottom) != 0);
    w->doc->SetClass("wc-br", corner == (sswin::kEdgeRight | sswin::kEdgeBottom));
    w->doc->SetClass("wc-bl", corner == (sswin::kEdgeLeft | sswin::kEdgeBottom));
    w->doc->SetClass("wfold-l", inner == sswin::kEdgeLeft);
    w->doc->SetClass("wfold-r", inner == sswin::kEdgeRight);
    w->doc->SetClass("wcollapsed", tab);
    // task 17c: behind the tab showing at its spot it is hidden (display: none, so it takes no pointer and
    // camera mode does not show it again); with others at its spot its header holds their tabs (#wdtabs)
    w->doc->SetClass("wtabhid", tabHidden(w));
    w->doc->SetClass("wtabbed", docked && !w->mBorrowed && !tab && stripAt(gState, w->mSpot).size() > 1);
    if (Rml::Element* t = w->doc->GetElementById("wtab"))
    {
        t->SetClass("left", tab && sswin::leftSide(w->mSpot));
        t->SetClass("right", tab && !sswin::leftSide(w->mSpot));
    }
    w->changed = true;
}

// Its saved entry: where it floats (docked: where it floats again) and its spot. Written to the
// setting only once no drag is running (writeSaved from sync).
void remember(SSNewUIWindow* w, bool open)
{
    State* s = gState;
    if (!s)
        return;
    // docked: its spot; floating for lack of room: the spot it wants (it docks there again once there is
    // room, at the next login too)
    const bool docked = w->mSpot != sswin::Spot::None;
    // collapsed / stretched with it (task 17b), kept while it waits for room too
    const int flags = (w->mCollapsed ? sswin::kSavedCollapsed : 0) | (w->mStretch ? sswin::kSavedStretched : 0);
    sswin::Saved e{ w->key, docked ? w->mFloat : w->mRect, open, w->mMinimised, docked ? int(w->mSpot) : int(w->mWant), flags };
    // its place among the tabs at its spot (kept while it waits for room) and whether it is the one showing
    // (task 17c)
    e.order = docked || w->mWant != sswin::Spot::None ? w->mTabOrder : 0;
    e.front = docked && isFront(s, w);
    sswin::upsert(s->saved, e);
    s->savedDirty = true;
}

void writeSaved(State* s)
{
    if (!s->savedDirty)
        return;
    s->savedDirty = false;
    gSavedSettings.setString(kStateSetting, sswin::encode(s->saved));
}

const sswin::Saved* savedFor(State* s, const std::string& key)
{
    for (const auto& e : s->saved)
        if (e.key == key)
            return &e;
    return nullptr;
}

std::vector<sswin::Rect> otherRects(State* s, const SSNewUIWindow* except)
{
    std::vector<sswin::Rect> out;
    for (const auto& w : s->wins)
        if (w.get() != except)
        {
            sswin::Rect r = w->mRect;
            if (w->mMinimised)
                r.h = kHeadDp;
            out.push_back(r);
        }
    return out;
}

const SSNewUIWindows::Kind* kindFor(const SSNewUIWindow* w) { return kindOf(w->kind); }

// What `w` docked (at `spot`, else its own) keeps clear of: the bars (setKeepClear) and the other spots'
// edge tabs (task 17b: a collapsed panel's tab is the folded pin bar's shape, kept clear the same way; its
// own spot's tab is its own, task 17c).
std::vector<sswin::Clear> clearFor(const State* s, const SSNewUIWindow* w, sswin::Spot spot = sswin::Spot::None)
{
    std::vector<sswin::Clear> out = s->clear;
    if (spot == sswin::Spot::None)
        spot = w->mSpot;
    for (const auto& o : s->wins)
        if (o.get() != w && o->mSpot != sswin::Spot::None && o->mSpot != spot && o->mSpot != w->mSpot && o->mCollapsed &&
            sswin::canCollapse(o->mSpot))
            out.push_back({ o->mDockRect, sswin::leftSide(o->mSpot) ? sswin::Side::Left : sswin::Side::Right });
    return out;
}

// The height of `w`'s header band (dp): from its top to the header's bottom, as laid out (Settings' is taller
// than the kit's); folded, or before its first layout, the kit's kHeadDp.
float headBandDp(const State* s, const SSNewUIWindow* w)
{
    if (w->mMinimised || !w->doc || !s->context)
        return kHeadDp;
    const float          d = s->context->GetDensityIndependentPixelRatio();
    Rml::Element*       h = w->doc->GetElementById("whead");
    if (d <= 0.f || !h || h->GetOffsetHeight() <= 0.f)
        return kHeadDp;
    const float band = (h->GetAbsoluteTop() + h->GetOffsetHeight() - w->doc->GetAbsoluteTop()) / d;
    return band > 0.f && band < 200.f ? band : kHeadDp;
}

// Floating: anywhere its grab strip stays on the screen (the maintainer's review, round 5: tossed mostly
// off an edge, never lost; folded, the same strip). Docked: at its spot at its own size (folded: its
// header; stretched: the full height of its edge; collapsed: its edge tab), clear of the bars
// (ssnewuiwindowdock.h).
void clampWindow(State* s, SSNewUIWindow* w)
{
    const SSNewUIWindows::Kind* k = kindFor(w);
    if (w->mSpot != sswin::Spot::None)
    {
        w->mFloat = sswin::clampGrab(w->mFloat, k ? k->minW : 200.f, k ? k->minH : 120.f, headBandDp(s, w), s->screen);
        const std::vector<sswin::Clear> clear = clearFor(s, w);
        const sswin::Rect at = sswin::dockedRect(s->screen, w->mSpot, w->mFloat.w, w->mMinimised ? kHeadDp : w->mFloat.h, clear,
                                                 w->mStretch && !w->mMinimised);
        w->mOpenRect = at;
        w->mDockRect = w->mCollapsed && sswin::canCollapse(w->mSpot)
                           ? sswin::edgeTabHit(sswin::edgeTab(s->screen, w->mSpot, at, clear), w->mSpot)
                           : at;
        if (!w->mBorrowed)
            w->mRect = w->mDockRect; // (out beside its pin it shows where the pin put it)
        return;
    }
    w->mRect = sswin::clampGrab(w->mRect, k ? k->minW : 200.f, k ? k->minH : 120.f, headBandDp(s, w), s->screen);
}

// The panels docked other than `except`, where they are. A collapsed one keeps its open rect (fix round 1:
// nothing docks where it comes back; the world, the column and the notes still get the room: rightDockDp,
// leftDockDp), and other docks keep clear of its tab (clearFor).
std::vector<sswin::Docked> dockedOthers(const State* s, const SSNewUIWindow* except)
{
    std::vector<sswin::Docked> out;
    for (const auto& o : s->wins)
        if (o.get() != except && o->mSpot != sswin::Spot::None)
            out.push_back({ o->mSpot, o->mCollapsed ? o->mOpenRect : o->mDockRect });
    return out;
}

// Whether `w` at its own size (or `size`) has room at `spot` (ssnewuiwindowdock.h), and where it would sit;
// `stretched`: stretched there.
// A spot that holds other panels (task 17c): room for its tabs' size, grown to `w`'s minimum, and their
// stretch; joining them, it comes open (unfolded).
bool roomFor(const State* s, const SSNewUIWindow* w, sswin::Spot spot, sswin::Rect* at, bool stretched = false,
             const sswin::DockSize* size = nullptr)
{
    const SSNewUIWindows::Kind* k   = kindFor(w);
    const float                 minW = k ? k->minW : 200.f, minH = k ? k->minH : 120.f;
    sswin::Rect                 own = w->mSpot != sswin::Spot::None ? w->mFloat : w->mRect;
    bool                        folded = w->mMinimised;
    if (size)
    {
        own.w = size->w;
        own.h = size->h;
    }
    else if (spot != sswin::Spot::None)
    {
        const SSNewUIWindow* ref = nullptr;
        for (SSNewUIWindow* o : groupAt(s, spot))
            if (o != w && (!ref || isFront(s, o)))
                ref = o;
        if (ref)
        {
            const sswin::DockSize g = sswin::joinSize({ ref->mFloat.w, ref->mFloat.h, ref->mStretch }, minW, minH);
            own.w                   = g.w;
            own.h                   = g.h;
            stretched               = g.stretched;
            folded                  = w->mSpot == spot && w->mMinimised;
        }
    }
    return sswin::roomToDock(s->screen, spot, own.w, folded ? kHeadDp : own.h, minW, folded ? kHeadDp : minH, dockedOthers(s, w),
                             clearFor(s, w, spot), at, stretched && !folded);
}

// How far in the stretched panels on the other side edge from `w`'s reach (rule 2.4: a side stretch leaves
// 320 dp of world).
float stretchedAcross(const State* s, const SSNewUIWindow* w)
{
    float in = 0.f;
    for (const auto& o : s->wins)
        if (o.get() != w && o->mSpot != sswin::Spot::None && o->mSpot != sswin::Spot::Bottom && o->mStretch && !o->mCollapsed &&
            sswin::leftSide(o->mSpot) != sswin::leftSide(w->mSpot))
            in = std::max(in, o->mDockRect.w);
    return in;
}

// Docks `w` at `spot`, floating again at `floatAt` (its own size); None floats it at `floatAt`.
void dockAt(State* s, SSNewUIWindow* w, sswin::Spot spot, const sswin::Rect& floatAt)
{
    if (w->mSpot != spot)
        handOff(s, w); // it leaves its spot: the next tab there shows (task 17c)
    w->mBorrowed  = false;
    w->mWant      = spot; // the person's choice
    w->mStretch   = false; // a new spot: at its own size, open (task 17b)
    w->mCollapsed = false;
    if (spot == sswin::Spot::None)
    {
        w->mSpot = sswin::Spot::None;
        w->mRect = floatAt;
    }
    else
    {
        w->mFloat = floatAt;
        w->mSpot  = spot;
        joinGroup(s, w, Join::Drop); // a spot that holds panels: one of its tabs, the one showing (task 17c)
    }
    clampWindow(s, w);
    apply(w);
    remember(w, true);
    s->changed     = true;
    s->layoutDirty = true; // its old spot may be free for a panel waiting for it
}

// The screen or what docked panels keep clear of changed (or a dock was let go): every docked panel at
// its spot again; one that no longer fits there (below its minimum, over another dock) floats where it
// floated, keeping the spot it wants; one floating for lack of room docks there again once there is
// room. The panel being dragged is the drag's; the panels just restored from their tab or unfolded
// (s->keepSpot) keep their spot, and a dock over them floats keeping its wanted spot (task 17b fix round 1);
// they are tested last, after the others gave way, and float keeping their wanted spot too when they still
// have no room (the screen shrank, or a collapsed panel's open rect reserved the same place: task 17b's
// re-review). A panel docked again joins the tabs at its spot in its own place, behind the one showing.
void relayout(State* s)
{
    const SSNewUIWindow* dragged = s->drag != Drag::None ? s->dragWin : nullptr;
    for (auto& w : s->wins)
        if (w.get() != dragged)
        {
            const sswin::Rect before = w->mRect;
            clampWindow(s, w.get());
            if (w->mRect != before)
                apply(w.get());
        }
    auto noRoom = [&](const SSNewUIWindow* w)
    { return w != dragged && w->mSpot != sswin::Spot::None && !w->mCollapsed && !roomFor(s, w, w->mSpot, nullptr, w->mStretch); };
    auto floatAway = [&](SSNewUIWindow* w)
    {
        handOff(s, w);
        w->mWant     = w->mSpot;
        w->mSpot     = sswin::Spot::None;
        w->mBorrowed = false;
        w->mRect     = w->mFloat;
        clampWindow(s, w);
        apply(w);
        s->changed = true;
    };
    for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
        if (w->mSpot != s->keepSpot && noRoom(w))
            floatAway(w);
    if (s->keepSpot != sswin::Spot::None)
        for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
            if (w->mSpot == s->keepSpot && noRoom(w))
                floatAway(w);
    for (auto& w : s->wins)
        if (w.get() != dragged && w->mSpot == sswin::Spot::None && w->mWant != sswin::Spot::None &&
            ((w->mCollapsed && sswin::canCollapse(w->mWant)) || roomFor(s, w.get(), w->mWant, nullptr, w->mStretch)))
        {
            w->mFloat = w->mRect;
            w->mSpot  = w->mWant;
            joinGroup(s, w.get(), Join::Return);
            clampWindow(s, w.get());
            apply(w.get());
            s->changed = true;
        }
    s->keepSpot = sswin::Spot::None; // (once: they have their spot now)
}

// ---- the docking overlay (board 6) ----

void publishDock(State* s)
{
    if (s->dock == s->dockShown)
        return;
    s->dockShown = s->dock;
    if (s->dockModel)
        s->dockModel.DirtyAllVariables();
    s->changed = true;
}

// A header drag went past its threshold: the overlay in front of every window, the dragged one in
// front of it (the hint and the preview never cover the panel), lit as dragged.
void showDock(State* s, SSNewUIWindow* w)
{
    if (s->dockDoc)
    {
        s->dockDoc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
        s->dockDoc->PullToFront();
    }
    if (w->doc)
    {
        w->doc->PullToFront();
        w->doc->SetClass("dragging", true);
    }
    s->changed = true;
}

void hideDock(State* s, SSNewUIWindow* w)
{
    s->dock     = DockView();
    s->drop     = sswin::Spot::None;
    s->dropRoom = false;
    s->dwell.reset();
    publishDock(s);
    if (s->dockDoc)
        s->dockDoc->Hide();
    if (w && w->doc)
        w->doc->SetClass("dragging", false);
    s->changed = true;
}

// The spot under the pointer (`px` / `py`, dp from the top left) for the dragged `w`: the preview at
// its own size where it would dock, the outline where it was, the hint naming the spot (or saying
// there is no room, with nothing lit).
void previewDrop(State* s, SSNewUIWindow* w, float px, float py)
{
    DockView          v;
    // lit only once the pointer has rested in the zone (round 5: a window tossed at an edge does not dock)
    s->dropX               = px;
    s->dropY               = py;
    const sswin::Spot spot = s->dwell.update(sswin::dropZone(s->screen, px, py), LLTimer::getTotalSeconds());
    sswin::Rect       at;
    const bool        room = spot != sswin::Spot::None && roomFor(s, w, spot, &at);
    s->drop                = spot;
    s->dropRoom            = room;
    if (spot != sswin::Spot::None)
    {
        // a spot that holds panels: the dragged one joins them as a tab (task 17c), the hint says so and
        // names them; the preview is their rect (roomFor: their size)
        std::vector<std::string> there;
        for (const SSNewUIWindow* m : groupAt(s, spot))
            if (m != w)
                there.push_back(m->title);
        v.hint   = true;
        v.noRoom = !room;
        v.text   = there.empty() ? sswin::hintText(spot, room) : sswin::tabHintText(room, there);
        // its size as laid out (the same words last frame), else an estimate for the first frame
        float         hw = 0.f, hh = 24.f;
        const float   d  = s->context ? s->context->GetDensityIndependentPixelRatio() : 0.f;
        Rml::Element* e  = s->dockDoc ? s->dockDoc->GetElementById("dhint") : nullptr;
        if (e && d > 0.f && s->dockShown.hint && s->dockShown.text == v.text && e->GetOffsetWidth() > 0.f)
        {
            hw = e->GetOffsetWidth() / d;
            hh = e->GetOffsetHeight() / d;
        }
        if (hw <= 0.f)
            hw = 5.5f * float(v.text.size()) + 18.f;
        sswin::Rect shown = w->mRect;
        if (w->mMinimised)
            shown.h = kHeadDp;
        const sswin::Rect h = sswin::hintRect(s->screen, shown, hw, hh);
        v.hx                = int(std::lround(h.x));
        v.hy                = int(std::lround(h.y));
    }
    if (room)
    {
        const sswin::Flush f = sswin::flush(s->screen, at);
        v.snap               = true;
        v.fl                 = f.left;
        v.fr                 = f.right;
        v.fb                 = f.bottom;
        v.sx                 = int(std::lround(at.x));
        v.sy                 = int(std::lround(at.y));
        v.sw                 = int(std::lround(at.w));
        v.sh                 = int(std::lround(at.h));
        // where it was (decision 3: a dashed outline marks it)
        v.ghost = true;
        v.gx    = int(std::lround(s->home0.x));
        v.gy    = int(std::lround(s->home0.y));
        v.gw    = int(std::lround(s->home0.w));
        v.gh    = int(std::lround(w->mMinimised ? kHeadDp : s->home0.h));
    }
    s->dock = v;
    publishDock(s);
}

bool bindDock(State* s)
{
    Rml::DataModelConstructor m = s->context->CreateDataModel("dock");
    if (!m)
        return false;
    DockView& v = s->dockShown;
    m.Bind("snapOn", &v.snap);
    m.Bind("snapFl", &v.fl);
    m.Bind("snapFr", &v.fr);
    m.Bind("snapFb", &v.fb);
    m.Bind("snapX", &v.sx);
    m.Bind("snapY", &v.sy);
    m.Bind("snapW", &v.sw);
    m.Bind("snapH", &v.sh);
    m.Bind("ghostOn", &v.ghost);
    m.Bind("ghostX", &v.gx);
    m.Bind("ghostY", &v.gy);
    m.Bind("ghostW", &v.gw);
    m.Bind("ghostH", &v.gh);
    m.Bind("hintOn", &v.hint);
    m.Bind("hintNo", &v.noRoom);
    m.Bind("hintX", &v.hx);
    m.Bind("hintY", &v.hy);
    m.Bind("hintText", &v.text);
    s->dockModel = m.GetModelHandle();
    return true;
}

void setActive(State* s, SSNewUIWindow* w)
{
    if (s->activeWin == w)
        return;
    if (s->activeWin)
    {
        s->activeWin->closeMenu(); // (a window that lets go closes its menu, decision 26)
        s->activeWin->active = false;
        s->activeWin->dirty("active");
        if (s->activeWin->doc)
            s->activeWin->doc->SetClass("active", false);
    }
    s->activeWin = w;
    if (w)
    {
        w->active = true;
        w->dirty("active");
        if (w->doc)
            w->doc->SetClass("active", true);
    }
    s->changed = true;
}

void raiseWindow(State* s, SSNewUIWindow* w)
{
    sswin::raise(s->order, w->mId);
    if (w->doc)
        w->doc->PullToFront();
    s->changed = true;
}

// A field of `w`'s own that types gives the keyboard back (blurred, as Esc does): `w` folded to its edge tab
// or hidden behind another tab, nothing types into a line no one sees (task 17b fix round 1, task 17c).
void dropFocus(State* s, SSNewUIWindow* w)
{
    if (Rml::Element* f = s->context ? s->context->GetFocusElement() : nullptr; f && w->doc && f != w->doc && f->GetOwnerDocument() == w->doc)
    {
        ssnewui::leaveField(f);
        gFocusMgr.setKeyboardFocus(nullptr);
    }
}

// A field of `w`'s own has the keyboard.
bool hasFocus(const State* s, const SSNewUIWindow* w)
{
    const Rml::Element* f = s->context ? s->context->GetFocusElement() : nullptr;
    return f && w->doc && f != w->doc && f->GetOwnerDocument() == w->doc;
}

// `w` (docked) is the tab showing at its spot; the others there go behind it: hidden, not active, their
// fields' keyboard given back. Saved: the shown tab comes back at the next login.
void showTab(State* s, SSNewUIWindow* w)
{
    if (w->mSpot == sswin::Spot::None)
        return;
    for (SSNewUIWindow* m : groupAt(s, w->mSpot))
    {
        m->mTabFront = m == w;
        if (m == w)
            w->mPeek = false; // shown (kept): one of the spot's tabs
        if (m != w)
        {
            dropFocus(s, m);
            if (s->activeWin == m)
                setActive(s, nullptr);
        }
    }
    for (SSNewUIWindow* m : groupAt(s, w->mSpot))
    {
        apply(m);
        remember(m, true);
    }
    s->changed = true;
}

// `w` leaves its spot (closed, dragged out, docked elsewhere, floated): when it was the tab showing there the
// next shows, the one before when it was the last (decision 3, rule 8.7). Called before it leaves.
void handOff(State* s, SSNewUIWindow* w)
{
    if (w->mSpot == sswin::Spot::None)
        return;
    const bool             front = isFront(s, w);
    // the tabs it may hand to: not a panel out beside its pin (a peek, or a tab pointed at), which would
    // leave the spot empty (fix round 2)
    std::vector<sswin::TabMember> members = tabMembers(s);
    for (sswin::TabMember& t : members)
        for (const auto& o : s->wins)
            if (o->mId == t.id && o.get() != w && o->mBorrowed)
                t.spot = sswin::Spot::None;
    const std::vector<int> tabs = sswin::tabsAt(members, w->mSpot);
    w->mTabFront                 = false;
    if (!front || tabs.size() < 2)
        return;
    const int next = sswin::nextFront(tabs, w->mId);
    for (const auto& o : s->wins)
        if (o.get() != w && o->mSpot == w->mSpot)
        {
            o->mTabFront = o->mId == next;
            apply(o.get());
            if (o->mId == next)
                remember(o.get(), true);
        }
    s->changed = true;
}

// `w`, just docked at its spot (mSpot set), joins the panels there as one of their tabs (rule 8.7). Dropped
// there it takes the last place; opened, brought back or docked again it keeps its own (a panel without one
// takes the last). The spot's size (grown to its minimum), stretch, collapse and fold are the tabs': dropped
// or opened, it shows and the spot comes open and unfolded; brought back at login it shows if it showed
// then; docked again it stays behind the one showing.
void joinGroup(State* s, SSNewUIWindow* w, Join how)
{
    if (w->mSpot == sswin::Spot::None)
        return;
    w->mPeek = false; // (a peek: set again below)
    std::vector<SSNewUIWindow*> others;
    for (SSNewUIWindow* m : groupAt(s, w->mSpot))
        if (m != w)
            others.push_back(m);
    if (how == Join::Drop || w->mTabOrder <= 0)
    {
        std::vector<int> orders;
        for (const SSNewUIWindow* m : others)
            orders.push_back(m->mTabOrder);
        for (const sswin::Saved& e : s->saved)
            if (e.key != w->key && e.spot == int(w->mSpot))
                orders.push_back(e.order);
        w->mTabOrder = sswin::joinOrder(orders);
    }
    // docked again while the person works in it (active, or a field of its own typing): it shows rather than
    // hide under their hands (fix round 1)
    const bool busy  = how == Join::Return && (s->activeWin == w || hasFocus(s, w));
    const bool shows = how == Join::Drop || how == Join::Open || (how == Join::Restore && w->mTabFront) || busy || others.empty();
    if (!others.empty())
    {
        const SSNewUIWindow* ref = others.front();
        for (const SSNewUIWindow* m : others)
            if (isFront(s, m))
                ref = m;
        const SSNewUIWindows::Kind* k = kindFor(w);
        const sswin::DockSize size = sswin::joinSize({ ref->mFloat.w, ref->mFloat.h, ref->mStretch }, k ? k->minW : 200.f, k ? k->minH : 120.f);
        const bool collapsedNow = ref->mCollapsed, foldedNow = ref->mMinimised;
        if (how == Join::Peek)
        {
            // it alone takes the spot's state; the tabs there stay as they are (it shows beside its pin, and goes
            // when the pointer leaves)
            w->mFloat.w   = size.w;
            w->mFloat.h   = size.h;
            w->mStretch   = size.stretched;
            w->mCollapsed = collapsedNow && sswin::canCollapse(w->mSpot);
            w->mMinimised = foldedNow;
            w->mTabFront  = false;
            w->mPeek      = true; // not one of their tabs until kept
            return;
        }
        others.push_back(w);
        for (SSNewUIWindow* m : others)
        {
            m->mFloat.w  = size.w;
            m->mFloat.h  = size.h;
            m->mStretch  = size.stretched;
            m->mBorrowed = m == w ? false : m->mBorrowed;
            if (how == Join::Drop || how == Join::Open)
                m->mCollapsed = m->mMinimised = false;
            else
            {
                m->mCollapsed  = collapsedNow && sswin::canCollapse(m->mSpot);
                m->mMinimised = foldedNow;
            }
        }
        if ((how == Join::Drop || how == Join::Open) && collapsedNow)
            s->keepSpot = w->mSpot; // the spot comes open where it was reserved
        for (SSNewUIWindow* m : others)
            if (m != w)
            {
                clampWindow(s, m);
                apply(m);
                remember(m, true);
            }
        s->layoutDirty = true;
    }
    w->mTabFront = shows;
    if (shows)
        showTab(s, w);
    else
    {
        // behind the shown tab: as showTab does to the others
        dropFocus(s, w);
        if (s->activeWin == w)
            setActive(s, nullptr);
    }
}

// The shared header's tabs (#wdtabs, board 6's People | Settings): each docked panel with others at its spot
// lists their titles in tab order, the one showing marked "on". Written only when they changed (a title, the
// order, the one showing); a tab is pressed by the framework (mouseDown), never focused.
void refreshTabs(State* s)
{
    for (const auto& w : s->wins)
    {
        std::vector<SSNewUIWindow*> group;
        if (w->mSpot != sswin::Spot::None && !w->mBorrowed)
            group = stripAt(s, w->mSpot);
        if (group.size() < 2)
            group.clear();
        // their labels: the titles, two instances of one kind told apart by their number (fix round 1)
        std::vector<std::string> titles, keys;
        for (const SSNewUIWindow* m : group)
        {
            titles.push_back(m->title);
            keys.push_back(m->key);
        }
        const std::vector<std::string> labels = sswin::tabLabels(titles, keys);
        std::string sig;
        for (size_t i = 0; i < group.size(); ++i)
            sig += group[i]->key + '\x1f' + labels[i] + (isFront(s, group[i]) ? "\x1f" "1\x1e" : "\x1f" "0\x1e");
        if (sig == w->mTabsSig)
            continue;
        w->mTabsSig = sig;
        if (Rml::Element* e = w->doc ? w->doc->GetElementById("wdtabs") : nullptr)
        {
            std::string rml;
            for (size_t i = 0; i < group.size(); ++i)
            {
                const std::string label = SSNewUIKit::escapeText(labels[i]); // (the tooltip: a long title is cut short)
                rml += std::string("<div class=\"wdtab") + (isFront(s, group[i]) ? " on" : "") + "\" wkey=\"" +
                       SSNewUIKit::escapeText(group[i]->key) + "\" title=\"" + label + "\">" + label + "</div>";
            }
            e->SetInnerRML(rml);
        }
        apply(w.get());
    }
}

// The tab in the shared header under `hover` (inside `stop`, the shown panel's document): its panel, one of
// the panels docked at `w`'s spot.
SSNewUIWindow* tabAt(State* s, const SSNewUIWindow* w, Rml::Element* hover, Rml::Element* stop)
{
    for (Rml::Element* e = hover; e && e != stop; e = e->GetParentNode())
        if (e->IsClassSet("wdtab"))
        {
            const Rml::String key = e->GetAttribute<Rml::String>("wkey", "");
            for (SSNewUIWindow* m : groupAt(s, w->mSpot))
                if (m->key == key)
                    return m;
            return nullptr;
        }
    return nullptr;
}

// Folds `w` to its header, or unfolds it (a double click on the header, the event API); docked, its spot's
// tabs with it.
void foldPanel(State* s, SSNewUIWindow* w, bool folded)
{
    std::vector<SSNewUIWindow*> group = w->mSpot != sswin::Spot::None ? groupAt(s, w->mSpot) : std::vector<SSNewUIWindow*>{ w };
    for (SSNewUIWindow* m : group)
    {
        if (folded)
            m->closeMenu(); // (a folded window's menu would be hidden but live)
        m->mMinimised = folded;
        clampWindow(s, m); // (docked: its folded header at its spot)
        apply(m);
        remember(m, true);
    }
    if (w->mSpot != sswin::Spot::None)
    {
        s->layoutDirty = true; // a docked panel folded: room for a waiting one (task 17b)
        if (!folded)
            s->keepSpot = w->mSpot; // unfolded: it keeps its spot, a dock that took the room floats (fix round 1)
    }
}

// The model's name in this instance's document: "inv" for the first, "inv2" ... after it.
std::string withModel(const char* rml, const std::string& base, const std::string& name)
{
    std::string       s    = rml;
    const std::string from = "data-model=\"" + base + "\"";
    const size_t      at   = s.find(from);
    if (at != std::string::npos && name != base)
        s.replace(at, from.size(), "data-model=\"" + name + "\"");
    return s;
}

bool loadDocument(State* s, SSNewUIWindow* w)
{
    std::string rml = withModel(w->rml(), w->model(), w->mModelName);
    // decision 26: the parts the framework draws in every window (a question's card, the context menu), first in the
    // model's element
    if (!ssparts::withWindowParts(rml, w->mModelName))
        LL_WARNS("RmlUi") << "New interface: window " << w->key << " has no model element for its questions" << LL_ENDL;
    const std::string name = "newui-" + w->key + ".rml";
    Rml::ElementDocument* doc = s->load(rml.c_str(), name.c_str());
    if (!doc)
        return false;
    w->doc = doc;
    // the edge tab it folds to (task 17b): the folded pin bar's (.edgetab.side), shown only while collapsed
    if (Rml::Element* tab = doc->AppendChild(doc->CreateElement("div")))
    {
        tab->SetId("wtab");
        tab->SetClassNames("wtab edgetab side");
        tab->SetInnerRML("<div class=\"etface\"><div class=\"etgrip\"></div></div>");
    }
    doc->SetClass("window", true);
    doc->SetClass("glass", s->glass);
    doc->SetClass("active", w->active);
    apply(w);
    doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    return true;
}

void destroyClosing(State* s)
{
    for (auto& w : s->closing)
        if (s->context)
            s->context->RemoveDataModel(w->mModelName);
    s->closing.clear();
}
} // namespace

// The windows over the event API ("NewUI"): scripts, tests and the developer test channel open,
// place and close them without a pointer (review screenshots on a test box). Every op replies.
class NewUIListener final : public LLEventAPI
{
public:
    NewUIListener() : LLEventAPI("NewUI", "The new interface's native windows (#703) and its tool grid")
    {
        add("open", "[\"kind\"]: chat | people | inventory; [\"arg\"]: what to show (a conversation's session id, \"nearby\"); [\"fresh\"]: a new instance",
            &NewUIListener::openOp, llsd::map("kind", LLSD()));
        add("close", "[\"key\"]: the window (\"chat\", \"inventory.2\")", &NewUIListener::closeOp, llsd::map("key", LLSD()));
        add("place", "[\"key\"], [\"x\"], [\"y\"], [\"w\"], [\"h\"] in UI units (snapped to nothing, kept on screen)", &NewUIListener::placeOp,
            llsd::map("key", LLSD()));
        add("minimise", "[\"key\"], [\"on\"]", &NewUIListener::minimiseOp, llsd::map("key", LLSD()));
        add("dock",
            "[\"key\"], [\"spot\"]: 0 float, 1 left, 2 right, 3 bottom, 4 top-left, 5 top-right, 6 bottom-left, 7 bottom-right "
            "(as a drop there: at its own size; fails without room)",
            &NewUIListener::dockOp, llsd::map("key", LLSD()));
        add("collapse", "[\"key\"], [\"on\"] (default true): a panel docked at a side edge or in a corner folded to its edge tab, or back (fails otherwise)",
            &NewUIListener::collapseOp, llsd::map("key", LLSD()));
        add("list", "the open windows, front last: key, rect, minimised, active, spot, collapsed, stretched, tab (its tab order at its spot), hidden (behind another tab)",
            &NewUIListener::listOp);
        add("peek", "[\"on\"]: the tool grid opens as if hovered (tests without a pointer)", &NewUIListener::peekOp);
        add("input",
            "[\"key\"]: a window; the rest is what a pointer / keyboard would do there, per window: "
            "chat {line, send, tab}; people {view, filter, select, menu}; inventory {view, filter, select, toggle, menu}",
            &NewUIListener::inputOp, llsd::map("key", LLSD()));
    }

private:
    void reply(const LLSD& event, bool ok, const std::string& error = std::string()) const
    {
        LLSD r = llsd::map("ok", ok);
        if (!error.empty())
            r["error"] = error;
        sendReply(r, event);
    }
    void openOp(const LLSD& event) const
    {
        const bool ok = SSNewUIWindows::instance().open(event["kind"].asString(), event["arg"].asString(), event["fresh"].asBoolean());
        reply(event, ok, ok ? std::string() : "not open (no such kind, or it is off)");
    }
    void closeOp(const LLSD& event) const
    {
        SSNewUIWindow* w = SSNewUIWindows::instance().find(event["key"].asString());
        if (w)
            SSNewUIWindows::instance().close(w);
        reply(event, w != nullptr, w ? std::string() : "no such window");
    }
    void placeOp(const LLSD& event) const;
    void minimiseOp(const LLSD& event) const;
    void dockOp(const LLSD& event) const
    {
        SSNewUIWindow* w = SSNewUIWindows::instance().find(event["key"].asString());
        if (!w)
            return reply(event, false, "no such window");
        const bool ok = SSNewUIWindows::instance().dock(w, sswin::validSpot(event["spot"].asInteger()));
        reply(event, ok, ok ? std::string() : "no room there");
    }
    void listOp(const LLSD& event) const;
    void collapseOp(const LLSD& event) const
    {
        SSNewUIWindow* w = SSNewUIWindows::instance().find(event["key"].asString());
        if (!w)
            return reply(event, false, "no such window");
        const bool ok = SSNewUIWindows::instance().collapse(w, event.has("on") ? event["on"].asBoolean() : true);
        reply(event, ok, ok ? std::string() : "not docked at a side edge or a corner");
    }
    void inputOp(const LLSD& event) const
    {
        SSNewUIWindow* w = SSNewUIWindows::instance().find(event["key"].asString());
        const bool     ok = w && w->onTest(event);
        if (w)
            w->changed = true;
        reply(event, ok, ok ? std::string() : "no such window, or nothing it takes");
    }
    void peekOp(const LLSD& event) const
    {
        SSNewUITools::instance().setPeek(event["on"].asBoolean());
        reply(event, true);
    }
};
std::unique_ptr<NewUIListener> gListener;

// ---- SSNewUIWindow ----

void SSNewUIWindow::dirty(const char* variable)
{
    if (handle)
        handle.DirtyVariable(variable);
    changed = true;
}

// ---- decision 26: a question asked over the window's own body ----
void SSNewUIWindow::ask(ssparts::Question q)
{
    const bool was = asking();
    mQuestions.push(std::move(q));
    if (was)
        return; // it waits behind the one showing
    mAskedAt = LLTimer::getTotalSeconds();
    // the question shows, in front, with the keys: its menu closes, a folded / collapsed / hidden-tab window comes back
    // into view and is the active one, and no field of it keeps the keyboard under the card (final review I1, I2, M6)
    closeMenu();
    if (State* s = gState)
    {
        SSNewUIWindows::instance().bringToView(this);
        dropFocus(s, this);
        s->changed = true;
    }
    showQuestion();
}

void SSNewUIWindow::answerQuestion(int index)
{
    if (!mQuestions.answer(index)) // (taken off before its callback runs: the callback may ask again or close)
        return;
    if (asking())
        mAskedAt = LLTimer::getTotalSeconds();
    showQuestion();
}

void SSNewUIWindow::showQuestion()
{
    ssparts::viewOf(mQuestions, mQuestionView);
    for (const char* v : { "wdlgOn", "wdlgTitle", "wdlgMsg", "wdlgButtons" })
        dirty(v);
}

void SSNewUIWindow::showMenu(std::vector<ssparts::MenuRow> rows, float xDp, float yDp, std::function<void(int row)> pick,
                             float widthDp, bool byKeys)
{
    // its room: the screen, in the window's own coordinates (the owner, 2026-11-30: a menu spills past its window, as the
    // old ones did), 4 dp in from its edges; drawn by the window's own document, so a window out on its own (the host
    // merge) keeps it to itself instead
    ssparts::MenuBounds room{ 0.f, 0.f, mRect.w, mRect.h };
    if (Rml::Context* c = doc ? doc->GetContext() : nullptr)
        if (const float d = c->GetDensityIndependentPixelRatio(); d > 0.f)
        {
            const float x0 = doc->GetAbsoluteLeft() / d, y0 = doc->GetAbsoluteTop() / d;
            if (gState && gState->screen.width() > 0.f && gState->screen.height() > 0.f)
                room = ssparts::roomOn(gState->screen, gState->clear, x0, y0); // under the top bar, clear of the others
            else
            {
                const float sw = float(c->GetDimensions().x) / d, sh = float(c->GetDimensions().y) / d;
                room = { 4.f - x0, 4.f - y0, sw - 4.f - x0, sh - 4.f - y0 };
            }
        }
    ssparts::menuViewOf(rows, xDp, yDp, room, mMenuView, widthDp, byKeys);
    mMenuPick = mMenuView.on ? std::move(pick) : nullptr;
    dirty("wmenuOn");
    dirty("wmenuLevels");
}

void SSNewUIWindow::closeMenu()
{
    if (!mMenuView.on)
        return;
    ssparts::closeMenuView(mMenuView);
    mMenuPick = nullptr;
    dirty("wmenuOn");
    dirty("wmenuLevels");
}

void SSNewUIWindow::pickMenu(int depth, int row)
{
    if (!mMenuView.on || depth < 0 || size_t(depth) >= mMenuView.levels.size())
        return;
    const ssparts::MenuLevel& l = mMenuView.levels[size_t(depth)];
    if (row < 0 || size_t(row) >= l.rows.size() || !ssparts::pickable(l.rows[size_t(row)]))
        return;
    if (l.rows[size_t(row)].branch) // a branch: its submenu (already open under the pointer: it stays)
    {
        hoverMenu(depth, row);
        return;
    }
    std::function<void()>    run  = l.rows[size_t(row)].run;
    std::function<void(int)> pick = depth == 0 ? std::move(mMenuPick) : nullptr;
    closeMenu(); // (closed first: the row may open another menu)
    if (run)
        run();
    else if (pick)
        pick(row);
}

void SSNewUIWindow::hoverMenu(int depth, int row)
{
    if (!mMenuView.on || depth < 0 || size_t(depth) >= mMenuView.levels.size())
        return;
    syncMenuScroll();
    const size_t n = mMenuView.levels.size();
    const int    hot = mMenuView.levels[size_t(depth)].hot, open = mMenuView.levels[size_t(depth)].open;
    ssparts::menuHover(mMenuView, depth, row);
    if (n != mMenuView.levels.size() || hot != mMenuView.levels[size_t(depth)].hot || open != mMenuView.levels[size_t(depth)].open)
        dirty("wmenuLevels");
}

void SSNewUIWindow::scrollMenuHot()
{
    if (!doc || mMenuView.levels.empty() || mMenuView.levels.back().hot < 0)
        return;
    const ssparts::MenuLevel& l = mMenuView.levels.back();
    Rml::Element*             wrap = doc->GetElementById("wmenu");
    const float               d    = doc->GetContext() ? doc->GetContext()->GetDensityIndependentPixelRatio() : 0.f;
    if (!wrap || d <= 0.f)
        return;
    Rml::ElementList levels;
    wrap->QuerySelectorAll(levels, ".wmenu");
    if (size_t(l.depth) >= levels.size())
        return; // (a level not laid out yet opened at its top: its first rows show)
    Rml::Element* e      = levels[size_t(l.depth)];
    const float   top    = ssparts::rowTop(l, l.hot) * d, bottom = top + float(sskit::kRowDp) * d;
    const float   scroll = e->GetScrollTop(), view = e->GetClientHeight();
    if (top < scroll)
        e->SetScrollTop(top);
    else if (bottom > scroll + view)
        e->SetScrollTop(bottom - view);
}

void SSNewUIWindow::syncMenuScroll()
{
    Rml::Element* wrap = doc ? doc->GetElementById("wmenu") : nullptr;
    const float   d    = doc && doc->GetContext() ? doc->GetContext()->GetDensityIndependentPixelRatio() : 0.f;
    if (!wrap || d <= 0.f)
        return;
    Rml::ElementList levels;
    wrap->QuerySelectorAll(levels, ".wmenu");
    for (size_t i = 0; i < levels.size() && i < mMenuView.levels.size(); ++i)
        mMenuView.levels[i].scroll = levels[i]->GetScrollTop() / d;
}

void SSNewUIWindow::backOutMenu()
{
    if (ssparts::menuCloseSub(mMenuView)) // the deepest submenu first, one level at a time
        dirty("wmenuLevels");
    else
        closeMenu();
}

void SSNewUIWindow::setTitle(const std::string& t)
{
    if (t == title)
        return;
    title = t;
    dirty("title");
}

void SSNewUIWindow::setHeadStatus(const std::string& s)
{
    if (s == wstatus)
        return;
    wstatus = s;
    dirty("wstatus");
}

int SSNewUIWindow::visibleRows(const char* id, float rowDp, int most) const
{
    Rml::Element* e = doc ? doc->GetElementById(id) : nullptr;
    Rml::Context* c = doc ? doc->GetContext() : nullptr;
    if (!e || !c || rowDp <= 0.f)
        return 1;
    const float d = c->GetDensityIndependentPixelRatio();
    return ssparts::listRows(d > 0.f ? e->GetClientHeight() / d : 0.f, rowDp, most); // the shared list measure (decision 26)
}

bool SSNewUIWindow::pointerIn(const Rml::Event& event, const char* id, float& xDp, float& yDp, float& wDp, float& hDp) const
{
    Rml::Element* e = doc ? doc->GetElementById(id) : nullptr;
    Rml::Context* c = doc ? doc->GetContext() : nullptr;
    if (!e || !c)
        return false;
    const float d = c->GetDensityIndependentPixelRatio();
    xDp           = (event.GetParameter<float>("mouse_x", 0.f) - e->GetAbsoluteLeft()) / d;
    yDp           = (event.GetParameter<float>("mouse_y", 0.f) - e->GetAbsoluteTop()) / d;
    wDp           = e->GetClientWidth() / d;
    hDp           = e->GetClientHeight() / d;
    return true;
}

int SSNewUIWindow::buttonOf(const Rml::Event& event) { return event.GetParameter<int>("button", 0); }

void NewUIListener::placeOp(const LLSD& event) const
{
    State*         s = gState;
    SSNewUIWindow* w = SSNewUIWindows::instance().find(event["key"].asString());
    if (!s || !w)
        return reply(event, false, "no such window");
    w->mRect = { F32(event["x"].asReal()), F32(event["y"].asReal()), F32(event["w"].asReal()), F32(event["h"].asReal()) };
    handOff(s, w); // (leaving its spot: the next tab there shows)
    w->mSpot = w->mWant = sswin::Spot::None; // placed by hand: floating
    w->mBorrowed = false;
    w->mStretch = w->mCollapsed = false;
    clampWindow(s, w);
    apply(w);
    remember(w, true);
    reply(event, true);
}

void NewUIListener::minimiseOp(const LLSD& event) const
{
    State*         s = gState;
    SSNewUIWindow* w = SSNewUIWindows::instance().find(event["key"].asString());
    if (!s || !w)
        return reply(event, false, "no such window");
    foldPanel(s, w, event["on"].asBoolean()); // (docked: its spot's tabs with it)
    reply(event, true);
}

void NewUIListener::listOp(const LLSD& event) const
{
    LLSD out = LLSD::emptyArray();
    if (State* s = gState)
        for (int id : s->order)
            for (const auto& w : s->wins)
                if (w->mId == id)
                    out.append(llsd::map("key", w->key, "x", w->mRect.x, "y", w->mRect.y, "w", w->mRect.w, "h", w->mRect.h, "minimised",
                                         w->mMinimised, "active", w->active, "spot", int(w->mSpot), "collapsed", w->mCollapsed,
                                         "stretched", w->mStretch, "tab", w->mTabOrder, "hidden", tabHidden(w.get())));
    sendReply(llsd::map("ok", true, "windows", out), event);
}

// ---- SSNewUIWindows ----

SSNewUIWindows& SSNewUIWindows::instance()
{
    static SSNewUIWindows w;
    return w;
}

void SSNewUIWindows::registerKind(const Kind& kind)
{
    for (auto& k : kinds())
        if (k.kind == kind.kind)
        {
            k = kind;
            return;
        }
    kinds().push_back(kind);
}

bool SSNewUIWindows::active() const { return gState != nullptr; }

// ---- Routing (task 18) ----
ssroute::State SSNewUIWindows::routeState() const
{
    ssroute::State state;
    state.newUi     = gState != nullptr;
    state.abandoned = SSNewUI::abandoned();
    state.devFlag   = gChatDevFlag;
    state.bypass    = gClassicBypass;
    state.loginRestore = LLFloaterReg::restoringVisible();
    return state;
}

ssroute::State ssNewUIRouteState() { return SSNewUIWindows::instance().routeState(); }

bool SSNewUIWindows::nativeOn(const std::string& kind) const
{
    // The routing table decides every kind but the maintainer's Settings and its metric monitors, which
    // are on whenever the new interface runs (reached through ssprefs::settingsDestination).
    const ssroute::State state = routeState();
    if (kind != "preferences" && kind != "settings_monitor")
        return ssroute::nativeOn(kind, state);
    return state.newUi && !state.abandoned;
}

bool SSNewUIWindows::routes(const std::string& kind) const { return ssroute::routes(kind, routeState()); }

bool SSNewUIWindows::canOpen(const std::string& kind) const
{
    // A kind with no classic floater in the routing table (Settings) has no RLVa refusal to mirror.
    const std::string classic = ssroute::classicFloater(kind);
    return nativeOn(kind) && (classic.empty() || classicAllowed(classic, LLSD()));
}
// ---- end routing ----

bool SSNewUIWindows::start(Rml::Context* context, const DocumentLoader& load)
{
    if (gState || !context)
        return gState != nullptr;
    State* s = new (std::nothrow) State();
    if (!s)
        return false;
    s->context = context;
    s->load    = load;
    s->saved   = sswin::decode(gSavedSettings.getString(kStateSetting));
    s->screen  = currentScreen();
    gState     = s;
    // The docking overlay (hidden until a header drag; not fatal: panels still move and float).
    if (bindDock(s))
        s->dockDoc = load(SSNewUIWindowDocs::kDockRml, "newui-dock.rml");
    ssnewui::registerNativeImageDecorators();
    gChatDevFlag = gSavedSettings.getBOOL("UINewWindowsDev"); // (task 18: the native chat's flag, read at start)
    ssNewUIRegisterWindows(*this, nativeOn("chat"));
    if (nativeOn("people"))
        registerNamesCommand(); // (People shows names too: ssnewuiavatar.cpp)
    // Every open request (LLFloaterReg, side panels, the conversation hooks) goes through here. The
    // settings floaters (ssnewuisettingsroutes.h) open the native Settings whenever the new interface
    // runs; every other one goes through the routing table (task 18, ssnewuiwindowroute.h): People
    // opens natively, chat on its flag, the rest classic. Installed only while the windows run: the
    // classic interface is untouched.
    LLFloaterReg::setOpenRequestHandler([](std::string_view name, const LLSD& key, bool toggle)
    {
        if (gClassicBypass) return false; // the classic row: its classic floater opens
        const std::string floater(name);
        const char*       settingsTarget = ssprefs::settingsDestination(name);
        const bool        preferences    = settingsTarget != nullptr;
        const char*       kind           = "preferences";
        ssroute::Route    route;
        // #703 Before login the settings floaters open classic (nothing of the new interface shows on the login
        // screen, and the interface may still change at login).
        if (preferences && LLStartUp::getStartupState() < STATE_STARTED) return false;
        if (preferences)
        {
            if (!SSNewUIWindows::instance().active()) return false;
            if (!LLFloaterReg::canShowInstance(floater, key)) return true;
        }
        else
        {
            const ssroute::State state = SSNewUIWindows::instance().routeState();
            route = ssroute::route(floater, state);
            if (!route.native()) return false;
            // a group's window shows an existing group: creating one stays classic
            if (name == "group_profile" &&
                ((key.has("group_id") ? key["group_id"].asUUID() : key.asUUID()).isNull() || (key.has("action") && key["action"].asString() == "create")))
                return false;
            if (name == "appearance")
            {
                // decision 22: the request's type picks the outfit chooser's view or Edit outfit; the wearable
                // editor, and everything while the classic floater is busy, stays classic (ssroute::appearanceTarget)
                const ssroute::AppearanceTarget to =
                    ssroute::appearanceTarget(key.has("type") ? key["type"].asString() : std::string(), ssNewUIClassicAppearanceBusy());
                if (!*to.kind) return false;
                route.kind = to.kind;
                route.arg  = to.arg;
            }
            // Skip: a routed panel's classic login visibility opens nothing (the native restore owns login).
            // Blocked: RLVa refused it as the classic one would be, nothing opens.
            const ssroute::Open how = ssroute::decide(floater, state, state.loginRestore || classicAllowed(floater, key));
            if (how == ssroute::Open::Skip || how == ssroute::Open::Blocked) return true;
            kind = route.kind;
        }
        try
        {
            if (preferences && name != "preferences")
            {
                if (auto* window = SSNewUIWindows::instance().open(kind))
                {
                    window->reveal(settingsTarget);
                    if (key.has("page")) window->reveal("perf:" + key["page"].asString());
                    if (name == "settings_debug" && key.isString()) window->reveal("debug:" + key.asString());
                    if (name == "report_bug" && key["crash"].asBoolean()) window->reveal("report:crash");
                }
            }
            else if (!toggle && (name == "im_container" || name == "impanel") && key.isUUID())
                ssNewUIShowConversation(key.asUUID());
            else if (name == "inventory" && !toggle && key.isInteger())
                SSNewUIWindows::instance().open(kind, std::string(), true);
            else if (name == "inventory" && !toggle && key.has("folder_id"))
            {
                auto* window = SSNewUIWindows::instance().open(kind, std::string(), true);
                if (window) window->reveal("folder:" + key["folder_id"].asUUID().asString() +
                                           ":" + key["item_to_select"].asUUID().asString());
            }
            else if (ssNewUIIsPreviewKind(kind)) // one window per item: the request's key names it
                ssNewUIShowPreview(floater, key.has("itemid") ? key["itemid"].asUUID() : key.asUUID(), LLUUID::null, std::string(), toggle);
            else if (std::strcmp(kind, "image") == 0) // one window per link: the request's key is the link
                ssNewUIShowImagePreview(key.asString(), toggle);
            else if (std::strcmp(kind, "group") == 0) // one window per group: the request's group_id names it
                ssNewUIShowGroup(key.has("group_id") ? key["group_id"].asUUID() : key.asUUID(),
                                 key.has("action") ? key["action"].asString() : std::string(), toggle);
            else if (std::strcmp(kind, "profile") == 0) // one panel per person: the request's key names them
                ssNewUIShowProfile(key.has("id") ? key["id"].asUUID() : key.has("avatar_id") ? key["avatar_id"].asUUID() : key.asUUID(),
                                   std::string(), toggle);
            else if (toggle && name == "people" && key.has("people_panel_tab_name")) // the menu's People views
                SSNewUIWindows::instance().toggleView(kind, key["people_panel_tab_name"].asString());
            else if (toggle && *route.arg) // a view of a kind (the Contacts command): that view, or closed
                SSNewUIWindows::instance().toggleView(kind, route.arg);
            else if (toggle) SSNewUIWindows::instance().toggle(kind);
            else if (auto* window = SSNewUIWindows::instance().open(kind))
            {
                // A panel/tab argument is not an instance identity. Keep one main
                // People/Conversations window when callers select another tab.
                if (name == "preferences" && key.has("search")) window->reveal("query:" + key["search"].asString());
                else if (name == "preferences" && key.has("tab")) window->reveal("tab:" + key["tab"].asString());
                else if (*route.arg) window->reveal(route.arg);
                else if (name == "people") window->reveal(key["people_panel_tab_name"].asString());
            }
        }
        catch (const std::bad_alloc&)
        {
            LL_WARNS("RmlUi") << "Unable to open native window: allocation failed" << LL_ENDL;
        }
        return true;
    });
    try
    {
        gListener = std::make_unique<NewUIListener>();
    }
    catch (const std::exception&)
    {
        // no event API: the windows work without it
    }
    LL_INFOS("RmlUi") << "New interface: windows on (" << kinds().size() << " kinds, " << s->saved.size() << " saved places)" << LL_ENDL;
    return true;
}

void SSNewUIWindows::stop()
{
    State* s = gState;
    if (!s)
        return;
    LLFloaterReg::setOpenRequestHandler({});
    ssnewui::clearAvatarProfiles();
    ssnewui::clearChatCards();
    writeSaved(s);
    for (auto& w : s->wins)
    {
        w->onClosed();
        if (w->doc)
            w->doc->Close();
        s->closing.push_back(std::move(w));
    }
    s->wins.clear();
    destroyClosing(s);
    if (s->dockDoc)
        s->dockDoc->Close();
    s->dockDoc = nullptr;
    if (s->context && s->dockModel)
        s->context->RemoveDataModel("dock");
    gListener.reset();
    delete s;
    gState = nullptr;
}

void SSNewUIWindows::reload(const DocumentLoader& load)
{
    State* s = gState;
    if (!s)
        return;
    s->load = load;
    if (s->dockModel)
        if (Rml::ElementDocument* doc = load(SSNewUIWindowDocs::kDockRml, "newui-dock.rml"))
        {
            const bool shown = s->dockDoc && s->dockDoc->IsVisible();
            if (s->dockDoc)
                s->dockDoc->Close();
            s->dockDoc = doc;
            if (shown)
                doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
            s->dockModel.DirtyAllVariables();
        }
    for (auto& w : s->wins)
    {
        w->closeMenu(); // (its menu goes with the old document: no stale menu over the new one)
        Rml::ElementDocument* old = w->doc;
        if (!loadDocument(s, w.get()))
        {
            w->doc = old; // keep the old look rather than lose the window
            continue;
        }
        if (old)
            old->Close();
        w->handle.DirtyAllVariables();
        w->mTabsSig.clear(); // the new document's header gets its tabs again (refreshTabs)
    }
    // The z order again (new documents are in front in load order).
    for (int id : s->order)
        for (auto& w : s->wins)
            if (w->mId == id && w->doc)
                w->doc->PullToFront();
    // A header drag going on: the overlay over the windows and the dragged panel over it, lit.
    if (s->drag == Drag::Move && s->moved && s->dragWin && s->dragWin->doc)
    {
        if (s->dockDoc)
            s->dockDoc->PullToFront();
        s->dragWin->doc->PullToFront();
        s->dragWin->doc->SetClass("dragging", true);
    }
    s->changed = true;
}

sswin::Rect SSNewUIWindows::rectOf(const SSNewUIWindow* w) const { return w ? w->mRect : sswin::Rect(); }

void SSNewUIWindows::place(SSNewUIWindow* w, const sswin::Rect& r, bool keep)
{
    State* s = gState;
    if (!s || !w)
        return;
    if (w->mSpot != sswin::Spot::None)
    {
        // docked: shown at `r` for a while (out beside its pin: its spot's rect, the column and the other
        // docks stay as they are); kept, it is back at its spot (collapsed: open there for good, task 17b);
        // put back where it showed at its spot, it is there again
        if (keep || r == w->mDockRect)
        {
            w->mBorrowed = false;
            if (keep && w->mCollapsed)
                collapse(w, false); // its spot's tabs come open (task 17c)
            if (keep)
                showTab(s, w); // kept: the tab showing at its spot
            else if (tabHidden(w) || showsTab(w))
            {
                // slid back hidden (folded to its edge tab, or behind the shown tab): its keys (Esc
                // closes it) and a field's typing are no longer its (final review C-I2)
                dropFocus(s, w);
                if (s->activeWin == w)
                    setActive(s, nullptr);
            }
            clampWindow(s, w);
            if (keep)
                remember(w, true);
        }
        else
        {
            const SSNewUIWindows::Kind* k = kindFor(w);
            w->mBorrowed = true;
            w->mRect     = sswin::clampToScreen(r, k ? k->minW : 200.f, k ? k->minH : 120.f, s->screen);
        }
        apply(w);
        return;
    }
    w->mRect = r;
    clampWindow(s, w);
    apply(w);
    if (keep)
        remember(w, true);
}

bool SSNewUIWindows::dock(SSNewUIWindow* w, sswin::Spot spot)
{
    State* s = gState;
    if (!s || !w || std::none_of(s->wins.begin(), s->wins.end(), [w](const auto& p) { return p.get() == w; }))
        return false;
    if (s->dragWin == w && s->drag != Drag::None)
        return false; // being dragged: the drop decides
    if (spot == w->mSpot)
    {
        if (spot == sswin::Spot::None && w->mWant != sswin::Spot::None)
        {
            w->mWant = sswin::Spot::None; // floating for lack of room: Float makes it the person's choice
            remember(w, true);
        }
        return true;
    }
    if (spot == sswin::Spot::None)
    {
        dockAt(s, w, spot, w->mFloat);
        return true;
    }
    if (!roomFor(s, w, spot, nullptr))
        return false;
    dockAt(s, w, spot, w->mSpot == sswin::Spot::None ? w->mRect : w->mFloat);
    return true;
}

bool SSNewUIWindows::collapsed(const SSNewUIWindow* w) const { return gState && w && showsTab(w); }

bool SSNewUIWindows::hiddenTab(const SSNewUIWindow* w) const { return gState && w && tabHidden(w); }

bool SSNewUIWindows::takeDoubleClick()
{
    State* s = gState;
    if (!s || s->swallowAt < 0.0)
        return false;
    const bool take = LLTimer::getTotalSeconds() - s->swallowAt <= 0.6; // (a double click's interval at most)
    s->swallowAt    = -1.0;
    return take;
}

bool SSNewUIWindows::collapse(SSNewUIWindow* w, bool on)
{
    State* s = gState;
    if (!s || !w || std::none_of(s->wins.begin(), s->wins.end(), [w](const auto& p) { return p.get() == w; }))
        return false;
    if (s->dragWin == w && s->drag != Drag::None)
        return false; // being dragged: the drag decides
    if (on && !sswin::canCollapse(w->mSpot))
        return false; // decision 3: a side edge or a corner only
    if (w->mCollapsed == on)
        return true;
    // the spot's: its tabs fold to one edge tab, which brings back the one showing (task 17c)
    const std::vector<SSNewUIWindow*> group =
        w->mSpot != sswin::Spot::None ? groupAt(s, w->mSpot) : std::vector<SSNewUIWindow*>{ w }; // (waiting for its spot: itself)
    for (SSNewUIWindow* m : group)
    {
        m->mCollapsed = on;
        m->mBorrowed  = false;
        if (on && s->activeWin == m)
            setActive(s, nullptr); // folded away: its keys (Esc, Tab, its lists') are no longer its
        // a field of its own typing goes with it, so nothing types into a hidden line
        if (on)
            dropFocus(s, m);
    }
    if (!on)
        s->keepSpot = w->mSpot; // back at its spot: it keeps it, another dock over it floats
    for (SSNewUIWindow* m : group)
    {
        clampWindow(s, m);
        apply(m);
        remember(m, true);
    }
    if (!on)
        raiseWindow(s, w);
    s->layoutDirty = true; // the world (a waiting panel) gets the room back, or gives it again
    s->changed     = true;
    return true;
}

void SSNewUIWindows::setKeepClear(const std::vector<sswin::Clear>& clear)
{
    State* s = gState;
    if (!s)
        return;
    const bool same = clear.size() == s->clear.size() &&
                      std::equal(clear.begin(), clear.end(), s->clear.begin(),
                                 [](const sswin::Clear& a, const sswin::Clear& b)
                                 { return a.side == b.side && std::fabs(a.r.x - b.r.x) < 0.5f && std::fabs(a.r.y - b.r.y) < 0.5f &&
                                          std::fabs(a.r.w - b.r.w) < 0.5f && std::fabs(a.r.h - b.r.h) < 0.5f; });
    if (same)
        return;
    s->clear      = clear;
    s->clearDirty = true;
}

// (the spot's own rect: a panel out by pointing elsewhere does not move the column or the notes; a dock
// at the bottom as wide as the window counts too; a collapsed one gives the room back, task 17b)
float SSNewUIWindows::rightDockDp() const
{
    const State* s = gState;
    float        in = 0.f;
    if (s)
        for (const auto& w : s->wins)
            if (w->mSpot != sswin::Spot::None && !w->mCollapsed && !tabHidden(w.get()) && w->doc && w->doc->IsVisible() &&
                (sswin::rightEdge(w->mSpot) || w->mDockRect.right() >= s->screen.right - 0.5f))
                in = std::max(in, s->screen.right - w->mDockRect.x);
    return in;
}

float SSNewUIWindows::leftDockDp() const
{
    const State* s = gState;
    float        in = 0.f;
    if (s)
        for (const auto& w : s->wins)
            if (w->mSpot != sswin::Spot::None && !w->mCollapsed && !tabHidden(w.get()) && w->doc && w->doc->IsVisible() &&
                w->mDockRect.x <= s->screen.left + 0.5f)
                in = std::max(in, w->mDockRect.right() - s->screen.left);
    return in;
}

void SSNewUIWindows::activate(SSNewUIWindow* w)
{
    State* s = gState;
    if (!s)
        return;
    if (w && std::none_of(s->wins.begin(), s->wins.end(), [w](const auto& p) { return p.get() == w; }))
        return; // closed meanwhile
    if (w && tabHidden(w))
        w = nullptr; // behind another tab: nothing it shows takes the keys (fix round 1)
    setActive(s, w);
}

sswin::Screen SSNewUIWindows::screen() const { return gState ? gState->screen : currentScreen(); }

SSNewUIWindow* SSNewUIWindows::find(const std::string& key) const
{
    if (!gState)
        return nullptr;
    for (const auto& w : gState->wins)
        if (w->key == key)
            return w.get();
    return nullptr;
}

std::vector<SSNewUIWindow*> SSNewUIWindows::windows() const
{
    std::vector<SSNewUIWindow*> out;
    if (gState)
        for (const auto& w : gState->wins)
            out.push_back(w.get());
    return out;
}

bool SSNewUIWindows::isOpen(const std::string& kind) const
{
    if (!gState)
        return false;
    return std::any_of(gState->wins.begin(), gState->wins.end(), [&](const auto& w) { return w->kind == kind; });
}

SSNewUIWindow* SSNewUIWindows::open(const std::string& kind, const std::string& arg, bool fresh, bool peek)
{
    State* s = gState;
    const Kind* k = kindOf(kind);
    if (!s || !k || !nativeOn(kind)) // (task 18: a kind that is off opens nothing; its classic floater is used)
        return nullptr;
    if (!fresh || !k->multi)
    {
        // The open one: the instance showing `arg` if any, else the front-most of the kind.
        // A main instance (opened without an argument) takes `arg`; a torn-off conversation is
        // found only by its own argument.
        SSNewUIWindow* found = nullptr;
        SSNewUIWindow* match = nullptr;
        for (auto it = s->order.rbegin(); it != s->order.rend(); ++it)
            for (const auto& w : s->wins)
                if (w->mId == *it && w->kind == kind)
                {
                    if (!found && w->arg.empty())
                        found = w.get();
                    if (!match && !arg.empty() && w->arg == arg)
                        match = w.get();
                }
        if (match)
            found = match;
        if (found)
        {
            if (!arg.empty())
                found->reveal(arg);
            bringToView(found, !peek); // (pointing at its pin: its tab is not chosen for it)
            setActive(s, found);
            if (!peek)
                found->mFocusUntil = LLTimer::getTotalSeconds() + 1.0;
            return found;
        }
    }
    // A new instance: the first free number of the kind ("inventory", "inventory.2", ...).
    // At login a saved instance comes back under its own key (and so its own place).
    auto keyFree = [&](const std::string& key)
    { return !find(key) && std::none_of(s->closing.begin(), s->closing.end(), [&](const auto& w) { return w->key == key; }); };
    int n = 1;
    if (!s->restoreKey.empty() && keyFree(s->restoreKey) && s->restoreKey.rfind(kind, 0) == 0)
        n = s->restoreKey == kind ? 1 : std::max(1, std::atoi(s->restoreKey.c_str() + kind.size() + 1));
    else
        while (!keyFree(n == 1 ? kind : kind + "." + std::to_string(n)))
            ++n;
    std::unique_ptr<SSNewUIWindow> w;
    try
    {
        w = k->make(fresh ? arg : std::string()); // not fresh: the main instance, `arg` revealed in it
    }
    catch (const std::bad_alloc&)
    {
        return nullptr;
    }
    if (!w)
        return nullptr;
    w->kind        = kind;
    w->key         = n == 1 ? kind : kind + "." + std::to_string(n);
    w->title       = k->title;
    w->arg         = fresh ? arg : std::string();
    w->mId         = s->nextId++;
    w->mModelName  = n == 1 ? std::string(w->model()) : std::string(w->model()) + std::to_string(n);
    Rml::DataModelConstructor m = s->context->CreateDataModel(w->mModelName);
    if (!m)
        return nullptr;
    m.Bind("title", &w->title);
    m.Bind("wstatus", &w->wstatus);
    m.Bind("active", &w->active);
    {
        SSNewUIWindow* asker = w.get();
        ssparts::bindQuestion(m, w->mQuestionView, [asker](int i) { asker->answerQuestion(i); });
        ssparts::bindMenu(m, w->mMenuView, [asker](int depth, int row) { asker->pickMenu(depth, row); },
                          [asker](int depth, int row) { asker->hoverMenu(depth, row); });
    }
    if (!w->bind(m))
    {
        s->context->RemoveDataModel(w->mModelName);
        return nullptr;
    }
    w->handle = m.GetModelHandle();
    // Its place: saved, else the default (negative x / y count from the right / bottom), cascaded
    // off the windows already there.
    if (const sswin::Saved* saved = savedFor(s, w->key))
    {
        w->mRect      = saved->rect;
        w->mMinimised = saved->minimised;
        // docked last time: there again while it has room; else it floats where it floated, keeping the
        // spot it wants (it docks there once there is room; the saved spot is not lost)
        w->mWant = sswin::validSpot(saved->spot);
        // collapsed / stretched last time (task 17b): so again; a collapsed panel needs only its tab's room
        // (collapsed only when it comes back at login: opened any other way it shows; fix round 1)
        w->mCollapsed = (saved->flags & sswin::kSavedCollapsed) && sswin::canCollapse(w->mWant) && s->restoreKey == w->key;
        w->mStretch   = (saved->flags & sswin::kSavedStretched) && w->mWant != sswin::Spot::None;
        // its place among the tabs at its spot, and whether it showed there (task 17c: as it was, at login)
        w->mTabOrder = w->mWant != sswin::Spot::None ? saved->order : 0;
        w->mTabFront = saved->front && s->restoreKey == w->key;
        if (w->mWant != sswin::Spot::None && (w->mCollapsed || roomFor(s, w.get(), w->mWant, nullptr, w->mStretch)))
        {
            w->mFloat = saved->rect;
            w->mSpot  = w->mWant;
        }
    }
    else
    {
        w->mRect = sswin::cascade(firstPlace(s, k), otherRects(s, nullptr), kCascadeDp, s->screen);
    }
    clampWindow(s, w.get());
    SSNewUIWindow* raw = w.get();
    s->wins.push_back(std::move(w));
    if (!loadDocument(s, raw))
    {
        s->context->RemoveDataModel(raw->mModelName);
        s->wins.pop_back();
        LL_WARNS("RmlUi") << "New interface: window " << kind << " could not load" << LL_ENDL;
        return nullptr;
    }
    // docked at a spot that holds panels: one of their tabs (task 17c); brought back at login as it was,
    // opened by the person it shows
    if (raw->mSpot != sswin::Spot::None)
    {
        joinGroup(s, raw, !s->restoreKey.empty() && s->restoreKey == raw->key ? Join::Restore : peek ? Join::Peek : Join::Open);
        clampWindow(s, raw);
        apply(raw);
    }
    raiseWindow(s, raw);
    if (!tabHidden(raw))
        setActive(s, raw);
    remember(raw, true);
    if (!fresh && !arg.empty())
        raw->reveal(arg);
    if (!peek && (s->restoreKey.empty() || s->restoreKey != raw->key))
        raw->mFocusUntil = LLTimer::getTotalSeconds() + 1.0;
    LL_INFOS("RmlUi") << "New interface: window " << raw->key << " opened" << LL_ENDL;
    return raw;
}

void SSNewUIWindows::toggle(const std::string& kind)
{
    State* s = gState;
    if (!s)
        return;
    // The front-most window of the kind.
    SSNewUIWindow* front = nullptr;
    for (auto it = s->order.rbegin(); it != s->order.rend() && !front; ++it)
        for (const auto& w : s->wins)
            if (w->mId == *it && w->kind == kind)
                front = w.get();
    if (!front)
    {
        open(kind);
        return;
    }
    // In front of every other window and not minimised (nor collapsed): close it; otherwise bring it up.
    if (!s->order.empty() && s->order.back() == front->mId && !front->mMinimised && !showsTab(front) && !tabHidden(front))
    {
        if (front->closeRequested())
            close(front);
    }
    else
        open(kind);
}

// Task 18: a view of the kind's main window toggled from a classic menu item (People's Friends / Nearby /
// Groups): open, in front and on that view it closes; else it opens (or comes up) on that view.
void SSNewUIWindows::toggleView(const std::string& kind, const std::string& view)
{
    State* s = gState;
    if (!s)
        return;
    SSNewUIWindow* w = nullptr;
    for (auto it = s->order.rbegin(); it != s->order.rend() && !w; ++it)
        for (const auto& x : s->wins)
            if (x->mId == *it && x->kind == kind && x->arg.empty())
                w = x.get();
    const bool front = w && !s->order.empty() && s->order.back() == w->mId && !w->mMinimised && !showsTab(w) && !tabHidden(w);
    if (ssroute::toggleView(w != nullptr, front, w && w->showing(view)) == ssroute::Toggle::Close)
    {
        if (w->closeRequested())
            close(w);
    }
    else if (SSNewUIWindow* opened = open(kind))
        opened->reveal(view);
}

void SSNewUIWindows::close(SSNewUIWindow* w)
{
    State* s = gState;
    if (!s || !w || w->mClosingNow)
        return;
    // decision 26: a question still waiting gets its safe answer, once, before the window goes (an answer that closes
    // the window again does nothing more)
    w->mClosingNow = true;
    w->closeMenu();
    w->mQuestions.closeAll();
    auto it = std::find_if(s->wins.begin(), s->wins.end(), [w](const auto& p) { return p.get() == w; });
    if (it == s->wins.end())
        return;
    if (s->dragWin == w)
    {
        if (s->drag == Drag::Move && s->moved)
            hideDock(s, nullptr);
        s->drag    = Drag::None;
        s->dragWin = nullptr;
    }
    if (s->activeWin == w)
        s->activeWin = nullptr;
    handOff(s, w); // the shown tab closed: the next shows (task 17c)
    remember(w, false);
    w->onClosed();
    if (w->doc)
        w->doc->Close(); // destroyed at the next context update
    s->order.erase(std::remove(s->order.begin(), s->order.end(), w->mId), s->order.end());
    LL_INFOS("RmlUi") << "New interface: window " << w->key << " closed" << LL_ENDL;
    s->closing.push_back(std::move(*it)); // its model goes next frame (not inside its own event)
    s->wins.erase(it);
    s->layoutDirty = true; // its spot may be free for a panel waiting for it
    s->changed = true;
}

bool SSNewUIWindows::sync(float density, bool glass)
{
    VK_UI_HITCH_SCOPE("vk_uiWindowSync");
    State* s = gState;
    if (!s)
        return false;
    destroyClosing(s);
    s->density = density;
    if (glass != s->glass)
    {
        s->glass = glass;
        for (auto& w : s->wins)
            if (w->doc)
                w->doc->SetClass("glass", glass);
        s->changed = true;
    }
    // The screen changed (window resized, UI scale, the menu bar shown / hidden): back on it.
    // Or what docked panels keep clear of moved (a pin bar kept open or folded, the Stand up pill).
    // A dock let go or a panel closed may leave room for a panel waiting for its spot.
    const sswin::Screen screen = currentScreen();
    const bool resized = screen.left != s->screen.left || screen.top != s->screen.top || screen.right != s->screen.right ||
                         screen.bottom != s->screen.bottom;
    if (resized || s->clearDirty || s->layoutDirty)
    {
        // a panel moved or resized while the screen changed under it: back where it was (its preview
        // and the rect it started from belong to the old screen)
        if (resized && (s->drag == Drag::Move || s->drag == Drag::Resize))
            cancelDrag();
        s->screen      = screen;
        s->clearDirty  = false;
        s->layoutDirty = false;
        relayout(s);
        s->changed = true;
    }
    // The overlay shows only during a header drag (camera mode shows every document again when it ends).
    if (s->dockDoc && s->dockDoc->IsVisible() && !(s->drag == Drag::Move && s->moved))
        s->dockDoc->Hide();
    keepClassicNearbyChat(); // (task 18: once in world, the classic nearby chat exists, hidden)
    // At login: the windows that were open last time.
    if (!s->restored && LLStartUp::getStartupState() >= STATE_STARTED)
    {
        s->restored = true;
        // routed kinds only: a native panel the classic ways in do not open (Inventory, classic by default)
        // never reopens at login, whichever way it was opened last time (final review C-M4)
        const ssroute::State            routeNow = routeState();
        const std::vector<sswin::Saved> saved    = s->saved;
        for (const auto& e : saved)
        {
            if (!e.open)
                continue;
            const std::string kind = e.key.substr(0, e.key.find('.'));
            const Kind*       k    = kindOf(kind);
            s->restoreKey = e.key;
            if (k && k->restore && ssroute::routes(kind, routeNow) && (e.key == kind || k->restoreInstances))
                open(kind, std::string(), e.key != kind);
        }
        s->restoreKey.clear();
        setActive(s, nullptr);
        if (nativeOn("chat"))
            ssNewUIChatStarted(); // #703 an offline IM's conversation, kept while the windows were not running
    }
    // a dragged panel's pointer held still in a dock zone: the zone lights once its rest has run (round 5)
    if (s->drag == Drag::Move && s->moved && s->dragWin && s->dwell.zone != sswin::Spot::None && s->drop != s->dwell.zone)
    {
        previewDrop(s, s->dragWin, s->dropX, s->dropY);
        s->changed = true;
    }
    const F64 now = LLTimer::getTotalSeconds();
    if (SSRmlUiAtlas::instance().syncViewerImages())
        for (auto& window : s->wins) window->mediaChanged();
    // A window may close itself in its sync (a conversation ended): walk a copy.
    for (SSNewUIWindow* w : windows())
    {
        // Fixed literal categories only; window keys may contain private identifiers.
        const char* section = w->kind == "chat" ? "vk_uiSyncChat"
                            : w->kind == "preferences" ? "vk_uiSyncSettings"
                            : w->kind == "inventory" ? "vk_uiSyncInventory"
                            : w->kind == "people" ? "vk_uiSyncPeople" : "vk_uiSyncOther";
        VK_UI_HITCH_SCOPE(section);
        if (w->sync(now))
            w->changed = true;
        // Just opened by the person: its field takes the caret once it shows (the frame then gives the
        // active window's field the keyboard); a second at most, so a late layout never takes it later.
        if (w->mFocusUntil > 0.0)
        {
            const char* id = w->openField();
            Rml::Element* field = id && w->doc && now <= w->mFocusUntil ? w->doc->GetElementById(id) : nullptr;
            if (!id || now > w->mFocusUntil || !w->active)
                w->mFocusUntil = 0.0;
            else if (field && field->IsVisible(true) && field->Focus())
            {
                w->mFocusUntil = 0.0;
                w->changed     = true;
            }
        }
    }
    refreshTabs(s); // the shared headers' tabs: titles, order, the one showing (task 17c)
    bool changed = s->changed;
    for (auto& w : s->wins)
    {
        changed |= w->changed;
        w->changed = false;
    }
    s->changed = false;
    if (s->drag == Drag::None)
        writeSaved(s);
    return changed;
}

bool SSNewUIWindows::ownsDocument(const Rml::ElementDocument* doc) const
{
    if (!gState || !doc)
        return false;
    return std::any_of(gState->wins.begin(), gState->wins.end(), [doc](const auto& w) { return w->doc == doc; });
}

SSNewUIWindow* SSNewUIWindows::windowOf(const Rml::Element* e) const
{
    if (!gState || !e)
        return nullptr;
    const Rml::ElementDocument* doc = e->GetOwnerDocument();
    for (const auto& w : gState->wins)
        if (w->doc == doc)
            return w.get();
    return nullptr;
}

namespace
{
bool within(Rml::Element* e, const char* id, Rml::Element* stop)
{
    for (; e && e != stop; e = e->GetParentNode())
        if (e->GetId() == id)
            return true;
    return false;
}

// `e` or a parent (below `stop`) has the class.
bool hasClassUp(Rml::Element* e, const char* cls, Rml::Element* stop)
{
    for (; e && e != stop; e = e->GetParentNode())
        if (e->IsClassSet(cls))
            return true;
    return false;
}

// A field inside a window's search field (.wsearch, decision 26): Esc empties it before it lets go.
bool inSearch(Rml::Element* e, Rml::Element* stop)
{
    return hasClassUp(e, "wsearch", stop);
}

// A search field (.wsearch) empties: its value, then a change event for its data-value binding (the Esc ladder's
// ClearField and the clear button, decision 26).
bool clearSearch(Rml::Element* field)
{
    auto* input = dynamic_cast<Rml::ElementFormControl*>(field);
    if (!input)
        return false;
    input->SetValue("");
    input->DispatchEvent(Rml::EventId::Change, { { "value", Rml::Variant(Rml::String()) } });
    return true;
}

// What a "where it lives" row does to the panel `key` (it may be gone by the time the row runs).
void runWhere(const std::string& key, sswhere::Choice choice)
{
    State*         s = gState;
    SSNewUIWindow* w = SSNewUIWindows::instance().find(key);
    if (!s || !w)
        return;
    if (choice == sswhere::Choice::Classic)
    {
        // The classic window the panel stands for opens in its place (rule 1.3).
        // A blocked open (RLVa @showinv, the validate signal) closes nothing and opens nothing.
        const std::string floater = sswhere::classicFloater(w->kind);
        if (ssNewUIIsPreviewKind(w->kind)) // (one per item: the classic preview of the same item)
        {
            ssNewUIOpenClassicPreview(w);
            return;
        }
        if (ssNewUIIsImagePreview(w)) // (one per link: the classic window for the same link)
        {
            ssNewUIOpenClassicImagePreview(w);
            return;
        }
        if (w->kind == "group") // (one per group: the classic floater of the same group)
        {
            ssNewUIOpenClassicGroup(w);
            return;
        }
        if (w->kind == "profile") // (one per person: the classic one of the same person, by the skin's choice)
        {
            const LLUUID who = ssNewUIProfileWho(w);
            if (!w->closeRequested()) // unsaved changes ask first (the classic profile opens on a second choice)
                return;
            SSNewUIWindows::instance().close(w);
            ssNewUIOpenClassicProfile(who);
            return;
        }
        if (floater.empty() || !LLFloaterReg::canShowInstance(floater, LLSD()))
            return;
        if ((floater == "people" || floater == "inventory" || floater == "appearance") &&
            !LLFloaterSidePanelContainer::canShowPanel(floater, LLSD()))
            return;
        const bool outfitEditor = w->kind == "outfit_editor";
        SSNewUIWindows::instance().close(w);
        gClassicBypass = true; // the open-request handler would send it back to the native panel
        if (floater == "appearance") // (decision 22: the classic floater on the page the panel stands for)
            LLFloaterSidePanelContainer::showPanel("appearance", LLSD().with("type", outfitEditor ? "edit_outfit" : "my_outfits"));
        else
            LLFloaterReg::showInstance(floater);
        gClassicBypass = false;
        return;
    }
    if (choice == sswhere::Choice::ResetPlace)
    {
        if (const SSNewUIWindows::Kind* k = kindFor(w))
        {
            handOff(s, w); // (leaving its spot: the next tab there shows)
            w->mSpot      = w->mWant = sswin::Spot::None;
            w->mBorrowed  = false;
            w->mStretch   = w->mCollapsed = false;
            w->mRect      = firstPlace(s, k);
            w->mMinimised = false;
            clampWindow(s, w);
            apply(w);
            remember(w, true);
        }
        return;
    }
    // Collapse to the edge (task 17b): folded to its edge tab, as its grip does.
    if (choice == sswhere::Choice::Collapse)
    {
        SSNewUIWindows::instance().collapse(w, true);
        return;
    }
    // Dock left / right / at the bottom: as a drop at that edge's spot (a greyed row, no room, does
    // nothing); Float: where it floated before it was docked.
    SSNewUIWindows::instance().dock(w, sswin::spotOf(choice));
}

// The header's more button: its menu under the button (above it when there is no room), closed by
// a second press. The menu takes no keyboard focus; Escape closes it (SSNewUIMenus::handleKey).
void toggleWhere(State* s, SSNewUIWindow* w)
{
    SSNewUIMenus& menus = SSNewUIMenus::instance();
    if (menus.actionsOpen(s->whereSerial) && s->whereKey == w->key)
    {
        menus.close();
        s->whereSerial = 0;
        return;
    }
    Rml::Element* b = w->doc ? w->doc->GetElementById("wwhere") : nullptr;
    const float   d = s->context ? s->context->GetDensityIndependentPixelRatio() : 0.f;
    if (!b || d <= 0.f)
        return;
    sswhere::Context c;
    c.kind       = w->kind;
    c.canDock    = true;
    c.now        = sswin::placementOf(w->mSpot);
    c.roomLeft   = roomFor(s, w, sswin::Spot::Left, nullptr);
    c.roomRight  = roomFor(s, w, sswin::Spot::Right, nullptr);
    c.roomBottom = roomFor(s, w, sswin::Spot::Bottom, nullptr);
    // decision 3: docked to a side edge or in a corner (at its spot: not while out beside its pin)
    c.canCollapse = sswin::canCollapse(w->mSpot) && !w->mCollapsed && !w->mBorrowed;
    const std::vector<sswhere::Row> rows = sswhere::rows(c);
    std::vector<SSNewUIMenus::Action> actions;
    for (SSNewUIWindow::WhereRow& own : w->whereRows())
    {
        SSNewUIMenus::Action a;
        a.label = std::move(own.label);
        a.check = own.check;
        a.on    = own.on;
        a.off   = own.off;
        a.lineAbove = own.lineAbove;
        a.bad   = own.bad;
        a.run   = std::move(own.run);
        actions.push_back(std::move(a));
    }
    const size_t own = actions.size();
    for (const sswhere::Row& r : rows)
    {
        SSNewUIMenus::Action a;
        a.label     = r.label;
        a.check     = r.check;
        a.on        = r.on;
        a.lineAbove = r.lineAbove;
        a.off       = r.off;
        const std::string key = w->key;
        const sswhere::Choice choice = r.choice;
        a.run       = [key, choice]() { runWhere(key, choice); };
        actions.push_back(std::move(a));
    }
    if (own && own < actions.size())
        actions[own].lineAbove = true; // the panel's own rows, then where it lives
    const float rootW = float(s->context->GetDimensions().x) / d, rootH = float(s->context->GetDimensions().y) / d;
    const float right = (b->GetAbsoluteLeft() + b->GetOffsetWidth()) / d, top = b->GetAbsoluteTop() / d,
                bottom = (b->GetAbsoluteTop() + b->GetOffsetHeight()) / d;
    const float height = float(actions.size()) * 28.f + 14.f; // an estimate for the flip; showActions keeps it inside
    const sswhere::MenuAt at = sswhere::menuAt(right, top, bottom, kWhereMenuDp, height, rootW, rootH);
    s->whereKey    = w->key;
    s->whereSerial = menus.showActions(std::move(actions), int(std::lround(at.x)), int(std::lround(at.y)), at.above);
}
} // namespace

bool SSNewUIWindows::mouseDown(Rml::Element* hover, S32 x, S32 y, MASK mask, bool doubleClick)
{
    State*         s = gState;
    SSNewUIWindow* w = windowOf(hover);
    if (!s || !w)
        return false;
    raiseWindow(s, w);
    setActive(s, w);
    Rml::Element* stop = w->doc;
    // collapsed to its edge tab: one click on the tab brings it back (decision 3; it never peeks)
    if (showsTab(w))
    {
        collapse(w, false);
        s->swallowAt = LLTimer::getTotalSeconds(); // its double click's second press is not the content's
        return true;
    }
    // decision 26: a press outside its open menu closes it (the press goes on to what it hit); the control that opened
    // it (.wmenukeep, a row's More) toggles it itself
    if (w->menuOpen() && !within(hover, "wmenu", stop) && !hasClassUp(hover, "wmenukeep", stop))
        w->closeMenu();
    // decision 26: while it asks, a press on the dimmed body goes nowhere; the card's buttons get theirs
    if (w->asking() && within(hover, "wdlg", stop))
        return !within(hover, "wdlgcard", stop);
    // stage 2: a search field's clear button empties it, and the field keeps the keyboard
    if (hasClassUp(hover, "fclr", stop))
    {
        Rml::Element* box = hover;
        while (box && box != stop && !box->IsClassSet("wsearch"))
            box = box->GetParentNode();
        if (Rml::Element* field = box && box != stop ? box->QuerySelector("input") : nullptr; field && clearSearch(field))
        {
            field->Focus();
            s->changed = true;
            return true;
        }
    }
    if (within(hover, "wclose", stop))
    {
        if (w->closeRequested())
            close(w);
        return true;
    }
    if (within(hover, "wwhere", stop))
    {
        toggleWhere(s, w); // the more button: a press stays on the panel
        return true;
    }
    // a tab in the shared header (task 17c, board 6): its panel shows, and the press is a header press on it:
    // dragged past 3 dp it leaves the spot alone, the others staying (decision 3)
    if (SSNewUIWindow* t = w->mSpot != sswin::Spot::None ? tabAt(s, w, hover, stop) : nullptr)
    {
        // a tab whose panel is out beside its pin (pointing): the press stays on the header and does nothing
        // (its pointing brings it back; showing it here would leave the spot empty: fix round 1)
        if (t->mBorrowed)
            return true;
        s->shown0 = w->mId; // the tab showing before the press: a drag-out gives the spot back to it
        if (t != w)
        {
            showTab(s, t);
            raiseWindow(s, t);
            setActive(s, t);
        }
        s->edges     = 0;
        s->foldPress = false;
        s->swallowAt = -1.0;
        s->drag      = Drag::Move;
        s->dragWin   = t;
        s->x0        = x;
        s->y0        = y;
        s->r0        = t->mRect;
        s->moved     = false;
        s->spot0     = t->mSpot;
        s->float0    = t->mFloat;
        s->home0     = t->mRect;
        s->drop      = sswin::Spot::None;
        s->dwell.reset();
        s->stretch0  = t->mStretch;
        s->collapsed0 = t->mCollapsed;
        s->front0     = true;
        return true;
    }
    const float pointerDownY = float(LLUI::getInstance()->getRootView()->getRect().getHeight() - y);
    // the shared header (round 5): anywhere in its band that is not a control, a tool laid over it included
    // (Settings' search row), is the header's press (ssnewuiwindowhead.h)
    const float dpr  = s->context ? s->context->GetDensityIndependentPixelRatio() : 1.f;
    const bool  head = sswinhead::isHeaderPress(w->doc, hover, float(x) * dpr, pointerDownY * dpr);
    if (doubleClick && head) // no minimise button; the header still folds on a double click
    {
        foldPanel(s, w, !w->mMinimised); // (docked: its spot's tabs with it, groupAt)
        return true;
    }
    // Docked at its spot (task 17b, decision 3): a press on a free edge, on its free corner (the grip) or on
    // the collapse grip of its inner edge resizes it from there; a click on the collapse grip folds it.
    unsigned edges = 0;
    bool     fold  = false;
    if (w->mSpot != sswin::Spot::None && !w->mBorrowed && !w->mMinimised)
    {
        fold  = within(hover, "wfold", stop) || sswin::onFoldGrip(w->mRect, w->mSpot, float(x), pointerDownY);
        edges = fold ? sswin::innerEdge(w->mSpot)
                     : sswin::edgeAt(w->mRect, sswin::freeEdges(w->mSpot), sswin::gripCorner(w->mSpot, w->mStretch), float(x), pointerDownY);
        if (!edges && within(hover, "wgrip", stop))
            edges = sswin::gripCorner(w->mSpot, w->mStretch);
    }
    s->edges     = edges;
    s->foldPress = fold && edges;
    s->swallowAt = -1.0;
    if (edges)
        s->drag = Drag::Resize;
    else if (!w->mMinimised && w->mSpot == sswin::Spot::None &&
             (within(hover, "wgrip", stop) || sswin::resizeCorner(w->mRect, float(x), pointerDownY)))
        s->drag = Drag::Resize;
    else if (head)
        s->drag = Drag::Move;
    else if (w->wantsDrag(hover))
    {
        s->drag    = Drag::Own;
        s->dragWin = w;
        s->x0      = x;
        s->y0      = y;
        return false; // the press still reaches the row (selection)
    }
    else
        return false;
    s->dragWin = w;
    s->x0      = x;
    s->y0      = y;
    s->r0      = w->mRect;
    s->moved   = false;
    s->spot0   = w->mSpot;
    s->float0  = w->mFloat;
    s->home0   = w->mRect;
    s->drop    = sswin::Spot::None;
    s->dwell.reset();
    s->stretch0   = w->mStretch;
    s->collapsed0 = w->mCollapsed;
    s->front0     = isFront(s, w);
    s->shown0     = 0;
    return true;
}

void SSNewUIWindows::focus(Rml::Element* hover)
{
    if (SSNewUIWindow* w = windowOf(hover); w && gState)
    {
        // a right press elsewhere in the window closes its menu (the control that opened it, .wmenukeep, excepted)
        if (w->menuOpen() && !within(hover, "wmenu", w->doc) && !hasClassUp(hover, "wmenukeep", w->doc))
            w->closeMenu();
        raiseWindow(gState, w);
        setActive(gState, w);
    }
}

void SSNewUIWindows::bringToView(SSNewUIWindow* w, bool showItsTab)
{
    State* s = gState;
    if (!s || !w)
        return;
    if (w->mMinimised || (w->mCollapsed && w->mSpot != sswin::Spot::None))
    {
        // folded or collapsed to its edge tab: open again where it lives (task 17b), its spot's tabs with it
        const std::vector<SSNewUIWindow*> group = w->mSpot != sswin::Spot::None ? groupAt(s, w->mSpot) : std::vector<SSNewUIWindow*>{ w };
        for (SSNewUIWindow* m : group)
        {
            m->mMinimised = false;
            m->mCollapsed = false;
            clampWindow(s, m);
            apply(m);
            remember(m, true);
        }
        if (w->mSpot != sswin::Spot::None)
        {
            s->keepSpot    = w->mSpot; // back at its spot: it keeps it
            s->layoutDirty = true;
        }
    }
    if (showItsTab && tabHidden(w))
        showTab(s, w); // behind another tab: it shows (task 17c)
    raiseWindow(s, w);
    setActive(s, w);
    s->changed = true;
}

float SSNewUIWindows::density() const { return gState ? gState->density : 1.f; }

bool SSNewUIWindows::dragging() const { return gState && gState->drag != Drag::None && gState->dragWin; }

void SSNewUIWindows::mouseMove(S32 x, S32 y)
{
    State* s = gState;
    if (!s || !s->dragWin)
        return;
    SSNewUIWindow* w  = s->dragWin;
    const float    dx = float(x - s->x0), dy = float(y - s->y0); // UI units, y up
    if (s->drag == Drag::Own)
    {
        w->dragMove(S32(dx), S32(dy));
        return;
    }
    sswin::Rect r = s->r0;
    if (s->drag == Drag::Move)
    {
        // A press on the header moves the panel past 3 dp (a click is not a drag); a docked one
        // floats from there at its own size, under the pointer.
        if (!s->moved)
        {
            if (!sswin::pastDrag(dx, dy))
                return;
            s->moved = true;
            if (w->mSpot != sswin::Spot::None)
            {
                // its own size again, the header under the pointer: at the same place across it (in
                // proportion, from a rect the room had narrowed), and no taller than the room below the
                // header's top (else keeping it on screen would move the header off the pointer); it leaves
                // its spot alone: the next tab there shows (task 17c)
                handOff(s, w);
                w->mSpot      = sswin::Spot::None;
                w->mBorrowed  = false;
                w->mStretch   = false; // floating: its own size (task 17b; a cancel docks it stretched again)
                w->mCollapsed = false;
                // pressed on its tab: the spot goes back to the tab that showed before the press (fix round 1)
                for (const auto& o : s->wins)
                    if (o->mId == s->shown0 && o.get() != w && o->mSpot == s->spot0)
                        showTab(s, o.get());
                const SSNewUIWindows::Kind* k = kindFor(w);
                const float frac = s->r0.w > 0.f ? std::clamp((float(s->x0) - s->r0.x) / s->r0.w, 0.f, 1.f) : 0.f;
                s->r0.w          = w->mFloat.w;
                // folded, its header alone shows: its own height kept, kept on screen by its header
                // (clampGrab), so the header stays under the pointer at the bottom edge too
                s->r0.h = w->mMinimised ? w->mFloat.h
                                        : std::max(std::min(w->mFloat.h, s->screen.bottom - s->r0.y), k ? k->minH : 120.f);
                s->r0.x          = std::round(float(s->x0) - frac * s->r0.w);
            }
            showDock(s, w);
        }
        r = s->r0;
        r.x += dx;
        r.y -= dy;
        r = sswin::snapMove(r, otherRects(s, w), s->screen);
        w->mRect = r;
        clampWindow(s, w);
        apply(w);
        // Where it would dock: the pointer at an edge or in a corner (decision 3).
        const float rootH = float(LLUI::getInstance()->getRootView()->getRect().getHeight());
        previewDrop(s, w, float(x), rootH - float(y));
        return;
    }
    else if (s->spot0 != sswin::Spot::None)
    {
        // Docked, resized from its free edges (task 17b): past 3 dp (a click on the collapse grip folds
        // it); its own size within the half-window rule, stretched when a free edge along the screen edge
        // reaches it; a step that would lie over another dock or the bars is not taken.
        if (!s->moved)
        {
            if (!sswin::pastDrag(dx, dy))
                return;
            s->moved = true;
        }
        // the spot's tabs share its size (task 17c): at least each one's minimum, all resized
        const std::vector<SSNewUIWindow*> group = groupAt(s, w->mSpot);
        float minW = 1.f, minH = 1.f;
        for (const SSNewUIWindow* m : group)
            if (const Kind* k = kindFor(m))
            {
                minW = std::max(minW, k->minW);
                minH = std::max(minH, k->minH);
            }
        const sswin::DockSize sz = sswin::dockResize(s->screen, w->mSpot, s->home0, { s->float0.w, s->float0.h, s->stretch0 }, s->edges, dx,
                                                     -dy, minW, minH, stretchedAcross(s, w));
        if (!roomFor(s, w, w->mSpot, nullptr, sz.stretched, &sz))
            return;
        for (SSNewUIWindow* m : group)
        {
            m->mFloat.w = sz.w;
            m->mFloat.h = sz.h;
            m->mStretch = sz.stretched;
            clampWindow(s, m);
            apply(m);
        }
        s->changed = true;
        return;
    }
    else
    {
        const Kind* k = kindFor(w);
        r.w           = std::max(r.w + dx, k ? k->minW : 200.f);
        r.h           = std::max(r.h - dy, k ? k->minH : 120.f);
        r             = sswin::snapResize(r, otherRects(s, w), s->screen);
    }
    w->mRect = r;
    clampWindow(s, w);
    apply(w);
}

void SSNewUIWindows::mouseUp(S32 x, S32 y)
{
    State* s = gState;
    if (!s || !s->dragWin)
    {
        if (s)
            s->drag = Drag::None;
        return;
    }
    SSNewUIWindow* w = s->dragWin;
    const Drag     d = s->drag;
    s->drag          = Drag::None;
    s->dragWin       = nullptr;
    if (d == Drag::Own)
    {
        w->dragEnd();
        return;
    }
    if (d == Drag::Move)
    {
        if (!s->moved)
            return; // a press on the header, not a drag: nothing moved
        // where it is let go, its rest counted to now: a zone lit by now docks it, an unlit one does not
        previewDrop(s, w, float(x), float(LLUI::getInstance()->getRootView()->getRect().getHeight() - y));
        const sswin::Spot drop = s->drop;
        const bool        room = s->dropRoom;
        hideDock(s, w);
        // Let go on a lit spot: docked there at its own size, floating again where it floated; anywhere
        // else it floats where it was let go (decision 3).
        if (drop != sswin::Spot::None && room)
        {
            sswin::Rect floatAt = s->spot0 == sswin::Spot::None ? s->r0 : s->float0;
            floatAt.w           = w->mRect.w;
            floatAt.h           = w->mRect.h;
            dockAt(s, w, drop, floatAt);
            return;
        }
        w->mWant       = sswin::Spot::None; // let go to float: the person's choice
        s->layoutDirty = true;              // (a spot it left may be free for a panel waiting for it)
    }
    if (d == Drag::Resize && s->spot0 != sswin::Spot::None)
    {
        // docked (task 17b): a click on the collapse grip folds it; a drag keeps its new size (saved now)
        const bool moved = s->moved;
        s->moved         = false;
        if (!moved)
        {
            if (s->foldPress && collapse(w, true))
                s->swallowAt = LLTimer::getTotalSeconds(); // its double click's second press is not the world's
            return;
        }
        s->layoutDirty = true; // the room it gave back or took
        for (SSNewUIWindow* m : groupAt(s, w->mSpot))
            if (m != w)
                remember(m, true); // the spot's tabs share the size (task 17c)
    }
    else if (d == Drag::Resize && w->mRect != s->r0)
        w->mWant = sswin::Spot::None; // a floating panel waiting for room, resized: its new float size is the person's choice
    remember(w, true);
    (void)x;
    (void)y;
}

bool SSNewUIWindows::cancelDrag()
{
    State* s = gState;
    if (!s || !s->dragWin || (s->drag != Drag::Move && s->drag != Drag::Resize))
        return false;
    SSNewUIWindow* w = s->dragWin;
    const Drag     d = s->drag;
    s->drag          = Drag::None;
    s->dragWin       = nullptr;
    if (d == Drag::Move && s->moved)
        hideDock(s, w);
    // back where it was: docked again at its spot if it was
    w->mRect      = d == Drag::Move ? s->home0 : s->r0;
    w->mSpot      = d == Drag::Move ? s->spot0 : w->mSpot;
    w->mFloat     = s->float0; // (its own size: a docked resize changed it)
    w->mStretch   = s->stretch0;
    w->mCollapsed = s->collapsed0;
    // its spot's tabs (task 17c): their shared size back, and it shows again if it showed
    for (SSNewUIWindow* m : groupAt(s, w->mSpot))
        if (m != w)
        {
            m->mFloat.w = s->float0.w;
            m->mFloat.h = s->float0.h;
            m->mStretch = s->stretch0;
            clampWindow(s, m);
            apply(m);
        }
    if (w->mSpot != sswin::Spot::None && s->front0)
        showTab(s, w);
    clampWindow(s, w);
    apply(w);
    s->moved   = false;
    s->changed = true;
    return true;
}

void SSNewUIWindows::deactivate()
{
    if (gState)
        setActive(gState, nullptr);
}

SSNewUIWindow* SSNewUIWindows::activeWindow() const { return gState ? gState->activeWin : nullptr; }

bool SSNewUIWindows::handleReturn(Rml::Element* field, MASK mask)
{
    SSNewUIWindow* w = windowOf(field);
    return w && w->onReturn(field, mask);
}

bool SSNewUIWindows::handleKey(KEY key, MASK mask, Rml::Element* field)
{
    State*         s = gState;
    SSNewUIWindow* w = s ? (field ? windowOf(field) : s->activeWin) : nullptr;
    if (!w)
        return false;
    // decision 26: a question asked in a window that shows takes the window's keys first: Enter the answer the ring is on,
    // else the default after the guard (never one that destroys), Esc the safe answer, Tab / Shift+Tab and the arrows
    // move the ring, Space presses its answer; the window's other keys stay with it, and every other key goes on to the
    // rest of the viewer (the card holds only its window; final review I4, M8)
    if (w->asking() && showingNow(w))
    {
        const double open = LLTimer::getTotalSeconds() - w->mAskedAt;
        const bool   none = mask == MASK_NONE;
        if (none && (key == KEY_RETURN || key == KEY_PAD_RETURN || key == ' '))
        {
            const int i = w->mQuestionView.hot >= 0 ? (open < ssparts::kDialogGuardSec ? -1 : w->mQuestionView.hot)
                                                    : key == ' ' ? -1 : ssparts::dialogKey(w->mQuestions.plan(), true, open);
            if (i >= 0)
                w->answerQuestion(i);
            s->changed = true;
            return true;
        }
        if (none && key == KEY_ESCAPE)
        {
            if (const int i = ssparts::dialogKey(w->mQuestions.plan(), false, open); i >= 0)
                w->answerQuestion(i);
            s->changed = true;
            return true;
        }
        if ((key == KEY_TAB && !(mask & (MASK_CONTROL | MASK_ALT))) || (none && (key == KEY_LEFT || key == KEY_RIGHT)))
        {
            ssparts::answerStep(w->mQuestionView, key == KEY_LEFT || (key == KEY_TAB && (mask & MASK_SHIFT)) ? -1 : 1);
            w->dirty("wdlgHot");
            return true;
        }
        if (none && (key == KEY_UP || key == KEY_DOWN || key == KEY_PAGE_UP || key == KEY_PAGE_DOWN || key == KEY_HOME || key == KEY_END ||
                     key == KEY_DELETE || key == KEY_BACKSPACE))
            return true; // (the window's own keys: not under the card)
        return false;
    }
    if(ssnewui::dropdownKey(s->context,key,mask)){s->changed=true;return true;}
    // decision 26: an open context menu takes Up, Down, Right and Left (its submenus) and Enter
    // (a row the pointer only rests on is not the keys': with a field typing, Enter, Right and Left close the menu and go
    // on to the field, ssparts::keyedHot; final review I2)
    if (w->menuOpen() && mask == MASK_NONE && field && ssparts::keyedHot(w->mMenuView) < 0 &&
        (key == KEY_RIGHT || key == KEY_LEFT || key == KEY_RETURN || key == KEY_PAD_RETURN))
        w->closeMenu();
    if (w->menuOpen() && mask == MASK_NONE && showingNow(w))
    {
        ssparts::MenuView& mv = w->mMenuView;
        if (key == KEY_RIGHT || key == KEY_RETURN || key == KEY_PAD_RETURN)
            w->syncMenuScroll(); // (a submenu opens level with its branch row as it shows)
        if (key == KEY_UP || key == KEY_DOWN)
        {
            ssparts::menuStep(mv, key == KEY_DOWN ? 1 : -1);
            w->dirty("wmenuLevels");
            w->scrollMenuHot();
            return true;
        }
        if (key == KEY_RIGHT)
        {
            if (ssparts::menuOpenSub(mv))
                w->dirty("wmenuLevels");
            return true;
        }
        if (key == KEY_LEFT)
        {
            if (ssparts::menuCloseSub(mv))
                w->dirty("wmenuLevels");
            return true;
        }
        if (key == KEY_RETURN || key == KEY_PAD_RETURN)
        {
            const ssparts::MenuLevel& l = mv.levels.back();
            if (ssparts::menuOpenSub(mv))
                w->dirty("wmenuLevels");
            else
                w->pickMenu(l.depth, l.hot);
            return true;
        }
    }
    // Esc backs out one level (rule 2.7, ssparts::escStep): an open menu first, then a popover of the window's own, then a
    // search field's text; the field
    // and the window letting go follow below, as before
    if (key == KEY_ESCAPE && mask == MASK_NONE)
    {
        auto* input  = field && inSearch(field, w->doc) ? dynamic_cast<Rml::ElementFormControl*>(field) : nullptr;
        const bool typed = input && !input->GetValue().empty();
        switch (ssparts::escStep(w->menuOpen(), false, input != nullptr, typed, w->popoverOpen()))
        {
            case ssparts::Esc::ClosePopover:
                w->closePopover();
                s->changed = true;
                return true;
            case ssparts::Esc::CloseMenu:
                w->backOutMenu();
                return true;
            case ssparts::Esc::ClearField:
                clearSearch(input);
                s->changed = true;
                return true;
            default:
                break;
        }
    }
    if (field)
        return w->onFieldKey(field, key, mask);
    if (key == KEY_ESCAPE && mask == MASK_NONE)
    {
        // the window's own level first (a menu or popover of its own), then the panel level: Esc lets the
        // window go (rule 2.7) -- no longer the active one, so the next Esc is the world's, as Esc
        // unfocuses a classic floater. It never closes it: its close button and its command do.
        if (w->onKey(key, mask))
            return true;
        setActive(s, nullptr);
        return true;
    }
    if (key == KEY_TAB && !(mask & (MASK_CONTROL | MASK_ALT)))
    {
        s->context->ProcessKeyDown(Rml::Input::KI_TAB, (mask & MASK_SHIFT) ? Rml::Input::KM_SHIFT : 0);
        s->changed = true;
        return true;
    }
    // A virtual list owns Enter to focus its selected editor, rather than
    // synthesizing a click on the list container.
    if (key == KEY_RETURN && mask == MASK_NONE)
        if (auto* focus = s->context->GetFocusElement(); focus
            && focus->GetAttribute<Rml::String>("role", "") == "listbox" && w->onKey(key, mask))
        {
            s->changed = true;
            return true;
        }
    // Space / Enter press the focused control of the window.
    if ((key == ' ' || key == KEY_RETURN) && mask == MASK_NONE)
        if (Rml::Element* focus = s->context->GetFocusElement(); focus && focus != w->doc && windowOf(focus) == w)
        {
            focus->Click();
            s->changed = true;
            return true;
        }
    return w->onKey(key, mask);
}

void SSNewUIWindows::drawClassicOverlays()
{
    VK_UI_HITCH_SCOPE("vk_uiClassicOverlays");
    State* s = gState;
    LLView* root = LLUI::getInstance()->getRootView();
    if (!s || !root) return;
    if (std::none_of(s->wins.begin(),s->wins.end(),[](const auto& w)
            { return w->doc && w->doc->IsVisible() && !w->mMinimised && !showsTab(w.get()) && !tabHidden(w.get()) && w->classicOverlay(); })) return;
    const float rootHeight = float(root->getRect().getHeight());
    for (size_t z = 0; z < s->order.size(); ++z)
        for (const auto& window : s->wins)
        {
            SSNewUIWindow* w = window.get();
            if (w->mId != s->order[z] || w->mMinimised || showsTab(w) || tabHidden(w) || !w->doc || !w->doc->IsVisible()) continue;
            auto* element = w->doc->GetElementById("nativeMap");
            if (!element || !element->IsVisible()) continue;
            LLView* view = w->classicOverlay();
            if (!view) continue;
            const float density = w->doc->GetContext()->GetDensityIndependentPixelRatio();
            // Context::Update belongs inside the Rml renderer's capture transaction.
            // During move/resize, wait for that layout to publish rather than drawing
            // the classic live view at a stale aperture (normally one frame).
            if (std::fabs(w->doc->GetAbsoluteLeft()/density-w->mRect.x)>1.f
                || std::fabs(w->doc->GetAbsoluteTop()/density-w->mRect.y)>1.f
                || std::fabs(w->doc->GetOffsetWidth()/density-w->mRect.w)>1.f
                || std::fabs(w->doc->GetOffsetHeight()/density-w->mRect.h)>1.f) continue;
            const sswin::Rect rect{ element->GetAbsoluteLeft()/density, element->GetAbsoluteTop()/density,
                                   element->GetClientWidth()/density, element->GetClientHeight()/density };
            if (!std::isfinite(rect.x) || !std::isfinite(rect.y) || !std::isfinite(rect.w) || !std::isfinite(rect.h)
                || rect.w < 2.f || rect.h < 2.f) continue;
            const S32 width = S32(rect.w), height = S32(rect.h);
            if (view->getRect().getWidth() != width || view->getRect().getHeight() != height) view->reshape(width,height);
            view->setOrigin(S32(rect.x),S32(rootHeight-rect.bottom()));
            std::array<sswin::Rect,64> clips{}; clips[0]=rect; size_t count=1;
            for (size_t j = z+1; j < s->order.size() && count; ++j)
                for (const auto& other : s->wins)
                    if (other->mId == s->order[j] && other->doc && other->doc->IsVisible() && !tabHidden(other.get()))
                    { auto cover = other->mRect; if (other->mMinimised && !showsTab(other.get())) cover.h=kHeadDp; sswin::excludeOverlay(clips,count,cover); }
            // The native window's own context menu also stays over its map.
            if (auto* menu = w->doc->GetElementById("menu"); menu && menu->IsVisible())
                sswin::excludeOverlay(clips,count,{menu->GetAbsoluteLeft()/density,menu->GetAbsoluteTop()/density,
                                                   menu->GetOffsetWidth()/density,menu->GetOffsetHeight()/density});
            for (size_t i=0; i<count; ++i)
            {
                const auto& c=clips[i];
                LLLocalClipRect clip(LLRect(S32(c.x),S32(rootHeight-c.y),S32(c.right()),S32(rootHeight-c.bottom())));
                LLUI::pushMatrix(); LLUI::translate(F32(view->getRect().mLeft),F32(view->getRect().mBottom));
                view->draw(); LLUI::popMatrix();
            }
        }
}

bool SSNewUIWindows::overlayToolTip(Rml::Element* hover, MASK mask)
{
    auto* w=windowOf(hover);
    if (!w) return false;
    bool isMap=false;
    for (auto* e=hover;e && e!=w->doc;e=e->GetParentNode()) if (e->GetId()=="nativeMap") { isMap=true; break; }
    if (!isMap) return false;
    if (auto* view=w->classicOverlay())
    { S32 x=0,y=0; LLUI::getInstance()->getMousePositionLocal(view,&x,&y); return view->handleToolTip(x,y,mask); }
    return false;
}

void SSNewUIWindows::resetLayout()
{
    State* s=gState;
    if(!s) {gSavedSettings.setString(kStateSetting,"");return;}
    s->saved.clear(); s->screen=currentScreen();
    for(auto& window:s->wins)
    {
        if(const auto* kind=kindFor(window.get()))
        {
            auto rect=kind->place;
            rect.x=rect.x<0 ? s->screen.right+rect.x-rect.w : s->screen.left+rect.x;
            rect.y=rect.y<0 ? s->screen.bottom+rect.y-rect.h : s->screen.top+rect.y;
            window->mSpot=window->mWant=sswin::Spot::None; window->mBorrowed=false; window->mStretch=window->mCollapsed=false; // every panel floats in its default home again
            window->mRect=rect;window->mMinimised=false;clampWindow(s,window.get());apply(window.get());
            remember(window.get(),true);
        }
    }
    s->savedDirty=true;writeSaved(s);s->changed=true;
}

// ---- camera mode (task 26): play's saved state, taken and put back (ssnewuiwindow.h) ----

std::vector<sswin::Saved> SSNewUIWindows::savedSnapshot() const
{
    return gState ? gState->saved : std::vector<sswin::Saved>();
}

void SSNewUIWindows::restoreSaved(const std::vector<sswin::Saved>& saved)
{
    State* s = gState;
    if (!s)
        return;
    s->saved       = saved;
    s->savedDirty  = true; // written at the next sync with no drag running
    s->layoutDirty = true;
    s->changed     = true;
}

void SSNewUIWindows::flushSaved()
{
    if (State* s = gState)
    {
        s->savedDirty = true;
        writeSaved(s);
    }
}

void SSNewUIWindows::rememberOpen(SSNewUIWindow* w)
{
    if (w)
        remember(w, true);
}

ssparts::Question ssnewui::unsavedQuestion(const std::string& name, std::function<void(S32 option)> answered)
{
    ssparts::Question q;
    LLStringUtil::format_map_t args;
    args["[NAME]"] = name;
    q.title   = LLTrans::getString("NewUIUnsavedTitle", args);
    q.message = LLTrans::getString("NewUIUnsavedMessage");
    q.buttons = { { "dont", LLTrans::getString("NewUIUnsavedDontSave") },
                  { "cancel", LLTrans::getString("NewUIUnsavedCancel"), false, true },
                  { "save", LLTrans::getString("NewUIUnsavedSave"), true } };
    q.answer = [answered](int i) { if (answered) answered(i == 2 ? 0 : i == 0 ? 1 : 2); };
    return q;
}

bool SSNewUIWindows::clearSearchField(Rml::Element* field)
{
    SSNewUIWindow* w     = field ? windowOf(field) : nullptr;
    auto*          input = dynamic_cast<Rml::ElementFormControl*>(field);
    if (!w || !input || !inSearch(field, w->doc) || input->GetValue().empty())
        return false;
    return clearSearch(field);
}
