"""The new interface's upload list (the top bar's Upload, the Menu's and Ctrl+K's Upload command) has
every item of the classic Upload menu (menu_viewer.xml, Build > Upload), #703.

The list is made from the live classic menu at run time, so this check reads the classic menu from
menu_viewer.xml and runs it through the list's own row function (ssbar::uploadRows, compiled from
ssnewuibarlayout.h with scripts/check/test_newui_upload_menu.cpp).

  ITEMS    every classic Upload item (call / check) gives one row, in the classic order, with the
           classic label (its fee filled in: [COST] as the classic Upload.CalculateCosts callback
           sets it) and no placeholder left; separators give one line each (none leading, trailing
           or doubled); the classic menu has no submenu (the list has none).
  ACTIONS  every classic item's on_click function is registered in the viewer (the row runs the
           classic item, so it runs that function).
  SOURCE   ssnewui.cpp builds the list by walking the classic Upload menu (findChildMenuByName
           "Upload", getItemCount / getItem, buildDrawLabel before reading the label and the
           enabled state, ssbar::uploadRows) and runs each row's own classic item (onCommit), with
           a line row (navLine) in the bar document; no classic Upload item is named in ssnewui.cpp,
           ssnewuibarlayout.h or the lab (a hand-written list would drop new uploads, as it dropped
           Model (bulk), Sounds to Notecard, Notecard and Script); the lab reads menu_viewer.xml.
  SEARCH   Ctrl+K (llcommandindex.cpp walkMenu) and the Menu (ssnewuimenus.cpp addClassic) walk the
           classic menu bar and filter no classic Upload item by name.
"""
import os
import re
import shutil
import subprocess
import tempfile
import xml.etree.ElementTree as ET

NAME = "newui-upload"
STAGE = "source"
DESCRIPTION = "new UI upload list = the classic Upload menu: every item, label, fee, order, separators"
GUARDS = ("An upload in the classic Upload menu missing from the new interface's upload list (a hand-written "
          "list), a fee placeholder shown, or the list running something other than the classic item.")

MENU_XML = "indra/newview/skins/default/xui/en/menu_viewer.xml"
HEADER = "indra/newview/ssnewuibarlayout.h"
DRIVER = "scripts/check/test_newui_upload_menu.cpp"
BAR = "indra/newview/ssnewui.cpp"
DOCS = "indra/newview/ssnewuidocs.h"
LAB = "indra/rmluilab/rmluilab_newui.cpp"
INDEX = "indra/newview/llcommandindex.cpp"
MENUS = "indra/newview/ssnewuimenus.cpp"
FEE = "10"  # the fee the check fills in for [COST]


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


def _fn(text, start):
    """The braces-balanced body of the function whose signature starts at `start` ("" when absent)."""
    at = text.find(start)
    if at < 0:
        return ""
    open_at = text.find("{", at)
    depth = 0
    for i in range(open_at, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[open_at:i + 1]
    return ""


def classic_items(ctx, bad):
    """The classic Upload menu's direct items: (type, name, label, on_click function)."""
    try:
        root = ET.parse(ctx.path(MENU_XML)).getroot()
    except (OSError, ET.ParseError) as e:
        bad.append("ITEMS: cannot read %s (%s)" % (MENU_XML, e))
        return []
    menus = [m for m in root.iter("menu") if m.get("name") == "Upload"]
    if len(menus) != 1:
        bad.append("ITEMS: %s must have one <menu name=\"Upload\"> (found %d)" % (MENU_XML, len(menus)))
        return []
    items = []
    for child in menus[0]:
        tag = child.tag
        if tag == "menu":
            bad.append("ITEMS: the classic Upload menu has a submenu (%s); the upload list has no submenus"
                       % child.get("name"))
            continue
        if tag in ("menu_item_call", "menu_item_check"):
            fn = ""
            for c in child:
                if c.tag in (tag + ".on_click", "on_click"):
                    fn = c.get("function", "")
            items.append(("call" if tag == "menu_item_call" else "check", child.get("name", ""),
                          child.get("label", ""), fn))
        elif tag == "menu_item_separator":
            items.append(("separator", "", "", ""))
    if not any(t in ("call", "check") for t, _, _, _ in items):
        bad.append("ITEMS: the classic Upload menu has no items")
    return items


def expected_rows(items):
    rows = []
    for i, (t, _name, label, _click) in enumerate(items):
        if t == "separator":
            if rows and not rows[-1][2]:
                rows.append((-1, "", True))
            continue
        shown = label.replace("[COST]", FEE).strip()
        if not shown.rstrip(".: "):
            continue
        # every row opens a file picker: the classic "..." is dropped from its end (ssbar::uploadRows)
        for dots in ("...", "\u2026"):
            if len(shown) > len(dots) and shown.endswith(dots):
                shown = shown[:-len(dots)].rstrip(" \t")
                break
        rows.append((i, shown, False))
    while rows and rows[-1][2]:
        rows.pop()
    return rows


def run_driver(ctx, result, items, bad):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: ssbar::uploadRows not run over the classic menu")
        return False
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_newui_upload_menu")
        comp = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                               ctx.path(DRIVER), "-o", exe], capture_output=True, text=True)
        if comp.returncode:
            bad.append("compile failed:\n%s%s" % (comp.stdout, comp.stderr))
            return False
        listing = os.path.join(tmp, "items.txt")
        with open(listing, "w", encoding="utf-8") as f:
            for t, name, label, _click in items:
                f.write("%s\t%s\t%s\n" % (t, name, label.replace("[COST]", FEE)))
        r = subprocess.run([exe, listing], capture_output=True, text=True)
        if r.returncode:
            bad.append("driver failed: %s%s" % (r.stdout, r.stderr))
            return False
    got = []
    for line in r.stdout.splitlines():
        parts = line.split("\t", 4)
        if len(parts) != 5 or parts[0] != "row":
            bad.append("driver printed %r" % line)
            return False
        got.append((int(parts[1]), parts[4], parts[3] == "1", parts[2] == "1"))
    want = expected_rows(items)
    by_source = {g[0]: g for g in got if not g[2]}
    for i, (t, name, label, _click) in enumerate(items):
        if t not in ("call", "check"):
            continue
        row = by_source.get(i)
        if row is None:
            bad.append("ITEMS: the classic Upload item %r (%r) has no row in the new upload list" % (name, label))
        elif "[" in row[1]:
            bad.append("ITEMS: the row of %r shows a placeholder: %r" % (name, row[1]))
        elif not row[3]:
            bad.append("ITEMS: the row of %r is greyed although its classic item is enabled" % name)
    if [(g[0], g[1], g[2]) for g in got] != want:
        bad.append("ITEMS: the upload list's rows differ from the classic Upload menu's (order, labels or "
                   "separators):\n  want %r\n  got  %r" % (want, [(g[0], g[1], g[2]) for g in got]))
    return True


