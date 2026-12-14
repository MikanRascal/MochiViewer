// #703 The new interface's native windows (RML), one document per window kind: the framework
// (ssnewuiwindow.h) loads them for each instance, the offscreen lab renders them over sample data
// (indra/rmluilab). Layout only, on the kit (ssnewuikitstyle.cpp): <whead/> and <wgrip/> are the
// frame (header: title, where it lives, close; resize grip), the surface and the controls are the kit's.
// The newui-kit check holds them to that (no colour, font or type-size literals; balanced markup;
// every variable and callback bound by its controller).
#pragma once

namespace SSNewUIWindowDocs
{
// The Chat panel (boards 7a-7c, decision 6; the maintainer's conversations window): the column down the
// left (Contacts, Nearby chat, then the open chats), collapsed to pictures (47 dp, the default; each row's
// name and mark in a tooltip beside it) or expanded to pictures and names by the handle on its edge (a
// click, or a drag past 120 dp); then the conversation (its log and the field, "Message nearby" /
// "Message <name>", muted, with the emoji picker at its right end) or Contacts (a filter, friends online,
// groups, friends offline folded, "Search all residents…"). The header is every panel's: the title, where
// it lives (with the conversation's own rows on top), close. Torn off (single), no column. Lines of the
// log are selected by dragging over them and copied with Ctrl+C or the right-click menu. Data model
// "chat" (ssnewuichat.cpp; the rules in ssnewuichatpanel.h).
inline constexpr const char* kChatRml = R"rml(<rml><head><title>chat</title><style>
.whead { padding: 6dp 8dp 0 8dp; }
#cbody { padding: 4dp 6dp 6dp 6dp; gap: 0; }
#chatLayout { position: relative; display: flex; flex-direction: row; flex: 1 1 0; min-height: 0; }
#col { position: relative; flex: 0 0 auto; box-sizing: border-box; padding-right: 8dp; margin-right: 6dp; border-right: 1dp $border;
       display: flex; flex-direction: column; min-height: 0; }
#colrows { display: flex; flex-direction: column; gap: 2dp; flex: 1 1 0; min-height: 0; }
#colrows scrollbarvertical { width: 0; }
/* collapsed: the space right of the pictures is the rows' own, so a count over a picture's edge is not cut off */
#col.narrow { padding-right: 2dp; }
#col.narrow #colrows { padding-right: 8dp; }
.crow { position: relative; display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 auto; box-sizing: border-box; height: 28dp;
        padding: 0 4dp; border-radius: $radius; white-space: nowrap; cursor: pointer; }
#col.narrow .crow { width: 32dp; height: 32dp; padding: 0; justify-content: center; }
.crow:hover { background-color: $hover; }
.crow.sel { background-color: $selected; font-weight: $weightStrong; }
/* the open conversation's second cue (rule 6.1): an accent ring round its picture, a gap of the surface between */
/* (a gradient, not a border: its edges fade over half a dp, where a round border's are stepped) */
.selring { display: none; position: absolute; left: -3dp; top: -3dp; right: -3dp; bottom: -3dp;
           decorator: radial-gradient(circle closest-side, $accent00 84%, $accent 89%, $accent 95%, $accent00 100%); }
#col.narrow .pic .selring { decorator: radial-gradient(circle closest-side, $accent00 87%, $accent 91%, $accent 96%, $accent00 100%); }
.pic.grp .selring { decorator: none; border: 1.5dp $accent; border-radius: $radius; }
.crow.sel .selring { display: block; }
#col.narrow .crow.sel { background-color: transparent; }
#col.narrow .crow.sel:hover { background-color: $hover; }
.crow .cic { position: relative; width: 20dp; height: 20dp; flex: 0 0 20dp; }
.crow .cic .ic { position: absolute; left: 2dp; top: 2dp; width: 16dp; height: 16dp; image-color: $muted; }
.crow.sel .cic .ic { image-color: $text; }
/* collapsed: Contacts and Nearby take a picture's 28 dp box, the drawing 20 dp in it, so their ring and count sit as a picture's */
#col.narrow .crow .cic { width: 28dp; height: 28dp; flex: 0 0 28dp; }
#col.narrow .crow .cic .ic { left: 4dp; top: 4dp; width: 20dp; height: 20dp; }
#col.narrow .cic .selring { decorator: radial-gradient(circle closest-side, $accent00 87%, $accent 91%, $accent 96%, $accent00 100%); }
.ic-contacts { decorator: llimage(NewUI_AddressBook_Icon solid); } /* the address book (board 7a) */
.ic-nearby { decorator: llimage(NewUI_Contacts_Icon solid); } /* the people drawing, no circle (board 7a) */
.crow .nm { display: flex; flex-direction: row; align-items: center; flex: 1 1 0; min-width: 0; overflow: hidden; }
.crow .nm .t { flex: 0 1 auto; min-width: 0; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.crow.unread .nm { font-weight: $weightStrong; }
.crow.off .nm { color: $muted; }
.crow .nm.fr { color: $friend; }
#col.narrow .nm, #col.narrow .crow .badge { display: none; }
.crow .badge { margin-left: 0; flex: 0 0 auto; min-width: 16dp; text-align: center; box-sizing: border-box; }
.csep { height: 1dp; margin: 3dp 4dp; background-color: $border; flex: 0 0 1dp; }
#col.narrow .csep { width: 24dp; }
/* a picture: round for a person, the chip with the group icon for a group; 28 dp collapsed, 20 dp expanded */
.pic { position: relative; flex: 0 0 auto; width: 20dp; height: 20dp; border-radius: 10dp; text-align: center; line-height: 20dp;
       font-size: $fontCaption; font-weight: $weightStrong; color: $onDisc; }
#col.narrow .pic { width: 28dp; height: 28dp; border-radius: 14dp; line-height: 28dp; }
.pic.grp { border-radius: $radius; background-color: $chip; }
#col.narrow .pic.grp { border-radius: $radius; }
.pic .img { position: absolute; left: 0; top: 0; right: 0; bottom: 0; border-radius: 10dp; }
#col.narrow .pic .img { border-radius: 14dp; }
/* a person's photo is cut round by llavatar's own geometry (an antialiased edge); the stand-in disc by its radius
   (the interface layer is multisampled). No mask-image: each one saved a layer as a texture per frame, and a long
   friends list ran the renderer out of image slots (#1669: the interface restarted). */
.pic .face { position: absolute; left: 0; top: 0; right: 0; bottom: 0; border-radius: 10dp; }
#col.narrow .pic .face { border-radius: 14dp; }
.pic .gico { position: absolute; left: 3.5dp; top: 3.5dp; width: 13dp; height: 13dp; decorator: llimage(NewUI_Contacts_Icon solid); image-color: $muted; }
#col.narrow .pic .gico { left: 6.5dp; top: 6.5dp; width: 15dp; height: 15dp; }
.pic .one { display: none; }
#col.narrow .pic .one { display: inline; }
#col.narrow .pic .two { display: none; }
/* the status dot (friends): a filled dot online, a ring offline, on a ring of the surface */
.sdot { position: absolute; right: -4dp; bottom: -4dp; width: 12dp; height: 12dp; border-radius: 6dp; background-color: $solidRaised; }
.sdot .in { position: absolute; left: 2dp; top: 2dp; width: 8dp; height: 8dp; border-radius: 4dp; background-color: $muted; }
.sdot .in .core { position: absolute; left: 1.5dp; top: 1.5dp; width: 5dp; height: 5dp; border-radius: 2.5dp; background-color: $solidRaised; }
.sdot.on .in { background-color: $ok; }
.sdot.on .in .core { display: none; }
#col.narrow .sdot { width: 14dp; height: 14dp; border-radius: 7dp; }
#col.narrow .sdot .in { width: 10dp; height: 10dp; border-radius: 5dp; }
#col.narrow .sdot .in .core { left: 2dp; top: 2dp; width: 6dp; height: 6dp; border-radius: 3dp; }
/* collapsed, the count on the picture's corner */
.pb { display: none; position: absolute; right: -10dp; top: -2dp; width: 20dp; height: 20dp; line-height: 20dp; color: $onAccent;
      font-size: $fontCaption; font-weight: $weightStrong; text-align: center;
      decorator: radial-gradient(circle closest-side, $accent 0%, $accent 76%, $disc 81%, $disc 92%, $disc00 100%); }
/* (a disc drawn as a gradient, not a rounded box: its edge smooth, as the ring's) */
#col.narrow .pb { display: block; }
.cic .pb { right: -12dp; top: -6dp; }
#col.narrow .cic .pb { right: -10dp; top: -2dp; }
/* they are typing (a one-to-one IM): three dots in a bubble where the status dot sits */
.tyb { position: absolute; right: -7dp; bottom: -5dp; display: flex; align-items: center; justify-content: center; width: 18dp; height: 18dp;
       decorator: radial-gradient(circle closest-side, $borderStrong 0%, $borderStrong 72%, $disc 78%, $disc 92%, $disc00 100%); }
.tyb .in { display: flex; flex-direction: row; align-items: center; }
/* (drawn as gradients, not rounded boxes: their edges smooth) */
.tyb .d { width: 4dp; height: 4dp; decorator: radial-gradient(circle closest-side, $text 0%, $text 58%, $text00 92%); opacity: 0.3;
          animation: 1.2s sine-in-out infinite typingdot; }
.tyb .d.b { animation: 1.2s 0.2s sine-in-out infinite typingdot; }
.tyb .d.c { animation: 1.2s 0.4s sine-in-out infinite typingdot; }
/* a friend online: the bubble is the online dot's green (grey reads as offline) */
.tyb.on { decorator: radial-gradient(circle closest-side, $ok 0%, $ok 72%, $disc 78%, $disc 92%, $disc00 100%); }
.tyb.on .d { decorator: radial-gradient(circle closest-side, $onAccent 0%, $onAccent 58%, $onAccent00 92%); }
@keyframes typingdot { 0% { opacity: 0.3; } 30% { opacity: 1; } 60% { opacity: 0.3; } 100% { opacity: 0.3; } }
.crow .ty { flex: 0 0 auto; font-size: $fontCaption; font-weight: normal; color: $accentText; }
#col.narrow .crow .ty { display: none; }
/* the handle on the column's edge (7a, 7b): a click expands or collapses, a drag sets the width */
#colHandle { position: absolute; right: -5dp; top: 50%; margin-top: -18dp; width: 8dp; height: 36dp; box-sizing: border-box; z-index: 3;
             border: 1dp $borderStrong; border-radius: $radius; background-color: $solidRaised; cursor: ew-resize;
             display: flex; flex-direction: row; justify-content: center; align-items: center; gap: 1.5dp; }
#colHandle div { width: 1.5dp; height: 16dp; border-radius: 1dp; background-color: $muted; }
#colHandle:hover div { background-color: $text; }
/* a row's tooltip beside the column: the name (a friend's in the friend colour; the friend icon too while SLFriendIcon is on) and its mark */
#coltip { position: absolute; z-index: 30; padding: 4dp 8dp; background-color: $solidRaised; border: 1dp $border; border-radius: $radius;
          white-space: nowrap; pointer-events: none; }
