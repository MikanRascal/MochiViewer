"""The world menu (#703, decision 14, board 14; rules 1.4, 2.10, 6.2, 6.5, 8.4):
indra/newview/ssnewuiworldrows.h.

Compiles scripts/check/test_newui_worldmenu.cpp with the host C++ compiler (plain and -ffast-math) and
runs it: one menu per kind of thing right-clicked (another person, their attachment, an object, yourself,
something you wear, land); the person menu with Zoom in and the world's rows under More; at most nine
rows at the top, the least likely moving to More; what cannot apply absent, what is off greyed with its
reason; harm last, what destroys red; classic entries no table names kept under More.

Source rules:
  ROUTE    the controller (ssnewuiworldmenu.cpp) takes its rows from ssworld::menu, reads the classic
           menu's own callbacks (buildDrawLabel) and runs a row by the classic entry's own commit
           (onCommit, after ssnewuiMenuItemAvailable asks it again); a person's rows by SSNewUIPerson::run.
  OWN      no action is reimplemented: the controller calls no LLAvatarActions / SLAvatarActions /
           handle_* function itself.
  HOOK     LLToolPie::handleRightClickPick asks SSNewUIWorldMenu::open for each of the six classic menus
           (land, self, avatar, someone's attachment, your attachment, object) in the branch that is not
           the pie, and shows the classic menu when it says no.
  PIE      open() refuses while UsePieMenu is on (pie users keep the classic pie).
  INPUT    ssnewui.cpp starts, stops, reloads and syncs it, hit-tests its document, closes it on a press
           elsewhere and gives it Esc; it never takes the keyboard.
  KIT      the document uses the kit's tokens (no colour literals), the bad colour from the row, and a
           greyed row's reason as its tooltip (rule 6.2).
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-worldmenu"
STAGE = "source"
DESCRIPTION = "world menu: rows per kind, nine at the top, absent / greyed / red, classic actions; hook and input"
GUARDS = ("A world menu row that reimplements a classic action, a pie user losing the pie, harm not last, more "
          "than nine rows at the top, a classic entry dropped, or the menu taking the keyboard.")

HEADER = "indra/newview/ssnewuiworldrows.h"
TEST = "scripts/check/test_newui_worldmenu.cpp"
CONTROLLER = "indra/newview/ssnewuiworldmenu.cpp"
DOCS = "indra/newview/ssnewuiworldmenudocs.h"
INPUT = "indra/newview/ssnewui.cpp"
PIE = "indra/newview/lltoolpie.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


def _body(code, signature):
    at = code.find(signature)
    start = code.find("{", at) if at >= 0 else -1
    depth = 0
    for i in range(max(start, 0), len(code)):
        depth += code[i] == "{"
        depth -= code[i] == "}"
        if start >= 0 and depth == 0 and i > start:
            return code[start:i + 1]
    return ""


def source_rules(ctx):
    bad = []
    c = _code(_read(ctx, CONTROLLER))
    if not c:
        return ["ROUTE: %s is missing" % CONTROLLER]
    for need, why in (('#include "ssnewuiworldrows.h"', "the rules"), ("ssworld::menu(", "its rows"),
                      ("buildDrawLabel()", "the classic callbacks"), ("onCommit()", "the classic action"),
                      ("ssnewuiMenuItemAvailable<LLMenuGL>(", "the classic enable rule asked again"),
                      ("SSNewUIPerson::run(", "the person menu's actions"), ("SSNewUIPerson::facts(", "the person menu's facts")):
        if need not in c and need not in _read(ctx, "indra/newview/ssnewuiworldmenu.h"):
            bad.append("ROUTE: %s must use %s (%s)" % (CONTROLLER, need, why))
    # DEFER: a picked row runs at the next sync, never inside the click (performing it clears the rows, and
    # an action that opens a window updated the context mid-dispatch: the clicked row's event expression was
    # freed under Rml::DataExpression::Run, which spun -- a profile from the world menu hung the viewer).
    pick = _body(c, "void pick(")
    if "perform(" in pick or "s->pending.push_back(" not in pick or "picked.swap(s->pending)" not in c:
        bad.append("DEFER: pick() must queue the row (s->pending) and sync() perform it, never perform inside the click")
    for own in re.findall(r"\b(LLAvatarActions::\w+|SLAvatarActions::\w+|handle_\w+)\s*\(", c):
        bad.append("OWN: %s calls %s itself; run the classic entry (or SSNewUIPerson::run)" % (CONTROLLER, own))
    if '"UsePieMenu"' not in _body(c, "bool SSNewUIWorldMenu::open("):
        bad.append("PIE: SSNewUIWorldMenu::open must refuse while UsePieMenu is on")
    if re.search(r"\bFocus\s*\(|setKeyboardFocus\s*\(", c):
        bad.append("FOCUS: %s must not focus an element or take the keyboard" % CONTROLLER)
    for show in re.findall(r"->Show\(([^)]*)\)", c):
        if "FocusFlag::None" not in show:
            bad.append("FOCUS: %s shows a document with focus (Show(%s))" % (CONTROLLER, show))
    pie = _code(_read(ctx, PIE))
    pick = _body(pie, "bool LLToolPie::handleRightClickPick()")
    for kind, menu in (("Land", "gMenuLand"), ("Self", "gMenuAvatarSelf"), ("Person", "gMenuAvatarOther"),
                       ("PersonAttachment", "gMenuAttachmentOther"), ("OwnAttachment", "gMenuAttachmentSelf"),
                       ("Object", "gMenuObject")):
        if not re.search(r"!SSNewUIWorldMenu::instance\(\)\.open\(ssworld::Kind::%s,\s*%s\b" % (kind, menu), pick):
            bad.append("HOOK: handleRightClickPick must ask SSNewUIWorldMenu::open(ssworld::Kind::%s, %s, ...) first" % (kind, menu))
        if "%s->show(x, y)" % menu not in pick:
            bad.append("HOOK: handleRightClickPick must still show %s when the kit menu says no" % menu)
    inp = _code(_read(ctx, INPUT))
    for need, why in (("SSNewUIWorldMenu::instance().start(", "start it"), ("SSNewUIWorldMenu::instance().stop(", "stop it"),
                      ("SSNewUIWorldMenu::instance().reload(", "reload it"), ("SSNewUIWorldMenu::instance().sync(", "sync it"),
                      ("SSNewUIWorldMenu::instance().handleKey(", "give it Esc"),
                      ("SSNewUIWorldMenu::instance().ownsDocument(", "hit-test its document")):
        if need not in inp:
            bad.append("INPUT: %s must %s (%s)" % (INPUT, why, need))
    if "world.close()" not in _body(inp, "void closePersonUnless("):
        bad.append("INPUT: a press elsewhere must close the world menu (closePersonUnless)")
    docs = _read(ctx, DOCS)
    if "kWorldMenuRml" not in docs:
        bad.append("KIT: %s has no kWorldMenuRml" % DOCS)
    else:
        if re.search(r"#[0-9a-fA-F]{6}\b", docs):
            bad.append("KIT: %s uses a colour literal; use the kit's tokens" % DOCS)
        for need, why in (('data-class-bad="r.bad"', "what destroys in the bad colour"), ('data-attr-title="r.tip"', "a greyed row's reason"),
                          ('data-if="r.sep"', "the lines between groups"), ('data-if="lv.cap"', "the first line naming what was clicked")):
            if need not in docs:
                bad.append("KIT: %s must draw %s (%s)" % (DOCS, why, need))
        bad += title_rules(ctx, docs)
    bad += selection_rules(ctx, c)
    return bad


def selection_rules(ctx, c):
    """In-game regression (2026-11-29): a right-click on an object lost its selection and Edit. The classic
    menu holder drops its selection handles on any hideMenus() (its right-button release away from a menu it
    did not show), and LLViewerWindow deselects a selection nobody holds; and Edit, Take, Delete ... are
    enabled only once the selection's properties arrive, after the menu opened."""
    bad = []
    state = _body(c, "struct State")
    if "LLObjectSelectionHandle" not in state or "LLParcelSelectionHandle" not in state:
        bad.append("HOLD: the world menu holds the object and parcel selections itself while it is open (LLObjectSelectionHandle, "
                   "LLParcelSelectionHandle in State), not only through gMenuHolder")
    op = _body(c, "bool SSNewUIWorldMenu::open(")
    if "LLSelectMgr::getInstance()->getSelection()" not in op or "getParcelSelection()" not in op:
        bad.append("HOLD: open() takes the live object selection and the picked parcel's selection")
    ca = _body(c, "void closeAll(State* s")
    if not re.search(r"heldObjects\s*=\s*nullptr", ca) or not re.search(r"heldParcel\s*=\s*nullptr", ca):
        bad.append("HOLD: closing the menu lets the selections go (as hiding a classic menu does)")
    pf = _body(c, "void perform(State* s, Row row)")
    if "LLObjectSelectionHandle keep" not in pf:
        bad.append("HOLD: a row's action runs with the selection still held (released after it)")
    if "mUpdateSignal.connect(" not in c or "refreshRows(" not in _body(c, "bool SSNewUIWorldMenu::sync()"):
        bad.append("LIVE: the rows are read again while open when the selection's properties arrive (LLSelectMgr mUpdateSignal), "
                   "as a shown classic menu is")
    sel = _code(_read(ctx, "indra/newview/llselectmgr.cpp"))
    if "SSNewUIWorldMenu::instance().isOpen()" not in _body(sel, "void LLSelectMgr::deselectAllIfTooFar()"):
        bad.append("HOLD: deselectAllIfTooFar keeps the selection while the world menu is open, as while gMenuObject shows")
    return bad


