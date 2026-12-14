// #703 The item previews' documents (board r6 "Item previews"): P1 the animation (data model "anim"), P2 the
// sound ("sound"), P3 the gesture ("gesture"); their models are ssnewuipreviewview.h, the controllers
// ssnewuipreviews.cpp. Layout only, on the kit (ssnewuikitstyle.cpp's "item previews" section holds what the
// three share): the window frame (<whead/> with the item type's icon before the name, then where it lives and
// close; <wgrip/>), the kit's controls and heights ($rowH play buttons, $controlH fields), the board's widths.
// Every word is a bound string (strings.xml NewUIPreview*).
#pragma once

namespace SSNewUIPreviewDocs
{
// P1: two buttons that say who sees it; the one playing is Stop in its own place. Nothing on the window moves
// while it plays (no caption, no progress bar: rule 2.6). The description edited in place when it can be
// modified, else plain text. Details: the six numbers, two to a line, the fold remembered.
inline constexpr const char* kAnimRml = R"rml(<rml><head><title>animation</title><style>
.wtic { display: block; decorator: llimage(NewUI_Animation_Icon solid); }
</style></head><body><div data-model="anim" class="wframe">
<whead/>
<div id="pvbody" class="wbody pvbody" data-event-mousedown="pvev('body')">
  <div id="pvfit" class="pvfit">
    <div class="pvplay">
      <div id="pvworld" class="nbtn pvbtn" data-class-accent="!worldStop &amp;&amp; !localStop" data-class-on="worldStop" data-class-off="!canPlay" data-event-click="pvev('world')"><div class="pvic all" data-if="!worldStop"></div><div class="pvstop" data-if="worldStop"></div><span data-if="!worldStop">{{wEveryone}}</span><span data-if="worldStop">{{wStop}}</span></div>
      <div id="pvlocal" class="nbtn pvbtn" data-class-on="localStop" data-class-off="!canPlay" data-event-click="pvev('local')"><div class="pvic me" data-if="!localStop"></div><div class="pvstop" data-if="localStop"></div><span data-if="!localStop">{{wJustMe}}</span><span data-if="localStop">{{wStop}}</span></div>
    </div>
    <span class="pvlabel">{{wDesc}}</span>
    <div class="field pvdesc" data-if="descEdit"><input id="pvdesc" class="bare" type="text" maxlength="127" data-value="desc" data-event-blur="pvev('descDone')" data-attr-placeholder="wDescHint"/></div>
    <span class="pvtext" data-if="!descEdit &amp;&amp; desc != ''">{{desc}}</span>
    <span class="pvtext none" data-if="!descEdit &amp;&amp; desc == ''">{{wDescNone}}</span>
    <div class="pvsep"></div>
    <div id="pvdetails" class="pvdisc" data-event-click="pvev('details')"><div class="pvchev" data-class-open="detailsOn"></div><span>{{wDetails}}</span></div>
    <div class="pvstats" data-if="detailsOn"><div class="pvstat" data-for="s : stats"><span class="l">{{s.label}}</span><span class="v">{{s.value}}</span></div></div>
  </div>
</div>
<wgrip/>
</div></body></rml>)rml";

// P2: the waveform first, the time inside it (current / length) and the playhead moving only while it plays
// just for you; a click or a drag on it seeks. The same two buttons as an animation (Play for everyone plays it
// once in world, as classic's Play), Loop just for me, the description.
inline constexpr const char* kSoundRml = R"rml(<rml><head><title>sound</title><style>
.wtic { display: block; decorator: llimage(NewUI_Volume_Icon solid); }
</style></head><body><div data-model="sound" class="wframe">
<whead/>
<div id="pvbody" class="wbody pvbody" data-event-mousedown="pvev('body')">
  <div id="pvfit" class="pvfit">
    <div id="pvwave" class="pvwave" data-class-ready="ready" data-event-mousedown="pvev('wave')">
      <div class="pvbars" data-if="ready"><div class="pvbar" data-for="b : bars" data-style-height="b.h + 'dp'"></div></div>
      <div class="pvplayed" data-if="ready" data-style-width="headPct + '%'"><div class="pvbar on" data-for="b : bars" data-style-height="b.h + 'dp'"></div></div>
      <div class="pvhead" data-if="ready" data-style-left="headPct + '%'"></div>
      <span class="pvnote" data-if="note != ''">{{note}}</span>
      <span class="pvtime" data-if="ready">{{time}}</span>
    </div>
    <div class="pvplay pvgap">
      <div id="pvworld" class="nbtn pvbtn" data-class-accent="!localStop" data-class-off="!canWorld" data-event-click="pvev('world')"><div class="pvic all"></div><span>{{wEveryone}}</span></div>
      <div id="pvlocal" class="nbtn pvbtn" data-class-on="localStop" data-class-off="!canLocal" data-event-click="pvev('local')"><div class="pvic me" data-if="!localStop"></div><div class="pvstop" data-if="localStop"></div><span data-if="!localStop">{{wJustMe}}</span><span data-if="localStop">{{wStop}}</span></div>
    </div>
    <div id="pvloop" class="pvloop" data-event-click="pvev('loop')"><span class="pvcap">{{wLoop}}</span><div class="pvloopic"></div><div class="toggle" data-class-on="loopOn"><div class="knob"></div></div></div>
    <span class="pvlabel">{{wDesc}}</span>
    <div class="field pvdesc" data-if="descEdit"><input id="pvdesc" class="bare" type="text" maxlength="127" data-value="desc" data-event-blur="pvev('descDone')" data-attr-placeholder="wDescHint"/></div>
    <span class="pvtext" data-if="!descEdit &amp;&amp; desc != ''">{{desc}}</span>
    <span class="pvtext none" data-if="!descEdit &amp;&amp; desc == ''">{{wDescNone}}</span>
  </div>