#coltip .tn { display: flex; flex-direction: row; align-items: center; }
#coltip .tn.fr { color: $friend; }
.fic { width: 13dp; height: 13dp; flex: 0 0 13dp; margin-left: 4dp; decorator: llimage(NewUI_Friend_Icon solid); image-color: $friend; }
#chatPane { position: relative; display: flex; flex-direction: column; flex: 1 1 0; min-width: 0; min-height: 0; gap: 4dp; }
/* the log: compact vertical spacing with chat colour settings, names semibold, links the accent */
#history { padding: 0; }
/* the chat font size (ChatFontSize, as the classic log): small 11 on 14, medium 13 on 16 (default), big 15 on 18 */
#history.fsmall .msg { font-size: $fontCaption; line-height: 14dp; }
#history.fbig .msg { font-size: $fontTitle; line-height: 18dp; }
/* scrolled back: what came in meanwhile and from whom, a click goes back to the newest (the classic log's note) */
#newer { position: absolute; bottom: 4dp; left: 50%; width: 260dp; margin-left: -130dp; z-index: 2; text-align: center;
         white-space: nowrap; overflow: hidden; text-overflow: ellipsis; height: 22dp; line-height: 20dp; padding: 0 10dp;
         box-sizing: border-box; border: 1dp $border; border-radius: 11dp; background-color: $raised; color: $text;
         font-size: $fontCaption; cursor: pointer; }
#newer:hover { background-color: $hover; }
#msgs { position: absolute; left: 0; right: 6dp; bottom: 0; }
#historyBar { width: 6dp; cursor: pointer; }
#historyThumb { width: 4dp; right: 0; }
.msg { position: relative; z-index: 0; padding: 1dp 0; line-height: 16dp; border-radius: $radius; }
.msg .selr { position: absolute; z-index: -1; background-color: $textSelection; border-radius: 2dp; }
/* the find bar's matches (Ctrl+F): boxes behind the characters, as the selection's (the text itself is not
   touched, so selecting and copying stay as they are); a soft accent tint, the current one stronger with the
   accent's edge. The selection draws over them. */
.msg .findr { position: absolute; z-index: -1; background-color: $selected; border-radius: 2dp; }
.msg .findr.cur { background-color: $dockFill; border: 1dp $accent; box-sizing: border-box; }
/* the find bar above the log: the field, "n of N", older / newer, close; under it "Search older messages" while
   the conversation's transcript has more */
#findBar { display: flex; flex-direction: row; align-items: center; gap: 2dp; flex: 0 0 24dp; height: 24dp; }
#findBox { flex: 1 1 0; min-width: 0; margin-right: 4dp; } /* the kit's search field, the bar's width */
#findBar .fcount { flex: 0 0 auto; margin-right: 4dp; white-space: nowrap; font-size: $fontCaption; color: $muted; }
#findBar .fbtn { position: relative; flex: 0 0 24dp; width: 24dp; height: 24dp; border-radius: $radius; cursor: pointer; }
#findBar .fbtn:hover { background-color: $hover; }
#findBar .fbtn .chev { position: absolute; left: 9dp; top: 10dp; margin: 0; }
#findBar .fbtn .chev.down { top: 7dp; }
#findBar .fbtn .ic-x { position: absolute; left: 6dp; top: 6dp; margin: 0; }
#findOlder { flex: 0 0 auto; margin-top: -4dp; font-size: $fontCaption; color: $accentText; cursor: pointer; }
#findOlder:hover { text-decoration: underline; }
#findOlder.busy { color: $muted; cursor: default; text-decoration: none; }
.msg.hist { opacity: 0.7; }
/* (an emote is the board's green, upright: the viewer ships no Inter italic, and RmlUi draws nothing for a style it lacks) */
.msg .from { cursor: pointer; }
.msg .text { white-space: pre-line; } /* a message's own line breaks show (classic keeps them) */
.msg .oico { display: inline-block; vertical-align: middle; width: 12dp; height: 12dp; margin: -2dp 4dp 0 0; decorator: llimage(NewUI_Object_Icon solid); }
.msg .hover-time { display: none; position: absolute; right: 4dp; top: 0; padding: 1dp 4dp; background-color: $solidRaised; border-radius: $radius; pointer-events: none; }
.msg:hover .hover-time { display: block; }
.msg.sel .hover-time { display: none; }
.request-actions { display: flex; flex-direction: row; flex-wrap: wrap; gap: 6dp; margin-top: 6dp; }
/* a request's answers: the kit's action buttons (.nbtn, decision 26), the first the accent (a notification's convention:
   primary first); sized to their words. Never focus: RmlUi clicks the element the press focused, so an answer that
   cannot take it never clicks */
.request-actions .nbtn { white-space: nowrap; cursor: pointer; tab-index: none; }
.request-actions .nbtn:disabled { opacity: 0.45; cursor: default; }
.request-status { display: block; color: $muted; margin: 4dp 0; }
.chatcard { display: flex; flex-direction: row; gap: 8dp; padding: 6dp; margin: 4dp 0; box-sizing: border-box; width: 100%; max-width: 420dp; background-color: $raised; border: 1dp $border; border-radius: $radiusPanel; cursor: pointer; color: $text; }
.chatcard:hover { background-color: $hover; }
.chatcard .photo { flex: 0 0 88dp; width: 88dp; height: 72dp; }
.chatcard .summary { flex: 1 1 0; min-width: 0; overflow: hidden; }
.chatcard .caption { display: block; max-height: 64dp; overflow: hidden; }
.chatcard.embed { display: block; }
.chatcard.embed .photo { width: 100%; height: 180dp; }
.more { text-align: center; padding: 1dp 0 4dp 0; }
.grouphead { display: flex; flex-direction: row; align-items: center; width: 100%; box-sizing: border-box; gap: 5dp; margin: 4dp 0 1dp 0; }
.grouphead .from { flex: 1 1 0; }
.grouphead .avatar { width: 20dp; height: 20dp; flex: 0 0 20dp; border-radius: 10dp; }
.avatar-picture, .avatar-placeholder, .avatar-object { width: 100%; height: 100%; }
.avatar-placeholder { border-radius: 10dp; background-color: $chip; }
.avatar-object { decorator: llimage(NewUI_Object_Icon solid); image-color: $muted; }
#avatarHoverCard { position: absolute; margin: 0; width: 300dp; max-width: 90%; z-index: 20; pointer-events: none; background-color: $solidRaised; }
#suggest { left: 0; bottom: 34dp; min-width: 200dp; }
/* the field: 28 dp, the placeholder muted (the kit's), the emoji button at its right end */
#lineBox { display: flex; flex-direction: row; align-items: center; flex: 0 0 28dp; height: 28dp; line-height: 26dp; padding: 0 4dp 0 8dp; }
#lineWrap { position: relative; flex: 1 1 0; min-width: 0; height: 100%; }
#lineWrap input { width: 100%; }
/* spell check: the line again, transparent, word by word over the field, a misspelled word underlined in
   the bad colour; it follows the field's own scroll (ssnewuichat.cpp followFieldScroll). It clips always:
   RmlUi clips only what overflows right or below, so a word scrolled off the left drew beside the field. The
   word itself stays transparent (the kit's .bad would colour it). The copy is one line however long, as the
   field is: RmlUi breaks a line between boxes even in white-space: pre, so at the field's width the next word's
   span went to a second line, out of sight (wider than any 1022-character line). */
