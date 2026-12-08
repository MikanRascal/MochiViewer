// #703 The new interface's status bar and its menus (RML): the viewer's controllers load them
// (ssnewuistatus.cpp, ssnewuimenus.cpp) and the offscreen lab renders them with sample models
// (indra/rmluilab). Layout only, as ssnewuidocs.h: colours, type and the controls come from the
// kit (ssnewuikitstyle.cpp) through SSNewUIKit::themed; the newui-kit check holds them to that.
// Standard C++ only (the lab includes it).
#pragma once

namespace SSNewUIStatusDocs
{
// The status area (board 1, decision 1): the top bar's right pill, at the window's right edge on the
// top bar's line (SSNewUI places it with the bar through ssbar::fit: on a narrow window its parts fold,
// all but the clock and the L$, and last it moves under the top bar). The parts run left to right as below, the clock
// rightmost. Shown by default: L$ (a
// chip with a chevron: Buy L$ and Shop behind it), camera presets, graphics presets, gestures, media,
// volume, the frame rate (in colour) and the clock; the optional parcel, ping / packet loss and
// bandwidth come before the L$ chip when switched on. The bell (board 2, decision 4) is the first part,
// tinted, shown only while cards wait top right, with their number; a click opens the list at the card
// column's end. The chat chip (board 2, decision 1) stands before it: a speech bubble and the number of unread
// conversations plus waiting requests, there only while that is above 0; a click opens the Chat at the newest. The tip card shows under the hovered part.
// Data model "status".
inline constexpr const char* kStatusRml = R"rml(<rml><head><title>status</title><style>
body { position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: none; }
#statwrap { position: absolute; right: 4dp; top: 4dp; pointer-events: none; }
#stats { pointer-events: auto; padding: 2dp 8dp 2dp 3dp; } /* board 1: 3 dp in, 8 dp after the clock */
#st-fps .v { display: inline-block; min-width: 22dp; text-align: right; }
#st-time .v { font-weight: normal; }
#stipwrap { position: absolute; width: 280dp; visibility: hidden; }
#stipwrap.shown { visibility: visible; }
.p-voice { decorator: llimage(NewUI_NoVoice_Icon solid); }
.p-fly { decorator: llimage(NewUI_NoFly_Icon solid); }
.p-push { decorator: llimage(NewUI_NoPush_Icon solid); }
.p-build { decorator: llimage(NewUI_NoBuild_Icon solid); }
.p-scripts { decorator: llimage(NewUI_NoScripts_Icon solid); }
.p-seeavs { decorator: llimage(NewUI_HiddenAvatars_Icon solid); }
.p-damage { decorator: llimage(NewUI_Damage_Icon solid); }
.i-presets { decorator: llimage(NewUI_GraphicsPresets_Icon solid); }
.i-camera { decorator: llimage(NewUI_CameraPresets_Icon solid); }
.i-gestures { decorator: llimage(NewUI_Gestures_Icon solid); }
.i-bell { decorator: llimage(NewUI_Bell_Icon solid); }
.i-chat { decorator: llimage(NewUI_Chat_Icon solid); }
</style></head><body><div data-model="status">
<div id="statwrap"><div id="stats" class="stats floatbar toppill">
  <div id="st-chat" class="st bell on" data-if="chat != ''" data-event-click="click('chat')"><div class="sic i-chat"></div><span class="v">{{chat}}</span></div>
  <div id="st-bell" class="st bell on" data-if="bell != ''" data-event-click="click('bell')"><div class="sic i-bell"></div><span class="v">{{bell}}</span></div>
  <div id="st-parcel" class="st" data-if="showParcel" data-event-click="click('parcel')">
    <span class="v muted">{{rating}}</span>
    <div class="sic p-voice warn" data-if="noVoice"></div><div class="sic p-fly warn" data-if="noFly"></div>
    <div class="sic p-push warn" data-if="noPush"></div><div class="sic p-build warn" data-if="noBuild"></div>
    <div class="sic p-scripts warn" data-if="noScripts"></div><div class="sic p-seeavs warn" data-if="noSeeAvs"></div>
    <div class="sic p-damage bad" data-if="damage"></div><span class="v bad" data-if="damage">{{health}}</span>
  </div>
  <div id="st-net" class="st" data-if="showNet" data-event-click="click('net')">
    <span class="v" data-class-good="pingLevel == 1" data-class-warn="pingLevel == 2" data-class-bad="pingLevel == 3">{{ping}}</span><span class="u">ms</span>
    <span class="v" data-class-good="lossLevel == 1" data-class-warn="lossLevel == 2" data-class-bad="lossLevel == 3">{{loss}}</span><span class="u">% loss</span>
  </div>
  <div id="st-bw" class="st" data-if="showBandwidth" data-event-click="click('net')"><span class="v">{{bandwidth}}</span><span class="u">kbps</span></div>
  <div id="st-money" class="st bal" data-if="showBalance" data-class-on="menuOn == 'balance'" data-event-click="click('balance')"><span class="amt">{{balance}}</span><span class="chev down"></span></div>
  <div id="st-camera" class="st" data-class-on="popOn == 'camera'" data-if="showCamera" data-event-click="click('camera')"><div class="sic i-camera"></div></div>
  <div id="st-presets" class="st" data-class-on="popOn == 'graphics'" data-if="showPresets" data-event-click="click('presets')"><div class="sic i-presets"></div></div>
  <div id="st-gestures" class="st" data-class-on="popOn == 'gestures'" data-if="showGestures" data-event-click="click('gestures')"><div class="sic i-gestures"></div></div>
  <div id="st-media" class="st" data-if="showMedia" data-class-on="popOn == 'media'" data-class-off="!mediaUsable" data-event-click="click('media')"><div class="sic" data-style-decorator="mediaIcon"></div></div>
  <div id="st-volume" class="st" data-class-on="popOn == 'volume'" data-if="showVolume" data-event-click="click('volume')"><div class="sic" data-class-bad="muted" data-style-decorator="volumeIcon"></div></div>
  <div id="st-fps" class="st" data-if="showFps" data-event-click="click('fps')">
    <span class="v" data-class-best="fpsLevel == 5" data-class-good="fpsLevel == 1" data-class-warn="fpsLevel == 2" data-class-bad="fpsLevel == 3">{{fps}}</span><span class="u">fps</span>
  </div>
  <div id="st-time" class="st info clock" data-if="showTime"><span class="v">{{time}}</span></div>
</div></div>
<div id="stipwrap" data-class-shown="tip != ''"><div class="tipcard"><div class="tt">{{tip}}</div><div class="tw" data-if="tipWhat != ''">{{tipWhat}}</div>
  <div class="tc" data-if="tipClick != ''">{{tipClick}}</div></div></div>
</div></body></rml>)rml";

