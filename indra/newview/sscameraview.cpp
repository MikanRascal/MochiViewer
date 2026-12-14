/**
 * @file sscameraview.cpp
 * @brief Camera mode's overlay on the new interface kit (see sscameraview.h).
 *
 * One document, data model "camera". Layout from sscamerabarlayout.h (dp = UI units), values and
 * actions from SSCameraModel; this file only presents them and forwards input.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"
#include "sscameraview.h"

#include "sscamerabarlayout.h"
#include "sscamerahelplayer.h"
#include "sscamerafinderlayout.h"
#include "sscamerafocusmark.h"
#include "sscameraexposure.h"
#include "sscamerainput.h"
#include "sscameramode.h"
#include "sscameramodel.h"
#include "sscamerachat.h"
#include "sschatfeed.h"
#include "sscamerapanelctl.h"
#include "sscamerapanels.h"
#include "ssnewuibarlayout.h" // ssbar::keycap: "Ctrl I" (board 11b)
#include "sscamerafilesize.h"
#include "sscamerapresets.h"
#include "sscamerarail.h"
#include "sscameralight.h"
#include "sscamerareview.h"
#include "llsnapshotavatars.h"
#include "slkeycommands.h"

#include "llagent.h"
#include "llavatarnamecache.h"
#include "llfile.h"
#include "llkeyboard.h"
#include "ssnewuiavatar.h"
#include "ssnewuichatfeed.h"     // #703 the chat lines (shared with the stream over the world)
#include "ssnewuichatfeeddocs.h"
#include "ssnewuichatsend.h"     // #703 the one send path (the Chat panel's too)
#include "llfloaterpreference.h"
#include "llfloaterreg.h"
#include "llagentui.h"
#include "llimview.h"
#include "llframetimer.h"
#include "ssrmluiatlas.h"
#include "vkgfx/ssrmluivk.h"
#include "ssnewui.h"
#include "ssnewuikit.h"
#include "ssnewuikitstyle.h" // chatColor
#include "ssnewuinotices.h" // #703 the cards held while camera mode shows (rule 9.5)
#include "llrender.h"
#include "llsnapshotmodel.h"
#include "lltrans.h"
#include "llui.h"
#include "llview.h"
#include "llviewercontrol.h"
#include "llviewerwindow.h"
#include "vkgfx/vk_ui_texture_host.h" // slUIMarkExternalLayer

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <RmlUi/Core/Input.h>
#include <algorithm>
#include <climits>
#include <cstdlib>
#include <iterator>
#include <new>
#include <string>
#include <vector>

namespace
{
// Layout only; every colour, radius and type size comes from the kit's tokens ($name).
const char* kCameraRml = R"rml(<rml><head><title>camera</title><style>
body { position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: none; }
/* the viewfinder: crop mask, grid, level, tilt knob, AF point (placed from C++ in dp) */
.mask { position: absolute; background-color: $finderMask; }
.gl { position: absolute; background-color: $finderLine; }
.gl.c { background-color: $finderStrong; }
#level { position: absolute; height: 2dp; }
#level .seg { position: absolute; top: -1dp; height: 2dp; background-color: $finderStrong; border-top: 1dp $finderEdge; border-bottom: 1dp $finderEdge; }
#level.ok .seg { background-color: $ok; }
/* the tilt (Dutch angle): an arc at the frame's right, -40..+40 degrees. The ring is a gradient (smooth
   edges) clipped to the arc by its band (clip: always -- RmlUi clips only overflowing layout otherwise,
   and absolutely placed children never overflow). Boxes along the arc take the drag and the wheel. */
#tiltband { position: absolute; overflow: hidden; clip: always; pointer-events: none; }
.thit { position: absolute; pointer-events: auto; cursor: pointer; }
#tiltring { position: absolute; pointer-events: none; }
.tdot { position: absolute; pointer-events: none; decorator: radial-gradient(circle closest-side, $finderDot 60%, $finderClear 100%); }
#tiltlabel { position: absolute; font-size: $fontCaption; white-space: nowrap; pointer-events: none; }
#tiltlabel .pill { display: inline-block; padding: 0 6dp; background-color: $bar; border-radius: $radius; }
#tiltknob { position: absolute; width: 18dp; height: 18dp; pointer-events: auto; cursor: pointer;
            decorator: radial-gradient(circle closest-side, $finderHole 62%, $finderStrong 72%, $finderStrong 86%, $finderClear 100%); }
#tiltknob.ok { decorator: radial-gradient(circle closest-side, $finderHole 62%, $ok 72%, $ok 86%, $ok00 100%); }
#tiltknob:hover { decorator: radial-gradient(circle closest-side, $finderHole 62%, $accent 72%, $accent 86%, $accent00 100%); }
#levelinfo { position: absolute; font-size: $fontCaption; white-space: nowrap; }
#levelinfo .pill { display: inline-block; padding: 0 6dp; background-color: $bar; border-radius: $radius; }
#af { position: absolute; width: 40dp; height: 40dp; box-sizing: border-box; border: 2dp $finderStrong; border-radius: $radius; }
#af .edge { position: absolute; left: -3dp; top: -3dp; right: -3dp; bottom: -3dp; border: 1dp $finderEdge; border-radius: $radius; }
#af.heavy .edge { left: -4dp; top: -4dp; right: -4dp; bottom: -4dp; }
#af.heavy { border-width: 3dp; } /* focus locked: heavier and "AF-L" (decision 9); the finder's tokens, never the accent (rules 5.5, 10.5) */
#af.off { opacity: 0.5; }        /* what is in focus is outside the frame: the box waits on its edge */
/* Controls: the strip above the bar and the chips top-right */
#stripwrap { position: absolute; left: 0; right: 0; bottom: 94dp; text-align: center; }
#strip { display: inline-block; padding: 4dp; background-color: $bar; border: 1dp $border; border-radius: $radiusPill;
         pointer-events: auto; white-space: nowrap; }
/* the boards' blur behind camera mode's own surfaces (the kit blurs its chips, popovers, panels,
   capsules and tip cards); all of them sample the one shared blur of the world */
.glass #strip, .glass #bar, .glass #readout { backdrop-filter: $blur; }
.glass #bar.away { backdrop-filter: none; }
/* Inside the frame's top-right corner mark (#c-tr, 24..46 dp from the edges), as the ? is inside the top-left
   one: at 24 dp the mark ran along the chips' edge and showed round the last chip's rounded corner. */
#chips { position: absolute; right: 36dp; top: 36dp; display: flex; flex-direction: row; gap: 8dp; }
#gridpop { top: 66dp; width: 250dp; pointer-events: auto; } /* left: under its chip (placeChipMenus); top: #chips 36 + .cbtn 22 + 8 */
#quick { width: 480dp; padding: 8dp; pointer-events: auto; }
#qgrid { display: flex; flex-direction: row; flex-wrap: wrap; gap: 6dp; }
#quick .keys { margin-top: 8dp; }
.cell.more { vertical-align: top; padding-top: 16dp; padding-bottom: 14dp; }
/* the bar out of the frame (board 27): only the shutter and the handle stay */
#handle { position: absolute; left: 50%; margin-left: -24dp; bottom: 8dp; } /* .handle */
#bar.away { background-color: transparent; border-color: transparent; pointer-events: none; }
#bar.away .bb { display: none; }
#bar.away #shutter { pointer-events: auto; }
#notice { position: absolute; left: 0; right: 0; top: 24dp; text-align: center; }
#noticepill .t { font-weight: $weightStrong; margin-right: 8dp; }
#readout { position: absolute; left: 50%; margin-left: -90dp; width: 180dp; bottom: 100dp; padding: 6dp 10dp; text-align: center;
           background-color: $bar; border: 1dp $border; border-radius: $radiusCamera; }
#readout .v { font-size: $fontDisplay; font-weight: $weightStrong; margin-left: 6dp; }
#readout .caption { margin-top: 2dp; }
#readout .ticks { display: flex; flex-direction: row; justify-content: space-between; align-items: flex-end; height: 12dp; margin: 4dp 10dp 0 10dp; }
#readout .tk { width: 2dp; height: 6dp; background-color: $muted; }
#readout .tk.major { height: 10dp; }
#readout .tk.on { height: 12dp; width: 3dp; background-color: $accent; }
/* the shutter alone (bar out of the frame) is a little larger */
#bar.away #shutter { transform: scale(1.25); }
/* the bar at the top edge */
.top #bar { bottom: auto; top: 28dp; }
.top #handle { bottom: auto; top: 8dp; }
.top #stripwrap { bottom: auto; top: 94dp; }
.top #hints { bottom: auto; top: 96dp; }
.top #hints.up { top: 162dp; }
.top .pop { bottom: auto; top: 100dp; }
.top #readout { bottom: auto; top: 100dp; }
.top #notice, .top #saved { top: auto; bottom: 28dp; }
.top #saved { height: auto; }
.top #toast { top: auto; bottom: 64dp; }
/* after the shot (board 29) */
/* level with the chips: the same top, one chip row high, the pill centred on it (board 11) */
#saved { position: absolute; left: 0; right: 0; top: 36dp; height: 22dp; display: flex; flex-direction: row; justify-content: center; align-items: center; }
#savedpill { pointer-events: auto; }
#savedpill .nrow { display: flex; flex-direction: row; align-items: flex-start; }
#savedpill .mk { width: 20dp; flex: 0 0 20dp; padding-top: 1dp; } /* two lines (decision 9.1): the name, then pixels and size */
#savedpill .l2 { font-size: $fontCaption; color: $muted; }
#savedpill .ov { color: $text; font-weight: $weightStrong; } /* over the limit: in words, semibold (rule 6.1) */
/* the session's shots: the thumbnails, and the card above them in the same panel (board 29) */
#review { left: 36dp; bottom: 36dp; padding: 8dp; pointer-events: auto; } /* inside the corner mark #c-bl, as #chips */
#review.open { width: 300dp; } /* the shot, the histogram and the rows: one width, centred */
#thumbs { display: flex; flex-direction: row; gap: 6dp; align-items: center; }
#review.open #thumbs { margin-top: 8dp; padding-top: 8dp; border-top: 1dp $border; }
.thumb { width: 64dp; height: 36dp; border-radius: 4dp; border: 2dp transparent; cursor: pointer; }
.thumb.sel { border-color: $accent; }
.tw { position: relative; }
.tw .wm { position: absolute; right: -4dp; top: -5dp; width: 16dp; height: 16dp; border-radius: 8dp; background-color: $raised; border: 1dp $border; }
.tw .wm .ic-warn { position: absolute; left: 1dp; top: 1.5dp; margin: 0; transform: scale(0.8); }
#card .over { display: flex; flex-direction: row; align-items: center; font-size: $fontCaption; font-weight: $weightStrong; }
#sizepop .warnrow .btn { width: 24dp; padding: 0; text-align: center; }
#sizepop .warnrow .v { width: 60dp; text-align: center; }
#sizepop .warnrow .grow { flex: 1 1 0; }
#thumbs .more { color: $muted; font-size: $fontCaption; padding: 0 4dp; }
#thumbs .allshots { margin-left: 8dp; white-space: nowrap; }
#card { position: relative; }
#card .shot { display: block; width: 300dp; border-radius: $radius; background-color: $chip; } /* (a placeholder while the preview loads) */
#hist { display: flex; flex-direction: row; align-items: flex-end; height: 36dp; margin: 6dp 0; background-color: $histogram; border-radius: 4dp; }
#hist .b { flex: 1 1 0; background-color: $muted; }
#card .meta { display: flex; flex-direction: row; }
#card .meta .t { flex: 1 1 0; font-weight: $weightStrong; }
#card .acts { display: flex; flex-direction: row; gap: 6dp; margin-top: 6dp; }
#card .acts .btn { border: 1dp $border; }
#card .acts .spacer { flex: 1 1 0; }
#cardmenu { right: 0; bottom: 34dp; width: 140dp; padding: 4dp; }
/* popovers, menus and cards draw above the rail and the strip */
/* ... and take the pointer: the body's pointer-events: none is inherited (RmlUi), so without this a press on one
   went through to the world and closed it */
.popover { z-index: 10; pointer-events: auto; }
/* popovers placed from C++ stay in the document (hidden), so they can be placed before they show */
.popover.toggled { display: none; } .popover.toggled.shown { display: block; }
#rail { z-index: 5; }
/* the Photo Studio rail */
/* Plain positioning, no flex: a scrolling flex child is sized to almost nothing by RmlUi. */
#rail { position: absolute; left: 0; top: 70dp; bottom: 100dp; width: 300dp; box-sizing: border-box; pointer-events: auto; }
#rail.right { left: auto; right: 0; }
.top #rail { top: 100dp; bottom: 56dp; } /* above the corner marks #c-bl / #c-br (24..46 dp up), not over them */
#rail .rhead { position: absolute; left: 8dp; right: 8dp; top: 6dp; height: 28dp; display: flex; flex-direction: row; align-items: center; }
#rail .rhead .title { flex: 1 1 0; }
#railbody { position: absolute; left: 8dp; right: 8dp; top: 40dp; bottom: 44dp; overflow-y: auto; }
#rail .studio { position: absolute; left: 8dp; right: 8dp; bottom: 8dp; text-align: center; border: 1dp $border; }
/* Lighting (decision 9.4, board 11): a changed row has a dot in the slot before its name, and with the pointer on the
   row the dot is the reset arrow; a colour is a swatch; the section's Reset is a link in its heading. */
#rail .rrow .rreset { margin-right: -4dp; }
#rail .rrow .rl { width: 94dp; }
#rail .rreset .ring, #rail .rreset .tip { display: none; }
#rail .rreset .dot { position: absolute; left: 5.5dp; top: 5.5dp; width: 5dp; height: 5dp; border-radius: 3dp; background-color: $text; }
#rail .rrow:hover .rreset.shown .ring { display: block; }
#rail .rrow:hover .rreset.shown .dot { display: none; }
#rail .rtrack .tr, #colourpop .rtrack .tr { position: relative; }
#rail .rtrack .kn, #colourpop .rtrack .kn { position: absolute; top: -3dp; width: 10dp; height: 10dp; margin-left: -5dp; border-radius: 5dp; background-color: $text; }
#rail .swatch { width: 43dp; height: 16dp; box-sizing: border-box; border-radius: 4dp; border: 1dp $borderStrong; cursor: pointer; margin-right: 6dp; }
#rail .swatch.open { border-color: $text; }
#rail .rsec .lreset { float: right; color: $accentText; text-decoration: underline; cursor: pointer; margin-right: 2dp; }
#rail .rsec .lreset.dim { opacity: 0.45; cursor: default; }
/* the colour popover: beside the rail, level with its row (placed from C++) */
#colourpop { width: 232dp; box-sizing: border-box; }
#colourpop .ctitle { display: flex; flex-direction: row; align-items: center; height: 24dp; gap: 8dp; }
#colourpop .ctitle .name { flex: 1 1 0; font-weight: $weightStrong; }
#colourpop .cprev { width: 43dp; height: 16dp; box-sizing: border-box; border-radius: 4dp; border: 1dp $borderStrong; }
#colourpop .rrow .rl { width: 44dp; }
#colourpop .rrow .rv { width: 30dp; }
/* the hex field (#RRGGBB) under the channels; a text that is not a colour: the bad border and one line saying so */
#colourpop .hexrow { margin-top: 4dp; }
#colourpop .hexrow .field { width: 84dp; }
#colourpop .hexrow .field.error { border-color: $error; }
#colourpop .hexerr { font-size: $fontCaption; color: $error; margin: 2dp 0 0 50dp; white-space: nowrap; }
/* The strip, hints and tips stay centred on the window (in line with the bar); when one of them
   would run under the rail, the rail stops above them instead. */
#rail.short { bottom: 200dp; }
.top #rail.short { top: 200dp; bottom: 56dp; }
/* the help for the strip cell under the pointer */
/* centred over the value or button it is about (left set from C++), inside the window */
#tipwrap { position: absolute; width: 420dp; bottom: 162dp; visibility: hidden; } /* always there: placed before it shows */
#tipwrap.shown { visibility: visible; }
.top #tipwrap { bottom: auto; top: 162dp; }
#tipwrap.low { bottom: 96dp; } .top #tipwrap.low { bottom: auto; top: 96dp; }
/* the drive's countdown or progress, the shutter's flash, unread messages */
#drive { position: absolute; left: 0; right: 0; top: 22%; text-align: center; }
#drivepill { padding: 8dp 18dp; font-size: $fontDisplay; font-weight: $weightStrong; }
#flash { position: absolute; background-color: $flash; display: none; }
/* what is switched on and easy to forget: focus locked, depth preview, a timer / burst / bracket, unread */
#status { position: absolute; left: 98dp; top: 36dp; height: 24dp; display: flex; flex-direction: row; align-items: center; gap: 6dp; } /* centred on the ? beside it */
#status .st { font-size: $fontCaption; font-weight: $weightStrong; height: auto; line-height: 14dp; padding: 3dp 8dp; background-color: $bar; decorator: linear-gradient(180deg, $selected, $selected); border: 1dp $borderStrong; border-radius: $radiusControlPill; white-space: nowrap; }
#af .lk { position: absolute; left: -10dp; top: 40dp; width: 56dp; text-align: center; font-size: $fontCaption; font-weight: $weightStrong; color: $finderStrong; display: none; }
#af.lklabel .lk { display: block; }
/* saved camera setups */
/* saved camera setups, in the rail's camera section */
.setups { margin-top: 6dp; }
.setups .opt { padding: 3dp 6dp; }
.setups .opt .x { color: $muted; min-width: 18dp; text-align: center; }
.setups .opt .x:hover { color: $text; }
.prow { display: flex; flex-direction: row; gap: 6dp; margin-top: 6dp; }
.prow .field { flex: 1 1 0; }
.prow .btn { border: 1dp $border; }
.pv { position: relative; width: 40dp; height: 24dp; border: 1dp $muted; border-radius: 3dp; margin-right: 12dp; }
.pv div { position: absolute; background-color: $muted; }
.pv .v1 { left: 33%; top: 0; bottom: 0; width: 1dp; } .pv .v2 { left: 66%; top: 0; bottom: 0; width: 1dp; }
.pv .h1 { top: 33%; left: 0; right: 0; height: 1dp; } .pv .h2 { top: 66%; left: 0; right: 0; height: 1dp; }
.pv .g1 { left: 38%; top: 0; bottom: 0; width: 1dp; } .pv .g2 { left: 62%; top: 0; bottom: 0; width: 1dp; }
.pv .g3 { top: 38%; left: 0; right: 0; height: 1dp; } .pv .g4 { top: 62%; left: 0; right: 0; height: 1dp; }
.pv .d1 { left: -3dp; top: 11dp; width: 46dp; height: 1dp; transform: rotate(31deg); }
.pv .d2 { left: -3dp; top: 11dp; width: 46dp; height: 1dp; transform: rotate(-31deg); }
.pv .cx { left: 15dp; top: 11dp; width: 10dp; height: 1dp; } .pv .cy { left: 19dp; top: 7dp; width: 1dp; height: 10dp; }
.corner { position: absolute; width: 22dp; height: 22dp; }
/* the dark edge under each mark (rule 10.5): the same L, 4 dp wide, 1 dp further out */
.cedge { position: absolute; width: 22dp; height: 22dp; }
#e-tl { left: 23dp; top: 23dp; border-left: 4dp $finderEdge; border-top: 4dp $finderEdge; }
#e-tr { right: 23dp; top: 23dp; border-right: 4dp $finderEdge; border-top: 4dp $finderEdge; }
#e-bl { left: 23dp; bottom: 23dp; border-left: 4dp $finderEdge; border-bottom: 4dp $finderEdge; }
#e-br { right: 23dp; bottom: 23dp; border-right: 4dp $finderEdge; border-bottom: 4dp $finderEdge; }
#c-tl { left: 24dp; top: 24dp; border-left: 2dp $finderCorner; border-top: 2dp $finderCorner; }
#c-tr { right: 24dp; top: 24dp; border-right: 2dp $finderCorner; border-top: 2dp $finderCorner; }
#c-bl { left: 24dp; bottom: 24dp; border-left: 2dp $finderCorner; border-bottom: 2dp $finderCorner; }
#c-br { right: 24dp; bottom: 24dp; border-right: 2dp $finderCorner; border-bottom: 2dp $finderCorner; }
/* the Menu button far top-left (decision 9.3, board 11b), then the help button and its pills, 30 dp apart */
#cmenubtn { position: absolute; left: 36dp; top: 36dp; width: 24dp; height: 24dp;
            decorator: radial-gradient(circle closest-side, $disc 88%, $disc00 100%); pointer-events: auto; cursor: pointer; }
#cmenubtn .tint { position: absolute; left: 0; top: 0; width: 24dp; height: 24dp; border-radius: 12dp; background-color: $selected; display: none; }
#cmenubtn.on .tint { display: block; }
#cmenubtn:hover { decorator: radial-gradient(circle closest-side, $accent 88%, $accent00 100%); }
#cmenubtn:hover .tint { display: none; }
#cmenubtn .ic-hamburger { position: absolute; left: 5dp; top: 5dp; width: 14dp; height: 14dp; }
#cmenubtn .ic-hamburger .a, #cmenubtn .ic-hamburger .b, #cmenubtn .ic-hamburger .c { left: 2dp; width: 10dp; height: 1.5dp; }
#cmenubtn .ic-hamburger .a { top: 3.25dp; } #cmenubtn .ic-hamburger .b { top: 6.25dp; } #cmenubtn .ic-hamburger .c { top: 9.25dp; }
#cmenubtn:hover .ic-hamburger div { background-color: $onAccent; }
/* camera mode's Menu: the panels that work over the camera, under its button (board 11b frame 3) */
#cmenu { left: 36dp; top: 66dp; min-width: 268dp; box-sizing: border-box; pointer-events: auto; }
#cmenu .opt { height: $rowH; padding: 0 10dp; }
/* the set's line glyph for the panel (board 11b: the Inventory cube), muted; the words in the text colour */
#cmenu .opt .pico { width: 14dp; height: 14dp; flex: 0 0 14dp; margin-right: 10dp; image-color: $muted; }
#cmenu .opt .pico.inventory { decorator: llimage(NewUI_Inventory_Icon solid); }
#cmenu .opt .pico.chat { decorator: llimage(NewUI_Chat_Icon solid); }
#cmenu .opt .why { color: $muted; font-size: $fontCaption; }
#cmenu .opt .hk { margin-left: 16dp; font-size: $fontCaption; color: $muted; }
/* a panel's "where it lives" menu in camera mode (placed under its more button from C++) */
#pwhere { width: 232dp; pointer-events: auto; }
#pwhere .opt { padding: 4dp 8dp; }
#helpbtn { position: absolute; left: 66dp; top: 36dp; width: 24dp; height: 24dp; line-height: 24dp; text-align: center;
           decorator: radial-gradient(circle closest-side, $disc 88%, $disc00 100%); pointer-events: auto; cursor: pointer; }
#helpbtn:hover { decorator: radial-gradient(circle closest-side, $accent 88%, $accent00 100%); color: $onAccent; }
#bar { position: absolute; bottom: 28dp; height: 58dp; box-sizing: border-box; background-color: $bar; border: 1dp $border;
       border-radius: $radiusPill; pointer-events: auto; }
#helpbtn { tab-index: auto; } #helpbtn:focus { border-color: $accent; } /* .bb and the other controls: the kit */
/* the confirmation / address card for a shot to a destination other than the disk */
#sendcard { left: 50%; margin-left: -190dp; width: 380dp; bottom: 100dp; pointer-events: auto; }
.top #sendcard { bottom: auto; top: 100dp; }
#sendcard .title { margin-bottom: 4dp; }
#sendcard .frow { margin-top: 8dp; }
#sendcard .frow .field { margin-top: 2dp; }
#sendcard .trow { margin-top: 6dp; padding: 4dp 0; }
#sendcard .err { color: $error; margin-top: 6dp; }
#sendcard .acts { display: flex; flex-direction: row; gap: 6dp; margin-top: 10dp; }
#sendcard .acts .spacer { flex: 1 1 0; }
#sendcard .acts .btn { border: 1dp $border; }
/* the histogram's scale */
#histscale { display: flex; flex-direction: row; font-size: $fontCaption; color: $muted; margin-top: -2dp; margin-bottom: 4dp; }
#histscale .l { flex: 1 1 0; } #histscale .r { flex: 1 1 0; text-align: right; }
/* the flash: a lightning bolt (two slants and the step between them); off, struck through */
.ic-flash { width: 12dp; height: 15dp; margin-right: 6dp; }
.ic-flash .a { left: 1.75dp; top: 3dp; width: 8.5dp; height: 1.5dp; transform: rotate(-62deg); }
.ic-flash .b { left: 3.5dp; top: 6.75dp; width: 6dp; height: 1.5dp; }
.ic-flash .c { left: 2.75dp; top: 10.5dp; width: 8.5dp; height: 1.5dp; transform: rotate(-62deg); }
.ic-flash .s { left: -2dp; top: 6.75dp; width: 16dp; height: 1.5dp; transform: rotate(45deg); display: none; }
.ic-flash.off .s { display: block; }
.ic-flash.off .a, .ic-flash.off .b, .ic-flash.off .c { background-color: $muted; }
/* Real ring/disc geometry: the capture affordance must not depend on a compiled
   gradient decorator being admitted by the UI renderer. No image or shader lease. */
#shutter { position: absolute; top: 5dp; width: 46dp; height: 46dp; box-sizing: border-box;
           border: 2dp $text; border-radius: 23dp; cursor: pointer; }
#shutter .shutter-disc { position: absolute; left: 5dp; top: 5dp; width: 32dp; height: 32dp;
                         border-radius: 16dp; background-color: $text; pointer-events: none; }
#shutter:hover { border-color: $accent; }
#shutter:hover .shutter-disc { opacity: 0.88; }
#shutter.down .shutter-disc { background-color: $accent; transform: scale(0.9); }
#shutter.disabled { opacity: 0.4; cursor: default; }
#shutter.disabled .shutter-disc { background-color: $muted; }
/* Both help surfaces are root siblings, above every camera bar, rail and popup. */
.camera-help-layer { z-index: 100; box-sizing: border-box; overflow-y: auto; pointer-events: none; }
#help.camera-help-layer { pointer-events: auto; }
/* the chat line (decision 9.2, boards 11 / 11b): the stream bottom-left, 36 dp in, and under it the slot of the line.
   Bottom: sscamchat::baseBottom (above the bar and the thumbnails; above the strip and its hints with Controls open). */
#chat { position: absolute; left: 36dp; bottom: 104dp; width: 460dp; pointer-events: none; }
#chat.c { bottom: 198dp; }
#chat.r { left: auto; right: 36dp; }
#chatlines { display: flex; flex-direction: column; align-items: flex-start; }
#chat.r #chatlines { align-items: flex-end; }
/*@CHAT_RCSS@*/
.glass #cline { backdrop-filter: $blur; }
#chatslot { height: 36dp; width: 400dp; position: relative; }
#chat.r #chatslot { margin-left: 60dp; }
#chatslot.to { width: 460dp; } /* answering a conversation: the line's full width, the chip before the words */
#chat.r #chatslot.to { margin-left: 0; }
#cline { position: absolute; left: 0; right: 0; bottom: 0; height: 32dp; box-sizing: border-box; display: flex; flex-direction: row; align-items: center;
         padding: 0 8dp 0 10dp; background-color: $bar; border: 1dp $accent; border-radius: $radius; pointer-events: auto; }
/* the conversation the line answers (Tab, a click on its line): "To: Wren Halloway" at the start of the field, in the
   IM's colours; Esc on the empty line or Backspace on it goes back to nearby chat */
#cline .cto { flex: 0 1 auto; max-width: 180dp; height: 20dp; line-height: 20dp; padding: 0 8dp; margin-right: 8dp; border-radius: 10dp;
              background-color: $imTag; color: $imText; font-size: $fontCaption; font-weight: $weightStrong; white-space: nowrap;
              overflow: hidden; text-overflow: ellipsis; }
#cline .ct { position: relative; flex: 1 1 0; height: 22dp; min-width: 0; }
#cline .ph { position: absolute; left: 0; top: 0; right: 0; line-height: 22dp; color: $muted; pointer-events: none; white-space: nowrap;
             overflow: hidden; text-overflow: ellipsis; } /* (a long placeholder stays in its box, beside the chip) */
#cline .ct input.bare { line-height: 22dp; } /* the text and caret on the placeholder's centre line (RmlUi's default line puts them at the top) */
#cline .cks { flex: 0 0 auto; margin-left: 10dp; display: flex; flex-direction: row; align-items: center; color: $muted; font-size: $fontCaption; }
#cline .cks .hk { margin-left: 10dp; margin-right: 4dp; }
#cline .cks .hk:first-child { margin-left: 0; }
/* the chat key hint while the line is closed and messages to you wait: where the line opens, the kit's unread badge
   (no pop-up over the shot); a click opens the line */
#chatkey { position: absolute; left: 0; bottom: 4dp; height: 26dp; box-sizing: border-box; padding: 0 6dp 0 8dp; display: flex; flex-direction: row;
           align-items: center; font-size: $fontCaption; pointer-events: auto; cursor: pointer; }
