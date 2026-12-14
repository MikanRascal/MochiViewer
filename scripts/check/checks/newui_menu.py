"""The new interface's Menu (#703, board 3): generated from the classic menu bar, on the maintainer's Menu.

Compiles and runs, with the host C++ compiler (plain and -ffast-math):
  - scripts/check/test_newui_menu_nav.cpp against indra/newview/ssnewuimenunav.h: the left column from
    the menu bar (Settings, a line, the shown top-level menus in the bar's order, a line, Windows,
    Status bar, Auto-hide bars, then Reset and the classic switch at the bottom), a menu's items as
    rows (classic labels as they are, no separators, the command index's ids), rows per column (a
    second column when long, more past the window's room), and the keys (Up / Down over lines and
    greyed rows, Left / Right between columns, Enter, Esc), typeahead;
  - scripts/check/test_newui_menu.cpp: the top bar's pins as UINewTopPins holds them (bounded, deduplicated);
  - the Menu's actual handleKey / handleText (ssnewuimenus.cpp) pasted into
    scripts/check/newui_menu_navigation_fixture.txt over a stub of its state: every key routes to
    ssmenu::key and the right action (F10 rebindable, Alt+F10 not the Menu's, pin vs run, Page keys,
    Tab, typeahead in both columns, Esc back / close).

Source rules:
  ROUTE     ssnewuimenus.cpp builds the Menu through ssmenu::leftColumn / itemRows / columnRows /
            layout and moves through ssmenu::key; the rows run through the command index
            (LLCommandIndex::run, findEntry) and pin through SSNewUI::toggleCommandPin, by id.
  IDS       the index and the Menu make a menu item's id one way (ssmenu::menuId / menuStep in
            llcommandindex.cpp walkMenu), so a Menu row pins and runs the command Ctrl+K lists.
  KEY       the Menu key is the rebindable newui_menu command (matches("newui_menu", key, mask)).
  RETIRED   no keyword classifier (menuSection / "Media & Capture"), no More page or command
            (Page::More, click('more'), "More menu"), no flat 48-row browser.
  DOC       the Menu document: rows by id (pickItem(r.id), pin(r.id)), the left rows by place
            (pickLeft), Reset in the kit's bad colour (.opt.bad), the board's icons (Settings,
            chevron, check, pin), the Auto-hide bars switch.
  ASK       "Use the classic interface" and "Reset the layout" ask first (NewUIUseClassic,
            NewUIResetLayout: alertmodal confirms; rules 6.5, 8.4, decision 13).
  FOCUS     the Menu closing gives the keyboard back to the world (ssnewui.cpp, as closePalette).
  AUTOHIDE  UINewAutoHideBars is declared (persisted, on by default) and the Menu switches it.
  BOUNDED   the open Menu asks its rows' callbacks again at most every kRefresh, and the document
            holds only the columns in view (shownCols).
"""
import os
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

NAME = "newui-menu"
STAGE = "source"
DESCRIPTION = "Menu (board 3): structure from the classic menu bar, columns, keys (tests); routing by command id, retired classifier"
GUARDS = ("A Menu that is not the classic menu bar (a made-up section, a lost menu, separators breaking the columns), "
          "a key the Menu loses or leaks, a row that runs or pins another command than Ctrl+K's, the More menu back.")

MENUS = "indra/newview/ssnewuimenus.cpp"
MENUS_H = "indra/newview/ssnewuimenus.h"
DOCS = "indra/newview/ssnewuistatusdocs.h"
INDEX = "indra/newview/llcommandindex.cpp"
STATUS = "indra/newview/ssnewuistatus.cpp"
CATALOG = "indra/newview/ssnewuimenucatalog.h"
KIT = "indra/newview/ssnewuikitstyle.cpp"
SETTINGS = "indra/newview/app_settings/settings.xml"
NOTIFICATIONS = "indra/newview/skins/default/xui/en/notifications.xml"


def _code(root, rel):
    try:
        return re.sub(r"//[^\n]*|/\*.*?\*/", "", (root / rel).read_text(encoding="utf-8", errors="replace"), flags=re.S)
    except OSError:
        return ""


def _method(source, signature):
    begin = source.index(signature)
    brace = source.index("{", begin)
    depth, end = 1, brace + 1
    while depth:
        if source[end] == "{":
            depth += 1
        elif source[end] == "}":
            depth -= 1
        end += 1
    return source[begin:end]


def _build_run(cxx, root, src, exe, extra=()):
    built = subprocess.run([cxx, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", *extra, "-I" + str(root / "indra/newview"),
                            str(src), "-o", exe], capture_output=True, text=True)
    if built.returncode:
        return "build %s: %s" % (Path(src).name, (built.stdout + built.stderr)[-3000:])
    ran = subprocess.run([exe], capture_output=True, text=True)
    if ran.returncode:
        return "%s: %s" % (Path(src).name, (ran.stdout + ran.stderr)[-3000:])
    return None


def tests(ctx, result):
    root = Path(ctx.path("."))
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++")
    if not cxx:
        result.fail("a host C++ compiler is required for the Menu tests")
        return False
    with tempfile.TemporaryDirectory() as tmp:
        for name, extra in (("nav", ()), ("nav-fast", ("-ffast-math",))):
            err = _build_run(cxx, root, root / "scripts/check/test_newui_menu_nav.cpp", str(Path(tmp) / name), extra)
            if err:
                result.fail(err)
                return False
        err = _build_run(cxx, root, root / "scripts/check/test_newui_menu.cpp", str(Path(tmp) / "pins"))
        if err:
            result.fail(err)
            return False
        source = (root / MENUS).read_text(encoding="utf-8")
        try:
            methods = _method(source, "bool SSNewUIMenus::handleKey(") + "\n" + _method(source, "bool SSNewUIMenus::handleText(")
        except ValueError:
            result.fail("%s: handleKey / handleText not found" % MENUS)
            return False
        fixture = (root / "scripts/check/newui_menu_navigation_fixture.txt").read_text().replace("// ACTUAL_METHODS", methods)
        src = Path(tmp) / "navigation.cpp"
        src.write_text(fixture)
        err = _build_run(cxx, root, src, str(Path(tmp) / "navigation"))
        if err:
            result.fail("the actual key methods: " + err)
            return False
    return True


