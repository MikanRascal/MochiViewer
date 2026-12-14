// #703 The new interface's pin bars (see ssnewuitools.h).
#include "llviewerprecompiledheaders.h"
#include "ssnewuitools.h"
#include "llcallbacklist.h"

#include "llagentcamera.h"
#include "llcommandindex.h"
#include "llcommandmanager.h"
#include "lldir.h"
#include "llfloaterreg.h"
#include "llfocusmgr.h"
#include "llviewermenu.h"
#include "llmoveview.h"
#include "llstartup.h"
#include "ssnewui.h"
#include "ssnewuidocs.h"
#include "ssnewuiicons.h"
#include "ssnewuimenucatalog.h"
#include "ssnewuimenus.h"
#include "ssnewuipinbar.h"
#include "ssnewuipindrag.h"
#include "ssnewuistand.h"
#include "ssnewuiwindow.h"
#include "ssnewuisettingsroutes.h"
#include "ssnewuiwindowlayout.h"
#include "lltoolbar.h"
#include "lltoolbarview.h"
#include "lltrans.h"
#include "lluictrl.h"
#include "llviewercontrol.h"
#include "llviewerwindow.h"
#include "llxmlnode.h"
#include "llxuiparser.h"
#include "rlvactions.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <RmlUi/Core/Property.h>
#include <RmlUi/Core/Tween.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <new>
#include <string>
#include <vector>