#chat.r #chatkey { left: auto; right: 0; }
#chatkey .ht { margin: 0 0 0 6dp; }
#chatkey .badge { margin-left: 6dp; }
#hints { position: absolute; left: 0; right: 0; bottom: 96dp; text-align: center; }
#hints.up { bottom: 162dp; }
#hintpill { padding: 4dp 10dp; }
#toast { position: absolute; left: 0; right: 0; top: 64dp; text-align: center; } /* under the saved / bar notices */
#toastpill { padding: 6dp 14dp; }
#toastpill .tsep { margin: 0 6dp; color: $muted; }
#toastact { color: $accentText; font-weight: $weightStrong; pointer-events: auto; cursor: pointer; } /* "Lighting reset · Undo" */
#help { left: 36dp; top: 70dp; width: 540dp; padding: 16dp 20dp; pointer-events: auto; }
#help .title { margin-bottom: 10dp; }
.mrow { display: flex; flex-direction: row; min-height: 24dp; line-height: 18dp; padding: 3dp 0; }
.mrow .name { width: 150dp; font-weight: $weightStrong; }
.mrow .ic-mouse { margin-top: 1dp; }
#help .link:hover { text-decoration: underline; }
.mrow .what { flex: 1 1 0; color: $muted; }
#keys { display: flex; flex-direction: row; flex-wrap: wrap; }
.krow { width: 33%; height: 26dp; line-height: 26dp; white-space: nowrap; }
.krow .hk { margin-right: 6dp; }
#help .foot { color: $muted; font-size: $fontCaption; }
.pop { bottom: 100dp; pointer-events: auto; }
#savepop { width: 320dp; }
#sizepop { width: 330dp; }
/* the layer / avatars pair flanking the shutter (a narrow window shows icons only), their menus, and the options menus
   a popover opens from (shot options, disk options). Popovers scroll when the window is short (max-height from C++). */
.pop { overflow-y: auto; }
#layerpop { width: 300dp; }
#avpop { width: 340dp; }
#optpop, #diskpop { width: 330dp; }
.bb.dim { opacity: 0.55; }
.bb.pair { font-size: $fontBody; }
.bb.pair .chev { margin-left: 7dp; }
.bb.pair .ic-person { margin-right: 7dp; }
.bb.compact .t { display: none; }
.bb.compact .ic { margin-right: 0; }
.trow.dim { opacity: 0.45; }
#avpop .field { position: relative; }
#avpop .hint { position: absolute; left: 8dp; top: 0; color: $muted; pointer-events: none; }
.seg.off { opacity: 0.45; }
#avlist { max-height: 210dp; overflow-y: auto; margin-top: 4dp; }
#avlist .label { white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
#avlist .trow .dist { margin-right: 8dp; font-size: $fontCaption; color: $muted; white-space: nowrap; }
#avpop .acts, #diskpop .acts { display: flex; flex-direction: row; gap: 6dp; margin-top: 8dp; }
#avpop .acts .spacer { flex: 1 1 0; }
#avpop .acts .btn, #diskpop .acts .btn { border: 1dp $border; }
#avpop .field, #diskpop .field { margin-top: 2dp; }
#avpop .note, #diskpop .note { margin-top: 4dp; }
.back { padding: 2dp 4dp; }
.back .title { margin: 0; }
#diskpath { color: $muted; font-size: $fontCaption; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; margin: 4dp 4dp 0 4dp; }
.fchoice { flex: 0 0 auto; width: 150dp; }
#sizepop .seg { flex: 1 1 auto; padding: 0 6dp; } /* "As resolution" is wider than a ratio */
.pop .caption { margin: 6dp 4dp 4dp 4dp; }
.custom { display: flex; flex-direction: row; align-items: center; gap: 6dp; padding: 4dp 8dp 4dp 32dp; }
.custom .field { width: 80dp; }
.qrow { display: flex; flex-direction: row; align-items: center; gap: 8dp; padding: 6dp 8dp; }
</style></head><body><div data-model="camera" data-class-top="barTop">
<div id="m-t" class="mask"></div><div id="m-b" class="mask"></div><div id="m-l" class="mask"></div><div id="m-r" class="mask"></div>
<div id="g-v1" class="gl"></div><div id="g-v2" class="gl"></div><div id="g-h1" class="gl"></div><div id="g-h2" class="gl"></div>
<div id="g-d1" class="gl"></div><div id="g-d2" class="gl"></div><div id="g-cx" class="gl c"></div><div id="g-cy" class="gl c"></div>
<div id="af"><div class="edge"></div><div class="lk">{{lockMark}}</div></div>
<div id="level"><div id="lv-l" class="seg"></div><div id="lv-r" class="seg"></div></div>
<div id="tiltband"><div id="tiltring"></div><div class="tdot" id="td-0"></div><div class="tdot" id="td-1"></div><div class="tdot" id="td-2"></div><div class="tdot" id="td-3"></div><div class="tdot" id="td-4"></div><div class="tdot" id="td-5"></div><div class="tdot" id="td-6"></div><div class="tdot" id="td-7"></div><div class="tdot" id="td-8"></div></div>
<div id="tilthit"><div class="thit" id="th-0"></div><div class="thit" id="th-1"></div><div class="thit" id="th-2"></div><div class="thit" id="th-3"></div><div class="thit" id="th-4"></div><div class="thit" id="th-5"></div><div class="thit" id="th-6"></div><div class="thit" id="th-7"></div></div>
<div id="tiltknob"></div><div id="tiltlabel"></div>
<div id="levelinfo"></div>
<div id="flash"></div>
<div id="e-tl" class="cedge"></div><div id="e-tr" class="cedge"></div><div id="e-bl" class="cedge"></div><div id="e-br" class="cedge"></div>
<div id="c-tl" class="corner"></div><div id="c-tr" class="corner"></div>
<div id="c-bl" class="corner"></div><div id="c-br" class="corner"></div>
<div id="cmenubtn" data-class-on="popup == 'menu'" data-event-click="pop('menu')"><div class="tint"></div><ic name="hamburger"/></div>
<div id="helpbtn" data-event-click="help()">?</div>
<div id="status"><div class="st" data-for="st : statuses" data-class-accent="st.end">{{st.key}}</div></div>
<div id="drive" data-if="drive != ''"><div id="drivepill" class="capsule">{{drive}}</div></div>
<div class="camera-help-layer" id="tipwrap" data-class-shown="tip != '' && !barAway" data-class-low="!controlsOpen"><div id="tippill" class="tipcard">
  <div class="tt">{{tip}}</div><div class="tw">{{tipWhat}}</div>
  <div class="ts" data-if="tipLow != ''"><div class="lo"><span class="chev left"></span>{{tipLow}}</div><div class="hi">{{tipHigh}}<span class="chev right"></span></div></div>
  <div class="tc" data-if="tipClick != ''"><span class="hk">{{clickWord}}</span>{{tipClick}}</div>
</div></div>
<div id="toast" data-if="toast != ''"><div id="toastpill" class="capsule raised">{{toast}}<span data-if="toastAction != ''"><span class="tsep">&#xB7;</span><span id="toastact" data-event-click="toastact()">{{toastAction}}</span></span></div></div>
<div id="chat" data-if="chatShown" data-class-c="controlsOpen && !barTop" data-class-r="chatRight" data-style-left="chatL" data-style-right="chatR">
<div id="chatlines" class="feed-camera"><div class="ln" data-for="l : chatLines" @CHAT_ATTRS@ data-event-click="chatline(it_index)">@CHAT_BODY@</div></div>
<div id="chatslot" data-class-to="chatOpen && chatTo != ''"><div id="chatkey" class="capsule" data-if="!chatOpen && chatBadge != ''" data-event-click="chatopen()"><span class="hk">{{chatKey}}</span><span class="ht">{{chatKeyWord}}</span><span class="badge">{{chatBadge}}</span></div>
<div id="cline" data-if="chatOpen"><span class="cto" data-if="chatTo != ''">{{chatTo}}</span><div class="ct"><input id="chatinput" class="bare" type="text" maxlength="1000" data-value="chatText"/><span class="ph" data-if="chatText == ''">{{chatPlaceholder}}</span></div>
<div class="cks"><span class="hk">{{chatEnterKey}}</span><span class="kt">{{chatSendWord}}</span><span class="hk" data-if="chatTabWord != ''">{{chatTabKey}}</span><span class="kt" data-if="chatTabWord != ''">{{chatTabWord}}</span><span class="hk">{{chatEscKey}}</span><span class="kt">{{chatBackWord}}</span></div></div></div>
</div>
<div id="hints" data-if="hintShown && tip == ''" data-class-up="controlsOpen"><div id="hintpill" class="capsule"><span data-for="h : hints"><span class="hk">{{h.key}}</span><span class="ht" data-class-end="h.end">{{h.text}}</span></span></div></div>
<div id="stripwrap" data-if="controlsOpen && !barAway"><div id="strip">
  <div class="cell" data-for="c : cells" data-attr-id="c.id" data-class-marked="c.marked" data-class-off="c.off" data-event-click="cell(it_index)">
    <div class="v"><span class="arr up" data-event-click="cellstep(it_index, 1)"><span class="chev"></span></span>{{c.value}}<span data-if="c.unit != ''"> {{c.unit}}</span><span class="arr dn" data-event-click="cellstep(it_index, -1)"><span class="chev down"></span></span></div><div class="n">{{c.name}}</div></div>
  <div id="cellmore" class="cell more" data-event-click="qmenu()"><ic name="more"/></div>
</div></div>
<div id="quick" class="popover toggled" data-class-shown="popup == 'quick'">
  <div id="qgrid"><div class="qcell" data-for="q : qcells" data-attr-id="q.id" data-class-marked="q.marked" data-event-click="qnext(it_index)">
    <div class="v"><span class="arr up" data-event-click="qstep(it_index, 1)"><span class="chev"></span></span>{{q.value}}<span class="arr dn" data-event-click="qstep(it_index, -1)"><span class="chev down"></span></span></div><div class="n">{{q.name}}</div></div></div>
  <div class="keys"><span data-for="h : qhints"><span class="hk">{{h.key}}</span><span class="ht end">{{h.text}}</span></span></div>
</div>
<div id="chips" data-if="controlsOpen && !barAway">
  <div id="gridchip" class="cbtn" data-class-on="popup == 'grid'" data-event-click="pop('grid')">{{gridTitle}}<span class="chev" data-class-down="popup != 'grid'"></span></div>
  <div id="levelchip" class="cbtn" data-class-on="levelOn" data-event-click="level()">{{levelOn ? '✓  ' : ''}}{{levelLabel}}</div>
  <div id="flashchip" class="cbtn" data-class-on="flashOn" data-event-click="flash()"><span class="ic ic-flash" data-class-off="!flashOn"><div class="a"></div><div class="b"></div><div class="c"></div><div class="s"></div></span>{{flashLabel}}</div>
  <div id="studiochip" class="cbtn" data-class-on="studioOn" data-event-click="studio()">{{studioLabel}}</div>
</div>
<div id="gridpop" class="popover toggled" data-class-shown="popup == 'grid'">
  <div class="opt" data-for="g : grids" data-attr-id="g.id" data-class-selected="g.on" data-event-click="grid(it_index)">
    <div class="pv"><div class="v1" data-if="it_index == 1 || it_index == 2"></div><div class="v2" data-if="it_index == 1 || it_index == 2"></div>
      <div class="h1" data-if="it_index == 1 || it_index == 2"></div><div class="h2" data-if="it_index == 1 || it_index == 2"></div>
      <div class="d1" data-if="it_index == 2"></div><div class="d2" data-if="it_index == 2"></div>
      <div class="g1" data-if="it_index == 3"></div><div class="g2" data-if="it_index == 3"></div>
      <div class="g3" data-if="it_index == 3"></div><div class="g4" data-if="it_index == 3"></div>
      <div class="cx" data-if="it_index == 4"></div><div class="cy" data-if="it_index == 4"></div></div>
    <div class="col">{{g.label}}</div><div class="tick" data-if="g.on">✓</div></div>
</div>
<div id="cmenu" class="popover menu toggled" data-class-shown="popup == 'menu'">
  <div class="opt" data-for="p : panels" data-attr-id="p.id" data-class-off="p.off" data-event-click="panel(it_index)"><div class="pico" data-class-inventory="p.icon == 'inventory'" data-class-chat="p.icon == 'chat'"></div>
    <div class="col"><div>{{p.label}}</div><div class="why" data-if="p.why != ''">{{p.why}}</div></div><span class="hk" data-if="p.key != ''">{{p.key}}</span></div>
</div>
<div id="pwhere" class="popover menu toggled" data-class-shown="popup == 'where'">
  <div data-for="r : whereRows"><div class="sep" data-if="r.line"></div>
    <div class="opt" data-class-off="r.off" data-event-click="where(it_index)"><div class="mk"><span data-if="r.on">✓</span></div><div class="col">{{r.label}}</div></div></div>
</div>
<div id="notice" data-if="noticeShown"><div id="noticepill" class="capsule"><span class="t">{{noticeTitle}}</span><span class="ht">{{noticeText}}</span><span class="hk">{{toggleKey}}</span><span class="ht">{{noticeEnd}}</span></div></div>
<div id="readout" data-if="readoutShown"><div><span class="caption">{{readoutName}}</span><span class="v">{{readoutValue}}</span></div>
  <div class="ticks" data-if="readoutTicks.size > 0"><div class="tk" data-for="k : readoutTicks" data-class-on="k.on" data-class-major="k.major"></div></div>
  <div class="caption">{{readoutHint}}</div></div>
<div id="saved" data-if="savedShown"><div id="savedpill" class="capsule"><div class="nrow"><div class="mk"><ic name="warn" data-if="savedOver"/><span data-if="!savedOver">✓</span></div><div class="nt"><div class="l1">{{savedLabel}}</div><div class="l2" data-if="savedMeta != ''">{{savedMeta}}<span class="ov" data-if="savedOver"> · {{savedOverText}}</span></div></div></div></div></div>
<div id="review" class="popover" data-if="thumbs.size > 0 && !barAway" data-class-open="cardOpen">
  <div id="card" data-if="cardOpen">
  <img class="shot" data-if="cardSrc != ''" data-attr-src="cardSrc" data-style-height="cardH"/>
  <div class="shot" data-if="cardSrc == ''" data-style-height="cardH"></div>
  <div id="hist"><div class="b" data-for="b : bars" data-style-height="b.h"></div></div>
  <div id="histscale"><div class="l">{{histDark}}</div><div class="r">{{histBright}}</div></div>
  <div class="meta"><div class="t">{{cardTitle}}</div></div>
  <div class="caption">{{cardMeta}}</div>
  <div class="over" data-if="cardOver != ''"><ic name="warn"/><span>{{cardOver}}</span></div>
  <div class="caption">{{cardLabel}}</div>
  <div class="acts"><div class="btn" data-event-click="folder()">{{folderLabel}}</div>    <div class="spacer"></div><div class="btn" data-event-click="cardmore()"><ic name="more"/></div></div>
  <div id="cardmenu" class="popover" data-if="cardMore"><div class="opt" data-event-click="del()"><div class="col">{{deleteLabel}}</div></div></div>
  </div>
  <div id="thumbs">
  <div class="tw" data-for="t : thumbs"><img class="thumb" data-attr-src="t.src" data-class-sel="t.sel" data-event-click="thumb(t.index)"/><div class="wm" data-if="t.over"><ic name="warn"/></div></div>
  <div class="more" data-if="moreShots != ''">{{moreShots}}</div>
  <div class="allshots" data-if="reviewKey != '' && !narrow"><span class="hk">{{reviewKey}}</span><span class="ht">{{allShotsLabel}}</span></div>
  </div>
</div>
<div id="rail" class="panel" data-if="controlsOpen && studioOn && !barAway" data-class-right="railRight" data-class-short="railShort">
  <div class="rhead"><div class="title">{{studioLabel}}</div>
    <div class="btn" data-event-click="railside()"><ic name="dock" data-class-toleft="railRight"/></div>
    <div class="btn" data-event-click="studio()"><ic name="x"/></div></div>
  <div id="railbody">
    <div data-for="sec : rail">
      <div class="rsec" data-event-click="railsec(it_index)"><span class="chev" data-class-down="sec.open" data-class-right="!sec.open"></span>{{sec.title}}<span class="lreset" data-if="sec.reset" data-class-dim="!sec.resetOn" data-event-click="railsecreset(it_index)">{{resetLabel}}</span></div>
      <div data-if="sec.open">
        <div class="rrow" data-for="r : sec.rows" data-attr-id="r.id" data-class-dim="!r.enabled">
          <div class="rreset" data-if="r.kind != 3" data-class-shown="r.changed" data-event-click="railreset(r.id)"><div class="dot"></div><div class="ring"></div><div class="tip"></div></div>
          <div class="rl" data-if="r.kind != 3">{{r.label}}</div>
          <div class="rtrack" data-if="r.kind == 0" data-attr-id="r.track"><div class="tr"><div class="fl" data-style-width="r.w"></div><div class="kn" data-style-left="r.w"></div></div></div>
          <div class="toggle" data-if="r.kind == 1" data-class-on="r.on" data-event-click="railturn(r.id, 1)"><div class="knob"></div></div>
          <div class="rchoice" data-if="r.kind == 2"><div class="arr" data-event-click="railturn(r.id, -1)"><span class="chev left"></span></div><div class="cv" data-event-click="railturn(r.id, 1)">{{r.value}}</div>
            <div class="arr" data-event-click="railturn(r.id, 1)"><span class="chev right"></span></div></div>
          <div class="rbtns" data-if="r.kind == 3"><div class="btn" data-for="b : r.buttons" data-event-click="railpress(r.id, it_index)">{{b}}</div></div>
          <div class="swatch" data-if="r.kind == 4" data-class-open="r.id == colourRowId" data-style-background-color="r.colour" data-event-click="railcolour(r.id)"></div>
          <div class="rv" data-if="r.kind == 0 || r.kind == 1">{{r.value}}</div>
        </div>
        <div class="setups" data-if="sec.setups">
          <div class="caption">{{setupsTitle}}</div>
          <div class="caption" data-if="presets.size == 0">{{presetNone}}</div>
          <div class="opt" data-for="p : presets" data-event-click="presetload(it_index)"><div class="col">{{p.label}}</div>
            <div class="x" data-event-click="presetdel(it_index)"><span data-if="p.on">{{deleteAsk}}</span>
              <ic name="x" data-if="!p.on"/></div></div>
          <div class="prow"><div class="field"><input id="presetname" class="bare" type="text" maxlength="40" data-value="presetName"/></div>
            <div class="btn" data-event-click="presetsave()">{{presetSaveLabel}}</div></div>
        </div>
      </div>
    </div>
  </div>
  <div class="btn studio" data-event-click="openstudio()">{{openStudioLabel}}</div>
</div>
<div id="colourpop" class="popover toggled" data-class-shown="popup == 'colour'">
  <div class="ctitle"><div class="name">{{colourTitle}}</div><div class="cprev" data-style-background-color="colourHex"></div></div>
  <div class="rrow" data-for="c : colourCh" data-attr-id="c.row">
    <div class="rl">{{c.name}}</div>
    <div class="rtrack" data-attr-id="c.track"><div class="tr"><div class="fl" data-style-width="c.w"></div><div class="kn" data-style-left="c.w"></div></div></div>
    <div class="rv">{{c.value}}</div>
  </div>
  <div class="rrow hexrow"><div class="rl">{{hexLabel}}</div>
    <div class="field" data-class-error="hexError"><input id="colourhex" class="bare" type="text" maxlength="12" data-value="hexText" data-event-blur="hexcommit()"/></div></div>
  <div class="hexerr" data-if="hexError">{{hexErrorText}}</div>
</div>
<div id="handle" class="handle"><div class="grip"></div></div>
<div id="bar" data-class-away="barAway">
  <div id="leave" class="bb" data-event-click="leave()"><span class="lbl"><ic name="x"/>{{leaveLabel}}</span></div>
  <div id="saveto" class="bb" data-class-on="popup == 'saveto'" data-event-click="pop('saveto')"><span class="lbl"><span data-if="dest == 0"><ic name="dl"/></span><span data-if="dest == 1"><ic name="box"/></span><span data-if="dest == 2"><ic name="person"/></span><span data-if="dest == 3"><ic name="mail"/></span>{{saveLabel}}</span><span class="chev" data-class-down="popup == 'saveto'"></span></div>
  <div id="avatars" class="bb pair" data-class-on="popup == 'avatars'" data-class-compact="compactPair" data-event-click="pop('avatars')"><span class="lbl"><ic name="person"/><span class="t">{{avatarsLabel}}</span></span><span class="chev" data-if="!compactPair" data-class-down="popup == 'avatars'"></span></div>
  <div id="shutter" data-class-down="shutterDown" data-class-disabled="sendOpen"><div class="shutter-disc"></div></div>
  <div id="layer" class="bb pair" data-class-on="popup == 'layer'" data-class-dim="layerDim" data-class-compact="compactPair" data-event-click="pop('layer')"><span class="lbl"><span data-if="compactPair"><ic name="hamburger"/></span><span class="t">{{layerLabel}}</span></span><span class="chev" data-if="!compactPair" data-class-down="popup == 'layer'"></span></div>
  <div id="size" class="bb" data-class-on="popup == 'size'" data-event-click="pop('size')"><span class="lbl">{{sizeLabel}}</span><span class="chev" data-class-down="popup == 'size'"></span></div>
  <div id="controls" class="bb" data-class-on="controlsOpen" data-event-click="controls()"><span class="lbl"><ic name="sl"/>{{controlsLabel}}</span></div>
</div>
<div id="savepop" class="popover pop toggled" data-class-shown="popup == 'saveto'">
  <div class="opt" data-class-selected="dest == 0" data-event-click="dest(0)"><ic name="dl"/>
    <div class="col"><div>{{destDisk}}</div><div class="caption">{{diskNote}}</div></div><div class="tick" data-if="dest == 0">✓</div></div>
  <div class="opt" data-class-selected="dest == 1" data-event-click="dest(1)"><ic name="box"/>
    <div class="col"><div>{{destInventory}}</div><div class="caption">{{inventoryNote}}</div></div><div class="tick" data-if="dest == 1">✓</div></div>
  <div class="opt" data-class-selected="dest == 2" data-event-click="dest(2)"><ic name="person"/>
    <div class="col"><div>{{destProfile}}</div><div class="caption">{{profileNote}}</div></div><div class="tick" data-if="dest == 2">✓</div></div>
  <div class="opt" data-class-selected="dest == 3" data-event-click="dest(3)"><ic name="mail"/>
    <div class="col"><div>{{destEmail}}</div><div class="caption">{{emailNote}}</div></div><div class="tick" data-if="dest == 3">✓</div></div>
  <div class="sep"></div>
  <div class="opt" data-event-click="pop('disk')"><div class="col">{{diskTitle}}</div><span class="chev right"></span></div>
  <div class="opt" data-event-click="classic()"><ic name="win"/>
    <div class="col">{{classicLabel}}</div></div>
  <div class="opt" data-event-click="snap360()"><ic name="win"/>
    <div class="col">{{snap360Label}}</div></div>
</div>
<div id="layerpop" class="popover pop toggled" data-class-shown="popup == 'layer'">
  <div class="caption">{{layerTitle}}</div>
  <div class="opt" data-for="l : layers" data-attr-id="l.id" data-class-selected="l.on" data-event-click="layer(it_index)">
    <div class="radio" data-class-on="l.on"></div><div class="col">{{l.label}}</div></div>
  <div class="caption note" data-if="layerDim">{{layerNote}}</div>
  <div class="caption note" data-if="formatLocked">{{formatNote}}</div>
</div>
<div id="avpop" class="popover pop toggled" data-class-shown="popup == 'avatars'">
  <div class="title">{{avatarsTitle}}</div>
  <div class="segmented"><div class="seg" data-for="s : scopes" data-attr-id="s.id" data-class-on="s.on" data-event-click="scope(it_index)">{{s.label}}</div></div>
  <div class="caption note">{{scopeNote}}</div>
  <div data-if="scopeSelected">
    <div class="caption note">{{avatarsPick}}</div>
    <div class="field"><input id="avfilter" class="bare" type="text" maxlength="60" data-value="pickFilter"/><div class="hint" data-if="pickFilter == ''">{{avatarsFilterHint}}</div></div>
    <div id="avlist">
      <div class="trow" data-for="p : pickRows" data-attr-id="p.id" data-event-click="pick(it_index)"><div class="label">{{p.label}}</div><div class="dist">{{p.note}}</div>
        <div class="toggle" data-class-on="p.on"><div class="knob"></div></div></div>
      <div class="caption" data-if="pickRows.size == 0">{{avatarsNobody}}</div>
    </div>
    <div class="acts"><div class="btn" data-event-click="pickall()">{{avSelectAll}}</div><div class="btn" data-event-click="pickclear()">{{avClear}}</div>
      <div class="spacer"></div><div class="btn" data-event-click="pickrefresh()">{{avRefresh}}</div></div>
  </div>
</div>
<div id="optpop" class="popover pop toggled" data-class-shown="popup == 'opt'">
  <div class="opt back" data-event-click="pop('size')"><span class="chev left"></span><div class="col title">{{optTitle}}</div></div>
  <div class="trow" data-event-click="antialias()"><div class="label">{{antialiasLabel}}</div><div class="toggle" data-class-on="aa"><div class="knob"></div></div></div>
  <div class="trow" data-event-click="huds()"><div class="label">{{hudsLabel}}</div><div class="toggle" data-class-on="huds"><div class="knob"></div></div></div>
  <div class="trow" data-class-dim="filterOff"><div class="label">{{filterTitle}}</div>
    <div class="rchoice fchoice"><div class="arr" data-event-click="filterstep(-1)"><span class="chev left"></span></div><div class="cv" data-event-click="filterstep(1)">{{filterValue}}</div>
      <div class="arr" data-event-click="filterstep(1)"><span class="chev right"></span></div></div></div>
  <div class="caption note" data-if="filterOff">{{filterColorsOnly}}</div>
</div>
<div id="diskpop" class="popover pop toggled" data-class-shown="popup == 'disk'">
  <div class="opt back" data-event-click="pop('saveto')"><span class="chev left"></span><div class="col title">{{diskTitle}}</div></div>
  <div class="caption">{{nameTitle}}</div>
  <div class="opt" data-for="n : patterns" data-class-selected="n.on" data-event-click="pattern(it_index)">
    <div class="radio" data-class-on="n.on"></div><div class="col">{{n.label}}</div></div>
  <div class="field" data-if="customPattern"><input id="namepattern" class="bare" type="text" maxlength="200" data-value="namePattern"/></div>
  <div class="caption note" data-if="!customPattern">{{patternExample}}</div>
  <div class="caption">{{folderTitle}}</div>
  <div id="diskpath">{{folderPath}}</div>
  <div class="acts"><div class="btn" data-event-click="browse()">{{browseLabel}}</div><div class="btn" data-event-click="saveas()">{{saveAsLabel}}</div></div>
  <div class="sep"></div>
  <div class="trow" data-event-click="mattes()"><div class="label">{{matteLabel}}</div><div class="toggle" data-class-on="mattes"><div class="knob"></div></div></div>
  <div class="trow" data-if="hdrShown" data-event-click="hdrcopy()"><div class="label">{{hdrLabel}}</div><div class="toggle" data-class-on="hdrOn"><div class="knob"></div></div></div>
</div>
<div id="sendcard" class="popover" data-if="sendOpen">
  <div class="title">{{sendTitle}}</div>
  <div class="caption">{{sendText}}</div>
  <div class="frow" data-if="sendDest == 2"><div class="caption">{{captionLabel}}</div>
    <div class="field"><input id="sendcaption" class="bare" type="text" maxlength="250" data-value="sendCaption"/></div></div>
  <div class="trow" data-if="sendDest == 2" data-event-click="sendloc()"><div class="label">{{locationLabel}}</div>
    <div class="toggle" data-class-on="sendLocation"><div class="knob"></div></div></div>
  <div data-if="sendDest == 3">
    <div class="frow"><div class="caption">{{fromLabel}}</div><div class="field"><input id="sendfrom" class="bare" type="text" maxlength="100" data-value="sendFrom"/></div></div>
    <div class="frow"><div class="caption">{{toLabel}}</div><div class="field"><input id="sendto" class="bare" type="text" maxlength="250" data-value="sendTo"/></div></div>
    <div class="frow"><div class="caption">{{subjectLabel}}</div><div class="field"><input id="sendsubject" class="bare" type="text" maxlength="100" data-value="sendSubject"/></div></div>
    <div class="frow"><div class="caption">{{messageLabel}}</div><div class="field tall"><textarea id="sendmessage" class="bare" data-value="sendMessage"></textarea></div></div>
  </div>
  <div class="trow" data-if="sendDest == 1 || sendDest == 2" data-event-click="sendask()"><div class="label">{{dontAskLabel}}</div>
    <div class="toggle" data-class-on="sendDontAsk"><div class="knob"></div></div></div>
  <div class="caption err" data-if="sendError != ''">{{sendError}}</div>
  <div class="acts"><div class="spacer"></div><div class="btn" data-event-click="sendcancel()">{{cancelLabel}}</div>
    <div class="btn accent" data-event-click="sendgo()">{{sendGoLabel}}</div></div>
</div>
<div id="sizepop" class="popover pop toggled" data-class-shown="popup == 'size'">
  <div class="caption">{{aspectTitle}}</div>
  <div class="segmented"><div class="seg" data-for="a : aspects" data-class-on="a.on" data-event-click="aspect(it_index)">{{a.label}}</div></div>
  <div class="caption">{{sizeTitle}}</div>
  <div class="opt" data-for="r : sizes" data-class-selected="r.on" data-event-click="pickSize(it_index)">
    <div class="radio" data-class-on="r.on"></div><div>{{r.label}}</div><div class="note">{{r.note}}</div></div>
  <div class="custom" data-if="customOn">
    <div class="field"><input id="customw" class="bare" type="text" maxlength="5" data-value="customW"/></div><div class="by">×</div>
    <div class="field"><input id="customh" class="bare" type="text" maxlength="5" data-value="customH"/></div></div>
  <div class="trow" data-if="customOn" data-event-click="keepprop()"><div class="label">{{constrainLabel}}</div><div class="toggle" data-class-on="keepProp"><div class="knob"></div></div></div>
  <div class="opt" data-event-click="rotate()"><div class="col">{{rotateLabel}}</div><div class="note">{{rotateNote}}</div></div>
  <div class="caption">{{typeTitle}}</div>
  <div class="segmented"><div class="seg" data-for="f : formats" data-class-on="f.on" data-class-off="f.off" data-event-click="format(it_index)">{{f.label}}</div></div>
  <div class="caption note" data-if="formatLocked">{{formatNote}}</div>
  <div class="qrow" data-if="jpeg"><div>{{qualityTitle}}</div><input class="range" type="range" min="10" max="100" step="1" data-value="quality"/><div>{{quality}}</div></div>
  <div class="sep"></div>
  <div class="qrow warnrow"><div class="grow">{{warnTitle}}</div><div class="btn" data-event-click="warn(-1)"><span class="chev left"></span></div><div class="v">{{warnValue}}</div><div class="btn" data-event-click="warn(1)"><span class="chev right"></span></div></div>
  <div class="trow" data-event-click="post()"><div class="label">{{postTitle}}</div><div class="toggle" data-class-on="post"><div class="knob"></div></div></div>
  <div class="opt" data-event-click="pop('opt')"><div class="col">{{optTitle}}</div><span class="chev right"></span></div>