#spell { position: absolute; left: 0; top: 0; right: 0; bottom: 0; overflow: hidden; clip: always; pointer-events: none; }
#spellText { position: absolute; left: 0; top: 0; width: 30000dp; white-space: pre; font-size: $fontBody; color: transparent; }
#spellText span.bad { color: transparent; border-bottom: 1.5dp $bad; }
#emojiBtn { position: relative; flex: 0 0 22dp; width: 22dp; height: 22dp; border-radius: $radius; cursor: pointer; }
#emojiBtn:hover, #emojiBtn.on { background-color: $hover; }
#emojiBtn div { position: absolute; }
#emojiBtn .ring { left: 3dp; top: 3dp; width: 16dp; height: 16dp; box-sizing: border-box; border: 1.5dp $muted; border-radius: 8dp; }
#emojiBtn .e1, #emojiBtn .e2 { top: 8.5dp; width: 2dp; height: 2dp; border-radius: 1dp; background-color: $muted; }
#emojiBtn .e1 { left: 8dp; } #emojiBtn .e2 { left: 12dp; }
#emojiBtn .mo { left: 7.5dp; top: 11dp; width: 7dp; height: 4dp; box-sizing: border-box; border-bottom: 1.5dp $muted; border-bottom-left-radius: 3.5dp; border-bottom-right-radius: 3.5dp; }
#emojiBtn:hover .ring, #emojiBtn.on .ring, #emojiBtn:hover .mo, #emojiBtn.on .mo { border-color: $text; }
#emojiBtn:hover .e1, #emojiBtn:hover .e2, #emojiBtn.on .e1, #emojiBtn.on .e2 { background-color: $text; }
#emojiPicker { right: 0; bottom: 34dp; width: 264dp; height: 228dp; box-sizing: border-box; display: flex; flex-direction: column; gap: 6dp; z-index: 25; }
#emojiGrid { flex: 1 1 0; min-height: 0; overflow: hidden auto; }
#emojiGrid scrollbarvertical { width: 4dp; background-color: transparent; }
#emojiGrid scrollbarvertical slidertrack { width: 4dp; }
#emojiGrid scrollbarvertical sliderbar { width: 4dp; margin: 0; border-radius: 2dp; background-color: $borderStrong; }
.emo { display: inline-block; width: 30dp; height: 30dp; line-height: 30dp; text-align: center; font-size: $fontDisplay; border-radius: $radius; cursor: pointer; } /* (and the kit's chatemo: the emoji font) */
#suggest .sg { margin-right: 8dp; }
.emo:hover { background-color: $hover; }
/* Contacts (7c): the filter, sections of dense 22 dp rows, "Search all residents…" at the foot */
#contactsView { display: flex; flex-direction: column; flex: 1 1 0; min-height: 0; gap: 4dp; }
.sico { width: 12dp; height: 12dp; flex: 0 0 12dp; image-color: $muted; decorator: llimage(NewUI_Search_Icon solid); }
#contactList { flex: 1 1 0; min-height: 0; overflow: hidden auto; }
#contactList scrollbarvertical { width: 4dp; background-color: transparent; }
#contactList scrollbarvertical slidertrack { width: 4dp; }
#contactList scrollbarvertical sliderbar { width: 4dp; margin: 0; border-radius: 2dp; background-color: $borderStrong; }
.krow { display: flex; flex-direction: row; align-items: center; gap: 6dp; height: 20dp; padding: 0 6dp; border-radius: $radius; white-space: nowrap; cursor: pointer; }
.krow:hover { background-color: $hover; gap: 6dp; padding-right: 3dp; }
.krow.ksel { background-color: $selected; } /* the filter's Up / Down choice (Enter opens it) */
.krow .nm { display: flex; flex-direction: row; align-items: center; flex: 1 1 0; min-width: 0; overflow: hidden; font-weight: $weightStrong; }
.krow .nm .t { flex: 0 1 auto; min-width: 0; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.krow .nm.fr { color: $friend; }
.krow.offl .nm { color: $muted; font-weight: normal; }
.krow.offl .nm.fr { color: $friend; }
.krow .badge { margin-left: 0; flex: 0 0 auto; min-width: 16dp; text-align: center; box-sizing: border-box; }
.krow .qa { display: none; flex-direction: row; align-items: center; gap: 2dp; flex: 0 0 auto; }
.krow:hover .qa { display: flex; }
/* decision 21 (board 21): what a friend lets you do, at the row's right end, packed (pin, pencil): 13 dp line
   icons in the muted colour, each naming itself on pointing; the unread count stays on the row on pointing */
.krow .kmarks { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 auto; }
.krow .kmark { width: 13dp; height: 13dp; flex: 0 0 13dp; image-color: $muted; }
.krow .kmark.map { decorator: llimage(NewUI_Place_Icon solid); }
.krow .kmark.edit { decorator: llimage(NewUI_EditObjects_Icon solid); }
.ib { position: relative; width: 22dp; height: 22dp; flex: 0 0 22dp; border-radius: $radius; cursor: pointer; }
.ib:hover { background-color: $pressed; }
.ib .mico { position: absolute; left: 4dp; top: 4dp; width: 14dp; height: 14dp; decorator: llimage(NewUI_More_Icon solid); image-color: $muted; }
.ib:hover .mico { image-color: $text; }
.krow.sec { height: 28dp; gap: 6dp; padding: 0 8dp 0 4dp; font-size: $fontCaption; color: $muted; }
.krow.sec:hover { background-color: transparent; gap: 6dp; padding: 0 8dp 0 4dp; }
.krow.sec .kchev { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_ChevronRight_Icon solid); image-color: $muted; }
.krow.sec .kchev.down { decorator: llimage(NewUI_ChevronDown_Icon solid); }
.krow.sec .label { flex: 1 1 0; }
.krow.sec .ib { margin-right: -6dp; }
.krow.morerow { padding-left: 36dp; font-size: $fontCaption; color: $muted; }
.krow.morerow:hover { background-color: transparent; color: $text; padding-left: 36dp; }
.krow.srch { height: 32dp; margin-top: 4dp; border-top: 1dp $border; border-radius: 0; color: $accentText; }
.krow.srch:hover { gap: 8dp; padding-right: 8dp; }
.krow.srch .t { text-decoration: underline; }
.krow.srch .sico { width: 13dp; height: 13dp; flex: 0 0 13dp; }
.kempty { padding: 6dp 8dp; }
</style></head><body><div data-model="chat" class="wframe" data-event-mousedown="chev('outside')" data-event-mousemove="chev('cardPointer')">
<whead/>
<div id="cbody" class="wbody">
  <div id="chatLayout">
  <div id="col" data-if="!single" data-class-narrow="!colWide" data-style-width="colW + 'dp'">
    <div id="colrows">
      <div id="colContacts" class="crow" data-class-sel="contactsOn" data-event-click="chev('openContacts')" data-attr-tip-row="-1">
        <div class="cic"><div class="ic ic-contacts"></div><span class="selring"></span></div><div class="nm"><span class="t">Contacts</span></div>
      </div>
      <div class="cslot" data-for="t : tabs">
        <div class="crow" data-class-sel="!contactsOn &amp;&amp; it_index == current" data-class-unread="t.unread > 0" data-class-off="t.offline"
             data-event-click="chev('pick', it_index)" data-event-mousedown="chev('railMenu', it_index)" data-attr-tip-row="it_index" data-attr-rest-person="t.person" data-attr-id="'railConversation-' + it_index">
          <div class="cic" data-if="t.nearby"><div class="ic ic-nearby"></div><span class="selring"></span><span class="pb" data-if="t.count != ''">{{t.count}}</span></div>
          <div class="pic" data-if="!t.nearby" data-class-grp="t.group">
            <div class="face" data-if="!t.group &amp;&amp; !t.pictureReady" data-style-decorator="t.disc"></div>
            <span class="one" data-if="!t.group &amp;&amp; !t.pictureReady">{{t.initials}}</span><span class="two" data-if="!t.group &amp;&amp; !t.pictureReady">{{t.initial}}</span>
            <div class="gico" data-if="t.group &amp;&amp; !t.pictureReady"></div>
            <div class="img" data-if="t.pictureReady" data-style-decorator="t.avatar"></div>
            <span class="selring"></span>
            <div class="sdot" data-if="t.friendFlag &amp;&amp; !t.typing" data-class-on="t.online"><div class="in"><div class="core"></div></div></div>
            <div class="tyb" data-if="t.typing" data-class-on="t.friendFlag &amp;&amp; t.online"><div class="in"><div class="d"></div><div class="d b"></div><div class="d c"></div></div></div>
            <span class="pb" data-if="t.count != ''">{{t.count}}</span>
          </div>
          <div class="nm" data-class-fr="t.friendFlag"><span class="t">{{t.name}}</span><div class="fic fi" data-if="t.friendFlag"></div></div>
          <span class="ty" data-if="t.typing">typing…</span>
          <span class="badge" data-if="t.count != ''">{{t.count}}</span>
        </div>
        <div class="csep" data-if="t.nearby"></div>
      </div>
    </div>
    <div id="colHandle" data-attr-aria-label="colWide ? 'Show pictures only (drag to resize)' : 'Show pictures and names (drag to resize)'"><div></div><div></div></div>
  </div>
  <div id="chatPane">
  <div id="contactsView" data-if="contactsOn">
    <div id="contactFilterBox" class="field wsearch"><div class="sico"></div><input id="contactFilter" class="bare" type="text" maxlength="128" data-value="contactQuery" placeholder="Filter friends and groups"/><div class="fclr" title="Clear search" data-if="contactQuery != ''"><div class="x"></div></div></div>
    <div id="contactList">
      <div data-for="k : krows">
        <div class="krow sec" data-if="k.kind == 0" data-event-click="chev('contactSection', it_index)">
          <div class="kchev" data-class-down="k.open"></div><span class="label">{{k.label}}</span><span class="num">{{k.count}}</span>
          <div class="ib" data-if="k.groups" title="Join, create, group titles" data-event-click="chev('groupsMenu')"><div class="mico"></div></div>
        </div>
        <div class="krow" data-if="k.kind == 1 || k.kind == 2" data-class-offl="k.offline" data-class-ksel="k.sel" data-attr-id="'contactOption-' + it_index"
             data-attr-rest-person="k.person" data-event-click="chev('contactOpen', it_index)" data-event-mousedown="chev('contactMenu', it_index)">
          <div class="pic" data-class-grp="k.kind == 2">
            <div class="face" data-if="k.kind != 2 &amp;&amp; !k.pictureReady" data-style-decorator="k.disc"></div>
            <span class="two" data-if="k.kind == 1 &amp;&amp; !k.pictureReady">{{k.initial}}</span>
            <div class="gico" data-if="k.kind == 2 &amp;&amp; !k.pictureReady"></div>
            <div class="img" data-if="k.pictureReady" data-style-decorator="k.avatar"></div>
            <div class="sdot" data-if="k.kind == 1" data-class-on="!k.offline"><div class="in"><div class="core"></div></div></div>
          </div>
          <div class="nm" data-class-fr="k.kind == 1"><span class="t">{{k.label}}</span><div class="fic fi" data-if="k.kind == 1"></div></div>
          <span class="badge" data-if="k.count != ''">{{k.count}}</span>
          <div class="kmarks" data-if="k.mapTip != '' || k.editTip != ''"><div class="kmark map" data-if="k.mapTip != ''" data-attr-title="k.mapTip"></div><div class="kmark edit" data-if="k.editTip != ''" data-attr-title="k.editTip"></div></div>
          <div class="qa"><div class="nbtn" data-event-click="chev('contactMessage', it_index)">Message</div><div class="ib" title="More" data-event-click="chev('contactMenu', it_index)"><div class="mico"></div></div></div>
        </div>
        <div class="krow morerow" data-if="k.kind == 3" data-event-click="chev('contactMore')"><span>{{k.label}}</span></div>
        <div class="krow srch" data-if="k.kind == 4" data-event-click="chev('searchResident')"><div class="sico"></div><span class="t">{{k.label}}</span></div>
      </div>
    </div>
  </div>
  <div id="findBar" data-if="findOn &amp;&amp; !contactsOn"><div id="findBox" class="field wsearch"><div class="sico"></div><input id="chatFind" class="bare" type="text" maxlength="128" data-value="findQuery" placeholder="Find in conversation"/><div class="fclr" title="Clear search" data-if="findQuery != ''"><div class="x"></div></div></div><span class="fcount" data-if="findLabel != ''">{{findLabel}}</span><div class="fbtn" title="Older match (Enter)" data-event-click="chev('findStep', 1)"><span class="chev"></span></div><div class="fbtn" title="Newer match (Shift+Enter)" data-event-click="chev('findStep', 0)"><span class="chev down"></span></div><div class="fbtn" title="Close (Esc)" data-event-click="chev('closeFind')"><ic name="x"/></div></div>
  <div id="findOlder" data-if="findOn &amp;&amp; !contactsOn &amp;&amp; (findOlderOn || findLoading)" data-class-busy="findLoading" data-event-click="chev('findOlder')">{{findOlderText}}</div>
  <div id="history" class="viewport" data-if="!contactsOn" data-class-fsmall="chatFont == 0" data-class-fbig="chatFont == 2" data-event-click="chev('chatLink')" data-event-mousescroll="chev('scroll', ev.wheel_delta_y)">
    <div id="msgs">
      <div class="more caption" data-if="older">{{olderText}}</div>
      <div class="msg" data-event-mousedown="chev('messageMenu', it_index)" data-for="m : msgs" data-attr-line-index="it_index" data-style-color="m.color" data-class-sel="m.sel" data-class-sys="m.sys" data-class-hist="m.hist" data-class-emote="m.emote" data-class-self="m.self"><div class="findr" data-for="r : m.findr" data-class-cur="r.cur" data-style-left="r.x + 'dp'" data-style-top="r.y + 'dp'" data-style-width="r.w + 'dp'" data-style-height="r.h + 'dp'"></div><div class="selr" data-for="r : m.selr" data-style-left="r.x + 'dp'" data-style-top="r.y + 'dp'" data-style-width="r.w + 'dp'" data-style-height="r.h + 'dp'"></div><div class="grouphead" data-if="grouped &amp;&amp; m.groupHead"><div class="avatar" data-if="m.avatarUser"><div class="avatar-placeholder" data-if="!m.pictureReady"></div><div class="avatar-picture" data-if="m.pictureReady" data-style-decorator="m.avatar"></div></div><div class="avatar" data-if="m.object"><div class="avatar-object"></div></div><span class="from avatar-name" data-attr-chat-url="m.senderUrl">{{m.sender}}</span> </div><span class="time caption" data-if="stamps &amp;&amp; !grouped">{{m.time}} </span><span class="oico" data-if="m.object &amp;&amp; !grouped" data-style-image-color="m.color"></span><span class="from avatar-name" data-attr-chat-url="m.senderUrl" data-if="!grouped &amp;&amp; m.from != ''">{{m.from}}</span><span class="text" data-rml="m.rich"></span><span class="hover-time caption" data-if="!stamps || grouped">{{m.time}}</span><div class="request-actions" data-if="m.requestPresent"><button class="nbtn" data-for="b : m.requestButtons" data-class-accent="it_index == 0" data-attr-title="b.label" data-attrif-disabled="b.disabled" data-event-click="chev('requestReply', m.requestId, b.name)">{{b.label}}</button></div><div class="request-status caption" data-if="m.requestPresent &amp;&amp; m.requestStatus != ''">{{m.requestStatus}}</div><div class="chatcard" data-attr-card-avatar-url="m.cardAvatarUrl" data-if="m.cardPresent" data-class-embed="m.cardIsImage" data-event-click="chev('cardOpen', it_index)"><div class="photo" data-if="m.cardPicture" data-style-decorator="m.cardImage"></div><div class="summary"><div class="strong">{{m.cardTitle}}</div><div class="caption">{{m.cardText}}</div></div></div></div>
      <div class="caption" data-if="msgs.size == 0">{{emptyText}}</div>
    </div>
    <div id="newer" data-if="newerText != ''" data-event-click="chev('toNewest')">{{newerText}}</div>
    <div id="historyBar" class="vbar" data-if="thumbH > 0" data-event-mousedown="chev('historyPage')"><div id="historyThumb" class="vthumb" data-style-top="thumbTop + '%'" data-style-height="thumbH + '%'"></div></div>
  </div>
  <div id="lineBox" class="field" data-if="!contactsOn" data-event-mousedown="chev('lineMenu')"><div id="lineWrap"><input id="chatLine" class="bare" type="text" maxlength="1022" data-value="line" data-attr-placeholder="hint"/><div id="spell"><div id="spellText"><span data-for="w : spell" data-class-bad="w.bad">{{w.text}}</span></div></div></div><div id="emojiBtn" title="Emoji" data-class-on="emojiOpen" data-event-click="chev('emojiToggle')"><div class="ring"></div><div class="e1"></div><div class="e2"></div><div class="mo"></div></div></div>
  <div id="emojiPicker" class="menu popover" data-if="emojiOpen &amp;&amp; !contactsOn" data-event-mousescroll="chev('pickerWheel')">
    <div id="emojiSearchBox" class="field wsearch"><div class="sico"></div><input id="emojiSearch" class="bare" type="text" maxlength="64" data-value="emojiQuery" placeholder="Search emoji"/><div class="fclr" title="Clear search" data-if="emojiQuery != ''"><div class="x"></div></div></div>
    <div id="emojiGrid"><span class="emo chatemo" data-for="e : emojis" data-attr-title="e.name" data-event-click="chev('emojiPick', it_index)">{{e.glyph}}</span><div class="caption" data-if="emojis.size == 0">No emoji match</div></div>
  </div>
  <div id="suggest" class="menu popover" data-if="suggestRows.size > 0 &amp;&amp; !contactsOn">
    <div class="opt" data-for="s : suggestRows" data-class-selected="it_index == suggestAt" data-event-click="chev('complete', it_index)"><div class="label"><span class="sg chatemo" data-if="s.glyph != ''">{{s.glyph}}</span>{{s.text}}</div></div>
  </div>
  </div>
  </div>