namespace
{
using sspin::Edge;

constexpr F64    kTipDelay   = 0.3; // camera mode's: a tip after the pointer rests this long
constexpr F64    kPollPeriod = 0.25; // enabled / running, as LLToolBar polls them
constexpr char   kKeptSetting[]     = "UINewToolGridLocked"; // the bottom bar kept open (the tool grid's lock)
constexpr char   kAutoHideSetting[] = "UINewAutoHideBars";   // off: every bar out, no tab, no grip
constexpr char   kPinsSetting[]     = "UINewPins";           // per account: what is pinned where (sspin)
constexpr char   kTopSetting[]      = "UINewTopPins";        // the top bar's ids this session (the Menu and Ctrl+K read it; global)
constexpr char   kTopMigrated[]     = "UINewTopPinsMigrated"; // the old global top bar ids went to one account already
constexpr char   kHintSetting[]     = "UINewPinHintShown";   // per account: the first-login hint was shown
constexpr char   kIdPrefix[] = "newui:tools";
constexpr double kRestSec    = 0.15; // a rest on the tab this long brings the bar out (decision 2)
constexpr double kGraceSec   = 0.3;  // it folds this long after the pointer has left the bar and the tab
constexpr double kSlideSec   = 0.14; // its slide out
constexpr int    kBars       = 3;    // the pin bars: left, bottom, right
constexpr Edge   kBarEdge[kBars] = { Edge::Left, Edge::Bottom, Edge::Right };
constexpr const char* kBarKey[kBars] = { "l", "b", "r" };     // element ids' suffixes
constexpr const char* kBarModel[kBars] = { "lb", "bb", "rb" }; // the document's names for them
constexpr int    kBottom = 1;
// The bottom bar's slots when they cannot be measured yet (dp): a pin with its name, one without,
// the more slot, the Add slot with and without its name.
constexpr float kNamedSlotDp = 104.f, kIconSlotDp = 30.f, kAddNamedDp = 64.f;

int barOf(Edge e) { return e == Edge::Left ? 0 : e == Edge::Bottom ? 1 : e == Edge::Right ? 2 : -1; }

// One pin as the document shows it (`id`: "tool-<bar>-<n>", n its index on the bar; `name` its name).
// While a pin is dragged (task 11): `lifted` its own slot, a dashed outline; `gap` the slot where it
// will land ("gap-<bar>", the dragged pin's size, a dashed accent outline).
struct ToolCell
{
    std::string id, icon = "none", name; // a bound style is never empty
    bool        on = false, off = false, lifted = false, gap = false;
    bool operator==(const ToolCell& o) const
    {
        return id == o.id && icon == o.icon && name == o.name && on == o.on && off == o.off && lifted == o.lifted && gap == o.gap;
    }
};

// A bar as the document shows it. While something is dragged: `lit` 1 it can take it, 2 under the
// pointer (the bar, or its tab); `ghost` the same for an empty edge's outline; `lifted` the bar itself
// is being dragged.
struct BarView
{
    std::vector<ToolCell> pins;
    bool                  bar = false, tab = false, grip = false, peek = false, names = true, more = false, add = false, lifted = false;
    bool                  addKept = false; // the Add slot's place, kept while the bar is out (drawn while `add`)
    int                   style = 0; // sspin::Style
    int                   lit = 0, ghost = 0;
};

// What a pin runs: a toolbar command (the command manager owns it) or a command index entry.
struct Tool
{
    std::string pin;                // its pin id
    LLCommandId command{ LLUUID::null };
    std::string name;               // commands.xml name ("chat", "people", "inventory": native windows when on); "" an index entry
    std::string label, tooltip, icon;
    std::string panel;              // the classic floater it opens ("" none; native windows: nativeWindow)
    bool        hasStop = false;    // press / release (push to talk) instead of a click
    bool        on = false, off = false;
};

// One pin bar's run state.
struct BarRun
{
    std::vector<Tool>        tools;  // every pin of the bar that can run now, in order
    std::vector<std::string> built;  // the pin ids it was built from
    int                      shown = 0; // the first `shown` show; the rest are in "more"
    bool                     widthsNamed = false; // the names switch the widths were measured with
    sswin::PullUp            pull;
    bool                     kept = false;
    float                    barA = -1.f, barB = -1.f, tabA = -1.f; // placed: bottom / inset, top / -, tab
    std::string              shape; // the bar's size and style as last applied
    std::vector<float>       widths; // the pins' lengths along the bar, measured last frame (dp)
    int                      rows = 1; // a side bar's places a column (sspin::sideRows; decision 17)
    sspin::SideBox           box;      // a side bar's grid as placed (its columns, its width)
    std::string              grid;     // that grid's size as last applied (the bottom bar: its rows')
    // the bottom bar (decision 17, 2026-11-29): each pin's length with its name and its gap, measured while
    // the names show, else from its name's width; icons to a row; its rows as placed
    std::map<std::string, float> namedDp;
    int                          perRow = 1;
    sspin::BottomBox             rowsBox;
};

// "Open panel on pointing" (decision 2): one pin at a time.
struct Pointing
{
    std::string   pin, floater, native; // the pin; the classic floater or the native window it opens
    Edge          edge = Edge::Bottom;  // the bar it is on
    sswin::Rect   pinRect;              // where the pin is (dp from the top left)
    float         barEdge = 0.f;        // its bar's inner edge (sspin::besidePin)
    sswin::PullUp timer  = sspin::pointingTimer();
    bool          opened = false;       // opened by pointing (and so closed by it)
    sswin::Rect   home;                 // a native window's own place (put back when it is kept or closed)
    LLRect        homeRect;             // a classic floater's
    sspin::PanelUse use;                // in use only by the person's doing (rule 2.5)
    bool          pressing = false, lastPressIn = false; // a button held; the last press went down in it
    bool          menuWas = false;      // a menu was open last frame
    sswin::Rect   slideFrom, slideTo;   // its slide out (or back), dp from the top left
    F64           slideSince = -1.0;    // when the slide started (-1: none)
    bool          closing = false;      // sliding back before it closes
    bool          fromTab = false;      // open already, collapsed to its edge tab (task 17b) or behind another tab at its spot
                                        // (task 17c): back there, not closed
    sswin::Spot   spot = sswin::Spot::None; // a native window's spot when it came out (docked elsewhere or floated
                                            // meanwhile: let go where it is, task 17b's re-review)
};

// Drag and drop (task 11; ssnewuipindrag.h): the press, and while dragging what it is over.
struct DragRun
{
    sspin::Drag                                         drag;
    bool                                                gripPress = false; // pressed on a grip: let go unmoved, it folds the bar
    int                                                 under     = -1;    // the edge under the pointer (sspin::Edge as int)
    std::array<int, sspin::kEdges>                      lit{};             // each edge: 0, 1 lit, 2 under the pointer
    int                                                 dropAt = -1;       // the slot along the target (without the dragged pin)
    std::array<std::vector<float>, sspin::kEdges>       centres;           // the other pins' centres along each bar, at rest (dp)
    std::array<std::vector<sspin::Point>, sspin::kEdges> points;           // and on a side bar's grid, both ways (decision 17)
    std::array<std::vector<std::string>, sspin::kEdges> shown;             // the shown pins' ids, in order, at rest
    std::string                                         icon = "none", name; // the chip under the pointer
    float                                               chipW = 0.f;       // its width, measured (dp)
};

struct State
{
    Rml::Context*         context = nullptr;
    Rml::ElementDocument* doc     = nullptr;
    Rml::DataModelHandle  model;
    std::array<BarView, kBars> views;
    std::array<BarRun, kBars>  runs;
    // What is pinned where (UINewPins, per account, the top bar's ids included; UINewTopPins mirrors those), read once in world.
    sspin::Pins           pins = sspin::defaults();
    bool                  loaded = false;
    std::string           topText;  // UINewTopPins as last read or written
    sspin::Hold           hold;     // the pin held (Speak): bar * 1000 + its index
    F64                   slideUntil = 0;  // captured every frame until the slide is done
    std::string           tip, tipWhat, tipKey, tipClick;
    float                 floorDp = 0.f, topDp = 0.f, density = 1.f;
    float                 hintBottom = -1.f;
    bool                  peekEvent = false; // the bottom bar out as if pointed at (event API)
    bool                  shown = false;     // in world, with pins or the pill to show
    unsigned              menu = 0;          // the pin menu's serial while it is open (SSNewUIMenus)
    int                   menuBar = -1;      // the bar it belongs to (-1 the top bar)
    Pointing              point;
    std::string           pointKept; // the pin whose pointed panel a click kept: no new rest until the pointer leaves it
    // the top bar's pin under the pointer (ssnewui.cpp, each frame): its id, where it is, the bar's bottom
    std::string           topPin;
    sswin::Rect           topPinRect;
    float                 topBarEdge = 0.f;
    bool                  topAbove   = false; // the top bar at the bottom: its panels open above it
    Tool                  topHeld; // a held top bar pin (Speak): hold code 3000
    // The first-login hint (decision 2, board 5b): once on an account, eight seconds.
    sspin::Hint           hint;
    bool                  hintPending = false, hintOn = false;
    // Drag and drop (task 11): the run, the chip and the merge hint as the document shows them, and
    // the top bar's pill and pins (ssnewui.cpp, each frame).
    DragRun               dr;
    bool                  dragOn = false;
    std::string           dragIcon = "none", dragName, dropHint;
    sswin::Rect           topRect;
    std::vector<std::string> topIds;
    std::vector<float>    topCentres;
    std::string           hintText = sspin::kHintText;
    F64                   nextPoll = 0, tipSince = 0;
    std::string           tipCell;
    bool                  changed = true;
    // The Stand up / Stop flying pill (ssnewuistand.h): what it shows, its label, greyed and why,
    // where it was placed (dp above the bottom edge; -1 not yet) and until when it glides.
    ssstand::Pill         stand = ssstand::Pill::None;
    std::string           standText, standTip;
    bool                  standOff = false;
    float                 standBottom = -1.f;
    F64                   standGlideUntil = 0;
};
State* gState = nullptr;

void dirty(State* s, const char* variable)
{
    s->model.DirtyVariable(variable);
    s->changed = true;
}

LLUICtrl::commit_callback_t* commitFunction(const std::string& name)
{
    return name.empty() ? nullptr : LLUICtrl::CommitCallbackRegistry::getValue(name);
}

// LLToolBar::createButton's bindings, without a button: the registry's function with the command's
// parameters. The handlers named in commands.xml do not use the control argument (null here).
bool commandEnabled(const LLCommand& c)
{
    if (c.isEnabledFunctionName().empty())
        return true;
    LLUICtrl::enable_callback_t* f = LLUICtrl::EnableCallbackRegistry::getValue(c.isEnabledFunctionName());
    return !f || (*f)(nullptr, c.isEnabledParameters()); // unknown: enabled (LLUICtrl's default handler)
}

bool commandRunning(const LLCommand& c)
{
    if (c.isRunningFunctionName().empty())
        return false;
    LLUICtrl::enable_callback_t* f = LLUICtrl::EnableCallbackRegistry::getValue(c.isRunningFunctionName());
    return f && (*f)(nullptr, c.isRunningParameters());
}

void execute(const std::string& function, const LLSD& parameters)
{
    if (LLUICtrl::commit_callback_t* f = commitFunction(function))
        (*f)(nullptr, parameters);
    else if (!function.empty())
        LL_WARNS("RmlUi") << "Pin bar: no callback registered for " << function << LL_ENDL;
}

// Pinned inventory items (gmdxtoolbarpins.cpp): their handlers need the classic button (folder and
// "ask" pins open a menu on it, the name / tooltip / icon are pushed onto it), so they stay on the
// classic toolbars.
bool isPin(const LLCommand& c)
{
    return c.executeFunctionName().rfind("GMDX.ToolbarPin", 0) == 0;
}

LLCommand* commandOf(const std::string& id)
{
    const std::string name = sspin::commandName(id);
    if (name.empty())
        return nullptr;
    LLCommand* c = LLCommandManager::instance().getCommand(LLCommandId(name));
    return c && !isPin(*c) ? c : nullptr;
}

// The window `id` opens ("" for none): a toolbar command's floater, a window, an interface command's
// (the top bar's Map) or a Menu item that only opens one. In-game round 1: a window and the toolbar
// command that opens it are one pin (sspin::pinnedAs), never two pins of the same name.
std::string opensOf(const std::string& id)
{
    if (LLCommand* c = commandOf(id))
    {
        const std::string& f = c->executeFunctionName();
        return f.rfind("Floater.", 0) == 0 && c->executeParameters().isString() ? c->executeParameters().asString() : std::string();
    }
    if (!sspin::commandName(id).empty())
        return std::string();
    if (id.rfind("window:", 0) == 0)
        return id.substr(7);
    LLCommandIndex*              index = SSNewUI::instance().commandIndex();
    const LLCommandIndex::Entry* e     = index ? index->findEntry(id) : nullptr;
    if (!e)
        return std::string();
    if (e->kind == LLCommandIndex::Kind::Command)
        return e->target;
    if (e->kind == LLCommandIndex::Kind::Menu)
        return e->menuDestination;
    return std::string();
}

// What pinning `id` pins: a window that a toolbar command opens is pinned as that command (the board's
// name and icon: "Appearance" is the Appearance command, not a second "Appearance" window pin).
std::string pinIdFor(const std::string& id)
{
    if (id.rfind("window:", 0) != 0)
        return id;
    const std::string floater = id.substr(7);
    LLCommandManager& commands = LLCommandManager::instance();
    for (U32 i = 0; i < commands.commandCount(); ++i)
        if (LLCommand* c = commands.getCommand(i); c && !isPin(*c))
        {
            const std::string pin = "command:" + c->name();
            if (opensOf(pin) == floater)
                return pin;
        }
    return id;
}

// The commands on the person's classic toolbars, edge by edge (pinned inventory items apart).
sspin::Seed classicToolbars()
{
    sspin::Seed seed;
    if (!gToolBarView)
        return seed;
    const std::pair<LLToolBarEnums::EToolBarLocation, std::vector<std::string>*> edges[] = {
        { LLToolBarEnums::TOOLBAR_TOP, &seed.top },
        { LLToolBarEnums::TOOLBAR_LEFT, &seed.left },
        { LLToolBarEnums::TOOLBAR_BOTTOM, &seed.bottom },
        { LLToolBarEnums::TOOLBAR_RIGHT, &seed.right } };
    for (const auto& [where, out] : edges)
        if (LLToolBar* bar = gToolBarView->getToolbar(where))
            for (const LLCommandId& id : bar->getCommandsList())
                if (LLCommand* c = LLCommandManager::instance().getCommand(id); c && !isPin(*c))
                    out->push_back(c->name());
    return seed;
}

// The classic default toolbars (app_settings/toolbars.xml), edge by edge; empty when unreadable.
sspin::Seed classicDefaults()
{
    sspin::Seed               seed;
    const std::string         file = gDirUtilp->getExpandedFilename(LL_PATH_APP_SETTINGS, "toolbars.xml");
    LLXMLNodePtr              root;
    LLToolBarView::ToolbarSet set;
    if (!LLXMLNode::parseFile(file, root, nullptr) || root.isNull() || !root->hasName("toolbars"))
        return seed;
    LLXUIParser parser;
    parser.readXUI(root, set, file);
    if (!set.validateBlock())
        return seed;
    const std::pair<const LLToolBarView::Toolbar*, std::vector<std::string>*> edges[] = {
        { &set.top_toolbar(), &seed.top },
        { &set.left_toolbar(), &seed.left },
        { &set.bottom_toolbar(), &seed.bottom },
        { &set.right_toolbar(), &seed.right } };
    for (const auto& [bar, out] : edges)
        for (const LLCommandId::Params& c : bar->commands)
            out->push_back(c.name());
    return seed;
}

// The top bar's ids, UINewTopPins, into the model when they changed there (Reset the layout writes it, or the
// debug settings): an id also on a pin bar stays on that bar (sspin::resolveTop: polling never takes a pin
// off a pin bar; final review A-I4). In world the model is the top bar's source and UINewTopPins its
// mirror for the session (savePins), since the Menu, Ctrl+K and the top bar read it.
bool syncTop(State* s, bool force = false)
{
    if (!gSavedSettings.controlExists(kTopSetting))
        return false;
    const std::string text = gSavedSettings.getString(kTopSetting);
    if (text == s->topText && !force)
        return false;
    s->topText = text;
    return sspin::resolveTop(s->pins, ssnewui::menuPinIDs(text));
}

// The top bar's ids to UINewTopPins (the session's mirror the Menu, Ctrl+K and the top bar read).
void mirrorTop(State* s)
{
    const std::string top = ssnewui::encodeMenuPins(s->pins.at(Edge::Top).ids);
    s->topText            = top;
    if (gSavedSettings.controlExists(kTopSetting) && top != gSavedSettings.getString(kTopSetting))
        gSavedSettings.setString(kTopSetting, top);
}

// What is pinned where, per account (UINewPins, the top bar's ids included: final review A-I4), and the
// top bar's mirror.
void savePins(State* s)
{
    if (gSavedPerAccountSettings.controlExists(kPinsSetting))
        gSavedPerAccountSettings.setString(kPinsSetting, sspin::encodeAccount(s->pins));
    mirrorTop(s);
}

// Whether the old global top bar ids (UINewTopPins before they were per account) went to an account
// already: they migrate once, to the first account that loads after the change (a global flag, declared
// here and saved with the global settings).
bool topMigrated()
{
    if (!gSavedSettings.controlExists(kTopMigrated))
        gSavedSettings.declareBOOL(kTopMigrated, false,
                                   "New interface (#703): the old global top bar pins (UINewTopPins) went to the first account "
                                   "that logged in after the top bar's pins became per account (UINewPins).",
                                   LLControlVariable::PERSIST_ALWAYS);
    return gSavedSettings.getBOOL(kTopMigrated);
}

// The top bar's default ids (UINewTopPins' default: Map and Upload).
std::vector<std::string> defaultTop()
{
    LLControlVariable* c = gSavedSettings.getControl(kTopSetting);
    return ssnewui::menuPinIDs(c ? c->getDefault().asString() : std::string());
}

// UINewPins, or (empty: the first start) the classic toolbars when the person customised them, else
// the four defaults, written once; the classic top toolbar's buttons join the top bar's pins once.
// Unreadable: the defaults, and the saved text is left alone until a pin changes (nothing of the
// person's is overwritten by a reading error). The top bar's ids are the account's own; an account
// without its own (an older string, the first start) takes the old global UINewTopPins if no account
// took it yet, else the defaults; never another account's (final review A-I4). Loading never takes a
// pin off a pin bar.
void loadPins(State* s)
{
    s->loaded = true;
    if (!gSavedPerAccountSettings.controlExists(kPinsSetting))
    {
        s->pins = sspin::defaults();
        sspin::resolveTop(s->pins, defaultTop());
        mirrorTop(s);
        return;
    }
    const std::string saved  = gSavedPerAccountSettings.getString(kPinsSetting);
    sspin::Seed       now;
    bool              custom = false;
    if (saved.empty())
    {
        now    = classicToolbars();
        custom = sspin::customised(now, classicDefaults());
    }
    const sspin::Loaded l = sspin::load(saved, custom ? &now : nullptr);
    s->pins               = l.pins;
    const bool                     readable = l.from != sspin::Source::Defaults; // (unreadable: left alone)
    const std::string              global   = gSavedSettings.controlExists(kTopSetting) ? gSavedSettings.getString(kTopSetting) : std::string();
    const sspin::AccountTop        top      = sspin::accountTop(l.pins, ssnewui::menuPinIDs(global), topMigrated() || !readable, defaultTop());
    std::vector<std::string>       ids      = top.ids;
    bool                           write    = l.write || (readable && !l.pins.topOwn);
    if (!l.pins.topOwn && !s->pins.at(Edge::Top).ids.empty())
    {
        // the classic top toolbar's (the seed): appended to the top bar's, once
        ids   = sspin::mergeClassicTop(s->pins, ids);
        write = readable;
    }
    else if (!l.pins.topOwn)
        s->pins.at(Edge::Top).ids.clear();
    sspin::resolveTop(s->pins, ids);
    if (top.takesGlobal && readable)
        gSavedSettings.setBOOL(kTopMigrated, true);
    if (write)
        savePins(s); // (the account's own top bar ids from now on)
    else
        mirrorTop(s);
    if (l.from == sspin::Source::Defaults)
        LL_WARNS("RmlUi") << "New interface: UINewPins unreadable; the default pins until one changes" << LL_ENDL;
    else if (l.from == sspin::Source::Seeded)
        LL_INFOS("RmlUi") << "New interface: pins seeded from " << (custom ? "the customised classic toolbars" : "the defaults") << LL_ENDL;
    for (int b = 0; b < kBars; ++b)
        if (sspin::isSide(kBarEdge[b]))
            s->runs[size_t(b)].kept = s->pins.at(kBarEdge[b]).kept;
    s->hintPending = gSavedPerAccountSettings.controlExists(kHintSetting) && !gSavedPerAccountSettings.getBOOL(kHintSetting);
}

// A pin's name on a bar: the board's word where it differs from the classic label (NewUIPin_<name>
// in strings.xml: Appearance, which the classic toolbar calls Outfits), else the classic label.
std::string pinName(const LLCommand& c)
{
    std::string name;
    if (LLTrans::findString(name, "NewUIPin_" + c.name()))
        return name;
    return LLTrans::getString(c.labelRef());
}

// What `id` runs, when it can run now: a toolbar command the command manager knows, or an entry of
// the command index. Its icon is the set's (rule 10.6); a command the set does not have keeps its
// classic one; an index entry without one shows the set's window or menu icon.
bool resolve(const std::string& id, Tool& t)
{
    t     = Tool();
    t.pin = id;
    if (LLCommand* c = commandOf(id))
    {
        t.command = c->id();
        t.name    = c->name();
        t.label   = pinName(*c);
        t.tooltip = LLTrans::getString(c->tooltipRef());
        t.hasStop = !c->executeStopFunctionName().empty();
        if (c->executeFunctionName() == "Floater.ToggleOrBringToFront" || c->executeFunctionName() == "Floater.Toggle")
            t.panel = c->executeParameters().asString();
        const char* board = ssicons::forCommand(t.name.c_str());
        t.icon    = "llimage(" + (*board ? std::string(board) : c->icon()) + " solid)";
        return true;
    }
    if (!sspin::commandName(id).empty())
        return false;
    LLCommandIndex* index = SSNewUI::instance().commandIndex();
    const LLCommandIndex::Entry* e = index ? index->findEntry(id) : nullptr;
    if (!e)
        return false;
    t.label = e->label;
    t.tooltip = e->path;
    // the floater it opens: a window, or a command that says which (the top bar's Map)
    if (e->kind == LLCommandIndex::Kind::Window || e->kind == LLCommandIndex::Kind::Command)
        t.panel = e->target;
    const std::string icon = e->icon.rfind("NewUI_", 0) == 0 ? e->icon
                             : e->kind == LLCommandIndex::Kind::Window ? std::string("NewUI_Panel_Icon")
                                                                       : std::string("NewUI_Menu_Icon");
    t.icon = "llimage(" + icon + " solid)";
    return true;
}

void releaseHeldIn(State* s);

// The bar's pins that can run now (the others stay pinned, hidden: a command a build lacks, an index
// entry not yet read).
std::vector<std::string> wantedPins(const State* s, int b)
{
    std::vector<std::string> out;
    Tool t;
    for (const std::string& id : s->pins.at(kBarEdge[b]).ids)
        if (resolve(id, t))
            out.push_back(id);
    return out;
}

void rebuild(State* s, int b, const std::vector<std::string>& ids)
{
    if (sspin::holding(s->hold) && s->hold.held / 1000 == b)
        releaseHeldIn(s); // a held microphone is never dropped without its stop
    BarRun& run = s->runs[size_t(b)];
    run.built   = ids;
    run.tools.clear();
    for (const std::string& id : ids)
    {
        Tool t;
        if (resolve(id, t))
            run.tools.push_back(std::move(t));
    }
    run.widths.clear();
    s->tipCell.clear();
    s->changed = true;
}

// The native window a command opens while that window is on, else "": Settings whenever the new
// interface is active (ssnewuisettingsroutes.h), the rest by the routing table (task 18).
const char* nativeWindow(const Tool& t)
{
    if (!SSNewUIWindows::instance().active())
        return "";
    if (ssprefs::settingsDestination(t.name))
        return "preferences";
    return ssroute::commandKind(t.name, SSNewUIWindows::instance().routeState());
}

// The panel a pin opens (decision 2: only such a pin has Open panel on pointing): a native window, or
// a classic window ("window:<name>", or a toolbar command that toggles a floater).
bool panelOf(const Tool& t, std::string& floater, std::string& native)
{
    native  = nativeWindow(t);
    floater = native.empty() ? t.panel : std::string();
    if (floater.empty() && native.empty() && t.pin.rfind("window:", 0) == 0)
        floater = t.pin.substr(7);
    return !native.empty() || !floater.empty();
}

SSNewUIWindow* nativeOf(const std::string& kind)
{
    for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
        if (w && w->kind == kind)
            return w;
    return nullptr;
}

// The pointed panel back where it lives (a click on its pin keeps it there; closing stores that place).
void putHome(Pointing& p, bool remember)
{
    if (!p.native.empty())
    {
        if (SSNewUIWindow* w = nativeOf(p.native))
        {
            if (w->doc)
                w->doc->RemoveProperty("opacity");
            // collapsed to its edge tab: its tab where it is now (the screen may have changed meanwhile)
            SSNewUIWindows::instance().place(w, p.fromTab && !remember ? w->mDockRect : p.home, remember);
        }
    }
    else if (LLFloater* f = LLFloaterReg::findInstance(p.floater); f && p.homeRect.getWidth() > 0)
        f->setOrigin(p.homeRect.mLeft, p.homeRect.mBottom);
}

// The pointed panel has the keyboard: a native window active with the input view focused, or a
// focused child of the classic floater.
bool panelFocused(const Pointing& p)
{
    if (!p.native.empty())
    {
        SSNewUIWindow* w = nativeOf(p.native);
        return w && SSNewUIWindows::instance().activeWindow() == w && gFocusMgr.getKeyboardFocus();
    }
    LLFloater* f = LLFloaterReg::findInstance(p.floater);
    return f && f->getVisible() && gFocusMgr.childHasKeyboardFocus(f);
}

// The pointed panel at `r` (dp from the top left) and, a native window, at `opacity`.
void placePointed(const Pointing& p, const sswin::Rect& r, float opacity)
{
    if (!p.native.empty())
    {
        if (SSNewUIWindow* w = nativeOf(p.native))
        {
            SSNewUIWindows::instance().place(w, r, false);
            if (w->doc)
                w->doc->SetProperty("opacity", std::to_string(std::clamp(opacity, 0.f, 1.f)));
        }
    }
    else if (LLFloater* f = LLFloaterReg::findInstance(p.floater))
    {
        const S32 rootUiH = LLUI::getInstance()->getRootView()->getRect().getHeight();
        S32       lx = 0, ly = 0;
        if (LLView* parent = f->getParent())
        {
            parent->screenPointToLocal(S32(std::lround(r.x)), rootUiH - S32(std::lround(r.y + r.h)), &lx, &ly);
            f->setOrigin(lx, ly);
        }
    }
}

// A click on a pin whose panel came out on pointing keeps it open, where it lives (decision 2); true
// when it did (the click does not toggle it away).
bool keepPointed(State* s, const std::string& pin)
{
    if (!s || s->point.pin != pin || !s->point.timer.open || s->point.closing)
        return false;
    if (s->point.opened)
        putHome(s->point, true);
    s->point     = Pointing();
    s->pointKept = pin; // the pointer still on the pin must not rest it open again
    return true;
}

// Enabled and running, from the commands' own functions; the index entries have no state here.
bool poll(State* s)
{
    bool any = false;
    for (BarRun& run : s->runs)
        for (Tool& t : run.tools)
        {
            LLCommand* c = t.name.empty() ? nullptr : LLCommandManager::instance().getCommand(t.command);
            if (!c)
                continue;
            const bool  off    = !commandEnabled(*c);
            const char* native = nativeWindow(t);
            const bool  on     = !off && (*native ? SSNewUIWindows::instance().isOpen(native) : commandRunning(*c));
            if (off != t.off || on != t.on)
            {
                t.off = off;
                t.on  = on;
                any   = true;
            }
        }
    return any;
}

// A pin bar's pin (b: 0..2); the top bar's held pin (hold code kBars * 1000) is State::topHeld, never here.
const Tool* toolAt(State* s, int b, int i)
{
    if (!s || b < 0 || b >= kBars || i < 0 || i >= int(s->runs[size_t(b)].tools.size()))
        return nullptr;
    return &s->runs[size_t(b)].tools[size_t(i)];
}

// Runs a pin: a command through its execute function (while enabled), a held one (Speak) toggled when
// `toggle` (from the top bar or a "more" list), an index entry as the command surface runs it.
void runToolNow(const Tool& t, bool toggle)
{
    if (LLCommand* c = t.name.empty() ? nullptr : LLCommandManager::instance().getCommand(t.command))
    {
        if (t.hasStop && !toggle)
            return; // held commands act on press / release
        if (t.hasStop && commandRunning(*c))
            execute(c->executeStopFunctionName(), c->executeStopParameters());
        else if (commandEnabled(*c)) // LLToolBarButton::callIfEnabled
            execute(c->executeFunctionName(), c->executeParameters());
        return;
    }
    if (LLCommandIndex* index = SSNewUI::instance().commandIndex())
        if (const LLCommandIndex::Entry* e = index->findEntry(t.pin))
        {
            const LLCommandIndex::Entry entry = *e; // running may rebuild the index
            LLCommandIndex::run(entry);
        }
}

// Pins run at the next idle, never inside the RmlUi click that picked them: a pin that opens a window loads its
// document, which updates every data model while the click's data-event expression still runs (#1780, #1783).
void runTool(const Tool& t, bool toggle)
{
    doOnIdleOneTime([t, toggle]() { runToolNow(t, toggle); });
}

void run(int b, int i)
{
    State*      s = gState;
    const Tool* t = toolAt(s, b, i);
    if (!t)
        return;
    // a pin whose panel came out on pointing: the click keeps it (decision 2), it does not toggle it away
    if (keepPointed(s, t->pin))
        return;
    const Tool copy = *t;
    runTool(copy, false);
    if (gState)
        gState->nextPoll = 0; // its running state, now
}

// A held pin's stop function: always, even if the command was disabled meanwhile (a held microphone
// must never stay on).
void stopPin(State* s, int code)
{
    if (const Tool* t = code / 1000 == kBars ? &s->topHeld : toolAt(s, code / 1000, code % 1000))
        if (LLCommand* c = LLCommandManager::instance().getCommand(t->command))
            execute(c->executeStopFunctionName(), c->executeStopParameters());
}

void releaseHeldIn(State* s)
{
    if (!s || !sspin::holding(s->hold))
        return;
    stopPin(s, sspin::onUpAnywhere(s->hold));
    s->nextPoll = 0;
    s->changed  = true;
}

void press(int b, int i)
{
    State*      s = gState;
    const Tool* t = toolAt(s, b, i);
    LLCommand*  c = t && !t->name.empty() ? LLCommandManager::instance().getCommand(t->command) : nullptr;
    if (!t || !c || !t->hasStop || !commandEnabled(*c))
        return;
    const sspin::Press p = sspin::onDown(s->hold, b * 1000 + i, true);
    if (p.stop >= 0)
        stopPin(s, p.stop); // one held at a time
    if (p.start)
        execute(c->executeFunctionName(), c->executeParameters());
    s->nextPoll = 0;
}

void setTip(State* s, const std::string& tip, const std::string& what, const std::string& key, const std::string& click)
{
    auto set = [s](std::string& field, const std::string& value, const char* variable)
    {
        if (field != value)
        {
            field = value;
            dirty(s, variable);
        }
    };
    set(s->tip, tip, "tip");
    set(s->tipWhat, what, "tipWhat");
    set(s->tipKey, key, "tipKey");
    set(s->tipClick, click, "tipClick");
}

// The pin (or Add, more) under `e`, by its element id's prefix.
Rml::Element* cellOf(State* s, Rml::Element* e, const char* prefix)
{
    for (; e && e != s->doc; e = e->GetParentNode())
        if (e->GetId().rfind(prefix, 0) == 0)
            return e;
    return nullptr;
}

// "tool-<bar>-<n>": its bar and index.
bool parseCell(const std::string& id, int& b, int& i)
{
    if (id.rfind("tool-", 0) != 0 || id.size() < 8)
        return false;
    b = id[5] - '0';
    i = std::atoi(id.c_str() + 7);
    return b >= 0 && b < kBars && i >= 0;
}

// The pin under the pointer explains itself after the pointer has rested (camera mode's tips): its
// name (a side bar shows icons only), its tooltip, and why it is greyed or how it is used. Above the
// bottom bar, beside a side bar, inside the window.
void updateTip(State* s, float density)
{
    Rml::Element* hover = s->context->GetHoverElement();
    Rml::Element* el    = hover && hover->GetOwnerDocument() == s->doc ? cellOf(s, hover, "tool-") : nullptr;
    Rml::Element* add   = hover && hover->GetOwnerDocument() == s->doc && !el ? cellOf(s, hover, "add-") : nullptr;
    int b = -1, i = -1;
    if (el && !parseCell(el->GetId(), b, i))
        el = nullptr;
    if (add)
        b = add->GetId() == "add-l" ? 0 : add->GetId() == "add-r" ? 2 : 1;
    if (sspin::holding(s->hold) || s->menu || s->dr.drag.pressed() || (b >= 0 && !s->views[size_t(b)].bar))
        el = add = nullptr;
    const std::string key = el ? el->GetId() : add ? add->GetId() : std::string();
    const F64         now = LLTimer::getTotalSeconds();
    if (key != s->tipCell)
    {
        s->tipCell  = key;
        s->tipSince = now;
    }
    const Tool* t = el ? toolAt(s, b, i) : nullptr;
    if ((!t && !add) || now - s->tipSince < kTipDelay)
    {
        setTip(s, std::string(), std::string(), std::string(), std::string());
        if (t || add)
            s->changed = true; // keep capturing until the delay has run
        return;
    }
    const bool named = s->views[size_t(b)].names;
    if (add)
        setTip(s, "Add a pin", "Pin a menu item, a window or a command to this bar", std::string(), std::string());
    else
    {
        const std::string what  = t->tooltip == t->label ? std::string() : t->tooltip;
        if (t->off)
            setTip(s, t->label, what, std::string(), "Not available now");
        else if (t->hasStop)
            setTip(s, t->label, what, "Hold", "to keep it on, let go to stop");
        else if (!named || !what.empty())
            setTip(s, t->label, what, std::string(), std::string());
        else
            setTip(s, std::string(), std::string(), std::string(), std::string()); // the name is on the bar
    }
    Rml::Element* at   = el ? el : add;
    Rml::Element* wrap = s->doc->GetElementById("tipwrap");
    if (!wrap || !at || density <= 0.f)
        return;
    const float rootW = float(s->context->GetDimensions().x) / density;
    const float rootH = float(s->context->GetDimensions().y) / density;
    wrap->RemoveProperty("left");
    wrap->RemoveProperty("right");
    wrap->RemoveProperty("top");
    wrap->RemoveProperty("bottom");
    Rml::Element* bar = s->doc->GetElementById(b == kBottom ? std::string("bar") : std::string("bar-") + kBarKey[b]);
    if (b == kBottom)
    {
        // above the bar's edge, not over its other pins
        const float cx   = (at->GetAbsoluteLeft() + at->GetOffsetWidth() * 0.5f) / density;
        const float top  = (bar ? bar->GetAbsoluteTop() : at->GetAbsoluteTop()) / density;
        const float left = std::clamp(cx - 150.f, 8.f, std::max(8.f, rootW - 308.f));
        wrap->SetProperty("left", std::to_string(int(left)) + "dp");
        wrap->SetProperty("bottom", std::to_string(int(rootH - top + 8.f)) + "dp");
    }
    else
    {
        // beside the side bar, level with the pin
        const float top = std::clamp(at->GetAbsoluteTop() / density, 8.f, std::max(8.f, rootH - 120.f));
        if (b == 0)
            wrap->SetProperty("left", std::to_string(int((bar ? bar->GetAbsoluteLeft() + bar->GetOffsetWidth() : 0.f) / density + 8.f)) + "dp");
        else
            wrap->SetProperty("right", std::to_string(int(rootW - (bar ? bar->GetAbsoluteLeft() : rootW * density) / density + 8.f)) + "dp");
        wrap->SetProperty("top", std::to_string(int(top)) + "dp");
    }
}

// The pill runs the classic button's action: LLPanelStandStopFlying refuses standing under RLVa
// as classic does; a greyed pill does nothing.
void standClick()
{
    State* s = gState;
    if (!s)
        return;
    if (s->stand == ssstand::Pill::StandUp && !s->standOff)
        LLPanelStandStopFlying::standUp();
    else if (s->stand == ssstand::Pill::StopFlying)
        LLPanelStandStopFlying::stopFlying();
}

// What the pill shows: the classic panel's button (read only in world: the panel is built on
// first use), never in mouselook; greyed while RLVa refuses standing.
void syncStand(State* s, bool inWorld)
{
    const ssstand::Pill p = ssstand::pillFor(inWorld, inWorld && LLPanelStandStopFlying::standShown(),
                                             inWorld && LLPanelStandStopFlying::stopFlyingShown(), gAgentCamera.cameraMouselook());
    const bool off = ssstand::refused(p, p == ssstand::Pill::StandUp && RlvActions::isRlvEnabled() && !RlvActions::canStand());
    if (p != s->stand)
    {
        s->stand     = p;
        const char* key = ssstand::labelKey(p);
        s->standText = *key ? LLTrans::getString(key) : std::string();
        dirty(s, "standText");
    }
    if (off != s->standOff)
    {
        s->standOff = off;
        s->standTip = off ? LLTrans::getString("NewUIStandRefused") : std::string();
        dirty(s, "standOff");
        dirty(s, "standTip");
    }
}

// A bar kept open (a click on its tab, Keep this bar open) or not: the bottom bar's
// UINewToolGridLocked, a side bar's flag in UINewPins. Unkept, it folds at once (the grip; Keep this
// bar open unticked).
void setKept(State* s, int b, bool kept)
{
    if (!s || b < 0 || b >= kBars || !s->runs[size_t(b)].pull.autoHide) // nothing folds with auto-hide off
        return;
    BarRun& run = s->runs[size_t(b)];
    run.kept    = kept;
    if (b == kBottom)
        gSavedSettings.setBOOL(kKeptSetting, kept);
    else
    {
        s->pins.at(kBarEdge[b]).kept = kept;
        if (s->loaded)
            savePins(s);
    }
    if (!kept)
        run.pull.fold();
    s->changed = true;
}

// A click is a click unless it is the release that ended a drag (task 11).
bool clickOk() { return !gState || gState->dr.drag.clicked(); }

// Every bar rebuilt from the model, after a change: saved first.
void changedPins(State* s)
{
    if (!s || !s->loaded)
        return;
    for (int b = 0; b < kBars; ++b)
        if (sspin::isSide(kBarEdge[b]))
            s->pins.at(kBarEdge[b]).kept = s->runs[size_t(b)].kept;
    savePins(s);
    for (int b = 0; b < kBars; ++b)
        rebuild(s, b, wantedPins(s, b));
    s->nextPoll = 0;
    s->changed  = true;
}

// The pin `id` unpinned (its menu; by id, so a rebuild while the menu is open cannot unpin another).
void unpinId(const std::string& id)
{
    State* s = gState;
    if (s && sspin::unpin(s->pins, id))
        changedPins(s);
}

// A whole pin bar to `to` (Move this bar to, or dropped there): to an empty edge with its pins and
// switches, onto an occupied one merged (sspin::moveBar).
void moveBarTo(State* s, Edge edge, Edge to)
{
    if (!s || !sspin::canMoveBar(s->pins, edge, to))
        return;
    // the kept flag goes with the bar to an empty edge (the bottom's is UINewToolGridLocked)
    const int  from = barOf(edge), dest = barOf(to);
    const bool kept = s->runs[size_t(from)].kept, empty = s->pins.at(to).ids.empty();
    sspin::moveBar(s->pins, edge, to);
    // the edge it left is not kept open any more (moved or merged)
    s->runs[size_t(from)].kept = false;
    if (from == kBottom)
        gSavedSettings.setBOOL(kKeptSetting, false);
    if (empty)
    {
        s->runs[size_t(dest)].kept = kept;
        if (dest == kBottom)
            gSavedSettings.setBOOL(kKeptSetting, kept);
    }
    changedPins(s);
}

// ---- the right-click menu (board 1b) ----

const char* edgeName(Edge e)
{
    switch (e)
    {
        case Edge::Top: return "Top bar";
        case Edge::Left: return "Left edge";
        case Edge::Bottom: return "Bottom edge";
        case Edge::Right: return "Right edge";
    }
    return "";
}

std::vector<SSNewUIMenus::Action> styleRows(Edge edge, sspin::Style current)
{
    std::vector<SSNewUIMenus::Action> rows;
    const std::pair<const char*, sspin::Style> styles[] = { { "Full width", sspin::Style::Full },
                                                            { "Fit to content", sspin::Style::Fit },
                                                            { "No background", sspin::Style::None } };
    for (const auto& [label, style] : styles)
    {
        SSNewUIMenus::Action a;
        a.label = label;
        a.check = true;
        a.on    = style == current;
        a.run   = [edge, style = style]()
        {
            if (gState)
            {
                sspin::setStyle(gState->pins, edge, style);
                changedPins(gState);
            }
        };
        rows.push_back(std::move(a));
    }
    SSNewUIMenus::Action all;
    all.label     = "Apply to all bars";
    all.lineAbove = true;
    all.run       = [current]()
    {
        if (gState)
        {
            sspin::applyToAll(gState->pins, current);
            changedPins(gState);
        }
    };
    rows.push_back(std::move(all));
    return rows;
}

// The menu of the bar `edge` (on its pin `pinId`, or its empty space when ""), at `leftDp`, opening
// up from `yDp` (the bottom bar) or down from it.
void openMenu(State* s, Edge edge, const std::string& pinId, int leftDp, int yDp, bool up)
{
    const int  b        = barOf(edge);
    Tool       tool;
    const bool onPin    = !pinId.empty() && (edge == Edge::Top ? sspin::pinned(s->pins, pinId) : true);
    std::string floater, native;
    const bool opens    = onPin && resolve(pinId, tool) && panelOf(tool, floater, native);
    const bool autoHide = b >= 0 && s->runs[size_t(b)].pull.autoHide;
    const sspin::MenuShape shape = sspin::menuShape(edge, onPin, opens, autoHide);
    std::vector<SSNewUIMenus::Action> rows;
    if (shape.movePin)
    {
        SSNewUIMenus::Action move;
        move.label = "Move this pin to";
        for (Edge to : { Edge::Top, Edge::Left, Edge::Bottom, Edge::Right })
        {
            SSNewUIMenus::Action a;
            a.label = edgeName(to);
            a.check = true;
            a.on    = to == edge;
            a.off   = to != edge && !sspin::canMovePin(s->pins, pinId, to);
            a.run   = [pinId, to]()
            {
                if (gState && sspin::movePin(gState->pins, pinId, to))
                    changedPins(gState);
            };
            move.sub.push_back(std::move(a));
        }
        rows.push_back(std::move(move));
    }
    if (shape.pointing)
    {
        SSNewUIMenus::Action point;
        point.label = "Open panel on pointing";
        point.check = true;
        point.on    = sspin::pointing(s->pins, pinId);
        const bool on = point.on;
        point.run   = [pinId, on]()
        {
            if (gState && sspin::setPointing(gState->pins, pinId, !on))
                changedPins(gState);
        };
        rows.push_back(std::move(point));
    }
    if (shape.moveBar)
    {
        SSNewUIMenus::Action move;
        move.label = "Move this bar to";
        for (Edge to : { Edge::Left, Edge::Bottom, Edge::Right })
        {
            SSNewUIMenus::Action a;
            a.label = edgeName(to);
            a.check = true;
            a.on    = to == edge;
            a.off   = to != edge && !sspin::canMoveBar(s->pins, edge, to);
            a.run   = [edge, to]() { moveBarTo(gState, edge, to); };
            move.sub.push_back(std::move(a));
        }
        rows.push_back(std::move(move));
    }
    {
        SSNewUIMenus::Action names;
        names.label = "Show names on this bar";
        names.check = true;
        names.on    = s->pins.at(edge).names;
        const bool on = names.on;
        names.run   = [edge, on]()
        {
            if (gState)
            {
                sspin::setNames(gState->pins, edge, !on);
                changedPins(gState);
            }
        };
        rows.push_back(std::move(names));
        SSNewUIMenus::Action style;
        style.label = "Bar style";
        style.sub   = styleRows(edge, s->pins.at(edge).style);
        rows.push_back(std::move(style));
    }
    if (shape.keep)
    {
        SSNewUIMenus::Action keep;
        keep.label = "Keep this bar open";
        keep.check = true;
        keep.on    = s->runs[size_t(b)].kept;
        const bool kept = keep.on;
        keep.run   = [b, kept]() { setKept(gState, b, !kept); };
        rows.push_back(std::move(keep));
    }
    if (shape.unpin)
    {
        SSNewUIMenus::Action unpin;
        unpin.label     = "Unpin";
        unpin.lineAbove = true;
        unpin.run       = [pinId]() { unpinId(pinId); };
        rows.push_back(std::move(unpin));
    }
    if (rows.empty())
        return;
    s->menu    = SSNewUIMenus::instance().showActions(std::move(rows), leftDp, yDp, up);
    s->menuBar = b;
    s->changed = true;
}

// A bar's "more" list: the pins that do not fit (a held one toggles from here, decision 2).
void moreMenu(State* s, int b)
{
    const BarRun& run = s->runs[size_t(b)];
    std::vector<SSNewUIMenus::Action> rows;
    for (size_t i = size_t(std::max(run.shown, 0)); i < run.tools.size(); ++i)
    {
        const Tool&          t = run.tools[i];
        SSNewUIMenus::Action a;
        a.label = t.label;
        a.off   = t.off;
        a.check = t.on;
        a.on    = t.on;
        a.run   = [t]() { runTool(t, true); };
        rows.push_back(std::move(a));
    }
    Rml::Element* more = s->doc->GetElementById(std::string("more-") + kBarKey[b]);
    Rml::Element* bar  = s->doc->GetElementById(b == kBottom ? std::string("bar") : std::string("bar-") + kBarKey[b]);
    if (rows.empty() || !more || !bar || s->density <= 0.f)
        return;
    const float d = s->density;
    if (b == kBottom)
        s->menu = SSNewUIMenus::instance().showActions(std::move(rows), int(more->GetAbsoluteLeft() / d), int(bar->GetAbsoluteTop() / d) - 4, true);
    else if (b == 0)
        s->menu = SSNewUIMenus::instance().showActions(std::move(rows), int((bar->GetAbsoluteLeft() + bar->GetOffsetWidth()) / d) + 8,
                                                       int(more->GetAbsoluteTop() / d), false);
    else
        s->menu = SSNewUIMenus::instance().showActions(std::move(rows), int(bar->GetAbsoluteLeft() / d) - 8 - 232, int(more->GetAbsoluteTop() / d), false);
    s->menuBar = b;
    s->changed = true;
}
} // namespace

