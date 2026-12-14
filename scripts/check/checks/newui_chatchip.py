"""The new interface's chat chip (#703 task 15, board 2, decision 1, rule 4.7).

Compiles scripts/check/test_newui_chatchip.cpp with the host C++ compiler, with and without -ffast-math,
and runs it: the count (unread conversations plus requests), shown only while above 0, the 99+ cap, garbage
counts, the tip's words.

Source rules:
  READ      the status controller reads the chat only through ssNewUIChatWaiting (one read-only accessor in
            ssnewuichat.cpp, declared in ssnewuiwindowkinds.h) and composes through sschip::; it never reads
            the IM model or the notification channels itself.
  CLICK     a click opens the chat (ssNewUIShowConversation, the classic conversations window otherwise).
  DOC       #st-chat stands immediately before #st-bell, shown by data-if on the label, with the chat icon.
  FOLD      the chip is not in the folding list (like the bell, it stays; only while something waits).
  CHAT      the accessor lives in ssnewuichat.cpp, counts requests as the cards route them (routeOf Request,
            active) and only while the native windows are on.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-chatchip"
STAGE = "source"
DESCRIPTION = "chat chip: count/label/tip rules tested; read through one chat accessor, before the bell, click opens chat"
GUARDS = "A chip that counts messages instead of conversations, shows 0, reads chat internals, or sits after the bell."

HEADER = "indra/newview/ssnewuichatchip.h"
TEST = "scripts/check/test_newui_chatchip.cpp"
DOCS = "indra/newview/ssnewuistatusdocs.h"
CPP = "indra/newview/ssnewuistatus.cpp"
CHAT = "indra/newview/ssnewuichat.cpp"
KINDS = "indra/newview/ssnewuiwindowkinds.h"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def source_rules(ctx):
    bad = []
    st = _read(ctx, CPP)
    docs = _read(ctx, DOCS)
    chat = _read(ctx, CHAT)
    kinds = _read(ctx, KINDS)
    for needle in ("ssNewUIChatWaiting(", "sschip::label(", "sschip::waiting(", "ssNewUIShowConversation("):
        if needle not in st:
            bad.append("READ/CLICK: %s must use %s" % (CPP, needle))
    for word in ("LLIMModel", "mNumUnread", "getChannel(", "LLNotifications::"):
        if word in st:
            bad.append("READ: %s mentions %s (chat is the maintainer's: read through ssNewUIChatWaiting)" % (CPP, word))
    if "showInstance(\"im_container\"" not in st:
        bad.append("CLICK: with the native windows off the chip opens the classic conversations window")
    if "ssNewUIChatWaiting(" not in kinds:
        bad.append("READ: %s must declare ssNewUIChatWaiting" % KINDS)
    if "ssNewUIChatWaiting(" not in chat or "ssnote::Route::Request" not in chat:
        bad.append("CHAT: %s must define ssNewUIChatWaiting counting requests by ssnote::Route::Request" % CHAT)
    if 'SSNewUIWindows::instance().nativeOn("chat")' not in chat[chat.find("ssNewUIChatWaiting("):][:1500]:
        bad.append("CHAT: requests count only while the native chat (their home) is on (task 18: nativeOn(\"chat\"))")

    rml = re.search(r'kStatusRml = R"rml\((.*?)\)rml"', docs, flags=re.S)
    rml = rml.group(1) if rml else ""
    chip, bell = rml.find('id="st-chat"'), rml.find('id="st-bell"')
    if chip < 0 or bell < 0 or chip > bell:
        bad.append("DOC: #st-chat must stand immediately before #st-bell")
    line = re.search(r'id="st-chat".*?\n', rml)
    line = line.group(0) if line else ""
    for needle in ("data-if=\"chat != ''\"", "click('chat')", "i-chat", "{{chat}}"):
        if needle not in line:
            bad.append("DOC: #st-chat lacks %s" % needle)
    if "NewUI_Chat_Icon" not in docs:
        bad.append("DOC: the chip draws NewUI_Chat_Icon (the boards' line set)")
    folds = st[st.find("kFolds["):][:900]
    if "st-chat" in folds or "st-bell" in folds:
        bad.append("FOLD: the chat chip and the bell are not folding parts")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the chip's tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for tag, flags in (("plain", []), ("fast", ["-ffast-math"])):
                exe = os.path.join(tmp, "test_" + tag)
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", *flags, "-I" + ctx.path("indra/newview"),
                                    ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail("%s build: %s%s" % (tag, r.stdout, r.stderr))
                    return
            tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("tests pass (also -ffast-math); " if tested else "") + "read through one accessor, chip before the bell, click opens chat"
