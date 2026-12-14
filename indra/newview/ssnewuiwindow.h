// #703 The new interface's floating windows: the framework every native window is built on.
//
// A window is one RmlUi document on the kit (body class "window": the panel surface, >= 0.92
// opaque in both themes, never text on raw glass) with the kit's frame templates: <whead/> (the
// header: title, where it lives (the more button's menu, ssnewuiwindowwhere.h), close) and <wgrip/> (the resize grip). Its controller is an
// SSNewUIWindow bound to the viewer's models; the framework owns everything else:
//  - geometry in UI units (dp; follows the UI scale and the display scale): moved by the title
//    bar, resized by the grip, snapped to the screen edges and to the other windows, kept on screen
//    (ssnewuiwindowlayout.h, tested by the newui-windows check);
//  - z order (a click raises) and focus (the clicked window is the active one: its title is lit,
//    Esc closes it, Tab moves through its controls; a click on the world or a classic floater
//    takes that away);
//  - docking (task 17a, decision 3, board 6; geometry in ssnewuiwindowdock.h): dragged by its header
//    against the left, right or bottom edge or into a corner, a panel shows where it will dock (the
//    snap preview at its own size, a hint naming the spot, a dashed outline where it was) and docks
//    there when let go; let go anywhere else it floats, and a docked panel dragged away floats again.
//    The "where it lives" menu's Dock rows do the same. A docked panel sits at its own size under the
//    top bar, clear of the pin bars (setKeepClear), over the world (rule 2.4); Esc, a right press or
//    the capture lost cancel a drag (nothing moves);
//  - a docked panel resizes from its free edges and its free corner, stretches to the full height of its
//    edge (the full width at the bottom) when a free edge is dragged to the screen edge, and folds to its
//    edge tab by the grip on its inner edge or "Collapse to the edge" (task 17b, decision 3, board 10);
//  - two panels docked at one spot are tabs in the shared header (task 17c, rule 8.7, board 6): the
//    shown one full strength, ⋯ and ✕ acting on it; a press on a tab shows it, dragging a tab out undocks
//    just that panel, closing the shown tab shows the next; collapse, stretch, fold and size are the spot's;
//  - saved state: position, size, open, minimised, the docked spot, its collapse / stretch, its tab order and
//    whether it is the tab showing per window key, in
//    UINewWindowState (one string, Persist 1, written only when a drag or a choice ends); windows that
//    were open come back at login;
//  - several instances of the kinds that allow it (conversations torn off, inventory windows):
//    each its own data model ("inv", "inv2", ...) and saved key ("inventory", "inventory.2");
//  - theme switches (the documents reload; models and state stay) and camera mode (the RmlUi host
//    hides and re-shows every document).
//
// Rendering order: the RmlUi layer draws above every classic LLView floater, so native windows
// are always in front of classic ones (they cannot interleave); the keyboard goes to whichever
// was clicked last.
//
// On with the new interface (task 18, decision 12): Settings whenever the new interface runs; the
// routing table (ssnewuiwindowroute.h) sends every way of opening the classic People to its native
// panel, and every way of opening the classic Conversations to the native chat (2026-11-27); Inventory
// and every other window open classic. The native Inventory opens only where the new interface opens
// it directly (the command surface's inventory search, camera mode's Menu).
#pragma once

#include "ssnewuiparts.h"
#include "ssnewuiwindowdock.h"
#include "ssnewuiwindowroute.h"
#include "stdtypes.h"
#include "llkeyboard.h"
#include "llui.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Rml
{
class Context;
class DataModelConstructor;
class Element;
class Event;
class ElementDocument;
}

class LLSD;
class LLView;

