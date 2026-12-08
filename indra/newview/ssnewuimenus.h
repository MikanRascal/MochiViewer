// #703 The new interface without the classic menu bar: the top row (menu bar and status bar) is
// hidden in world, and its functions have new homes (doc/newui-menus.md, the newui-menus check):
//  - the Menu (board 3; the top bar's Menu button, F10), generated each time it opens from the
//    classic menu bar (ssnewuimenunav.h): on the left Settings (Ctrl+P), the menu bar's top-level
//    menus in their order (Advanced, Develop, RLVa, Combat while the classic viewer shows them),
//    Windows (every window by name), Status bar (which parts the status area shows), the Auto-hide
//    bars switch, "Reset the layout" and "Use the classic interface" (asks first: at the next login). On
//    the right the open menu's live items, one line each, with their keys, checks, greyed rows
//    (their own enable / visible callbacks: RLVa's restrictions too) and submenus opening in place,
//    flowing into a second column when long. A row runs and pins by its command index id
//    (llcommandindex.h); pointing at a row shows its pin button (the top bar's pins);
//  - every menu item is in the command surface (Ctrl+K) too, with its keys and enabled / checked
//    state (llcommandindex.h); the Advanced and Develop menus too, while their own toggles show them
//    (Ctrl+Alt+D, Ctrl+Alt+Q);
//  - the menu items' keys keep working: the hidden menu bar stays enabled, and the viewer window
//    offers it every accelerator as before (LLMenuGL passes keys down to hidden items);
//  - the status bar's parts are the new status bar's (ssnewuistatus.h); this file's small menus:
//    the L$ balance's actions, and a classic context menu shown in the new kit (showClassicPopup).
//
// Before login the classic login menus stay (the new interface hides the row only in world).
// Classic (UIRenderer 0 / 1) never runs this.
#pragma once

#include "ssnewuiparts.h"
#include "llkeyboard.h"
#include <functional>
#include <string>
#include <vector>

namespace Rml
{
class Context;
class ElementDocument;
}

class LLMenuGL;
class LLView;

class SSNewUIMenus
{
public:
    using DocumentLoader = std::function<Rml::ElementDocument*(const char* rml, const char* name)>;
    enum class Page
    {
        None,
        Browse,  // the Menu (board 3; toggleMain)
        Balance, // the L$ balance's actions
        Menus    // a classic context menu shown in the kit (showClassicPopup), its submenus browsed
    };

    static SSNewUIMenus& instance();
    bool start(Rml::Context* context, const DocumentLoader& load);
    void stop();
    bool active() const;
    bool reload(const DocumentLoader& load);
    bool ownsDocument(const Rml::ElementDocument* doc) const;
    // Opens `page` (Balance) with its right edge `right` dp from the window's right edge and
    // its top `top` dp from the window's top; open already, it closes.
    void toggle(Page page, int right, int top);
    // Opens the Menu with its left edge `left` dp from the window's left edge, its top `edge` dp from
    // the window's top, or (`above`: the top bar at the bottom) its bottom `edge` dp from the window's
    // bottom; open already, it closes.
    void toggleMain(int left, int edge, bool above);
    void showClassicPopup(LLMenuGL* menu, int right, int top,
                          const std::string& firstLabel, std::function<void()> firstAction);
    // A small menu of the new interface's own actions (a pin's right-click menu, board 1b): rows with
    // a tick column (`check`: `on` ticked), greyed rows, a line above a row, and submenus (`sub`: the
    // row says "›" and its rows open beside it on pointing, Right or Enter). Its left edge `left` dp
    // from the window's left edge; `up`: its bottom at `y` dp from the window's top (opened upward
    // from the pointer), else its top there; kept inside the window. Returns its serial;
    // actionsOpen(serial) is true while that menu is still open. A line never starts the menu.
    struct Action
    {
        std::string           label;
        bool                  check = false, on = false, off = false;
        bool                  lineAbove = false; // a separator before it (board 1b: above Unpin)
        bool                  bad = false;       // an action that destroys: its label in the bad colour (rule 6.5)
        std::function<void()> run;
        std::vector<Action>   sub;
    };
    unsigned showActions(std::vector<Action> rows, int left, int y, bool up = true);
    // The same rows as a window's own menu takes them (SSNewUIWindow::showMenu, decision 26): label, check, greyed, the
    // line above, the bad colour, what it runs and its submenu.
    static std::vector<ssparts::MenuRow> rowsOf(std::vector<Action> rows);
    // A classic menu's visible items as a window's own menu takes them, as its shown menu would list them (showClassicPopup):
    // each item runs itself (its own enable rule at the click), a branch is a submenu, separators are lines.
    static std::vector<ssparts::MenuRow> classicRows(LLMenuGL* menu);
    bool     actionsOpen(unsigned serial) const;
    // A menu shown by showActions is open: not modal, a press outside it or a key it does not use
    // closes it and goes on (the Menu, browsed, stays modal).
    bool     contextOpen() const;
    bool handleKey(KEY key, MASK mask=MASK_NONE);
    bool handleText(llwchar character);
    void close();
    Page openPage() const; // the top-level page open, None when closed
    // Per frame: the classic row hidden in world; true when the document changed.
    bool sync();

    // The classic top row (menu bar and status bar): hidden (the menu bar kept enabled for its
    // keys) or shown again. LLView only: safe after the RmlUi layer is gone.
    static void hideClassicRow(bool hide);
    static bool classicRowHidden();
};
