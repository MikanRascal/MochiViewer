// #703 The new interface without the classic menu bar (see ssnewuimenus.h).
#include "llviewerprecompiledheaders.h"
#include "ssnewuimenus.h"
#include "ssnewuimenustate.h"
#include "ssnewuiplace.h" // the place field's key (task 22)
#include "ssnewuimenucatalog.h"
#include "ssnewuimenunav.h"
#include "ssnewuiwindow.h"
#include "llcommandindex.h"

#include "llbuycurrencyhtml.h"
#include "llcallbacklist.h"
#include "llfirstuse.h"
#include "llfloaterreg.h"
#include "llkeyboard.h"
#include "llmenugl.h"
#include "ssnewui.h"
#include "ssnewuibarlayout.h"
#include "ssnewuikitvalues.h"
#include "ssnewuistatus.h"
#include "ssnewuistatusdocs.h"
#include "ssnewuitools.h"
#include "llnotificationsutil.h"
#include "llstartup.h"
#include "llstatusbar.h"
#include "llui.h"
#include "llviewercontrol.h"
#include "llviewermenu.h"
#include "slkeycommands.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <algorithm>
#include <cstdlib>
#include <new>
#include <string>
#include <vector>

namespace
{
constexpr size_t kMaxRows  = 18; // the small menus: rows shown at once; a longer menu scrolls (the wheel)
constexpr size_t kMaxDepth = 8;  // pages deep (the classic menus nest up to 4)
constexpr F64    kHoverDelay = 0.15; // a left row opens after the pointer rests on it this long (a
                                     // diagonal move to the items passes over the others)
constexpr F64    kRefresh    = 0.5;  // the open Menu's rows asked again (their callbacks), at most this often
constexpr int    kEdgeDp     = 4;    // the Menu kept this far inside the window
constexpr int    kChromeDp   = 14;   // the Menu's padding and border round its columns
constexpr int    kHeadDp     = 28;   // a submenu's head (its title and the way back)
constexpr char   kAutoHideSetting[] = "UINewAutoHideBars";
constexpr int    kActionsWidthDp = 232; // showActions' menu (board 1b's pin menu)
constexpr int    kFlyWidthDp     = 200; // its submenu, beside it (board 1b's Bar style)

// One row of the small menus as the document shows it.
struct MenuRow
{
    std::string label, hint;
    bool        check = false, on = false, off = false, branch = false, sep = false;
    bool        tick = false; // a tick column (the actions' menus, board 1b) instead of a check box
    bool        bad = false;  // an action that destroys (rule 6.5)
};

// What a row of the small menus does.
struct Act
{
    enum class Type
    {
        None,
        Func,   // runs `fn` (closes the menu unless `keep`)
        Item,   // a classic menu item: its own commit (enabled only), as a click on it
        Branch  // a classic submenu: browse into it
    };
    Type                  type = Type::None;
    std::function<void()> fn;
    LLHandle<LLView>      view;
    bool                  keep = false; // a toggle that keeps the menu open
};

// A page on the stack: which, and for Menus the classic menu shown (null: the menu bar).
struct Level
{
    SSNewUIMenus::Page page = SSNewUIMenus::Page::None;
    LLHandle<LLView>   menu; // a classic submenu (Menus); none: the menu bar itself
    std::string        title;
    bool               sub = false; // `menu` was set (gone: back to the top)
};

// ---- the Menu (board 3) ----

// A row of either column as the document shows it. Left: `open` its menu shows on the right, `gear`
// the Settings row, `toggle` a switch (`on` its state), `bad` an action that destroys. Items: `on`
// checked. `pin` it has a pin button (`id` the command it pins), `sel` the keyboard is on it.
struct MainRow
{
    std::string label, hint, id, tip;
    int         at = -1;
    bool        sep = false, grow = false, open = false, sel = false, check = false, on = false, off = false, branch = false,
         pin = false, pinned = false, gear = false, toggle = false, bad = false;
};
struct MainCol
{
    std::vector<MainRow> rows;
};

enum Pane
{
    PaneNone,
    PaneMenu,    // a classic menu (or submenu)
    PaneWindows, // every window by name
    PaneStatus,  // the status area's parts
    PaneTopStyle // the top bar's style (Status bar › Top bar style)
};
// A pane on the right: [0] what the left row opened, then submenus opened in place.
struct PaneLevel
{
    int              pane = PaneNone;
    LLHandle<LLView> menu;
    std::string      title, path;
    int              from = -1; // the row it was opened from (selected again on the way back)
};
// A left row: its place in the column, its words, and what it opens or runs.
struct LeftItem
{
    ssmenu::LeftRow  row;
    std::string      label, hint, id, path;
    LLHandle<LLView> view; // Menu: its classic menu; Settings: the Preferences item
};
// An item on the right: its row (label, keys, id), the classic item it runs or the submenu it opens,
// or the setting it switches in place.
struct Item
{
    ssmenu::ItemRow       row;
    LLHandle<LLView>      view;
    std::string           control;
    std::function<void()> act; // runs in place, the Menu stays (the top bar's style)
};

struct Main
{
    std::vector<LeftItem>  left;
    std::vector<Item>      items;
    std::vector<PaneLevel> panes;
    ssmenu::Nav            nav;
    ssmenu::Layout         layout;
    int                    firstCol = 0, lastLeft = -1, shownCols = ssmenu::kMaxShown;
    int                    paneLeft = -1; // the left row whose pane shows on the right
    std::vector<MainRow>   leftRows;
    std::vector<MainCol>   cols;
    bool                   marks = false, keyboard = false;
    std::string            note;
    // where it opens: its left edge, and its top (or, `above`, its bottom) from the window's edge
    int                    atLeft = 8, atEdge = 34;
    bool                   atAbove = false;
    std::string            applied[2]; // #menu's left / top as last set
    // the pointer: the left row it rests on (opened once, after kHoverDelay), the item it is on
    int                    hover = -1, hoverItem = -1;
    F64                    hoverSince = 0;
    bool                   hoverUsed  = true;
    std::string            typed;
    F64                    typedAt = 0, refreshAt = 0;
};

struct State
{
    Rml::Context*         context = nullptr;
    Rml::ElementDocument* doc     = nullptr;
    Rml::DataModelHandle  model;
    // the small menus (the L$ balance, the classic menus browsed, a classic context menu)
    std::vector<MenuRow>  rows;    // the visible slice
    std::vector<MenuRow>  all;     // the page's rows
    std::vector<Act>      acts;    // aligned with `all`
    std::vector<Level>    stack;   // empty: closed; [0] Browse while the Menu is open
    std::string           title, more, firstLabel;
    std::function<void()> firstAction;
    std::vector<SSNewUIMenus::Action> actions; // showActions' rows (Page::Menus with no classic menu)
    unsigned              actionsSerial = 0, serials = 0;
    // an action's submenu beside its row (board 1b): its rows, the actions they run (-1: a line),
    // the action it belongs to (-1: none open) and the row the keyboard is on
    std::vector<MenuRow>  fly;
    std::vector<int>      flyActs;
    std::vector<int>      actionRows; // each action's row in `all`
    int                   flyOf = -1, flySelected = -1;
    bool                  browsing = false, classicAvailable = false;
    bool                  canBack = false;
    size_t                offset  = 0;
    int                   right = 8, top = 40, selected = -1;
    // the Menu
    Main                  main;
    bool                  changed = true;
};
State* gState = nullptr;

LLHandle<LLView> sRow;             // status_bar_container
bool             sRowHidden = false, sMenuBarHidden = false;

std::string cleanLabel(std::string label)
{
    while (!label.empty() && (label.back() == '.' || label.back() == ' '))
        label.pop_back();
    return label;
}

std::string keysOf(const LLMenuItemGL* item)
{
    // (a key the place field takes, Alt+L, is not the classic item's here: task 22, decision 1.1)
    if (SSNewUIPlace::takesKey(item->getAcceleratorKey(), item->getAcceleratorMask()))
        return std::string();
    return item->getAcceleratorKey() != KEY_NONE ? LLKeyboard::stringFromAccelerator(item->getAcceleratorMask(), item->getAcceleratorKey())
                                                 : std::string();
}

// A row for a classic menu item: its label, keys and state from its own callbacks.
void addItem(State* s, LLMenuItemGL* item, const std::string& label = std::string())
{
    if (!item)
        return;
    auto* call = dynamic_cast<LLMenuItemCallGL*>(item);
    if (call)
        call->buildDrawLabel();
    MenuRow r;
    r.label = label.empty() ? cleanLabel(item->getLabel()) : label;
    r.hint  = keysOf(item);
    r.off   = !ssnewuiMenuItemAvailable<LLMenuGL>(item);
    if (dynamic_cast<LLMenuItemCheckGL*>(item))
    {
        r.check = true;
        r.on    = item->getValue().asBoolean();
    }
    Act a;
    a.type = Act::Type::Item;
    a.view = item->getHandle();
    s->all.push_back(std::move(r));
    s->acts.push_back(std::move(a));
}

// The menu bar's item `name` (anywhere in the tree).
LLMenuItemGL* menuItem(const char* name)
{
    return gMenuBarView ? gMenuBarView->findChild<LLMenuItemGL>(name, true) : nullptr;
}

void addFunc(State* s, const std::string& label, const std::string& hint, std::function<void()> fn)
{
    MenuRow r;
    r.label = label;
    r.hint  = hint;
    Act a;
    a.type = Act::Type::Func;
    a.fn   = std::move(fn);
    s->all.push_back(std::move(r));
    s->acts.push_back(std::move(a));
}

// A boolean setting as a toggle row.
void addToggle(State* s, const std::string& label, const char* control, bool keep)
{
    LLControlVariable* var = gSavedSettings.getControl(control);
    if (!var)
        return;
    MenuRow r;
    r.label = label;
    r.check = true;
    r.on    = var->getValue().asBoolean();
    Act a;
    a.type = Act::Type::Func;
    a.keep = keep;
    const std::string name = control;
    a.fn   = [name]() { gSavedSettings.setBOOL(name, !gSavedSettings.getBOOL(name)); };
    s->all.push_back(std::move(r));
    s->acts.push_back(std::move(a));
}

// A classic submenu as a row that browses into it (greyed while the branch is not available).
void addBranch(State* s, const std::string& label, const LLHandle<LLView>& menu, bool enabled = true)
{
    MenuRow r;
    r.label  = label;
    r.branch = true;
    r.off = !enabled;
    Act a;
    a.type = Act::Type::Branch;
    a.view = menu;
    s->all.push_back(std::move(r));
    s->acts.push_back(std::move(a));
}

void addSep(State* s)
{
    if (s->all.empty() || s->all.back().sep)
        return; // no leading or doubled separators
    MenuRow r;
    r.sep = true;
    s->all.push_back(std::move(r));
    s->acts.push_back(Act());
}

// A classic menu's items, as its own menu shows them (visible ones; separators kept).
void addMenu(State* s, LLMenuGL* menu)
{
    if (!menu)
        return;
    for (U32 i = 0, n = menu->getItemCount(); i < n; ++i)
    {
        LLMenuItemGL* item = menu->getItem(S32(i));
        if (!item)
            continue;
        if (auto* call = dynamic_cast<LLMenuItemCallGL*>(item))
            call->buildDrawLabel(); // its visibility too
        if (!item->getVisible())
            continue;
        if (dynamic_cast<LLMenuItemSeparatorGL*>(item))
        {
            addSep(s);
            continue;
        }
        if (auto* branch = dynamic_cast<LLMenuItemBranchGL*>(item))
        {
            if (LLMenuGL* sub = branch->getBranch())
                addBranch(s, cleanLabel(item->getLabel()), sub->getHandle(), ssnewuiMenuItemAvailable<LLMenuGL>(item));
            continue;
        }
        if (dynamic_cast<LLMenuItemCallGL*>(item))
            addItem(s, item);
    }
    while (!s->all.empty() && s->all.back().sep)
    {
        s->all.pop_back();
        s->acts.pop_back();
    }
}

float rootDp(const State* s, bool height);

// ---- an action's submenu, beside its row (board 1b) ----

void closeFly(State* s)
{
    if (s->flyOf < 0)
        return;
    s->flyOf       = -1;
    s->flySelected = -1;
    s->fly.clear();
    s->flyActs.clear();
    for (const char* v : { "fly", "flyOf", "flySel" })
        s->model.DirtyVariable(v);
    s->changed = true;
}

// The submenu of action `a` beside its row, the keyboard on its row `select` (-1: none).
void openFly(State* s, int a, int select)
{
    if (!s || a < 0 || size_t(a) >= s->actions.size() || s->actions[size_t(a)].sub.empty())
        return;
    if (s->flyOf == a)
    {
        if (select >= 0 && s->flySelected < 0 && !s->fly.empty())
        {
            s->flySelected = 0;
            while (size_t(s->flySelected) < s->fly.size() && (s->fly[size_t(s->flySelected)].sep || s->fly[size_t(s->flySelected)].off))
                ++s->flySelected;
            s->model.DirtyVariable("flySel");
            s->changed = true;
        }
        return;
    }
    s->fly.clear();
    s->flyActs.clear();
    const std::vector<SSNewUIMenus::Action>& sub = s->actions[size_t(a)].sub;
    for (size_t i = 0; i < sub.size(); ++i)
    {
        if (sub[i].lineAbove && !s->fly.empty() && !s->fly.back().sep)
        {
            MenuRow line;
            line.sep = true;
            s->fly.push_back(line);
            s->flyActs.push_back(-1);
        }
        MenuRow r;
        r.label = sub[i].label;
        r.tick  = true;
        r.check = sub[i].check;
        r.on    = sub[i].on;
        r.off   = sub[i].off;
        r.bad   = sub[i].bad;
        s->fly.push_back(std::move(r));
        s->flyActs.push_back(int(i));
    }
    s->flyOf       = a;
    s->flySelected = -1;
    if (select >= 0)
        for (size_t i = 0; i < s->fly.size(); ++i)
            if (!s->fly[i].sep && !s->fly[i].off)
            {
                s->flySelected = int(i);
                break;
            }
    // beside the row: its first row level with the row, to the menu's right (or left when the window
    // has no room); kept inside the window
    if (s->doc && s->context)
    {
        Rml::Element* fly  = s->doc->GetElementById("fly");
        Rml::Element* menu = s->doc->GetElementById("menu");
        const int rowIndex = size_t(a) < s->actionRows.size() ? s->actionRows[size_t(a)] : -1; // its place in `all`
        const float density = s->context->GetDensityIndependentPixelRatio();
        Rml::Element* row = rowIndex >= 0 ? s->doc->GetElementById("mrow-" + std::to_string(rowIndex - int(s->offset))) : nullptr;
        if (fly && menu && row && density > 0.f)
        {
            const float width  = rootDp(s, false), height = rootDp(s, true);
            const float mLeft  = menu->GetAbsoluteLeft() / density, mRight = mLeft + menu->GetOffsetWidth() / density;
            const float rowTop = row->GetAbsoluteTop() / density;
            int rows = 0, lines = 0;
            for (const MenuRow& r : s->fly)
                (r.sep ? lines : rows) += 1;
            const float flyH = float(rows * sskit::kRowDp + lines * 9 + 14);
            float left = mRight + 2.f;
            if (left + kFlyWidthDp > width - 4.f)
                left = std::max(4.f, mLeft - 2.f - float(kFlyWidthDp));
            const float top = std::clamp(rowTop - 7.f, 4.f, std::max(4.f, height - flyH - 4.f));
            fly->SetProperty("left", std::to_string(int(left)) + "dp");
            fly->SetProperty("top", std::to_string(int(top)) + "dp");
            fly->SetProperty("width", std::to_string(kFlyWidthDp) + "dp");
        }
    }
    for (const char* v : { "fly", "flyOf", "flySel" })
        s->model.DirtyVariable(v);
    s->changed = true;
}

// A submenu row chosen: its action runs and the menu closes.
void flyPick(State* s, int i)
{
    if (!s || i < 0 || size_t(i) >= s->fly.size() || s->flyOf < 0 || size_t(s->flyOf) >= s->actions.size())
        return;
    const int a = s->flyActs[size_t(i)];
    if (a < 0 || s->fly[size_t(i)].off)
        return;
    const std::vector<SSNewUIMenus::Action>& sub = s->actions[size_t(s->flyOf)].sub;
    if (size_t(a) >= sub.size())
        return;
    const std::function<void()> run = sub[size_t(a)].run; // closing clears the lists
    SSNewUIMenus::instance().close();
    if (run)
        run();
}

void build(State* s)
{
    s->all.clear();
    s->acts.clear();
    const Level& level = s->stack.back();
    switch (level.page)
    {
        case SSNewUIMenus::Page::Balance:
            addFunc(s, "Buy L$", std::string(),
                    []()
                    {
                        LLBuyCurrencyHTML::openCurrencyFloater();
                        LLFirstUse::receiveLindens(false);
                    });
            addFunc(s, "Shop (Marketplace)", std::string(), []() { LLFloaterReg::toggleInstanceOrBringToFront("marketplace"); });
            addSep(s);
            addFunc(s, "Refresh the balance", std::string(), []() { LLStatusBar::sendMoneyBalanceRequest(); });
            addToggle(s, "Hide the balance", "ObscureBalanceInStatusBar", true);
            // a command that opens a window: a plain row (in-game round 1; the classic item is a check
            // ticked while the window shows, which read as an on / off switch here)
            addFunc(s, "Transaction log", std::string(), []() { LLFloaterReg::showInstance("transaction_log"); });
            break;
        case SSNewUIMenus::Page::Menus:
            if (s->stack.size() == 1 && s->firstAction)
                addFunc(s, s->firstLabel, "", s->firstAction);
            if (s->stack.size() == 1)
            {
                s->actionRows.clear();
                for (size_t i = 0; i < s->actions.size(); ++i)
                {
                    const SSNewUIMenus::Action& action = s->actions[i];
                    if (action.lineAbove)
                        addSep(s); // never the first row
                    const bool branch = !action.sub.empty();
                    s->actionRows.push_back(int(s->all.size()));
                    addFunc(s, action.label, std::string(), branch ? std::function<void()>([i]() { openFly(gState, int(i), -1); }) : action.run);
                    s->all.back().tick   = true;
                    s->all.back().check  = action.check;
                    s->all.back().on     = action.on;
                    s->all.back().off    = action.off;
                    s->all.back().bad    = action.bad;
                    s->all.back().branch = branch;
                    s->acts.back().keep  = branch; // a submenu opens beside it; the menu stays
                }
            }
            if (LLView* v = level.menu.get())
                addMenu(s, dynamic_cast<LLMenuGL*>(v));
            break;
        case SSNewUIMenus::Page::Browse:
        case SSNewUIMenus::Page::None:
            break;
    }
    s->title   = level.title;
    s->canBack = s->stack.size() > 1;
    s->offset  = std::min(s->offset, s->all.size() > kMaxRows ? s->all.size() - kMaxRows : size_t(0));
    s->rows.assign(s->all.begin() + std::ptrdiff_t(s->offset), s->all.begin() + std::ptrdiff_t(std::min(s->all.size(), s->offset + kMaxRows)));
    s->selected = -1;
    for (size_t index = 0; index < s->rows.size(); ++index)
        if (!s->rows[index].off && !s->rows[index].sep) { s->selected = int(index); break; }
    s->model.DirtyVariable("selected");
    const size_t after = s->all.size() - std::min(s->all.size(), s->offset + kMaxRows);
    s->more            = after ? std::to_string(after) + " more below (scroll)" : (s->offset ? "Scroll up for more" : std::string());
    for (const char* v : { "rows", "title", "canBack", "more", "browsing" })
        s->model.DirtyVariable(v);
    s->changed = true;
}

const char* titleOf(SSNewUIMenus::Page page)
{
    switch (page)
    {
        case SSNewUIMenus::Page::Balance: return "L$ balance";
        default: return "";
    }
}

void push(State* s, SSNewUIMenus::Page page, const LLHandle<LLView>& menu, const std::string& title)
{
    if (s->stack.size() >= kMaxDepth)
        return;
    s->stack.push_back({ page, menu, title, !menu.isDead() });
    s->offset = 0;
    build(s);
}

void pick(int i)
{
    State* s = gState;
    if (!s || i < 0 || s->stack.empty() || s->browsing)
        return;
    const size_t at = s->offset + size_t(i);
    if (at >= s->acts.size())
        return;
    const Act act   = s->acts[at]; // the lists are rebuilt below
    const std::string label = s->all[at].label;
    if(s->all[at].off || s->all[at].sep) return;
    switch (act.type)
    {
        case Act::Type::Func:
            if (!act.keep)
                SSNewUIMenus::instance().close();
            act.fn();
            if (act.keep && gState && !gState->stack.empty())
                build(gState); // the toggles' new state
            break;
        case Act::Type::Item:
        {
            auto* item = dynamic_cast<LLMenuItemGL*>(act.view.get());
            SSNewUIMenus::instance().close();
            if (!item)
                break;
            if (auto* call = dynamic_cast<LLMenuItemCallGL*>(item))
                call->buildDrawLabel();
            if (ssnewuiMenuItemAvailable<LLMenuGL>(item))
                item->onCommit();
            else
                LL_INFOS("RmlUi") << "New interface: menu item not available now: " << label << LL_ENDL;
            break;
        }
        case Act::Type::Branch:
            if (auto* submenu = dynamic_cast<LLMenuGL*>(act.view.get()))
            {
                auto* branch = submenu->getParentMenuItem();
                if (branch && ssnewuiMenuItemAvailable<LLMenuGL>(branch))
                    push(s, SSNewUIMenus::Page::Menus, act.view, label);
            }
            break;
        case Act::Type::None:
            break;
    }
}

float rootDp(const State* s, bool height)
{
    const float density = s->context ? s->context->GetDensityIndependentPixelRatio() : 1.f;
    if (!s->context || !(density > 0.f))
        return 0.f;
    return float(height ? s->context->GetDimensions().y : s->context->GetDimensions().x) / density;
}

// The small menus: against the window's right edge, under the bar (or where the caller says).
void place(State* s)
{
    if (Rml::Element* menu = s->doc->GetElementById("menu"))
    {
        const int width = std::max(32, int(rootDp(s, false)));
        const int height = std::max(32, int(rootDp(s, true)));
        const int menuWidth = std::min(s->actions.empty() ? 300 : kActionsWidthDp, width - 16);
        const int right = std::clamp(s->right, 8, std::max(8, width - menuWidth - 8));
        // an actions' menu knows its height (a pin's menu sits right above the pointer on the
        // bottom bar); the classic pages keep the rough guess
        int top;
        if (!s->actions.empty())
        {
            int lines = 0;
            for (size_t i = 1; i < s->actions.size(); ++i)
                lines += s->actions[i].lineAbove ? 1 : 0;
            top = ssmenu::clampTop(s->top, ssmenu::actionsHeight(int(s->actions.size()), lines), height);
        }
        else
        {
            const int expectedHeight = std::min(height - 16, 64 + int(s->rows.size()) * 32);
            top = std::clamp(s->top, 8, std::max(8, height - expectedHeight - 8));
        }
        menu->SetClass("browsing", false);
        menu->SetProperty("height", "auto");
        menu->SetProperty("width", std::to_string(menuWidth) + "dp");
        menu->SetProperty("max-height", std::to_string(height - top - 8) + "dp");
        menu->SetProperty("left", "auto");
        menu->SetProperty("bottom", "auto");
        menu->SetProperty("right", std::to_string(right) + "dp");
        menu->SetProperty("top", std::to_string(top) + "dp");
        s->main.applied[0].clear();
        s->main.applied[1].clear();
    }
}

// ---- the Menu (board 3) ----

std::string trimmed(const std::string& text)
{
    const size_t b = text.find_first_not_of(" \t\r\n"), e = text.find_last_not_of(" \t\r\n");
    return b == std::string::npos ? std::string() : text.substr(b, e - b + 1);
}

// The command index's id of a classic menu item (the walk llcommandindex.cpp makes), "" when the
// menu bar does not hold it.
bool findId(LLMenuGL* menu, const LLView* target, const std::string& path, std::string& out, int depth)
{
    if (!menu || depth > 6)
        return false;
    for (U32 i = 0, n = menu->getItemCount(); i < n; ++i)
    {
        LLMenuItemGL* item = menu->getItem(S32(i));
        if (!item)
            continue;
        if (item == target)
        {
            out = ssmenu::menuId(path, item->getName(), item->getLabel());
            return true;
        }
        if (auto* branch = dynamic_cast<LLMenuItemBranchGL*>(item))
            if (findId(branch->getBranch(), target, path + ssmenu::menuStep(item->getName(), item->getLabel()), out, depth + 1))
                return true;
    }
    return false;
}

const char* leftLabel(ssmenu::Left kind)
{
    switch (kind)
    {
        case ssmenu::Left::Settings: return "Settings";
        case ssmenu::Left::Windows: return "Windows";
        case ssmenu::Left::StatusBar: return "Status bar";
        case ssmenu::Left::AutoHide: return "Auto-hide bars";
        case ssmenu::Left::Reset: return "Reset the layout";
        case ssmenu::Left::Classic: return "Use the classic interface";
        default: return "";
    }
}

// The left column from the classic menu bar as it is now: the menus it shows (their own
// visibility: Advanced, Develop, RLVa, Combat), with Settings first and the layout rows last.
void buildLeft(State* s)
{
    Main& m = s->main;
    std::vector<bool>                 shown;
    std::vector<LLMenuItemBranchGL*>  bar;
    if (gMenuBarView)
        for (U32 i = 0, n = gMenuBarView->getItemCount(); i < n; ++i)
        {
            auto* branch = dynamic_cast<LLMenuItemBranchGL*>(gMenuBarView->getItem(S32(i)));
            bar.push_back(branch);
            shown.push_back(branch && branch->getVisible() && branch->getBranch() && !ssmenu::indexLabel(branch->getLabel()).empty());
        }
    m.left.clear();
    for (const ssmenu::LeftRow& r : ssmenu::leftColumn(shown, s->classicAvailable))
    {
        LeftItem e;
        e.row   = r;
        e.label = leftLabel(r.kind);
        if (r.kind == ssmenu::Left::Menu && r.menu >= 0 && size_t(r.menu) < bar.size() && bar[size_t(r.menu)])
        {
            LLMenuItemBranchGL* branch = bar[size_t(r.menu)];
            e.label = trimmed(branch->getLabel()); // the classic label as it is (rule 4.4)
            e.view  = branch->getBranch()->getHandle();
            e.path  = ssmenu::menuStep(branch->getName(), branch->getLabel());
        }
        else if (r.kind == ssmenu::Left::Settings)
        {
            // Settings is the Preferences item: its key (Ctrl+P), its command (it pins as that).
            if (LLMenuItemGL* pref = menuItem("Preferences"))
            {
                e.hint = ssbar::keycap(keysOf(pref));
                e.view = pref->getHandle();
                findId(gMenuBarView, pref, std::string(), e.id, 0);
            }
        }
        m.left.push_back(std::move(e));
    }
}

// A classic menu's live items (their own callbacks run: visible, enabled, checked; RLVa's
// restrictions are theirs), one row each.
void addClassic(std::vector<Item>& out, LLMenuGL* menu, const std::string& path)
{
    if (!menu)
        return;
    std::vector<ssmenu::TreeItem> tree;
    std::vector<LLMenuItemGL*>    raw;
    for (U32 i = 0, n = menu->getItemCount(); i < n; ++i)
    {
        LLMenuItemGL*    item = menu->getItem(S32(i));
        ssmenu::TreeItem t;
        raw.push_back(item);
        if (!item)
        {
            tree.push_back(t);
            continue;
        }
        if (auto* call = dynamic_cast<LLMenuItemCallGL*>(item))
            call->buildDrawLabel(); // its visibility, enabled and checked state, as opening its menu does
        t.name    = item->getName();
        t.label   = item->getLabel();
        t.visible = item->getVisible();
        t.enabled = item->getEnabled();
        if (dynamic_cast<LLMenuItemSeparatorGL*>(item))
            t.type = ssmenu::TreeItem::Type::Separator;
        else if (auto* branch = dynamic_cast<LLMenuItemBranchGL*>(item))
            t.type = branch->getBranch() ? ssmenu::TreeItem::Type::Branch : ssmenu::TreeItem::Type::Other;
        else if (dynamic_cast<LLMenuItemCheckGL*>(item))
        {
            t.type    = ssmenu::TreeItem::Type::Check;
            t.checked = item->getValue().asBoolean();
        }
        else if (dynamic_cast<LLMenuItemCallGL*>(item))
            t.type = ssmenu::TreeItem::Type::Call;
        if (t.type == ssmenu::TreeItem::Type::Call || t.type == ssmenu::TreeItem::Type::Check)
            t.keys = keysOf(item);
        tree.push_back(std::move(t));
    }
    for (ssmenu::ItemRow& row : ssmenu::itemRows(tree, path))
    {
        Item it;
        LLMenuItemGL* source = raw[size_t(row.source)];
        if (row.branch)
            it.view = static_cast<LLMenuItemBranchGL*>(source)->getBranch()->getHandle();
        else
            it.view = source->getHandle();
        row.keys = ssbar::keycap(row.keys); // "Ctrl Shift M" (board 3)
        it.row   = std::move(row);
        out.push_back(std::move(it));
    }
}

// Every window by name (the command index's windows), each runs as the command surface runs it.
void addWindows(std::vector<Item>& out)
{
    LLCommandIndex* index = SSNewUI::instance().commandIndex();
    if (!index)
        return;
    std::vector<const LLCommandIndex::Entry*> found;
    index->windows(found);
    std::stable_sort(found.begin(), found.end(), [](const LLCommandIndex::Entry* a, const LLCommandIndex::Entry* b)
                     { return LLStringUtil::compareInsensitive(a->label, b->label) < 0; });
    for (const LLCommandIndex::Entry* e : found)
    {
        Item it;
        it.row.label = e->label;
        it.row.id    = e->id;
        out.push_back(std::move(it));
    }
}

// The status area's parts, each shown or not (the menu stays open), and the names option.
void addStatus(std::vector<Item>& out)
{
    auto toggle = [&out](const std::string& id, const std::string& control, const std::string& label)
    {
        if (!gSavedSettings.controlExists(control))
            return;
        Item it;
        it.row.label = label;
        it.row.id    = id;
        it.row.check = true;
        it.row.on    = gSavedSettings.getBOOL(control);
        it.control   = control;
        out.push_back(std::move(it));
    };
    for (const SSNewUIStatus::Part& p : SSNewUIStatus::parts())
        toggle(p.id, p.control, p.label);
    // The names option (also Settings > Interface > Name tags > Name lists, and Ctrl+K while the native
    // People or the native chat runs): kept here too, with the status area's other choices of what the interface shows.
    toggle("newui:display-names", "UINewShowUsernames", "Append (username) to display names");
    // The top bar's style (decision 1 / 2, board 1b), as a top bar's right-click menu sets it.
    if (SSNewUITools::instance().active())
    {
        Item style;
        style.row.label  = "Top bar style";
        style.row.id     = "newui:top-bar-style";
        style.row.branch = true;
        out.push_back(std::move(style));
    }
}

// Status bar › Top bar style: the three styles, the current one ticked, and Apply to all bars.
void addTopStyle(std::vector<Item>& out)
{
    const int current = SSNewUITools::instance().topStyle();
    const std::pair<const char*, int> styles[] = { { "Full width", 1 }, { "Fit to content", 0 }, { "No background", 2 } };
    for (const auto& [label, style] : styles)
    {
        Item it;
        it.row.label = label;
        it.row.id    = std::string("newui:top-bar-style:") + std::to_string(style);
        it.row.check = true;
        it.row.on    = style == current;
        it.act       = [style = style]() { SSNewUITools::instance().setStyle(0, style); };
        out.push_back(std::move(it));
    }
    Item all;
    all.row.label = "Apply to all bars";
    all.row.id    = "newui:top-bar-style:all";
    all.act       = [current]() { SSNewUITools::instance().applyStyleToAll(current); };
    out.push_back(std::move(all));
}

std::vector<bool> selectableItems(const Main& m)
{
    std::vector<bool> out(m.items.size(), false);
    for (size_t i = 0; i < m.items.size(); ++i)
        out[i] = !m.items[i].row.off;
    return out;
}

// What the keys see (ssnewuimenunav.h).
ssmenu::Shape shape(const Main& m)
{
    ssmenu::Shape sh;
    for (const LeftItem& e : m.left)
    {
        sh.left.push_back(ssmenu::selectable(e.row.kind));
        sh.leftOpens.push_back(ssmenu::opens(e.row.kind));
    }
    sh.items = selectableItems(m);
    sh.col   = m.layout.col;
    sh.depth = int(m.panes.size()) - 1;
    return sh;
}

void dirtyMain(State* s)
{
    for (const char* v : { "left", "cols", "marks", "note", "title", "canBack", "browsing" })
        s->model.DirtyVariable(v);
    s->changed = true;
}

std::string pinTip(bool pinned, const std::string& id)
{
    return !pinned ? "Pin to the top bar" : SSNewUITools::instance().pinnedOnBar(SSNewUITools::instance().pinnedAs(id)) ? "Unpin from its pin bar" : "Unpin from the top bar";
}

// The rows to the document: the left column, the items in their columns (the ones in view).
void publishMain(State* s)
{
    Main&       m    = s->main;
    const auto  pins = ssnewui::menuPinIDs(gSavedSettings.getString("UINewTopPins"));
    auto pinned = [&pins](const std::string& id)
    { return !id.empty() && (std::find(pins.begin(), pins.end(), id) != pins.end() || !SSNewUITools::instance().pinnedAs(id).empty()); }; // (one pin per thing)
    std::vector<ssmenu::LeftRow> leftShape;
    m.leftRows.clear();
    for (size_t i = 0; i < m.left.size(); ++i)
    {
        const LeftItem& e = m.left[i];
        const ssmenu::Left k = e.row.kind;
        leftShape.push_back(e.row);
        MainRow r;
        r.at     = int(i);
        r.label  = e.label;
        r.hint   = e.hint;
        r.id     = e.id;
        r.sep    = k == ssmenu::Left::Line;
        r.grow   = k == ssmenu::Left::Space;
        r.gear   = k == ssmenu::Left::Settings;
        r.branch = ssmenu::opens(k);
        r.toggle = k == ssmenu::Left::AutoHide;
        r.on     = r.toggle && gSavedSettings.getBOOL(kAutoHideSetting);
        r.bad    = k == ssmenu::Left::Reset; // it destroys an arrangement the user made (rule 6.5)
        r.open   = int(i) == m.paneLeft && !m.panes.empty();
        r.sel    = m.keyboard && !m.nav.inRight && int(i) == m.nav.left;
        r.pin    = k == ssmenu::Left::Settings && !e.id.empty();
        r.pinned = r.pin && pinned(e.id);
        r.tip    = r.pin ? pinTip(r.pinned, r.id) : std::string();
        m.leftRows.push_back(std::move(r));
    }
    // Columns: as tall as the left column (board 3: fifteen rows) before a second, then as tall as
    // the window allows below (or above) where the Menu opens.
    const bool head = m.panes.size() > 1;
    const int  room = int(rootDp(s, true)) - m.atEdge - kEdgeDp - kChromeDp - (head ? kHeadDp : 0);
    const int  rows = ssmenu::columnRows(int(m.items.size()), ssmenu::leftHeightDp(leftShape) - (head ? kHeadDp : 0), room);
    m.layout        = ssmenu::layout(std::vector<bool>(m.items.size(), false), rows);
    m.shownCols     = ssmenu::shownColumns(int(rootDp(s, false)));
    const int selCol = m.nav.inRight && m.nav.item >= 0 && m.nav.item < int(m.layout.col.size()) ? m.layout.col[size_t(m.nav.item)] : -1;
    m.firstCol       = ssmenu::firstColumn(selCol, m.firstCol, m.shownCols, m.layout.cols);
    m.cols.assign(size_t(std::max(0, std::min(m.shownCols, m.layout.cols))), MainCol());
    m.marks = false;
    for (size_t i = 0; i < m.items.size(); ++i)
    {
        const int c = m.layout.col[i] - m.firstCol;
        if (c < 0 || c >= int(m.cols.size()))
            continue;
        const ssmenu::ItemRow& it = m.items[i].row;
        MainRow r;
        r.at     = int(i);
        r.label  = it.label;
        r.hint   = it.keys;
        r.id     = it.id;
        r.check  = it.check;
        r.on     = it.on;
        r.off    = it.off;
        r.branch = it.branch;
        r.pin    = !it.branch && !it.id.empty();
        r.pinned = r.pin && pinned(it.id);
        r.tip    = r.pin ? pinTip(r.pinned, r.id) : std::string();
        r.sel    = m.keyboard && m.nav.inRight && int(i) == m.nav.item;
        m.marks |= r.on; // a mark column only while a row is checked (board 3: none shows)
        m.cols[size_t(c)].rows.push_back(std::move(r));
    }
    s->canBack = head;
    s->title   = head ? m.panes.back().title : std::string();
    if (m.items.empty() && !m.panes.empty())
        m.note = "Nothing here now";
    else if (m.layout.cols > m.shownCols)
        m.note = "More to the right: scroll";
    else
        m.note.clear();
    dirtyMain(s);
}

// The right column's rows for the pane on top.
void buildItems(State* s)
{
    Main& m = s->main;
    m.items.clear();
    if (!m.panes.empty())
    {
        const PaneLevel& top = m.panes.back();
        switch (top.pane)
        {
            case PaneMenu:
                addClassic(m.items, dynamic_cast<LLMenuGL*>(top.menu.get()), top.path);
                break;
            case PaneWindows:
                addWindows(m.items);
                break;
            case PaneStatus:
                addStatus(m.items);
                break;
            case PaneTopStyle:
                addTopStyle(m.items);
                break;
            default:
                break;
        }
    }
    if (m.nav.inRight)
    {
        const std::vector<bool> sel = selectableItems(m);
        if (m.nav.item < 0 || m.nav.item >= int(sel.size()) || !sel[size_t(m.nav.item)])
            m.nav.item = ssmenu::first(sel);
        if (m.nav.item < 0)
            m.nav.inRight = false;
    }
    publishMain(s);
}

// The left row `i` opens its pane on the right (a menu, Windows, Status bar).
void showLeft(State* s, int i)
{
    Main& m = s->main;
    if (i < 0 || i >= int(m.left.size()) || !ssmenu::opens(m.left[size_t(i)].row.kind))
        return;
    const LeftItem& e = m.left[size_t(i)];
    m.nav.left = i;
    m.paneLeft = i;
    m.lastLeft = i;
    m.firstCol = 0;
    m.panes.clear();
    PaneLevel level;
    level.pane  = e.row.kind == ssmenu::Left::Windows ? PaneWindows : e.row.kind == ssmenu::Left::StatusBar ? PaneStatus : PaneMenu;
    level.menu  = e.view;
    level.title = e.label;
    level.path  = e.path;
    m.panes.push_back(std::move(level));
    m.nav.item = -1;
    buildItems(s);
}

// A command by its id, as the command surface runs it; a classic item the index lacks by itself.
void runIdNow(const std::string& id, const LLHandle<LLView>& view)
{
    try
    {
        if (LLCommandIndex* index = SSNewUI::instance().commandIndex())
            if (const LLCommandIndex::Entry* entry = index->findEntry(id))
            {
                const LLCommandIndex::Entry command = *entry; // the index may rebuild under the run
                LLCommandIndex::run(command);
                return;
            }
    }
    catch (const std::bad_alloc&)
    {
        return;
    }
    auto* item = dynamic_cast<LLMenuItemGL*>(view.get());
    if (!item)
        return;
    if (auto* call = dynamic_cast<LLMenuItemCallGL*>(item))
        call->buildDrawLabel();
    if (ssnewuiMenuItemAvailable<LLMenuGL>(item))
        item->onCommit();
    else
        LL_INFOS("RmlUi") << "New interface: menu item not available now: " << id << LL_ENDL;
}

// A command chosen in the Menu runs at the next idle, never here: a row is picked from inside its RmlUi click,
// and a command that opens a window loads its document, which updates every data model -- the Menu's rows,
// cleared by close() above, are rebuilt and the clicked row's data-event expression is freed while it still
// runs (#1780, #1783: the crash on opening Outfits from the Menu). As ssNewUIShowProfile / showGroupNow do.
void runId(const std::string& id, const LLHandle<LLView>& view)
{
    SSNewUIMenus::instance().close();
    doOnIdleOneTime([id, view]() { runIdNow(id, view); });
}

void askClassic()
{
    // Decision 13: one switch, applied at the next login (#703: the login card starts from UIRenderer and applies
    // it with ssRmlUiSetMode; nothing changes in world).
    LLNotificationsUtil::add("NewUIUseClassic", LLSD(), LLSD(),
                             [](const LLSD& notification, const LLSD& response)
                             {
                                 if (LLNotificationsUtil::getSelectedOption(notification, response) != 0)
                                     return;
                                 if (gSavedSettings.controlExists("UIRenderer"))
                                     gSavedSettings.setU32("UIRenderer", 0);
                             });
}

void resetLayout()
{
    try
    {
        SSNewUIWindows::instance().resetLayout();
        if (LLControlVariable* pins = gSavedSettings.getControl("UINewTopPins"))
            pins->resetToDefault(true); // Map and Upload (decision 1)
        gSavedSettings.setBOOL("UINewBarAtBottom", false);
        gSavedSettings.setBOOL("UINewToolGridLocked", false);
        if (gSavedPerAccountSettings.controlExists("UINewStreamPlace"))
            gSavedPerAccountSettings.setString("UINewStreamPlace", ""); // the stream follows the Chat panel again
        SSNewUITools::instance().resetPins(); // the bottom bar's four defaults (decision 2), folded
    }
    catch (const std::bad_alloc&)
    {
    }
}

void askReset()
{
    // A destroying action asks first (rules 6.5, 8.4), naming what goes back to its default.
    LLNotificationsUtil::add("NewUIResetLayout", LLSD(), LLSD(),
                             [](const LLSD& notification, const LLSD& response)
                             {
                                 if (LLNotificationsUtil::getSelectedOption(notification, response) == 0)
                                     resetLayout();
                             });
}

void pickLeftRow(State* s, int i)
{
    Main& m = s->main;
    if (i < 0 || i >= int(m.left.size()))
        return;
    const LeftItem e = m.left[size_t(i)]; // the lists are rebuilt below
    switch (e.row.kind)
    {
        case ssmenu::Left::Menu:
        case ssmenu::Left::Windows:
        case ssmenu::Left::StatusBar:
            m.nav.inRight = false;
            showLeft(s, i);
            break;
        case ssmenu::Left::Settings:
            runId(e.id, e.view); // Preferences (Ctrl+P)
            break;
        case ssmenu::Left::AutoHide:
            if (gSavedSettings.controlExists(kAutoHideSetting))
                gSavedSettings.setBOOL(kAutoHideSetting, !gSavedSettings.getBOOL(kAutoHideSetting));
            m.nav.left = i;
            publishMain(s); // a switch: the Menu stays
            break;
        case ssmenu::Left::Reset:
            SSNewUIMenus::instance().close();
            askReset();
            break;
        case ssmenu::Left::Classic:
            SSNewUIMenus::instance().close();
            askClassic();
            break;
        default:
            break;
    }
}

// A right row chosen (a click, Enter): a submenu opens in place, a switch flips and stays, anything
// else runs by its command id.
void pickItem(State* s, int i)
{
    Main& m = s->main;
    if (i < 0 || i >= int(m.items.size()))
        return;
    const Item it = m.items[size_t(i)]; // the lists are rebuilt below
    if (it.row.off)
        return;
    if (it.row.branch && it.row.id == "newui:top-bar-style" && m.panes.size() < kMaxDepth)
    {
        PaneLevel level;
        level.pane  = PaneTopStyle;
        level.title = it.row.label;
        level.from  = i;
        m.panes.push_back(std::move(level));
        m.firstCol    = 0;
        m.nav.inRight = true;
        m.nav.item    = -1;
        buildItems(s);
        return;
    }
    if (it.act)
    {
        it.act();
        m.nav.item = i;
        buildItems(s); // its new state; the Menu stays
        return;
    }
    if (it.row.branch)
    {
        if (it.view.isDead() || m.panes.size() >= kMaxDepth)
            return;
        PaneLevel level;
        level.pane  = PaneMenu;
        level.menu  = it.view;
        level.title = it.row.label;
        level.path  = it.row.path;
        level.from  = i;
        m.panes.push_back(std::move(level));
        m.firstCol    = 0;
        m.nav.inRight = true;
        m.nav.item    = -1;
        buildItems(s);
        return;
    }
    if (!it.control.empty())
    {
        if (gSavedSettings.controlExists(it.control))
            gSavedSettings.setBOOL(it.control, !gSavedSettings.getBOOL(it.control));
        m.nav.item = i;
        buildItems(s); // its new state; the Menu stays
        return;
    }
    runId(it.row.id, it.view);
}

void backMain(State* s)
{
    Main& m = s->main;
    if (m.panes.size() < 2)
        return;
    const int from = m.panes.back().from;
    m.panes.pop_back();
    m.firstCol    = 0;
    m.nav.inRight = true;
    m.nav.item    = from;
    buildItems(s);
}

// A pin button (or Shift+Enter): the command pinned to the top bar, or unpinned.
void pinId(State* s, const std::string& id)
{
    if (id.empty())
        return;
    if (!SSNewUI::instance().toggleCommandPin(id))
        LL_INFOS("RmlUi") << "New interface: cannot pin " << id << LL_ENDL;
    publishMain(s);
}

void pinSelected(State* s)
{
    const Main& m = s->main;
    if (m.nav.inRight && m.nav.item >= 0 && m.nav.item < int(m.items.size()) && !m.items[size_t(m.nav.item)].row.branch)
        pinId(s, m.items[size_t(m.nav.item)].row.id);
    else if (!m.nav.inRight && m.nav.left >= 0 && m.nav.left < int(m.left.size()) && m.left[size_t(m.nav.left)].row.kind == ssmenu::Left::Settings)
        pinId(s, m.left[size_t(m.nav.left)].id);
}

void scrollMain(State* s, float delta)
{
    Main& m = s->main;
    if (m.layout.cols <= m.shownCols)
        return;
    const int first = ssmenu::scroll(m.firstCol, delta > 0.f ? 1 : -1, m.shownCols, m.layout.cols);
    if (first == m.firstCol)
        return;
    m.firstCol = first;
    if (m.nav.inRight && m.nav.item >= 0 && m.nav.item < int(m.layout.col.size()))
    {
        const int c = m.layout.col[size_t(m.nav.item)];
        if (c < first || c >= first + m.shownCols)
            m.nav.item = -1; // the keyboard's row went out of view with its column
    }
    publishMain(s);
}

// The pointer: resting on a left row opens it (after kHoverDelay); on an item, the keyboard's row
// follows it.
void hoverMain(State* s)
{
    Main& m    = s->main;
    int   left = -1, item = -1;
    for (Rml::Element* e = s->context->GetHoverElement(); e && e->GetOwnerDocument() == s->doc; e = e->GetParentNode())
    {
        const Rml::String& id = e->GetId();
        if (id.rfind("ml-", 0) == 0)
        {
            left = std::atoi(id.c_str() + 3);
            break;
        }
        if (id.rfind("mi-", 0) == 0)
        {
            item = std::atoi(id.c_str() + 3);
            break;
        }
    }
    // Each row the pointer comes to counts once: the keys keep the Menu while the pointer stays.
    const F64 now = LLTimer::getTotalSeconds();
    if (left != m.hover)
    {
        m.hover      = left;
        m.hoverSince = now;
        m.hoverUsed  = false;
    }
    if (left >= 0 && !m.hoverUsed)
        s->changed = true; // keep looking until the rest has run
    if (!m.hoverUsed && left >= 0 && now - m.hoverSince >= kHoverDelay)
    {
        m.hoverUsed = true;
        if (left != m.paneLeft && left < int(m.left.size()) && ssmenu::opens(m.left[size_t(left)].row.kind))
        {
            m.nav.inRight = false;
            showLeft(s, left);
        }
    }
    if (item != m.hoverItem)
    {
        m.hoverItem = item;
        // The keyboard's row follows the pointer (once the keys are in use: else :hover shows it).
        if (m.keyboard && item >= 0 && item < int(m.items.size()) && !m.items[size_t(item)].row.off)
        {
            m.nav.inRight = true;
            m.nav.item    = item;
            publishMain(s);
        }
    }
}

// The Menu kept inside the window (its size is last frame's layout: a change settles a frame later).
void clampMain(State* s)
{
    Main&         m       = s->main;
    Rml::Element* el      = s->doc ? s->doc->GetElementById("menu") : nullptr;
    const float   density = s->context->GetDensityIndependentPixelRatio();
    if (!el || !(density > 0.f))
        return;
    const float rootW = rootDp(s, false), rootH = rootDp(s, true);
    const float w = el->GetOffsetWidth() / density, h = el->GetOffsetHeight() / density;
    float       x = float(m.atLeft);
    float       y = m.atAbove ? rootH - float(m.atEdge) - h : float(m.atEdge);
    if (w > 0.f && h > 0.f) // laid out: inside the window
    {
        x = std::max(float(kEdgeDp), std::min(x, rootW - w - float(kEdgeDp)));
        y = std::max(float(kEdgeDp), std::min(y, rootH - h - float(kEdgeDp)));
    }
    const std::string left = std::to_string(int(x)) + "dp", top = std::to_string(int(y)) + "dp";
    if (left != m.applied[0] || top != m.applied[1])
    {
        m.applied[0] = left;
        m.applied[1] = top;
        el->SetProperty("left", left);
        el->SetProperty("top", top);
        s->changed = true;
    }
}

// The open Menu's rows again (their callbacks; at most every kRefresh): the left column (a menu
// shown or hidden, RLVa) and the open pane, the selections kept by what they are.
void refreshMain(State* s)
{
    Main& m = s->main;
    using Ident = std::pair<ssmenu::Left, std::string>;
    auto ident = [&m](int i) { return i >= 0 && i < int(m.left.size()) ? Ident(m.left[size_t(i)].row.kind, m.left[size_t(i)].path) : Ident(ssmenu::Left::Line, std::string()); };
    auto find  = [&m](const Ident& id)
    {
        for (size_t i = 0; i < m.left.size(); ++i)
            if (id.first != ssmenu::Left::Line && m.left[i].row.kind == id.first && m.left[i].path == id.second)
                return int(i);
        return -1;
    };
    const Ident       navId = ident(m.nav.left), paneId = ident(m.paneLeft);
    const std::string itemId = m.nav.item >= 0 && m.nav.item < int(m.items.size()) ? m.items[size_t(m.nav.item)].row.id : std::string();
    buildLeft(s);
    m.nav.left     = find(navId);
    const int pane = find(paneId);
    if (m.paneLeft >= 0 && pane < 0)
    {
        // Its menu went away (hidden now, RLVa): nothing open on the right.
        m.paneLeft    = -1;
        m.nav.inRight = false;
        m.panes.clear();
        buildItems(s);
        return;
    }
    m.paneLeft = pane;
    if (!m.panes.empty() && m.panes.front().pane == PaneMenu && pane >= 0)
        m.panes.front().menu = m.left[size_t(pane)].view;
    // Windows are as the index read them on opening; the others ask their callbacks again.
    if (!m.panes.empty() && m.panes.back().pane == PaneWindows)
    {
        publishMain(s);
        return;
    }
    buildItems(s);
    if (!itemId.empty() && m.nav.inRight)
        for (size_t i = 0; i < m.items.size(); ++i)
            if (m.items[i].row.id == itemId && !m.items[i].row.off)
            {
                m.nav.item = int(i);
                publishMain(s);
                break;
            }
}

void closeMain(State* s)
{
    Main& m = s->main;
    m.panes.clear();
    m.items.clear();
    m.cols.clear();
    m.leftRows.clear();
    m.paneLeft = -1;
    m.hover    = -1;
    m.keyboard = false;
    m.typed.clear();
    s->browsing = false;
    dirtyMain(s);
}
} // namespace