class SSNewUIWindow
{
public:
    virtual ~SSNewUIWindow() = default;
    // The document (ssnewuiwindowdocs.h) and the data model name written in it.
    virtual const char* rml() const   = 0;
    virtual const char* model() const = 0;
    // Binds the window's variables and callbacks (the framework has bound "title" and "active").
    virtual bool bind(Rml::DataModelConstructor& m) = 0;
    // Each frame while open: refresh from the models (the window decides its own rate). True when
    // something changed (the layer is captured again).
    virtual bool sync(F64 now) = 0;
    // The shared in-place image bridge replaced/retired an image. Refresh bound
    // image sources before this frame's capture, independent of metadata polling.
    virtual void mediaChanged() {}
    // Enter in one of its text fields; true when handled.
    virtual bool onReturn(Rml::Element* field, MASK mask) { return false; }
    // A key while one of its text fields types (before the field gets it): Tab completion, Up for
    // the last line ...; true when handled.
    virtual bool onFieldKey(Rml::Element* field, KEY key, MASK mask) { return false; }
    // A key while the window is active and no field types (Up / Down / PgUp / PgDn / Delete ...).
    virtual bool onKey(KEY key, MASK mask) { return false; }
    // The left button went down over `hover` (inside its body): true to start a drag of the
    // window's own (inventory items onto the world); then dragMove / dragEnd follow.
    virtual bool wantsDrag(Rml::Element* hover) { return false; }
    virtual void dragMove(S32 dx, S32 dy) {}
    virtual void dragEnd() {}
    // Inventory offers keep the classic give helper and its confirmation / RLV rules.
    virtual void inventoryDrop(bool drop, EDragAndDropType type, void* cargo, EAcceptance* accept)
    { *accept = ACCEPT_NO; }
    // A row destination also needs the actual hover, modifiers and classic tooltip. Existing
    // window adapters retain their original drop override through this default forwarding.
    virtual void inventoryDropAt(Rml::Element* hover, MASK mask, bool drop, EDragAndDropType type,
                                 void* cargo, EAcceptance* accept, std::string& tooltip)
    { inventoryDrop(drop, type, cargo, accept); }
    virtual void onClosed() {}
    // The person asked to close it (its close button, Esc, a toggle): false keeps it open (it asks first,
    // e.g. Profile's unsaved changes, or closes a menu of its own first). Code closing it does not ask.
    virtual bool closeRequested() { return true; }
    // A classic live drawing, embedded at the RML nativeMap element (currently LLNetMap).
    // Its model/input stay classic; the framework clips it against higher native windows.
    virtual LLView* classicOverlay() { return nullptr; }
    // Opened again with `arg` (a conversation to show): select it.
    virtual void reveal(const std::string& arg) {}
    // The field a person opening it types into first (Inventory's and People's search, Chat's line), by
    // element id; null for none. Focused once it shows after an open (not when it comes back at login).
    virtual const char* openField() const { return nullptr; }
    // It shows the view `arg` names (as reveal takes it) now: a menu's view toggle closes it (task 18).
    virtual bool showing(const std::string& arg) const { return false; }
    // The NewUI event API's "input": what a pointer and keyboard would do (select a view, type a
    // filter or a line, open the context menu), for tests on a box without input. True when used.
    virtual bool onTest(const LLSD& args) { return false; }
    // The panel's own rows at the top of its "where it lives" menu, above the framework's (a line between):
    // the Chat panel's conversation actions and its view choices. None by default.
    struct WhereRow
    {
        std::string           label;
        bool                  check = false, on = false, off = false;
        bool                  lineAbove = false, bad = false; // a separator before it; an action that destroys (rule 6.5)
        std::function<void()> run;
    };
    virtual std::vector<WhereRow> whereRows() { return {}; }

    // ---- the framework's (set before bind) ----
    std::string          key;   // saved-state key ("chat", "inventory.2")
    std::string          kind;  // registered kind ("chat", "inventory")
    std::string          title;
    std::string          wstatus; // a short muted word after the title in the header ("typing…"); "" for none
    std::string          arg;   // what it was opened with (a session id ...)
    bool                 active = false;
    Rml::DataModelHandle handle;
    Rml::ElementDocument* doc = nullptr;
    // Tells the framework the document changed (capture again).
    void dirty(const char* variable);
    void setTitle(const std::string& t);
    void setHeadStatus(const std::string& s);
    bool changed = true;
    // Helpers for windows' lists and menus: how many rows of `rowDp` the element `id` shows (at
    // least 1, at most `most`); where the pointer of a mouse event is inside the element `id`, in dp.
    int  visibleRows(const char* id, float rowDp, int most) const;
    bool pointerIn(const Rml::Event& event, const char* id, float& xDp, float& yDp, float& wDp, float& hDp) const;
    // A mouse event's button (0 left, 1 right, 2 middle).
    static int buttonOf(const Rml::Event& event);