// The Menu (board 3; F10, the top bar's Menu button) and the small menus (the L$ actions, the classic
// menus browsed, a classic context menu), one document, data model "smenu" (ssnewuimenus.cpp).
// The Menu: the left column (Settings, the classic menus, Windows, Status bar, Auto-hide bars, Reset
// the layout, Use the classic interface) and the open menu's items in columns, one line each, 28 dp,
// keys right-aligned, a chevron to a submenu, a pin button on the row pointed at. The small menus:
// a check box for toggles, the keys, a chevron for a submenu, a head with the way back.
inline constexpr const char* kStatusMenuRml = R"rml(<rml><head><title>smenu</title><style>
body { position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: none; }
#mscrim { pointer-events: auto; }
#menu { pointer-events: auto; width: 300dp; top: 40dp; right: 8dp; box-sizing: border-box; overflow-y: auto; }
#menu.browsing { width: auto; height: auto; overflow: hidden; }
.mm { display: flex; flex-direction: row; align-items: stretch; }
.mml { display: flex; flex-direction: column; width: 193dp; flex: 0 0 193dp; padding-right: 6dp; border-right: 1dp $border; } /* 200 dp with its padding and line (board 3) */
.mlw { flex: 0 0 auto; }
.mlw.grow { flex: 1 1 auto; }
.mmr { display: flex; flex-direction: column; margin-left: 6dp; }
.mcols { display: flex; flex-direction: row; }
.mcol { display: flex; flex-direction: column; width: 240dp; flex: 0 0 240dp; }
.mcol + .mcol { margin-left: 6dp; }
.mm .opt { box-sizing: border-box; height: $rowH; min-height: $rowH; padding: 0 10dp; gap: 10dp; white-space: nowrap; }
.mm .opt.on { background-color: $selected; font-weight: $weightStrong; }
.mm .opt.sel { background-color: $hover; }
.mm .opt.off { color: $muted; opacity: 0.55; cursor: default; }
.mm .opt.off:hover { background-color: transparent; }
.mm .label { flex: 1 1 0; min-width: 0; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.mm .kc { flex: 0 0 auto; height: 16dp; line-height: 14dp; padding: 0 4dp; box-sizing: border-box; border: 1dp $borderStrong;
          border-radius: $radiusControl; font-size: $fontCaption; color: $muted; font-weight: normal; }
.mm .mchev { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_ChevronRight_Icon solid); image-color: $muted; }
.mm .mgear { width: 15dp; height: 15dp; flex: 0 0 15dp; margin-left: -2dp; decorator: llimage(NewUI_Settings_Icon solid); image-color: $muted; }
.mm .mk { width: 14dp; height: 14dp; flex: 0 0 14dp; }
.mm .mcheck { width: 14dp; height: 14dp; decorator: llimage(NewUI_Check_Icon solid); image-color: $text; }
.mm .pinb { display: none; position: relative; width: 20dp; height: 20dp; flex: 0 0 20dp; margin-right: 6dp; border-radius: $radiusControl;
            align-items: center; justify-content: center; cursor: pointer; }