</div>
<div id="help" class="popover camera-help-layer" data-if="helpOpen">
  <div class="title">{{helpTitle}}</div>
  <div class="mrow" data-for="m : helpMouse">
    <ic name="mouse" data-if="m.icon != 'shutter'" data-class-left="m.icon == 'left'" data-class-right="m.icon == 'right'"
          data-class-wheel="m.icon == 'wheel'" data-class-middle="m.icon == 'middle'"/>
    <ic name="shut" data-if="m.icon == 'shutter'"/>
    <div class="name">{{m.key}}</div><div class="what">{{m.text}}</div></div>
  <div class="sep"></div>
  <div id="keys"><div class="krow" data-for="k : helpKeys"><span class="hk">{{k.key}}</span>{{k.text}}</div></div>
  <div class="sep"></div>
  <div class="foot">{{helpFooter}} <span class="link" data-event-click="changekeys()">{{changeKeysLabel}}</span></div>
</div>
</div></body></rml>)rml";

// A key (or mouse gesture) and what it does; `end` closes a group in the hint row.
struct KeyText
{
    std::string key, text;
    bool        end = false;
    std::string icon; // help card: which part of the mouse ("left", "right", "wheel", "middle") or "shutter"
};

// A choice of a segmented control or a list: its label, a note, whether it is the current one.
struct Choice
{
    std::string label, note;
    bool        on = false;
    std::string id; // an element id when the document needs one (the grid menu's rows)
    bool        off = false; // dimmed: not available now
};

// A strip cell: a camera value as the model shows it (`id`: "cell-N", N its index in kCells).
struct StripCell
{
    std::string id, value, unit, name;
    bool        off = false, marked = false;
};
const SSCameraModel::Value kCells[] = { SSCameraModel::Value::Mode,  SSCameraModel::Value::Shutter, SSCameraModel::Value::Aperture,
                                        SSCameraModel::Value::EV,    SSCameraModel::Value::ISO,     SSCameraModel::Value::WB,
                                        SSCameraModel::Value::Focal, SSCameraModel::Value::Focus,   SSCameraModel::Value::Drive };
constexpr size_t kCellCount = sizeof(kCells) / sizeof(kCells[0]);

// A thumbnail of the session's shots (`index` into SSCameraReview) and a histogram bar.
struct Thumb
{
    std::string src;
    int         index = 0;
    bool        sel   = false;
    bool        over  = false; // bigger than the user's "Warn above" limit (the mark on its corner)
    bool operator==(const Thumb& o) const { return src == o.src && index == o.index && sel == o.sel && over == o.over; }
};
struct Bar
{
    std::string h; // "37%"
};
// A tick of the readout's dial.
struct Tick
{
    bool on = false, major = false;
};
constexpr int kTicks = 13;
constexpr size_t kMaxThumbs = 3; // board 29; four reach the bar on a 1280-wide window

// The Photo Studio rail as the document shows it (`id`: "rrow-S-R", `track`: "rtrack-S-R").
struct RailRow
{
    std::string id, track, label, value, w;
    int         kind = 0;
    bool        on = false, enabled = true, changed = false;
    std::string why; // greyed: why, as its tooltip
    std::vector<std::string> buttons;
    std::string colour, tip; // a colour row's swatch ("#rrggbb"); the tooltip's name when it is not the label's
};
// One channel of the colour popover (its id: "crow-N", its track: "ctrack-N").
struct ColourCh
{
    std::string row, track, name, w, value;
};
struct RailSec
{
    std::string          title;
    bool                 reset = false, resetOn = true; // its own Reset link in the heading (Lighting)
    bool                 open = false, setups = false; // setups: the saved camera setups go under it
    std::vector<RailRow> rows;
};

// The viewfinder as last placed (re-placed only when one of these changes).
struct Finder
{
    LLRect frame;
    U32    grid = U32(-1);
    bool   level = false, levelOk = false, locked = false, manual = false, inFrame = true, tilt = false;
    S32    roll10 = INT_MIN, pitch10 = INT_MIN; // tenths of a degree
    F32    afX = -1.f, afY = -1.f;
    S32    rootH = 0;
    S32    clearOf[8] = {}; // the rail and the strip (dp, rounded): the tilt pill keeps clear of them
};

// A chat line as the document shows it: the stream over the world's row (ssnewuichatrow.h), its own type here (RmlUi
// registers a type once per context, and the two documents share the new interface's).
struct CamChatRow : SSChatRow
{
};

// A row of camera mode's Menu (decision 9.3): a panel, greyed with why when it cannot open here.
struct PanelItem
{
    std::string id, label, why, key, icon;
    bool        off = false;
    bool operator==(const PanelItem& o) const
    {
        return id == o.id && label == o.label && why == o.why && key == o.key && icon == o.icon && off == o.off;
    }
};
// A row of a panel's "where it lives" menu in camera mode.
struct WhereItem
{
    std::string label;
    bool        on = false, off = false, line = false;
};

// Size presets (the "Window" row and "Custom..." around them).
const S32 kSizes[][2] = { { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 } };

struct View
{
    Rml::Context*         context  = nullptr;
    Rml::ElementDocument* document = nullptr;
    Rml::DataModelHandle  model;
    bool                  shown = false, changed = true;
    float                 density = 0.f;
    U32                   markedFrame = U32(-1);
    U32  theme = 0; // UIKitTheme the document was loaded with
    // layout
    S32  rootW = 0, rootH = 0;
    // dp per UI unit: SLCameraModeOverlaySize (1 = the UI size, like the rest of the kit).
    // W / H: the window in dp.
    float k = 1.f, W = 0.f, H = 0.f;
    bool fitPending = true;
    // input
    S32           lastX = S32_MIN, lastY = S32_MIN;
    Rml::Element* lastHover = nullptr;
    bool          pressedInDoc = false; // a left press went to the document (so does its release)
    bool          textInput = false;    // the window's text input is on for a field being typed in
    // model
    std::string           changeKeysLabel;
    std::string           leaveLabel, saveLabel, sizeLabel, controlsLabel, toast, toastAction, helpTitle, helpFooter;
    bool                  controlsOpen = false, hintShown = false, helpOpen = false, shutterDown = false;
    std::vector<KeyText>  hints, helpMouse, helpKeys;
    // popovers: "" (none), "saveto", "size"
    std::string           popup, diskNote, classicLabel, aspectTitle, sizeTitle, typeTitle, qualityTitle, postTitle;
    std::vector<Choice>   aspects, sizes, formats;
    // The classic Snapshot window's options: the layer and avatar buttons on the bar (and their menus), the
    // shot options and the disk options a popover opens (#1572 parity, doc/camera-mode-design.md section 9).
    std::string           avatarsFilterHint, layerLabel, avatarsLabel, layerTitle, layerNote, formatNote, avatarsTitle, scopeNote, avatarsPick, avatarsNobody;
    std::string           avSelectAll, avClear, avRefresh, optTitle, rotateLabel, rotateNote, constrainLabel, antialiasLabel, hudsLabel;
    std::string           filterTitle, filterValue, filterColorsOnly, diskTitle, nameTitle, patternExample, folderTitle, folderPath;
    std::string           browseLabel, saveAsLabel, matteLabel, hdrLabel, pickFilter, namePattern;
    std::vector<Choice>   layers, scopes, patterns, pickRows;
    std::vector<LLUUID>   pickIds;
    std::vector<LLSnapshotNearbyAvatar> pickAll; // everyone gathered (the filter narrows the rows, not Select All)
    bool                  compactPair = false, layerDim = false, formatLocked = false, scopeSelected = false, keepProp = false;
    bool                  aa = true, huds = false, filterOff = false, customPattern = false, mattes = false, hdrShown = false, hdrOn = false;
    bool                  pickerStale = false, patternCustom = false; // a name arrived; the custom file name pattern was chosen
    F64                   nextPicker = 0.0;
    bool                  customOn = false, jpeg = false, post = true, customChosen = false;
    int                   customW = 0, customH = 0, quality = 75;
    // Controls
    std::vector<StripCell> cells;
    std::vector<Choice>    grids;
    std::string            gridTitle, levelLabel, studioLabel, flashLabel;
    bool                   levelOn = true, studioOn = false, tilting = false, flashOn = true;
    Finder                 finder;
    std::vector<StripCell> qcells;
    std::vector<KeyText>   qhints;
    int                    qSel = 0;
    // the bar out of the frame
    bool                   barHidden = false, barTop = false, barAway = false, peeking = false, noticeShown = false, readoutShown = false;
    bool                   glass = true; // the host runs the kit's blur (.glass) behind the glass surfaces
    bool                   handleDown = false;
    S32                    handleDownY = 0;
    F64                    hiddenAt = -100.0, readoutAt = -100.0;
    SSCameraModel::Value   readoutValue_ = SSCameraModel::Value::Mode;
    std::string            noticeTitle, noticeText, noticeEnd, toggleKey, readoutName, readoutValue, readoutHint;
    std::vector<Tick>      readoutTicks;
    int                    readoutTick = -2;
    // after the shot
    std::vector<Thumb>     thumbs;
    std::vector<Bar>       bars;
    std::vector<U32>       exposed; // shots whose textures RmlUi may hold
    bool                   savedShown = false, cardOpen = false, cardMore = false;
    U32                    cardSerial = 0;
    std::vector<RailSec>   rail;
    std::vector<Choice>    presets;
    std::vector<KeyText>   statuses; // text; end: accent (unread)
    std::string            lockMark;
    std::string            setupsTitle, tipWhat, tipLow, tipHigh, tipClick, clickWord;
    F64                    tipSince = 0.0; // the pointer reached the cell (tips wait half a second)
    int                    tipCell  = -1;
    std::string            presetArmed, deleteAsk; // a first click on x arms the delete
    std::string            presetNone, presetSaveLabel, presetName, tip, drive;
    std::string            held; // #703 the new interface's cards waiting top right, held here (rule 9.5)
    F64                    nextImPoll = 0.0;
    std::string            railSignature, openStudioLabel;
    bool                   railRight = true, railShort = false;
    int                    railDragSec = -1, railDragRow = -1;
    // The colour popover (Lighting): the row it edits, its channels, the channel being dragged.
    std::string            colourRowId, colourTitle, colourHex, resetLabel, lightResetWhy;
    int                    colourSec = -1, colourRow = -1, colourDrag = -1;
    std::vector<ColourCh>  colourCh;
    // ... and its hex field: typed text, the colour it read, the error (sscamlight::HexField).
    sscamlight::HexField   hex;
    std::string            hexText, hexLabel, hexErrorText;
    bool                   hexError = false;
    F64                    railNext = 0.0; // the rail's rows re-read at 4 Hz (choices list folders)
    int                    gridPreview = -1; // the grid under the pointer in the grid menu, shown in the frame
    std::string            reviewKey, allShotsLabel;
    // destinations (phase 2) and the send card
    int                    dest = 0, sendDest = 0;
    bool                   sendOpen = false, sendLocation = false, sendDontAsk = false;
    std::string            destDisk, destInventory, destProfile, destEmail, inventoryNote, profileNote, emailNote;
    std::string            sendTitle, sendText, sendError, sendCaption, sendTo, sendSubject, sendMessage, sendGoLabel;
    std::string            snap360Label, sendFrom, fromLabel, captionLabel, locationLabel, toLabel, subjectLabel, messageLabel, dontAskLabel, cancelLabel;
    std::string            histDark, histBright;
    bool                   savedOver = false;
    std::string            savedMeta, savedOverText, cardOver, warnTitle, warnValue;
    U32                    savedShownTo = 0;
    bool                   narrow = false; // the window is too narrow for the thumbnails' key hint
    std::string            moreShots, cardSrc, cardH, cardTitle, cardMeta, cardLabel, savedLabel, folderLabel, deleteLabel;
    F64                   hintSince = 0.0, nextRefresh = 0.0;
    // the chat line (decision 9.2): its lines are the shared feed's (ssnewuichatfeed.h: nearby chat and the messages to
    // you, as the stream over the world shows them); the line answers nearby chat or a conversation (chatTo)
    bool                    chatShown = false, chatOpen = false, chatRight = false;
    std::string             chatText, chatPlaceholder, chatEnterKey, chatEscKey, chatSendWord, chatBackWord;
    std::string             chatTabKey, chatTabWord; // "Tab reply" / "Tab next" while a conversation can be answered
    std::vector<CamChatRow> chatLines;
    SSNewUIChatFeed         chatFeed{ sschatfeed::Host::Camera };
    sscamchat::Field        chatField;
    sscamchat::OpenChar     chatOpenChar;
    sschatfeed::Targets<LLUUID> chatTargets; // the conversations that wrote, newest first (Tab)
    sschatfeed::Unread      chatUnread;      // the messages to you since the line was last open (the badge)
    LLUUID                  chatToId;        // the conversation the line answers (null: nearby chat)
    std::string             chatTo, chatBadge, chatKey, chatKeyWord; // the "To:" chip, the badge, the chat key hint
    SSChatQueued            chatQueue;       // pieces held until their conversation can take text
    F64                     chatTickAt = -1.0, chatNextPresent = 0.0;
    std::string             chatL = "36dp", chatR = "auto"; // the stream's edge (it keeps clear of a panel on its side)
    // panels (decision 9.3): the Menu's rows, a panel's "where it lives" rows, the document under or over them
    std::vector<PanelItem> panels;
    std::vector<WhereItem> whereRows;
    std::vector<int>       whereChoices;
    std::string            whereKey;
    bool                   docOver = true; // the document is in front of the panels (a popover of it is open)
};
View gView;

F64 now() { return LLTimer::getTotalSeconds(); }

void markChanged() { gView.changed = true; }

void refreshPresets(bool suggestName);

std::string str(const char* name)
{
    return LLTrans::getString(std::string("CameraMode") + name);
}

std::string str(const char* name, const LLStringUtil::format_map_t& args)
{
    return LLTrans::getString(std::string("CameraMode") + name, args);
}

std::string key(const char* command)
{
    return SLKeyCommands::instance().getBindingString(command);
}

int rmlModifiers(MASK mask)
{
    int m = 0;
    if (mask & MASK_CONTROL)
        m |= Rml::Input::KM_CTRL;
    if (mask & MASK_SHIFT)
        m |= Rml::Input::KM_SHIFT;
    if (mask & MASK_ALT)
        m |= Rml::Input::KM_ALT;
    return m;
}

// The element `e` or one of its ancestors has this id.
bool within(Rml::Element* e, const char* id)
{
    for (; e; e = e->GetParentNode())
        if (e->GetId() == id)
            return true;
    return false;
}

void dirty(const char* variable)
{
    if (gView.model)
        gView.model.DirtyVariable(variable);
    markChanged();
}

template <typename T> void set(T& field, const T& value, const char* variable)
{
    if (field == value)
        return;
    field = value;
    dirty(variable);
}

// The hint row: what the mouse does in the state the user is in.
void buildHints()
{
    View& v = gView;
    v.hints.clear();
    if (v.controlsOpen)
    {
        // Board 24: what the wheel and the right button do with Controls open.
        v.hints.push_back({ str("MouseWheel"), str("HintMove"), true });
        v.hints.push_back({ str("KeyShift"), "" });
        v.hints.push_back({ str("MouseWheel"), str("HintExposure"), true });
        v.hints.push_back({ str("KeyCtrl"), "" });
        v.hints.push_back({ str("MouseWheel"), str("HintZoom"), true });
        v.hints.push_back({ str("MouseWheelOver"), str("HintThatValue"), true });
        v.hints.push_back({ str("MouseRightClick"), str("HintQuick") });
    }
    else
    {
        v.hints.push_back({ str("MouseClick"), str("HintClick"), true });
        v.hints.push_back({ str("MouseDoubleClick"), str("HintOr") });
        v.hints.push_back({ key("camera_shoot"), str("HintShoot"), true });
        v.hints.push_back({ str("MouseRightDrag"), str("HintTurn"), true });
        v.hints.push_back({ str("MouseWheel"), str("HintMove"), true });
        if (!key("camera_chat").empty())
            v.hints.push_back({ key("camera_chat"), str("HintChat"), true });
        v.hints.push_back({ key("camera_exit"), str("HintLeave") });
    }
    dirty("hints");
}

// ---- the chat line (decision 9.2, boards 11 / 11b) ----

bool chatFocused()
{
    View& v = gView;
    if (!v.context)
        return false;
    Rml::Element* f = v.context->GetFocusElement();
    return f && f->GetId() == "chatinput" && f->GetOwnerDocument() == v.document;
}

void chatClose()
{
    View& v = gView;
    v.chatField.set(v.chatText); // closing keeps what was typed
    v.chatField.close();
    if (chatFocused())
        v.context->GetFocusElement()->Blur();
    set(v.chatOpen, false, "chatOpen");
}

// The hints offer Tab while a conversation can be answered: "reply" from nearby chat, "next" from a conversation.
void chatTabHint()
{
    View& v = gView;
    std::string word;
    if (v.chatOpen && !ssNewUIChatRing().empty())
        word = str(v.chatToId.isNull() ? "ChatReply" : "ChatNext");
    set(v.chatTabWord, word, "chatTabWord");
}

// Where the line goes: the "To:" chip ("To: Wren Halloway") and the placeholder ("Message nearby", "Reply").
void chatTarget(const LLUUID& to)
{
    View& v = gView;
    v.chatToId = to;
    std::string name = to.isNull() ? std::string() : v.chatTargets.name(to);
    if (to.notNull())
        if (const std::string now = SSNewUIChatFeed::conversationName(to); !now.empty())
            name = now; // (a name that came in since)
    LLStringUtil::format_map_t args;
    args["[NAME]"] = name;
    set(v.chatTo, to.isNull() ? std::string() : str("ChatTo", args), "chatTo");
    // (the chip names the conversation: the field's placeholder does not again)
    set(v.chatPlaceholder, to.isNull() ? str("ChatPlaceholder") : str("ChatPlaceholderTo"), "chatPlaceholder");
    chatTabHint();
}

// Enter: the line goes out through the Chat panel's own send path (ssnewuichatsend.h): nearby chat as the chat bar
// sends it (RLVa's @sendchat / @redirchat, channels, gestures, the auto split; Ctrl / Shift / Alt on Enter as the chat
// bar's shout / whisper / out of character), a conversation as the classic conversation sends it (RLVa's IM rules,
// OOC, the auto split), and the line closes. Its conversation ended: nothing goes (a private line never goes to
// nearby chat instead); the line stays open with its words and answers nearby chat from now on.
void chatSend(MASK mask)
{
    View& v = gView;
    v.chatField.set(v.chatText);
    const bool alive = v.chatToId.notNull() && LLIMModel::instance().findIMSession(v.chatToId);
    const sschatfeed::SendTo to = sschatfeed::sendTo(v.chatToId.notNull(), alive);
    if (to == sschatfeed::SendTo::Nothing)
    {
        v.chatTargets.forget(v.chatToId);
        chatTarget(LLUUID::null);
        return;
    }
    std::string out;
    const bool  say = v.chatField.send(out);
    if (chatFocused())
        v.context->GetFocusElement()->Blur();
    set(v.chatOpen, false, "chatOpen");
    set(v.chatText, std::string(), "chatText");
    if (!say)
        return;
    if (to == sschatfeed::SendTo::Nearby)
        ssNewUIChatSendNearby(out, mask); // (it comes back through nearby chat as "You")
    else if (ssNewUIChatSendIM(v.chatToId, out, mask, v.chatQueue))
        v.chatFeed.addIM(v.chatToId, gAgentID, std::string(), out); // (yours, in the lines: it went)
}

// The badge on the chat key hint: the messages to you while the line was closed.
void chatBadgeSync()
{
    View& v = gView;
    set(v.chatBadge, sschatfeed::badgeShown(v.chatOpen, v.chatUnread) ? v.chatUnread.badge() : std::string(), "chatBadge");
}

// Each frame while camera mode shows: the new lines of nearby chat in (through the feed, as the stream over the
// world takes them), the old ones out, the field's focus checked, the stack on its side.
void chatSync(F64 t)
{
    View& v = gView;
    set(v.chatShown, !v.barAway, "chatShown");
    if (v.chatOpen && (!v.chatShown || !chatFocused()))
        chatClose(); // the bar went out, or a click on another control took the keyboard
    set(v.chatRight, sscamchat::onRight(v.controlsOpen && v.studioOn, v.railRight), "chatRight");
    {
        // Beside a panel on its side the stream moves to the panel's inner edge (decision 9.3).
        const float bottom = v.H - sscamchat::baseBottom(v.controlsOpen && !v.barTop);
        const float top    = bottom - sscamchat::slotHeight() - float(sscamchat::kMaxLines) * 24.f;
        const std::string inset = llformat("%.0fdp", sscampanel::streamInset(v.chatRight, SSCameraPanels::shownRects(), v.W, top, bottom));
        set(v.chatL, v.chatRight ? std::string("auto") : inset, "chatL");
        set(v.chatR, v.chatRight ? inset : std::string("auto"), "chatR");
    }
    // what was said before camera mode began stays in the Chat panel (the feed's first read skips it)
    v.chatFeed.pullNearby(false, sscamchat::kMaxLines);
    if (!v.chatQueue.empty())
        ssNewUIChatFlushIM(v.chatQueue);
    const F64 dt = v.chatTickAt < 0.0 ? 0.0 : t - v.chatTickAt;
    v.chatTickAt = t;
    // Pointing at the lines, or typing, holds them: nothing vanishes under the pointer or the caret.
    const bool held = v.chatOpen || (v.context && within(v.context->GetHoverElement(), "chatlines"));
    v.chatFeed.stream().tick(dt, held);
    const bool refresh = t >= v.chatNextPresent; // (names that came in since, a theme switch: 4 Hz)
    if (refresh)
        v.chatNextPresent = t + 0.25;
    if (v.chatFeed.publish(refresh, v.chatOpen ? v.chatToId : LLUUID::null) && ssAssignChatRows(v.chatLines, v.chatFeed.rows()))
        dirty("chatLines");
    chatBadgeSync();
}

void buildHelp()
{
    View& v = gView;
    v.helpTitle = str("HelpTitle");
    v.changeKeysLabel = str("ChangeKeys");
    v.helpFooter = str("HelpFooter");
    // Each row's icon shows the part it is about: the left or right button, the wheel, the middle
    // press, or the on-screen shutter.
    v.helpMouse = { { str("MouseClick"), str("HelpClick"), false, "left" },
                    { str("MouseDoubleClick"), str("HelpDoubleClick"), false, "left" },
                    { str("MouseHold"), str("HelpHold"), false, "shutter" },
                    { str("MouseRightDrag"), str("HelpRightDrag"), false, "right" },
                    { str("MouseRightClick"), str("HelpRightClick"), false, "right" },
                    { str("MouseWheel"), str("HelpWheel"), false, "wheel" },
                    { str("MouseShiftWheel"), str("HelpShiftWheel"), false, "wheel" },
                    { str("MouseCtrlWheel"), str("HelpCtrlWheel"), false, "wheel" },
                    { str("MouseAltWheel"), str("HelpAltWheel"), false, "wheel" },
                    { str("MouseMiddle"), str("HelpMiddle"), false, "middle" } };
    const std::pair<const char*, const char*> keys[] = {
        { "camera_shoot", "KeyShoot" },      { "camera_af_on", "KeyFocus" },       { "camera_af_lock", "KeyLock" },
        { "camera_dof_preview", "KeyDepth" }, { "camera_q_menu", "KeyQuick" },      { "camera_review", "KeyReview" },
        { "camera_toggle_bar", "KeyBar" },    { "camera_chat", "KeyChat" },         { "camera_help", "KeyHelp" },
        { "camera_exit", "KeyExit" },
    };
    v.helpKeys.clear();
    for (const auto& [command, text] : keys)
    {
        const std::string k = key(command);
        if (!k.empty()) // an unbound command has nothing to show
            v.helpKeys.push_back({ k, str(text) });
    }
    dirty("helpMouse");
    dirty("helpKeys");
    dirty("helpTitle");
    dirty("helpFooter");
}

std::string sizeText()
{
    static const char* const formats[] = { "PNG", "JPEG", "BMP" };
    S32 w = 0, h = 0;
    SSCameraModel::outputSize(w, h);
    LLStringUtil::format_map_t args;
    args["[W]"]      = llformat("%d", w);
    args["[H]"]      = llformat("%d", h);
    // The format the shot is saved in: PNG whatever the setting when the layer carries alpha.
    args["[FORMAT]"] = formats[llclamp((S32)SSCameraModel::shotFormat(), 0, 2)];
    std::string s = str("SizeLabel");
    LLStringUtil::format(s, args);
    return s;
}

// The folder shots go to (its last two parts), or that the first shot asks for one.
std::string diskNote()
{
    const std::string dir = gSavedPerAccountSettings.getString("SnapshotBaseDir");
    if (dir.empty())
        return str("DiskAsks");
    std::string d = dir;
    while (!d.empty() && (d.back() == '/' || d.back() == '\\'))
        d.pop_back();
    const size_t last = d.find_last_of("/\\");
    const size_t prev = last == std::string::npos || last == 0 ? std::string::npos : d.find_last_of("/\\", last - 1);
    std::string tail = prev == std::string::npos ? d : d.substr(prev + 1);
    for (char& c : tail)
        if (c == '/' || c == '\\')
            c = '>';
    LLStringUtil::replaceString(tail, ">", " › ");
    return tail;
}

// ---- the file size after a shot (#703, decision 9.1) ----

unsigned warnLimitMB()
{
    return gSavedSettings.getU32("SLCameraModeWarnAbove");
}

// "2.8 MB" / "512 KB"; empty when the size is not known.
std::string sizeText(U64 bytes)
{
    bool mb = false;
    const std::string n = sscamsize::number((std::uint64_t)bytes, mb);
    if (n.empty())
        return std::string();
    LLStringUtil::format_map_t args;
    args["[N]"] = n;
    return LLTrans::getString(mb ? "CameraModeFileSizeMB" : "CameraModeFileSizeKB", args);
}

// "over your 4 MB limit" (the card: "Over your 4 MB limit"); empty when the shot is not over a limit.
std::string overText(U64 bytes, bool card)
{
    const unsigned limit = warnLimitMB();
    if (!sscamsize::isOver((std::uint64_t)bytes, limit))
        return std::string();
    LLStringUtil::format_map_t args;
    args["[N]"] = std::to_string(limit);
    return LLTrans::getString(card ? "CameraModeOverLimitCard" : "CameraModeOverLimit", args);
}

// The "Warn above" row of the size menu: its value.
std::string warnValueText()
{
    const unsigned limit = warnLimitMB();
    if (limit == 0)
        return LLTrans::getString("CameraModeWarnAboveOff");
    LLStringUtil::format_map_t args;
    args["[N]"] = std::to_string(limit);
    return LLTrans::getString("CameraModeWarnAboveValue", args);
}

// The size popover's lists, from the model; dirty only what changed.
void refreshSizePopover()
{
    View& v = gView;
    std::vector<Choice> aspects, sizes, formats;
    const U32 aspect = SSCameraModel::aspect();
    for (U32 i = 0; i < SSCameraExposure::ASPECT_COUNT; ++i)
        aspects.push_back({ i == 0 ? str("AspectAsSize") : std::string(SSCameraExposure::aspectLabel(i)), "", i == aspect });
    S32 bw = 0, bh = 0, ww = 0, wh = 0;
    SSCameraModel::outputBase(bw, bh);
    SSCameraModel::windowSize(ww, wh);
    // One row is on: Window when the size follows the window, else the preset it equals, else Custom.
    const bool follows = SSCameraModel::outputFollowsWindow();
    bool preset = false;
    sizes.push_back({ str("SizeWindow"), llformat("%d × %d", ww, wh), !v.customChosen && follows });
    preset |= sizes.back().on;
    for (const auto& sz : kSizes)
    {
        sizes.push_back({ llformat("%d × %d", sz[0], sz[1]), sz[0] >= 3840 ? str("SizeSlow") : std::string(),
                          !v.customChosen && !follows && bw == sz[0] && bh == sz[1] });
        preset |= sizes.back().on;
    }
    sizes.push_back({ str("SizeCustom"), "", !preset });
    // A layer with alpha is PNG: JPEG and BMP are dimmed (and say why) while it is the shot's layer.
    const U32 format = SSCameraModel::shotFormat();
    const bool locked = SSCameraModel::formatLocked();
    static const char* const names[] = { "PNG", "JPEG", "BMP" };
    for (U32 i = 0; i < 3; ++i)
        formats.push_back({ names[i], "", i == format, "", locked && i != format });
    auto same = [](const std::vector<Choice>& a, const std::vector<Choice>& b)
    {
        if (a.size() != b.size())
            return false;
        for (size_t i = 0; i < a.size(); ++i)
            if (a[i].label != b[i].label || a[i].note != b[i].note || a[i].on != b[i].on || a[i].off != b[i].off)
                return false;
        return true;
    };
    if (!same(aspects, v.aspects))
    {
        v.aspects = aspects;
        dirty("aspects");
    }
    if (!same(sizes, v.sizes))
    {
        v.sizes = sizes;
        dirty("sizes");
    }
    if (!same(formats, v.formats))
    {
        v.formats = formats;
        dirty("formats");
    }
    set(v.customOn, sizes.back().on, "customOn");
    set(v.formatLocked, locked, "formatLocked");
    set(v.keepProp, SSCameraModel::keepProportions(), "keepProp");
    set(v.rotateNote, llformat("%d × %d → %d × %d", (int)bw, (int)bh, (int)bh, (int)bw), "rotateNote");
    set(v.jpeg, format == 1, "jpeg");
    set(v.post, SSCameraModel::postEffects(), "post");
    // The fields follow the setting unless one is being typed in.
    if (!SSCameraView::textEditing())
    {
        set(v.customW, (int)bw, "customW");
        set(v.customH, (int)bh, "customH");
    }
    set(v.quality, (int)SSCameraModel::jpegQuality(), "quality");
    set(v.warnValue, warnValueText(), "warnValue");
}