SSNewUIMenus& SSNewUIMenus::instance()
{
    static SSNewUIMenus menus;
    return menus;
}

bool SSNewUIMenus::active() const { return gState != nullptr; }

bool SSNewUIMenus::start(Rml::Context* context, const DocumentLoader& load)
{
    if (gState || !context)
        return gState != nullptr;
    State* s = new (std::nothrow) State();
    if (!s)
        return false;
    try
    {
        s->context                  = context;
        Rml::DataModelConstructor m = context->CreateDataModel("smenu");
        if (!m)
            throw std::bad_alloc();
        if (auto r = m.RegisterStruct<MenuRow>())
        {
            r.RegisterMember("label", &MenuRow::label);
            r.RegisterMember("hint", &MenuRow::hint);
            r.RegisterMember("check", &MenuRow::check);
            r.RegisterMember("on", &MenuRow::on);
            r.RegisterMember("off", &MenuRow::off);
            r.RegisterMember("branch", &MenuRow::branch);
            r.RegisterMember("sep", &MenuRow::sep);
            r.RegisterMember("tick", &MenuRow::tick);
            r.RegisterMember("bad", &MenuRow::bad);
        }
        m.RegisterArray<std::vector<MenuRow>>();
        m.Bind("fly", &s->fly);
        m.Bind("flyOf", &s->flyOf);
        m.Bind("flySel", &s->flySelected);
        m.BindEventCallback("flyPick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (!a.empty()) flyPick(gState, a[0].Get<int>()); });
        m.BindEventCallback("flyHover", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                State* st = gState;
                                if (!st || a.empty())
                                    return;
                                const int i = a[0].Get<int>();
                                if (i >= 0 && size_t(i) < st->fly.size() && !st->fly[size_t(i)].sep && !st->fly[size_t(i)].off && i != st->flySelected)
                                {
                                    st->flySelected = i;
                                    st->model.DirtyVariable("flySel");
                                    st->changed = true;
                                }
                            });
        if (auto r = m.RegisterStruct<MainRow>())
        {
            r.RegisterMember("label", &MainRow::label);
            r.RegisterMember("hint", &MainRow::hint);
            r.RegisterMember("id", &MainRow::id);
            r.RegisterMember("tip", &MainRow::tip);
            r.RegisterMember("at", &MainRow::at);
            r.RegisterMember("sep", &MainRow::sep);
            r.RegisterMember("grow", &MainRow::grow);
            r.RegisterMember("open", &MainRow::open);
            r.RegisterMember("sel", &MainRow::sel);
            r.RegisterMember("check", &MainRow::check);
            r.RegisterMember("on", &MainRow::on);
            r.RegisterMember("off", &MainRow::off);
            r.RegisterMember("branch", &MainRow::branch);
            r.RegisterMember("pin", &MainRow::pin);
            r.RegisterMember("pinned", &MainRow::pinned);
            r.RegisterMember("gear", &MainRow::gear);
            r.RegisterMember("toggle", &MainRow::toggle);
            r.RegisterMember("bad", &MainRow::bad);
        }
        m.RegisterArray<std::vector<MainRow>>();
        if (auto c = m.RegisterStruct<MainCol>())
            c.RegisterMember("rows", &MainCol::rows);
        m.RegisterArray<std::vector<MainCol>>();
        m.Bind("browsing", &s->browsing);
        m.Bind("left", &s->main.leftRows);
        m.Bind("cols", &s->main.cols);
        m.Bind("marks", &s->main.marks);
        m.Bind("note", &s->main.note);
        // The Menu's rows run by what they are: a left row by its place, an item by its command id
        // (the lists may have been rebuilt since the document drew them).
        m.BindEventCallback("pickLeft", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                if (gState && gState->browsing && !a.empty())
                                    pickLeftRow(gState, a[0].Get<int>());
                            });
        m.BindEventCallback("pickItem", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                State* st = gState;
                                if (!st || !st->browsing || a.empty())
                                    return;
                                const auto id = a[0].Get<Rml::String>();
                                for (size_t i = 0; i < st->main.items.size(); ++i)
                                    if (st->main.items[i].row.id == id)
                                    {
                                        pickItem(st, int(i));
                                        return;
                                    }
                            });
        // The pin buttons sit in their rows: the row's own click must not run as well.
        m.BindEventCallback("pin", [](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& a)
                            {
                                event.StopPropagation();
                                State* st = gState;
                                if (!st || !st->browsing || a.empty())
                                    return;
                                const auto id = a[0].Get<Rml::String>();
                                for (const MainRow& r : st->main.leftRows)
                                    if (r.pin && r.id == id)
                                        return pinId(st, id);
                                for (const MainCol& c : st->main.cols)
                                    for (const MainRow& r : c.rows)
                                        if (r.pin && r.id == id)
                                            return pinId(st, id);
                            });
        m.Bind("rows", &s->rows);
        m.Bind("selected", &s->selected);
        m.Bind("title", &s->title);
        m.Bind("canBack", &s->canBack);
        m.Bind("more", &s->more);
        m.BindEventCallback("hover", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
        {
            State* st = gState;
            if (!st || args.empty() || st->browsing) return;
            const int index = args[0].Get<int>();
            if (index < 0 || size_t(index) >= st->rows.size() || st->rows[size_t(index)].off || st->rows[size_t(index)].sep) return;
            if (st->selected != index) { st->selected = index; st->model.DirtyVariable("selected"); st->changed = true; }
            // an action's submenu opens on pointing at its row, and goes on pointing at another
            const size_t at = st->offset + size_t(index);
            if (!st->actions.empty() && at < st->acts.size())
            {
                if (st->all[at].branch && st->acts[at].type == Act::Type::Func)
                    st->acts[at].fn();
                else
                    closeFly(st);
            }
        });
        m.BindEventCallback("pick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (!a.empty()) pick(a[0].Get<int>()); });
        m.BindEventCallback("close", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { SSNewUIMenus::instance().close(); });
        m.BindEventCallback("back",
                            [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                State* st = gState;
                                if (st && st->browsing)
                                    backMain(st);
                                else if (st && st->stack.size() > 1)
                                {
                                    st->stack.pop_back();
                                    st->offset = 0;
                                    build(st);
                                }
                            });
        m.BindEventCallback("scroll",
                            [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                State* st = gState;
                                if (!st || a.empty() || st->stack.empty())
                                    return;
                                const float delta = a[0].Get<float>();
                                if (st->browsing)
                                {
                                    scrollMain(st, delta);
                                    return;
                                }
                                if (st->all.size() <= kMaxRows)
                                    return;
                                const size_t last = st->all.size() - kMaxRows;
                                const size_t step = 3;
                                st->offset = delta > 0 ? std::min(last, st->offset + step) : (st->offset > step ? st->offset - step : 0);
                                build(st);
                            });
        s->model = m.GetModelHandle();
    }
    catch (const std::bad_alloc&)
    {
        delete s;
        return false;
    }
    gState = s;
    s->doc = load(SSNewUIStatusDocs::kStatusMenuRml, "newui-smenu.rml");
    if (!s->doc)
    {
        stop();
        return false;
    }
    return true;
}