def title_rules(ctx, docs):
    """Owner, 2026-11-28: the first line reads as a label, not a row (small, muted, not clickable,
    tighter than a row, a line under it before the first row)."""
    bad = []
    rule = re.search(r"\.wmenu \.wcap \{([^}]*)\}", docs)
    css = rule.group(1) if rule else ""
    for need, why in (("font-size: $fontCaption", "the caption size"), ("color: $muted", "muted"),
                      ("pointer-events: none", "not clickable, no hover"), ("padding: 0 10dp 6dp", "no space of its own above (the menu's 6 dp), 6 dp to its line")):
        if need not in css:
            bad.append("TITLE: .wmenu .wcap must have %s (%s)" % (need, why))
    if "$rowH" in css or "cursor: pointer" in css:
        bad.append("TITLE: the first line is not a row (no row height, no pointer)")
    name = re.search(r"\.wmenu \.wcap \.n \{([^}]*)\}", docs)
    if not name or "$text" in name.group(1) or "$fontBody" in name.group(1) or "font-size: $fontCaption" not in name.group(1):
        bad.append("TITLE: the name in the first line is muted at the caption size, board 14's .mcap (font-size: $fontCaption; rule 5.1)")
    if not re.search(r'data-if="lv\.cap"[^>]*>.*?</div>\s*<div class="wcaphr" data-if="lv\.cap"></div>', docs, flags=re.S):
        bad.append("TITLE: a 1 dp line (.wcaphr) under the first line, before the first row")
    hr = re.search(r"\.wmenu \.wcaphr \{([^}]*)\}", docs)
    if not hr or "height: 1dp" not in hr.group(1) or "$border" not in hr.group(1) or "margin: 0 0 4dp" not in hr.group(1):
        bad.append("TITLE: .wcaphr is 1 dp in $border across the menu's inside, the first row 4 dp under it (margin: 0 0 4dp)")
    rows = _read(ctx, HEADER)
    if "kCaptionDp = 25.f" not in rows:
        bad.append("TITLE: ssworld::kCaptionDp must be the first line's height with its line (14 + 6 + 1 + 4 = 25 dp)")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: world menu tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for flags in ([], ["-ffast-math"]):
                exe = os.path.join(tmp, "test_newui_worldmenu" + ("_fm" if flags else ""))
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
        result.summary = ("tests pass (plain and fast-math), " if tested else "") + "rows through ssworld, classic actions, hooked in LLToolPie"
