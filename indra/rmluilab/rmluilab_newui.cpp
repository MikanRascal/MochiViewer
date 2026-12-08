#include "ssnewuichatrequestmodel.h"
#include "ssnewuiavatarnames.h"
#include "ssnewuimenucatalog.h"
#include "ssnewuimenunav.h"
#include "ssnewuiicons.h"
// #703 slrmluilab --newui (see rmluilab_newui.h): the new interface's documents over sample data.
#include "rmluilab_newui.h"

#include "llcommandsurface.h"
#include "ssnewuidocs.h"
#include "ssnewuikitstyle.h"
#include "ssnewuiinventoryrules.h"
#include "ssnewuiinventoryview.h" // stage 2b: Inventory's view struct and bind(), shared with the viewer
#include "ssnewuiwindowdocs.h"
#include "ssnewuiwindowdock.h"
#include "ssnewuistatusdocs.h"
#include "ssnewuiimagegeometry.h"
#include "ssnewuipinbar.h"
#include "ssnewuipindrag.h"
#include <RmlUi/Core/ElementUtilities.h>
#include "ssnewuistand.h"
#include "ssnewuibarlayout.h"
#include "ssnewuiplacelist.h" // task 22: the place field's rows
#include "ssnewuichatrail.h"
#include "ssnewuichatpopup.h"
#include "ssnewuichatpanel.h" // boards 7a-7c
#include "ssnewuipersondocs.h" // #703 task 20
#include "ssnewuicontactmarks.h" // #703 decision 21
#include "ssnewuipeoplelist.h" // #703 decision 19: Nearby's place groups and marks
#include "ssnewuipeopleview.h" // stage 2b: People's view struct and bind(), shared with the viewer
#include "ssnewuichatview.h" // stage 2b: the Conversations window's view struct and bind(), shared with the viewer
#include "ssnewuiprofiledocs.h" // #703 Profile (board 9b)
#include "ssnewuigroupdocs.h"   // #703 Group (boards 25, 25b)
#include "ssnewuigrouprules.h"
#include "ssnewuigroupview.h"
#include "ssnewuioutfitsmodel.h"
#include "ssnewuioutfitsview.h" // stage 2b: Appearance's and Edit outfit's view structs and bind(), shared with the viewer
#include "ssnewuiprofilepage.h"
#include "ssnewuiprofileview.h"
#include "ssnewuichatrow.h"    // #703 the chat line's rows (the stream, camera mode)
#include "ssnewuistreamdocs.h" // #703 the stream (decision 6.6)
#include "ssnewuiworldmenudocs.h" // #703 the world menu (decision 14)
#include "ssnewuiconfirmdocs.h" // #703 the modal confirm card
#include "ssnewuidialogrules.h" // #703 the dialog rules (the delete variant is planned as the card plans it)
#include "ssnewuiimagepreviewdocs.h" // #703 the chat image preview
#include "ssnewuiimagepreviewview.h"
#include "ssnewuiworldrows.h"
#include "ssnewuipreviewdocs.h" // #703 the item previews (board r6)
#include "ssnewuipreviewrules.h"
#include "ssnewuipreviewview.h"
#include "ssnewuipartsbind.h"    // decision 26: a question asked in a window
#include "ssnewuisettingsview.h" // stage 3: Settings' document (its own style added)
#include "ssnewuiprefsrowbind.h"  // stage 3: the rows bound by slot
#include "ssnewuiprefslayout.h"   // stage 3: Settings' sidebar, tabs and rows, as the viewer builds them
#include "sschatstream.h"

#include <RmlUi/Core.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <RmlUi/Core/Elements/ElementFormControlInput.h>
#include <RmlUi/Core/StringUtilities.h>
#include <RmlUi/Core/DecorationTypes.h>
#include <RmlUi/Core/Decorator.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/MeshUtilities.h>
#include <RmlUi/Core/RenderManager.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <stdexcept>
#include <vector>

