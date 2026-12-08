// #703 The new interface's documents (RML), in one place: the viewer's controllers load them
// (ssnewui.cpp, ssnewuitools.cpp; the windows are in ssnewuiwindowdocs.h) and the offscreen lab renders them with
// sample models (indra/rmluilab). Layout only: colours, type, radii and the controls come from
// the kit (ssnewuikitstyle.cpp), through SSNewUIKit::themed. The newui-kit check holds them to
// that (no colour, font or type-size literals) and checks their markup like camera-rml.
// Camera mode's document stays with its view (sscameraview.cpp, kCameraRml).
#pragma once

namespace SSNewUIDocs
{
// The top bar (boards 1 and 13, decision 1) in its default style, Fit to content: three pills with
// the world between them. The left pill at the window's left edge: the Menu button (its icon alone,
// "Menu (F10)" on pointing), the place chip (the place's mark and name) with Home and the favourites star
// after it as the bar's own icon buttons, then the top bar's pins with icon and name (Map and Upload by default). The command field
// is itself the centre pill, on the window's centre line. The status area is the right pill, in its own
// document (ssnewuistatusdocs.h). SSNewUI places all three through ssbar::fit (ssnewuibarlayout.h): the
// field's left and width, the place name's width, the pins' names and the field as its icon on a narrow
// window. Only the pills take the pointer: between them is the world (rule 7.13). The upload list and
// the place's and the star's lists open under what opened them (#navpop). Data model "bar".
inline constexpr const char* kBarRml = R"rml(<rml><head><title>bar</title><style>
body { position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: none; }
#barwrap { position: absolute; left: 0; right: 0; height: 28dp; pointer-events: none; }
#left { position: absolute; left: 4dp; top: 0; display: flex; flex-direction: row; align-items: center; gap: 4dp; white-space: nowrap; }
#placeName { white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
#pins { display: flex; flex-direction: row; align-items: center; gap: 4dp; }
#left.nonames .pname { display: none; }
#left.nonames .pname.keep { display: inline; }
#left.nonames .tbtn .tic + .pname { margin-left: 0; }
#command { position: absolute; top: 0; left: 460dp; width: 360dp; }
#command .ctext { flex: 1 1 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
#command.iconic { justify-content: center; padding: 0; }
#command.iconic .ctext, #command.iconic .hk { display: none; }
#command.iconic .tic { margin-right: 0; }
.nav-menu { decorator: llimage(NewUI_Menu_Icon solid); }
.nav-place { decorator: llimage(NewUI_Place_Icon solid); }
.nav-home { decorator: llimage(NewUI_Home_Icon solid); }
.nav-favourite { decorator: llimage(NewUI_Star_Icon solid); }
.nav-find { decorator: llimage(NewUI_Search_Icon solid); }
#navscrim { pointer-events: auto; }
#navpop { position: absolute; left: 4dp; top: 36dp; width: 440dp; max-height: 420dp; overflow-y: auto; pointer-events: auto; text-align: left; }
#navpop.upload { width: 220dp; }
/* a classic Upload menu separator: a line between the rows (the kit's .menu .sep), never chosen */
#navpop .opt.line { min-height: 0; height: 1dp; padding: 0; margin: 4dp 0; border-radius: 0; background-color: $border; opacity: 1; cursor: default; pointer-events: none; }
#navpop .opt.line .label { display: none; }
/* the place field (task 22, board 1c, decision 1.1): the field over the chip to the left pill's end,
   the list under the pill, the chip's and a favourite's menu; placed by SSNewUIPlace (bound styles) */
#placescrim, #placemenuscrim { pointer-events: auto; }
#placefield { position: absolute; pointer-events: auto; }
#left.placing #place, #left.placing #pins { visibility: hidden; } /* under the field: covered, nothing moves */
#placepop { position: absolute; max-height: 480dp; overflow-y: auto; pointer-events: auto; text-align: left; }
#placemenu { pointer-events: auto; text-align: left; }
.nav-favourited { decorator: llimage(NewUI_StarFilled_Icon solid); }
/* the top bar's styles (decision 1 / 2, board 1b; SSNewUI sets the class). Full width: one 28 dp strip
   flush with the edge, its line toward the world, the groups on it without pills of their own and the
   command field a field. No background: each control on its own pill of the raised surface. */
#barwrap.full { height: 28dp; background-color: $bar; border-bottom: 1dp $border; pointer-events: auto; }
#barwrap.full.atbottom { border-bottom-width: 0; border-top: 1dp $border; }
#barwrap.full .toppill { background-color: transparent; border-width: 0; }
#barwrap.full #left { left: 8dp; }
#barwrap.full #command { top: 3dp; height: 22dp; border-radius: $radiusControl; background-color: $field; border: 1dp $border; }
.glass #barwrap.full { backdrop-filter: $blur; }
.glass #barwrap.full .floatbar, .glass #barwrap.nobg #left { backdrop-filter: none; }
#barwrap.nobg #left { background-color: transparent; border-width: 0; padding: 0; gap: 6dp; pointer-events: none; } /* only its pills are the bar (rule 7.13) */
#barwrap.nobg #pins { gap: 6dp; }
#barwrap.nobg #hamburger, #barwrap.nobg #place, #barwrap.nobg #pins .tbtn { height: $barH; box-sizing: border-box; background-color: $raised;
                                                                           border: 1dp $border; border-radius: $radiusPill; }