SSNewUITools& SSNewUITools::instance()
{
    static SSNewUITools tools;
    return tools;
}

bool SSNewUITools::active() const { return gState != nullptr; }

bool SSNewUITools::start(Rml::Context* context, const DocumentLoader& load)
{
    if (gState || !context)
        return gState != nullptr;
    State* s = new (std::nothrow) State();
    if (!s)
        return false;
    try
    {
        s->context = context;
        for (int b = 0; b < kBars; ++b)
        {
            BarRun& run       = s->runs[size_t(b)];
            run.pull.restSec  = kRestSec;
            run.pull.graceSec = kGraceSec;
            run.pull.autoHide = gSavedSettings.getBOOL(kAutoHideSetting);
        }
        s->runs[kBottom].kept = gSavedSettings.getBOOL(kKeptSetting);
        Rml::DataModelConstructor m = context->CreateDataModel("tools");
        if (!m)
            throw std::bad_alloc();
        if (auto c = m.RegisterStruct<ToolCell>())
        {
            c.RegisterMember("id", &ToolCell::id);
            c.RegisterMember("icon", &ToolCell::icon);
            c.RegisterMember("name", &ToolCell::name);
            c.RegisterMember("on", &ToolCell::on);
            c.RegisterMember("off", &ToolCell::off);
            c.RegisterMember("lifted", &ToolCell::lifted);
            c.RegisterMember("gap", &ToolCell::gap);
        }
        m.RegisterArray<std::vector<ToolCell>>();
        if (auto v = m.RegisterStruct<BarView>())
        {
            v.RegisterMember("pins", &BarView::pins);
            v.RegisterMember("bar", &BarView::bar);
            v.RegisterMember("tab", &BarView::tab);
            v.RegisterMember("grip", &BarView::grip);
            v.RegisterMember("peek", &BarView::peek);
            v.RegisterMember("names", &BarView::names);
            v.RegisterMember("more", &BarView::more);
            v.RegisterMember("add", &BarView::add);
            v.RegisterMember("kept", &BarView::addKept);
            v.RegisterMember("style", &BarView::style);
            v.RegisterMember("lifted", &BarView::lifted);
            v.RegisterMember("lit", &BarView::lit);
            v.RegisterMember("ghost", &BarView::ghost);
        }
        m.Bind("lb", &s->views[0]); // kBarModel's names
        m.Bind("bb", &s->views[1]);
        m.Bind("rb", &s->views[2]);
        m.Bind("hint", &s->hintOn);
        m.Bind("hintText", &s->hintText);
        m.Bind("tip", &s->tip);
        m.Bind("tipWhat", &s->tipWhat);
        m.Bind("tipKey", &s->tipKey);
        m.Bind("tipClick", &s->tipClick);
        m.Bind("standText", &s->standText);
        m.Bind("standOff", &s->standOff);
        m.Bind("standTip", &s->standTip);
        m.Bind("drag", &s->dragOn);
        m.Bind("dragIcon", &s->dragIcon);
        m.Bind("dragName", &s->dragName);
        m.Bind("dropHint", &s->dropHint);
        auto two = [](const Rml::VariantList& a, int& b, int& i)
        {
            if (a.size() < 2)
                return false;
            b = a[0].Get<int>();
            i = a[1].Get<int>();
            return true;
        };
        m.BindEventCallback("stand", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { standClick(); });
        // A click that is the end of a drag (or of a cancelled one) is not a click (task 11).
        m.BindEventCallback("run", [two](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { int b = 0, i = 0; if (clickOk() && two(a, b, i)) run(b, i); });
        m.BindEventCallback("press", [two](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& a)
                            {
                                int b = 0, i = 0;
                                if (event.GetParameter<int>("button", 0) == 0 && two(a, b, i)) // the left button only holds Speak
                                    press(b, i);
                            });
        // A click on a tab keeps its bar open; the grip on a kept-open bar folds it.
        m.BindEventCallback("keep", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (clickOk() && !a.empty()) setKept(gState, a[0].Get<int>(), true); });
        m.BindEventCallback("fold", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (clickOk() && !a.empty()) setKept(gState, a[0].Get<int>(), false); });
        m.BindEventCallback("more", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                const int b = a.empty() ? -1 : a[0].Get<int>();
                                if (gState && clickOk() && b >= 0 && b < kBars)
                                    moreMenu(gState, b);
                            });
        // The Add slot: the command surface, to pin something at this bar's end.
        m.BindEventCallback("add", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                const int b = a.empty() ? -1 : a[0].Get<int>();
                                if (gState && clickOk() && b >= 0 && b < kBars)
                                    SSNewUI::instance().openPinPalette(int(kBarEdge[b]));
                            });
        m.BindEventCallback("hideHint", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                if (gState)
                                    gState->hint.done = true;
                            });
        s->model = m.GetModelHandle();
    }
    catch (const std::bad_alloc&)
    {
        delete s;
        return false;
    }
    gState = s;
    s->doc = load(SSNewUIDocs::kToolsRml, "newui-tools.rml");
    if (!s->doc)
    {
        stop();
        return false;
    }
    // The command surface's toggle for auto-hide (the Menu's switch is its own row, under Status bar).
    LLCommandIndex::Entry autoHide;
    autoHide.id        = std::string(kIdPrefix) + ":autohide";
    autoHide.label     = "Auto-hide bars";
    autoHide.path      = "Interface";
    autoHide.action    = []() { gSavedSettings.setBOOL(kAutoHideSetting, !gSavedSettings.getBOOL(kAutoHideSetting)); };
    autoHide.isChecked = []() { return gSavedSettings.getBOOL(kAutoHideSetting); };
    LLCommandIndex::addCommand(std::move(autoHide));
    // The first-login hint again (decision 2: Help has it again).
    LLCommandIndex::Entry hint;
    hint.id     = std::string(kIdPrefix) + ":hint";
    hint.label  = "Show where my buttons are";
    hint.path   = "Help";
    hint.action = []() { SSNewUITools::instance().showHint(); };
    LLCommandIndex::addCommand(std::move(hint));
    // The pins are read once in world (they are per account); sync() shows the bars then.
    LL_INFOS("RmlUi") << "New interface: pin bars ready ("
                      << (!s->runs[kBottom].pull.autoHide ? "always out" : s->runs[kBottom].kept ? "kept open" : "folded, out on pointing") << ")"
                      << LL_ENDL;
    return true;
}