bool SSNewUIMenus::reload(const DocumentLoader& load)
{
    State* s = gState;
    if (!s)
        return false;
    Rml::ElementDocument* fresh = load(SSNewUIStatusDocs::kStatusMenuRml, "newui-smenu.rml");
    if (!fresh)
        return false;
    const bool shown = s->doc && s->doc->IsVisible();
    if (s->doc)
        s->doc->Close();
    s->doc = fresh;
    if (s->browsing)
    {
        if (Rml::Element* menu = s->doc->GetElementById("menu"))
            menu->SetClass("browsing", true);
        s->main.applied[0].clear();
        s->main.applied[1].clear();
        clampMain(s);
    }
    else
        place(s);
    if (shown)
        s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    s->model.DirtyAllVariables();
    s->changed = true;
    return true;
}

void SSNewUIMenus::stop()
{
    State* s = gState;
    if (!s)
        return;
    if (s->doc)
        s->doc->Close();
    if (s->context)
        s->context->RemoveDataModel("smenu");
    delete s;
    gState = nullptr;
    hideClassicRow(false);
}

bool SSNewUIMenus::ownsDocument(const Rml::ElementDocument* doc) const
{
    return gState && doc && doc == gState->doc;
}

void SSNewUIMenus::toggle(Page page, int right, int top)
{
    State* s = gState;
    if (!s || !s->doc || page != Page::Balance)
        return;
    if (!s->stack.empty() && s->stack.front().page == page)
    {
        close();
        return;
    }
    close();
    s->stack.clear();
    s->firstAction = {};
    s->firstLabel.clear();
    s->offset = 0;
    s->right  = right;
    s->top    = top;
    s->stack.push_back({ page, LLHandle<LLView>(), titleOf(page), false });
    build(s);
    if(s->stack.empty()) return;
    place(s);
    s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    s->doc->PullToFront(); // above the native windows (a window raised since would cover it)
    s->changed = true;
}