#barwrap.nobg #place { padding: 0 4dp; }
#barwrap.nobg #hamburger, #barwrap.nobg #place, #barwrap.nobg #pins .tbtn { pointer-events: auto; }
.glass #barwrap.nobg #hamburger, .glass #barwrap.nobg #place, .glass #barwrap.nobg #pins .tbtn { backdrop-filter: $blur; }
/* a pin dragged (task 11): in No background the pins' pills light, not the space between them; a
   lifted pin or the gap is only its dashed outline */
#barwrap.nobg #left.droplit, #barwrap.nobg #left.dropon { decorator: none; }
#barwrap.nobg #left.droplit #pins .tbtn { decorator: linear-gradient(180deg, $selectedSoft, $selectedSoft); }
#barwrap.nobg #left.dropon #pins .tbtn { decorator: linear-gradient(180deg, $selected, $selected); }
#barwrap.nobg #pins .tbtn.lifted, #barwrap.nobg #pins .tbtn.dropgap { background-color: transparent; border-color: transparent; decorator: none; }
.glass #barwrap.nobg #pins .tbtn.lifted, .glass #barwrap.nobg #pins .tbtn.dropgap { backdrop-filter: none; }
</style></head><body><div data-model="bar">
<div id="barwrap">
  <div id="left" class="floatbar toppill" data-class-droplit="dropLit == 1" data-class-dropon="dropLit == 2" data-class-placing="placeOpen">
    <div id="hamburger" class="tbtn" role="button" aria-label="Menu" data-attr-title="menuTip" data-class-on="menuOpen" data-event-click="menu()"><div class="tic nav-menu"></div></div>
    <div id="place" class="placegroup">
      <div class="placechip"><div id="location" class="pl" data-event-click="placeChip()" data-attr-title="location"><div class="tic nav-place"></div><div id="placeName">{{location}}</div></div></div>
      <div id="home" class="tbtn pi" title="Teleport home" data-event-click="home()"><div class="tic nav-home"></div></div>
      <div id="star" class="tbtn pi" data-if="placeStar != 0" data-class-fav="placeStar == 2" data-attr-title="placeStarTip" data-event-click="placeStarClick()"><div class="tic" data-class-nav-favourite="placeStar != 2" data-class-nav-favourited="placeStar == 2"></div></div>
    </div>
    <div id="pins"><div class="tbtn" data-for="p : pins" data-attr-id="p.dom" data-attr-title="p.label" data-class-on="p.upload &amp;&amp; navOpen &amp;&amp; navMode == 3" data-class-lifted="p.lifted" data-class-dropgap="p.gap" data-event-mousedown="pinPress(p.id)" data-event-click="pinRun(p.id)"><div class="tic" data-if="p.icon != ''" data-style-decorator="p.icon == '' ? 'none' : p.icon"></div><span class="pname" data-class-keep="p.icon == ''">{{p.label}}</span><div class="dash"><div class="dt"></div><div class="db"></div><div class="dl"></div><div class="dr"></div><div class="c1"></div><div class="c2"></div><div class="c3"></div><div class="c4"></div></div></div></div>
  </div>
  <div id="command" class="floatbar toppill topfield" data-class-droplit="dropLit == 1" data-class-dropon="dropLit == 2" data-attr-title="hint" data-event-click="open()"><div class="tic nav-find"></div><div class="ctext">{{hint}}</div><span class="hk" data-if="key != ''">{{key}}</span></div>
