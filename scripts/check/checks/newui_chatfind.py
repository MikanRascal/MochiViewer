"""Find in a conversation: the Chat panel's find bar (#703, owner-approved 2026-11-29).

Compiles scripts/check/test_newui_chatfind.cpp with the host C++ compiler, with and without -ffast-math, and
runs it: case folding, a line's matches (its name, then its text), the "n of N" label, Enter / Shift+Enter
stepping, where the log scrolls to show a match, keeping the current match as the history changes, and the
bounded loading of older messages.

Source rules:
  KEY      Ctrl+F is the chat_search key command (key_commands.xml), its own context so it shares Ctrl+F with
           the Settings window's search; the panel asks SLKeyCommands, and a pointer over the panel takes it.
  WIRE     ssnewuichat.cpp decides through ssnewuichatfind.h (query, lineHits, occurrences, step, label, backFor,
           keep, offerOlder, olderPage) and loads older messages with the log source's loadPage (off the frame).
  DOC      the find bar (field, count, older / newer, close, "Search older messages") sits above the log; matches
           are boxes behind the text (the text stays as it is, so selecting and copying are unchanged), the
           current one stronger, on the kit's tokens.
  ESC      Esc in the find field closes the bar and gives the chat line back (leaveField / focus rules).
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-chatfind"
STAGE = "source"
DESCRIPTION = "Chat panel find bar: folding, matches, count, stepping, scrolling, older messages tested; key, document and wiring"
GUARDS = "Ctrl+F lost to the Settings search, a find that rewrites the log's text, per-frame disk reads for older messages."

HEADER = "indra/newview/ssnewuichatfind.h"
TEST = "scripts/check/test_newui_chatfind.cpp"
CHAT = "indra/newview/ssnewuichat.cpp"
DOCS = "indra/newview/ssnewuiwindowdocs.h"
NEWUI = "indra/newview/ssnewui.cpp"
KEYS = "indra/newview/skins/default/xui/en/key_commands.xml"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def source_rules(ctx):
    bad = []
    keys = _read(ctx, KEYS)
    m = re.search(r'<command\s+name="chat_search"(.*?)/>', keys, re.S)
    if not m or 'shortcut="control|F"' not in m.group(1):
        bad.append("KEY: key_commands.xml lacks chat_search (Ctrl+F)")
    elif 'context="new_ui_chat"' not in m.group(1):
        bad.append("KEY: chat_search must be in its own context (new_ui_chat): it shares Ctrl+F with settings_search")
    chat = _read(ctx, CHAT)
    if 'matches("chat_search"' not in chat:
        bad.append("KEY: %s must ask SLKeyCommands for chat_search" % CHAT)
    if "ssNewUIChatFindUnderPointer(" not in _read(ctx, NEWUI):
        bad.append("KEY: %s must give Ctrl+F to the Chat panel under the pointer (ssNewUIChatFindUnderPointer)" % NEWUI)
    for needle in ("ssfind::query(", "ssfind::lineHits(", "ssfind::occurrences(", "ssfind::step(", "ssfind::label(",
                   "ssfind::backFor(", "ssfind::keep(", "ssfind::offerOlder(", "ssfind::olderPage(", "->loadPage("):
        if needle not in chat:
            bad.append("WIRE: %s lacks %s" % (CHAT, needle))
    find = chat.split("bool onFieldKey(")[1] if "bool onFieldKey(" in chat else ""
    esc = chat.split("bool chatEscape(")[1].split("\n    }\n")[0] if "bool chatEscape(" in chat else ""
    if '"chatFind"' not in find or "chatEscape(sschat::EscField::Find" not in find or "sschat::chatEsc(" not in esc or "closeFind()" not in esc:
        bad.append("ESC: the find field's keys (Enter, Shift+Enter, Esc) must be the chat's (onFieldKey, closeFind; Esc through sschat::chatEsc)")
    close = chat.split("void closeFind(")[1].split("\n    }\n")[0] if "void closeFind(" in chat else ""
    if "ssnewui::leaveField(" not in close or "focusCompose(true)" not in close:
        bad.append("ESC: closeFind must leave the find field (leaveField) and give the chat line the caret (focusCompose)")
    docs = _read(ctx, DOCS)
    a = docs.find("kChatRml")
    doc = docs[a:docs.find(')rml"', a)]
    for needle in ('id="findBar"', 'id="chatFind"', "{{findLabel}}", 'data-event-click="chev(\'findStep\', 1)"',
                   'data-event-click="chev(\'findStep\', 0)"', 'data-event-click="chev(\'closeFind\')"', 'data-event-click="chev(\'findOlder\')"',
                   'data-for="r : m.findr"'):
        if needle not in doc:
            bad.append("DOC: the chat document lacks %s" % needle)
    if not re.search(r"\.msg \.findr \{[^}]*\$selected", docs) or not re.search(r"\.msg \.findr\.cur \{[^}]*\$accent", docs):
        bad.append("DOC: matches are $selected boxes behind the text, the current one with the accent")
    if re.search(r"\d+px\b", doc):
        bad.append("DOC: a pixel size in the chat document (dp follows the UI scale)")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the find rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for extra in ([], ["-ffast-math"]):
                exe = os.path.join(tmp, "test_newui_chatfind")
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", *extra, "-I" + ctx.path("indra/newview"),
                                    ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed %s:\n%s%s" % (" ".join(extra), c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail(" ".join(extra) + "\n" + r.stdout + r.stderr)
                    return
            tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("find tests pass (fast-math too); " if tested else "") + "key, document and wiring"