// ---- the classic Snapshot window's options (layer, avatars, shot and disk options) ----

const SSCameraModel::Layer kLayers[] = { LLSnapshotModel::SNAPSHOT_TYPE_COLOR, LLSnapshotModel::SNAPSHOT_TYPE_DEPTH,
                                         LLSnapshotModel::SNAPSHOT_TYPE_AVATAR_TRANSPARENT, LLSnapshotModel::SNAPSHOT_TYPE_AVATAR_MASK_BLACK,
                                         LLSnapshotModel::SNAPSHOT_TYPE_AVATAR_MASK_WHITE };
// The scope menu's order is the classic combo's: All, Selected, Self only (values 2, 1, 0).
const U32 kScopes[] = { SNAPSHOT_AVATARS_ALL, SNAPSHOT_AVATARS_SELECTED, SNAPSHOT_AVATARS_SELF };

bool sameChoices(const std::vector<Choice>& a, const std::vector<Choice>& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].label != b[i].label || a[i].note != b[i].note || a[i].on != b[i].on || a[i].off != b[i].off || a[i].id != b[i].id)
            return false;
    return true;
}

// A bar button's text changed: its fit is measured again.
void setBarLabel(std::string& field, const std::string& value, const char* variable)
{
    if (field == value)
        return;
    field        = value;
    gView.fitPending = true;
    dirty(variable);
}

// The bar's layer button and the layer menu: the layer the next shot is taken in (Colors unless it goes to
// the disk, as the classic window), and why the format is PNG.
void refreshLayer()
{
    View& v = gView;
    const SSCameraModel::Layer chosen = SSCameraModel::chosenLayer();
    std::vector<Choice> layers;
    for (size_t i = 0; i < sizeof(kLayers) / sizeof(kLayers[0]); ++i)
        layers.push_back({ SSCameraModel::layerLabel(kLayers[i], false), "", kLayers[i] == chosen, llformat("layeropt-%d", (int)i) });
    if (!sameChoices(layers, v.layers))
    {
        v.layers = layers;
        dirty("layers");
    }
    setBarLabel(v.layerLabel, SSCameraModel::layerLabel(SSCameraModel::shotLayer(), true), "layerLabel");
    set(v.layerDim, !SSCameraModel::layersApply(), "layerDim");
    set(v.formatLocked, SSCameraModel::formatLocked(), "formatLocked");
}

// The bar's avatars button and the scope buttons of its chooser.
void refreshAvatars()
{
    View& v = gView;
    const U32 scope = SSCameraModel::avatarScope();
    static const char* const labels[]       = { "AvatarsAll", "AvatarsSelected", "AvatarsSelf" };
    static const char* const shortLabels[]  = { "AvatarsAllShort", "AvatarsSelectedShort", "AvatarsSelfShort" };
    static const char* const notes[]        = { "AvatarsNoteAll", "AvatarsNote", "AvatarsNoteSelf" };
    std::vector<Choice> scopes;
    int current = 0;
    for (int i = 0; i < 3; ++i)
    {
        scopes.push_back({ str(shortLabels[i]), "", kScopes[i] == scope, llformat("scope-%d", i) });
        if (kScopes[i] == scope)
            current = i;
    }
    if (!sameChoices(scopes, v.scopes))
    {
        v.scopes = scopes;
        dirty("scopes");
    }
    // The bar says the scope in a word; the chooser's title is the classic window's own label for it.
    setBarLabel(v.avatarsLabel, str(shortLabels[current]), "avatarsLabel");
    set(v.avatarsTitle, str(labels[current]), "avatarsTitle");
    set(v.scopeNote, str(notes[current]), "scopeNote");
    set(v.scopeSelected, scope == SNAPSHOT_AVATARS_SELECTED, "scopeSelected");
}

// The chooser's list: you, then the nearest avatars, ticked as the classic picker has them (the same
// state: gSnapshotSelectedAvatars / gSnapshotSelectedSelf), narrowed by the filter.
void refreshPicker()
{
    View& v = gView;
    if (v.popup != "avatars" || !v.scopeSelected)
        return;
    v.pickerStale = false;
    v.nextPicker  = now() + 1.0;
    v.pickAll     = snapshotGatherNearbyAvatars([](const LLUUID&, const LLAvatarName&) { gView.pickerStale = true; });
    std::string filter = v.pickFilter;
    LLStringUtil::toLower(filter);
    std::vector<Choice> rows;
    std::vector<LLUUID> ids;
    for (const LLSnapshotNearbyAvatar& info : v.pickAll)
    {
        std::string name;
        if (info.self)
        {
            std::string full = info.displayName;
            if (!info.userName.empty() && info.userName != info.displayName)
                full += " (" + info.userName + ")";
            LLStringUtil::format_map_t args;
            args["[NAME]"] = full;
            name = LLTrans::getString("CameraModeAvatarsSelfName", args);
        }
        else
            name = snapshotPickerName(info);
        if (!filter.empty())
        {
            std::string lower = name;
            LLStringUtil::toLower(lower);
            if (lower.find(filter) == std::string::npos)
                continue;
        }
        rows.push_back({ name, llformat("%.1f m", info.distance), snapshotPickerTicked(info.id), llformat("avrow-%d", (int)rows.size()) });
        ids.push_back(info.id);
    }
    v.pickIds = ids;
    if (!sameChoices(rows, v.pickRows))
    {
        v.pickRows = rows;
        dirty("pickRows");
    }
}

// The shot options menu (antialias, HUDs, the photo filter).
void refreshOptions()
{
    View& v = gView;
    set(v.aa, SSCameraModel::antialias(), "aa");
    set(v.huds, SSCameraModel::hudInShot(), "huds");
    set(v.filterOff, SSCameraModel::shotLayer() != LLSnapshotModel::SNAPSHOT_TYPE_COLOR, "filterOff");
    set(v.filterValue, SSCameraModel::filter().empty() ? str("NoFilter") : SSCameraModel::filter(), "filterValue");
}

// The disk menu (file name, folder, mattes, HDR copy).
void refreshDisk()
{
    View& v = gView;
    const std::string pattern = SSCameraModel::fileNamePattern();
    std::vector<Choice> patterns;
    bool preset = false;
    for (const auto& [label, value] : SSCameraModel::namePatterns())
    {
        const bool on = value == pattern && !v.patternCustom;
        preset |= value == pattern;
        patterns.push_back({ label, "", on });
    }
    const bool custom = v.patternCustom || !preset;
    patterns.push_back({ str("NameCustom"), "", custom });
    if (!sameChoices(patterns, v.patterns))
    {
        v.patterns = patterns;
        dirty("patterns");
    }
    set(v.customPattern, custom, "customPattern");
    set(v.patternExample, pattern, "patternExample");
    if (!SSCameraView::textEditing())
        set(v.namePattern, pattern, "namePattern");
    const std::string folder = SSCameraModel::snapshotFolder();
    set(v.folderPath, folder.empty() ? str("FolderUnset") : folder, "folderPath");
    set(v.mattes, SSCameraModel::saveMattes(), "mattes");
    set(v.hdrShown, SSCameraModel::hdrAvailable(), "hdrShown");
    set(v.hdrOn, SSCameraModel::saveHdrCopy(), "hdrOn");
}

// Everything the options show, for the menu that is open (the rest follows at 4 Hz in sync).
void refreshClassicOptions()
{
    View& v = gView;
    refreshLayer();
    refreshAvatars();
    if (v.popup == "avatars")
        refreshPicker();
    else if (v.popup == "opt")
        refreshOptions();
    else if (v.popup == "disk")
        refreshDisk();
}

// The bar's destination button and the save-to menu's rows, from the model.
void refreshDestination()
{
    View& v = gView;
    const int dest = (int)SSCameraModel::destination();
    static const char* const labels[] = { "SaveToDisk", "SaveToInventory", "ShareToProfile", "SendByEmail" };
    set(v.dest, dest, "dest");
    const std::string label = str(labels[dest]);
    if (label != v.saveLabel)
    {
        v.saveLabel  = label;
        v.fitPending = true;
        dirty("saveLabel");
    }
    LLStringUtil::format_map_t args;
    args["[COST]"] = llformat("%d", SSCameraModel::inventoryCost());
    set(v.inventoryNote, LLTrans::getString("CameraModeInventoryNote", args), "inventoryNote");
}

void closeSendCard()
{
    View& v = gView;
    SSCameraModel::discardPending(); // (nothing when it was sent)
    if (v.context)
        if (Rml::Element* focus = v.context->GetFocusElement())
            focus->Blur();
    set(v.sendOpen, false, "sendOpen");
    set(v.sendError, std::string(), "sendError");
}

// The card's main button (and Enter): send the waiting shot, or say what is missing.
void sendGo()
{
    View& v = gView;
    LLSD params;
    params["dont_ask"] = v.sendDontAsk;
    params["caption"]  = v.sendCaption;
    params["location"] = v.sendLocation;
    params["to"]       = v.sendTo;
    params["from"]     = v.sendFrom;
    params["subject"]  = v.sendSubject;
    params["message"]  = v.sendMessage;
    const std::string error = SSCameraModel::commitPending(params);
    set(v.sendError, error, "sendError");
    if (error.empty())
        closeSendCard();
}

// A shot to the inventory or the profile asks first (until "don't ask again this session"); an
// e-mail asks for the address every time.
void openSendCard(U32 dest, S32 cost)
{
    View& v = gView;
    static const char* const titles[] = { "", "SendInventoryTitle", "SendProfileTitle", "SendEmailTitle" };
    static const char* const texts[]  = { "", "SendInventoryText", "SendProfileText", "SendEmailText" };
    static const char* const gos[]    = { "", "SendInventoryGo", "SendProfileGo", "SendEmailGo" };
    const U32 d = llmin(dest, 3u);
    LLStringUtil::format_map_t args;
    args["[COST]"] = llformat("%d", cost);
    set(v.sendDest, (int)d, "sendDest");
    set(v.sendTitle, str(titles[d]), "sendTitle");
    set(v.sendText, LLTrans::getString(std::string("CameraMode") + texts[d], args), "sendText");
    set(v.sendGoLabel, str(gos[d]), "sendGoLabel");
    set(v.sendError, std::string(), "sendError");
    set(v.sendDontAsk, false, "sendDontAsk");
    // Each card starts clean: no caption, message or location from the last one (a personal
    // message never goes to the next person); only the last address is offered again.
    set(v.sendCaption, std::string(), "sendCaption");
    set(v.sendLocation, false, "sendLocation");
    set(v.sendMessage, std::string(), "sendMessage");
    set(v.sendSubject, str("EmailSubjectDefault"), "sendSubject");
    if (d == SSCameraModel::DEST_EMAIL)
    {
        set(v.sendTo, SSCameraModel::lastEmailTo(), "sendTo");
        // The sender's name, as the classic postcard has it (your name unless you change it).
        std::string from;
        LLAgentUI::buildFullname(from);
        set(v.sendFrom, from, "sendFrom");
    }
    set(v.helpOpen, false, "helpOpen");
    set(v.popup, std::string(), "popup");
    set(v.sendOpen, true, "sendOpen");
}

// Camera mode's Menu (decision 9.3): the panels that work over the camera (sscampanel::menuRows: Inventory first,
// no Photo Studio row), each with its key from play; a row that cannot open says why (rule 6.2).
void refreshPanels()
{
    View& v = gView;
    std::vector<PanelItem> rows;
    for (const sscampanel::Row& r : sscampanel::menuRows(SSCameraPanels::avail()))
    {
        PanelItem p;
        const bool inventory = r.panel == sscampanel::Panel::Inventory;
        p.id    = inventory ? "panel-inventory" : "panel-chat";
        p.label = str(inventory ? "PanelInventory" : "PanelChat");
        p.icon  = inventory ? "inventory" : "chat";
        p.key   = inventory ? ssbar::keycap(SLKeyCommands::instance().getMenuBindingString("viewer", "Inventory")) : std::string();
        p.off   = r.off;
        p.why   = r.why == sscampanel::Why::NoPanels ? str("PanelNoPanels") : r.why == sscampanel::Why::Blocked ? str("PanelBlocked") : std::string();
        rows.push_back(p);
    }
    if (rows != v.panels)
    {
        v.panels.swap(rows);
        dirty("panels");
    }
}

void openPopup(const std::string& which)
{
    View& v = gView;
    // A field being typed in lets go when every popover closes, and the colour popover's hex field when another
    // opens (it would keep the keys, hidden). First: the hex field commits to its row before the row lets go.
    if (v.context)
        if (Rml::Element* focus = v.context->GetFocusElement())
            if (which.empty() || (which != "colour" && focus->GetId() == "colourhex"))
                focus->Blur();
    if (which == "menu")
        refreshPanels();
    if (which == "size")
    {
        v.customChosen = false;
        refreshSizePopover();
    }
    else if (which == "saveto")
        set(v.diskNote, diskNote(), "diskNote");
    else if (which == "avatars")
        set(v.pickFilter, std::string(), "pickFilter");
    else if (which == "disk")
        v.patternCustom = false;

    if (which != "colour" && !v.colourRowId.empty())
    {
        set(v.colourRowId, std::string(), "colourRowId"); // the colour popover's swatch lets go with it
        v.colourSec = v.colourRow = v.colourDrag = -1;
    }
    if (!which.empty())
        set(v.helpOpen, false, "helpOpen");
    set(v.popup, which, "popup");
    refreshClassicOptions();
}

// The strip's cells and the chips, from the model; dirty only what changed.
void refreshControls()
{
    View& v = gView;
    std::vector<StripCell> cells;
    cells.reserve(kCellCount);
    for (size_t i = 0; i < kCellCount; ++i)
    {
        const SSCameraModel::Cell c = SSCameraModel::cell(kCells[i]);
        cells.push_back({ llformat("cell-%d", (int)i), c.value, c.unit, c.name, c.off, c.marked });
    }
    bool same = cells.size() == v.cells.size();
    for (size_t i = 0; same && i < cells.size(); ++i)
        same = cells[i].value == v.cells[i].value && cells[i].unit == v.cells[i].unit && cells[i].name == v.cells[i].name
               && cells[i].off == v.cells[i].off && cells[i].marked == v.cells[i].marked;
    if (!same)
    {
        v.cells = std::move(cells);
        dirty("cells");
    }
    const U32 grid = SSCameraModel::grid();
    LLStringUtil::format_map_t args;
    args["[NAME]"] = LLTrans::getString(llformat("CameraModeGridChip%u", grid));
    set(v.gridTitle, LLTrans::getString("CameraModeGridTitle", args), "gridTitle");
    std::vector<Choice> grids;
    for (U32 i = 0; i < SSCameraExposure::GRID_COUNT; ++i)
        grids.push_back({ LLTrans::getString(llformat("CameraModeGrid%u", i)), "", i == grid, llformat("gridopt-%u", i) });
    bool sameGrids = grids.size() == v.grids.size();
    for (size_t i = 0; sameGrids && i < grids.size(); ++i)
        sameGrids = grids[i].on == v.grids[i].on && grids[i].label == v.grids[i].label;
    if (!sameGrids)
    {
        v.grids = grids;
        dirty("grids");
    }
    set(v.levelOn, SSCameraModel::level(), "levelOn");
    set(v.studioOn, SSCameraRail::open(), "studioOn");
    set(v.flashOn, SSCameraModel::flashOn(), "flashOn");
}

// The quick settings grid: the Q menu's items, as value + plain word (mode and ISO as the strip
// shows them).
void refreshQuick()
{
    View& v = gView;
    const std::vector<std::string>& items = SSCameraModel::qItems();
    std::vector<StripCell> cells;
    for (size_t i = 0; i < items.size(); ++i)
    {
        StripCell c;
        c.id = llformat("qcell-%d", (int)i);
        if (i == 0 || i == 1)
        {
            const SSCameraModel::Cell m = SSCameraModel::cell(i == 0 ? SSCameraModel::Value::Mode : SSCameraModel::Value::ISO);
            c.value = m.value;
            c.name  = m.name;
        }
        else
        {
            c.value = SSCameraModel::qValue((S32)i);
            c.name  = LLTrans::getString(llformat("CameraModeQName%d", (int)i));
        }
        c.marked = (int)i == v.qSel;
        cells.push_back(c);
    }
    bool same = cells.size() == v.qcells.size();
    for (size_t i = 0; same && i < cells.size(); ++i)
        same = cells[i].value == v.qcells[i].value && cells[i].name == v.qcells[i].name && cells[i].marked == v.qcells[i].marked;
    if (!same)
    {
        v.qcells = std::move(cells);
        dirty("qcells");
    }
}

// Opens the quick settings with its top-left at (left, top) dp, kept inside the window.
void showQuick(float left, float top)
{
    View& v = gView;
    if (v.qhints.empty())
    {
        v.qhints = { { str("MouseWheel"), str("QChange") }, { str("MouseClick"), str("QNext") }, { key("camera_exit"), str("QClose") } };
        dirty("qhints");
    }
    refreshQuick();
    openPopup("quick");
    const float w = 480.f, h = 150.f;
    if (Rml::Element* e = v.document->GetElementById("quick"))
    {
        e->SetProperty("left", llformat("%.1fdp", llclamp(left, 8.f, llmax(8.f, v.W - w - 8.f))));
        e->SetProperty("top", llformat("%.1fdp", llclamp(top, 8.f, llmax(8.f, v.H - h - 8.f))));
    }
}

std::string shotSource(U32 serial, const char* kind)
{
    return llformat("llext:camshot/%u/%s", serial, kind);
}

// The review's index of a shot, or -1.
int shotIndex(U32 serial)
{
    for (size_t i = 0; i < SSCameraReview::count(); ++i)
        if (SSCameraReview::serial(i) == serial)
            return (int)i;
    return -1;
}

// "llext:camshot/<serial>/thumb|preview": the session's shots as RmlUi textures. RmlUi owns
// them (its own upload, released with Rml::ReleaseTexture): an engine texture sampled in place
// can be re-uploaded or freed by texture streaming while the overlay still draws it.
Rml::TextureHandle shotTexture(SSRmlUiVK& vk, Rml::Vector2i& size, const std::string& source)
{
    unsigned serial = 0;
    char     kind[16] = {};
    if (std::sscanf(source.c_str(), "llext:camshot/%u/%15s", &serial, kind) != 2)
        return 0;
    const int i = shotIndex(serial);
    if (i < 0)
        return 0;
    const LLImageRaw* raw = std::string(kind) == "preview" ? SSCameraReview::preview((size_t)i) : SSCameraReview::thumbnail((size_t)i);
    if (!raw || !raw->getData() || raw->getWidth() <= 0 || raw->getHeight() <= 0)
        return 0;
    const S32 w = raw->getWidth(), h = raw->getHeight(), comps = raw->getComponents();
    std::vector<Rml::byte> rgba;
    try
    {
        rgba.resize((size_t)w * (size_t)h * 4);
    }
    catch (const std::bad_alloc&)
    {
        return 0;
    }
    // LLImageRaw rows run bottom-up; RmlUi wants them top-down, RGBA (opaque). A shot with an alpha
    // channel (the transparent avatar layer) is laid over a checkerboard here, so the review shows what
    // is transparent instead of the colour under it: the saved file keeps its alpha.
    const U8* src = raw->getData();
    const S32 cell = llmax(4, llmax(w, h) / 40);
    for (S32 y = 0; y < h; ++y)
    {
        const U8*  row = src + (size_t)(h - 1 - y) * (size_t)w * (size_t)comps;
        Rml::byte* out = rgba.data() + (size_t)y * (size_t)w * 4;
        for (S32 x = 0; x < w; ++x, row += comps, out += 4)
        {
            out[0] = row[0];
            out[1] = comps >= 3 ? row[1] : row[0];
            out[2] = comps >= 3 ? row[2] : row[0];
            out[3] = 255;
            if (comps == 4)
            {
                // Straight alpha over the checkerboard's two greys.
                const U32 back = (((x / cell) + (y / cell)) & 1) ? 0x66 : 0x99;
                const U32 a    = row[3];
                for (int c = 0; c < 3; ++c)
                    out[c] = (Rml::byte)((out[c] * a + back * (255 - a) + 127) / 255);
            }
        }
    }
    size = { int(w), int(h) };
    return vk.GenerateTexture(Rml::Span<const Rml::byte>(rgba.data(), rgba.size()), size);
}

void releaseShot(U32 serial)
{
    Rml::ReleaseTexture(shotSource(serial, "thumb"));
    Rml::ReleaseTexture(shotSource(serial, "preview"));
}

void fillCard(int i)
{
    View& v = gView;
    if (i < 0)
    {
        set(v.cardOpen, false, "cardOpen");
        return;
    }
    v.cardSerial = SSCameraReview::serial((size_t)i);
    S32 w = 0, h = 0;
    SSCameraReview::imageSize((size_t)i, w, h);
    const std::string& p = SSCameraReview::path((size_t)i);
    const size_t dot = p.find_last_of('.');
    std::string type = dot == std::string::npos ? std::string() : p.substr(dot + 1);
    LLStringUtil::toUpper(type);
    set(v.cardSrc, SSCameraReview::preview((size_t)i) ? shotSource(v.cardSerial, "preview") : std::string(), "cardSrc");
    set(v.cardH, llformat("%.1fdp", 300.f * (float)h / (float)llmax(w, 1)), "cardH");
    LLStringUtil::format_map_t args;
    args["[TIME]"] = SSCameraReview::timeTaken((size_t)i);
    set(v.cardTitle, LLTrans::getString("CameraModeShotTitle", args), "cardTitle");
    const U64 bytes = SSCameraReview::bytes((size_t)i);
    set(v.cardMeta, sscamsize::join({ sscamsize::pixels(w, h), type, sizeText(bytes) }), "cardMeta"); // 1920 × 1080 · PNG · 2.8 MB
    set(v.cardOver, overText(bytes, true), "cardOver");
    set(v.cardLabel, SSCameraReview::label((size_t)i), "cardLabel");
    std::vector<Bar> bars;
    if (const F32* hist = SSCameraReview::histogram((size_t)i))
        for (size_t b = 0; b < SSCameraReview::HIST_BINS; ++b)
            bars.push_back({ llformat("%d%%", llclamp(ll_round(hist[b] * 100.f), 1, 100)) });
    v.bars = std::move(bars);
    dirty("bars");
    v.cardMore = false;
    dirty("cardMore");
    set(v.cardOpen, true, "cardOpen");
}

// The thumbnails (the newest that fit, then "+N") and the card, from the review; textures of
// shots that left the review are let go.
void refreshReview()
{
    View& v = gView;
    const size_t n = SSCameraReview::count();
    std::vector<U32> live;
    for (size_t i = 0; i < n; ++i)
        live.push_back(SSCameraReview::serial(i));
    for (U32 serial : v.exposed)
        if (std::find(live.begin(), live.end(), serial) == live.end())
            releaseShot(serial);
    v.exposed = live;
    std::vector<Thumb> thumbs;
    size_t shown = 0;
    for (size_t k = 0; k < n && shown < kMaxThumbs; ++k)
    {
        const size_t i = n - 1 - k; // newest first, laid out oldest to newest
        if (!SSCameraReview::thumbnail(i))
            continue;
        thumbs.insert(thumbs.begin(), { shotSource(SSCameraReview::serial(i), "thumb"), (int)i,
                                        v.cardOpen && SSCameraReview::serial(i) == v.cardSerial,
                                        sscamsize::isOver((std::uint64_t)SSCameraReview::bytes(i), warnLimitMB()) });
        ++shown;
    }
    if (thumbs != v.thumbs)
    {
        v.thumbs = std::move(thumbs);
        dirty("thumbs");
    }
    set(v.moreShots, n > shown ? llformat("+%d", (int)(n - shown)) : std::string(), "moreShots");
    if (v.cardOpen && shotIndex(v.cardSerial) < 0)
        fillCard(n ? (int)n - 1 : -1); // its shot went: the newest, or none
}

// Show in folder / Delete when the file is gone: say so.
bool fileThere(int i)
{
    const std::string& p = i >= 0 ? SSCameraReview::path((size_t)i) : std::string();
    if (!p.empty() && LLFile::isfile(p))
        return true;
    SSCameraModel::toast(LLTrans::getString("CameraModeFileGone"));
    return false;
}

// The saved camera setups and a name to save the next one under.
void refreshPresets(bool suggestName)
{
    View& v = gView;
    std::vector<Choice> list;
    for (const std::string& name : SSCameraPresets::list())
        list.push_back({ name, "", name == v.presetArmed });
    v.presets = std::move(list);
    dirty("presets");
    if (suggestName)
    {
        for (int i = 1;; ++i)
        {
            LLStringUtil::format_map_t args;
            args["[N]"] = llformat("%d", i);
            const std::string name = LLTrans::getString("CameraModePresetDefault", args);
            bool taken = false;
            for (const Choice& c : v.presets)
                taken |= c.label == name;
            if (!taken)
            {
                set(v.presetName, name, "presetName");
                break;
            }
        }
    }
}

std::string presetMessage(const char* name, const std::string& preset)
{
    LLStringUtil::format_map_t args;
    args["[NAME]"] = preset;
    return LLTrans::getString(std::string("CameraMode") + name, args);
}

// What the strip cell under the pointer does, in plain words: the strings' base name.
const char* tipFor(SSCameraModel::Value value)
{
    switch (value)
    {
        case SSCameraModel::Value::Mode:
        {
            static const char* const modes[] = { "TipModeP", "TipModeAv", "TipModeTv", "TipModeM" };
            return modes[llmin(SSCameraModel::exposureMode(), 3u)];
        }
        case SSCameraModel::Value::Shutter: return "TipShutter";
        case SSCameraModel::Value::Aperture: return "TipAperture";
        case SSCameraModel::Value::EV: return SSCameraModel::exposureMode() == SSCameraExposure::MODE_MANUAL ? "TipMeter" : "TipEV";
        case SSCameraModel::Value::ISO: return "TipISO";
        case SSCameraModel::Value::WB: return "TipWB";
        case SSCameraModel::Value::Focal: return "TipFocal";
        case SSCameraModel::Value::Focus: return "TipFocus";
        case SSCameraModel::Value::Drive: return "TipDrive";
        default: return "";
    }
}

// The rail's rows explain themselves too: their tip by the row's label (or its first button).
const char* railTip(const RailRow& r)
{
    if (!r.tip.empty())
    {
        static std::string s_tip; // the Lighting rows name their own tip (strings.xml: CameraModeTipRail<tip>...)
        s_tip = "TipRail" + r.tip;
        return s_tip.c_str();
    }
    static const std::pair<const char*, const char*> keys[] = {
        { "Look", "TipRailLook" },           { "Colour grade", "TipRailColourGrade" }, { "Contrast", "TipRailContrast" },
        { "Saturation", "TipRailSaturation" }, { "Vibrance", "TipRailVibrance" },     { "Brightness", "TipRailBrightness" },
        { "Tint", "TipRailTint" },           { "Hold the sky", "TipRailHoldSky" },    { "Time of day", "TipRailTimeOfDay" },
        { "Sunrise", "TipRailSkyPresets" },  { "Aurora", "TipRailAurora" },           { "Haze start", "TipRailHazeStart" },
        { "Haze opacity", "TipRailHazeOpacity" }, { "Haze: automatic", "TipRailHazeAuto" }, { "Sun shafts", "TipRailSunShafts" },
        { "Water mist", "TipRailWaterMist" }, { "Effects (FX)", "TipRailEffects" },   { "FX preset", "TipRailFxPreset" },
        { "Bloom", "TipRailBloom" },         { "Lens flare", "TipRailLensFlare" },    { "Vignette", "TipRailVignette" },
        { "Film grain", "TipRailFilmGrain" }, { "Sharpen", "TipRailSharpen" },        { "Shadows", "TipRailShadows" },
        { "Ambient occlusion", "TipRailAmbientOcclusion" }, { "God rays", "TipRailGodRays" },
        { "Draw distance", "TipRailDrawDistance" }, { "Avatars in shot", "TipRailAvatarsInShot" }, { "View", "TipRailView" },
        { "Rear", "TipRailCameraViews" },
    };
    const std::string& label = r.label.empty() && !r.buttons.empty() ? r.buttons.front() : r.label;
    for (const auto& [l, k] : keys)
        if (label == l)
            return k;
    return "";
}

// A tip part ("Title", "What", "Low", "High", "Click"); empty when that tip has none.
std::string tipPart(const char* base, const char* part)
{
    std::string out;
    LLStringUtil::format_map_t args;
    args["[DEPTH_KEY]"] = key("camera_dof_preview");
    args["[SHOOT_KEY]"] = key("camera_shoot");
    if (*base && !LLTrans::findString(out, std::string("CameraMode") + base + part, args))
        out.clear();
    return out;
}

