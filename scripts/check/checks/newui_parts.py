"""The window parts (#703, decision 26 and board 26): one set of parts for every kit window.

Compiles scripts/check/test_newui_parts.cpp with the host C++ compiler and runs it: where a window's context menu opens
(inside the body, flipped up at the bottom), how many list rows fit, the Esc ladder (rule 2.7: menu, then the typed
search, then the field, then the window lets go; a question answers first), and a window question's keys (Enter the
default after 0.5 s and never a destructive answer, Esc the safe one).
"""
import os
import re

from checks import _newui
import shutil
import subprocess
import tempfile

NAME = "newui-parts"
STAGE = "source"
DESCRIPTION = "window parts: menu placement, list rows, the Esc ladder, a window question's keys (decision 26)"
GUARDS = "A menu opened off a window's edge, a list measured three ways, Esc skipping a level, Enter on a destructive answer."

RULES = "indra/newview/ssnewuiparts.h"
KIT = "indra/newview/ssnewuikitstyle.cpp"
WINDOW = "indra/newview/ssnewuiwindow.cpp"
WINDOW_H = "indra/newview/ssnewuiwindow.h"
PEOPLE = "indra/newview/ssnewuipeople.cpp"
PEOPLE_LIST = "indra/newview/ssnewuipeoplelist.h"
DOCS = "indra/newview/ssnewuiwindowdocs.h"
PREVIEW_DOCS = "indra/newview/ssnewuipreviewdocs.h"
PREVIEWS = "indra/newview/ssnewuipreviews.cpp"
TEST = "scripts/check/test_newui_parts.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _rules(css, selector):
    """The declarations of every rule whose selector list names `selector` exactly, joined."""
    out = []
    for m in re.finditer(r"([^{}]+)\{([^{}]*)\}", css):
        sels = [s.strip() for s in re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S).split(",")]
        if selector in sels:
            out.append(m.group(2))
    return " ".join(out)


def kit_rules(ctx):
    bad = []
    kit = _read(ctx, KIT)
    start = kit.find('const char* kKit = R"rcss(')
    css = kit[start:kit.find(')rcss"', start)] if start >= 0 else ""
    def need(selector, *decls):
        body = _rules(css, selector)
        if not body:
            bad.append("KIT: the kit has no %s rule (decision 26)" % selector)
            return ""
        for d in decls:
            if d not in body:
                bad.append("KIT: %s lacks '%s' (decision 26)" % (selector, d))
        return body
    need(".nbtn", "padding: 0 12dp", "min-width: 64dp")
    b = need(".nbtn.bad", "color: $bad")
    if "$accent" in b:
        bad.append("KIT: .nbtn.bad is never filled (an answer that destroys is plain, decision 26)")
    need(".wfoot", "padding: 16dp", "border-top: 1dp $border", "gap: 8dp")
    need(".wfoot .info", "$fontCaption", "$muted")
    b = need(".wfoot .tlabel", "$fontBody")
    if "$fontCaption" in b:
        bad.append("KIT: a footer switch's label is body text, never a caption (decision 26)")
    need(".wsearch", "display: flex")
    need(".wsearch .sico", "NewUI_Search_Icon")
    need(".wsearch .fclr")
    need(".wmenu", "width: 190dp")
    need(".wdlg", "$scrim")
    need(".wdlg .card", "padding: 16dp")
    need(".vrow.sec", "$fontCaption")
    need(".wfoot .btn.off", "opacity")
    return bad


def _function(text, signature):
    start = text.find(signature)
    if start < 0:
        return ""
    opening = text.find("{", start)
    depth, end = 1, opening + 1
    while depth and end < len(text):
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[start:end]