def source_rules(ctx):
    root = Path(ctx.path("."))
    bad = []
    menus = _code(root, MENUS)
    for needle in ('#include "ssnewuimenunav.h"', "ssmenu::leftColumn(", "ssmenu::itemRows(", "ssmenu::columnRows(",
                   "ssmenu::layout(", "ssmenu::key(", "LLCommandIndex::run(", "findEntry(", "toggleCommandPin("):
        if needle not in menus:
            bad.append("ROUTE: %s lacks %s" % (MENUS, needle))
    index = _code(root, INDEX)
    if "ssmenu::menuId(stablePath" not in index or "ssmenu::menuStep(item->getName()" not in index:
        bad.append("IDS: %s walkMenu must make menu ids with ssmenu::menuId / menuStep (the Menu's rule)" % INDEX)
    if "mMenu,&mStructure" not in index:
        bad.append("IDS: findEntry must search both the menu entries and the indexed settings")
    if 'matches("newui_menu",key,mask)' not in menus:
        bad.append("KEY: the Menu shortcut must use the rebindable command matching (modifiers kept apart)")
    every = menus + _code(root, MENUS_H) + _code(root, STATUS) + _code(root, CATALOG)
    for retired in ("menuSection", "Media & Capture", "Page::More", "click(\"more\")", "More menu", "kBrowseRows", "browseOrder"):
        if retired in every:
            bad.append("RETIRED: %r is back" % retired)
    docs = (root / DOCS).read_text(encoding="utf-8")
    m = re.search(r'kStatusMenuRml = R"rml\((.*?)\)rml"', docs, flags=re.S)
    rml = m.group(1) if m else ""
    if "click('more')" in docs:
        bad.append("RETIRED: the status area's more part is back")
    for needle in ("pickItem(r.id)", "pin(r.id)", "pickLeft(r.at)", 'data-class-bad="r.bad"', "NewUI_Settings_Icon",
                   "NewUI_ChevronRight_Icon", "NewUI_Check_Icon", "NewUI_Pin_Icon", 'class="toggle"', "data-attr-title=\"r.tip\""):
        if needle not in rml:
            bad.append("DOC: kStatusMenuRml lacks %s" % needle)
    if ".opt.bad" not in (root / KIT).read_text(encoding="utf-8"):
        bad.append("DOC: the kit's bad-colour row class (.opt.bad) is gone")
    notes = (root / NOTIFICATIONS).read_text(encoding="utf-8")
    note = re.search(r'name="NewUIUseClassic"\s+type="alertmodal">(.*?)</notification>', notes, flags=re.S)
    if not note or "okcancelbuttons" not in note.group(1) or "next login" not in note.group(1):
        bad.append("ASK: NewUIUseClassic must be an alertmodal confirm that says the next login switches")
    if '"NewUIUseClassic"' not in menus:
        bad.append("ASK: the classic switch must ask first (NewUIUseClassic)")
    reset = re.search(r'name="NewUIResetLayout"\s+type="alertmodal">(.*?)</notification>', notes, flags=re.S)
    if not reset or "okcancelbuttons" not in reset.group(1) or not all(w in reset.group(1) for w in ("pins", "window", "top bar")):
        bad.append("ASK: NewUIResetLayout must be an alertmodal confirm naming what it resets (pins, window places, bar position)")
    if '"NewUIResetLayout"' not in menus or re.search(r"case ssmenu::Left::Reset:[^;]*;\s*resetLayout\(\)", menus):
        bad.append("ASK: Reset the layout must ask first (NewUIResetLayout), never reset on the click")
    newui = _code(root, "indra/newview/ssnewui.cpp")
    if not re.search(r"!menuOpen[^;]*getKeyboardFocus\(\) == s->input[^;]*\)\s*gFocusMgr\.setKeyboardFocus\(nullptr\)", newui):
        bad.append("FOCUS: ssnewui.cpp must give the keyboard back when the Menu closes")
    settings = (root / SETTINGS).read_text(encoding="utf-8")
    auto = re.search(r"<key>UINewAutoHideBars</key>\s*<map>(.*?)</map>", settings, flags=re.S)
    if not auto or not re.search(r"<key>Persist</key>\s*<integer>1</integer>", auto.group(1)) or \
            not re.search(r"<key>Value</key>\s*<integer>1</integer>", auto.group(1)):
        bad.append("AUTOHIDE: UINewAutoHideBars must be declared, persisted, on by default")
    if '"UINewAutoHideBars"' not in menus:
        bad.append("AUTOHIDE: the Menu's switch must be bound to UINewAutoHideBars")
    if "kRefresh" not in menus or "m.shownCols" not in menus:
        bad.append("BOUNDED: the Menu must refresh at most every kRefresh and hold only the columns in view")
    return bad


def run(ctx, result):
    if not tests(ctx, result):
        return
    for problem in source_rules(ctx):
        result.fail(problem)
    if not result.failures:
        result.summary = ("structure / columns / keys tests pass (plain and fast-math), the actual key methods route, pins bounded; "
                          "rows run and pin by command id; classifier and More menu retired")
