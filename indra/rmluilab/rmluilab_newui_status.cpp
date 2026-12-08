// #703 slrmluilab --newui: the status bar and its menus (ssnewuistatusdocs.h) over sample data.
#include "rmluilab_newui.h"

#include "ssnewuibarlayout.h"
#include "ssnewuicolumn.h"
#include "ssnewuidocs.h"
#include "ssnewuinoticequeue.h"
#include "ssnewuikitstyle.h"
#include "ssnewuistatusdocs.h"
#include "ssnewuistatuspop.h"

#include <RmlUi/Core.h>
#include <RmlUi/Core/Elements/ElementFormControlSelect.h>

#include <algorithm>
#include <array>
#include <cmath>

#include <string>
#include <vector>

namespace
{
struct MenuRow
{
    std::string label, hint;
    bool        check = false, on = false, off = false, branch = false, sep = false;
};
// The Menu's rows and columns (ssnewuimenus.cpp MainRow / MainCol): none in these scenes.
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

// (ssnewuistatus.cpp's kParts order)
const char* const kParts[] = { "showParcel", "showNet", "showBandwidth", "showBalance", "showPresets",
                               "showGestures", "showMedia", "showVolume", "showFps", "showTime" };
enum { kParcel, kNet, kBandwidth };
constexpr int     kPartCount = int(sizeof(kParts) / sizeof(kParts[0]));

struct Status
{
    bool        show[kPartCount] = { false, false, false, true, true, true, true, true, true, true }; // the defaults
    bool        showCamera = true; // the camera presets (folded on their own, ssnewuistatus.cpp)
    std::string rating, health, fps, ping, loss, bandwidth, time, balance, menuOn, popOn;
    std::string mediaIcon = "llimage(NewUI_Play_Icon solid)", volumeIcon = "llimage(NewUI_Volume_Icon solid)"; // valid before the first refresh
    int         fpsLevel = 0, pingLevel = 0, lossLevel = 0;
    bool        noVoice = false, noFly = false, noPush = false, noBuild = false, noScripts = false, noSeeAvs = false, damage = false;
    bool        mediaUsable = true, muted = false;
    std::string tip, tipWhat, tipClick;
    // the menu
    std::vector<MenuRow> rows;
    std::string          title, more, note;
    bool                 browsing = false, marks = false;
    std::vector<MainRow> left;
    std::vector<MainCol> cols;
    bool                 canBack = false;
    Rml::DataModelHandle status, menu;
};
Status gS;

void noop(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {}

// The notes (ssnewuinotices.cpp's NoteRow): sample lines for the notices document.
struct NoteRow
{
    std::string key, text, link, alpha = "1.00";
};
std::vector<NoteRow> gNotes;
Rml::DataModelHandle gNotesModel;
// The cards (ssnewuinotices.cpp's ActRow, ColRow, ListRow, MenuRow): board 2's column.
struct ActRow
{
    std::string label;
    bool        accent = false;
};
struct GridCell
{
    std::string label;
    int         i    = -1;
    bool        none = true;
};
struct GridRow
{
    std::vector<GridCell> cells;
};
struct ColRow
{
    std::string         key, eid, kind, h = "auto", name, rest, cap, count;
    bool                link = false, hasMore = false;
    std::vector<ActRow> acts;
    // a script dialog card (ssnewuinotices.cpp, task 14b)
    std::string          owner, msg, text, left = "auto", top = "auto", z = "0";
    bool                 box = false, floating = false;
    std::vector<GridRow> grid;
    std::string          pid; // #703 task 20: the sender when a person (ssnewuinotices.cpp)
};
struct ListRow
{
    std::string          key, eid, name, rest, cap, count;
    bool                 group = false, open = false, hasMore = false, sd = false, hole = false, box = false;
    std::vector<ActRow>  acts;
    std::string          msg, text;
    std::vector<GridRow> grid;
};
struct CardMenuRow
{
    std::string label;
    bool        bad = false;
};
std::vector<ColRow>      gCol, gFloats;
std::vector<ListRow>     gList;
std::vector<CardMenuRow> gCardMenu;
std::string              gMore, gMoreTip = "More", gGripTip = "Drag to move", gCloseTip = "Close: ignore", gSubmit = "Submit", gIgnore = "Ignore";
bool                     gListOn = false, gMenuOn = false, gCanSweep = false;
std::string              gDismissAll = "Dismiss all";
std::string              gBell; // the status area's bell
std::string              gChat; // the status area's chat chip

void bind(Rml::Context* context)
{
    Status& s = gS;
    if (auto m = context->CreateDataModel("notices"))
    {
        if (auto r = m.RegisterStruct<NoteRow>())
        {
            r.RegisterMember("key", &NoteRow::key);
            r.RegisterMember("text", &NoteRow::text);
            r.RegisterMember("link", &NoteRow::link);
            r.RegisterMember("alpha", &NoteRow::alpha);
        }
        m.RegisterArray<std::vector<NoteRow>>();
        if (auto a = m.RegisterStruct<ActRow>())
        {
            a.RegisterMember("label", &ActRow::label);
            a.RegisterMember("accent", &ActRow::accent);
        }
        m.RegisterArray<std::vector<ActRow>>();
        if (auto g = m.RegisterStruct<GridCell>())
        {
            g.RegisterMember("label", &GridCell::label);
            g.RegisterMember("i", &GridCell::i);
            g.RegisterMember("none", &GridCell::none);
        }
        m.RegisterArray<std::vector<GridCell>>();
        if (auto g = m.RegisterStruct<GridRow>())
            g.RegisterMember("cells", &GridRow::cells);
        m.RegisterArray<std::vector<GridRow>>();
        if (auto c = m.RegisterStruct<ColRow>())
        {
            c.RegisterMember("key", &ColRow::key);
            c.RegisterMember("eid", &ColRow::eid);
            c.RegisterMember("owner", &ColRow::owner);
            c.RegisterMember("msg", &ColRow::msg);
            c.RegisterMember("text", &ColRow::text);
            c.RegisterMember("left", &ColRow::left);
            c.RegisterMember("top", &ColRow::top);
            c.RegisterMember("z", &ColRow::z);
            c.RegisterMember("box", &ColRow::box);
            c.RegisterMember("floating", &ColRow::floating);
            c.RegisterMember("grid", &ColRow::grid);
            c.RegisterMember("kind", &ColRow::kind);
            c.RegisterMember("h", &ColRow::h);
            c.RegisterMember("name", &ColRow::name);
            c.RegisterMember("rest", &ColRow::rest);
            c.RegisterMember("cap", &ColRow::cap);
            c.RegisterMember("count", &ColRow::count);
            c.RegisterMember("link", &ColRow::link);
            c.RegisterMember("pid", &ColRow::pid); // (task 20)
            c.RegisterMember("hasMore", &ColRow::hasMore);
            c.RegisterMember("acts", &ColRow::acts);
        }
        m.RegisterArray<std::vector<ColRow>>();
        if (auto r = m.RegisterStruct<ListRow>())
        {
            r.RegisterMember("key", &ListRow::key);
            r.RegisterMember("name", &ListRow::name);
            r.RegisterMember("rest", &ListRow::rest);
            r.RegisterMember("cap", &ListRow::cap);
            r.RegisterMember("count", &ListRow::count);
            r.RegisterMember("group", &ListRow::group);
            r.RegisterMember("open", &ListRow::open);
            r.RegisterMember("hasMore", &ListRow::hasMore);
            r.RegisterMember("acts", &ListRow::acts);
            r.RegisterMember("eid", &ListRow::eid);
            r.RegisterMember("sd", &ListRow::sd);
            r.RegisterMember("hole", &ListRow::hole);
            r.RegisterMember("box", &ListRow::box);
            r.RegisterMember("msg", &ListRow::msg);
            r.RegisterMember("text", &ListRow::text);
            r.RegisterMember("grid", &ListRow::grid);
        }
        m.RegisterArray<std::vector<ListRow>>();
        if (auto r = m.RegisterStruct<CardMenuRow>())
        {
            r.RegisterMember("label", &CardMenuRow::label);
            r.RegisterMember("bad", &CardMenuRow::bad);
        }
        m.RegisterArray<std::vector<CardMenuRow>>();
        m.Bind("notes", &gNotes);
        m.Bind("col", &gCol);
        m.Bind("floats", &gFloats);
        m.Bind("rows", &gList);
        m.Bind("menu", &gCardMenu);
        m.Bind("more", &gMore);
        m.Bind("moreTip", &gMoreTip);
        m.Bind("gripTip", &gGripTip);
        m.Bind("closeTip", &gCloseTip);
        m.Bind("submitLabel", &gSubmit);
        m.Bind("ignoreLabel", &gIgnore);
        m.Bind("listOn", &gListOn);
        m.Bind("menuOn", &gMenuOn);
        m.Bind("canSweep", &gCanSweep);
        m.Bind("dismissAllLabel", &gDismissAll);
        for (const char* e : { "link", "act", "sender", "cardMore", "menuPick", "closeMenu", "pick", "list", "grip", "dlgAct", "dlgClose", "dlgSubmit", "typed", "down", "fieldFocus", "fieldBlur", "noteDown", "dismissAll" })
            m.BindEventCallback(e, [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {});
        gNotesModel = m.GetModelHandle();
    }
    if (auto m = context->CreateDataModel("status"))
    {
        for (int i = 0; i < kPartCount; ++i)
            m.Bind(kParts[i], &s.show[i]);
        m.Bind("showCamera", &s.showCamera);
        m.Bind("rating", &s.rating);
        m.Bind("health", &s.health);
        m.Bind("fps", &s.fps);
        m.Bind("fpsLevel", &s.fpsLevel);
        m.Bind("ping", &s.ping);
        m.Bind("pingLevel", &s.pingLevel);
        m.Bind("loss", &s.loss);
        m.Bind("lossLevel", &s.lossLevel);
        m.Bind("bandwidth", &s.bandwidth);
        m.Bind("time", &s.time);
        m.Bind("balance", &s.balance);
        m.Bind("mediaIcon", &s.mediaIcon);
        m.Bind("mediaUsable", &s.mediaUsable);
        m.Bind("volumeIcon", &s.volumeIcon);
        m.Bind("muted", &s.muted);
        m.Bind("menuOn", &s.menuOn);
        m.Bind("popOn", &s.popOn);
        m.Bind("bell", &gBell);
        m.Bind("chat", &gChat);
        m.Bind("noVoice", &s.noVoice);
        m.Bind("noFly", &s.noFly);
        m.Bind("noPush", &s.noPush);
        m.Bind("noBuild", &s.noBuild);
        m.Bind("noScripts", &s.noScripts);
        m.Bind("noSeeAvs", &s.noSeeAvs);
        m.Bind("damage", &s.damage);
        m.Bind("tip", &s.tip);
        m.Bind("tipWhat", &s.tipWhat);
        m.Bind("tipClick", &s.tipClick);
        m.BindEventCallback("click", noop);
        s.status = m.GetModelHandle();
    }
    if (auto m = context->CreateDataModel("smenu"))
    {
        if (auto r = m.RegisterStruct<MenuRow>())
        {
            r.RegisterMember("label", &MenuRow::label);
            r.RegisterMember("hint", &MenuRow::hint);
            r.RegisterMember("check", &MenuRow::check);
            r.RegisterMember("on", &MenuRow::on);
            r.RegisterMember("off", &MenuRow::off);
            r.RegisterMember("branch", &MenuRow::branch);
            r.RegisterMember("sep", &MenuRow::sep);
        }
        m.RegisterArray<std::vector<MenuRow>>();
        m.RegisterArray<std::vector<std::string>>();
        if (auto r = m.RegisterStruct<MainRow>())
        {
            r.RegisterMember("label", &MainRow::label); r.RegisterMember("hint", &MainRow::hint); r.RegisterMember("id", &MainRow::id);
            r.RegisterMember("tip", &MainRow::tip); r.RegisterMember("at", &MainRow::at); r.RegisterMember("sep", &MainRow::sep);
            r.RegisterMember("grow", &MainRow::grow); r.RegisterMember("open", &MainRow::open); r.RegisterMember("sel", &MainRow::sel);
            r.RegisterMember("check", &MainRow::check); r.RegisterMember("on", &MainRow::on); r.RegisterMember("off", &MainRow::off);
            r.RegisterMember("branch", &MainRow::branch); r.RegisterMember("pin", &MainRow::pin); r.RegisterMember("pinned", &MainRow::pinned);
            r.RegisterMember("gear", &MainRow::gear); r.RegisterMember("toggle", &MainRow::toggle); r.RegisterMember("bad", &MainRow::bad);
        }
        m.RegisterArray<std::vector<MainRow>>();
        if (auto c = m.RegisterStruct<MainCol>())
            c.RegisterMember("rows", &MainCol::rows);
        m.RegisterArray<std::vector<MainCol>>();
        m.Bind("browsing", &s.browsing); m.Bind("left", &s.left); m.Bind("cols", &s.cols); m.Bind("marks", &s.marks); m.Bind("note", &s.note);
        for (const char* action : { "pickLeft", "pickItem", "pin", "hover" })
            m.BindEventCallback(action, noop);
        m.Bind("rows", &s.rows);
        m.Bind("title", &s.title);
        m.Bind("canBack", &s.canBack);
        m.Bind("more", &s.more);
        for (const char* e : { "pick", "close", "back", "scroll" })
            m.BindEventCallback(e, noop);
        s.menu = m.GetModelHandle();
    }
}

// The status area's popovers (ssnewuistatuspopover.cpp's rows): board 15's sample.
struct PopVol
{
    std::string label, text, tip, fill = "0%", icon = "llimage(NewUI_Volume_Icon solid)";
    float       level = 0.f;
    bool        muted = false, off = false;
};
struct PopMedia
{
    std::string name, full, kind, tip, zoom, text, fill = "0%", icon = "llimage(NewUI_Play_Icon solid)";
    float       level = 0.f;
    bool        playing = false, chosen = false, canZoom = false, canVolume = false;
};
struct PopOpt
{
    std::string label, value;
    bool        on = false, first = false, off = false;
};
struct Pop
{
    std::string              kind, linkLabel, empty, qualityFill = "0%", drawText, drawFill = "0%", arcText, arcFill = "0%", brightText,
                             brightFill = "0%";
    bool                     scrim = false, canPlayAll = true, canStopAll = true;
    std::vector<PopVol>      vol;
    std::vector<std::string> filters, ticks;
    int                      filter = 0, quality = 4, arc = 100;
    float                    draw = 256.f, bright = 1.f;
    std::vector<PopMedia>    media;
    std::vector<PopOpt>      presets, upscalers, camera, gestures;
    Rml::DataModelHandle     model;
};
Pop gPop;

void bindPop(Rml::Context* context)
{
    Pop& p = gPop;
    auto m = context->CreateDataModel("spop");
    if (!m)
        return;
    if (auto r = m.RegisterStruct<PopVol>())
    {
        r.RegisterMember("label", &PopVol::label); r.RegisterMember("text", &PopVol::text); r.RegisterMember("tip", &PopVol::tip);
        r.RegisterMember("fill", &PopVol::fill); r.RegisterMember("icon", &PopVol::icon); r.RegisterMember("level", &PopVol::level);
        r.RegisterMember("muted", &PopVol::muted); r.RegisterMember("off", &PopVol::off);
    }
    m.RegisterArray<std::vector<PopVol>>();
    if (auto r = m.RegisterStruct<PopMedia>())
    {
        r.RegisterMember("name", &PopMedia::name); r.RegisterMember("full", &PopMedia::full); r.RegisterMember("kind", &PopMedia::kind); r.RegisterMember("tip", &PopMedia::tip);
        r.RegisterMember("zoom", &PopMedia::zoom); r.RegisterMember("text", &PopMedia::text); r.RegisterMember("fill", &PopMedia::fill);
        r.RegisterMember("icon", &PopMedia::icon); r.RegisterMember("level", &PopMedia::level); r.RegisterMember("playing", &PopMedia::playing);
        r.RegisterMember("chosen", &PopMedia::chosen); r.RegisterMember("canZoom", &PopMedia::canZoom); r.RegisterMember("canVolume", &PopMedia::canVolume);
    }
    m.RegisterArray<std::vector<PopMedia>>();
    if (auto r = m.RegisterStruct<PopOpt>())
    {
        r.RegisterMember("label", &PopOpt::label); r.RegisterMember("value", &PopOpt::value); r.RegisterMember("on", &PopOpt::on);
        r.RegisterMember("first", &PopOpt::first); r.RegisterMember("off", &PopOpt::off);
    }
    m.RegisterArray<std::vector<PopOpt>>();
    m.RegisterArray<std::vector<std::string>>();
    m.Bind("kind", &p.kind); m.Bind("scrim", &p.scrim); m.Bind("linkLabel", &p.linkLabel); m.Bind("vol", &p.vol);
    m.Bind("filters", &p.filters); m.Bind("filter", &p.filter); m.Bind("media", &p.media); m.Bind("empty", &p.empty);
    m.Bind("canPlayAll", &p.canPlayAll); m.Bind("canStopAll", &p.canStopAll); m.Bind("quality", &p.quality);
    m.Bind("qualityFill", &p.qualityFill); m.Bind("ticks", &p.ticks); m.Bind("presets", &p.presets); m.Bind("upscalers", &p.upscalers);
    m.Bind("draw", &p.draw); m.Bind("drawText", &p.drawText); m.Bind("drawFill", &p.drawFill); m.Bind("arc", &p.arc);
    m.Bind("arcText", &p.arcText); m.Bind("arcFill", &p.arcFill); m.Bind("bright", &p.bright); m.Bind("brightText", &p.brightText);
    m.Bind("brightFill", &p.brightFill); m.Bind("camera", &p.camera); m.Bind("gestures", &p.gestures);
    for (const char* e : { "close", "link", "mute", "level", "filter", "choose", "act", "mediaLevel", "zoom", "playAll", "stopAll", "quality",
                           "preset", "draw", "arc", "bright", "upscaler", "pick" })
        m.BindEventCallback(e, noop);
    p.model = m.GetModelHandle();
}

// Board 15's sample for popover `kind` (sspop::nameOf), as the controller fills it.
void popSample(sspop::Kind kind)
{
    Pop& p = gPop;
    const Rml::DataModelHandle model = p.model;
    p       = Pop();
    p.model = model;
    p.kind   = sspop::nameOf(kind);
    p.linkLabel = sspop::linkOf(kind).label;
    for (const char* f : sspop::kFilterLabels)
        p.filters.push_back(f);
    for (int t = 0; t < sspop::kQualityStops; ++t)
        p.ticks.push_back(sspop::fill(float(t), sspop::kQuality));
    const float levels[] = { 0.8f, 1.f, 0.6f, 0.7f, 0.8f, 0.5f, 0.4f };
    for (int i = 0; i < sspop::kChannelCount; ++i)
    {
        PopVol r;
        r.label = sspop::kChannels[i].label;
        r.level = levels[i];
        r.muted = i == 5; // Ambient off
        r.text  = sspop::volumeReading(r.level, r.muted);
        r.fill  = sspop::fill(r.level, sspop::kLevel);
        r.icon  = r.muted ? "llimage(NewUI_VolumeMuted_Icon solid)" : "llimage(NewUI_Volume_Icon solid)";
        p.vol.push_back(r);
    }
    std::vector<sspop::Media> all(7);
    all[0].id = "radio"; all[0].name = "Lantern Radio"; all[0].source = sspop::Source::ParcelMusic; all[0].playing = true; all[0].timeBased = true; all[0].rank = -1;
    all[1].id = "screen"; all[1].name = "Tower Loft screen"; all[1].source = sspop::Source::ParcelMedia; all[1].rank = -2;
    all[2].id = "jukebox"; all[2].name = "Jukebox"; all[2].playing = true; all[2].timeBased = true; all[2].distance = 8.1; all[2].rank = 0;
    all[3].id = "pip"; all[3].name = "Pip Larkspur\xe2\x80\x99s screen"; all[3].source = sspop::Source::Avatar; all[3].inParcel = false;
    all[3].distance = 8.4; all[3].rank = 1;
    // in-game: untitled pages by their address (no scheme), cut before the kind and distance
    const char* const urls[] = { "https://msl.qxy.io/001YSqywKXlCRl7Evva1lJS8xq2", "https://suppon.itch.io/spolous",
                                 "https://escada-games.itch.io/pigeon-ascent" };
    for (int i = 0; i < 3; ++i)
    {
        sspop::Media& m = all[4 + i];
        m.id = urls[i]; m.url = urls[i]; m.name = sspop::mediaLabel("", urls[i]); m.inParcel = i == 0;
        m.distance = i == 0 ? 12.0 : 70.0 - i; m.rank = 2 + i;
    }
    for (const sspop::Media& m : sspop::arrange(all, sspop::Filter::All))
    {
        PopMedia r;
        r.name = m.name; r.full = sspop::mediaTip(m.name, m.url); r.kind = sspop::kindText(m); r.playing = m.playing; r.chosen = m.id == "jukebox";
        r.icon = sspop::rowAct(m) == sspop::Act::Play ? "llimage(NewUI_Play_Icon solid)" : "llimage(NewUI_Pause_Icon solid)";
        r.level = 0.6f; r.text = sspop::percent(r.level); r.fill = sspop::fill(r.level, sspop::kLevel);
        r.canVolume = true; r.canZoom = m.source == sspop::Source::Object; r.zoom = "Zoom in";
        p.media.push_back(r);
    }
    p.quality     = 4;
    p.qualityFill = sspop::fill(4.f, sspop::kQuality);
    for (const char* n : { "Default", "Evening", "Photo", "Low power" })
        p.presets.push_back({ n, n, std::string(n) == "Evening" });
    p.draw = 256.f; p.drawText = sspop::metres(p.draw); p.drawFill = sspop::fill(p.draw, sspop::kDrawDistance);
    p.arc = 100; p.arcText = sspop::complexityText(p.arc); p.arcFill = sspop::fill(float(p.arc), sspop::kComplexity);
    p.bright = 1.f; p.brightText = sspop::tenths(p.bright); p.brightFill = sspop::fill(p.bright, sspop::kBrightness);
    for (const sspop::Upscaler& u : sspop::kUpscalers)
        p.upscalers.push_back({ u.label, std::to_string(u.value), u.value == 8 });
    const std::vector<sspop::Preset> cam = sspop::cameraRows({ "Rear View", "Front View", "Side View", "Over the shoulder", "Dance floor" }, "Rear View");
    bool saved = false;
    for (const sspop::Preset& c : cam)
    {
        p.camera.push_back({ c.label, c.name, c.on, !c.view && !saved });
        saved |= !c.view;
    }
    for (const char* g : { "Everyday", "Dance night", "Greetings" })
        p.gestures.push_back({ g, g, std::string(g) == "Everyday" });
    if (p.model)
        p.model.DirtyAllVariables();
}

// The viewer's usual readings: a moderate region, no flying or building here, all good.
void calm()
{
    Status& s     = gS;
    s.rating      = "M";
    s.noFly       = true;
    s.noBuild     = true;
    s.noVoice = s.noPush = s.noScripts = s.noSeeAvs = s.damage = false;
    s.health      = "100%";
    s.fps         = "62";
    s.fpsLevel    = 5; // 62: the blue band (from 60)
    s.ping        = "84";
    s.pingLevel   = 1;
    s.loss        = "0.0";
    s.lossLevel   = 1;
    s.bandwidth   = "312";
    s.time        = "8:42 PM SLT";
    s.balance     = "L$1,250";
    s.mediaIcon   = "llimage(NewUI_Play_Icon solid)";
    s.volumeIcon  = "llimage(NewUI_Volume_Icon solid)";
    s.mediaUsable = true;
    s.muted       = false;
    s.menuOn      = "";
    s.popOn       = "";
    gBell.clear();
    gChat.clear();
    s.tip = s.tipWhat = s.tipClick = "";
    s.rows.clear();
    s.title.clear();
    s.more.clear();
    s.canBack = false;
}

void dirty()
{
    // (the main lab may own "smenu" already: then this handle is empty)
    if (gS.status)
        gS.status.DirtyAllVariables();
    if (gS.menu)
        gS.menu.DirtyAllVariables();
}

// Every column row's element id (ssnewuinotices.cpp: "c-" + its key, "f-" for a floating dialog card).
void fixIds()
{
    for (ColRow& r : gCol)
        if (r.eid.empty())
            r.eid = "c-" + r.key;
    for (ColRow& r : gFloats)
        if (r.eid.empty())
            r.eid = "f-" + r.key;
    for (ListRow& r : gList)
        if (r.eid.empty())
            r.eid = "l-" + r.key;
}

// A script dialog card as ssnewuinotices.cpp's dialogRow builds it: `labels` in the script's order (the
// grid from ssnote::dialogGrid: the first three on the bottom row), or a text box when `box`.
ColRow dialogCard(const char* key, const char* object, const char* owner, const char* msg, const std::vector<std::string>& labels,
                  bool box = false, const char* text = "")
{
    ColRow r;
    r.key     = key;
    r.kind    = "sd";
    r.hasMore = true;
    r.name    = object;
    r.owner   = owner;
    r.rest    = "'s object";
    r.msg     = ssnote::dialogText(msg);
    r.box     = box;
    r.text    = text;
    for (const std::array<int, 3>& row : ssnote::dialogGrid(labels.size()))
    {
        GridRow g;
        for (int i : row)
            g.cells.push_back({ i >= 0 ? labels[size_t(i)] : std::string(), i, i < 0 });
        r.grid.push_back(g);
    }
    return r;
}

std::string themedDoc(const char* rml, bool light)
{
    return SSNewUIKit::themed(rml, SSNewUIKit::tokens(light ? SSNewUIKit::Theme::Light : SSNewUIKit::Theme::Dark, true));
}

// The viewer's placement: the classic top row hidden, the main bar and the status bar at the top
// edge, the menu under the status bar at the right.
void place(Rml::Context* context, const std::vector<Rml::ElementDocument*>& docs)
{
    for (Rml::ElementDocument* d : docs)
    {
        if (Rml::Element* e = d->GetElementById("barwrap"))
            e->SetProperty("top", "4dp");
        if (Rml::Element* e = d->GetElementById("toolwrap"))
            e->SetProperty("bottom", "12dp");
        if (Rml::Element* e = d->GetElementById("menu"))
        {
            e->SetProperty("top", "36dp"); // under the 28 dp status bar at 4 dp, 4 dp below it
            e->SetProperty("right", "4dp");
        }
    }
    // As SSNewUI places it: the status area is the top bar's right pill (labPlaceTopBar), on the line or
    // under it; the menu under it.
    const ssbar::Fit f = labPlaceTopBar(context, docs, 4.f);
    if (f.statusBelow)
        for (Rml::ElementDocument* d : docs)
            if (Rml::Element* e = d->GetElementById("menu"))
                e->SetProperty("top", "72dp");
}

MenuRow item(const char* label, const char* hint = "", bool check = false, bool on = false, bool off = false)
{
    MenuRow r;
    r.label = label;
    r.hint  = hint;
    r.check = check;
    r.on    = on;
    r.off   = off;
    return r;
}
MenuRow branch(const char* label)
{
    MenuRow r;
    r.label  = label;
    r.branch = true;
    return r;
}
MenuRow sep()
{
    MenuRow r;
    r.sep = true;
    return r;
}

void moreMenu()
{
    gS.menuOn = "more";
    gS.rows   = { item("Search commands", "Ctrl+K"), sep(), item("Preferences", "Ctrl+P"), branch("Status bar"),
                  branch("Browse the classic menus"), sep(), item("Advanced menu", "Ctrl+Alt+D", true, true),
                  item("Develop menu", "Ctrl+Alt+Q", true, false), sep(), item("Slipstream Help (wiki)"), item("Report Bug"),
                  item("About Slipstream"), sep(), item("Exit Slipstream", "Ctrl+Q") };
}

void balanceMenu()
{
    gS.menuOn = "balance";
    gS.title  = "L$ balance";
    gS.rows   = { item("Buy L$"), item("Shop (Marketplace)"), sep(), item("Refresh the balance"), item("Hide the balance", "", true, false),
                  item("Transaction log") };
}

void browseMenu()
{
    gS.menuOn  = "more";
    gS.title   = "World";
    gS.canBack = true;
    gS.rows    = { item("Resync Animations", "", false, false, false), item("Teleport Home", "Ctrl+Shift+H"), branch("Zoom level"), sep(),
                   item("Mini-Map", "Ctrl+Shift+M", true, true), item("World Map", "Ctrl+M", true, false), item("Snapshot", "Ctrl+Shift+S"),
                   sep(), item("Set Home to Here", "", false, false, true), branch("Show"), branch("Environment"),
                   item("Region / Estate", "Alt+R"), item("Sit Here", "", false, false, true) };
    gS.more    = "6 more below (scroll)";
}
} // namespace

void labStatusBoard1()
{
    calm();
    const Status defaults;
    std::copy(std::begin(defaults.show), std::end(defaults.show), std::begin(gS.show));
    gS.showCamera = true;
    dirty();
}

// As ssnewuistatus.cpp folds them (kFolds: bandwidth, ping and loss, parcel, gestures, camera presets,
// graphics presets, media, volume, frame rate): the scene's parts, the first `hidden` folded; below 0,
// the scene's parts as they are now are what folding starts from.
void labStatusFold(int hidden)
{
    static bool wanted[kPartCount] = {};
    static bool wantedCamera       = true;
    if (hidden < 0)
    {
        std::copy(std::begin(gS.show), std::end(gS.show), std::begin(wanted));
        wantedCamera = gS.showCamera;
        return;
    }
    std::copy(std::begin(wanted), std::end(wanted), std::begin(gS.show));
    gS.showCamera = wantedCamera;
    bool* const order[] = { &gS.show[kBandwidth], &gS.show[kNet], &gS.show[kParcel], &gS.show[5], &gS.showCamera,
                            &gS.show[4], &gS.show[6], &gS.show[7], &gS.show[8] };
    for (int i = 0; i < hidden && i < int(sizeof(order) / sizeof(order[0])); ++i)
        *order[i] = false;
    if (gS.status)
        gS.status.DirtyAllVariables();
}

std::vector<LabScene> labNewUIStatusScenes(Rml::Context* context)
{
    bind(context);
    bindPop(context);
    std::vector<LabScene> scenes;
    // The status area's popovers (decision 15, board 15 option A), each under the status area,
    // right-aligned to it, as ssnewuistatuspopover.cpp places it.
    for (const bool light : { false, true })
        for (const sspop::Kind kind : { sspop::Kind::Volume, sspop::Kind::Media, sspop::Kind::Graphics, sspop::Kind::Camera, sspop::Kind::Gestures })
        {
            const std::string theme = light ? "light" : "dark";
            scenes.push_back({ std::string("newui-pop-") + sspop::nameOf(kind) + "-" + theme, light ? "light" : "dark",
                               { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIStatusDocs::kStatusRml, light),
                                 themedDoc(SSNewUIStatusDocs::kStatusPopRml, light) },
                               [kind](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   calm();
                                   gS.popOn = sspop::nameOf(kind);
                                   popSample(kind);
                                   dirty();
                                   place(c, d);
                                   c->Update();
                                   const float dp = c->GetDensityIndependentPixelRatio();
                                   Rml::Element* stats = nullptr;
                                   for (Rml::ElementDocument* doc : d)
                                       if (Rml::Element* e = doc->GetElementById("stats"))
                                           stats = e;
                                   // centred under its icon, kept inside the window (sspop::centredLeft, as the viewer)
                                   Rml::Element* icon = nullptr;
                                   for (Rml::ElementDocument* doc : d)
                                       if (Rml::Element* e = doc->GetElementById(sspop::partOf(kind)))
                                           icon = e;
                                   for (Rml::ElementDocument* doc : d)
                                       if (Rml::Element* pop = doc->GetElementById("pop"); pop && stats && icon && dp > 0.f)
                                       {
                                           const float centre = (icon->GetAbsoluteLeft() + icon->GetOffsetWidth() * 0.5f) / dp;
                                           const float left   = sspop::centredLeft(centre, sspop::widthOf(kind), float(c->GetDimensions().x) / dp);
                                           pop->SetProperty("right", "auto");
                                           pop->SetProperty("left", std::to_string(int(std::lround(left))) + "dp");
                                           pop->SetProperty("top", std::to_string(int(std::lround((stats->GetAbsoluteTop() + stats->GetOffsetHeight()) / dp)) + 4) + "dp");
                                       }
                                   // the selects show the sample's choice (the controller sets them by code)
                                   c->Update();
                                   for (Rml::ElementDocument* doc : d)
                                   {
                                       if (auto* sel = dynamic_cast<Rml::ElementFormControlSelect*>(doc->GetElementById("sp-preset")))
                                           sel->SetValue("Evening");
                                       if (auto* sel = dynamic_cast<Rml::ElementFormControlSelect*>(doc->GetElementById("sp-upscaler")))
                                           sel->SetValue("8");
                                   }
                               } });
        }
    for (const bool light : { false, true })
    {
        const std::string theme = light ? "light" : "dark";
        // The status area alone at the window's top right, as board 1 draws it.
        scenes.push_back({ "newui-status-board1-" + theme, "dark", { themedDoc(SSNewUIStatusDocs::kStatusRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               calm();
                               dirty();
                               place(c, d);
                           } });
        for (const char* world : { "dark", "light" })
        {
            const std::string w = world;
            scenes.push_back({ "newui-status-" + theme + "-on-" + w, w,
                               { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIDocs::kToolsRml, light),
                                 themedDoc(SSNewUIStatusDocs::kStatusRml, light) },
                               [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   calm();
                                   dirty();
                                   place(c, d);
                               } });
        }
        // Warnings: a low frame rate, a slow link, some loss, damage on, sound muted, no media.
        scenes.push_back({ "newui-status-warn-" + theme, light ? "light" : "dark",
                           { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIStatusDocs::kStatusRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               calm();
                               Status& s    = gS;
                               s.rating     = "A";
                               s.noScripts  = s.noPush = s.damage = true;
                               s.health     = "64%";
                               s.fps        = "31";
                               s.fpsLevel   = 2;
                               s.ping       = "287";
                               s.pingLevel  = 3;
                               s.loss       = "1.2";
                               s.lossLevel  = 2;
                               s.muted      = true;
                               s.volumeIcon = "llimage(NewUI_VolumeMuted_Icon solid)";
                               s.mediaIcon  = "llimage(NewUI_Play_Icon solid)";
                               s.mediaUsable = false;
                               s.show[kParcel] = s.show[kNet] = s.show[kBandwidth] = true; // the optional parts, on
                               s.tip        = "Frame rate";
                               s.tipWhat    = "31 frames per second (blue from 60, green from 45, yellow from 25).";
                               s.tipClick   = "Click: frame timings. Shift+click: statistics.";
                               dirty();
                               place(c, d);
                               c->Update();
                               for (Rml::ElementDocument* doc : d)
                                   if (Rml::Element* wrap = doc->GetElementById("stipwrap"))
                                       if (Rml::Element* fps = doc->GetElementById("st-fps"))
                                       {
                                           const float density = c->GetDensityIndependentPixelRatio();
                                           const float cx = (fps->GetAbsoluteLeft() + fps->GetOffsetWidth() * 0.5f) / density;
                                           const float rootW = float(c->GetDimensions().x) / density;
                                           const float left = std::min(cx - 140.f, rootW - 288.f);
                                           wrap->SetProperty("left", std::to_string(int(left)) + "dp");
                                           wrap->SetProperty("top", std::to_string(int((fps->GetAbsoluteTop() + fps->GetOffsetHeight()) / density) + 8) + "dp");
                                       }
                               s.show[kParcel] = s.show[kNet] = s.show[kBandwidth] = false;
                           } });
        // The "more" menu (frame generation on: 124 shown, coloured by the 62 rendered).
        scenes.push_back({ "newui-status-more-" + theme, light ? "light" : "dark",
                           { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIStatusDocs::kStatusRml, light),
                             themedDoc(SSNewUIStatusDocs::kStatusMenuRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               calm();
                               gS.fps      = "124";
                               gS.fpsLevel = 5; // (ssstatus::fpsLevel(62): the rendered rate's band)
                               moreMenu();
                               dirty();
                               place(c, d);
                           } });
        scenes.push_back({ "newui-status-balance-" + theme, light ? "light" : "dark",
                           { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIStatusDocs::kStatusRml, light),
                             themedDoc(SSNewUIStatusDocs::kStatusMenuRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               calm();
                               balanceMenu();
                               dirty();
                               place(c, d);
                               for (Rml::ElementDocument* doc : d)
                                   if (Rml::Element* e = doc->GetElementById("menu"))
                                       e->SetProperty("right", "150dp");
                           } });
        scenes.push_back({ "newui-status-browse-" + theme, light ? "light" : "dark",
                           { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIStatusDocs::kStatusRml, light),
                             themedDoc(SSNewUIStatusDocs::kStatusMenuRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               calm();
                               browseMenu();
                               dirty();
                               place(c, d);
                           } });
    }
    // The notes, top centre, level with the card column's first card (ssnewui.cpp: sscol::columnTop).
    for (const bool light : { false, true })
        for (const int variant : { 0, 1 })
        {
            const std::string theme = light ? "light" : "dark";
            scenes.push_back({ std::string(variant ? "newui-notes-two-" : "newui-notes-") + theme, light ? "light" : "dark",
                               { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIStatusDocs::kStatusRml, light),
                                 themedDoc(SSNewUIDocs::kNoticesRml, light) },
                               [variant](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                               {
                                   calm();
                                   dirty();
                                   gNotes.clear();
                                   if (variant)
                                       gNotes.push_back({ "a", "Linden Lab sent you a very long note that goes on and on to see how a note holds up when its line is longer than the room it has", "", "1.00" });
                                   gNotes.push_back({ "b", "Snapshot saved to disk", "Show in folder", variant ? "0.50" : "1.00" });
                                   gNotesModel.DirtyVariable("notes");
                                   place(c, d);
                                   for (Rml::ElementDocument* doc : d)
                                       if (Rml::Element* e = doc->GetElementById("notes"))
                                           e->SetProperty("top", std::to_string(int(sscol::columnTop(32.f, false) + 0.5f)) + "dp");
                               } });
        }
    // Fix round 1: a card whose form has four buttons (SLAOScriptedAODetected: two on the face, Dismiss,
    // the rest behind the more button), one with a lone Retry (Dismiss beside it), and a long note that
    // stops before the column at UI scale 1.5 on 1920 x 1080 (1280 dp).
    for (const bool light : { false, true })
    {
        const std::string theme = light ? "light" : "dark";
        scenes.push_back({ "newui-cards-many-" + theme, light ? "light" : "dark",
                           { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIStatusDocs::kStatusRml, light),
                             themedDoc(SSNewUIDocs::kNoticesRml, light) },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               calm();
                               gBell = "2";
                               dirty();
                               gNotes.clear();
                               gNotes.push_back({ "s", "Linden Lab sent you a very long note that goes on and on to see how a note holds up when its line is longer than the room it has beside the cards",
                                                  "", "1.00" });
                               gCol.clear();
                               gFloats.clear();
                               ColRow ao;
                               ao.key     = "c1";
                               ao.kind    = "card";
                               ao.rest    = "The attachment 'Zippy AO' looks like a scripted AO: it starts animations whenever you move. Two AOs fight over your animations.";
                               ao.hasMore = true;
                               ao.acts    = { { "Keep both", true }, { "Pause mine while it's worn", false }, { "Dismiss", false } };
                               gCol.push_back(ao);
                               ColRow up;
                               up.key  = "c2";
                               up.kind = "card";
                               up.rest = "Upload of 3 files finished with 1 error: lantern_glass.png is larger than 2048 pixels.";
                               up.acts = { { "Retry", true }, { "Dismiss", false } };
                               gCol.push_back(up);
                               gList.clear();
                               gMore.clear();
                               gListOn = false;
                               fixIds();
                               gNotesModel.DirtyAllVariables();
                               place(c, d);
                               const int   top    = int(sscol::columnTop(36.f, false) + 0.5f);
                               const float dens   = c->GetDensityIndependentPixelRatio();
                               const float wDp    = dens > 0.f ? float(c->GetDimensions().x) / dens : 1280.f;
                               const sscol::NoteSpan span = sscol::noteSpan(wDp, sscol::rightInset(0.f));
                               for (Rml::ElementDocument* doc : d)
                               {
                                   if (Rml::Element* e = doc->GetElementById("notes"))
                                   {
                                       e->SetProperty("top", std::to_string(top) + "dp");
                                       e->SetProperty("left", std::to_string(int(span.left)) + "dp");
                                       e->SetProperty("right", std::to_string(int(span.right)) + "dp");
                                   }
                                   if (Rml::Element* e = doc->GetElementById("col"))
                                   {
                                       e->SetProperty("top", std::to_string(top) + "dp");
                                       e->SetProperty("right", std::to_string(int(sscol::rightInset(0.f))) + "dp");
                                   }
                               }
                           } });
    }
    // The cards top right (board 2): the Lantern Dispenser's dialog card first (task 14b; its script
    // lists Violet White Surprise me / Amber Rose Teal: llDialog's bottom row first), three newer cards
    // under it, the list open at the column's end, the bell at 5.
    for (const bool light : { false, true })
    {
        const std::string theme   = light ? "light" : "dark";
        const std::string notices = themedDoc(SSNewUIDocs::kNoticesRml, light);
        scenes.push_back({ "newui-cards-" + theme, light ? "light" : "dark",
                           { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIStatusDocs::kStatusRml, light), notices },
                           [](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               calm();
                               gBell = "5";
                               gChat = "6"; // 1 conversation and 5 requests (board 2)
                               dirty();
                               gNotes.clear();
                               gNotes.push_back({ "s", "Snapshot saved to disk", "Show in folder", "1.00" });
                               gCol.clear();
                               gFloats.clear();
                               gCol.push_back(dialogCard("s1", "Lantern Dispenser", "Pip Larkspur", "Pick a colour for your lantern tonight.",
                                                         { "Violet", "White", "Surprise me", "Amber", "Rose", "Teal" }));
                               const auto card = [](const char* key, const char* name, const char* rest, const char* cap, const char* first, bool link)
                               {
                                   ColRow r;
                                   r.key  = key;
                                   r.kind = "card";
                                   r.name = name;
                                   r.rest = rest;
                                   r.cap  = cap;
                                   r.link = link;
                                   r.acts = { { first, true }, { "Dismiss", false } };
                                   return r;
                               };
                               gCol.push_back(card("c1", "Lantern Walk Volunteers", "sent a notice", "Saturday route: meet at the tower at 9, bring a lantern", "Open", true));
                               gCol.push_back(card("c2", "Lantern Stall", "was returned to your inventory", "From Harbour Square, by the parcel\xe2\x80\x99s owner", "Show in inventory", false));
                               gCol.push_back(card("c3", "Moonlit Markets", "sent a notice", "Market night: stalls open at 8 by the fountain", "Open", true));
                               gList.clear();
                               ListRow a;
                               a.key   = "l1";
                               a.name  = "Night Owls Photo Club";
                               a.rest  = "sent a notice";
                               a.group = true;
                               gList.push_back(a);
                               a.key  = "l2";
                               a.name = "Harbour Builders";
                               gList.push_back(a);
                               gMore   = "2 more waiting";
                               gListOn = true;
                               fixIds();
                               gNotesModel.DirtyAllVariables();
                               place(c, d);
                               // (SSNewUIStatus::bottomDp: the pill at 4 dp, 28 dp high, and its 4 dp gap)
                               const int top = int(sscol::columnTop(36.f, false) + 0.5f);
                               for (Rml::ElementDocument* doc : d)
                               {
                                   if (Rml::Element* e = doc->GetElementById("notes"))
                                       e->SetProperty("top", std::to_string(top) + "dp");
                                   if (Rml::Element* e = doc->GetElementById("col"))
                                   {
                                       e->SetProperty("top", std::to_string(top) + "dp");
                                       e->SetProperty("right", std::to_string(int(sscol::rightInset(0.f))) + "dp");
                                   }
                               }
                           } });
    }
    // In-game round 2, from the real ssnote::Cards / sscol::Column: (variant 0) the person dismissed the
    // first of three live cards with the pointer still on the column: no gap, the cards below moved up and
    // the next waiting card came in at the end; (variant 1) 76 notices adopted at login wait in the list
    // (the face shows only the one card that arrived live), the list open, "Dismiss all" its last row.
    for (const int variant : { 0, 1 })
    {
        scenes.push_back({ std::string(variant ? "newui-round2-backlog-dark" : "newui-round2-dismiss-dark"), "dark",
                           { themedDoc(SSNewUIDocs::kBarRml, false), themedDoc(SSNewUIStatusDocs::kStatusRml, false),
                             themedDoc(SSNewUIDocs::kNoticesRml, false) },
                           [variant](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               static const char* const kGroups[] = { "Night Owls Photo Club", "Harbour Builders", "Lantern Walk Volunteers",
                                                                      "Moonlit Markets", "Tidewater Sailing", "Old Mill Roleplay" };
                               ssnote::Cards cards;
                               sscol::Column col;
                               if (variant)
                                   for (int i = 0; i < 76; ++i)
                                       cards.add("b" + std::to_string(i), "", "groupnotify", true, true); // adopt(): backlog
                               for (int i = 0; i < (variant ? 1 : 5); ++i)
                                   cards.add("v" + std::to_string(i), "", "groupnotify", true); // live arrivals
                               for (int i : cards.shown())
                                   col.add(cards.cards()[size_t(i)].key, sscol::Kind::Card, 90.f);
                               col.tick(1.0, true);
                               if (!variant)
                               {
                                   cards.answer("v0"); // the person's Dismiss, the pointer on the column
                                   col.close("v0", 2.0, true);
                                   for (int i : cards.shown())
                                       col.add(cards.cards()[size_t(i)].key, sscol::Kind::Card, 90.f);
                                   col.tick(2.1, true);
                               }
                               const auto nameOf = [](const std::string& key)
                               { return std::string(kGroups[size_t(std::stoi(key.substr(1))) % 6]); };
                               calm();
                               gBell = std::to_string(ssnote::bellCount(cards));
                               dirty();
                               gNotes.clear();
                               gCol.clear();
                               gFloats.clear();
                               for (const sscol::Item& it : col.items())
                               {
                                   ColRow r;
                                   r.key  = it.key;
                                   r.kind = it.gap ? "gap" : "card";
                                   r.name = nameOf(it.key);
                                   r.rest = "sent a notice";
                                   r.cap  = "Meeting at the old mill on Saturday at 9";
                                   r.link = true;
                                   r.acts = { { "Open", true }, { "Dismiss", false } };
                                   gCol.push_back(r);
                               }
                               gList.clear();
                               for (int i : cards.listed())
                               {
                                   ListRow a;
                                   a.key   = cards.cards()[size_t(i)].key;
                                   a.name  = nameOf(a.key);
                                   a.rest  = "sent a notice";
                                   a.group = true;
                                   gList.push_back(a);
                               }
                               gMore     = std::to_string(cards.more()) + " more waiting";
                               gListOn   = variant == 1;
                               gCanSweep = gListOn && cards.more() > 0;
                               fixIds();
                               gNotesModel.DirtyAllVariables();
                               place(c, d);
                               const int top = int(sscol::columnTop(36.f, false) + 0.5f);
                               for (Rml::ElementDocument* doc : d)
                                   if (Rml::Element* e = doc->GetElementById("col"))
                                   {
                                       e->SetProperty("top", std::to_string(top) + "dp");
                                       e->SetProperty("right", std::to_string(int(sscol::rightInset(0.f))) + "dp");
                                   }
                           } });
    }
    // Task 14b: an llTextBox card (a field and Submit), a long message that scrolls inside its card with
    // llDialog's twelve buttons, and a dialog card the person dragged out of the column (its gap closed).
    // Fix round 2 (variant 1): the floating card stacked high (z-index 900) with its more menu open over
    // it: the menu and its scrim stand above every float.
    for (const int variant : { 0, 1 })
    for (const bool light : { false, true })
    {
        const std::string theme = light ? "light" : "dark";
        scenes.push_back({ std::string(variant ? "newui-dialogs-menu-" : "newui-dialogs-") + theme, light ? "light" : "dark",
                           { themedDoc(SSNewUIDocs::kBarRml, light), themedDoc(SSNewUIStatusDocs::kStatusRml, light),
                             themedDoc(SSNewUIDocs::kNoticesRml, light) },
                           [variant](Rml::Context* c, const std::vector<Rml::ElementDocument*>& d)
                           {
                               calm();
                               gBell.clear();
                               dirty();
                               gNotes.clear();
                               gCol.clear();
                               gFloats.clear();
                               gCol.push_back(dialogCard("s1", "Guest Book", "Juniper Vale", "Sign the guest book: your name and a short note.", {}, true,
                                                         "Lovely spot, thank you!"));
                               gCol.push_back(dialogCard("s2", "Harbour Teleporter", "Harbour Builders",
                                                         "Where to?\n\nEvery stop on the harbour line, from the ferry dock to the lighthouse. "
                                                         "Pick one and you are there in a moment. Stops marked * are member only; the "
                                                         "market stalls open at 8.\n\nPage 1 of 2. Next for the rest, Back to the start.\n"
                                                         "Tip: you can also say /7 and the stop's name.\n\n"
                                                         "Ferry: every 20 minutes from the dock. Lighthouse: open until midnight. "
                                                         "Gallery: this week's show is lanterns from the harbour's old boats.\n\n"
                                                         "Members: touch the kiosk by the fountain to join. Lost something? The harbour "
                                                         "office keeps what visitors leave behind for a week.",
                                                         { "<< Back", "Main", "Next >>", "Lighthouse", "Market*", "Ferry", "Tower", "Fountain",
                                                           "Boathouse", "Docks", "Gallery*", "Garden" }));
                               // dragged out to the world's middle (#floats, placed from the column's top right)
                               ColRow door = dialogCard("s3", "Loft Door", "Pip Larkspur", "Lock the loft door?", { "Lock", "Leave open" });
                               door.floating = true;
                               door.left     = "-420dp";
                               door.top      = "180dp";
                               door.z        = variant ? "900" : "1";
                               gMenuOn       = variant != 0;
                               gCardMenu     = { { "Mute this object", true }, { "Block owner", true }, { "Report", false } };
                               gFloats.clear();
                               gFloats.push_back(door);
                               // no room left under the column: a dialog waits in the list, opened in place
                               gList.clear();
                               const ColRow mail = dialogCard("s4", "Mailbox", "Juniper Vale", "Leave a letter for Juniper?", { "Write", "Not now" });
                               ListRow      w;
                               w.key   = "s4";
                               w.sd    = true;
                               w.open  = true;
                               w.name  = mail.name;
                               w.rest  = mail.owner + mail.rest;
                               w.msg   = mail.msg;
                               w.grid  = mail.grid;
                               w.hasMore = true;
                               gList.push_back(w);
                               gMore   = "1 more waiting";
                               gListOn = true;
                               fixIds();
                               gNotesModel.DirtyAllVariables();
                               place(c, d);
                               const int   top  = int(sscol::columnTop(36.f, false) + 0.5f);
                               const float dens = c->GetDensityIndependentPixelRatio();
                               const float hDp  = dens > 0.f ? float(c->GetDimensions().y) / dens : 720.f;
                               for (Rml::ElementDocument* doc : d)
                                   for (const char* id : { "col", "floats" })
                                       if (Rml::Element* e = doc->GetElementById(id))
                                       {
                                           e->SetProperty("top", std::to_string(top) + "dp");
                                           e->SetProperty("right", std::to_string(int(sscol::rightInset(0.f))) + "dp");
                                           if (std::string(id) == "col") // (ssnewuinotices.cpp: the items clip at the window, never the list)
                                               e->SetProperty("max-height", std::to_string(int(hDp - float(top) - sscol::kEdge)) + "dp");
                                       }
                               // (the menu under the Loft Door card's more button, as more() places it)
                               const float wDp = dens > 0.f ? float(c->GetDimensions().x) / dens : 1280.f;
                               for (Rml::ElementDocument* doc : d)
                                   if (Rml::Element* e = doc->GetElementById("cmenu"))
                                   {
                                       e->SetProperty("right", std::to_string(int(wDp - 798.f)) + "dp");
                                       e->SetProperty("top", std::to_string(top + 180 + 26) + "dp");
                                   }
                           } });
    }
    return scenes;
}