</div>
<div id="navscrim" class="scrim clear" data-if="navOpen" data-event-click="navClose()"></div>
<div id="navpop" class="popover menu" data-if="navOpen" data-class-upload="navMode == 3">
  <div class="opt" data-for="n : navLabels" data-class-line="navLine[it_index] == 1" data-class-selected="it_index == navSelected" data-class-off="navEnabled[it_index] == 0" data-event-click="navPick(it_index)"><div class="label">{{n}}</div></div>
</div>
<div id="placescrim" class="scrim clear" data-if="placeOpen" data-event-click="placeClose()"></div>
<div id="placefield" class="pfield" data-if="placeOpen" data-style-left="placeFieldL" data-style-top="placeFieldT" data-style-width="placeFieldW"><div class="tic nav-place"></div><input id="address" class="bare" type="text" maxlength="512" data-value="placeText"/></div>
<div id="placepop" class="popover plist" data-if="placeOpen &amp;&amp; placeRows.size &gt; 0" data-style-left="placePopL" data-style-width="placePopW" data-style-top="placePopT" data-style-bottom="placePopB">
  <div class="pitem" data-for="r : placeRows">
    <div class="psec" data-if="r.kind == 0"><span>{{r.label}}</span></div>
    <div class="prow" data-if="r.kind != 0" data-attr-data-row="it_index" data-class-selected="it_index == placeSel" data-attr-title="r.label" data-event-click="placePick(it_index)"><div class="pic" data-style-decorator="r.icon"></div><div class="plabel"><span data-for="p : r.parts" data-class-hit="p.hit">{{p.text}}</span></div><div class="ppath" data-if="r.path != ''">{{r.path}}</div></div>
  </div>
  <div class="pfoot"><span class="pk"><span class="hk">&#8593;</span><span class="hk">&#8595;</span><span class="ht">choose</span></span><span class="pk"><span class="hk">Enter</span><span class="ht">go there</span></span><span class="pk"><span class="hk">Esc</span><span class="ht">close</span></span></div>
</div>
<div id="placemenuscrim" class="scrim clear" data-if="placeMenuOpen" data-event-click="placeMenuClose()"></div>
<div id="placemenu" class="popover menu" data-if="placeMenuOpen" data-style-left="placeMenuL" data-style-top="placeMenuT">
  <div class="opt" data-for="m : placeMenuRows" data-event-click="placeMenuPick(it_index)"><div class="label">{{m}}</div></div>
</div></div></body></rml>)rml";

// The command surface (board 4): search menus, windows, settings and landmarks; each result says what
// it is (muted) and where to browse to it, the matched letters semibold; the keys it takes are shown
// under the results. Data model "palette".
inline constexpr const char* kPaletteRml = R"rml(<rml><head><title>palette</title><style>
body { position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: none; }
#scrim { pointer-events: auto; }
#surface { pointer-events: auto; left: 50%; margin-left: -300dp; width: 600dp; top: 96dp; }
#queryBox { display: flex; flex-direction: row; align-items: center; height: 32dp; line-height: 32dp; border-color: $accent; } /* it always has the keyboard */
#queryBox .tic { width: 14dp; height: 14dp; flex: 0 0 14dp; margin-right: 8dp; image-color: $muted; decorator: llimage(NewUI_Search_Icon solid); }
#query { font-size: $fontTitle; flex: 1 1 0; width: auto; }
#results { margin-top: 8dp; max-height: 420dp; }
#results .opt { box-sizing: border-box; min-height: 28dp; padding: 4dp 8dp; }
#results .opt + .opt { margin-top: 4dp; }
#results .pinb { height: 20dp; }
.empty { padding: 8dp; }
</style></head><body><div data-model="palette">
<div id="scrim" class="scrim" data-event-click="close()"></div>
<div id="surface" class="popover">
  <div id="queryBox" class="field"><div class="tic"></div><input id="query" class="bare" type="text" data-value="query" data-attr-placeholder="prompt"/></div>
  <div id="results" class="list">
    <div class="opt" data-for="r : rows" data-class-selected="it_index == selected" data-class-off="r.off" data-event-click="run(it_index)">
      <div class="kind">{{r.kind}}</div><div class="mk"><div class="ckb" data-if="r.check" data-class-on="r.on"><div class="t"></div></div></div>
      <div class="label"><span data-for="p : r.parts" data-class-hit="p.hit">{{p.text}}</span></div><div class="path">{{r.path}}</div>
      <div class="pinb" data-if="r.canPin" data-event-click="pin(it_index)"><div class="pic"></div><span>{{r.pin}}</span></div>
      <div class="hk" data-if="r.shortcut != ''">{{r.shortcut}}</div>
      <div class="toggle" data-if="r.toggle" data-class-on="r.on"><div class="knob"></div></div>
    </div>
    <div class="empty caption" data-if="rows.size == 0">No matches</div>
  </div>
  <div class="keys"><span class="hk">&#8593;</span><span class="hk">&#8595;</span><span class="ht end">choose</span><span class="hk">Enter</span><span class="ht end">{{enterWord}}</span><span class="hk">&#8592;</span><span class="hk">&#8594;</span><span class="ht end">change a setting</span><span class="hk" data-if="enterWord == 'open'">Shift Enter</span><span class="ht end" data-if="enterWord == 'open'">pin to the top bar</span><span class="hk">Esc</span><span class="ht">close</span></div>