    // ---- decision 26: a question asked over the window's own body (ssnewuiparts.h) ----
    // Shown at once (or after the ones already asked), holding only this window: its body dims, its fields let go,
    // Enter gives the filled answer after half a second (never one that destroys), Esc the safe one. The answer is
    // called exactly once, also when the window closes first (its safe answer).
    void ask(ssparts::Question q);
    bool asking() const { return !mQuestions.empty(); }
    ssparts::QuestionView  mQuestionView; // the card's variables (ssparts::bindQuestion)

    // ---- decision 26: one context menu, drawn in the window's own document (ssnewuiparts.h) ----
    // Opens `rows` for a press at xDp, yDp from the window's top left, kept on the screen (past the window's edges) and no
    // taller than it (it scrolls), `widthDp` wide. A row clicked (or the hot one on Enter) closes it, then runs the row's own `run`, or
    // else `pick` gets that row's index (of the menu, not a submenu). A row with `sub` is a branch: it opens its rows
    // beside it (the pointer over it, Right or Enter) and Left or Esc closes them again. `byKeys`: opened from the
    // keyboard (Shift+F10, a More by keys), its first row is hot. Esc, a press outside it, the window letting go or
    // closing close it without a pick. One at a time: showing another replaces it.
    // A popover of the window's own, not a menu (Chat's emoji picker, its suggestions): Esc closes it after the menu and
    // before a search field's text (rule 2.7, ssparts::Esc::ClosePopover).
    virtual bool popoverOpen() const { return false; }
    virtual void closePopover() {}
    void showMenu(std::vector<ssparts::MenuRow> rows, float xDp, float yDp, std::function<void(int row)> pick = {},
                  float widthDp = ssparts::kMenuWidthDp, bool byKeys = false);
    void closeMenu();
    bool menuOpen() const { return mMenuView.on; }
    void pickMenu(int depth, int row);
    void hoverMenu(int depth, int row);
    void scrollMenuHot(); // the deepest level's hot row in view (after a key moved it)
    void syncMenuScroll(); // each level's scroll as it shows (a submenu opens level with its branch row)
    void backOutMenu();    // Esc on an open menu: its deepest submenu closes, or the menu (rule 2.7, one level)
    ssparts::MenuView        mMenuView;
    std::function<void(int)> mMenuPick;
    ssparts::QuestionQueue mQuestions;
    double                 mAskedAt = 0.0; // when the question showing came up (Enter's guard)
    void answerQuestion(int index);        // its answer: the next question shows, or the card goes
    void showQuestion();                   // the question showing into the view

    // ---- the framework's own (ssnewuiwindow.cpp; windows leave them alone) ----
    int        mId = 0;
    std::string mModelName;
    sswin::Rect mRect;  // where it shows (docked: its spot's rect)
    sswin::Spot mSpot = sswin::Spot::None; // docked there (ssnewuiwindowdock.h), or floating
    sswin::Spot mWant = sswin::Spot::None; // where it was docked by the person: it floats meanwhile when there is no room
    sswin::Rect mFloat;    // docked: where it floats again, at its own size (the docked size)
    sswin::Rect mDockRect; // docked: its spot's rect (mRect differs while it is out by pointing)
    bool        mBorrowed = false; // docked, shown elsewhere for a while (out beside its pin)
    bool        mStretch = false;   // docked: stretched to the full height of its edge (the full width at the bottom), task 17b
    bool        mCollapsed = false; // docked in a side edge or a corner: folded to its edge tab (task 17b)
    sswin::Rect mOpenRect; // docked: its rect at its spot open (collapsed: kept for it; nothing else docks there)
    int         mTabOrder = 0;      // docked (or waiting for its spot): its place among the tabs there (task 17c)
    bool        mTabFront = false;  // ... marked as the tab showing there (sswin::frontAt decides)
    std::string mTabsSig;           // the shared header's tabs as last written (refreshTabs)
    bool        mPeek = false;      // opened by pointing at its pin into a spot's tabs, not kept: no tab of theirs yet
    bool        mMinimised = false, mPlaced = false;
    F64         mFocusUntil = 0.0;  // opened: its openField() is focused once it shows, until then
    float       mDensityApplied = 0.f;
    bool        mClosingNow = false; // inside close(): an answer that closes it again does nothing more
};

