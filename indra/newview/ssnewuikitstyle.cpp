// #703 / #1242 The new interface's widget kit: tokens, the component stylesheet and the control
// templates (see ssnewuikitstyle.h). Standard C++ only: the offscreen lab links this file too.
#include "ssnewuikitstyle.h"
#include "ssnewuikitvalues.h"

#include <algorithm>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <string>

namespace
{
// The component stylesheet. Sizes in dp (UI units: they follow the UI size and the display
// scale). Spacing grid 4 dp; type scale caption 11 / body 13 / title 15 / display 20 ($font*),
// regular and semibold ($weightStrong) only. The values are the boards' (decision 11,
// ssnewuikitvalues.h): corners 6 for rows and controls, 14 for popovers, menus and bars, 16 for
// panels and cards, nested corners concentric; a 28 dp bar with 22 dp controls; surfaces mostly
// opaque with a 12 dp blur behind them where the target allows it (one shared blur), borders solid tints. The look is camera mode's (#1572): floating surfaces, chips, value cells,
// keycaps, drawn icons, the tip card. Documents carry layout only.
//
// Order matters: a document's own <style> follows this one, and rules of equal specificity
// later in this sheet win over earlier ones. The camera mode section keeps camera mode's own
// order; the sections after it use class names of their own.
const char* kKit = R"rcss(
body { font-family: Inter; font-size: $fontBody; color: $text; font-effect: $textEffect; } /* inherited */
div, span, p { display: block; }
span { display: inline; }
.caption { font-size: $fontCaption; color: $muted; }
.title { font-size: $fontTitle; font-weight: $weightStrong; }
.muted { color: $muted; }
/* names (rule 6.5): semibold in the text colour, a friend's too. Where people are listed, a friend's
   name is the friend colour, the logo's blue (.fr); the friend icon (.fi) right after it too when Mark
   friends with an icon (SLFriendIcon, off by default) is on (rule 6 exception: the hover card says Friend).
   The one switch: the interface puts .fion on its documents while the setting is on (ssnewui.cpp), so
   every icon carries .fi and no document checks the setting itself. The chat log and the stream mark
   nobody. Accent text is a link, never a name (rule 5.5). */
.avatar-name { font-weight: $weightStrong; }
.avatar-name.offline { color: $muted; }
.fr, .avatar-name.fr { color: $friend; }
.fi { display: none; vertical-align: middle; margin-left: 4dp; color: $friend; image-color: $friend; }
.fion .fi { display: block; } /* (each icon sits in its name's flex row) */
/* text that sits on the world (no surface under it): a scrim behind it and the outline */
.onworld { font-effect: $textOutline; }

/* Surfaces are mostly opaque (92 %, raised 94 %) with a 12 dp blur of the world behind them
   (decision 11, rule 10.2) where the target runs it: the document carries .glass (SDR or HDR
   output, up to ~2560x1600). Without it the surfaces stay 92 / 94 %: the blur is decoration, never backing (10.3).
   Every surface the boards draw as glass blurs: the floating bars (top bar, status bar, tool
   pin bar), popovers and menus, panels and windows, capsules, tip cards, the Stand up pill, the pin
   bar's edge tab and its hint, and chips (camera mode adds its bar, strip and readout). They all sample ONE blur of the
   world per frame (ssrmluibackdrop.h), each inside its own shape: a small surface costs a draw,
   not a pass. Glass blurs the world, not the interface under it. The border is a solid tint, so
   no world colour shows in an edge. */
.glass .floatbar, .glass .popover, .glass .panel, .glass .capsule, .glass .tipcard, .glass .standpill, .glass .pinbar, .glass .etface, .glass .pinhint, .glass .cbtn, .glass .dragchip, .glass .tnote, .glass .ncard, .glass .nlist { backdrop-filter: $blur; }
.spacer { flex: 1 1 0; }

/* btn: small text or icon buttons inside surfaces (panel heads, card actions) */
.btn { display: block; height: 22dp; line-height: 22dp; padding: 0 8dp; border-radius: $radius; color: $text;
       background-color: transparent; cursor: pointer; white-space: nowrap; }
.btn:hover { background-color: $hover; }
.btn:active { background-color: $pressed; }
.btn:focus { border: 1dp $accent; }
.btn.accent { background-color: $accent; color: $onAccent; font-effect: none; } /* opaque fill; dark text */

/* field: text inputs */
.field { display: block; box-sizing: border-box; height: 22dp; line-height: 22dp; padding: 0 8dp; border-radius: $radius; background-color: $field;
         border: 1dp $border; color: $text; }
.field:hover { border-color: $borderStrong; }
.field:focus { border-color: $accent; }
/* a field with a button inside it (a link's address and Copy, an attachment and Keep, a search and its clear):
   the field a row high that a column never squeezes (in-world 2026-11-29: the confirm card's address shrank
   under its Copy, which stuck out above and below it); its text first, ellipsised before the button; the
   button a ghost a control high, 3 dp in from the field's edge on every side (vertically centred whatever
   the field's height), corners concentric with the field's, no border of its own (ssnewuikitvalues.h) */
.infield { display: flex; flex-direction: row; align-items: center; flex: 0 0 auto; box-sizing: border-box; height: $rowH; padding: 0 2dp 0 10dp;
           border: 1dp $border; border-radius: $radiusControl; background-color: $field; color: $text; }
.infield .ftext { display: block; flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.fbtn { display: block; flex: 0 0 auto; box-sizing: border-box; height: $controlH; line-height: $controlH; margin-left: 6dp; padding: 0 8dp;
        border-radius: $radiusInField; background-color: transparent; color: $text; font-size: $fontCaption; font-weight: $weightStrong;
        white-space: nowrap; cursor: pointer; }
.fbtn:hover { background-color: $hover; }
.fbtn:active { background-color: $pressed; }
/* a state in place of content (a picture loading or failed): centred, a spinner or the state's icon, one line in
   the text colour, the reason muted under it (an error says why: never a blank) */
.nstate { display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 8dp; padding: 16dp; text-align: center; }
.nstate .nst { display: block; line-height: 18dp; color: $text; }
.nstate .nsr { display: block; max-width: 320dp; font-size: $fontCaption; line-height: 15dp; color: $muted; word-break: break-word; }
.nstateic { width: 24dp; height: 24dp; flex: 0 0 24dp; decorator: llimage(NewUI_Info_Icon solid); image-color: $muted; }
/* the spinner: a 20 dp ring, a quarter of it the accent, one turn a second (its document is captured each frame
   while it shows) */
.nspin { width: 20dp; height: 20dp; flex: 0 0 20dp; box-sizing: border-box; border: 2dp $borderStrong; border-top-color: $accent; border-radius: 10dp;
         animation: 1s linear infinite nspin; }
@keyframes nspin { from { transform: rotate(0deg); } to { transform: rotate(360deg); } }
/* A rounded text input clips its text through a full-screen mask texture: the rounded box is
   a wrapper (.field), the input inside it is square and bare (rectangular scissor only). */
input.bare { display: block; width: 100%; height: 100%; font-family: Inter; font-size: $fontBody; color: $text;
             background-color: transparent; border-width: 0; cursor: text; }
input.bare:placeholder-shown { color: $muted; } /* a placeholder names the field and is muted, so an empty field never looks filled (rule 4.10) */

/* Native selects: one global contract, including the generated popup's internal tags.
   RmlUi supplies clip:none and above/below viewport placement. Do not put the
   popup in a rounded/overflow-clipped wrapper or give its scrollbar auto width. */
select { display: block; position: relative; box-sizing: border-box; height: 22dp; line-height: 20dp; padding: 0 7dp; min-width: 90dp;
 border: 1dp $border; border-radius: $radius; background-color: $field; color: $text; cursor: pointer; nav-up: none; nav-down: none; }
select:hover { border-color: $borderStrong; } select:focus { border-color: $accent; z-index: 1000; }
/* Native selectvalue is formatted at the parent border width. A transparent
   right border reserves and clips the value before the separately positioned arrow. */
select selectvalue { display: block; box-sizing: border-box; width: 100%; white-space: nowrap; text-overflow: ellipsis; padding: 0; border-right: 24dp transparent; }
select selectarrow { display: block; width: 7dp; height: 7dp; margin: 5dp 6dp 0 7dp; border-right: 1.5dp $muted; border-bottom: 1.5dp $muted; transform: rotate(45deg); background-color: transparent; }
select selectbox { display: block; box-sizing: border-box; min-width: 100%; max-height: 260dp; margin-top: 3dp; margin-bottom: 3dp; padding: 3dp; background-color: $solidRaised; color: $text;
 border: 1dp $borderStrong; border-radius: $radius; overflow-y: auto; clip: none; }
select option { display: block; min-height: 24dp; padding: 3dp 9dp; white-space: nowrap; }
select option:hover { background-color: $hover; }
select option:checked { background-color: $selected; color: $text; font-weight: $weightStrong; } /* tint + semibold (rule 5.5) */
select option:disabled { color: $muted; } select:disabled { opacity: 0.45; }
selectbox scrollbarvertical { width: 10dp; } selectbox scrollbarvertical sliderbar { background-color: $borderStrong; border-radius: 4dp; }
selectbox scrollbarvertical slidertrack { background-color: $field; }

/* panel / popover: surfaces */
.panel { background-color: $surface; border: 1dp $border; border-radius: $radiusPanel; }
.popover { position: absolute; background-color: $raised; border: 1dp $border; border-radius: $radiusPopover; padding: 8dp; }
/* No box-shadow: RmlUi bakes it through full-screen layers (a 4K target spent the UI image
   budget on one popover). Depth comes from the scrim and the raised surface. */
.scrim { position: absolute; left: 0; top: 0; right: 0; bottom: 0; background-color: $scrim; }

/* segmented: a small choice of views (People / Nearby / Chats, aspect ratios) */
.segmented { display: flex; flex-direction: row; background-color: $field; border: 1dp $border; border-radius: $radius; padding: 2dp; gap: 2dp; }
.seg { flex: 1 1 0; text-align: center; height: 20dp; line-height: 20dp; border-radius: $radiusSegment; color: $muted; cursor: pointer; }
.seg:hover { background-color: $hover; }
.seg.on { background-color: $selected; color: $text; }

/* toggle: a boolean setting (decision 11, the owner's of 2026-11-29): a 30 x 16 dp track with a 12 dp
   knob, the accent track on, a muted grey track off, the knob light in both. Also on a <button class="btn
   toggle"> (Settings' switches): the button's padding, hover tint and focus border do not apply. */
.toggle, .btn.toggle { display: block; box-sizing: border-box; width: 30dp; min-width: 30dp; height: 16dp; padding: 0; border-width: 0;
                       border-radius: 8dp; background-color: $switchOff; position: relative; cursor: pointer; }
.toggle .knob { display: block; position: absolute; left: 2dp; top: 2dp; width: 12dp; height: 12dp; border-radius: 6dp; background-color: $knob; }
.toggle.on, .btn.toggle.on, .btn.toggle.on:hover { background-color: $accent; }
.btn.toggle:hover { background-color: $switchOff; }
.toggle.on .knob { left: 16dp; }
.btn.toggle:focus { border-width: 0; }
.toggle[disabled], .toggle.disabled { opacity: 0.45; cursor: default; }

/* slider (RmlUi range input): the track $borderStrong, filled to the thumb in the accent
   (sliderprogress: placed at the track, as wide as the thumb's left edge, plus half the thumb), the
   thumb the switch's light knob (board 10b) */
input.range { display: block; width: 120dp; height: 16dp; }
input.range slidertrack { height: 4dp; margin-top: 6dp; background-color: $borderStrong; border-radius: 2dp; }
input.range sliderprogress { height: 4dp; padding-right: 6dp; background-color: $accent; border-radius: 2dp; }
input.range sliderbar { width: 12dp; height: 12dp; margin-top: 2dp; border-radius: 6dp; background-color: $knob; }
input.range sliderbar:hover { background-color: $text; }
input.range:disabled { opacity: 0.4; }
input.range:disabled sliderbar { background-color: $muted; }
input.range:disabled sliderprogress { background-color: $muted; }
/* a button greyed by its disabled attribute (a plain element has no :disabled; Settings' Apply) */
.btn[disabled], .bb[disabled] { opacity: 0.45; cursor: default; }
.btn[disabled]:hover, .bb[disabled]:hover { background-color: transparent; }
.btn.toggle[disabled]:hover { background-color: $switchOff; } .btn.toggle.on[disabled]:hover { background-color: $accent; }

/* ---- camera mode's controls (#1572): the standard of the new interface, in its order ---- */
/* value cells: a value over its name; step arrows on the hovered cell (up = forward) */
.cell { display: inline-block; padding: 4dp 18dp 3dp 18dp; border-radius: $radiusCamera; text-align: center; cursor: pointer;
        border-bottom: 2dp transparent; }
.cell:hover { background-color: $hover; }
.cell .v { font-size: $fontTitle; font-weight: $weightStrong; }
.cell .n { font-size: $fontCaption; color: $muted; }
.cell.off .v { color: $muted; font-weight: normal; }
.cell.marked { background-color: $selected; border-bottom-color: $accent; }
/* chips: round buttons on the world (grid, level, Photo Studio) */
.cbtn { box-sizing: border-box; height: $controlH; line-height: 20dp; padding: 0 12dp; border-radius: $radiusControlPill; background-color: $bar;
        border: 1dp $border; pointer-events: auto; cursor: pointer; white-space: nowrap; }
.cbtn:hover { background-color: $raised; }
.cbtn.on { decorator: linear-gradient(180deg, $selected, $selected); font-weight: $weightStrong; } /* tint + semibold, not an accent border (rules 5.5, 6.1) */
/* tiles: a value over its name in a grid (quick settings) */
.qcell { width: 112dp; height: 48dp; padding-top: 4dp; border-radius: $radiusCamera; background-color: $chip; text-align: center; cursor: pointer;
         border: 1dp transparent; }
.qcell:hover { background-color: $hover; border-color: $borderStrong; }
.qcell.marked { border-color: $accent; }
.qcell .v { font-size: $fontTitle; font-weight: $weightStrong; white-space: nowrap; overflow: hidden; }
.qcell .n { font-size: $fontCaption; color: $muted; }
/* in the cells' side padding, so they cost no width */
.cell, .qcell { position: relative; }
.cell .arr, .qcell .arr { position: absolute; top: 5dp; width: 16dp; height: 16dp; visibility: hidden; cursor: pointer;
                          text-align: center; line-height: 12dp; }
.cell .arr.up, .qcell .arr.up { left: 1dp; } .cell .arr.dn, .qcell .arr.dn { right: 1dp; }
.cell:hover .arr, .qcell:hover .arr { visibility: visible; }
.arr .chev { margin: 0; border-color: $muted; }
.arr:hover .chev { border-color: $accent; }
/* handle: a grip that brings a bar back or puts it away */
.handle { width: 48dp; height: 14dp; pointer-events: auto; cursor: pointer; }
.handle .grip { margin: 5dp 2dp 0 2dp; height: 4dp; border-radius: 2dp; background-color: $borderStrong; }
.handle:hover .grip { background-color: $text; }
/* capsule: a notice on the world (status, saved, hints, toasts) */
.capsule { display: inline-block; padding: 4dp 12dp; background-color: $bar; border: 1dp $border; border-radius: $radiusPill; }
.capsule.raised { background-color: $raised; }
.link { color: $accentText; cursor: pointer; }
/* setting rows (Photo Studio's rail): a section, then label / control / value / back-to-default */
.rsec { height: 24dp; line-height: 24dp; color: $text; cursor: pointer; }
.rsec .chev { margin: 0 8dp 0 2dp; border-color: $muted; }
.rrow { display: flex; flex-direction: row; align-items: center; height: 24dp; gap: 6dp; }
.rrow.dim { opacity: 0.45; }
.rrow .rl { width: 112dp; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; color: $muted; }
.rrow .rv { width: 52dp; text-align: right; white-space: nowrap; overflow: hidden; }
/* back to the default: shown on rows whose setting was changed (a small circular arrow) */
.rreset { position: relative; width: 16dp; height: 16dp; flex: 0 0 16dp; visibility: hidden; cursor: pointer; }
.rreset.shown { visibility: visible; }
.rreset .ring { position: absolute; left: 2dp; top: 2dp; width: 12dp; height: 12dp; box-sizing: border-box; border-radius: 6dp;
                border: 2dp $muted; border-top-color: transparent; transform: rotate(-45deg); }
.rreset .tip { position: absolute; left: 1dp; top: 1dp; width: 5dp; height: 5dp; border-top: 2dp $muted; border-left: 2dp $muted; }
.rreset:hover .ring { border-color: $accent; border-top-color: transparent; }
.rreset:hover .tip { border-color: $accent; }
.rtrack { flex: 1 1 0; height: 14dp; cursor: pointer; }
.rtrack .tr { margin-top: 5dp; height: 4dp; border-radius: 2dp; background-color: $chip; }
.rtrack .fl { height: 4dp; border-radius: 2dp; background-color: $accent; }
.rchoice { flex: 1 1 0; display: flex; flex-direction: row; }
.rchoice .arr { width: 16dp; text-align: center; cursor: pointer; }
.rchoice .arr .chev { margin: 0; }
.rchoice .arr:hover .chev { border-color: $accent; }
.rchoice .cv { flex: 1 1 0; text-align: center; white-space: nowrap; overflow: hidden; cursor: pointer; }
.rchoice .cv:hover { background-color: $hover; } /* a hover tint: accent text is a link only (rule 5.5) */
.rbtns { flex: 1 1 0; display: flex; flex-direction: row; gap: 4dp; }
.rbtns .btn { flex: 1 1 0; text-align: center; border: 1dp $border; padding: 0 2dp; overflow: hidden; }
/* the tip card: a semibold title, what it does, a low-to-high scale where there is one, what a click does */
.tipcard .tt { font-weight: $weightStrong; margin-bottom: 2dp; }
.tipcard .tw { color: $muted; }
/* the scale's ends at the two sides; when they do not fit side by side, the high end wraps under,
   still on the right (never past the card's edge) */
.tipcard .ts { display: flex; flex-direction: row; flex-wrap: wrap; margin-top: 6dp; column-gap: 12dp; row-gap: 2dp; }
.tipcard .ts .lo { flex: 0 0 auto; white-space: nowrap; }
.tipcard .ts .hi { flex: 0 0 auto; margin-left: auto; white-space: nowrap; }
.tipcard .ts .chev { margin: 0 6dp; }
.tipcard .tc { margin-top: 6dp; color: $muted; } .tipcard .tc .hk { margin-right: 6dp; }
.tipcard { display: block; padding: 8dp 12dp; background-color: $raised; border: 1dp $border; border-radius: $radiusCamera;
           text-align: left; }
.numeric { font-family: DejaVu Sans Mono; }

/* bar buttons: a label (and its icon) in a floating bar */
.bb { position: absolute; top: 6dp; height: 44dp; line-height: 44dp; text-align: center; border-radius: $radiusCamera; color: $text;
      cursor: pointer; white-space: nowrap; overflow: hidden; font-size: $fontTitle; }
.bb:hover { background-color: $hover; }
.bb, .cbtn, .cell, .opt, .seg, .qcell, .btn { tab-index: auto; }
.bb:focus, .cbtn:focus, .cell:focus, .opt:focus, .seg:focus, .qcell:focus { border-color: $accent; }
.bb:active { background-color: $pressed; }
.bb.on { background-color: $selected; font-weight: $weightStrong; } /* on: tint and semibold (rule 5.5) */
.bb.small { font-size: $fontBody; }
/* icons, drawn (the faces lack these glyphs): chevron, close, download, sliders, more, ...
   Write them as <ic name="x"/> (SSNewUIKit::themed expands the parts). */
.chev { display: inline-block; vertical-align: middle; width: 6dp; height: 6dp; margin: 0 2dp 0 9dp;
        border-left: 1.5dp $muted; border-top: 1.5dp $muted; transform: rotate(45deg); }
.chev.down { transform: rotate(225deg); margin-top: -4dp; }
.chev.right { transform: rotate(135deg); }
.chev.left { transform: rotate(-45deg); }
.ic { display: inline-block; position: relative; vertical-align: middle; }
.ic div { position: absolute; background-color: $text; }
.ic-x { width: 12dp; height: 12dp; margin-right: 9dp; }
.ic-x .a { left: -1dp; top: 5.25dp; width: 14dp; height: 1.5dp; border-radius: 1dp; transform: rotate(45deg); }
.ic-x .b { left: -1dp; top: 5.25dp; width: 14dp; height: 1.5dp; border-radius: 1dp; transform: rotate(-45deg); }
.ic-dl { width: 14dp; height: 15dp; margin-right: 9dp; }
.ic-dl .stem { left: 6.25dp; top: 0; width: 1.5dp; height: 10dp; }
.ic-dl .head { left: 3.5dp; top: 4dp; width: 6dp; height: 6dp; background-color: transparent; border-right: 1.5dp $text; border-bottom: 1.5dp $text;
               transform: rotate(45deg); }
.ic-dl .base { left: 0; top: 13.5dp; width: 14dp; height: 1.5dp; }
/* destinations: inventory (a box), profile (a person), e-mail (an envelope) */
.ic-box { width: 14dp; height: 14dp; margin-right: 9dp; }
.ic-box .lid { left: 0; top: 0; width: 14dp; height: 4dp; box-sizing: border-box; background-color: transparent; border: 1.5dp $text;
               border-radius: 1dp; }
.ic-box .body { left: 1.5dp; top: 4dp; width: 11dp; height: 10dp; box-sizing: border-box; background-color: transparent;
                border: 1.5dp $text; border-top-width: 0; }
.ic-person { width: 14dp; height: 14dp; margin-right: 9dp; }
.ic-person .head { left: 4dp; top: 0; width: 6dp; height: 6dp; box-sizing: border-box; border-radius: 3dp; background-color: transparent;
                   border: 1.5dp $text; }
.ic-person .shoulders { left: 1dp; top: 8dp; width: 12dp; height: 7dp; box-sizing: border-box; background-color: transparent;
                        border: 1.5dp $text; border-bottom-width: 0; border-radius: 6dp 6dp 0 0; }
.ic-mail { width: 16dp; height: 12dp; margin-right: 9dp; }
.ic-mail .frame { left: 0; top: 0; width: 16dp; height: 12dp; box-sizing: border-box; background-color: transparent; border: 1.5dp $text;
                  border-radius: 2dp; }
.ic-mail .v1 { left: 1dp; top: 4dp; width: 8.5dp; height: 1.5dp; transform: rotate(33deg); }
.ic-mail .v2 { left: 6.5dp; top: 4dp; width: 8.5dp; height: 1.5dp; transform: rotate(-33deg); }
/* window: a frame with its title band */
.ic-win { width: 15dp; height: 13dp; margin-right: 10dp; }
.ic-win .frame { left: 0; top: 0; width: 15dp; height: 13dp; box-sizing: border-box; background-color: transparent; border: 1.5dp $text;
                 border-radius: 2dp; }
.ic-win .band { left: 0; top: 3.5dp; width: 15dp; height: 1.5dp; }
/* dock: a screen with the side the panel would move to filled in */
.ic-dock { width: 16dp; height: 12dp; }
.ic-dock .frame { left: 0; top: 0; width: 16dp; height: 12dp; box-sizing: border-box; background-color: transparent; border: 1.5dp $text;
                  border-radius: 2dp; }
.ic-dock .side { left: 10dp; top: 0; width: 6dp; height: 12dp; border-top-right-radius: 2dp; border-bottom-right-radius: 2dp; }
.ic-dock.toleft .side { left: 0; border-radius: 2dp 0 0 2dp; }
/* warning sign (the Report triangle): the shot is over the user's size limit; in the warning colour, never alone (rule 6.1) */
.ic-warn { width: 14dp; height: 13dp; margin-right: 6dp; }
.ic-warn div { background-color: $warn; }
.ic-warn .a { left: -3.25dp; top: 6dp; width: 14.1dp; height: 1.5dp; border-radius: 1dp; transform: rotate(-62.5deg); }
.ic-warn .b { left: 3.25dp; top: 6dp; width: 14.1dp; height: 1.5dp; border-radius: 1dp; transform: rotate(62.5deg); }
.ic-warn .c { left: 0.75dp; top: 11.5dp; width: 12.5dp; height: 1.5dp; border-radius: 1dp; }
.ic-warn .d { left: 6.25dp; top: 4.5dp; width: 1.5dp; height: 4dp; border-radius: 1dp; }
.ic-warn .e { left: 6.25dp; top: 9dp; width: 1.5dp; height: 1.5dp; border-radius: 1dp; }
/* mouse: a rounded body with the button seam */
.ic-mouse { width: 12dp; height: 17dp; margin-right: 12dp; }
.ic-mouse .body { left: 0; top: 0; width: 12dp; height: 17dp; box-sizing: border-box; background-color: transparent; border: 1.5dp $muted;
                  border-radius: 6dp; }
.ic-mouse .seam { left: 5.25dp; top: 2dp; width: 1.5dp; height: 5dp; background-color: $muted; }
/* the part the row is about, lit: a button, the wheel (the seam), the middle press (a dot) */
.ic-mouse .bl, .ic-mouse .br { top: 1.5dp; width: 3.5dp; height: 6dp; background-color: transparent; }
.ic-mouse .bl { left: 1.5dp; border-top-left-radius: 4dp; } .ic-mouse .br { left: 7dp; border-top-right-radius: 4dp; }
.ic-mouse.left .bl, .ic-mouse.right .br { background-color: $accent; }
.ic-mouse.wheel .seam { left: 4.75dp; top: 1.5dp; width: 2.5dp; height: 7dp; border-radius: 1dp; background-color: $accent; }
.ic-mouse.middle .seam { left: 4dp; top: 2.5dp; width: 4dp; height: 4dp; border-radius: 2dp; background-color: $accent; }
/* the on-screen shutter, small */
.ic-shut { width: 16dp; height: 16dp; margin-right: 8dp;
           decorator: radial-gradient(circle closest-side, $text 55%, $text00 63%, $text00 74%, $text 81%, $text 91%, $text00 100%); }
.ic-sl { width: 16dp; height: 14dp; margin-right: 9dp; }
.ic-sl .l1 { left: 0; top: 2.25dp; width: 16dp; height: 1.5dp; } .ic-sl .l2 { left: 0; top: 10.25dp; width: 16dp; height: 1.5dp; }
.ic-sl .d1 { left: 3dp; top: 0; width: 6dp; height: 6dp; border-radius: 3dp; background-color: $bar; border: 1.5dp $text; box-sizing: border-box; }
.ic-sl .d2 { left: 8dp; top: 8dp; width: 6dp; height: 6dp; border-radius: 3dp; background-color: $bar; border: 1.5dp $text; box-sizing: border-box; }
/* a check mark: the short stroke and the long one, drawn as a turned corner */
.ic-check { width: 14dp; height: 14dp; }
.ic-check .a { left: 4dp; top: 0.5dp; width: 5.5dp; height: 10dp; box-sizing: border-box; background-color: transparent;
               border-right: 1.5dp $muted; border-bottom: 1.5dp $muted; transform: rotate(45deg); }
.ic-more { width: 18dp; height: 4dp; }
.ic-more div { top: 0; width: 4dp; height: 4dp; border-radius: 2dp; }
.ic-more .a { left: 0; } .ic-more .b { left: 7dp; } .ic-more .c { left: 14dp; }
/* keycaps and the words beside them (hint rows, menus, tips) */
.hk { display: inline-block; padding: 0 5dp; border: 1dp $borderStrong; border-radius: $radius; color: $text; }
.ht { display: inline-block; color: $muted; margin: 0 6dp; }
.ht.end { margin-right: 14dp; }
.sep { height: 1dp; background-color: $border; margin: 10dp 0; }
/* menu rows: an icon or mark, the label (and a caption under it), a tick on the current one */
.opt { display: flex; flex-direction: row; align-items: center; padding: 6dp 8dp; border-radius: $radiusControl; cursor: pointer; }
.opt:hover { background-color: $hover; }
.opt.selected { background-color: $selected; }
.opt .col { flex: 1 1 0; }
.opt > .ic { margin-left: 2dp; }
.opt .tick { color: $accentText; width: 16dp; }
.radio { width: 14dp; height: 14dp; border-radius: 7dp; border: 2dp $muted; margin-right: 10dp; }
.radio.on { border-color: $accent; background-color: $accent; }
.opt .note { color: $muted; font-size: $fontCaption; margin-left: 8dp; }
.trow { display: flex; flex-direction: row; align-items: center; padding: 6dp 8dp; cursor: pointer; }
.trow .label { flex: 1 1 0; }
/* a text box of several lines: its lines (and the caret), not a single-line field's */
textarea.bare { display: block; width: 100%; height: 100%; font-family: Inter; font-size: $fontBody; line-height: 18dp; color: $text;
                background-color: transparent; border-width: 0; cursor: text; }
.field.tall { height: 64dp; line-height: 18dp; padding: 5dp 8dp; }

/* ---- the rest of the new interface, on the same controls ---- */
/* floatbar: a floating surface for bars and grids, as camera mode's bar */
.floatbar { background-color: $bar; border: 1dp $border; border-radius: $radiusPill; pointer-events: auto; }
/* barwrap: a full-width line that centres its bar (the bar is an inline block) */
.barwrap { position: absolute; left: 0; right: 0; text-align: center; pointer-events: none; }
/* the main bar: the location and the command field, centred at the top (or bottom) edge */
.bar { display: inline-block; box-sizing: border-box; height: $barH; padding: 2dp; white-space: nowrap; text-align: left; }
.bar .chip, .bar .cbtn { display: inline-block; vertical-align: top; margin-right: 4dp; }
.bar .cbtn:last-child, .bar .chip:last-child { margin-right: 0; }
/* the top bar in Fit to content (board 1, decision 1): three pills, the world between them. A pill is
   28 dp, its corners 14, the raised surface with a solid border (with .floatbar: the glass); its 22 dp
   controls 3 dp inside are concentric (11). The status area is the right pill. */
.toppill { box-sizing: border-box; height: $barH; padding: 0 3dp; background-color: $raised; border: 1dp $border;
           border-radius: $radiusPill; pointer-events: auto; }
.tbtn { display: flex; flex-direction: row; align-items: center; height: $controlH; padding: 0 8dp; border-radius: $radiusInBar;
        color: $text; cursor: pointer; white-space: nowrap; }
.tbtn:hover { background-color: $hover; }
.tbtn:active { background-color: $pressed; }
.tbtn.on { background-color: $selected; } /* (its weight kept: a lit pin never widens the pill, final A-M1) */
.tbtn .tic { width: 14dp; height: 14dp; flex: 0 0 14dp; image-color: $muted; }
.tbtn:hover .tic, .tbtn.on .tic { image-color: $text; }
.tbtn .tic + .pname { margin-left: 6dp; }
/* the place (board 1): a 20 dp chip with the place's mark and name; Home and the star after it are the bar's
   own icon buttons (.tbtn: 22 dp, a 14 dp icon, as the Menu button), so they read at a glance (the
   maintainer's round-3 call; they were 13 dp icons inside the chip) */
.placegroup { display: flex; flex-direction: row; align-items: center; white-space: nowrap; }
.placechip { display: flex; flex-direction: row; align-items: center; height: $chipH; margin-right: 2dp; border-radius: $radiusChip;
             background-color: $chip; color: $text; white-space: nowrap; min-width: 0; }
.placechip .pl { display: flex; flex-direction: row; align-items: center; height: $chipH; padding: 0 8dp; border-radius: $radiusChip;
                 cursor: pointer; min-width: 0; }
.placechip .pl:hover { background-color: $hover; }
.placechip .tic { width: 12dp; height: 12dp; flex: 0 0 12dp; margin-right: 6dp; image-color: $muted; }
/* Home and the star as a pair (the owner, 2026-11-29: the bar's 8 dp button padding left them far apart): each a
   22 dp square button with its 14 dp icon, 2 dp apart and 2 dp after the chip; the bar's 4 dp gap follows */
.placegroup .pi { flex: 0 0 22dp; width: 22dp; padding: 0; justify-content: center; }
.placegroup .pi + .pi { margin-left: 2dp; }
/* the command field as the centre pill: one shape, one radius; its keycap concentric (8) */
.topfield { display: flex; flex-direction: row; align-items: center; padding: 0 8dp 0 12dp; color: $muted; cursor: text; }
.topfield:hover { background-color: $raised; border-color: $borderStrong; }
.topfield .tic { width: 12dp; height: 12dp; flex: 0 0 12dp; margin-right: 8dp; image-color: $muted; }
.topfield .hk { flex: 0 0 auto; height: 16dp; line-height: 14dp; padding: 0 4dp; margin-left: 8dp; border-radius: 8dp;
                font-size: $fontCaption; color: $muted; }
/* chip: a value shown as a chip (not a button) */
.chip { height: $chipH; line-height: $chipH; padding: 0 8dp; border-radius: $radiusChip; background-color: $chip; color: $text;
        white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
/* a field look-alike that opens something (the command surface): a chip with a search mark */
.cbtn.cmd { color: $muted; text-align: left; }
.cbtn.cmd .hk { margin-left: 10dp; line-height: 16dp; }
/* the search mark: the icon set's magnifier, as the command field's (a drawn ring and stem read as a box) */
.ic-find { width: 14dp; height: 14dp; margin-right: 8dp; decorator: llimage(NewUI_Search_Icon solid); image-color: $muted; }
.ic-find div { display: none; }
/* list rows of a menu-like list (the command surface): .opt rows with a kind tag and a keycap */
.list { display: block; } /* bounded rows; no overflow clip (a clip under rounded corners costs a mask) */
.opt .kind { font-size: $fontCaption; color: $muted; width: 64dp; flex: 0 0 64dp; white-space: nowrap; }
/* the matched letters of a search result: semibold in the text colour (accent text is a link, rule 5.5) */
.opt .hit { font-weight: $weightStrong; }
/* the Pin button of a command surface result: on the chosen row, or the one the pointer is on */
.list .opt .pinb { display: none; flex-direction: row; align-items: center; height: 22dp; padding: 0 8dp; margin-left: 8dp; flex: 0 0 auto;
             border-radius: $radiusControl; background-color: $chip; color: $text; font-size: $fontCaption; cursor: pointer; }
.list .opt .pinb:hover { background-color: $raised; }
.list .opt.selected .pinb, .list .opt:hover .pinb { display: flex; }
.list .opt .pinb .pic { width: 12dp; height: 12dp; margin-right: 5dp; decorator: llimage(NewUI_Pin_Icon solid); image-color: $text; }
.list .opt .toggle { flex: 0 0 30dp; margin-left: 10dp; }
.opt .label { flex: 1 1 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.opt .path { color: $muted; font-size: $fontCaption; white-space: nowrap; margin-left: 8dp; }
.opt .hk { margin-left: 8dp; font-size: $fontCaption; }
/* keycaps side by side (Up Down) */
.hk + .hk { margin-left: 4dp; }
.keys { margin-top: 8dp; padding-top: 8dp; border-top: 1dp $border; white-space: nowrap; font-size: $fontCaption; }
.keys .hk { font-size: $fontCaption; }
.keys .ht { margin-right: 14dp; } .keys .ht:last-child { margin-right: 0; }

/* the bottom pin bar (decision 2; boards 1, 1b, 5b): Fit to content, one 28 dp pill of the raised
   surface round its pins at the bottom centre; a pin 22 dp, 3 dp inside (corners 11, concentric), its
   15 dp line icon and its name. While the pointer is on the kept-open bar, the grip: a 24 x 3 dp mark
   on its inner edge, inside its shape, in a larger area that takes the click. */
.pinbar { display: inline-block; position: relative; box-sizing: border-box; height: $barH; padding: 0 3dp; background-color: $raised;
          border: 1dp $border; border-radius: $radiusPill; white-space: nowrap; text-align: left; pointer-events: auto; }
.pin { display: inline-block; vertical-align: top; box-sizing: border-box; height: $controlH; line-height: $controlH; margin-top: 2dp;
       padding: 0 10dp; border-radius: $radiusInBar; color: $text; cursor: pointer; }
.pin + .pin { margin-left: 2dp; }
.pin:hover { background-color: $hover; }
.pin:active { background-color: $pressed; }
.pin.on { background-color: $selected; }
.pin.off { color: $muted; cursor: default; }
.pin.off:hover { background-color: transparent; }
.pin .pic { display: inline-block; vertical-align: middle; width: 15dp; height: 15dp; image-color: $muted; }
.pin:hover .pic, .pin.on .pic { image-color: $text; }
.pin.off .pic { opacity: 0.5; }
.pin .pname { margin-left: 6dp; }
/* in-game round 1: the bar's column down to its edge counts as the bar (the place of the tab a click kept it
   from, the gap under it), so the Add slot does not leave and come back as the bar settles; invisible */
.pinbar .pband { position: absolute; left: 0; right: 0; top: 100%; height: 16dp; pointer-events: auto; }
.pinbar .pgripwrap { position: absolute; left: 50%; top: -3dp; width: 40dp; height: 10dp; margin-left: -20dp; cursor: pointer; }
.pinbar .pgrip { width: 24dp; height: 3dp; margin: 4dp 0 0 8dp; border-radius: 2dp; background-color: $muted; }
.pinbar .pgripwrap:hover .pgrip { background-color: $text; }
/* the edge tab: a folded bar (boards 1, 5b). A raised tab flush with the bottom edge, 88 x 12 dp, rounded
   toward the world, with its grip mark (24 x 3); it takes the pointer 4 dp beyond its shape. */
.edgetab { display: inline-block; box-sizing: border-box; width: 96dp; height: 16dp; padding: 4dp 4dp 0 4dp; pointer-events: auto;
           cursor: pointer; }
.edgetab .etface { box-sizing: border-box; width: 88dp; height: 12dp; padding-top: 4dp; background-color: $raised; border: 1dp $borderStrong;
                   border-bottom-width: 0; border-radius: 6dp 6dp 0 0; }
.edgetab .etgrip { width: 24dp; height: 3dp; margin: 0 31dp; border-radius: 2dp; background-color: $text; }
/* the bar styles (decision 2, board 1b). Full width: the strip along the whole edge, no line, no
   corners. No background: each pin its own 28 dp pill of the raised surface, the world between them. */
.pinbar.full { display: block; border-radius: 0; border-width: 0; text-align: center; }
.pinbar.nobg { background-color: transparent; border-width: 0; padding: 0; pointer-events: none; } /* only its pills: rule 7.13 */
.pinbar.nobg .pin, .pinbar.nobg .pgripwrap { pointer-events: auto; }
.pinbar.nobg .pin { height: $barH; line-height: 26dp; margin-top: 0; background-color: $raised; border: 1dp $border; border-radius: $radiusPill; }
.pinbar.nobg .pin + .pin { margin-left: 6dp; }
.pinbar.nobg .pin:hover { background-color: $hover; border-color: $borderStrong; }
/* decision 17 (the design owner, 2026-11-29): the bottom bar's names go past half the window's width;
   its icons then fill rows of 34 dp pins 2 dp apart, the bottom row first (wrap-reverse), a row above
   when one is full, up to three. SSNewUITools sets its width (Full width: the padding that centres the
   rows in the strip) and its height, 24 dp a row. No background: 34 x 28 dp pills, 4 dp apart. */
.pinbar.rows { display: inline-flex; flex-direction: row; flex-wrap: wrap-reverse; align-content: flex-start; justify-content: flex-start;
               padding: 0 3dp 2dp 1dp; }
.pinbar.rows .pin, .pinbar.rows .pin + .pin { flex: 0 0 auto; width: 34dp; padding: 0; margin: 2dp 0 0 2dp; text-align: center; }
.pinbar.rows.full { display: flex; padding-top: 0; padding-bottom: 3dp; }
.pinbar.rows.nobg { padding: 0; }
.pinbar.rows.nobg .pin, .pinbar.rows.nobg .pin + .pin { margin: 4dp 0 0 4dp; }
.glass .pinbar.nobg { backdrop-filter: none; }
.glass .pinbar.nobg .pin { backdrop-filter: $blur; }
/* the last slot when the pins do not fit ("more", a list of the rest), and the Add slot at a bar's end
   while the pointer is on it ("+ Add"; "+" on a side bar) */
.pin.pmore .pic { decorator: llimage(NewUI_More_Icon solid); }
.pin.padd { color: $muted; }
.pin.padd .pic { decorator: llimage(NewUI_Add_Icon solid); }
/* its place kept while the bar is out, drawn only while the pointer is on the bar: pointing never resizes a bar */
.pin.padd.held { visibility: hidden; }
/* a side pin bar (board 5, the mockup's .pside): pins 44 dp along the edge in a 46 dp surface (its
   border), 4 dp past the first and the last, corners 10; line icons 18 dp; with its names switch on,
   as wide as its names. Centred along the edge (SSNewUITools places #wrap-l / #wrap-r). */
.sidewrap { position: absolute; top: 0; pointer-events: none; }
.sidewrap.left { left: 0; }
.sidewrap.right { right: 0; }
.pinbar.side { display: flex; flex-direction: column; align-items: stretch; height: auto; width: 46dp; padding: 4dp 0; border-radius: 10dp; }
.pinbar.side.named { width: auto; }
.pinbar.side.full { justify-content: center; border-radius: 0; border-width: 0; }
.pinbar.side .pin { display: flex; flex-direction: row; align-items: center; flex: 0 0 auto; height: 44dp; line-height: 44dp; margin: 0;
                    padding: 0 13dp; border-radius: 9dp; }
.pinbar.side .pin + .pin { margin-left: 0; }
.pinbar.side .pin .pic { width: 18dp; height: 18dp; flex: 0 0 18dp; }
.pinbar.side .pin .pname { margin-left: 8dp; margin-right: 4dp; }
.pinbar.side.nobg { padding: 0; }
.pinbar.side.nobg .pin { border-radius: 10dp; }
.pinbar.side.nobg .pin + .pin { margin-top: 4dp; margin-left: 0; }
.pinbar.side .pgripwrap { left: auto; right: -3dp; top: 50%; width: 10dp; height: 40dp; margin: -20dp 0 0 0; }
.pinbar.side.right .pgripwrap { left: -3dp; right: auto; }
.pinbar.side .pgrip { width: 3dp; height: 24dp; margin: 8dp 0 0 4dp; }
/* decision 17 (board 17): past half the edge a side bar grows a second and a third column. Its cells
   fill a column before the next starts, nearest the edge first (the right bar's first column at the
   right); SSNewUITools sets the grid's width and, in Full width, the padding that centres it. */
.pinbar.side.grid { flex-wrap: wrap; align-content: flex-start; justify-content: flex-start; }
.pinbar.side.right.grid { flex-wrap: wrap-reverse; }
.pinbar.side.grid .pin { width: 44dp; }
.pinbar.side.nobg.grid .pin, .pinbar.side.nobg.grid .pin + .pin { margin: 0 4dp 4dp 0; }
.pinbar.side.right.nobg.grid .pin, .pinbar.side.right.nobg.grid .pin + .pin { margin: 0 0 4dp 4dp; }
/* a side bar's tab: the bottom tab turned, 12 x 88 dp flush with its edge, rounded toward the world,
   its grip 3 x 24; 4 dp of grace on its free sides */
.edgetab.side { width: 16dp; height: 96dp; padding: 4dp 4dp 4dp 0; }
.edgetab.side.right { padding: 4dp 0 4dp 4dp; }
.edgetab.side .etface { width: 12dp; height: 88dp; padding: 32dp 0 0 4dp; border-bottom-width: 1dp; border-left-width: 0; border-radius: 0 6dp 6dp 0; }
.edgetab.side.right .etface { border-left-width: 1dp; border-right-width: 0; border-radius: 6dp 0 0 6dp; }
.edgetab.side .etgrip { width: 3dp; height: 24dp; margin: 0; }
/* drag and drop (decision 2, board 5; task 11). While a pin or a bar is dragged, every bar that can
   take it is lit ($selectedSoft, the board's target2), the one under the pointer most ($selected), a
   folded bar as its tab; the dragged pin's own slot is lifted (a dashed $borderStrong outline, the
   board's .ph.lifted) and a gap the pin's size opens where it will land (a dashed $accent outline, the
   board's .dropgap); an empty edge shows the outline of the bar it would get (.ghostbar); the pin
   follows the pointer as a chip with an accent border (the board's .dragpin); a dragged bar is lifted.
   The dashes are four strips of 1.5 dp, 4 dp on and 3 dp off. */
.pinbar.droplit, .edgetab.droplit .etface { decorator: linear-gradient(180deg, $selectedSoft, $selectedSoft); }
.pinbar.dropon, .edgetab.dropon .etface { decorator: linear-gradient(180deg, $selected, $selected); }
.pinbar.nobg.droplit, .pinbar.nobg.dropon { decorator: none; }
.pinbar.nobg.droplit .pin { decorator: linear-gradient(180deg, $selectedSoft, $selectedSoft); }
.pinbar.nobg.dropon .pin { decorator: linear-gradient(180deg, $selected, $selected); }
.pinbar.lifted { opacity: 0.5; }
.dash { display: none; position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: none; }
.lifted > .dash, .dropgap > .dash, .ghostbar > .dash { display: block; }
/* the straight runs dashed, the corners solid quarter arcs of the outline's radius (6 dp: a pin's slot) */
.dash .dt, .dash .db { position: absolute; left: 6dp; right: 6dp; height: 1.5dp;
                       decorator: repeating-linear-gradient(90deg, $borderStrong 0dp, $borderStrong 4dp, transparent 4dp, transparent 7dp); }
.dash .dl, .dash .dr { position: absolute; top: 6dp; bottom: 6dp; width: 1.5dp;
                       decorator: repeating-linear-gradient(180deg, $borderStrong 0dp, $borderStrong 4dp, transparent 4dp, transparent 7dp); }
.dash .dt { top: 0; }
.dash .db { bottom: 0; }
.dash .dl { left: 0; }
.dash .dr { right: 0; }
.dash .c1, .dash .c2, .dash .c3, .dash .c4 { position: absolute; box-sizing: border-box; width: 6dp; height: 6dp; border-color: $borderStrong; }
.dash .c1 { left: 0; top: 0; border-top-width: 1.5dp; border-left-width: 1.5dp; border-top-left-radius: 6dp; }
.dash .c2 { right: 0; top: 0; border-top-width: 1.5dp; border-right-width: 1.5dp; border-top-right-radius: 6dp; }
.dash .c3 { right: 0; bottom: 0; border-bottom-width: 1.5dp; border-right-width: 1.5dp; border-bottom-right-radius: 6dp; }
.dash .c4 { left: 0; bottom: 0; border-bottom-width: 1.5dp; border-left-width: 1.5dp; border-bottom-left-radius: 6dp; }
.dropgap > .dash .dt, .dropgap > .dash .db, .ghostbar > .dash .dt, .ghostbar > .dash .db {
    decorator: repeating-linear-gradient(90deg, $accent 0dp, $accent 4dp, transparent 4dp, transparent 7dp); }
.dropgap > .dash .dl, .dropgap > .dash .dr, .ghostbar > .dash .dl, .ghostbar > .dash .dr {
    decorator: repeating-linear-gradient(180deg, $accent 0dp, $accent 4dp, transparent 4dp, transparent 7dp); }
.dropgap > .dash .c1, .dropgap > .dash .c2, .dropgap > .dash .c3, .dropgap > .dash .c4,
.ghostbar > .dash .c1, .ghostbar > .dash .c2, .ghostbar > .dash .c3, .ghostbar > .dash .c4 { border-color: $accent; }
.pin.lifted, .pin.dropgap, .tbtn.lifted, .tbtn.dropgap { position: relative; }
.pinbar .pin.lifted, .pinbar .pin.dropgap, .pinbar .pin.lifted:hover, .pinbar .pin.dropgap:hover { color: transparent; background-color: transparent;
    border-color: transparent; decorator: none; }
.pinbar .pin.lifted .pic, .pinbar .pin.dropgap .pic { opacity: 0; }
.glass .pinbar.nobg .pin.lifted, .glass .pinbar.nobg .pin.dropgap { backdrop-filter: none; }
/* an empty edge's outline (the mockup's .ghostbar): flush with the screen edge, no line along it,
   rounded only toward the world, concentric with the bar it would get (a side bar 10 dp, the bottom 14) */
.ghostbar { position: absolute; box-sizing: border-box; pointer-events: none; decorator: linear-gradient(180deg, $selectedSoft, $selectedSoft); }
.ghostbar.on { decorator: linear-gradient(180deg, $selected, $selected); }
.ghostbar > .dash div { opacity: 0.67; }
.ghostbar.left { border-radius: 0 10dp 10dp 0; }
.ghostbar.left > .dash .dl, .ghostbar.left > .dash .c1, .ghostbar.left > .dash .c4 { display: none; }
.ghostbar.left > .dash .dt, .ghostbar.left > .dash .db { left: 0; right: 10dp; }
.ghostbar.right { border-radius: 10dp 0 0 10dp; }
.ghostbar.right > .dash .dr, .ghostbar.right > .dash .c2, .ghostbar.right > .dash .c3 { display: none; }
.ghostbar.right > .dash .dt, .ghostbar.right > .dash .db { left: 10dp; right: 0; }
.ghostbar.side > .dash .dl, .ghostbar.side > .dash .dr { top: 10dp; bottom: 10dp; }
.ghostbar.side > .dash .c1, .ghostbar.side > .dash .c2, .ghostbar.side > .dash .c3, .ghostbar.side > .dash .c4 { width: 10dp; height: 10dp; }
.ghostbar.left > .dash .c2 { border-top-right-radius: 10dp; }
.ghostbar.left > .dash .c3 { border-bottom-right-radius: 10dp; }
.ghostbar.right > .dash .c1 { border-top-left-radius: 10dp; }
.ghostbar.right > .dash .c4 { border-bottom-left-radius: 10dp; }
.ghostbar.bottom { border-radius: 14dp 14dp 0 0; }
.ghostbar.bottom > .dash .db, .ghostbar.bottom > .dash .c3, .ghostbar.bottom > .dash .c4 { display: none; }
.ghostbar.bottom > .dash .dt { left: 14dp; right: 14dp; }
.ghostbar.bottom > .dash .dl, .ghostbar.bottom > .dash .dr { top: 14dp; bottom: 0; }
.ghostbar.bottom > .dash .c1, .ghostbar.bottom > .dash .c2 { width: 14dp; height: 14dp; }
.ghostbar.bottom > .dash .c1 { border-top-left-radius: 14dp; }
.ghostbar.bottom > .dash .c2 { border-top-right-radius: 14dp; }
.ghostbar.full { border-radius: 0; }
.ghostbar.full > .dash .c1, .ghostbar.full > .dash .c2, .ghostbar.full > .dash .c3, .ghostbar.full > .dash .c4 { display: none; }
.ghostbar.full > .dash .dt, .ghostbar.full > .dash .db { left: 0; right: 0; }
.ghostbar.full > .dash .dl, .ghostbar.full > .dash .dr { top: 0; bottom: 0; }
/* docking a panel (task 17a; decision 3, board 6): the spot it will take lit at its own size (.dsnap, the
   board's .snapprev: a 2 dp dashed accent outline over $dockFill, rounded 10 dp toward the world, no line
   and square corners along a screen edge), a dashed outline where it was (.dghost, the board's .ghost:
   1.5 dp $borderStrong, the panel's 16 dp radius) and the hint naming the spot (.dhint, the board's .hintc;
   .noroom: no room there, nothing lit) */
.dsnap, .dghost { position: absolute; box-sizing: border-box; pointer-events: none; }
.dsnap { background-color: $dockFill; border-radius: 10dp; }
.dsnap > .dash, .dghost > .dash { display: block; }
.dsnap > .dash .dt, .dsnap > .dash .db { left: 10dp; right: 10dp; height: 2dp;
    decorator: repeating-linear-gradient(90deg, $accent 0dp, $accent 4dp, transparent 4dp, transparent 7dp); }
.dsnap > .dash .dl, .dsnap > .dash .dr { top: 10dp; bottom: 10dp; width: 2dp;
    decorator: repeating-linear-gradient(180deg, $accent 0dp, $accent 4dp, transparent 4dp, transparent 7dp); }
.dsnap > .dash .c1, .dsnap > .dash .c2, .dsnap > .dash .c3, .dsnap > .dash .c4 { width: 10dp; height: 10dp; border-color: $accent; }
.dsnap > .dash .c1 { border-top-width: 2dp; border-left-width: 2dp; border-top-left-radius: 10dp; }
.dsnap > .dash .c2 { border-top-width: 2dp; border-right-width: 2dp; border-top-right-radius: 10dp; }
.dsnap > .dash .c3 { border-bottom-width: 2dp; border-right-width: 2dp; border-bottom-right-radius: 10dp; }
.dsnap > .dash .c4 { border-bottom-width: 2dp; border-left-width: 2dp; border-bottom-left-radius: 10dp; }
.dsnap.edge-l { border-top-left-radius: 0; border-bottom-left-radius: 0; }
.dsnap.edge-l > .dash .dl, .dsnap.edge-l > .dash .c1, .dsnap.edge-l > .dash .c4 { display: none; }
.dsnap.edge-l > .dash .dt, .dsnap.edge-l > .dash .db { left: 0; }
.dsnap.edge-r { border-top-right-radius: 0; border-bottom-right-radius: 0; }
.dsnap.edge-r > .dash .dr, .dsnap.edge-r > .dash .c2, .dsnap.edge-r > .dash .c3 { display: none; }
.dsnap.edge-r > .dash .dt, .dsnap.edge-r > .dash .db { right: 0; }
.dsnap.edge-b { border-bottom-left-radius: 0; border-bottom-right-radius: 0; }
.dsnap.edge-b > .dash .db, .dsnap.edge-b > .dash .c3, .dsnap.edge-b > .dash .c4 { display: none; }
.dsnap.edge-b > .dash .dl, .dsnap.edge-b > .dash .dr { bottom: 0; }
.dghost > .dash .dt, .dghost > .dash .db { left: 16dp; right: 16dp; }
.dghost > .dash .dl, .dghost > .dash .dr { top: 16dp; bottom: 16dp; }
.dghost > .dash .c1, .dghost > .dash .c2, .dghost > .dash .c3, .dghost > .dash .c4 { width: 16dp; height: 16dp; }
.dghost > .dash .c1 { border-top-left-radius: 16dp; }
.dghost > .dash .c2 { border-top-right-radius: 16dp; }
.dghost > .dash .c3 { border-bottom-right-radius: 16dp; }
.dghost > .dash .c4 { border-bottom-left-radius: 16dp; }
.dhint { position: absolute; padding: 3dp 8dp; font-size: $fontCaption; line-height: 16dp; background-color: $raised; border: 1dp $accent;
         border-radius: $radius; color: $text; white-space: nowrap; pointer-events: none; }
.dhint.noroom { border-color: $borderStrong; color: $muted; }
.dragchip { position: absolute; display: flex; flex-direction: row; align-items: center; box-sizing: border-box; height: $barH;
            padding: 0 10dp; border-radius: $radius; background-color: $raised; border: 1dp $accent; color: $text; white-space: nowrap;
            opacity: 0.95; pointer-events: none; }
.dragchip .pic { width: 18dp; height: 18dp; flex: 0 0 18dp; margin-right: 6dp; image-color: $muted; }
/* the top bar takes pins one at a time: its pins' pill lit, a top bar pin lifted, the gap among them */
.floatbar.droplit { decorator: linear-gradient(180deg, $selectedSoft, $selectedSoft); }
.floatbar.dropon { decorator: linear-gradient(180deg, $selected, $selected); }
.tbtn.lifted, .tbtn.dropgap, .tbtn.lifted:hover, .tbtn.dropgap:hover { color: transparent; background-color: transparent; border-color: transparent;
    decorator: none; }
.tbtn.lifted .tic, .tbtn.dropgap .tic { opacity: 0; }
/* the status area on the top bar's Full width strip: no pill of its own */
.stats.flat { background-color: transparent; border-width: 0; }
.glass .stats.flat { backdrop-filter: none; }
/* the first-login hint above the tab (board 5b): a raised 28 dp pill, a message that goes by itself */
.pinhint { display: inline-block; box-sizing: border-box; height: $barH; line-height: 26dp; padding: 0 14dp; border-radius: $radiusPill;
           background-color: $raised; border: 1dp $border; color: $text; white-space: nowrap; pointer-events: auto; cursor: default; }
/* a note, top centre (decision 4, board 2): a raised 28 dp pill with a check, one line and at most one link
   (.tnote: camera mode's rows and the menus have a .note of their own);
   a solid border like the pill's ($borderStrong: the world shows through a see-through rim) */
.tnote { display: flex; flex-direction: row; align-items: center; box-sizing: border-box; height: $barH; padding: 0 14dp;
        border-radius: $radiusPill; background-color: $raised; border: 1dp $borderStrong; color: $text; white-space: nowrap;
        pointer-events: auto; cursor: default; }
.tnote .ic-check { margin-right: 8dp; }
.tnote { overflow: hidden; max-width: 100%; } /* (its span stops before the card column: SSNewUINotices) */
.tnote .ntext { max-width: 520dp; min-width: 0; flex: 0 1 auto; overflow: hidden; text-overflow: ellipsis; }
.tnote .nlink { flex: 0 0 auto; margin-left: 8dp; color: $accentText; text-decoration: underline; cursor: pointer; }
.tnote .nlink:hover { color: $text; }
/* a card top right (decision 4, board 2): raised, corners 16 like a panel, 10 dp in, its lines 8 dp
   apart; the sender's name semibold in the text colour (a handle), what it is muted, a caption line
   (one line, muted), then its actions: 22 dp buttons, the likeliest filled with the accent, the more
   button last. A solid border, no rim. */
.ncard { display: flex; flex-direction: column; gap: 8dp; box-sizing: border-box; padding: 10dp; border-radius: $radiusPanel;
         background-color: $raised; border: 1dp $border; pointer-events: auto; cursor: default; }
.nline { display: block; line-height: 18dp; max-height: 54dp; overflow: hidden; }
.nwho { font-weight: $weightStrong; color: $text; }
.nwho.link { cursor: pointer; }
.nwho.link:hover { text-decoration: underline; }
.nrest { margin-left: 4dp; color: $muted; } /* what it is, after the name (a word's space apart) */
.ncount { display: inline-block; height: 16dp; line-height: 16dp; padding: 0 5dp; margin-left: 6dp; border-radius: 8dp;
          background-color: $chip; font-size: $fontCaption; font-weight: normal; color: $muted; }
.ncap { display: block; margin-top: -4dp; font-size: $fontCaption; line-height: 14dp; color: $muted; white-space: nowrap;
        overflow: hidden; text-overflow: ellipsis; }
.nacts { display: flex; flex-direction: row; flex-wrap: wrap; align-items: center; gap: 4dp; } /* (a long label wraps, never off the card) */
/* a group notice opened in place (decision 4): its subject semibold, who sent it and when (caption), its
   text (links; a long one scrolls inside, at most 240 dp), its attachment in a 28 dp row with Keep inside it, then
   Group and Done */
.nopen { display: flex; flex-direction: column; gap: 6dp; }
.nsubj { display: block; font-weight: $weightStrong; line-height: 18dp; word-break: break-word; }
.nopen .ncap { margin-top: -4dp; }
.nbody { display: block; line-height: 18dp; max-height: 240dp; overflow-y: auto; white-space: pre-wrap; word-break: break-word; }
.infield.natt { gap: 8dp; padding-left: 8dp; background-color: transparent; } /* (an .infield: Keep the inline field button) */
.natt .fbtn { margin-left: 0; }
.nattic { width: 14dp; height: 14dp; flex: 0 0 14dp; decorator: llimage(NewUI_Inventory_Icon solid); image-color: $muted; }
.nkept { flex: 0 0 auto; padding-right: 6dp; font-size: $fontCaption; color: $muted; }
.nbtn { flex: 0 0 auto; box-sizing: border-box; height: $controlH; line-height: 20dp; padding: 0 12dp; min-width: 64dp; border: 1dp $border;
        border-radius: $radiusControl; background-color: $chip; color: $text; text-align: center; white-space: nowrap; cursor: pointer; }
.nbtn:hover { background-color: $pressed; }
.nbtn.accent { background-color: $accent; border-color: $accent; color: $onAccent; font-weight: $weightStrong; font-effect: none; }
/* an answer that destroys (decision 26, the dialog audit): plain, its words in the bad colour, never filled */
.nbtn.bad { color: $bad; }

/* ---- the window parts (decision 26, board 26; ssnewuiparts.h) ----
   the footer: one row 16 dp in from every edge under a line; a switch and its body-text label, or a muted caption, at
   the left; a spacer; the action buttons at the right, the filled one last */
.wfoot { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 auto; padding: 16dp; border-top: 1dp $border; }
.wfoot .spacer { flex: 1 1 0; }
.wfoot .btn.off { opacity: 0.45; cursor: default; } /* a footer's icon button greyed (Inventory's menu button with nothing selected) */
.wfoot .btn.off:hover { background-color: transparent; }
.wfoot .tlabel { display: block; font-size: $fontBody; color: $text; cursor: pointer; }
.wfoot .info { flex: 0 1 auto; min-width: 0; font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
/* the search field: an icon, the field, a clear button once something is typed (Esc empties it first, rule 2.7) */
.wsearch { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 22dp; height: 22dp; padding-right: 2dp; }
.wsearch .sico { width: 12dp; height: 12dp; flex: 0 0 12dp; image-color: $muted; decorator: llimage(NewUI_Search_Icon solid); }
.wsearch input { flex: 1 1 0; width: auto; min-width: 0; }
.wsearch .fclr { width: 18dp; height: 18dp; flex: 0 0 18dp; border-radius: 9dp; cursor: pointer; }
.wsearch .fclr .x { width: 12dp; height: 12dp; margin: 3dp; decorator: llimage(NewUI_Close_Icon solid); image-color: $muted; }
.wsearch .fclr:hover { background-color: $hover; }
.wsearch .fclr:hover .x { image-color: $text; }
/* a list's section row: a caption over the rows it heads, 28 dp in all, its count at the right */
.vrow.sec { height: 24dp; line-height: 14dp; cursor: default; gap: 6dp; padding: 0 8dp 4dp 8dp; align-items: flex-end; font-size: $fontCaption; color: $muted; }
.vrow.sec:hover { background-color: transparent; }
.vrow.sec .label { flex: 1 1 0; }
.vrow.sec .num { flex: 0 0 auto; }
/* a window's context menu (SSNewUIWindow::showMenu), drawn in the window's own document */
.menu.wmenu { z-index: 25; } /* above the window's grip, edges and fold (the later .menu rule says 10) */
.wmenu { box-sizing: border-box; width: 190dp; min-width: 190dp; max-height: 90%; overflow-y: auto; } /* 190 dp in all: ssparts::kMenuWidthDp; a menu's own width and its height cap are bound (l.w; l.h with 4 dp for rounding at 1.5: the cap keeps 8 dp from the edge) */
.wmenu .opt.noted .label { flex: 0 0 auto; }
.wmenu .opt .mu { flex: 1 1 0; min-width: 0; margin-left: 10dp; text-align: right; color: $muted; font-size: $fontCaption; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.wmenu .wsub { display: flex; flex: 0 0 auto; align-items: center; margin-left: 8dp; }
.wmenu .wsub .chev { margin: 0; border-color: $muted; }
.wmenu .opt .label { line-height: 20dp; }
.wmenu .opt .hk { flex: 0 0 auto; }
.wmenu .opt.bad .label { color: $bad; }
.wmenu .mic { display: flex; flex: 0 0 auto; align-items: center; margin-right: 10dp; }
.wmenu .gic { image-color: $text; }
/* an action button with an icon before its word (the gesture window's Preview) */
.btnic { display: flex; flex-direction: row; align-items: center; justify-content: center; gap: 6dp; }
.wmenu .opt.off { opacity: 0.45; cursor: default; }
.wmenu .opt.off:hover { background-color: transparent; }
/* a question asked in a window (SSNewUIWindow::ask): its body dims under the card, which holds only that window */
.wdlg { position: absolute; left: 0; right: 0; top: 32dp; bottom: 0; z-index: 30; display: flex; align-items: center; justify-content: center;
        background-color: $scrim; border-bottom-left-radius: $radiusPanel; border-bottom-right-radius: $radiusPanel; pointer-events: auto; }
.wdlg .card { display: flex; flex-direction: column; gap: 12dp; width: 320dp; max-width: 90%; box-sizing: border-box; padding: 16dp;
              border-radius: $radiusPanel; background-color: $solidRaised; border: 1dp $borderStrong; }
.wdlg .t { font-size: $fontTitle; font-weight: $weightStrong; line-height: 20dp; color: $text; }
.wdlg .m { font-size: $fontBody; line-height: 20dp; color: $text; }
.wdlg .acts { display: flex; flex-direction: row; gap: 8dp; margin-top: 4dp; }
.wdlg .acts .spacer { flex: 1 1 0; }
.wdlg .nbtn.selected { border-color: $accent; } /* the keyboard's ring (Tab / arrows) */
/* folded to its header: no question's card or menu shows (it is brought back into view when it asks) */
.window.min .wdlg, .window.min .wmenu { display: none; }
.nib { display: flex; align-items: center; justify-content: center; width: 22dp; height: 22dp; flex: 0 0 22dp; margin-left: auto;
       border-radius: $radiusControl; cursor: pointer; }
.nib:hover { background-color: $hover; }
.nmoreic { width: 16dp; height: 16dp; decorator: llimage(NewUI_More_Icon solid); image-color: $muted; }
.nib:hover .nmoreic { image-color: $text; }
/* a script dialog card (board 2, rule 9.7): a card with the stronger border, 8 dp over and 10 dp round
   it, its lines 6 dp apart. Its 22 dp head: the grip, the object's icon and name in amber, more and
   close; the owner's line under the name (caption, the name semibold), the script's message (a long
   one scrolls inside, at most 180 dp), its buttons three to a row 4 dp apart, or a field and Submit. */
.ncard.sdcard { gap: 6dp; padding: 8dp 10dp 10dp 10dp; border-color: $borderStrong; }
.sdhead { display: flex; flex-direction: row; align-items: center; gap: 6dp; height: 22dp; margin-left: -6dp; }
.sdgrip { width: 14dp; height: 14dp; flex: 0 0 14dp; decorator: llimage(NewUI_Grip_Icon solid); image-color: $muted; cursor: move; }
.sdgrip:hover { image-color: $text; }
.sdobj { width: 13dp; height: 13dp; flex: 0 0 13dp; decorator: llimage(NewUI_Object_Icon solid); image-color: $object; }
.sdname { flex: 0 1 auto; min-width: 0; color: $object; font-weight: $weightStrong; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.sdhead .nib { margin-left: 0; }
.sdclose { width: 14dp; height: 14dp; decorator: llimage(NewUI_Close_Icon solid); image-color: $muted; }
.nib:hover .sdclose { image-color: $text; }
.sdowner { display: block; margin-top: -6dp; padding-left: 34dp; font-size: $fontCaption; line-height: 14dp; color: $muted;
           white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.sdpn { color: $text; font-weight: $weightStrong; }
.sdmsg { display: block; line-height: 18dp; max-height: 180dp; overflow-y: auto; white-space: pre-wrap; word-break: break-word; }
.sdgrid { display: flex; flex-direction: column; gap: 4dp; margin-top: 2dp; }
.sdrow { display: flex; flex-direction: row; gap: 4dp; }
.sdb { flex: 1 1 0; min-width: 0; box-sizing: border-box; height: $controlH; line-height: 20dp; padding: 0 10dp; border: 1dp $border;
       border-radius: $radiusControl; background-color: $chip; color: $text; text-align: center; white-space: nowrap; overflow: hidden;
       text-overflow: ellipsis; cursor: pointer; }
.sdb:hover { background-color: $pressed; }
.sdb.none { visibility: hidden; }
/* llTextBox: a 64 dp multi-line field (its words wrap; Enter submits, Shift+Enter a new line), Submit
   under it at the right */
.sdbox { display: flex; flex-direction: column; align-items: flex-end; gap: 4dp; margin-top: 2dp; }
.sdbox .field { align-self: stretch; }
textarea.bare { display: block; width: 100%; height: 100%; font-family: Inter; font-size: $fontBody; color: $text;
                background-color: transparent; border-width: 0; cursor: text; }
/* a script dialog waiting in the list: the object's icon and name in amber */
.nric.obj { decorator: llimage(NewUI_Object_Icon solid); image-color: $object; }
.nwho.obj { color: $object; }
/* the list, always the card column's last row (board 2): "N more waiting" with a chevron, and while
   open a 28 dp row per waiting card (its kind's icon, the name semibold, what it is muted, a chevron);
   a row opens in place, its caption and actions under its name */
.nlist { display: flex; flex-direction: column; box-sizing: border-box; padding: 2dp 4dp 4dp 4dp; border-radius: $radiusPanel;
         background-color: $raised; border: 1dp $border; pointer-events: auto; cursor: default; }
.nlhead { display: flex; flex-direction: row; align-items: center; justify-content: center; gap: 6dp; height: $rowH; color: $muted; cursor: pointer; }
.nlhead:hover { color: $text; }
.nchev { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_ChevronDown_Icon solid); image-color: $muted; }
.nchev.up { decorator: llimage(NewUI_ChevronUp_Icon solid); }
.nrows { display: block; max-height: 224dp; overflow-y: auto; }
.nlrow { display: flex; flex-direction: row; align-items: center; gap: 8dp; height: $rowH; padding: 0 8dp; border-radius: $radiusControl;
        white-space: nowrap; cursor: pointer; }
.nlrow:hover, .nlrow.open { background-color: $hover; }
.nric { width: 13dp; height: 13dp; flex: 0 0 13dp; decorator: llimage(NewUI_Info_Icon solid); image-color: $muted; }
.nric.grp { decorator: llimage(NewUI_Contacts_Icon solid); } /* board 2: the people drawing */
.nlrow .nm { display: block; flex: 1 1 0; min-width: 0; overflow: hidden; text-overflow: ellipsis; }
.nrchev { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_ChevronRight_Icon solid); image-color: $muted; }
.nrchev.down { decorator: llimage(NewUI_ChevronDown_Icon solid); }
.nrbody { display: flex; flex-direction: column; gap: 8dp; padding: 2dp 8dp 6dp 29dp; }
.nrbody .ncap { margin-top: 0; }
/* the open list's last row, "Dismiss all" (in-game round 2): a plain row, its words where the names start */
.nlrow.nlall { padding-left: 29dp; }
/* the Stand up / Stop flying pill (decision 5, board 1): a raised pill above the bottom bar's edge.
   Its border is solid ($borderStrong): a see-through rim would show the world around the pill. */
.standpill { display: inline-block; box-sizing: border-box; height: 28dp; line-height: 26dp; padding: 0 14dp 0 12dp;
             border-radius: $radiusPill; background-color: $raised; border: 1dp $borderStrong; color: $text; font-weight: $weightStrong;
             white-space: nowrap; pointer-events: auto; cursor: pointer; }
.standpill .standicon { display: inline-block; vertical-align: middle; width: 14dp; height: 14dp; margin-right: 8dp; image-color: $muted; }
.standpill:hover .standicon { image-color: $text; }
/* greyed (RLVa refuses standing): the surface stays opaque, the words and the figure dim */
.standpill.off { color: $muted; cursor: default; }
.standpill.off .standicon, .standpill.off:hover .standicon { image-color: $muted; opacity: 0.5; }

/* ---- windows (ssnewuiwindow.h): a floating panel, its title bar (<whead/>) and resize grip (<wgrip/>) ----
   The surface is solid in both themes: text never sits on the world.
   No overflow clip on the rounded window (a clip under rounded corners costs a mask); its lists
   clip in square viewports inside it. */
body.window { position: absolute; display: flex; flex-direction: column; box-sizing: border-box; background-color: $surface;
              border: 1dp $border; border-radius: $radiusPanel; pointer-events: auto; }
body.window.glass { backdrop-filter: $blur; }
body.window .popover { background-color: $solidRaised; backdrop-filter: none; } /* opaque in the window: nothing to blur */
body.window.active { border-color: $borderStrong; }
/* one panel style docked or floating (the maintainer's review, round 5): the surface (92 %) in every placement
   (board 6 drew a floating panel raised, 94 %); docked, no border and square corners on the sides that lie on a
   screen edge (task 17a), resized from its free edges (17b), not by the floating grip */
body.window.edge-l { border-left-width: 0; border-top-left-radius: 0; border-bottom-left-radius: 0; }
body.window.edge-r { border-right-width: 0; border-top-right-radius: 0; border-bottom-right-radius: 0; }
body.window.edge-b { border-bottom-width: 0; border-bottom-left-radius: 0; border-bottom-right-radius: 0; }
body.window.docked .wgrip { display: none; }
/* dragged by its header (board 6's .float.dragging, without the shadow: no box shadows) */
body.window.dragging { border-color: $accent; opacity: 0.96; }
/* #1013 out in an operating-system window of its own (decision 3's "own window"): it fills that window, whose frame
   the OS draws and which the OS moves and resizes, so no border, rounding or grip of its own */
body.window.popped { border-width: 0; border-radius: 0; }
body.window.popped .wgrip { display: none; }
.wframe { display: flex; flex-direction: column; flex: 1 1 0; min-height: 0; } /* the data model's element: the whole window */
.whead { display: flex; flex-direction: row; align-items: center; flex: 0 0 auto; height: 22dp; padding: 10dp 10dp 0 10dp; gap: 4dp; } /* board 6: 22 dp header in the panel's 10 dp inset, no rule under it */
.window.min .whead { padding-bottom: 10dp; } /* folded: the header alone, level above and below */
.wtitle { flex: 1 1 0; display: flex; flex-direction: row; align-items: baseline; min-width: 0; padding-left: 2dp; font-size: $fontTitle; font-weight: $weightStrong; white-space: nowrap; overflow: hidden; color: $muted; }
.wtitle .wtt { flex: 0 1 auto; min-width: 0; overflow: hidden; text-overflow: ellipsis; }
/* the item type's icon before the title (board r6, the item previews): hidden unless the document draws it
   (its style gives .wtic display: block and the type's decorator); the accent, as the board's type icons */
.wtic { display: none; width: 16dp; height: 16dp; flex: 0 0 16dp; margin-right: 8dp; align-self: center; image-color: $accent; }
/* a short state after the title (the chat's "typing…"): muted caption, never shrinks the name to nothing first */
.wtitle .wstatus { flex: 0 0 auto; margin-left: 8dp; font-size: $fontCaption; font-weight: normal; color: $muted; }
.window.active .wtitle { color: $text; }
.wbtn { display: flex; align-items: center; justify-content: center; flex: 0 0 22dp; width: 22dp; height: 22dp; border-radius: $radius;
        cursor: pointer; tab-index: auto; }
.wbtn:hover { background-color: $hover; }
.wbtn:active { background-color: $pressed; }
.wbtn:focus { border: 1dp $accent; }
.wbtn .ic { margin: 0; }
.whead .wbtn { position: relative; z-index: 22; } /* above any grip or edge band (task 17b) */
/* <whead>tools</whead>: the window's own tools in the header's row after its title (Settings' search) */
.whead.slotted .wtitle { flex: 0 1 auto; }
.wslot { display: flex; flex-direction: row; align-items: center; flex: 1 1 0; min-width: 0; gap: 12dp; }
body.window.wtabbed .wslot, body.window.min .wslot { display: none; }
.wbtn .ic div { background-color: $muted; }
.wbtn:hover .ic div { background-color: $text; }
/* More and Close are the icon set's (an image drawn at the button's pixel size, its edges smooth): the drawn
   dots fell on fractional pixels, one 3 px wide and two 2 px (the owner's test, 2026-11-29) */
.wbtn .ic-more, .wbtn .ic-x { width: 16dp; height: 16dp; margin: 0; image-color: $muted; }
.wbtn .ic-more { decorator: llimage(NewUI_More_Icon solid); }
.wbtn .ic-x { decorator: llimage(NewUI_Close_Icon solid); }
.wbtn .ic-more div, .wbtn .ic-x div { display: none; }
.wbtn:hover .ic-more, .wbtn:hover .ic-x { image-color: $text; }
.wbody { flex: 1 1 0; min-height: 0; display: flex; flex-direction: column; gap: 6dp; padding: 8dp; position: relative; }
.window.min .wbody, .window.min .wgrip { display: none; }
.wgrip { position: absolute; right: 1dp; bottom: 1dp; width: 20dp; height: 20dp; z-index: 20; pointer-events: auto; cursor: nwse-resize; }
.wgrip div { position: absolute; height: 1.5dp; background-color: $borderStrong; transform: rotate(-45deg); }
.wgrip .a { right: 1.5dp; bottom: 4.75dp; width: 10dp; } .wgrip .b { right: 2.25dp; bottom: 3dp; width: 5dp; } /* the board's rgrip: two strokes on one diagonal, inside the 16 dp corner (task 17b) */
.wgrip:hover div { background-color: $text; }
/* docked (task 17b; decision 3, boards 6 and 10): resized from its free edges (a 6 dp band inside each,
   wf-*) and its free corner, where the grip shows (wc-*: the floating grip turned to that corner; none
   while stretched, and only at a bottom corner: a top corner is the header's); the collapse grip, a pill 3 x 24 dp on the inner edge 3 dp inside, at its middle,
   while the pointer is on the panel (wfold-l / wfold-r: the panel's inner edge is its left / right);
   collapsed, the window is its edge tab (wcollapsed: the folded pin bar's .edgetab.side, 12 x 88 dp
   with 4 dp of grace, flush with the screen edge) and nothing else of it shows. */
.wedge { display: none; position: absolute; z-index: 19; pointer-events: auto; }
body.window.wf-l .we-l { display: block; left: 0; top: 0; bottom: 0; width: 6dp; cursor: ew-resize; }
body.window.wf-r .we-r { display: block; right: 0; top: 0; bottom: 0; width: 6dp; cursor: ew-resize; }
body.window.wf-t .we-t { display: block; left: 0; right: 0; top: 0; height: 3dp; cursor: ns-resize; } /* the header's: its outer 3 dp (round 5) */
body.window.wf-b .we-b { display: block; left: 0; right: 0; bottom: 0; height: 6dp; cursor: ns-resize; }
body.window.docked.wc-br .wgrip { display: block; }
body.window.docked.wc-bl .wgrip { display: block; right: auto; left: 1dp; transform: rotate(90deg); cursor: nesw-resize; }
.wfold { display: none; position: absolute; top: 50%; width: 10dp; height: 40dp; margin-top: -20dp; z-index: 21; pointer-events: auto; cursor: pointer; }
.wfoldpill { width: 3dp; height: 24dp; margin-top: 8dp; border-radius: 2dp; background-color: $muted; }
.wfold:hover .wfoldpill { background-color: $text; }
body.window.wfold-r:hover .wfold { display: block; right: 0; }
body.window.wfold-r .wfoldpill { margin-left: 4dp; }
body.window.wfold-l:hover .wfold { display: block; left: 0; }
body.window.wfold-l .wfoldpill { margin-left: 3dp; }
/* two panels docked at one spot (task 17c; rule 8.7, decision 3, board 6's .dtabs): the shown panel's header
   holds the spot's tabs, their titles in the order they joined it, the shown one full strength with the
   accent line, the others muted; a 32 dp strip with a rule under it across the panel; more and close act on
   the shown one. The tabs behind it are hidden (wtabhid). A tab takes no keyboard focus (the framework
   takes its press). Folded, the strip keeps the header's 44 dp, no rule. */
.wdtabs { display: none; }
body.window.wtabhid { display: none; }
body.window.wtabbed .wtitle { display: none; }
body.window.wtabbed .whead { height: 31dp; padding: 0 10dp 0 4dp; border-bottom: 1dp $border; }
/* its more and close where an untabbed header has them (10 dp down, 22 dp tall), and the tabs' words at the
   title's size on the title's line (round 5: one header docked or floating) */
body.window.wtabbed .whead .wbtn { align-self: flex-end; margin-bottom: 0; }
body.window.wtabbed.min .whead { height: 32dp; padding: 6dp 10dp 4dp 4dp; border-bottom-width: 0; }
body.window.wtabbed .wdtabs { display: flex; flex-direction: row; align-items: flex-end; flex: 1 1 0; min-width: 0; height: 31dp; gap: 2dp;
                              overflow: hidden; }
.wdtab { flex: 0 1 auto; box-sizing: border-box; height: 28dp; line-height: 18dp; padding: 8dp 10dp 0 10dp; color: $muted; white-space: nowrap; font-size: $fontTitle;
         overflow: hidden; text-overflow: ellipsis; border-bottom: 2dp transparent; max-width: 180dp; cursor: pointer; }
.wdtab:hover { color: $text; }
.wdtab.on { color: $text; border-bottom-color: $accent; font-weight: $weightStrong; }
body.window .wtab { display: none; }
body.window.docked.wcollapsed { background-color: transparent; border-width: 0; border-radius: 0; backdrop-filter: none; }
body.window.docked.wcollapsed .wframe { display: none; }
body.window.docked.wcollapsed .wtab { display: block; }
.ic-min { width: 12dp; height: 12dp; }
.ic-min .a { left: 0; top: 8dp; width: 12dp; height: 1.5dp; border-radius: 1dp; }
/* tabs: the views of a window (conversations, people's lists, inventory's) and their unread badge */
.tabs { display: flex; flex-direction: row; flex: 0 0 auto; gap: 2dp; border-bottom: 1dp $border; }
.tab { flex: 0 1 auto; box-sizing: border-box; height: $tabH; line-height: 26dp; padding: 0 10dp; color: $muted; cursor: pointer; white-space: nowrap;
       overflow: hidden; text-overflow: ellipsis; border-bottom: 2dp transparent; max-width: 180dp; tab-index: auto; }
.tab:hover { background-color: $hover; color: $text; }
.tab.on { color: $text; border-bottom-color: $accent; }
.tab:focus { background-color: $selected; color: $text; } /* focus: a tint, not accent text (rule 5.5) */
/* ---- item previews (board r6 "Item previews"; ssnewuipreviewdocs.h): what the animation, sound and gesture
   windows share. The body 10 dp in; its content in .pvfit, measured for the window's height (a window that fits). */
.pvbody { padding: 8dp 10dp 10dp 10dp; gap: 0; }
.pvfit { display: flex; flex-direction: column; flex: 0 0 auto; }
/* the two play buttons (who sees it), a row tall, side by side; the playing one is Stop (.on: the selection's tint) */
.pvplay { display: flex; flex-direction: row; gap: 8dp; flex: 0 0 auto; }
.pvbtn { display: flex; flex-direction: row; align-items: center; justify-content: center; gap: 6dp; flex: 1 1 0; min-width: 0;
         height: $rowH; line-height: 26dp; font-weight: $weightStrong; overflow: hidden; }
.pvbtn span { white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.nbtn.on, .nbtn.on:hover { background-color: $selected; border-color: $accent; }
.nbtn.off { opacity: 0.45; cursor: default; }
.nbtn.off:hover { background-color: $chip; }
.nbtn.accent.off:hover { background-color: $accent; }
.pvic { width: 14dp; height: 14dp; flex: 0 0 14dp; image-color: $text; }
.nbtn.accent .pvic { image-color: $onAccent; }
.pvic.all { decorator: llimage(NewUI_Contacts_Icon solid); }
.pvic.me { decorator: llimage(NewUI_Person_Icon solid); }
.pvic.play { decorator: llimage(NewUI_Play_Icon solid); }
.pvstop { width: 9dp; height: 9dp; flex: 0 0 9dp; border-radius: 2dp; background-color: $text; }
.nbtn.accent .pvstop { background-color: $onAccent; }
/* a field's name above it; the description edited in place, or its plain text */
.pvlabel { display: block; flex: 0 0 auto; font-size: $fontCaption; line-height: 14dp; color: $muted; margin: 12dp 0 4dp 0; }
.pvdesc { flex: 0 0 auto; height: $rowH; line-height: 26dp; }
.pvtext { display: block; flex: 0 0 auto; line-height: 20dp; white-space: pre-wrap; word-break: break-word; }
.pvtext.none { color: $muted; }
/* Details: a line edge to edge, the fold, its numbers two to a line */
.pvsep { display: block; flex: 0 0 1dp; height: 1dp; background-color: $border; margin: 12dp -10dp 0 -10dp; }
.pvdisc { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 auto; height: $rowH; margin-top: 4dp; cursor: pointer; }
.pvdisc:hover { color: $text; }
.pvchev { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_ChevronRight_Icon solid); image-color: $muted; }
.pvchev.open { decorator: llimage(NewUI_ChevronDown_Icon solid); }
.pvstats { display: flex; flex-direction: row; flex-wrap: wrap; flex: 0 0 auto; padding-top: 2dp; }
.pvstat { display: flex; flex-direction: row; width: 50%; height: 22dp; line-height: 22dp; }
.pvstat .l { display: block; flex: 0 0 64dp; color: $muted; }
.pvstat .v { display: block; flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
/* the sound's waveform: a well a little taller than a row, its bars muted and, inside the played part, the accent;
   the playhead the text colour, 2 dp; the time inside it at the bottom right (it never wraps onto a line of its own) */
.pvwave { display: block; position: relative; flex: 0 0 64dp; height: 64dp; box-sizing: border-box; border: 1dp $border;
          border-radius: $radiusControl; background-color: $field; }
.pvwave.ready { cursor: pointer; }
.pvbars, .pvplayed { position: absolute; left: 0; top: 0; bottom: 0; display: flex; flex-direction: row; align-items: center;
                     flex-wrap: nowrap; box-sizing: border-box; padding-left: 2dp; }
.pvbars { right: 0; }
.pvplayed { overflow: hidden; } /* (the bars in flow: an absolute child would escape the clip) */
.pvbar { display: block; flex: 0 0 2dp; width: 2dp; margin-right: 2dp; border-radius: 1dp; background-color: $text59; }
.pvbar.on { background-color: $accent; }
.pvhead { position: absolute; top: 0; bottom: 0; width: 2dp; margin-left: -1dp; background-color: $text; }
.pvtime { position: absolute; right: 8dp; bottom: 3dp; font-size: $fontCaption; line-height: 14dp; color: $muted; }
.pvnote { position: absolute; left: 0; right: 0; top: 24dp; text-align: center; font-size: $fontCaption; line-height: 14dp; color: $muted; }
.pvgap { margin-top: 8dp; }
/* Loop just for me: its words, the loop arrow, the switch, at the right */
.pvloop { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 auto; height: $rowH; margin-top: 4dp; cursor: pointer; }
.pvcap { display: block; flex: 1 1 0; font-size: $fontCaption; color: $muted; }
.pvloopic { width: 14dp; height: 14dp; flex: 0 0 14dp; decorator: llimage(NewUI_Reset_Icon solid); image-color: $muted; }
.pvloop .toggle { flex: 0 0 30dp; }
/* the gesture editor: two fields to a line, their names above */
.gtop { display: flex; flex-direction: column; flex: 0 0 auto; }
.gpair { display: flex; flex-direction: row; gap: 12dp; flex: 0 0 auto; }
.gcol { display: flex; flex-direction: column; flex: 1 1 0; min-width: 0; }
.pvlabel.gfirst { margin-top: 4dp; }
.field.off { opacity: 0.45; }
.gsel { width: 100%; height: $rowH; line-height: 26dp; }
/* the shortcut: its keycaps, "Press keys" at the right; waiting for keys, the focus outline */
.gkey { display: flex; flex-direction: row; align-items: center; gap: 4dp; cursor: pointer; }
.gkey.capturing { border-color: $accent; }
.gkc { display: block; flex: 0 0 auto; height: 18dp; line-height: 16dp; padding: 0 6dp; box-sizing: border-box; border: 1dp $border;
       border-radius: $radiusSegment; background-color: $chip; font-size: $fontCaption; }
.gkh { display: block; flex: 1 1 0; text-align: right; font-size: $fontCaption; color: $muted; white-space: nowrap; }
.gkx { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_Close_Icon solid); image-color: $muted; cursor: pointer; }
.gkx:hover { image-color: $text; }
.gsteph { display: flex; flex-direction: row; align-items: baseline; flex: 0 0 auto; margin: 14dp 0 6dp 0; }
.gtitle { display: block; flex: 1 1 0; font-weight: $weightStrong; }
.gcap { display: block; flex: 0 0 auto; font-size: $fontCaption; color: $muted; }
/* the steps: a group's box (they happen together), a wait the dashed divider with its words */
.gsteps { display: block; flex: 1 1 0; min-height: 0; overflow-y: auto; padding-bottom: 10dp; }
.gsteps scrollbarvertical { width: 4dp; background-color: transparent; }
.gsteps scrollbarvertical slidertrack { width: 4dp; }
.gsteps scrollbarvertical sliderbar { width: 4dp; margin: 0; background-color: $borderStrong; border-radius: 2dp; }
.gblock { display: block; }
.ggrp { display: flex; flex-direction: column; gap: 2dp; padding: 4dp; margin-bottom: 4dp; border: 1dp $border; border-radius: $radiusPanel;
        background-color: $text05; }
.ggh { display: flex; flex-direction: row; justify-content: space-between; padding: 0 6dp; font-size: $fontCaption; line-height: 16dp; color: $muted; }
.grows { display: block; }
.gst { display: flex; flex-direction: row; align-items: center; gap: 8dp; box-sizing: border-box; height: $rowH; padding: 0 8dp 0 4dp; border-radius: $radiusControl; cursor: pointer; }
.gst:hover { background-color: $hover; }
.gst.sel { background-color: $selected; border: 1dp $accent; }
.ggrip { width: 12dp; height: 14dp; flex: 0 0 12dp; decorator: llimage(NewUI_Grip_Icon solid); image-color: $muted; cursor: move; }
.ggrip.off { opacity: 0.4; cursor: default; }
.gic { width: 14dp; height: 14dp; flex: 0 0 14dp; decorator: llimage(NewUI_Animation_Icon solid); image-color: $muted; }
.gic.snd { decorator: llimage(NewUI_Volume_Icon solid); }
.gic.chat { decorator: llimage(NewUI_Chat_Icon solid); }
.gic.wait { decorator: llimage(NewUI_Recent_Icon solid); }
.gst .k { display: block; flex: 0 0 56dp; font-size: $fontCaption; color: $muted; }
.gst .v { display: block; flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.gst .x { display: none; flex: 0 0 auto; font-size: $fontCaption; color: $muted; cursor: pointer; }
.gst:hover .x, .gst.sel .x { display: block; }
.gst .x:hover { color: $text; }
.gwait { display: flex; flex-direction: row; align-items: center; gap: 10dp; height: 22dp; margin-bottom: 4dp; padding: 0 8dp; border-radius: $radiusControl;
         font-size: $fontCaption; color: $muted; cursor: pointer; }
.gwait:hover { color: $text; background-color: $hover; }
.gwait.sel { color: $text; background-color: $selected; }
.gwl { display: block; flex: 1 1 0; height: 0; border-top: 1dp $borderStrong; } /* (RmlUi has no dashed border: a hairline) */
.gwt { display: block; flex: 0 0 auto; white-space: nowrap; }
/* a step's settings, under it */
.gedit { display: flex; flex-direction: column; gap: 6dp; margin: 4dp 2dp 6dp 2dp; padding: 8dp; border: 1dp $border; border-radius: $radiusControl;
         background-color: $field; }
.gerow { display: flex; flex-direction: row; align-items: center; gap: 8dp; }
.gerow .grow { flex: 1 1 0; min-width: 0; }
.gseg { flex: 0 0 auto; }
.gseg .seg { flex: 0 0 auto; padding: 0 10dp; }
.gsecs { flex: 0 0 56dp; width: 56dp; height: $rowH; line-height: 26dp; }
.gkr { margin-top: 0; }
/* Add a step: a dashed slot at the end (a hairline: no dashed borders), its short menu */
.gadd { display: flex; flex-direction: row; align-items: center; justify-content: center; gap: 8dp; height: $rowH; margin-top: 2dp;
        border: 1dp $borderStrong; border-radius: $radiusControl; color: $muted; cursor: pointer; }
.gadd:hover, .gadd.on { color: $text; border-color: $accent; }
.gadd.off { opacity: 0.45; cursor: default; }
.gaddic { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_Add_Icon solid); image-color: $muted; }
/* the footer: Active, Preview, Save */
.badge { display: inline-block; margin-left: 6dp; padding: 0 5dp; height: 16dp; line-height: 16dp; border-radius: 8dp;
         background-color: $accent; color: $onAccent; font-size: $fontCaption; font-weight: $weightStrong; }
/* a row of action buttons under a list (IM, Profile, Teleport ...) */
.actions { display: flex; flex-direction: row; flex-wrap: wrap; flex: 0 0 auto; gap: 4dp; padding-right: 16dp; }
.actions .btn { border: 1dp $border; }
.actions .btn.off { opacity: 0.45; cursor: default; }
.actions .btn.off:hover { background-color: transparent; }
/* a context menu (right-click, or the more button): .opt rows in a popover at the pointer */
.menu { position: absolute; z-index: 10; min-width: 180dp; }
.menu .opt.off { opacity: 0.45; cursor: default; }
/* where a list is in its length: a thin bar at the right of its viewport */
.vbar { position: absolute; right: 0; top: 0; bottom: 0; width: 4dp; }
.vthumb { position: absolute; right: 0; width: 4dp; border-radius: 2dp; background-color: $borderStrong; }
/* RmlUi otherwise omits the scissor when bottom-anchored content overflows upward:
   negative overflow does not increase scroll height. Always clip draw AND hit-test. */
.viewport { position: relative; flex: 1 1 0; min-height: 0; overflow: hidden; clip: always; } /* square: a rectangular scissor, no mask */
/* Native overflow widgets need an explicit cross-axis size. Without one,
   RmlUi's auto-width vertical scrollbar consumes the entire popup client width
   as soon as a long list overflows: inputs and names collapse to zero width. */
scrollbarvertical { width: 12dp; background-color: $field; }
scrollbarhorizontal { height: 12dp; background-color: $field; }
scrollbarvertical slidertrack { width: 12dp; }
scrollbarhorizontal slidertrack { height: 12dp; }
scrollbarvertical sliderbar { width: 6dp; min-height: 20dp; margin: 0 3dp; background-color: $muted; border-radius: 3dp; }
scrollbarhorizontal sliderbar { height: 6dp; min-width: 20dp; margin: 3dp 0; background-color: $muted; border-radius: 3dp; }
scrollbarvertical sliderbar:hover, scrollbarhorizontal sliderbar:hover { background-color: $text; }
scrollbarvertical sliderarrowdec, scrollbarvertical sliderarrowinc { height: 0; }
scrollbarhorizontal sliderarrowdec, scrollbarhorizontal sliderarrowinc { width: 0; }
.vrow { position: absolute; left: 0; right: 0; height: 22dp; line-height: 22dp; padding: 0 8dp; white-space: nowrap; border-radius: $radius;
        overflow: hidden; cursor: pointer; display: flex; flex-direction: row; align-items: center; gap: 6dp; }
.vrow:hover { background-color: $hover; }
.vrow.selected { background-color: $selected; }
.vrow .label { flex: 1 1 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.vrow .path { color: $muted; font-size: $fontCaption; white-space: nowrap; }
.vrow .ico { width: 16dp; height: 16dp; flex: 0 0 16dp; }
.vrow .twist { width: 12dp; flex: 0 0 12dp; }
.vrow .twist .chev { margin: 0 0 0 2dp; }
.dot { width: 8dp; height: 8dp; border-radius: 4dp; background-color: $chip; flex: 0 0 8dp; }
.dot.on { background-color: $ok; }
.messages { flex: 1 1 0; display: flex; flex-direction: column; justify-content: flex-end; overflow: hidden; }
.msg { padding: 2dp 4dp; }
.msg .text { white-space: pre-wrap; }
.chatlink { color: $accentText; text-decoration: underline; cursor: pointer; }
.chatlink .chatquery { color: $muted; } /* a web link's query, greyed after its label (classic) */
/* an emoji in a chat line: the emoji font's colour glyph, as classic's emoji segments (Inter's own hearts are plain) */
.chatemo { font-family: Twitter Color Emoji; }
.chaticon { display: inline-block; width: 14dp; height: 14dp; vertical-align: middle; margin: -2dp 2dp 0 0; } /* a classic <icon> tag (maturity) */
.msg .from { font-weight: $weightStrong; } /* in the line's colour (chat colour settings), never the accent */
.msg .time { color: $muted; font-size: $fontCaption; }

.ic-hamburger, .ic-pin { width: 18dp; height: 18dp; flex: 0 0 18dp; }
.ic-hamburger .a, .ic-hamburger .b, .ic-hamburger .c { position: absolute; left: 3dp; width: 12dp; height: 2dp; background-color: $text; }
.ic-hamburger .a { top: 4dp; } .ic-hamburger .b { top: 8dp; } .ic-hamburger .c { top: 12dp; }
.ic-pin .a { position: absolute; left: 5dp; top: 2dp; width: 8dp; height: 7dp; border: 1.5dp $text; }
.ic-pin .b { position: absolute; left: 3dp; top: 9dp; width: 12dp; border-top: 1.5dp $text; }
.ic-pin .c { position: absolute; left: 8dp; top: 10dp; height: 6dp; border-left: 1.5dp $text; }
/* ---- the status bar and its menus (ssnewuistatus.cpp, ssnewuimenus.cpp) ---- */
/* state text: good / warning / bad (frame rate, ping, packet loss); with frames generated the shown rate
   takes the rendered rate's band (ssnewuistatuslevels.h) */
.good { color: $good; } .warn { color: $warn; } .bad { color: $bad; }
.best { color: $best; } /* the frame rate's top band: blue, its own token, not the purple accent (the maintainer's round-3 call) */
/* the status bar: the viewer's state in a small floating bar (top right), each part a segment */
.stats { display: inline-block; box-sizing: border-box; height: $barH; padding: 2dp; white-space: nowrap; text-align: left; }
.st { display: inline-block; vertical-align: top; height: $controlH; line-height: $controlH; padding: 0 4dp; border-radius: $radiusControlPill; cursor: pointer;
      white-space: nowrap; }
.st:hover { background-color: $hover; }
.st:active { background-color: $pressed; }
.st.on { background-color: $selected; }
.st.off { opacity: 0.45; }
.st.info { cursor: default; } .st.info:hover { background-color: transparent; }
/* board 1: the icons are muted 14 dp line drawings in a 22 dp control, the rate's number is semibold,
   its unit and the clock are caption size and muted, the balance is body text with a chevron */
.st .v { font-weight: $weightStrong; }
.st .u { font-size: $fontCaption; color: $muted; margin-left: 2dp; }
.st .u + .v { margin-left: 6dp; }
.st .sic { display: inline-block; vertical-align: middle; width: 14dp; height: 14dp; image-color: $muted; }
.st:hover .sic { image-color: $text; }
.st .sic + .sic, .st .sic + .v, .st .v + .sic { margin-left: 5dp; }
.st .sic.warn { image-color: $warn; } .st .sic.bad { image-color: $bad; }
.st.clock { padding: 0 4dp 0 6dp; font-size: $fontCaption; color: $muted; }
/* the L$ chip (board 1): the balance written against its number, in body text, with a chevron */
.st.bal { height: $chipH; line-height: $chipH; margin: 1dp 2dp 0 0; padding: 0 8dp; border-radius: $radiusChip; background-color: $chip; }
.st.bal:hover { background-color: $pressed; }
.st.bal.on { background-color: $selected; }
/* the bell (board 2): tinted while cards wait, its icon in the text colour and their number semibold */
.st.bell { padding: 0 7dp; margin-right: 2dp; }
.st.bell .sic { image-color: $text; }
.st.bell .sic + .v { margin-left: 4dp; }
.st .chev.down { margin: -3dp 0 0 6dp; width: 5dp; height: 5dp; border-left-width: 1dp; border-top-width: 1dp; }
/* a menu of rows (the status bar's menus): a mark column, the label, its keys, a chevron to a submenu */
.scrim.clear { background-color: transparent; }
/* a menu: rows 6 dp inside its 14 dp corners, so their corners are 8 (concentric), one row high */
.menu { padding: 6dp; }
.menu .mhead { display: flex; flex-direction: row; align-items: center; height: 26dp; padding: 0 4dp 4dp 4dp; }
.menu .mhead .title { flex: 1 1 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.menu .opt { box-sizing: border-box; min-height: $rowH; padding: 4dp 8dp; border-radius: $radiusMenuRow; }
.menu .sep { margin: 4dp 0; }
.opt.off { opacity: 0.45; }
/* an action that destroys (Block, Remove friend, Delete, Reset the layout ...): the bad colour on its
   label (rule 6.5); Report destroys nothing and stays in the text colour */
.opt.bad, .btn.bad { color: $bad; }
.opt .mk { width: 20dp; flex: 0 0 20dp; }
/* a 22 dp control 3 dp inside a 28 dp bar (its 14 dp pill): corners 11, concentric (rule 5.4); a
   20 dp chip there is 4 dp in, its own pill (10) */
.bar .btn, .bar .cbtn, .stats .st { border-radius: $radiusInBar; }
/* a check box: a toggle's state (menus, command surface) */
.ckb { position: relative; width: 12dp; height: 12dp; box-sizing: border-box; border: 1.5dp $borderStrong; border-radius: 3dp; }
.ckb.on { background-color: $accent; border-color: $accent; }
.ckb .t { position: absolute; left: 3.5dp; top: 0.5dp; width: 3.5dp; height: 7dp; border-right: 1.5dp $onAccent; border-bottom: 1.5dp $onAccent;
          transform: rotate(45deg); visibility: hidden; }
.ckb.on .t { visibility: visible; }
/* ---- the place field (task 22; board 1c, decision 1.1) ---------------------------------------------
   The chip as a field where it stands: 22 dp, its pill's shape (radius 11), the accent border while it
   types, the place mark 12 dp; the name selected on open. Its list: the popover under the left pill,
   headings (caption, muted, at the bottom of a 28 dp row), 28 dp rows with a 14 dp line icon, the
   matched letters semibold (never accent: rule 5.5), where each lives at the end in a muted caption;
   the chosen row $selected and semibold; the footer's keys under a line. */
.pfield { display: flex; flex-direction: row; align-items: center; box-sizing: border-box; height: $controlH; padding: 0 8dp;
          border-radius: $radiusControlPill; background-color: $field; border: 1dp $accent; color: $text; white-space: nowrap; }
.pfield .tic { width: 12dp; height: 12dp; flex: 0 0 12dp; margin-right: 6dp; image-color: $muted; }
.pfield input.bare { flex: 1 1 0; width: auto; min-width: 0; height: 20dp; line-height: 20dp; }
.pfield input.bare selection { background-color: $textSelection; color: $text; }
.plist { padding: 6dp; border-radius: $radiusPopover; }
.plist .psec { display: flex; flex-direction: row; align-items: flex-end; box-sizing: border-box; height: $rowH; padding: 0 8dp 4dp 8dp;
               font-size: $fontCaption; color: $muted; white-space: nowrap; }
.prow { display: flex; flex-direction: row; align-items: center; box-sizing: border-box; height: 28dp; padding: 0 8dp;
        border-radius: $radiusMenuRow; white-space: nowrap; cursor: pointer; }
.prow:hover { background-color: $hover; }
.prow.selected { background-color: $selected; }
.prow.selected .plabel { font-weight: $weightStrong; }
.prow .pic { width: 14dp; height: 14dp; flex: 0 0 14dp; margin-right: 8dp; image-color: $muted; }
.prow .plabel { flex: 1 1 0; min-width: 0; overflow: hidden; text-overflow: ellipsis; color: $text; }
.prow .hit { font-weight: $weightStrong; }
.prow .ppath { flex: 0 0 auto; margin-left: 8dp; font-size: $fontCaption; color: $muted; font-weight: normal; }
.plist .pfoot { display: flex; flex-direction: row; align-items: center; box-sizing: border-box; height: $rowH; padding: 4dp 8dp 0 8dp;
                margin-top: 4dp; border-top: 1dp $border; font-size: $fontCaption; color: $muted; white-space: nowrap; }
.plist .pfoot .pk { display: flex; flex-direction: row; align-items: center; margin-right: 12dp; }
.plist .pfoot .hk { height: 16dp; line-height: 14dp; padding: 0 4dp; border-color: $borderStrong; border-radius: $radiusControl;
                    font-size: $fontCaption; color: $muted; }
.plist .pfoot .hk + .hk { margin-left: 4dp; }
.plist .pfoot .ht { margin-left: 4dp; }
.placegroup .pi.fav .tic { image-color: $text; } /* the star filled: this place is a favourite */
)rcss";

// The drawn icons' parts: <ic name="x"/> -> <span class="ic ic-x"><div class="a"></div>...</span>.
struct IconParts
{
    const char* name;
    const char* parts[5];
};
const IconParts kIcons[] = {
    { "hamburger", { "a", "b", "c" } },
    { "pin", { "a", "b", "c" } },
    { "x", { "a", "b" } },
    { "dl", { "stem", "head", "base" } },
    { "box", { "lid", "body" } },
    { "person", { "head", "shoulders" } },
    { "mail", { "frame", "v1", "v2" } },
    { "win", { "frame", "band" } },
    { "dock", { "frame", "side" } },
    { "mouse", { "body", "bl", "br", "seam" } },
    { "shut", {} },
    { "sl", { "l1", "l2", "d1", "d2" } },
    { "more", { "a", "b", "c" } },
    { "find", { "ring", "stem" } },
    { "min", { "a" } },
    { "warn", { "a", "b", "c", "d", "e" } },
    { "check", { "a" } },
};

// The window frame's templates (ssnewuiwindow.h): the framework handles their parts by id. <wgrip/> is the floating grip and,
// docked (task 17b), the free edges' bands, the grip at the free corner and the collapse grip on the
// inner edge (shown by the window's state classes, ssnewuiwindow.cpp apply()).
const std::pair<const char*, const char*> kFrameTemplates[] = {
    { "<whead/>", "<div id=\"whead\" class=\"whead\"><div class=\"wtitle\"><div class=\"wtic\"></div><span class=\"wtt\">{{title}}</span>"
                  "<span class=\"wstatus\" data-if=\"wstatus != ''\">{{wstatus}}</span></div><div id=\"wdtabs\" class=\"wdtabs\"></div>"
                  "<div id=\"wwhere\" class=\"wbtn\"><ic name=\"more\"/></div><div id=\"wclose\" class=\"wbtn\"><ic name=\"x\"/></div></div>" },
    { "<wgrip/>", "<div id=\"wgrip\" class=\"wgrip\"><div class=\"a\"></div><div class=\"b\"></div></div>"
                  "<div id=\"wedge-l\" class=\"wedge we-l\"></div><div id=\"wedge-r\" class=\"wedge we-r\"></div>"
                  "<div id=\"wedge-t\" class=\"wedge we-t\"></div><div id=\"wedge-b\" class=\"wedge we-b\"></div>"
                  "<div id=\"wfold\" class=\"wfold\" title=\"Collapse\"><div class=\"wfoldpill\"></div></div>" },
    // decision 26: a question asked in the window (SSNewUIWindow::ask; loadDocument puts it first in the model's
    // element): the dimmed body and the card, its answers at the right as ssdialog::plan lays them out
    { "<wdlg/>", "<div id=\"wdlg\" class=\"wdlg\" data-if=\"wdlgOn\"><div id=\"wdlgcard\" class=\"card\">"
                 "<div class=\"t\">{{wdlgTitle}}</div><div class=\"m\" data-if=\"wdlgMsg != ''\">{{wdlgMsg}}</div>"
                 "<div class=\"acts\"><div class=\"spacer\"></div><div class=\"nbtn\" data-for=\"b : wdlgButtons\" data-class-accent=\"b.primary\" "
                 "data-class-bad=\"b.bad\" data-class-selected=\"b.index == wdlgHot\" data-event-click=\"wdlg(b.index)\">{{b.label}}</div></div></div></div>" },
    // decision 26: a window's context menu (SSNewUIWindow::showMenu), at its place in the window
    { "<wmenu/>", "<div id=\"wmenu\" data-if=\"wmenuOn\"><div class=\"menu popover wmenu\" data-for=\"l : wmenuLevels\" "
                  "data-style-left=\"l.x + 'dp'\" data-style-top=\"l.y + 'dp'\" data-style-width=\"l.w + 'dp'\" data-style-min-width=\"l.w + 'dp'\" "
                  "data-style-max-height=\"(l.h + 4) + 'dp'\"><div data-for=\"r : l.rows\"><div class=\"sep\" data-if=\"r.sep\"></div>"
                  "<div class=\"opt\" data-class-off=\"r.off\" data-class-bad=\"r.bad\" data-class-noted=\"r.note != ''\" data-class-selected=\"it_index == l.hot || it_index == l.open\" "
                  "data-event-click=\"wmenu(l.depth, it_index)\" data-event-mouseover=\"wmenuhover(l.depth, it_index)\">"
                  "<span class=\"tick\" data-if=\"l.checks\"><span data-if=\"r.check &amp;&amp; r.on\"><ic name=\"check\"/></span></span>"
                  "<span class=\"mic\" data-if=\"r.icon != ''\"><div data-attr-class=\"r.icon\"></div></span>"
                  "<div class=\"label\">{{r.label}}</div><span class=\"mu\" data-if=\"r.note != ''\">{{r.note}}</span>"
                  "<span class=\"hk\" data-if=\"r.keys != ''\">{{r.keys}}</span>"
                  "<span class=\"wsub\" data-if=\"r.branch\"><span class=\"chev right\"></span></span></div></div></div></div>" },
};

void replaceAll(std::string& s, const std::string& from, const std::string& to)
{
    for (size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size()))
        s.replace(at, from.size(), to);
}

void replaceTokens(std::string& s, const SSNewUIKit::Tokens& tokens)
{
    // Longest names first, so "$borderStrong" is not cut by "$border".
    SSNewUIKit::Tokens sorted = tokens;
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first.size() > b.first.size(); });
    for (const auto& [name, value] : sorted)
        replaceAll(s, "$" + name, value);
}
} // namespace

SSNewUIKit::Tokens SSNewUIKit::tokens(Theme theme, bool glass)
{
    // The boards' values (doc/design/mockups.html, the kit's .k tokens; decision 11). Surfaces are
    // mostly opaque: the bar 92 %, raised surfaces 94 %, with a 12 dp blur behind every glass surface
    // where the target runs it (.glass, rule 10.2). The tables with and without the blur differ only
    // in $blur: the blur is decoration, never backing (rule 10.3). Borders are the line laid over its
    // surface, a solid tint: a see-through border showed the world (HDR, bright) as a rim round every
    // surface.
    // Text on a surface has no outline (it only roughens small text, camera mode #1572); text with no
    // surface under it sits on a scrim and takes .onworld ($textOutline).
    Tokens t;
    if (theme == Theme::Light)
        t = { { "surface", "#f5f6f8eb" }, { "raised", "#fffffff0" }, { "bar", "#f5f6f8eb" }, { "border", "#d9dce1" },
              { "borderStrong", "#c3c7ce" }, { "text", "#1b1d22" }, { "muted", "#4c535d" },
              // Slipstream's colours (decision 18): the accent is the skin's deep purple, a selection the accent at 12 %
              { "accent", "#6e48a8" }, { "accentText", "#6e48a8" },
              { "onAccent", "#ffffff" }, { "hover", "#0000000d" }, { "pressed", "#00000017" }, { "selected", "#6e48a81f" }, { "selectedSoft", "#6e48a812" },
              { "field", "#ffffff" }, { "chip", "#0000000d" }, { "scrim", "#00000026" },
              // a solid, 6-digit surface colour for gradient discs ("$disc00": the same with alpha 0)
              { "disc", "#ffffff" },
              // a switch (decision 11, 2026-11-29): the off track a muted grey, the knob white
              { "switchOff", "#9aa1ab" }, { "knob", "#ffffff" },
              // solid surfaces (what sits in a window: its rail, its menus)
              { "solid", "#f5f6f8ff" }, { "base", "#f5f6f8" }, { "solidRaised", "#ffffffff" },
              // state text (status bar): good / warning / bad; in level / online
              { "good", "#176b30" }, { "warn", "#7a4f00" }, { "bad", "#a4231b" }, { "ok", "#1f9d55" },
              // a friend's name where people are listed (rule 6.5): the skin's deep blue, 8.0:1 on the raised surface
              { "friend", "#2b4877" },
              // the frame rate's top band, a setting's cheapest cost: the kit's previous blue (not the accent)
              { "best", "#1858b8" },
              // an object's name (script dialogs, object lines): the boards' amber, a step darker (#9a5a00 is 4.2:1 on a
              // light surface over a black world; this is 4.7:1)
              { "object", "#8f5400" },
              // a panel's snap preview where it will dock (board 6's .snapprev; task 17a)
              { "dockFill", "#6e48a82e" },
              // an emote in the chat log (decision 6.7: green italic, no classic setting); the initials on a picture's disc
              { "chatEmote", "#1e7a36" }, { "onDisc", "#ffffff" },
              // a message to you in the stream (decision 6.4): violet, the one hue no other meaning holds
              // (accent purple: links, focus, selection; blue: friends; amber: objects; green: emotes, good).
              // Its violet sits near the accent's purple: a line to you is told apart by its own surface and tag.
              // The line is the bar with 10 % violet laid in (solid, as the bar is); its name and tag
              // 7.0:1 on it (5.8:1 on its tag), the text 13.6:1
              { "imLine", "#e8e5f5eb" }, { "imEdge", "#c9c0ec" }, { "imTag", "#5b3cc41f" }, { "imText", "#4f32b3" } };
    else if (theme == Theme::MochiLight)
        // Mochi Light: warm rice-paper surfaces (#faf6f2 / #fffdfa), roasted-ink text (#262024), sakura-berry accent (#b84b6e).
        t = { { "surface", "#faf6f2eb" }, { "raised", "#fffdfaf0" }, { "bar", "#faf6f2eb" }, { "border", "#e3dad4" },
              { "borderStrong", "#cdc1ba" }, { "text", "#262024" }, { "muted", "#63585f" },
              { "accent", "#b84b6e" }, { "accentText", "#a63d60" },
              { "onAccent", "#ffffff" }, { "hover", "#2620240d" }, { "pressed", "#26202418" }, { "selected", "#b84b6e1f" }, { "selectedSoft", "#b84b6e12" },
              { "field", "#ffffff" }, { "chip", "#2620240d" }, { "scrim", "#1c151826" },
              { "disc", "#fffdfa" },
              { "switchOff", "#afa4aa" }, { "knob", "#ffffff" },
              { "solid", "#faf6f2ff" }, { "base", "#faf6f2" }, { "solidRaised", "#fffdfaff" },
              { "good", "#246b42" }, { "warn", "#8a5400" }, { "bad", "#b02a2a" }, { "ok", "#2a8a52" },
              { "friend", "#2e548a" },
              { "best", "#1d61b8" },
              { "object", "#8f5100" },
              { "dockFill", "#b84b6e2e" },
              { "chatEmote", "#267346" }, { "onDisc", "#ffffff" },
              { "imLine", "#f5e8edeb" }, { "imEdge", "#dfc2cd" }, { "imTag", "#b84b6e1c" }, { "imText", "#8c3050" } };
    else if (theme == Theme::MochiDark)
        // Mochi Dark: warm charcoal surfaces (#181519 / #211d23), cream text (#f2ecee), sakura-mochi accent (#e08aa4).
        t = { { "surface", "#181519eb" }, { "raised", "#211d23f0" }, { "bar", "#181519eb" }, { "border", "#342e38" },
              { "borderStrong", "#4a4250" }, { "text", "#f2ecee" }, { "muted", "#b5aab2" }, { "accent", "#e08aa4" }, { "accentText", "#e89cb3" },
              { "onAccent", "#181519" }, { "hover", "#ffffff0f" }, { "pressed", "#ffffff1a" }, { "selected", "#e08aa42e" }, { "selectedSoft", "#e08aa41a" },
              { "field", "#0e0c1066" }, { "chip", "#ffffff12" }, { "scrim", "#00000059" },
              { "disc", "#211d23" }, { "solid", "#181519ff" }, { "base", "#181519" }, { "solidRaised", "#211d23ff" },
              { "switchOff", "#615866" }, { "knob", "#f2ecee" },
              { "good", "#7ed49b" }, { "warn", "#f2c66d" }, { "bad", "#f08080" }, { "ok", "#7ed49b" },
              { "friend", "#a8c5f0" },
              { "best", "#7cb9f5" },
              { "object", "#eab574" },
              { "dockFill", "#e08aa44d" },
              { "chatEmote", "#8cd9a4" }, { "onDisc", "#ffffff" },
              { "imLine", "#2d222ceb" }, { "imEdge", "#5a4056" }, { "imTag", "#e89cb326" }, { "imText", "#f0b8ca" } };
    else
        // Slipstream's colours (decision 18): the surfaces are the logo's ink (#10151e), the accent its purple
        // (ink on it 5.5:1), a selection the accent at 18 %. Accent text (links) is the purple a step lighter:
        // the logo's purple is 4.2:1 on the raised surface over a white world, this 4.9:1.
        t = { { "surface", "#10151eeb" }, { "raised", "#19202df0" }, { "bar", "#10151eeb" }, { "border", "#2a3242" },
              { "borderStrong", "#3b4558" }, { "text", "#e8eaed" }, { "muted", "#aab0b8" }, { "accent", "#a579d6" }, { "accentText", "#af89db" },
              { "onAccent", "#10151e" }, { "hover", "#ffffff0f" }, { "pressed", "#ffffff1a" }, { "selected", "#a579d62e" }, { "selectedSoft", "#a579d61a" },
              { "field", "#00000040" }, { "chip", "#ffffff10" }, { "scrim", "#00000059" },
              { "disc", "#19202d" }, { "solid", "#10151eff" }, { "base", "#10151e" }, { "solidRaised", "#19202dff" },
              // a switch (decision 11, 2026-11-29): the off track a muted grey, the knob the text colour
              { "switchOff", "#5c6474" }, { "knob", "#e8eaed" },
              { "good", "#3ddc84" }, { "warn", "#ffc857" }, { "bad", "#ff8a80" }, { "ok", "#3ddc84" },
              // the logo's blue, 8.4:1 on the raised surface
              { "friend", "#99baea" },
              { "best", "#6aafff" },
              { "object", "#f2b25c" },
              { "dockFill", "#a579d64d" },
              { "chatEmote", "#7dd98f" }, { "onDisc", "#ffffff" },
              // 16 % violet in the bar; the name 8.0:1 on it (5.9:1 on its tag), the text 12.2:1
              { "imLine", "#28263feb" }, { "imEdge", "#4a4170" }, { "imTag", "#b9a6ff26" }, { "imText", "#c4b5ff" } };
    const bool light = isLightTheme(theme);
    const char* selColor = theme == Theme::MochiLight ? "#b84b6e42"
                         : theme == Theme::MochiDark  ? "#e08aa478"
                         : theme == Theme::Light      ? "#6e48a84d"
                                                      : "#a579d680";
    // Selected text in a field (the place field opens with the name selected; task 22, board 1c's .selt).
    t.push_back({ "textSelection", selColor });
    // The blur behind a glass surface (.glass documents only); none where the target does not run it.
    t.push_back({ "blur", glass ? "blur(" + std::to_string(sskit::kBlurDp) + "dp)" : std::string("none") });
    t.push_back({ "textEffect", "none" });
    t.push_back({ "textOutline", "outline(1px #000000a0)" });
    // An error is the theme's bad colour: #ff8a80 on a light card is 2.3:1 as text (the camera chat line's error) and, as a fill
    // under $onAccent's white (Video Studio's record button), the same; the light theme's own red (board 13) is 7:1 both ways.
    t.push_back({ "error", theme == Theme::MochiLight ? "#b02a2a" : theme == Theme::MochiDark ? "#f08080" : light ? "#a4231b" : "#ff8a80" });
    // The viewfinder draws on the world, in white whatever the theme.
    t.push_back({ "finderMask", "#00000080" });
    t.push_back({ "finderLine", "#ffffff59" });
    t.push_back({ "finderStrong", "#ffffffe6" });
    t.push_back({ "finderDot", "#ffffffcc" });
    t.push_back({ "finderClear", "#ffffff00" });
    t.push_back({ "finderHole", "#00000060" });
    t.push_back({ "finderCorner", "#ffffffb0" });
    t.push_back({ "finderEdge", "#00000059" });
    t.push_back({ "flash", "#ffffff" });
    // The review card's histogram well: a dark tint on a dark card, a light one on a white card (board 13: the muted bars keep 6:1).
    t.push_back({ "histogram", light ? "#00000014" : "#00000040" });
    // Radii, heights and type (ssnewuikitvalues.h).
    const auto dp = [](int v) { return std::to_string(v) + "dp"; };
    t.push_back({ "radius", dp(sskit::kRadiusControl) });
    t.push_back({ "radiusControl", dp(sskit::kRadiusControl) });
    t.push_back({ "radiusChip", dp(sskit::kRadiusChip) });
    t.push_back({ "radiusControlPill", dp(sskit::kRadiusControlPill) });
    t.push_back({ "radiusPill", dp(sskit::kRadiusPill) });
    t.push_back({ "radiusPanel", dp(sskit::kRadiusPanel) });
    t.push_back({ "radiusPopover", dp(sskit::kRadiusPopover) });
    t.push_back({ "radiusInBar", dp(sskit::kRadiusInBar) });
    t.push_back({ "radiusMenuRow", dp(sskit::kRadiusMenuRow) });
    t.push_back({ "radiusSegment", dp(sskit::kRadiusSegment) });
    t.push_back({ "radiusInField", dp(sskit::kRadiusInField) });
    t.push_back({ "radiusCamera", dp(sskit::kRadiusCamera) });
    t.push_back({ "fontCaption", dp(sskit::kFontCaption) });
    t.push_back({ "fontBody", dp(sskit::kFontBody) });
    t.push_back({ "fontTitle", dp(sskit::kFontTitle) });
    t.push_back({ "fontDisplay", dp(sskit::kFontDisplay) });
    t.push_back({ "weightStrong", std::to_string(sskit::kWeightStrong) });
    t.push_back({ "barH", dp(sskit::kBarDp) });
    t.push_back({ "chipH", dp(sskit::kChipDp) });
    t.push_back({ "controlH", dp(sskit::kControlDp) });
    t.push_back({ "rowH", dp(sskit::kRowDp) });
    t.push_back({ "denseRowH", dp(sskit::kDenseRowDp) });
    t.push_back({ "tabH", dp(sskit::kTabDp) });
    return t;
}

std::string SSNewUIKit::chatColor(std::array<float, 4> rgba, Theme theme)
{
    const bool light = isLightTheme(theme);
    for (size_t channel = 0; channel < rgba.size(); ++channel)
        rgba[channel] = std::isfinite(rgba[channel]) ? std::clamp(rgba[channel], 0.f, 1.f) :
            channel == 3 ? 1.f : light ? .1f : .9f;
    const auto luminance = [](const std::array<float, 4>& c)
    {
        const auto linear = [](float value)
            { return value <= .04045f ? value / 12.92f : std::pow((value + .055f) / 1.055f, 2.4f); };
        return .2126f * linear(c[0]) + .7152f * linear(c[1]) + .0722f * linear(c[2]);
    };
    // 4.5:1 on the kit's 92 % surface over a dark world (the light surface over black: ~0.75; the dark one: ~0.006).
    // Light theme: too bright a colour is darkened to 0.125, its hue kept. Dark theme: too dark a colour (a custom chat
    // colour) is lightened toward white to 0.25 (4.5:1 up to a mid-grey world behind the surface).
    if (light && luminance(rgba) > .125f)
    {
        float lower = 0.f, upper = 1.f;
        for (int step = 0; step < 12; ++step)
        {
            const float middle = (lower + upper) * .5f;
            const std::array<float, 4> c = { rgba[0] * middle, rgba[1] * middle, rgba[2] * middle, rgba[3] };
            (luminance(c) > .125f ? upper : lower) = middle;
        }
        for (size_t channel = 0; channel < 3; ++channel) rgba[channel] *= lower;
    }
    else if (!light && luminance(rgba) < .25f)
    {
        const auto toward = [&](float t)
        {
            return std::array<float, 4>{ rgba[0] + (1.f - rgba[0]) * t, rgba[1] + (1.f - rgba[1]) * t, rgba[2] + (1.f - rgba[2]) * t, rgba[3] };
        };
        float lower = 0.f, upper = 1.f;
        for (int step = 0; step < 12; ++step)
        {
            const float middle = (lower + upper) * .5f;
            (luminance(toward(middle)) < .25f ? lower : upper) = middle;
        }
        rgba = toward(upper);
    }
    char result[10];
    std::snprintf(result, sizeof(result), "#%02x%02x%02x%02x", unsigned(std::lround(rgba[0] * 255.f)),
        unsigned(std::lround(rgba[1] * 255.f)), unsigned(std::lround(rgba[2] * 255.f)), unsigned(std::lround(rgba[3] * 255.f)));
    return result;
}

std::string SSNewUIKit::stylesheet(const Tokens& tokens)
{
    std::string s = kKit;
    replaceTokens(s, tokens);
    return s;
}

std::string SSNewUIKit::expandTemplates(const std::string& source)
{
    // The window frame's parts first (they contain icons).
    std::string rml = source;
    // <whead>tools</whead>: the same header with a window's own tools in its row, after the title (Settings' search and
    // Changed), built from <whead/> so the two never drift; hidden while the header holds dock tabs or is folded
    if (rml.find("<whead>") != std::string::npos)
    {
        const std::string head  = kFrameTemplates[0].second;
        const size_t      tabs  = head.find("<div id=\"wdtabs\"");
        std::string       open  = head.substr(0, tabs);
        replaceAll(open, "class=\"whead\"", "class=\"whead slotted\"");
        replaceAll(rml, "<whead>", open + "<div class=\"wslot\">");
        replaceAll(rml, "</whead>", "</div>" + head.substr(tabs));
    }
    for (const auto& [from, to] : kFrameTemplates)
        replaceAll(rml, from, to);
    // <ic name="x" [attributes]/>: the attributes stay on the icon's span; a class is added to it.
    std::string out;
    out.reserve(rml.size() + rml.size() / 4);
    size_t from = 0;
    for (size_t at = rml.find("<ic "); at != std::string::npos; at = rml.find("<ic ", from))
    {
        const size_t end = rml.find("/>", at);
        if (end == std::string::npos)
            break;
        out.append(rml, from, at - from);
        std::string attrs = rml.substr(at + 4, end - at - 4);
        std::string name, cls;
        auto take = [&attrs](const char* key, std::string& value)
        {
            const std::string k = std::string(key) + "=\"";
            const size_t      a = attrs.find(k);
            if (a == std::string::npos || (a > 0 && attrs[a - 1] != ' '))
                return;
            const size_t b = attrs.find('"', a + k.size());
            if (b == std::string::npos)
                return;
            value = attrs.substr(a + k.size(), b - a - k.size());
            attrs.erase(a, b + 1 - a);
        };
        take("name", name);
        take("class", cls);
        const IconParts* icon = nullptr;
        for (const IconParts& i : kIcons)
            if (name == i.name)
                icon = &i;
        if (!icon)
        {
            // Unknown: left as written, so the mistake shows (and the newui-kit check names it).
            out.append(rml, at, end + 2 - at);
            from = end + 2;
            continue;
        }
        while (!attrs.empty() && attrs.back() == ' ')
            attrs.pop_back();
        while (!attrs.empty() && attrs.front() == ' ')
            attrs.erase(0, 1);
        out += "<span class=\"ic ic-" + name + (cls.empty() ? "" : " " + cls) + "\"" + (attrs.empty() ? "" : " " + attrs) + ">";
        for (const char* part : icon->parts)
            if (part)
                out += std::string("<div class=\"") + part + "\"></div>";
        out += "</span>";
        from = end + 2;
    }
    out.append(rml, from, std::string::npos);
    return out;
}

std::string SSNewUIKit::themed(const char* rml, const Tokens& tokens)
{
    std::string s = expandTemplates(rml);
    const size_t head = s.find("<head>");
    if (head != std::string::npos)
        s.insert(head + 6, "<style>" + stylesheet(tokens) + "</style>");
    replaceTokens(s, tokens);
    return s;
}

std::string SSNewUIKit::escapeText(const std::string& text)
{
    std::string out; out.reserve(text.size());
    for (char c : text)
        switch (c)
        {
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '&': out += "&amp;"; break;
            case '"': out += "&quot;"; break;
            case '{': out += "&#123;"; break;
            case '}': out += "&#125;"; break;
            default: out += c; break;
        }
    return out;
}