def action_rules(ctx, items, bad):
    sources = ""
    newview = ctx.path("indra/newview")
    for f in sorted(os.listdir(newview)):
        if f.startswith("llviewermenu") and f.endswith(".cpp"):
            sources += _read(ctx, "indra/newview/" + f)
    for t, name, _label, fn in items:
        if t not in ("call", "check"):
            continue
        if not fn:
            bad.append("ACTIONS: the classic Upload item %r has no on_click" % name)
        elif '"%s"' % fn not in sources:
            bad.append("ACTIONS: %s (the classic %r's on_click) is not registered in llviewermenu*.cpp" % (fn, name))


def source_rules(ctx, items, bad):
    c = _code(_read(ctx, BAR))
    body = _fn(c, "void refreshNavigation()\n{")
    if not body:
        bad.append("SOURCE: %s has no refreshNavigation()" % BAR)
    for need, why in (('findChildMenuByName("Upload", true)', "the classic Upload menu"),
                      ("getItemCount()", "every item of it"),
                      ("getItem(", "every item of it"),
                      ("buildDrawLabel()", "its visible / enabled callbacks and its fee before its label is read"),
                      ("getLabel()", "the classic label"),
                      ("getEnabled()", "the classic enabled state"),
                      ("LLMenuItemSeparatorGL", "its separators"),
                      ("ssbar::uploadRows(", "the rows"),
                      ("onCommit()", "each row runs its own classic item"),
                      ("navLine", "a separator's line")):
        if need not in body:
            bad.append("SOURCE: refreshNavigation must use %s (%s)" % (need, why))
    if 'Bind("navLine"' not in c:
        bad.append("SOURCE: %s must bind navLine on the bar model" % BAR)
    docs = _read(ctx, DOCS)
    if 'data-class-line="navLine[it_index] == 1"' not in docs or "#navpop .opt.line" not in docs:
        bad.append("SOURCE: %s's upload list must draw a separator row as a line (navLine, #navpop .opt.line)" % DOCS)
    header = _code(_read(ctx, HEADER))
    lab = _code(_read(ctx, LAB))
    if "labClassicUploadMenu" not in lab or "menu_viewer.xml" not in lab or "ssbar::uploadRows(" not in lab:
        bad.append("SOURCE: the lab's upload list must come from menu_viewer.xml through ssbar::uploadRows (%s)" % LAB)
    for rel, text in ((BAR, c), (HEADER, header), (LAB, lab), (INDEX, _code(_read(ctx, INDEX))),
                      (MENUS, _code(_read(ctx, MENUS)))):
        for t, name, _label, _click in items:
            if t in ("call", "check") and name and '"%s"' % name in text:
                bad.append("SOURCE: %s names the classic Upload item %r: the upload list (and Ctrl+K, the Menu) "
                           "take the classic menu's items as they are, none by name" % (rel, name))
    for stale in ("kUploads", "uploadLabel(", "Fee::Sound", "getSoundUploadCost", "getAnimationUploadCost"):
        if stale in c or stale in header or stale in lab:
            bad.append("SOURCE: %s is the old hand-written upload list; the list is the classic menu's" % stale)
    index = _code(_read(ctx, INDEX))
    if "walkMenu(gMenuBarView" not in index or "walkMenu(branch->getBranch()" not in index:
        bad.append("SEARCH: %s must index the whole classic menu bar (walkMenu into every branch)" % INDEX)
    if "void addClassic(" not in _code(_read(ctx, MENUS)):
        bad.append("SEARCH: %s must show a classic menu's items as they are (addClassic)" % MENUS)


def run(ctx, result):
    bad = []
    items = classic_items(ctx, bad)
    ran = False
    if items:
        ran = run_driver(ctx, result, items, bad)
        action_rules(ctx, items, bad)
        source_rules(ctx, items, bad)
    for b in bad:
        result.fail(b)
    if not bad:
        n = sum(1 for t, _, _, _ in items if t in ("call", "check"))
        result.summary = "%d classic Upload items%s; built from the classic menu, each runs its own item" % (
            n, ", every one a row (ssbar::uploadRows)" if ran else "")