namespace
{
std::string gIcons;

// llimage(<name> [solid]): one stretched quad of the image's PNG, coloured by image-color.
class LabImageDecorator final : public Rml::Decorator
{
public:
    bool init(Rml::Texture texture) { return AddTexture(texture) >= 0; }
    Rml::DecoratorDataHandle GenerateElementData(Rml::Element* element, Rml::BoxArea paint_area) const override
    {
        const Rml::ComputedValues& computed = element->GetComputedValues();
        const Rml::RenderBox       box      = element->GetRenderBox(paint_area);
        Rml::Mesh                  mesh;
        Rml::MeshUtilities::GenerateQuad(mesh, box.GetFillOffset(), box.GetFillSize(), computed.image_color().ToPremultiplied(computed.opacity()),
                                         { 0.f, 0.f }, { 1.f, 1.f });
        auto* geometry = new Rml::Geometry(element->GetRenderManager()->MakeGeometry(std::move(mesh)));
        return reinterpret_cast<Rml::DecoratorDataHandle>(geometry);
    }
    void ReleaseElementData(Rml::DecoratorDataHandle data) const override { delete reinterpret_cast<Rml::Geometry*>(data); }
    void RenderElement(Rml::Element* element, Rml::DecoratorDataHandle data) const override
    {
        reinterpret_cast<Rml::Geometry*>(data)->Render(element->GetAbsoluteOffset(Rml::BoxArea::Border), GetTexture());
    }
};

class LabImageInstancer final : public Rml::DecoratorInstancer
{
    Rml::PropertyId mImage, mMode;

public:
    LabImageInstancer()
    {
        mImage = RegisterProperty("image", "").AddParser("string").GetId();
        mMode  = RegisterProperty("mode", "scale").AddParser("keyword", "scale, solid").GetId();
        RegisterShorthand("decorator", "image, mode", Rml::ShorthandType::FallThrough);
    }
    Rml::SharedPtr<Rml::Decorator> InstanceDecorator(const Rml::String&, const Rml::PropertyDictionary& properties,
                                                     const Rml::DecoratorInstancerInterface& itf) override
    {
        const Rml::Property* image = properties.GetProperty(mImage);
        const Rml::Property* mode  = properties.GetProperty(mMode);
        // As the viewer's instancer: an empty or unknown name is refused (RmlUi warns, --strict
        // fails), so the lab catches what the viewer would log.
        if (!image || image->Get<Rml::String>().empty())
            return nullptr;
        const bool  solid = mode && mode->Get<int>() == 1;
        std::string path  = gIcons + "/" + image->Get<Rml::String>() + (solid ? ".png" : ".color.png");
        std::error_code ec;
        if (!std::filesystem::exists(path, ec))
            return nullptr;
        auto d = Rml::MakeShared<LabImageDecorator>();
        if (!d->init(itf.GetTexture(path)))
            return nullptr;
        return d;
    }
};

// ---- sample models, bound once; scenes change their values ----
struct Row
{
    std::string kind, label, path, shortcut;
    bool        check = false, on = false, off = false;
    std::string              pin;
    std::vector<slcmd::Part> parts;
    bool                     toggle = false, canPin = false;
};
struct ToolCell
{
    std::string id, icon, name;
    bool        on = false, off = false, lifted = false, gap = false; // task 11: dragged pin's slot, the landing gap
};
struct Item // actions, menu rows
{
    std::string label;
    bool        on = true;
};



// The Conversations window's rows and lines are the viewer's (ssnewuichatview.h, stage 2b).
using sschat::Tab;
using sschat::KRow;
using sschat::EmojiCell;
using sschat::SelBox;
using sschat::FindBox;
using LabSuggest = sschat::SuggestRow;
using LabSpell   = sschat::SpellSeg;
using Line       = sschat::LineT<>;
// A sample line: the lab's look (a sender's picture, the kit's text colour) before a scene changes it.
Line labLine(const char* from = "", const char* text = "", const char* time = "", bool sys = false, bool hist = false, bool emote = false,
             bool self = false)
{
    Line l;
    l.from = from; l.text = text; l.time = time; l.sys = sys; l.hist = hist; l.emote = emote; l.self = self;
    l.color      = "#dce1e8ff";
    l.avatarUser = true;
    return l;
}
struct ChatModel
{
    std::string           wstatus, title = "Conversations";
    bool                  active = true;
    sschat::View          v; // stage 2b: the viewer's own view struct (ssnewuichatview.h), bound by its bind()
    ssparts::MenuView     wmenu;    // stage 2: the window's own menu (decision 26)
    ssparts::QuestionView question;
};
struct PeopleModel
{
    std::string           wstatus, title = "People";
    bool                  active = false;
    sspeople::View        v;        // stage 2b: the viewer's own view struct (ssnewuipeopleview.h), bound by its bind()
    std::vector<Item>     menu;     // People's menu rows, for the scenes that open it
    ssparts::MenuView     wmenu;    // decision 26: the window's context menu (People's own menu since the parts)
    ssparts::QuestionView question; // ... and a question asked in it
};
struct InvModel
{
    std::string           wstatus, title = "Inventory";
    bool                  active = false;
    ssinv::View           v;        // stage 2b: the viewer's own view struct (ssnewuiinventoryview.h), bound by its bind()
    ssparts::MenuView     wmenu;    // the window's own menu (decision 26)
    ssparts::QuestionView question;
};
// An Inventory row as the samples give it.
ssinv::Row invRow(const char* label, const char* icon, const char* twist, int indent, bool selected, bool worn)
{
    ssinv::Row r;
    r.label = label; r.deco = std::string("llimage(") + icon + ")"; r.twist = twist; r.indent = indent;
    r.used = true; r.selected = selected; r.worn = worn;
    return r;
}

struct MenuItemSample
{
    std::string label{}, hint{};
    bool check = false, on = false, off = false, branch = false, sep = false, tick = false;
    bool bad = false; // an action that destroys (rule 6.5)
};
// A pin bar as SSNewUITools shows it (ssnewuitools.cpp BarView).
struct LabBar
{
    std::vector<ToolCell> pins;
    bool bar = false, tab = false, grip = false, peek = false, names = false, more = false, add = false, lifted = false;
    int  style = 0, lit = 0, ghost = 0; // task 11: lit while a drag can land on it, an empty edge's outline
};
// A row of the Menu (ssnewuimenus.cpp MainRow) and an item column.
struct LabMainRow
{
    std::string label, hint, id, tip;
    int         at = -1;
    bool        sep = false, grow = false, open = false, sel = false, check = false, on = false, off = false, branch = false,
         pin = false, pinned = false, gear = false, toggle = false, bad = false;
};
struct LabMainCol
{
    std::vector<LabMainRow> rows;
};
// A pin on the top bar (ssnewui.cpp BarPin).
struct LabPin
{
    std::string id, label, icon;
    bool        upload = false;
    std::string dom;                    // its element id (dirtyAll: "pin-<n>", "pingap")
    bool        lifted = false, gap = false; // task 11
};
// The top bar's default pins (decision 1): Map and Upload, icon and name.
const std::vector<LabPin> kDefaultPins = { { "newui:map", "Map", "llimage(NewUI_Map_Icon solid)", false },
                                           { "newui:upload", "Upload", "llimage(NewUI_Upload_Icon solid)", true } };
struct Model
{
    std::string           location = "Starfall Isle \xc2\xb7 Tower Loft", hint = "Search or run a command", key = "Ctrl K",
                          menuTip = "Menu (F10)";
    bool navOpen=false;
    int navMode=3, navSelected=-1; // (the upload list: the place's address is the place field's, task 22)
    std::vector<std::string> navLabels;
    std::vector<int> navEnabled, navLine;
    std::string           query = "snap";
    std::string           prompt = slcmd::addPrompt(0), enterWord = "open"; // in-game round 2: + Add's pin mode
    int                   selected = 0;
    std::vector<Row>      rows;
    std::vector<ToolCell> tools;
    // the bottom pin bar (decision 2): `open` the bar out, `tab` its edge tab (tabAuto: the tab while
    // the bar is folded), `grip` on the kept-open bar, `peek` out on pointing beside its tab; its style,
    // "more" and the Add slot; the side bars (lb, rb) as the scenes set them
    bool                  open = true, tab = false, tabAuto = true, grip = false, peek = false, names = true, pinHint = false;
    bool                  bottomMore = false, bottomAdd = false;
    int                   bottomStyle = 0;
    LabBar                lb, bb, rb;
    // task 11: a drag (the chip, the merge hint, the top bar's pill lit)
    bool                  drag = false;
    std::string           dragIcon = "none", dragName, dropHint;
    int                   dropLit = 0;
    // a pin's right-click menu's submenu (board 1b)
    std::vector<MenuItemSample> fly;
    int                   flyOf = -1, flySel = -1;
    std::string           hintText = sspin::kHintText;
    std::string           tip, tipWhat, tipKey, tipClick;
    std::string           standText, standTip; // the Stand up / Stop flying pill ("" hidden)
    bool                  standOff = false;
    std::vector<MenuItemSample> menuRows = {{"Reply to"}, {"View profile"}, {"Send instant message"},
        {"Call", "", false, false, true}, {"Offer teleport"}, {"Share"}, {"Pay"}, {"Add friend"},
        {"Block"}, {"More actions", "", false, false, false, true}};
    std::vector<LabPin> pins = kDefaultPins;
    bool browsing=false, menuMarks=false;
    std::vector<LabMainRow> menuLeft;
    std::vector<LabMainCol> menuCols;
    std::string menuNote;
    std::string menuTitle = "Example Friend", menuMore;
    bool menuBack = false;
    int menuSelected = 0;
    ChatModel             chat;
    PeopleModel           people;
    InvModel              inv;
    Rml::DataModelHandle  bar, palette, toolsModel, chatModel, peopleModel, invModel, menuModel;
};
Model gModel;
const auto gDefaultMenuRows = gModel.menuRows;
std::vector<ToolCell> gDefaultTools; // the bottom bar's four, as first built
std::vector<Tab> gSampleTabs;
std::vector<Line> gSampleMessages;
std::vector<sspeople::Row> gSamplePeople;


void noop(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {}

// The docking overlay's model (ssnewuiwindow.cpp's DockView, task 17a).
struct LabDock
{
    bool snap = false, fl = false, fr = false, fb = false, ghost = false, hint = false, noRoom = false;
    int  sx = 0, sy = 0, sw = 0, sh = 0, gx = 0, gy = 0, gw = 0, gh = 0, hx = 0, hy = 0;
    std::string text;
    Rml::DataModelHandle handle;
};
LabDock gDock;


void bindLabPlace(Rml::DataModelConstructor& b); // task 22 (below)

void bindModels(Rml::Context* context)
{
    Model& m = gModel;
    if (auto b = context->CreateDataModel("bar"))
    {
        b.RegisterArray<std::vector<std::string>>(); b.RegisterArray<std::vector<int>>();
        b.Bind("navOpen", &m.navOpen); b.Bind("navMode", &m.navMode); b.Bind("navSelected", &m.navSelected);
        b.Bind("navLabels", &m.navLabels); b.Bind("navEnabled", &m.navEnabled); b.Bind("navLine", &m.navLine);
        for (const char* e : { "quickAction", "home", "navigation", "navClose", "navPick" }) b.BindEventCallback(e,noop);
        if (auto p = b.RegisterStruct<LabPin>())
        {
            p.RegisterMember("id", &LabPin::id);
            p.RegisterMember("label", &LabPin::label);
            p.RegisterMember("icon", &LabPin::icon);
            p.RegisterMember("upload", &LabPin::upload);
            p.RegisterMember("dom", &LabPin::dom);
            p.RegisterMember("lifted", &LabPin::lifted);
            p.RegisterMember("gap", &LabPin::gap);
        }
        b.RegisterArray<std::vector<LabPin>>();
        b.Bind("pins", &m.pins);
        b.Bind("dropLit", &m.dropLit);
        b.Bind("menuTip", &m.menuTip);
        b.Bind("menuOpen", &m.browsing); // the Menu shows: its button is on
        b.BindEventCallback("menu",noop);b.BindEventCallback("pinRun",noop);b.BindEventCallback("pinPress",noop);
        b.Bind("location", &m.location);
        b.Bind("hint", &m.hint);
        b.Bind("key", &m.key);
        b.BindEventCallback("open", noop);
        bindLabPlace(b); // task 22
        m.bar = b.GetModelHandle();
    }
    if (auto k = context->CreateDataModel("dock"))
    {
        LabDock& v = gDock;
        k.Bind("snapOn", &v.snap); k.Bind("snapFl", &v.fl); k.Bind("snapFr", &v.fr); k.Bind("snapFb", &v.fb);
        k.Bind("snapX", &v.sx); k.Bind("snapY", &v.sy); k.Bind("snapW", &v.sw); k.Bind("snapH", &v.sh);
        k.Bind("ghostOn", &v.ghost); k.Bind("ghostX", &v.gx); k.Bind("ghostY", &v.gy); k.Bind("ghostW", &v.gw); k.Bind("ghostH", &v.gh);
        k.Bind("hintOn", &v.hint); k.Bind("hintNo", &v.noRoom); k.Bind("hintX", &v.hx); k.Bind("hintY", &v.hy); k.Bind("hintText", &v.text);
        v.handle = k.GetModelHandle();
    }
    if (auto menu = context->CreateDataModel("smenu"))
    {
        if (auto row = menu.RegisterStruct<MenuItemSample>())
        {
            row.RegisterMember("label", &MenuItemSample::label); row.RegisterMember("hint", &MenuItemSample::hint);
            row.RegisterMember("check", &MenuItemSample::check); row.RegisterMember("on", &MenuItemSample::on);
            row.RegisterMember("off", &MenuItemSample::off); row.RegisterMember("branch", &MenuItemSample::branch);
            row.RegisterMember("sep", &MenuItemSample::sep);
            row.RegisterMember("tick", &MenuItemSample::tick);
            row.RegisterMember("bad", &MenuItemSample::bad);
        }
        menu.RegisterArray<std::vector<MenuItemSample>>();
        menu.Bind("fly", &m.fly);
        menu.Bind("flyOf", &m.flyOf);
        menu.Bind("flySel", &m.flySel);
        for (const char* action : { "flyPick", "flyHover" })
            menu.BindEventCallback(action, noop);
        if (auto row = menu.RegisterStruct<LabMainRow>())
        {
            row.RegisterMember("label", &LabMainRow::label); row.RegisterMember("hint", &LabMainRow::hint);
            row.RegisterMember("id", &LabMainRow::id); row.RegisterMember("tip", &LabMainRow::tip); row.RegisterMember("at", &LabMainRow::at);
            row.RegisterMember("sep", &LabMainRow::sep); row.RegisterMember("grow", &LabMainRow::grow); row.RegisterMember("open", &LabMainRow::open);
            row.RegisterMember("sel", &LabMainRow::sel); row.RegisterMember("check", &LabMainRow::check); row.RegisterMember("on", &LabMainRow::on);
            row.RegisterMember("off", &LabMainRow::off); row.RegisterMember("branch", &LabMainRow::branch); row.RegisterMember("pin", &LabMainRow::pin);
            row.RegisterMember("pinned", &LabMainRow::pinned); row.RegisterMember("gear", &LabMainRow::gear);
            row.RegisterMember("toggle", &LabMainRow::toggle); row.RegisterMember("bad", &LabMainRow::bad);
        }
        menu.RegisterArray<std::vector<LabMainRow>>();
        if (auto col = menu.RegisterStruct<LabMainCol>())
            col.RegisterMember("rows", &LabMainCol::rows);
        menu.RegisterArray<std::vector<LabMainCol>>();
        menu.Bind("browsing",&m.browsing);menu.Bind("left",&m.menuLeft);menu.Bind("cols",&m.menuCols);
        menu.Bind("marks",&m.menuMarks);menu.Bind("note",&m.menuNote);
        for(const char* action:{"pickLeft","pickItem","pin"})menu.BindEventCallback(action,noop);
        menu.Bind("rows", &m.menuRows); menu.Bind("title", &m.menuTitle); menu.Bind("more", &m.menuMore);
        menu.Bind("canBack", &m.menuBack); menu.Bind("selected", &m.menuSelected);
        for (const char* action : {"pick", "hover", "close", "back", "scroll"}) menu.BindEventCallback(action, noop);
        m.menuModel = menu.GetModelHandle();
    }
    if (auto p = context->CreateDataModel("palette"))
    {
        p.Bind("query", &m.query);
        p.Bind("prompt", &m.prompt);
        p.Bind("enterWord", &m.enterWord);
        p.Bind("selected", &m.selected);
        if (auto part = p.RegisterStruct<slcmd::Part>())
        {
            part.RegisterMember("text", &slcmd::Part::text);
            part.RegisterMember("hit", &slcmd::Part::hit);
        }
        p.RegisterArray<std::vector<slcmd::Part>>();
        if (auto r = p.RegisterStruct<Row>())
        {
            r.RegisterMember("kind", &Row::kind);
            r.RegisterMember("label", &Row::label);
            r.RegisterMember("path", &Row::path);
            r.RegisterMember("shortcut", &Row::shortcut);
            r.RegisterMember("check", &Row::check);
            r.RegisterMember("on", &Row::on);
            r.RegisterMember("off", &Row::off);
            r.RegisterMember("parts", &Row::parts);
            r.RegisterMember("pin", &Row::pin);
            r.RegisterMember("toggle", &Row::toggle);
            r.RegisterMember("canPin", &Row::canPin);
        }
        p.RegisterArray<std::vector<Row>>();
        p.Bind("rows", &m.rows);
        p.BindEventCallback("run", noop);
        p.BindEventCallback("close", noop);
        m.palette = p.GetModelHandle();
    }
    if (auto t = context->CreateDataModel("tools"))
    {
        if (auto c = t.RegisterStruct<ToolCell>())
        {
            c.RegisterMember("id", &ToolCell::id);
            c.RegisterMember("icon", &ToolCell::icon);
            c.RegisterMember("name", &ToolCell::name);
            c.RegisterMember("on", &ToolCell::on);
            c.RegisterMember("off", &ToolCell::off);
            c.RegisterMember("lifted", &ToolCell::lifted);
            c.RegisterMember("gap", &ToolCell::gap);
        }
        t.RegisterArray<std::vector<ToolCell>>();
        if (auto v = t.RegisterStruct<LabBar>())
        {
            v.RegisterMember("pins", &LabBar::pins);
            v.RegisterMember("bar", &LabBar::bar);
            v.RegisterMember("tab", &LabBar::tab);
            v.RegisterMember("grip", &LabBar::grip);
            v.RegisterMember("peek", &LabBar::peek);
            v.RegisterMember("names", &LabBar::names);
            v.RegisterMember("more", &LabBar::more);
            v.RegisterMember("add", &LabBar::add);
            // the Add slot's place, kept while the bar is out (sspin::addKept); SL_LAB_ADD_GROWS=1: as before, only while shown
            v.RegisterMember("kept", std::getenv("SL_LAB_ADD_GROWS") ? &LabBar::add : &LabBar::bar);
            v.RegisterMember("style", &LabBar::style);
            v.RegisterMember("lifted", &LabBar::lifted);
            v.RegisterMember("lit", &LabBar::lit);
            v.RegisterMember("ghost", &LabBar::ghost);
        }
        t.Bind("lb", &m.lb);
        t.Bind("bb", &m.bb);
        t.Bind("rb", &m.rb);
        t.Bind("hint", &m.pinHint);
        t.Bind("hintText", &m.hintText);
        t.Bind("tip", &m.tip);
        t.Bind("tipWhat", &m.tipWhat);
        t.Bind("tipKey", &m.tipKey);
        t.Bind("tipClick", &m.tipClick);
        t.Bind("standText", &m.standText);
        t.Bind("standOff", &m.standOff);
        t.Bind("standTip", &m.standTip);
        t.Bind("drag", &m.drag);
        t.Bind("dragIcon", &m.dragIcon);
        t.Bind("dragName", &m.dragName);
        t.Bind("dropHint", &m.dropHint);
        for (const char* e : { "run", "press", "keep", "fold", "hideHint", "stand", "more", "add" })
            t.BindEventCallback(e, noop);
        m.toolsModel = t.GetModelHandle();
    }
    if (auto c = context->CreateDataModel("chat"))
    {
        ChatModel& x = m.chat;
        c.Bind("title", &x.title); c.Bind("wstatus", &x.wstatus);
        c.Bind("active", &x.active);
        sschat::bind(c, x.v, [](const std::string& name, const ssparts::EvArgs&, Rml::Event& e)
                     { if (name == "pickerWheel") e.StopPropagation(); }); // (the picker's own scrolling, as the viewer)
        ssparts::bindMenu(c, x.wmenu, [](int, int) {});
        ssparts::bindQuestion(c, x.question, [](int) {});
        m.chatModel = c.GetModelHandle();
    }
    if (auto p = context->CreateDataModel("people"))
    {
        PeopleModel& x = m.people;
        p.Bind("title", &x.title);
        p.Bind("wstatus", &x.wstatus);
        p.Bind("active", &x.active);
        sspeople::bind(p, x.v, [](const std::string&, const ssparts::EvArgs&, Rml::Event&) {});
        ssparts::bindMenu(p, x.wmenu, [](int, int) {});
        ssparts::bindQuestion(p, x.question, [](int) {});
        m.peopleModel = p.GetModelHandle();
    }
    if (auto i = context->CreateDataModel("inv"))
    {
        InvModel& x = m.inv;
        i.Bind("title", &x.title);
        i.Bind("wstatus", &x.wstatus);
        i.Bind("active", &x.active);
        ssinv::bind(i, x.v, [](const std::string&, const ssparts::EvArgs&, Rml::Event&) {});
        ssparts::bindMenu(i, x.wmenu, [](int, int) {});
        ssparts::bindQuestion(i, x.question, [](int) {});
        m.invModel = i.GetModelHandle();
    }

    m.rows = { { "Window", "Snapshot", "Window", "Ctrl+Shift+S" },
               { "Menu", "Snapshot to disk", "World > Photo & Video", "Ctrl+`" },
               { "Setting", "Snapshot quality", "Preferences > Graphics", "" },
               { "Panel", "Snapshot", "Preferences > Privacy", "" },
               { "Window", "360 Snapshot", "Window", "" },
               { "Menu", "Show snapshot frame", "World > Photo & Video", "", true, true, false },
               { "Develop", "Snapshot render test", "Develop > Render Tests", "", false, false, true },
               { "Search", "Search settings for \"snap\"", "Preferences", "" } };
    m.tools.clear(); // One model per render context; density variants must not append duplicates.
    // The bottom pin bar's four defaults (decision 2, board 1b), named as the bar names them.
    const char* const pinNames[] = { "Speak", "Inventory", "Appearance", "Snapshot" };
    const sspin::Pins defaults   = sspin::defaults();
    for (size_t i = 0; i < defaults.at(sspin::Edge::Bottom).ids.size(); ++i)
    {
        const std::string command = sspin::commandName(defaults.at(sspin::Edge::Bottom).ids[i]);
        m.tools.push_back({ "tool-1-" + std::to_string(i), std::string("llimage(") + ssicons::forCommand(command.c_str()) + " solid)",
                            pinNames[i], false, false });
    }
    gDefaultTools = m.tools;

    // Sample people and lines (invented names; never real sessions).
    sschat::View& c = m.chat.v;
    c.peer = "Nearby chat"; c.hint = "Say something nearby"; c.older = true; // (the lab's sample, as its own model had it)
    c.olderText = "12 earlier - scroll up"; c.findOlderText = "Search older messages";
    c.tabs = { { "Nearby chat", 0, false }, { "Ada Lovelace", 2, true }, { "Builders' Guild", 14, true } };
    gSampleTabs = c.tabs;
    c.msgs = { labLine("Glyph test: ", "ᴀʟᴛ ꜱᴏᴜɴᴅ · Ā Ɔ ǅ Ȣ Ⱡ ⱥ Ḁ Ꞩ · Ελληνικά · Кириллица · 日本語 中文 한국어 · العربية עברית · ┌─┐ ∑ √ ∞ ≠ · 👩🏽‍💻 👨‍👩‍👧‍👦", "13:57", false, false, false, false),
               labLine("", "You are now in Sunshine Bay.", "13:58", true, false, false, false),
               labLine("Ada Lovelace: ", "Is anyone coming to the build meeting?", "14:02", false, false, false, false),
               labLine("Brook Hollow: ", "On my way, two minutes.", "14:03", false, false, false, false),
               labLine("Cedar Winslow", " waves at everyone", "14:04", false, false, true, false),
               labLine("Cedar Winslow: ", "The sandbox resets at 15:00, so save your work before then. Anything left out gets returned.", "14:05", false, false, false, false),
               labLine("Test Resident: ", "Thanks for the reminder!", "14:06", false, false, false, true) };
    for (auto& line : c.msgs) { line.rich=SSNewUIKit::escapeText(line.text); line.displaySender=line.from; }
    gSampleMessages = c.msgs;
    PeopleModel& p = m.people;
    for (int i = 0; i < sspeople::kViews; ++i)
        p.v.views.push_back(sspeople::viewName(i)); // (the viewer's words)
    const char* names[] = { "Ada Lovelace", "Brook Hollow", "Cedar Winslow", "Dakota Reed", "Ember Night", "Fern Gully", "Gale Storm" };
    p.v.rows.resize(48);
    for (int i = 0; i < 7; ++i)
    {
        sspeople::Row& r  = p.v.rows[size_t(i)];
        r.used   = true;
        r.name   = names[i];
        r.online = i < 4;
        r.sub    = r.online ? "online" : "";
        r.selected = i == 1;
        r.friendFlag = true; r.offline = !r.online;
    }
    gSamplePeople = p.v.rows;
    p.menu = { { "IM", true },  { "Profile", true }, { "Offer teleport", true }, { "Request teleport", true }, { "Call", false },
               { "Pay", true }, { "Show on map", true }, { "Share", true }, { "Invite to group", true }, { "Remove friend", true },
               { "Block", true } };
    InvModel& v = m.inv;
    const struct
    {
        const char *label, *icon, *twist;
        int         indent;
        bool        selected, worn;
    } inv[] = { { "Animations", "Inv_FolderClosed", "closed", 0, false, false },
                { "Clothing", "Inv_FolderOpen", "open", 0, false, false },
                { "Summer dress", "Inv_Clothing", "", 14, true, true },
                { "Rain coat", "Inv_Clothing", "", 14, false, false },
                { "Landmarks", "Inv_FolderClosed", "closed", 0, false, false },
                { "Notecards", "Inv_FolderClosed", "closed", 0, false, false },
                { "Objects", "Inv_FolderOpen", "open", 0, false, false },
                { "Garden bench", "Inv_Object", "", 14, false, false },
                { "Welcome notecard", "Inv_Notecard", "", 14, false, false },
                { "Sunset texture", "Inv_Texture", "", 14, false, false },
                { "Library", "Inv_FolderClosed", "closed", 0, false, false } };
    v.v.views.assign(std::begin(ssinv::kViewNames), std::end(ssinv::kViewNames)); // (the viewer's words)
    v.v.status = "11 rows";
    v.v.emptyText.clear();
    v.v.scroll.count = 11;
    v.v.hasSel = true; // (a row is selected: the More button is live, as the viewer sets it)
    v.v.rows.resize(60);
    for (size_t i = 0; i < sizeof(inv) / sizeof(inv[0]); ++i)
    {
        ssinv::Row& r = v.v.rows[i];
        r = invRow(inv[i].label, inv[i].icon, inv[i].twist, inv[i].indent, inv[i].selected, inv[i].worn);
        r.worn_   = inv[i].worn ? "worn" : "";
        r.wornTip = inv[i].worn ? "Worn as Shirt" : "";
        if (i == 7) r.noCopy = r.noTransfer = true;
    }
}

void dirtyAll()
{
    if (gModel.tabAuto)
        gModel.tab = !gModel.open;
    // the bottom bar from the scenes' flags (SSNewUITools publishes it)
    LabBar& b = gModel.bb;
    b.pins    = gModel.tools;
    b.bar     = gModel.open;
    b.tab     = gModel.tab;
    b.grip    = gModel.grip;
    b.peek    = gModel.peek;
    b.names   = gModel.names;
    b.more    = gModel.bottomMore;
    b.add     = gModel.bottomAdd;
    b.style   = gModel.bottomStyle;
    int n = 0; // the top bar's pins' element ids (ssnewui.cpp refreshPinsView)
    for (LabPin& p : gModel.pins)
        p.dom = p.gap ? std::string("pingap") : "pin-" + std::to_string(n++);
    for (Rml::DataModelHandle* h : { &gModel.bar, &gModel.palette, &gModel.toolsModel, &gModel.chatModel, &gModel.peopleModel, &gModel.invModel, &gModel.menuModel })
        if (*h)
            h->DirtyAllVariables();
}

// ---- task 22: the place field (board 1c) as ssnewuiplace.cpp binds it into the bar's model ----------
struct LabPlacePart
{
    std::string text;
    bool        hit = false;
};
struct LabPlaceRow
{
    int                       kind = 0;
    std::string               label, icon, path;
    std::vector<LabPlacePart> parts;
};
struct LabPlace
{
    bool                     open = false, menuOpen = false;
    std::string              text, starTip = "Add this place to your favourites";
    std::vector<LabPlaceRow> rows;
    std::vector<std::string> menuRows;
    int                      sel = -1, star = 1;
    std::string              placeFieldL = "0dp", placeFieldT = "0dp", placeFieldW = "0dp", placePopL = "0dp", placePopW = "0dp",
                             placePopT = "0dp", placePopB = "auto", placeMenuL = "0dp", placeMenuT = "0dp";
};
LabPlace gPlaceLab;
void bindLabPlace(Rml::DataModelConstructor& b)
{
    if (auto p = b.RegisterStruct<LabPlacePart>())
    {
        p.RegisterMember("text", &LabPlacePart::text);
        p.RegisterMember("hit", &LabPlacePart::hit);
    }
    b.RegisterArray<std::vector<LabPlacePart>>();
    if (auto r = b.RegisterStruct<LabPlaceRow>())
    {
        r.RegisterMember("kind", &LabPlaceRow::kind);
        r.RegisterMember("label", &LabPlaceRow::label);
        r.RegisterMember("icon", &LabPlaceRow::icon);
        r.RegisterMember("path", &LabPlaceRow::path);
        r.RegisterMember("parts", &LabPlaceRow::parts);
    }
    b.RegisterArray<std::vector<LabPlaceRow>>();
    LabPlace& v = gPlaceLab;
    b.Bind("placeOpen", &v.open); b.Bind("placeText", &v.text); b.Bind("placeRows", &v.rows); b.Bind("placeSel", &v.sel);
    b.Bind("placeStar", &v.star); b.Bind("placeStarTip", &v.starTip); b.Bind("placeMenuOpen", &v.menuOpen); b.Bind("placeMenuRows", &v.menuRows);
    b.Bind("placeFieldL", &v.placeFieldL); b.Bind("placeFieldT", &v.placeFieldT); b.Bind("placeFieldW", &v.placeFieldW);
    b.Bind("placePopL", &v.placePopL); b.Bind("placePopW", &v.placePopW); b.Bind("placePopT", &v.placePopT); b.Bind("placePopB", &v.placePopB);
    b.Bind("placeMenuL", &v.placeMenuL); b.Bind("placeMenuT", &v.placeMenuT);
    for (const char* e : { "placeChip", "placePick", "placeClose", "placeStarClick", "placeMenuPick", "placeMenuClose" })
        b.BindEventCallback(e, noop);
}
// ---- end task 22 ------------------------------------------------------------------------------------

std::string themedDoc(const char* rml, bool light)
{
    return SSNewUIKit::themed(rml, SSNewUIKit::tokens(light ? SSNewUIKit::Theme::Light : SSNewUIKit::Theme::Dark, true));
}

// Chat's document as the framework loads it (decision 26: its parts in its model).
std::string chatDoc(bool light)
{
    std::string rml = SSNewUIWindowDocs::kChatRml;
    ssparts::withWindowParts(rml, "chat");
    return themedDoc(rml.c_str(), light);
}

// Inventory's document as the framework loads it (decision 26: its parts in its model).
std::string inventoryDoc(bool light)
{
    std::string rml = SSNewUIWindowDocs::kInventoryRml;
    ssparts::withWindowParts(rml, "inv");
    return themedDoc(rml.c_str(), light);
}

// People's document as the framework loads it (decision 26: its parts, the menu and a question's card, in its model).
std::string peopleDoc(bool light)
{
    std::string rml = SSNewUIWindowDocs::kPeopleRml;
    ssparts::withWindowParts(rml, "people");
    return themedDoc(rml.c_str(), light);
}

} // namespace

// The top bar placed as SSNewUI places it (ssnewui.cpp fitBar, SSNewUIStatus::sync): its pills at
// `topDp`, measured as wide as each part would be with nothing given way, through ssbar::fit, and the
// fit applied (the field, the place name, the pins' names; the status area on the line or under it).
// A few passes: each measures the last one's layout, as the viewer's frames do.
ssbar::Fit labPlaceTopBar(Rml::Context* context, const std::vector<Rml::ElementDocument*>& docs, float topDp)
{
    Rml::Element *wrap = nullptr, *left = nullptr, *name = nullptr, *field = nullptr, *stats = nullptr, *statwrap = nullptr;
    for (Rml::ElementDocument* d : docs)
    {
        wrap     = wrap ? wrap : d->GetElementById("barwrap");
        left     = left ? left : d->GetElementById("left");
        name     = name ? name : d->GetElementById("placeName");
        field    = field ? field : d->GetElementById("command");
        stats    = stats ? stats : d->GetElementById("stats");
        statwrap = statwrap ? statwrap : d->GetElementById("statwrap");
    }
    ssbar::Fit  f;
    const float density = context->GetDensityIndependentPixelRatio();
    if (wrap)
        wrap->SetProperty(Rml::PropertyId::Top, Rml::Property(topDp, Rml::Unit::DP));
    if (!left || !name || !field || density <= 0.f)
        return f;
    bool names = true;
    // the status parts that fold, in the viewer's order (ssnewuistatus.cpp kFolds), as last laid out
    static const char* const kFoldIds[ssbar::kParts] = { "st-bw", "st-net", "st-parcel", "st-gestures", "st-camera",
                                                         "st-presets", "st-media", "st-volume", "st-fps" };
    float foldW[ssbar::kParts] = {};
    int   hidden = 0;
    if (stats)
        labStatusFold(-1);
    for (int pass = 0; pass < 6; ++pass)
    {
        context->Update();
        ssbar::Bar b;
        b.windowW        = float(context->GetDimensions().x) / density;
        const auto textW = [name, density](const std::string& t) { return float(Rml::ElementUtilities::GetStringWidth(name, t)) / density; };
        b.placeText      = textW(gModel.location);
        for (const LabPin& p : gModel.pins)
            if (!p.icon.empty())
                b.leftSaved += textW(p.label) + 6.f;
        b.left  = (left->GetOffsetWidth() - name->GetOffsetWidth()) / density + b.placeText + (names ? 0.f : b.leftSaved);
        b.right = stats ? stats->GetOffsetWidth() / density : 0.f;
        for (int i = 0; i < ssbar::kParts && stats; ++i)
        {
            Rml::Element* part = nullptr;
            for (Rml::ElementDocument* d : docs)
                part = part ? part : d->GetElementById(kFoldIds[i]);
            if (part && part->IsVisible() && part->GetOffsetWidth() > 0.f)
                foldW[i] = part->GetOffsetWidth() / density;
            else if (i < hidden) // folded: display: none by its data-if
                b.right += foldW[i];
            b.parts[i] = foldW[i];
        }
        f       = ssbar::fit(b);
        names   = f.pinNames;
        if (std::getenv("SL_LAB_TOPBAR_TRACE"))
            std::printf("topbar pass %d: W %.1f left %.1f right %.1f parts %.0f %.0f %.0f %.0f %.0f %.0f %.0f %.0f %.0f -> hidden %d below %d icon %d names %d\n",
                        pass, b.windowW, b.left, b.right, b.parts[0], b.parts[1], b.parts[2], b.parts[3], b.parts[4], b.parts[5], b.parts[6],
                        b.parts[7], b.parts[8], f.partsHidden, f.statusBelow, f.fieldIcon, f.pinNames);
        if (stats && f.partsHidden != hidden)
        {
            hidden = f.partsHidden;
            labStatusFold(hidden);
        }
        field->SetProperty(Rml::PropertyId::Left, Rml::Property(f.fieldX, Rml::Unit::DP));
        field->SetProperty(Rml::PropertyId::Width, Rml::Property(f.fieldW, Rml::Unit::DP));
        field->SetClass("iconic", f.fieldIcon);
        left->SetClass("nonames", !f.pinNames);
        if (f.placeW < b.placeText - 0.5f)
            name->SetProperty(Rml::PropertyId::MaxWidth, Rml::Property(f.placeW, Rml::Unit::DP));
        else
            name->RemoveProperty(Rml::PropertyId::MaxWidth);
        if (statwrap)
            statwrap->SetProperty(Rml::PropertyId::Top, Rml::Property(f.statusBelow ? topDp + ssbar::kBarH + 4.f : topDp, Rml::Unit::DP));
    }
    context->Update();
    return f;
}

// ---- task 22: board 1c's three steps, the rows from ssplace with the board's places, placed as
// ssnewuiplace.cpp place() does (the field from the chip to the left pill's end, the list under the pill)
void labPlaceField(Rml::Context* context, const std::vector<Rml::ElementDocument*>& docs, int step)
{
    using ssplace::Place;
    const std::string sep = " \xe2\x80\xba ";
    const std::vector<Place> favs = { { "Mossgate Market", "Favourites", "f1" }, { "Harbour Lights Club", "Favourites", "f2" },
                                      { "Owlmere Library", "Favourites", "f3" }, { "Lanternfall Quay", "Favourites", "f4" } };
    const std::vector<Place> lms = { { "Mossgate Ferry", "Landmarks" + sep + "Travel", "l1" },
                                     { "Mosswood Chapel", "Landmarks" + sep + "2019" + sep + "Weddings", "l2" } };
    const std::vector<Place> visited = { { gModel.location, "Teleport history", "0", true }, { "Saltmeadow Stables", "Teleport history", "1" },
                                         { "Mossgate Ferry", "Teleport history", "2" }, { "Quillhaven Gallery", "Teleport history", "3" },
                                         { "Mossbank Commons", "Teleport history", "4" } };
    const std::vector<Place> regions = { { "Mossbank", "Region", "Mossbank" } };
    std::vector<ssplace::Row> rows;
    LabPlace& v = gPlaceLab;
    v.open = true;
    if (step == 0)
    {
        v.text = gModel.location;
        rows   = ssplace::emptyList(favs, visited, false);
        v.sel  = -1;
    }
    else if (step == 1)
    {
        v.text = "moss";
        rows   = ssplace::typedList(v.text, favs, lms, visited, regions);
        v.sel  = ssplace::initialHighlight(rows, true);
    }
    else
    {
        v.text = "secondlife://Mossbank/128/96/24";
        ssplace::Slurl at;
        ssplace::parseSlurl(v.text, at);
        rows  = ssplace::slurlList(at, "Starfall Isle");
        v.sel = 0;
    }
    static const char* const kIcons[] = { "none", "llimage(NewUI_StarFilled_Icon solid)", "llimage(NewUI_Place_Icon solid)",
                                          "llimage(NewUI_Recent_Icon solid)", "llimage(NewUI_Region_Icon solid)",
                                          "llimage(NewUI_Search_Icon solid)", "llimage(NewUI_ArrowRight_Icon solid)",
                                          "llimage(NewUI_ChevronDown_Icon solid)" };
    v.rows.clear();
    for (const ssplace::Row& r : rows)
    {
        LabPlaceRow lr;
        lr.kind  = int(r.kind);
        lr.label = r.label;
        lr.icon  = kIcons[lr.kind];
        lr.path  = r.path;
        for (const slcmd::Part& p : r.parts)
            lr.parts.push_back({ p.text, p.hit });
        v.rows.push_back(std::move(lr));
    }
    const float dp = context->GetDensityIndependentPixelRatio();
    for (int pass = 0; pass < 2; ++pass)
    {
        gModel.bar.DirtyAllVariables();
        context->Update();
        Rml::Element *chip = nullptr, *pill = nullptr;
        for (Rml::ElementDocument* d : docs)
        {
            chip = chip ? chip : d->GetElementById("place");
            pill = pill ? pill : d->GetElementById("left");
        }
        if (!chip || !pill || dp <= 0.f)
            return;
        const float pillL = pill->GetAbsoluteLeft() / dp, pillT = pill->GetAbsoluteTop() / dp;
        const float pillW = pill->GetOffsetWidth() / dp, pillH = pill->GetOffsetHeight() / dp;
        const float rootW = float(context->GetDimensions().x) / dp;
        const int   fl    = int(chip->GetAbsoluteLeft() / dp + 0.5f);
        const int   ft    = int(pillT + (pillH - 22.f) * 0.5f + 0.5f);
        const int   fw    = std::max(60, int(pillL + pillW - 3.f - float(fl) + 0.5f));
        const int   pw    = int(std::min(std::max(pillW, 320.f), std::max(200.f, rootW - 8.f)) + 0.5f);
        const int   pl    = int(std::clamp(pillL, 4.f, std::max(4.f, rootW - float(pw) - 4.f)) + 0.5f);
        const int   pt    = int(pillT + pillH + 4.f + 0.5f);
        v.placeFieldL = std::to_string(fl) + "dp";
        v.placeFieldT = std::to_string(ft) + "dp";
        v.placeFieldW = std::to_string(fw) + "dp";
        v.placePopL   = std::to_string(pl) + "dp";
        v.placePopW   = std::to_string(pw) + "dp";
        v.placePopT   = std::to_string(pt) + "dp";
        v.placePopB   = "auto";
    }
    gModel.bar.DirtyAllVariables();
    context->Update();
    for (Rml::ElementDocument* d : docs)
        if (auto* input = dynamic_cast<Rml::ElementFormControlInput*>(d->GetElementById("address")))
        {
            input->SetValue(v.text);
            input->Focus();
            const int length = int(Rml::StringUtilities::LengthUTF8(v.text));
            input->SetSelectionRange(step == 0 ? 0 : length, length); // the name selected on open; the caret after typing
        }
    context->Update();
}
// ---- end task 22 ------------------------------------------------------------------------------------

// The classic Upload menu (menu_viewer.xml's <menu name="Upload">, read from this source tree) as
// ssmenu items, as ssnewui.cpp refreshNavigation reads them from the live menu: every item and
// separator in its order, its label with the fee its Upload.CalculateCosts callback fills in (L$10
// here), all shown and enabled. `separatorAfter` >= 0 adds a separator after that item (the line's
// render; the classic menu has none today).
std::vector<ssmenu::TreeItem> labClassicUploadMenu(int separatorAfter)
{
    const std::filesystem::path file = std::filesystem::path(__FILE__).parent_path() / "../newview/skins/default/xui/en/menu_viewer.xml";
    std::ifstream               in(file);
    const std::string           xml((std::istreambuf_iterator<char>(in)), {});
    if (xml.empty())
        throw std::runtime_error("the upload list: cannot read " + file.string());
    const auto attr = [](const std::string& tag, const char* key)
    {
        const std::string k = std::string(" ") + key + "=\"";
        size_t            at = tag.find(k); // (`tag` with its newlines made spaces)
        if (at == std::string::npos)
            return std::string();
        at += k.size();
        std::string v = tag.substr(at, tag.find('"', at) - at);
        for (const auto& [from, to] : { std::pair<const char*, const char*>{ "&amp;", "&" }, { "&lt;", "<" }, { "&gt;", ">" }, { "&quot;", "\"" } })
            for (size_t f; (f = v.find(from)) != std::string::npos;)
                v.replace(f, std::strlen(from), to);
        return v;
    };
    std::vector<ssmenu::TreeItem> items;
    int                           depth = -1; // inside the Upload menu: its nesting depth
    for (size_t at = xml.find('<'); at != std::string::npos; at = xml.find('<', at + 1))
    {
        if (xml.compare(at, 4, "<!--") == 0)
        {
            at = xml.find("-->", at);
            if (at == std::string::npos)
                break;
            continue;
        }
        const size_t      end = xml.find('>', at);
        const std::string tag = xml.substr(at, end - at + 1);
        // the tag's word, with any whitespace (a newline in the file) normalised to one space
        std::string word;
        for (size_t i = 1; i < tag.size() && !std::isspace(static_cast<unsigned char>(tag[i])) && tag[i] != '>' && tag[i] != '/'; ++i)
            word += tag[i];
        std::string flat = tag;
        for (char& ch : flat)
            if (std::isspace(static_cast<unsigned char>(ch)))
                ch = ' ';
        if (depth < 0)
        {
            if (word == "menu" && attr(flat, "name") == "Upload")
                depth = 0;
            continue;
        }
        if (tag.compare(0, 7, "</menu>") == 0)
        {
            if (depth-- == 0)
                break;
            continue;
        }
        if (word == "menu")
        {
            ++depth;
            continue;
        }
        if (depth != 0)
            continue;
        ssmenu::TreeItem t;
        if (word == "menu_item_separator")
            t.type = ssmenu::TreeItem::Type::Separator;
        else if (word == "menu_item_call" || word == "menu_item_check")
            t.type = word == "menu_item_call" ? ssmenu::TreeItem::Type::Call : ssmenu::TreeItem::Type::Check;
        else
            continue;
        t.name  = attr(flat, "name");
        t.label = attr(flat, "label");
        for (size_t f; (f = t.label.find("[COST]")) != std::string::npos;)
            t.label.replace(f, 6, "10");
        items.push_back(std::move(t));
        if (separatorAfter >= 0 && items.size() == size_t(separatorAfter) + 1)
        {
            ssmenu::TreeItem line;
            line.type = ssmenu::TreeItem::Type::Separator;
            items.push_back(std::move(line));
        }
    }
    if (items.empty())
        throw std::runtime_error("the upload list: no <menu name=\"Upload\"> items in " + file.string());
    return items;
}

// Board 13: the upload list under the Upload pin, its rows the viewer's (ssbar::uploadRows over the
// classic Upload menu, labClassicUploadMenu), as ssnewui.cpp openNavigation places it.
void labTopBarUploadList(Rml::Context* context, const std::vector<Rml::ElementDocument*>& docs, bool open, int separatorAfter)
{
    gModel.navOpen     = open;
    gModel.navMode     = 3;
    gModel.navSelected = -1;
    gModel.navLabels.clear();
    gModel.navEnabled.clear();
    gModel.navLine.clear();
    for (const ssbar::UploadRow& row : ssbar::uploadRows(labClassicUploadMenu(separatorAfter)))
    {
        gModel.navLabels.push_back(row.label);
        gModel.navEnabled.push_back(row.enabled ? 1 : 0);
        gModel.navLine.push_back(row.line ? 1 : 0);
    }
    gModel.bar.DirtyAllVariables();
    context->Update();
    const float density = context->GetDensityIndependentPixelRatio();
    for (Rml::ElementDocument* d : docs)
    {
        Rml::Element* pop = d->GetElementById("navpop");
        Rml::Element* pin = nullptr;
        for (size_t i = 0; i < gModel.pins.size(); ++i)
            if (gModel.pins[i].upload)
                pin = d->GetElementById("pin-" + std::to_string(i));
        if (!pop || !pin || density <= 0.f)
            continue;
        pop->SetProperty(Rml::PropertyId::Left, Rml::Property(int(pin->GetAbsoluteLeft() / density - 15.f), Rml::Unit::DP));
        pop->SetProperty(Rml::PropertyId::Top, Rml::Property(4.f + ssbar::kBarH + 4.f, Rml::Unit::DP));
    }
    context->Update();
}

// The Menu (board 3) as ssnewuimenus.cpp publishes it: the left column from a menu bar (the classic
// menu_viewer.xml's top-level menus; RLVa, Advanced, Develop shown or not), the open menu's items
// from its tree (menu_viewer.xml's World, Me), laid out through ssmenu, placed under the top bar's
// left pill as SSNewUI::toggleMenu places it. `variant`: 0 board 3 (World open, Mini-map pointed
// at), 1 Status bar open, 2 the keyboard in Me's second column with Advanced and Develop shown.
void labMenuBoard3(Rml::Context* context, const std::vector<Rml::ElementDocument*>& docs, int variant)
{
    using T = ssmenu::TreeItem::Type;
    struct Top
    {
        const char* name;
        bool        shown;
    };
    const Top bar[] = { { "Me", true }, { "Avatar", true }, { "Communicate", true }, { "World", true }, { "Combat", true }, { "Build", true },
                        { "Help", true }, { "RLVa", false }, { "Advanced", variant == 2 }, { "Develop", variant == 2 }, { "Admin", false } };
    std::vector<bool> shown;
    for (const Top& t : bar)
        shown.push_back(t.shown);
    const int open = variant == 1 ? -2 : variant == 2 ? 0 : 3; // -2: Status bar (variant 3: World, a submenu page)
    gModel.menuLeft.clear();
    const auto left = ssmenu::leftColumn(shown, true);
    for (size_t i = 0; i < left.size(); ++i)
    {
        const ssmenu::Left k = left[i].kind;
        LabMainRow r;
        r.at     = int(i);
        r.sep    = k == ssmenu::Left::Line;
        r.grow   = k == ssmenu::Left::Space;
        r.gear   = k == ssmenu::Left::Settings;
        r.branch = ssmenu::opens(k);
        r.toggle = k == ssmenu::Left::AutoHide;
        r.on     = r.toggle;
        r.bad    = k == ssmenu::Left::Reset;
        r.label  = k == ssmenu::Left::Menu ? bar[left[i].menu].name : k == ssmenu::Left::Settings ? "Settings" : k == ssmenu::Left::Windows ? "Windows"
                 : k == ssmenu::Left::StatusBar ? "Status bar" : k == ssmenu::Left::AutoHide ? "Auto-hide bars" : k == ssmenu::Left::Reset ? "Reset the layout"
                 : k == ssmenu::Left::Classic ? "Use the classic interface" : "";
        r.hint   = r.gear ? ssbar::keycap("Ctrl+P") : std::string();
        r.open   = (k == ssmenu::Left::Menu && left[i].menu == open) || (open == -2 && k == ssmenu::Left::StatusBar);
        gModel.menuLeft.push_back(std::move(r));
    }
    // The open pane's items.
    std::vector<ssmenu::ItemRow> items;
    if (variant == 3)
    {
        // in-game round 1: a submenu page (World > Performance Tools), its title row with the way back
        const std::vector<ssmenu::TreeItem> perf = {
            { T::Check, "Performance", "Improve Graphics Speed...", "" }, { T::Call, "Lag Meter", "Lag Meter...", "" },
            { T::Check, "Statistics Bar", "Statistics Bar", "Ctrl+Shift+1" }, { T::Call, "Scene Load Statistics", "Scene Load Statistics...", "" },
            { T::Check, "Show avatar complexity", "Show avatar complexity information", "" } };
        items = ssmenu::itemRows(perf, "/World/Performance Tools");
    }
    else if (open == 3)
    {
        const std::vector<ssmenu::TreeItem> world = {
            { T::Call, "Resync Animations", "Resync Animations", "Ctrl+S" }, { T::Separator, "", "", "" },
            { T::Call, "Create Landmark Here", "Landmark This Place", "" }, { T::Call, "Destinations", "Destinations...", "" },
            { T::Check, "World Map", "World map", "Ctrl+M" }, { T::Check, "Mini-Map", "Mini-map", "Ctrl+Shift+M" },
            { T::Call, "sound_explorer_menu_item", "Sound Explorer", "" }, { T::Call, "sound_emitter_blacklist", "Sound Emitter Blacklist", "" },
            { T::Call, "animation_explorer_menu_item", "Animation Explorer", "" }, { T::Call, "Events", "Events", "Ctrl+E" },
            { T::Check, "Region Tracker", "Region Tracker...", "" }, { T::Check, "Search", "Search...", "Ctrl+F" }, { T::Separator, "", "", "" },
            { T::Call, "Teleport Home", "Teleport home", "Ctrl+Shift+H" }, { T::Call, "Set Home to Here", "Set home to here", "" },
            { T::Separator, "", "", "" }, { T::Call, "Take Snapshot", "Snapshot", "Ctrl+Shift+S" },
            { T::Call, "Capture 360", "360 snapshot", "Ctrl+Alt+Shift+S" }, { T::Check, "Video Studio", "Video Studio", "Ctrl+Shift+V" },
            { T::Check, "Instant Replay", "Instant Replay...", "" }, { T::Call, "Save Replay", "Save Replay", "Alt+F10" },
            { T::Check, "Freeze World", "Freeze World", "Ctrl+Shift+F" }, { T::Branch, "Zoom menu", "Zoom level", "" }, { T::Separator, "", "", "" },
            { T::Call, "Place Profile", "Place profile", "" }, { T::Call, "About Land", "About land", "" },
            { T::Call, "RegionEstate", "Region / Estate", "Alt+R" }, { T::Call, "Linden Home", "My Linden Home...", "", false },
            { T::Call, "My Land", "My land holdings...", "" }, { T::Call, "Buy Land", "Buy this land", "" }, { T::Separator, "", "", "" },
            { T::Branch, "LandShow", "Show", "" }, { T::Check, "Performance", "Improve graphics speed...", "" },
            { T::Check, "Fullscreen", "Fullscreen", "F11" }, { T::Separator, "", "", "" }, { T::Branch, "Environment", "Environment", "" },
            { T::Call, "weather_menu_item", "Weather...", "" } };
        items = ssmenu::itemRows(world, "/World");
    }
    else if (open == 0)
    {
        const std::vector<ssmenu::TreeItem> me = {
            { T::Call, "Profile", "Profile...", "" }, { T::Check, "Inventory", "Inventory...", "Ctrl+I" },
            { T::Call, "NewInventoryWindow", "New Inventory Window", "Ctrl+Shift+I", false }, { T::Check, "Places", "Places...", "Alt+L" },
            { T::Check, "Teleport History", "Teleport History...", "Alt+H" }, { T::Call, "Picks", "Picks...", "" },
            { T::Call, "Experiences", "Experiences...", "" }, { T::Separator, "", "", "" }, { T::Check, "music_ticker_check", "Music Ticker...", "" },
            { T::Separator, "", "", "" }, { T::Call, "Camera Controls", "Camera Controls...", "Ctrl+K" },
            { T::Call, "Camera Recorder", "Camera Recorder...", "" }, { T::Check, "Orthographic View", "Orthographic View", "" },
            { T::Call, "VR Recenter", "Recenter VR View", "Alt+Shift+V" }, { T::Check, "VR UI Wall", "Show UI Wall in VR", "" },
            { T::Call, "Import from Another Viewer", "Import from Another Viewer...", "" },
            { T::Call, "Set Up Like Old Viewer", "Set up Slipstream like my old viewer...", "" },
            { T::Call, "Quick Preferences", "Quick Preferences...", "" }, { T::Call, "Photo Studio", "Photo Studio...", "F1" },
            { T::Check, "Effects Enabled", "Effects (ReShade FX)", "" }, { T::Branch, "Depth of Field", "Depth of Field", "" },
            { T::Call, "Notifications", "Notifications...", "Alt+Shift+N" }, { T::Separator, "", "", "" }, { T::Check, "Away", "Away", "" },
            { T::Check, "Do Not Disturb", "Do Not Disturb", "" }, { T::Separator, "", "", "" }, { T::Call, "Buy and Sell L$", "Buy L$...", "" },
            { T::Call, "Marketplace", "Marketplace...", "" }, { T::Check, "transaction_log", "Transaction Log...", "" },
            { T::Call, "MarketplaceListings", "Marketplace listings...", "" }, { T::Call, "Manage My Account", "Account dashboard...", "" },
            { T::Check, "Poser", "Pose Studio", "" }, { T::Check, "Classic Poser", "Classic Poser", "" },
            { T::Check, "Pose Creator", "Pose Creator (animations)", "" }, { T::Separator, "", "", "" },
            { T::Call, "Preferences", "Preferences...", "Ctrl+P" }, { T::Call, "Toolbars", "Toolbar buttons...", "" },
            { T::Call, "Hide UI", "Hide all controls", "Ctrl+Shift+U" }, { T::Check, "Show HUD Attachments", "Show HUD Attachments", "Alt+Shift+H", true, true, true },
            { T::Check, "Show Hover Text", "Show Hover Text", "", true, true, true }, { T::Separator, "", "", "" },
            { T::Call, "Quit", "Exit Slipstream", "Ctrl+Q" } };
        items = ssmenu::itemRows(me, "/Me");
        items[4].off = true; // a greyed row (Picks while offline, say)
    }
    else
    {
        const char* parts[][2] = { { "UINewStatusBar", "Show the status bar" }, { "UINewStatusParcel", "Parcel (rating, restrictions)" },
                                   { "UINewStatusNet", "Ping and packet loss" }, { "ShowNetStats", "Bandwidth" }, { "UINewStatusBalance", "L$ balance" },
                                   { "UINewStatusPresets", "Graphics and camera presets" }, { "GestureSetsShowStatusBarIcon", "Gesture sets" },
                                   { "UINewStatusMedia", "Media" }, { "UINewStatusVolume", "Volume" }, { "ShowStatusBarFPS", "Frame rate" },
                                   { "UINewStatusTime", "Time" }, { "UINewShowUsernames", "Append (username) to display names" } };
        for (const auto& p : parts)
        {
            ssmenu::ItemRow r;
            r.label = p[1];
            r.id    = std::string("newui:status:") + p[0];
            r.check = true;
            r.on    = std::string(p[0]) != "UINewStatusParcel" && std::string(p[0]) != "UINewStatusNet" && std::string(p[0]) != "ShowNetStats" &&
                   std::string(p[0]) != "UINewShowUsernames";
            items.push_back(std::move(r));
        }
    }
    // Columns as publishMain lays them out.
    const float density = context->GetDensityIndependentPixelRatio();
    const float rootW = float(context->GetDimensions().x) / density, rootH = float(context->GetDimensions().y) / density;
    Rml::Element* pill = docs[0]->GetElementById("left");
    const int atLeft = pill ? std::max(4, int(pill->GetAbsoluteLeft() / density) + 4) : 8;
    const int atEdge = pill ? int((pill->GetAbsoluteTop() + pill->GetOffsetHeight()) / density) + 3 : 34;
    const int rows   = ssmenu::columnRows(int(items.size()), ssmenu::leftHeightDp(left), int(rootH) - atEdge - 4 - 14);
    const auto lay   = ssmenu::layout(std::vector<bool>(items.size(), false), rows);
    const int shownC = ssmenu::shownColumns(int(rootW));
    const int sel    = variant == 2 ? 20 : -1; // the keyboard on a row of the second column
    const int firstCol = ssmenu::firstColumn(sel >= 0 ? lay.col[size_t(sel)] : -1, 0, shownC, lay.cols);
    gModel.menuCols.assign(size_t(std::max(0, std::min(shownC, lay.cols))), LabMainCol());
    gModel.menuMarks = false;
    for (size_t i = 0; i < items.size(); ++i)
    {
        const int c = lay.col[i] - firstCol;
        if (c < 0 || c >= int(gModel.menuCols.size()))
            continue;
        LabMainRow r;
        r.at     = int(i);
        r.label  = items[i].label;
        r.hint   = ssbar::keycap(items[i].keys);
        r.id     = items[i].id;
        r.check  = items[i].check;
        r.on     = items[i].on;
        r.off    = items[i].off;
        r.branch = items[i].branch;
        r.pin    = !r.branch;
        r.pinned = r.id == "menu:/Me/Preferences";
        r.tip    = r.pinned ? "Unpin from the top bar" : "Pin to the top bar";
        r.sel    = int(i) == sel;
        gModel.menuMarks |= r.on;
        gModel.menuCols[size_t(c)].rows.push_back(std::move(r));
    }
    gModel.menuNote = lay.cols > shownC ? "More to the right: scroll" : "";
    gModel.browsing = true;
    gModel.menuBack = variant == 3;
    gModel.menuTitle = variant == 3 ? "Performance Tools" : "";
    gModel.menuModel.DirtyAllVariables();
    gModel.bar.DirtyVariable("menuOpen");
    Rml::ElementDocument* doc = docs.back(); // the Menu's, drawn last (over the bar and the status area)
    Rml::Element* menu = doc->GetElementById("menu");
    menu->SetClass("browsing", true);
    for (const char* p : { "width", "height", "right", "bottom" })
        menu->SetProperty(p, "auto");
    menu->SetProperty("max-height", "none");
    menu->SetProperty("left", std::to_string(atLeft) + "dp");
    menu->SetProperty("top", std::to_string(atEdge) + "dp");
    context->Update();
    if (variant == 0)
        for (size_t i = 0; i < items.size(); ++i)
            if (items[i].label == "Mini-map")
                if (Rml::Element* row = doc->GetElementById("mi-" + std::to_string(i)))
                {
                    // The pointer on its pin button (board 3).
                    context->ProcessMouseMove(int(row->GetAbsoluteLeft() + row->GetOffsetWidth() * 0.5f), int(row->GetAbsoluteTop() + 4), 0);
                    context->Update();
                    Rml::ElementList pins;
                    row->GetElementsByClassName(pins, "pinb");
                    if (!pins.empty())
                        context->ProcessMouseMove(int(pins[0]->GetAbsoluteLeft() + 6), int(pins[0]->GetAbsoluteTop() + 6), 0);
                }
    context->Update();
}

namespace
{
// The viewer's placement (ssnewui.cpp sync): the top bar at the window's top edge (the classic row
// hidden), the grid near the bottom, the tab on the bottom edge.
void place(Rml::Context* context, const std::vector<Rml::ElementDocument*>& docs)
{
    labPlaceTopBar(context, docs, 4.f);
    for (Rml::ElementDocument* d : docs)
    {
        if (Rml::Element* e = d->GetElementById("toolwrap"))
            e->SetProperty("bottom", "12dp");
        if (Rml::Element* e = d->GetElementById("tabwrap"))
            e->SetProperty("bottom", "0dp");
    }
    (void)context;
}


// Drag and drop (task 11) as SSNewUITools places it (placeDrag): the chip with the pointer on its
// icon's right at its middle, an empty edge's outline (sspin::ghostRect), the merge hint beside a bar.
void labPlaceDrag(Rml::Context* context, const std::vector<Rml::ElementDocument*>& docs, float xDp, float yDp)
{
    context->Update();
    const float density = context->GetDensityIndependentPixelRatio();
    const float w       = float(context->GetDimensions().x) / density;
    for (Rml::ElementDocument* d : docs)
        if (Rml::Element* stats = d->GetElementById("stats"))
        {
            // the status pill lit with the rest of the top bar (SSNewUIStatus::Placement::dropLit)
            stats->SetClass("droplit", gModel.dropLit == 1);
            stats->SetClass("dropon", gModel.dropLit == 2);
        }
    for (Rml::ElementDocument* d : docs)
        if (Rml::Element* chip = d->GetElementById("dragchip"))
        {
            const float cw = chip->GetOffsetWidth() / density;
            chip->SetProperty("left", std::to_string(int(std::lround(std::clamp(xDp - 30.f, 0.f, std::max(0.f, w - cw))))) + "dp");
            chip->SetProperty("top", std::to_string(int(std::lround(yDp - 14.f))) + "dp");
        }
}
void labGhost(Rml::Context* context, const std::vector<Rml::ElementDocument*>& docs, sspin::Edge e, sspin::Style style, float lengthDp, float topDp)
{
    const float density = context->GetDensityIndependentPixelRatio();
    const float w = float(context->GetDimensions().x) / density, h = float(context->GetDimensions().y) / density;
    const sswin::Rect g = sspin::ghostRect(e, style, lengthDp, w, h, topDp, 0.f);
    const char* key = e == sspin::Edge::Left ? "l" : e == sspin::Edge::Right ? "r" : "b";
    for (Rml::ElementDocument* d : docs)
        if (Rml::Element* ghost = d->GetElementById(std::string("ghost-") + key))
        {
            ghost->SetProperty("left", std::to_string(int(std::lround(g.x))) + "dp");
            ghost->SetProperty("top", std::to_string(int(std::lround(g.y))) + "dp");
            ghost->SetProperty("width", std::to_string(int(std::lround(g.w))) + "dp");
            ghost->SetProperty("height", std::to_string(int(std::lround(g.h))) + "dp");
            ghost->SetClass("full", style == sspin::Style::Full);
        }
}
// The hint beside the left bar, level with its centre (placeDrag's side case).
void labDropHint(Rml::Context* context, const std::vector<Rml::ElementDocument*>& docs, const char* barId)
{
    context->Update();
    const float density = context->GetDensityIndependentPixelRatio();
    for (Rml::ElementDocument* d : docs)
        if (Rml::Element* bar = d->GetElementById(barId))
            if (Rml::Element* wrap = d->GetElementById("dropwrap"))
            {
                const float x = (bar->GetAbsoluteLeft() + bar->GetOffsetWidth()) / density + 8.f;
                const float y = (bar->GetAbsoluteTop() + bar->GetOffsetHeight() * 0.5f) / density - sspin::kBarDp * 0.5f;
                wrap->SetProperty("left", std::to_string(int(std::lround(x))) + "dp");
                wrap->SetProperty("top", std::to_string(int(std::lround(y))) + "dp");
            }
}

// A side bar's pins (bar 0 left, 2 right) from the set's icons and their names.
std::vector<ToolCell> labSidePins(int bar, const std::vector<std::pair<const char*, const char*>>& pins)
{
    std::vector<ToolCell> out;
    for (size_t i = 0; i < pins.size(); ++i)
        out.push_back({ "tool-" + std::to_string(bar) + "-" + std::to_string(i), std::string("llimage(") + pins[i].first + " solid)",
                        pins[i].second, false, false });
    return out;
}

float gBottomRowsDp = sspin::kBarDp; // the bottom bar's height as labBottomRows sized it (decision 17)

// A side bar's places a column as SSNewUITools fits them (decision 17, sspin::sideRows): half the
// window's height, no more than the room between the top bar (`topDp`) and the bottom bar.
int labSideRows(Rml::Context* context, float topDp, bool names)
{
    const float rootH = float(context->GetDimensions().y) / context->GetDensityIndependentPixelRatio();
    return sspin::sideRows(rootH, rootH - topDp - sspin::kBarDp - 16.f - 2.f * sspin::kSidePadDp, names);
}

// The side bars and their tabs placed as SSNewUITools places them (sspin::sidePlace): centred along
// the edge under the top bar (`topDp` what it takes), Full width from it to the bottom; past one column
// a grid (decision 17: sspin::sideBox / sideShape, as placeSide sets them).
void placeSides(Rml::Context* context, const std::vector<Rml::ElementDocument*>& docs, float topDp)
{
    context->Update();
    const float density = context->GetDensityIndependentPixelRatio();
    const float rootH   = float(context->GetDimensions().y) / density;
    const bool  bottomFull = gModel.bottomStyle == 1 && gModel.open;
    int         joinDp[2]  = { 0, 0 };
    for (int b : { 0, 2 })
    {
        const LabBar&     bar = b == 0 ? gModel.lb : gModel.rb;
        const char*       k   = b == 0 ? "l" : "r";
        sswin::PullUpView v;
        v.bar  = bar.bar;
        v.tab  = bar.tab;
        v.peek = bar.peek;
        v.grip = bar.grip;
        const sspin::SideBox box = sspin::sideBox(int(bar.pins.size()) + (bar.more ? 1 : 0) + ((std::getenv("SL_LAB_ADD_GROWS") ? bar.add : bar.bar) ? 1 : 0),
                                                  labSideRows(context, topDp, bar.names), bar.names, sspin::Style(bar.style));
        const float len    = box.lengthDp;
        const bool  joined = bottomFull && bar.style == 1;
        if (joined && bar.bar)
            joinDp[b == 0 ? 0 : 1] = box.cols * int(sspin::kSideDp);
        const float under  = bottomFull && !joined ? gBottomRowsDp : joined ? 0.f : sspin::kTabDeepDp;
        const sspin::SidePlace at = sspin::sidePlace(v, sspin::Style(bar.style), rootH, topDp, under, len);
        const sspin::SideShape sh = sspin::sideShape(box, sspin::Style(bar.style), at.barLenDp);
        for (Rml::ElementDocument* d : docs)
        {
            if (Rml::Element* wrap = d->GetElementById(std::string("wrap-") + k))
            {
                wrap->SetProperty(b == 0 ? "left" : "right", std::to_string(int(at.barInsetDp)) + "dp");
                wrap->SetProperty("top", std::to_string(int(at.barTopDp)) + "dp");
            }
            if (Rml::Element* e = d->GetElementById(std::string("bar-") + k))
            {
                if (sh.heightDp > 0.f)
                    e->SetProperty("height", std::to_string(int(std::lround(sh.heightDp))) + "dp");
                else
                    e->RemoveProperty("height");
                e->SetClass("grid", sh.grid);
                if (sh.grid)
                {
                    e->SetProperty("width", std::to_string(int(std::lround(sh.widthDp))) + "dp");
                    e->SetProperty("padding-top", std::to_string(int(std::lround(sh.padDp))) + "dp");
                    e->SetProperty("padding-bottom", std::to_string(int(std::lround(sh.padDp))) + "dp");
                }
                else
                {
                    e->RemoveProperty("width");
                    e->RemoveProperty("padding-top");
                    e->RemoveProperty("padding-bottom");
                }
            }
            if (Rml::Element* tab = d->GetElementById(std::string("tabwrap-") + k))
                tab->SetProperty("top", std::to_string(int(at.tabTopDp)) + "dp");
        }
    }
    for (Rml::ElementDocument* d : docs)
        if (Rml::Element* wrap = d->GetElementById("barwrap"); wrap && d->GetElementById("standwrap"))
        {
            // the bottom bar in Full width beside a Full width side bar: one L (beside its columns)
            wrap->SetProperty("left", std::to_string(joinDp[0]) + "dp");
            wrap->SetProperty("right", std::to_string(joinDp[1]) + "dp");
        }
    context->Update();
}

// The top bar in a style (sspin::Style: 0 Fit, 1 Full width, 2 No background), placed (4 dp from the
// edge, Full width flush with it) and fitted as SSNewUI does.
void labTopStyle(Rml::Context* context, const std::vector<Rml::ElementDocument*>& docs, int style)
{
    for (Rml::ElementDocument* d : docs)
    {
        if (Rml::Element* wrap = d->GetElementById("barwrap"); wrap && d->GetElementById("left"))
        {
            wrap->SetClass("full", style == 1);
            wrap->SetClass("nobg", style == 2);
        }
        if (Rml::Element* stats = d->GetElementById("stats"))
            stats->SetClass("flat", style == 1);
    }
    labPlaceTopBar(context, docs, style == 1 ? 0.f : 4.f);
}

// A pin's right-click menu (board 1b) at `leftDp` / `topDp`, its rows ticked as SSNewUIMenus shows
// showActions' rows, and the submenu of row `flyRow` beside it.
void labPinMenu(Rml::Context* context, const std::vector<Rml::ElementDocument*>& docs, int leftDp, int topDp,
                const std::vector<MenuItemSample>& rows, int flyRow, const std::vector<MenuItemSample>& fly)
{
    gModel.menuRows   = rows;
    gModel.menuTitle  = "";
    gModel.menuSelected = flyRow;
    gModel.fly        = fly;
    gModel.flyOf      = flyRow >= 0 ? 0 : -1;
    gModel.flySel     = -1;
    dirtyAll();
    context->Update();
    for (Rml::ElementDocument* d : docs)
        if (Rml::Element* menu = d->GetElementById("menu"); menu && d->GetElementById("fly"))
        {
            d->Show();
            menu->SetProperty("left", std::to_string(leftDp) + "dp");
            menu->SetProperty("right", "auto");
            menu->SetProperty("top", std::to_string(topDp) + "dp");
            menu->SetProperty("width", "232dp");
            context->Update();
            const float density = context->GetDensityIndependentPixelRatio();
            // the fly row's place among the rows (lines are not rows)
            int index = -1;
            for (int i = 0, k = 0; i < int(rows.size()); ++i)
                if (!rows[size_t(i)].sep)
                {
                    if (i == flyRow)
                        index = i;
                    ++k;
                }
            Rml::Element* row = index >= 0 ? d->GetElementById("mrow-" + std::to_string(index)) : nullptr;
            if (Rml::Element* f = d->GetElementById("fly"); f && row)
            {
                f->SetProperty("left", std::to_string(int((menu->GetAbsoluteLeft() + menu->GetOffsetWidth()) / density + 2.f)) + "dp");
                f->SetProperty("top", std::to_string(int(row->GetAbsoluteTop() / density - 7.f)) + "dp");
                f->SetProperty("width", "200dp");
            }
        }
    context->Update();
}

// A window placed as the framework places it (ssnewuiwindow.cpp apply): the body is the window.
void placeWindow(Rml::ElementDocument* d, int x, int y, int w, int h, bool active)
{
    d->SetClass("window", true);
    d->SetClass("active", active);
    d->SetProperty("left", std::to_string(x) + "dp");
    d->SetProperty("top", std::to_string(y) + "dp");
    d->SetProperty("width", std::to_string(w) + "dp");
    d->SetProperty("height", std::to_string(h) + "dp");
}

// The tip over tool `cell`, placed as SSNewUITools places it.
void placeTip(Rml::Context* context, const std::vector<Rml::ElementDocument*>& docs, int cell)
{
    context->Update();
    for (Rml::ElementDocument* d : docs)
    {
        Rml::Element* el   = d->GetElementById("tool-1-" + std::to_string(cell));
        Rml::Element* wrap = d->GetElementById("tipwrap");
        if (!el || !wrap)
            continue;
        const float density = context->GetDensityIndependentPixelRatio();
        const float rootW = float(context->GetDimensions().x) / density, rootH = float(context->GetDimensions().y) / density;
        const float cx   = (el->GetAbsoluteLeft() + el->GetOffsetWidth() * 0.5f) / density;
        // above the bar's edge, not over its other pins
        Rml::Element* grid = d->GetElementById("bar");
        const float top  = (grid ? grid->GetAbsoluteTop() : el->GetAbsoluteTop()) / density;
        const float left = std::clamp(cx - 150.f, 8.f, std::max(8.f, rootW - 308.f));
        wrap->SetProperty("left", std::to_string(int(left)) + "dp");
        wrap->SetProperty("bottom", std::to_string(int(rootH - top + 8.f)) + "dp");
    }
}

// The bar, its tab, the hint and the Stand up / Stop flying pill placed as SSNewUITools places them
// (sspin::place / standBelow / hintBottomDp): the bar 4 dp above the edge (16 while peeking), the tab
// flush with it, the pill and the hint 8 dp above what is below them.
// The bottom bar as SSNewUITools fits and sizes it (decision 17, the design owner 2026-11-29;
// sspin::bottomFit / bottomBox, publish and sizeBottomRows): `pins` (icon, name), names while the named
// row fits in half the window's width (each name's width as the bar's font sets it), then icons in rows;
// "more" past three rows. `stripDp` the Full width strip (the window less the side bars it meets).
void labBottomRows(Rml::Context* c, const std::vector<Rml::ElementDocument*>& docs, const std::vector<std::pair<const char*, const char*>>& pins,
                   bool add, float stripDp = -1.f)
{
    const float density = c->GetDensityIndependentPixelRatio();
    const float rootW   = float(c->GetDimensions().x) / density;
    const sspin::Style style = sspin::Style(gModel.bottomStyle);
    Rml::Element* bar = nullptr;
    for (Rml::ElementDocument* d : docs)
        if (Rml::Element* e = d->GetElementById("bar"); e && d->GetElementById("bar-l"))
            bar = e;
    std::vector<float> named;
    for (const auto& pin : pins)
        named.push_back(bar ? 43.f + float(Rml::ElementUtilities::GetStringWidth(bar, Rml::String(pin.second))) / density : 0.f);
    const sspin::BottomFit f = sspin::bottomFit(int(pins.size()), named, 64.f, rootW, true, style);
    gModel.tools.clear();
    for (int i = 0; i < f.shown; ++i)
        gModel.tools.push_back({ "tool-1-" + std::to_string(i), std::string("llimage(") + pins[size_t(i)].first + " solid)", pins[size_t(i)].second,
                                 false, false });
    gModel.names      = f.names;
    gModel.bottomMore = f.more;
    gModel.bottomAdd  = add;
    const sspin::BottomBox b = sspin::bottomBox(f.shown + (f.more ? 1 : 0) + ((std::getenv("SL_LAB_ADD_GROWS") ? add : true) ? 1 : 0) /* the Add slot's place, kept (sspin::addKept) */, f.perRow, f.names, style, stripDp < 0.f ? rootW : stripDp);
    gBottomRowsDp = b.heightDp;
    if (bar)
    {
        bar->SetClass("rows", b.icons);
        const int w = b.widthDp > 0.f ? int(std::lround(b.widthDp + sspin::kGridSlackDp)) : 0;
        if (b.icons && w > 0)
            bar->SetProperty("width", std::to_string(w) + "dp");
        else
            bar->RemoveProperty("width");
        if (b.icons)
            bar->SetProperty("height", std::to_string(int(std::lround(b.heightDp))) + "dp");
        else
            bar->RemoveProperty("height");
        if (b.icons && style == sspin::Style::Full)
        {
            bar->SetProperty("padding-left", std::to_string(int(b.padLeftDp)) + "dp");
            bar->SetProperty("padding-right", std::to_string(std::max(0, int(b.padLeftDp) - int(sspin::kGridSlackDp))) + "dp");
        }
        else
        {
            bar->RemoveProperty("padding-left");
            bar->RemoveProperty("padding-right");
        }
    }
}
void placeStand(Rml::Context* context, const std::vector<Rml::ElementDocument*>& docs)
{
    sswin::PullUpView v;
    v.bar  = gModel.open;
    v.tab  = gModel.tab;
    v.grip = gModel.grip;
    v.peek = gModel.peek;
    const sspin::Place    at    = sspin::place(v, 0.f, sspin::Style(gModel.bottomStyle), gBottomRowsDp);
    const ssstand::Below  below = sspin::standBelow(v, true, 0.f, gBottomRowsDp);
    for (Rml::ElementDocument* d : docs)
    {
        auto put = [d](const char* id, float bottom)
        {
            if (Rml::Element* wrap = d->GetElementById(id))
                wrap->SetProperty(Rml::PropertyId::Bottom, Rml::Property(bottom, Rml::Unit::DP));
        };
        if (!d->GetElementById("standwrap"))
            continue;
        put("barwrap", at.barBottomDp);
        put("tabwrap", at.tabBottomDp);
        put("standwrap", ssstand::pillBottomDp(ssstand::edgeDp(below)));
        put("hintwrap", sspin::hintBottomDp(below, !gModel.standText.empty()));
    }
    context->Update();
}

void resetState()
{
    gBottomRowsDp = sspin::kBarDp;
    Model& m = gModel;
    // Every scene/theme/density starts from the same sample. Card and Nearby
    // fixtures must not leak into later light-theme chat/People renders.
    gPlaceLab = LabPlace(); // task 22: the place field closed
    m.prompt=slcmd::addPrompt(0);m.enterWord="open"; // (in-game round 2)
    m.browsing=false;m.pins=kDefaultPins;m.location="Starfall Isle \xc2\xb7 Tower Loft";m.menuLeft.clear();m.menuCols.clear();m.menuMarks=false;m.menuNote.clear();
    m.chat.v.tabs = gSampleTabs;
    m.chat.v.msgs = gSampleMessages;
    m.chat.v.older = true;
    m.chat.v.peer="Nearby chat"; m.chat.v.hint="Say something nearby";
    m.menuRows=gDefaultMenuRows; m.menuTitle="Example Friend";
    m.people.v.rows = gSamplePeople;
    m.people.v.filter.clear();
    m.people.v.filterHint = "Filter friends";
    m.open    = true;
    m.tabAuto = true;
    m.tab = m.grip = m.peek = m.pinHint = false;
    m.names   = true;
    m.bottomMore = m.bottomAdd = false;
    m.bottomStyle = 0;
    m.lb = m.rb = LabBar();
    m.bb.lit = m.bb.ghost = 0;
    m.bb.lifted = false;
    m.drag = false;
    m.dragIcon = "none";
    m.dragName.clear();
    m.dropHint.clear();
    m.dropLit = 0;
    m.fly.clear();
    m.flyOf = m.flySel = -1;
    m.tip = m.tipWhat = m.tipKey = m.tipClick = "";
    m.standText.clear();
    m.standTip.clear();
    m.standOff = false;
    if (!gDefaultTools.empty())
        m.tools = gDefaultTools; // a scene may have moved one
    for (ToolCell& t : m.tools)
        t.on = t.off = false;
    m.tools[1].on = true; // Inventory open
    m.selected     = 0;
    m.chat.active = true;
    m.chat.v.current = 0;
    m.chat.v.suggestRows.clear();
    m.chat.v.line.clear();
    m.people.active = m.inv.active = false;
    m.people.wmenu    = ssparts::MenuView();
    m.people.question = ssparts::QuestionView();
    m.people.menu = { { "IM", true }, { "Profile", true }, { "Offer teleport", true }, { "Request teleport", true }, { "Call", false },
                      { "Pay", true }, { "Show on map", true }, { "Share", true }, { "Invite to group", true }, { "Remove friend", true }, { "Block", true } };

    m.people.v.view=0; m.chat.v.grouped=false; m.navOpen=false;
    m.chat.v.colWide = false; m.chat.v.colW = 47.f; m.chat.v.contactsOn = m.chat.v.tipOn = m.chat.v.tipFriend = m.chat.v.emojiOpen = false;
    m.chat.v.findOn = m.chat.v.findOlderOn = m.chat.v.findLoading = false; m.chat.v.findQuery.clear(); m.chat.v.findLabel.clear();
    m.chat.v.krows.clear(); m.chat.v.emojis.clear(); m.chat.v.hint = "Message nearby"; m.chat.v.stamps = true; m.chat.title = "Conversations";
}

// Window scene geometry in dp for a window `W` x `H` dp: chat bottom left, people top left,
// inventory top right (the framework's defaults).
struct Places
{
    int w, h;
};
Places screenDp(Rml::Context* c)
{
    const float d = c->GetDensityIndependentPixelRatio();
    return { int(float(c->GetDimensions().x) / d), int(float(c->GetDimensions().y) / d) };
}

// A docked panel's state classes and its edge tab, as ssnewuiwindow.cpp's loadDocument() / apply() set
// them (tasks 17a, 17b), placed at `r` (collapsed: its edge tab's pointer area).
void labDockState(Rml::ElementDocument* doc, const sswin::Screen& area, sswin::Spot spot, const sswin::Rect& r, bool stretched, bool collapsed,
                  bool active)
{
    placeWindow(doc, int(r.x), int(r.y), int(r.w), int(r.h), active);
    const sswin::Flush f = sswin::flush(area, r);
    doc->SetClass("docked", true);
    doc->SetClass("edge-l", f.left);
    doc->SetClass("edge-r", f.right);
    doc->SetClass("edge-b", f.bottom);
    const unsigned free = collapsed ? 0u : sswin::freeEdges(spot), corner = collapsed ? 0u : sswin::gripCorner(spot, stretched),
                   inner = collapsed ? 0u : sswin::innerEdge(spot);
    doc->SetClass("wf-l", (free & sswin::kEdgeLeft) != 0);
    doc->SetClass("wf-r", (free & sswin::kEdgeRight) != 0);
    doc->SetClass("wf-t", (free & sswin::kEdgeTop) != 0);
    doc->SetClass("wf-b", (free & sswin::kEdgeBottom) != 0);
    doc->SetClass("wc-br", corner == (sswin::kEdgeRight | sswin::kEdgeBottom));
    doc->SetClass("wc-bl", corner == (sswin::kEdgeLeft | sswin::kEdgeBottom));
    doc->SetClass("wfold-l", inner == sswin::kEdgeLeft);
    doc->SetClass("wfold-r", inner == sswin::kEdgeRight);
    doc->SetClass("wcollapsed", collapsed);
    Rml::Element* t = doc->GetElementById("wtab");
    if (!t)
        if ((t = doc->AppendChild(doc->CreateElement("div"))))
        {
            t->SetId("wtab");
            t->SetClassNames("wtab edgetab side");
            t->SetInnerRML("<div class=\"etface\"><div class=\"etgrip\"></div></div>");
        }
    if (t)
    {
        t->SetClass("left", collapsed && sswin::leftSide(spot));
        t->SetClass("right", collapsed && !sswin::leftSide(spot));
    }
}
} // namespace

void labRegisterImageDecorator(const std::string& icons)
{
    ssnewui::registerNativeImageDecorators();
    // Relative to the working directory: RmlUi resolves a decorator's image against the document
    // and drops a leading '/'.
    std::error_code ec;
    const std::filesystem::path rel = std::filesystem::relative(icons, std::filesystem::current_path(ec), ec);
    gIcons = ec || rel.empty() ? icons : rel.string();
    ssrmlui::registerSessionDecorator<LabImageInstancer>("llimage"); // per RmlUi session (ssrmluisession.h)
}

// ---- #703 task 20: the person card and menu (ssnewuipersondocs.h; the model ssnewuiperson.cpp binds) ----
namespace
{
struct PActRow
{
    std::string label;
    bool        on = true, accent = false;
};
struct PMenuRow
{
    std::string label;
    bool        on = true, sep = false, sub = false, bad = false;
    bool        check = false, checked = false, note = false, open = false;
};
struct PPermRow
{
    std::string label;
    bool        on = false;
};
struct LabPerson
{
    bool        cardOn = false, menuOn = false, subOn = false, hidden = false, hasMore = true, picOn = false, friendMark = false, perms = false,
                wideOn = true;
    int         dot = 0;
    std::string name, cap, initials, pic = "none", wide, moreTip = "More", friendTip = "Friend", friendship = "Friendship", allow;
    std::vector<PActRow>  face;
    std::vector<PMenuRow> items, subItems;
    std::vector<PPermRow> permRows;
    Rml::DataModelHandle  handle;
};
LabPerson gPerson;

// #703 The stream (decision 6.6): the model ssnewuistream.cpp binds, over the boards' lines.
struct LabStreamLine : SSChatRow // (ssnewuichatrow.h: the rows the stream and camera mode's chat line show)
{
};
struct LabStream
{
    std::vector<LabStreamLine> lines;
    bool                       grip = false;
    std::string                pill, gripTip = "Drag to move";
    // the line (Enter with the Chat panel closed)
    bool        lineOpen = false;
    std::string lineText, lineTo, linePlaceholder = "Message nearby", lineEnterKey = "Enter", lineEscKey = "Esc",
                lineSendWord = "send", lineCloseWord = "close", lineTabKey = "Tab", lineTabWord;
    Rml::DataModelHandle       handle;
};
LabStream gStream;

void bindStreamModel(Rml::Context* context)
{
    auto m = context->CreateDataModel("stream");
    if (!m)
        return;
    ssRegisterChatRow<LabStreamLine>(m);
    LabStream& x = gStream;
    m.Bind("lines", &x.lines);
    m.Bind("grip", &x.grip);
    m.Bind("pill", &x.pill);
    m.Bind("gripTip", &x.gripTip);
    m.Bind("lineOpen", &x.lineOpen);
    m.Bind("lineText", &x.lineText);
    m.Bind("lineTo", &x.lineTo);
    m.Bind("linePlaceholder", &x.linePlaceholder);
    m.Bind("lineEnterKey", &x.lineEnterKey);
    m.Bind("lineEscKey", &x.lineEscKey);
    m.Bind("lineSendWord", &x.lineSendWord);
    m.Bind("lineCloseWord", &x.lineCloseWord);
    m.Bind("lineTabKey", &x.lineTabKey);
    m.Bind("lineTabWord", &x.lineTabWord);
    for (const char* e : { "open", "openPill", "chatwho", "grip", "gripClick", "lineFocus" })
        m.BindEventCallback(e, [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {});
    x.handle = m.GetModelHandle();
}

// The stream's place as ssnewuistream.cpp sets it (ssstream::Spot on #stream).
void placeStream(Rml::ElementDocument* d, const ssstream::Spot& p)
{
    if (Rml::Element* wrap = d->GetElementById("stream"))
    {
        wrap->SetProperty(p.right ? "right" : "left", std::to_string(int(std::lround(p.x))) + "dp");
        wrap->SetProperty(p.right ? "left" : "right", "auto");
        wrap->SetProperty(p.top ? "top" : "bottom", std::to_string(int(std::lround(p.y))) + "dp");
        wrap->SetProperty(p.top ? "bottom" : "top", "auto");
        wrap->SetClass("r", p.right);
    }
}

void bindPersonModel(Rml::Context* context)
{
    auto m = context->CreateDataModel("person");
    if (!m)
        return;
    if (auto a = m.RegisterStruct<PActRow>())
    {
        a.RegisterMember("label", &PActRow::label);
        a.RegisterMember("on", &PActRow::on);
        a.RegisterMember("accent", &PActRow::accent);
    }
    m.RegisterArray<std::vector<PActRow>>();
    if (auto r = m.RegisterStruct<PMenuRow>())
    {
        r.RegisterMember("label", &PMenuRow::label);
        r.RegisterMember("on", &PMenuRow::on);
        r.RegisterMember("sep", &PMenuRow::sep);
        r.RegisterMember("sub", &PMenuRow::sub);
        r.RegisterMember("bad", &PMenuRow::bad);
        r.RegisterMember("check", &PMenuRow::check);
        r.RegisterMember("checked", &PMenuRow::checked);
        r.RegisterMember("note", &PMenuRow::note);
        r.RegisterMember("open", &PMenuRow::open);
    }
    m.RegisterArray<std::vector<PMenuRow>>();
    if (auto p = m.RegisterStruct<PPermRow>())
    {
        p.RegisterMember("label", &PPermRow::label);
        p.RegisterMember("on", &PPermRow::on);
    }
    m.RegisterArray<std::vector<PPermRow>>();
    LabPerson& x = gPerson;
    m.Bind("cardOn", &x.cardOn); m.Bind("menuOn", &x.menuOn); m.Bind("subOn", &x.subOn); m.Bind("hidden", &x.hidden);
    m.Bind("hasMore", &x.hasMore); m.Bind("picOn", &x.picOn); m.Bind("friendMark", &x.friendMark); m.Bind("perms", &x.perms);
    m.Bind("dot", &x.dot); m.Bind("name", &x.name); m.Bind("cap", &x.cap); m.Bind("initials", &x.initials); m.Bind("pic", &x.pic);
    m.Bind("wide", &x.wide); m.Bind("wideOn", &x.wideOn); m.Bind("moreTip", &x.moreTip); m.Bind("friendTip", &x.friendTip); m.Bind("friendship", &x.friendship);
    m.Bind("allow", &x.allow); m.Bind("face", &x.face); m.Bind("items", &x.items); m.Bind("subItems", &x.subItems);
    m.Bind("permRows", &x.permRows);
    for (const char* e : { "act", "widen", "nameClick", "perm", "permDouble", "more", "pick", "point", "subPick" })
        m.BindEventCallback(e, [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {});
    x.handle = m.GetModelHandle();
}

// Board 8's Pip Larkspur (not a friend) and board 9's Wren Halloway (a friend, online): the rows as
// ssperson gives them (ssnewuipersoncard.h), the labels as strings.xml has them.
void labPersonSample(bool friendOf)
{
    LabPerson& x = gPerson;
    const Rml::DataModelHandle handle = x.handle;
    x                                 = LabPerson();
    x.handle                          = handle;
    x.name       = friendOf ? "Wren Halloway" : "Pip Larkspur";
    x.initials   = friendOf ? "WH" : "PL";
    x.cap        = friendOf ? "wren.halloway \xc2\xb7 3 m away" : "pip.larkspur \xc2\xb7 8 m away";
    x.friendMark = friendOf;
    x.dot        = friendOf ? 1 : 0;
    x.cardOn     = true;
    x.face       = { { "Message", true, true }, { "Profile" }, { "Offer teleport" }, { "Pay" } };
    x.wide       = friendOf ? "" : "Add friend";
    x.perms      = friendOf;
    x.permRows   = { { "Can see when I'm online", true }, { "Can find me on the map", true }, { "Can edit my objects", false } };
    x.allow      = "They let you see them online and on the map";
}

// #703 Profile (board 9b): the controller's own model (ssnewuiprofileview.h), filled from a sample through
// the page's rules (ssnewuiprofilepage.h), as ssnewuiprofile.cpp fills it.
struct LabProfile
{
    ssprofile::View      v;
    std::string          title = "Profile", wstatus;
    bool                 active = true;
    ssparts::MenuView    wmenu;    // decision 26: the window's menu (Copy, more, a picture's, the text's)
    ssparts::QuestionView question; // ... and a question asked in it (Discard, unsaved changes)
    Rml::DataModelHandle handle;
};
LabProfile gProfile;

// Profile's document as the framework loads it (decision 26: its parts in its model).
std::string profileDoc(bool light)
{
    std::string rml = SSNewUIProfileDocs::kProfileRml;
    ssparts::withWindowParts(rml, "profile");
    return themedDoc(rml.c_str(), light);
}

void bindProfileModel(Rml::Context* context)
{
    auto m = context->CreateDataModel("profile");
    if (!m)
        return;
    m.Bind("title", &gProfile.title); m.Bind("wstatus", &gProfile.wstatus);
    m.Bind("active", &gProfile.active);
    ssprofile::bind(m, gProfile.v, [](const std::string&, const ssparts::EvArgs&, Rml::Event&) {});
    ssparts::bindMenu(m, gProfile.wmenu, [](int, int) {});
    ssparts::bindQuestion(m, gProfile.question, [](int) {});
    gProfile.handle = m.GetModelHandle();
}

// Wren Halloway's page (theirs: a friend who lets you find them) or Moss Tinker's (yours).
void labProfileSample(bool own, bool preview)
{
    ssprofile::View& v = gProfile.v;
    v = ssprofile::View();
    gProfile.wmenu    = ssparts::MenuView();
    gProfile.question = ssparts::QuestionView();
    for (ssprofile::Tab t : ssprofile::tabs(own, !own)) // (Wren is a friend: her page has Permissions)
        v.tabs.push_back(ssprofile::tabLabel(t));
    for (const char* w : ssprofile::kWantLabels)
        v.wantChips.push_back({ w, false });
    for (const char* w : ssprofile::kSkillLabels)
        v.skillChips.push_back({ w, false });
    v.loading = false;
    v.page    = int(ssprofile::page(own, preview));
    ssprofile::Facts f;
    f.self = own; f.preview = preview; f.friendOf = !own; f.findsThem = true;
    f.canMessage = f.canOfferTeleport = f.canPay = f.canMap = f.canBlock = f.canFriend = true;
    for (const ssprofile::Item& i : ssprofile::face(f))
        v.face.push_back({ ssprofile::actLabel(i.act), i.on, i.accent });
    v.hasMore = !ssprofile::more(f).empty();
    v.perms   = ssprofile::friendship(f); // a friend's Friendship switches (Wren lets you see her online and find her)
    if (v.perms)
    {
        v.permRows = { { "Can see when I'm online", true }, { "Can find me on the map", true }, { "Can edit my objects", false } };
        v.allow    = "They let you see them online and on the map";
    }
    const ssprofile::Date now{ 2026, 11, 24 };
    if (!own)
    {
        v.name = "Wren Halloway"; v.user = "wren.halloway"; v.initials = "WH"; v.friendMark = true; v.dot = 1;
        v.born = ssprofile::bornLine({ 2009, 3, 14 }, now, false);
        v.partner = "Juniper Vale"; v.partnerFriend = true; v.partnerId = "1";
        v.bio = "Builder of small lofts and lantern paths. Usually around Starfall Isle in the evenings, so say hi if you see me.\n"
                "I take commissions for cosy interiors. Message me rather than sending a notecard; notecards get lost.";
        for (const std::string& c : ssprofile::interestChips(0x3, "Photography", 0x8, ""))
            v.chips.push_back({ c, false });
        v.languages = "English, Dutch";
        v.groups = { { "Starfall Isle Residents", "1", "SI" }, { "Lantern Walkers", "2", "LW" }, { "Moss Guild", "3", "MG" }, { "Builders' Bench", "4", "BB" } };
        v.aboutGroups.assign(v.groups.begin(), v.groups.begin() + ssprofile::kAboutGroups);
        v.showAll = ssprofile::showAllGroups(v.groups.size());
    }
    else
    {
        v.name = "Moss Tinker"; v.user = "moss.tinker"; v.initials = "MT";
        v.born = ssprofile::bornLine({ 2012, 6, 2 }, now, false);
        ssprofile::Values saved;
        saved.about = "Sculptor of small things.";
        saved.showInSearch = true; saved.wantMask = 0x1; saved.languages = "English";
        ssprofile::Values edited = saved;
        edited.about = "Sculptor of small things. Ask me about the garden";
        v.eAbout = edited.about; v.eLanguages = edited.languages; v.showInSearch = edited.showInSearch; v.interestsOn = true;
        v.wantChips[0].on = true;
        const std::vector<ssprofile::Field> c = ssprofile::changed(saved, edited);
        v.footOn = ssprofile::footerShown(c, ssprofile::page(true, preview)); v.footText = ssprofile::footerText(c);
        v.bio = edited.about;
        v.chips = { { "Build", false } };
        v.languages = edited.languages;
        v.bioEmpty = "You have not written about yourself.";
        // your own groups from your own list: one not listed in your profile (Hidden), one active
        v.groups = { { "Garden Club", "5", "GC" }, { "Moss Guild", "3", "MG" }, { "Night Market", "6", "NM" } };
        v.groups[1].hidden = !preview;
        v.groups[0].active = !preview; // your active group (marked on your own page)
        if (preview)
            v.groups.erase(v.groups.begin() + 1);
        v.aboutGroups.assign(v.groups.begin(), v.groups.begin() + std::min<size_t>(v.groups.size(), ssprofile::kAboutGroups));
        v.showAll = ssprofile::showAllGroups(v.groups.size());
    }
    if (gProfile.handle)
        gProfile.handle.DirtyAllVariables();
}

// The Copy menu under the element `id` (as ssnewuiprofile.cpp's openMenuAt places it: the window's menu, 280 dp).
void labProfileCopyMenu(Rml::Context* c, Rml::ElementDocument* d, const char* id)
{
    c->Update();
    Rml::Element* at = d->GetElementById(id);
    if (!at)
        return;
    std::vector<ssparts::MenuRow> rows;
    for (const ssprofile::CopyRow& cr : ssprofile::copyRows("8b2e41aa-1234-4c5d-9e0f-00000000d317", "wren.halloway", "Wren Halloway",
                                                            "https://my.secondlife.com/wren.halloway"))
    {
        ssparts::MenuRow r;
        r.label = cr.label;
        r.note  = cr.shows;
        r.off   = !cr.on;
        rows.push_back(std::move(r));
    }
    const float r = c->GetDensityIndependentPixelRatio();
    const float x = (at->GetAbsoluteLeft() - d->GetAbsoluteLeft()) / r;
    const float y = (at->GetAbsoluteTop() - d->GetAbsoluteTop() + at->GetOffsetHeight()) / r + 4.f;
    ssparts::menuViewOf(rows, x, y, d->GetOffsetWidth() / r, d->GetOffsetHeight() / r, gProfile.wmenu, 32.f, 280.f);
    gProfile.v.menuKind = 1;
    gProfile.handle.DirtyAllVariables();
}

// #703 Group (boards 25 and 25b): the controller's own model (ssnewuigroupview.h), filled from the boards' samples through
// the window's rules (ssnewuigrouprules.h), as ssnewuigroup.cpp fills it.
struct LabGroup
{
    ssgroupv::View        v;
    std::string           title = "Group", wstatus;
    bool                  active = true;
    ssparts::MenuView     wmenu;
    ssparts::QuestionView question;
    Rml::DataModelHandle  handle;
};
LabGroup gGroup;

std::string groupDoc(bool light)
{
    std::string rml = SSNewUIGroupDocs::kGroupRml;
    ssparts::withWindowParts(rml, "group");
    return themedDoc(rml.c_str(), light);
}

void bindGroupModel(Rml::Context* context)
{
    auto m = context->CreateDataModel("group");
    if (!m)
        return;
    m.Bind("title", &gGroup.title); m.Bind("wstatus", &gGroup.wstatus);
    m.Bind("active", &gGroup.active);
    ssgroupv::bind(m, gGroup.v, [](const std::string&, const ssparts::EvArgs&, Rml::Event&) {});
    ssparts::bindMenu(m, gGroup.wmenu, [](int, int) {});
    ssparts::bindQuestion(m, gGroup.question, [](int) {});
    gGroup.handle = m.GetModelHandle();
}

// Cloudsdale for a member (board 25, left), or Builders' Guild for someone not in it (right); `tab` the page shown.
void labGroupSample(bool member, ssgroup::Tab tab)
{
    ssgroupv::View& v = gGroup.v;
    v = ssgroupv::View{};
    gGroup.wmenu = ssparts::MenuView{};
    v.loading = false;
    ssgroup::Facts f;
    f.member = member;
    f.openEnrollment = true;
    f.acceptNotices = true;
    f.receiveChat = true;
    f.listed = true;
    if (member)
    {
        f.powers = ssgroup::kInvite | ssgroup::kNoticesSend | ssgroup::kNoticesReceive;
        v.name = "Cloudsdale"; v.initials = "CL"; v.founder = "Sky Line"; v.count = "1,284 members";
        v.chips = ssgroup::chips(f, "Cuter Mare");
        v.charter = "Official Cloudsdale pony sim group. Be kind, have fun, and check notices for events every Friday.";
    }
    else
    {
        f.fee = 50;
        f.maturePublish = true;
        v.name = "Builders' Guild"; v.initials = "BG"; v.founder = "Ada Brightwater"; v.count = "342 members";
        v.chips = ssgroup::chips(f, "");
        v.joinShown = true; v.joinOn = ssgroup::joinOffered(f);
        v.joinText = ssgroup::joinText(f.fee); v.joinLabel = ssgroup::joinLabel(f.fee);
        v.charter = "A group for builders who want feedback, collabs and a quiet sandbox. Weekly critique on Sundays.";
    }
    for (const ssgroup::FactRow& r : ssgroup::aboutFacts(f, true))
        v.facts.push_back({ r.label, r.value });
    for (const ssgroup::Item& i : ssgroup::face(f))
        v.face.push_back({ ssgroup::actLabel(i.act), i.on, i.accent });
    for (const ssgroup::Setting& s : ssgroup::settings(f, true))
    {
        ssgroupv::SetRow r;
        r.label = ssgroup::settingLabel(s.kind);
        r.kind  = int(s.kind);
        r.on    = s.on;
        if (s.kind == ssgroup::SettingKind::Title)
            r.value = "Cuter Mare";
        if (s.kind == ssgroup::SettingKind::TagColour)
            r.swatch = "#e0b84a";
        v.settings.push_back(r);
    }
    for (ssgroup::Tab t : ssgroup::tabs(member))
    {
        ssgroupv::TabRow r;
        r.label = ssgroup::tabLabel(t);
        if (t == ssgroup::Tab::Members)
            r.count = "1,284";
        if (t == ssgroup::Tab::Notices)
            r.count = "3";
        v.tabs.push_back(r);
    }
    v.tab = int(tab);
    if (tab == ssgroup::Tab::Members)
    {
        const std::vector<ssgroup::Member> m = { { "Ada Brightwater", "Member", "2026/11/29", false },
                                                 { "Sky Line", "Founder", "Online", true },
                                                 { "Pixel Sprocket", "Member", "2026/10/14", false },
                                                 { "Lumos Blackwood", "Officer \xC2\xB7 Weather Team", "Online", false },
                                                 { "Moonbeam Dusk", "Cuter Mare", "2026/11/02", false } };
        v.canInvite = true;
        v.mFilters = { { ssgroup::filterLabel(ssgroup::MemberFilter::All, 5), true },
                       { ssgroup::filterLabel(ssgroup::MemberFilter::Online, 37), false },
                       { ssgroup::filterLabel(ssgroup::MemberFilter::Owners, 3), false } };
        const ssgroup::Day today{ 2026, 12, 2 };
        float top = 0.f;
        for (size_t i : ssgroup::memberOrder(m, ssgroup::MemberFilter::All, "", "Online"))
        {
            ssgroupv::MemRow r;
            r.name = m[i].name; r.sub = ssgroup::memberSub(m[i]); r.when = ssgroup::memberWhen(m[i].status, "Online", today);
            r.initials = std::string(1, m[i].name[0]) + m[i].name[m[i].name.find(' ') + 1];
            r.online = m[i].status == "Online"; r.used = true; r.top = top; r.id = std::to_string(i);
            r.selected = m[i].name == "Lumos Blackwood";
            top += 36.f;
            v.members.push_back(r);
        }
        v.mScroll.update(int(v.members.size()), 20);
    }
    if (tab == ssgroup::Tab::Notices)
    {
        v.canSend = true;
        ssgroupv::NoticeRow a;
        a.subject = "Friday sky race!"; a.from = "Sky Line"; a.when = ssgroup::noticeWhen(0, "6:12 PM", "Nov 30"); a.id = "1";
        a.attachment = "Race HUD (object)"; a.open = true;
        a.body = "Meet at the cloud ring at 8 PM SLT. Bring wings, leave the lag at home.";
        ssgroupv::NoticeRow b;
        b.subject = "New weather schedule"; b.from = "Lumos Blackwood"; b.when = ssgroup::noticeWhen(1, "", "Dec 1"); b.id = "2";
        ssgroupv::NoticeRow c;
        c.subject = "Welcome, new members"; c.from = "Sky Line"; c.when = ssgroup::noticeWhen(12, "", "Nov 20"); c.id = "3";
        v.notices = { a, b, c };
    }
    if (gGroup.handle)
        gGroup.handle.DirtyAllVariables();
}

// The group's more menu under its button (as ssnewuigroup.cpp opens it: the window's menu).
void labGroupMoreMenu(Rml::Context* c, Rml::ElementDocument* d)
{
    c->Update();
    Rml::Element* at = d->GetElementById("gmore");
    if (!at)
        return;
    ssgroup::Facts f;
    f.member = true;
    f.powers = ssgroup::kInvite;
    std::vector<ssparts::MenuRow> rows;
    for (const ssgroup::Item& i : ssgroup::more(f))
    {
        ssparts::MenuRow r;
        r.label = ssgroup::actLabel(i.act);
        r.off   = !i.on;
        r.sep   = i.groupStart;
        r.bad   = i.bad;
        rows.push_back(std::move(r));
    }
    const float r = c->GetDensityIndependentPixelRatio();
    const float w = 212.f;
    const float x = (at->GetAbsoluteLeft() - d->GetAbsoluteLeft() + at->GetOffsetWidth()) / r - w;
    const float y = (at->GetAbsoluteTop() - d->GetAbsoluteTop() + at->GetOffsetHeight()) / r + 4.f;
    ssparts::menuViewOf(rows, x, y, d->GetOffsetWidth() / r, d->GetOffsetHeight() / r, gGroup.wmenu, 32.f, w);
    gGroup.v.menuKind = 1;
    gGroup.handle.DirtyAllVariables();
}

// #703 Appearance and Edit outfit (decision 22; stage 2 of decision 26): the documents with the window's parts, on a
// lab model binding the names ssnewuioutfits.cpp binds, from a few sample rows.
struct LabOutfits
{
    ssoutfits::View       v; // stage 2b: the viewer's own view structs (ssnewuioutfitsview.h), bound by their bind()
    ssoutfits::EditView   e;
    std::string           title = "Appearance", etitle = "Edit outfit", wstatus;
    bool                  active = true;
    ssparts::MenuView     wmenu, emenu;
    ssparts::QuestionView question, equestion;
    Rml::DataModelHandle  handle, ehandle;
};
LabOutfits gOutfits;

void bindOutfitsModels(Rml::Context* context)
{
    LabOutfits& o    = gOutfits;
    const auto  noop = [](const std::string&, const ssparts::EvArgs&, Rml::Event&) {};
    if (auto m = context->CreateDataModel("outfits"))
    {
        m.Bind("title", &o.title); m.Bind("wstatus", &o.wstatus); m.Bind("active", &o.active);
        ssoutfits::bind(m, o.v, noop);
        ssparts::bindMenu(m, o.wmenu, [](int, int) {});
        ssparts::bindQuestion(m, o.question, [](int) {});
        o.handle = m.GetModelHandle();
    }
    if (auto m = context->CreateDataModel("outfitedit"))
    {
        m.Bind("title", &o.etitle); m.Bind("wstatus", &o.wstatus); m.Bind("active", &o.active);
        ssoutfits::bind(m, o.e, noop);
        ssparts::bindMenu(m, o.emenu, [](int, int) {});
        ssparts::bindQuestion(m, o.equestion, [](int) {});
        o.ehandle = m.GetModelHandle();
    }
}

std::string outfitsDoc(const char* rml, const char* model, bool light)
{
    std::string src = rml;
    ssparts::withWindowParts(src, model);
    return themedDoc(src.c_str(), light);
}

// Sample rows, placed as ssoutfits places them (a group's line 28 dp, a row 22).
void labOutfitsSample()
{
    LabOutfits& o = gOutfits;
    auto rows = [](std::initializer_list<std::pair<const char*, bool>> ls, int sel)
    {
        std::vector<ssoutfits::Row> out;
        float top = 0.f;
        int   i   = 0;
        for (const auto& l : ls)
        {
            ssoutfits::Row r;
            r.label    = l.first;
            r.header   = l.second;
            r.id       = l.second ? "" : std::to_string(i);
            r.top      = top;
            r.used     = true;
            r.selected = i == sel;
            top += l.second ? 28.f : 22.f;
            out.push_back(std::move(r));
            ++i;
        }
        return out;
    };
    o.v = ssoutfits::View();
    o.e = ssoutfits::EditView();
    o.v.filterHint = "Search outfits";
    o.v.emptyText.clear();
    o.v.saveOn  = true;
    o.v.saveTip = "Save into Picnic Day";
    ssoutfits::ListView& list = o.v.list;
    list.rows  = rows({ { "Everyday", false }, { "Picnic Day", false }, { "Rainy walk", false }, { "Formal", false }, { "Swim", false } }, 1);
    list.rows[1].word = "worn, changed";
    list.count = int(list.rows.size());
    ssoutfits::ListView* l = o.e.lists;
    l[0].rows  = rows({ { "Everyday", false }, { "Picnic Day", false }, { "Rainy walk", false } }, 1);
    l[0].count = 3;
    l[1].rows  = rows({ { "Body parts", true }, { "Shape", false }, { "Skin", false }, { "Clothing", true }, { "Summer shirt", false }, { "Linen trousers", false } }, 4);
    l[1].rows[0].word = "2"; l[1].rows[3].word = "2";
    l[1].rows[4].layers = l[1].rows[5].layers = true; l[1].rows[4].further = l[1].rows[5].closer = true;
    l[1].count = int(l[1].rows.size());
    l[2].rows  = rows({ { "Striped shirt", false }, { "Summer shirt", false } }, -1);
    l[2].count = 2;
    o.e.libEmpty.clear();
    o.e.addEmpty.clear();
    o.e.addFilter = "shirt";
    o.e.addStatus = "12 wearables";
    o.e.curName   = "Picnic Day";
    o.e.curState  = "worn, changed";
    o.e.counts    = "3 body parts \xc2\xb7 4 clothing \xc2\xb7 2 attachments";
    o.e.saveOn = o.e.undoOn = true;
    o.e.saveTip = "Save into Picnic Day";
    o.wmenu = o.emenu = ssparts::MenuView();
    o.question = o.equestion = ssparts::QuestionView();
}

// #703 The item previews (board r6): the controllers' models (ssnewuipreviewview.h), two of each kind (the board
// draws two states side by side), filled from samples through the rules (ssnewuipreviewrules.h) as
// ssnewuipreviews.cpp fills them.
struct LabPreviewWin
{
    std::string          title, wstatus;
    bool                 active = true;
    ssparts::QuestionView question; // decision 26: the card the framework binds in every window's model
    ssparts::MenuView     menu;     // ... and its context menu
    Rml::DataModelHandle handle;
};
struct LabPreviews
{
    LabPreviewWin       win[6];
    sspreview::AnimView  anim[2];
    sspreview::SoundView sound;
    sspreview::GestureView gesture[2];
};
LabPreviews gPreviews;

template <class V> void labBindPreview(Rml::Context* context, const std::string& name, V& view, LabPreviewWin& w)
{
    auto m = context->CreateDataModel(name);
    if (!m)
        return;
    m.Bind("title", &w.title);
    m.Bind("wstatus", &w.wstatus);
    m.Bind("active", &w.active);
    ssparts::bindQuestion(m, w.question, [](int) {});
    ssparts::bindMenu(m, w.menu, [](int, int) {});
    sspreview::bind(m, view, [](const std::string&, const ssparts::EvArgs&, Rml::Event&) {});
    w.handle = m.GetModelHandle();
}

void bindPreviewModels(Rml::Context* context)
{
    labBindPreview(context, "anim", gPreviews.anim[0], gPreviews.win[0]);
    labBindPreview(context, "anim2", gPreviews.anim[1], gPreviews.win[1]);
    labBindPreview(context, "sound", gPreviews.sound, gPreviews.win[2]);
    labBindPreview(context, "gesture", gPreviews.gesture[0], gPreviews.win[3]);
    labBindPreview(context, "gesture2", gPreviews.gesture[1], gPreviews.win[4]);
    labBindPreview(context, "gesture3", gPreviews.gesture[0], gPreviews.win[5]); // asking (newui-window-dialog-)
}

// A preview document on its own data model (as the framework names a second instance: "anim2").
std::string labPreviewDoc(const char* rml, const char* model, const std::string& name, bool light)
{
    std::string src = rml;
    ssparts::withWindowParts(src, model); // as the framework's loadDocument (decision 26)
    std::string doc = themedDoc(src.c_str(), light);
    const std::string from = std::string("data-model=\"") + model + "\"", to = "data-model=\"" + name + "\"";
    if (const size_t at = doc.find(from); at != std::string::npos)
        doc.replace(at, from.size(), to);
    return doc;
}

// The window at its content's height (ssnewuipreviews.cpp fitWindow): the header and #pvfit, the 16 dp inset.
void labFitPreview(Rml::Context* c, Rml::ElementDocument* d, int x, int y, int w, float minH)
{
    placeWindow(d, x, y, w, int(minH), true);
    c->Update();
    Rml::Element* fit = d->GetElementById("pvfit");
    if (!fit)
        return;
    const float r = c->GetDensityIndependentPixelRatio();
    const float content = (fit->GetAbsoluteTop() + fit->GetOffsetHeight() - d->GetAbsoluteTop()) / r;
    placeWindow(d, x, y, w, int(sspreview::fitHeight(content, minH)), true);
}

void labPreviewSamples()
{
    for (int i = 0; i < 2; ++i)
    {
        sspreview::AnimView& v = gPreviews.anim[i];
        v                      = sspreview::AnimView();
        gPreviews.win[i].title = "OP Flop // Eternal";
        v.canPlay              = true;
        v.descEdit             = true;
        sspreview::Motion m;
        m.known = true; m.priority = 4; m.length = 2.4f; m.easeIn = 0.8f; m.easeOut = 0.8f; m.loops = false; m.joints = 31;
        for (const sspreview::Stat& st : sspreview::details(m))
            v.stats.push_back({ st.label, st.value });
    }
    // the second: played for everyone (that button is Stop), a description, Details open
    gPreviews.anim[1].worldStop = sspreview::showsStop(sspreview::Play::World, sspreview::Play::World);
    gPreviews.anim[1].localStop = sspreview::showsStop(sspreview::Play::World, sspreview::Play::Local);
    gPreviews.anim[1].desc      = "Flops over, stays down";
    gPreviews.anim[1].detailsOn = true;
    // the sound, playing just for you at 38 % (0.14 of 0.37 s), its description being edited: a sample waveform
    // through the rules (a loud start, a quieter echo), as ssnewuipreviews.cpp lays the engine's peaks out
    {
        sspreview::SoundView& v = gPreviews.sound;
        v                       = sspreview::SoundView();
        gPreviews.win[2].title  = "PcelestiaPlap";
        v.canWorld = v.canLocal = v.ready = true;
        v.localStop                       = true;
        v.descEdit                        = true;
        v.desc                            = "PcelestiaPlap";
        const int n                       = sspreview::barCount(sspreview::kSoundW - 20.f - 2.f);
        for (int i = 0; i < n; ++i)
        {
            const float x = float(i) / float(n);
            float a = std::exp(-std::pow((x - .32f) / .14f, 2.f)) * .95f + std::exp(-std::pow((x - .55f) / .07f, 2.f)) * .35f + .02f;
            a *= .55f + .45f * std::fabs(std::sin(float(i) * 1.7f) * std::cos(float(i) * .53f));
            const float h = sspreview::barHeight(-a, a);
            v.bars.push_back({ h });
        }
        v.headPct = sspreview::fractionAt(6174, 16317) * 100.f;
        v.time    = sspreview::timeLine(6174, 16317, 44100);
    }
    // the gesture: the board's (two together, a 0.5 s wait, two together) at rest, and edited with its animation
    // step open and the Add a step menu out
    for (int i = 0; i < 2; ++i)
    {
        sspreview::GestureView& v = gPreviews.gesture[i];
        v                         = sspreview::GestureView();
        gPreviews.win[3 + i].title   = "OP Flop Gesture";
        gPreviews.win[3 + i].wstatus = i == 1 ? "edited" : "";
        v.trigger  = "/flop";
        v.descEdit = true;
        v.keys     = sspreview::keycaps("F3", 0);
        v.controllerOpts = { { "None", "-1" }, { "A", "0" }, { "B", "1" } };
        v.controller     = "-1";
        sspreview::GStep a, b, w;
        a.kind = sspreview::StepKind::Animation; a.name = "OP Ragdoll";
        b.kind = sspreview::StepKind::Sound; b.name = "Peter 8-bit squeek4";
        w.kind = sspreview::StepKind::Wait; w.seconds = 0.5f; w.flags = sspreview::kWaitTime;
        const std::vector<sspreview::GStep> steps = { a, b, w, b, b };
        const std::vector<sspreview::Block> blocks = sspreview::layout(steps);
        const int sel = i == 1 ? 0 : -1;
        for (const sspreview::Block& k : blocks)
        {
            sspreview::StepBlock sb;
            sb.wait  = k.wait;
            sb.index = k.index;
            sb.sel   = k.wait && k.index == sel;
            if (k.wait)
                sb.text = sspreview::waitText(steps[size_t(k.index)]);
            sb.at = sspreview::startText(k);
            for (int s : k.steps)
                sb.rows.push_back({ s, int(steps[size_t(s)].kind), sspreview::stepKey(steps[size_t(s)]), sspreview::stepValue(steps[size_t(s)]), s == sel });
            v.blocks.push_back(sb);
        }
        v.caption = sspreview::stepsCaption(int(steps.size()), sspreview::groupCount(blocks));
        v.loading = false;
        sspreview::EditFacts f;
        f.complete = f.modifiable = f.trigger = true; f.steps = int(steps.size()); f.dirty = i == 1;
        const sspreview::EditState st = sspreview::editState(f);
        v.fieldsOn = st.fields; v.stepsOn = st.steps; v.replaceOn = st.replace; v.saveOn = st.save; v.previewOn = st.preview; v.activeOn = st.active;
        v.active   = true;
        v.selKind  = i == 1 ? 0 : -1;
        v.animOpts = { { "None", "" }, { "OP Ragdoll", "a1" }, { "Wave", "a2" } };
        v.selAnim  = "a1";
        v.addMenu  = i == 1;
    }
    for (LabPreviewWin& w : gPreviews.win)
        if (w.handle)
            w.handle.DirtyAllVariables();
}

// The gesture window at its content's height, its usual height at most (ssnewuipreviews.cpp fitGesture).
void labFitGesture(Rml::Context* c, Rml::ElementDocument* d, int x, int y)
{
    placeWindow(d, x, y, int(sspreview::kGestureW), int(sspreview::kGestureH), true);
    c->Update();
    Rml::Element*    steps = d->GetElementById("gsteps");
    Rml::Element*    add   = d->GetElementById("gadd");
    Rml::ElementList foot;
    d->GetElementsByClassName(foot, "wfoot");
    if (!steps || !add || foot.empty())
        return;
    const float r       = c->GetDensityIndependentPixelRatio();
    const float content = (add->GetAbsoluteTop() + add->GetOffsetHeight() + steps->GetScrollTop() - d->GetAbsoluteTop() + foot.front()->GetOffsetHeight()) / r +
                          10.f; // (the list's 10 dp under Add a step)
    placeWindow(d, x, y, int(sspreview::kGestureW),
                int(std::min(sspreview::fitHeight(content, sspreview::kGestureMinH, 2.f), sspreview::kGestureH)), true);
}

// The Add a step menu over its slot (as ssnewuipreviews.cpp places it): its bottom 4 dp above the slot, in line
// with the slot's middle.
void labGestureMenu(Rml::Context* c, Rml::ElementDocument* d, sspreview::GestureView& v, LabPreviewWin& w)
{
    c->Update();
    Rml::Element* add = d->GetElementById("gadd");
    if (!add)
        return;
    const float r  = c->GetDensityIndependentPixelRatio();
    const float ax = (add->GetAbsoluteLeft() - d->GetAbsoluteLeft()) / r, ay = (add->GetAbsoluteTop() - d->GetAbsoluteTop()) / r;
    std::vector<ssparts::MenuRow> rows(4);
    const char* labels[] = { "Animation", "Sound", "Chat", "Wait" };
    const char* icons[]  = { "gic", "gic snd", "gic chat", "gic wait" };
    for (int i = 0; i < 4; ++i)
    {
        rows[size_t(i)].label = labels[i];
        rows[size_t(i)].icon  = icons[i];
    }
    const float h = ssparts::menuHeight(rows);
    // as ssnewuipreviews.cpp openAddMenu: the window's context menu over the slot (decision 26)
    ssparts::menuViewOf(rows, ax + add->GetClientWidth() / r / 2.f - ssparts::kMenuWidthDp / 2.f, std::max(0.f, ay - h - 4.f),
                        d->GetOffsetWidth() / r, d->GetOffsetHeight() / r, w.menu, 32.f);
    v.addMenu = true;
    w.handle.DirtyAllVariables();
}

// #703 The world menu (decision 14, board 14): the model ssnewuiworldmenu.cpp binds; its levels built by
// ssworld (ssnewuiworldrows.h) from sample classic entries, the person rows in strings.xml's words.
struct LabWRow
{
    std::string label, tip;
    int         li = 0, ri = 0;
    bool        note = false;
    bool        on = true, sep = false, sub = false, bad = false, checked = false, open = false;
};
struct LabWLevel
{
    std::vector<LabWRow> rows;
    std::string          left = "0dp", top = "0dp", z = "1", title, caption;
    bool                 cap = false, marks = false;
};
struct LabWorld
{
    std::vector<LabWLevel> levels;
    Rml::DataModelHandle   handle;
};
LabWorld gWorld;

// #703 The modal confirm card (ssnewuiconfirmdocs.h, model "confirm", ssnewuiconfirm.cpp binds it): a chat link's
// "Open <host> in your web browser?" with its address, Copy, "Don't show me this again", Cancel and OK.
struct LabConfirmButton
{
    std::string label;
    bool        primary = false, off = false;
    int         index = 0;
    bool        bad = false;
};
struct LabConfirm
{
    bool shown = true, blocking = true, web = true, fromWeb = false, fieldShown = false, password = false, choicesShown = false;
    bool toggleShown = true, toggleOn = false;
    std::string title, message, host = "u.pone.rs", url = "https://u.pone.rs/gzkcvzzq.png", copyLabel = "Copy", text, placeholder,
                choiceLabel, toggleLabel = "Don't show me this again";
    std::vector<std::string>      paras, segments, choices;
    int                           segment = 0, maxChars = 0, choice = 0;
    std::vector<LabConfirmButton> buttons{ { "Cancel", false, false, 1 }, { "OK", true, false, 0 } };
};
LabConfirm gConfirm;
Rml::DataModelHandle gConfirmHandle;

void bindConfirmModel(Rml::Context* context)
{
    auto m = context->CreateDataModel("confirm");
    if (!m)
        return;
    m.RegisterArray<std::vector<std::string>>();
    if (auto b = m.RegisterStruct<LabConfirmButton>())
    {
        b.RegisterMember("label", &LabConfirmButton::label);
        b.RegisterMember("primary", &LabConfirmButton::primary);
        b.RegisterMember("off", &LabConfirmButton::off);
        b.RegisterMember("bad", &LabConfirmButton::bad);
        b.RegisterMember("index", &LabConfirmButton::index);
    }
    m.RegisterArray<std::vector<LabConfirmButton>>();
    LabConfirm& c = gConfirm;
    m.Bind("shown", &c.shown); m.Bind("blocking", &c.blocking); m.Bind("title", &c.title); m.Bind("message", &c.message);
    m.Bind("paras", &c.paras); m.Bind("web", &c.web); m.Bind("fromWeb", &c.fromWeb); m.Bind("host", &c.host); m.Bind("url", &c.url);
    m.Bind("copyLabel", &c.copyLabel); m.Bind("segments", &c.segments); m.Bind("segment", &c.segment);
    m.Bind("fieldShown", &c.fieldShown); m.Bind("password", &c.password); m.Bind("text", &c.text); m.Bind("maxChars", &c.maxChars);
    m.Bind("placeholder", &c.placeholder); m.Bind("choicesShown", &c.choicesShown); m.Bind("choices", &c.choices);
    m.Bind("choiceLabel", &c.choiceLabel); m.Bind("choice", &c.choice); m.Bind("toggleShown", &c.toggleShown);
    m.Bind("toggleOn", &c.toggleOn); m.Bind("toggleLabel", &c.toggleLabel); m.Bind("buttons", &c.buttons);
    for (const char* e : { "answer", "toggleFlip", "segmentPick", "choicePick", "catcher", "copy" })
        m.BindEventCallback(e, [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {});
    gConfirmHandle = m.GetModelHandle();
}

// #703 The chat image preview (ssnewuiimagepreviewdocs.h, model "imgprev"; ssnewuiimagepreview.cpp fills it): a
// sample picture (fixture-imgprev.png beside the icons, with transparent parts), loading, failed.
struct LabImage
{
    std::string          title = "gzkcvzzq.png", wstatus;
    bool                 active = true;
    ssimage::View        v;
    Rml::DataModelHandle handle;
};
LabImage gImage;

void bindImageModel(Rml::Context* context)
{
    auto m = context->CreateDataModel("imgprev");
    if (!m)
        return;
    m.Bind("title", &gImage.title);
    m.Bind("wstatus", &gImage.wstatus);
    m.Bind("active", &gImage.active);
    ssimage::bind(m, gImage.v, [](const std::string&, const ssparts::EvArgs&, Rml::Event&) {});
    gImage.handle = m.GetModelHandle();
}

// 0 loaded, 1 loading, 2 failed
void labImageSample(int state)
{
    gImage.v     = ssimage::View();
    gImage.title = "gzkcvzzq.png";
    gImage.v.url = "https://u.pone.rs/gzkcvzzq.png";
    if (state == 0)
    {
        gImage.v.loading = false;
        gImage.v.ready   = true;
        gImage.v.pic     = "llpicture('" + gIcons + "/fixture-imgprev.png' 900 560)";
        gImage.v.info    = "900 \xc3\x97 560 PNG \xc2\xb7 214.6 KB";
        gImage.v.canSave = true;
    }
    else if (state == 1)
        gImage.v.info = "u.pone.rs";
    else
    {
        gImage.v.loading = false;
        gImage.v.failed  = true;
        gImage.v.reason  = "HTTP 404 Not Found";
        gImage.v.info    = "u.pone.rs";
    }
    gImage.handle.DirtyAllVariables();
}

void bindWorldModel(Rml::Context* context)
{
    auto m = context->CreateDataModel("worldmenu");
    if (!m)
        return;
    if (auto r = m.RegisterStruct<LabWRow>())
    {
        r.RegisterMember("label", &LabWRow::label);
        r.RegisterMember("tip", &LabWRow::tip);
        r.RegisterMember("li", &LabWRow::li);
        r.RegisterMember("ri", &LabWRow::ri);
        r.RegisterMember("note", &LabWRow::note);
        r.RegisterMember("on", &LabWRow::on);
        r.RegisterMember("sep", &LabWRow::sep);
        r.RegisterMember("sub", &LabWRow::sub);
        r.RegisterMember("bad", &LabWRow::bad);
        r.RegisterMember("checked", &LabWRow::checked);
        r.RegisterMember("open", &LabWRow::open);
    }
    m.RegisterArray<std::vector<LabWRow>>();
    if (auto l = m.RegisterStruct<LabWLevel>())
    {
        l.RegisterMember("rows", &LabWLevel::rows);
        l.RegisterMember("left", &LabWLevel::left);
        l.RegisterMember("top", &LabWLevel::top);
        l.RegisterMember("z", &LabWLevel::z);
        l.RegisterMember("title", &LabWLevel::title);
        l.RegisterMember("caption", &LabWLevel::caption);
        l.RegisterMember("cap", &LabWLevel::cap);
        l.RegisterMember("marks", &LabWLevel::marks);
    }
    m.RegisterArray<std::vector<LabWLevel>>();
    m.Bind("levels", &gWorld.levels);
    for (const char* e : { "pick", "point" })
        m.BindEventCallback(e, [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {});
    gWorld.handle = m.GetModelHandle();
}

std::string labPersonWord(ssperson::Act a)
{
    switch (a)
    {
        case ssperson::Act::Message: return "Message";
        case ssperson::Act::Profile: return "Profile";
        case ssperson::Act::AddFriend: return "Add friend";
        case ssperson::Act::OfferTeleport: return "Offer teleport";
        case ssperson::Act::Pay: return "Pay";
        case ssperson::Act::RequestTeleport: return "Request teleport";
        case ssperson::Act::FindOnMap: return "Find on the map";
        case ssperson::Act::Call: return "Call";
        case ssperson::Act::Share: return "Share an item";
        case ssperson::Act::InviteToGroup: return "Invite to a group";
        case ssperson::Act::ZoomIn: return "Look at";
        case ssperson::Act::ChatHistory: return "Chat history";
        case ssperson::Act::RemoveFriend: return "Remove friend";
        case ssperson::Act::Block: return "Block";
        case ssperson::Act::Unblock: return "Unblock";
        case ssperson::Act::Report: return "Report";
        case ssperson::Act::Permissions: return "Permissions";
        case ssperson::Act::PermOnline: return "Can see when I'm online";
        case ssperson::Act::PermMap: return "Can find me on the map";
        case ssperson::Act::PermEdit: return "Can edit my objects";
        case ssperson::Act::PermNote: return "They let you see them online and on the map";
        default: return "?";
    }
}

ssworld::Entry labEntry(const std::string& path, bool enabled = true, bool visible = true)
{
    ssworld::Entry e;
    e.path    = path;
    e.label   = ssworld::detail::leaf(path);
    e.enabled = enabled;
    e.visible = visible;
    return e;
}

// One level at (left, top) dp: `rows`, the first line `title` · `caption` when `title` is set.
void labWorldLevel(const std::vector<ssworld::Row>& rows, int left, int top, const std::string& title, const std::string& caption,
                   int openRow = -1)
{
    LabWLevel lv;
    lv.left    = std::to_string(left) + "dp";
    lv.top     = std::to_string(top) + "dp";
    lv.cap     = !title.empty();
    lv.title   = title;
    lv.caption = caption;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const ssworld::Row& r = rows[i];
        LabWRow             w;
        w.label   = r.type == ssworld::RowType::Person ? labPersonWord(r.act) : r.label;
        w.tip     = r.on ? std::string() : r.reason;
        w.on      = r.on;
        w.sep     = r.lineAbove;
        w.sub     = r.type == ssworld::RowType::Sub;
        w.bad     = r.bad;
        w.checked = r.check && r.checked;
        w.note    = r.note;
        w.open    = int(i) == openRow;
        lv.marks  = lv.marks || r.check;
        lv.rows.push_back(w);
    }
    gWorld.levels.push_back(lv);
}

const ssworld::Row* labSub(const std::vector<ssworld::Row>& rows, const std::string& label, int* at = nullptr)
{
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].type == ssworld::RowType::Sub && rows[i].label == label)
        {
            if (at)
                *at = int(i);
            return &rows[i];
        }
    return nullptr;
}

// Board 14's eight menus at the board's places (dp in 1280 x 720), built by ssworld from the classic entries.
void labWorldMenus()
{
    gWorld.levels.clear();
    using E = ssworld::Entry;
    // 1 another person (you manage the parcel: Freeze, Eject); voice off: Call greyed
    std::vector<E> av = { labEntry("Profile..."), labEntry("Add Friend"), labEntry("Send IM..."), labEntry("Call"), labEntry("Invite..."),
                          labEntry("add_to_contact_set", true, false), labEntry("Appearance/RenderNormally"), labEntry("Appearance/Refresh Textures"),
                          labEntry("Utilities/copy_full_name"), labEntry("Utilities/Copy ID"), labEntry("Avatar Manage/Avatar Mute"),
                          labEntry("Avatar Manage/abuse"), labEntry("Avatar Manage/Freeze..."), labEntry("Avatar Manage/Eject..."),
                          labEntry("Avatar Manage/Mute Particle", false, false), labEntry("Zoom In"), labEntry("Teleport To"), labEntry("Pay...") };
    ssperson::Facts f;
    f.canMessage = f.canOfferTeleport = f.canPay = f.canMap = f.canShare = f.canBlock = f.canZoom = true;
    const std::vector<ssworld::Row> person = ssworld::menu(ssworld::Kind::Person, av, &f);
    int moreAt = -1;
    labWorldLevel(person, 20, 62, "Pip Larkspur", "", -1);
    if (const ssworld::Row* more = labSub(person, "More", &moreAt))
    {
        std::vector<ssworld::Row> rows = more->sub;
        for (ssworld::Row& r : rows)
            if (r.type == ssworld::RowType::Person && r.act == ssperson::Act::Call)
                r.reason = "Voice chat is off in Settings";
        labWorldLevel(rows, 20, 356, "", "");
    }
    // 2 someone's object (you manage the parcel: Return)
    std::vector<E> ob = { labEntry("Object Touch"), labEntry("Edit...", false), labEntry("Build", false), labEntry("Tools/RefreshTextures"),
                          labEntry("Tools/Mono", false), labEntry("Open", false), labEntry("Object Sit"), labEntry("Object Stand Up", true, false),
                          labEntry("Object Profile"), labEntry("Object Inspect"), labEntry("Zoom In"), labEntry("Put On/Wear", false),
                          labEntry("Remove/Report Abuse..."), labEntry("Remove/Object Mute"), labEntry("Remove/Object Unmute", true, false),
                          labEntry("Remove/Object Session Derender"), labEntry("Remove/Object Permanent Derender"),
                          labEntry("Remove/Object Sound Explorer"), labEntry("Remove/Return..."), labEntry("Pie Object Take", false),
                          labEntry("Take Copy", false), labEntry("Pay..."), labEntry("Buy...", false), labEntry("Delete", false), labEntry("Copy ID") };
    for (const char* branch : { "Tools", "Put On", "Remove" })
    {
        E b      = labEntry(branch);
        b.branch = true;
        ob.insert(ob.begin(), b); // (where in the list a submenu's own entry stands does not change its rows)
    }
    const std::vector<ssworld::Row> object = ssworld::menu(ssworld::Kind::Object, ob);
    labWorldLevel(object, 335, 62, "Lantern Vendor", ssworld::possessive("Hollis Marsh"));
    if (const ssworld::Row* more = labSub(object, "More"))
        labWorldLevel(more->sub, 335, 356, "", "");
    // 3 yourself (sitting; the parcel forbids flying: Fly greyed)
    std::vector<E> self = { labEntry("Profile..."), labEntry("Friends..."), labEntry("Groups..."), labEntry("NowWearing"), labEntry("Chenge Outfit"),
                            labEntry("Hover Height"), labEntry("Edit Shape"), labEntry("Edit Outfit"), labEntry("Take Off >/Detach All"),
                            labEntry("Sit stand"), labEntry("Fly land", false), labEntry("Stop Animating My Avatar"),
                            labEntry("Refresh Textures") };
    self[9].labelNow  = "Stand up";
    self[10].reason   = "Tower Loft does not allow flying";
    E takeOff         = labEntry("Take Off >");
    takeOff.branch    = true;
    takeOff.label     = "Take off";
    self.insert(self.begin() + 8, takeOff);
    labWorldLevel(ssworld::menu(ssworld::Kind::Self, self), 650, 62, "You", "");
    // something you wear: its rows, then You ›
    std::vector<E> worn = { labEntry("Edit..."), labEntry("Detach"), labEntry("Attachment Object Touch", false), labEntry("Show original"),
                            labEntry("Object Profile"), labEntry("Object Inspect"), labEntry("Copy Object ID") };
    for (const E& e : self)
        worn.push_back(e);
    worn.push_back(labEntry("Drop"));
    labWorldLevel(ssworld::menu(ssworld::Kind::OwnAttachment, worn), 650, 356, "Lantern Hat", "head");
    // 4 land: Tower Loft (only the owner's group builds); Mossbank Meadow (for sale, you may build)
    std::vector<E> land = { labEntry("Place Information..."), labEntry("Sit Here"), labEntry("Land Buy", false), labEntry("Land Buy Pass", false),
                            labEntry("Create", false), labEntry("Edit Terrain", false), labEntry("Mute Particle", false), labEntry("@Go Here") };
    land[4].reason = "Only the owner\xE2\x80\x99s group may build here";
    labWorldLevel(ssworld::menu(ssworld::Kind::Land, land), 965, 62, "Tower Loft", "");
    land[2].enabled  = true;
    land[2].labelNow = "Buy this land (L$4,500)...";
    land[4].enabled = land[5].enabled = true;
    labWorldLevel(ssworld::menu(ssworld::Kind::Land, land), 965, 356, "Mossbank Meadow", "");
    gWorld.handle.DirtyAllVariables();
}

// A friend's Permissions › (owner, 2026-11-29): the person menu with it open (ssperson), and the world menu's.
std::vector<PMenuRow> labPersonRows(const std::vector<ssperson::Item>& items, ssperson::Act open)
{
    std::vector<PMenuRow> out;
    for (const ssperson::Item& i : items)
    {
        PMenuRow r{ labPersonWord(i.act), i.on, i.groupStart, i.act == ssperson::Act::More || i.act == ssperson::Act::Permissions, i.bad };
        if (i.act == ssperson::Act::More)
            r.label = "More";
        if (i.act == ssperson::Act::CopyLine)
            r.label = "Copy this line";
        r.check   = i.check;
        r.checked = i.checked;
        r.note    = i.note;
        r.open    = r.sub && i.act == open;
        out.push_back(r);
    }
    return out;
}

ssperson::Facts labFriendFacts()
{
    ssperson::Facts f;
    f.friendOf   = true;
    f.canMessage = f.canOfferTeleport = f.canPay = f.canMap = f.canShare = f.canBlock = f.canZoom = f.canCall = true;
    f.grantOnline = f.grantMap = true; // (Wren may see you online and find you; not edit your objects)
    return f;
}

void labWorldPerms()
{
    gWorld.levels.clear();
    std::vector<ssworld::Entry> av = { labEntry("Profile..."), labEntry("Add Friend", false, false), labEntry("Send IM..."), labEntry("Call"),
                                       labEntry("Invite..."), labEntry("Appearance/RenderNormally"), labEntry("Utilities/Copy ID"),
                                       labEntry("Avatar Manage/Avatar Mute"), labEntry("Avatar Manage/abuse"), labEntry("Zoom In"),
                                       labEntry("Teleport To"), labEntry("Pay...") };
    const ssperson::Facts           f    = labFriendFacts();
    const std::vector<ssworld::Row> rows = ssworld::menu(ssworld::Kind::Person, av, &f);
    int                             at   = -1;
    const ssworld::Row*             perm = labSub(rows, "Permissions", &at);
    labWorldLevel(rows, 20, 62, "Wren Halloway", "", at);
    if (perm)
        labWorldLevel(perm->sub, 20 + int(ssworld::kMenuW) + 2, 62 + int(ssworld::rowTop(rows, size_t(at), true) - ssperson::kMenuPadDp), "", "");
    gWorld.handle.DirtyAllVariables();
}

void placeIn(Rml::ElementDocument* d, const char* id, int left, int top)
{
    if (Rml::Element* e = d->GetElementById(id))
    {
        e->SetProperty("left", std::to_string(left) + "dp");
        e->SetProperty("top", std::to_string(top) + "dp");
    }
}

// stage 3: Settings, its frame bound as the viewer binds it (ssnewuiprefs.cpp) and its sidebar, tabs and rows built
// by the same std-only builders from the real catalogue, every setting at a sample value.
struct LabPrefs
{
    std::string search, scope, heading, summary, status, footer, changedCount, preset = "High", debugScope;
    std::string tip, tipWhat, tipLow, tipHigh, tipCost, signalQuery;
    bool        changedOnly = false, graphics = false;
    int         pending = 0;
    std::string title = "Settings", wstatus;
    bool        active = true;
    ssparts::MenuView     wmenu;
    ssparts::QuestionView question;
    std::vector<ssprefs::Row> rows; // the rows the page drew (rows[slot])
    Rml::DataModelHandle  handle;
};
LabPrefs gPrefs;

// Every event Settings' page fired (the event audit, newui-prefsevents): its name, its arguments, the value it
// carried and what fired it.
struct LabPrefsEvent
{
    std::string name, value, target;
    std::vector<std::string> args;
    bool user = true; // ssprefs::userChange: the viewer acts on it
};
std::vector<LabPrefsEvent> gPrefsEvents;

std::string prefsDoc(bool light)
{
    std::string rml = sssettings::document(SSNewUIWindowDocs::kPrefsRml);
    ssparts::withWindowParts(rml, "prefs");
    return themedDoc(rml.c_str(), light);
}

void bindPrefsModel(Rml::Context* context)
{
    auto m = context->CreateDataModel("prefs");
    if (!m)
        return;
    LabPrefs& p = gPrefs;
    for (auto [name, at] : { std::pair{ "search", &p.search }, { "scope", &p.scope }, { "heading", &p.heading }, { "summary", &p.summary },
                             { "status", &p.status }, { "footer", &p.footer }, { "changedCount", &p.changedCount }, { "preset", &p.preset },
                             { "debugScope", &p.debugScope }, { "tip", &p.tip }, { "tipWhat", &p.tipWhat }, { "tipLow", &p.tipLow },
                             { "tipHigh", &p.tipHigh }, { "tipCost", &p.tipCost }, { "signalQuery", &p.signalQuery }, { "title", &p.title },
                             { "wstatus", &p.wstatus } })
        m.Bind(name, at);
    ssprefs::bindRows(m, p.rows);
    for (const char* name : { "graphicsPreset", "edit", "stop", "toggle", "action", "tab", "area", "reset", "zeroToggle", "step", "choose", "listPage",
                              "avatarAction", "prepare", "invert", "binding", "metricPlacement" }) // (a lab page answers nothing; it records)
        m.BindEventCallback(name, [n = std::string(name)](Rml::DataModelHandle, Rml::Event& e, const Rml::VariantList& a)
                            {
                                LabPrefsEvent x;
                                x.name  = n;
                                x.value = e.GetParameter<Rml::String>("value", "");
                                x.user  = ssprefs::userChange(e);
                                if (Rml::Element* t = e.GetTargetElement())
                                    x.target = t->GetTagName() + ":" + t->GetAttribute<Rml::String>("type", "");
                                for (const Rml::Variant& v : a)
                                    x.args.push_back(v.Get<Rml::String>());
                                gPrefsEvents.push_back(std::move(x));
                            });
    m.Bind("changedOnly", &p.changedOnly); m.Bind("graphics", &p.graphics); m.Bind("pending", &p.pending); m.Bind("active", &p.active);
    ssparts::bindMenu(m, p.wmenu, [](int, int) {});
    ssparts::bindQuestion(m, p.question, [](int) {});
    p.handle = m.GetModelHandle();
}

// A section of Settings as the viewer shows it: the sidebar, its tabs, the Graphics quality presets, its rows.
void labPrefsPage(Rml::ElementDocument* d, const std::string& area, const std::function<void(size_t, ssprefs::State&)>& tweak = {},
                  const std::set<std::string>& expanded = {})
{
    using namespace ssprefs;
    std::vector<State> states(std::size(kPlacements));
    for (size_t i = 0; i < states.size(); ++i)
    {
        State& st = states[i];
        st.available = st.enabled = true; st.value = "1"; st.checked = (i % 3) != 0; st.label = kPlacements[i].label;
        st.resettable = true; st.modified = (i % 11) == 0; st.defaultValue = "0";
        if (tweak) tweak(i, st);
    }
    Filter f;
    f.area = area;
    const auto names = tabs(kPlacements, states.size(), area);
    f.tab = names.empty() ? std::string() : names.front();
    gPrefs.heading  = area;
    gPrefs.graphics = area == kAreas[0];
    auto set = [d](const char* id, const std::string& markup) { if (auto* e = d->GetElementById(id)) e->SetInnerRML(markup); };
    set("prefsSidebar", sidebar(area));
    set("prefsGroups", names.size() > 1 ? tabStrip(names, f.tab) : std::string());
    if (gPrefs.graphics)
        set("prefsPresets", qualityArea(kPlacements, states, { Choice{ "Low" }, Choice{ "Medium" }, Choice{ "High", true, true }, Choice{ "Ultra" } }, "High"));
    float width = 900;
    if (auto* rows = d->GetElementById("prefsRows"))
        width = rows->GetClientWidth();
    RowSlots slots;
    std::string markup;
    {
        CollectRows collect(slots);
        markup = compactBody(kPlacements, states, f, 0, 8, expanded, columnsFor(width));
    }
    // as the viewer applies it: the same markup is kept and only its bound rows move (syncRows)
    static std::string shown;
    Rml::Element* rows = d->GetElementById("prefsRows");
    if (markup != shown || (rows && rows->GetNumChildren() == 0))   // (a new document: nothing drawn yet)
        set("prefsRows", markup);
    shown = markup;
    gPrefs.rows.swap(slots.rows);
    gPrefs.handle.DirtyAllVariables();
}

// stage 3: every row kind of Settings in one page, the first placement of each kind from the real catalogue, each
// twice: plain and on; greyed, changed, held, with a cost and off. The proof each kind converts pixel-identical.
void labPrefsKinds(Rml::ElementDocument* d)
{
    using namespace ssprefs;
    static const char* const kNames[] = { "Hidden", "Note", "Action", "Panel", "Two states", "Switch", "Swatch", "Zero is off", "Slider",
                                          "Stepper", "Segmented", "Choice", "Explore", "Open", "Texture", "Drop", "Text (read)", "Text", "Field" };
    auto sample = [](const Placement& p, int variant, bool paged = false)
    {
        State st;
        st.available = true; st.enabled = variant == 0; st.checked = variant == 0; st.label = p.label;
        st.value = variant == 0 ? "2" : "0"; st.minimum = 0.f; st.maximum = 4.f; st.increment = 1.f; st.defaultValue = "1";
        st.choices = { Choice{ "Low" }, Choice{ "Mid", true, variant == 0, 1 }, Choice{ "High", variant == 0, false, 2 } };
        st.choiceCount = 3;
        if (variant == 1)
        {
            st.resettable = st.modified = true; st.held = "Held at Low by memory"; st.cost = "1.4 ms"; st.costColor = "warn";
            st.costTooltip = "Measured"; st.refreshable = true;
            if (paged) { st.choiceCount = 6; st.choiceFirst = 3; } // (only a list pages: a short list on segments or stops stays one)
        }
        if (variant == 2) // a read-only text block (its second row)
            st.readOnly = true;
        if (std::string_view(p.kind) == "text" || std::string_view(p.kind) == "text_editor" || std::string_view(p.kind).find("drop_target") != std::string_view::npos)
            st.value = variant == 0 ? "A line of sample text" : "";
        if (std::string_view(p.kind) == "color_swatch")
            st.value = variant == 0 ? "#e2a6ff" : "";
        return st;
    };
    std::vector<size_t> first(std::size(kNames), size_t(-1));
    for (size_t i = 0; i < std::size(kPlacements); ++i)
    {
        const Placement& p = kPlacements[i];
        if (p.hidden || isChrome(p))
            continue;
        const size_t k = size_t(describe(i, p, sample(p, 0), false).kind);
        if (k != size_t(RowKind::Hidden) && first[k] == size_t(-1))
            first[k] = i;
    }
    std::string lanes[3];
    int height[3] = { 0, 0, 0 };
    RowSlots slots;
    {
        CollectRows collect(slots);
        for (size_t k = 1; k < std::size(kNames); ++k)
        {
            if (first[k] == size_t(-1))
                continue;
            const size_t i = first[k];
            const Placement& p = kPlacements[i];
            const RowKind kind = RowKind(k);
            const bool text = kind == RowKind::TextEdit;
            const int lane = int(std::min_element(height, height + 3) - height);
            height[lane] += 3 + (kind == RowKind::Choice || kind == RowKind::Drop ? 2 : 0) + (text ? 4 : 0);
            lanes[lane] += "<div class=\"scard\"><div class=\"shead\" id=\"group-" + std::to_string(i) + "\">" + escape(kNames[k]) + "</div><div class=\"pref-card-body\">" +
                           row(i, p, sample(p, 0), false) + row(i, p, sample(p, text ? 2 : 1, kind == RowKind::Choice), k % 2 == 0) + "</div></div>";
        }
    }
    gPrefs.rows.swap(slots.rows);
    gPrefs.heading = "Every kind of row"; gPrefs.graphics = false;
    std::string grid = "<div class=\"prefs-grid columns-3\">";
    for (const std::string& l : lanes)
        grid += "<div class=\"prefs-column\">" + l + "</div>";
    if (auto* e = d->GetElementById("prefsSidebar")) e->SetInnerRML(sidebar(""));
    if (auto* e = d->GetElementById("prefsRows")) e->SetInnerRML(grid + "</div>");
    gPrefs.handle.DirtyAllVariables();
}

// Where each shown slider's thumb stands against its value (newui-prefssound): a bound range input given its bounds
// and value by the document must draw its thumb at (value - min) / (max - min). Prints "PREFS-SLIDERS ok" or FAIL lines.
void labPrefsSliderCheck(Rml::ElementDocument* d)
{
    int failures = 0, checked = 0;
    std::vector<Rml::Element*> stack{ d->GetElementById("prefsRows") };
    while (!stack.empty())
    {
        Rml::Element* e = stack.back();
        stack.pop_back();
        for (int i = 0; i < e->GetNumChildren(true); ++i)
            stack.push_back(e->GetChild(i));
        if (e->GetAttribute<Rml::String>("type", "") != "range" || !e->IsVisible())
            continue;
        Rml::Element *track = nullptr, *bar = nullptr;
        for (int i = 0; i < e->GetNumChildren(true); ++i)
        {
            Rml::Element* x = e->GetChild(i);
            if (x->GetTagName() == "slidertrack") track = x;
            if (x->GetTagName() == "sliderbar") bar = x;
        }
        if (!track || !bar)
            continue;
        const float low = e->GetAttribute("min", 0.f), high = e->GetAttribute("max", 1.f), value = e->GetAttribute("value", 0.f);
        const float want = high > low ? (value - low) / (high - low) : 0.f;
        const float room = track->GetBox().GetSize(Rml::BoxArea::Border).x - bar->GetBox().GetSize(Rml::BoxArea::Border).x;
        const float got = room > 0 ? (bar->GetAbsoluteOffset(Rml::BoxArea::Border).x - track->GetAbsoluteOffset(Rml::BoxArea::Border).x) / room : 0.f;
        ++checked;
        if (std::fabs(got - want) > 0.06f)
        {
            fprintf(stderr, "PREFS-SLIDERS FAIL %s: value %g of %g..%g wants the thumb at %.2f, it stands at %.2f\n", e->GetId().c_str(), value, low, high, want, got);
            ++failures;
        }
    }
    fprintf(stderr, "PREFS-SLIDERS %d sliders\n", checked);
    fprintf(stderr, failures || !checked ? "PREFS-SLIDERS FAIL: %d problem(s)\n" : "PREFS-SLIDERS ok\n", failures);
}

// stage 3: the event audit. Bound controls must fire nothing by themselves: not while the page loads, not while
// their rows change as a refresh changes them; a click fires its one event for its own placement. An echoed change
// is allowed only where the viewer ignores it: a range input's edit carrying the value its row already has, a
// stop at the stop already chosen. Prints "PREFS-EVENTS ok" or "PREFS-EVENTS FAIL ..." lines on stderr.
void labPrefsEventAudit(Rml::Context* c, Rml::ElementDocument* d)
{
    using namespace ssprefs;
    int failures = 0;
    auto settle = [c] { for (int i = 0; i < 4; ++i) c->Update(); };
    auto rowsOf = [](const std::string& index)
    {
        std::vector<const ssprefs::Row*> out;
        for (const ssprefs::Row& r : gPrefs.rows)
            if (std::to_string(r.index) == index) out.push_back(&r);
        return out;
    };
    auto echo = [&](const LabPrefsEvent& e)
    {
        if (!e.user) return true;   // the viewer ignores it (ssprefs::userChange)
        if (e.args.empty()) return false;
        for (const ssprefs::Row* r : rowsOf(e.args[0]))
        {
            if (e.name == "edit" && e.target == "input:range")
                try { if (std::fabs(std::stod(e.value) - r->value) < 1e-5) return true; } catch (...) {}
            if (e.name == "stop")
                try { if (std::lround(std::stod(e.value)) == std::lround(r->value)) return true; } catch (...) {}
        }
        return false;
    };
    auto quiet = [&](const char* phase)
    {
        int echoes = 0;
        for (const LabPrefsEvent& e : gPrefsEvents)
        {
            if (echo(e)) { ++echoes; continue; }
            bool literal = true;   // a row still drawn as markup (a select's own echo): reported, judged by its own guards
            for (const ssprefs::Row* r : e.args.empty() ? std::vector<const ssprefs::Row*>{} : rowsOf(e.args[0]))
                if (ssprefs::boundKind(r->kind)) literal = false;
            if (literal)
            {
                fprintf(stderr, "PREFS-EVENTS literal %s: %s(%s) value '%s' from %s\n", phase, e.name.c_str(), e.args.empty() ? "" : e.args[0].c_str(),
                        e.value.c_str(), e.target.c_str());
                continue;
            }
            std::string args;
            for (const std::string& a : e.args) args += (args.empty() ? "" : ", ") + a;
            fprintf(stderr, "PREFS-EVENTS FAIL %s: %s(%s) value '%s' from %s\n", phase, e.name.c_str(), args.c_str(), e.value.c_str(), e.target.c_str());
            ++failures;
        }
        fprintf(stderr, "PREFS-EVENTS %s: %zu events, %d echoes the viewer ignores\n", phase, gPrefsEvents.size(), echoes);
        gPrefsEvents.clear();
    };
    gPrefsEvents.clear();
    labPrefsKinds(d);
    settle();
    quiet("load");
    // a refresh: every bound row's state moves as the viewer's syncRows moves it
    for (ssprefs::Row& r : gPrefs.rows)
    {
        r.on = !r.on;
        r.value = std::min(r.value + r.step, r.maximum);
        r.caption += " *";
        r.text = r.text.empty() ? std::string("#80c0ff") : r.text + " *";
        for (RowChoice& ch : r.choices) ch.selected = !ch.selected;
        r.lessOk = !r.lessOk; r.moreOk = !r.moreOk;
    }
    gPrefs.handle.DirtyVariable("rows");
    settle();
    quiet("refresh");
    // a click on each bound control fires its one event, for its own placement
    std::vector<Rml::Element*> stack{ d->GetElementById("prefsRows") };
    std::vector<std::pair<Rml::Element*, std::string>> clickable;
    std::vector<Rml::Element*> sliders;
    while (!stack.empty())
    {
        Rml::Element* e = stack.back();
        stack.pop_back();
        const std::string click = e->GetAttribute<Rml::String>("data-event-click", "");
        const size_t open = click.find('(');
        const std::string first = open == std::string::npos ? "" : click.substr(open + 1, click.find_first_of(",)", open) - open - 1);
        if (e->GetAttribute<Rml::String>("type", "") == "range" && !e->HasAttribute("disabled") && e->IsVisible())
            sliders.push_back(e);
        if (!first.empty() && !e->HasAttribute("disabled") && e->IsVisible())
            for (const ssprefs::Row& r : gPrefs.rows)
                if (first == std::to_string(r.index))   // (a bound frame's reset, and a literal control in a bound frame, too)
                {
                    clickable.push_back({ e, click.substr(0, click.find('(')) + ":" + std::to_string(r.index) });
                    break;
                }
        for (int i = 0; i < e->GetNumChildren(); ++i)
            stack.push_back(e->GetChild(i));
    }
    int clicks = 0;
    for (auto& [e, want] : clickable)
    {
        gPrefsEvents.clear();
        e->Click();
        settle();
        const std::string got = gPrefsEvents.size() == 1 && !gPrefsEvents[0].args.empty() ? gPrefsEvents[0].name + ":" + gPrefsEvents[0].args[0] : "";
        if (got != want)
        {
            fprintf(stderr, "PREFS-EVENTS FAIL click: wanted %s, got %zu events%s%s\n", want.c_str(), gPrefsEvents.size(), got.empty() ? "" : ", ", got.c_str());
            ++failures;
        }
        ++clicks;
    }
    gPrefsEvents.clear();
    fprintf(stderr, "PREFS-EVENTS click: %d bound controls clicked\n", clicks);
    // the user's own move: a focused slider given a new value (as a drag or a key gives it) is the user's, once
    int drags = 0;
    for (Rml::Element* e : sliders)
    {
        auto* input = dynamic_cast<Rml::ElementFormControl*>(e);
        if (!input)
            continue;
        gPrefsEvents.clear();
        // a press focuses what it lands on that can take focus: the slider's bar (Context::ProcessMouseButtonDown)
        Rml::Element* bar = nullptr;
        std::vector<Rml::Element*> parts{ e };
        while (!parts.empty() && !bar)
        {
            Rml::Element* x = parts.back();
            parts.pop_back();
            if (x->GetTagName() == "sliderbar") bar = x;
            for (int i = 0; i < x->GetNumChildren(true); ++i)
                parts.push_back(x->GetChild(i));
        }
        if (!bar || !bar->Focus())
            e->Focus();
        const float low = e->GetAttribute("min", 0.f), high = e->GetAttribute("max", 1.f);
        const float now = e->GetAttribute("value", 0.f);
        input->SetValue(std::to_string(now == high ? low : high));
        settle();
        const bool ok = gPrefsEvents.size() == 1 && gPrefsEvents[0].user && (gPrefsEvents[0].name == "edit" || gPrefsEvents[0].name == "stop");
        if (!ok)
        {
            fprintf(stderr, "PREFS-EVENTS FAIL drag: %s got %zu events%s\n", e->GetId().c_str(), gPrefsEvents.size(),
                    gPrefsEvents.empty() ? "" : gPrefsEvents[0].user ? " (the user's)" : " (not counted as the user's)");
            ++failures;
        }
        ++drags;
    }
    gPrefsEvents.clear();
    fprintf(stderr, "PREFS-EVENTS drag: %d sliders moved by the user\n", drags);
    // the viewer's answer to a number's edit (ssnewuiprefs.cpp showNumber): its words and value as the setting now
    // reads, before any refresh; the slider stays where the user put it and says nothing more. (Every zero-is-off
    // row on again first, so its slider is there: a refresh.)
    for (ssprefs::Row& r : gPrefs.rows)
        if (r.kind == RowKind::ZeroOff) r.on = true;
    gPrefs.handle.DirtyVariable("rows");
    settle();
    quiet("refresh, zero-is-off on");
    int answers = 0;
    stack = { d->GetElementById("prefsRows") };
    while (!stack.empty())
    {
        Rml::Element* e = stack.back();
        stack.pop_back();
        for (int i = 0; i < e->GetNumChildren(true); ++i)
            stack.push_back(e->GetChild(i));
        auto* input = dynamic_cast<Rml::ElementFormControl*>(e);
        if (!input || e->GetAttribute<Rml::String>("type", "") != "range" || e->HasAttribute("disabled") || !e->IsVisible() ||
            e->GetAttribute<Rml::String>("data-event-change", "").compare(0, 5, "edit(") != 0 || e->GetId().compare(0, 6, "value-") != 0)
            continue;
        e->Focus();
        const float low = e->GetAttribute("min", 0.f), high = e->GetAttribute("max", 1.f);
        input->SetValue(std::to_string(e->GetAttribute("value", 0.f) == high ? low : high));
        settle();
        const float moved = e->GetAttribute("value", 0.f);
        gPrefsEvents.clear();
        ssprefs::showNumber(gPrefs.rows, std::stoul(e->GetId().substr(6)), moved, "moved");
        gPrefs.handle.DirtyVariable("rows");
        settle();
        const bool echoesOnly = std::all_of(gPrefsEvents.begin(), gPrefsEvents.end(), echo);   // (the value it already has: no edit)
        if (std::fabs(e->GetAttribute("value", 0.f) - moved) > 1e-4f || !echoesOnly)
        {
            fprintf(stderr, "PREFS-EVENTS FAIL answer: %s jumped from %g to %g (%zu events)\n", e->GetId().c_str(), moved, e->GetAttribute("value", 0.f),
                    gPrefsEvents.size());
            for (const LabPrefsEvent& x : gPrefsEvents)
                fprintf(stderr, "PREFS-EVENTS   %s(%s) value '%s' from %s%s\n", x.name.c_str(), x.args.empty() ? "" : x.args[0].c_str(), x.value.c_str(),
                        x.target.c_str(), x.user ? " (the user's)" : "");
            ++failures;
        }
        ++answers;
    }
    gPrefsEvents.clear();
    fprintf(stderr, "PREFS-EVENTS answer: %d numbers answered in place\n", answers);
    if (!answers)
    {
        fprintf(stderr, "PREFS-EVENTS FAIL answer: no number slider on the page\n");
        ++failures;
    }
    fprintf(stderr, failures ? "PREFS-EVENTS FAIL: %d problem(s)\n" : "PREFS-EVENTS ok\n", failures);
}
} // namespace

std::vector<LabScene> labNewUIScenes(Rml::Context* context)
{
    bindModels(context);
    bindPersonModel(context); // #703 task 20
    bindProfileModel(context); // #703 Profile (board 9b)
    bindGroupModel(context); // #703 Group (boards 25, 25b)
    bindOutfitsModels(context); // #703 Appearance and Edit outfit (stage 2)
    bindStreamModel(context); // #703 the stream
    bindWorldModel(context); // #703 the world menu (decision 14)
    bindPreviewModels(context); // #703 the item previews (board r6)
    bindConfirmModel(context); // #703 the modal confirm card
    bindImageModel(context); // #703 the chat image preview
    bindPrefsModel(context); // stage 3: Settings
    std::vector<LabScene> scenes;
    for (const bool light : { false, true })
    {
        const size_t firstScene = scenes.size();
        const std::string theme = light ? "light" : "dark";
        const std::string world = light ? "light" : "dark";
        // Actual kit primitives, not substitute font glyphs in an external mockup.
        // Together with newui_icon_sheet.py this covers both procedural and skin icons.
        std::string iconDocument = R"(<rml><head><style>
body { background-color: $solid; padding: 24dp; }
#iconSamples { display: flex; flex-direction: row; flex-wrap: wrap; gap: 12dp; }
.iconSample { width: 180dp; height: 76dp; padding: 12dp; border: 1dp $border; }
.iconSample .caption { margin-top: 20dp; }
.iconSample .ic { transform: scale(2); transform-origin: 0 0; }
.mouseSamples { display: flex; flex-direction: row; height: 17dp; }
.mouseSamples .ic { margin-right: 18dp; }
.symbolSamples { display: flex; flex-direction: row; height: 16dp; }
.symbolSlot { width: 48dp; height: 16dp; }
.symbolGlyph { transform: scale(2); transform-origin: 0 0; }
</style></head><body><div class="title">Native UI kit icons</div><div id="iconSamples">)";
        for (const auto& [name, label] : {
            std::pair{"x", "Close"}, {"dl", "Download"}, {"box", "Inventory item"},
            {"person", "Person"}, {"mail", "Message"}, {"win", "Window"},
            {"dock", "Dock window"}, {"mouse", "Mouse help"}, {"shut", "Shutter"},
            {"sl", "Adjustment sliders"}, {"more", "More actions"}, {"find", "Search"},
            {"min", "Minimise"}})
        {
            if (std::string(name) == "mouse")
                iconDocument += R"(<div class="iconSample"><div class="mouseSamples"><ic name="mouse" class="left"/><ic name="mouse" class="right"/><ic name="mouse" class="wheel"/><ic name="mouse" class="middle"/></div><div class="caption">Mouse: left / right / wheel / middle</div></div>)";
            else iconDocument += std::string("<div class=\"iconSample\"><ic name=\"") + name +
                "\"/><div class=\"caption\">" + label + "</div></div>";
        }
        iconDocument += R"(<div class="iconSample"><div class="symbolSamples"><div class="symbolSlot"><div class="symbolGlyph"><div class="ckb"><div class="t"></div></div></div></div><div class="symbolSlot"><div class="symbolGlyph"><div class="ckb on"><div class="t"></div></div></div></div></div><div class="caption">Menu toggle off / on</div></div>
<div class="iconSample"><div class="symbolSamples"><div class="symbolSlot"><div class="symbolGlyph"><span class="chev right"></span></div></div><div class="symbolSlot"><div class="symbolGlyph"><span class="chev left"></span></div></div></div><div class="caption">Submenu / back</div></div>
<div class="iconSample"><div class="symbolSamples"><div class="symbolSlot"><div class="symbolGlyph"><span class="chev down"></span></div></div><div class="symbolSlot"><div class="symbolGlyph"><span class="chev"></span></div></div></div><div class="caption">Expand / collapse</div></div>)";
        iconDocument += R"(<div class="iconSample"><div class="symbolSamples"><div class="symbolSlot"><div class="symbolGlyph"><div class="rreset shown"><div class="ring"></div><div class="tip"></div></div></div></div></div><div class="caption">Reset to default</div></div>)";
        iconDocument += "</div></body></rml>";
        scenes.push_back({"newui-icon-kit-" + theme, world, {themedDoc(iconDocument.c_str(), light)},
                          [](Rml::Context*, const std::vector<Rml::ElementDocument*>&) { resetState(); }});
        // The top bar as boards 1 and 13 draw it: three pills in Fit to content (the left pill, the
        // command field on the centre line, the status area), and with the upload list open.
        for (const bool upload : { false, true })
            scenes.push_back({ std::string(upload ? "newui-topbar-upload-" : "newui-topbar-") + theme, world,
                               { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIStatusDocs::kStatusRml, light) },
                               [upload](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   resetState();
                                   labStatusBoard1();
                                   dirtyAll();
                                   labPlaceTopBar(c, d, 4.f);
                                   labTopBarUploadList(c, d, upload);
                               } });
        // The upload list with a classic separator (a line after Animation: the classic menu has none
        // today; the line's look when one is added).
        scenes.push_back({ std::string("newui-topbar-uploadline-") + theme, world,
                           { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIStatusDocs::kStatusRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               labStatusBoard1();
                               dirtyAll();
                               labPlaceTopBar(c, d, 4.f);
                               labTopBarUploadList(c, d, true, 2);
                           } });
        // task 22: the place field (board 1c): clicked (the name selected, favourites and three recent),
        // typed "moss" (one ranked list), a SLURL pasted (one row)
        for (const int step : { 0, 1, 2 })
            scenes.push_back({ std::string("newui-place-") + (step == 0 ? "clicked-" : step == 1 ? "typed-" : "slurl-") + theme, world,
                               { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIStatusDocs::kStatusRml, light) },
                               [step](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   resetState();
                                   labStatusBoard1();
                                   dirtyAll();
                                   labPlaceTopBar(c, d, 4.f);
                                   labPlaceField(c, d, step);
                               } });
        for (const char* w : { "dark", "light" })
        {
            const std::string ww = w;
            scenes.push_back({ "newui-main-" + theme + "-on-" + ww, ww,
                               { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light) },
                               [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   resetState();
                                   dirtyAll();
                                   place(c, d);
                                   // Regression: the open upload list (an overflowing one: 32 rows)
                                   // must not move the top bar's left pill (final A-M1: its lit Upload pin
                                   // keeps its weight, so the pill keeps its width too).
                                   for (int pass = 0; pass < 3; ++pass) c->Update();
                                   auto* bar = d.front()->GetElementById("left");
                                   const auto offset = bar->GetAbsoluteOffset(Rml::BoxArea::Border);
                                   gModel.navOpen = true; gModel.navMode = 3;
                                   gModel.navLabels.assign(32, "Synthetic upload row");
                                   gModel.navEnabled.assign(32, 1);
                                   gModel.navLine.assign(32, 0);
                                   dirtyAll();
                                   for (int pass = 0; pass < 3; ++pass) c->Update();
                                   const auto opened = bar->GetAbsoluteOffset(Rml::BoxArea::Border);
                                   if (std::abs(opened.x-offset.x) > .5f || std::abs(opened.y-offset.y) > .5f)
                                       throw std::runtime_error("the open upload list moved the top bar");
                                   gModel.navOpen = false; dirtyAll();
                               } });
            scenes.push_back({ "newui-palette-" + theme + "-on-" + ww, ww,
                               { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light),
                                 themedDoc(SSNewUIDocs::kPaletteRml, light) },
                               [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   resetState();
                                   gModel.open     = false;
                                   // Board 4: "build" (the same rows, the surface's own rules for the paths and the letters).
                                   const std::string sep = slcmd::kSep;
                                   gModel.query    = "build";
                                   auto row = [&](const char* kind, const char* label, const std::string& path, const char* key, bool canPin, bool toggle, bool on)
                                   {
                                       Row r;
                                       r.kind = kind; r.label = label; r.path = path; r.shortcut = key; r.canPin = canPin; r.toggle = toggle; r.on = on;
                                       r.pin = canPin ? "Pin" : ""; r.parts = slcmd::highlight(label, gModel.query);
                                       return r;
                                   };
                                   gModel.rows = { row("Window", "Build", "Menu" + sep + "Build" + sep + "Build", "Ctrl B", true, false, false),
                                                   row("Menu", "Edit Linked Parts", "Menu" + sep + "Build", "Ctrl Shift E", true, false, false),
                                                   row("Menu", "Local Assets...", "Menu" + sep + "Build", "", true, false, false),
                                                   row("Menu", "Area Search", "Menu" + sep + "Build", "", true, false, false),
                                                   row("Setting", "Show the build grid", "Menu" + sep + "Settings" + sep + "Building and uploads", "", false, true, true),
                                                   row("Setting", "Select only my objects", "Menu" + sep + "Settings" + sep + "Building and uploads", "", false, true, false),
                                                   row("Landmark", "Mossgate Build Club", "Landmarks" + sep + "Travel", "", false, false, false),
                                                   row("Search", "Search Second Life for \xe2\x80\x9c" "build\xe2\x80\x9d", "", "", false, false, false),
                                                   row("Search", "Search my inventory for \xe2\x80\x9c" "build\xe2\x80\x9d", "", "", false, false, false) };
                                   gModel.rows[6].parts = slcmd::highlight(gModel.rows[6].label, gModel.query);
                                   gModel.rows[7].parts = { { gModel.rows[7].label, false } };
                                   gModel.rows[8].parts = { { gModel.rows[8].label, false } };
                                   gModel.selected = 0;
                                   dirtyAll();
                                   place(c, d);
                               } });
        }
        // In-game round 2: the bottom bar's "+ Add" opens the surface in its pin mode: the field says
        // which bar, Enter adds, what is pinned already reads "Pinned" and greyed.
        scenes.push_back({ "newui-palette-addmode-dark", "dark",
                           { themedDoc(SSNewUIDocs::kBarRml, false), themedDoc(SSNewUIDocs::kToolsRml, false),
                             themedDoc(SSNewUIDocs::kPaletteRml, false) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.open      = false;
                               gModel.query     = "";
                               gModel.prompt    = slcmd::addPrompt(2);
                               gModel.enterWord = "add";
                               const std::string sep = slcmd::kSep;
                               auto row = [&](const char* kind, const char* label, const std::string& path, bool pinned)
                               {
                                   Row r;
                                   r.kind = kind; r.label = label; r.path = path; r.canPin = true;
                                   r.pin = pinned ? "Pinned" : "Pin"; r.off = slcmd::choose(true, true, pinned) == slcmd::Choose::Nothing;
                                   r.parts = { { label, false } };
                                   return r;
                               };
                               gModel.rows = { row("Window", "Inventory", "Menu" + sep + "Me" + sep + "Inventory", true),
                                               row("Window", "Map", "Menu" + sep + "World" + sep + "World Map", false),
                                               row("Window", "Build", "Menu" + sep + "Build" + sep + "Build", false),
                                               row("Window", "Snapshot", "Menu" + sep + "World" + sep + "Snapshot", true) };
                               gModel.selected = 1;
                               dirtyAll();
                               place(c, d);
                           } });
        // Stand up / Stop flying (decision 5, board 1): sitting, above the folded tab; flying, riding
        // on the open grid; sitting under RLVa's refusal, greyed.
        for (const char* w : { "dark", "light" })
        {
            const std::string ww = w;
            scenes.push_back({ "newui-stand-" + theme + "-folded-on-" + ww, ww,
                               { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light) },
                               [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   resetState();
                                   gModel.open      = false;
                                   gModel.standText = "Stand up";
                                   dirtyAll();
                                   place(c, d);
                                   placeStand(c, d);
                               } });
        }
        scenes.push_back({ "newui-stand-" + theme + "-out", world,
                           { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.standText = "Stop flying";
                               dirtyAll();
                               place(c, d);
                               placeStand(c, d);
                           } });
        scenes.push_back({ "newui-stand-" + theme + "-refused", world,
                           { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.open      = false;
                               gModel.standText = "Stand up";
                               gModel.standOff  = true;
                               gModel.standTip  = "An object you are wearing does not let you stand up (RLVa)";
                               dirtyAll();
                               place(c, d);
                               placeStand(c, d);
                           } });
        // The bottom pin bar (decision 2; boards 1, 1b, 5b): folded to its tab, peeking beside it, kept
        // open with the grip under the pointer, the first-login hint, Auto-hide bars off.
        scenes.push_back({ "newui-pinbar-folded-" + theme, world, { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.open = false;
                               dirtyAll();
                               place(c, d);
                               placeStand(c, d);
                           } });
        scenes.push_back({ "newui-pinbar-peek-" + theme, world, { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.tabAuto = false;
                               gModel.tab = gModel.peek = true;
                               dirtyAll();
                               place(c, d);
                               placeStand(c, d);
                           } });
        scenes.push_back({ "newui-pinbar-kept-" + theme, world, { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.grip = true;
                               gModel.tools[3].on = false;
                               dirtyAll();
                               place(c, d);
                               placeStand(c, d);
                           } });
        scenes.push_back({ "newui-pinbar-hint-" + theme, world, { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.open = false;
                               gModel.pinHint = true;
                               dirtyAll();
                               place(c, d);
                               placeStand(c, d);
                           } });
        scenes.push_back({ "newui-pinbar-autohide-off-" + theme, world, { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.tabAuto = false; // no tab, no grip: the bar always out
                               dirtyAll();
                               place(c, d);
                               placeStand(c, d);
                           } });
        // Auto-hide off, the pointer on the bars: the Add slots drawn in their kept places (nothing moves).
        scenes.push_back({ "newui-pinbar-autohide-off-pointed-" + theme, world, { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.tabAuto = false;
                               gModel.bottomAdd = true;
                               dirtyAll();
                               place(c, d);
                               placeStand(c, d);
                           } });
        // The tip, the held (running) and the greyed states.
        // The pin model on every edge (task 10; decision 2, boards 1b and 5): board 1b (the top bar Full
        // width, the left bar Fit to content with a pin's menu and its Bar style submenu, the bottom bar
        // No background), board 5's side bar with its Add slot and a folded right bar, the three styles
        // on every bar, and a side bar's "more".
        const auto docs4 = [light](bool menu = false)
        {
            std::vector<std::string> docs = { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIStatusDocs::kStatusRml, light),
                                              themedDoc(SSNewUIDocs::kToolsRml, light) };
            if (menu)
                docs.push_back(themedDoc(SSNewUIStatusDocs::kStatusMenuRml, light));
            return docs;
        };
        scenes.push_back({ "newui-pins-1b-" + theme, world, docs4(true),
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               labStatusBoard1();
                               gModel.tools[1].on = false;
                               gModel.bottomStyle = 2;
                               gModel.standText   = "Stand up";
                               gModel.lb.pins  = labSidePins(0, { { "NewUI_Outfits_Icon", "Outfits" }, { "NewUI_Gestures_Icon", "Gestures" },
                                                                  { "NewUI_Landmarks_Icon", "Landmarks" } });
                               gModel.lb.pins[1].on = true;
                               gModel.lb.bar = true;
                               auto tick = [](const char* label, bool on = false, bool branch = false)
                               {
                                   MenuItemSample r{ label };
                                   r.tick = true;
                                   r.on = on;
                                   r.branch = branch;
                                   return r;
                               };
                               MenuItemSample line;
                               line.sep = true;
                               const std::vector<MenuItemSample> rows = { tick("Move this pin to", false, true), tick("Open panel on pointing"),
                                                                          tick("Move this bar to", false, true), tick("Show names on this bar"),
                                                                          tick("Bar style", false, true), tick("Keep this bar open", true), line,
                                                                          tick("Unpin") };
                               MenuItemSample fl[] = { tick("Full width"), tick("Fit to content", true), tick("No background"), line,
                                                       tick("Apply to all bars") };
                               dirtyAll();
                               labTopStyle(c, d, 1);
                               placeStand(c, d);
                               placeSides(c, d, 28.f);
                               labPinMenu(c, d, 56, 310, rows, 4, std::vector<MenuItemSample>(std::begin(fl), std::end(fl)));
                           } });
        scenes.push_back({ "newui-pins-5-" + theme, world, docs4(),
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               labStatusBoard1();
                               gModel.tools[1].on = false;
                               gModel.tools.pop_back(); // Snapshot moved to the left bar
                               gModel.lb.pins = labSidePins(0, { { "NewUI_Outfits_Icon", "Outfits" }, { "NewUI_Gestures_Icon", "Gestures" },
                                                                 { "NewUI_Landmarks_Icon", "Landmarks" }, { "NewUI_AreaSearch_Icon", "Area search" },
                                                                 { "NewUI_MiniMap_Icon", "Mini-map" }, { "NewUI_Camera_Icon", "Snapshot" },
                                                                 { "NewUI_Object_Icon", "Build" } });
                               gModel.lb.bar = gModel.lb.add = true; // the pointer on it: the Add slot
                               gModel.rb.pins = labSidePins(2, { { "NewUI_Map_Icon", "Map" } });
                               gModel.rb.tab  = true; // folded
                               dirtyAll();
                               labTopStyle(c, d, 0);
                               placeStand(c, d);
                               placeSides(c, d, 32.f);
                           } });
        for (int style : { 0, 1, 2 })
            scenes.push_back({ std::string("newui-pins-style-") + (style == 0 ? "fit-" : style == 1 ? "full-" : "none-") + theme, world, docs4(),
                               [style](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   resetState();
                                   labStatusBoard1();
                                   gModel.tools[1].on = false;
                                   gModel.bottomStyle = style;
                                   gModel.bottomAdd   = style == 0; // the pointer on the bottom bar
                                   gModel.lb.pins = labSidePins(0, { { "NewUI_Outfits_Icon", "Outfits" }, { "NewUI_Gestures_Icon", "Gestures" },
                                                                     { "NewUI_Landmarks_Icon", "Landmarks" } });
                                   gModel.lb.bar   = true;
                                   gModel.lb.style = style;
                                   gModel.rb.pins  = labSidePins(2, { { "NewUI_Map_Icon", "Map" }, { "NewUI_MiniMap_Icon", "Mini-map" } });
                                   gModel.rb.bar   = true;
                                   gModel.rb.style = style;
                                   gModel.rb.names = style == 2; // a side bar with its names switch on
                                   gModel.rb.grip  = style == 0;
                                   dirtyAll();
                                   labTopStyle(c, d, style);
                                   placeStand(c, d);
                                   placeSides(c, d, style == 1 ? 28.f : 32.f);
                               } });
        // Open panel on pointing (decision 2): Inventory pinned on the left bar, out beside its pin at
        // its own size (sspin::besidePin), centred on the pin, against the bar's edge.
        for (const float slide : { 0.5f, 1.f })
        scenes.push_back({ std::string(slide < 1.f ? "newui-pins-pointing-slide-" : "newui-pins-pointing-") + theme, world,
                           { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIStatusDocs::kStatusRml, light),
                             themedDoc(SSNewUIDocs::kToolsRml, light), themedDoc(SSNewUIWindowDocs::kInventoryRml, light) },
                           [slide](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               labStatusBoard1();
                               gModel.tools[1].on = false;
                               gModel.lb.pins = labSidePins(0, { { "NewUI_Outfits_Icon", "Outfits" }, { "NewUI_Inventory_Icon", "Inventory" },
                                                                 { "NewUI_Landmarks_Icon", "Landmarks" } });
                               gModel.lb.pins[1].on = true; // the pointer on it, its panel out
                               gModel.lb.bar = true;
                               gModel.inv.active = true;
                               dirtyAll();
                               labTopStyle(c, d, 0);
                               placeStand(c, d);
                               placeSides(c, d, 32.f);
                               const float density = c->GetDensityIndependentPixelRatio();
                               Rml::Element* pin = d[2]->GetElementById("tool-0-1");
                               Rml::Element* bar = d[2]->GetElementById("bar-l");
                               if (pin && bar && density > 0.f)
                               {
                                   const sswin::Rect p{ pin->GetAbsoluteLeft() / density, pin->GetAbsoluteTop() / density,
                                                        pin->GetOffsetWidth() / density, pin->GetOffsetHeight() / density };
                                   const sswin::Screen screen{ 0.f, 36.f, float(c->GetDimensions().x) / density, float(c->GetDimensions().y) / density };
                                   const sswin::Rect at = sspin::besidePin(sspin::Edge::Left, p, (bar->GetAbsoluteLeft() + bar->GetOffsetWidth()) / density,
                                                                           380.f, 520.f, screen);
                                   // halfway through its slide out from the bar (sspin::slideAt), or in place
                                   const sswin::Rect now = sspin::slideAt(sspin::slideStart(sspin::Edge::Left, at), at, slide);
                                   placeWindow(d[3], int(now.x), int(now.y), int(now.w), int(now.h), false);
                                   d[3]->SetProperty("opacity", std::to_string(slide));
                               }
                           } });
        scenes.push_back({ "newui-pins-more-" + theme, world, docs4(),
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               labStatusBoard1();
                               gModel.names      = false; // the bottom bar's names switch off: icons, names on pointing
                               gModel.bottomMore = true;
                               std::vector<std::pair<const char*, const char*>> many;
                               const char* icons[] = { "NewUI_Outfits_Icon", "NewUI_Gestures_Icon", "NewUI_Landmarks_Icon", "NewUI_AreaSearch_Icon",
                                                       "NewUI_MiniMap_Icon", "NewUI_Camera_Icon", "NewUI_Object_Icon", "NewUI_Map_Icon",
                                                       "NewUI_Person_Icon", "NewUI_Search_Icon", "NewUI_Settings_Icon", "NewUI_Statistics_Icon",
                                                       "NewUI_Radar_Icon", "NewUI_Region_Icon", "NewUI_Scripts_Icon", "NewUI_Weather_Icon",
                                                       "NewUI_Pose_Icon", "NewUI_Friend_Icon" };
                               for (int round = 0; round < 2; ++round) // past three full columns (decision 17)
                                   for (const char* icon : icons)
                                       many.push_back({ icon, "Pin" });
                               // as SSNewUITools fits them (sspin::sideFit): a grid of half the edge's places a column
                               const sspin::Overflow o = sspin::sideFit(int(many.size()), labSideRows(c, 32.f, false), false);
                               many.resize(size_t(o.shown));
                               gModel.lb.pins = labSidePins(0, many);
                               gModel.lb.bar  = true;
                               gModel.lb.more = o.more;
                               dirtyAll();
                               labTopStyle(c, d, 0);
                               placeStand(c, d);
                               placeSides(c, d, 32.f);
                           } });
        // Decision 17 (board 17): a side bar grows into a grid past half the edge. Five pins: one column;
        // eleven: a second column (the pointer on it: the Add slot in the next free place, the grip);
        // twenty-three: three columns, the Add slot the 24th place. Then the right bar's grid in Full
        // width (its first column at the edge) and a bar with its names on (one column, "more").
        {
            static const std::vector<std::pair<const char*, const char*>> kGridPins = {
                { "NewUI_Outfits_Icon", "Outfits" },       { "NewUI_Landmarks_Icon", "Landmarks" },     { "NewUI_Gestures_Icon", "Gestures" },
                { "NewUI_AreaSearch_Icon", "Area search" }, { "NewUI_MiniMap_Icon", "Mini-map" },        { "NewUI_Destinations_Icon", "Destinations" },
                { "NewUI_Animation_Icon", "Animation" },   { "NewUI_Radar_Icon", "Radar" },             { "NewUI_Pose_Icon", "Pose" },
                { "NewUI_PhotoStudio_Icon", "Photo studio" }, { "NewUI_Lighting_Icon", "Lighting" },    { "NewUI_Environments_Icon", "Environments" },
                { "NewUI_Scripts_Icon", "Scripts" },       { "NewUI_Statistics_Icon", "Statistics" },   { "NewUI_Marketplace_Icon", "Marketplace" },
                { "NewUI_Picks_Icon", "Picks" },           { "NewUI_Guidebook_Icon", "Guidebook" },     { "NewUI_Weather_Icon", "Weather" },
                { "NewUI_Compass_Icon", "Compass" },       { "NewUI_Tag_Icon", "Tag" },                 { "NewUI_Browser_Icon", "Browser" },
                { "NewUI_Performance_Icon", "Performance" }, { "NewUI_Report_Icon", "Report" } };
            for (const int count : { 5, 11, 23 })
                scenes.push_back({ "newui-pins-grid-" + std::to_string(count) + "-" + theme, world, docs4(),
                                   [count](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                                   {
                                       resetState();
                                       labStatusBoard1();
                                       gModel.tools[1].on = false;
                                       std::vector<std::pair<const char*, const char*>> pins(kGridPins.begin(), kGridPins.begin() + count);
                                       const sspin::Overflow o = sspin::sideFit(count, labSideRows(c, 32.f, false), false);
                                       pins.resize(size_t(o.shown));
                                       gModel.lb.pins = labSidePins(0, pins);
                                       gModel.lb.more = o.more;
                                       gModel.lb.bar  = true;
                                       gModel.lb.add = gModel.lb.grip = count > 5; // board 17, 2 and 3: the pointer on it
                                       dirtyAll();
                                       labTopStyle(c, d, 0);
                                       placeStand(c, d);
                                       placeSides(c, d, 32.f);
                                   } });
            scenes.push_back({ "newui-pins-grid-right-full-" + theme, world, docs4(),
                               [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   resetState();
                                   labStatusBoard1();
                                   gModel.tools[1].on = false;
                                   gModel.bottomStyle = 1;
                                   std::vector<std::pair<const char*, const char*>> pins(kGridPins.begin(), kGridPins.begin() + 14);
                                   gModel.rb.pins  = labSidePins(2, pins);
                                   gModel.rb.bar   = true;
                                   gModel.rb.style = 1;
                                   gModel.lb.pins  = labSidePins(0, std::vector<std::pair<const char*, const char*>>(kGridPins.begin(), kGridPins.begin() + 10));
                                   gModel.lb.bar   = true;
                                   gModel.lb.style = 2;
                                   dirtyAll();
                                   labTopStyle(c, d, 1);
                                   placeStand(c, d);
                                   placeSides(c, d, 28.f);
                               } });
            scenes.push_back({ "newui-pins-grid-names-" + theme, world, docs4(),
                               [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   resetState();
                                   labStatusBoard1();
                                   gModel.tools[1].on = false;
                                   std::vector<std::pair<const char*, const char*>> pins(kGridPins.begin(), kGridPins.end());
                                   const sspin::Overflow o = sspin::sideFit(int(pins.size()), labSideRows(c, 32.f, true), true);
                                   pins.resize(size_t(o.shown));
                                   gModel.lb.pins  = labSidePins(0, pins);
                                   gModel.lb.more  = o.more;
                                   gModel.lb.bar   = true;
                                   gModel.lb.names = true;
                                   dirtyAll();
                                   labTopStyle(c, d, 0);
                                   placeStand(c, d);
                                   placeSides(c, d, 32.f);
                               } });
        }
        // Decision 17, the design owner 2026-11-29 (board 17, crops 4 to 6): the bottom bar keeps its names
        // while they fit in half the window's width, then shows icons, then grows rows upward. The starter
        // set with names; twelve pins, icons; thirty pins in two rows (the pointer on it: Add, the grip);
        // the rows in Full width meeting Full width side bars; No background's pills.
        {
            static const std::vector<std::pair<const char*, const char*>> kRowPins = {
                { "NewUI_Speak_Icon", "Speak" },           { "NewUI_Inventory_Icon", "Inventory" },     { "NewUI_Appearance_Icon", "Appearance" },
                { "NewUI_Camera_Icon", "Snapshot" },       { "NewUI_Outfits_Icon", "Outfits" },         { "NewUI_Landmarks_Icon", "Landmarks" },
                { "NewUI_Gestures_Icon", "Gestures" },     { "NewUI_AreaSearch_Icon", "Area search" },  { "NewUI_MiniMap_Icon", "Mini-map" },
                { "NewUI_Destinations_Icon", "Destinations" }, { "NewUI_Animation_Icon", "Animation" }, { "NewUI_Radar_Icon", "Radar" },
                { "NewUI_Pose_Icon", "Pose" },             { "NewUI_PhotoStudio_Icon", "Photo studio" }, { "NewUI_Lighting_Icon", "Lighting" },
                { "NewUI_Environments_Icon", "Environments" }, { "NewUI_Scripts_Icon", "Scripts" },     { "NewUI_Statistics_Icon", "Statistics" },
                { "NewUI_Marketplace_Icon", "Marketplace" }, { "NewUI_Picks_Icon", "Picks" },           { "NewUI_Guidebook_Icon", "Guidebook" },
                { "NewUI_Weather_Icon", "Weather" },       { "NewUI_Compass_Icon", "Compass" },         { "NewUI_Tag_Icon", "Tag" },
                { "NewUI_Browser_Icon", "Browser" },       { "NewUI_Performance_Icon", "Performance" }, { "NewUI_Report_Icon", "Report" },
                { "NewUI_Object_Icon", "Build" },          { "NewUI_Play_Icon", "Play" },               { "NewUI_StandUp_Icon", "Stand up" } };
            for (const int count : { 4, 12, 30 })
                scenes.push_back({ "newui-pins-rows-" + std::to_string(count) + "-" + theme, world, docs4(),
                                   [count](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                                   {
                                       resetState();
                                       labStatusBoard1();
                                       gModel.grip = count == 30; // board 17, crop 6: the pointer on it
                                       labBottomRows(c, d, std::vector<std::pair<const char*, const char*>>(kRowPins.begin(), kRowPins.begin() + count),
                                                     count == 30);
                                       dirtyAll();
                                       labTopStyle(c, d, 0);
                                       placeStand(c, d);
                                       placeSides(c, d, 32.f);
                                   } });
            scenes.push_back({ "newui-pins-rows-full-" + theme, world, docs4(),
                               [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   resetState();
                                   labStatusBoard1();
                                   gModel.bottomStyle = 1;
                                   gModel.lb.pins  = labSidePins(0, std::vector<std::pair<const char*, const char*>>(kRowPins.begin() + 4, kRowPins.begin() + 7));
                                   gModel.lb.bar   = true;
                                   gModel.lb.style = 1;
                                   const float w = float(c->GetDimensions().x) / c->GetDensityIndependentPixelRatio();
                                   labBottomRows(c, d, std::vector<std::pair<const char*, const char*>>(kRowPins.begin(), kRowPins.end()), false,
                                                 w - sspin::kSideDp);
                                   dirtyAll();
                                   labTopStyle(c, d, 1);
                                   placeStand(c, d);
                                   placeSides(c, d, 28.f);
                               } });
            scenes.push_back({ "newui-pins-rows-none-" + theme, world, docs4(),
                               [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   resetState();
                                   labStatusBoard1();
                                   gModel.bottomStyle = 2;
                                   labBottomRows(c, d, std::vector<std::pair<const char*, const char*>>(kRowPins.begin(), kRowPins.begin() + 20), false);
                                   dirtyAll();
                                   labTopStyle(c, d, 2);
                                   placeStand(c, d);
                                   placeSides(c, d, 32.f);
                               } });
        }
        // Drag and drop (task 11; decision 2, board 5). Board 5: Snapshot dragged from the bottom bar to
        // the left edge: the left bar under the pointer lit most with the gap where it will land, the
        // bottom bar (a reorder), the top bar and the folded right bar's tab lit, its slot lifted; the
        // chip at the pointer.
        static const ToolCell kSnapGap = { "gap-l", "llimage(NewUI_Camera_Icon solid)", "Snapshot", false, false, false, true };
        scenes.push_back({ "newui-pins-drag-" + theme, world, docs4(),
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               labStatusBoard1();
                               gModel.tools[1].on     = false;
                               gModel.tools[3].lifted = true; // Snapshot, lifted from its slot
                               gModel.bb.lit          = 1;
                               gModel.lb.pins = labSidePins(0, { { "NewUI_Outfits_Icon", "Outfits" }, { "NewUI_Gestures_Icon", "Gestures" },
                                                                 { "NewUI_Landmarks_Icon", "Landmarks" }, { "NewUI_AreaSearch_Icon", "Area search" },
                                                                 { "NewUI_MiniMap_Icon", "Mini-map" }, { "NewUI_Object_Icon", "Build" } });
                               gModel.lb.pins.insert(gModel.lb.pins.begin() + 5, kSnapGap);
                               gModel.lb.bar  = true;
                               gModel.lb.lit  = 2;
                               gModel.rb.pins = labSidePins(2, { { "NewUI_Map_Icon", "Map" } });
                               gModel.rb.tab  = true; // folded: its tab lit (nothing opens while the button is held)
                               gModel.rb.lit  = 1;
                               gModel.dropLit = 1;
                               gModel.drag     = true;
                               gModel.dragIcon = "llimage(NewUI_Camera_Icon solid)";
                               gModel.dragName = "Snapshot";
                               dirtyAll();
                               labTopStyle(c, d, 0);
                               placeStand(c, d);
                               placeSides(c, d, 32.f);
                               labPlaceDrag(c, d, 88.f, 442.f);
                           } });
        // An empty edge (the right) shows the outline of the bar it would get, under the pointer.
        scenes.push_back({ "newui-pins-drag-ghost-" + theme, world, docs4(),
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               labStatusBoard1();
                               gModel.tools[1].on     = false;
                               gModel.tools[3].lifted = true;
                               gModel.bb.lit          = 1;
                               gModel.lb.pins = labSidePins(0, { { "NewUI_Outfits_Icon", "Outfits" }, { "NewUI_Gestures_Icon", "Gestures" },
                                                                 { "NewUI_Landmarks_Icon", "Landmarks" } });
                               gModel.lb.bar   = true;
                               gModel.lb.lit   = 1;
                               gModel.rb.ghost = 2;
                               gModel.dropLit  = 1;
                               gModel.drag     = true;
                               gModel.dragIcon = "llimage(NewUI_Camera_Icon solid)";
                               gModel.dragName = "Snapshot";
                               dirtyAll();
                               labTopStyle(c, d, 0);
                               placeStand(c, d);
                               placeSides(c, d, 32.f);
                               labGhost(c, d, sspin::Edge::Right, sspin::Style::Fit, sspin::sideLength(1, false), 32.f);
                               labPlaceDrag(c, d, 1252.f, 404.f); // the chip kept inside the window (placeDrag clamps it)
                           } });
        // A whole bar dragged by its grip onto the left bar: its pins will be added there (the hint); the
        // empty right edge shows the outline of the bar with its four pins; the bar itself lifted.
        scenes.push_back({ "newui-pins-drag-bar-" + theme, world, docs4(),
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               labStatusBoard1();
                               gModel.tools[1].on = false;
                               gModel.bb.lifted   = true;
                               gModel.lb.pins = labSidePins(0, { { "NewUI_Outfits_Icon", "Outfits" }, { "NewUI_Gestures_Icon", "Gestures" },
                                                                 { "NewUI_Landmarks_Icon", "Landmarks" } });
                               gModel.lb.bar   = true;
                               gModel.lb.lit   = 2;
                               gModel.rb.ghost = 1;
                               gModel.drag     = true;
                               gModel.dragIcon = "llimage(NewUI_Speak_Icon solid)";
                               gModel.dragName = "4 pins";
                               gModel.dropHint = "Let go to add these pins to this bar";
                               dirtyAll();
                               labTopStyle(c, d, 0);
                               placeStand(c, d);
                               placeSides(c, d, 32.f);
                               labGhost(c, d, sspin::Edge::Right, sspin::Style::Fit, sspin::sideLength(4, false), 32.f);
                               labDropHint(c, d, "bar-l");
                               labPlaceDrag(c, d, 30.f, 330.f);
                           } });
        // Snapshot dragged onto the top bar, between Map and Upload: the top bar takes pins one at a time.
        scenes.push_back({ "newui-pins-drag-top-" + theme, world, docs4(),
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               labStatusBoard1();
                               gModel.tools[1].on     = false;
                               gModel.tools[3].lifted = true;
                               gModel.bb.lit          = 1;
                               LabPin gap;
                               gap.label = "Snapshot";
                               gap.icon  = "llimage(NewUI_Camera_Icon solid)";
                               gap.gap   = true;
                               gModel.pins.insert(gModel.pins.begin() + 1, gap);
                               gModel.dropLit  = 2;
                               gModel.lb.pins  = labSidePins(0, { { "NewUI_Outfits_Icon", "Outfits" }, { "NewUI_Gestures_Icon", "Gestures" } });
                               gModel.lb.bar   = true;
                               gModel.lb.lit   = 1;
                               gModel.drag     = true;
                               gModel.dragIcon = "llimage(NewUI_Camera_Icon solid)";
                               gModel.dragName = "Snapshot";
                               dirtyAll();
                               labTopStyle(c, d, 0);
                               placeStand(c, d);
                               placeSides(c, d, 32.f);
                               labPlaceDrag(c, d, 470.f, 30.f);
                           } });
        scenes.push_back({ "newui-pinbar-tip-" + theme, world, { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light) },
                           [light](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.tools[0].off = !light; // Speak: greyed (no voice) in the dark render
                               gModel.tools[3].on  = true;   // Snapshot / camera mode open
                               gModel.tip          = "Speak";
                               gModel.tipWhat      = "Turn your microphone on and off";
                               gModel.tipKey       = light ? "Hold" : "";
                               gModel.tipClick     = light ? "to keep it on, let go to stop" : "Not available now";
                               dirtyAll();
                               place(c, d);
                               placeStand(c, d);
                               placeTip(c, d, 0);
                           } });
        // The three windows together, over both worlds (text contrast on light and dark scenes).
        for (const char* w : { "dark", "light" })
        {
            const std::string ww = w;
            scenes.push_back({ "newui-windows-" + theme + "-on-" + ww, ww,
                               { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light),
                                 themedDoc(SSNewUIWindowDocs::kChatRml, light), peopleDoc(light),
                                 themedDoc(SSNewUIWindowDocs::kInventoryRml, light) },
                               [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   resetState();
                                   gModel.open = false;
                                   dirtyAll();
                                   place(c, d);
                                   const Places s = screenDp(c);
                                   placeWindow(d[2], 12, s.h - 12 - 420, 460, 420, true);
                                   placeWindow(d[3], 12, 56, 340, 420, false);
                                   placeWindow(d[4], s.w - 12 - 360, 56, 360, 560, false);
                               } });
        }
        // The panel frame (task 16; decision 3, board 6): People, Chat and Inventory with the header's
        // more button and close; Inventory's "where it lives" menu open under its more button, classic last.
        scenes.push_back({ "newui-frame-" + theme, world,
                           { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light),
                             themedDoc(SSNewUIWindowDocs::kChatRml, light), peopleDoc(light),
                             themedDoc(SSNewUIWindowDocs::kInventoryRml, light), themedDoc(SSNewUIStatusDocs::kStatusMenuRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.open = false;
                               dirtyAll();
                               place(c, d);
                               const Places s = screenDp(c);
                               placeWindow(d[2], 16, s.h - 48 - 44, 400, 44, false);
                               d[2]->SetClass("min", true); // folded: the header alone
                               placeWindow(d[3], 16, 52, 320, 376, true);
                               placeWindow(d[4], s.w - 16 - 330, 130, 330, 360, false);
                               c->Update();
                               MenuItemSample line;
                               line.sep = true;
                               auto row = [](const char* label, bool tick, bool on)
                               {
                                   MenuItemSample r{ label };
                                   r.tick = tick;
                                   r.on   = on;
                                   return r;
                               };
                               const std::vector<MenuItemSample> rows = { row("Float", true, true), row("Back to its first place", false, false), line,
                                                                          row("Open classic Inventory", false, false) };
                               const float density = c->GetDensityIndependentPixelRatio();
                               Rml::Element* more  = d[4]->GetElementById("wwhere");
                               const int left = more ? int((more->GetAbsoluteLeft() + more->GetOffsetWidth()) / density) - 232 : 0;
                               const int top  = more ? int((more->GetAbsoluteTop() + more->GetOffsetHeight()) / density) + 4 : 0;
                               labPinMenu(c, d, left, top, rows, -1, {});
                           } });
        // Docking (task 17a; decision 3, board 6): People docked in the top-left corner, Chat floating at
        // the bottom left, Inventory dragged by its header toward the bottom-right corner: the corner lit
        // at its own size (the snap preview), the hint above it, the dashed outline where it floated.
        // Then the same layout once let go: Inventory docked in the bottom-right corner.
        for (int docked = 0; docked < 2; ++docked)
            scenes.push_back({ std::string(docked ? "newui-dock-docked-" : "newui-dock-drag-") + theme, world,
                               { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light),
                                 themedDoc(SSNewUIWindowDocs::kChatRml, light), peopleDoc(light),
                                 themedDoc(SSNewUIWindowDocs::kInventoryRml, light), themedDoc(SSNewUIWindowDocs::kDockRml, light) },
                               [docked](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   resetState();
                                   gModel.open = false;
                                   dirtyAll();
                                   place(c, d);
                                   const Places      s    = screenDp(c);
                                   const sswin::Screen area{ 0.f, 36.f, float(s.w), float(s.h) };
                                   // the bottom pin bar folded: its tab at the bottom centre (88 x 12, 4 dp of grace)
                                   const std::vector<sswin::Clear> clear = { { { float(s.w) / 2.f - 48.f, float(s.h) - 16.f, 96.f, 20.f },
                                                                               sswin::Side::Bottom } };
                                   auto dockClasses = [&](Rml::ElementDocument* doc, const sswin::Rect& r)
                                   {
                                       const sswin::Flush f = sswin::flush(area, r);
                                       doc->SetClass("docked", true);
                                       doc->SetClass("edge-l", f.left);
                                       doc->SetClass("edge-r", f.right);
                                       doc->SetClass("edge-b", f.bottom);
                                   };
                                   const sswin::Rect people = sswin::dockedRect(area, sswin::Spot::TopLeft, 320.f, 376.f, clear);
                                   placeWindow(d[3], int(people.x), int(people.y), int(people.w), int(people.h), false);
                                   dockClasses(d[3], people);
                                   placeWindow(d[2], 16, s.h - 48 - 250, 400, 250, false);
                                   const sswin::Rect corner = sswin::dockedRect(area, sswin::Spot::BottomRight, 320.f, 330.f, clear);
                                   LabDock& v = gDock;
                                   v = LabDock{ false, false, false, false, false, false, false, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "", v.handle };
                                   if (docked)
                                   {
                                       placeWindow(d[4], int(corner.x), int(corner.y), int(corner.w), int(corner.h), true);
                                       dockClasses(d[4], corner);
                                   }
                                   else
                                   {
                                       const sswin::Rect panel{ 850.f, 364.f, 320.f, 330.f };
                                       placeWindow(d[4], int(panel.x), int(panel.y), int(panel.w), int(panel.h), true);
                                       d[4]->SetClass("dragging", true);
                                       const sswin::Flush f = sswin::flush(area, corner);
                                       v.snap = true; v.fl = f.left; v.fr = f.right; v.fb = f.bottom;
                                       v.sx = int(corner.x); v.sy = int(corner.y); v.sw = int(corner.w); v.sh = int(corner.h);
                                       v.ghost = true; v.gx = 520; v.gy = 70; v.gw = 320; v.gh = 330;
                                       v.hint = true; v.text = sswin::hintText(sswin::Spot::BottomRight, true);
                                       v.handle.DirtyAllVariables();
                                       d[5]->Show();
                                       c->Update();
                                       const float  dpr = c->GetDensityIndependentPixelRatio();
                                       Rml::Element* h  = d[5]->GetElementById("dhint");
                                       const sswin::Rect at = sswin::hintRect(area, panel, h ? h->GetOffsetWidth() / dpr : 230.f,
                                                                              h ? h->GetOffsetHeight() / dpr : 24.f);
                                       v.hx = int(at.x); v.hy = int(at.y);
                                       v.handle.DirtyAllVariables();
                                       d[5]->PullToFront();
                                       d[4]->PullToFront();
                                   }
                                   if (docked)
                                       v.handle.DirtyAllVariables();
                               } });
        // Task 17b (decision 3, boards 6 and 10): resize from the free edges, stretch, collapse.
        //  - resize: People docked top-left, made wider and taller from its free corner (its grip there), the
        //    pointer on it (the collapse grip shows on its inner edge); Inventory docked bottom-right.
        //  - stretch: Inventory stretched on the right, 392 dp, from under the top bar to the bottom
        //    (board 10's Settings), the pointer on it: the collapse grip at the middle of its inner edge.
        //  - collapsed: People folded to its edge tab on the left edge, centred where it was; Inventory
        //    docked bottom-right; the bottom pin bar's tab, the same shape.
        for (int step = 0; step < 3; ++step)
            scenes.push_back({ std::string(step == 0 ? "newui-dock-resize-" : step == 1 ? "newui-dock-stretch-" : "newui-dock-collapsed-") + theme,
                               world,
                               { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light),
                                 peopleDoc(light), themedDoc(SSNewUIWindowDocs::kInventoryRml, light) },
                               [step](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   resetState();
                                   gModel.open = false;
                                   dirtyAll();
                                   place(c, d);
                                   const Places        s = screenDp(c);
                                   const sswin::Screen area{ 0.f, 36.f, float(s.w), float(s.h) };
                                   const std::vector<sswin::Clear> clear = { { { float(s.w) / 2.f - 48.f, float(s.h) - 16.f, 96.f, 20.f },
                                                                               sswin::Side::Bottom } };
                                   const float dpr = c->GetDensityIndependentPixelRatio();
                                   if (step == 1)
                                   {
                                       d[2]->Hide();
                                       const sswin::Rect inv = sswin::dockedRect(area, sswin::Spot::Right, 392.f, 400.f, clear, true);
                                       labDockState(d[3], area, sswin::Spot::Right, inv, true, false, true);
                                       c->Update();
                                       c->ProcessMouseMove(int((inv.x + 160.f) * dpr), int((inv.y + 100.f) * dpr), 0);
                                       return;
                                   }
                                   const sswin::Rect inv = sswin::dockedRect(area, sswin::Spot::BottomRight, 320.f, 330.f, clear);
                                   labDockState(d[3], area, sswin::Spot::BottomRight, inv, false, false, false);
                                   if (step == 0)
                                   {
                                       // People 320 x 376 dragged out by its free corner 40 x 30 dp
                                       const sswin::Rect shown = sswin::dockedRect(area, sswin::Spot::TopLeft, 320.f, 376.f, clear);
                                       const sswin::DockSize sz = sswin::dockResize(area, sswin::Spot::TopLeft, shown, { 320.f, 376.f, false },
                                                                                    sswin::kEdgeRight | sswin::kEdgeBottom, 40.f, 30.f, 240.f, 160.f, 0.f);
                                       const sswin::Rect people = sswin::dockedRect(area, sswin::Spot::TopLeft, sz.w, sz.h, clear);
                                       labDockState(d[2], area, sswin::Spot::TopLeft, people, false, false, true);
                                       d[2]->PullToFront();
                                       c->Update();
                                       c->ProcessMouseMove(int((people.right() - 8.f) * dpr), int((people.bottom() - 8.f) * dpr), 0);
                                       return;
                                   }
                                   const sswin::Rect was = sswin::dockedRect(area, sswin::Spot::TopLeft, 320.f, 376.f, clear);
                                   const sswin::Rect tab = sswin::edgeTabHit(sswin::edgeTab(area, sswin::Spot::TopLeft, was, clear), sswin::Spot::TopLeft);
                                   labDockState(d[2], area, sswin::Spot::TopLeft, tab, false, true, false);
                                   c->Update();
                                   c->ProcessMouseMove(int(float(s.w) / 2.f * dpr), int(float(s.h) / 2.f * dpr), 0);
                               } });
        // Task 17c (decision 3, rule 8.7, board 6): two panels at one spot as tabs.
        //  - tabs: People and Inventory docked in the top-left corner, People showing, its header holding both
        //    tabs (as ssnewuiwindow.cpp's refreshTabs writes them), Inventory behind it (wtabhid); Chat floats.
        //  - addtab: People docked top-left alone, Inventory dragged by its header to that corner: People's
        //    rect lit as the preview, the hint naming the tab case, the outline where Inventory floated.
        for (int step = 0; step < 2; ++step)
            scenes.push_back({ std::string(step == 0 ? "newui-dock-tabs-" : "newui-dock-addtab-") + theme, world,
                               { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light),
                                 themedDoc(SSNewUIWindowDocs::kChatRml, light), peopleDoc(light),
                                 themedDoc(SSNewUIWindowDocs::kInventoryRml, light), themedDoc(SSNewUIWindowDocs::kDockRml, light) },
                               [step](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   resetState();
                                   gModel.open = false;
                                   dirtyAll();
                                   place(c, d);
                                   const Places        s = screenDp(c);
                                   const sswin::Screen area{ 0.f, 36.f, float(s.w), float(s.h) };
                                   const std::vector<sswin::Clear> clear = { { { float(s.w) / 2.f - 48.f, float(s.h) - 16.f, 96.f, 20.f },
                                                                               sswin::Side::Bottom } };
                                   const sswin::Rect people = sswin::dockedRect(area, sswin::Spot::TopLeft, 320.f, 376.f, clear);
                                   labDockState(d[3], area, sswin::Spot::TopLeft, people, false, false, true);
                                   placeWindow(d[2], 16, s.h - 48 - 250, 400, 250, false);
                                   LabDock& v = gDock;
                                   v = LabDock{ false, false, false, false, false, false, false, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "", v.handle };
                                   if (step == 0)
                                   {
                                       labDockState(d[4], area, sswin::Spot::TopLeft, people, false, false, false);
                                       d[4]->SetClass("wtabhid", true);
                                       d[3]->SetClass("wtabbed", true);
                                       if (Rml::Element* t = d[3]->GetElementById("wdtabs"))
                                           t->SetInnerRML("<div class=\"wdtab on\" wkey=\"people\">People</div>"
                                                          "<div class=\"wdtab\" wkey=\"inventory\">Inventory</div>");
                                       v.handle.DirtyAllVariables();
                                       d[3]->PullToFront();
                                       return;
                                   }
                                   const sswin::Rect panel{ 300.f, 300.f, 320.f, 330.f };
                                   placeWindow(d[4], int(panel.x), int(panel.y), int(panel.w), int(panel.h), true);
                                   d[4]->SetClass("dragging", true);
                                   const sswin::Flush f = sswin::flush(area, people);
                                   v.snap = true; v.fl = f.left; v.fr = f.right; v.fb = f.bottom;
                                   v.sx = int(people.x); v.sy = int(people.y); v.sw = int(people.w); v.sh = int(people.h);
                                   v.ghost = true; v.gx = 560; v.gy = 200; v.gw = 320; v.gh = 330;
                                   v.hint = true; v.text = sswin::tabHintText(true, { "People" });
                                   v.handle.DirtyAllVariables();
                                   d[5]->Show();
                                   c->Update();
                                   const float   dpr = c->GetDensityIndependentPixelRatio();
                                   Rml::Element* h   = d[5]->GetElementById("dhint");
                                   const sswin::Rect at = sswin::hintRect(area, panel, h ? h->GetOffsetWidth() / dpr : 230.f,
                                                                          h ? h->GetOffsetHeight() / dpr : 24.f);
                                   v.hx = int(at.x); v.hy = int(at.y);
                                   v.handle.DirtyAllVariables();
                                   d[5]->PullToFront();
                                   d[4]->PullToFront();
                               } });
        // Round 5 (the maintainer's review of the windows): one panel style docked or floating, and windows
        // pushed mostly off the screen by their grab strip (sswin::clampGrab).
        //  - headers: People and Inventory docked in the top-left corner as tabs (People showing), Inventory
        //    docked alone on the right, Chat floating (active), People floating (inactive): the same surface,
        //    the same header row (more and close 10 dp down), only the docked edges square.
        //  - offscreen: Chat tossed off the left (its buttons and 48 dp of header left), People off the right
        //    (48 dp of its title left), Inventory off the bottom (its header left), all by clampGrab.
        for (int step = 0; step < 2; ++step)
            scenes.push_back({ std::string(step == 0 ? "newui-r5-headers-" : "newui-r5-offscreen-") + theme, world,
                               { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light),
                                 themedDoc(SSNewUIWindowDocs::kChatRml, light), peopleDoc(light),
                                 themedDoc(SSNewUIWindowDocs::kInventoryRml, light), themedDoc(SSNewUIWindowDocs::kInventoryRml, light),
                                 peopleDoc(light) },
                               [step](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   resetState();
                                   gModel.open = false;
                                   dirtyAll();
                                   place(c, d);
                                   const Places        s = screenDp(c);
                                   const sswin::Screen area{ 0.f, 36.f, float(s.w), float(s.h) };
                                   const std::vector<sswin::Clear> clear = { { { float(s.w) / 2.f - 48.f, float(s.h) - 16.f, 96.f, 20.f },
                                                                               sswin::Side::Bottom } };
                                   if (step == 0)
                                   {
                                       const sswin::Rect tl = sswin::dockedRect(area, sswin::Spot::TopLeft, 320.f, 300.f, clear);
                                       labDockState(d[3], area, sswin::Spot::TopLeft, tl, false, false, false);
                                       labDockState(d[4], area, sswin::Spot::TopLeft, tl, false, false, false);
                                       d[4]->SetClass("wtabhid", true);
                                       d[3]->SetClass("wtabbed", true);
                                       if (Rml::Element* t = d[3]->GetElementById("wdtabs"))
                                           t->SetInnerRML("<div class=\"wdtab on\" wkey=\"people\">People</div>"
                                                          "<div class=\"wdtab\" wkey=\"inventory\">Inventory</div>");
                                       const sswin::Rect rt = sswin::dockedRect(area, sswin::Spot::Right, 330.f, 420.f, clear);
                                       labDockState(d[5], area, sswin::Spot::Right, rt, false, false, false);
                                       placeWindow(d[2], 380, 70, 420, 300, true);
                                       placeWindow(d[6], 380, 400, 340, 260, false);
                                       d[2]->PullToFront();
                                       return;
                                   }
                                   d[4]->Hide();
                                   d[6]->Hide();
                                   auto put = [&](Rml::ElementDocument* doc, sswin::Rect r, bool active)
                                   {
                                       r = sswin::clampGrab(r, 200.f, 120.f, 33.f, area);
                                       placeWindow(doc, int(r.x), int(r.y), int(r.w), int(r.h), active);
                                   };
                                   put(d[2], { -2000.f, 200.f, 420.f, 300.f }, true);
                                   put(d[3], { float(s.w) + 500.f, 120.f, 340.f, 420.f }, false);
                                   put(d[5], { 520.f, float(s.h) + 500.f, 360.f, 500.f }, false);
                               } });
        // Each window alone with its menus / completion open (the parity review).
        scenes.push_back({ "newui-navigation-" + theme,world,{themedDoc(SSNewUIDocs::kBarRml,light)},
                           [](Rml::Context* c,const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState(); gModel.open=false; gModel.navOpen=true; gModel.navMode=3;
                               gModel.navSelected=0; gModel.navLabels={"Synthetic destination","Synthetic history"};
                               gModel.navEnabled={1,1}; gModel.navLine={0,0}; dirtyAll(); place(c,d);
                           } });
        for (int state = 0; state < 5; ++state)
            scenes.push_back({ "newui-chat-rail-" + std::to_string(state) + "-" + theme, world,
                {themedDoc(SSNewUIWindowDocs::kChatRml, light)},
                [state](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                {
                    resetState(); gModel.open=false;
                    if (state == 2)
                        for (unsigned i=0;i<18;++i) gModel.chat.v.tabs.push_back({"Synthetic contact "+std::to_string(i),int(i%4),true});
                    dirtyAll(); place(c,d); placeWindow(d[0],40,60,680,620,true);
                    d[0]->SetAttribute("rail-test-state",state);
                }});
        for (int popup=0;popup<2;++popup)
            scenes.push_back({ "newui-chat-card-policy-" + std::to_string(popup) + "-" + theme,world,
                {themedDoc(SSNewUIWindowDocs::kChatRml,light)},
                [popup](Rml::Context* c,const std::vector<Rml::ElementDocument*>& d)
                {
                    resetState(); gModel.open=false; gModel.chat.v.grouped=true; gModel.chat.v.msgs.clear();
                    for (int i=0;i<4;++i)
                    {
                        Line line=labLine(); line.displaySender=i==0?"Synthetic system":i==1?"Synthetic object":"Example Friend";
                        line.time="14:0"+std::to_string(i); line.groupHead=i!=3; line.sys=i==0; line.object=i==1;
                        line.rich="A name link: <span class=\"chatlink\" chat-url=\"secondlife:///app/agent/00000000-0000-0000-0000-000000000001/about\">Example Person</span>";
                        line.cardPresent=i==2 && ssnewui::inlineAvatarCardAllowed(!line.sys && !line.object);
                        line.cardAvatarUrl="secondlife:///app/agent/00000000-0000-0000-0000-000000000001/about";
                        line.cardTitle="Example Person"; line.cardText="Synthetic profile, shown only for a person posting a name.";
                        gModel.chat.v.msgs.push_back(std::move(line));
                    }
                    dirtyAll(); place(c,d); placeWindow(d[0],40,60,680,620,true);
                    d[0]->SetAttribute("timestamp-test",popup ? 3 : 0);
                    if(popup) d[0]->SetAttribute("hover-card-test",1);
                }});
        // Boards 7a-7c: the Chat panel collapsed (Contacts pointed at, its tooltip), expanded on a conversation,
        // and Contacts docked in the top-left corner with a row pointed at. The board's names and lines.
        // Board 21 (decision 21 A; board == 3): Contacts with what each friend lets you do at the row's right, and
        // Wren's card open beside her row (a rest on it).
        for (int board = 0; board < 4; ++board)
            scenes.push_back({ board == 3 ? std::string("newui-contactperms-") + theme : std::string("newui-chat7") + char('a' + board) + "-" + theme, world,
                               board == 3 ? std::vector<std::string>{ themedDoc(SSNewUIWindowDocs::kChatRml, light), themedDoc(SSNewUIPersonDocs::kPersonRml, light) }
                                          : std::vector<std::string>{ themedDoc(SSNewUIWindowDocs::kChatRml, light) },
                [board, light](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                {
                    resetState(); gModel.open = false;
                    sschat::View& x = gModel.chat.v;
                    x.stamps = false; x.older = false;
                    const auto person = [](const char* name, float hue, int unread, bool fr, bool on, bool off)
                    {
                        Tab t; t.name = name; t.unread = unread; t.closable = true; t.friendFlag = fr; t.online = on; t.offline = off;
                        t.initials = sschat::initials(name, 2); t.initial = sschat::initials(name, 1);
                        t.disc = sschat::discDecorator(uint32_t(hue)); t.count = sschat::countLabel(unread);
                        return t;
                    };
                    Tab nearby; nearby.name = "Nearby chat"; nearby.nearby = true;
                    Tab lantern; lantern.name = "Lantern Walk Volunteers"; lantern.closable = true; lantern.group = true; lantern.unread = 1; lantern.count = "@1";
                    x.tabs = { nearby, lantern, person("Wren Halloway", 200, board == 1 ? 0 : 2, true, true, false),
                               person("Pip Larkspur", 28, 0, false, false, false), person("Clover Dunmore", 50, 0, true, false, true) };
                    const std::string text = light ? "#1b1d22ff" : "#e8eaedff", sys = light ? "#5c636dff" : "#9aa1aaff",
                                      obj = light ? "#9a5a00ff" : "#f2b25cff", emote = light ? "#1e7a36ff" : "#7dd98fff";
                    const auto line = [&](const char* from, const char* what, const std::string& color, bool em = false, bool object = false)
                    {
                        Line l = labLine(); l.from = from; l.displaySender = from; l.text = what; l.rich = SSNewUIKit::escapeText(what); l.color = color;
                        l.emote = em; l.object = object; l.sys = color == sys;
                        return l;
                    };
                    if (board == 1)
                    {
                        x.current = 2; x.colWide = true; x.colW = 170.f; x.peer = "Wren Halloway"; x.hint = "Message Wren Halloway";
                        x.msgs = { line("Wren Halloway: ", "coming to the lantern walk?", text), line("You: ", "wouldn't miss it", text),
                                   line("Wren Halloway: ", "lovely. meet at the tower at 9?", text), line("You: ", "see you there", text) };
                    }
                    else
                    {
                        x.msgs = { line("Tamsin Reed: ", "who brought the bunting?", text), line("Otto Brindle", " hangs a lantern on the bridge railing", emote, true),
                                   line("Lantern Vendor: ", "your Paper Lantern is ready", obj, false, true), line("", "Second Life: Juniper Vale is online", sys),
                                   line("Fern Ashcombe: ", "the walk starts at the tower, right?", text), line("You: ", "yes, I'll bring two", text) };
                    }
                    if (board == 0)
                    {
                        x.tipOn = true; x.tipName = "Contacts"; x.tipCap = "Find a friend or group to talk to"; x.tipX = 68.f; x.tipY = 47.f;
                    }
                    if (board >= 2)
                    {
                        x.contactsOn = true; x.peer = "Contacts";
                        std::vector<sschat::Person> friends = { { "w", "Wren Halloway", "", true, 2 }, { "j", "Juniper Vale", "", true, 0 },
                            { "a", "Aria Moonbeam", "", true, 0 }, { "r", "Rowan Ellery", "", true, 0 }, { "m", "Marigold Finch", "", true, 0 },
                            { "f", "Fern Ashcombe", "", true, 0 } };
                        for (int i = 0; i < 31; ++i) friends.push_back({ "o" + std::to_string(i), "Offline " + std::to_string(i), "", false, 0 });
                        std::vector<sschat::Group> groups = { { "1", "Lantern Walk Volunteers", "", 1 }, { "2", "Moonlit Markets", "", 0 },
                            { "3", "Starfall Residents", "", 0 }, { "4", "Tea Garden Society", "", 0 }, { "5", "Night Owls Photo Club", "", 0 },
                            { "6", "Harbour Builders", "", 0 } };
                        for (int i = 0; i < 35; ++i) groups.push_back({ "x" + std::to_string(i), "Zz group " + std::to_string(i), "", 0 });
                        const float hues[] = { 200, 150, 265, 0, 40, 120 };
                        for (const auto& row : sschat::contactRows(friends, groups, "", sschat::ContactsView{}))
                        {
                            KRow k; k.kind = int(row.kind); k.label = row.label; k.count = row.count; k.open = row.open;
                            k.groups = row.kind == sschat::RowKind::Header && row.section == sschat::Section::Groups;
                            if (row.kind == sschat::RowKind::Friend)
                            {
                                const std::string& id = friends[row.index].id;
                                const size_t order = std::string("wjarmf").find(id[0]);
                                k.initial = sschat::initials(row.label, 1);
                                k.disc = sschat::discDecorator(uint32_t(order < 6 ? hues[order] : 90.f));
                                k.offline = !friends[row.index].online;
                                k.count = sschat::countLabel(friends[row.index].unread);
                            }
                            if (row.kind == sschat::RowKind::Group) k.count = groups[row.index].unread ? "@1" : "";
                            if (board == 3 && row.kind == sschat::RowKind::Friend)
                            {
                                // board 21's friends: what each lets you do (pin: find them on the map; pencil: edit their objects)
                                const std::string& id = friends[row.index].id;
                                const sscontact::Grants g{ id == "w" || id == "a" || id == "r" || id == "f" || id[0] == 'o',
                                                           id == "a" || id == "m" || id == "f" || id == "o1" };
                                const sscontact::MarkTips tips = sscontact::markTips(sscontact::marks(true, true, g));
                                k.person = id; k.mapTip = tips.map; k.editTip = tips.edit;
                            }
                            x.krows.push_back(std::move(k));
                        }
                        // the board's order (alphabetical in the build: the rows here keep the board's sample)
                    }
                    gModel.chat.title = x.peer;
                    dirtyAll(); place(c, d);
                    const Places s = screenDp(c);
                    const float dpr = c->GetDensityIndependentPixelRatio();
                    if (board >= 2)
                    {
                        const sswin::Screen area{ 0.f, 36.f, float(s.w), float(s.h) };
                        labDockState(d[0], area, sswin::Spot::TopLeft, { 0.f, 36.f, 428.f, 480.f }, false, false, true);
                        c->Update();
                        if (board == 3)
                        {
                            // Wren's card beside her row, level with it (ssperson::placeBeside, top offset 0)
                            int wren = 1;
                            for (size_t i = 0; i < x.krows.size(); ++i)
                                if (x.krows[i].label == "Wren Halloway") wren = int(i);
                            Rml::Element* row = d[0]->GetElementById("contactOption-" + std::to_string(wren));
                            labPersonSample(true);
                            gPerson.handle.DirtyAllVariables();
                            if (row)
                            {
                                // beside the panel, level with the row (ssnewuichat.cpp openCardBeside: the window, the row's offset)
                                const ssperson::Rect r{ d[0]->GetAbsoluteLeft() / dpr, d[0]->GetAbsoluteTop() / dpr, d[0]->GetOffsetWidth() / dpr,
                                                        d[0]->GetOffsetHeight() / dpr };
                                const ssperson::Pos p = ssperson::placeBeside(r, ssperson::kCardW, 260.f, { 0.f, 36.f, float(s.w), float(s.h) },
                                                                              (row->GetAbsoluteTop() - d[0]->GetAbsoluteTop()) / dpr);
                                placeIn(d[1], "pcard", int(std::lround(p.x)), int(std::lround(p.y)));
                                c->ProcessMouseMove(int((row->GetAbsoluteLeft() + 60.f * dpr)), int(row->GetAbsoluteTop() + 8.f * dpr), 0);
                            }
                            return;
                        }
                        if (Rml::Element* row = d[0]->GetElementById("contactOption-3"))
                            c->ProcessMouseMove(int((row->GetAbsoluteLeft() + 60.f * dpr)), int(row->GetAbsoluteTop() + 8.f * dpr), 0);
                        return;
                    }
                    placeWindow(d[0], 24, s.h - 48 - 288, 428, 288, true);
                    c->Update();
                    c->ProcessMouseMove(int(float(s.w) * dpr) - 2, 2, 0); // nothing pointed at (a scene before may have)
                    if (board == 0)
                        if (Rml::Element* row = d[0]->GetElementById("colContacts"))
                            c->ProcessMouseMove(int(row->GetAbsoluteLeft() + 20.f * dpr), int(row->GetAbsoluteTop() + 20.f * dpr), 0);
                } });
        // The stream (decision 6.6): at rest with the Chat panel closed (in its place, 24 dp in and 48 dp up,
        // board 2's lines), beside the open panel (board 7a: to its right, level with its bottom), and pointed
        // at (board 8's lines: held in place, the grip on the top line, the pill counting two new lines).
        // Steps 3 and 4: the line Enter opens with the panel closed (owner, 2026-11-30): on nearby chat with a word
        // typed, and answering an IM (Tab: the "To:" chip, its lines marked).
        for (int step = 0; step < 5; ++step)
            scenes.push_back({ std::string(step == 0 ? "newui-stream-closed-" : step == 1 ? "newui-stream-beside-" : step == 2 ? "newui-stream-paused-"
                                           : step == 3 ? "newui-stream-line-" : "newui-stream-reply-") + theme,
                               world, { themedDoc(SSNewUIWindowDocs::kChatRml, light), themedDoc(SSNewUIStreamDocs::streamRml(), light) },
                [step, light](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                {
                    resetState(); gModel.open = false;
                    const std::string text = light ? "#1b1d22ff" : "#e8eaedff", sys = light ? "#5c636dff" : "#9aa1aaff",
                                      obj = light ? "#9a5a00ff" : "#f2b25cff", emote = light ? "#1e7a36ff" : "#7dd98fff";
                    const auto line = [](const char* who, const char* what, const std::string& color, bool o = false, bool em = false, int count = 1)
                    {
                        LabStreamLine l; l.who = who; l.sep = who[0] && !(em && what[0] == '\'') ? " " : ""; l.text = what; l.color = color;
                        l.obj = o; l.tinted = o || em; l.fold = ssstream::foldLabel(count);
                        return l;
                    };
                    LabStream& x = gStream;
                    if (step == 0)
                        x.lines = { line("Fern Ashcombe:", "the walk starts at the tower, right?", text), line("Otto Brindle:", "yes, at 9, bring a lantern", text),
                                    line("Lantern Vendor:", "your Paper Lantern is ready", obj, true), line("", "Second Life: Aria Moonbeam is online", sys) };
                    else if (step == 1)
                        x.lines = { line("Otto Brindle", "hangs a lantern on the bridge railing", emote, false, true), // (the newest five: board 7a draws six)
                                    line("Lantern Vendor:", "your Paper Lantern is ready", obj, true), line("", "Second Life: Juniper Vale is online", sys),
                                    line("Fern Ashcombe:", "the walk starts at the tower, right?", text), line("You:", "yes, I'll bring two", text) };
                    else if (step == 2)
                        x.lines = { line("Pip Larkspur:", "WOOOO", text, false, false, 6), line("Loft Greeter:", "welcome to the loft. Tonight: the lantern walk at 9", obj, true),
                                    line("Juniper Vale:", "your loft looks lovely", text), line("Pip Larkspur:", "is the music starting soon?", text) };
                    else
                    {
                        x.lines = { line("Fern Ashcombe:", "the walk starts at the tower, right?", text), line("Otto Brindle:", "yes, at 9, bring a lantern", text),
                                    line("Wren Halloway:", "are you coming to the lantern walk?", text) };
                        LabStreamLine& im = x.lines.back();
                        im.tag = "IM"; im.im = true; im.lock = true; im.to = step == 4;
                    }
                    x.lineOpen        = step >= 3;
                    x.lineText        = step == 3 ? "on my way" : "";
                    x.lineTo          = step == 4 ? "To: Wren Halloway" : "";
                    x.linePlaceholder = step == 4 ? "Reply" : "Message nearby";
                    x.lineTabWord     = step == 4 ? "next" : step == 3 ? "reply" : "";
                    x.lines.front().first = true;
                    x.lines.back().last   = true;
                    x.grip = step == 2;
                    x.pill = step == 2 ? "2 new lines" : "";
                    x.handle.DirtyAllVariables();
                    dirtyAll(); place(c, d);
                    const Places          s = screenDp(c);
                    const ssstream::Area  a{ float(s.w), float(s.h), 44.f };
                    const ssstream::Box   panel{ 24.f, float(s.h) - 48.f - 288.f, 428.f, 288.f }; // the Chat panel's first place
                    if (step == 1)
                    {
                        gModel.chat.v.stamps = false;
                        placeWindow(d[0], 24, s.h - 48 - 288, 428, 288, false);
                    }
                    else
                        d[0]->Hide();
                    placeStream(d[1], ssstream::follow(a, step == 1 ? ssstream::Dock::Floating : ssstream::Dock::Closed, panel, true));
                    c->Update();
                    const float dpr = c->GetDensityIndependentPixelRatio();
                    c->ProcessMouseMove(int(float(s.w) * dpr) - 2, 2, 0);
                    if (step == 2)
                        if (Rml::Element* wrap = d[1]->GetElementById("stream"); wrap && wrap->GetNumChildren() > 3)
                            if (Rml::Element* ln = wrap->GetChild(3))
                                c->ProcessMouseMove(int(ln->GetAbsoluteLeft() + 120.f * dpr), int(ln->GetAbsoluteTop() + 10.f * dpr), 0);
                } });
        scenes.push_back({ "newui-chat-grouped-" + theme,world,{themedDoc(SSNewUIWindowDocs::kChatRml,light)},
                           [](Rml::Context* c,const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState(); gModel.open=false; gModel.chat.v.grouped=true;
                               dirtyAll(); place(c,d); placeWindow(d[0],40,60,520,440,true);
                           } });
        scenes.push_back({ "newui-chat-" + theme, world, { themedDoc(SSNewUIDocs::kToolsRml, light), themedDoc(SSNewUIWindowDocs::kChatRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.open = false;
                               gModel.chat.v.line    = "see you at the meeting, Ad";
                               gModel.chat.v.suggestRows = { { std::string(), "Ada Lovelace" } };
                               dirtyAll();
                               place(c, d);
                               placeWindow(d[1], 40, 60, 520, 440, true);
                           } });
        // A long line scrolled in its field with a misspelled word scrolled off its left (in-game: its underline
        // and the word were drawn beside the field): nothing of the spell copy shows outside the field.
        scenes.push_back({ "newui-chat-spell-scrolled-" + theme, world, { themedDoc(SSNewUIWindowDocs::kChatRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.open = false;
                               gModel.chat.v.line  = "the avsitter one, it's public and used by a lot of furniture. I have a slightly modified version because I needed them for special neeeds";
                               gModel.chat.v.spell = { { "the ", false }, { "avsitter", true },
                                                     { " one, it's public and used by a lot of furniture. I have a slightly modified version because I needed them for special ", false },
                                                     { "neeeds", true } };
                               dirtyAll();
                               place(c, d);
                               placeWindow(d[0], 40, 60, 520, 440, true);
                               // the caret at the end scrolls the field; the copy follows as followFieldScroll does
                               auto* input = rmlui_dynamic_cast<Rml::ElementFormControlInput*>(d[0]->GetElementById("chatLine"));
                               c->Update();
                               if (input) { input->Focus(); input->SetSelectionRange(100000, 100000); }
                               c->Update(); c->Render(); c->Update();
                               if (Rml::Element* text = d[0]->GetElementById("spellText"); text && input)
                                   text->SetProperty("left", std::to_string(-input->GetScrollLeft() / c->GetDensityIndependentPixelRatio()) + "dp");
                           } });
        // Find in the conversation (Ctrl+F): the bar above the log, "1 of 3", every match a soft accent box behind its
        // letters, the current (newest) one stronger, "Search older messages" under the bar. The viewer measures the
        // laid-out letters (ssnewuitextselect); the lab marks the matched words with a span and measures that.
        scenes.push_back({ "newui-chat-find-" + theme, world, { themedDoc(SSNewUIWindowDocs::kChatRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.open = false;
                               sschat::View& ch = gModel.chat.v;
                               Line extra = ch.msgs.back();
                               extra.from = "Brook Hollow: "; extra.displaySender = "Brook Hollow"; extra.time = "14:07"; extra.color = "#dce1e8ff";
                               extra.text = extra.rich = "The meeting moved to the Meeting Hall, by the way";
                               extra.self = false; extra.sys = false; extra.emote = false;
                               ch.msgs.push_back(extra);
                               ch.findOn = true; ch.findQuery = "meeting"; ch.findLabel = "1 of 3"; ch.findOlderOn = true;
                               for (Line& m : ch.msgs) // the matched words, case-insensitively
                               {
                                   std::string lower = m.rich, out;
                                   for (char& ch2 : lower) ch2 = char(std::tolower(static_cast<unsigned char>(ch2)));
                                   size_t at = 0, from = 0;
                                   while ((at = lower.find("meeting", from)) != std::string::npos)
                                   {
                                       out += m.rich.substr(from, at - from) + "<span class=\"fm\">" + m.rich.substr(at, 7) + "</span>";
                                       from = at + 7;
                                   }
                                   m.rich = out + m.rich.substr(from);
                               }
                               dirtyAll();
                               place(c, d);
                               placeWindow(d[0], 40, 60, 520, 440, true);
                               c->Update(); c->Render(); c->Update();
                               const float dp = c->GetDensityIndependentPixelRatio();
                               Rml::ElementList marks;
                               d[0]->GetElementsByClassName(marks, "fm");
                               for (size_t k = 0; k < marks.size(); ++k)
                               {
                                   Rml::Element* msg = marks[k];
                                   while (msg && !msg->IsClassSet("msg")) msg = msg->GetParentNode();
                                   const int index = msg ? msg->GetAttribute<int>("line-index", -1) : -1;
                                   if (index < 0 || size_t(index) >= ch.msgs.size()) continue;
                                   FindBox b;
                                   b.x = (marks[k]->GetAbsoluteLeft() - msg->GetAbsoluteLeft()) / dp;
                                   b.y = (marks[k]->GetAbsoluteTop() - msg->GetAbsoluteTop()) / dp;
                                   b.w = marks[k]->GetOffsetWidth() / dp;
                                   b.h = marks[k]->GetOffsetHeight() / dp;
                                   b.cur = k + 1 == marks.size(); // the newest
                                   ch.msgs[size_t(index)].findr.push_back(b);
                               }
                               dirtyAll();
                               c->Update();
                           } });
        for (int state = 0; state < 4; ++state)
            scenes.push_back({ "newui-picker-" + std::to_string(state) + "-" + theme, world,
                { themedDoc(SSNewUIWindowDocs::kChatRml, light) },
                [state](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                {
                    resetState();
                    if (state == 3)
                    {
                        // The live path opens an existing, laid-out document, unlike
                        // a screenshot whose picker starts visible before first layout.
                        dirtyAll(); place(c,d); placeWindow(d[0],40,60,600,600,true);
                        c->Update();
                    }
                    // (the picker it drew is gone from the document: the scene keeps the window, as the viewer shows it)
                    dirtyAll(); place(c,d); placeWindow(d[0],40,60,600,600,true);
                } });
        scenes.push_back({ "newui-friends-" + theme, world, { peopleDoc(light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState(); gModel.open = false;
                               gModel.people.active = true; gModel.people.v.view = 0;
                               for (size_t i = 0; i < 7; ++i)
                               {
                                   auto& row = gModel.people.v.rows[i];
                                   row.name = "Example Friend " + std::to_string(i + 1);
                                   row.online = i < 4; row.offline = !row.online; row.friendFlag = true;
                                   row.sub.clear();
                               }
                               dirtyAll(); place(c, d); placeWindow(d[0],40,60,520,520,true);
                           } });
        scenes.push_back({ "newui-people-" + theme, world, { themedDoc(SSNewUIDocs::kToolsRml, light), peopleDoc(light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.open          = false;
                               gModel.people.active = true;
                               std::vector<ssparts::MenuRow> rows; // People's menu as the window's (decision 26)
                               for (const Item& i : gModel.people.menu)
                               {
                                   ssparts::MenuRow r;
                                   r.label = i.label;
                                   r.off   = !i.on;
                                   rows.push_back(r);
                               }
                               ssparts::menuViewOf(rows, 130.f, 160.f, 360.f, 520.f, gModel.people.wmenu, 32.f);
                               dirtyAll();
                               place(c, d);
                               placeWindow(d[1], 40, 60, 360, 520, true);
                           } });
        // The Menu as board 3 draws it (World open, the pointer on Mini-map's pin), with Status bar
        // open, and the keyboard in Me's second column with Advanced and Develop shown.
        for (int variant = 0; variant < 4; ++variant)
            scenes.push_back({ std::string(variant == 0 ? "newui-menu-board3-" : variant == 1 ? "newui-menu-status-" : variant == 2 ? "newui-menu-keys-"
                                                                                                                : "newui-menu-sub-") + theme, world,
                               { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIStatusDocs::kStatusRml, light),
                                 themedDoc(SSNewUIStatusDocs::kStatusMenuRml, light) },
                               [variant](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   resetState();
                                   labStatusBoard1();
                                   gModel.open = false;
                                   dirtyAll();
                                   labPlaceTopBar(c, { d[0], d[1] }, 4.f);
                                   labMenuBoard3(c, d, variant);
                               } });
        for (int append=0;append<2;++append)
            for (const std::string surface : {"chat","rail","picker","people","card","request"})
                scenes.push_back({"newui-display-names-"+surface+"-"+std::to_string(append)+"-"+theme,world,
                    {(surface=="people" ? peopleDoc(light) : themedDoc(SSNewUIWindowDocs::kChatRml,light))},
                    [append,surface](Rml::Context* c,const std::vector<Rml::ElementDocument*>& d)
                    {
                        resetState(); gModel.open=false;
                        const auto label=ssnewui::newuiAvatarName("Aurora Moonflower","example.tester",false,bool(append));
                        gModel.chat.v.peer=label; gModel.chat.v.grouped=true; gModel.chat.v.older=false;
                        for (auto& message:gModel.chat.v.msgs)
                        {
                            if (!message.sys && !message.object) { message.displaySender=label; message.from=label+": "; }
                            message.rich="Hello <span class=\"chatlink\">"+SSNewUIKit::escapeText(label)+"</span>, welcome back.";
                            message.cardTitle=label;
                        }
                        if (!gModel.chat.v.tabs.empty()) gModel.chat.v.tabs[0].nearby=true;
                        for (auto& tab:gModel.chat.v.tabs) if (!tab.nearby && !tab.group) tab.name=label;
                        for (auto& row:gModel.people.v.rows) if (!row.group) row.name=label;
                        gModel.chat.active=true; gModel.people.active=true;
                        if (surface=="request" && !gModel.chat.v.msgs.empty())
                        {
                            auto& message=gModel.chat.v.msgs.back();
                            message.rich=SSNewUIKit::escapeText(label)+" has offered to teleport you.";
                            message.requestPresent=true; message.requestId="synthetic-request";
                            message.requestButtons={{"Teleport","Teleport",false},{"Cancel","Cancel",false}};
                        }
                        dirtyAll(); place(c,d); placeWindow(d[0],40,60,600,580,true);
                        c->Update();
                        if(surface=="rail") d[0]->SetAttribute("rail-test-state",1);
                        if(surface=="card")
                        {
                            auto* popup=ssnewui::avatarHoverCard(d[0],label,"Synthetic resident profile",gIcons+"/fixture-avatar-1.png",1);
                            c->Update(); ssnewui::positionAvatarHoverCard(d[0],popup,260,200);
                        }
                    }});
        const std::vector<std::string> requestKinds={"teleport-offer","teleport-request","friendship","inventory","group-invite","group-notice","payment","debit-permission","restriction-permission"};
        for(size_t kind=0;kind<requestKinds.size();++kind)
            for(int answered=0;answered<2;++answered)
                scenes.push_back({"newui-chat-request-"+requestKinds[kind]+"-"+std::to_string(answered)+"-"+theme,world,
                    {themedDoc(SSNewUIWindowDocs::kChatRml,light)},
                    [kind,answered](Rml::Context* c,const std::vector<Rml::ElementDocument*>& d)
                    {
                        resetState(); gModel.open=false; gModel.chat.v.msgs.clear(); gModel.chat.v.older=false;
                        Line line=labLine(); line.sys=true; line.time="14:00"; line.requestPresent=true; line.requestId="synthetic-request";
                        switch(kind)
                        {
                        case 0: line.text="Example Friend has offered to teleport you to a synthetic destination. Accepting will move your avatar."; line.requestButtons={{"Teleport","Teleport"},{"Cancel","Cancel"}}; break;
                        case 1: line.text="Example Friend would like you to offer them a teleport. Send a teleport offer?"; line.requestButtons={{"Yes","Yes"},{"No","No"}}; break;
                        case 2: line.text="Example Friend is offering friendship. Would you like to become friends?"; line.requestButtons={{"Accept","Accept"},{"Decline","Decline"}}; break;
                        case 3: line.text="Example Friend has given you a synthetic notecard: Example information."; line.requestButtons={{"Accept","Accept"},{"Show","Show"},{"Discard","Discard"},{"Mute","Block"}}; break;
                        case 4: line.text="Example Builders invites you to join their group. The membership fee is L$25."; line.requestButtons={{"Join","Join"},{"Decline","Decline"},{"Info","Info"}}; break;
                        case 5: line.text="Topic: Example meeting. Message: A synthetic group notice with an attached notecard."; line.requestButtons={{"__group_show","Show Example meeting notecard"},{"__group_ok","OK"}}; break;
                        case 6: line.text="Confirm that you want to pay L$250 to Example Friend."; line.requestButtons={{"OK_okcancelignore","Pay"},{"Cancel_okcancelignore","Cancel"}}; break;
                        case 7: line.text="Warning: Synthetic object requests permission to debit your account. Do not allow access unless you fully understand why it needs access to your account."; line.requestButtons={{"Grant","Allow total access"},{"Deny","Deny"}}; break;
                        default: line.text="Example Friend requests a list of your current RLV restrictions. Allow this request?"; line.requestButtons={{"Allow","Allow"},{"Always Allow","Always Allow"},{"Deny","Deny"}}; break;
                        }
                        if(answered)
                        {
                            line.requestStatus=kind==5?"Attachment received; answered":"Answered: "+line.requestButtons.front().label;
                            for(auto& button:line.requestButtons) button.disabled=true;
                        }
                        line.rich=SSNewUIKit::escapeText(line.text); gModel.chat.v.msgs.push_back(std::move(line));
                        dirtyAll(); place(c,d); placeWindow(d[0],40,60,600,500,true);
                    }});
        for (int state=0;state<4;++state)
            scenes.push_back({ "newui-chat-im-zoom-"+std::to_string(state)+"-"+theme,world,
                {themedDoc(SSNewUIWindowDocs::kChatRml,light)},
                [state](Rml::Context* c,const std::vector<Rml::ElementDocument*>& d)
                {
                    resetState(); gModel.open=false; gModel.chat.v.peer="Example Friend"; gModel.chat.v.current=1;
                    dirtyAll(); place(c,d); placeWindow(d[0],40,60,600,620,true);
                    if(state>=2) d[0]->SetAttribute("rail-test-state",1);
                    if(state==3)
                    {
                        dirtyAll();
                    }
                }});
        scenes.push_back({ "newui-chat-link-menu-"+theme,world,
            {themedDoc(SSNewUIWindowDocs::kChatRml,light),themedDoc(SSNewUIStatusDocs::kStatusMenuRml,light)},
            [](Rml::Context* c,const std::vector<Rml::ElementDocument*>& d)
            {
                resetState(); gModel.open=false; gModel.chat.v.msgs.clear();
                Line line=labLine(); line.displaySender="Synthetic object"; line.object=true; line.avatarUser=false;
                line.groupHead=true; line.time="14:00";
                line.rich="A person mentioned by an object: <span class=\"chatlink\" chat-url=\"secondlife:///app/agent/00000000-0000-0000-0000-000000000002/about\"><span>Example Friend</span></span>";
                gModel.chat.v.msgs.push_back(std::move(line)); gModel.chat.v.grouped=true;
                gModel.menuTitle="Example Friend";
                gModel.menuRows.insert(gModel.menuRows.begin()+3,{"Zoom in"});
                dirtyAll(); placeWindow(d[0],40,60,600,620,true);
                const auto extent=screenDp(c); auto* menu=d[1]->GetElementById("menu");
                menu->SetProperty("right",std::to_string(std::max(8,extent.w-680))+"dp");
                menu->SetProperty("top","280dp");
            }});
        // stage 2: a name's menu as the window's own (decision 26): Reply to, then the classic avatar menu's rows
        scenes.push_back({ "newui-chat-menu-" + theme, world, { chatDoc(light) },
                           [](Rml::Context*, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState(); gModel.open = false;
                               auto row = [](const char* label, const char* keys, bool sep, bool off, bool bad)
                               {
                                   ssparts::MenuRow x;
                                   x.label = label; x.keys = keys; x.sep = sep; x.off = off; x.bad = bad;
                                   return x;
                               };
                               ssparts::MenuRow more = row("More", "", false, false, false);
                               more.sub = { row("Copy name", "", false, false, false), row("Copy UUID", "", false, false, false),
                                            row("Zoom in", "", false, false, false) };
                               // the classic menu's Block/Unblock tick item, as SSNewUIMenus::classicRows makes it: the action it
                               // does now ("Block"), no tick, red (ssparts::asAction, ssparts::classicDestroys)
                               ssparts::MenuRow block = row("Block/Unblock", "", true, false, ssparts::classicDestroys("block_unblock"));
                               block.check = true;
                               ssparts::asAction(block);
                               gModel.chat.wmenu = ssparts::MenuView();
                               ssparts::menuViewOf({ row("Reply to", "", false, false, false), row("View profile", "", true, false, false),
                                                     row("Add friend", "", false, false, false), row("Offer teleport", "", false, false, false),
                                                     row("Pay", "", false, true, false), more, block,
                                                     row("Report", "", false, false, false) }, // (Report is not red: board 8)
                                                   120.f, 120.f, 520.f, 440.f, gModel.chat.wmenu, 32.f);
                               ssparts::menuHover(gModel.chat.wmenu, 0, 5, 520.f, 440.f, 32.f);
                               dirtyAll(); placeWindow(d[0], 40, 60, 520, 440, true);
                           } });
        scenes.push_back({ "newui-chat-cards-" + theme, world, { themedDoc(SSNewUIWindowDocs::kChatRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState(); gModel.open = false;
                               gModel.chat.v.msgs.resize(3); gModel.chat.v.older = false;
                               for (size_t index = 0; index < 3; ++index)
                               {
                                   auto& line = gModel.chat.v.msgs[index];
                                   line.cardPresent = line.cardPicture = true;
                                   line.hist = false; line.groupHead = true; line.from = "Example Friend: ";
                                   line.displaySender = "Example Friend"; line.text.clear(); line.rich.clear();
                                   const auto file = index == 1 ? "fixture-avatar-0.png" : (index == 0 ? "fixture-place.png" : "fixture-preview.png");
                                   line.cardImage = "llphoto('" + gIcons + "/" + file + "')";
                               }
                               auto& placeCard = gModel.chat.v.msgs[0];
                               placeCard.rich = "Meet at the example park.";
                               placeCard.cardTitle = "Example Park";
                               placeCard.cardText = "A quiet public garden with a small pond, open paths and places to meet.";
                               auto& profileCard = gModel.chat.v.msgs[1];
                               profileCard.rich = "Here is the profile.";
                               profileCard.cardTitle = "Example Friend";
                               profileCard.cardText = "Resident — Building, exploring and making pictures. Synthetic profile biography.";
                               auto& image = gModel.chat.v.msgs[2];
                               image.rich = "A pasted image URL:"; image.cardIsImage = true;
                               image.cardTitle = "Image"; image.cardText = "Open image";
                               dirtyAll(); placeWindow(d[0], 20, 30, 660, 640, true);
                           } });
        scenes.push_back({ "newui-nearby-" + theme, world, { peopleDoc(light) },
                           [](Rml::Context* c,const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState(); gModel.open=false;
                               gModel.people.v.view=1;
                               gModel.people.v.filterHint="Filter nearby";
                               gModel.people.active=true;
                               dirtyAll(); place(c,d); for (size_t i = 0; i < gModel.people.v.rows.size(); ++i)
                               {
                                   auto& row = gModel.people.v.rows[i];
                                   row.name = "Avatar " + std::to_string(i + 1);
                                   char distance[32];
                                   std::snprintf(distance,sizeof(distance),"%.1f m",double(i + 1) * 7.25);
                                   row.sub = distance;
                                   row.friendFlag = (i % 2 == 0);
                                   row.online = true; row.offline = false;
                               }
                               dirtyAll(); placeWindow(d[0],40,60,520,640,true);
                           } });
        // #703 task 21 (board 9): People at the board's size and place, Nearby with its range groups, friends
        // first (the friend colour, the icon), the first friend selected, and that friend's card beside it.
        scenes.push_back({ "newui-people9-" + theme, world,
                           { peopleDoc(light), themedDoc(SSNewUIPersonDocs::kPersonRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.open = false;
                               PeopleModel& p = gModel.people;
                               p.active = true; p.v.view = 0; p.v.filter.clear(); p.v.filterHint = "Find someone nearby";
                               struct S { const char* n; const char* m; bool f; bool sel; bool head; } rows[] = {
                                   { "Within chat range", "6", false, false, true }, { "Wren Halloway", "3 m", true, true, false },
                                   { "Juniper Vale", "12 m", true, false, false }, { "Fern Ashcombe", "31 m", true, false, false },
                                   { "Pip Larkspur", "8 m", false, false, false }, { "Tamsin Reed", "19 m", false, false, false },
                                   { "Otto Brindle", "24 m", false, false, false }, { "Further away", "3", false, false, true },
                                   { "Hollis Marsh", "52 m", false, false, false }, { "Isla Tanager", "64 m", false, false, false },
                                   { "Basil Fenwick", "88 m", false, false, false } };
                               p.v.rows.assign(48, sspeople::Row());
                               for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i)
                               {
                                   sspeople::Row& r = p.v.rows[i];
                                   r.used = true; r.header = rows[i].head; r.name = rows[i].n; r.sub = rows[i].m;
                                   r.friendFlag = rows[i].f; r.selected = rows[i].sel; r.person = true; r.more = !rows[i].head;
                                   r.initial = std::string(1, rows[i].n[0]);
                               }
                               { float y = 0.f; for (sspeople::Row& r : p.v.rows) { if (!r.used) continue; r.top = y; y += r.header ? 28.f : 22.f; } }
                               p.v.rows[1].more = true; // (the selected row shows its more)
                               p.v.scroll.count = 11; p.v.scroll.thumbH = 0;
                               gModel.people.menu.clear();
                               dirtyAll();
                               place(c, d);
                               placeWindow(d[0], 16, 40, 340, 422, true);
                               labPersonSample(true);
                               gPerson.handle.DirtyAllVariables();
                               placeIn(d[1], "pcard", 372, 72);
                           } });
        // #703 decision 19 (board 19): Nearby grouped by place, friends first in each, the marks after the names
        // (speaking, typing, your notes) and a new account's age chip; the order and lines are sspeople's own.
        scenes.push_back({ "newui-people19-" + theme, world, { peopleDoc(light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.open = false;
                               PeopleModel& p = gModel.people;
                               p.active = true; p.v.view = 0; p.v.filter.clear(); p.v.filterHint = "Find someone nearby";
                               struct S { const char* n; float m; bool f, parcel, region, speak, type, notes; int age; } who[] = {
                                   { "Wren Halloway", 3.f, true, true, true, true, false, false, -1 },
                                   { "Pip Larkspur", 8.f, false, true, true, false, true, false, -1 },
                                   { "Tamsin Reed", 19.f, false, false, true, false, false, false, 900 },
                                   { "Juniper Vale", 12.f, true, true, true, false, false, false, -1 },
                                   { "Otto Brindle", 24.f, false, true, true, false, false, true, 1500 },
                                   { "Fern Ashcombe", 31.f, true, true, true, false, false, false, -1 },
                                   { "Clover Dunmore", 44.f, false, true, true, false, false, false, -1 },
                                   { "Hollis Marsh", 52.f, false, false, true, false, false, false, -1 },
                                   { "Isla Tanager", 64.f, false, false, true, false, false, false, 2 },
                                   { "Basil Fenwick", 88.f, false, false, true, false, false, false, -1 },
                                   { "Sable Quill", 210.f, false, false, false, false, false, false, -1 },
                                   { "Rowan Pike", 140.f, false, false, false, false, false, false, -1 } };
                               std::vector<sspeople::Item> items;
                               for (const S& w : who)
                               {
                                   sspeople::Item i; i.isFriend = w.f; i.dist = w.m; i.onParcel = w.parcel; i.inRegion = w.region; i.id = w.n;
                                   items.push_back(i);
                               }
                               std::vector<size_t> ord = sspeople::order(items, 20.f);
                               std::vector<sspeople::Item> sorted;
                               for (size_t i : ord) sorted.push_back(items[i]);
                               const std::vector<sspeople::Line> ls = sspeople::lines(sorted, 20.f);
                               p.v.rows.assign(48, sspeople::Row());
                               float y = 0.f;
                               for (size_t l = 0; l < ls.size() && l < p.v.rows.size(); ++l)
                               {
                                   sspeople::Row& r = p.v.rows[l];
                                   r.used = true; r.top = y; y += sspeople::lineHeight(ls[l]);
                                   if (ls[l].header)
                                   {
                                       r.header = true; r.name = sspeople::groupLabel(ls[l].group); r.sub = std::to_string(ls[l].count);
                                       continue;
                                   }
                                   const S& w = who[ord[ls[l].item]];
                                   r.name = w.n; r.sub = sspeople::distText(w.m); r.friendFlag = w.f; r.person = true;
                                   r.initial = sspeople::firstLetter(w.n);
                                   const unsigned marks = sspeople::marksShown(w.speak, w.type, w.notes);
                                   r.speakMark = marks & sspeople::kMarkSpeaking; r.typeMark = marks & sspeople::kMarkTyping;
                                   r.noteMark = marks & sspeople::kMarkNotes; r.ageChip = sspeople::ageChip(w.age, 7);
                                   r.marks = marks != 0u || !r.ageChip.empty();
                                   r.selected = std::string(w.n) == "Otto Brindle"; // (the board's pointer is on Otto's row)
                               }
                               p.v.scroll.count = int(ls.size()); p.v.scroll.thumbH = 0;
                               gModel.people.menu.clear();
                               dirtyAll();
                               place(c, d);
                               placeWindow(d[0], 16, 40, 340, 498, true);
                           } });
        // The row's own more (Nearby's radar extras) open on a row, and a search that left one range.
        scenes.push_back({ "newui-people9menu-" + theme, world, { peopleDoc(light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.open = false;
                               PeopleModel& p = gModel.people;
                               p.active = true; p.v.view = 0; p.v.filterHint = "Find someone nearby";
                               p.v.rows.assign(48, sspeople::Row());
                               const char* names[] = { "Pip Larkspur", "Tamsin Reed", "Otto Brindle" };
                               p.v.rows[0].used = true; p.v.rows[0].header = true; p.v.rows[0].name = "Within chat range"; p.v.rows[0].sub = "3";
                               for (size_t i = 0; i < 3; ++i)
                               {
                                   sspeople::Row& r = p.v.rows[i + 1];
                                   r.used = true; r.name = names[i]; r.sub = std::to_string(8 + 11 * i) + " m"; r.initial = std::string(1, names[i][0]);
                                   r.person = true; r.more = true; r.selected = i == 0; r.friendFlag = false;
                               }
                               { float y = 0.f; for (sspeople::Row& r : p.v.rows) { if (!r.used) continue; r.top = y; y += r.header ? 28.f : 22.f; } }
                               p.v.scroll.count = 4;
                               std::vector<ssparts::MenuRow> rows;
                               for (const char* l : { "Zoom in", "Track on map", "Face towards avatar", "Teleport to", "Add to contact set",
                                                      "Copy full name", "Copy UUID", "Render normally", "Do not render", "Render fully" })
                               {
                                   ssparts::MenuRow r;
                                   r.label = l;
                                   rows.push_back(r);
                               }
                               ssparts::menuViewOf(rows, 160.f, 120.f, 340.f, 422.f, p.wmenu, 32.f);
                               dirtyAll();
                               place(c, d);
                               placeWindow(d[0], 16, 40, 340, 422, true);
                           } });
        scenes.push_back({ "newui-nearby-menu-" + theme, world, { peopleDoc(light) },
                           [](Rml::Context* c,const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState(); gModel.open=false; gModel.people.v.view=1;
                               std::vector<ssparts::MenuRow> rows(34);
                               for (auto& r:rows) r.label="Synthetic Nearby action";
                               ssparts::menuViewOf(rows,0.f,0.f,320.f,460.f,gModel.people.wmenu,32.f);
                               dirtyAll(); place(c,d); placeWindow(d[0],40,60,320,460,true);
                           } });
        scenes.push_back({ "newui-inventory-" + theme, world,
                           { themedDoc(SSNewUIDocs::kToolsRml, light), themedDoc(SSNewUIWindowDocs::kInventoryRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               resetState();
                               gModel.open       = false;
                               gModel.inv.active = true;
                               dirtyAll();
                               place(c, d);
                               placeWindow(d[1], 40, 60, 380, 560, true);
                           } });
        // #703 round 3: a script's item menu as the controller builds it (ssinv::itemMenu over the entries the
        // classic rules list for a script: no wear rows, Properties at the top level, More open), and a row's
        // inline rename with the whole name selected.
        for (int variant = 0; variant < 2; ++variant)
            scenes.push_back({ std::string(variant == 0 ? "newui-r3inv-menu-" : "newui-r3inv-rename-") + theme, world,
                               { inventoryDoc(light), themedDoc(SSNewUIStatusDocs::kStatusMenuRml, light) },
                               [variant](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   resetState();
                                   gModel.open       = false;
                                   InvModel& v       = gModel.inv;
                                   v.wmenu           = ssparts::MenuView();
                                   v.active          = true;
                                   v.v.status        = "9 rows  \xc2\xb7  1 selected";
                                   const struct { const char *label, *icon, *twist; int indent; } tree[] = {
                                       { "Objects", "Inv_FolderClosed", "closed", 0 }, { "Scripts", "Inv_FolderOpen", "open", 0 },
                                       { "Door opener", "Inv_Script", "", 14 }, { "Greeter", "Inv_Script", "", 14 },
                                       { "Light switch", "Inv_Script", "", 14 }, { "Sit target", "Inv_Script", "", 14 },
                                       { "Sounds", "Inv_FolderClosed", "closed", 0 }, { "Textures", "Inv_FolderClosed", "closed", 0 },
                                       { "Trash", "Inv_TrashClosed", "closed", 0 } };
                                   for (size_t i = 0; i < v.v.rows.size(); ++i)
                                       v.v.rows[i] = i < sizeof(tree) / sizeof(tree[0])
                                                         ? invRow(tree[i].label, tree[i].icon, tree[i].twist, tree[i].indent, i == 3, false)
                                                         : ssinv::Row();
                                   v.v.scroll.count = 9;
                                   v.v.renaming     = variant == 1;
                                   v.v.renameTop    = 3;
                                   v.v.renameIndent = 14;
                                   v.v.rows[3].editing = variant == 1;
                                   dirtyAll();
                                   place(c, d);
                                   placeWindow(d[0], 40, 60, 380, 400, true);
                                   c->Update();
                                   if (variant == 1)
                                   {
                                       if (auto* in = dynamic_cast<Rml::ElementFormControlInput*>(d[0]->GetElementById("rename")))
                                       {
                                           in->SetValue("Greeter");
                                           in->Focus();
                                           in->Select();
                                       }
                                       d[1]->Hide();
                                       c->Update();
                                       return;
                                   }
                                   // the entries the classic rules list for a script (its bridge's buildContextMenu)
                                   const std::vector<std::pair<std::string, std::string>> listed = {
                                       { "Share", "Share" }, { "Open", "Open" }, { "Properties", "Properties" }, { "thumbnail", "Image..." },
                                       { "Copy Asset UUID", "Copy Asset UUID" }, { "Show in Main Panel", "Show in Main Panel" }, { "Rename", "Rename" },
                                       { "Cut", "Cut" }, { "Copy", "Copy" }, { "Paste", "Paste" }, { "Paste As Link", "Paste As Link" },
                                       { "Replace Links", "Replace Links" }, { "Delete", "Delete" }, { "New folder from selected", "Create folder from selected" },
                                       { "Add to Favorites", "Add to Favorites" }, { "Pin to Toolbar", "Pin to Toolbar" } };
                                   std::vector<std::string> shown;
                                   for (const auto& e : listed) shown.push_back(e.first);
                                   auto row = [&listed](const std::string& name)
                                   {
                                       ssparts::MenuRow r;
                                       for (const auto& e : listed) if (e.first == name) r.label = e.second;
                                       r.off = name == "Paste" || name == "Paste As Link" || name == "Copy Asset UUID"; // nothing copied; no full rights
                                       return r;
                                   };
                                   // stage 2: the window's own menu (decision 26), as SSNewUIMenus::rowsOf gives it, More open
                                   std::vector<ssparts::MenuRow> rows;
                                   int moreAt = -1;
                                   for (const ssinv::MenuSlot& slot : ssinv::itemMenu(shown))
                                   {
                                       ssparts::MenuRow r;
                                       if (slot.isMore)
                                       {
                                           r.label = "More";
                                           for (const std::string& name : slot.more) r.sub.push_back(row(name));
                                           moreAt = int(rows.size());
                                       }
                                       else
                                           r = row(slot.name);
                                       r.sep = slot.lineAbove;
                                       r.bad = slot.bad;
                                       rows.push_back(std::move(r));
                                   }
                                   d[1]->Hide();
                                   // its room is the screen, as SSNewUIWindow::showMenu gives it (the owner, 2026-11-30)
                                   c->Update();
                                   const float r = c->GetDensityIndependentPixelRatio();
                                   const float x0 = d[0]->GetAbsoluteLeft() / r, y0 = d[0]->GetAbsoluteTop() / r;
                                   const ssparts::MenuBounds room{ 4.f - x0, 4.f - y0, float(c->GetDimensions().x) / r - 4.f - x0,
                                                                   float(c->GetDimensions().y) / r - 4.f - y0 };
                                   ssparts::menuViewOf(rows, 160.f, 90.f, room, v.wmenu);
                                   if (moreAt >= 0)
                                       ssparts::menuHover(v.wmenu, 0, moreAt);
                                   dirtyAll();
                                   c->Update();
                               } });
        // #703 task 20 (board 8): the person card at the board's place, and the person menu where the board
        // draws it apart (top right); board 9: a friend's card; and a friend's card with its more menu open.
        scenes.push_back({ "newui-person8-" + theme, world, { themedDoc(SSNewUIPersonDocs::kPersonRml, light) },
                           [](Rml::Context*, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labPersonSample(false);
                               gPerson.menuOn = true;
                               gPerson.items  = { { "Message" }, { "Profile" }, { "Add friend" }, { "Offer teleport" },
                                                  { "More", true, false, true }, { "Copy this line" },
                                                  { "Block", true, true, false, true }, { "Report" } };
                               gPerson.handle.DirtyAllVariables();
                               placeIn(d[0], "pcard", 336, 440);
                               placeIn(d[0], "pmenu", 1056, 80);
                           } });
        scenes.push_back({ "newui-person9-" + theme, world, { themedDoc(SSNewUIPersonDocs::kPersonRml, light) },
                           [](Rml::Context*, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labPersonSample(true);
                               gPerson.handle.DirtyAllVariables();
                               placeIn(d[0], "pcard", 372, 72);
                           } });
        scenes.push_back({ "newui-personmore-" + theme, world, { themedDoc(SSNewUIPersonDocs::kPersonRml, light) },
                           [](Rml::Context*, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labPersonSample(true);
                               gPerson.picOn = true;
                               gPerson.pic   = "llavatar('" + gIcons + "/Default_Outfit_Photo.png')"; // (a sample picture: round)
                               gPerson.face[2].on = false; // offline: Offer teleport greyed, the empty ring
                               gPerson.dot        = 2;
                               gPerson.cap        = "wren.halloway \xc2\xb7 offline";
                               gPerson.menuOn = true;
                               gPerson.items  = { { "Request teleport" }, { "Find on the map" }, { "Call", false }, { "Share an item" },
                                                  { "Invite to a group" }, { "Look at" }, { "Copy name" }, { "Copy profile link" },
                                                  { "Remove friend", true, true, false, true }, { "Block", true, false, false, true },
                                                  { "Report" } };
                               gPerson.handle.DirtyAllVariables();
                               placeIn(d[0], "pcard", 40, 72);
                               placeIn(d[0], "pmenu", 176, 182);
                           } });
        // #703 decision 14 (board 14): the world menu's eight menus at the board's places.
        scenes.push_back({ "newui-worldmenu-" + theme, world, { themedDoc(SSNewUIWorldMenuDocs::kWorldMenuRml, light) },
                           [](Rml::Context*, const std::vector<Rml::ElementDocument*>&) { labWorldMenus(); } });
        // owner 2026-11-29: a friend's Permissions › from the person menu (Wren, from a name) and the world menu.
        scenes.push_back({ "newui-personperms-" + theme, world, { themedDoc(SSNewUIPersonDocs::kPersonRml, light) },
                           [](Rml::Context*, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labPersonSample(true);
                               gPerson.cardOn = false;
                               const ssperson::Facts f = labFriendFacts();
                               const std::vector<ssperson::Item> items = ssperson::menu(f), sub = ssperson::permsMenu(f);
                               gPerson.menuOn   = true;
                               gPerson.subOn    = true;
                               gPerson.items    = labPersonRows(items, ssperson::Act::Permissions);
                               gPerson.subItems = labPersonRows(sub, ssperson::Act::Message);
                               gPerson.handle.DirtyAllVariables();
                               placeIn(d[0], "pmenu", 40, 72);
                               // (its first row level with Permissions, the menu's third row: ssperson::placeSub)
                               placeIn(d[0], "psub", 40 + int(ssperson::kMenuW + ssperson::kSubGapDp), 72 + 2 * int(ssperson::kRowDp));
                           } });
        scenes.push_back({ "newui-worldperms-" + theme, world, { themedDoc(SSNewUIWorldMenuDocs::kWorldMenuRml, light) },
                           [](Rml::Context*, const std::vector<Rml::ElementDocument*>&) { labWorldPerms(); } });
        // #703 The confirm card a chat link asks (in-world 2026-11-29: its address and Copy), one with a long address
        // (the address ellipsised before Copy, the pointer on Copy), and every other variant the card has: the quit
        // question (in-world 2026-11-30: a stray scrollbar beside its one line, its foot off), a text field, a password,
        // a list to pick from (Save outfit), the segmented choice (Save camera preset, new / replace), a long message
        // that scrolls, and three plain buttons with a toggle (Set key binding). The software lab's audit holds each
        // to the card's rules (no stray scrollbar, one left edge, one centre line in the foot, even padding).
        static const char* const kConfirmVariants[] = { "web", "longurl", "quit", "field", "password", "choices",
                                                        "segnew", "segreplace", "long", "keybind", "delete" };
        for (int variant = 0; variant < int(std::size(kConfirmVariants)); ++variant)
            scenes.push_back({ std::string("newui-confirm-") + kConfirmVariants[variant] + "-" + theme, world,
                               { themedDoc(SSNewUIConfirmDocs::kConfirmRml, light) },
                               [variant](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   gConfirm = LabConfirm();
                                   const std::string v = kConfirmVariants[variant];
                                   LabConfirm& m = gConfirm;
                                   const auto plain = [&m](std::vector<LabConfirmButton> b)
                                   {
                                       m.web = false;
                                       m.toggleShown = false;
                                       m.buttons = std::move(b);
                                   };
                                   if (v == "longurl")
                                   {
                                       m.host = "www.example-image-host.com";
                                       m.url  = "https://www.example-image-host.com/albums/2026/november/screenshots/"
                                                "a-very-long-file-name-for-the-sunset-over-the-sim.png?size=original&ref=chat";
                                   }
                                   else if (v == "quit")
                                   {
                                       plain({ { "Don't Quit", false, false, 1 }, { "Quit", true, false, 0 } });
                                       m.paras       = { "Are you sure you want to quit?" };
                                       m.toggleShown = true;
                                   }
                                   else if (v == "field" || v == "password")
                                   {
                                       plain({ { "Cancel", false, false, 1 }, { "OK", true, false, 0 } });
                                       m.title      = v == "field" ? "Create folder" : "Region password";
                                       m.paras      = { v == "field" ? "Enter folder name:" : "This region asks for a password:" };
                                       m.fieldShown = true;
                                       m.password   = v == "password";
                                       m.text       = v == "field" ? "Weekend places" : "secret";
                                       m.maxChars   = 254;
                                   }
                                   else if (v == "choices")
                                   {
                                       plain({ { "Cancel", false, false, 1 }, { "Save", true, false, 0 } });
                                       m.title        = "Save outfit";
                                       m.paras        = { "Save what I'm wearing as a new Outfit:" };
                                       m.fieldShown   = true;
                                       m.text         = "Mira Vale - Weekend wardrobe (new)";
                                       m.maxChars     = 63;
                                       m.choicesShown = true;
                                       m.choiceLabel  = "In folder:";
                                       m.choices      = { "My Outfits", "Casual", "Casual > Summer", "Evening collection",
                                                          "Mira Vale - Weekend wardrobe", "Work", "Work > Studio" };
                                       m.choice       = 3;
                                   }
                                   else if (v == "segnew" || v == "segreplace")
                                   {
                                       plain({ { "Cancel", false, false, 1 }, { "Save", true, false, 0 } });
                                       m.title    = "Save camera preset";
                                       m.segments = { "Save as a new preset", "Replace a preset" };
                                       m.segment  = v == "segreplace";
                                       if (v == "segnew")
                                       {
                                           m.fieldShown  = true;
                                           m.placeholder = "Preset name";
                                           m.text        = "Over the shoulder";
                                           m.maxChars    = 63;
                                       }
                                       else
                                       {
                                           m.choicesShown = true;
                                           m.choices = { "Front View", "Group View", "Over the shoulder", "Rear View", "Studio low" };
                                           m.choice  = 2;
                                       }
                                   }
                                   else if (v == "long")
                                   {
                                       plain({ { "Close", true, false, 0 } });
                                       m.title = "Region restart";
                                       for (int i = 0; i < 3; ++i)
                                           m.paras.insert(m.paras.end(),
                                                          { "The region you are in now is about to restart.",
                                                            "If you stay in this region you will be logged out. Teleport to another region "
                                                            "now, or wait at a safe place: objects you are sitting on are returned to their "
                                                            "owners, and attachments that are not saved may be lost." });
                                   }
                                   else if (v == "delete")
                                   {
                                       // Pose Studio's delete (owner 2026-11-30): planned as the card plans it, Delete
                                       // the action, destructive: last, plain in the bad colour, never Enter; Cancel Esc
                                       const std::vector<ssdialog::Button> form = {
                                           { "OK_okcancelbuttons", "Delete", true }, { "Cancel_okcancelbuttons", "Cancel" } };
                                       std::vector<ssdialog::Button> marked = form;
                                       for (ssdialog::Button& b : marked)
                                           b.destructive = ssdialog::destructive("SLPoseStudioConfirmDelete", b);
                                       const ssdialog::Plan p = ssdialog::plan(marked, true);
                                       std::vector<LabConfirmButton> shown;
                                       for (int i : p.order)
                                           shown.push_back({ marked[size_t(i)].label, i == p.enter, false, i, marked[size_t(i)].destructive });
                                       plain(shown);
                                       m.paras = { "Delete the pose 'Sunset lean'? This removes the file and cannot be undone." };
                                   }
                                   else if (v == "keybind")
                                   {
                                       plain({ { "Set Empty", false, false, 0 }, { "Default", false, false, 1 }, { "Cancel", false, false, 2 } });
                                       m.paras       = { "Press a key to set your trigger.\nAllowed input: Mouse Buttons, Keyboard, Game Controller." };
                                       m.toggleShown = true;
                                       m.toggleLabel = "Apply to all";
                                   }
                                   gConfirmHandle.DirtyAllVariables();
                                   if (v == "longurl")
                                   {
                                       c->Update();
                                       Rml::ElementList b;
                                       d[0]->GetElementsByClassName(b, "fbtn");
                                       for (Rml::Element* e : b)
                                           e->SetPseudoClass("hover", true);
                                   }
                               } });
        // #703 The chat image preview: loaded (its default size, and narrow and tall: the picture fitted, never past
        // 1:1), loading, failed (the reason under the line).
        for (int state = 0; state < 4; ++state)
            scenes.push_back({ std::string(state == 0 ? "newui-imgprev-loaded-" : state == 1 ? "newui-imgprev-loading-"
                                           : state == 2 ? "newui-imgprev-error-" : "newui-imgprev-tall-") + theme, world,
                               { themedDoc(SSNewUIImagePreviewDocs::kImagePreviewRml, light) },
                               [state](Rml::Context*, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   labImageSample(state == 3 ? 0 : state);
                                   if (state == 3)
                                       placeWindow(d[0], 120, 60, 340, 600, true);
                                   else
                                       placeWindow(d[0], 120, 80, 520, 440, true);
                               } });
        // #703 Profile (board 9b): Wren's page at the board's place and size with the Copy menu open; your own
        // page with a changed field (the footer); your page as others see it (the bar).
        scenes.push_back({ "newui-profile9b-" + theme, world, { profileDoc(light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labProfileSample(false, false);
                               placeWindow(d[0], 16, 40, 468, 540, true);
                               labProfileCopyMenu(c, d[0], "pcopy");
                           } });
        // #703 Group (boards 25, 25b): a member's group with the more menu open, a group you are not in, Members, Notices
        // with one open, and New notice's compose card.
        scenes.push_back({ "newui-group-" + theme, world, { groupDoc(light) },
                           [](Rml::Context*, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labGroupSample(true, ssgroup::Tab::About);
                               placeWindow(d[0], 16, 40, 540, 640, true);
                           } });
        scenes.push_back({ "newui-groupmore-" + theme, world, { groupDoc(light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labGroupSample(true, ssgroup::Tab::About);
                               placeWindow(d[0], 16, 40, 540, 640, true);
                               labGroupMoreMenu(c, d[0]);
                           } });
        scenes.push_back({ "newui-groupjoin-" + theme, world, { groupDoc(light) },
                           [](Rml::Context*, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labGroupSample(false, ssgroup::Tab::About);
                               placeWindow(d[0], 16, 40, 540, 420, true);
                           } });
        scenes.push_back({ "newui-groupmembers-" + theme, world, { groupDoc(light) },
                           [](Rml::Context*, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labGroupSample(true, ssgroup::Tab::Members);
                               placeWindow(d[0], 16, 40, 540, 640, true);
                           } });
        scenes.push_back({ "newui-groupnotices-" + theme, world, { groupDoc(light) },
                           [](Rml::Context*, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labGroupSample(true, ssgroup::Tab::Notices);
                               placeWindow(d[0], 16, 40, 540, 640, true);
                           } });
        scenes.push_back({ "newui-groupcompose-" + theme, world, { groupDoc(light) },
                           [](Rml::Context*, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labGroupSample(true, ssgroup::Tab::Notices);
                               gGroup.v.composing = true;
                               gGroup.v.cSubject = "Saturday build jam";
                               gGroup.v.cBody = "Bring a prim and an idea. Sandbox at noon SLT.";
                               gGroup.v.cAttach = "Jam rules (notecard)";
                               gGroup.v.sendOn = true;
                               gGroup.handle.DirtyAllVariables();
                               placeWindow(d[0], 16, 40, 540, 640, true);
                           } });
        // stage 2: Appearance with a row's menu open and the search typed (the kit's clear button); Edit outfit at its
        // narrowest with Undo changes asked in the window
        scenes.push_back({ "newui-outfits-" + theme, world, { outfitsDoc(SSNewUIWindowDocs::kOutfitsRml, "outfits", light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labOutfitsSample();
                               gOutfits.v.filter = "pic";
                               placeWindow(d[0], 40, 40, 320, 480, true);
                               c->Update();
                               auto row = [](const char* label, bool sep, bool off, bool bad)
                               {
                                   ssparts::MenuRow x;
                                   x.label = label; x.sep = sep; x.off = off; x.bad = bad;
                                   return x;
                               };
                               ssparts::MenuRow fav = row("Add to favorites", false, false, false);
                               ssparts::menuViewOf({ row("Replace current outfit", false, false, false), row("Add outfit items", false, false, false),
                                                     row("Take off outfit items", false, true, false), row("Edit outfit", true, false, false),
                                                     row("Save to this outfit", false, false, false), fav, row("Rename outfit", false, false, false),
                                                     row("Delete outfit", true, false, true) },
                                                   180.f, 150.f, 320.f, 480.f, gOutfits.wmenu, 32.f);
                               gOutfits.handle.DirtyAllVariables();
                           } });
        scenes.push_back({ "newui-outfitedit-" + theme, world, { outfitsDoc(SSNewUIWindowDocs::kOutfitEditorRml, "outfitedit", light) },
                           [](Rml::Context*, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labOutfitsSample();
                               placeWindow(d[0], 40, 40, 720, 560, true);
                               ssparts::QuestionQueue q;
                               q.push(ssoutfits::undoQuestion("Undo your changes?", "Put on the worn outfit as it was saved.", "Undo changes",
                                                              "Keep editing", {}));
                               ssparts::viewOf(q, gOutfits.equestion);
                               gOutfits.ehandle.DirtyAllVariables();
                           } });
        // stage 3: Settings on Graphics (nothing waiting, Apply greyed); Settings on Chat and people with a search typed,
        // Changed on, two changes waiting and a restart (the footer's caption)
        scenes.push_back({ "newui-prefs-" + theme, world, { prefsDoc(light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               gPrefs.search.clear(); gPrefs.changedOnly = false; gPrefs.pending = 0; gPrefs.footer.clear(); gPrefs.status.clear();
                               gPrefs.changedCount = "3";
                               placeWindow(d[0], 40, 40, 1100, 760, true);
                               c->Update();
                               labPrefsPage(d[0], ssprefs::kAreas[0]);
                           } });
        // the Sound mixer as it opens (the owner, 2026-12-01: its sliders' thumbs stood at full whatever the value)
        scenes.push_back({ "newui-prefssound-" + theme, world, { prefsDoc(light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               gPrefs.search.clear(); gPrefs.changedOnly = false; gPrefs.pending = 0; gPrefs.footer.clear(); gPrefs.status.clear();
                               placeWindow(d[0], 40, 40, 1100, 760, true);
                               c->Update();
                               // first drawn before the classic panel is read (no step yet: 1, full), then a refresh reads
                               // it: the step and the value change together, and the page is drawn again (its markup changed)
                               for (const bool read : { false, true })
                               {
                                   labPrefsPage(d[0], ssprefs::kAreas[1], [read](size_t i, ssprefs::State& st)
                                                {
                                                    const std::string_view binding = ssprefs::kPlacements[i].binding;
                                                    if (binding.rfind("AudioLevel", 0) != 0) return;
                                                    st.minimum = 0.f; st.maximum = 1.f; st.modified = false;
                                                    st.increment = read ? 0.025f : 0.f;
                                                    st.value = !read || binding == "AudioLevelMaster" ? "1" : binding == "AudioLevelMusic" ? "0.52" : "0.5";
                                                });
                                   for (int i = 0; i < 4; ++i) c->Update();
                               }
                               labPrefsSliderCheck(d[0]);
                           } });
        scenes.push_back({ "newui-prefskinds-" + theme, world, { prefsDoc(light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               gPrefs.search.clear(); gPrefs.changedOnly = false; gPrefs.pending = 0; gPrefs.footer.clear(); gPrefs.status.clear();
                               placeWindow(d[0], 20, 20, 1560, 960, true);
                               c->Update();
                               labPrefsKinds(d[0]);
                           } });
        if (!light) // (the audit is about events, not looks: once)
            scenes.push_back({ "newui-prefsevents-" + theme, world, { prefsDoc(light) },
                               [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   placeWindow(d[0], 20, 20, 1560, 960, true);
                                   c->Update();
                                   labPrefsEventAudit(c, d[0]);
                               } });
        scenes.push_back({ "newui-prefsfind-" + theme, world, { prefsDoc(light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               gPrefs.search = "shadow"; gPrefs.changedOnly = true; gPrefs.pending = 2; gPrefs.status.clear();
                               gPrefs.changedCount = "3";
                               gPrefs.footer = "2 changes not applied \xc2\xb7 1 change takes effect after a restart";
                               placeWindow(d[0], 40, 40, 820, 600, true);
                               c->Update();
                               labPrefsPage(d[0], ssprefs::kAreas[2]);
                           } });
        // a friend's page on its Permissions tab (the owner, 2026-11-30: the friendship switches in a tab of their own)
        scenes.push_back({ "newui-profileperms-" + theme, world, { profileDoc(light) },
                           [](Rml::Context*, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labProfileSample(false, false);
                               gProfile.v.tab = int(ssprofile::Tab::Permissions);
                               placeWindow(d[0], 16, 40, 468, 540, true);
                               gProfile.handle.DirtyAllVariables();
                           } });
        // stage 2: your page with a changed field, Discard asked in the window (owner decision 3)
        scenes.push_back({ "newui-profilediscard-" + theme, world, { profileDoc(light) },
                           [](Rml::Context*, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labProfileSample(true, false);
                               placeWindow(d[0], 16, 40, 468, 540, true);
                               ssparts::QuestionQueue q;
                               q.push(ssprofile::discardQuestion("Discard your changes?", "Discard", "Keep editing", {}));
                               ssparts::viewOf(q, gProfile.question);
                               gProfile.handle.DirtyAllVariables();
                           } });
        scenes.push_back({ "newui-profileown-" + theme, world, { profileDoc(light) },
                           [](Rml::Context*, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labProfileSample(true, false);
                               placeWindow(d[0], 16, 40, 468, 540, true);
                           } });
        // your own Groups tab (the owner, 2026-12-01: none of your groups showed): every group, one marked Hidden
        scenes.push_back({ "newui-profileowngroups-" + theme, world, { profileDoc(light) },
                           [](Rml::Context*, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labProfileSample(true, false);
                               gProfile.v.tab = 2;
                               gProfile.handle.DirtyAllVariables();
                               placeWindow(d[0], 16, 40, 468, 540, true);
                           } });
        // First life (the owner, 2026-12-01: the picture was a wide frame round a tall picture): a square beside the words
        for (const bool own : { false, true })
            scenes.push_back({ std::string(own ? "newui-profileflown-" : "newui-profilefl-") + theme, world, { profileDoc(light) },
                               [own](Rml::Context*, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   labProfileSample(own, false);
                                   ssprofile::View& v = gProfile.v;
                                   v.tab = 3; v.flPicOn = true; v.flPic = "llphoto('" + gIcons + "/Default_Outfit_Photo.png')";
                                   v.flText = "Bold of you to assume this isn't my first life";
                                   v.eFirstLife = v.flText;
                                   gProfile.handle.DirtyAllVariables();
                                   placeWindow(d[0], 16, 40, 468, 540, true);
                               } });
        scenes.push_back({ "newui-profileprev-" + theme, world, { profileDoc(light) },
                           [](Rml::Context*, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labProfileSample(true, true);
                               placeWindow(d[0], 16, 40, 468, 540, true);
                           } });
        // #703 The item previews (board r6): P1 the animation at rest and played for everyone with Details open,
        // at the board's places (40 dp in, 28 apart) and widths, each at its content's height.
        scenes.push_back({ "newui-preview-anim-" + theme, world,
                           { labPreviewDoc(SSNewUIPreviewDocs::kAnimRml, "anim", "anim", light),
                             labPreviewDoc(SSNewUIPreviewDocs::kAnimRml, "anim", "anim2", light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labPreviewSamples();
                               labFitPreview(c, d[0], 40, 40, int(sspreview::kAnimW), sspreview::kAnimMinH);
                               labFitPreview(c, d[1], 40 + int(sspreview::kAnimW) + 28, 40, int(sspreview::kAnimW), sspreview::kAnimMinH);
                           } });
        // P3 the gesture at rest, and edited: its animation step open, the Add a step menu out
        scenes.push_back({ "newui-preview-gesture-" + theme, world,
                           { labPreviewDoc(SSNewUIPreviewDocs::kGestureRml, "gesture", "gesture", light),
                             labPreviewDoc(SSNewUIPreviewDocs::kGestureRml, "gesture", "gesture2", light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labPreviewSamples();
                               labFitGesture(c, d[0], 40, 40);
                               labFitGesture(c, d[1], 40 + int(sspreview::kGestureW) + 28, 40);
                               labGestureMenu(c, d[1], gPreviews.gesture[1], gPreviews.win[4]);
                           } });
        // decision 26 (board 26): the gesture window asking about its unsaved changes, over its own body
        scenes.push_back({ "newui-window-dialog-" + theme, world,
                           { labPreviewDoc(SSNewUIPreviewDocs::kGestureRml, "gesture", "gesture3", light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labPreviewSamples();
                               gPreviews.win[5].title = gPreviews.win[3].title;
                               ssparts::QuestionQueue q;
                               ssparts::Question      x;
                               x.title   = "Save changes to " + gPreviews.win[5].title + "?";
                               x.message = "Your changes are lost if you close the window without saving.";
                               x.buttons = { { "dont", "Don't Save" }, { "cancel", "Cancel", false, true }, { "save", "Save", true } };
                               q.push(x);
                               ssparts::viewOf(q, gPreviews.win[5].question);
                               if (gPreviews.win[5].handle)
                                   gPreviews.win[5].handle.DirtyAllVariables();
                               labFitGesture(c, d[0], 40, 40);
                           } });
        // decision 26 (board 26): a window's context menu opened near its bottom right corner, flipped up and kept in
        scenes.push_back({ "newui-window-menu-" + theme, world,
                           { labPreviewDoc(SSNewUIPreviewDocs::kGestureRml, "gesture", "gesture3", light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labPreviewSamples();
                               LabPreviewWin& w = gPreviews.win[5];
                               w.title          = gPreviews.win[3].title;
                               w.question       = ssparts::QuestionView();
                               labFitGesture(c, d[0], 40, 40);
                               const float r  = c->GetDensityIndependentPixelRatio();
                               const float ww = d[0]->GetOffsetWidth() / r, wh = d[0]->GetOffsetHeight() / r;
                               auto row = [](const char* label, const char* keys, bool sep, bool off, bool bad)
                               {
                                   ssparts::MenuRow x;
                                   x.label = label; x.keys = keys; x.sep = sep; x.off = off; x.bad = bad;
                                   return x;
                               };
                               ssparts::menuViewOf({ row("Play", "Space", false, false, false), row("Move up", "Alt+Up", false, false, false),
                                                     row("Move down", "Alt+Down", false, true, false), row("Remove", "Delete", true, false, true) },
                                                   ww - 60.f, wh - 70.f, ww, wh, w.menu);
                               ssparts::menuStep(w.menu, 1);
                               if (w.handle)
                                   w.handle.DirtyAllVariables();
                           } });
        // stage 2: a menu with a submenu open from its branch near the window's right edge (it opens to the left), the
        // keys on its second row
        scenes.push_back({ "newui-window-submenu-" + theme, world,
                           { labPreviewDoc(SSNewUIPreviewDocs::kGestureRml, "gesture", "gesture3", light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labPreviewSamples();
                               LabPreviewWin& w = gPreviews.win[5];
                               w.title          = gPreviews.win[3].title;
                               w.question       = ssparts::QuestionView();
                               labFitGesture(c, d[0], 40, 40);
                               const float r  = c->GetDensityIndependentPixelRatio();
                               const float ww = d[0]->GetOffsetWidth() / r, wh = d[0]->GetOffsetHeight() / r;
                               auto row = [](const char* label, const char* keys, bool sep, bool off, bool bad)
                               {
                                   ssparts::MenuRow x;
                                   x.label = label; x.keys = keys; x.sep = sep; x.off = off; x.bad = bad;
                                   return x;
                               };
                               ssparts::MenuRow to = row("Add a step", "", false, false, false);
                               to.sub = { row("Animation", "", false, false, false), row("Sound", "", false, false, false),
                                          row("Chat", "", false, false, false), row("Wait", "", false, false, false) };
                               ssparts::menuViewOf({ row("Play", "Space", false, false, false), to, row("Move down", "Alt+Down", false, true, false),
                                                     row("Remove", "Delete", true, false, true) },
                                                   ww - 120.f, 90.f, ww, wh, w.menu, 32.f);
                               ssparts::menuHover(w.menu, 0, 1, ww, wh, 32.f);
                               ssparts::menuStep(w.menu, 1);
                               ssparts::menuStep(w.menu, 1);
                               if (w.handle)
                                   w.handle.DirtyAllVariables();
                           } });
        // P2 the sound, playing just for you, the description being edited (focused)
        scenes.push_back({ "newui-preview-sound-" + theme, world, { labPreviewDoc(SSNewUIPreviewDocs::kSoundRml, "sound", "sound", light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               labPreviewSamples();
                               labFitPreview(c, d[0], 40, 40, int(sspreview::kSoundW), sspreview::kSoundMinH);
                               c->Update();
                               if (Rml::Element* f = d[0]->GetElementById("pvdesc"))
                                   f->Focus();
                           } });
        for (size_t index = firstScene; index < scenes.size(); ++index)
        {
            auto prepare = std::move(scenes[index].prepare);
            scenes[index].prepare = [prepare = std::move(prepare), light](Rml::Context* c,
                const std::vector<Rml::ElementDocument*>& documents)
            {
                if (prepare) prepare(c, documents);
                // boards 7a-7c draw their own pictures and chat colours (no fixtures)
                const bool boardChat = std::any_of(gModel.chat.v.tabs.begin(), gModel.chat.v.tabs.end(), [](const Tab& t) { return !t.initials.empty(); });
                for (size_t i=0;i<gModel.chat.v.tabs.size() && !boardChat;++i)
                {
                    auto& tab=gModel.chat.v.tabs[i];
                    tab.nearby=i==0; tab.group=i==2; tab.online=i==1; tab.offline=i>2 && i%2==0;
                    tab.friendFlag=i==1; tab.typing=i==1; tab.pictureReady=i>0;
                    tab.avatar="llavatar('"+gIcons+"/fixture-avatar-"+std::to_string(i%4)+".png')";
                }
                for (size_t message = 0; message < gModel.chat.v.msgs.size() && !boardChat; ++message)
                {
                    auto& line = gModel.chat.v.msgs[message];
                    const std::array<float, 4> color = line.self ? std::array{1.f, 1.f, .25f, 1.f} :
                        line.sys ? std::array{.65f, .65f, .65f, 1.f} : message % 3 == 0 ?
                        std::array{.3f, .9f, .9f, 1.f} : std::array{1.f, 1.f, 1.f, 1.f};
                    line.color = SSNewUIKit::chatColor(color, light ? SSNewUIKit::Theme::Light : SSNewUIKit::Theme::Dark);
                    line.friendFlag = line.displaySender.starts_with("Ada");
                    line.offline = false;
                    line.avatarUser = !line.sys && !line.object;
                    line.pictureReady = line.avatarUser;
                    line.avatar = "llavatar('" + gIcons + "/fixture-avatar-" + std::to_string(message % 4) + ".png')";
                }
                for (size_t rowIndex = 0; rowIndex < gModel.people.v.rows.size(); ++rowIndex)
                {
                    auto& row = gModel.people.v.rows[rowIndex];
                    if (!row.initial.empty()) continue; // (task 21's scenes draw the stand-in: no fixture picture)
                    row.person = !row.group;
                    row.pictureReady = row.used && row.person;
                    row.avatar = "llavatar('" + gIcons + "/fixture-avatar-" + std::to_string(rowIndex % 4) + ".png')";
                }
                dirtyAll(); c->Update();
                for (auto* document:documents)
                {
                    const int timestampRow=document->GetAttribute<int>("timestamp-test",-1);
                    if(timestampRow<0) continue;
                    Rml::ElementList messages;
                    document->GetElementById("msgs")->GetElementsByClassName(messages,"msg");
                    messages.erase(std::remove_if(messages.begin(),messages.end(),[](auto* e){return !e->IsVisible(true);}),messages.end());
                    if(timestampRow>=int(messages.size())) continue;
                    auto* message=messages[size_t(timestampRow)];
                    const float pointerX=message->GetAbsoluteLeft()+30*c->GetDensityIndependentPixelRatio();
                    const float pointerY=message->GetAbsoluteTop()+8*c->GetDensityIndependentPixelRatio();
                    c->ProcessMouseMove(int(pointerX),int(pointerY),0);
                    c->Update();
                    if(document->GetAttribute<int>("hover-card-test",0)==1)
                    {
                        auto* popup=ssnewui::avatarHoverCard(document,"Example Person","Synthetic cached profile — no new request pathway.",gIcons+"/fixture-avatar-1.png",1);
                        c->Update();
                        ssnewui::positionAvatarHoverCard(document,popup,pointerX,pointerY);
                    }
                }
                for (auto* document:documents)
                    if (auto* rail=document->GetElementById("conversationRail"))
                    {
                        const int state=document->GetAttribute<int>("rail-test-state",-1);
                        if (state==1 || state==3) { if (auto* button=document->GetElementById("railConversation-1")) button->Focus(true); }
                        else if (state==2)
                        {
                            const auto p=rail->GetAbsoluteOffset(Rml::BoxArea::Border);
                            c->ProcessMouseMove(int(p.x+12),int(p.y+80),0);
                        }
                        else if (state==4)
                        {
                            const auto p=rail->GetAbsoluteOffset(Rml::BoxArea::Border);
                            c->ProcessMouseMove(int(p.x+8),int(p.y+400),0);
                            document->Focus();
                        }
                        else if (document->GetAttribute<int>("timestamp-test",-1)<0) { c->ProcessMouseMove(0,0,0); if (state==0) document->Focus(); }
                        int beat=-1; ssnewui::updateConversationRail(rail,c,0.4,beat,true,state==1 || state==3);
                    }
            };
        }
    }
    // #703 decision 18 (board 18, Slipstream's colours): People with its card and the Chat panel on Wren's
    // conversation together, as the board lays them out: board 9's People scene and board 7b's Chat scene in one;
    // beside the panel the stream with a line addressed to you, its violet next to the purple accent.
    for (const std::string theme : { "dark", "light" })
    {
        const bool light = theme == "light";
        const LabScene* people = nullptr;
        const LabScene* chat   = nullptr;
        for (const LabScene& s : scenes)
        {
            if (s.name == "newui-people9-" + theme) people = &s;
            if (s.name == "newui-chat7b-" + theme) chat = &s;
        }
        if (!people || !chat || people->rmls.size() != 2 || chat->rmls.size() != 1)
            continue;
        LabScene both{ "newui-colours18-" + theme, people->world, people->rmls, nullptr };
        both.rmls.push_back(chat->rmls.front());
        both.rmls.push_back(themedDoc(SSNewUIStreamDocs::streamRml(), light));
        both.prepare = [p = people->prepare, ch = chat->prepare, light](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
        {
            ch(c, { d[2] });
            const ChatModel conversation = gModel.chat; // (People's scene resets the sample)
            p(c, { d[0], d[1] });
            gModel.chat = conversation;
            dirtyAll();
            placeWindow(d[0], 16, 40, 340, 300, true); // the board's People, above the Chat panel
            LabStreamLine said, toYou;
            said.who = "Fern Ashcombe:"; said.sep = " "; said.text = "the walk starts at the tower, right?"; said.color = light ? "#1b1d22ff" : "#e8eaedff";
            toYou = said; toYou.who = "Juniper Vale:"; toYou.text = "save me a lantern?"; toYou.im = true; toYou.tag = "IM"; toYou.lock = true;
            said.first = true; toYou.last = true;
            gStream.lines = { said, toYou };
            gStream.grip = false; gStream.pill.clear();
            gStream.handle.DirtyAllVariables();
            const Places         s = screenDp(c);
            const ssstream::Area a{ float(s.w), float(s.h), 44.f };
            placeStream(d[3], ssstream::follow(a, ssstream::Dock::Floating, { 24.f, float(s.h) - 48.f - 288.f, 428.f, 288.f }, true));
            c->Update();
        };
        scenes.push_back(std::move(both));
    }
    for (LabScene& scene : labNewUIStatusScenes(context)) // the status bar and its menus (rmluilab_newui_status.cpp)
        scenes.push_back(std::move(scene));
    return scenes;
}

void labAppendSyntheticChatMessage()
{
    Line line = labLine();
    line.from=line.displaySender="Synthetic sender";
    line.text=line.rich="Synthetic appended line";
    line.time="14:06";
    auto& lines=gModel.chat.v.msgs;
    if (lines.size()>=80) lines.erase(lines.begin());
    lines.push_back(std::move(line));
    gModel.chatModel.DirtyVariable("msgs");
}
