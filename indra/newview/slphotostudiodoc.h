// Photo Studio's native window (#1669): the document, its data model and the model's binding. Standard and RmlUi
// headers only, so the offscreen lab (indra/rmluilab/rmluilab_photostudio.cpp) renders exactly what the viewer shows
// with the viewer's own binding (slphotostudioview.cpp fills the model, data model "pstudio").
//
// Layout only; every colour, radius and type size comes from the kit's tokens ($name). Nothing in the markup is
// assembled from strings (ids, styles and widths are the model's, written in C++), and every bound style string
// starts with a value (doc/newui-windows.md, the newui-kit check).
//
// The windows, each a box over the world with its own frame (title, close, the grip), drawn in every interface mode:
//   #ps0     Photo Studio: the top bar (Looks, Undo / Redo / History, Find, Panels) over one, two or four panes
//   #ps1..4  a pane out in a window of its own
//   #ps5     the History
//   #ps6     the standalone Scopes window
// and the shared popups: a list (a combo's, a menu's, a pane's section list), a colour's R G B editor, the value
// editor (a field over a slider's or spinner's value), the tooltip.
//
// What the pointer presses is found by id (slphotostudioview.cpp): "w-<pane>-<row>-<widget>" a widget (its parts
// by class: .pt track, .pv value, .pu / .pd arrows, .pf face, .pm master, .pc0..2 a wheel's fields, .pr reset),
// "r-<pane>-<row>" a row, "wh-<n>" / "wc-<n>" / "wg-<n>" a window's header / close / grip.
#pragma once

#include "slphotostudiopage.h"

#include <RmlUi/Core/DataModelHandle.h>

#include <cstdio>

#include <string>
#include <vector>