</div></div></body></rml>)rml";

// The pin bars (decision 2, rule 1.8; boards 1, 1b, 5, 5b), grown from the tool grid. The bottom bar:
// its pins, icon and name while they fit in half the window's width, else icons in up to three rows
// (.rows, decision 17), on one rounded surface at the bottom centre (Fit to content), the grip on
// its inner edge while the pointer is on the kept-open bar; folded, its edge tab with the grip mark,
// 88 x 12 dp, flush with the bottom edge (#tab takes the pointer 4 dp beyond the face). A side bar
// (#bar-l, #bar-r): 44 dp, icons only (names on pointing, or with its names switch on), centred along
// the edge, past half the edge a grid of up to three columns (.grid, decision 17); its tab 12 x 88 dp. Each bar in its style: Fit to content, Full width (.full: the strip),
// No background (.nobg: each pin its own pill); the last slot "more" when the pins do not fit; the Add
// slot at its end while the pointer is on it. Auto-hide bars off: the bars, no tab, no grip. The
// first-login hint above the bottom tab; the tip card by the pointed pin; the Stand up / Stop flying
// pill 8 dp above the bottom tab or bar (SSNewUITools places #barwrap, #tabwrap, #wrap-*, #tabwrap-*,
// #hintwrap and #standwrap). Data model "tools": lb, bb, rb (each bar), the hint, the tip, the pill.
inline constexpr const char* kToolsRml = R"rml(<rml><head><title>tools</title><style>
body { position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: none; }
#barwrap { bottom: 4dp; }
#tabwrap { bottom: 0; display: flex; flex-direction: row; justify-content: center; align-items: flex-end; } /* no text baseline under the tab: it touches the edge */
#hintwrap { bottom: 20dp; }
#standwrap { bottom: 20dp; }
.standicon { decorator: llimage(NewUI_StandUp_Icon solid); }
#tipwrap { position: absolute; width: 300dp; visibility: hidden; }
#dropwrap { position: absolute; left: 0; top: 0; }
#tipwrap.shown { visibility: visible; }
</style></head><body><div data-model="tools">
<div id="barwrap" class="barwrap">
  <div id="bar" class="pinbar" data-if="bb.bar" data-class-peek="bb.peek" data-class-droplit="bb.lit == 1" data-class-dropon="bb.lit == 2" data-class-lifted="bb.lifted" data-class-full="bb.style == 1" data-class-nobg="bb.style == 2">
    <div class="pband"></div>
    <div class="pin" data-for="t : bb.pins" data-attr-id="t.id" data-class-on="t.on" data-class-off="t.off" data-class-lifted="t.lifted" data-class-dropgap="t.gap"
         data-event-mousedown="press(1, it_index)" data-event-click="run(1, it_index)"><div class="pic" data-style-decorator="t.icon"></div><span class="pname" data-if="bb.names">{{t.name}}</span><div class="dash"><div class="dt"></div><div class="db"></div><div class="dl"></div><div class="dr"></div><div class="c1"></div><div class="c2"></div><div class="c3"></div><div class="c4"></div></div></div>
    <div id="more-b" class="pin pmore" title="More" data-if="bb.more" data-event-click="more(1)"><div class="pic"></div></div>
    <div id="add-b" class="pin padd" data-if="bb.kept" data-class-held="!bb.add" data-event-click="add(1)"><div class="pic"></div><span class="pname" data-if="bb.names">Add</span></div>
    <div id="grip" class="pgripwrap" title="Collapse" data-if="bb.grip" data-event-click="fold(1)"><div class="pgrip"></div></div>
  </div>