void SSNewUIMenus::toggleMain(int left, int edge, bool above)
{
    State* s = gState;
    if (!s || !s->doc)
        return;
    if (openPage() == Page::Browse)
    {
        close();
        return;
    }
    close();
    Main& m = s->main;
    m.atLeft   = left;
    m.atEdge   = edge;
    m.atAbove  = above;
    m.nav      = ssmenu::Nav();
    m.paneLeft = -1;
    m.applied[0].clear();
    m.applied[1].clear();
    m.hoverUsed = true; // where the pointer already is does not count until it moves
    m.hoverItem = -1;
    m.refreshAt = LLTimer::getTotalSeconds() + kRefresh;
    s->browsing         = true;
    s->classicAvailable = gSavedSettings.controlExists("UIRenderer");
    s->stack.push_back({ Page::Browse, LLHandle<LLView>(), std::string(), false });
    try
    {
        // The command index read again (cheap; as the command surface does on opening): the rows
        // run and pin by its ids, and Windows lists its windows.
        if (LLCommandIndex* index = SSNewUI::instance().commandIndex())
            index->rebuild();
        buildLeft(s);
        // The menu open last time, else the first.
        int first = m.lastLeft >= 0 && m.lastLeft < int(m.left.size()) && ssmenu::opens(m.left[size_t(m.lastLeft)].row.kind) ? m.lastLeft : -1;
        for (int i = 0; first < 0 && i < int(m.left.size()); ++i)
            if (m.left[size_t(i)].row.kind == ssmenu::Left::Menu)
                first = i;
        if (first >= 0)
            showLeft(s, first);
        else
            buildItems(s);
    }
    catch (const std::bad_alloc&)
    {
        close();
        return;
    }
    if (Rml::Element* menu = s->doc->GetElementById("menu"))
    {
        menu->SetClass("browsing", true);
        for (const char* p : { "width", "height", "right", "bottom" })
            menu->SetProperty(p, "auto");
        menu->SetProperty("max-height", "none");
    }
    clampMain(s);
    s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    s->doc->PullToFront(); // above the native windows (a window raised since would cover it)
    s->changed = true;
}