namespace slpsdoc
{
struct VW // a widget
{
    std::string id, label, value, colour, icon, width, labelW, height, frac, f0, f1, f2;
    int kind = 0;
    bool on = false, off = false, lit = false, strong = false, wrap = false, fill = false, edit = false, nomaster = false;
    bool tinted = false; // a text in its own colour (`colour`, always a colour: a bound style is never empty)
};
struct VR // a row
{
    std::string id, title, height;
    int kind = 0;
    bool open = true, selected = false, grow = false;
    std::vector<VW> w;
};
struct VP // a pane: a panel in the grid (0..3), out in its window, or the Scopes window's (4)
{
    std::string label, body, left, top, width, height, secId, popId, putId;
    int slot = 0; // 0..3 the panels, 4 the Scopes window's
    bool shown = false, popped = false;
    std::vector<VR> rows;
};
struct VWin // a window's frame
{
    std::string title, left, top, width, height, head, close, grip;
    bool shown = false, active = false, folded = false;
};
struct VH // a History row
{
    std::string id, what, where, now;
    bool undone = false, selected = false;
};
struct VL // a list item
{
    std::string id, label;
    bool checked = false, chosen = false;
};
struct Model
{
    std::vector<VWin> wins;    // the seven windows above
    std::vector<VP> panes;     // 0..3 the panels, 4 the Scopes window's
    std::vector<VH> history;
    std::vector<VL> list;
    // the top bar
    std::string looks, findStatus, findText;
    bool canSave = false, canDelete = false, canRevert = false, canUndo = false, canRedo = false;
    int layout = 4;
    bool historyEmpty = true;
    // the popups
    bool listShown = false, colourShown = false, editShown = false, tipShown = false;
    std::string listLeft = "0dp", listTop = "0dp", listWidth = "160dp";
    std::string colLeft = "0dp", colTop = "0dp", colR = "0%", colG = "0%", colB = "0%", colRv, colGv, colBv, colSwatch = "#000000";
    std::string editLeft = "0dp", editTop = "0dp", editWidth = "60dp";
    std::string tipLeft = "0dp", tipTop = "0dp", tip;
};


// A dp length as a style value ("120.0dp"); never empty.
inline std::string dp(float v)
{
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1fdp", v > 0.f ? v : 0.f);
    return buf;
}
inline std::string percent(float f)
{
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f%%", (f < 0.f ? 0.f : f > 1.f ? 1.f : f) * 100.f);
    return buf;
}
// The icons the pages name: reset is drawn by the document; the others show as a word.
inline const char* iconWord(const std::string& icon)
{
    if (icon == "folder")
        return "Folder";
    if (icon == "arrow_up")
        return "Up";
    if (icon == "arrow_down")
        return "Down";
    return "";
}
// A page's row as the document shows it; `pane` and `row` name it for the pointer ("r-<pane>-<row>", "w-<pane>-<row>-<i>").
inline VR toView(int pane, int row, const slps::Row& r)
{
    VR v;
    v.id = "r-" + std::to_string(pane) + "-" + std::to_string(row);
    v.title = r.title;
    v.kind = r.kind;
    v.open = r.open;
    v.selected = r.selected;
    v.grow = r.grow;
    v.height = dp(r.height > 0.f ? r.height : 24.f);
    for (size_t i = 0; i < r.w.size(); ++i)
    {
        const slps::Widget& w = r.w[i];
        VW o;
        o.id = "w-" + std::to_string(pane) + "-" + std::to_string(row) + "-" + std::to_string(i);
        o.kind = w.kind;
        o.label = w.label;
        o.value = w.value;
        o.colour = w.colour.empty() ? std::string("#000000") : w.colour;
        o.tinted = w.kind == slps::W_TEXT && !w.colour.empty();
        o.icon = w.icon == "reset" ? w.icon : std::string();
        if (!w.icon.empty() && w.icon != "reset" && o.label.empty())
            o.label = iconWord(w.icon);
        o.fill = w.fill || (w.width <= 0.f && w.kind != slps::W_BUTTON && w.kind != slps::W_CHECK);
        // A reset glyph is its square; a plain widget its classic width (a fill widget takes what the row leaves).
        const float width = o.icon == "reset" ? 22.f : w.width;
        o.width = o.fill ? dp(0.f) : (width > 0.f ? dp(width) : std::string("auto"));
        o.labelW = w.labelW > 0.f ? dp(w.labelW) : std::string("auto");
        o.height = w.height > 0.f ? dp(w.height) : std::string("auto");
        o.frac = percent(w.fraction);
        o.f0 = w.fields.size() > 0 ? w.fields[0] : std::string();
        o.f1 = w.fields.size() > 1 ? w.fields[1] : std::string();
        o.f2 = w.fields.size() > 2 ? w.fields[2] : std::string();
        o.on = w.on;
        o.off = !w.enabled;
        o.lit = w.lit;
        o.strong = w.strong;
        o.wrap = w.wrap;
        o.edit = w.editable;
        o.nomaster = w.noMaster;
        v.w.push_back(std::move(o));
    }
    return v;
}

// The binding the viewer and the lab share. Arrays before the structs that hold them.
inline bool bind(Rml::DataModelConstructor& m, Model& model)
{
    if (!m)
        return false;
    if (auto w = m.RegisterStruct<VW>())
    {
        w.RegisterMember("id", &VW::id);
        w.RegisterMember("label", &VW::label);
        w.RegisterMember("value", &VW::value);
        w.RegisterMember("colour", &VW::colour);
        w.RegisterMember("icon", &VW::icon);
        w.RegisterMember("width", &VW::width);
        w.RegisterMember("labelW", &VW::labelW);
        w.RegisterMember("height", &VW::height);
        w.RegisterMember("frac", &VW::frac);
        w.RegisterMember("f0", &VW::f0);
        w.RegisterMember("f1", &VW::f1);
        w.RegisterMember("f2", &VW::f2);
        w.RegisterMember("kind", &VW::kind);
        w.RegisterMember("on", &VW::on);
        w.RegisterMember("off", &VW::off);
        w.RegisterMember("lit", &VW::lit);
        w.RegisterMember("strong", &VW::strong);
        w.RegisterMember("wrap", &VW::wrap);
        w.RegisterMember("fill", &VW::fill);
        w.RegisterMember("edit", &VW::edit);
        w.RegisterMember("nomaster", &VW::nomaster);
        w.RegisterMember("tinted", &VW::tinted);
    }
    m.RegisterArray<std::vector<VW>>();
    if (auto r = m.RegisterStruct<VR>())
    {
        r.RegisterMember("id", &VR::id);
        r.RegisterMember("title", &VR::title);
        r.RegisterMember("height", &VR::height);
        r.RegisterMember("kind", &VR::kind);
        r.RegisterMember("open", &VR::open);
        r.RegisterMember("selected", &VR::selected);
        r.RegisterMember("grow", &VR::grow);
        r.RegisterMember("w", &VR::w);
    }
    m.RegisterArray<std::vector<VR>>();
    if (auto p = m.RegisterStruct<VP>())
    {
        p.RegisterMember("label", &VP::label);
        p.RegisterMember("body", &VP::body);
        p.RegisterMember("left", &VP::left);
        p.RegisterMember("top", &VP::top);
        p.RegisterMember("width", &VP::width);
        p.RegisterMember("height", &VP::height);
        p.RegisterMember("secId", &VP::secId);
        p.RegisterMember("popId", &VP::popId);
        p.RegisterMember("putId", &VP::putId);
        p.RegisterMember("slot", &VP::slot);
        p.RegisterMember("shown", &VP::shown);
        p.RegisterMember("popped", &VP::popped);
        p.RegisterMember("rows", &VP::rows);
    }
    m.RegisterArray<std::vector<VP>>();
    if (auto w = m.RegisterStruct<VWin>())
    {
        w.RegisterMember("title", &VWin::title);
        w.RegisterMember("left", &VWin::left);
        w.RegisterMember("top", &VWin::top);
        w.RegisterMember("width", &VWin::width);
        w.RegisterMember("height", &VWin::height);
        w.RegisterMember("head", &VWin::head);
        w.RegisterMember("close", &VWin::close);
        w.RegisterMember("grip", &VWin::grip);
        w.RegisterMember("shown", &VWin::shown);
        w.RegisterMember("active", &VWin::active);
        w.RegisterMember("folded", &VWin::folded);
    }
    m.RegisterArray<std::vector<VWin>>();
    if (auto h = m.RegisterStruct<VH>())
    {
        h.RegisterMember("id", &VH::id);
        h.RegisterMember("what", &VH::what);
        h.RegisterMember("where", &VH::where);
        h.RegisterMember("now", &VH::now);
        h.RegisterMember("undone", &VH::undone);
        h.RegisterMember("selected", &VH::selected);
    }
    m.RegisterArray<std::vector<VH>>();
    if (auto l = m.RegisterStruct<VL>())
    {
        l.RegisterMember("id", &VL::id);
        l.RegisterMember("label", &VL::label);
        l.RegisterMember("checked", &VL::checked);
        l.RegisterMember("chosen", &VL::chosen);
    }
    m.RegisterArray<std::vector<VL>>();
    m.Bind("wins", &model.wins);
    m.Bind("panes", &model.panes);
    m.Bind("history", &model.history);
    m.Bind("list", &model.list);
    m.Bind("looks", &model.looks);
    m.Bind("findStatus", &model.findStatus);
    m.Bind("findText", &model.findText);
    m.Bind("canSave", &model.canSave);
    m.Bind("canDelete", &model.canDelete);
    m.Bind("canRevert", &model.canRevert);
    m.Bind("canUndo", &model.canUndo);
    m.Bind("canRedo", &model.canRedo);
    m.Bind("layout", &model.layout);
    m.Bind("historyEmpty", &model.historyEmpty);
    m.Bind("listShown", &model.listShown);
    m.Bind("colourShown", &model.colourShown);
    m.Bind("editShown", &model.editShown);
    m.Bind("tipShown", &model.tipShown);
    m.Bind("listLeft", &model.listLeft);
    m.Bind("listTop", &model.listTop);
    m.Bind("listWidth", &model.listWidth);
    m.Bind("colLeft", &model.colLeft);
    m.Bind("colTop", &model.colTop);
    m.Bind("colR", &model.colR);
    m.Bind("colG", &model.colG);
    m.Bind("colB", &model.colB);
    m.Bind("colRv", &model.colRv);
    m.Bind("colGv", &model.colGv);
    m.Bind("colBv", &model.colBv);
    m.Bind("colSwatch", &model.colSwatch);
    m.Bind("editLeft", &model.editLeft);
    m.Bind("editTop", &model.editTop);
    m.Bind("editWidth", &model.editWidth);
    m.Bind("tipLeft", &model.tipLeft);
    m.Bind("tipTop", &model.tipTop);
    m.Bind("tip", &model.tip);
    return true;
}

// One row of a pane's body: the markup for `r` (a row of `p.rows`). Widget kinds are slps::WKind, row kinds slps::RKind.
inline const char* const kRowRml = R"rml(
<div class="psrow" data-for="r : p.rows" data-attr-id="r.id" data-class-head="r.kind == 1" data-class-item="r.kind == 2"
     data-class-sel="r.selected" data-class-grow="r.grow" data-style-min-height="r.height">
  <div class="pshead" data-if="r.kind == 1"><span class="pschev" data-class-open="r.open"></span>{{r.title}}</div>
  <div class="psw" data-for="w : r.w" data-attr-id="w.id" data-class-fill="w.fill" data-class-off="w.off" data-style-width="w.width"
       data-style-height="w.height" data-class-k0="w.kind == 0" data-class-k1="w.kind == 1" data-class-k7="w.kind == 7" data-class-k8="w.kind == 8">
    <div class="pst" data-if="w.kind == 0 && !w.tinted" data-class-lit="w.lit" data-class-strong="w.strong" data-class-wrap="w.wrap">{{w.label}}</div>
    <div class="pst" data-if="w.kind == 0 && w.tinted" data-class-wrap="w.wrap" data-style-color="w.colour">{{w.label}}</div>
    <div class="psl" data-if="(w.kind == 1 || w.kind == 2) && w.label != ''" data-class-lit="w.lit" data-style-width="w.labelW">{{w.label}}</div>
    <div class="pt" data-if="w.kind == 1"><div class="tr"><div class="fl" data-style-width="w.frac"></div></div></div>
    <div class="pv" data-if="w.kind == 1" data-class-edit="w.edit">{{w.value}}</div>
    <div class="pspin" data-if="w.kind == 2"><div class="pv edit">{{w.value}}</div><div class="pu"><span class="pschev up"></span></div><div class="pd"><span class="pschev"></span></div></div>
    <div class="pscheck" data-if="w.kind == 3" data-class-on="w.on"><div class="box"><div class="tick"></div></div><span data-class-lit="w.lit">{{w.label}}</span></div>
    <div class="pscombo" data-if="w.kind == 4 || w.kind == 9" data-class-edit="w.edit"><span class="cv" data-class-pv="w.edit">{{w.kind == 4 ? w.value : w.label}}</span><span class="pschev"></span></div>
    <div class="psbtn" data-if="w.kind == 5" data-class-on="w.on" data-class-icon="w.icon != ''"><span data-if="w.icon == ''">{{w.label}}</span><div class="rst" data-if="w.icon == 'reset'"><div class="a"></div><div class="b"></div></div></div>
    <div class="psswatch" data-if="w.kind == 6"><div class="sw" data-style-background-color="w.colour"></div></div>
    <div class="pswheel" data-if="w.kind == 7">
      <div class="wl"><span data-class-lit="w.lit">{{w.label}}</span><div class="pr psbtn icon"><div class="rst"><div class="a"></div><div class="b"></div></div></div></div>
      <psplot class="pf"></psplot>
      <div class="wm" data-if="!w.nomaster"><div class="pm pt"><div class="tr"><div class="fl" data-style-width="w.frac"></div></div></div><div class="pv">{{w.value}}</div></div>
      <div class="wf"><div class="pc0 pv edit">{{w.f0}}</div><div class="pc1 pv edit">{{w.f1}}</div><div class="pc2 pv edit">{{w.f2}}</div></div>
      <div class="wc"><span>R</span><span>G</span><span>B</span></div>
    </div>
    <psplot class="pf" data-if="w.kind == 8"></psplot>
    <div class="psfield" data-if="w.kind == 10"><span data-if="w.value == ''" class="ph">{{w.label}}</span>{{w.value}}</div>
  </div>
</div>)rml";