</div>
<div id="tabwrap" class="barwrap">
  <div id="tab" class="edgetab" data-if="bb.tab" data-class-droplit="bb.lit == 1" data-class-dropon="bb.lit == 2" data-event-click="keep(1)"><div class="etface"><div class="etgrip"></div></div></div>
</div>
<div id="wrap-l" class="sidewrap left">
  <div id="bar-l" class="pinbar side left" data-if="lb.bar" data-class-peek="lb.peek" data-class-droplit="lb.lit == 1" data-class-dropon="lb.lit == 2" data-class-lifted="lb.lifted" data-class-full="lb.style == 1" data-class-nobg="lb.style == 2" data-class-named="lb.names">
    <div class="pin" data-for="t : lb.pins" data-attr-id="t.id" data-class-on="t.on" data-class-off="t.off" data-class-lifted="t.lifted" data-class-dropgap="t.gap"
         data-event-mousedown="press(0, it_index)" data-event-click="run(0, it_index)"><div class="pic" data-style-decorator="t.icon"></div><span class="pname" data-if="lb.names">{{t.name}}</span><div class="dash"><div class="dt"></div><div class="db"></div><div class="dl"></div><div class="dr"></div><div class="c1"></div><div class="c2"></div><div class="c3"></div><div class="c4"></div></div></div>
    <div id="more-l" class="pin pmore" title="More" data-if="lb.more" data-event-click="more(0)"><div class="pic"></div></div>
    <div id="add-l" class="pin padd" data-if="lb.kept" data-class-held="!lb.add" data-event-click="add(0)"><div class="pic"></div></div>
    <div id="grip-l" class="pgripwrap" title="Collapse" data-if="lb.grip" data-event-click="fold(0)"><div class="pgrip"></div></div>
  </div>
</div>
<div id="tabwrap-l" class="sidewrap left">
  <div id="tab-l" class="edgetab side left" data-if="lb.tab" data-class-droplit="lb.lit == 1" data-class-dropon="lb.lit == 2" data-event-click="keep(0)"><div class="etface"><div class="etgrip"></div></div></div>
</div>
<div id="wrap-r" class="sidewrap right">
  <div id="bar-r" class="pinbar side right" data-if="rb.bar" data-class-peek="rb.peek" data-class-droplit="rb.lit == 1" data-class-dropon="rb.lit == 2" data-class-lifted="rb.lifted" data-class-full="rb.style == 1" data-class-nobg="rb.style == 2" data-class-named="rb.names">
    <div class="pin" data-for="t : rb.pins" data-attr-id="t.id" data-class-on="t.on" data-class-off="t.off" data-class-lifted="t.lifted" data-class-dropgap="t.gap"
         data-event-mousedown="press(2, it_index)" data-event-click="run(2, it_index)"><div class="pic" data-style-decorator="t.icon"></div><span class="pname" data-if="rb.names">{{t.name}}</span><div class="dash"><div class="dt"></div><div class="db"></div><div class="dl"></div><div class="dr"></div><div class="c1"></div><div class="c2"></div><div class="c3"></div><div class="c4"></div></div></div>
    <div id="more-r" class="pin pmore" title="More" data-if="rb.more" data-event-click="more(2)"><div class="pic"></div></div>
    <div id="add-r" class="pin padd" data-if="rb.kept" data-class-held="!rb.add" data-event-click="add(2)"><div class="pic"></div></div>
    <div id="grip-r" class="pgripwrap" title="Collapse" data-if="rb.grip" data-event-click="fold(2)"><div class="pgrip"></div></div>
  </div>
</div>
<div id="tabwrap-r" class="sidewrap right">
  <div id="tab-r" class="edgetab side right" data-if="rb.tab" data-class-droplit="rb.lit == 1" data-class-dropon="rb.lit == 2" data-event-click="keep(2)"><div class="etface"><div class="etgrip"></div></div></div>
</div>
<div id="hintwrap" class="barwrap">
  <div id="hint" class="pinhint" data-if="hint" data-event-click="hideHint()">{{hintText}}</div>
</div>
<div id="standwrap" class="barwrap">
  <div id="stand" class="standpill" data-if="standText != ''" data-class-off="standOff" data-attr-title="standTip"
       data-event-click="stand()"><div class="standicon"></div>{{standText}}</div>