// "rrow-3-2" / "rtrack-3-2" -> section 3, row 2.
bool railIds(const std::string& id, int& section, int& row)
{
    const size_t dash = id.find('-');
    return dash != std::string::npos && std::sscanf(id.c_str() + dash + 1, "%d-%d", &section, &row) == 2;
}

// The colour popover's hex field has the keyboard.
bool hexTyping()
{
    Rml::Element* focus = gView.context ? gView.context->GetFocusElement() : nullptr;
    return focus && focus->GetOwnerDocument() == gView.document && focus->GetId() == "colourhex";
}

// Enter or leaving the hex field: a colour applies to the row; anything else shows the error and keeps the
// colour (rule 4.9: the text stays as typed).
void hexCommit()
{
    View& v = gView;
    v.hex.text = v.hexText;
    int c[3] = { 0, 0, 0 };
    if (sscamlight::hexCommit(v.hex, c) == sscamlight::HexCommit::Apply && v.colourSec >= 0 && v.colourRow >= 0)
    {
        const double rgb[3] = { sscamlight::fractionOfByte(c[0]), sscamlight::fractionOfByte(c[1]), sscamlight::fractionOfByte(c[2]) };
        SSCameraRail::setColour((size_t)v.colourSec, (size_t)v.colourRow, rgb);
    }
    set(v.hexText, v.hex.text, "hexText");
    set(v.hexError, v.hex.error, "hexError");
}

// The colour popover: its row's channels, and its place beside the rail, level with the row. It closes when its row is gone
// (the section folded, the row greyed, the rail closed).
void refreshColour()
{
    View& v = gView;
    if (v.popup != "colour")
        return;
    double rgb[3];
    const bool shows = v.controlsOpen && v.studioOn && !v.barAway;
    if (!shows || v.colourSec < 0 || v.colourRow < 0 || !SSCameraRail::sectionOpen((size_t)v.colourSec)
        || !SSCameraRail::colourOf((size_t)v.colourSec, (size_t)v.colourRow, rgb))
    {
        v.colourSec = v.colourRow = v.colourDrag = -1;
        set(v.colourRowId, std::string(), "colourRowId");
        openPopup(std::string());
        return;
    }
    std::vector<ColourCh> channels;
    for (int c = 0; c < 3; ++c)
    {
        ColourCh ch;
        ch.row   = llformat("crow-%d", c);
        ch.track = llformat("ctrack-%d", c);
        ch.name  = str(c == 0 ? "ColourRed" : c == 1 ? "ColourGreen" : "ColourBlue");
        ch.w     = llformat("%d%%", ll_round((F32)sscamlight::byteOf(rgb[c]) * 100.f / 255.f));
        ch.value = llformat("%d", sscamlight::byteOf(rgb[c]));
        channels.push_back(std::move(ch));
    }
    bool same = channels.size() == v.colourCh.size();
    for (size_t i = 0; same && i < channels.size(); ++i)
        same = channels[i].w == v.colourCh[i].w && channels[i].value == v.colourCh[i].value && channels[i].name == v.colourCh[i].name;
    if (!same)
    {
        v.colourCh = std::move(channels);
        dirty("colourCh");
    }
    set(v.colourHex, sscamlight::hexOf(sscamlight::byteOf(rgb[0]), sscamlight::byteOf(rgb[1]), sscamlight::byteOf(rgb[2])), "colourHex");
    // The hex field reads the colour, unless it is being typed in.
    sscamlight::hexFollow(v.hex, sscamlight::byteOf(rgb[0]), sscamlight::byteOf(rgb[1]), sscamlight::byteOf(rgb[2]), hexTyping());
    if (!hexTyping())
        set(v.hexText, v.hex.text, "hexText");
    set(v.hexError, v.hex.error, "hexError");
    // Beside the rail, level with its row.
    Rml::Element* pop  = v.document ? v.document->GetElementById("colourpop") : nullptr;
    Rml::Element* rail = v.document ? v.document->GetElementById("rail") : nullptr;
    Rml::Element* row  = v.document ? v.document->GetElementById(v.colourRowId) : nullptr;
    if (pop && rail && row && v.density > 0.f && v.k > 0.f)
    {
        const float px   = v.density * v.k;
        const float top  = llclamp(row->GetAbsoluteTop() / px - 8.f, 8.f, llmax(8.f, v.H - 140.f));
        const std::string placed = llformat("%.1f|%d", top, (int)v.railRight);
        if (pop->GetAttribute<Rml::String>("data-placed", "") != placed)
        {
            pop->SetAttribute("data-placed", placed);
            pop->SetProperty("top", llformat("%.1fdp", top));
            pop->SetProperty(v.railRight ? "right" : "left", "308dp");
            pop->SetProperty(v.railRight ? "left" : "right", "auto");
        }
    }
}

// A channel slider follows the pointer across its track.
void colourDragTo(S32 x)
{
    View& v = gView;
    Rml::Element* track = v.document && v.colourDrag >= 0 ? v.document->GetElementById(llformat("ctrack-%d", v.colourDrag)) : nullptr;
    if (!track || v.density <= 0.f || v.colourSec < 0)
        return;
    const float left  = track->GetAbsoluteLeft();
    const float width = track->GetClientWidth();
    if (width <= 0.f)
        return;
    SSCameraRail::setColourChannel((size_t)v.colourSec, (size_t)v.colourRow, v.colourDrag, ((float)x * v.density - left) / width);
}

// The rail's sections and rows from SSCameraRail (only while it shows); dirty when anything changed.
void refreshRail()
{
    View& v = gView;
    set(v.railRight, SSCameraRail::dockedRight(), "railRight");
    std::vector<RailSec> rail;
    std::string sig;
    for (size_t si = 0; si < SSCameraRail::sectionCount(); ++si)
    {
        RailSec sec;
        sec.title  = SSCameraRail::sectionTitle(si);
        sec.open   = SSCameraRail::sectionOpen(si);
        sec.setups = sec.open && si == SSCameraRail::cameraSection();
        sec.reset  = SSCameraRail::sectionHasReset(si);
        std::string resetWhy;
        sec.resetOn = !sec.reset || SSCameraRail::sectionResetEnabled(si, &resetWhy);
        if (sec.reset)
            v.lightResetWhy = resetWhy;
        sig += sec.title + (sec.open ? "+" : "-") + (sec.reset ? (sec.resetOn ? "r" : "R") : "");
        if (sec.open)
        {
            const std::vector<SSCameraRail::RowData> rows = SSCameraRail::rows(si);
            for (size_t ri = 0; ri < rows.size(); ++ri)
            {
                const SSCameraRail::RowData& d = rows[ri];
                RailRow r;
                r.id      = llformat("rrow-%d-%d", (int)si, (int)ri);
                r.track   = llformat("rtrack-%d-%d", (int)si, (int)ri);
                r.label   = d.label;
                r.value   = d.value;
                r.w       = llformat("%d%%", ll_round(d.fraction * 100.f));
                r.kind    = d.kind;
                r.on      = d.on;
                r.enabled = d.enabled;
                r.changed = d.changed;
                r.why     = d.why;
                r.buttons = d.buttons;
                r.colour  = d.colour;
                r.tip     = d.tip;
                sig += r.label + "|" + r.value + "|" + r.w + (r.on ? "1" : "0") + (r.enabled ? "e" : "d") + (r.changed ? "c" : "") + r.colour;
                for (const std::string& b : r.buttons)
                    sig += b;
                sec.rows.push_back(std::move(r));
            }
        }
        rail.push_back(std::move(sec));
    }
    if (sig != v.railSignature)
    {
        v.railSignature = sig;
        v.rail          = std::move(rail);
        dirty("rail");
    }
    refreshColour();
}

// The rail stops above the strip, hints and tips when one of them would run under it (they stay
// centred on the window, in line with the bar).
void fitRail()
{
    View& v = gView;
    Rml::Element* rail = v.document->GetElementById("rail");
    if (!rail)
        return;
    const float railL = rail->GetAbsoluteLeft(), railR = railL + rail->GetOffsetWidth();
    bool under = false;
    for (const char* id : { "strip", "hintpill", "tippill" })
        if (Rml::Element* e = v.document->GetElementById(id))
        {
            const float l = e->GetAbsoluteLeft(), r = l + e->GetOffsetWidth();
            if (e->GetOffsetWidth() > 0.f && r > railL && l < railR)
                under = true;
        }
    set(v.railShort, under, "railShort");
}

// A slider follows the pointer across its track.
void railDragTo(S32 x)
{
    View& v = gView;
    Rml::Element* track = v.document ? v.document->GetElementById(llformat("rtrack-%d-%d", v.railDragSec, v.railDragRow)) : nullptr;
    if (!track || v.density <= 0.f)
        return;
    const float left  = track->GetAbsoluteLeft();
    const float width = track->GetClientWidth();
    if (width <= 0.f)
        return;
    SSCameraRail::setFraction((size_t)v.railDragSec, (size_t)v.railDragRow, ((float)x * v.density - left) / width);
}

void place(const char* id, float left, float top, float w, float h)
{
    if (Rml::Element* e = gView.document->GetElementById(id))
    {
        e->SetProperty("display", "block");
        e->SetProperty("left", llformat("%.2fdp", left));
        e->SetProperty("top", llformat("%.2fdp", top));
        e->SetProperty("width", llformat("%.2fdp", w));
        e->SetProperty("height", llformat("%.2fdp", h));
    }
}

void hide(const char* id)
{
    if (Rml::Element* e = gView.document->GetElementById(id))
        e->SetProperty("display", "none");
}

// The crop mask, grid, level, tilt knob and AF point from the model, in dp from the top-left.
void updateFinder()
{
    View& v = gView;
    Finder f;
    f.frame = SSCameraModel::frame();
    // Quick shot is the picture alone (board 21): the grid, level and tilt come with Controls.
    f.grid  = !v.controlsOpen ? (U32)SSCameraExposure::GRID_OFF
              : v.gridPreview >= 0 ? (U32)v.gridPreview : SSCameraModel::grid();
    f.level = v.controlsOpen && SSCameraModel::level();
    f.tilt  = v.controlsOpen;
    f.manual = SSCameraModel::manualFocus();
    f.inFrame = SSCameraModel::afInFrame();
    F32 roll = 0.f, pitch = 0.f;
    SSCameraModel::levelAngles(roll, pitch);
    f.roll10  = ll_round(roll * RAD_TO_DEG * 10.f);
    f.pitch10 = ll_round(pitch * RAD_TO_DEG * 10.f);
    f.levelOk = fabsf(roll) < SSCameraModel::levelTolerance();
    SSCameraModel::afPoint(f.afX, f.afY);
    f.locked = SSCameraModel::focusLocked();
    f.rootH = ll_round(v.H * 100.f);
    // What the tilt pill keeps clear of: the Photo Studio rail (above the finder) and the value strip.
    sscamfinder::Rect panels[2];
    if (v.density > 0.f)
    {
        const float px = v.density * v.k; // pixels per dp
        const bool  shown[2] = { v.controlsOpen && v.studioOn && !v.barAway, v.controlsOpen && !v.barAway };
        const char* ids[2]   = { "rail", "strip" };
        for (int i = 0; i < 2; ++i)
            if (Rml::Element* e = shown[i] ? v.document->GetElementById(ids[i]) : nullptr)
                if (e->GetOffsetWidth() > 0.f)
                    panels[i] = { e->GetAbsoluteLeft() / px, e->GetAbsoluteTop() / px, e->GetOffsetWidth() / px, e->GetOffsetHeight() / px };
    }
    for (int i = 0; i < 2; ++i)
    {
        f.clearOf[4 * i]     = ll_round(panels[i].x);
        f.clearOf[4 * i + 1] = ll_round(panels[i].y);
        f.clearOf[4 * i + 2] = ll_round(panels[i].w);
        f.clearOf[4 * i + 3] = ll_round(panels[i].h);
    }
    const Finder& o = v.finder;
    if (f.frame == o.frame && f.grid == o.grid && f.level == o.level && f.levelOk == o.levelOk && f.manual == o.manual && f.inFrame == o.inFrame && f.locked == o.locked && f.tilt == o.tilt
        && f.roll10 == o.roll10 && f.pitch10 == o.pitch10 && f.afX == o.afX && f.afY == o.afY && f.rootH == o.rootH
        && std::equal(std::begin(f.clearOf), std::end(f.clearOf), std::begin(o.clearOf)))
        return;
    v.finder = f;
    markChanged();
    // The frame comes in UI units (y up); the document wants dp from the top-left.
    const float W = v.W, H = v.H, k = v.k;
    const float l = (float)f.frame.mLeft / k, t = H - (float)f.frame.mTop / k, w = (float)f.frame.getWidth() / k,
                h = (float)f.frame.getHeight() / k;
    // The crop: what is outside the shot is dimmed.
    place("m-t", 0.f, 0.f, W, llmax(0.f, t));
    place("m-b", 0.f, t + h, W, llmax(0.f, H - t - h));
    place("m-l", 0.f, t, llmax(0.f, l), h);
    place("m-r", l + w, t, llmax(0.f, W - l - w), h);
    // The grid.
    for (const char* id : { "g-v1", "g-v2", "g-h1", "g-h2", "g-d1", "g-d2", "g-cx", "g-cy" })
        hide(id);
    auto vline = [&](const char* id, float at) { place(id, l + w * at, t, 1.f, h); };
    auto hline = [&](const char* id, float at) { place(id, l, t + h * at, w, 1.f); };
    switch (f.grid)
    {
        case SSCameraExposure::GRID_THIRDS:
        case SSCameraExposure::GRID_THIRDS_DIAGONALS:
            vline("g-v1", 1.f / 3.f);
            vline("g-v2", 2.f / 3.f);
            hline("g-h1", 1.f / 3.f);
            hline("g-h2", 2.f / 3.f);
            if (f.grid == SSCameraExposure::GRID_THIRDS_DIAGONALS)
            {
                const float diag = sqrtf(w * w + h * h), deg = atan2f(h, w) * RAD_TO_DEG;
                for (const auto& [id, sign] : { std::make_pair("g-d1", 1.f), std::make_pair("g-d2", -1.f) })
                {
                    place(id, l + w * 0.5f - diag * 0.5f, t + h * 0.5f, diag, 1.f);
                    if (Rml::Element* e = v.document->GetElementById(id))
                        e->SetProperty("transform", llformat("rotate(%.3fdeg)", sign * deg));
                }
            }
            break;
        case SSCameraExposure::GRID_GOLDEN:
        {
            const float g = 0.381966f; // 1 - 1/phi
            vline("g-v1", g);
            vline("g-v2", 1.f - g);
            hline("g-h1", g);
            hline("g-h2", 1.f - g);
            break;
        }
        case SSCameraExposure::GRID_CENTRE:
        {
            const float arm = llmin(w, h) * 0.04f;
            place("g-cx", l + w * 0.5f - arm, t + h * 0.5f, 2.f * arm, 1.f);
            place("g-cy", l + w * 0.5f, t + h * 0.5f - arm, 1.f, 2.f * arm);
            break;
        }
        default:
            break;
    }
    // The AF point: where the focus is (sscamerafocusmark.h); one neutral look, heavier with "AF-L" while locked.
    place("af", l + f.afX * w - 20.f, t + (1.f - f.afY) * h - 20.f, 40.f, 40.f);
    if (Rml::Element* e = v.document->GetElementById("af"))
    {
        const sscamaf::Look look = sscamaf::look(f.locked, f.manual, f.inFrame);
        e->SetClass("heavy", look.heavy);
        e->SetClass("lklabel", look.lockLabel);
        e->SetClass("off", look.dim);
    }
    if (!f.tilt)
    {
        for (const char* id : { "level", "levelinfo", "tiltband", "tilthit", "tiltknob", "tiltlabel" })
            hide(id);
        return;
    }
    // The pitch pill (Level on, the camera not looking straight ahead): right of the level line's end.
    // Placed below; worked out here because the tilt pill keeps clear of it.
    const float half = llmin(w, h) * 0.18f, gap = 10.f;
    std::string pitchText;
    if (f.level && std::abs(f.pitch10) >= 5)
    {
        LLStringUtil::format_map_t args;
        args["[ANGLE]"] = llformat("%.1f°", std::abs(f.pitch10) / 10.f);
        pitchText = LLTrans::getString(f.pitch10 > 0 ? "CameraModeLookingUp" : "CameraModeLookingDown", args);
    }
    const float pitchX = l + w * 0.5f + half + 22.f, pitchY = t + h * 0.5f - 8.f;
    // A pill's width in dp: its text in the element's font, and the pill's 6 dp padding either side.
    auto pillWidth = [&](const char* id, const std::string& text)
    {
        Rml::Element* e  = v.document->GetElementById(id);
        const float   px = v.density * v.k;
        const int     tw = e && px > 0.f ? Rml::ElementUtilities::GetStringWidth(e, text) : 0;
        return (tw > 0 ? (float)tw / px : 6.5f * (float)text.size()) + 12.f + 1.f;
    };
    // The tilt (Dutch angle): an arc at the frame's right, -40..+40 degrees, the knob at the roll
    // (level: straight right of the centre). The band along the arc takes the drag and the wheel:
    // a big target, shown with Controls whether Level is on or not (tilt is not only for levelling).
    {
        const float cx = l + w * 0.5f, cy = t + h * 0.5f, r = llmin(w, h) * 0.42f;
        const float lim = SSCameraModel::tiltLimit(), rs = llclamp(roll, -lim, lim);
        const float bl = cx + r * cosf(lim) - 14.f, bt = cy - r * sinf(lim) - 12.f;
        const float bw = cx + r + 16.f - bl, bh = 2.f * (r * sinf(lim) + 12.f);
        place("tiltband", bl, bt, bw, bh);
        // The ring: a gradient 1.4 dp wide on a circle of radius r, clipped by the band.
        const float R = r + 3.f;
        place("tiltring", cx - R - bl, cy - R - bt, 2.f * R, 2.f * R);
        if (Rml::Element* e = v.document->GetElementById("tiltring"))
            e->SetProperty("decorator", llformat("radial-gradient(circle closest-side, #ffffff00 %.3f%%, #ffffffa6 %.3f%%, #ffffffa6 %.3f%%, #ffffff00 %.3f%%)",
                                                 100.f * (r - 1.6f) / R, 100.f * (r - 0.7f) / R, 100.f * (r + 0.7f) / R, 100.f * (r + 1.6f) / R));
        // Where it takes the pointer: a box around each 10-degree stretch of the arc, about 18 dp
        // either side of the line (not the whole rectangle the arc spans).
        place("tilthit", 0.f, 0.f, 0.f, 0.f);
        for (int i = 0; i < 8; ++i)
        {
            const float a0 = (float)(i * 10 - 40) * DEG_TO_RAD, a1 = a0 + 10.f * DEG_TO_RAD, pad = 18.f;
            const float x0 = cx + r * cosf(a0), y0 = cy - r * sinf(a0), x1 = cx + r * cosf(a1), y1 = cy - r * sinf(a1);
            place(llformat("th-%d", i).c_str(), llmin(x0, x1) - pad, llmin(y0, y1) - pad, std::fabs(x1 - x0) + 2.f * pad,
                  std::fabs(y1 - y0) + 2.f * pad);
        }
        // Marks every 10 degrees; level (0) is bigger.
        for (int i = 0; i <= 8; ++i)
        {
            const float a = (float)(i * 10 - 40) * DEG_TO_RAD, d = i == 4 ? 9.f : 5.f;
            place(llformat("td-%d", i).c_str(), cx + r * cosf(a) - bl - d * 0.5f, cy - r * sinf(a) - bt - d * 0.5f, d, d);
        }
        // Screen y is down: a positive roll (left side up) puts the knob above the centre line.
        const float kx = cx + r * cosf(rs), ky = cy - r * sinf(rs);
        place("tiltknob", kx - 9.f, ky - 9.f, 18.f, 18.f);
        if (Rml::Element* e = v.document->GetElementById("tiltknob"))
            e->SetClass("ok", f.roll10 == 0);
        if (Rml::Element* e = v.document->GetElementById("tiltlabel"))
        {
            LLStringUtil::format_map_t args;
            args["[ANGLE]"] = f.roll10 == 0 ? std::string("0°") : llformat("%+.1f°", f.roll10 / 10.f);
            const std::string text = LLTrans::getString("CameraModeTiltLabel", args);
            // Right of the knob; left of it when the rail (docked right, over the finder) is there,
            // clear of the arc, the pitch pill and the strip (sscamerafinderlayout.h).
            const sscamfinder::Rect pitch = pitchText.empty() ? sscamfinder::Rect()
                                                              : sscamfinder::Rect{ pitchX, pitchY, pillWidth("levelinfo", pitchText), 16.f };
            const sscamfinder::Rect at = sscamfinder::placeTiltLabel({ cx, cy, r, lim }, kx, ky, pillWidth("tiltlabel", text), 16.f, pitch,
                                                                     panels, 2, W, H);
            place("tiltlabel", at.x, at.y, at.w, at.h);
            e->SetInnerRML("<span class=\"pill\">" + text + "</span>");
        }
    }
    // The level: the horizon through the centre at the camera's roll (Level on).
    if (!f.level)
    {
        hide("level");
        hide("levelinfo");
        return;
    }
    place("level", l + w * 0.5f - half, t + h * 0.5f - 1.f, 2.f * half, 2.f);
    place("lv-l", 0.f, 0.f, half - gap, 2.f);
    place("lv-r", half + gap, 0.f, half - gap, 2.f);
    if (Rml::Element* e = v.document->GetElementById("level"))
    {
        // Screen y is down: a positive roll (left side up) turns the line counter-clockwise.
        e->SetProperty("transform", llformat("rotate(%.2fdeg)", -roll * RAD_TO_DEG));
        e->SetClass("ok", f.levelOk);
    }
    if (Rml::Element* e = v.document->GetElementById("levelinfo"))
    {
        place("levelinfo", pitchX, pitchY, 140.f, 16.f);
        // The pitch, in words (the tilt is on the arc): gone once the camera looks straight ahead.
        e->SetInnerRML(pitchText.empty() ? std::string() : "<span class=\"pill\">" + pitchText + "</span>");
    }
}

// The chips' menus open under their chip, right-aligned to it, and stay in the space that is
// left: up to the rail when it is open on the right, else up to the window's edge.
void placeChipMenus()
{
    View& v = gView;
    const std::pair<const char*, const char*> menus[] = { { "gridpop", "gridchip" } };
    for (const auto& [menuId, chipId] : menus)
    {
        Rml::Element* menu = v.document->GetElementById(menuId);
        Rml::Element* chip = v.document->GetElementById(chipId);
        if (!menu || !chip || v.density <= 0.f)
            continue;
        const float px    = v.density * v.k; // pixels per dp
        const float right = (chip->GetAbsoluteLeft() + chip->GetOffsetWidth()) / px;
        const float width = menu->GetOffsetWidth() > 0.f ? menu->GetOffsetWidth() / px : 260.f;
        const bool  rail  = v.controlsOpen && v.studioOn && !v.barAway && v.railRight;
        const float limit = (rail ? v.W - 300.f : v.W) - 8.f;
        const float left  = llclamp(llmin(right, limit) - width, 8.f, llmax(8.f, limit - width));
        const std::string value = llformat("%.1fdp", left);
        if (menu->GetAttribute<Rml::String>("data-placed", "") != value)
        {
            menu->SetAttribute("data-placed", value);
            menu->SetProperty("left", value);
            markChanged();
        }
    }
}

// While the grid menu is open, the frame shows the grid under the pointer.
void previewGrid()
{
    View& v = gView;
    int preview = -1;
    if (v.popup == "grid" && v.context)
        for (Rml::Element* e = v.context->GetHoverElement(); e; e = e->GetParentNode())
            if (e->GetId().rfind("gridopt-", 0) == 0)
            {
                preview = std::atoi(e->GetId().c_str() + 8);
                break;
            }
    if (preview >= (int)SSCameraExposure::GRID_COUNT)
        preview = -1;
    if (preview != v.gridPreview)
    {
        v.gridPreview = preview; // updateFinder sees the change (the grid is part of its state)
        markChanged();
    }
}

void setBox(const char* id, float x, float w)
{
    if (Rml::Element* e = gView.document->GetElementById(id))
    {
        e->SetProperty("left", llformat("%.2fdp", x));
        e->SetProperty("width", llformat("%.2fdp", w));
    }
}

// The bar from sscamerabarlayout.h, in dp (= UI units: the document's dp ratio is the UI scale).
void layout()
{
    View& v = gView;
    const sscambar::Bar b = sscambar::layoutBar(v.W, 1.f);
    setBox("bar", b.left, b.width);
    // Children are placed inside the bar's 1 dp border: their x is from the bar's padding edge.
    const float in = b.left + 1.f;
    setBox("leave", b.leave.x - in, b.leave.w);
    setBox("saveto", b.saveTo.x - in, b.saveTo.w);
    setBox("avatars", b.avatars.x - in, b.avatars.w);
    setBox("layer", b.layer.x - in, b.layer.w);
    setBox("shutter", b.shutter.x - in, b.shutter.w);
    set(v.compactPair, b.compact, "compactPair");
    setBox("size", b.size.x - in, b.size.w);
    setBox("controls", b.controls.x - in, b.controls.w);
    // The popovers stand over their buttons, inside the window.
    const float W = v.W;
    const auto over = [&](const sscambar::Box& button, float width) { return sscambar::popoverLeft(button.x + button.w * 0.5f, width, W, 1.f); };
    setBox("savepop", over(b.saveTo, 320.f), 320.f);
    setBox("diskpop", over(b.saveTo, 330.f), 330.f);
    setBox("sizepop", over(b.size, 330.f), 330.f);
    setBox("optpop", over(b.size, 330.f), 330.f);
    setBox("layerpop", over(b.layer, 300.f), 300.f);
    setBox("avpop", over(b.avatars, 340.f), 340.f);
    // A short window scrolls a tall popover instead of running it off the top (the bar's 100 dp below it, a gutter above).
    for (const char* id : { "savepop", "diskpop", "sizepop", "optpop", "layerpop", "avpop" })
        if (Rml::Element* e = v.document->GetElementById(id))
            e->SetProperty("max-height", llformat("%.1fdp", llmax(120.f, v.H - 100.f - sscambar::kGutter)));
    v.fitPending = true;
    markChanged();
}

// Labels that do not fit shrink one type step before they truncate (7.2); the widths never change.
void fitLabels()
{
    View& v = gView;
    if (!v.fitPending || v.density <= 0.f)
        return;
    const sscambar::Bar b = sscambar::layoutBar(v.W, 1.f);
    // (the layer / avatars pair is body-sized already, with a chevron and no icon; icon-only when compact)
    const std::pair<const char*, float> boxes[] = { { "leave", b.leave.w }, { "saveto", b.saveTo.w }, { "size", b.size.w },
                                                    { "controls", b.controls.w }, { "avatars", b.avatars.w }, { "layer", b.layer.w } };
    const std::string texts[] = { v.leaveLabel, v.saveLabel, v.sizeLabel, v.controlsLabel, v.avatarsLabel, v.layerLabel };
    for (size_t i = 0; i < 6; ++i)
    {
        Rml::Element* button = v.document->GetElementById(boxes[i].first);
        Rml::Element* label  = button ? button->GetFirstChild() : nullptr;
        if (!label)
            continue;
        const bool pair = i >= 4;
        if (pair && b.compact)
            continue;
        const int px = Rml::ElementUtilities::GetStringWidth(label, texts[i]);
        if (px <= 0)
            return; // fonts not laid out yet: next frame
        // Measured at the current size: back to the bar's size (title) when it is shrunk now.
        const float body  = pair ? sscambar::kBody : sscambar::kTitle;
        const float small = pair ? sscambar::kCaption : sscambar::kBody;
        const float text  = (float)px / (v.density * v.k) * (button->IsClassSet("small") ? body / small : 1.f);
        // Room for the padding, an icon and a chevron (the layer button has no icon).
        const int   step  = sscambar::labelStep(text, boxes[i].second - (i == 5 ? 30.f : 60.f), body, small);
        button->SetClass("small", step >= 1);
    }
    v.fitPending = false;
    markChanged();
}

// Pointer to RmlUi (only real moves); true when it is over one of the document's elements.
bool toRml(S32 x, S32 y, MASK mask)
{
    View& v = gView;
    if (!v.shown || !v.context || v.density <= 0.f)
        return false;
    if (x != v.lastX || y != v.lastY)
    {
        v.lastX = x;
        v.lastY = y;
        v.context->ProcessMouseMove(int((float)x * v.density), int((float)(v.rootH - y) * v.density), rmlModifiers(mask));
    }
    Rml::Element* hover = v.context->GetHoverElement();
    if (hover != v.lastHover)
    {
        v.lastHover = hover;
        markChanged(); // :hover styles
    }
    return hover && hover != v.document && hover->GetOwnerDocument() == v.document;
}

// The kit's theme (UIKitTheme: 0 dark, 1 light): the boards' 92 / 94 % surfaces, with the 12 dp blur
// behind its glass surfaces (bar, strip, readout, chips, capsules) where the host runs it (.glass).
Rml::ElementDocument* loadDocument(Rml::Context* context)
{
    View& v = gView;
    const SSNewUIKit::Theme t = SSNewUIKit::themeFromSetting(gSavedSettings.getU32("UIKitTheme"));
    v.theme = SSNewUIKit::themeSetting(t);
    // Every text of this document sits on a surface (>= 0.92 alpha): no outline (the kit's rule).
    const SSNewUIKit::Tokens tokens = SSNewUIKit::tokens(t, true);
    // (the chat line's markup and rules put in: ssnewuichatfeeddocs.h, the stream over the world's too)
    static const std::string rml = SSNewUIChatFeedDocs::withLines(kCameraRml);
    Rml::ElementDocument* doc = context->LoadDocumentFromMemory(SSNewUIKit::themed(rml.c_str(), tokens), "sscamera.rml");
    if (doc)
        doc->SetClass("glass", v.glass);
    return doc;
}

