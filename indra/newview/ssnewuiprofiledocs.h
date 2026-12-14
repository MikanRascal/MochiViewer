// #703 The Profile panel's document (board 9b, decision 7): data model "profile" (ssnewuiprofileview.h),
// controller ssnewuiprofile.cpp. Sizes in dp from the board (the panel 468 x 540, the picture 88 round, the
// name 20 on 26, 22 dp buttons 4 apart, 20 dp chips 6 apart, the Copy button 18 tall); colours are the kit's
// tokens (the name at the display size, 20): the name in the text colour, a friend's the friend colour; the icon too when SLFriendIcon is on (rule 6 exception: the hover card says Friend), links the accent.
#pragma once

namespace SSNewUIProfileDocs
{
inline constexpr const char* kProfileRml = R"rml(<rml><head><title>profile</title><style>
#prbody { padding: 8dp 10dp 10dp 10dp; gap: 8dp; }
/* your page seen as others see it: the bar over it (board 9b's inset, bottom right) */
.pvb { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 36dp; height: 36dp; box-sizing: border-box;
       padding: 0 6dp 0 12dp; border-radius: 12dp; background-color: $selected; border: 1dp $borderStrong; }
.pvb .t { flex: 1 1 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.eyeic { width: 14dp; height: 14dp; flex: 0 0 14dp; decorator: llimage(NewUI_View_Icon solid); image-color: $muted; }
.nbtn .eyeic { display: inline-block; margin-right: 6dp; vertical-align: -2dp; image-color: $text; }
/* the top: the card grown up */
.prh { display: flex; flex-direction: row; align-items: center; gap: 14dp; flex: 0 0 auto; }
.ppic { position: relative; width: 88dp; height: 88dp; flex: 0 0 88dp; box-sizing: border-box; border-radius: $radiusControl;
        border: 1dp $border; background-color: $chip; text-align: center; line-height: 86dp; font-size: $fontDisplay;
        font-weight: $weightStrong; color: $text; }
.ppic.zoom { cursor: pointer; }
.ppic.zoom:hover { border-color: $borderStrong; }
.ppic .img { position: absolute; left: 1dp; top: 1dp; width: 84dp; height: 84dp; }
.sdot { position: absolute; right: 2dp; bottom: 2dp; width: 14dp; height: 14dp; border-radius: 7dp; background-color: $solidRaised; }
.sdot .in { position: absolute; left: 2dp; top: 2dp; width: 10dp; height: 10dp; border-radius: 5dp; background-color: $muted; }
.sdot .in .core { position: absolute; left: 2dp; top: 2dp; width: 6dp; height: 6dp; border-radius: 3dp; background-color: $solidRaised; }
.sdot.on .in { background-color: $ok; }
.sdot.on .in .core { display: none; }
.prn { display: flex; flex-direction: column; gap: 2dp; flex: 1 1 0; min-width: 0; }
.pcn { display: flex; flex-direction: row; align-items: center; height: 26dp; line-height: 26dp; font-size: $fontDisplay;
       font-weight: $weightStrong; color: $text; white-space: nowrap; }
.pcn .t { flex: 0 1 auto; min-width: 0; overflow: hidden; text-overflow: ellipsis; }
.pcn.fr { color: $friend; }
.pfi { width: 17dp; height: 17dp; flex: 0 0 17dp; margin-left: 6dp; decorator: llimage(NewUI_Friend_Icon solid); image-color: $friend; }
.pcap { display: block; line-height: 14dp; font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.uline { display: flex; flex-direction: row; align-items: center; gap: 8dp; height: 18dp; min-width: 0; }
.uline .utext { display: block; flex: 1 1 0; min-width: 0; line-height: 16dp; font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.cpb { display: flex; flex-direction: row; align-items: center; gap: 3dp; flex: 0 0 auto; height: 18dp; box-sizing: border-box; padding: 0 6dp;
       border: 1dp $borderStrong; border-radius: $radiusControl; background-color: $chip; color: $text; font-size: $fontCaption;
       line-height: 16dp; cursor: pointer; }
.cpb:hover, .cpb.on { background-color: $selected; }
.cchev { width: 10dp; height: 10dp; flex: 0 0 10dp; decorator: llimage(NewUI_ChevronDown_Icon solid); image-color: $muted; }
.who { color: $text; font-weight: $weightStrong; cursor: pointer; }
.who.fr { color: $friend; }
.who:hover { text-decoration: underline; }
/* the actions: the card's (board 8), 22 dp, 4 apart, the first filled, the more button at the right */
.pca { display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 0 22dp; height: 22dp; margin-top: 2dp; }
.pca .nbtn { padding: 0 8dp; }
.pca .nbtn.off { opacity: 0.45; cursor: default; }
.pca .nbtn.off:hover { background-color: $chip; }
.pca .nbtn.accent.off:hover { background-color: $accent; }
/* the tabs: across the panel, the line under them edge to edge */
#prbody .tabs { margin: 0 -10dp; padding: 0 10dp 0 4dp; height: 32dp; gap: 2dp; }
#prbody .tab { height: 28dp; line-height: 26dp; margin-top: 4dp; padding: 0 10dp; tab-index: none; }
#prbody .tab.on { font-weight: $weightStrong; }
#prbody .tab:focus { background-color: transparent; }
/* the tab's page: scrolls inside, 4 dp in */
#prb { display: flex; flex-direction: column; gap: 6dp; flex: 1 1 0; min-height: 0; padding: 2dp 4dp 0 4dp; overflow-y: auto; }
#prb scrollbarvertical { width: 4dp; background-color: transparent; }
#prb scrollbarvertical slidertrack { width: 4dp; }
#prb scrollbarvertical sliderbar { width: 4dp; margin: 0; background-color: $borderStrong; border-radius: 2dp; }
.bio { display: block; line-height: 20dp; white-space: pre-wrap; word-break: break-word; color: $text; flex: 0 0 auto; }
/* a selection in the text (1704): boxes behind its characters */
.biow { display: block; position: relative; z-index: 0; flex: 0 0 auto; }
.biow .sell { position: absolute; left: 0; top: 0; z-index: -1; }
.biow .selr { position: absolute; background-color: $textSelection; border-radius: 2dp; }
.sec { display: block; flex: 0 0 22dp; height: 22dp; line-height: 30dp; font-size: $fontCaption; color: $muted; }
.chips { display: flex; flex-direction: row; flex-wrap: wrap; gap: 6dp; flex: 0 0 auto; }
.fchip { display: block; height: 20dp; line-height: 18dp; box-sizing: border-box; padding: 0 8dp; border: 1dp $border; border-radius: 10dp;
         background-color: $chip; color: $text; white-space: nowrap; }
.fchip.pick { cursor: pointer; color: $muted; }
.fchip.pick:hover { background-color: $hover; }
.fchip.pick.on { background-color: $selected; border-color: $borderStrong; color: $text; font-weight: $weightStrong; }
.grow { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 28dp; height: 28dp; padding: 0 4dp; border-radius: $radius; cursor: pointer; }
.grow:hover { background-color: $hover; }
.grow .gpic { width: 20dp; height: 20dp; flex: 0 0 20dp; border-radius: 6dp; background-color: $selected; text-align: center; line-height: 20dp;
              font-size: $fontCaption; font-weight: $weightStrong; color: $text; }
.grow .gpic .img { width: 20dp; height: 20dp; }
.grow .nm { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.grow .ghid { flex: 0 0 auto; color: $muted; font-size: $fontCaption; margin-left: 6dp; }
.grow .gact { flex: 0 0 auto; color: $accent; font-size: $fontCaption; }
.gmore { display: block; flex: 0 0 22dp; height: 22dp; line-height: 22dp; padding: 0 4dp; color: $muted; font-size: $fontCaption; cursor: pointer; }
.gmore:hover { color: $text; }
/* Picks: tiles two across; a pick open inside the panel with a back control */
.pkg { display: flex; flex-direction: row; flex-wrap: wrap; justify-content: space-between; flex: 0 0 auto; }
.pk { display: flex; flex-direction: column; gap: 2dp; width: 49%; margin-bottom: 8dp; cursor: pointer; }
.pki { display: block; width: 100%; height: 64dp; border-radius: 10dp; border: 1dp $border; background-color: $chip; }
.pki .img { width: 100%; height: 100%; }
.pk:hover .pki { border-color: $borderStrong; }
.pkt { display: block; font-weight: $weightStrong; line-height: 18dp; padding: 2dp 2dp 0 2dp; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.pk .pcap { padding: 0 2dp; }
.pback { display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 0 22dp; height: 22dp; color: $muted; cursor: pointer; }
.pback:hover { color: $text; }
.pback .bic { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_ChevronLeft_Icon solid); image-color: $muted; }
.pbig { display: block; width: 100%; height: 180dp; flex: 0 0 180dp; border-radius: 10dp; border: 1dp $border; background-color: $chip; }
.pbig.zoom { cursor: pointer; }
.pbig.zoom:hover { border-color: $borderStrong; }
.pbig .img { width: 100%; height: 100%; }
.flrow { display: flex; flex-direction: row; align-items: flex-start; gap: 12dp; flex: 0 0 auto; }
.flside { display: flex; flex-direction: column; gap: 6dp; flex: 0 0 140dp; width: 140dp; }
.pbig.fl { width: 140dp; height: 140dp; flex: 0 0 140dp; }
.flmain { display: flex; flex-direction: column; flex: 1 1 0; min-width: 0; }
.flmain .flabel { margin-top: 0; }
.flmain .field.area { height: 200dp; }
.ptitle { display: block; font-size: $fontTitle; font-weight: $weightStrong; line-height: 20dp; }
.prow { display: flex; flex-direction: row; gap: 4dp; flex: 0 0 22dp; }
.empty { display: block; padding: 8dp 0; }
/* your page: every field visible, its name above it */
.flabel { display: block; flex: 0 0 auto; line-height: 14dp; font-size: $fontCaption; color: $muted; margin-top: 4dp; }
.field.area { flex: 0 0 auto; height: 240dp; line-height: 20dp; padding: 6dp 8dp; }
.field.area.short { height: 22dp; padding: 0 8dp; line-height: 22dp; }
input.bare:placeholder-shown, textarea.bare:placeholder-shown { color: $muted; } /* an empty field never looks filled (rule 4.10) */
.field.notes { flex: 1 1 0; min-height: 96dp; height: auto; }
.pcr { display: flex; flex-direction: row; align-items: center; justify-content: space-between; gap: 10dp; flex: 0 0 28dp; height: 28dp; cursor: pointer; }
.pcr .toggle { flex: 0 0 30dp; }
/* a friend's Friendship switches under the actions (the card's: a line, the caption, three switches, what
   they let you) */
.pfs { display: flex; flex-direction: column; flex: 0 0 auto; } /* a friend's Permissions tab: the friendship switches */
.pfs .pcap { padding-bottom: 2dp; }
.pfs .pcap.allow { padding-top: 2dp; padding-bottom: 0; }
/* the partner's card while the name is pointed at: Chat's hover card (its picture, name and line), under the name */
.chatcard { display: flex; flex-direction: row; gap: 10dp; padding: 8dp; box-sizing: border-box; background-color: $raised; border: 1dp $border; border-radius: $radiusPanel; color: $text; }
.chatcard .photo { flex: 0 0 88dp; width: 88dp; height: 72dp; }
.chatcard .summary { flex: 1 1 0; min-width: 0; overflow: hidden; }
.chatcard .caption { display: block; max-height: 64dp; overflow: hidden; }
#avatarHoverCard { position: absolute; margin: 0; width: 300dp; max-width: 90%; z-index: 20; pointer-events: none; }
</style></head><body><div data-model="profile" class="wframe">
<whead/>
<div id="prbody" class="wbody" data-event-mousedown="pev('body')">
  <div class="pvb" data-if="page == 2"><div class="eyeic"></div><span class="t">How others see your profile</span><div class="nbtn accent" data-event-click="pev('back')">Back to editing</div></div>
  <div class="prh">
    <div class="ppic" data-class-zoom="picOn" data-event-click="pev('zoomPic')"><span data-if="!picOn">{{initials}}</span><div class="img" data-if="picOn" data-style-decorator="pic"></div><div class="sdot" data-if="dot > 0" data-class-on="dot == 1"><div class="in"><div class="core"></div></div></div></div>
    <div class="prn">
      <div class="pcn" data-class-fr="friendMark"><span class="t">{{name}}</span><div class="pfi fi" data-if="friendMark" data-attr-title="friendTip"></div></div>
      <div class="uline"><span class="utext" data-attr-title="user">{{user}}</span><div id="pcopy" class="cpb wmenukeep" data-class-on="wmenuOn &amp;&amp; menuKind == 1" data-event-mousedown="pev('copy')"><span>Copy</span><div class="cchev"></div></div></div>
      <div class="pcap" data-if="born != ''">{{born}}</div>
      <div class="pcap" data-if="partner != ''">Partner <span id="partnerName" class="who" data-class-fr="partnerFriend" data-attr-chat-url="partnerUrl" data-event-mousedown="pev('partner')">{{partner}}</span></div>
    </div>
  </div>
  <div class="pca"><div class="nbtn" data-for="a : face" data-class-accent="a.accent" data-class-off="!a.on" data-event-click="pev('act', it_index)"><div class="eyeic" data-if="page == 1 &amp;&amp; it_index == 1"></div>{{a.label}}</div><div id="pmore" class="nib wmenukeep" data-if="hasMore" title="More" data-event-mousedown="pev('more')"><div class="nmoreic"></div></div></div>
  <div class="tabs"><div class="tab" data-for="t : tabs" data-class-on="it_index == tab" data-event-click="pev('tab', it_index)">{{t}}</div></div>
  <div id="prb">
    <div class="pcap empty" data-if="loading">Loading...</div>
    <!-- About: theirs, or yours as others see it -->
    <div class="biow" data-if="tab == 0 &amp;&amp; page != 1 &amp;&amp; bio != ''"><div class="sell"><div class="selr" data-for="r : selBoxes" data-style-left="r.x + 'dp'" data-style-top="r.y + 'dp'" data-style-width="r.w + 'dp'" data-style-height="r.h + 'dp'"></div></div><div class="bio" data-rml="bio" data-event-mousedown="pev('bio')"></div></div>
    <div class="pcap empty" data-if="tab == 0 &amp;&amp; page != 1 &amp;&amp; bio == '' &amp;&amp; !loading">{{bioEmpty}}</div>
    <div class="sec" data-if="tab == 0 &amp;&amp; page != 1 &amp;&amp; chips.size > 0">Interests</div>
    <div class="chips" data-if="tab == 0 &amp;&amp; page != 1 &amp;&amp; chips.size > 0"><div class="fchip" data-for="c : chips">{{c.label}}</div></div>
    <div class="sec" data-if="tab == 0 &amp;&amp; page != 1 &amp;&amp; languages != ''">Languages</div>
    <div class="bio" data-if="tab == 0 &amp;&amp; page != 1 &amp;&amp; languages != ''">{{languages}}</div>
    <div class="sec" data-if="tab == 0 &amp;&amp; page != 1 &amp;&amp; aboutGroups.size > 0">Groups</div>
    <div class="grow" data-if="tab == 0 &amp;&amp; page != 1" data-for="g : aboutGroups" data-event-click="pev('group', it_index)" data-event-mousedown="pev('groupMenu', it_index)"><div class="gpic"><span data-if="!g.picOn">{{g.initials}}</span><div class="img" data-if="g.picOn" data-style-decorator="g.pic"></div></div><span class="nm">{{g.name}}</span><span class="gact" data-if="g.active" title="Your active group: its tag shows over your head">Active</span><span class="ghid" data-if="g.hidden" title="Not listed in your profile: others do not see it">Hidden</span></div>
    <div class="gmore" data-if="tab == 0 &amp;&amp; page != 1 &amp;&amp; showAll != ''" data-event-click="pev('allGroups')">{{showAll}}</div>
    <!-- About: yours, every field visible with its name above it -->
    <div class="flabel" data-if="tab == 0 &amp;&amp; page == 1 &amp;&amp; !loading">About you</div>
    <div class="field area" data-if="tab == 0 &amp;&amp; page == 1 &amp;&amp; !loading"><textarea id="eAbout" class="bare" data-value="eAbout" data-event-change="pev('edit')" placeholder="About you"></textarea></div>
    <div class="pcr" data-if="tab == 0 &amp;&amp; page == 1 &amp;&amp; !loading" data-event-click="pev('search')"><span>Show me in search</span><div class="toggle" data-class-on="showInSearch"><div class="knob"></div></div></div>
    <div class="pcr" data-if="tab == 0 &amp;&amp; page == 1 &amp;&amp; hideAgeOffered &amp;&amp; !loading" data-event-click="pev('hideAge')"><span>Hide my age</span><div class="toggle" data-class-on="hideAge"><div class="knob"></div></div></div>
    <div class="flabel" data-if="tab == 0 &amp;&amp; page == 1 &amp;&amp; interestsOn">Interests</div>
    <div class="chips" data-if="tab == 0 &amp;&amp; page == 1 &amp;&amp; interestsOn"><div class="fchip pick" data-for="c : wantChips" data-class-on="c.on" data-event-click="pev('want', it_index)">{{c.label}}</div></div>
    <div class="field area short" data-if="tab == 0 &amp;&amp; page == 1 &amp;&amp; interestsOn"><input id="eWantText" class="bare" type="text" data-value="eWantText" data-event-change="pev('edit')" placeholder="Something else you want to do"/></div>
    <div class="chips" data-if="tab == 0 &amp;&amp; page == 1 &amp;&amp; interestsOn"><div class="fchip pick" data-for="c : skillChips" data-class-on="c.on" data-event-click="pev('skill', it_index)">{{c.label}}</div></div>
    <div class="field area short" data-if="tab == 0 &amp;&amp; page == 1 &amp;&amp; interestsOn"><input id="eSkillsText" class="bare" type="text" data-value="eSkillsText" data-event-change="pev('edit')" placeholder="Other skills"/></div>
    <div class="flabel" data-if="tab == 0 &amp;&amp; page == 1 &amp;&amp; interestsOn">Languages</div>
    <div class="field area short" data-if="tab == 0 &amp;&amp; page == 1 &amp;&amp; interestsOn"><input id="eLanguages" class="bare" type="text" data-value="eLanguages" data-event-change="pev('edit')" placeholder="Languages"/></div>
    <!-- Picks -->
    <div class="pkg" data-if="tab == 1 &amp;&amp; !pickOn">
      <div class="pk" data-for="p : picks" data-event-click="pev('pick', it_index)"><div class="pki"><div class="img" data-if="p.picOn" data-style-decorator="p.pic"></div></div><span class="pkt">{{p.name}}</span><span class="pcap">{{p.where}}</span></div>
    </div>
    <div class="pcap empty" data-if="tab == 1 &amp;&amp; !pickOn &amp;&amp; picks.size == 0 &amp;&amp; !loading">No picks.</div>
    <div class="pback" data-if="tab == 1 &amp;&amp; pickOn" data-event-click="pev('pickBack')"><div class="bic"></div><span>Picks</span></div>
    <div class="pbig" data-if="tab == 1 &amp;&amp; pickOn" data-class-zoom="pickPicOn" data-event-click="pev('zoomPickPic')"><div class="img" data-if="pickPicOn" data-style-decorator="pickPic"></div></div>
    <span class="ptitle" data-if="tab == 1 &amp;&amp; pickOn">{{pickName}}</span>
    <span class="pcap" data-if="tab == 1 &amp;&amp; pickOn">{{pickWhere}}</span>
    <div class="biow" data-if="tab == 1 &amp;&amp; pickOn &amp;&amp; pickText != ''"><div class="sell"><div class="selr" data-for="r : selBoxes" data-style-left="r.x + 'dp'" data-style-top="r.y + 'dp'" data-style-width="r.w + 'dp'" data-style-height="r.h + 'dp'"></div></div><div class="bio" data-rml="pickText" data-event-mousedown="pev('bio')"></div></div>
    <div class="prow" data-if="tab == 1 &amp;&amp; pickOn"><div class="nbtn accent" data-class-off="!pickCanTp" data-event-click="pev('teleport')">Teleport</div><div class="nbtn" data-class-off="!pickCanTp" data-event-click="pev('pickMap')">Show on map</div></div>
    <!-- Groups -->
    <div class="grow" data-if="tab == 2" data-for="g : groups" data-event-click="pev('group', it_index)" data-event-mousedown="pev('groupMenu', it_index)"><div class="gpic"><span data-if="!g.picOn">{{g.initials}}</span><div class="img" data-if="g.picOn" data-style-decorator="g.pic"></div></div><span class="nm">{{g.name}}</span><span class="gact" data-if="g.active" title="Your active group: its tag shows over your head">Active</span><span class="ghid" data-if="g.hidden" title="Not listed in your profile: others do not see it">Hidden</span></div>
    <div class="pcap empty" data-if="tab == 2 &amp;&amp; groups.size == 0 &amp;&amp; !loading">No groups.</div>
    <!-- First life -->
    <!-- First life: the picture a square beside the words (classic's layout), never a wide frame round a tall picture -->
    <div class="flrow" data-if="tab == 3">
      <div class="flside" data-if="flPicOn || page == 1">
        <div class="pbig fl" data-class-zoom="flPicOn" data-event-click="pev('zoomFlPic')"><div class="img" data-if="flPicOn" data-style-decorator="flPic"></div></div>
        <div id="pflpic" class="nbtn" data-if="page == 1" data-event-mousedown="pev('flPicture')">Change picture</div>
      </div>
      <div class="flmain">
      <div class="biow" data-if="page != 1 &amp;&amp; flText != ''"><div class="sell"><div class="selr" data-for="r : selBoxes" data-style-left="r.x + 'dp'" data-style-top="r.y + 'dp'" data-style-width="r.w + 'dp'" data-style-height="r.h + 'dp'"></div></div><div class="bio" data-rml="flText" data-event-mousedown="pev('bio')"></div></div>
      <div class="pcap empty" data-if="page != 1 &amp;&amp; flText == '' &amp;&amp; !flPicOn &amp;&amp; !loading">Nothing about their first life.</div>
      <div class="flabel" data-if="page == 1 &amp;&amp; !loading">First life</div>
      <div class="field area" data-if="page == 1 &amp;&amp; !loading"><textarea id="eFirstLife" class="bare" data-value="eFirstLife" data-event-change="pev('edit')" placeholder="Your first life"></textarea></div>
      </div>
    </div>
    <!-- Notes: yours alone -->
    <div class="pcap" data-if="tab == 4">Only you can see these. Saved as you type.</div>
    <div class="field area notes" data-if="tab == 4 &amp;&amp; !loading"><textarea id="eNotes" class="bare" data-value="notes" placeholder="Notes"></textarea></div>
    <!-- Permissions: a friend's page only, what you let them (the friendship switches) -->
    <div class="pfs" data-if="tab == 5 &amp;&amp; perms">
      <div class="pcap">{{friendship}}</div>
      <div class="pcr" data-for="p : permRows" data-event-click="pev('perm', it_index)" data-event-dblclick="pev('permDouble', it_index)"><span>{{p.label}}</span><div class="toggle" data-class-on="p.on"><div class="knob"></div></div></div>
      <div class="pcap allow">{{allow}}</div>
    </div>
  </div>
</div>
<div class="wfoot" data-if="footOn"><span class="info">{{footText}}</span><div class="spacer"></div><div class="nbtn" data-event-click="pev('discard')">Discard</div><div class="nbtn accent" data-event-click="pev('save')">Save</div></div>
<wgrip/>
</div></body></rml>)rml";
} // namespace SSNewUIProfileDocs