</div>
<div id="ghost-l" class="ghostbar side left" data-if="lb.ghost != 0" data-class-on="lb.ghost == 2"><div class="dash"><div class="dt"></div><div class="db"></div><div class="dl"></div><div class="dr"></div><div class="c1"></div><div class="c2"></div><div class="c3"></div><div class="c4"></div></div></div>
<div id="ghost-b" class="ghostbar bottom" data-if="bb.ghost != 0" data-class-on="bb.ghost == 2"><div class="dash"><div class="dt"></div><div class="db"></div><div class="dl"></div><div class="dr"></div><div class="c1"></div><div class="c2"></div><div class="c3"></div><div class="c4"></div></div></div>
<div id="ghost-r" class="ghostbar side right" data-if="rb.ghost != 0" data-class-on="rb.ghost == 2"><div class="dash"><div class="dt"></div><div class="db"></div><div class="dl"></div><div class="dr"></div><div class="c1"></div><div class="c2"></div><div class="c3"></div><div class="c4"></div></div></div>
<div id="dropwrap"><div id="drophint" class="pinhint" data-if="dropHint != ''">{{dropHint}}</div></div>
<div id="dragchip" class="dragchip" data-if="drag"><div class="pic" data-style-decorator="dragIcon"></div><span>{{dragName}}</span></div>
<div id="tipwrap" data-class-shown="tip != ''"><div class="tipcard"><div class="tt">{{tip}}</div><div class="tw" data-if="tipWhat != ''">{{tipWhat}}</div>
  <div class="tc" data-if="tipClick != ''"><span class="hk" data-if="tipKey != ''">{{tipKey}}</span>{{tipClick}}</div></div></div>
</div></body></rml>)rml";

