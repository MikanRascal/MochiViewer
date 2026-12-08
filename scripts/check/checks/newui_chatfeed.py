"""The chat lines the stream over the world and camera mode's chat line share (#703, decisions 6.4, 6.6 and 9.2;
boards 7a, 7b, 11 and 11b).

Compiles scripts/check/test_newui_chatfeed.cpp with the host C++ compiler (plain and -ffast-math) and runs it:
which nearby lines and messages to you show on each host, how a message to you is tagged (the lock and "IM", a
group's or conference's name, clipped by characters), the unread badge (9+), the conversations a reply can go
to (Tab: newest first, then nearby; Shift+Tab backwards; the same ring from the Chat panel's conversation list,
round without nearby where it is not on hand), the drafts kept per conversation, the chat line's Tab / Shift+Tab
/ Esc (lineKey: a name to complete first, a held key one step, Esc on an empty line back to nearby) and where a
line goes (an ended conversation sends nothing, never nearby).

Source rules:
  ONE      one controller (SSNewUIChatFeed, ssnewuichatfeed.cpp) reads nearby chat (LLNearbyChatLog) and takes
           the messages to you for both hosts, presents every line (names through RLVa: hideSenderName, the
           anonym, avatarPresentationAllowed) and decides through sschatfeed (showsNearby / showsIM / tagOf);
           ssnewuistream.cpp and sscameraview.cpp each hold one and present no line of their own.
  DOC      one line markup and one stylesheet (ssnewuichatfeeddocs.h: kLineBody, kLineRcss) in both documents,
           the host's look a class on its column (.feed-overlay, .feed-camera), never a second copy of the rules.
  SEND     one send path (ssnewuichatsend.cpp): nearby through LLFloaterIMNearbyChat::sendChatText, a
           conversation through LLFloaterIMSession::composeIM / filterSendIM / LLIMModel::sendMessage (RLVa),
           used by the Chat panel and camera mode alike.
  ROUTE    a message to you reaches camera mode where the classic interface would have toasted it (llimview.cpp
           notify_of_message asks SSCameraView::takeIM through sschatfeed::showsIM), before the stream.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-chatfeed"
STAGE = "source"
DESCRIPTION = "the shared chat lines (stream over the world + camera mode): show / tag / unread / reply-target / send rules tested; one controller, one markup, one send path"
GUARDS = "IMs missing from camera mode, a reply that goes to nearby chat when its conversation ended, two copies of the chat line drifting apart."

HEADER = "indra/newview/sschatfeed.h"
TEST = "scripts/check/test_newui_chatfeed.cpp"
FEED = "indra/newview/ssnewuichatfeed.cpp"
FEED_H = "indra/newview/ssnewuichatfeed.h"
DOCS = "indra/newview/ssnewuichatfeeddocs.h"
SEND = "indra/newview/ssnewuichatsend.cpp"
STREAM = "indra/newview/ssnewuistream.cpp"
STREAM_DOCS = "indra/newview/ssnewuistreamdocs.h"
CAMERA = "indra/newview/sscameraview.cpp"
CHAT = "indra/newview/ssnewuichat.cpp"
IMVIEW = "indra/newview/llimview.cpp"
CMAKE = "indra/newview/CMakeLists.txt"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def source_rules(ctx):
    bad = []
    feed, feed_h, docs, send = _read(ctx, FEED), _read(ctx, FEED_H), _read(ctx, DOCS), _read(ctx, SEND)
    stream, stream_docs, camera, chat, imview = (_read(ctx, STREAM), _read(ctx, STREAM_DOCS), _read(ctx, CAMERA),
                                                 _read(ctx, CHAT), _read(ctx, IMVIEW))
    if not feed or not feed_h:
        bad.append("ONE: %s / %s are missing" % (FEED, FEED_H))
        return bad
    if "sschatfeed::LineOf::Panel" not in chat:
        bad.append("ESC: the Chat panel's line keys pass sschatfeed::LineOf::Panel (Esc only lets the field go; owner 2026-11-30)")
    for needle in ("LLNearbyChatLog::instance()", "sschatfeed::showsNearby(", "sschatfeed::tagOf(", "LLViewerChat::hideSenderName(",
                   "SSNewUIPerson::anonym(", "ssnewui::avatarPresentationAllowed(", "presentation.namesFiltered",
                   "LLViewerChat::getChatColor(", "SSNewUIKit::chatColor("):
        if needle not in feed:
            bad.append("ONE: %s lacks %s" % (FEED, needle))
    for host, text in ((STREAM, stream), (CAMERA, camera)):
        if "SSNewUIChatFeed" not in text:
            bad.append("ONE: %s does not hold an SSNewUIChatFeed" % host)
        if "LLViewerChat::getChatColor(" in text or "hideSenderName(" in text:
            bad.append("ONE: %s presents chat lines itself (the feed's present() is the one place)" % host)
    if "sschatfeed::showsIM(" not in camera and "sschatfeed::showsIM(" not in imview:
        bad.append("ROUTE: messages to you reach camera mode through sschatfeed::showsIM")
    notify = imview[imview.find("void notify_of_message("):]
    cam, strm = notify.find("SSCameraView::takeIM("), notify.find("SSNewUIStream::takeIM(")
    if cam < 0 or strm < 0 or cam > strm:
        bad.append("ROUTE: notify_of_message gives camera mode the message (SSCameraView::takeIM) before the stream")
    for needle in ("kLineBody", "kLineRcss", "kLineAttrs", "withLines("):
        if needle not in docs:
            bad.append("DOC: %s lacks %s" % (DOCS, needle))
    for host, text in ((STREAM_DOCS, stream_docs), (CAMERA, camera)):
        for mark in ("/*@CHAT_RCSS@*/", "@CHAT_ATTRS@", "@CHAT_BODY@", "SSNewUIChatFeedDocs::withLines("):
            if mark not in text:
                bad.append("DOC: %s does not put the shared line in (%s)" % (host, mark))
    if re.search(r"\.cln\b", camera):
        bad.append("DOC: camera mode keeps a line style of its own (.cln): the shared .ln with .feed-camera")
    if "feed-camera" not in camera or "feed-overlay" not in stream_docs:
        bad.append("DOC: each host marks its column (.feed-overlay, .feed-camera) for its look")
    if re.search(r"\d+px\b", docs) or re.search(r"#[0-9a-fA-F]{6}", docs):
        bad.append("DOC: %s uses px or a colour literal (dp and the kit's tokens only)" % DOCS)
    if not re.search(r"\.glass \.ln\.fade \{\s*backdrop-filter: none;", docs):
        bad.append("DOC: a fading line drops its backdrop blur (.glass .ln.fade)")
    for needle in ("LLFloaterIMNearbyChat::sendChatText(", "LLFloaterIMSession::composeIM(", "LLFloaterIMSession::filterSendIM(",
                   "LLIMModel::sendMessage(", "canSendText()"):
        if needle not in send:
            bad.append("SEND: %s lacks %s" % (SEND, needle))
    for host, text in ((CHAT, chat), (CAMERA, camera)):
        if "ssNewUIChatSendNearby(" not in text or "ssNewUIChatSendIM(" not in text:
            bad.append("SEND: %s does not send through ssnewuichatsend (ssNewUIChatSendNearby / ssNewUIChatSendIM)" % host)
        if "LLFloaterIMNearbyChat::sendChatText(" in text or (host == CAMERA and "LLIMModel::sendMessage(" in text):
            bad.append("SEND: %s keeps a send path of its own" % host)
    if "sschatfeed::sendTo(" not in camera:
        bad.append("SEND: camera mode decides where its line goes through sschatfeed::sendTo")
    cmake = _read(ctx, CMAKE)
    for f in ("ssnewuichatfeed.cpp", "ssnewuichatsend.cpp"):
        if f not in cmake:
            bad.append("BUILD: %s is not in %s" % (f, CMAKE))
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the chat feed's rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for flags, tag in (([], "plain"), (["-ffast-math"], "fast-math")):
                exe = os.path.join(tmp, "test_newui_chatfeed_" + tag)
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview")]
                                   + flags + [ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail("%s: %s%s" % (tag, r.stdout, r.stderr))
                    return
            tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("rule tests pass (plain and fast-math); " if tested else "") + "one controller, one markup, one send path"
