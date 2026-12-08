// #703 The stream's document (decision 6.6; boards 1, 2, 7a, 7b and 8: .stream, .ln, .who, .objl, .x):
// one document under the windows (its z-index), shown without focus (ssnewuistream.cpp, model "stream"). The lines are
// the chat line camera mode shows too (ssnewuichatfeeddocs.h: kLineRcss, kLineAttrs, kLineBody, put in by
// streamRml()), in the stream's column (.feed-overlay). Its own parts: the grip (the panels' 24 x 3 dp pill) at the
// top line's top edge while pointed at; the pill counting new lines under the newest line, so nothing moves when it
// shows; the line Enter opens with the Chat panel closed (#sline, camera mode's T line). Sizes in dp, colours the kit's
// tokens.
#pragma once

#include "ssnewuichatfeeddocs.h"

#include <string>

namespace SSNewUIStreamDocs
{
inline constexpr const char* kStreamRml = R"rml(<rml><head><title>stream</title><style>
/* under every other document by its z-index, which RmlUi keeps when a click focuses a line (it pulls only a
   document whose z-index is auto); never focus: none, which would click nothing in it */
body { position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: none; z-index: -1; }
#stream { position: absolute; left: 24dp; bottom: 48dp; width: 460dp; display: flex; flex-direction: column; align-items: flex-start;
          pointer-events: none; }
#stream.r { align-items: flex-end; }
/*@CHAT_RCSS@*/
#sgrip { position: absolute; left: 50%; top: -10dp; width: 32dp; height: 10dp; margin-left: -16dp; pointer-events: auto; cursor: move; }
#sgrip .bar { position: absolute; left: 4dp; top: 4dp; width: 24dp; height: 3dp; border-radius: 2dp; background-color: $muted; }
#sgrip:hover .bar { background-color: $text; }
/* the pill counting new lines: under the newest line, out of the column (nothing moves when it shows); a click
   on it is its line's (Nearby chat) */
#spill { position: absolute; left: 0; top: 100%; margin-top: 4dp; height: 20dp; line-height: 20dp; padding: 0 8dp; border-radius: 10dp;
         background-color: $raised; color: $text; font-size: $fontCaption; white-space: nowrap; pointer-events: auto; cursor: pointer; }
#stream.r #spill { left: auto; right: 0; }
.glass #spill { backdrop-filter: $blur; }
/* the line (owner, 2026-11-30): Enter with the Chat panel closed opens it under the newest line, camera mode's T line
   (sscameraview.cpp #cline): the "To:" chip of the conversation it answers, the field, the key hints */
#sline { position: relative; width: 400dp; height: 32dp; margin-top: 4dp; box-sizing: border-box; display: flex; flex-direction: row;
         align-items: center; padding: 0 8dp 0 10dp; background-color: $bar; border: 1dp $accent; border-radius: $radius; pointer-events: auto; }
#sline.to { width: 460dp; }
.glass #sline { backdrop-filter: $blur; }
#sline .cto { flex: 0 1 auto; max-width: 180dp; height: 20dp; line-height: 20dp; padding: 0 8dp; margin-right: 8dp; border-radius: 10dp;
              background-color: $imTag; color: $imText; font-size: $fontCaption; font-weight: $weightStrong; white-space: nowrap;
              overflow: hidden; text-overflow: ellipsis; }
#sline .ct { position: relative; flex: 1 1 0; height: 22dp; min-width: 0; }
#sline .ph { position: absolute; left: 0; top: 0; right: 0; line-height: 22dp; color: $muted; pointer-events: none; white-space: nowrap;
             overflow: hidden; text-overflow: ellipsis; }
#sline .ct input.bare { line-height: 22dp; } /* the caret on the placeholder's centre line */
#sline .cks { flex: 0 0 auto; margin-left: 10dp; display: flex; flex-direction: row; align-items: center; color: $muted; font-size: $fontCaption; }
#sline .cks .hk { margin-left: 10dp; margin-right: 4dp; }
#sline .cks .hk:first-child { margin-left: 0; }
</style></head><body><div data-model="stream">
<div id="stream" class="feed-overlay" role="log" aria-label="Nearby chat">
<div class="ln" data-for="l : lines" data-attr-line="it_index" @CHAT_ATTRS@ data-event-click="open(it_index)"><div id="sgrip" data-if="l.first &amp;&amp; grip" data-attr-title="gripTip" data-event-mousedown="grip()" data-event-click="gripClick()"><div class="bar"></div></div>@CHAT_BODY@<div id="spill" data-if="l.last &amp;&amp; pill != ''" data-event-click="openPill()">{{pill}}</div></div>
<div id="sline" data-if="lineOpen" data-class-to="lineTo != ''" data-event-mousedown="lineFocus()"><span class="cto" data-if="lineTo != ''">{{lineTo}}</span><div class="ct"><input id="streaminput" class="bare" type="text" maxlength="1000" data-value="lineText"/><span class="ph" data-if="lineText == ''">{{linePlaceholder}}</span></div><div class="cks"><span class="hk">{{lineEnterKey}}</span><span class="kt">{{lineSendWord}}</span><span class="hk" data-if="lineTabWord != ''">{{lineTabKey}}</span><span class="kt" data-if="lineTabWord != ''">{{lineTabWord}}</span><span class="hk">{{lineEscKey}}</span><span class="kt">{{lineCloseWord}}</span></div></div>
</div>
</div></body></rml>)rml";

// The document with the chat line's markup and rules put in (built once).
inline const char* streamRml()
{
    static const std::string rml = SSNewUIChatFeedDocs::withLines(kStreamRml);
    return rml.c_str();
}
} // namespace SSNewUIStreamDocs