bool SSNewUITools::reload(const DocumentLoader& load)
{
    State* s = gState;
    if (!s)
        return false;
    Rml::ElementDocument* fresh = load(SSNewUIDocs::kToolsRml, "newui-tools.rml");
    if (!fresh)
        return false; // keep the old look rather than lose the bars
    const bool shown = s->doc && s->doc->IsVisible();
    if (s->doc)
        s->doc->Close();
    s->doc = fresh;
    if (shown)
        s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    for (BarRun& run : s->runs)
    {
        run.barA = run.barB = run.tabA = -1.f;
        run.shape.clear();
        run.grid.clear();
    }
    s->hintBottom      = -1.f;
    s->standBottom     = -1.f;
    s->standGlideUntil = 0;
    s->shown           = shown;
    s->model.DirtyAllVariables();
    s->changed = true;
    return true;
}

void SSNewUITools::stop()
{
    State* s = gState;
    if (!s)
        return;
    releaseHeld();
    if (s->menu)
        SSNewUIMenus::instance().close();
    LLCommandIndex::removeCommands(kIdPrefix);
    if (s->doc)
        s->doc->Close();
    if (s->context)
        s->context->RemoveDataModel("tools");
    delete s;
    gState = nullptr;
}

bool SSNewUITools::ownsDocument(const Rml::ElementDocument* doc) const
{
    return gState && doc && doc == gState->doc;
}

bool SSNewUITools::holding() const { return gState && sspin::holding(gState->hold); }

void SSNewUITools::setPeek(bool on)
{
    if (gState)
        gState->peekEvent = on;
}

void SSNewUITools::releaseHeld() { releaseHeldIn(gState); }

void SSNewUITools::resetPins()
{
    State* s = gState;
    if (!s)
        return;
    s->pins = sspin::defaults();
    for (int b = 0; b < kBars; ++b)
        if (b != kBottom)
            s->runs[size_t(b)].kept = false;
    // the top bar's ids: whatever UINewTopPins says now (Reset the layout reset it first)
    syncTop(s, true);
    if (s->loaded)
        changedPins(s);
}

void SSNewUITools::showHint()
{
    State* s = gState;
    if (!s)
        return;
    s->hint        = sspin::Hint();
    s->hintPending = true;
    s->changed     = true;
}

bool SSNewUITools::topNames() const { return !gState || gState->pins.at(Edge::Top).names; }

int SSNewUITools::topStyle() const { return gState ? int(gState->pins.at(Edge::Top).style) : int(sspin::Style::Fit); }

void SSNewUITools::topMenu(const std::string& pinId, int xDp, int yDp)
{
    if (gState && gState->loaded && !gState->dr.drag.pressed()) // no menu while a pin is pressed or dragged
    {
        syncTop(gState);
        openMenu(gState, Edge::Top, pinId, xDp + 4, yDp, false);
    }
}

bool SSNewUITools::describe(const std::string& id, std::string& label, std::string& icon) const
{
    Tool t;
    if (sspin::commandName(id).empty() || !resolve(id, t))
        return false;
    label = t.label;
    icon  = t.icon;
    return true;
}

void SSNewUITools::runPin(const std::string& id)
{
    if (keepPointed(gState, id))
        return;
    Tool t;
    if (resolve(id, t))
        runTool(t, false); // Speak is held (pressPin), not toggled (decision 2)
}

bool SSNewUITools::clickPointed(const std::string& id) { return keepPointed(gState, id); }

void SSNewUITools::pressPin(const std::string& id)
{
    State* s = gState;
    Tool   t;
    if (!s || !resolve(id, t) || !t.hasStop)
        return;
    LLCommand* c = LLCommandManager::instance().getCommand(t.command);
    if (!c || !commandEnabled(*c))
        return;
    const sspin::Press p = sspin::onDown(s->hold, kBars * 1000, true);
    if (p.stop >= 0)
        stopPin(s, p.stop); // one held at a time
    s->topHeld = t;
    if (p.start)
        execute(c->executeFunctionName(), c->executeParameters());
    s->nextPoll = 0;
}

void SSNewUITools::topPointer(const std::string& pinId, float xDp, float yDp, float wDp, float hDp, float barEdgeDp, bool above)
{
    if (!gState)
        return;
    gState->topPin     = pinId;
    gState->topPinRect = { xDp, yDp, wDp, hDp };
    gState->topBarEdge = barEdgeDp;
    gState->topAbove   = above;
}

int SSNewUITools::bottomStripDp() const
{
    const State* s = gState;
    if (!s || s->pins.at(Edge::Bottom).style != sspin::Style::Full || !s->views[kBottom].bar || s->views[kBottom].peek)
        return 0;
    return sspin::bottomReachDp(s->floorDp, sspin::Style::Full, s->runs[kBottom].rowsBox.heightDp); // (its rows: decision 17)
}

int SSNewUITools::bottomReachDp() const
{
    // (decision 17, 2026-11-29: a taller bar keeps classic windows above it while it is out for good)
    const State* s = gState;
    if (!s || !s->views[kBottom].bar || s->views[kBottom].peek || s->runs[kBottom].tools.empty())
        return 0;
    return sspin::bottomReachDp(s->floorDp, s->pins.at(Edge::Bottom).style, s->runs[kBottom].rowsBox.heightDp);
}