// The notes and the cards (decision 4, rules 9.2, 9.3, 9.7, 9.8 and 2.6, board 2), data model "notices"
// (ssnewuinotices.cpp).
// Notes: one line each, top centre, a check, the words and at most one link, 6 s, at most two
// (SSNewUINotices places #notes under the top bar).
// The card column (#col), top right, 340 dp wide, under the bar: its items in the order they came (col):
// a card (the sender's name, what it is, a caption line, its actions, the more button), a script
// dialog card (board 2, task 14b: the grip, the object's icon and name, more and close; its owner's
// line, the script's message, its buttons three to a row or a text field and Submit), a classic
// dialog's place (the classic dialog stands over it: an empty box of its height), or the gap a closed
// one left (closing after a pause); #colend marks where the next item goes. The items clip at the
// window (#citems): the list is always the column's last row, on the window: "N more waiting" and,
// open, a row per waiting card or script dialog (one that waits for room); a row opens in place, and a
// plain last row, "Dismiss all", lets go every waiting card that asks nothing (in-game round 2). The
// dialog cards the person dragged out are #floats, after the column so they draw over it and its list,
// in the order they left it, stacked by z-index, placed by left / top.
inline constexpr const char* kNoticesRml = R"rml(<rml><head><title>notices</title><style>
body { position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: none; }
#notes { position: absolute; left: 0; right: 0; top: 40dp; display: flex; flex-direction: column; align-items: center; gap: 6dp; }
#col { position: absolute; right: 24dp; top: 36dp; width: 340dp; display: flex; flex-direction: column; }
#citems { display: flex; flex-direction: column; flex: 0 1 auto; min-height: 0; overflow: hidden; }
#col .ncard, #col .cslot { margin-bottom: 6dp; }
#col .ncard, #col .cslot, #col .cgap, #nlist { flex: 0 0 auto; }
#colend { height: 0; }
#floats { position: absolute; right: 24dp; top: 36dp; width: 340dp; height: 0; }
#floats .ncard { position: absolute; width: 340dp; }
#floats .hole, .nrows .hole { display: none; }
#cscrim { pointer-events: auto; z-index: 1000; }
#cmenu { pointer-events: auto; min-width: 140dp; z-index: 1001; } /* (over every floating card: ssnote::kMenuZ) */
</style></head><body><div data-model="notices">
<div id="notes"><div class="tnote" data-for="n : notes" data-style-opacity="n.alpha" data-event-mousedown="noteDown(n.key)"><ic name="check"/><span class="ntext">{{n.text}}</span><span class="nlink" data-if="n.link != ''" data-event-click="link(n.key)">{{n.link}}</span></div></div>
<div id="col">
  <div id="citems">
  <div data-for="c : col" data-attr-id="c.eid" data-class-ncard="c.kind == 'card' || c.kind == 'sd'" data-class-sdcard="c.kind == 'sd'" data-class-cslot="c.kind == 'dlg'" data-class-cgap="c.kind == 'gap'" data-style-height="c.h" data-event-mousedown="down(c.key)">
    <div class="nline" data-if="c.kind == 'card'"><span class="nwho" data-if="c.name != ''" data-class-link="c.link" data-attr-person-id="c.pid" data-event-click="sender(c.key)">{{c.name}}</span><span class="ncount" data-if="c.count != ''">{{c.count}}</span><span data-class-nrest="c.name != ''">{{c.rest}}</span></div>
    <div class="ncap" data-if="c.kind == 'card' &amp;&amp; c.cap != '' &amp;&amp; !c.opened">{{c.cap}}</div>
    <div class="nopen" data-if="c.kind == 'card' &amp;&amp; c.opened"><div class="nsubj">{{c.subj}}</div><div class="ncap">{{c.meta}}</div><div class="nbody" data-if="c.body != ''" data-rml="c.body" data-event-click="noticeLink()"></div><div class="natt infield" data-if="c.att != ''"><div class="nattic"></div><span class="nm ftext">{{c.att}}</span><div class="fbtn" data-if="c.attOn" data-event-click="keep(c.key)">{{keepLabel}}</div><span class="nkept" data-if="c.attKept">{{keptLabel}}</span></div></div>
    <div class="nacts" data-if="c.kind == 'card'"><div class="nbtn" data-for="a : c.acts" data-class-accent="a.accent" data-event-click="act(c.key, it_index)">{{a.label}}</div><div class="nib" data-if="c.hasMore" data-attr-title="moreTip" data-event-click="cardMore(c.key)"><div class="nmoreic"></div></div></div>
    <div class="sdhead" data-if="c.kind == 'sd'"><div class="sdgrip" data-attr-title="gripTip" data-event-mousedown="grip(c.key)"></div><div class="sdobj"></div><span class="sdname">{{c.name}}</span><div class="spacer"></div><div class="nib" data-attr-title="moreTip" data-event-click="cardMore(c.key)"><div class="nmoreic"></div></div><div class="nib" data-attr-title="closeTip" data-event-click="dlgClose(c.key)"><div class="sdclose"></div></div></div>
    <div class="sdowner" data-if="c.kind == 'sd' &amp;&amp; c.owner != ''"><span class="sdpn">{{c.owner}}</span>{{c.rest}}</div>
    <div class="sdmsg" data-if="c.kind == 'sd' &amp;&amp; c.msg != ''">{{c.msg}}</div>
    <div class="sdgrid" data-if="c.kind == 'sd' &amp;&amp; !c.box"><div class="sdrow" data-for="g : c.grid"><div class="sdb" data-for="b : g.cells" data-class-none="b.none" data-attr-title="b.label" data-event-click="dlgAct(c.key, b.i)">{{b.label}}</div></div></div>
    <div class="sdbox" data-if="c.kind == 'sd' &amp;&amp; c.box"><div class="field tall"><textarea class="bare" data-value="c.text" data-event-change="typed(c.key)" data-event-focus="fieldFocus(c.key)" data-event-blur="fieldBlur(c.key)"></textarea></div><div class="nbtn accent" data-event-click="dlgSubmit(c.key)">{{submitLabel}}</div></div>
  </div>
  <div id="colend"></div>
  </div>
  <div id="nlist" class="nlist" data-if="more != ''">
    <div class="nlhead" data-event-click="list()"><span>{{more}}</span><div class="nchev" data-class-up="listOn"></div></div>
    <div class="nrows" data-if="listOn">
      <div data-for="r : rows" data-attr-id="r.eid" data-class-hole="r.hole" data-event-mousedown="down(r.key)">
        <div class="nlrow" data-class-open="r.open" data-event-click="pick(r.key)"><div class="nric" data-class-grp="r.group" data-class-obj="r.sd"></div><div class="nm"><span class="nwho" data-if="r.name != ''" data-class-obj="r.sd">{{r.name}}</span><span class="ncount" data-if="r.count != ''">{{r.count}}</span><span data-class-nrest="r.name != ''">{{r.rest}}</span></div><div class="nrchev" data-class-down="r.open"></div></div>
        <div class="nrbody" data-if="r.open">
          <div class="ncap" data-if="r.cap != '' &amp;&amp; !r.opened">{{r.cap}}</div>
          <div class="nopen" data-if="r.opened"><div class="nsubj">{{r.subj}}</div><div class="ncap">{{r.meta}}</div><div class="nbody" data-if="r.body != ''" data-rml="r.body" data-event-click="noticeLink()"></div><div class="natt infield" data-if="r.att != ''"><div class="nattic"></div><span class="nm ftext">{{r.att}}</span><div class="fbtn" data-if="r.attOn" data-event-click="keep(r.key)">{{keepLabel}}</div><span class="nkept" data-if="r.attKept">{{keptLabel}}</span></div></div>
          <div class="sdmsg" data-if="r.sd &amp;&amp; r.msg != ''">{{r.msg}}</div>
          <div class="sdgrid" data-if="r.sd &amp;&amp; !r.box"><div class="sdrow" data-for="g : r.grid"><div class="sdb" data-for="b : g.cells" data-class-none="b.none" data-attr-title="b.label" data-event-click="dlgAct(r.key, b.i)">{{b.label}}</div></div></div>
          <div class="sdbox" data-if="r.sd &amp;&amp; r.box"><div class="field tall"><textarea class="bare" data-value="r.text" data-event-change="typed(r.key)" data-event-focus="fieldFocus(r.key)" data-event-blur="fieldBlur(r.key)"></textarea></div><div class="nbtn accent" data-event-click="dlgSubmit(r.key)">{{submitLabel}}</div></div>
          <div class="nacts" data-if="!r.sd"><div class="nbtn" data-for="a : r.acts" data-class-accent="a.accent" data-event-click="act(r.key, it_index)">{{a.label}}</div><div class="nib" data-if="r.hasMore" data-attr-title="moreTip" data-event-click="cardMore(r.key)"><div class="nmoreic"></div></div></div>
          <div class="nacts" data-if="r.sd"><div class="nbtn" data-event-click="dlgClose(r.key)">{{ignoreLabel}}</div><div class="nib" data-attr-title="moreTip" data-event-click="cardMore(r.key)"><div class="nmoreic"></div></div></div>
        </div>
      </div>
    </div>
    <div class="nlrow nlall" data-if="listOn &amp;&amp; canSweep" data-event-click="dismissAll()"><span class="nm">{{dismissAllLabel}}</span></div>
  </div>