void SSNewUIMenus::showClassicPopup(LLMenuGL* menu, int right, int top,
                                    const std::string& firstLabel, std::function<void()> firstAction)
{
    State* s = gState;
    if (!s || !s->doc || !menu) return;
    close();
    s->stack.clear();
    s->offset = 0;
    s->right = right; s->top = top;
    s->firstLabel = firstLabel;
    s->firstAction = std::move(firstAction);
    s->stack.push_back({Page::Menus, menu->getHandle(), "Actions", true});
    build(s); place(s);
    s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    s->doc->PullToFront();
    s->changed = true;
}

unsigned SSNewUIMenus::showActions(std::vector<Action> rows, int left, int y, bool up)
{
    State* s = gState;
    if (!s || !s->doc || rows.empty())
        return 0;
    close();
    s->stack.clear();
    s->offset  = 0;
    s->actions = std::move(rows);
    // opened upward from the pointer (its rows and padding above `y`) or down from it; place()
    // keeps it inside the window
    int lines = 0;
    for (size_t i = 1; i < s->actions.size(); ++i)
        lines += s->actions[i].lineAbove ? 1 : 0;
    const int width  = std::max(32, int(rootDp(s, false)));
    const int height = ssmenu::actionsHeight(int(s->actions.size()), lines);
    s->right         = width - left - kActionsWidthDp;
    s->top           = up ? y - height : y;
    s->stack.push_back({ Page::Menus, LLHandle<LLView>(), std::string(), false });
    build(s);
    place(s);
    s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    s->doc->PullToFront();
    s->actionsSerial = ++s->serials;
    s->changed       = true;
    return s->actionsSerial;
}