def dialog_rules(ctx):
    bad = []
    win, win_h = _read(ctx, WINDOW), _read(ctx, WINDOW_H)
    for needle in ("void ask(ssparts::Question", "bool asking() const"):
        if needle not in win_h:
            bad.append("DIALOG: SSNewUIWindow lacks %s (a question asked in the window, decision 26)" % needle)
    load = _function(win, "bool loadDocument(")
    if "ssparts::withWindowParts(" not in load:
        bad.append("DIALOG: loadDocument puts the question's card (wdlg) in every window's document")
    key = _function(win, "bool SSNewUIWindows::handleKey(")
    at = key.find("ssparts::dialogKey(")
    if at < 0:
        bad.append("DIALOG: handleKey answers a window's question through ssparts::dialogKey")
    else:
        for later in ("onFieldKey(", "->onKey("):
            if 0 <= key.find(later) < at:
                bad.append("DIALOG: handleKey gives a question its keys before the window's %s" % later)
    close = _function(win, "void SSNewUIWindows::close(")
    a, b = close.find("closeAll()"), close.find("onClosed()")
    if a < 0 or (b >= 0 and a > b):
        bad.append("DIALOG: close answers a window's waiting questions (closeAll) before onClosed (Review Focus 1)")
    if "closeAll()" in _function(win, "void SSNewUIWindows::reload("):
        bad.append("DIALOG: a theme reload keeps a window's question (it is not answered)")
    if "asking()" not in _function(win, "bool SSNewUIWindows::mouseDown("):
        bad.append("DIALOG: mouseDown holds a window's pointer while it asks (presses outside the card go nowhere)")
    return bad


def menu_rules(ctx):
    bad = []
    win, win_h = _read(ctx, WINDOW), _read(ctx, WINDOW_H)
    for needle in ("void showMenu(std::vector<ssparts::MenuRow>", "void closeMenu()", "bool menuOpen() const"):
        if needle not in win_h:
            bad.append("MENU: SSNewUIWindow lacks %s (one context menu for windows, decision 26)" % needle)
    key = _function(win, "bool SSNewUIWindows::handleKey(")
    if "ssparts::escStep(" not in key or "closeMenu()" not in key:
        bad.append("MENU: handleKey takes Esc through ssparts::escStep and closes an open menu first (rule 2.7)")
    if "ssparts::menuStep(" not in key:
        bad.append("MENU: handleKey moves through an open menu's rows with Up / Down (ssparts::menuStep)")
    if "closeMenu()" not in _function(win, "void setActive("):
        bad.append("MENU: a window that lets go closes its menu (setActive)")
    if "closeMenu()" not in _function(win, "void SSNewUIWindows::close("):
        bad.append("MENU: a window that closes closes its menu")
    if "menuOpen()" not in _function(win, "bool SSNewUIWindows::mouseDown("):
        bad.append("MENU: a press outside an open menu closes it (mouseDown)")
    # stage 2: submenus, a menu's own width, opened by the keys, a row that runs itself
    if "float widthDp = ssparts::kMenuWidthDp, bool byKeys = false" not in win_h:
        bad.append("MENU: showMenu takes a menu's width and whether the keys opened it (stage 2)")
    menu_keys = key[key.find("an open context menu takes"):]
    menu_keys = menu_keys[:menu_keys.find("Esc backs out one level")]
    if "ssparts::keyedHot(" not in menu_keys:
        bad.append("MENU: Enter / Right / Left act only on a row the keys chose (ssparts::keyedHot); a field keeps them otherwise (final review I2)")
    ui = _read(ctx, "indra/newview/ssnewui.cpp")
    text = ui[ui.find("bool handleUnicodeCharHere("):] if "bool handleUnicodeCharHere(" in ui else ""
    if "closeMenu()" not in text[:4000]:
        bad.append("MENU: typing into a window's field closes its menu (as the viewer's own menu did; final review I2)")
    show = _function(win, "void SSNewUIWindow::showMenu(")
    if "ssparts::MenuBounds" not in show or "GetDimensions()" not in show:
        bad.append("MENU: a window's menu has the screen for room (ssparts::MenuBounds from the context's dimensions), not only its window (the owner, 2026-11-30)")
    if "mMenuTop" in win or "mMenuTop" in win_h:
        bad.append("MENU: submenus keep to the bounds the menu opened in (MenuView::bounds), not a window top of their own")
    pick = _function(win, "void SSNewUIWindow::pickMenu(")
    if ".run" not in pick or "branch" not in pick:
        bad.append("MENU: picking a row runs its own action (run) and a branch opens its submenu (stage 2)")
    for fn in ("ssparts::menuOpenSub(", "ssparts::menuCloseSub("):
        if fn not in key:
            bad.append("MENU: handleKey opens and closes submenus by the keys (%s)" % fn)
    if "case ssparts::Esc::ClosePopover" not in key or "closePopover()" not in key or "popoverOpen()" not in key:
        bad.append("MENU: Esc closes a window's own popover (popoverOpen / closePopover) after its menu, before a field's text")
    if "virtual bool popoverOpen() const" not in win_h or "virtual void closePopover()" not in win_h:
        bad.append("MENU: SSNewUIWindow declares popoverOpen / closePopover (a window's own popover on the Esc ladder)")
    esc = key[key.find("case ssparts::Esc::CloseMenu"):]
    esc = esc[:esc.find("case ssparts::Esc::ClearField")]
    if "backOutMenu()" not in esc or "ssparts::menuCloseSub(" not in _function(win, "void SSNewUIWindow::backOutMenu("):
        bad.append("MENU: Esc closes the deepest submenu first, one level at a time (rule 2.7, backOutMenu)")
    kit = _read(ctx, KIT)
    tpl = kit[kit.find('{ "<wmenu/>"'):]
    tpl = tpl[:tpl.find("},")]
    for need in ("wmenuLevels", "l.w", "l.h", "wmenuhover("):
        if need not in tpl:
            bad.append("MENU: the <wmenu/> template draws every level at its place, width and height (%s)" % need)
    return bad