int SSNewUITools::rightBarDp() const
{
    // (barA: its inset from the edge as placed; a bar out by pointing passes over the world and the cards)
    // (decision 17: as far as its grid reaches; with its names on, as wide as it is laid out)
    const State* s = gState;
    if (!s || !s->views[2].bar || s->views[2].peek || s->runs[2].barA < 0.f)
        return 0;
    Rml::Element* bar      = s->doc && s->views[2].names ? s->doc->GetElementById("bar-r") : nullptr;
    const float   measured = bar && s->density > 0.f ? bar->GetOffsetWidth() / s->density : 0.f;
    return sspin::sideReachDp(s->runs[2].barA, s->runs[2].box, s->views[2].names, measured);
}

bool SSNewUITools::pinnedOnBar(const std::string& id) const
{
    if (!gState)
        return false;
    Edge   where = Edge::Top;
    size_t index = 0;
    return sspin::find(gState->pins, id, where, index) && where != Edge::Top;
}

std::string SSNewUITools::pinnedAs(const std::string& id) const
{
    return gState ? sspin::pinnedAs(gState->pins, id, opensOf) : std::string();
}

bool SSNewUITools::togglePin(const std::string& idIn, int edge)
{
    State* s = gState;
    if (!s || !s->loaded || edge < 0 || edge >= sspin::kEdges)
        return false;
    syncTop(s);
    // one pin per thing (in-game round 1): pinned under another id for the same window, that one is
    // unpinned; a window a toolbar command opens is pinned as that command
    const std::string have = sspin::pinnedAs(s->pins, idIn, opensOf);
    if (!have.empty() && sspin::unpin(s->pins, have))
    {
        changedPins(s);
        return true;
    }
    const std::string id = pinIdFor(idIn);
    const Edge to = Edge(edge);
    if (to == Edge::Top)
    {
        // the top bar takes any command surface row it shows a Pin button on (UINewTopPins' rules)
        std::vector<std::string>& ids = s->pins.at(Edge::Top).ids;
        if (int(ids.size()) >= sspin::kMaxTopPins || id.empty() || id.size() > 512 || id.find('\n') != std::string::npos)
            return false;
        ids.push_back(id);
    }
    else if (!sspin::add(s->pins, to, id))
        return false;
    changedPins(s);
    return true;
}

void SSNewUITools::setStyle(int edge, int style)
{
    State* s = gState;
    if (!s || !s->loaded || edge < 0 || edge >= sspin::kEdges || style < 0 || style > 2)
        return;
    sspin::setStyle(s->pins, Edge(edge), sspin::Style(style));
    changedPins(s);
}

void SSNewUITools::applyStyleToAll(int style)
{
    State* s = gState;
    if (!s || !s->loaded || style < 0 || style > 2)
        return;
    sspin::applyToAll(s->pins, sspin::Style(style));
    changedPins(s);
}