</div>
  <div id="coltip" data-if="tipOn" data-style-left="tipX + 'dp'" data-style-top="tipY + 'dp'"><div class="tn" data-class-fr="tipFriend"><span>{{tipName}}</span><div class="fic fi" data-if="tipFriend"></div></div><div class="caption" data-if="tipCap != ''">{{tipCap}}</div></div>
<wgrip/>
</div></body></rml>)rml";

// People (task 21; board 9, decision 7): Nearby first, the views as a segmented choice, one search
// field, the list in 22 dp rows (a round picture or the first letter, the name, the distance at the
// right) with a line before each range group in Nearby ("Within chat range" / "Further away", their
// counts at the right). A friend's name is the friend colour; the icon too when SLFriendIcon is on (rule 6 exception: the hover card says Friend), anyone
// else's neutral. No buttons on the face: a click opens the person card, a right click the person
// menu (ssnewuiperson.cpp); Nearby's extras (Track, Face, Teleport to, render modes, land and estate
// tools, copy rows) are the row's own "more" at its right, shown while the row is pointed at. Data
// model "people" (ssnewuipeople.cpp).
inline constexpr const char* kPeopleRml = R"rml(<rml><head><title>people</title><style>
#pbody { padding: 8dp 10dp 10dp 10dp; gap: 8dp; }
.segmented { flex: 0 0 auto; }
.seg { tab-index: none; white-space: nowrap; padding: 0 4dp; }
.seg:focus { border-color: transparent; }
.seg.on { font-weight: $weightStrong; }
.empty { padding: 8dp; }
.empty-acts { display: flex; flex-direction: row; gap: 4dp; padding-top: 6dp; }
.vrow { gap: 8dp; }
.vrow .avatar { position: relative; flex: 0 0 20dp; width: 20dp; height: 20dp; border-radius: 10dp; }
.avatar-picture, .avatar-placeholder, .avatar-group, .avatar-object { width: 20dp; height: 20dp; }
.avatar-placeholder { border-radius: 10dp; background-color: $chip; text-align: center; line-height: 20dp; font-size: $fontCaption;
                      font-weight: $weightStrong; color: $text; }
.avatar-group { decorator: llimage(TabIcon_People_Off solid); image-color: $muted; }
.avatar-object { decorator: llimage(Inv_Object solid); image-color: $muted; }
.vrow .pdot { position: absolute; right: -3dp; bottom: -3dp; width: 8dp; height: 8dp; border-radius: 4dp; background-color: $chip;
              border: 1.5dp $solidRaised; }
.vrow .pdot.on { background-color: $ok; }
.vrow .nm { display: flex; flex-direction: row; align-items: center; flex: 1 1 0; min-width: 0; overflow: hidden; }
.vrow .nm .t { flex: 0 1 auto; min-width: 0; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.vrow .pfi { width: 13dp; height: 13dp; flex: 0 0 13dp; margin-left: 4dp; decorator: llimage(NewUI_Friend_Icon solid); image-color: $friend; }
/* decision 19 (board 19): Nearby's marks after the name, muted, the speaker in the text colour while live, and a
   new account's age in a small chip; each says its word on pointing */
.vrow .pmarks { display: flex; flex-direction: row; align-items: center; flex: 0 0 auto; gap: 6dp; margin-left: 14dp; }
.vrow .pmk { width: 12dp; height: 12dp; flex: 0 0 12dp; image-color: $muted; }
.vrow .pmk.spk { decorator: llimage(NewUI_Volume_Icon solid); image-color: $text; }
.vrow .pmk.typ { decorator: llimage(NewUI_Chat_Icon solid); }
.vrow .pmk.nts { decorator: llimage(NewUI_File_Icon solid); }
.vrow .pagechip { flex: 0 0 auto; height: 14dp; line-height: 14dp; padding: 0 6dp; border: 1dp $border;
                  border-radius: 8dp; background-color: $chip; font-size: $fontCaption; color: $muted; white-space: nowrap; }
.vrow .meta { flex: 0 0 auto; font-size: $fontCaption; color: $muted; text-align: right; }
.vrow .more { display: none; flex: 0 0 24dp; width: 24dp; height: 20dp; border-radius: $radius; }
.vrow:hover .more, .vrow.selected .more { display: block; }
.vrow .more:hover { background-color: $pressed; }
.vrow .more .nmoreic { margin: 2dp 4dp; image-color: $text; }
</style></head><body><div data-model="people" class="wframe">
<whead/>
<div id="pbody" class="wbody">
  <div class="segmented">
    <div class="seg" data-for="v : views" data-class-on="it_index == view" data-event-click="plev('setView', it_index)">{{v}}</div>
  </div>
  <div id="filterBox" class="field wsearch"><div class="sico"></div><input id="filter" class="bare" type="text" data-value="filter" data-attr-placeholder="filterHint"/><div class="fclr" title="Clear search" data-if="filter != ''"><div class="x"></div></div></div>
  <div id="list" class="viewport" data-event-mousescroll="plev('scroll', ev.wheel_delta_y)" data-event-mousedown="plev('listDown')">
    <div class="vrow" data-for="r : rows" data-if="r.used" data-class-sec="r.header" data-class-selected="r.selected" data-style-top="r.top + 'dp'"
         data-attr-title="r.statusTip" data-event-mousedown="plev('press', it_index, r.id)" data-event-dblclick="plev('activate', it_index, r.id)">
      <div class="label" data-if="r.header">{{r.name}}</div><div class="num" data-if="r.header">{{r.sub}}</div>
      <div class="avatar" data-if="!r.header"><div class="avatar-group" data-if="r.group"></div><div class="avatar-object" data-if="!r.person &amp;&amp; !r.group"></div><div class="avatar-placeholder" data-if="r.person &amp;&amp; !r.pictureReady">{{r.initial}}</div><div class="avatar-picture" data-if="r.person &amp;&amp; r.pictureReady" data-style-decorator="r.avatar"></div><div class="pdot" data-if="r.showDot" data-class-on="r.online"></div></div>
      <div class="nm avatar-name" data-if="!r.header" data-class-fr="r.friendFlag" data-class-offline="r.offline" data-attr-title="r.nameTip"><span class="t">{{r.name}}</span><div class="pfi fi" data-if="r.friendFlag" title="Friend"></div><div class="pmarks" data-if="r.marks"><div class="pmk spk" data-if="r.speakMark" title="Speaking"></div><div class="pmk typ" data-if="r.typeMark" title="Typing"></div><div class="pmk nts" data-if="r.noteMark" title="Your notes"></div><div class="pagechip" data-if="r.ageChip != ''" title="New account">{{r.ageChip}}</div></div></div>
      <div class="more wmenukeep" data-if="r.more" title="More" data-event-mousedown="plev('rowMore', it_index, r.id)"><div class="nmoreic"></div></div>
      <div class="meta" data-if="!r.header">{{r.sub}}</div>
    </div>
    <div class="vbar" data-if="thumbH > 0"><div class="vthumb" data-style-top="thumbTop + '%'" data-style-height="thumbH + '%'"></div></div>
    <div class="empty" data-if="count == 0"><div class="caption">{{emptyText}}</div><div class="empty-acts" data-if="view == 2"><div class="btn" data-event-click="plev('groupAct', 0)">Create a group</div><div class="btn" data-event-click="plev('groupAct', 1)">Search groups</div></div></div>
  </div>
</div>
<wgrip/>
</div></body></rml>)rml";

// Inventory: the folder tree over the real inventory (All), recent items, worn items; search per
// tab; open / wear / add / take off / delete and the rest through the inventory's own actions;
// drag items onto the world, an avatar or a classic window. Data model "inv" (ssnewuiinventory.cpp).
inline constexpr const char* kInventoryRml = R"rml(<rml><head><title>inventory</title><style>
.tabs .tab { flex: 1 1 0; text-align: center; }
#frow { display: flex; flex-direction: row; gap: 6dp; flex: 0 0 26dp; }
#filterBox { flex: 1 1 0; height: 26dp; line-height: 26dp; }
/* the kit's search field (decision 26), as tall as New window beside it */
#frow .btn { box-sizing: border-box; height: 26dp; line-height: 24dp; border: 1dp $border; } /* (its border inside the 26 dp) */
/* the sort button: the icon set's sort mark, square as the field is tall */
#sortBtn { display: flex; align-items: center; justify-content: center; width: 26dp; padding: 0; }
#sortBtn .sortic { width: 16dp; height: 16dp; decorator: llimage(NewUI_Sort_Icon solid); image-color: $muted; }
#sortBtn:hover .sortic { image-color: $text; }
.vrow { gap: 4dp; box-sizing: border-box; border: 1dp transparent; }
.vrow.focused { border-color: $accent; }
/* the range anchor (Shift+click starts here): drawn over the row's left edge, not a column of its own */
.vrow .anchor-mark { position: absolute; left: 2dp; top: 6dp; width: 3dp; height: 10dp; border-radius: 1dp; background-color: transparent; }
.vrow.anchor .anchor-mark { background-color: $accent; }
.vrow .worn { flex: 0 0 auto; white-space: nowrap; color: $accentText; font-size: $fontCaption; }
/* that it is a link, muted; what we may not do with our own item, the icon set's No copy / No modify /
   No transfer, muted, each saying its words on pointing (rule 6.1) */
.vrow .link { flex: 0 0 auto; white-space: nowrap; color: $muted; font-size: $fontCaption; }
.vrow .pm { flex: 0 0 auto; display: flex; flex-direction: row; gap: 3dp; }
.vrow .pm div { width: 13dp; height: 13dp; flex: 0 0 13dp; image-color: $muted; }
.pm .nocopy { decorator: llimage(NewUI_NoCopy_Icon solid); }
.pm .nomod { decorator: llimage(NewUI_NoModify_Icon solid); }
.pm .notrans { decorator: llimage(NewUI_NoTransfer_Icon solid); }
.empty { padding: 8dp; }
/* the scroll bar is held by a 12 dp strip (the thumb stays 4 dp, 8 dp while pointed at or held) */
.vbar.grab { width: 12dp; cursor: pointer; }
.vbar.grab .vthumb { right: 1dp; }
.vbar.grab:hover .vthumb, .vbar.grab:active .vthumb { width: 8dp; background-color: $muted; }
/* the inline rename: a field over the row's name, laid out as the row (indent, twist, icon) so it sits where
   the name was; the row's icon shows through, its name and marks hide. Only the field takes the pointer. */