def minor_rules(ctx):
    """Stage 2's deferred minors (M1-M9), fixed."""
    bad = []
    win, win_h, ui = _read(ctx, WINDOW), _read(ctx, WINDOW_H), _read(ctx, "indra/newview/ssnewui.cpp")
    esc = ui[ui.find("A window's text field the window focused itself"):]
    esc = esc[:esc.find("if (gFocusMgr.getKeyboardFocus())")]
    if "backOutMenu()" not in esc or "clearSearchField(" not in esc or "backOutMenu()" not in _function(win, "bool SSNewUIWindows::handleKey("):
        bad.append("M1: Esc with a caret-only field closes one menu level at a time and empties a typed search, as the main ladder")
    if "closeMenu()" not in _function(win, "void SSNewUIWindows::reload(") or "closeMenu()" not in _function(win, "void foldPanel("):
        bad.append("M2: a theme reload and a fold close the window's menu")
    key = _function(win, "bool SSNewUIWindows::handleKey(")
    blk = key[key.find("an open context menu takes"):]
    if "showingNow(w)" not in blk[:blk.find("Esc backs out one level")]:
        bad.append("M2: the menu's keys only while its window shows (showingNow)")
    if "syncMenuScroll(" not in _function(win, "void SSNewUIWindow::hoverMenu(") or "syncMenuScroll(" not in blk:
        bad.append("M3: a submenu opens where its branch row shows (the level's scroll read first, syncMenuScroll)")
    if "ssparts::roomOn(" not in _function(win, "void SSNewUIWindow::showMenu("):
        bad.append("M4: a menu's room is the windows' screen less the bars kept clear (ssparts::roomOn)")
    docs = _read(ctx, DOCS)
    inv = docs[docs.find("kInventoryRml"):]
    inv = inv[:inv.find(')rml";')]
    if not re.search(r'class="btn wmenukeep"[^>]*data-event-click="inev\(\'more\'\)"', inv):
        bad.append("M5: Inventory's footer More toggles its menu (.wmenukeep)")
    ed = docs[docs.find("kOutfitEditorRml"):]
    ed = ed[:ed.find(')rml";')]
    if ed.count("btn mbtn wmenukeep") < 3:
        bad.append("M5: Edit outfit's section More buttons toggle their menu (.wmenukeep)")
    invc = _read(ctx, "indra/newview/ssnewuiinventory.cpp")
    opener = invc[invc.find("void openMenu(const Rml::Event* event)"):]
    opener = opener[:opener.find("\n    }\n")]
    if "menuOpen()" not in _newui.handler(_newui.window(ctx, "indra/newview/ssnewuiinventory.cpp", "InventoryWindow"), "more") or "mV.scroll.reveal(" not in opener:
        bad.append("M5/M6: Inventory's More toggles its menu, and a keyboard menu first brings the selected row into view")
    menus = _read(ctx, "indra/newview/ssnewuimenus.cpp") + _read(ctx, "indra/newview/ssnewuimenus.h")
    if "closeIfMenu" in menus or "An item's menu (Inventory, Chat) is not modal" in ui:
        bad.append("M7: SSNewUIMenus::closeIfMenu (no callers) is gone")
    if "opens inside the body" in _read(ctx, RULES):
        bad.append("M7: ssnewuiparts.h's header says where a menu opens now (the screen)")
    if "depth >= 2" in menus:
        bad.append("M8: classicRows drills as deep as the classic menu (a guard only against a loop)")
    if "mMenuByKeys" in _read(ctx, "indra/newview/ssnewuioutfits.cpp"):
        bad.append("M9: Outfits passes whether the keys opened a menu as a value (menuPlace's result), not a member")
    return bad


