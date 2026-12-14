// #703 The chat line's markup and stylesheet, one copy for both documents that show chat lines (decisions 6.4,
// 6.6 and 9.2; boards 7a, 7b, 8, 11 and 11b): the stream over the world (ssnewuistreamdocs.h) and camera mode's
// chat line (sscameraview.cpp). The rows are ssnewuichatrow.h's (SSChatRow), filled by SSNewUIChatFeed
// (ssnewuichatfeed.cpp); each host writes its own row element, its document marked where the shared parts go
// (withLines() puts them in):
//   <style> ... /*@CHAT_RCSS@*/ ... </style>
//   <div class="ln" data-for="l : <its rows>" @CHAT_ATTRS@ data-event-click="<its click>(it_index)"> ... @CHAT_BODY@ ... </div>
// inside a column marked with the host's class: .feed-overlay (the stream: a click opens the conversation, a name the
// person card) or .feed-camera (camera mode: a click answers the line's conversation, whose lines then carry the
// accent's hairline). The host's own parts (the stream's grip and pill, camera mode's field) stay in its document.
//
// The board's line: 13 / 18 dp text, 3 x 8 dp in, corners 6, 2 dp apart, on the bar surface with the kit's blur
// (dropped while a line fades: the blur ignores opacity), at most 460 dp wide; a name semibold in the text colour
// (an object's and an emote's in its line's colour), the object icon before an object's name, "x N" after a
// folded burst. A message to you (decision 6.4): the IM's tint and hairline, its tag before the name (the lock
// and "IM", or the group's name). Nobody is marked a friend (decision 7, rule 6.5). Sizes in dp, colours the
// kit's tokens or the chat colour settings' (set per line).
#pragma once

#include <string>
#include <utility>

namespace SSNewUIChatFeedDocs
{
// The rules: once in each document's <style>.
inline constexpr const char* kLineRcss = R"rcss(
.ln { position: relative; max-width: 460dp; margin-top: 2dp; padding: 3dp 8dp; line-height: 18dp; border-radius: $radius;
      background-color: $bar; pointer-events: auto; cursor: pointer; }
.glass .ln { backdrop-filter: $blur; }
.glass .ln.fade { backdrop-filter: none; } /* the blur ignores opacity: a fading line would be a solid blurred box */
.who { font-weight: $weightStrong; color: $text; cursor: pointer; }
.whoc { font-weight: $weightStrong; cursor: pointer; }
.oico { display: inline-block; vertical-align: middle; width: 12dp; height: 12dp; margin: -2dp 4dp 0 0;
        decorator: llimage(NewUI_Object_Icon solid); }
.x { display: inline-block; height: 16dp; line-height: 16dp; padding: 0 5dp; margin-left: 4dp; border-radius: 8dp;
     background-color: $chip; color: $muted; font-size: $fontCaption; vertical-align: 1dp; }
/* a message to you (decision 6.4): the IM's tint over the bar, its own hairline, the tag (a lock and "IM", or the
   group's name) before the name */
.ln.im { background-color: $imLine; border-width: 1dp; border-color: $imEdge; padding: 2dp 7dp; }
.imt { display: inline-block; height: 16dp; line-height: 16dp; padding: 0 5dp; margin-right: 6dp; border-radius: 8dp;
       background-color: $imTag; color: $imText; font-size: $fontCaption; font-weight: $weightStrong; vertical-align: 1dp; }
.ln.im .who { color: $imText; }
.lock { display: inline-block; vertical-align: middle; width: 10dp; height: 10dp; margin: -2dp 3dp 0 0;
        decorator: llimage(NewUI_Lock_Icon solid); image-color: $imText; }
/* camera mode: the conversation the open line answers ("To:" chip) has its lines on the accent's hairline */
.feed-camera .ln.to { border-color: $accent; }
)rcss";

// The row element's attributes every host gives it (its fade, colour, the IM's tint, the answered conversation).
inline constexpr const char* kLineAttrs =
    R"rml(data-class-fade="l.fading" data-style-opacity="l.alpha" data-style-color="l.color" data-class-im="l.im" data-class-to="l.to")rml";

// What a row shows, inside the host's row element (loop variable `l`): the object icon, the tag, the name (a click
// on it is "chatwho(it_index)": the person card over the world, the line's own click in camera mode), the words,
// the burst's count.
inline constexpr const char* kLineBody =
    R"rml(<span class="oico" data-if="l.obj" data-style-image-color="l.color"></span><span class="imt" data-if="l.tag != ''"><span class="lock" data-if="l.lock"></span>{{l.tag}}</span><span class="who" data-if="l.who != '' && !l.tinted" data-event-click="chatwho(it_index)">{{l.who}}</span><span class="whoc" data-if="l.who != '' && l.tinted" data-event-click="chatwho(it_index)">{{l.who}}</span>{{l.sep}}{{l.text}}<span class="x" data-if="l.fold != ''">{{l.fold}}</span>)rml";

// A host's document with the line put in: "/*@CHAT_RCSS@*/" (in its <style>: a comment until then, so a tool reading
// the raw stylesheet still parses it), "@CHAT_ATTRS@" (on its row element) and "@CHAT_BODY@" (inside it) replaced,
// each wherever it stands.
inline std::string withLines(const char* rml)
{
    std::string out = rml ? rml : "";
    const std::pair<const char*, const char*> parts[] = { { "/*@CHAT_RCSS@*/", kLineRcss }, { "@CHAT_ATTRS@", kLineAttrs }, { "@CHAT_BODY@", kLineBody } };
    for (const auto& [mark, text] : parts)
    {
        const std::string m = mark, t = text;
        for (std::size_t at = out.find(m); at != std::string::npos; at = out.find(m, at + t.size()))
            out.replace(at, m.size(), t);
    }
    return out;
}
} // namespace SSNewUIChatFeedDocs