.vrow.editing .label, .vrow.editing .link, .vrow.editing .pm, .vrow.editing .worn { visibility: hidden; }
#renamer { position: absolute; left: 0; right: 0; height: 22dp; padding: 0 8dp; box-sizing: border-box; display: flex; flex-direction: row;
           align-items: center; gap: 6dp; pointer-events: none; }
#renamer .tw { flex: 0 0 12dp; }
#renamer .ic { flex: 0 0 11dp; } /* 5 dp short of the icon: the field's border and padding, so its text starts where the name did */
#renamer .field { flex: 1 1 0; min-width: 0; height: 20dp; line-height: 18dp; padding: 0 4dp; border-color: $accent;
                  pointer-events: auto; }
#renamer input.bare selection { background-color: $textSelection; color: $text; }
</style></head><body><div data-model="inv" class="wframe">
<whead/>
<div id="ibody" class="wbody">
  <div class="tabs">
    <div class="tab" data-for="v : views" data-class-on="it_index == view" data-event-click="inev('setView', it_index)">{{v}}</div>
  </div>
  <div id="frow">
    <div id="filterBox" class="field wsearch"><div class="sico"></div><input id="filter" class="bare" type="text" data-value="filter" placeholder="Search inventory"/><div class="fclr" title="Clear search" data-if="filter != ''"><div class="x"></div></div></div>
    <div id="sortBtn" class="btn" title="Sort" data-event-click="inev('sortMenu')"><div class="sortic"></div></div>
    <div class="btn" data-event-click="inev('newWindow')">New window</div>
  </div>
  <div id="list" class="viewport" data-event-mousescroll="inev('scroll', ev.wheel_delta_y)">
    <div class="vrow" data-for="r : rows" data-if="r.used" data-class-selected="r.selected" data-class-focused="r.focused" data-class-anchor="r.anchor" data-class-editing="r.editing" data-style-top="it_index * rowDp + 'dp'"
         data-event-mousedown="inev('press', it_index)" data-event-dblclick="inev('activate', it_index)">
      <div class="anchor-mark"></div>
      <div data-style-flex="'0 0 ' + r.indent + 'dp'"></div>
      <div class="twist" data-event-click="inev('twist', it_index)"><span class="chev" data-if="r.twist != ''" data-class-down="r.twist == 'open'" data-class-right="r.twist == 'closed'"></span></div>
      <div class="ico" data-style-decorator="r.deco"></div>
      <div class="label">{{r.label}}</div>
      <div class="link" data-if="r.link != ''">{{r.link}}</div>
      <div class="pm" data-if="r.noCopy || r.noModify || r.noTransfer"><div class="nocopy" title="No copy" data-if="r.noCopy"></div><div class="nomod" title="No modify" data-if="r.noModify"></div><div class="notrans" title="No transfer" data-if="r.noTransfer"></div></div>
      <div class="worn" data-if="r.worn" data-attr-title="r.wornTip">{{r.wornWord}}</div>
    </div>
    <div id="renamer" data-if="renaming" data-style-top="renameTop * rowDp + 'dp'"><div data-style-flex="'0 0 ' + renameIndent + 'dp'"></div><div class="tw"></div><div class="ic"></div><div class="field"><input id="rename" class="bare" type="text" maxlength="63" data-event-blur="inev('renameBlur')"/></div></div>
    <div id="vbar" class="vbar grab" data-if="thumbH > 0"><div class="vthumb" data-style-top="thumbTop + '%'" data-style-height="thumbH + '%'"></div></div>
    <div class="empty caption" data-if="count == 0">{{emptyText}}</div>
  </div>
</div>
<div class="wfoot">
  <span class="info">{{status}}</span>
  <div class="spacer"></div>
  <div class="btn wmenukeep" data-class-off="!hasSel" data-attr-title="hasSel ? 'Actions for the selection' : 'Select an item first'" data-event-click="inev('more')"><ic name="more"/></div>
</div>
<wgrip/>
</div></body></rml>)rml";
// Appearance, the outfit chooser (decision 22, the design owner's of 2026-11-29): small, docks and folds like every
// panel. Two views as 28 dp tabs with Edit outfit at their right: Outfits (My Outfits as the inventory holds it, its
// folders first with their twists, one click on an outfit wears it in place of what is worn, the worn one marked
// "worn" or "worn, changed" in caption) and Wearing (body parts, clothing, attachments by point, each group under its
// line with its count; each row but a body part's has Take off / Detach while it is pointed at or selected). One
// search field (the kit's, decision 26). The footer (the kit's .wfoot): Save as new… and Save changes, last (filled while
// it can save into the worn outfit, greyed with its reason otherwise, its tooltip naming the outfit it saves into). Every other action is a row's right click (the classic outfit
// and folder menus, harm last, rule 8.4). Data model "outfits" (ssnewuioutfits.cpp; the rules in ssnewuioutfitsmodel.h).
inline constexpr const char* kOutfitsRml = R"rml(<rml><head><title>outfits</title><style>
#obody { padding: 8dp 10dp 10dp 10dp; gap: 8dp; }
#otabs { align-items: center; }
#otabs .tab { flex: 0 0 auto; }
#otabs .btn { flex: 0 0 auto; border: 1dp $border; margin-bottom: 3dp; }
.vrow { gap: 6dp; }
.vrow .worn, .vrow .meta { flex: 0 0 auto; white-space: nowrap; font-size: $fontCaption; color: $muted; }
/* a row's control (Take off / Detach): while the row is pointed at or selected, in the caption's place */
.vrow .act { display: none; flex: 0 0 auto; height: 18dp; line-height: 16dp; padding: 0 6dp; border: 1dp $border; font-size: $fontCaption; }
.vrow:hover .act, .vrow.selected .act { display: block; }
.vrow:hover .meta.hasact, .vrow.selected .meta.hasact { display: none; }
.vrow .act:hover { background-color: $pressed; }
/* a group's line (Wearing): the kit's section row (.vrow.sec, boards 9, 19) */
.empty { padding: 8dp; }
</style></head><body><div data-model="outfits" class="wframe">
<whead/>
<div id="obody" class="wbody">
  <div id="otabs" class="tabs">
    <div class="tab" data-for="v : views" data-class-on="it_index == view" data-event-click="ofev('setView', it_index)">{{v}}</div>
    <div class="spacer"></div>
    <div id="oedit" class="btn" title="Every tool for the outfit you wear, in one window" data-event-click="ofev('openEditor')">Edit outfit</div>
  </div>
  <div id="ofilter" class="field wsearch"><div class="sico"></div><input id="ofind" class="bare" type="text" maxlength="64" data-value="filter" data-attr-placeholder="filterHint"/><div class="fclr" title="Clear search" data-if="filter != ''"><div class="x"></div></div></div>
  <div id="olist" class="viewport" data-event-mousescroll="ofev('scroll', ev.wheel_delta_y)" data-event-mousedown="ofev('listDown')">
    <div class="vrow" data-for="r : rows" data-if="r.used" data-class-sec="r.header" data-class-selected="r.selected" data-style-top="r.top + 'dp'"
         data-attr-title="r.tip" data-event-mousedown="ofev('press', it_index, r.id)" data-event-click="ofev('pick', it_index, r.id)">
      <div class="label" data-if="r.header">{{r.label}}</div><div class="num" data-if="r.header">{{r.word}}</div>
      <div data-if="r.tree" data-style-flex="'0 0 ' + r.indent + 'dp'"></div>
      <div class="twist" data-if="r.tree"><span class="chev" data-if="r.twist != ''" data-class-down="r.twist == 'open'" data-class-right="r.twist == 'closed'"></span></div>
      <div class="ico" data-if="!r.header" data-style-decorator="r.deco"></div>
      <div class="label" data-if="!r.header">{{r.label}}</div>
      <div class="worn" data-if="!r.header &amp;&amp; r.word != ''">{{r.word}}</div>
      <div class="meta" data-if="r.meta != ''" data-class-hasact="r.act1 != ''">{{r.meta}}</div>
      <div class="btn act" data-if="r.act1 != ''" data-event-click="ofev('act', it_index, r.id, 1)">{{r.act1}}</div>
    </div>
    <div class="vbar" data-if="thumbH > 0"><div class="vthumb" data-style-top="thumbTop + '%'" data-style-height="thumbH + '%'"></div></div>
    <div class="empty caption" data-if="count == 0">{{emptyText}}</div>
  </div>
</div>
<div class="wfoot">
  <div class="spacer"></div>
  <div id="osaveas" class="nbtn" data-class-off="!asNewOn" data-attr-title="asNewTip" data-event-click="ofev('saveAsNew')">Save as new…</div>
  <div id="osave" class="nbtn" data-class-accent="saveOn" data-class-off="!saveOn" data-attr-title="saveTip" data-event-click="ofev('save')">Save changes</div>
</div>
<wgrip/>
</div></body></rml>)rml";

