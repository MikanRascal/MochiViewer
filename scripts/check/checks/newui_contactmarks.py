"""Contacts and permissions (#703, decision 21 A, board 21): indra/newview/ssnewuicontactmarks.h.

Compiles scripts/check/test_newui_contactmarks.cpp (plain and -ffast-math) and runs it: a friend's row
marks what they let you do (a pin, a pencil), packed at the right, none for a stranger, a group or a name
RLVa hides; the person card on a half-second rest, closed after a grace off the row and the card, kept by a
click, never while a button is held.

Source rules:
  ROUTE   the chat controller (ssnewuichat.cpp) takes the marks from sscontact::marks, reads what a friend
          grants you (isRightGrantedFrom GRANT_MAP_LOCATION / GRANT_MODIFY_OBJECTS), and opens the person
          card through SSNewUIPerson::openCard on a rest (sscontact::Rest); a press inside the card pins it. A click on
          the row opens the conversation.
  LIVE    the marks follow a friend's rights through an LLFriendObserver (not a per-frame read).
  ICONS   the pin is the set's Place, the pencil the set's EditObjects (in the icon table and on disk).
  DOCS    a friend's row carries the marks with their words on pointing, at the right of the row, and the
          person id the rest reads; a click on the row and its Message button open the conversation.
  FOCUS   nothing here takes the keyboard (the card's document is never focused).
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-contactmarks"
STAGE = "source"
DESCRIPTION = "Contacts marks (what a friend lets you do) and the person card on a rest; routed, live, icons"
GUARDS = "A mark that shows what you let them (not what they let you), a card that opens on a crossing, or marks read per frame."

HEADER = "indra/newview/ssnewuicontactmarks.h"
TEST = "scripts/check/test_newui_contactmarks.cpp"
CHAT = "indra/newview/ssnewuichat.cpp"
DOCS = "indra/newview/ssnewuiwindowdocs.h"
ICONS = "scripts/ui/newui_board_icons.py"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


def source_rules(ctx):
    bad = []
    c = _code(_read(ctx, CHAT))
    for need, why in (('#include "ssnewuicontactmarks.h"', "the rules"), ("sscontact::marks(", "the marks"),
                      ("sscontact::markTips(", "their words"), ("sscontact::Rest", "the rest"),
                      ("isRightGrantedFrom(LLRelationship::GRANT_MAP_LOCATION)", "they let you find them"),
                      ("isRightGrantedFrom(LLRelationship::GRANT_MODIFY_OBJECTS)", "they let you edit their objects"),
                      ("SSNewUIPerson::instance().openCard(", "the person card"), ("mRest.pin(mRest.shown)", "a press inside the card keeps it"),
                      ("getLeftMouseDown()", "no card while a button is held")):
        if need not in c:
            bad.append("ROUTE: %s must use %s (%s)" % (CHAT, need, why))
    if "isRightGrantedTo(" in c and "sscontact" in c and re.search(r"isRightGrantedTo\([^)]*GRANT_(MAP_LOCATION|MODIFY_OBJECTS)", c):
        bad.append("ROUTE: the marks are what a friend lets you do (isRightGrantedFrom), not what you let them")
    if not re.search(r"public\s+LLFriendObserver", c) or "addObserver(" not in c or "removeObserver(" not in c:
        bad.append("LIVE: the marks follow a friend's rights through an LLFriendObserver (added and removed)")
    icons = _read(ctx, ICONS)
    if '"EditObjects"' not in icons:
        bad.append("ICONS: %s has no EditObjects (the pencil)" % ICONS)
    for f in ("indra/newview/skins/default/textures/phosphor/newui-edit-objects.svg",
              "indra/newview/skins/default/textures/icons/NewUI_EditObjects_Icon.png"):
        if not os.path.exists(ctx.path(f)):
            bad.append("ICONS: %s is missing (scripts/ui/newui_board_icons.py makes it)" % f)
    if "NewUI_EditObjects_Icon" not in _read(ctx, "indra/newview/skins/default/textures/textures.xml"):
        bad.append("ICONS: textures.xml has no NewUI_EditObjects_Icon")
    d = _read(ctx, DOCS)
    for need, why in (('data-attr-rest-person="k.person"', "the rest's person on a friend's row"),
                      ('data-attr-title="k.mapTip"', "the pin's words"), ('data-attr-title="k.editTip"', "the pencil's words"),
                      ("NewUI_Place_Icon", "the pin"), ("NewUI_EditObjects_Icon", "the pencil"),
                      ('data-event-click="chev(\'contactOpen\', it_index)"', "a click on the row opens the conversation (Contacts' first action)"),
                      ("chev('contactMessage', it_index)", "the Message button opens the conversation")):
        if need not in d:
            bad.append("DOCS: %s must have %s (%s)" % (DOCS, need, why))
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: contact marks tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for flags in ([], ["-ffast-math"]):
                exe = os.path.join(tmp, "test_newui_contactmarks" + ("_fm" if flags else ""))
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror"] + flags + ["-I" + ctx.path("indra/newview"),
                                    ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed%s:\n" % (" (fast-math)" if flags else "") + c.stdout + c.stderr)
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail(("fast-math: " if flags else "") + r.stdout + r.stderr)
                    return
            tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("tests pass (plain and fast-math), " if tested else "") + "marks and rest routed, live, icons drawn"