// A theme switch: the document again under the new tokens; the data model and every state stay.
void retheme()
{
    View& v = gView;
    Rml::ElementDocument* fresh = loadDocument(v.context);
    if (!fresh)
        return; // keep the old look rather than lose the overlay
    v.document->Close();
    v.document = fresh;
    v.document->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    v.rootW = v.rootH = 0; // lay out again (positions are set from C++)
    v.finder    = Finder();
    v.lastHover = nullptr;
    v.lastX = v.lastY = S32_MIN;
    v.docOver   = true; // the fresh document is in front: put under the panels again at the next sync
    if (v.model)
        v.model.DirtyAllVariables();
    markChanged();
}

bool createDocument(Rml::Context* context)
{
    View& v = gView;
    v.context = context;
    // The kit's faces: the new interface (UIRenderer 2) loaded them into this context already.
    if (!SSNewUI::instance().active())
        SSNewUIKit::loadFonts();
    try
    {
        Rml::DataModelConstructor m = context->CreateDataModel("camera");
        if (!m)
            return false;
        if (auto s = m.RegisterStruct<KeyText>())
        {
            s.RegisterMember("key", &KeyText::key);
            s.RegisterMember("text", &KeyText::text);
            s.RegisterMember("end", &KeyText::end);
            s.RegisterMember("icon", &KeyText::icon);
        }
        m.RegisterArray<std::vector<KeyText>>();
        if (auto c = m.RegisterStruct<Choice>())
        {
            c.RegisterMember("label", &Choice::label);
            c.RegisterMember("note", &Choice::note);
            c.RegisterMember("on", &Choice::on);
            c.RegisterMember("id", &Choice::id);
            c.RegisterMember("off", &Choice::off);
        }
        m.RegisterArray<std::vector<Choice>>();
        if (auto c = m.RegisterStruct<StripCell>())
        {
            c.RegisterMember("id", &StripCell::id);
            c.RegisterMember("value", &StripCell::value);
            c.RegisterMember("unit", &StripCell::unit);
            c.RegisterMember("name", &StripCell::name);
            c.RegisterMember("off", &StripCell::off);
            c.RegisterMember("marked", &StripCell::marked);
        }
        m.RegisterArray<std::vector<StripCell>>();
        m.Bind("cells", &v.cells);
        m.Bind("grids", &v.grids);
        m.Bind("gridTitle", &v.gridTitle);
        m.Bind("levelLabel", &v.levelLabel);
        m.Bind("studioLabel", &v.studioLabel);
        m.Bind("flashLabel", &v.flashLabel);
        m.Bind("levelOn", &v.levelOn);
        m.Bind("studioOn", &v.studioOn);
        m.Bind("flashOn", &v.flashOn);
        // A cell's arrows: one step either way (the cell's click keeps its own action). The
        // values that switch an effect or reset on a click step their value; the others step
        // their named stops (modes, lenses, focus and drive modes).
        m.BindEventCallback("cellstep", [](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& args)
                            {
                                event.StopPropagation(); // not the cell's own click
                                const int i = args.size() >= 2 ? args[0].Get<int>() : -1;
                                if (i < 0 || i >= (int)kCellCount)
                                    return;
                                const SSCameraModel::Value value = kCells[i];
                                const int dir = args[1].Get<int>();
                                switch (value)
                                {
                                    case SSCameraModel::Value::Mode:
                                    case SSCameraModel::Value::Focal:
                                    case SSCameraModel::Value::Focus:
                                    case SSCameraModel::Value::Drive: SSCameraModel::step(value, dir); break;
                                    default: SSCameraModel::turnValue(value, dir); break;
                                }
                                refreshControls();
                            });
        m.BindEventCallback("qstep", [](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& args)
                            {
                                event.StopPropagation();
                                if (args.size() < 2)
                                    return;
                                gView.qSel = args[0].Get<int>();
                                SSCameraModel::qTurn(gView.qSel, args[1].Get<int>());
                                refreshQuick();
                            });
        m.BindEventCallback("cell", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                const int i = args.empty() ? -1 : args[0].Get<int>();
                                if (i < 0 || i >= (int)kCellCount)
                                    return;
                                const SSCameraModel::Value value = kCells[i];
                                // Shutter, aperture and white balance: their effect on / off.
                                if (value == SSCameraModel::Value::Shutter || value == SSCameraModel::Value::Aperture
                                    || value == SSCameraModel::Value::WB)
                                    SSCameraModel::toggle(value);
                                else if (value == SSCameraModel::Value::EV || value == SSCameraModel::Value::ISO)
                                    SSCameraModel::reset(value); // back to 0 EV / ISO 100, as the old dials did
                                else
                                    SSCameraModel::step(value, 1);
                                refreshControls();
                            });
        m.BindEventCallback("grid", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                if (!args.empty())
                                    SSCameraModel::setGrid((U32)args[0].Get<int>());
                                openPopup(std::string());
                                refreshControls();
                            });
        m.BindEventCallback("level", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                SSCameraModel::setLevel(!SSCameraModel::level());
                                refreshControls();
                            });
        m.BindEventCallback("flash", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                SSCameraModel::setFlashOn(!SSCameraModel::flashOn());
                                refreshControls();
                            });
        m.BindEventCallback("studio", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                SSCameraRail::setOpen(!SSCameraRail::open());
                                refreshControls();
                            });
        if (auto t = m.RegisterStruct<Thumb>())
        {
            t.RegisterMember("src", &Thumb::src);
            t.RegisterMember("index", &Thumb::index);
            t.RegisterMember("sel", &Thumb::sel);
            t.RegisterMember("over", &Thumb::over);
        }
        m.RegisterArray<std::vector<Thumb>>();
        if (auto b = m.RegisterStruct<Bar>())
            b.RegisterMember("h", &Bar::h);
        m.RegisterArray<std::vector<Bar>>();
        m.RegisterArray<std::vector<std::string>>();
        if (auto r = m.RegisterStruct<RailRow>())
        {
            r.RegisterMember("id", &RailRow::id);
            r.RegisterMember("track", &RailRow::track);
            r.RegisterMember("label", &RailRow::label);
            r.RegisterMember("value", &RailRow::value);
            r.RegisterMember("w", &RailRow::w);
            r.RegisterMember("kind", &RailRow::kind);
            r.RegisterMember("on", &RailRow::on);
            r.RegisterMember("enabled", &RailRow::enabled);
            r.RegisterMember("changed", &RailRow::changed);
            r.RegisterMember("buttons", &RailRow::buttons);
            r.RegisterMember("colour", &RailRow::colour);
        }
        m.RegisterArray<std::vector<RailRow>>();
        if (auto ch = m.RegisterStruct<ColourCh>())
        {
            ch.RegisterMember("row", &ColourCh::row);
            ch.RegisterMember("track", &ColourCh::track);
            ch.RegisterMember("name", &ColourCh::name);
            ch.RegisterMember("w", &ColourCh::w);
            ch.RegisterMember("value", &ColourCh::value);
        }
        m.RegisterArray<std::vector<ColourCh>>();
        if (auto sc = m.RegisterStruct<RailSec>())
        {
            sc.RegisterMember("reset", &RailSec::reset);
            sc.RegisterMember("resetOn", &RailSec::resetOn);
            sc.RegisterMember("title", &RailSec::title);
            sc.RegisterMember("open", &RailSec::open);
            sc.RegisterMember("setups", &RailSec::setups);
            sc.RegisterMember("rows", &RailSec::rows);
        }
        m.RegisterArray<std::vector<RailSec>>();
        m.Bind("presets", &v.presets);
        m.Bind("presetNone", &v.presetNone);
        m.Bind("presetSaveLabel", &v.presetSaveLabel);
        m.Bind("presetName", &v.presetName);
        m.Bind("deleteAsk", &v.deleteAsk);
        m.Bind("setupsTitle", &v.setupsTitle);
        m.Bind("tip", &v.tip);
        m.Bind("statuses", &v.statuses);
        m.Bind("lockMark", &v.lockMark);
        m.Bind("tipWhat", &v.tipWhat);
        m.Bind("tipLow", &v.tipLow);
        m.Bind("tipHigh", &v.tipHigh);
        m.Bind("tipClick", &v.tipClick);
        m.Bind("clickWord", &v.clickWord);
        m.Bind("drive", &v.drive);
        m.BindEventCallback("presetload", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                const int i = args.empty() ? -1 : args[0].Get<int>();
                                if (i < 0 || i >= (int)gView.presets.size())
                                    return;
                                const std::string name = gView.presets[(size_t)i].label;
                                if (SSCameraPresets::load(name))
                                    SSCameraModel::toast(presetMessage("PresetLoaded", name));
                            });
        m.BindEventCallback("presetdel", [](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& args)
                            {
                                event.StopPropagation(); // not a load of the row it sits on
                                const int i = args.empty() ? -1 : args[0].Get<int>();
                                if (i < 0 || i >= (int)gView.presets.size())
                                    return;
                                // The first click asks, the second deletes (a preset is a file).
                                const std::string name = gView.presets[(size_t)i].label;
                                if (gView.presetArmed == name)
                                {
                                    SSCameraPresets::remove(name);
                                    gView.presetArmed.clear();
                                }
                                else
                                    gView.presetArmed = name;
                                refreshPresets(false);
                            });
        m.BindEventCallback("presetsave", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                std::string name = gView.presetName;
                                LLStringUtil::trim(name);
                                if (name.empty())
                                    SSCameraModel::toast(str("PresetTypeName"));
                                else
                                    SSCameraModel::toast(presetMessage(SSCameraPresets::save(name) ? "PresetSaved" : "PresetNotSaved", name));
                                if (Rml::Element* focus = gView.context->GetFocusElement())
                                    focus->Blur();
                                refreshPresets(true);
                            });
        m.Bind("rail", &v.rail);
        m.Bind("colourRowId", &v.colourRowId);
        m.Bind("colourTitle", &v.colourTitle);
        m.Bind("colourHex", &v.colourHex);
        m.Bind("colourCh", &v.colourCh);
        m.Bind("hexText", &v.hexText);
        m.Bind("hexError", &v.hexError);
        m.Bind("hexLabel", &v.hexLabel);
        m.Bind("hexErrorText", &v.hexErrorText);
        m.BindEventCallback("hexcommit", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
                                hexCommit();
                                refreshRail(); // the swatch and the channels follow at once
                            });
        m.Bind("resetLabel", &v.resetLabel);
        m.Bind("railRight", &v.railRight);
        m.Bind("railShort", &v.railShort);
        m.Bind("openStudioLabel", &v.openStudioLabel);
        m.BindEventCallback("railsec", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                if (!args.empty())
                                    SSCameraRail::toggleSection((size_t)args[0].Get<int>());
                                refreshRail();
                            });
        m.BindEventCallback("railturn", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                int sec = -1, row = -1;
                                if (args.size() >= 2 && railIds(args[0].Get<Rml::String>(), sec, row))
                                    SSCameraRail::turn((size_t)sec, (size_t)row, args[1].Get<int>());
                                refreshRail();
                            });
        m.BindEventCallback("railsecreset", [](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList& args)
                            {
                                ev.StopPropagation(); // not a click on the heading: the section stays as it is
                                if (!args.empty())
                                    SSCameraRail::resetSection((size_t)args[0].Get<int>());
                                refreshRail();
                            });
        m.BindEventCallback("railcolour", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                int sec = -1, row = -1;
                                if (args.empty() || !railIds(args[0].Get<Rml::String>(), sec, row))
                                    return;
                                View& v = gView;
                                if (v.popup == "colour" && v.colourSec == sec && v.colourRow == row)
                                {
                                    openPopup(std::string()); // a second click on its swatch closes it
                                    set(v.colourRowId, std::string(), "colourRowId");
                                    return;
                                }
                                double rgb[3];
                                if (!SSCameraRail::colourOf((size_t)sec, (size_t)row, rgb))
                                    return;
                                v.colourSec = sec;
                                v.colourRow = row;
                                v.colourDrag = -1;
                                v.hex = sscamlight::HexField(); // another row: a fresh hex field
                                set(v.colourRowId, args[0].Get<Rml::String>(), "colourRowId");
                                std::string title;
                                if (sec < (int)v.rail.size() && row < (int)v.rail[(size_t)sec].rows.size())
                                    title = v.rail[(size_t)sec].rows[(size_t)row].label;
                                set(v.colourTitle, title, "colourTitle");
                                openPopup("colour");
                                if (Rml::Element* pop = v.document->GetElementById("colourpop"))
                                    pop->SetAttribute("data-placed", "");
                                refreshColour();
                            });
        m.BindEventCallback("railreset", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                int sec = -1, row = -1;
                                if (!args.empty() && railIds(args[0].Get<Rml::String>(), sec, row))
                                    SSCameraRail::resetRow((size_t)sec, (size_t)row);
                                refreshRail();
                            });
        m.BindEventCallback("railpress", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                int sec = -1, row = -1;
                                if (args.size() >= 2 && railIds(args[0].Get<Rml::String>(), sec, row))
                                    SSCameraRail::press((size_t)sec, (size_t)row, (size_t)args[1].Get<int>());
                                refreshRail();
                            });
        m.BindEventCallback("railside", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                SSCameraRail::setDockedRight(!SSCameraRail::dockedRight());
                                refreshRail();
                            });
        m.BindEventCallback("openstudio", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { SSCameraRail::openPhotoStudio(); });
        m.Bind("thumbs", &v.thumbs);
        m.Bind("reviewKey", &v.reviewKey);
        m.Bind("dest", &v.dest);
        m.Bind("sendDest", &v.sendDest);
        m.Bind("sendOpen", &v.sendOpen);
        m.Bind("savedOver", &v.savedOver);
        m.Bind("savedMeta", &v.savedMeta);
        m.Bind("savedOverText", &v.savedOverText);
        m.Bind("cardOver", &v.cardOver);
        m.Bind("warnTitle", &v.warnTitle);
        m.Bind("warnValue", &v.warnValue);
        m.Bind("sendLocation", &v.sendLocation);
        m.Bind("sendDontAsk", &v.sendDontAsk);
        for (auto [name, field] : { std::make_pair("destDisk", &View::destDisk), std::make_pair("destInventory", &View::destInventory),
                                    std::make_pair("destProfile", &View::destProfile), std::make_pair("destEmail", &View::destEmail),
                                    std::make_pair("inventoryNote", &View::inventoryNote), std::make_pair("profileNote", &View::profileNote),
                                    std::make_pair("emailNote", &View::emailNote), std::make_pair("sendTitle", &View::sendTitle),
                                    std::make_pair("sendText", &View::sendText), std::make_pair("sendError", &View::sendError),
                                    std::make_pair("sendCaption", &View::sendCaption), std::make_pair("sendTo", &View::sendTo), std::make_pair("sendFrom", &View::sendFrom), std::make_pair("snap360Label", &View::snap360Label), std::make_pair("fromLabel", &View::fromLabel),
                                    std::make_pair("sendSubject", &View::sendSubject), std::make_pair("sendMessage", &View::sendMessage),
                                    std::make_pair("sendGoLabel", &View::sendGoLabel), std::make_pair("captionLabel", &View::captionLabel),
                                    std::make_pair("locationLabel", &View::locationLabel), std::make_pair("toLabel", &View::toLabel),
                                    std::make_pair("subjectLabel", &View::subjectLabel), std::make_pair("messageLabel", &View::messageLabel),
                                    std::make_pair("dontAskLabel", &View::dontAskLabel), std::make_pair("cancelLabel", &View::cancelLabel),
                                    std::make_pair("histDark", &View::histDark), std::make_pair("histBright", &View::histBright) })
            m.Bind(name, &(v.*field));
        m.BindEventCallback("dest", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                if (!args.empty())
                                    SSCameraModel::setDestination((U32)args[0].Get<int>());
                                refreshDestination();
                                openPopup(std::string());
                            });
        m.BindEventCallback("sendloc", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { set(gView.sendLocation, !gView.sendLocation, "sendLocation"); });
        m.BindEventCallback("sendask", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { set(gView.sendDontAsk, !gView.sendDontAsk, "sendDontAsk"); });
        m.BindEventCallback("sendcancel", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { closeSendCard(); });
        m.BindEventCallback("sendgo", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { sendGo(); });
        m.Bind("narrow", &v.narrow);
        m.Bind("allShotsLabel", &v.allShotsLabel);
        m.Bind("bars", &v.bars);
        m.Bind("savedShown", &v.savedShown);
        m.Bind("cardOpen", &v.cardOpen);
        m.Bind("cardMore", &v.cardMore);
        for (auto [name, field] : { std::make_pair("moreShots", &View::moreShots), std::make_pair("cardSrc", &View::cardSrc),
                                    std::make_pair("cardH", &View::cardH), std::make_pair("cardTitle", &View::cardTitle),
                                    std::make_pair("cardMeta", &View::cardMeta), std::make_pair("cardLabel", &View::cardLabel),
                                    std::make_pair("savedLabel", &View::savedLabel), std::make_pair("folderLabel", &View::folderLabel),
                                    std::make_pair("deleteLabel", &View::deleteLabel) })
            m.Bind(name, &(v.*field));
        m.BindEventCallback("thumb", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                if (!args.empty())
                                    fillCard(args[0].Get<int>());
                                refreshReview();
                            });
        m.BindEventCallback("folder", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                const int i = gView.cardOpen ? shotIndex(gView.cardSerial) : (int)SSCameraReview::count() - 1;
                                fileThere(i);
                                if (gViewerWindow)
                                    gViewerWindow->openSnapshotFolder();
                            });
        m.BindEventCallback("cardmore", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { set(gView.cardMore, !gView.cardMore, "cardMore"); });
        m.BindEventCallback("del", [](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList&)
                            {
                                // Delete hides with its menu: let go of it, so Space never deletes the next shot.
                                if (Rml::Element* e = ev.GetCurrentElement())
                                    e->Blur();
                                const int i = shotIndex(gView.cardSerial);
                                if (i < 0)
                                    return;
                                if (!SSCameraReview::deleteFile((size_t)i))
                                    SSCameraModel::toast(LLTrans::getString("CameraModeFileGone"));
                                SSCameraReview::remove((size_t)i);
                                refreshReview();
                            });
        m.Bind("barTop", &v.barTop);
        m.Bind("barAway", &v.barAway);
        m.Bind("noticeShown", &v.noticeShown);
        m.Bind("readoutShown", &v.readoutShown);
        m.Bind("noticeTitle", &v.noticeTitle);
        m.Bind("noticeText", &v.noticeText);
        m.Bind("noticeEnd", &v.noticeEnd);
        m.Bind("toggleKey", &v.toggleKey);
        m.Bind("readoutName", &v.readoutName);
        m.Bind("readoutValue", &v.readoutValue);
        m.Bind("readoutHint", &v.readoutHint);
        if (auto tk = m.RegisterStruct<Tick>())
        {
            tk.RegisterMember("on", &Tick::on);
            tk.RegisterMember("major", &Tick::major);
        }
        m.RegisterArray<std::vector<Tick>>();
        m.Bind("readoutTicks", &v.readoutTicks);
        m.Bind("qcells", &v.qcells);
        m.Bind("qhints", &v.qhints);
        m.BindEventCallback("qnext", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                if (args.empty())
                                    return;
                                gView.qSel = args[0].Get<int>();
                                SSCameraModel::qTurn(gView.qSel, 1);
                                refreshQuick();
                            });
        m.BindEventCallback("qmenu", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                // From the strip's more cell: above it, right-aligned to it.
                                View& v = gView;
                                if (v.popup == "quick")
                                {
                                    openPopup(std::string());
                                    return;
                                }
                                Rml::Element* more = v.document->GetElementById("cellmore");
                                const float px = v.density * v.k;
                                if (!more || px <= 0.f)
                                {
                                    SSCameraView::toggleQMenu();
                                    return;
                                }
                                const float right = (more->GetAbsoluteLeft() + more->GetOffsetWidth()) / px;
                                const float top   = more->GetAbsoluteTop() / px;
                                showQuick(right - 480.f, v.barTop ? top + more->GetOffsetHeight() / px + 16.f : top - 150.f - 16.f);
                            });
        m.Bind("popup", &v.popup);
        m.Bind("diskNote", &v.diskNote);
        m.Bind("classicLabel", &v.classicLabel);
        m.Bind("aspectTitle", &v.aspectTitle);
        m.Bind("sizeTitle", &v.sizeTitle);
        m.Bind("typeTitle", &v.typeTitle);
        m.Bind("qualityTitle", &v.qualityTitle);
        m.Bind("postTitle", &v.postTitle);
        m.Bind("aspects", &v.aspects);
        m.Bind("sizes", &v.sizes);
        m.Bind("formats", &v.formats);
        m.Bind("customOn", &v.customOn);
        m.Bind("jpeg", &v.jpeg);
        m.Bind("post", &v.post);
        // The fields and the slider write through the model as they change.
        // "Constrain proportions" (the classic window's KeepAspectForSnapshot): the other side follows the
        // window's proportions.
        m.BindFunc("customW", [](Rml::Variant& out) { out = gView.customW; },
                   [](const Rml::Variant& in)
                   {
                       gView.customW = in.Get<int>();
                       S32 ww = 0, wh = 0;
                       SSCameraModel::windowSize(ww, wh);
                       if (SSCameraModel::keepProportions() && gView.customW > 0 && ww > 0 && wh > 0)
                       {
                           gView.customH = llmax(1, ll_round((F32)gView.customW * (F32)wh / (F32)ww));
                           dirty("customH"); // (the other field follows)
                       }
                       if (gView.customW > 0 && gView.customH > 0)
                           SSCameraModel::setOutputBase(gView.customW, gView.customH);
                   });
        m.BindFunc("customH", [](Rml::Variant& out) { out = gView.customH; },
                   [](const Rml::Variant& in)
                   {
                       gView.customH = in.Get<int>();
                       S32 ww = 0, wh = 0;
                       SSCameraModel::windowSize(ww, wh);
                       if (SSCameraModel::keepProportions() && gView.customH > 0 && ww > 0 && wh > 0)
                       {
                           gView.customW = llmax(1, ll_round((F32)gView.customH * (F32)ww / (F32)wh));
                           dirty("customW");
                       }
                       if (gView.customW > 0 && gView.customH > 0)
                           SSCameraModel::setOutputBase(gView.customW, gView.customH);
                   });
        m.BindFunc("quality", [](Rml::Variant& out) { out = gView.quality; },
                   [](const Rml::Variant& in)
                   {
                       gView.quality = in.Get<int>();
                       SSCameraModel::setJpegQuality(gView.quality);
                   });
        m.BindEventCallback("pop", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                const std::string which = args.empty() ? std::string() : args[0].Get<Rml::String>();
                                openPopup(gView.popup == which ? std::string() : which);
                            });
        m.BindEventCallback("classic", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { SSCameraMode::openClassic(); });
        // The classic window's "Take a 360 snapshot" is its own window: camera mode closes, as for the key settings.
        m.BindEventCallback("snap360", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                SSCameraMode::stop();
                                LLFloaterReg::showInstance("360capture");
                            });
        m.BindEventCallback("aspect", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                if (!args.empty())
                                    SSCameraModel::setAspect((U32)args[0].Get<int>());
                                refreshSizePopover();
                            });
        m.BindEventCallback("pickSize", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                const int i = args.empty() ? -1 : args[0].Get<int>();
                                gView.customChosen = false;
                                if (i == 0)
                                    SSCameraModel::setOutputFollowsWindow();
                                else if (i >= 1 && i <= 3)
                                    SSCameraModel::setOutputBase(kSizes[i - 1][0], kSizes[i - 1][1]);
                                else if (i == 4)
                                    gView.customChosen = true; // the fields show; the size stays until typed
                                refreshSizePopover();
                                if (i == 4)
                                    set(gView.customOn, true, "customOn");
                            });
        m.BindEventCallback("format", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                // A layer with alpha is PNG: JPEG and BMP say why they are not taken.
                                if (!args.empty() && SSCameraModel::formatLocked() && args[0].Get<int>() != 0)
                                    SSCameraModel::toast(LLTrans::getString("CameraModeLayerPngNote"), 3.0);
                                else if (!args.empty())
                                    SSCameraModel::setFileFormat((U32)args[0].Get<int>());
                                refreshSizePopover();
                            });
        m.BindEventCallback("warn", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                if (!args.empty())
                                    gSavedSettings.setU32("SLCameraModeWarnAbove",
                                                          sscamsize::stepLimit(warnLimitMB(), args[0].Get<int>()));
                                refreshSizePopover();
                                refreshReview(); // the marks on the thumbnails and the card follow the limit
                                if (gView.cardOpen)
                                    fillCard(shotIndex(gView.cardSerial));
                            });
        m.BindEventCallback("post", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                SSCameraModel::setPostEffects(!SSCameraModel::postEffects());
                                refreshSizePopover();
                            });
        // The classic Snapshot window's options (layer, avatars, shot options, disk options).
        m.Bind("layerLabel", &v.layerLabel);
        m.Bind("avatarsLabel", &v.avatarsLabel);
        m.Bind("layerTitle", &v.layerTitle);
        m.Bind("layerNote", &v.layerNote);
        m.Bind("formatNote", &v.formatNote);
        m.Bind("avatarsTitle", &v.avatarsTitle);
        m.Bind("avatarsFilterHint", &v.avatarsFilterHint);
        m.Bind("scopeNote", &v.scopeNote);
        m.Bind("avatarsPick", &v.avatarsPick);
        m.Bind("avatarsNobody", &v.avatarsNobody);
        m.Bind("avSelectAll", &v.avSelectAll);
        m.Bind("avClear", &v.avClear);
        m.Bind("avRefresh", &v.avRefresh);
        m.Bind("optTitle", &v.optTitle);
        m.Bind("rotateLabel", &v.rotateLabel);
        m.Bind("rotateNote", &v.rotateNote);
        m.Bind("constrainLabel", &v.constrainLabel);
        m.Bind("antialiasLabel", &v.antialiasLabel);
        m.Bind("hudsLabel", &v.hudsLabel);
        m.Bind("filterTitle", &v.filterTitle);
        m.Bind("filterValue", &v.filterValue);
        m.Bind("filterColorsOnly", &v.filterColorsOnly);
        m.Bind("diskTitle", &v.diskTitle);
        m.Bind("nameTitle", &v.nameTitle);
        m.Bind("patternExample", &v.patternExample);
        m.Bind("folderTitle", &v.folderTitle);
        m.Bind("folderPath", &v.folderPath);
        m.Bind("browseLabel", &v.browseLabel);
        m.Bind("saveAsLabel", &v.saveAsLabel);
        m.Bind("matteLabel", &v.matteLabel);
        m.Bind("hdrLabel", &v.hdrLabel);
        m.Bind("layers", &v.layers);
        m.Bind("scopes", &v.scopes);
        m.Bind("patterns", &v.patterns);
        m.Bind("pickRows", &v.pickRows);
        m.Bind("compactPair", &v.compactPair);
        m.Bind("layerDim", &v.layerDim);
        m.Bind("formatLocked", &v.formatLocked);
        m.Bind("scopeSelected", &v.scopeSelected);
        m.Bind("keepProp", &v.keepProp);
        m.Bind("aa", &v.aa);
        m.Bind("huds", &v.huds);
        m.Bind("filterOff", &v.filterOff);
        m.Bind("customPattern", &v.customPattern);
        m.Bind("mattes", &v.mattes);
        m.Bind("hdrShown", &v.hdrShown);
        m.Bind("hdrOn", &v.hdrOn);
        // The avatar filter and the custom file name pattern are fields: they write through as they change.
        m.BindFunc("pickFilter", [](Rml::Variant& out) { out = gView.pickFilter; },
                   [](const Rml::Variant& in)
                   {
                       gView.pickFilter = in.Get<Rml::String>();
                       refreshPicker();
                   });
        m.BindFunc("namePattern", [](Rml::Variant& out) { out = gView.namePattern; },
                   [](const Rml::Variant& in)
                   {
                       gView.namePattern = in.Get<Rml::String>();
                       SSCameraModel::setFileNamePattern(gView.namePattern);
                   });
        // A layer: picking one saves to disk (layers are disk-only, as in the classic window).
        m.BindEventCallback("layer", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                const int i = args.empty() ? -1 : args[0].Get<int>();
                                if (i < 0 || i >= (int)(sizeof(kLayers) / sizeof(kLayers[0])))
                                    return;
                                if (!SSCameraModel::layersApply() && kLayers[i] != LLSnapshotModel::SNAPSHOT_TYPE_COLOR)
                                {
                                    SSCameraModel::setDestination(SSCameraModel::DEST_DISK);
                                    SSCameraModel::toast(LLTrans::getString("CameraModeLayerToDisk"), 3.0);
                                    refreshDestination();
                                }
                                SSCameraModel::setLayer(kLayers[i]);
                                refreshLayer();
                                refreshSizePopover();
                                openPopup(std::string());
                            });
        m.BindEventCallback("scope", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                const int i = args.empty() ? -1 : args[0].Get<int>();
                                if (i < 0 || i > 2)
                                    return;
                                SSCameraModel::setAvatarScope(kScopes[i]);
                                refreshAvatars();
                                refreshPicker();
                            });
        m.BindEventCallback("pick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                const int i = args.empty() ? -1 : args[0].Get<int>();
                                if (i < 0 || i >= (int)gView.pickIds.size())
                                    return;
                                const LLUUID id = gView.pickIds[(size_t)i];
                                snapshotPickerSetTicked(id, !snapshotPickerTicked(id));
                                refreshPicker();
                            });
        m.BindEventCallback("pickall", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                snapshotPickerTickAll(gView.pickAll, true);
                                refreshPicker();
                            });
        m.BindEventCallback("pickclear", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                snapshotPickerTickAll(gView.pickAll, false);
                                refreshPicker();
                            });
        m.BindEventCallback("pickrefresh", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { refreshPicker(); });
        m.BindEventCallback("rotate", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                gView.customChosen = false;
                                SSCameraModel::swapOrientation();
                                refreshSizePopover();
                            });
        m.BindEventCallback("keepprop", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                SSCameraModel::setKeepProportions(!SSCameraModel::keepProportions());
                                refreshSizePopover();
                            });
        m.BindEventCallback("antialias", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                SSCameraModel::setAntialias(!SSCameraModel::antialias());
                                refreshOptions();
                            });
        m.BindEventCallback("huds", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                SSCameraModel::setHudInShot(!SSCameraModel::hudInShot());
                                refreshOptions();
                            });
        m.BindEventCallback("filterstep", [](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& args)
                            {
                                event.StopPropagation();
                                const std::vector<std::string>& names = SSCameraModel::filterNames();
                                const int n = (int)names.size() + 1; // none, then the filters
                                int current = 0;
                                for (size_t i = 0; i < names.size(); ++i)
                                    if (names[i] == SSCameraModel::filter())
                                        current = (int)i + 1;
                                const int dir = args.empty() ? 1 : args[0].Get<int>();
                                const int next = ((current + dir) % n + n) % n;
                                SSCameraModel::setFilter(next == 0 ? std::string() : names[(size_t)next - 1]);
                                refreshOptions();
                            });
        m.BindEventCallback("pattern", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                const int i = args.empty() ? -1 : args[0].Get<int>();
                                const auto& presets = SSCameraModel::namePatterns();
                                if (i >= 0 && i < (int)presets.size())
                                {
                                    gView.patternCustom = false;
                                    SSCameraModel::setFileNamePattern(presets[(size_t)i].second);
                                }
                                else if (i == (int)presets.size())
                                    gView.patternCustom = true; // the field shows, with the pattern in use
                                refreshDisk();
                            });
        m.BindEventCallback("browse", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { SSCameraModel::browseFolder(); });
        m.BindEventCallback("saveas", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                SSCameraModel::saveAs();
                                refreshDisk();
                            });
        m.BindEventCallback("mattes", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                SSCameraModel::setSaveMattes(!SSCameraModel::saveMattes());
                                refreshDisk();
                            });
        m.BindEventCallback("hdrcopy", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                SSCameraModel::setSaveHdrCopy(!SSCameraModel::saveHdrCopy());
                                refreshDisk();
                            });
        m.Bind("leaveLabel", &v.leaveLabel);
        m.Bind("saveLabel", &v.saveLabel);
        m.Bind("sizeLabel", &v.sizeLabel);
        m.Bind("controlsLabel", &v.controlsLabel);
        m.Bind("toast", &v.toast);
        m.Bind("toastAction", &v.toastAction);
        m.BindEventCallback("toastact", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                SSCameraModel::runToastAction(); // the note's Undo
                                markChanged();
                            });
        m.Bind("helpTitle", &v.helpTitle);
        m.Bind("helpFooter", &v.helpFooter);
        m.Bind("changeKeysLabel", &v.changeKeysLabel);
        m.BindEventCallback("changekeys", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                // Preferences are part of the interface camera mode hides: leave first.
                                SSCameraMode::stop();
                                if (LLFloaterPreference* prefs = dynamic_cast<LLFloaterPreference*>(LLFloaterReg::showInstance("preferences", LLSD().with("tab", "controls"))))
                                    prefs->selectPanel("controls");
                            });
        ssRegisterChatRow<CamChatRow>(m); // (ssnewuichatrow.h: the stream over the world's rows)
        m.Bind("chatLines", &v.chatLines);
        m.Bind("chatShown", &v.chatShown);
        m.Bind("chatOpen", &v.chatOpen);
        m.Bind("chatRight", &v.chatRight);
        m.Bind("chatText", &v.chatText);
        v.chatPlaceholder = str("ChatPlaceholder");
        v.chatEnterKey    = str("ChatEnterKey");
        v.chatEscKey      = str("ChatEscKey");
        v.chatSendWord    = str("ChatSend");
        v.chatBackWord    = str("ChatBack");
        v.chatTabKey      = str("ChatTabKey");
        m.Bind("chatPlaceholder", &v.chatPlaceholder);
        m.Bind("chatEnterKey", &v.chatEnterKey);
        m.Bind("chatEscKey", &v.chatEscKey);
        m.Bind("chatSendWord", &v.chatSendWord);
        m.Bind("chatBackWord", &v.chatBackWord);
        m.Bind("chatTabKey", &v.chatTabKey);
        m.Bind("chatTabWord", &v.chatTabWord);
        v.chatKeyWord     = str("HintChat");
        m.Bind("chatTo", &v.chatTo);
        m.Bind("chatBadge", &v.chatBadge);
        m.Bind("chatKey", &v.chatKey);
        m.Bind("chatKeyWord", &v.chatKeyWord);
        m.BindEventCallback("chatopen", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { SSCameraView::openChat(); });
        // A click on a line answers it: the line opens to its conversation (a message to you) or to nearby chat.
        m.BindEventCallback("chatline", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                const SSNewUIChatFeed::Entry* e = a.empty() ? nullptr : gView.chatFeed.shownAt(a[0].Get<int>());
                                SSCameraView::openChat();
                                if (!gView.chatOpen)
                                    return;
                                chatTarget(e ? e->session : LLUUID::null);
                                if (Rml::Element* f = gView.document->GetElementById("chatinput"))
                                    f->Focus(); // (the press on the line took the keyboard from the field)
                                markChanged();
                            });
        // A click on a name: the line's (no person card over the shot).
        m.BindEventCallback("chatwho", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {});
        m.Bind("chatL", &v.chatL);
        m.Bind("chatR", &v.chatR);
        // camera mode's Menu and a panel's "where it lives" menu (decision 9.3, board 11b)
        if (auto pi = m.RegisterStruct<PanelItem>())
        {
            pi.RegisterMember("id", &PanelItem::id);
            pi.RegisterMember("label", &PanelItem::label);
            pi.RegisterMember("why", &PanelItem::why);
            pi.RegisterMember("key", &PanelItem::key);
            pi.RegisterMember("icon", &PanelItem::icon);
            pi.RegisterMember("off", &PanelItem::off);
        }
        m.RegisterArray<std::vector<PanelItem>>();
        m.Bind("panels", &v.panels);
        if (auto wi = m.RegisterStruct<WhereItem>())
        {
            wi.RegisterMember("label", &WhereItem::label);
            wi.RegisterMember("on", &WhereItem::on);
            wi.RegisterMember("off", &WhereItem::off);
            wi.RegisterMember("line", &WhereItem::line);
        }
        m.RegisterArray<std::vector<WhereItem>>();
        m.Bind("whereRows", &v.whereRows);
        m.BindEventCallback("panel", [](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList& args)
                            {
                                const int i = args.empty() ? -1 : args[0].Get<int>();
                                if (i < 0 || i >= (int)gView.panels.size() || gView.panels[(size_t)i].off)
                                    return; // a greyed row says why and does nothing
                                if (Rml::Element* e = ev.GetCurrentElement())
                                    e->Blur(); // Space never opens it again from a hidden row
                                const bool inventory = gView.panels[(size_t)i].id == "panel-inventory";
                                openPopup(std::string());
                                SSCameraPanels::open(inventory ? sscampanel::Panel::Inventory : sscampanel::Panel::Chat);
                            });
        m.BindEventCallback("where", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                const int i = args.empty() ? -1 : args[0].Get<int>();
                                if (i < 0 || i >= (int)gView.whereChoices.size() || gView.whereRows[(size_t)i].off)
                                    return;
                                const std::string key = gView.whereKey;
                                const int choice      = gView.whereChoices[(size_t)i];
                                openPopup(std::string());
                                SSCameraPanels::runWhere(key, choice);
                            });
        m.Bind("controlsOpen", &v.controlsOpen);
        m.Bind("hintShown", &v.hintShown);
        m.Bind("helpOpen", &v.helpOpen);
        m.Bind("shutterDown", &v.shutterDown);
        m.Bind("hints", &v.hints);
        m.Bind("helpMouse", &v.helpMouse);
        m.Bind("helpKeys", &v.helpKeys);
        m.BindEventCallback("leave", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { SSCameraMode::stop(); });
        m.BindEventCallback("controls", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { SSCameraView::setControlsOpen(!gView.controlsOpen); });
        m.BindEventCallback("help", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { SSCameraView::showHelp(!gView.helpOpen); });
        v.model = m.GetModelHandle();
    }
    catch (const std::bad_alloc&)
    {
        context->RemoveDataModel("camera");
        return false;
    }
    v.document = loadDocument(context);
    if (!v.document)
    {
        context->RemoveDataModel("camera");
        v.model = Rml::DataModelHandle();
        return false;
    }
    return true;
}
} // namespace