namespace
{
// `e` is inside the element with the id `id` (or is it).
bool inside(State* s, Rml::Element* e, const std::string& id)
{
    for (; e && e != s->doc; e = e->GetParentNode())
        if (e->GetId() == id)
            return true;
    return false;
}

Rml::Element* hovered(State* s)
{
    Rml::Element* hover = s->context ? s->context->GetHoverElement() : nullptr;
    return hover && hover != s->doc && hover->GetOwnerDocument() == s->doc ? hover : nullptr;
}

std::string barId(int b) { return b == kBottom ? std::string("bar") : std::string("bar-") + kBarKey[b]; }
std::string tabId(int b) { return b == kBottom ? std::string("tab") : std::string("tab-") + kBarKey[b]; }

bool pointerOverPill(State* s) { return inside(s, hovered(s), "stand"); }

// The bar the element is on (its pins, its space, its tab), or -1.
int barUnder(State* s, Rml::Element* e)
{
    for (int b = 0; b < kBars; ++b)
        if (inside(s, e, barId(b)) || inside(s, e, tabId(b)))
            return b;
    return -1;
}

// The bottom bar's own placement: `bottom` dp; a shown, placed one glides with the bar's slide.
void placeWrap(State* s, const char* id, float& placed, float bottom)
{
    if (std::fabs(bottom - placed) <= 0.01f)
        return;
    if (Rml::Element* wrap = s->doc->GetElementById(id))
        wrap->SetProperty(Rml::PropertyId::Bottom, Rml::Property(bottom, Rml::Unit::DP));
    placed     = bottom;
    s->changed = true;
}

// The pill 8 dp above the edge of what is below it (sspin::standBelow: the folded tab, the bar while
// out). A shown pill glides with the bar's own slide (its time and curve); a hidden one goes there at
// once (unless a glide is still running: it would land last).
void placeStand(State* s, const ssstand::Below& below)
{
    Rml::Element* wrap = s->doc->GetElementById("standwrap");
    if (!wrap)
        return;
    const float bottom = ssstand::pillBottomDp(ssstand::edgeDp(below));
    if (std::fabs(bottom - s->standBottom) <= 0.01f)
        return;
    const F64 now = LLTimer::getTotalSeconds();
    const Rml::Property to(bottom, Rml::Unit::DP);
    if (ssstand::glides(s->standBottom >= 0.f, s->stand != ssstand::Pill::None, s->standBottom, bottom) || now < s->standGlideUntil)
    {
        const Rml::Tween tween(Rml::Tween::Cubic, Rml::Tween::Out);
        wrap->Animate("bottom", to, float(kSlideSec), tween);
        s->standGlideUntil = now + kSlideSec;
        s->slideUntil      = std::max(s->slideUntil, now + kSlideSec + 0.05);
    }
    else
        wrap->SetProperty(Rml::PropertyId::Bottom, to);
    s->standBottom = bottom;
    s->changed     = true;
}

// A bar slides out from its edge and fades in (the kit's motion: short, ease-out).
void slideIn(State* s, int b)
{
    Rml::Element* wrap = s->doc->GetElementById(b == kBottom ? std::string("barwrap") : std::string("wrap-") + kBarKey[b]);
    const BarRun& run  = s->runs[size_t(b)];
    if (!wrap || run.barA < -0.5f)
        return;
    const Rml::Tween tween(Rml::Tween::Cubic, Rml::Tween::Out);
    const char* side = b == kBottom ? "bottom" : b == 0 ? "left" : "right";
    const Rml::Property from(run.barA - 24.f, Rml::Unit::DP), to(run.barA, Rml::Unit::DP);
    wrap->Animate(side, to, float(kSlideSec), tween, 1, false, 0.f, &from);
    const Rml::Property clear(0.f, Rml::Unit::NUMBER), solid(1.f, Rml::Unit::NUMBER);
    wrap->Animate("opacity", solid, float(kSlideSec), tween, 1, false, 0.f, &clear);
    s->slideUntil = LLTimer::getTotalSeconds() + kSlideSec + 0.05;
}

// The pins' lengths along each bar, from the last frame's layout (the overflow's input).
void measure(State* s)
{
    if (!s->doc || s->density <= 0.f)
        return;
    for (int b = 0; b < kBars; ++b)
    {
        BarRun& run = s->runs[size_t(b)];
        std::vector<float> w(run.tools.size(), 0.f);
        const bool named = s->views[size_t(b)].names;
        if (named != run.widthsNamed)
        {
            run.widths.clear(); // names on or off: the pins in "more" are fitted anew, not at their old length
            run.widthsNamed = named;
        }
        for (size_t i = 0; i < run.tools.size(); ++i)
        {
            float len = 0.f;
            if (i < size_t(run.shown))
                if (Rml::Element* e = s->doc->GetElementById("tool-" + std::to_string(b) + "-" + std::to_string(i)))
                    len = (b == kBottom ? e->GetOffsetWidth() : e->GetOffsetHeight()) / s->density;
            if (b == kBottom && named && len > 0.f)
                run.namedDp[run.tools[i].pin] = len + 2.f; // decision 17: the names' fit, measured
            // (unmeasured: its last length, gap included, never grown again: in-game round 2)
            w[i] = sspin::slotLength(len, i < run.widths.size() ? run.widths[i] : 0.f,
                                     b != kBottom ? sspin::kSidePinDp : named ? kNamedSlotDp : kIconSlotDp,
                                     b == kBottom ? 2.f : 0.f); // the 2 dp between pins
        }
        run.widths = std::move(w);
    }
}

// Which pins each bar shows and whether it has "more" and the Add slot; pushed only when changed.
void publish(State* s, int b, const sswin::PullUpView& v, bool pointed)
{
    BarRun&  run   = s->runs[size_t(b)];
    BarView& view  = s->views[size_t(b)];
    const Edge edge = kBarEdge[b];
    const sspin::Bar& bar = s->pins.at(edge);
    const float rootW = s->context ? float(s->context->GetDimensions().x) / std::max(s->density, 0.01f) : 0.f;
    const float rootH = s->context ? float(s->context->GetDimensions().y) / std::max(s->density, 0.01f) : 0.f;
    if (b != kBottom)
    {
        const float length = rootH - s->topDp - s->floorDp - s->runs[kBottom].rowsBox.heightDp - 16.f - 2.f * sspin::kSidePadDp;
        // decision 17: one column up to half the edge, then a second and a third (names on: one column)
        run.rows = sspin::sideRows(rootH, length, bar.names);
    }
    sspin::Overflow o;
    bool            names = bar.names;
    if (b == kBottom)
    {
        // decision 17 (2026-11-29): names while the named row fits in half the window's width, then icons
        // in up to three rows. A pin whose name has not been laid out yet: its name's width, estimated.
        std::vector<float> named;
        Rml::Element*      font = s->doc ? s->doc->GetElementById("bar") : nullptr;
        for (const Tool& t : run.tools)
        {
            auto it = run.namedDp.find(t.pin);
            if (it == run.namedDp.end() && font && s->density > 0.f)
                it = run.namedDp.emplace(t.pin, 43.f + float(Rml::ElementUtilities::GetStringWidth(font, t.label)) / s->density).first;
            named.push_back(it != run.namedDp.end() ? it->second : 0.f);
        }
        const sspin::BottomFit f = sspin::bottomFit(int(run.tools.size()), named, kAddNamedDp, rootW, bar.names, bar.style);
        run.perRow = f.perRow;
        o.shown    = f.shown;
        o.more     = f.more;
        names      = f.names;
    }
    else
        o = sspin::sideFit(int(run.tools.size()), run.rows, bar.names);
    run.shown = o.shown;
    std::vector<ToolCell> cells;
    for (int i = 0; i < o.shown && i < int(run.tools.size()); ++i)
    {
        const Tool& t = run.tools[size_t(i)];
        ToolCell    c;
        c.id   = "tool-" + std::to_string(b) + "-" + std::to_string(i);
        c.icon = t.icon;
        c.name = t.label;
        c.on   = t.on;
        c.off  = t.off;
        cells.push_back(std::move(c));
    }
    // While something is dragged (task 11): this bar lit (or, empty, its outline), the dragged pin's
    // slot lifted, the gap where it will land on the bar under the pointer, the dragged bar lifted.
    const DragRun& r = s->dr;
    int  lit = 0, ghost = 0;
    bool lifted = false;
    if (r.drag.dragging())
    {
        const int e = int(edge);
        (run.tools.empty() ? ghost : lit) = r.lit[size_t(e)];
        lifted = r.drag.grab.kind == sspin::DragKind::Bar && r.drag.grab.from == edge;
        if (r.drag.grab.kind == sspin::DragKind::Pin)
        {
            int own = -1;
            for (int i = 0; i < int(cells.size()); ++i)
                if (run.tools[size_t(i)].pin == r.drag.grab.pin)
                {
                    cells[size_t(i)].lifted = true;
                    own                     = i;
                }
            if (r.under == e && r.lit[size_t(e)] > 0 && v.bar)
            {
                const sspin::GapView g = sspin::gapView(int(cells.size()), own, r.dropAt);
                if (g.liftedIsGap && own >= 0)
                    cells[size_t(own)].gap = true; // it lands back where it was
                else if (g.before >= 0)
                {
                    ToolCell gap;
                    gap.id   = std::string("gap-") + kBarKey[b];
                    gap.icon = r.icon;
                    gap.name = r.name;
                    gap.gap  = true;
                    cells.insert(cells.begin() + g.before, std::move(gap));
                }
            }
        }
    }
    bool changed = false;
    auto set = [&changed](auto& field, const auto& value)
    {
        if (!(field == value))
        {
            field   = value;
            changed = true;
        }
    };
    set(view.pins, cells);
    set(view.bar, v.bar);
    set(view.tab, v.tab);
    set(view.grip, v.grip);
    set(view.peek, v.peek);
    set(view.names, names);
    set(view.more, o.more);
    // (in-game round 1: out whole while peeking or its menu is open; a press never takes it away)
    set(view.add, sspin::addShown(v, pointed, run.tools.size(), edge, s->menu != 0 && s->menuBar == b, s->dr.drag.dragging()));
    // (the slot's place is kept whenever the bar is out: pointing never resizes the bar or moves a pin)
    set(view.addKept, sspin::addKept(v, run.tools.size(), edge));
    set(view.style, int(bar.style));
    set(view.lit, lit);
    set(view.ghost, ghost);
    set(view.lifted, lifted);
    if (changed)
        dirty(s, kBarModel[b]);
}

// ---- drag and drop (task 11; ssnewuipindrag.h) ----

float rootWDp(const State* s) { return s->context ? float(s->context->GetDimensions().x) / std::max(s->density, 0.01f) : 0.f; }
float rootHDp(const State* s) { return s->context ? float(s->context->GetDimensions().y) / std::max(s->density, 0.01f) : 0.f; }

// The drag started: the bars as they are at rest (the gap and the lifted slot must not move the
// slots under the pointer), and what the chip shows.
void startDrag(State* s)
{
    DragRun&  r = s->dr;
    const float d = s->density;
    for (int b = 0; b < kBars; ++b)
    {
        const size_t e = size_t(kBarEdge[b]);
        r.centres[e].clear();
        r.points[e].clear();
        r.shown[e].clear();
        const BarRun& run = s->runs[size_t(b)];
        for (size_t i = 0; i < s->views[size_t(b)].pins.size() && i < run.tools.size() && i < size_t(std::max(run.shown, 0)); ++i)
        {
            const std::string& id = run.tools[i].pin;
            r.shown[e].push_back(id);
            Rml::Element* el = s->doc ? s->doc->GetElementById("tool-" + std::to_string(b) + "-" + std::to_string(i)) : nullptr;
            if (el && d > 0.f && id != r.drag.grab.pin)
            {
                r.centres[e].push_back(b == kBottom ? (el->GetAbsoluteLeft() + el->GetOffsetWidth() * 0.5f) / d
                                                    : (el->GetAbsoluteTop() + el->GetOffsetHeight() * 0.5f) / d);
                r.points[e].push_back({ (el->GetAbsoluteLeft() + el->GetOffsetWidth() * 0.5f) / d, (el->GetAbsoluteTop() + el->GetOffsetHeight() * 0.5f) / d });
            }
        }
    }
    const size_t top = size_t(Edge::Top);
    r.shown[top] = s->topIds;
    r.centres[top].clear();
    for (size_t i = 0; i < s->topIds.size() && i < s->topCentres.size(); ++i)
        if (s->topIds[i] != r.drag.grab.pin)
            r.centres[top].push_back(s->topCentres[i]);
    Tool t;
    r.icon = "none";
    r.name.clear();
    r.chipW = 0.f;
    if (r.drag.grab.kind == sspin::DragKind::Pin)
    {
        if (resolve(r.drag.grab.pin, t))
        {
            r.icon = t.icon;
            r.name = t.label;
        }
    }
    else if (const int b = barOf(r.drag.grab.from); b >= 0)
    {
        const std::vector<Tool>& tools = s->runs[size_t(b)].tools;
        if (!tools.empty())
            r.icon = tools.front().icon;
        r.name = tools.size() == 1 ? std::string("1 pin") : std::to_string(tools.size()) + " pins";
    }
    s->dragIcon = r.icon;
    s->dragName = r.name;
    dirty(s, "dragIcon");
    dirty(s, "dragName");
    s->tipCell.clear();
}

// What the pointer is over and how lit each edge is (sspin::targetAt / litLevel), and the slot along
// the bar under it (sspin::dropSlot: at the end of a folded bar or an empty edge).
void dragTargets(State* s)
{
    DragRun& r = s->dr;
    r.lit.fill(0);
    r.under  = -1;
    r.dropAt = -1;
    if (!r.drag.dragging())
        return;
    sspin::Zones z;
    z.w       = rootWDp(s);
    z.h       = rootHDp(s);
    z.floorDp = s->floorDp;
    z.top     = s->topRect;
    // a side bar out: its band over its whole grid (decision 17), 8 dp beyond it
    if (s->views[0].bar && s->runs[0].barA >= 0.f)
        z.leftBandDp = float(sspin::sideReachDp(s->runs[0].barA, s->runs[0].box, false, 0.f)) + 8.f;
    if (s->views[2].bar && s->runs[2].barA >= 0.f)
        z.rightBandDp = float(sspin::sideReachDp(s->runs[2].barA, s->runs[2].box, false, 0.f)) + 8.f;
    // the bottom bar's rows (decision 17, 2026-11-29): its peek's room, its rows, 8 dp beyond
    if (s->views[kBottom].bar)
        z.bottomBandDp = sspin::kTabDeepDp + sspin::kBarGapDp + s->runs[kBottom].rowsBox.heightDp + 8.f;
    r.under   = sspin::targetAt(z, r.drag.x, r.drag.y);
    for (int e = 0; e < sspin::kEdges; ++e)
        r.lit[size_t(e)] = sspin::litLevel(s->pins, r.drag.grab, Edge(e), r.under);
    if (r.under < 0 || r.lit[size_t(r.under)] == 0)
        return;
    const Edge to  = Edge(r.under);
    const int  b   = barOf(to);
    const bool out = to == Edge::Top || (b >= 0 && s->views[size_t(b)].bar);
    const std::vector<float>& c = r.centres[size_t(r.under)];
    if (!out)
        r.dropAt = int(c.size());
    else if (to == Edge::Top)
        r.dropAt = sspin::dropSlot(c, r.drag.x);
    else if (to == Edge::Bottom) // its rows: the bottom row first, then up (decision 17, 2026-11-29)
        r.dropAt = sspin::dropSlotRows(r.points[size_t(r.under)], r.drag.x, r.drag.y, sspin::bottomPitchY(s->pins.at(Edge::Bottom).style));
    else // a side bar's grid: its columns from the edge, then down the column (decision 17)
        r.dropAt = sspin::dropSlotGrid(r.points[size_t(r.under)], r.drag.x, r.drag.y, to == Edge::Right);
}

// Let go on a lit target: the pin lands at its slot, or the bar moves or merges; elsewhere nothing.
void dropDrag(State* s, const sspin::Grab& g)
{
    DragRun& r = s->dr;
    if (r.under < 0 || r.lit[size_t(r.under)] == 0)
        return;
    syncTop(s);
    const Edge to = Edge(r.under);
    if (g.kind == sspin::DragKind::Bar)
    {
        moveBarTo(s, g.from, to);
        return;
    }
    const int at = sspin::modelIndex(s->pins.at(to).ids, r.shown[size_t(r.under)], r.dropAt, g.pin);
    if (sspin::dropOn(s->pins, g, to, at))
        changedPins(s);
}

// The drag's decorations gone (dropped or cancelled).
void endDrag(State* s)
{
    DragRun& r = s->dr;
    r.lit.fill(0);
    r.under  = -1;
    r.dropAt = -1;
    r.gripPress = false;
    s->changed  = true;
}

// Where the chip, the empty edges' outlines and the merge hint sit (dp from the window's top left).
void placeDrag(State* s)
{
    DragRun&   r  = s->dr;
    const bool on = r.drag.dragging();
    if (on != s->dragOn)
    {
        s->dragOn = on;
        dirty(s, "drag");
    }
    std::string hint;
    if (on && s->doc && s->density > 0.f)
    {
        const float d = s->density, w = rootWDp(s), h = rootHDp(s);
        // the chip: the pointer on its icon's right, at its middle (board 5's dragged Snapshot)
        // (kept inside the window)
        if (Rml::Element* chip = s->doc->GetElementById("dragchip"))
        {
            if (chip->GetOffsetWidth() > 0.f)
                r.chipW = chip->GetOffsetWidth() / d;
            const float x = std::clamp(r.drag.x - 30.f, 0.f, std::max(0.f, w - r.chipW));
            const float y = std::clamp(r.drag.y - 14.f, 0.f, std::max(0.f, h - sspin::kBarDp));
            chip->SetProperty("left", std::to_string(int(std::lround(x))) + "dp");
            chip->SetProperty("top", std::to_string(int(std::lround(y))) + "dp");
        }
        // an empty edge's outline: the bar it would get (its style; the dragged bar's own when a bar)
        const bool  isBar = r.drag.grab.kind == sspin::DragKind::Bar;
        const int   from  = barOf(r.drag.grab.from);
        const int   count = isBar && from >= 0 ? int(s->runs[size_t(from)].tools.size()) : 1;
        for (int b = 0; b < kBars; ++b)
        {
            Rml::Element* ghost = s->doc->GetElementById(std::string("ghost-") + kBarKey[b]);
            if (!ghost || !s->views[size_t(b)].ghost)
                continue;
            const Edge         e     = kBarEdge[b];
            const sspin::Style style = isBar && from >= 0 ? s->pins.at(r.drag.grab.from).style : s->pins.at(e).style;
            // a side edge: the grid that bar would get there (decision 17: its columns, a column's length)
            const bool           sideNames = isBar && from >= 0 ? s->pins.at(r.drag.grab.from).names : s->pins.at(e).names;
            const sspin::SideBox box       = sspin::sideBox(count, s->runs[size_t(b)].rows, sideNames, style);
            float                len       = box.lengthDp;
            if (e == Edge::Bottom)
            {
                const bool names = isBar && from >= 0 ? s->pins.at(r.drag.grab.from).names : s->pins.at(e).names;
                len = 8.f;
                for (int i = 0; i < count; ++i)
                {
                    const BarRun& src = s->runs[size_t(std::max(from, 0))];
                    len += isBar && from == kBottom && size_t(i) < src.widths.size() ? src.widths[size_t(i)]
                         : !names ? kIconSlotDp
                         : !isBar && r.chipW > 0.f ? r.chipW
                                                   : kNamedSlotDp;
                }
            }
            const sswin::Rect g = sspin::ghostRect(e, style, len, w, h, s->topDp, s->floorDp, box.widthDp);
            ghost->SetProperty("left", std::to_string(int(std::lround(g.x))) + "dp");
            ghost->SetProperty("top", std::to_string(int(std::lround(g.y))) + "dp");
            ghost->SetProperty("width", std::to_string(int(std::lround(g.w))) + "dp");
            ghost->SetProperty("height", std::to_string(int(std::lround(g.h))) + "dp");
            ghost->SetClass("full", style == sspin::Style::Full);
        }
        // a whole bar over an occupied pin bar: the hint that its pins will be added to that bar
        const int to = r.under >= 0 ? barOf(Edge(r.under)) : -1;
        if (isBar && to >= 0 && r.lit[size_t(r.under)] == 2 && !s->runs[size_t(to)].tools.empty())
        {
            hint = "Let go to add these pins to this bar";
            Rml::Element* at   = s->doc->GetElementById(s->views[size_t(to)].bar ? barId(to) : tabId(to));
            Rml::Element* wrap = s->doc->GetElementById("dropwrap");
            Rml::Element* pill = s->doc->GetElementById("drophint");
            if (at && wrap)
            {
                const float ax = at->GetAbsoluteLeft() / d, ay = at->GetAbsoluteTop() / d;
                const float aw = at->GetOffsetWidth() / d, ah = at->GetOffsetHeight() / d;
                const float pw = pill && pill->GetOffsetWidth() > 0.f ? pill->GetOffsetWidth() / d : 280.f;
                float       x  = ax + aw * 0.5f - pw * 0.5f, y = ay - 8.f - sspin::kBarDp; // above the bottom bar
                if (to == 0)
                {
                    x = ax + aw + 8.f; // beside a side bar, level with its centre
                    y = ay + ah * 0.5f - sspin::kBarDp * 0.5f;
                }
                else if (to == 2)
                {
                    x = ax - 8.f - pw;
                    y = ay + ah * 0.5f - sspin::kBarDp * 0.5f;
                }
                x = std::clamp(x, 8.f, std::max(8.f, w - pw - 8.f));
                wrap->SetProperty("left", std::to_string(int(std::lround(x))) + "dp");
                wrap->SetProperty("top", std::to_string(int(std::lround(y))) + "dp");
            }
        }
        s->changed = true; // the pointer moves on captured frames
    }
    if (hint != s->dropHint)
    {
        s->dropHint = hint;
        dirty(s, "dropHint");
    }
}

// Places a side bar and its tab (sspin::sidePlace): its inset from the edge and its top; Full width
// stretches it from the top bar to what is below it. Its cells (the pins, a drag's gap, "more", the Add
// slot) in a grid of run.rows a column (decision 17, sspin::sideBox / sideShape): past one column the
// bar is the rectangle round its columns, filled a column at a time from the edge.
void placeSide(State* s, int b, const sswin::PullUpView& v, float bottomDp)
{
    BarRun& run  = s->runs[size_t(b)];
    const BarView& view = s->views[size_t(b)];
    const sspin::Style style = s->pins.at(kBarEdge[b]).style;
    const int   cells = int(view.pins.size()) + (view.more ? 1 : 0) + (view.addKept ? 1 : 0);
    run.box           = sspin::sideBox(cells, run.rows, view.names, style);
    const float len   = run.box.lengthDp;
    const float rootH = float(s->context->GetDimensions().y) / std::max(s->density, 0.01f);
    const sspin::SidePlace at = sspin::sidePlace(v, style, rootH, s->topDp, bottomDp, len);
    const char* side = b == 0 ? "left" : "right";
    Rml::Element* wrap = s->doc->GetElementById(std::string("wrap-") + kBarKey[b]);
    Rml::Element* tab  = s->doc->GetElementById(std::string("tabwrap-") + kBarKey[b]);
    if (wrap && (std::fabs(at.barInsetDp - run.barA) > 0.01f || std::fabs(at.barTopDp - run.barB) > 0.01f))
    {
        wrap->SetProperty(side, std::to_string(int(std::lround(at.barInsetDp))) + "dp");
        wrap->SetProperty("top", std::to_string(int(std::lround(at.barTopDp))) + "dp");
        run.barA   = at.barInsetDp;
        run.barB   = at.barTopDp;
        s->changed = true;
    }
    const sspin::SideShape sh = sspin::sideShape(run.box, style, at.barLenDp);
    const std::string shape = sh.heightDp > 0.f ? std::to_string(int(std::lround(sh.heightDp))) : std::string();
    if (shape != run.shape)
    {
        if (Rml::Element* bar = s->doc->GetElementById(barId(b)))
        {
            if (shape.empty())
                bar->RemoveProperty("height");
            else
                bar->SetProperty("height", shape + "dp");
        }
        run.shape  = shape;
        s->changed = true;
    }
    const std::string grid = sh.grid ? std::to_string(int(std::lround(sh.widthDp))) + "/" + std::to_string(int(std::lround(sh.padDp))) : std::string();
    if (grid != run.grid)
    {
        if (Rml::Element* bar = s->doc->GetElementById(barId(b)))
        {
            bar->SetClass("grid", sh.grid);
            if (sh.grid)
            {
                bar->SetProperty("width", std::to_string(int(std::lround(sh.widthDp))) + "dp");
                bar->SetProperty("padding-top", std::to_string(int(std::lround(sh.padDp))) + "dp");
                bar->SetProperty("padding-bottom", std::to_string(int(std::lround(sh.padDp))) + "dp");
            }
            else
            {
                bar->RemoveProperty("width");
                bar->RemoveProperty("padding-top");
                bar->RemoveProperty("padding-bottom");
            }
        }
        run.grid   = grid;
        s->changed = true;
    }
    if (tab && std::fabs(at.tabTopDp - run.tabA) > 0.01f)
    {
        tab->SetProperty("top", std::to_string(int(std::lround(at.tabTopDp))) + "dp");
        run.tabA   = at.tabTopDp;
        s->changed = true;
    }
}

// The bottom bar's rows (decision 17, 2026-11-29; sspin::bottomBox): with its names as built; icons in
// rows of run.perRow, the bottom row first (.rows wraps upward), the bar as wide as its longest row (Full
// width: the strip, the rows centred in it) and as tall as its rows. Its cells: the shown pins (a drag's
// gap among them), "more", the Add slot.
void sizeBottomRows(State* s, const bool sideOut[2])
{
    BarRun&            run   = s->runs[kBottom];
    const BarView&     view  = s->views[kBottom];
    const sspin::Style style = s->pins.at(Edge::Bottom).style;
    const int          cells = int(view.pins.size()) + (view.more ? 1 : 0) + (view.addKept ? 1 : 0);
    const bool         full  = style == sspin::Style::Full;
    const float        rootW = s->context ? float(s->context->GetDimensions().x) / std::max(s->density, 0.01f) : 0.f;
    float              strip = rootW;
    if (full) // beside the Full width side bars it meets as one L
        for (int i : { 0, 1 })
            if (sideOut[i] && s->pins.at(i == 0 ? Edge::Left : Edge::Right).style == sspin::Style::Full)
                strip -= float(s->runs[i == 0 ? 0 : 2].box.cols) * sspin::kSideDp;
    run.rowsBox = sspin::bottomBox(cells, run.perRow, view.names, style, strip);
    const sspin::BottomBox& b = run.rowsBox;
    // (the main axis wraps where the bar's inside ends: kGridSlackDp more, so a row stays whole at 1.5)
    const int         w     = b.widthDp > 0.f ? int(std::lround(b.widthDp + sspin::kGridSlackDp)) : 0;
    const int         h     = int(std::lround(b.heightDp));
    const int         padL  = int(b.padLeftDp);
    const int         padR  = std::max(0, padL - int(sspin::kGridSlackDp));
    const std::string shape = b.icons ? std::to_string(w) + "/" + std::to_string(h) + "/" + std::to_string(padL) : std::string();
    if (shape == run.grid || !s->doc)
        return;
    if (Rml::Element* bar = s->doc->GetElementById("bar"))
    {
        bar->SetClass("rows", b.icons);
        if (b.icons)
        {
            if (w > 0)
                bar->SetProperty("width", std::to_string(w) + "dp");
            else
                bar->RemoveProperty("width");
            bar->SetProperty("height", std::to_string(h) + "dp");
            if (full)
            {
                bar->SetProperty("padding-left", std::to_string(padL) + "dp");
                bar->SetProperty("padding-right", std::to_string(padR) + "dp");
            }
            else
            {
                bar->RemoveProperty("padding-left");
                bar->RemoveProperty("padding-right");
            }
        }
        else
            for (const char* p : { "width", "height", "padding-left", "padding-right" })
                bar->RemoveProperty(p);
    }
    run.grid   = shape;
    s->changed = true;
}

// The bottom bar's insets: in Full width beside the side bars that are Full width too (one L).
void placeBottomInsets(State* s, const bool sideOut[2])
{
    BarRun&           run   = s->runs[kBottom];
    const bool        full  = s->pins.at(Edge::Bottom).style == sspin::Style::Full;
    const bool        joinL = full && sideOut[0] && s->pins.at(Edge::Left).style == sspin::Style::Full;
    const bool        joinR = full && sideOut[1] && s->pins.at(Edge::Right).style == sspin::Style::Full;
    // (beside a side bar's columns: decision 17's grid is wider than a column)
    const int         l     = joinL ? s->runs[0].box.cols * int(sspin::kSideDp) : 0;
    const int         r     = joinR ? s->runs[2].box.cols * int(sspin::kSideDp) : 0;
    const std::string shape = std::to_string(l) + "/" + std::to_string(r);
    if (shape == run.shape)
        return;
    if (Rml::Element* wrap = s->doc->GetElementById("barwrap"))
    {
        wrap->SetProperty("left", std::to_string(l) + "dp");
        wrap->SetProperty("right", std::to_string(r) + "dp");
    }
    run.shape  = shape;
    s->changed = true;
}

// Open panel on pointing (decision 2, rule 2.3): a 150 ms rest on such a pin slides its panel out
// beside the pin at its own size (sspin::besidePin: against the bar's edge, centred on the pin where
// the screen allows; sspin::slideAt, the bar's 0.14 s cubic ease-out), without taking the keyboard;
// it slides back and goes 300 ms after the pointer has left the pin and the panel, never while it is
// in use by the person (sspin::PanelUse: a press in it, the focus they gave it, its own menu; rule
// 2.5). A click on the pin keeps it, where it lives (keepPointed). A panel that was open already is
// left as it is; one that closes by pointing goes back to its own place first (the place it keeps).
void syncPointing(State* s, Rml::Element* hover, bool buttonDown, F64 now)
{
    Pointing& p = s->point;
    // a native panel out by pointing that was undocked, docked elsewhere or floated meanwhile (its menu, the
    // event API, a drag): kept where it is now, at full strength; it neither slides back nor goes to its old spot
    if (SSNewUIWindow* w = p.opened && !p.native.empty() ? nativeOf(p.native) : nullptr; w && w->mSpot != p.spot)
    {
        if (w->doc)
            w->doc->RemoveProperty("opacity");
        p = Pointing();
        return;
    }
    // a slide under way: out to its place, or back before it closes
    if (p.slideSince >= 0.0)
    {
        const float t = float((now - p.slideSince) / sspin::kPanelSlideSec);
        placePointed(p, sspin::slideAt(p.slideFrom, p.slideTo, t), p.closing ? 1.f - t : t);
        s->changed = true;
        if (t >= 1.f)
        {
            p.slideSince = -1.0;
            if (p.closing)
            {
                putHome(p, false); // its own place is the one it keeps
                if (SSNewUIWindow* w = !p.native.empty() && !p.fromTab ? nativeOf(p.native) : nullptr)
                    SSNewUIWindows::instance().close(w);
                else if (p.native.empty())
                    LLFloaterReg::hideInstance(p.floater);
                p = Pointing();
            }
        }
        if (p.closing)
            return;
    }
    // the pin under the pointer: on a pin bar (this document) or on the top bar (ssnewui.cpp)
    Tool        hovered;
    bool        onPin = false;
    Edge        edge  = Edge::Bottom;
    sswin::Rect pinRect;
    float       barEdge = 0.f;
    int         b = -1, i = -1;
    Rml::Element* cell = hover ? cellOf(s, hover, "tool-") : nullptr;
    if (const Tool* t = cell && parseCell(cell->GetId(), b, i) && s->views[size_t(b)].bar ? toolAt(s, b, i) : nullptr; t && s->density > 0.f)
    {
        const float d = s->density;
        hovered = *t;
        onPin   = true;
        edge    = kBarEdge[b];
        pinRect = { cell->GetAbsoluteLeft() / d, cell->GetAbsoluteTop() / d, cell->GetOffsetWidth() / d, cell->GetOffsetHeight() / d };
        Rml::Element* bar = s->doc->GetElementById(barId(b));
        barEdge = !bar ? 0.f : b == 0 ? (bar->GetAbsoluteLeft() + bar->GetOffsetWidth()) / d : b == 2 ? bar->GetAbsoluteLeft() / d : bar->GetAbsoluteTop() / d;
    }
    else if (!s->topPin.empty() && resolve(s->topPin, hovered))
    {
        onPin   = true;
        edge    = s->topAbove ? Edge::Bottom : Edge::Top; // which way its panel opens
        pinRect = s->topPinRect;
        barEdge = s->topBarEdge;
    }
    if (!onPin || hovered.pin != s->pointKept)
        s->pointKept.clear(); // left the pin a click kept: it may rest open again
    std::string floater, native;
    if (onPin && hovered.pin != s->pointKept && sspin::pointing(s->pins, hovered.pin) && panelOf(hovered, floater, native) &&
        hovered.pin != p.pin && !p.timer.open)
    {
        p         = Pointing();
        p.pin     = hovered.pin;
        p.floater = floater;
        p.native  = native;
    }
    if (p.pin.empty())
        return;
    const bool overPin = onPin && hovered.pin == p.pin;
    if (overPin)
    {
        p.edge    = edge;
        p.pinRect = pinRect;
        p.barEdge = barEdge;
    }
    // on the panel, its keyboard focus: a native window's document, or the classic floater
    bool           onPanel = false, focused = false;
    SSNewUIWindow* window  = !p.native.empty() ? nativeOf(p.native) : nullptr;
    LLFloater*     f       = p.native.empty() ? LLFloaterReg::findInstance(p.floater) : nullptr;
    if (!p.native.empty())
    {
        Rml::Element* h = s->context ? s->context->GetHoverElement() : nullptr;
        SSNewUIWindow* w = h ? SSNewUIWindows::instance().windowOf(h) : nullptr;
        onPanel = w && w->kind == p.native;
        focused = panelFocused(p);
    }
    else if (f && f->getVisible())
    {
        S32 x = 0, y = 0;
        LLUI::getInstance()->getMousePositionScreen(&x, &y);
        onPanel = f->calcScreenRect().pointInRect(x, y);
        focused = panelFocused(p);
    }
    if (buttonDown && !p.pressing)
        p.lastPressIn = onPanel; // where this press went down
    p.pressing = buttonDown;
    const bool menuOpen = (gMenuHolder && gMenuHolder->hasVisibleMenu()) || SSNewUIMenus::instance().openPage() != SSNewUIMenus::Page::None;
    if (p.menuWas && !menuOpen && !buttonDown)
        p.lastPressIn = false; // that press's menu closed: a later menu (from the keyboard) is not the panel's
    p.menuWas = menuOpen;
    const bool pressIn  = buttonDown && p.lastPressIn;
    const bool inUse    = p.timer.open && p.opened && p.use.update(pressIn, focused, menuOpen, p.lastPressIn);
    if (window && p.opened && pressIn && SSNewUIWindows::instance().dragging())
    {
        if (window->doc)
            window->doc->RemoveProperty("opacity");
        p = Pointing(); // moved by hand: kept where it was put
        return;
    }
    sswin::PullUpIn in;
    in.overTab    = overPin;
    in.overBar    = onPanel;
    in.held       = sspin::holding(s->hold) || inUse;
    in.menu       = s->menu != 0;
    in.buttonDown = buttonDown;
    in.mouselook  = gAgentCamera.cameraMouselook();
    const bool wasOpen = p.timer.open;
    const bool isOpen  = !p.native.empty() ? SSNewUIWindows::instance().isOpen(p.native) : LLFloaterReg::instanceVisible(p.floater);
    if ((!wasOpen && isOpen && !overPin) || (wasOpen && !isOpen))
    {
        p = Pointing(); // opened some other way, or closed since: not pointing's any more
        return;
    }
    p.timer.update(in, now);
    if (!wasOpen && p.timer.open)
    {
        // open, collapsed to its edge tab (task 17b): it comes out beside the pin at its own size and goes
        // back to its tab afterwards (a click on the pin opens it for good at its spot: keepPointed)
        SSNewUIWindow* tabbed = isOpen && !p.native.empty() ? nativeOf(p.native) : nullptr;
        if (tabbed && !SSNewUIWindows::instance().collapsed(tabbed) && !SSNewUIWindows::instance().hiddenTab(tabbed))
            tabbed = nullptr; // (behind another tab at its spot it comes out the same way, task 17c)
        if (isOpen && !tabbed)
        {
            p = Pointing(); // open already: left as it is
            return;
        }
        // opened without taking the keyboard (pointing never does), at its slide's start this frame
        LLFocusableElement* before       = gFocusMgr.getKeyboardFocus();
        SSNewUIWindow*      activeBefore = SSNewUIWindows::instance().activeWindow();
        sswin::Rect         size;
        p.opened = true;
        if (tabbed)
        {
            p.fromTab = true;
            p.home    = SSNewUIWindows::instance().rectOf(tabbed);
            size      = { 0.f, 0.f, tabbed->mFloat.w, tabbed->mFloat.h };
        }
        else if (!p.native.empty())
        {
            // a peek: docked at a spot that holds panels it goes behind their shown tab and changes nothing of
            // theirs (task 17c fix round 1); it shows beside its pin anyway
            // (RLVa: only when its classic floater could show, as showInstance asks below)
            if (SSNewUIWindow* w = SSNewUIWindows::instance().canOpen(p.native) ? SSNewUIWindows::instance().open(p.native, std::string(), false, true) : nullptr)
            {
                p.home = SSNewUIWindows::instance().rectOf(w);
                size   = p.home;
                // docked: its spot's open size (a collapsed or folded spot's rect is its tab or its header)
                if (w->mSpot != sswin::Spot::None)
                    size = { 0.f, 0.f, w->mFloat.w, w->mFloat.h };
                if (SSNewUIWindows::instance().activeWindow() == w)
                    SSNewUIWindows::instance().activate(activeBefore); // activation back to the window that had it (or none)
            }
        }
        else if (LLFloater* opened = LLFloaterReg::showInstance(p.floater, LLSD(), false))
        {
            p.homeRect = opened->getRect();
            size       = { 0.f, 0.f, float(p.homeRect.getWidth()), float(p.homeRect.getHeight()) };
        }
        if (SSNewUIWindow* w = !p.native.empty() ? nativeOf(p.native) : nullptr)
            p.spot = w->mSpot; // where it lives as it comes out
        if (gFocusMgr.getKeyboardFocus() != before)
            gFocusMgr.setKeyboardFocus(before);
        p.use.opened(panelFocused(p)); // what it has now is not the person's; only focus that comes later is
        const float rootW = float(s->context->GetDimensions().x) / std::max(s->density, 0.01f);
        const float rootH = float(s->context->GetDimensions().y) / std::max(s->density, 0.01f);
        const sswin::Screen screen = !p.native.empty() ? SSNewUIWindows::instance().screen() : sswin::Screen{ 0.f, s->topDp, rootW, rootH };
        p.slideTo    = sspin::besidePin(p.edge, p.pinRect, p.barEdge, size.w, size.h, screen);
        p.slideFrom  = sspin::slideStart(p.edge, p.slideTo);
        p.slideSince = now;
        placePointed(p, p.slideFrom, 0.f);
        s->changed = true;
    }
    else if (wasOpen && !p.timer.open)
    {
        if (p.opened)
        {
            // slides back toward its bar, then closes (above)
            p.closing    = true;
            p.slideFrom  = p.slideTo;
            p.slideTo    = sspin::slideStart(p.edge, p.slideFrom);
            p.slideSince = now;
            s->changed   = true;
        }
        else
            p = Pointing();
    }
    if (p.timer.pending())
        s->changed = true; // the rest and the grace run on captured frames
}
} // namespace