bool SSNewUIMenus::actionsOpen(unsigned serial) const
{
    return serial && gState && !gState->stack.empty() && gState->actionsSerial == serial;
}

bool SSNewUIMenus::contextOpen() const
{
    return gState && !gState->stack.empty() && !gState->browsing && gState->actionsSerial != 0;
}

// The keys of an actions' menu's submenu (board 1b): Right or Enter on a "›" row opens it with the
// keyboard on its first row; in it, up / down, Enter runs, Left or Escape goes back. True when taken.
bool actionKey(State* s, KEY key)
{
    if (s->flyOf >= 0)
    {
        // in an action's submenu: up / down its rows, Enter runs, Left or Escape back to the menu
        if (key == KEY_RETURN || key == KEY_RIGHT)
            flyPick(s, s->flySelected);
        else if (key == KEY_LEFT || key == KEY_ESCAPE)
            closeFly(s);
        else if (key == KEY_UP || key == KEY_DOWN)
        {
            const int count = int(s->fly.size());
            int next = s->flySelected;
            for (int attempt = 0; attempt < count; ++attempt)
            {
                next = (next + count + (key == KEY_UP ? -1 : 1)) % count;
                if (!s->fly[size_t(next)].off && !s->fly[size_t(next)].sep)
                { s->flySelected = next; s->model.DirtyVariable("flySel"); s->changed = true; break; }
            }
        }
        return true;
    }
    if (!s->actions.empty() && (key == KEY_RIGHT || key == KEY_RETURN) && s->selected >= 0 &&
        s->offset + size_t(s->selected) < s->all.size() && s->all[s->offset + size_t(s->selected)].branch)
    {
        // an action's submenu: opened with the keyboard on its first row
        int a = -1;
        for (size_t j = 0; j < s->actionRows.size(); ++j)
            if (s->actionRows[j] == int(s->offset) + s->selected)
                a = int(j);
        openFly(s, a, 0);
        return true;
    }
    return false;
}

