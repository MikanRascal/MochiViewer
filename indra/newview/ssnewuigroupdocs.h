// #703 The Group window's document (boards 25 and 25b, decision 7): data model "group" (ssnewuigroupview.h), controller
// ssnewuigroup.cpp. Profile's anatomy (board 9b): the insignia an 88 dp rounded square (never a person's round picture),
// the name at the display size, the founder (a name: a click opens their card) and the member count, the chips, the
// actions (22 dp, 4 apart, Chat filled, the more button at the right), the tabs, and the tab's page; About opens with
// "You in this group" (28 dp rows, applied as they change), so the lists keep their room and the tabs never move. Members is one list of 36 dp rows (the name over the role or title, when
// they were last on at the right), virtualised; Notices are cards, newest first, one open at a time, New notice a
// compose card in place. Sizes in dp, colours the kit's tokens.
#pragma once

namespace SSNewUIGroupDocs
{
inline constexpr const char* kGroupRml = R"rml(<rml><head><title>group</title><style>
#grbody { padding: 8dp 10dp 10dp 10dp; gap: 8dp; }
/* the top */
.grh { display: flex; flex-direction: row; align-items: center; gap: 14dp; flex: 0 0 auto; }
.gins { position: relative; width: 88dp; height: 88dp; flex: 0 0 88dp; border-radius: 18dp; background-color: $selected;
        text-align: center; line-height: 88dp; font-size: $fontDisplay; font-weight: $weightStrong; color: $text; }
.gins .img { position: absolute; left: 0; top: 0; width: 88dp; height: 88dp; border-radius: 18dp; }
.grn { display: flex; flex-direction: column; gap: 3dp; flex: 1 1 0; min-width: 0; }
.gcn { display: block; height: 26dp; line-height: 26dp; font-size: $fontDisplay; font-weight: $weightStrong; color: $text;
       white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.pcap { display: block; line-height: 16dp; font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.who { color: $accent; font-weight: $weightStrong; cursor: pointer; }
.who:hover { text-decoration: underline; }
.gchips { display: flex; flex-direction: row; flex-wrap: wrap; gap: 4dp; flex: 0 0 auto; margin-top: 2dp; }
.gchip { display: block; height: 20dp; line-height: 18dp; box-sizing: border-box; padding: 0 8dp; border: 1dp $border; border-radius: 6dp;
         background-color: $chip; color: $muted; font-size: $fontCaption; white-space: nowrap; }
.gchip.me { color: $text; border-color: $borderStrong; background-color: $selected; }
/* the actions */
.gca { display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 0 22dp; height: 22dp; margin-top: 2dp; }
.gca .nbtn { padding: 0 10dp; }
.gca .nbtn.off { opacity: 0.45; cursor: default; }
.gca .spacer { flex: 1 1 0; }
/* someone not in the group: one strip that says so, with Join */
.gjoin { display: flex; flex-direction: row; align-items: center; gap: 10dp; flex: 0 0 auto; min-height: 44dp; box-sizing: border-box;
         padding: 6dp 6dp 6dp 12dp; border-radius: 12dp; background-color: $selected; border: 1dp $borderStrong; }
.gjoin .t { flex: 1 1 0; min-width: 0; }
/* You in this group */
.gsec { display: block; flex: 0 0 22dp; height: 22dp; line-height: 26dp; font-size: $fontCaption; color: $muted; }
.gset { display: flex; flex-direction: column; flex: 0 0 auto; }
.grow { display: flex; flex-direction: row; align-items: center; justify-content: space-between; gap: 10dp; flex: 0 0 28dp; height: 28dp; }
.grow.click { cursor: pointer; }
.grow .toggle { flex: 0 0 30dp; }
.grow .rt { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 auto; }
.cpb { display: flex; flex-direction: row; align-items: center; gap: 3dp; flex: 0 0 auto; height: 20dp; box-sizing: border-box; padding: 0 6dp;
       border: 1dp $borderStrong; border-radius: $radiusControl; background-color: $chip; color: $text; font-size: $fontCaption;
       line-height: 18dp; cursor: pointer; max-width: 220dp; }
.cpb span { white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.cpb:hover, .cpb.on { background-color: $selected; }
.cchev { width: 10dp; height: 10dp; flex: 0 0 10dp; decorator: llimage(NewUI_ChevronDown_Icon solid); image-color: $muted; }
.swatch { width: 18dp; height: 18dp; flex: 0 0 18dp; box-sizing: border-box; border-radius: 4dp; border: 1dp $borderStrong; cursor: pointer; }
.swatch.unset { background-color: $chip; }
.lnk { color: $muted; font-size: $fontCaption; cursor: pointer; }
.lnk:hover { color: $text; }
/* the tabs: across the window, the line under them edge to edge */
#grbody .tabs { margin: 0 -10dp; padding: 0 10dp 0 4dp; height: 32dp; gap: 2dp; flex: 0 0 32dp; }
#grbody .tab { height: 28dp; line-height: 26dp; margin-top: 4dp; padding: 0 10dp; tab-index: none; white-space: nowrap; }
#grbody .tab.on { font-weight: $weightStrong; }
#grbody .tab:focus { background-color: transparent; }
#grbody .tab .cnt { font-size: $fontCaption; color: $muted; font-weight: normal; margin-left: 4dp; }
/* the tab's page */
#grp { display: flex; flex-direction: column; gap: 6dp; flex: 1 1 0; min-height: 0; padding: 2dp 4dp 0 4dp; overflow-y: auto; }
#grp.list { overflow-y: hidden; }
#grp scrollbarvertical { width: 4dp; background-color: transparent; }
#grp scrollbarvertical slidertrack { width: 4dp; }
#grp scrollbarvertical sliderbar { width: 4dp; margin: 0; background-color: $borderStrong; border-radius: 2dp; }
.bio { display: block; line-height: 20dp; white-space: pre-wrap; word-break: break-word; color: $text; flex: 0 0 auto; }
.facts { display: flex; flex-direction: column; gap: 2dp; flex: 0 0 auto; margin-top: 4dp; }
.fact { display: flex; flex-direction: row; gap: 12dp; line-height: 20dp; }
.fact .k { flex: 0 0 70dp; color: $muted; }
.empty { display: block; padding: 8dp 0; }
/* a tab's tools: the search, then the filled button */
.gtools { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 auto; }
.gtools .wsearch { flex: 1 1 0; }
.fchips { display: flex; flex-direction: row; flex-wrap: wrap; gap: 6dp; flex: 0 0 auto; }
.fchip { display: block; height: 20dp; line-height: 18dp; box-sizing: border-box; padding: 0 8dp; border: 1dp $border; border-radius: 10dp;
         background-color: $chip; color: $muted; white-space: nowrap; cursor: pointer; }
.fchip:hover { background-color: $hover; }
.fchip.on { background-color: $selected; border-color: $borderStrong; color: $text; font-weight: $weightStrong; }
/* Members: 36 dp rows, virtualised */
#mlist { position: relative; flex: 1 1 0; min-height: 0; overflow: hidden; }
.mrow { position: absolute; left: 0; right: 6dp; height: 36dp; display: flex; flex-direction: row; align-items: center; gap: 10dp;
        padding: 0 6dp; border-radius: $radius; cursor: pointer; box-sizing: border-box; }
.mrow:hover { background-color: $hover; }
.mrow.selected { background-color: $selected; }
.mrow .av { position: relative; flex: 0 0 26dp; width: 26dp; height: 26dp; border-radius: 13dp; background-color: $chip; text-align: center;
            line-height: 26dp; font-size: $fontCaption; font-weight: $weightStrong; color: $text; }
.mrow .av .img { position: absolute; left: 0; top: 0; width: 26dp; height: 26dp; border-radius: 13dp; }
.mrow .pdot { position: absolute; right: -2dp; bottom: -2dp; width: 9dp; height: 9dp; border-radius: 5dp; background-color: $ok; border: 1.5dp $solidRaised; }
.mrow .mn { display: flex; flex-direction: column; flex: 1 1 0; min-width: 0; }
.mrow .mn .t { line-height: 17dp; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; color: $text; }
.mrow .mn .s { line-height: 14dp; font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.mrow .w { flex: 0 0 auto; font-size: $fontCaption; color: $muted; }
.vbar { position: absolute; right: 0; top: 0; bottom: 0; width: 4dp; }
.vthumb { position: absolute; left: 0; width: 4dp; border-radius: 2dp; background-color: $borderStrong; }
/* Notices: cards, newest first, one open */
.ncard { display: flex; flex-direction: column; gap: 3dp; flex: 0 0 auto; padding: 8dp 12dp; border: 1dp $border; border-radius: 10dp;
         background-color: $raised; cursor: pointer; }
.ncard:hover { border-color: $borderStrong; }
.ncard.open { cursor: default; border-color: $borderStrong; }
.ncard .h { font-weight: $weightStrong; line-height: 18dp; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.ncard .b { display: block; line-height: 20dp; white-space: pre-wrap; word-break: break-word; margin-top: 3dp; }
.achip { display: flex; flex-direction: row; align-items: center; gap: 5dp; align-self: flex-start; height: 22dp; box-sizing: border-box; padding: 0 8dp;
         margin-top: 4dp; border: 1dp $border; border-radius: 6dp; background-color: $chip; font-size: $fontCaption; cursor: pointer; }
.achip:hover { background-color: $hover; }
.achip.off { opacity: 0.45; cursor: default; }
.achip .clip { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_File_Icon solid); image-color: $muted; }
.compose { display: flex; flex-direction: column; gap: 6dp; flex: 0 0 auto; padding: 10dp 12dp; border: 1dp $borderStrong; border-radius: 10dp; background-color: $raised; }
.compose .field.area { flex: 0 0 auto; height: 22dp; padding: 0 8dp; line-height: 22dp; }
.compose .field.area.body { height: 96dp; padding: 6dp 8dp; line-height: 20dp; }
.compose .drop { display: flex; flex-direction: row; align-items: center; gap: 6dp; height: 26dp; padding: 0 8dp; border: 1dp $border; border-radius: 6dp;
                 color: $muted; font-size: $fontCaption; }
.compose .drop.has { color: $text; }
.compose .acts { display: flex; flex-direction: row; justify-content: flex-end; gap: 8dp; }
input.bare:placeholder-shown, textarea.bare:placeholder-shown { color: $muted; }
</style></head><body><div data-model="group" class="wframe">
<whead/>
<div id="grbody" class="wbody" data-event-mousedown="grev('body')">
  <div class="grh">
    <div class="gins"><span data-if="!picOn">{{initials}}</span><div class="img" data-if="picOn" data-style-decorator="pic"></div></div>
    <div class="grn">
      <div class="gcn">{{name}}</div>
      <div class="pcap" data-if="founder != '' || count != ''"><span data-if="founder != ''">Founded by <span id="gfounder" class="who" data-event-click="grev('founder')">{{founder}}</span></span><span data-if="founder != '' &amp;&amp; count != ''"> &#183; </span>{{count}}</div>
      <div class="gchips"><div class="gchip" data-for="c : chips" data-class-me="joinShown == false &amp;&amp; it_index == 0">{{c}}</div></div>
    </div>
  </div>
  <div class="gjoin" data-if="joinShown"><span class="t">{{joinText}}</span><div class="nbtn accent" data-if="joinOn" data-event-click="grev('join')">{{joinLabel}}</div><div id="gmore2" class="nib wmenukeep" title="More" data-event-mousedown="grev('more')"><div class="nmoreic"></div></div></div>
  <div class="gca" data-if="!joinShown"><div class="nbtn" data-for="a : face" data-class-accent="a.accent" data-class-off="!a.on" data-event-click="grev('act', it_index)">{{a.label}}</div><div class="spacer"></div><div id="gmore" class="nib wmenukeep" title="More" data-event-mousedown="grev('more')"><div class="nmoreic"></div></div></div>
  <div class="tabs"><div class="tab" data-for="t : tabs" data-class-on="it_index == tab" data-event-click="grev('tab', it_index)">{{t.label}}<span class="cnt" data-if="t.count != ''">{{t.count}}</span></div></div>
  <div id="grp" data-class-list="tab == 1">
    <div class="pcap empty" data-if="loading">Loading...</div>
    <!-- About -->
    <div class="gset" data-if="tab == 0 &amp;&amp; !loading &amp;&amp; settings.size > 0">
      <div class="gsec">You in this group</div>
      <div class="grow" data-for="s : settings" data-class-click="s.kind != 0 &amp;&amp; s.kind != 5" data-event-click="grev('set', it_index)">
        <span>{{s.label}}</span>
        <div class="rt">
          <div class="cpb wmenukeep" data-if="s.kind == 0" data-event-mousedown="grev('title', it_index)"><span>{{s.value}}</span><div class="cchev"></div></div>
          <div class="cpb wmenukeep" data-if="s.kind == 3 &amp;&amp; s.on" data-event-mousedown="grev('snooze', it_index)"><span>{{s.value}}</span><div class="cchev"></div></div>
          <span class="lnk" data-if="s.kind == 5 &amp;&amp; s.swatch != 'none'" data-event-click="grev('colourClear')">Clear</span>
          <div class="swatch" data-if="s.kind == 5" data-class-unset="s.swatch == 'none'" data-style-background-color="s.swatch == 'none' ? 'transparent' : s.swatch" title="For members wearing this group's tag" data-event-click="grev('colour')"></div>
          <div class="toggle" data-if="s.kind != 0 &amp;&amp; s.kind != 5" data-class-on="s.on"><div class="knob"></div></div>
        </div>
      </div>
    </div>
    <div class="gsec" data-if="tab == 0 &amp;&amp; !loading &amp;&amp; settings.size > 0">Charter</div>
    <div class="bio" data-if="tab == 0 &amp;&amp; !loading &amp;&amp; charter != ''" data-rml="charter"></div>
    <div class="pcap empty" data-if="tab == 0 &amp;&amp; !loading &amp;&amp; charter == ''">{{charterEmpty}}</div>
    <div class="facts" data-if="tab == 0 &amp;&amp; !loading"><div class="fact" data-for="f : facts"><span class="k">{{f.label}}</span><span>{{f.value}}</span></div></div>
    <!-- Members -->
    <div class="gtools" data-if="tab == 1"><div class="field wsearch"><div class="sico"></div><input id="msearch" class="bare" type="text" data-value="mSearch" placeholder="Find a member"/><div class="fclr" title="Clear search" data-if="mSearch != ''"><div class="x"></div></div></div><div class="nbtn accent" data-if="canInvite" data-event-click="grev('invite')">Invite</div></div>
    <div class="fchips" data-if="tab == 1"><div class="fchip" data-for="f : mFilters" data-class-on="f.on" data-event-click="grev('mFilter', it_index)">{{f.label}}</div></div>
    <div id="mlist" data-if="tab == 1" data-event-mousescroll="grev('mScroll', ev.wheel_delta_y)">
      <div class="mrow" data-for="r : members" data-if="r.used" data-class-selected="r.selected" data-style-top="r.top + 'dp'"
           data-event-mousedown="grev('mPress', it_index, r.id)" data-event-dblclick="grev('mOpen', it_index, r.id)">
        <div class="av"><span data-if="!r.picOn">{{r.initials}}</span><div class="img" data-if="r.picOn" data-style-decorator="r.pic"></div><div class="pdot" data-if="r.online"></div></div>
        <div class="mn"><span class="t">{{r.name}}</span><span class="s">{{r.sub}}</span></div>
        <span class="w">{{r.when}}</span>
      </div>
      <div class="vbar" data-if="mThumbH > 0"><div class="vthumb" data-style-top="mThumbTop + '%'" data-style-height="mThumbH + '%'"></div></div>
      <div class="pcap empty" data-if="mCount == 0">{{mEmpty}}</div>
    </div>
    <!-- Notices -->
    <div class="gtools" data-if="tab == 3"><div class="field wsearch"><div class="sico"></div><input id="nsearch" class="bare" type="text" data-value="nSearch" placeholder="Search notices"/><div class="fclr" title="Clear search" data-if="nSearch != ''"><div class="x"></div></div></div><div class="nbtn accent" data-if="canSend &amp;&amp; !composing" data-event-click="grev('newNotice')">New notice</div></div>
    <div class="compose" data-if="tab == 3 &amp;&amp; composing">
      <div class="field area"><input id="csubject" class="bare" type="text" data-value="cSubject" data-event-change="grev('cEdit')" placeholder="Subject"/></div>
      <div class="field area body"><textarea id="cbody" class="bare" data-value="cBody" placeholder="Message"></textarea></div>
      <div class="drop" data-class-has="cAttach != ''"><div class="achip" data-if="cAttach != ''"><div class="clip"></div><span>{{cAttach}}</span></div><span data-if="cAttach == ''">{{cHint}}</span><span class="lnk" data-if="cAttach != ''" data-event-click="grev('cAttachClear')">Remove</span></div>
      <div class="acts"><div class="nbtn" data-event-click="grev('cCancel')">Cancel</div><div class="nbtn accent" data-class-off="!sendOn" data-event-click="grev('cSend')">Send</div></div>
    </div>
    <div class="ncard" data-if="tab == 3" data-for="n : notices" data-class-open="n.open" data-event-click="grev('notice', it_index)">
      <span class="h">{{n.subject}}</span>
      <span class="pcap">{{n.from}} &#183; {{n.when}}</span>
      <span class="pcap" data-if="n.open &amp;&amp; n.loading">Loading...</span>
      <div class="b" data-if="n.open &amp;&amp; !n.loading">{{n.body}}</div>
      <div class="achip" data-if="n.attachment != ''" data-class-off="!n.attachOn" data-event-click="grev('attach', it_index)"><div class="clip"></div><span>{{n.attachment}}</span></div>
    </div>
    <div class="pcap empty" data-if="tab == 3 &amp;&amp; nLoading">Loading...</div>
    <div class="pcap empty" data-if="tab == 3 &amp;&amp; !nLoading &amp;&amp; notices.size == 0">{{nEmpty}}</div>
  </div>
</div>
<wgrip/>
</div></body></rml>)rml";
} // namespace SSNewUIGroupDocs