def search_rules(ctx):
    """Stage 2: the framework owns a search field's clear button (.wsearch .fclr)."""
    bad = []
    win = _read(ctx, WINDOW)
    down = _function(win, "bool SSNewUIWindows::mouseDown(")
    if '"fclr"' not in down or "clearSearch(" not in down:
        bad.append("SEARCH: mouseDown empties a search field when its clear button is pressed (clearSearch)")
    key = _function(win, "bool SSNewUIWindows::handleKey(")
    if "clearSearch(" not in key:
        bad.append("SEARCH: the Esc ladder's ClearField and the clear button share clearSearch")
    for rel in (PEOPLE, "indra/newview/ssnewuioutfits.cpp", "indra/newview/ssnewuiinventory.cpp", "indra/newview/ssnewuichat.cpp"):
        if '"clearFilter"' in _read(ctx, rel):
            bad.append("SEARCH: %s binds its own clearFilter; the framework's clear button is the one" % rel)
    docs = _read(ctx, DOCS)
    start = docs.find("kPeopleRml")
    doc = docs[start:docs.find(')rml";', start)] if start >= 0 else ""
    if "clearFilter()" in doc:
        bad.append("SEARCH: People's clear button calls no event of its own")
    return bad


def people_rules(ctx):
    bad = []
    docs, people, plist = _read(ctx, DOCS), _read(ctx, PEOPLE), _read(ctx, PEOPLE_LIST)
    start = docs.find("kPeopleRml")
    doc = docs[start:docs.find(')rml";', start)] if start >= 0 else ""
    for own in (".sico {", ".vrow.sec {", '<div id="menu"', "#menu {"):
        if own in doc:
            bad.append("PEOPLE: People's document keeps its own %s; the kit's part is the one (decision 26)" % own)
    if 'class="field wsearch"' not in doc or "filter != ''" not in doc or 'class="fclr"' not in doc:
        bad.append("PEOPLE: People's search is the kit's search field (.wsearch) with its clear button")
    if "ssnewuiPlaceMenu(" in people or "showMenu(" not in people:
        bad.append("PEOPLE: People's menu is the window's context menu (showMenu), not its own")
    for fn in ("inline int fitFrom(", "inline int lastFirst(", "inline int revealFirst("):
        if "ssparts::" not in _function(plist, fn):
            bad.append("PEOPLE: sspeople's %s measures through the shared list measure (ssparts)" % fn.split()[-1])
    return bad


def gesture_rules(ctx):
    bad = []
    docs, prev, kit = _read(ctx, PREVIEW_DOCS), _read(ctx, PREVIEWS), _read(ctx, KIT)
    start = docs.find("kGestureRml")
    doc = docs[start:docs.find(')rml";', start)] if start >= 0 else ""
    foot = doc[doc.find('<div class="wfoot">'):] if '<div class="wfoot">' in doc else ""
    foot = foot[:foot.find("<wgrip/>")]
    if not foot:
        bad.append("GESTURE: the gesture window's footer is the kit's (.wfoot)")
    else:
        if "gfb" in foot or "gactl" in foot or 'class="tlabel"' not in foot:
            bad.append("GESTURE: its footer's buttons are the kit's action buttons and the switch's label .tlabel")
        a, b = foot.find('id="gpreview"'), foot.find('id="gsave"')
        if a < 0 or b < 0 or a > b or 'class="nbtn accent' not in foot[b - 40:b + 60]:
            bad.append("GESTURE: Save is the filled button, last in the footer, after Preview")
    if 'id="gmenu"' in doc or "addOn || ctxOn" in doc:
        bad.append("GESTURE: its menus are the window's context menu (showMenu), not its own #gmenu")
    if '"SaveChanges"' in prev or "ask(" not in prev:
        bad.append("GESTURE: unsaved changes are asked in the window (ask), not by the classic SaveChanges dialog")
    if ".gfoot {" in kit or ".gfb {" in kit:
        bad.append("GESTURE: the kit drops .gfoot and .gfb (the footer and action button are the parts')")
    return bad