bool SSNewUIMenus::handleKey(KEY key,MASK mask)
{
    if (SSNewUI::abandoned())
        return false; // (the RmlUi host failed: F10 and the menus' keys are the classic ones, no RmlUi call)
    // (#703: F10 opens the Menu only in world; before login the key is the classic one)
    if(gState && LLStartUp::getStartupState() >= STATE_STARTED && SLKeyCommands::instance().matches("newui_menu",key,mask)) {SSNewUI::instance().toggleMenu();return true;}
    State* s = gState;
    if (!s || s->stack.empty()) return false;
    if (s->browsing)
    {
        Main& m = s->main;
        m.keyboard = true; // the keyboard's row shows from now on
        if (key == KEY_RETURN && (mask & MASK_SHIFT))
        {
            pinSelected(s); // as Shift+Enter in the command surface
            return true;
        }
        if (key == KEY_PAGE_UP || key == KEY_PAGE_DOWN)
        {
            scrollMain(s, key == KEY_PAGE_DOWN ? 1.f : -1.f);
            return true;
        }
        if (key == KEY_TAB)
            key = m.nav.inRight ? KEY_LEFT : KEY_RIGHT; // the other column
        ssmenu::Key k;
        switch (key)
        {
            case KEY_UP: k = ssmenu::Key::Up; break;
            case KEY_DOWN: k = ssmenu::Key::Down; break;
            case KEY_LEFT: k = ssmenu::Key::Left; break;
            case KEY_RIGHT: k = ssmenu::Key::Right; break;
            case KEY_RETURN: k = ssmenu::Key::Enter; break;
            case KEY_ESCAPE: k = ssmenu::Key::Escape; break;
            default: return true; // never type, send chat or move the avatar through an open menu
        }
        switch (ssmenu::key(m.nav, k, shape(m)))
        {
            case ssmenu::Do::Show: showLeft(s, m.nav.left); break;
            case ssmenu::Do::Run:
                if (m.nav.inRight)
                    pickItem(s, m.nav.item);
                else
                    pickLeftRow(s, m.nav.left);
                break;
            case ssmenu::Do::Back: backMain(s); break;
            case ssmenu::Do::Close: close(); break;
            case ssmenu::Do::Nothing: publishMain(s); break;
        }
        s->changed = true;
        return true;
    }
    if (actionKey(s, key))
        return true;
    // An item's menu keeps only its own keys: any other (Ctrl+C on the selection, a key that opens
    // People) closes it and goes on, as a click outside it does.
    if (s->actionsSerial != 0 && (mask != 0 || (key != KEY_ESCAPE && key != KEY_LEFT && key != KEY_RIGHT &&
        key != KEY_RETURN && key != KEY_UP && key != KEY_DOWN && key != KEY_PAGE_UP && key != KEY_PAGE_DOWN)))
    {
        close();
        return false;
    }
    if (key == KEY_ESCAPE) close();
    else if (key == KEY_LEFT && s->stack.size() > 1)
    { s->stack.pop_back(); s->offset = 0; build(s); place(s); }
    else if ((key == KEY_RETURN || key == KEY_RIGHT) && s->selected >= 0)
    {
        if (key == KEY_RETURN || s->rows[size_t(s->selected)].branch) pick(s->selected);
    }
    else if (key == KEY_UP || key == KEY_DOWN)
    {
        const int count = int(s->rows.size());
        int next = s->selected;
        for (int attempt = 0; attempt < count; ++attempt)
        {
            next = (next + count + (key == KEY_UP ? -1 : 1)) % count;
            if (!s->rows[size_t(next)].off && !s->rows[size_t(next)].sep)
            { s->selected = next; s->model.DirtyVariable("selected"); s->changed = true; break; }
        }
    }
    else if (key == KEY_PAGE_UP || key == KEY_PAGE_DOWN)
    {
        const size_t last = s->all.size() > kMaxRows ? s->all.size() - kMaxRows : 0;
        s->offset = key == KEY_PAGE_DOWN ? std::min(last, s->offset + kMaxRows) :
            (s->offset > kMaxRows ? s->offset - kMaxRows : 0);
        build(s); place(s);
    }
    return true; // never type/send chat or move the avatar through an open menu
}