bool SSCameraView::start(Rml::Context* context)
{
    if (!context)
        return false;
    if (gView.context != context)
        release();
    if (!gView.document && !createDocument(context))
    {
        gView = View();
        return false;
    }
    View& v = gView;
    v.leaveLabel    = str("Leave");
    v.controlsLabel = str("Controls");
    v.sizeLabel     = sizeText();
    v.controlsOpen  = gSavedSettings.getBOOL("SLCameraModeControlsOpen");
    v.helpOpen      = false;
    v.popup.clear();
    v.classicLabel  = str("OpenClassic");
    v.aspectTitle   = str("AspectTitle");
    v.sizeTitle     = str("SizeTitle");
    v.typeTitle     = str("TypeTitle");
    v.qualityTitle  = str("QualityTitle");
    v.postTitle     = str("PostEffects");
    v.layerTitle    = str("LayerTitle");
    v.layerNote     = str("LayerNote");
    v.formatNote    = str("LayerPngNote");
    v.avatarsFilterHint = str("AvatarsFilter");
    v.avatarsPick   = str("AvatarsPick");
    v.avatarsNobody = str("AvatarsNobody");
    v.avSelectAll   = str("AvatarsSelectAll");
    v.avClear       = str("AvatarsClear");
    v.avRefresh     = str("AvatarsRefresh");
    v.optTitle      = str("OptionsTitle");
    v.rotateLabel   = str("Rotate");
    v.constrainLabel = str("Constrain");
    v.antialiasLabel = str("Antialias");
    v.hudsLabel     = str("Huds");
    v.filterTitle   = str("FilterTitle");
    v.filterColorsOnly = str("FilterColorsOnly");
    v.diskTitle     = str("DiskTitle");
    v.nameTitle     = str("FileName");
    v.folderTitle   = str("FolderTitle");
    v.browseLabel   = str("Browse");
    v.saveAsLabel   = str("SaveAs");
    v.matteLabel    = str("Mattes");
    v.hdrLabel      = str("HdrCopy");
    v.pickFilter.clear();
    v.patternCustom = false;
    v.layerLabel.clear();
    v.avatarsLabel.clear();
    refreshLayer();
    refreshAvatars();
    refreshOptions();
    refreshDisk();
    refreshSizePopover();
    v.warnTitle     = str("WarnAbove");
    v.levelLabel    = str("LevelChip");
    v.barHidden     = gSavedSettings.getBOOL("SLCameraModeBarHidden");
    v.barTop        = gSavedSettings.getBOOL("SLCameraModeBarTop");
    v.barAway       = v.barHidden;
    v.peeking = v.noticeShown = v.readoutShown = v.handleDown = false;
    v.hiddenAt      = -100.0;
    v.readoutAt     = -100.0;
    v.noticeTitle   = str("BarHidden");
    v.noticeText    = str(v.barTop ? "BarBackTop" : "BarBackBottom");
    v.noticeEnd     = str("BarBackEnd");
    v.toggleKey     = key("camera_toggle_bar");
    v.readoutHint   = str("ReadoutHint");
    v.savedLabel    = str("SavedToDisk");
    v.folderLabel   = str("ShowInFolder");
    v.deleteLabel   = str("Delete");
    v.destDisk      = str("SaveToDisk");
    v.destInventory = str("SaveToInventory");
    v.destProfile   = str("ShareToProfile");
    v.destEmail     = str("SendByEmail");
    v.profileNote   = str("ProfileNote");
    v.emailNote     = str("EmailNote");
    v.captionLabel  = str("CaptionLabel");
    v.locationLabel = str("LocationLabel");
    v.toLabel       = str("ToLabel");
    v.fromLabel     = str("FromLabel");
    v.snap360Label  = str("Snap360");
    v.subjectLabel  = str("SubjectLabel");
    v.messageLabel  = str("MessageLabel");
    v.dontAskLabel  = str("DontAskLabel");
    v.cancelLabel   = str("CancelLabel");
    v.histDark      = str("HistDark");
    v.histBright    = str("HistBright");
    v.sendOpen      = false;
    refreshDestination();
    v.reviewKey     = key("camera_review");
    v.allShotsLabel = str("AllShots");
    v.openStudioLabel = str("OpenPhotoStudio");
    v.setupsTitle     = str("SetupsTitle");
    v.resetLabel      = str("RailReset");
    v.hexLabel        = str("ColourHex");
    v.hexErrorText    = str("ColourHexError");
    v.presetNone      = str("PresetNone");
    v.presetSaveLabel = str("PresetSave");
    v.deleteAsk       = str("PresetDeleteAsk");

    v.clickWord       = str("TipClickWord");
    v.lockMark        = str("LockMark");
    v.tipCell         = -1;
    v.presetArmed.clear();
    refreshPresets(true);
    v.tip.clear();
    v.drive.clear();
    v.held.clear();
    v.nextImPoll = 0.0;
    v.railSignature.clear();
    v.railDragSec = v.railDragRow = -1;
    v.cardOpen = v.cardMore = v.savedShown = false;
    SSRmlUiAtlas::instance().setExternalSource("llext:camshot/", &shotTexture);
    v.studioLabel   = str("PhotoStudio");
    v.flashLabel    = str("Flash");
    v.tilting       = false;
    v.finder        = Finder();
    refreshControls();
    v.shutterDown   = false;
    v.pressedInDoc  = false;
    v.hintSince     = now();
    v.hintShown     = true;
    v.rootW = v.rootH = 0; // lay out at the first sync
    v.lastX = v.lastY = S32_MIN;
    v.lastHover       = nullptr;
    buildHints();
    buildHelp();
    if (v.model)
        v.model.DirtyAllVariables();
    v.document->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    v.chatFeed.reset(); // the lines of the last visit are gone; what was said since stays in the Chat panel
    v.chatLines.clear();
    v.chatTargets.clear();
    v.chatUnread.seen();
    v.chatTickAt      = -1.0;
    v.chatNextPresent = 0.0;
    v.chatKey         = key("camera_chat");
    chatTarget(LLUUID::null);
    chatBadgeSync();
    v.docOver     = true; // shown in front; under the panels from the first sync (decision 9.3)
    v.whereKey.clear();
    v.chatL = "36dp";
    v.chatR = "auto";
    v.shown   = true;
    v.changed = true;
    return true;
}

// A field being typed in asks the window for text input, so AltGr, dead keys and input methods
// type their characters (without it the window passes the bare key: AltGr+2 typed "2"), and gives
// it back when typing ends.
void setTextInput(bool on)
{
    if (on == gView.textInput)
        return;
    gView.textInput = on;
    if (gViewerWindow && gViewerWindow->getWindow())
        gViewerWindow->getWindow()->allowLanguageTextInput(nullptr, on);
}

void SSCameraView::stop()
{
    if (gView.chatOpen)
        chatClose();
    setTextInput(false);
    if (gView.document && gView.shown)
        gView.document->Hide();
    if (gView.shutterDown)
        SSCameraModel::halfPress(false);
    gView.shown       = false;
    gView.shutterDown = false;
}

void SSCameraView::release()
{
    SSRmlUiAtlas::instance().setExternalSource("llext:camshot/", {});
    gView = View();
}

float SSCameraView::dpScale()
{
    return gView.shown ? gView.k : 1.f;
}

bool SSCameraView::active()
{
    return gView.shown;
}

void SSCameraView::setGlass(bool glass)
{
    View& v = gView;
    if (glass == v.glass)
        return;
    v.glass = glass;
    if (v.document)
    {
        v.document->SetClass("glass", glass);
        markChanged();
    }
}

bool SSCameraView::sync(float density)
{
    View& v = gView;
    if (!v.shown)
        return false;
    setTextInput(textEditing() || SSCameraPanels::typing());
    if (density != v.density)
    {
        v.density = density;
        markChanged();
    }
    static LLCachedControl<U32> s_theme(gSavedSettings, "UIKitTheme", 0);
    if (SSNewUIKit::themeSetting(SSNewUIKit::themeFromSetting(s_theme())) != v.theme)
        retheme();
    if (LLView* root = LLUI::getInstance()->getRootView())
    {
        const LLRect& r = root->getRect();
        static LLCachedControl<F32> s_size(gSavedSettings, "SLCameraModeOverlaySize", 1.f);
        // The kit's dp (the UI size), times the overlay's own size setting (live).
        const float k = llclamp((F32)s_size, 0.75f, 2.5f);
        if (r.getWidth() != v.rootW || r.getHeight() != v.rootH || k != v.k)
        {
            v.rootW = r.getWidth();
            v.rootH = r.getHeight();
            v.k     = k;
            v.W     = (float)v.rootW / k;
            v.H     = (float)v.rootH / k;
            v.finder = Finder();
            set(v.narrow, v.W < 1500.f, "narrow");
            layout();
        }
    }
    fitLabels();
    // The pointer, for :hover (camera mode gets no hover events of its own), and a tilt drag.
    if (gViewerWindow)
    {
        const LLCoordGL mouse = gViewerWindow->getCurrentMouse();
        toRml(mouse.mX, mouse.mY, MASK_NONE);
        if (v.tilting)
        {
            const LLRect f = SSCameraModel::frame();
            SSCameraModel::setTilt(atan2f((F32)(mouse.mY - f.getCenterY()), (F32)llmax(mouse.mX - f.getCenterX(), 1)));
        }
    }
    const F64 t = now();
    // The hidden bar: resting the pointer on its edge shows it for as long as the pointer stays on
    // the bar (no timers); the notice says how to bring it back; the wheel's readout fades.
    if (v.barHidden && gViewerWindow)
    {
        const LLCoordGL mouse = gViewerWindow->getCurrentMouse();
        const S32 fromEdge = v.barTop ? v.rootH - mouse.mY : mouse.mY; // UI units from the bar's edge
        const bool atEdge  = fromEdge >= 0 && (float)fromEdge <= 8.f * v.k;
        const bool onBar   = fromEdge >= 0 && (float)fromEdge <= (28.f + 58.f + 8.f) * v.k;
        // A popover opened from the shown bar keeps it while open.
        v.peeking = atEdge || (v.peeking && (onBar || !v.popup.empty()));
    }
    else
        v.peeking = false;
    set(v.barAway, v.barHidden && !v.peeking, "barAway");
    set(v.noticeShown, v.barHidden && sscambar::hintVisible(t, v.hiddenAt), "noticeShown");
    chatSync(t);
    set(v.readoutShown, v.barAway && t - v.readoutAt >= 0.0 && t - v.readoutAt < 1.5, "readoutShown");
    if (v.readoutShown)
    {
        const SSCameraModel::Cell c = SSCameraModel::cell(v.readoutValue_);
        set(v.readoutName, c.name, "readoutName");
        set(v.readoutValue, c.unit.empty() ? c.value : c.value + " " + c.unit, "readoutValue");
        // The dial: where the value sits on its scale.
        const F32 pos  = SSCameraModel::position(v.readoutValue_);
        const int tick = pos < 0.f ? -1 : ll_round(pos * (kTicks - 1));
        if (tick != v.readoutTick)
        {
            v.readoutTick = tick;
            v.readoutTicks.clear();
            if (tick >= 0)
                for (int i = 0; i < kTicks; ++i)
                    v.readoutTicks.push_back({ i == tick, i % 3 == 0 });
            dirty("readoutTicks");
        }
    }
    // The strip cell under the pointer explains itself, after the pointer has rested 0.3 s.
    {
        SSCameraModel::Value value = SSCameraModel::Value::Mode;
        int cell = -1;
        bool shutter = false; // the on-screen shutter explains itself too
        bool tiltTip = false; // and the tilt arc
        bool flashChip = false; // and so does the flash chip
        int  thumbAt = -1;      // and a thumbnail: its time and sizes (decision 9.1)
        int  qcell   = -1;    // and so do the quick settings
        const char* railBase = nullptr; // and the rail's rows (and their reset arrow)
        std::string railWhy, railLabel; // a greyed row: why, under its name
        Rml::Element* railRowEl = nullptr;
        if (gViewerWindow)
        {
            const LLCoordGL mouse = gViewerWindow->getCurrentMouse();
            const bool over = toRml(mouse.mX, mouse.mY, MASK_NONE);
            if (over && v.controlsOpen && v.studioOn)
                for (Rml::Element* e = v.context->GetHoverElement(); e; e = e->GetParentNode())
                {
                    int sec = -1, row = -1;
                    if (e->IsClassSet("lreset"))
                    {
                        // The Lighting heading's Reset: what it does, or why it is greyed.
                        railRowEl = e;
                        railBase  = "TipRailLightHeadReset";
                        if (e->IsClassSet("dim") && !v.lightResetWhy.empty())
                        {
                            railWhy   = v.lightResetWhy;
                            railLabel = v.resetLabel;
                        }
                        cell = 290;
                        break;
                    }
                    if (e->GetId().rfind("rrow-", 0) == 0 && railIds(e->GetId(), sec, row) && sec < (int)v.rail.size()
                        && row < (int)v.rail[(size_t)sec].rows.size())
                    {
                        railRowEl = e;
                        bool onReset = false;
                        for (Rml::Element* h = v.context->GetHoverElement(); h && h != e; h = h->GetParentNode())
                            onReset |= h->IsClassSet("rreset");
                        const RailRow& rr = v.rail[(size_t)sec].rows[(size_t)row];
                        railBase = onReset ? (rr.tip.empty() ? "TipRailReset" : "TipRailLightReset") : railTip(rr);
                        if (!onReset && !rr.why.empty())
                        {
                            railWhy   = rr.why;
                            railLabel = rr.label;
                        }
                        if (*railBase || !railWhy.empty())
                            cell = 300 + sec * 64 + row + (onReset ? 10000 : 0);
                        break;
                    }
                }
            if (cell < 0 && over)
                for (Rml::Element* e = v.context->GetHoverElement(); e; e = e->GetParentNode())
                    if (e->IsClassSet("tw") && e->GetParentNode())
                    {
                        int k = 0;
                        for (; k < e->GetParentNode()->GetNumChildren() && e->GetParentNode()->GetChild(k) != e; ++k) {}
                        if (k < (int)v.thumbs.size())
                        {
                            thumbAt = v.thumbs[(size_t)k].index;
                            cell    = 500 + thumbAt;
                        }
                        break;
                    }
            if (cell < 0 && over && v.popup == "quick")
                for (Rml::Element* e = v.context->GetHoverElement(); e; e = e->GetParentNode())
                    if (e->GetId().rfind("qcell-", 0) == 0)
                    {
                        qcell = std::atoi(e->GetId().c_str() + 6);
                        cell  = 200 + qcell;
                        break;
                    }
            if (cell < 0 && v.controlsOpen && SSCameraView::overAt(mouse.mX, mouse.mY, &value) == sscamin::Over::Cell)
                cell = (int)value;
            else if (cell < 0 && over && within(v.context->GetHoverElement(), "shutter") && !v.shutterDown)
            {
                shutter = true;
                cell    = 100;
            }
            else if (cell < 0 && over && !v.tilting
                     && (within(v.context->GetHoverElement(), "tilthit") || within(v.context->GetHoverElement(), "tiltknob")))
            {
                tiltTip = true;
                cell    = 400;
            }
            else if (cell < 0 && over && v.controlsOpen && within(v.context->GetHoverElement(), "flashchip"))
            {
                flashChip = true;
                cell      = 150;
            }
        }
        if (!sscamin::tipShows(SSCameraView::menuOpen(), qcell >= 0))
            cell = -1; // never over an open popover or menu (the colour popover sits where a rail row's tip goes)
        if (cell != v.tipCell)
        {
            v.tipCell  = cell;
            v.tipSince = t;
        }
        static const char* const qtips[] = { "", "TipISO", "TipWB", "TipDrive", "TipFocus", "TipLook", "TipAspect", "TipGrid" };
        const char* base = "";
        if (cell >= 0 && t - v.tipSince >= 0.3)
        {
            if (railBase && *railBase)
                base = railBase;
            else if (shutter)
                base = "TipShutterButton";
            else if (tiltTip)
                base = "TipTilt";
            else if (flashChip)
                base = "TipFlash";
            else if (qcell == 0)
                base = tipFor(SSCameraModel::Value::Mode);
            else if (qcell > 0 && qcell < 8)
                base = qtips[qcell];
            else
                base = tipFor(value);
        }
        set(v.tip, tipPart(base, "Title"), "tip");
        set(v.tipWhat, tipPart(base, "What"), "tipWhat");
        set(v.tipLow, tipPart(base, "Low"), "tipLow");
        set(v.tipHigh, tipPart(base, "High"), "tipHigh");
        set(v.tipClick, tipPart(base, "Click"), "tipClick");
        // A greyed rail row says why it is greyed (god rays under volumetric fog, ...).
        if (!railWhy.empty() && cell >= 0 && t - v.tipSince >= 0.3)
        {
            set(v.tip, railLabel, "tip");
            set(v.tipWhat, railWhy, "tipWhat");
            set(v.tipLow, std::string(), "tipLow");
            set(v.tipHigh, std::string(), "tipHigh");
            set(v.tipClick, std::string(), "tipClick");
        }
        // A thumbnail says its time and its size (and the limit it is over): the time as the title.
        if (thumbAt >= 0 && cell >= 0 && t - v.tipSince >= 0.3)
        {
            S32 tw = 0, th = 0;
            SSCameraReview::imageSize((size_t)thumbAt, tw, th);
            const U64 tb = SSCameraReview::bytes((size_t)thumbAt);
            LLStringUtil::format_map_t targs;
            targs["[TIME]"] = SSCameraReview::timeTaken((size_t)thumbAt);
            set(v.tip, LLTrans::getString("CameraModeShotTitle", targs), "tip");
            set(v.tipWhat, sscamsize::join({ sscamsize::pixels(tw, th), sizeText(tb), overText(tb, false) }), "tipWhat");
            set(v.tipLow, std::string(), "tipLow");
            set(v.tipHigh, std::string(), "tipHigh");
            set(v.tipClick, std::string(), "tipClick");
        }
        if (cell >= 0 && v.tip.empty())
            markChanged(); // keep capturing until the delay has run
        // Over the thing it is about: centred on it, kept inside the window.
        if (!v.tip.empty())
        {
            // Rail rows: beside the rail, level with the row. The tilt arc: to its left, level with the knob.
            Rml::Element* railEl = railRowEl ? v.document->GetElementById("rail") : tiltTip ? v.document->GetElementById("tiltband") : nullptr;
            Rml::Element* rowEl  = railRowEl ? railRowEl : tiltTip ? v.document->GetElementById("tiltknob") : nullptr;
            const bool    leftOf = railRowEl ? v.railRight : true;
            Rml::Element* wrapEl = v.document->GetElementById("tipwrap");
            if (railEl && rowEl && wrapEl && v.density > 0.f)
            {
                const float px    = v.density * v.k;
                const float railL = railEl->GetAbsoluteLeft() / px, railR = railL + railEl->GetOffsetWidth() / px;
                const float left  = leftOf ? railL - 428.f : railR + 8.f;
                const float top   = llclamp(rowEl->GetAbsoluteTop() / px - 8.f, 8.f, llmax(8.f, v.H - 200.f));
                const std::string placed = llformat("r%.1f|%.1f", left, top);
                if (wrapEl->GetAttribute<Rml::String>("data-placed", "") != placed)
                {
                    wrapEl->SetAttribute("data-placed", placed);
                    wrapEl->SetProperty("left", llformat("%.1fdp", left));
                    wrapEl->SetProperty("top", llformat("%.1fdp", top));
                    wrapEl->SetProperty("bottom", "auto");
                    markChanged();
                }
            }
            else
            {
            // The anchor (what it explains) and the box it clears: the strip, the bar, or the whole
            // quick settings grid (two rows: the tip never covers the other one).
            std::string anchorId = "shutter", boxId = "bar";
            if (qcell >= 0)
            {
                anchorId = llformat("qcell-%d", qcell);
                boxId    = "quick";
            }
            else if (flashChip)
            {
                anchorId = "flashchip";
                boxId    = "chips"; // at the top: the tip goes under it
            }
            else if (thumbAt >= 0)
            {
                anchorId = "thumbs";
                boxId    = "review";
            }
            else if (!shutter)
            {
                boxId = "strip";
                for (size_t i = 0; i < kCellCount; ++i)
                    if (kCells[i] == value)
                        anchorId = llformat("cell-%d", (int)i);
            }
            Rml::Element* anchor = v.document->GetElementById(anchorId);
            Rml::Element* box    = v.document->GetElementById(boxId);
            Rml::Element* wrap   = v.document->GetElementById("tipwrap");
            if (anchor && box && wrap && v.density > 0.f)
            {
                const float px     = v.density * v.k;
                const float centre = (anchor->GetAbsoluteLeft() + anchor->GetOffsetWidth() * 0.5f) / px;
                const float left   = llclamp(centre - 210.f, 8.f, llmax(8.f, v.W - 428.f));
                const float boxTop = box->GetAbsoluteTop() / px, boxBottom = boxTop + box->GetOffsetHeight() / px;
                // Above the box, unless it is the bar or strip at the top edge, or there is no room.
                const bool below = thumbAt < 0 && ((v.barTop && qcell < 0) || boxTop < 140.f); // the review is at the bottom edge
                const std::string placed = llformat("%.1f|%.1f|%d", left, below ? boxBottom : boxTop, below ? 1 : 0);
                if (wrap->GetAttribute<Rml::String>("data-placed", "") != placed)
                {
                    wrap->SetAttribute("data-placed", placed);
                    wrap->SetProperty("left", llformat("%.1fdp", left));
                    if (below)
                    {
                        wrap->SetProperty("top", llformat("%.1fdp", boxBottom + 8.f));
                        wrap->SetProperty("bottom", "auto");
                    }
                    else
                    {
                        wrap->SetProperty("top", "auto");
                        wrap->SetProperty("bottom", llformat("%.1fdp", v.H - boxTop + 8.f));
                    }
                    markChanged();
                }
            }
            }
        }
    }
    set(v.drive, SSCameraModel::driveStatus(), "drive");
    if (Rml::Element* flash = v.document->GetElementById("flash"))
    {
        const F32 a = SSCameraModel::flash();
        if (a > 0.f)
        {
            const LLRect f = SSCameraModel::frame();
            place("flash", (float)f.mLeft / v.k, v.H - (float)f.mTop / v.k, (float)f.getWidth() / v.k, (float)f.getHeight() / v.k);
            flash->SetProperty("opacity", llformat("%.3f", a * 0.6f));
            markChanged();
        }
        else if (flash->GetProperty<Rml::Style::Display>("display") != Rml::Style::Display::None)
        {
            flash->SetProperty("display", "none");
            markChanged();
        }
    }
    // (Messages to you show in the chat line's stream, counted on its key hint's badge: chatSync.)
    if (t >= v.nextImPoll)
    {
        v.nextImPoll = t + 1.0;
        // #703 The new interface's cards and script dialogs wait while camera mode shows (decision 4, rule
        // 9.5): their count here (a script waits for an answer), the cards after leaving.
        const int waiting = SSNewUINotices::instance().active() ? SSNewUINotices::instance().waitingCount() : 0;
        LLStringUtil::format_map_t args;
        args["[COUNT]"] = llformat("%d", waiting);
        v.held          = waiting > 0 ? LLTrans::getString("NewUINoticeHeld", args) : std::string();
    }
    {
        std::vector<KeyText> st;
        if (SSCameraModel::focusLocked())
            st.push_back({ str("StatusFocusLocked") });
        if (SSCameraModel::dofPreviewHeld())
            st.push_back({ str("StatusDepthPreview") });
        if (SSCameraModel::driveMode() != 0)
            st.push_back({ SSCameraModel::driveLabel() });
        if (!v.held.empty())
            st.push_back({ v.held, "", true });
        bool same = st.size() == v.statuses.size();
        for (size_t i = 0; same && i < st.size(); ++i)
            same = st[i].key == v.statuses[i].key;
        if (!same)
        {
            v.statuses = std::move(st);
            dirty("statuses");
        }
    }
    set(v.savedShown, t - SSCameraModel::lastSavedAt() >= 0.0 && t - SSCameraModel::lastSavedAt() < 3.0, "savedShown");
    if (v.savedShown && SSCameraModel::lastSavedTo() != v.savedShownTo)
    {
        static const char* const saved[] = { "SavedToDisk", "SavedToInventory", "SharedToProfile", "SentByEmail" };
        v.savedShownTo = llmin(SSCameraModel::lastSavedTo(), 3u);
        set(v.savedLabel, str(saved[v.savedShownTo]), "savedLabel");
    }
    if (v.savedShown)
    {
        // The second line (decision 9.1): the pixels and the size on disk, and over the user's limit
        // "over your 4 MB limit". Shots that made no file (inventory, profile, e-mail) keep one line.
        S32 sw = 0, sh = 0;
        const U64 bytes = SSCameraModel::lastSavedTo() == SSCameraModel::DEST_DISK ? SSCameraModel::lastSavedBytes(sw, sh) : 0;
        const std::string size = sizeText(bytes), over = overText(bytes, false);
        set(v.savedMeta, size.empty() ? std::string() : sscamsize::join({ sscamsize::pixels(sw, sh), size }), "savedMeta");
        set(v.savedOverText, over, "savedOverText");
        set(v.savedOver, !over.empty(), "savedOver");
    }
    // A shot waiting for its confirmation or address: the card.
    {
        U32 dest = 0;
        S32 cost = 0;
        if (SSCameraModel::pendingShot(dest, cost) && !v.sendOpen)
            openSendCard(dest, cost);
    }
    refreshReview();
    previewGrid();
    if (v.popup == "grid")
        placeChipMenus();
    updateFinder();
    if (v.controlsOpen)
        refreshControls(); // the dials answer the wheel at once
    if (v.popup == "quick")
        refreshQuick();
    if (v.controlsOpen && v.studioOn && !v.barAway)
    {
        if (v.railDragSec >= 0 && gViewerWindow)
        {
            railDragTo(gViewerWindow->getCurrentMouse().mX);
            refreshRail(); // a slider being dragged follows at once
        }
        else if (v.colourDrag >= 0 && gViewerWindow)
        {
            colourDragTo(gViewerWindow->getCurrentMouse().mX);
            refreshRail(); // a colour channel being dragged follows at once (and re-reads the rows' swatches)
        }
        else if (t >= v.railNext)
        {
            v.railNext = t + 0.25;
            refreshRail();
            fitRail();
        }
    }
    else if (v.popup == "colour")
        refreshColour(); // the rail went away: its colour popover goes with it
    set(v.hintShown, sscambar::hintVisible(t, v.hintSince), "hintShown");
    set(v.toast, SSCameraModel::toastText(), "toast");
    // The avatar chooser: a name arrived, or it is a second since the nearby avatars were looked at.
    if (v.popup == "avatars" && (v.pickerStale || t >= v.nextPicker))
        refreshPicker();
    set(v.toastAction, SSCameraModel::toastAction(), "toastAction");
    // Values that can change from elsewhere (settings, the old Photo Studio rail): 4 Hz.
    if (t >= v.nextRefresh)
    {
        v.nextRefresh = t + 0.25;
        const std::string size = sizeText();
        if (size != v.sizeLabel)
        {
            v.sizeLabel  = size;
            v.fitPending = true;
            dirty("sizeLabel");
        }
        if (v.popup == "size")
            refreshSizePopover();
        refreshClassicOptions(); // the layer, scope and options follow their settings (the classic window may change them)
        refreshDestination(); // the inventory's price follows the output size
        const bool open = gSavedSettings.getBOOL("SLCameraModeControlsOpen");
        if (open != v.controlsOpen)
        {
            v.controlsOpen = open;
            dirty("controlsOpen");
            buildHints();
        }
    }
    // Panels (decision 9.3): kept in the band, refreshed; the document under them, over them while one of its
    // popovers, menus or cards is open (a panel raised since is covered again).
    {
        sscampanel::Layout pl;
        pl.W            = v.W;
        pl.H            = v.H;
        pl.controlsOpen = v.controlsOpen;
        pl.barTop       = v.barTop;
        pl.barAway      = v.barAway;
        pl.railRight    = v.railRight;
        if (SSCameraPanels::sync(v.density, v.glass, pl))
            markChanged();
        const bool over = popupOpen();
        if (SSCameraPanels::takeRaised() || over != v.docOver)
        {
            v.docOver = over;
            if (over)
                v.document->PullToFront();
            else
                v.document->PushToBack();
            markChanged();
        }
    }
    if (v.changed && (!v.tip.empty() || v.helpOpen))
    {
        v.context->Update();
        if (sscamera::fitHelpLayer(v.document, v.W, v.H, v.density * v.k)) markChanged();
    }
    const bool changed = v.changed;
    v.changed          = false;
    return changed;
}

