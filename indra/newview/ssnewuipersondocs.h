// #703 The person card and the person menu's document (task 20; board 8, decision 7): one document over
// the others, never focused, shown only where the card or a menu is open (ssnewuiperson.cpp, model
// "person"). Sizes in dp, kept in step with ssnewuipersoncard.h (kCardW, kPictureDp, kMenuW, kRowDp,
// kSepDp, kPermsDp). Colours are the kit's tokens: the name in the text colour, a friend's in the friend colour (the
// friend icon too while SLFriendIcon is on); Block and Remove friend in the bad colour (.opt.bad), Report not.
#pragma once

namespace SSNewUIPersonDocs
{
inline constexpr const char* kPersonRml = R"rml(<rml><head><title>person</title><style>
body { position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: none; }
/* the card (board 8): raised, corners 16, 10 dp in, its parts 10 dp apart (.ncard: the kit's card) */
#pcard { position: absolute; width: 348dp; gap: 10dp; z-index: 1; }
.pch { display: flex; flex-direction: row; align-items: center; gap: 10dp; height: 40dp; }
.ppic { position: relative; width: 40dp; height: 40dp; flex: 0 0 40dp; border-radius: 20dp; background-color: $selected;
        text-align: center; line-height: 40dp; font-size: $fontCaption; font-weight: $weightStrong; color: $text; }
.ppic .img { position: absolute; left: 0; top: 0; width: 40dp; height: 40dp; }
/* presence (a friend's): a 14 dp dot on the picture's corner, ringed in the surface; online is green,
   offline an empty ring (rule 6.1: the caption says it too) */
.sdot { position: absolute; right: -4dp; bottom: -4dp; width: 14dp; height: 14dp; border-radius: 7dp; background-color: $solidRaised; }
.sdot .in { position: absolute; left: 2dp; top: 2dp; width: 10dp; height: 10dp; border-radius: 5dp; background-color: $muted; }
.sdot .in .core { position: absolute; left: 2dp; top: 2dp; width: 6dp; height: 6dp; border-radius: 3dp; background-color: $solidRaised; }
.sdot.on .in { background-color: $ok; }
.sdot.on .in .core { display: none; }
.pwho { display: flex; flex-direction: column; flex: 1 1 0; min-width: 0; }
.pcn { display: flex; flex-direction: row; align-items: center; height: 20dp; line-height: 20dp; font-size: $fontTitle;
       font-weight: $weightStrong; color: $text; cursor: pointer; white-space: nowrap; }
.pcn .t { flex: 0 1 auto; min-width: 0; overflow: hidden; text-overflow: ellipsis; }
.pcn.fr { color: $friend; }
.pcn.hid { cursor: default; }
.pfi { width: 15dp; height: 15dp; flex: 0 0 15dp; margin-left: 4dp; decorator: llimage(NewUI_Friend_Icon solid); image-color: $friend; }
.pcap { display: block; height: 14dp; line-height: 14dp; font-size: $fontCaption; color: $muted; white-space: nowrap;
        overflow: hidden; text-overflow: ellipsis; }
/* the actions: 22 dp buttons 4 dp apart, the first filled, sharing the card's width (8 dp sides, no 64 dp minimum: four
   window-footer buttons are wider than the card); the more button at the right, inside it */
.pca { display: flex; flex-direction: row; align-items: center; gap: 4dp; height: 22dp; }
.pca .nbtn { flex: 1 1 auto; min-width: 0; padding: 0 8dp; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; text-align: center; }
.pca .nbtn.off, .pcr2 .nbtn.off { opacity: 0.45; cursor: default; }
.pca .nbtn.off:hover { background-color: $chip; }
.pca .nbtn.accent.off:hover { background-color: $accent; }
.pcr2 { display: flex; flex-direction: row; height: 22dp; }
/* a friend's permissions (board 9): a line, "Friendship", three switches, what they allow you */
.pcs { display: flex; flex-direction: column; padding-top: 8dp; border-top: 1dp $border; }
.pcs .pcap { padding-bottom: 2dp; height: 14dp; }
.pcs .pcap.allow { padding-top: 4dp; padding-bottom: 0; }
.pcr { display: flex; flex-direction: row; align-items: center; justify-content: space-between; gap: 10dp; height: 28dp; cursor: pointer; }
.pcr .toggle { flex: 0 0 30dp; }
/* the menus (board 8): 212 dp, 28 dp rows 6 dp inside the 14 dp corners, a line before the last group */
.pmenu { position: absolute; width: 212dp; min-width: 212dp; box-sizing: border-box; padding: 6dp; pointer-events: auto; z-index: 2; }
#psub { z-index: 3; }
.pmenu .opt { box-sizing: border-box; height: $rowH; min-height: $rowH; padding: 0 10dp; gap: 10dp; white-space: nowrap; }
.pmenu .opt.off { color: $muted; opacity: 0.55; cursor: default; }
.pmenu .opt.off:hover { background-color: transparent; }
.pmenu .opt.open { background-color: $hover; }
.pmenu .label { flex: 1 1 0; min-width: 0; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.pmenu .mchev { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_ChevronRight_Icon solid); image-color: $muted; }
.pmenu .mhr { height: 1dp; background-color: $border; margin: 5dp 4dp; }
/* a friend's Permissions › (owner, 2026-11-29): the card's three switches as ticked rows, then what they
   allow you in a muted note that runs nothing (two lines, 36 dp: ssperson::kNoteDp) */
.pmenu .ptick { width: 12dp; height: 12dp; flex: 0 0 12dp; }
.pmenu .ptick.on { decorator: llimage(NewUI_Check_Icon solid); image-color: $accent; }
.pmenu .pnote { box-sizing: border-box; height: 36dp; padding: 4dp 10dp; line-height: 14dp; font-size: $fontCaption; color: $muted;
                white-space: normal; overflow: hidden; pointer-events: none; cursor: default; }
/* the card's more menu lies over the card: opaque, so the card's switches never show through it (glass
   blurs the world, not the interface under it) */
.pmenu.over { background-color: $solidRaised; }
</style></head><body><div data-model="person">
<div id="pcard" class="ncard" data-if="cardOn" data-attr-aria-label="name">
  <div class="pch">
    <div class="ppic"><span data-if="!picOn">{{initials}}</span><div class="img" data-if="picOn" data-style-decorator="pic"></div><div class="sdot" data-if="dot > 0" data-class-on="dot == 1"><div class="in"><div class="core"></div></div></div></div>
    <div class="pwho">
      <div class="pcn" data-class-fr="friendMark" data-class-hid="hidden" data-event-click="nameClick()"><span class="t">{{name}}</span><div class="pfi fi" data-if="friendMark" data-attr-title="friendTip"></div></div>
      <div class="pcap" data-if="cap != ''">{{cap}}</div>
    </div>
  </div>
  <div class="pca" data-if="face.size > 0"><div class="nbtn" data-for="a : face" data-class-accent="a.accent" data-class-off="!a.on" data-event-click="act(it_index)">{{a.label}}</div><div class="nib" data-if="hasMore" data-attr-title="moreTip" data-event-click="more()"><div class="nmoreic"></div></div></div>
  <div class="pcr2" data-if="wide != ''"><div class="nbtn" data-class-off="!wideOn" data-event-click="widen()">{{wide}}</div></div>
  <div class="pcs" data-if="perms">
    <div class="pcap">{{friendship}}</div>
    <div class="pcr" data-for="p : permRows" data-event-click="perm(it_index)" data-event-dblclick="permDouble(it_index)"><span>{{p.label}}</span><div class="toggle" data-class-on="p.on"><div class="knob"></div></div></div>
    <div class="pcap allow">{{allow}}</div>
  </div>
</div>
<div id="pmenu" class="popover menu pmenu" data-if="menuOn" data-class-over="cardOn">
  <div data-for="m : items"><div class="mhr" data-if="m.sep"></div><div class="opt" data-class-bad="m.bad" data-class-off="!m.on" data-class-open="m.open" data-event-click="pick(it_index)" data-event-mouseover="point(it_index)"><div class="label">{{m.label}}</div><div class="mchev" data-if="m.sub"></div></div></div>
</div>
<div id="psub" class="popover menu pmenu" data-if="subOn">
  <div data-for="m : subItems"><div class="mhr" data-if="m.sep"></div><div class="pnote" data-if="m.note">{{m.label}}</div><div class="opt" data-if="!m.note" data-class-bad="m.bad" data-class-off="!m.on" data-event-click="subPick(it_index)"><div class="ptick" data-if="m.check" data-class-on="m.checked"></div><div class="label">{{m.label}}</div></div></div>
</div>
</div></body></rml>)rml";
} // namespace SSNewUIPersonDocs