// Edit outfit (decision 22): the temporary window for outfit work, every tool of the classic Appearance floater's
// outfit list, Wearing tab and outfit editor in one pane of three sections side by side (a workbench, decision 10):
// Outfits (the tree with its folders: new, rename, delete, group by prefix, favourites first, expand / collapse),
// This outfit (its name and state, Save changes, Save as new…, Undo changes; what is worn, grouped, each row's Take
// off / Detach and Edit on pointing, the rest on its right click: replace, create new, layer order, touch, show
// original; temporary attachments; the counts of layers and attachments) and Add to outfit (the wearables not worn,
// by kind or wearable type, a search, each row's Wear and Add on pointing; New… makes a new wearable). A section is a
// .esec: a future outfit tool is one more section. Data model "outfitedit" (ssnewuioutfits.cpp).
inline constexpr const char* kOutfitEditorRml = R"rml(<rml><head><title>outfit editor</title><style>
#ebody { flex-direction: row; padding: 8dp 10dp 10dp 10dp; gap: 10dp; }
.esec { display: flex; flex-direction: column; flex: 1 1 0; min-width: 0; gap: 8dp; }
.esec.mid { flex: 1.3 1 0; }
.erule { flex: 0 0 1dp; width: 1dp; background-color: $border; }
.ehead { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 22dp; height: 22dp; }
.ehead .stitle { flex: 1 1 0; min-width: 0; font-weight: $weightStrong; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.ehead .btn { flex: 0 0 auto; box-sizing: border-box; line-height: 20dp; border: 1dp $border; } /* (22 dp with its border, as the row) */
/* a section's more button: the header's More drawing (the icon set's, as the frame's ⋯) */
.ehead .mbtn { display: flex; align-items: center; justify-content: center; width: 22dp; padding: 0; }
.ehead .mbtn .ic-more { width: 16dp; height: 16dp; margin: 0; decorator: llimage(NewUI_More_Icon solid); image-color: $muted; }
.ehead .mbtn .ic-more div { display: none; }
.ehead .mbtn:hover .ic-more { image-color: $text; }
.ebtns { display: flex; flex-direction: row; flex-wrap: wrap; align-items: center; gap: 6dp; flex: 0 0 auto; }
#ecur { display: flex; flex-direction: row; align-items: baseline; gap: 8dp; flex: 0 0 auto; min-width: 0; }
#ecur .ename { flex: 0 1 auto; min-width: 0; font-size: $fontTitle; font-weight: $weightStrong; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
#ecur .caption { flex: 0 0 auto; white-space: nowrap; }
#addKind { flex: 0 0 auto; width: 100%; }
.vrow { gap: 6dp; }
.vrow .worn, .vrow .meta { flex: 0 0 auto; white-space: nowrap; font-size: $fontCaption; color: $muted; }
.vrow .act { display: none; flex: 0 0 auto; height: 18dp; line-height: 16dp; padding: 0 6dp; border: 1dp $border; font-size: $fontCaption; }
.vrow:hover .act, .vrow.selected .act { display: block; }
.vrow:hover .meta.hasact, .vrow.selected .meta.hasact { display: none; }
.vrow .act:hover { background-color: $pressed; }
/* Edit outfit's clothing layers (Bakes on Mesh order): always shown, a step closer to / further from the body */
.vrow .lyr { flex: 0 0 auto; width: 18dp; height: 18dp; border: 1dp $border; border-radius: 3dp; text-align: center; line-height: 16dp; }
.vrow .lyr .chev { margin: 0; border-color: $muted; }
.vrow .lyr .chev.down { margin-top: -4dp; }
.vrow .lyr:hover { background-color: $pressed; }
.vrow .lyr:hover .chev { border-color: $accent; }
.vrow .lyr.off { opacity: 0.35; }
.vrow .lyr.off:hover { background-color: transparent; }
.vrow .lyr.off:hover .chev { border-color: $muted; }
.empty { padding: 8dp; }
/* a section's status line (not a window footer) */
.ecap { flex: 0 0 auto; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
</style></head><body><div data-model="outfitedit" class="wframe">
<whead/>
<div id="ebody" class="wbody">
  <div id="esecLib" class="esec">
    <div class="ehead"><div class="stitle">Outfits</div><div class="btn" data-event-click="oeev('newFolder')">New folder…</div><div class="btn mbtn wmenukeep" title="More" data-event-click="oeev('sectionMenu', 0)"><ic name="more"/></div></div>
    <div class="field wsearch"><div class="sico"></div><input id="lfind" class="bare" type="text" maxlength="64" data-value="libFilter" placeholder="Search outfits"/><div class="fclr" title="Clear search" data-if="libFilter != ''"><div class="x"></div></div></div>
    <div id="llist" class="viewport" data-event-mousescroll="oeev('scroll', 0, ev.wheel_delta_y)" data-event-mousedown="oeev('listDown', 0)">
      <div class="vrow" data-for="r : libRows" data-if="r.used" data-class-selected="r.selected" data-style-top="r.top + 'dp'" data-attr-title="r.tip"
           data-event-mousedown="oeev('press', 0, it_index, r.id)" data-event-click="oeev('pick', 0, it_index, r.id)">
        <div data-style-flex="'0 0 ' + r.indent + 'dp'"></div>
        <div class="twist"><span class="chev" data-if="r.twist != ''" data-class-down="r.twist == 'open'" data-class-right="r.twist == 'closed'"></span></div>
        <div class="ico" data-style-decorator="r.deco"></div>
        <div class="label">{{r.label}}</div>
        <div class="worn" data-if="r.word != ''">{{r.word}}</div>
      </div>
      <div class="vbar" data-if="libThumbH > 0"><div class="vthumb" data-style-top="libThumbTop + '%'" data-style-height="libThumbH + '%'"></div></div>
      <div class="empty caption" data-if="libCount == 0">{{libEmpty}}</div>
    </div>
  </div>
  <div class="erule"></div>
  <div id="esecCur" class="esec mid">
    <div class="ehead"><div class="stitle">This outfit</div><div class="btn mbtn wmenukeep" title="More" data-event-click="oeev('sectionMenu', 1)"><ic name="more"/></div></div>
    <div id="ecur"><div class="ename" data-attr-title="curName">{{curName}}</div><div class="caption">{{curState}}</div></div>
    <div class="ebtns">
      <div class="nbtn" data-class-accent="saveOn" data-class-off="!saveOn" data-attr-title="saveTip" data-event-click="oeev('save')">Save changes</div>
      <div class="nbtn" data-class-off="!asNewOn" data-attr-title="asNewTip" data-event-click="oeev('saveAsNew')">Save as new…</div>
      <div class="nbtn" data-class-off="!undoOn" title="Put on the worn outfit as it was saved" data-event-click="oeev('undo')">Undo changes</div>
    </div>
    <div id="wlist" class="viewport" data-event-mousescroll="oeev('scroll', 1, ev.wheel_delta_y)" data-event-mousedown="oeev('listDown', 1)">
      <div class="vrow" data-for="r : wornRows" data-if="r.used" data-class-sec="r.header" data-class-selected="r.selected" data-style-top="r.top + 'dp'"
           data-attr-title="r.tip" data-event-mousedown="oeev('press', 1, it_index, r.id)" data-event-click="oeev('pick', 1, it_index, r.id)">
        <div class="label" data-if="r.header">{{r.label}}</div><div class="num" data-if="r.header">{{r.word}}</div>
        <div class="ico" data-if="!r.header" data-style-decorator="r.deco"></div>
        <div class="label" data-if="!r.header">{{r.label}}</div>
        <div class="meta" data-if="r.meta != ''" data-class-hasact="r.act1 != '' || r.act2 != ''">{{r.meta}}</div>
        <div class="lyr" data-if="r.layers" data-class-off="!r.closer" title="Move closer to the body" data-event-click="oeev('act', 1, it_index, r.id, 3)"><span class="chev"></span></div>
        <div class="lyr" data-if="r.layers" data-class-off="!r.further" title="Move further from the body" data-event-click="oeev('act', 1, it_index, r.id, 4)"><span class="chev down"></span></div>
        <div class="btn act" data-if="r.act2 != ''" data-event-click="oeev('act', 1, it_index, r.id, 2)">{{r.act2}}</div>
        <div class="btn act" data-if="r.act1 != ''" data-event-click="oeev('act', 1, it_index, r.id, 1)">{{r.act1}}</div>
      </div>
      <div class="vbar" data-if="wornThumbH > 0"><div class="vthumb" data-style-top="wornThumbTop + '%'" data-style-height="wornThumbH + '%'"></div></div>
      <div class="empty caption" data-if="wornCount == 0">Nothing worn.</div>
    </div>
    <div class="ecap caption">{{counts}}</div>
  </div>
  <div class="erule"></div>
  <div id="esecAdd" class="esec">
    <div class="ehead"><div class="stitle">Add to outfit</div><div class="btn" title="Make a new wearable and wear it" data-event-click="oeev('newWearable')">New…</div><div class="btn mbtn wmenukeep" title="More" data-event-click="oeev('sectionMenu', 2)"><ic name="more"/></div></div>
    <select id="addKind" data-event-change="oeev('addKind', ev.value)">
      <option value="all">All wearables</option><option value="clothing">Clothing</option><option value="bodyparts">Body parts</option><option value="attachments">Attachments</option>
      <option value="shape">Shape</option><option value="skin">Skin</option><option value="hair">Hair</option><option value="eyes">Eyes</option>
      <option value="shirt">Shirt</option><option value="pants">Pants</option><option value="shoes">Shoes</option><option value="socks">Socks</option>
      <option value="jacket">Jacket</option><option value="gloves">Gloves</option><option value="undershirt">Undershirt</option><option value="underpants">Underpants</option>
      <option value="skirt">Skirt</option><option value="alpha">Alpha</option><option value="tattoo">Tattoo</option><option value="physics">Physics</option><option value="universal">Universal</option>
    </select>
    <div class="field wsearch"><div class="sico"></div><input id="afind" class="bare" type="text" maxlength="64" data-value="addFilter" placeholder="Search your wearables"/><div class="fclr" title="Clear search" data-if="addFilter != ''"><div class="x"></div></div></div>
    <div id="alist" class="viewport" data-event-mousescroll="oeev('scroll', 2, ev.wheel_delta_y)" data-event-mousedown="oeev('listDown', 2)">
      <div class="vrow" data-for="r : addRows" data-if="r.used" data-class-selected="r.selected" data-style-top="r.top + 'dp'" data-attr-title="r.tip"
           data-event-mousedown="oeev('press', 2, it_index, r.id)" data-event-click="oeev('pick', 2, it_index, r.id)">
        <div class="ico" data-style-decorator="r.deco"></div>
        <div class="label">{{r.label}}</div>
        <div class="meta" data-if="r.meta != ''" data-class-hasact="r.act1 != ''">{{r.meta}}</div>
        <div class="btn act" data-if="r.act1 != ''" data-event-click="oeev('act', 2, it_index, r.id, 1)">{{r.act1}}</div>
        <div class="btn act" data-if="r.act2 != ''" data-event-click="oeev('act', 2, it_index, r.id, 2)">{{r.act2}}</div>
      </div>
      <div class="vbar" data-if="addThumbH > 0"><div class="vthumb" data-style-top="addThumbTop + '%'" data-style-height="addThumbH + '%'"></div></div>
      <div class="empty caption" data-if="addCount == 0">{{addEmpty}}</div>
    </div>
    <div class="ecap caption">{{addStatus}}</div>
  </div>
</div>
<wgrip/>
</div></body></rml>)rml";

// Preferences: fixed task sidebar, immediate settings, one Graphics area.
// Settings (decision 8, boards 10 to 10f): the maintainer's window of sections and tabs, in the kit. The
// header holds the title, the search field and the Changed filter (in the kit header's own row: <whead>tools</whead>,
// stage 3; a press on a control there is not a drag); the side list
// the sections, a line and the four pages that are not settings; a tab is a page of cards; the footer
// Cancel, Apply and OK. Sizes are the boards' (mockups.html #b10).
inline constexpr const char* kPrefsRml = R"rml(<rml><head><title>Settings</title><style>
.wbody { padding: 0; gap: 0; }
#whead { height: 48dp; padding: 0 12dp 0 16dp; border-bottom: 1dp $border; }
#whead .wtitle { color: $text; flex: 0 0 188dp; width: 188dp; } /* the search starts over the pages, past the sidebar */
/* docked among other panels' tabs, the header holds the tabs (the kit's 31 dp): the search steps aside */
body.window.wtabbed #whead { height: 31dp; padding: 0 10dp 0 4dp; }
body.window.min #whead { height: 22dp; padding: 10dp; border-bottom-width: 0; }   /* folded: the kit's header (ssnewuiwindow.cpp kHeadDp) */
/* the kit's search field (decision 26), as tall as Changed beside it; Ctrl F's hint while it is empty */
#prefsFind { flex: 0 1 360dp; width: 360dp; min-width: 160dp; height: 26dp; line-height: 26dp; }
.kbd { display: inline-block; height: 16dp; line-height: 14dp; padding: 0 4dp; border: 1dp $borderStrong; border-radius: $radius; font-size: $fontCaption; color: $muted; white-space: nowrap; }
.tb { display: block; height: 22dp; line-height: 20dp; padding: 0 10dp; border: 1dp $border; border-radius: $radius; background-color: $chip; color: $text; white-space: nowrap; text-align: center; }
.tb.bad { color: $bad; }
.tb.accent { background-color: $accent; border-color: $accent; color: $onAccent; font-weight: $weightStrong; }
.tb:disabled, .tb[disabled] { opacity: 0.45; cursor: default; }
.tb[disabled]:hover { background-color: $chip; }
#prefsChanged { height: 26dp; line-height: 24dp; } /* the kit's action button, as tall as the search field */
#prefsChanged .cnt { color: $muted; margin-left: 6dp; }
#prefsLayout { display: flex; flex-direction: row; flex: 1 1 0; min-height: 0; }
#prefsSidebar { flex: 0 0 204dp; width: 204dp; padding: 10dp 8dp; overflow-y: auto; border-right: 1dp $border; box-sizing: border-box; }
#prefsSidebar .sd { display: flex; flex-direction: row; align-items: center; height: 30dp; line-height: 30dp; padding: 0 4dp 0 12dp; margin-bottom: 1dp; border-radius: $radius; text-align: left; white-space: nowrap; overflow: hidden; }
#prefsSidebar .sd .sdn { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
/* each section's 16 dp line icon, muted, the selected one in the text colour (decision 8, 2026-11-29) */
#prefsSidebar .sd .sdi { flex: 0 0 16dp; width: 16dp; height: 16dp; margin-right: 10dp; image-color: $muted; }
#prefsSidebar .sd.on { background-color: $selected; font-weight: $weightStrong; }
#prefsSidebar .sd.on .sdi { image-color: $text; }
#prefsSidebar .sdr { height: 1dp; background-color: $border; margin: 6dp 4dp; }
#prefsMain { flex: 1 1 0; min-width: 0; min-height: 0; display: flex; flex-direction: column; }
#prefsHeading { display: flex; flex-direction: row; align-items: center; height: 44dp; padding: 0 20dp; flex: 0 0 auto; }
#prefsHeading .mt { font-size: $fontTitle; font-weight: $weightStrong; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
#prefsGroups { display: flex; flex-direction: row; flex-wrap: wrap; align-items: flex-end; gap: 2dp; padding: 0 14dp; border-bottom: 1dp $border; flex: 0 0 auto; }
#prefsGroups.none { display: none; }
#prefsGroups .pref-tab { height: 32dp; line-height: 30dp; padding: 0 10dp; border-radius: 0; border-bottom: 2dp transparent; color: $muted; background-color: transparent; }
#prefsGroups .pref-tab:hover { color: $text; }
#prefsGroups .pref-tab.on { color: $text; border-bottom-color: $accent; font-weight: $weightStrong; }
#prefsGroups select.field { width: 170dp; margin: 4dp 0 4dp 12dp; }
#prefsNote { padding: 10dp 36dp 0 41dp; font-size: $fontCaption; line-height: 14dp; color: $muted; flex: 0 0 auto; }
#prefsNote:empty { display: none; }
#prefsRows { flex: 1 1 0; min-height: 0; overflow-y: auto; padding: 4dp 16dp 16dp; }
#prefsPresets { flex: 0 0 auto; padding: 0 16dp 12dp; }
#prefsFooter .info.warn { color: $warn; } /* the kit's footer; a refused change in words */

/* Cards of rows (board 10): the card's title inside it, rows of 32 dp, a line between rows. A row's items
   share its middle (align-content: a wrapping row's line is centred in the row, not left at its top). */
.prefs-grid { display: flex; flex-direction: row; gap: 16dp; align-items: flex-start; }
.prefs-column { display: flex; flex-direction: column; min-width: 0; flex: 1 1 0; }
.prefs-grid.wide-first > .prefs-column:first-child { flex: 1.35 1 0; }
.scard { display: block; margin-top: 12dp; border: 1dp $border; border-radius: $radius; background-color: $chip; overflow: hidden; }
.shead { display: block; height: 32dp; line-height: 32dp; padding: 0 12dp 0 25dp; font-weight: $weightStrong; border-bottom: 1dp $border; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.shead.match { color: $accentText; }
.pref-card-body, .feature-config { display: block; }
.srow { position: relative; display: flex; flex-direction: row; flex-wrap: wrap; align-items: center; align-content: center; gap: 4dp 8dp; min-height: 32dp; padding: 0 12dp 0 25dp; box-sizing: border-box; border-top: 1dp $border; }
.pref-card-body > .srow:first-child, .pref-card-body > .pref-feature:first-child > .srow, .scard.res > .srow:first-child { border-top-width: 0; }
.srow.two { min-height: 44dp; }
.srow.sub { padding-left: 41dp; }
.srow:hover { background-color: $hover; }
.srow.match { background-color: $selected; }
.slab { flex: 1 1 0; min-width: 120dp; display: flex; flex-direction: column; }
.slab .sname { white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.slab .sloc { font-size: $fontCaption; line-height: 14dp; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.slab .sloc.warn, .held-mark { color: $warn; }
.hl { font-weight: $weightStrong; }
.sctl { flex: 0 1 auto; display: flex; flex-direction: row; flex-wrap: wrap; justify-content: flex-end; align-items: center; gap: 6dp; margin-left: auto; }
.srow.off .slab { color: $muted; }
.srow.off .sctl { opacity: 0.45; }
/* the changed dot; with the pointer or focus on the row it is the reset arrow (rule 6.1) */
.chg { position: absolute; left: 9.5dp; top: 50%; width: 6dp; height: 6dp; margin-top: -3dp; border-radius: 3dp; background-color: $text; }
.rst { position: absolute; left: 0; top: 0; width: 25dp; height: 100%; padding: 0; line-height: 30dp; text-align: center; border-radius: 0; display: none; color: $text; }
.srow:hover .rst, .strow:hover .rst, .rst:focus { display: block; }
.srow:hover .chg, .strow:hover .chg { display: none; }
.srow select.field, .strow select.field { height: 24dp; line-height: 22dp; min-width: 120dp; max-width: 300dp; } /* as wide as its value (ssnewuiselect.h) */
input.pref-slider { width: 108dp; flex: 0 0 108dp; }
.pref-number { min-width: 34dp; text-align: right; white-space: nowrap; }
.segmented.sseg { flex: 0 0 auto; }
.segmented.sseg .seg { flex: 0 0 auto; height: 20dp; line-height: 20dp; padding: 0 8dp; font-size: $fontCaption; }
.segmented.sseg .seg.on { font-weight: $weightStrong; }
.stepper { display: flex; flex-direction: row; align-items: center; gap: 2dp; width: 108dp; }
.stepper .stepbtn { width: 20dp; min-width: 20dp; height: 22dp; line-height: 20dp; padding: 0; border: 1dp $border; background-color: $chip; color: $muted; text-align: center; }
.stepper .stepval { flex: 1 1 0; text-align: center; white-space: nowrap; }
.swatchbtn { padding: 0; height: 18dp; }
.swatch { display: block; width: 28dp; height: 16dp; border: 1dp $borderStrong; border-radius: 4dp; background-color: $field; }
.sctl .pref-value { width: 180dp; }
.srow.wide { flex-wrap: wrap; padding-top: 6dp; padding-bottom: 6dp; }
.srow.wide .slab { flex: 1 1 100%; }
.srow.wide .sctl { flex: 1 1 100%; flex-wrap: wrap; }
.srow.wide .sctl select.field { max-width: none; flex: 1 1 200dp; }
.pref-text { width: 100%; height: 76dp; white-space: pre-wrap; line-height: 18dp; overflow-y: auto; }
.pref-drop { width: 100%; min-height: 24dp; height: auto; white-space: normal; }
.snote { flex: 0 0 auto; width: 100%; box-sizing: border-box; word-break: break-word; padding: 7dp 12dp 8dp 25dp; font-size: $fontCaption; line-height: 14dp; color: $muted; white-space: pre-wrap; border-top: 1dp $border; }
.sfootnote { padding: 7dp 12dp 8dp 25dp; font-size: $fontCaption; line-height: 14dp; color: $muted; border-top: 1dp $border; }
/* Report a problem: the screenshot attachment preview (ssnewuiprefsreport.h), a card over the tab's
   cards with a fixed 16:9 frame, so nothing below moves when the picture arrives. */
.report-shot-frame { display: flex; align-items: center; justify-content: center; width: 320dp; height: 180dp; max-width: 100%; margin: 8dp 12dp 12dp 25dp; box-sizing: border-box; border: 1dp $border; background-color: $field; overflow: hidden; }
.report-shot-image { display: block; width: 100%; height: 100%; }
.report-shot-state { padding: 0 16dp; font-size: $fontCaption; color: $muted; text-align: center; white-space: normal; }
.pref-empty { padding: 30dp 10dp; }
/* a feature heads the rows it governs (board 10b): name, cost, the chevron that shows them, switch */
.sexp { width: 16dp; min-width: 16dp; height: 22dp; padding: 0; text-align: center; }
.sexp .chev { margin: 0; }
.chev.right { margin-top: 0; }
.feature-off > .srow .slab { color: $muted; }
.disabled-feature .slab { color: $muted; }
.srestart { font-size: $fontCaption; color: $muted; }
.pref-cost { flex: 0 0 auto; height: 18dp; line-height: 18dp; padding: 0 6dp; border-radius: 9dp; background-color: $field; font-size: $fontCaption; white-space: nowrap; }
.pref-cost.cost-unavailable { display: none; }
.pref-cost.cost-off { background-color: transparent; color: $muted; }
.cost-blue { color: $best; } .cost-green { color: $good; } .cost-yellow { color: $warn; } .cost-red { color: $bad; }
/* a sound (board 10d): name, the sound, Play, switch */
.sndname { min-width: 72dp; text-align: right; color: $muted; padding: 0 4dp; }
.sndname.open { color: $text; }
.play { width: 22dp; min-width: 22dp; height: 22dp; padding: 0; }
.play .tri { display: block; width: 0; height: 0; margin: 6dp 0 0 8dp; border-left: 7dp $muted; border-top: 5dp transparent; border-bottom: 5dp transparent; }
.noswitch { display: block; width: 30dp; flex: 0 0 30dp; }
.srow.snd.quiet .sndname { opacity: 0.6; }
/* a classic grid stays a grid (board 10e) */
.strow { position: relative; display: flex; flex-direction: row; align-items: center; height: 32dp; padding: 0 12dp 0 25dp; border-top: 1dp $border; }
.strow.th { height: 26dp; border-top-width: 0; font-size: $fontCaption; color: $muted; }
.strow.match { background-color: $selected; }
.strow .tn { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.strow .tc { flex: 0 0 74dp; width: 74dp; display: flex; flex-direction: row; justify-content: center; text-align: center; white-space: nowrap; }
.strow .tc.ts { flex: 0 0 50dp; width: 50dp; }
.strow .tc.tl { flex: 0 0 150dp; width: 150dp; justify-content: flex-end; text-align: right; }
.strow .tc.tl select.field { min-width: 0; width: 150dp; text-align: left; }
.strow .na { color: $muted; }
/* Graphics' quality card (board 10b) */
.qcard { display: flex; flex-direction: row; align-items: stretch; margin-top: 0; }
/* The quality card's narrow rows (Preset, Upscaling, Live costs) never wrap: the label stays on the control's
   line and a long value ("DLSS Performance (2x)") shrinks its select instead (owner, 2026-11-29). */
.qcard .srow { flex-wrap: nowrap; }
.qcard .srow .slab { flex: 0 0 auto; }
.qcard .srow .sctl { flex: 1 1 auto; min-width: 0; flex-wrap: nowrap; }
.qcard .srow select.field { min-width: 0; max-width: 100%; }
/* the slider half sits on the card's centre line beside the taller side rows (owner, 2026-11-29) */
.qr { flex: 1 1 0; display: flex; flex-direction: column; justify-content: center; padding: 8dp 18dp 10dp 25dp; border-right: 1dp $border; position: relative; }
.qr .ql { position: relative; height: 18dp; line-height: 18dp; margin-bottom: 6dp; }
.qr .ql .chg { left: -15.5dp; }
.qr .ql .rst { left: -25dp; width: 25dp; line-height: 18dp; }
.qr:hover .rst { display: block; } .qr:hover .chg { display: none; }
input.qslider { width: 100%; }
/* the seven stops (board 10b): a dot on the track at each, dark on the filled part, muted past the thumb */
.qtrack { position: relative; height: 16dp; }
.qticks { position: absolute; left: 6dp; right: 6dp; top: 7dp; height: 2dp; pointer-events: none; }
.qticks .qt { position: absolute; top: 0; width: 2dp; height: 2dp; margin-left: -1dp; border-radius: 1dp; background-color: $muted; }
.qticks .qt.f { background-color: $onAccent; }
.qstops { position: relative; height: 14dp; margin-top: 4dp; font-size: $fontCaption; line-height: 14dp; color: $muted; }
.qstops .qs { position: absolute; top: 0; white-space: nowrap; }
.qstops .q0 { left: 0; } .qstops .q2 { left: 33.3%; transform: translateX(-50%); } .qstops .q4 { left: 66.6%; transform: translateX(-50%); } .qstops .q6 { right: 0; }
.qstops .on { color: $text; font-weight: $weightStrong; }
.qside { flex: 0 0 330dp; width: 330dp; display: flex; flex-direction: column; justify-content: center; }
.qside .srow:first-child { border-top-width: 0; }
/* The search results page (ssnewuiprefssearch.h, board 10c): cards of the matching rows, the same rows
   as on their pages, each card headed by its page (which opens it) and section. */
#prefsHeading .hsum { flex: 1 1 0; min-width: 0; text-align: right; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.pref-card.search-card { display: block; margin-top: 12dp; border: 1dp $border; border-radius: $radius; background-color: $chip; overflow: hidden; max-width: 760dp; }
.columns-2 .pref-card.search-card, .columns-3 .pref-card.search-card { max-width: none; }
.search-head { display: flex; flex-direction: row; align-items: center; gap: 8dp; min-height: 32dp; padding: 0 12dp 0 25dp; border-bottom: 1dp $border; }
.search-head .search-page { height: 30dp; line-height: 30dp; padding: 0; margin: 0; font-weight: $weightStrong; color: $text; text-align: left; white-space: nowrap; }
.search-head .search-page:hover { color: $accentText; background-color: transparent; }
.search-section { color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.search-count { flex: 1 1 auto; text-align: right; color: $muted; }
/* A narrow card (three lanes) keeps its head on one line without drawing over itself: the count keeps
   its words, the section shortens first, then the page name, each clipped with an ellipsis. (They
   shrank below their text and the page name was drawn over the section name.) */
.search-head .search-page { flex: 0 1 auto; min-width: 0; overflow: hidden; text-overflow: ellipsis; }
.search-head .search-section { flex: 0 4 auto; min-width: 0; }
.search-head .search-count { flex: 1 0 auto; white-space: nowrap; }
.search-more { padding: 12dp 0; }
.search-signals .metric-toolbar { margin: 6dp 12dp 8dp 25dp; }
.search-empty { padding: 48dp 10dp; max-width: 640dp; }
.search-empty .caption { padding-top: 6dp; white-space: normal; }
/* (the former one-card layout) */
#prefsHeading.results .mt { color: $text; }
#prefsPerfNav { flex: 0 0 158dp; width: 158dp; overflow-y: auto; padding: 10dp 6dp; border-right: 1dp $border; }
#prefsPerfNav .btn { height: auto; min-height: 28dp; box-sizing: border-box; line-height: 18dp; white-space: normal; text-align: left; padding: 5dp 8dp; margin-bottom: 3dp; }
#prefsPerfNav .on, .metric-toolbar .on { color: $text; background-color: $selected; }
.metric-toolbar { display: flex; flex-direction: row; flex-wrap: wrap; align-items: center; gap: 6dp; margin: 8dp 0; }
.metric-toolbar > .field { flex: 1 1 180dp; min-width: 120dp; }
.metric-reading { font-size: $fontDisplay; font-weight: $weightStrong; margin: 10dp 0 2dp; }
.metric-axis { margin-top: 6dp; }
.metric-plot { position: relative; width: 100%; height: 210dp; border-left: 1dp $borderStrong; border-bottom: 1dp $borderStrong; background-color: $field; overflow: hidden; }
.metric-grid { position: absolute; left: 0; right: 0; height: 1dp; background-color: $border; }
.metric-extent { position: absolute; width: 2dp; min-height: 2dp; background-color: $accent; opacity: 0.55; }
.metric-dot { position: absolute; width: 4dp; height: 3dp; background-color: $accent; }
.metric-cursor { position: absolute; top: 0; bottom: 0; width: 1dp; background-color: $text; }
.metric-time { display: flex; flex-direction: row; justify-content: space-between; margin: 5dp 0 10dp; }
.metric-definition { background-color: $raised; border: 1dp $border; padding: 10dp; margin: 8dp 0 14dp; line-height: 20dp; }
.gpu-group { margin-top: 5dp; padding: 3dp 0; border-bottom: 1dp $border; }
.gpu-group .btn { white-space: normal; height: auto; min-height: 28dp; text-align: left; }
.gpu-row { display: flex; flex-direction: row; flex-wrap: wrap; align-items: center; padding: 7dp 6dp 7dp 16dp; gap: 6dp; border-bottom: 1dp $border; }
.gpu-name { flex: 1 1 200dp; }
.pref-output { white-space: pre-wrap; }
/* r4 tooltips: a row's tip card (the kit's .tipcard), placed by the controller (syncTip) beside the row */
#prefsTip { position: absolute; z-index: 10; width: 300dp; visibility: hidden; pointer-events: none; }
#prefsTip.shown { visibility: visible; }
#prefsTip .tipcard { background-color: $solidRaised; }   /* over the rows, no blur behind it: opaque */
</style></head><body class="window"><div data-model="prefs" class="wframe">
<whead><div id="prefsFind" class="field wsearch"><div class="sico"></div><input id="prefsSearch" class="bare" type="text" data-value="search" placeholder="Search settings"/><span class="kbd" data-if="search == ''">Ctrl F</span><div class="fclr" title="Clear search" data-if="search != ''"><div class="x"></div></div></div><button id="prefsChanged" class="nbtn" data-class-on="changedOnly" title="Only the settings changed from their defaults" data-event-click="changedFilter()"><span>Changed</span><span class="cnt">{{changedCount}}</span></button></whead>
<div class="wbody">
 <div id="prefsLayout"><div id="prefsSidebar" role="navigation" aria-label="Sections"></div><div id="prefsPerfNav" style="display: none;"></div><div id="prefsMain">
  <div id="prefsHeading"><span class="mt">{{heading}}</span><span class="caption hsum">{{summary}}</span></div>
  <div id="prefsHolds"></div>
  <div id="prefsPresets" data-if="graphics"></div>
  <div id="prefsMetricSearch" style="display: none; padding: 8dp 16dp;"><div class="field"><input id="signalSearch" class="bare" type="text" data-value="signalQuery" placeholder="Search every signal, unit or raw ID"/></div></div>
  <div id="prefsGroups" role="tablist" aria-label="Tabs"></div><div id="prefsNote"></div><div id="prefsRows" role="tabpanel" aria-label="Selected settings collection"></div>
 </div></div>
 <div id="prefsFooter" class="wfoot"><span class="info" data-class-warn="status != ''">{{footer}}</span><div class="spacer"></div><button id="prefsPrevious" class="nbtn" data-event-click="page(-1)">Previous</button><button id="prefsNext" class="nbtn" data-event-click="page(1)">Next</button><button class="nbtn" title="Put back every change since the last Apply, and close" data-event-click="cancel()">Cancel</button><button id="prefsApply" class="nbtn" title="Keep the changes and stay" data-attrif-disabled="pending == 0" data-class-off="pending == 0" data-event-click="apply()">Apply</button><button class="nbtn accent" title="Keep the changes and close" data-event-click="done()">OK</button></div>
</div><div id="prefsTip"><div class="tipcard"><div class="tt">{{tip}}</div><div class="tw">{{tipWhat}}</div>
  <div class="ts" data-if="tipLow != ''"><div class="lo"><span class="chev left"></span>{{tipLow}}</div><div class="hi">{{tipHigh}}<span class="chev right"></span></div></div>
  <div class="tc" data-if="tipCost != ''"><span>{{tipCost}}</span></div></div></div><wgrip/>
</div></body></rml>)rml";

inline constexpr const char* kMetricMonitorRml = R"rml(<rml><head><title>Live monitor</title><style>
.wbody { padding: 0; gap: 0; }
.metric-toolbar .on { color: $text; background-color: $selected; }
.metric-toolbar { display: flex; flex-direction: row; flex-wrap: wrap; align-items: center; gap: 6dp; margin: 8dp 0; }
.metric-toolbar > .field { flex: 1 1 180dp; min-width: 120dp; }
.metric-reading { font-size: $fontDisplay; font-weight: $weightStrong; margin: 10dp 0 2dp; }
.metric-axis { margin-top: 6dp; }
.metric-plot { position: relative; width: 100%; height: 210dp; border-left: 1dp $borderStrong; border-bottom: 1dp $borderStrong; background-color: $field; overflow: hidden; }
.metric-grid { position: absolute; left: 0; right: 0; height: 1dp; background-color: $border; }
.metric-extent { position: absolute; width: 2dp; min-height: 2dp; background-color: $accent; opacity: 0.55; }
.metric-dot { position: absolute; width: 4dp; height: 3dp; background-color: $accent; }
.metric-cursor { position: absolute; top: 0; bottom: 0; width: 1dp; background-color: $text; }
.metric-time { display: flex; flex-direction: row; justify-content: space-between; margin: 5dp 0 10dp; }
.metric-definition { background-color: $raised; border: 1dp $border; padding: 10dp; margin: 8dp 0 14dp; line-height: 20dp; }
.gpu-group { margin-top: 5dp; padding: 3dp 0; border-bottom: 1dp $border; }
.gpu-group .btn { white-space: normal; height: auto; min-height: 28dp; text-align: left; }
.gpu-row { display: flex; flex-direction: row; flex-wrap: wrap; align-items: center; padding: 7dp 6dp 7dp 16dp; gap: 6dp; border-bottom: 1dp $border; }
.gpu-name { flex: 1 1 200dp; }

#monitorContent { flex: 1 1 0; min-height: 0; overflow-y: auto; padding: 8dp 14dp; }
.metric-plot { height: 150dp; }
</style></head><body class="window"><div data-model="metricMonitor" class="wframe"><whead/><div class="wbody"><div id="monitorContent"></div></div><wgrip/></div></body></rml>)rml";

// The docking overlay (task 17a; decision 3, board 6), shown while a panel is dragged by its header:
// the snap preview where it will dock at its own size (square and borderless where it lies on a screen
// edge), the dashed outline where it was, and the hint naming the spot. Nothing in it takes the
// pointer. Data model "dock" (ssnewuiwindow.cpp).
inline constexpr const char* kDockRml = R"rml(<rml><head><title>dock</title><style>
body { position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: none; }
</style></head><body><div data-model="dock">
<div id="dghost" class="dghost" data-if="ghostOn" data-style-left="ghostX + 'dp'" data-style-top="ghostY + 'dp'" data-style-width="ghostW + 'dp'" data-style-height="ghostH + 'dp'"><div class="dash"><div class="dt"></div><div class="db"></div><div class="dl"></div><div class="dr"></div><div class="c1"></div><div class="c2"></div><div class="c3"></div><div class="c4"></div></div></div>
<div id="dsnap" class="dsnap" data-if="snapOn" data-class-edge-l="snapFl" data-class-edge-r="snapFr" data-class-edge-b="snapFb" data-style-left="snapX + 'dp'" data-style-top="snapY + 'dp'" data-style-width="snapW + 'dp'" data-style-height="snapH + 'dp'"><div class="dash"><div class="dt"></div><div class="db"></div><div class="dl"></div><div class="dr"></div><div class="c1"></div><div class="c2"></div><div class="c3"></div><div class="c4"></div></div></div>
<div id="dhint" class="dhint" data-if="hintOn" data-class-noroom="hintNo" data-style-left="hintX + 'dp'" data-style-top="hintY + 'dp'">{{hintText}}</div>
</div></body></rml>)rml";
} // namespace SSNewUIWindowDocs
