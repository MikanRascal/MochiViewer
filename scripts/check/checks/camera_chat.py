"""Camera mode's chat line (#703, decision 9.2, boards 11 / 11b).

Compiles scripts/check/test_camera_chat.cpp with the host C++ compiler and runs it: the stream's count, fade,
pause and expiry, which log lines are new, the key routing (T opens, Enter sends and closes, Esc closes, every
key types while open, a held key is one press) and the field's state.

Source rules:
  KEY    T is a rebindable camera command (camera_chat) named on the F1 card; Enter and Esc of the open field
         are handled by the overlay before the shutter or the exit; the line sends through the Chat panel's own
         path (ssnewuichatsend.h: sendChatText for nearby chat, composeIM / filterSendIM for a conversation, both
         honour RLVa), never a send of its own.
  VIEW   the stream's lines are the shared feed's (SSNewUIChatFeed: nearby chat through LLNearbyChatLog and the
         messages to you, as the stream over the world shows them), in the shared markup (ssnewuichatfeeddocs.h,
         .feed-camera), in camera mode's document.
  TO     Tab in the open line answers the next conversation that wrote and Shift+Tab the one before, a click on
         a line answers it; the "To: <name>" chip opens the field; Esc on the empty line or Backspace on the empty
         chip goes back to nearby chat (sscamchat::route with the field's emptiness and target; Tab / Shift+Tab /
         Esc are sschatfeed::lineKey's, the Chat panel's line's too); where the line goes is sschatfeed::sendTo.
  BADGE  while the line is closed, the messages to you since it was last open are counted on the chat key hint
         (#chatkey in the line's slot, the kit's .badge; sschatfeed::Unread / badgeShown): no pop-up.
  ROUTE  a message to you reaches camera mode through SSCameraView::takeIM (llimview.cpp, sschatfeed::showsIM).
  FADE   a fading line drops its backdrop blur (the shared .glass .ln.fade: the blur ignores opacity).
  COLOUR SSNewUIKit::chatColor, taken from ssnewuikitstyle.cpp and run (test_camera_chat_colour.cpp): 4.5:1 on
         the kit's surfaces in both themes, hue kept.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "camera-chat"
STAGE = "source"
DESCRIPTION = "camera mode's chat line: stream fade/count, T / Enter / Esc / H routing, field state (tests)"
GUARDS = ("Enter that shoots while typing, a sent line that skips RLVa, keys that walk the avatar while the line is open, "
          "IMs missing from camera mode or answered into nearby chat.")

HEADER = "indra/newview/sscamerachat.h"
TEST = "scripts/check/test_camera_chat.cpp"
COLOUR_TEST = "scripts/check/test_camera_chat_colour.cpp"
KIT = "indra/newview/ssnewuikitstyle.cpp"
VIEW = "indra/newview/sscameraview.cpp"
MODE = "indra/newview/sscameramode.cpp"
KEYS = "indra/newview/skins/default/xui/en/key_commands.xml"
STRINGS = "indra/newview/skins/default/xui/en/strings.xml"
LINE_DOCS = "indra/newview/ssnewuichatfeeddocs.h"
IMVIEW = "indra/newview/llimview.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _body(text, start):
    i = text.find(start)
    if i < 0:
        return ""
    j = text.find("{", i)
    depth = 0
    for k in range(j, len(text)):
        if text[k] == "{":
            depth += 1
        elif text[k] == "}":
            depth -= 1
            if depth == 0:
                return text[i:k + 1]
    return text[i:]


def source_rules(ctx):
    bad = []
    view, mode, keys, strings = _read(ctx, VIEW), _read(ctx, MODE), _read(ctx, KEYS), _read(ctx, STRINGS)
    if 'name="camera_chat"' not in keys:
        bad.append("KEY: camera_chat is not declared in key_commands.xml (T, rebindable)")
    if '"camera_chat"' not in view:
        bad.append("KEY: the F1 card does not list camera_chat")
    if '"camera_chat"' not in mode:
        bad.append("KEY: camera mode does not route camera_chat")
    if "sscamchat::route" not in view or "sscamerachat.h" not in view:
        bad.append("VIEW: key routing must go through sscamchat::route (the tested code)")
    if "ssNewUIChatSendNearby(" not in view or "ssNewUIChatSendIM(" not in view:
        bad.append("KEY: the line must send through ssnewuichatsend.h (ssNewUIChatSendNearby / ssNewUIChatSendIM: RLVa, channels, auto split)")
    if re.search(r"send_chat_from_viewer\s*\(", view) or "LLFloaterIMNearbyChat::sendChatText(" in view or "LLIMModel::sendMessage(" in view:
        bad.append("KEY: no send path of its own (the Chat panel's ssnewuichatsend.h is the one)")
    if "SSNewUIChatFeed" not in view or "chatFeed.pullNearby(" not in view:
        bad.append("VIEW: the stream's lines come from the shared SSNewUIChatFeed (nearby chat through LLNearbyChatLog)")
    m = re.search(r'kCameraRml = R"rml\((.*?)\)rml"', view, flags=re.S)
    rml = m.group(1) if m else ""
    for mark in ("/*@CHAT_RCSS@*/", "@CHAT_ATTRS@", "@CHAT_BODY@"):
        if mark not in rml:
            bad.append("VIEW: camera mode's document lacks the shared line's %s (ssnewuichatfeeddocs.h)" % mark)
    if "SSNewUIChatFeedDocs::withLines(kCameraRml)" not in view or "ssRegisterChatRow<CamChatRow>(m)" not in view:
        bad.append("VIEW: the document puts the shared line in (withLines) and registers the shared rows (ssRegisterChatRow)")
    if 'id="chatlines" class="feed-camera"' not in rml:
        bad.append("VIEW: the lines' column is marked .feed-camera (camera mode's look of the shared line)")
    # TO
    hk = _body(view, "bool SSCameraView::handleKey(")
    for needle in ("sscamchat::Key::Tab", "sscamchat::Key::BackTab", "sscamchat::Key::Backspace", "v.chatToId.notNull()",
                   "sscamchat::Act::Next", "sscamchat::Act::Prev", "sscamchat::Act::Nearby", "chatTargets.next(", "chatTargets.prev("):
        if needle not in hk:
            bad.append("TO: handleKey lacks %s (Tab / Shift+Tab walk the conversations, Esc / Backspace go back to nearby)" % needle)
    # RING (owner, 2026-11-30): Tab walks every open conversation (the Chat panel's ring), not only the ones that
    # wrote while camera mode was open (an IM from before T was unreachable)
    if hk.count("ssNewUIChatRing()") < 1:
        bad.append("RING: Tab / Shift+Tab walk every open conversation (ssNewUIChatRing), not only the ones that wrote in camera mode")
    if "chatFeed.addIM(" not in _body(view, "void chatSend(") or "{{chatTabWord}}" not in rml:
        bad.append("RING: an IM sent from the line shows as yours, and the hints offer Tab while a conversation can be answered")
    if "sschatfeed::lineKey(" not in _read(ctx, HEADER):
        bad.append("TO: sscamchat::route takes Tab / Shift+Tab / Esc from sschatfeed::lineKey (the Chat panel's keys too)")
    if "sschatfeed::sendTo(" not in _body(view, "void chatSend("):
        bad.append("TO: chatSend decides where the line goes through sschatfeed::sendTo (an ended conversation: nothing)")
    cline = re.search(r'<div id="cline"[^\n]*', rml)
    cline = cline.group(0) if cline else ""
    if not re.search(r'<span class="cto" data-if="chatTo != \'\'">\{\{chatTo\}\}</span><div class="ct">', cline):
        bad.append("TO: the \"To:\" chip (.cto, {{chatTo}}) opens the field, before its text")
    if 'BindEventCallback("chatline"' not in view or 'data-event-click="chatline(it_index)"' not in rml:
        bad.append("TO: a click on a line answers its conversation (chatline)")
    # BADGE
    slot = re.search(r'<div id="chatslot"[^>]*>.*?</div></div>', rml, flags=re.S)
    if not slot or not re.search(r'id="chatkey"[^>]*data-if="!chatOpen && chatBadge != \'\'"', slot.group(0)) \
            or '<span class="badge">{{chatBadge}}</span>' not in slot.group(0):
        bad.append("BADGE: the chat key hint with the kit's .badge sits in the line's slot while the line is closed")
    if "sschatfeed::badgeShown(" not in view or "chatUnread.seen()" not in _body(view, "void SSCameraView::openChat("):
        bad.append("BADGE: the badge follows sschatfeed::Unread (badgeShown), opening the line has them seen")
    if "CameraModeUnreadIMs" in view:
        bad.append("BADGE: one count only (the status pill's unread count went with the badge)")
    # ROUTE
    take = _body(view, "bool SSCameraView::takeIM(")
    if "chatFeed.addIM(" not in take or "chatTargets.heard(" not in take or "chatUnread.arrive(" not in take:
        bad.append("ROUTE: takeIM adds the line to the feed, the conversation to Tab's list and the count to the badge")
    if "SSCameraView::takeIM(" not in _read(ctx, IMVIEW):
        bad.append("ROUTE: llimview.cpp gives camera mode the messages to you (SSCameraView::takeIM)")
    # FADE (final review D-I4): the shared line's
    docs = _read(ctx, LINE_DOCS)
    if 'data-class-fade="l.fading"' not in docs or not re.search(r"\.glass \.ln\.fade \{\s*backdrop-filter: none;", docs):
        bad.append("FADE: a fading chat line drops its backdrop blur (.glass .ln.fade), as #bar.away does")
    # CARET (owner, 2026-11-30): the input's text and caret sit on the same centre line as the placeholder: its
    # line-height is the text box's height (the placeholder's), never RmlUi's default (which puts it at the top)
    box = re.search(r"#cline \.ct \{[^}]*height: (\d+)dp", rml)
    ph = re.search(r"#cline \.ph \{[^}]*line-height: (\d+)dp", rml)
    inp = re.search(r"#cline \.ct input\.bare \{[^}]*line-height: (\d+)dp", rml)
    if not (box and ph and inp and box.group(1) == ph.group(1) == inp.group(1)):
        bad.append("CARET: #cline's input needs the text box's line-height (as its placeholder), so the caret is centred")
    for s in ("CameraModeKeyChat", "CameraModeChatPlaceholder", "CameraModeChatSend", "CameraModeChatBack", "CameraModeChatTo",
              "CameraModeChatPlaceholderTo"):
        if 'name="%s"' % s not in strings:
            bad.append("STRINGS: %s is missing" % s)
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: chat line tests not run")
        result.summary = "not run"
        return
    with tempfile.TemporaryDirectory() as tmp:
        for flags, tag in (([], "plain"), (["-ffast-math"], "fast-math")):
            exe = os.path.join(tmp, "test_camera_chat_" + tag)
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview")]
                               + flags + [ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail("%s: %s%s" % (tag, r.stdout, r.stderr))
                return
        # COLOUR: the kit's chatColor, as shipped
        kit = _read(ctx, KIT)
        m = re.search(r"\nstd::string SSNewUIKit::chatColor\(.*?\n\}\n", kit, flags=re.S)
        if not m:
            result.fail("COLOUR: SSNewUIKit::chatColor not found in %s" % KIT)
            return
        with open(os.path.join(tmp, "chatcolour.inc"), "w", encoding="utf-8") as f:
            f.write(m.group(0))
        for flags, tag in (([], "plain"), (["-ffast-math"], "fast-math")):
            exe = os.path.join(tmp, "test_camera_chat_colour_" + tag)
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + tmp]
                               + flags + [ctx.path(COLOUR_TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("COLOUR: compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail("COLOUR %s: %s%s" % (tag, r.stdout, r.stderr))
                return
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "tests pass (plain and fast-math); T / Enter / Esc / H follow decision 9.2"
