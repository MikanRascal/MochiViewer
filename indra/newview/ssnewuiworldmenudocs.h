// #703 The world menu's document (decision 14, board 14): one document over the others, never focused,
// shown only while a menu is open (ssnewuiworldmenu.cpp, model "worldmenu"). The menu and each submenu
// open beside it are one level of `levels`, placed by the controller (left / top in dp). Sizes in dp,
// kept in step with ssnewuiworldrows.h (kMenuW, kCaptionDp) and ssnewuipersoncard.h (kMenuPadDp, kRowDp,
// kSepDp): the person menu's look (board 8), with the first line naming what was clicked (a muted
// label at the caption size, the name semibold, a line under it), a tick column where a submenu has checks, and a greyed
// row's reason as its tooltip (rule 6.2). Colours are the kit's tokens; what destroys in the bad colour.
#pragma once

namespace SSNewUIWorldMenuDocs
{
inline constexpr const char* kWorldMenuRml = R"rml(<rml><head><title>worldmenu</title><style>
body { position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: none; }
.wmenu { position: absolute; width: 236dp; min-width: 236dp; box-sizing: border-box; padding: 6dp; pointer-events: auto; }
/* the first line names what was clicked: a label, not a row (owner, 2026-11-28): small and muted, never
   pointed at or pressed; board 14's .mcap: no space above but the menu's 6 dp, a 14 dp line, 6 dp to the
   line under it, the first row 4 dp after that line */
.wmenu .wcap { display: flex; flex-direction: row; align-items: center; padding: 0 10dp 6dp; line-height: 14dp; height: 14dp;
               font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden; pointer-events: none; cursor: default; }
.wmenu .wcap .n { flex: 0 1 auto; min-width: 0; overflow: hidden; text-overflow: ellipsis; font-size: $fontCaption; font-weight: $weightStrong; }
.wmenu .wcap .c { flex: 0 100 auto; min-width: 0; overflow: hidden; text-overflow: ellipsis; padding-left: 4dp; }
.wmenu .wcaphr { height: 1dp; background-color: $border; margin: 0 0 4dp; }
.wmenu .opt { box-sizing: border-box; height: $rowH; min-height: $rowH; padding: 0 10dp; gap: 8dp; white-space: nowrap; }
.wmenu .opt.off { color: $muted; opacity: 0.55; cursor: default; }
.wmenu .opt.off:hover { background-color: transparent; }
.wmenu .opt.open { background-color: $hover; }
.wmenu .label { flex: 1 1 0; min-width: 0; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.wmenu .wtick { width: 12dp; height: 12dp; flex: 0 0 12dp; }
.wmenu .wtick.on { decorator: llimage(NewUI_Check_Icon solid); image-color: $accent; }
.wmenu .mchev { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_ChevronRight_Icon solid); image-color: $muted; }
/* a muted note that runs nothing (a friend's Permissions › ends with what they allow you): ssperson::kNoteDp */
.wmenu .wnote { box-sizing: border-box; height: 36dp; padding: 4dp 10dp; line-height: 14dp; font-size: $fontCaption; color: $muted;
                white-space: normal; overflow: hidden; pointer-events: none; cursor: default; }
.wmenu .mhr { height: 1dp; background-color: $border; margin: 5dp 4dp; }
</style></head><body><div data-model="worldmenu">
<div class="popover menu wmenu" data-for="lv : levels" data-style-left="lv.left" data-style-top="lv.top" data-style-z-index="lv.z">
  <div class="wcap" data-if="lv.cap"><span class="n">{{lv.title}}</span><span class="c" data-if="lv.caption != ''">&#183; {{lv.caption}}</span></div><div class="wcaphr" data-if="lv.cap"></div>
  <div data-for="r : lv.rows"><div class="mhr" data-if="r.sep"></div><div class="wnote" data-if="r.note">{{r.label}}</div><div class="opt" data-if="!r.note" data-class-bad="r.bad" data-class-off="!r.on" data-class-open="r.open" data-attr-title="r.tip" data-event-click="pick(r.li, r.ri)" data-event-mouseover="point(r.li, r.ri)"><div class="wtick" data-if="lv.marks" data-class-on="r.checked"></div><div class="label">{{r.label}}</div><div class="mchev" data-if="r.sub"></div></div></div>
</div>
</div></body></rml>)rml";
} // namespace SSNewUIWorldMenuDocs