void SSNewUIMenus::close()
{
    State* s = gState;
    if (!s || s->stack.empty())
        return;
    s->stack.clear();
    s->firstAction = {}; s->firstLabel.clear();
    s->actions.clear();
    s->actionsSerial = 0;
    closeFly(s);
    if (s->browsing)
        closeMain(s);
    if (s->doc)
        s->doc->Hide();
    s->changed = true;
}

SSNewUIMenus::Page SSNewUIMenus::openPage() const
{
    return gState && !gState->stack.empty() ? gState->stack.front().page : Page::None;
}

bool SSNewUIMenus::sync()
{
    State* s = gState;
    if (!s)
        return false;
    // In world only: the login screen keeps its classic menus.
    hideClassicRow(LLStartUp::getStartupState() >= STATE_STARTED);
    if (!s->stack.empty() && s->stack.front().sub && s->stack.front().menu.isDead())
        close(); // A native context's owner died: never substitute the menu bar.
    // A classic menu shown meanwhile went away (a rebuilt branch): back to the top.
    if (!s->stack.empty() && s->stack.back().page == Page::Menus && s->stack.size() > 1 && s->stack.back().sub && s->stack.back().menu.isDead())
    {
        s->stack.resize(1);
        build(s);
    }
    if (s->browsing && !s->stack.empty())
    {
        Main& m = s->main;
        try
        {
            // A submenu shown on the right went away (a rebuilt branch): back to its menu.
            while (m.panes.size() > 1 && m.panes.back().menu.isDead())
                m.panes.pop_back();
            hoverMain(s);
            if (LLTimer::getTotalSeconds() >= m.refreshAt)
            {
                m.refreshAt = LLTimer::getTotalSeconds() + kRefresh;
                refreshMain(s);
            }
            clampMain(s);
        }
        catch (const std::bad_alloc&)
        {
            close();
        }
    }
    const bool changed = s->changed;
    s->changed         = false;
    return changed;
}

void SSNewUIMenus::hideClassicRow(bool hide)
{
    if (sRow.isDead() && hide)
        if (LLView* root = LLUI::getInstance()->getRootView())
            if (LLView* row = root->findChildView("status_bar_container", true))
                sRow = row->getHandle();
    // The container, not only its children: it takes the mouse (mouse_opaque) and the layout
    // stack gives its height back to the world panel when it is hidden.
    if (LLView* row = sRow.get())
    {
        if (hide && row->getVisible())
        {
            row->setVisible(false);
            sRowHidden = true;
        }
        else if (!hide && sRowHidden)
        {
            row->setVisible(true);
            sRowHidden = false;
            if (gStatusBar)
                gStatusBar->restorePulldowns(); // the pull-downs the new status bar borrowed
        }
    }
    // The menu bar itself: hidden, its Alt key and jump keys go quiet; enabled, its accelerators
    // still run (LLMenuGL::handleAcceleratorKey only asks for enabled).
    if (gMenuBarView)
    {
        if (hide && gMenuBarView->getVisible())
        {
            gMenuBarView->setVisible(false);
            sMenuBarHidden = true;
        }
        else if (!hide && sMenuBarHidden)
        {
            gMenuBarView->setVisible(true);
            sMenuBarHidden = false;
        }
    }
}

bool SSNewUIMenus::classicRowHidden()
{
    return sRowHidden;
}

bool SSNewUIMenus::handleText(llwchar character)
{
    if (SSNewUI::abandoned())
        return false;
    State* s=gState;
    if(!s || !s->browsing || s->stack.empty() || character<0x20) return true;
    Main& m=s->main;
    const F64 now=LLTimer::getTotalSeconds();
    if(now-m.typedAt>1.0) m.typed.clear();
    m.typedAt=now;
    if(m.typed.size()<64) m.typed+=wstring_to_utf8str(LLWString(1,character));
    m.keyboard=true;
    // The column the keyboard is in: the first row there whose label starts with what was typed.
    std::vector<std::string> labels;
    std::vector<bool> selectable;
    if(m.nav.inRight)
    {
        for(size_t i=0;i<m.items.size();++i)
        {
            labels.push_back(m.items[i].row.label);
            selectable.push_back(!m.items[i].row.off && i<m.layout.col.size() && m.layout.col[i]>=0);
        }
        const int at=ssmenu::typeahead(labels,selectable,m.typed);
        if(at>=0) {m.nav.item=at;publishMain(s);}
        return true;
    }
    for(const LeftItem& e:m.left) {labels.push_back(e.label);selectable.push_back(ssmenu::selectable(e.row.kind));}
    const int at=ssmenu::typeahead(labels,selectable,m.typed);
    if(at>=0)
    {
        if(ssmenu::opens(m.left[size_t(at)].row.kind)) showLeft(s,at);
        else {m.nav.left=at;publishMain(s);}
    }
    return true;
}

std::vector<ssparts::MenuRow> SSNewUIMenus::rowsOf(std::vector<Action> rows)
{
    std::vector<ssparts::MenuRow> out;
    out.reserve(rows.size());
    for (Action& a : rows)
    {
        ssparts::MenuRow r;
        r.label = std::move(a.label);
        r.check = a.check;
        r.on    = a.on;
        r.off   = a.off;
        r.sep   = a.lineAbove;
        r.bad   = a.bad;
        r.run   = std::move(a.run);
        r.sub   = rowsOf(std::move(a.sub));
        out.push_back(std::move(r));
    }
    return out;
}

namespace
{
std::vector<ssparts::MenuRow> classicRowsOf(LLMenuGL* menu, int depth)
{
    std::vector<ssparts::MenuRow> rows;
    if (!menu)
        return rows;
    bool line = false;
    for (U32 i = 0, n = menu->getItemCount(); i < n; ++i)
    {
        LLMenuItemGL* item = menu->getItem(S32(i));
        if (!item)
            continue;
        if (auto* call = dynamic_cast<LLMenuItemCallGL*>(item))
            call->buildDrawLabel(); // its visibility too
        if (!item->getVisible())
            continue;
        if (dynamic_cast<LLMenuItemSeparatorGL*>(item))
        {
            line = !rows.empty(); // (no leading or doubled lines)
            continue;
        }
        ssparts::MenuRow r;
        r.label = cleanLabel(item->getLabel());
        r.sep   = line;
        r.off   = !ssnewuiMenuItemAvailable<LLMenuGL>(item);
        if (auto* branch = dynamic_cast<LLMenuItemBranchGL*>(item))
        {
            if (depth >= 8 || !branch->getBranch()) // (as deep as the classic menu goes; a guard only against a loop)
                continue;
            r.sub = classicRowsOf(branch->getBranch(), depth + 1);
            if (r.sub.empty())
                r.off = true;
        }
        else if (dynamic_cast<LLMenuItemCallGL*>(item))
        {
            r.keys = keysOf(item);
            if (dynamic_cast<LLMenuItemCheckGL*>(item))
            {
                r.check = true;
                r.on    = item->getValue().asBoolean();
            }
            // Block, Remove friend: red, as in the viewer's own menus; a Block/Unblock that now unblocks is not (it undoes)
            const bool undoes = r.check && r.on;
            ssparts::asAction(r); // ("Block/Unblock" says the one it does now, without a tick)
            r.bad = ssparts::classicDestroys(item->getName()) && !undoes;
            const LLHandle<LLView> handle = item->getHandle();
            r.run = [handle]()
            {
                auto* it = dynamic_cast<LLMenuItemGL*>(handle.get());
                if (!it)
                    return;
                if (auto* call = dynamic_cast<LLMenuItemCallGL*>(it))
                    call->buildDrawLabel();
                if (ssnewuiMenuItemAvailable<LLMenuGL>(it))
                    it->onCommit(); // the classic entry's own action, as a click on it
            };
        }
        else
            continue;
        line = false;
        rows.push_back(std::move(r));
    }
    return rows;
}
} // namespace

std::vector<ssparts::MenuRow> SSNewUIMenus::classicRows(LLMenuGL* menu)
{
    return classicRowsOf(menu, 0);
}