std::vector<sswin::Clear> SSNewUITools::keepClear() const
{
    std::vector<sswin::Clear> out;
    const State*              s = gState;
    if (!s || !s->doc || !s->context || !s->shown)
        return out;
    const float dp = s->context->GetDensityIndependentPixelRatio();
    if (dp <= 0.f)
        return out;
    auto add = [&](const std::string& id, sswin::Side side, float grace)
    {
        Rml::Element* e = s->doc->GetElementById(id);
        if (!e || !e->IsVisible(true) || e->GetOffsetWidth() <= 0.f || e->GetOffsetHeight() <= 0.f)
            return;
        out.push_back({ { e->GetAbsoluteLeft() / dp - grace, e->GetAbsoluteTop() / dp - grace, e->GetOffsetWidth() / dp + 2.f * grace,
                          e->GetOffsetHeight() / dp + 2.f * grace },
                        side });
    };
    const sswin::Side sides[kBars] = { sswin::Side::Left, sswin::Side::Bottom, sswin::Side::Right };
    for (int b = 0; b < kBars; ++b)
    {
        const BarView& v = s->views[size_t(b)];
        if (v.bar && !v.peek)
            add(barId(b), sides[b], 0.f);
        if (v.tab)
            add(tabId(b), sides[b], 4.f); // (the tab takes the pointer 4 dp beyond its shape, rule 2.3)
    }
    add("stand", sswin::Side::Bottom, 0.f);
    return out;
}

bool SSNewUITools::overStand() const
{
    return gState && gState->stand != ssstand::Pill::None && pointerOverPill(gState);
}

bool SSNewUITools::rightPress(float xPx, float yPx)
{
    State* s = gState;
    if (!s || !s->doc || !s->doc->IsVisible())
        return false;
    Rml::Element* hover = hovered(s);
    if (!hover || inside(s, hover, "stand"))
        return false;
    if (s->dr.drag.pressed())
        return true; // a pin or a bar pressed or dragged (task 11): no menu, the press stays
    // On a bar (a pin or its space) its menu; on a tab or the hint nothing, but the press stays.
    const int b = barUnder(s, hover);
    if (b >= 0 && inside(s, hover, barId(b)) && s->context && s->loaded)
    {
        std::string pin;
        int         cb = -1, ci = -1;
        if (Rml::Element* cell = cellOf(s, hover, "tool-"); cell && parseCell(cell->GetId(), cb, ci))
            if (const Tool* t = toolAt(s, cb, ci))
                pin = t->pin;
        const float density = s->context->GetDensityIndependentPixelRatio();
        if (density > 0.f)
        {
            // the bottom bar's opens upward from the pointer, a side bar's beside the bar, downward
            const int x = int(xPx / density), y = int(yPx / density);
            if (b == kBottom)
                openMenu(s, kBarEdge[b], pin, x, y - 4, true);
            else if (b == 0)
                openMenu(s, kBarEdge[b], pin, x + 8, y, false);
            else
                openMenu(s, kBarEdge[b], pin, x - 8 - 232, y, false);
        }
    }
    return true;
}