.mm .opt:hover .pinb, .mm .opt.sel .pinb, .mm .pinb.pinned { display: flex; }
.mm .pinb:hover, .mm .pinb.pinned { background-color: $selected; }
.mm .pic { width: 13dp; height: 13dp; decorator: llimage(NewUI_Pin_Icon solid); image-color: $muted; }
.mm .pinb:hover .pic, .mm .pinb.pinned .pic { image-color: $text; }
.mm .mhr { height: 1dp; background-color: $border; margin: 5dp 4dp; }
.mm .toggle { flex: 0 0 30dp; }
.mm .mhead { display: flex; flex-direction: row; align-items: center; height: $rowH; padding: 0 4dp; }
.mm .mhead .title { flex: 1 1 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.mm .mback { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_ChevronLeft_Icon solid); image-color: $muted; }
/* in-game round 1: the way back on the title's row, its arrow centred in a 22 dp button (a block icon in
   the line-height button sat at its top left, above the title) */
.mm .mhead .btn { display: flex; flex-direction: row; align-items: center; justify-content: center; flex: 0 0 22dp; width: 22dp; height: 22dp;
                  padding: 0; margin-right: 4dp; }
.mm .mhead .btn:hover .mback { image-color: $text; }
.mm .mnote { padding: 4dp 10dp 0 10dp; }
/* the actions' menus (a pin's right-click menu, board 1b): a tick column, "›" on a submenu row, the
   submenu beside it */