</div>
<wgrip/>
</div></body></rml>)rml";

// P3: the gesture editor. Trigger, Replace with, the shortcut (one field: press the keys) and the controller
// button at the top; the steps drawn the way they run (a group of steps that happen together, a wait the divider
// between groups, with its time); a click on a step opens its settings under it; Add a step's short menu; a
// step's grip drags it, Remove on hover and in its right-click menu. The footer: Active, Preview, Save.
inline constexpr const char* kGestureRml = R"rml(<rml><head><title>gesture</title><style>
.wtic { display: block; decorator: llimage(NewUI_Gestures_Icon solid); }
#pvbody { padding-bottom: 0; }
#gwait-editor { margin-top: 0; }
</style></head><body><div data-model="gesture" class="wframe">
<whead/>
<div id="pvbody" class="wbody pvbody" data-event-mousedown="pvev('body')">
  <div class="gtop">
    <div class="gpair">
      <div class="gcol"><span class="pvlabel gfirst">{{gTrigger}}</span><div class="field pvdesc" data-class-off="!fieldsOn"><input id="gtrigger" class="bare" type="text" maxlength="31" data-value="trigger" data-attrif-disabled="!fieldsOn" data-attr-placeholder="gTriggerHint"/></div></div>
      <div class="gcol"><span class="pvlabel gfirst">{{gReplace}}</span><div class="field pvdesc" data-class-off="!replaceOn"><input id="greplace" class="bare" type="text" maxlength="31" data-value="replace" data-attrif-disabled="!replaceOn" data-attr-placeholder="gReplaceHint"/></div></div>
    </div>
    <div class="gpair">
      <div class="gcol"><span class="pvlabel">{{gShortcut}}</span><div id="gkey" class="field pvdesc gkey" data-class-capturing="capturing" data-class-off="!fieldsOn" data-event-mousedown="pvev('key')"><span class="gkc" data-for="k : keys">{{k}}</span><span class="gkh" data-if="!capturing">{{gPressKeys}}</span><span class="gkh" data-if="capturing">{{gPressing}}</span><div id="gkeyclear" class="gkx" data-if="keys.size > 0 &amp;&amp; !capturing &amp;&amp; fieldsOn" data-event-mousedown="pvev('keyClear')"></div></div></div>
      <div class="gcol"><span class="pvlabel">{{gController}}</span><select id="gctrl" class="gsel" data-value="controller" data-attrif-disabled="!fieldsOn" data-event-change="pvev('controller')"><option data-for="o : controllerOpts" data-attr-value="o.value">{{o.label}}</option></select></div>
    </div>
    <span class="pvlabel">{{wDesc}}</span>
    <div class="field pvdesc" data-if="descEdit"><input id="pvdesc" class="bare" type="text" maxlength="127" data-value="desc" data-event-blur="pvev('descDone')" data-attr-placeholder="wDescHint"/></div>
    <span class="pvtext" data-if="!descEdit &amp;&amp; desc != ''">{{desc}}</span>
    <span class="pvtext none" data-if="!descEdit &amp;&amp; desc == ''">{{wDescNone}}</span>
    <div class="gsteph"><span class="gtitle">{{gSteps}}</span><span class="gcap">{{caption}}</span></div>
  </div>
  <div id="gsteps" class="gsteps">
    <span class="pvtext none" data-if="loading">{{gLoading}}</span>
    <span class="pvtext none" data-if="!loading &amp;&amp; blocks.size == 0">{{gEmpty}}</span>
    <div class="gblock" data-for="b : blocks">
      <div class="gwait gstep" data-if="b.wait" data-class-sel="b.sel" data-attr-step="b.index" data-event-mousedown="pvev('step', b.index)"><span class="gwl"></span><span class="gwt">{{b.text}}</span><span class="gwl"></span></div>
      <div class="gedit" data-if="b.wait &amp;&amp; b.sel">
        <div class="gerow"><div class="segmented gseg"><div class="seg" data-class-on="waitMode == 0" data-event-click="pvev('waitTime')">{{gTime}}</div><div class="seg" data-class-on="waitMode == 1" data-event-click="pvev('waitAnims')">{{gUntilAnims}}</div></div>
          <div class="field gsecs" data-if="waitMode == 0" data-class-off="!stepsOn"><input id="gwait" class="bare" type="text" maxlength="15" data-value="waitSecs" data-attrif-disabled="!stepsOn"/></div><span class="gcap" data-if="waitMode == 0">{{gSeconds}}</span></div>
        <div class="pvloop gkr" data-event-click="pvev('waitKey')"><span class="pvcap">{{gKeyRelease}}</span><div class="toggle" data-class-on="waitKey" data-class-disabled="!stepsOn"><div class="knob"></div></div></div>
      </div>
      <div class="ggrp" data-if="!b.wait">
        <div class="ggh"><span>{{gTogether}}</span><span>{{b.at}}</span></div>
        <div class="grows" data-for="r : b.rows">
          <div class="gst gstep" data-class-sel="r.sel" data-attr-step="r.index" data-event-mousedown="pvev('step', r.index)"><div class="ggrip" data-class-off="!stepsOn"></div><div class="gic" data-class-snd="r.kind == 1" data-class-chat="r.kind == 2"></div><span class="k">{{r.k}}</span><span class="v">{{r.v}}</span><span class="x" data-if="stepsOn" data-event-click="pvev('remove', r.index)">{{gRemove}}</span></div>
          <div class="gedit" data-if="r.sel">
            <div class="gerow" data-if="selKind == 0"><div class="segmented gseg"><div class="seg" data-class-on="!selStop" data-event-click="pvev('animStart')">{{gStart}}</div><div class="seg" data-class-on="selStop" data-event-click="pvev('animStop')">{{gStop}}</div></div>
              <select id="ganim" class="gsel grow" data-value="selAnim" data-attrif-disabled="!stepsOn" data-event-change="pvev('anim')"><option data-for="o : animOpts" data-attr-value="o.value">{{o.label}}</option></select></div>
            <div class="gerow" data-if="selKind == 1"><select id="gsound" class="gsel grow" data-value="selSound" data-attrif-disabled="!stepsOn" data-event-change="pvev('sound')"><option data-for="o : soundOpts" data-attr-value="o.value">{{o.label}}</option></select></div>
            <div class="gerow" data-if="selKind == 2"><div class="field pvdesc grow" data-class-off="!stepsOn"><input id="gchat" class="bare" type="text" maxlength="127" data-value="selChat" data-attrif-disabled="!stepsOn" data-attr-placeholder="gChatHint"/></div></div>
          </div>
        </div>
      </div>
    </div>
    <div id="gadd" class="gadd wmenukeep" data-class-on="wmenuOn &amp;&amp; addMenu" data-class-off="!stepsOn" data-event-mousedown="pvev('add')"><div class="gaddic"></div><span>{{gAdd}}</span></div>
  </div>
</div>
<div class="wfoot">
  <div id="gactive" class="toggle" data-class-on="isActive" data-class-disabled="!activeOn" data-event-click="pvev('active')"><div class="knob"></div></div><span class="tlabel" data-event-click="pvev('active')">{{gActive}}</span>
  <div class="spacer"></div>
  <div id="gpreview" class="nbtn btnic" data-class-on="previewing" data-class-off="!previewOn" data-event-click="pvev('preview')"><div class="pvic play" data-if="!previewing"></div><div class="pvstop" data-if="previewing"></div><span data-if="!previewing">{{gPreview}}</span><span data-if="previewing">{{gStop}}</span></div>
  <div id="gsave" class="nbtn accent" data-class-off="!saveOn" data-event-click="pvev('save')"><span>{{gSave}}</span></div>
</div>
<wgrip/>
</div></body></rml>)rml";
} // namespace SSNewUIPreviewDocs