class SSNewUIWindows
{
public:
    using DocumentLoader = std::function<Rml::ElementDocument*(const char* rml, const char* name)>;
    using Factory        = std::function<std::unique_ptr<SSNewUIWindow>(const std::string& arg)>;
    struct Kind
    {
        std::string kind, title;
        Factory     make;
        sswin::Rect place; // default rect: x / y from the screen's left / top (negative: from the right / bottom)
        float       minW = 240.f, minH = 160.f;
        bool        multi   = false; // several instances (each its own saved key)
        bool        restore = true;  // reopened at login when it was open
        bool        restoreInstances = false; // the other instances too (inventory windows; not torn-off chats)
    };

    static SSNewUIWindows& instance();
    void registerKind(const Kind& kind);

    // ---- routing (task 18, ssnewuiwindowroute.h) ----
    // The routing table's state now: the windows run, the RmlUi host abandoned, UINewWindowsDev as read
    // at start, the classic row's bypass.
    ssroute::State routeState() const;
    // The native panel `kind` can open now (Inventory and People with the new interface, not after the
    // RmlUi host was abandoned; chat on its flag): where the new interface opens it directly.
    bool nativeOn(const std::string& kind) const;
    // Every classic way into `kind`'s classic window opens it now (People; chat on its flag).
    bool routes(const std::string& kind) const;
    // ... and it may open now: the classic floater it stands for could show (RLVa: @showinv, the validate
    // signal, LLFloaterSidePanelContainer::canShowPanel).
    bool canOpen(const std::string& kind) const;

    bool start(Rml::Context* context, const DocumentLoader& load);
    void stop();
    bool active() const;
    void drawClassicOverlays();
    bool overlayToolTip(Rml::Element* hover, MASK mask);
    // The documents again under new tokens (a theme switch); windows, models and places stay.
    void reload(const DocumentLoader& load);
    void resetLayout();
    // Each frame (ssnewui.cpp): `density` framebuffer pixels per UI unit; `glass` the SDR blur.
    // True when a window's document changed.
    bool sync(float density, bool glass);
    float density() const; // the last sync's framebuffer pixels per UI unit (RmlUi px = UI units * density)

    // Opens (or raises) the kind's window; `arg` selects inside it (a conversation). A multi kind
    // opens a new instance with `fresh`.
    // `peek`: opened by pointing at its pin (it comes out beside the pin for a while): docked at a spot that
    // holds panels it goes behind their shown tab and changes nothing of theirs (task 17c fix round 1).
    SSNewUIWindow* open(const std::string& kind, const std::string& arg = std::string(), bool fresh = false, bool peek = false);
    // Open and in front: closes; open behind another: raises; closed: opens.
    void toggle(const std::string& kind);
    // The kind's main window on the view `view` (reveal's argument): open, in front and showing it, it
    // closes; else it opens or comes up showing it (task 18: the classic menu's People views).
    void toggleView(const std::string& kind, const std::string& view);
    bool isOpen(const std::string& kind) const;
    void close(SSNewUIWindow* w);
    SSNewUIWindow* find(const std::string& key) const;
    // A window shown for a while somewhere else (a panel out on pointing beside its pin, decision 2):
    // its rect, and placing it (kept on the screen) without storing that as its place unless
    // `remember`. The screen area windows use (UI units from the top left).
    sswin::Rect rectOf(const SSNewUIWindow* w) const;
    void place(SSNewUIWindow* w, const sswin::Rect& r, bool remember);
    // Makes `w` the active window again (null: none) without raising it: a panel opened by pointing
    // gives activation back to the window that had it.
    void activate(SSNewUIWindow* w);
    sswin::Screen screen() const;
    std::vector<SSNewUIWindow*> windows() const;
    // Docks `w` at `spot` (None: floats it where it floated), as the "where it lives" menu does; false
    // when there is no room there (ssnewuiwindowdock.h: roomToDock).
    bool dock(SSNewUIWindow* w, sswin::Spot spot);
    // Folds the panel docked at a side edge or in a corner to its edge tab (`on`), or brings it back, as
    // its collapse grip, its tab and "Collapse to the edge" do (task 17b); false when it cannot.
    bool collapse(SSNewUIWindow* w, bool on);
    // Docked and folded to its edge tab (pointing at its pin shows it beside the pin, then back to its tab).
    bool collapsed(const SSNewUIWindow* w) const;
    // Docked behind the tab showing at its spot (task 17c; pointing at its pin shows it beside the pin, then
    // back behind the tab).
    bool hiddenTab(const SSNewUIWindow* w) const;
    // The second press of a double click whose first restored a panel from its tab or collapsed it by its
    // grip: taken (true) so it neither presses the restored content nor reaches the world.
    bool takeDoubleClick();
    // Each frame (ssnewui.cpp): what docked panels keep clear of, dp from the window's top left: the pin
    // bars out for good, folded bars' tabs, the Stand up pill, the top bar at the bottom edge.
    void setKeepClear(const std::vector<sswin::Clear>& clear);
    // A window's search field (.wsearch) holding text empties (Esc's ClearField, rule 2.7); false when `field` is not one
    // or is empty.
    bool clearSearchField(Rml::Element* field);
    // How far in from the window's right edge the panels docked there reach (0 none), dp: the card
    // column keeps clear of them.
    float rightDockDp() const;
    // How far in from the left edge the panels docked there reach (0 none), dp: the notes keep clear.
    float leftDockDp() const;