#menu .opt.open { background-color: $hover; }
.atick { width: 13dp; height: 13dp; decorator: llimage(NewUI_Check_Icon solid); image-color: $accent; }
.achev { width: 12dp; height: 12dp; flex: 0 0 12dp; margin-left: auto; decorator: llimage(NewUI_ChevronRight_Icon solid); image-color: $muted; }
#fly { pointer-events: auto; position: absolute; width: 200dp; box-sizing: border-box; }
</style></head><body><div data-model="smenu">
<div id="mscrim" class="scrim clear" data-event-click="close()"></div>
<div id="menu" class="popover menu" data-event-mousescroll="scroll(ev.wheel_delta_y)">
  <div class="mm" data-if="browsing">
    <div class="mml">
      <div class="mlw" data-for="r : left" data-class-grow="r.grow">
        <div class="mhr" data-if="r.sep"></div>
        <div class="opt" data-if="!r.sep &amp;&amp; !r.grow" data-attr-id="'ml-' + r.at" data-class-on="r.open" data-class-sel="r.sel"
             data-class-bad="r.bad" data-event-click="pickLeft(r.at)">
          <div class="mgear" data-if="r.gear"></div>
          <div class="label">{{r.label}}</div>
          <div class="pinb" data-if="r.pin" data-class-pinned="r.pinned" data-attr-title="r.tip" data-event-click="pin(r.id)"><div class="pic"></div></div>
          <div class="kc" data-if="r.hint != ''">{{r.hint}}</div>
          <div class="mchev" data-if="r.branch"></div>
          <div class="toggle" data-if="r.toggle" data-class-on="r.on" role="switch"><div class="knob"></div></div>
        </div>
      </div>
    </div>
    <div class="mmr">
      <div class="mhead" data-if="canBack"><div class="btn" data-event-click="back()"><div class="mback"></div></div><div class="title">{{title}}</div></div>
      <div class="mcols">
        <div class="mcol" data-for="c : cols">
          <div class="opt" data-for="r : c.rows" data-attr-id="'mi-' + r.at" data-class-off="r.off" data-class-sel="r.sel" data-event-click="pickItem(r.id)">
            <div class="mk" data-if="marks"><div class="mcheck" data-if="r.check &amp;&amp; r.on"></div></div>
            <div class="label">{{r.label}}</div>
            <div class="pinb" data-if="r.pin" data-class-pinned="r.pinned" data-attr-title="r.tip" data-event-click="pin(r.id)"><div class="pic"></div></div>
            <div class="kc" data-if="r.hint != ''">{{r.hint}}</div>
            <div class="mchev" data-if="r.branch"></div>
          </div>
        </div>
      </div>
      <div class="caption mnote" data-if="note != ''">{{note}}</div>
    </div>
  </div>
  <div data-if="!browsing">
  <div class="mhead" data-if="title != ''">
    <div class="btn" data-if="canBack" data-event-click="back()"><span class="chev left"></span></div><div class="title">{{title}}</div>
  </div>
  <div data-for="r : rows">
    <div class="sep" data-if="r.sep"></div>
    <div class="opt" data-if="!r.sep" data-attr-id="'mrow-' + it_index" data-class-selected="it_index == selected" data-class-off="r.off" data-class-bad="r.bad"
         data-class-open="r.branch &amp;&amp; flyOf >= 0 &amp;&amp; it_index == selected" data-event-mouseover="hover(it_index)" data-event-click="pick(it_index)">
      <div class="mk"><div class="ckb" data-if="r.check &amp;&amp; !r.tick" data-class-on="r.on"><div class="t"></div></div><div class="atick" data-if="r.tick &amp;&amp; r.on"></div></div>
      <div class="label">{{r.label}}</div><div class="hk" data-if="r.hint != ''">{{r.hint}}</div><div class="achev" data-if="r.branch"></div>
    </div>
  </div>
  <div class="caption" data-if="more != ''">{{more}}</div>
</div></div>
<div id="fly" class="popover menu" data-if="flyOf >= 0">
  <div data-for="r : fly">
    <div class="sep" data-if="r.sep"></div>
    <div class="opt" data-if="!r.sep" data-class-selected="it_index == flySel" data-class-off="r.off" data-class-bad="r.bad" data-event-mouseover="flyHover(it_index)" data-event-click="flyPick(it_index)">
      <div class="mk"><div class="atick" data-if="r.on"></div></div><div class="label">{{r.label}}</div>
    </div>
  </div>
</div></div></body></rml>)rml";
// The status area's popovers (decision 15, option A of board 15; ssnewuistatuspop.h has the rules): the
// classic pull-downs of the volume, media, graphics presets, camera presets and gestures icons as kit
// popovers, a menu's raised surface (radius 14, 6 dp inside) under the status area, right-aligned to it.
// One document, data model "spop" (ssnewuistatuspopover.cpp); `kind` names the popover open ("" none).
// Kept open (a right-click, a click, a key) it lies over a clear scrim: a press outside closes it.
//  - volume: seven rows (All, Voice, Music, Media, Sounds, Ambient, Interface): the mute button, the
//    name, a 108 dp slider filled to its thumb and the value in per cent ("Off" muted, the crossed
//    speaker); a line under All; the link "Sound and media settings".
//  - media: the places as a segmented choice, then what plays (playing first): its play / pause
//    button, its name, its kind and distance; the chosen row opens its volume and Zoom in under it;
//    Play all, Stop all and the link "Media settings".
//  - graphics: Quality and speed (seven stops, four named), Preset, Draw distance, Avatar complexity
//    limit, Brightness, Upscaling (decision 8.2), the link "Graphics settings".
//  - camera: the three views, a line, "Saved" and the saved presets, the active one ticked; the link
//    "Camera position settings".
//  - gestures: "Active set", the sets (the active one ticked), a line, Manage gesture sets.
inline constexpr const char* kStatusPopRml = R"rml(<rml><head><title>spop</title><style>
body { position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: none; }
#pscrim { pointer-events: auto; }
#pop { pointer-events: auto; padding: 6dp; box-sizing: border-box; }
#pop.k-volume { width: 292dp; }
#pop.k-media { width: 340dp; }
#pop.k-graphics { width: 364dp; }
#pop.k-camera, #pop.k-gestures { width: 224dp; }
.sp-row { display: flex; flex-direction: row; align-items: center; height: 32dp; padding: 0 8dp; gap: 8dp; }
.sp-row.first { border-bottom: 1dp $border; margin-bottom: 2dp; height: 34dp; }
.sp-name { flex: 1 1 0; white-space: nowrap; }
.sp-val { flex: 0 0 44dp; width: 44dp; text-align: right; white-space: nowrap; }
.dim .sp-name, .dim .sp-val { color: $muted; }
.sp-mute, .sp-play { display: flex; align-items: center; justify-content: center; width: 22dp; height: 22dp; flex: 0 0 22dp;
                     border-radius: $radiusControl; cursor: pointer; tab-index: auto; }