// The whole document for the rows' markup (kRowRml) and the windows.
inline std::string rml()
{
    std::string body = R"rml(<rml><head><title>photostudio</title><style>
body { position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: none; }
.pswin { position: absolute; box-sizing: border-box; background-color: $solid; border: 1dp $border; border-radius: $radiusPanel;
         pointer-events: auto; display: flex; flex-direction: column; overflow: hidden; }
.pswin.active { border-color: $borderStrong; }
.pswin.folded { height: 32dp; }
.pswh { flex: 0 0 32dp; height: 32dp; display: flex; flex-direction: row; align-items: center; padding: 0 4dp 0 12dp; border-bottom: 1dp $border; }
.pswh .tt { flex: 1 1 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; font-weight: $weightStrong; color: $muted; }
.pswin.active .pswh .tt { color: $text; }
.pswh .wbtn { width: 26dp; height: 26dp; display: flex; align-items: center; justify-content: center; border-radius: $radius; }
.pswh .wbtn:hover { background-color: $hover; }
.pswh .wbtn .ic-x { margin-right: 0; }
.psgrip { position: absolute; right: 0; bottom: 0; width: 14dp; height: 14dp; cursor: nwse-resize; }
.psgrip .a, .psgrip .b { position: absolute; height: 1.5dp; background-color: $borderStrong; transform: rotate(-45deg); }
.psgrip .a { right: 1dp; bottom: 5dp; width: 10dp; }
.psgrip .b { right: 0; bottom: 2dp; width: 5dp; }
.psbar { flex: 0 0 auto; display: flex; flex-direction: row; flex-wrap: wrap; align-items: center; gap: 4dp; padding: 6dp 8dp; border-bottom: 1dp $border; }
.psbar .grp { display: flex; flex-direction: row; align-items: center; gap: 2dp; margin-right: 8dp; }
.psbar .pscombo.lk { flex: 0 0 180dp; width: 180dp; }
.psbar .find { width: 220dp; }
.psbar .stat { flex: 1 1 120dp; color: $muted; font-size: $fontCaption; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.psbar .seg { flex: 0 0 auto; padding: 0 8dp; }
.psgrid { position: relative; flex: 1 1 0; margin: 4dp; }
.pspane { position: absolute; box-sizing: border-box; border: 1dp $border; border-radius: $radius; display: flex; flex-direction: column; }
.pspopbox { display: flex; flex: 1 1 0; flex-direction: column; min-height: 0; }
.pswin .pspane.full { position: relative; flex: 1 1 0; border-width: 0; border-radius: 0; }
.psph { flex: 0 0 30dp; height: 30dp; display: flex; flex-direction: row; align-items: center; gap: 4dp; padding: 0 4dp; border-bottom: 1dp $border; }
.psph .pscombo { flex: 1 1 0; }
.psbody { flex: 1 1 0; overflow-y: auto; display: flex; flex-direction: column; padding: 0 6dp 6dp 6dp; }
.psbody scrollbarvertical { width: 6dp; margin-left: 2dp; }
.psbody scrollbarvertical slidertrack { background-color: transparent; }
.psbody scrollbarvertical sliderbar { min-height: 24dp; border-radius: 3dp; background-color: $borderStrong; }
.psbody scrollbarvertical sliderarrowdec, .psbody scrollbarvertical sliderarrowinc { width: 0; height: 0; }
.psnote { margin: 16dp; color: $muted; }
.psrow { flex: 0 0 auto; display: flex; flex-direction: row; align-items: center; gap: 4dp; min-height: 24dp; }
.psrow.grow { flex: 1 1 auto; align-items: stretch; }
.psrow.head { margin-top: 6dp; border-bottom: 1dp $border; }
.psrow.item { padding: 0 4dp; border-radius: $radius; }
.psrow.item:hover { background-color: $hover; }
.psrow.sel { background-color: $selected; }
.pshead { flex: 1 1 0; height: 26dp; line-height: 26dp; color: $accent; font-weight: $weightStrong; white-space: nowrap; overflow: hidden; }
.pschev { display: inline-block; width: 6dp; height: 6dp; margin: 0 8dp 2dp 2dp; border-right: 1.5dp $muted; border-bottom: 1.5dp $muted; transform: rotate(-45deg); }
.pschev.open { transform: rotate(45deg); }
.pschev.up { transform: rotate(-135deg); margin-bottom: -2dp; }
.psw { flex: 0 0 auto; display: flex; flex-direction: row; align-items: center; min-width: 0; }
.psw.fill { flex: 1 1 0; }
.psw.off { opacity: 0.45; }
.psw.k7 { flex-direction: column; align-items: stretch; }
.psw.k8 { align-self: stretch; }
.pst { flex: 1 1 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; color: $muted; }
.pst.strong { color: $text; font-weight: $weightStrong; margin-top: 4dp; }
.pst.wrap { white-space: normal; font-size: $fontCaption; }
.lit { color: $accent; font-weight: $weightStrong; }
.psl { flex: 0 0 auto; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; color: $muted; padding-right: 4dp; }
.pt { flex: 1 1 0; height: 16dp; min-width: 40dp; }
.pt .tr { margin-top: 6dp; height: 4dp; border-radius: 2dp; background-color: $chip; }
.pt .fl { height: 4dp; border-radius: 2dp; background-color: $accent; }
.pv { flex: 0 0 52dp; width: 52dp; text-align: right; white-space: nowrap; overflow: hidden; padding: 0 2dp; }
.pv.edit { border-radius: $radius; background-color: $field; border: 1dp $border; height: 20dp; line-height: 18dp; box-sizing: border-box; }
.pspin { flex: 1 1 0; display: flex; flex-direction: row; align-items: center; }
.pspin .pv { flex: 1 1 0; width: auto; min-width: 36dp; }
.pspin .pu, .pspin .pd { width: 16dp; height: 20dp; display: flex; align-items: center; justify-content: center; border-radius: $radius; }
.pspin .pu:hover, .pspin .pd:hover { background-color: $hover; }
.pscheck { display: flex; flex-direction: row; align-items: center; white-space: nowrap; }
.pscheck .box { width: 14dp; height: 14dp; margin-right: 6dp; box-sizing: border-box; border: 1.5dp $borderStrong; border-radius: 3dp; }
.pscheck.on .box { background-color: $accent; border-color: $accent; }
.pscheck .tick { display: none; }
.pscheck.on .tick { display: block; margin: 1dp 0 0 3.5dp; width: 3dp; height: 6dp; border-right: 1.5dp $onAccent; border-bottom: 1.5dp $onAccent; transform: rotate(40deg); }
.pscombo { flex: 1 1 0; display: flex; flex-direction: row; align-items: center; height: 22dp; padding: 0 2dp 0 8dp; box-sizing: border-box;
           border-radius: $radius; background-color: $field; border: 1dp $border; min-width: 0; }
.pscombo:hover { border-color: $borderStrong; }
.pscombo .cv { flex: 1 1 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.pscombo .pschev { transform: rotate(45deg); margin-bottom: 4dp; }
.psbtn { flex: 1 1 0; height: 22dp; line-height: 20dp; padding: 0 8dp; box-sizing: border-box; border-radius: $radius; border: 1dp $border;
         text-align: center; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.psbtn:hover { background-color: $hover; }
.psbtn.on { background-color: $selected; }
.psbtn.icon { flex: 0 0 22dp; width: 22dp; padding: 0; border-color: transparent; }
.rst { position: relative; width: 12dp; height: 12dp; margin: 4dp auto 0 auto; }
.rst .a { position: absolute; left: 0; top: 0; width: 12dp; height: 12dp; box-sizing: border-box; border: 1.5dp $muted; border-radius: 6dp; border-top-color: transparent; }
.rst .b { position: absolute; left: 7dp; top: -1dp; width: 5dp; height: 5dp; box-sizing: border-box; border-right: 1.5dp $muted; border-top: 1.5dp $muted; transform: rotate(20deg); }
.psswatch { flex: 0 0 auto; height: 22dp; padding: 2dp; box-sizing: border-box; border: 1dp $border; border-radius: $radius; }
.psswatch .sw { width: 40dp; height: 16dp; border-radius: 2dp; }
.pswheel .wl { display: flex; flex-direction: row; align-items: center; height: 20dp; }
.pswheel .wl span { flex: 1 1 0; color: $muted; }
.pswheel .pf { flex: 1 1 0; display: block; min-height: 60dp; margin: 2dp 0; }
.pswheel .wm { display: flex; flex-direction: row; align-items: center; height: 18dp; }
.pswheel .wm .pv { flex: 0 0 34dp; width: 34dp; font-size: $fontCaption; }
.pswheel .wf { display: flex; flex-direction: row; gap: 2dp; height: 20dp; }
.pswheel .wf .pv { flex: 1 1 0; width: auto; font-size: $fontCaption; text-align: center; }
.pswheel .wc { display: flex; flex-direction: row; gap: 2dp; height: 12dp; font-size: $fontCaption; color: $muted; }
.pswheel .wc span { flex: 1 1 0; text-align: center; }
psplot { display: block; }
.psw.k8 psplot { width: 100%; height: 100%; }
.psfield { flex: 1 1 0; height: 22dp; line-height: 20dp; padding: 0 8dp; box-sizing: border-box; border-radius: $radius; background-color: $field; border: 1dp $border;
           white-space: nowrap; overflow: hidden; }
.psfield .ph { color: $muted; }
input.psin { display: block; box-sizing: border-box; height: 22dp; padding: 0 8dp; line-height: 20dp; border-radius: $radius; background-color: $field;
             border: 1dp $border; font-family: Inter; font-size: $fontBody; color: $text; }
input.psin:focus { border-color: $accent; }
.pshist { flex: 1 1 0; overflow-y: auto; padding: 4dp; }
.pshr { display: flex; flex-direction: row; height: 22dp; line-height: 22dp; padding: 0 6dp; border-radius: $radius; gap: 8dp; }
.pshr:hover { background-color: $hover; }
.pshr.sel { background-color: $selected; }
.pshr.undone { color: $muted; }
.pshr .what { flex: 1 1 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.pshr .where { flex: 0 0 110dp; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; color: $muted; }
.pshr .now { flex: 0 0 40dp; color: $accent; }
.psfoot { flex: 0 0 auto; display: flex; flex-direction: row; justify-content: flex-end; padding: 6dp 8dp; border-top: 1dp $border; }
.psfoot .psbtn { flex: 0 0 80dp; }
.pspop { position: absolute; z-index: 1000; box-sizing: border-box; background-color: $solidRaised; border: 1dp $borderStrong; border-radius: $radius; padding: 4dp;
         pointer-events: auto; max-height: 420dp; overflow-y: auto; }
.psli { height: 22dp; line-height: 22dp; padding: 0 8dp 0 22dp; border-radius: $radius; white-space: nowrap; position: relative; }
.psli:hover { background-color: $hover; }
.psli.chosen { background-color: $selected; }
.psli .ck { position: absolute; left: 8dp; top: 5dp; width: 3dp; height: 7dp; border-right: 1.5dp $text; border-bottom: 1.5dp $text; transform: rotate(40deg); }
.pscol { width: 240dp; }
.pscol .csw { height: 18dp; border-radius: 3dp; margin-bottom: 4dp; }
.pscol .psrow .psl { width: 16dp; }
#pstip { position: absolute; z-index: 1002; max-width: 320dp; padding: 6dp 8dp; background-color: $solidRaised; border: 1dp $borderStrong; border-radius: $radius;
         font-size: $fontCaption; color: $text; pointer-events: none; }
/* the popups, the value editor and the tip sit above every window: a press raises its window (z-index 2 and up) */
#psedit { position: absolute; z-index: 1001; }
</style></head>
<body data-model="pstudio">
)rml";
    // A pane's frame and body: `p` names the pane ("p" in the grid's loop, "panes[2]" in its own window); its header has
    // its section list and its pop-out (or put-back) button.
    const auto pane = [](const std::string& p, const char* cls, bool inWindow)
    {
        std::string s = std::string("<div class=\"pspane ") + cls + "\"";
        s += inWindow ? std::string(">")
                      : " data-if=\"" + p + ".shown && " + p + ".slot < 4\" data-style-left=\"" + p + ".left\" data-style-top=\"" + p +
                            ".top\" data-style-width=\"" + p + ".width\" data-style-height=\"" + p + ".height\">";
        s += "<div class=\"psph\"><div class=\"pscombo\" data-attr-id=\"" + p + ".secId\"><span class=\"cv\">{{" + p + ".label}}</span><span class=\"pschev\"></span></div>";
        s += "<div class=\"psbtn icon\" data-attr-id=\"" + p + ".popId\"" + (inWindow ? std::string("") : " data-if=\"!" + p + ".popped\"") + ">";
        s += inWindow ? "<span class=\"pschev\" style=\"transform: rotate(135deg);\"></span></div></div>" : "<span class=\"pschev\" style=\"transform: rotate(-135deg);\"></span></div></div>";
        if (!inWindow)
            s += "<div class=\"psnote\" data-if=\"" + p + ".popped\">This panel is in a window of its own. Closing that window puts it back here, and so does the button below.<br/><br/>"
                 "<div class=\"psbtn\" data-attr-id=\"" + p + ".putId\" style=\"flex: 0 0 auto; display: inline-block;\">Put it back</div></div>";
        s += "<div class=\"psbody\" data-attr-id=\"" + p + ".body\"" + (inWindow ? std::string("") : " data-if=\"!" + p + ".popped\"") + ">";
        std::string rows = kRowRml;
        for (size_t at = rows.find("p.rows"); at != std::string::npos; at = rows.find("p.rows", at + p.size() + 5))
            rows.replace(at, 6, p + ".rows");
        s += rows;
        s += "</div></div>";
        return s;
    };
    const auto frame = [](const char* index, const std::string& content)
    {
        std::string s = std::string("<div class=\"pswin\" data-if=\"wins[") + index + "].shown\" id=\"ps" + index + "\" data-class-active=\"wins[" + index +
                        "].active\" data-class-folded=\"wins[" + index + "].folded\" data-style-left=\"wins[" + index + "].left\" data-style-top=\"wins[" +
                        index + "].top\" data-style-width=\"wins[" + index + "].width\" data-style-height=\"wins[" + index + "].height\">";
        s += std::string("<div class=\"pswh\" data-attr-id=\"wins[") + index + "].head\"><span class=\"tt\">{{wins[" + index + "].title}}</span>";
        s += std::string("<div class=\"wbtn\" data-attr-id=\"wins[") + index + "].close\"><ic name=\"x\"/></div></div>";
        s += content;
        s += std::string("<div class=\"psgrip\" data-attr-id=\"wins[") + index + "].grip\"><div class=\"a\"></div><div class=\"b\"></div></div></div>";
        return s;
    };
    // Photo Studio
    std::string main = R"rml(<div class="psbar">
  <div class="grp"><div class="pscombo lk" id="looks"><span class="cv">{{looks}}</span><span class="pschev"></span></div>
    <div class="psbtn" id="lsave" data-class-off="!canSave" style="flex: 0 0 auto;">Save</div>
    <div class="psbtn" id="lsaveas" style="flex: 0 0 auto;">Save as</div>
    <div class="psbtn" id="ldel" data-class-off="!canDelete" style="flex: 0 0 auto;">Delete</div>
    <div class="psbtn" id="lrev" data-class-off="!canRevert" style="flex: 0 0 auto;">Revert</div></div>
  <div class="grp"><div class="psbtn" id="undo" data-class-off="!canUndo" style="flex: 0 0 auto;">Undo</div>
    <div class="psbtn" id="redo" data-class-off="!canRedo" style="flex: 0 0 auto;">Redo</div>
    <div class="psbtn" id="hist" style="flex: 0 0 auto;">History</div></div>
  <div class="grp"><input type="text" class="psin find" id="psfind" placeholder="Find a setting or section (Ctrl+F)"/></div>
  <div class="grp"><span class="caption" style="margin-right: 4dp;">Panels</span><div class="segmented">
    <div class="seg" id="lay-1" data-class-on="layout == 1">One</div><div class="seg" id="lay-2" data-class-on="layout == 2">Two</div>
    <div class="seg" id="lay-4" data-class-on="layout == 4">Four</div></div></div>
  <div class="stat">{{findStatus}}</div>
</div>
<div class="psgrid"><div data-for="p : panes">)rml";
    main += pane("p", "", false);
    main += "</div></div>";
    body += frame("0", main);
    // the panes out in windows of their own
    for (int i = 0; i < 4; ++i)
        body += frame(std::to_string(i + 1).c_str(), pane("panes[" + std::to_string(i) + "]", "full", true));
    // the History
    body += frame("5", R"rml(<div class="pshist">
  <div class="psnote" data-if="historyEmpty">Each change to the grade is listed here as you make it.</div>
  <div class="pshr" data-for="h : history" data-attr-id="h.id" data-class-sel="h.selected" data-class-undone="h.undone">
    <span class="what">{{h.what}}</span><span class="where">{{h.where}}</span><span class="now">{{h.now}}</span></div>
</div>
<div class="psfoot"><div class="psbtn" id="hgo">Go to</div></div>)rml");
    // the standalone Scopes window
    {
        std::string rows = kRowRml;
        rows.replace(rows.find("p.rows"), 6, "panes[4].rows");
        body += frame("6", "<div class=\"pspane full\"><div class=\"psbody\" data-attr-id=\"panes[4].body\">" + rows + "</div></div>");
    }
    // the popups
    body += R"rml(
<div class="pspop" id="pslist" data-if="listShown" data-style-left="listLeft" data-style-top="listTop" data-style-width="listWidth">
  <div class="psli" data-for="l : list" data-attr-id="l.id" data-class-chosen="l.chosen"><div class="ck" data-if="l.checked"></div>{{l.label}}</div>
</div>
<div class="pspop pscol" id="pscolour" data-if="colourShown" data-style-left="colLeft" data-style-top="colTop">
  <div class="csw" data-style-background-color="colSwatch"></div>
  <div class="psrow"><span class="psl">R</span><div class="pt" id="ct-0"><div class="tr"><div class="fl" data-style-width="colR"></div></div></div><div class="pv">{{colRv}}</div></div>
  <div class="psrow"><span class="psl">G</span><div class="pt" id="ct-1"><div class="tr"><div class="fl" data-style-width="colG"></div></div></div><div class="pv">{{colGv}}</div></div>
  <div class="psrow"><span class="psl">B</span><div class="pt" id="ct-2"><div class="tr"><div class="fl" data-style-width="colB"></div></div></div><div class="pv">{{colBv}}</div></div>
</div>
<input type="text" class="psin" id="psedit" data-if="editShown" data-style-left="editLeft" data-style-top="editTop" data-style-width="editWidth"/>
<div id="pstip" data-if="tipShown" data-style-left="tipLeft" data-style-top="tipTop">{{tip}}</div>
</body></rml>)rml";
    return body;
}
} // namespace slpsdoc