</div>
<div id="floats"><div class="ncard sdcard" data-for="c : floats" data-attr-id="c.eid" data-class-hole="c.kind != 'sd'" data-style-left="c.left" data-style-top="c.top" data-style-z-index="c.z" data-event-mousedown="down(c.key)">
    <div class="sdhead" data-if="c.kind == 'sd'"><div class="sdgrip" data-attr-title="gripTip" data-event-mousedown="grip(c.key)"></div><div class="sdobj"></div><span class="sdname">{{c.name}}</span><div class="spacer"></div><div class="nib" data-attr-title="moreTip" data-event-click="cardMore(c.key)"><div class="nmoreic"></div></div><div class="nib" data-attr-title="closeTip" data-event-click="dlgClose(c.key)"><div class="sdclose"></div></div></div>
    <div class="sdowner" data-if="c.kind == 'sd' &amp;&amp; c.owner != ''"><span class="sdpn">{{c.owner}}</span>{{c.rest}}</div>
    <div class="sdmsg" data-if="c.kind == 'sd' &amp;&amp; c.msg != ''">{{c.msg}}</div>
    <div class="sdgrid" data-if="c.kind == 'sd' &amp;&amp; !c.box"><div class="sdrow" data-for="g : c.grid"><div class="sdb" data-for="b : g.cells" data-class-none="b.none" data-attr-title="b.label" data-event-click="dlgAct(c.key, b.i)">{{b.label}}</div></div></div>
    <div class="sdbox" data-if="c.kind == 'sd' &amp;&amp; c.box"><div class="field tall"><textarea class="bare" data-value="c.text" data-event-change="typed(c.key)" data-event-focus="fieldFocus(c.key)" data-event-blur="fieldBlur(c.key)"></textarea></div><div class="nbtn accent" data-event-click="dlgSubmit(c.key)">{{submitLabel}}</div></div>
</div></div>
<div id="cscrim" class="scrim clear" data-if="menuOn" data-event-click="closeMenu()"></div>
<div id="cmenu" class="popover menu" data-if="menuOn"><div class="opt" data-for="m : menu" data-class-bad="m.bad" data-event-click="menuPick(it_index)"><div class="label">{{m.label}}</div></div></div>
</div></body></rml>)rml";

} // namespace SSNewUIDocs