.sp-mute:hover, .sp-play:hover, .sp-mute:focus, .sp-play:focus { background-color: $hover; }
.sp-ic { width: 16dp; height: 16dp; image-color: $text; }
.dim .sp-ic { image-color: $muted; }
.sp-mute.off { cursor: default; }
.sp-mute.off:hover { background-color: transparent; }
/* a slider filled to its thumb (rule 5.5): the kit's range input over a track and its accent fill */
.sp-slider { position: relative; width: 108dp; height: 16dp; flex: 0 0 108dp; }
.sp-track { position: absolute; left: 0; right: 0; top: 6dp; height: 4dp; border-radius: 2dp; background-color: $chip; }
.sp-fw { position: absolute; left: 6dp; right: 6dp; top: 6dp; height: 4dp; }
.sp-fill { position: absolute; left: -6dp; top: 0; height: 4dp; padding-left: 6dp; border-radius: 2dp; background-color: $accent; }
.dim .sp-fill { background-color: $muted; }
.sp-slider input.range { position: absolute; left: 0; top: 0; width: 100%; height: 16dp; }
.sp-slider input.range slidertrack { background-color: transparent; }
.sp-slider input.range sliderbar { background-color: $text; }
.sp-tick { position: absolute; top: -1dp; width: 6dp; height: 6dp; margin-left: -3dp; border-radius: 3dp; background-color: $borderStrong; }
.sp-tick.lit { background-color: $accent; }
.sp-line { height: 1dp; background-color: $border; margin: 4dp 8dp; }
.sp-link { display: block; padding: 6dp 8dp 4dp 8dp; text-decoration: underline; tab-index: auto; }
.sp-link:focus { background-color: $hover; border-radius: $radiusControl; }
.sp-cap { padding: 4dp 8dp 4dp 8dp; }
.sp-opt { height: 28dp; box-sizing: border-box; padding: 0 8dp; gap: 8dp; }
.sp-opt.on { background-color: $selected; font-weight: $weightStrong; }
.sp-opt:focus { background-color: $hover; }
.sp-opt.on:focus { background-color: $selected; }
.sp-mk { width: 14dp; height: 14dp; flex: 0 0 14dp; }
.sp-check { width: 14dp; height: 14dp; decorator: llimage(NewUI_Check_Icon solid); image-color: $text; }
.sp-opt .label { flex: 1 1 0; white-space: nowrap; }
/* media */
.sp-seg { margin: 2dp 2dp 6dp 2dp; }
.sp-seg .seg { white-space: nowrap; padding: 0 4dp; }
.sp-list { max-height: 300dp; overflow-y: auto; }
.sp-media { height: 28dp; box-sizing: border-box; padding: 0 8dp 0 4dp; gap: 8dp; }
.sp-media.on { background-color: $selected; }
/* a long name ends in an ellipsis before the kind and distance, which keep their width (owner, in-game) */
.sp-mname { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.sp-mname.strong { font-weight: $weightStrong; }
.sp-kind { flex: 0 0 auto; white-space: nowrap; text-align: right; margin-left: 8dp; }
.sp-sub { display: flex; flex-direction: row; align-items: center; height: 32dp; padding: 0 8dp 0 34dp; gap: 8dp; }
.sp-sub .sp-val { flex: 0 0 40dp; width: 40dp; text-align: left; }
.sp-sub .btn { border: 1dp $border; margin-left: auto; }
.sp-empty { padding: 6dp 8dp; }
.sp-foot { display: flex; flex-direction: row; align-items: center; gap: 4dp; padding: 2dp 2dp 0 2dp; }
.sp-foot .btn { border: 1dp $border; }
.sp-foot .btn.off { opacity: 0.45; cursor: default; }
.sp-foot .btn.off:hover { background-color: transparent; }
.sp-foot .sp-link { margin-left: auto; padding: 4dp 6dp; }
/* graphics */
.sp-qhead { padding: 6dp 8dp 8dp 8dp; }
.sp-q { width: auto; flex: 0 0 auto; margin: 0 8dp; }
.sp-qn { position: relative; height: 22dp; margin: 4dp 14dp 2dp 14dp; color: $muted; }
.sp-qn div { position: absolute; top: 0; width: 60dp; margin-left: -30dp; text-align: center; white-space: nowrap; }
.sp-qn .lo { left: -6dp; margin-left: 0; text-align: left; }
.sp-qn .hi { left: auto; right: -6dp; margin-left: 0; text-align: right; }
.sp-qn .on { color: $text; font-weight: $weightStrong; }
.sp-grow { display: flex; flex-direction: row; align-items: center; height: 32dp; padding: 0 8dp; gap: 8dp; }
.sp-grow .sp-val { flex: 0 0 56dp; width: 56dp; }
.sp-grow select { flex: 0 0 180dp; width: 180dp; }
</style></head><body><div data-model="spop">
<div id="pscrim" class="scrim clear" data-if="scrim" data-event-click="close()"></div>
<div id="pop" class="popover" data-if="kind != ''" data-class-k-volume="kind == 'volume'" data-class-k-media="kind == 'media'"
     data-class-k-graphics="kind == 'graphics'" data-class-k-camera="kind == 'camera'" data-class-k-gestures="kind == 'gestures'">
  <div data-if="kind == 'volume'">
    <div class="sp-row" data-for="r : vol" data-class-first="it_index == 0" data-class-dim="r.muted || r.off">
      <div class="sp-mute" data-class-off="r.off" data-attr-title="r.tip" data-event-click="mute(it_index)"><div class="sp-ic" data-style-decorator="r.icon"></div></div>
      <div class="sp-name">{{r.label}}</div>
      <div class="sp-slider"><div class="sp-track"></div><div class="sp-fw"><div class="sp-fill" data-style-width="r.fill"></div></div>
        <input type="range" class="range" min="0" max="1" step="0.025" data-attr-value="r.level" data-attrif-disabled="r.off" data-event-change="level(it_index, ev.value)"/></div>
      <div class="sp-val">{{r.text}}</div>
    </div>
    <div class="sp-line"></div>
    <div class="link sp-link" data-event-click="link()">{{linkLabel}}</div>
  </div>
  <div data-if="kind == 'media'">
    <div class="segmented sp-seg"><div class="seg" data-for="f : filters" data-class-on="it_index == filter" data-event-click="filter(it_index)">{{f}}</div></div>
    <div class="sp-list">
      <div data-for="m : media">
        <div class="opt sp-media" data-class-on="m.chosen" data-attr-title="m.full" data-event-click="choose(it_index)">
          <div class="sp-play" data-attr-title="m.tip" data-event-click="act(it_index)"><div class="sp-ic" data-style-decorator="m.icon"></div></div>
          <div class="sp-mname" data-class-strong="m.playing">{{m.name}}</div>
          <div class="caption sp-kind">{{m.kind}}</div>
        </div>
        <div class="sp-sub" data-if="m.chosen">
          <div class="sp-slider" data-if="m.canVolume"><div class="sp-track"></div><div class="sp-fw"><div class="sp-fill" data-style-width="m.fill"></div></div>
            <input type="range" class="range" min="0" max="1" step="0.025" data-attr-value="m.level" data-event-change="mediaLevel(it_index, ev.value)"/></div>
          <div class="sp-val" data-if="m.canVolume">{{m.text}}</div>
          <div class="btn" data-if="m.canZoom" data-event-click="zoom(it_index)">{{m.zoom}}</div>
        </div>
      </div>
      <div class="caption sp-empty" data-if="media.size == 0">{{empty}}</div>
    </div>
    <div class="sp-line"></div>
    <div class="sp-foot">
      <div class="btn" data-class-off="!canPlayAll" data-event-click="playAll()">Play all</div>
      <div class="btn" data-class-off="!canStopAll" data-event-click="stopAll()">Stop all</div>
      <div class="link sp-link" data-event-click="link()">{{linkLabel}}</div>
    </div>
  </div>
  <div data-if="kind == 'graphics'">
    <div class="sp-qhead">Quality and speed</div>
    <div class="sp-slider sp-q"><div class="sp-track"></div><div class="sp-fw"><div class="sp-fill" data-style-width="qualityFill"></div>
        <div class="sp-tick" data-for="t : ticks" data-class-lit="it_index &lt;= quality" data-style-left="t"></div></div>
      <input type="range" class="range" min="0" max="6" step="1" data-attr-value="quality" data-event-change="quality(ev.value)"/></div>
    <div class="sp-qn"><div class="lo" data-class-on="quality == 0">Low</div><div style="left: 33.33%;" data-class-on="quality == 2">Mid</div>
      <div style="left: 66.67%;" data-class-on="quality == 4">High</div><div class="hi" data-class-on="quality == 6">Ultra</div></div>
    <div class="sp-grow"><div class="sp-name">Preset</div>
      <select id="sp-preset" data-event-change="preset(ev.value)"><option data-for="o : presets" data-attr-value="o.value">{{o.label}}</option></select></div>
    <div class="sp-grow"><div class="sp-name">Draw distance</div>
      <div class="sp-slider"><div class="sp-track"></div><div class="sp-fw"><div class="sp-fill" data-style-width="drawFill"></div></div>
        <input type="range" class="range" min="8" max="4096" step="8" data-attr-value="draw" data-event-change="draw(ev.value)"/></div>
      <div class="sp-val">{{drawText}}</div></div>
    <div class="sp-grow"><div class="sp-name">Avatar complexity limit</div>
      <div class="sp-slider"><div class="sp-track"></div><div class="sp-fw"><div class="sp-fill" data-style-width="arcFill"></div></div>
        <input type="range" class="range" min="1" max="101" step="1" data-attr-value="arc" data-event-change="arc(ev.value)"/></div>
      <div class="sp-val">{{arcText}}</div></div>
    <div class="sp-grow"><div class="sp-name">Brightness</div>
      <div class="sp-slider"><div class="sp-track"></div><div class="sp-fw"><div class="sp-fill" data-style-width="brightFill"></div></div>
        <input type="range" class="range" min="0.5" max="4" step="0.1" data-attr-value="bright" data-event-change="bright(ev.value)"/></div>
      <div class="sp-val">{{brightText}}</div></div>
    <div class="sp-grow"><div class="sp-name">Upscaling</div>
      <select id="sp-upscaler" data-event-change="upscaler(ev.value)"><option data-for="o : upscalers" data-attr-value="o.value" data-attrif-disabled="o.off">{{o.label}}</option></select></div>
    <div class="sp-line"></div>
    <div class="link sp-link" data-event-click="link()">{{linkLabel}}</div>
  </div>
  <div data-if="kind == 'camera'">
    <div data-for="c : camera">
      <div class="sp-line" data-if="c.first"></div><div class="caption sp-cap" data-if="c.first">Saved</div>
      <div class="opt sp-opt" data-class-on="c.on" data-event-click="pick(it_index)"><div class="sp-mk"><div class="sp-check" data-if="c.on"></div></div><div class="label">{{c.label}}</div></div>
    </div>
    <div class="sp-line"></div>
    <div class="link sp-link" data-event-click="link()">{{linkLabel}}</div>
  </div>
  <div data-if="kind == 'gestures'">
    <div class="caption sp-cap">Active set</div>
    <div class="opt sp-opt" data-for="g : gestures" data-class-on="g.on" data-event-click="pick(it_index)"><div class="sp-mk"><div class="sp-check" data-if="g.on"></div></div><div class="label">{{g.label}}</div></div>
    <div class="caption sp-empty" data-if="gestures.size == 0">{{empty}}</div>
    <div class="sp-line"></div>
    <div class="opt sp-opt" data-event-click="link()"><div class="sp-mk"></div><div class="label">{{linkLabel}}</div></div>
  </div>
</div></div></body></rml>)rml";
} // namespace SSNewUIStatusDocs