def image_rules(ctx):
    """Stage 2: the image preview's footer is the shared one."""
    bad = []
    docs = _read(ctx, "indra/newview/ssnewuiimagepreviewdocs.h")
    foot = docs[docs.find('<div class="wfoot">'):] if '<div class="wfoot">' in docs else ""
    foot = foot[:foot.find("<wgrip/>")]
    if not foot:
        bad.append("IMAGE: the image preview's footer is the kit's (.wfoot)")
    else:
        if 'class="info"' not in foot:
            bad.append("IMAGE: the image's size and type are the footer's info caption (.info)")
        a, b = foot.find('id="ipsave"'), foot.find('id="ipopen"')
        if a < 0 or b < 0 or a > b or 'class="nbtn accent"' not in foot[b - 10:b + 60] or 'class="nbtn"' not in foot[a - 10:a + 40]:
            bad.append("IMAGE: Save is a plain .nbtn and Open in browser the filled one, last")
    for own in (".ipfoot", ".ipinfo", ".nbtn.off"):
        if own in docs:
            bad.append("IMAGE: the image preview keeps its own %s rule; the kit's part is the one" % own)
    return bad


def review_rules(ctx):
    """The final review of stage 1 (I1-I4, M1, M6, M8)."""
    bad = []
    win, ui, kit = _read(ctx, WINDOW), _read(ctx, "indra/newview/ssnewui.cpp"), _read(ctx, KIT)
    ask = _function(win, "void SSNewUIWindow::ask(")
    if "bringToView(" not in ask:
        bad.append("REVIEW I1: ask brings a folded, collapsed or hidden-tab window into view (it never asks unseen)")
    if ".window.min .wdlg" not in kit:
        bad.append("REVIEW I1: a folded window hides its question's card and menu (.window.min .wdlg, .wmenu)")
    if "dropFocus(" not in ask:
        bad.append("REVIEW I2: ask takes the keyboard from the window's field (dropFocus), so its keys reach the question")
    if "closeMenu()" not in ask:
        bad.append("REVIEW M6: ask closes the window's menu first")
    key = _function(win, "bool SSNewUIWindows::handleKey(")
    blk = key[key.find("if (w->asking()"):]
    blk = blk[:blk.find("dropdownKey")]
    if "return false;" not in blk or "showingNow(" not in blk:
        bad.append("REVIEW I4: while a shown window asks, only its own keys are held; the rest of the viewer's keys go on")
    if "ssparts::answerStep(" not in blk:
        bad.append("REVIEW M8: Tab and the arrows move between a question's answers (ssparts::answerStep)")
    esc = ui[ui.find("A window's text field the window focused itself"):]
    esc = esc[:esc.find("if (gFocusMgr.getKeyboardFocus())")]
    if "closePopover()" not in esc or "popoverOpen()" not in esc:
        bad.append("ESC: Esc with a caret-only field closes the window's own popover next (rule 2.7, stage 2)")
    if "backOutMenu()" not in esc or "menuOpen()" not in esc:
        bad.append("REVIEW I3: Esc with a caret-only field closes the window's open menu first (rule 2.7), not the window")
    if "closeMenu()" not in _function(win, "void SSNewUIWindows::focus("):
        bad.append("REVIEW M1: a right press elsewhere in the window closes its menu (focus)")
    return bad


def source_rules(ctx):
    return kit_rules(ctx) + dialog_rules(ctx) + menu_rules(ctx) + search_rules(ctx) + minor_rules(ctx) + image_rules(ctx) + people_rules(ctx) + gesture_rules(ctx) + review_rules(ctx)


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: window part rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_parts")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            tested = True
    problems = source_rules(ctx)
    for p in problems:
        result.fail(p)
    if not problems:
        result.summary = ("window part rule tests pass" if tested else "rule tests not run") + "; parts wired"