void SSCameraView::markLayer()
{
    const U32 frame = LLFrameTimer::getFrameCount();
    if (!gView.shown || gView.markedFrame == frame)
        return;
    gView.markedFrame = frame;
    gGL.flush();
    slUIMarkExternalLayer();
}

bool SSCameraView::handleMouse(S32 x, S32 y, MASK mask, EMouseClickType click, bool down)
{
    View& v = gView;
    if (!v.shown)
        return false;
    const bool over = toRml(x, y, mask);
    Rml::Element* hover = v.context->GetHoverElement();
    if (click != CLICK_LEFT && click != CLICK_DOUBLELEFT)
    {
        // Right does nothing over the document; its release always goes on (a right-drag orbit
        // that ends over the bar must still end). Middle is voice, as everywhere: never taken.
        if (down && !over && v.chatField.pressOutside(true))
            chatClose(); // a press on the picture lets go of the line (its text stays)
        return click == CLICK_RIGHT && down && over;
    }
    if (down)
    {
        if (!over)
        {
            if (v.chatField.pressOutside(true))
                chatClose(); // a click on the picture leaves the line, and focuses there as always
            if (v.sendOpen)
                return true; // the card holds a shot: Cancel or Esc lets it go, not a stray click
            if (popupOpen())
            {
                closePopup(); // a click outside closes the open popover or card and is not passed on
                return true;
            }
            return false;
        }
        v.pressedInDoc = true;
        if (within(hover, "handle"))
        {
            // A click toggles the bar; a drag past half the window moves it to that edge.
            v.handleDown  = true;
            v.handleDownY = y;
            return true;
        }
        for (Rml::Element* e = hover; e; e = e->GetParentNode())
            if (e->GetId().rfind("rtrack-", 0) == 0 && railIds(e->GetId(), v.railDragSec, v.railDragRow))
            {
                railDragTo(x); // a press on the track sets it there; a drag follows
                return true;
            }
        for (Rml::Element* e = hover; e; e = e->GetParentNode())
            if (e->GetId().rfind("ctrack-", 0) == 0 && v.popup == "colour")
            {
                v.colourDrag = std::atoi(e->GetId().c_str() + 7); // a colour channel: set there, a drag follows
                colourDragTo(x);
                refreshColour();
                return true;
            }
        if (within(hover, "tiltknob") || within(hover, "tilthit"))
        {
            // A press: the knob jumps there and follows the drag; double-click: straight again.
            if (click == CLICK_DOUBLELEFT)
                SSCameraModel::setTilt(0.f);
            else
                v.tilting = true;
            return true; // not an RmlUi click
        }
        if (within(hover, "shutter"))
        {
            if (v.sendOpen) return true; // a pending confirmation owns the capture action
            // Holding the shutter is the half-press (autofocus).
            set(v.shutterDown, true, "shutterDown");
            SSCameraModel::halfPress(true);
        }
        else if (v.helpOpen && !within(hover, "help") && !within(hover, "helpbtn"))
            showHelp(false);
        else if (!v.popup.empty() && !within(hover, "savepop") && !within(hover, "sizepop") && !within(hover, "gridpop")
                 && !within(hover, "layerpop") && !within(hover, "avpop") && !within(hover, "optpop") && !within(hover, "diskpop")
                 && !within(hover, "quick") && !within(hover, "cellmore") && !within(hover, "review") && !within(hover, "sendcard")
                 && !within(hover, "rail") && !within(hover, "saveto") && !within(hover, "size")
                 && !within(hover, "layer") && !within(hover, "avatars")
                 && !within(hover, "colourpop")
                 && !within(hover, "gridchip") && !within(hover, "cmenu") && !within(hover, "cmenubtn") && !within(hover, "pwhere"))
            openPopup(std::string()); // another control: the popover closes, the click goes on
        v.context->ProcessMouseButtonDown(0, rmlModifiers(mask));
        markChanged();
        return true;
    }
    if (!v.pressedInDoc)
        return false;
    v.pressedInDoc = false;
    if (v.tilting)
    {
        v.tilting = false;
        return true;
    }
    if (v.railDragSec >= 0)
    {
        v.railDragSec = v.railDragRow = -1;
        return true;
    }
    if (v.colourDrag >= 0)
    {
        v.colourDrag = -1;
        return true;
    }
    if (v.handleDown)
    {
        v.handleDown = false;
        if (std::abs(y - v.handleDownY) <= 6)
            toggleBar();
        else
        {
            const bool top = y > v.rootH / 2;
            gSavedSettings.setBOOL("SLCameraModeBarTop", top);
            set(v.barTop, top, "barTop");
            v.noticeText = str(top ? "BarBackTop" : "BarBackBottom");
            dirty("noticeText");
        }
        return true;
    }
    v.context->ProcessMouseButtonUp(0, rmlModifiers(mask));
    if (v.shutterDown)
    {
        // Let go over it: the shot. Slid off: cancelled.
        set(v.shutterDown, false, "shutterDown");
        if (over && within(hover, "shutter"))
            SSCameraModel::pressShutter();
        else
            SSCameraModel::halfPress(false);
    }
    markChanged();
    return true;
}

bool SSCameraView::handleWheel(S32 x, S32 y, S32 clicks, MASK mask)
{
    if (!toRml(x, y, mask))
        return false;
    // A channel of the colour popover steps (wheel up: more).
    if (gView.popup == "colour")
        for (Rml::Element* e = gView.context->GetHoverElement(); e; e = e->GetParentNode())
            if (e->GetId().rfind("crow-", 0) == 0)
            {
                const int channel = std::atoi(e->GetId().c_str() + 5);
                double rgb[3];
                if (SSCameraRail::colourOf((size_t)gView.colourSec, (size_t)gView.colourRow, rgb) && channel >= 0 && channel < 3)
                    SSCameraRail::setColourChannel((size_t)gView.colourSec, (size_t)gView.colourRow, channel,
                                                   sscamlight::fractionOfByte(sscamlight::byteOf(rgb[channel]) + (clicks < 0 ? 8 : -8)));
                refreshRail();
                markChanged();
                return true;
            }
    // A rail row under the pointer turns (wheel up: forward).
    for (Rml::Element* e = gView.context->GetHoverElement(); e; e = e->GetParentNode())
    {
        int sec = -1, row = -1;
        if (e->GetId().rfind("rrow-", 0) == 0 && railIds(e->GetId(), sec, row))
        {
            SSCameraRail::turn((size_t)sec, (size_t)row, clicks < 0 ? 1 : -1);
            refreshRail();
            markChanged();
            return true;
        }
    }
    // A quick setting under the pointer turns (wheel up: forward, as the Q menu always did).
    for (Rml::Element* e = gView.context->GetHoverElement(); e; e = e->GetParentNode())
        if (e->GetId().rfind("qcell-", 0) == 0)
        {
            gView.qSel = std::atoi(e->GetId().c_str() + 6);
            SSCameraModel::qTurn(gView.qSel, clicks < 0 ? 1 : -1);
            refreshQuick();
            markChanged();
            return true;
        }
    gView.context->ProcessMouseWheel(float(clicks), rmlModifiers(mask));
    markChanged();
    return true;
}

bool SSCameraView::overDocument(S32 x, S32 y)
{
    return toRml(x, y, MASK_NONE);
}

void SSCameraView::toggleBar()
{
    View& v = gView;
    if (!v.shown)
        return;
    v.barHidden = !v.barHidden;
    gSavedSettings.setBOOL("SLCameraModeBarHidden", v.barHidden);
    v.peeking  = false;
    v.hiddenAt = v.barHidden ? now() : -100.0;
    if (v.barHidden)
    {
        openPopup(std::string()); // its popovers go with it
        if (v.chatOpen)
            chatClose(); // and the chat line (H is typed while the line is open, so this is the handle)
    }
    set(v.barAway, v.barHidden, "barAway");
    markChanged();
}

void SSCameraView::openChat()
{
    View& v = gView;
    if (!v.shown || !v.context || v.barAway || v.chatOpen)
        return;
    v.chatField.begin();
    set(v.chatText, v.chatField.text(), "chatText");
    set(v.chatShown, true, "chatShown");
    set(v.chatOpen, true, "chatOpen");
    sscamchat::opened(v.chatOpenChar, now());
    // what came to you is in sight now: the badge goes; a conversation that ended since is nearby chat again
    v.chatUnread.seen();
    chatBadgeSync();
    if (v.chatToId.notNull() && !LLIMModel::instance().findIMSession(v.chatToId))
    {
        v.chatTargets.forget(v.chatToId);
        chatTarget(LLUUID::null);
    }
    chatTabHint();
    v.context->Update(); // the field exists only once the model has shown it
    if (Rml::Element* f = v.document->GetElementById("chatinput"))
        f->Focus();
    markChanged();
}

bool SSCameraView::takeIM(const LLUUID& session, const LLUUID& from, const std::string& name, const std::string& text)
{
    View& v = gView;
    if (!v.shown || session.isNull() || from.isNull() || text.empty())
        return false;
    const std::uint64_t           id = v.chatFeed.addIM(session, from, name, text);
    const SSNewUIChatFeed::Entry* e  = v.chatFeed.entry(id);
    if (e)
    {
        v.chatTargets.heard(session, e->conversation.empty() ? name : e->conversation);
        v.chatUnread.arrive(e->kind, v.chatOpen);
    }
    chatBadgeSync();
    chatTabHint(); // (someone to answer now)
    markChanged();
    return true;
}

bool SSCameraView::chatLineOpen()
{
    return gView.shown && gView.chatOpen;
}

bool SSCameraView::barHidden()
{
    return gView.shown && gView.barHidden;
}

void SSCameraView::showReadout(SSCameraModel::Value value)
{
    View& v = gView;
    if (!v.shown || !v.barAway)
        return;
    v.readoutValue_ = value;
    v.readoutAt     = now();
    markChanged();
}

void SSCameraView::openQuickSettings(S32 x, S32 y)
{
    if (!gView.shown)
        return;
    showQuick((float)x / gView.k + 8.f, gView.H - (float)y / gView.k + 8.f);
}

void SSCameraView::toggleQMenu()
{
    View& v = gView;
    if (!v.shown)
        return;
    if (v.popup == "quick")
    {
        openPopup(std::string());
        return;
    }
    showQuick((v.W - 480.f) * 0.5f, (v.H - 150.f) * 0.5f);
}

bool SSCameraView::handleQKey(KEY key, MASK mask)
{
    View& v = gView;
    if (!v.shown || v.popup != "quick" || mask != MASK_NONE)
        return false;
    const int n = (int)SSCameraModel::qItems().size();
    switch (key)
    {
        case KEY_LEFT: v.qSel = (v.qSel + n - 1) % n; break;
        case KEY_RIGHT: v.qSel = (v.qSel + 1) % n; break;
        case KEY_UP: SSCameraModel::qTurn(v.qSel, 1); break;
        case KEY_DOWN: SSCameraModel::qTurn(v.qSel, -1); break;
        default: return false;
    }
    refreshQuick();
    markChanged();
    return true;
}

sscamin::Over SSCameraView::overAt(S32 x, S32 y, SSCameraModel::Value* cell)
{
    if (!toRml(x, y, MASK_NONE))
        return sscamin::Over::World;
    Rml::Element* hover = gView.context->GetHoverElement();
    if (within(hover, "gridchip"))
        return sscamin::Over::GridChip;
    if (within(hover, "tiltknob") || within(hover, "tilthit"))
        return sscamin::Over::TiltKnob;
    for (Rml::Element* e = hover; e; e = e->GetParentNode())
    {
        const std::string& id = e->GetId();
        if (id.rfind("cell-", 0) == 0)
        {
            const int i = std::atoi(id.c_str() + 5);
            if (i >= 0 && i < (int)kCellCount)
            {
                if (cell)
                    *cell = kCells[i];
                return sscamin::Over::Cell;
            }
        }
    }
    return sscamin::Over::World;
}

Rml::Context* SSCameraView::rmlContext()
{
    return gView.shown ? gView.context : nullptr;
}

Rml::Element* SSCameraView::hoverAt(S32 x, S32 y, MASK mask)
{
    View& v = gView;
    if (!v.shown || !v.context || v.density <= 0.f)
        return nullptr;
    toRml(x, y, mask);
    return v.context->GetHoverElement();
}

void SSCameraView::toggleMenu()
{
    View& v = gView;
    if (!v.shown)
        return;
    openPopup(v.popup == "menu" ? std::string() : std::string("menu"));
}

void SSCameraView::openPanelWhere(const std::string& key, const std::string& kind, float right, float top, float bottom)
{
    View& v = gView;
    if (!v.shown || !v.document)
        return;
    if (v.popup == "where" && v.whereKey == key)
    {
        openPopup(std::string()); // a second press closes it
        return;
    }
    v.whereRows.clear();
    v.whereChoices.clear();
    int lines = 0;
    for (const sscampanel::WhereRow& r : sscampanel::whereRows(kind, str("PanelNotHere"), str("PanelFirstPlace")))
    {
        v.whereRows.push_back({ r.label, r.check && r.on, r.off, r.lineAbove });
        v.whereChoices.push_back(int(r.choice));
        lines += r.lineAbove ? 1 : 0;
    }
    v.whereKey = key;
    dirty("whereRows");
    // Under the more button, right edges aligned, inside the window (as the panel frame's menu in play).
    const float height = float(v.whereRows.size()) * 28.f + float(lines) * 9.f + 14.f;
    const sswhere::MenuAt at = sswhere::menuAt(right, top, bottom, 232.f, height, v.W, v.H);
    if (Rml::Element* menu = v.document->GetElementById("pwhere"))
    {
        menu->SetProperty("left", llformat("%.1fdp", at.x));
        menu->SetProperty("top", llformat("%.1fdp", at.above ? at.y - height : at.y));
    }
    openPopup("where");
}

bool SSCameraView::textEditing()
{
    if (!gView.shown || !gView.context)
        return false;
    Rml::Element* focus = gView.context->GetFocusElement();
    if (!focus || focus->GetOwnerDocument() != gView.document)
        return false;
    return focus->GetTagName() == "textarea" || (focus->GetTagName() == "input" && focus->GetAttribute<Rml::String>("type", "text") == "text");
}

bool SSCameraView::handleKey(KEY key, MASK mask)
{
    View& v = gView;
    if (!textEditing())
        return false;
    if (v.chatOpen && chatFocused())
    {
        // The chat line: Enter sends and closes it, Esc closes it (the text stays); every other key types.
        // Tab answers the next conversation that wrote, Shift+Tab the one before; Esc on the empty line, or Backspace on its empty "To:" chip,
        // goes back to nearby chat.
        const bool repeat = gKeyboard && gKeyboard->getKeyRepeated(key);
        sscamchat::Key k = sscamchat::Key::Other;
        switch (key)
        {
            case KEY_RETURN: k = sscamchat::Key::Enter; break;
            case KEY_ESCAPE: k = sscamchat::Key::Esc; break;
            case KEY_TAB:
                k = (mask & (MASK_CONTROL | MASK_ALT)) ? sscamchat::Key::Other
                    : (mask & MASK_SHIFT)              ? sscamchat::Key::BackTab
                                                       : sscamchat::Key::Tab;
                break;
            case KEY_BACKSPACE: k = sscamchat::Key::Backspace; break;
            default: break;
        }
        const Rml::Element* input = v.context->GetFocusElement();
        const bool empty = !input || input->GetAttribute<Rml::String>("value", "").empty();
        switch (sscamchat::route(true, v.barHidden, k, repeat, empty, v.chatToId.notNull()))
        {
            case sscamchat::Act::Send: chatSend(mask); markChanged(); return true;
            case sscamchat::Act::Close: chatClose(); markChanged(); return true;
            case sscamchat::Act::Swallow: return true;
            // (every open conversation, newest writer first: one that wrote before camera mode opened too)
            case sscamchat::Act::Next:
                v.chatTargets = ssNewUIChatRing();
                chatTarget(v.chatTargets.next(v.chatToId));
                markChanged();
                return true;
            case sscamchat::Act::Prev:
                v.chatTargets = ssNewUIChatRing();
                chatTarget(v.chatTargets.prev(v.chatToId));
                markChanged();
                return true;
            case sscamchat::Act::Nearby: chatTarget(LLUUID::null); markChanged(); return true;
            default: break;
        }
    }
    Rml::Input::KeyIdentifier ki = Rml::Input::KI_UNKNOWN;
    switch (key)
    {
        case KEY_ESCAPE:
        case KEY_RETURN:
            if (key == KEY_ESCAPE && hexTyping())
            {
                sscamlight::hexCancel(v.hex); // Esc in the hex field: back to the colour, nothing applied
                set(v.hexText, v.hex.text, "hexText");
                set(v.hexError, v.hex.error, "hexError");
            }
            if (Rml::Element* focus = v.context->GetFocusElement())
                focus->Blur(); // done typing; the value is already written
            markChanged();
            return true;
        case KEY_BACKSPACE: ki = Rml::Input::KI_BACK; break;
        case KEY_DELETE: ki = Rml::Input::KI_DELETE; break;
        case KEY_LEFT: ki = Rml::Input::KI_LEFT; break;
        case KEY_RIGHT: ki = Rml::Input::KI_RIGHT; break;
        case KEY_HOME: ki = Rml::Input::KI_HOME; break;
        case KEY_END: ki = Rml::Input::KI_END; break;
        case KEY_TAB: ki = Rml::Input::KI_TAB; break;
        default: break;
    }
    // The standard editing keys: select all, copy, cut, paste (the viewer's clipboard, ssrmluihost.cpp).
    static const std::pair<KEY, Rml::Input::KeyIdentifier> kEditKeys[] = {
        { 'A', Rml::Input::KI_A }, { 'C', Rml::Input::KI_C }, { 'X', Rml::Input::KI_X }, { 'V', Rml::Input::KI_V } };
    for (const auto& [letter, id] : kEditKeys)
        if (ki == Rml::Input::KI_UNKNOWN && (mask & MASK_CONTROL) && key == letter)
            ki = id;
    if (ki != Rml::Input::KI_UNKNOWN)
        v.context->ProcessKeyDown(ki, rmlModifiers(mask));
    markChanged();
    return true; // every other key is the field's while it has the keyboard
}

bool SSCameraView::handleNavKey(KEY key, MASK mask)
{
    View& v = gView;
    if (!v.shown || !v.context || textEditing())
        return false;
    // Tab / Shift+Tab: through the overlay's controls (spec 7.3).
    if (key == KEY_TAB && !(mask & (MASK_CONTROL | MASK_ALT)))
    {
        v.context->ProcessKeyDown(Rml::Input::KI_TAB, rmlModifiers(mask));
        markChanged();
        return true;
    }
    // The send card: Enter sends (a field being typed in let go of Enter already).
    if (v.sendOpen && key == KEY_RETURN && mask == MASK_NONE)
    {
        sendGo();
        markChanged();
        return true;
    }
    Rml::Element* focus = v.context->GetFocusElement();
    const bool ours = focus && focus != v.document && focus->GetOwnerDocument() == v.document;
    // Space activates the focused control; Enter does too while a popover, menu or card is open
    // (with nothing open, Enter is the shutter). A control hidden since it was clicked keeps
    // RmlUi's focus: it never fires again.
    if (mask == MASK_NONE && (key == ' ' || key == KEY_RETURN)
        && sscamin::navActivatesFocus(key == ' ' ? sscamin::NavKey::Space : sscamin::NavKey::Enter, ours,
                                      ours && focus->IsVisible(true), menuOpen()))
    {
        focus->Click();
        markChanged();
        return true;
    }
    return false;
}

bool SSCameraView::handleChar(llwchar uni_char)
{
    if (gView.shown && sscamchat::takeOpenChar(gView.chatOpenChar, now()))
        return true; // the character of the T that opened the line is not typed in it
    if (!textEditing() || uni_char < 0x20)
        return false;
    gView.context->ProcessTextInput(static_cast<Rml::Character>(uni_char));
    markChanged();
    return true;
}

bool SSCameraView::popupOpen()
{
    return gView.shown && (gView.helpOpen || !gView.popup.empty() || gView.cardOpen || gView.sendOpen);
}

bool SSCameraView::menuOpen()
{
    return gView.shown && (gView.helpOpen || !gView.popup.empty() || gView.cardMore || gView.sendOpen);
}

void SSCameraView::closePopup()
{
    View& v = gView;
    if (v.cardMore)
    {
        set(v.cardMore, false, "cardMore"); // the innermost first
        return;
    }
    if (v.sendOpen)
    {
        closeSendCard(); // the shot is not sent
        return;
    }
    showHelp(false);
    openPopup(std::string());
    set(v.cardOpen, false, "cardOpen");
}

void SSCameraView::toggleReview()
{
    View& v = gView;
    if (!v.shown)
        return;
    if (v.cardOpen)
        set(v.cardOpen, false, "cardOpen");
    else if (SSCameraReview::count())
        fillCard((int)SSCameraReview::count() - 1);
    refreshReview();
}

bool SSCameraView::reviewOpen()
{
    return gView.shown && gView.cardOpen;
}

bool SSCameraView::handleReviewKey(KEY key, MASK mask)
{
    View& v = gView;
    if (!v.shown || !v.cardOpen || mask != MASK_NONE || (key != KEY_LEFT && key != KEY_RIGHT) || v.cardMore)
        return false;
    const int i = shotIndex(v.cardSerial), n = (int)SSCameraReview::count();
    if (i >= 0 && n > 0)
        fillCard(llclamp(i + (key == KEY_LEFT ? -1 : 1), 0, n - 1));
    refreshReview();
    markChanged();
    return true;
}

bool SSCameraView::helpOpen()
{
    return gView.shown && gView.helpOpen;
}

void SSCameraView::forgetShots()
{
    View& v = gView;
    for (U32 serial : v.exposed)
        releaseShot(serial);
    v.exposed.clear();
    v.thumbs.clear();
    v.cardOpen = false;
    if (v.model)
    {
        v.model.DirtyVariable("thumbs");
        v.model.DirtyVariable("cardOpen");
    }
    markChanged();
}

void SSCameraView::showHelp(bool show)
{
    if (show)
    {
        buildHelp(); // the keys as they are bound now
        openPopup(std::string());
    }
    set(gView.helpOpen, show, "helpOpen");
}

void SSCameraView::setControlsOpen(bool open)
{
    gSavedSettings.setBOOL("SLCameraModeControlsOpen", open);
    View& v = gView;
    set(v.controlsOpen, open, "controlsOpen");
    if (open)
        v.hintSince = now(); // opening Controls teaches its wheel once more
    buildHints();
}