    // ---- input (the new interface's input view, ssnewui.cpp; UI units, y up as LLView) ----
    bool ownsDocument(const Rml::ElementDocument* doc) const;
    SSNewUIWindow* windowOf(const Rml::Element* e) const;
    // Left button down over `hover` (a window's element): the frame's part (move, resize, close,
    // minimise) is the framework's; true when it took the press (not passed to RmlUi). Raises
    // and activates the window either way.
    bool mouseDown(Rml::Element* hover, S32 x, S32 y, MASK mask, bool doubleClick);
    // Any other button over a window: raise and activate it only (no move, resize or drag).
    void focus(Rml::Element* hover);
    // Folded, collapsed to its edge tab or behind another tab: it opens again where it lives, in front and the active
    // one (as open() does for a window already open; a question it asks never waits unseen, decision 26).
    // `showItsTab` false: behind another tab it stays there (pointing at its pin, a peek).
    void bringToView(SSNewUIWindow* w, bool showItsTab = true);
    // While the framework drags (move / resize / a window's own drag): pointer moves and release.
    bool dragging() const;
    void mouseMove(S32 x, S32 y);
    void mouseUp(S32 x, S32 y);
    // Esc, a right press or the capture lost while a window is moved or resized: back where it was
    // (docked again if it was), no preview; true when a drag was cancelled.
    bool cancelDrag();
    // The pointer went down elsewhere (world, classic floater): no window is active.
    void deactivate();
    SSNewUIWindow* activeWindow() const;
    // Keys for the active window (Esc closes, Tab moves focus, the window's own); `field` is its
    // focused text field or null. True when handled.
    bool handleKey(KEY key, MASK mask, Rml::Element* field);
    bool handleReturn(Rml::Element* field, MASK mask);

    // ---- camera mode (task 26, decision 9.3; sscamerapanelctl.cpp) ----
    // The saved state as it is in memory, and put back as it was: camera mode's panels never change play's saved
    // state (a join at a spot, a relayout meanwhile). Putting it back stores it and lays the windows out again at
    // the next sync (the screen may have changed meanwhile).
    std::vector<sswin::Saved> savedSnapshot() const;
    void restoreSaved(const std::vector<sswin::Saved>& saved);
    // The saved state written to the setting now (camera mode quitting: no later sync writes it).
    void flushSaved();
    // A window opened while camera mode showed, open in play after it: saved as open where it is.
    void rememberOpen(SSNewUIWindow* w);
};

namespace ssnewui
{
// The unsaved-changes question a window asks over its own body (decision 26): Don't Save, Cancel, Save (the filled one,
// last); `answered` gets the classic SaveChanges option (0 Yes = save and close, 1 No = close, 2 Cancel = stay), Cancel
// also when the window goes first. `name` fills the title ("Save changes to [NAME]?").
ssparts::Question unsavedQuestion(const std::string& name, std::function<void(S32 option)> answered);
} // namespace ssnewui