bool SSNewUITools::pressAt(float xDp, float yDp, const std::string& topPin)
{
    State* s = gState;
    if (!s)
        return false;
    DragRun& r  = s->dr;
    r.gripPress = false;
    r.drag.done(); // a new press: whatever ended before is over
    if (!s->loaded || !s->doc || gAgentCamera.cameraMouselook())
        return false;
    sspin::Grab g;
    if (!topPin.empty())
    {
        // a top bar pin: one at a time (the top bar itself is never dragged, rule 8.8)
        syncTop(s);
        if (!sspin::pinned(s->pins, topPin))
            return false;
        g.pin  = topPin;
        g.from = Edge::Top;
    }
    else
    {
        Rml::Element* hover = hovered(s);
        const int     b     = barUnder(s, hover);
        if (!hover || b < 0 || !inside(s, hover, barId(b)) || !s->views[size_t(b)].bar)
            return false;
        int cb = -1, ci = -1;
        if (Rml::Element* cell = cellOf(s, hover, "tool-"); cell && parseCell(cell->GetId(), cb, ci))
        {
            const Tool* t = toolAt(s, cb, ci);
            if (!t)
                return false;
            g.pin  = t->pin;
            g.from = kBarEdge[cb];
        }
        else if (cellOf(s, hover, "grip") || (hover->GetId() == barId(b) && s->pins.at(kBarEdge[b]).style == sspin::Style::Full))
        {
            // its grip, or its empty space in Full width: the whole bar. Fit to content and No
            // background have no empty space, so their grip is the handle (rule 1.8, decision 2); a
            // press on their padding does nothing (rule 7.13: it is the bar's either way)
            g.kind      = sspin::DragKind::Bar;
            g.from      = kBarEdge[b];
            r.gripPress = cellOf(s, hover, "grip") != nullptr;
        }
        else
            return false; // "more", the Add slot: their own clicks
    }
    // a press that holds its pin (Speak, held by now) stays Speak: no drag (rule 2.5)
    return r.drag.press(g, xDp, yDp, sspin::holding(s->hold));
}

bool SSNewUITools::pressing() const { return gState && gState->dr.drag.pressed(); }

bool SSNewUITools::dragging() const { return gState && gState->dr.drag.dragging(); }

void SSNewUITools::pointerMove(float xDp, float yDp)
{
    State* s = gState;
    if (!s)
        return;
    if (s->dr.drag.move(xDp, yDp))
        startDrag(s);
    if (s->dr.drag.dragging())
        s->changed = true;
}

bool SSNewUITools::pointerUp(float xDp, float yDp)
{
    State* s = gState;
    if (!s)
        return false;
    DragRun& r = s->dr;
    if (r.drag.move(xDp, yDp))
        startDrag(s); // past the threshold only on the release itself
    dragTargets(s);   // where it is let go, now
    const sspin::Grab g    = r.drag.grab;
    const bool        grip = r.gripPress;
    const bool        was  = r.drag.release();
    if (was)
        dropDrag(s, g);
    endDrag(s);
    if (was)
        return true;
    // the grip let go unmoved: a click on it folds the bar (its element is gone while the button is
    // held, so RmlUi's click may never reach it)
    if (grip)
        setKept(s, barOf(g.from), false);
    return false;
}

void SSNewUITools::releaseDone()
{
    if (gState)
        gState->dr.drag.done();
}

bool SSNewUITools::clickAllowed() const { return clickOk(); }

bool SSNewUITools::cancelDrag()
{
    State* s = gState;
    if (!s)
        return false;
    const bool was = s->dr.drag.cancel();
    endDrag(s);
    return was;
}

void SSNewUITools::topLayout(float xDp, float yDp, float wDp, float hDp, const std::vector<std::string>& ids, const std::vector<float>& centres)
{
    if (!gState)
        return;
    gState->topRect    = { xDp, yDp, wDp, hDp };
    gState->topIds     = ids;
    gState->topCentres = centres;
}

SSNewUITools::TopDrop SSNewUITools::topDrop() const
{
    TopDrop t;
    const State* s = gState;
    if (!s || !s->dr.drag.dragging())
        return t;
    const DragRun& r   = s->dr;
    const size_t   top = size_t(Edge::Top);
    t.lit = r.lit[top];
    if (r.drag.grab.kind != sspin::DragKind::Pin)
        return t;
    int own = -1;
    for (size_t i = 0; i < s->topIds.size(); ++i)
        if (s->topIds[i] == r.drag.grab.pin)
            own = int(i);
    if (own >= 0)
        t.lifted = r.drag.grab.pin;
    if (r.under == int(Edge::Top) && t.lit > 0)
    {
        const sspin::GapView g = sspin::gapView(int(s->topIds.size()), own, r.dropAt);
        t.gapBefore   = g.before;
        t.liftedIsGap = g.liftedIsGap;
        t.label       = r.name;
        t.icon        = r.icon;
    }
    return t;
}

bool SSNewUITools::sync(int floorDp, int topDp, float density)
{
    State* s = gState;
    if (!s)
        return false;
    if (sspin::holding(s->hold) && (!s->doc || !s->doc->IsVisible()))
        releaseHeld(); // hidden while held: let go
    s->density = density > 0.f ? density : s->density;
    s->floorDp = float(std::max(floorDp, 0));
    s->topDp   = float(std::max(topDp, 0));
    const bool inWorld = LLStartUp::getStartupState() >= STATE_STARTED;
    if (inWorld && !s->loaded)
    {
        loadPins(s);
        for (int b = 0; b < kBars; ++b)
            rebuild(s, b, wantedPins(s, b));
    }
    const F64 now = LLTimer::getTotalSeconds();
    if (now >= s->nextPoll && s->loaded)
    {
        s->nextPoll = now + kPollPeriod;
        if (syncTop(s))
            savePins(s); // an id the top bar took from a pin bar
        // a command may come or go, an index entry be read (only then: a rebuild lets a held pin go)
        for (int b = 0; b < kBars; ++b)
        {
            const std::vector<std::string> ids = wantedPins(s, b);
            if (ids != s->runs[size_t(b)].built)
                rebuild(s, b, ids);
        }
        if (poll(s))
            s->changed = true;
    }
    // Only in world (the pins are per account; nothing before), with pins or the Stand up / Stop
    // flying pill to show.
    syncStand(s, inWorld);
    // A drag is cancelled (nothing moves) out of world, in mouselook, or when its release was lost;
    // with no button down the next press clicks again.
    const bool leftDown = gViewerWindow && gViewerWindow->getLeftMouseDown();
    if (s->dr.drag.pressed() && (!inWorld || gAgentCamera.cameraMouselook() || !leftDown))
        SSNewUITools::instance().cancelDrag();
    if (!s->dr.drag.pressed() && !leftDown)
        s->dr.drag.done();
    bool any = false;
    for (const BarRun& run : s->runs)
        any = any || !run.tools.empty();
    // (the chip and the outlines show while a top bar pin is dragged, with no pin bar on screen too)
    const bool want = inWorld && (any || s->stand != ssstand::Pill::None || s->dr.drag.dragging());
    if (want != s->shown)
    {
        s->shown = want;
        if (want)
            s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
        else
            s->doc->Hide();
        s->changed = true;
    }
    // Folded to its tab, peeking while pointed at, kept open (decision 2; sswin::PullUp); always out
    // with auto-hide off. The bottom bar's kept flag can change from elsewhere (settings, a script).
    static LLCachedControl<bool> keptSetting(gSavedSettings, kKeptSetting, false);
    static LLCachedControl<bool> autoHide(gSavedSettings, kAutoHideSetting, true);
    for (int b = 0; b < kBars; ++b)
    {
        BarRun&    run  = s->runs[size_t(b)];
        const bool kept = b == kBottom ? bool(keptSetting) : run.kept;
        if (kept != run.kept || bool(autoHide) != run.pull.autoHide)
        {
            if (!kept && run.kept && run.pull.autoHide)
                run.pull.fold(); // unkept from elsewhere: folds as the grip does
            run.kept          = kept;
            run.pull.autoHide = autoHide;
            s->changed        = true;
        }
    }
    if (s->menu && !SSNewUIMenus::instance().actionsOpen(s->menu))
    {
        s->menu    = 0;
        s->menuBar = -1;
        s->changed = true;
    }
    Rml::Element* hover      = hovered(s);
    const bool    buttonDown = gViewerWindow && (gViewerWindow->getLeftMouseDown() || gViewerWindow->getRightMouseDown() ||
                                              gViewerWindow->getMiddleMouseDown());
    const bool    mouselook  = gAgentCamera.cameraMouselook();
    measure(s);
    dragTargets(s); // what a drag is over, from last frame's bars
    sswin::PullUpView views[kBars];
    bool              sideOut[2] = { false, false }, wasOut[kBars] = { false, false, false };
    for (int b = 0; b < kBars; ++b)
    {
        BarRun&    run     = s->runs[size_t(b)];
        const bool hasPins = !run.tools.empty();
        const bool onTab   = inside(s, hover, tabId(b)) || (b == kBottom && s->peekEvent);
        const bool onBar   = inside(s, hover, barId(b));
        sswin::PullUpIn in;
        in.overTab    = s->shown && hasPins && onTab;
        in.overBar    = s->shown && hasPins && (b == kBottom ? ssstand::keepsOut(onBar, pointerOverPill(s), s->views[kBottom].bar) : onBar);
        in.kept       = run.kept;
        // a held pin keeps its bar out, and so does a press or a drag that started on it (rule 2.5)
        in.held       = (sspin::holding(s->hold) && s->hold.held / 1000 == b) ||
                  (s->dr.drag.pressed() && s->dr.drag.grab.from == kBarEdge[b]);
        in.menu       = s->menu != 0 && s->menuBar == b;
        in.buttonDown = buttonDown;
        in.mouselook  = mouselook;
        wasOut[b] = run.pull.open;
        run.pull.update(in, now);
        views[b] = run.pull.view(s->shown && hasPins);
        if (in.held && !views[b].bar)
            releaseHeld(); // the bar gone while held (hidden, mouselook): Speak lets go
        if (views[b].bar != s->views[size_t(b)].bar)
            s->tipCell.clear();
        publish(s, b, views[b], onBar || onTab);
        if (b != kBottom)
            sideOut[b == 0 ? 0 : 1] = views[b].bar;
        if (run.pull.pending())
            s->changed = true; // the rest, the grace time run on captured frames
    }
    if (sspin::holding(s->hold) && s->hold.held / 1000 < kBars && !views[s->hold.held / 1000].bar)
        releaseHeld();
    if (sspin::holding(s->hold) && s->hold.held / 1000 == kBars && (mouselook || !inWorld))
        releaseHeld(); // a held top bar pin: the top bar gone
    // Where they sit: the bottom bar 4 dp above its edge (16 while peeking, beside its tab; Full width
    // flush with it), its tab flush with it, the pill and the hint 8 dp above what is below them; the
    // side bars centred along their edges (Full width: from the top bar to the bottom).
    const sspin::Style   bottomStyle = s->pins.at(Edge::Bottom).style;
    sizeBottomRows(s, sideOut); // (decision 17: its rows, growing upward)
    const float          bottomH     = s->runs[kBottom].rowsBox.heightDp;
    const sspin::Place   at          = sspin::place(views[kBottom], s->floorDp, bottomStyle, bottomH);
    const bool           hasBottom   = !s->runs[kBottom].tools.empty();
    const ssstand::Below below       = sspin::standBelow(views[kBottom], hasBottom, s->floorDp, bottomH);
    BarRun&              bottom      = s->runs[kBottom];
    float                tabBottom   = bottom.tabA;
    placeWrap(s, "tabwrap", tabBottom, at.tabBottomDp);
    bottom.tabA = tabBottom;
    if (std::fabs(at.barBottomDp - bottom.barA) > 0.01f && views[kBottom].bar && bottom.barA >= 0.f && wasOut[kBottom])
    {
        // peeking -> kept: the bar glides 12 dp down to its place
        if (Rml::Element* wrap = s->doc->GetElementById("barwrap"))
            wrap->Animate("bottom", Rml::Property(at.barBottomDp, Rml::Unit::DP), float(kSlideSec), Rml::Tween(Rml::Tween::Cubic, Rml::Tween::Out));
        bottom.barA   = at.barBottomDp;
        s->slideUntil = now + kSlideSec + 0.05;
        s->changed    = true;
    }
    else
    {
        float placed = bottom.barA;
        placeWrap(s, "barwrap", placed, at.barBottomDp);
        bottom.barA = placed;
    }
    // what is below the side bars: the bottom bar in Full width (unless they join it as one L), else
    // the bottom edge and the room of the bottom bar's peek
    const bool  bottomFull = bottomStyle == sspin::Style::Full && views[kBottom].bar;
    for (int b : { 0, 2 })
    {
        const bool joined = bottomFull && s->pins.at(kBarEdge[b]).style == sspin::Style::Full;
        const float under = bottomFull && !joined ? s->floorDp + bottomH : joined ? s->floorDp : s->floorDp + sspin::kTabDeepDp;
        placeSide(s, b, views[b], under);
    }
    placeBottomInsets(s, sideOut); // (after the side bars: their columns as placed now)
    for (int b = 0; b < kBars; ++b)
        if (!wasOut[b] && s->runs[size_t(b)].pull.open)
            slideIn(s, b); // out from its edge, to where it was just placed
    syncPointing(s, hover, buttonDown, now);
    // The first-login hint: once on the account, eight seconds, while the bottom bar is folded.
    const bool hintBefore = s->hint.started();
    const bool hintNow    = s->hint.update(s->hintPending && s->shown, views[kBottom].tab && !views[kBottom].bar, views[kBottom].bar, now);
    if (!hintBefore && s->hint.started())
    {
        s->hintPending = false; // shown: stored for the account
        if (gSavedPerAccountSettings.controlExists(kHintSetting))
            gSavedPerAccountSettings.setBOOL(kHintSetting, true);
    }
    if (hintNow != s->hintOn)
    {
        s->hintOn = hintNow;
        dirty(s, "hint");
    }
    if (hintNow)
    {
        placeWrap(s, "hintwrap", s->hintBottom, sspin::hintBottomDp(below, s->stand != ssstand::Pill::None));
        s->changed = true; // the eight seconds run on captured frames
    }
    if (now < s->slideUntil)
        s->changed = true; // the slide runs on captured frames
    placeStand(s, below);
    placeDrag(s);
    if (density > 0.f)
        updateTip(s, density);
    const bool changed = s->changed;
    s->changed         = false;
    return changed;
}
