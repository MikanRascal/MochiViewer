"""The native Inventory panel to board 6 (#703, task 19, decision 3.1).

Compiles scripts/check/test_newui_inventory.cpp with the host C++ compiler and runs it: the row menu's
actions per selection (Delete only for removable items), the "worn" word, the line-set icon for each
classic icon, the flat view's row label.

Source rules:
  FACE     the panel keeps its tabs, its search field and the "worn" word.
  LOGIN    (final review C-M4) the native windows restored at login are routed kinds only: the native
           Inventory never reopens at login while Inventory is classic by default (unrouted).
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-inventory"
STAGE = "source"
DESCRIPTION = "Inventory panel: row menu actions, worn word, line icons tested; tabs, search field and worn word present"
GUARDS = "The Inventory panel losing its tabs, search field or worn word; a wrong row-menu action, icon or worn word in the pure helpers."

HEADER = "indra/newview/ssnewuiinventoryrules.h"
TEST = "scripts/check/test_newui_inventory.cpp"
DOCS = "indra/newview/ssnewuiwindowdocs.h"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def source_rules(ctx):
    bad = []
    docs = _read(ctx, DOCS)
    a = docs.find("kInventoryRml = R\"rml(")
    b = docs.find(")rml\";", a)
    rml = docs[a:b] if a >= 0 and b > a else ""
    if not rml:
        return ["FACE: kInventoryRml not found"]
    for need in ('class="tabs"', 'id="filter"', 'placeholder="Search inventory"', 'class="worn"'):
        if need not in rml:
            bad.append("FACE: the Inventory panel lacks %s" % need)
    # PARTS (stage 2, decision 26): the shared footer, search, list measure and menu
    foot = rml[rml.find('<div class="wfoot">'):] if '<div class="wfoot">' in rml else ""
    foot = foot[:foot.find("<wgrip/>")]
    if not foot or 'class="info"' not in foot or "inev('more')" not in foot:
        bad.append("PARTS: Inventory's footer is the kit's .wfoot: the status as its info caption, then the menu's button")
    if 'id="filterBox" class="field wsearch"' not in rml or 'class="sico"' not in rml or "clearFilter()" in rml:
        bad.append("PARTS: Inventory's search is the kit's search field (field wsearch, its icon, the framework's clear button)")
    for own in ("#ifoot", "#filterBox .fclr", "* 22"):
        if own in rml:
            bad.append("PARTS: Inventory's document keeps its own %s (the kit's parts; rows placed by the bound rowDp)" % own)
    if "it_index * rowDp" not in rml or "renameTop * rowDp" not in rml:
        bad.append("PARTS: rows and the renamer are placed by the bound rowDp, not a literal")
    ctrl = _read(ctx, "indra/newview/ssnewuiinventory.cpp")
    for gone in ("SSNewUIMenus::instance().showActions", "mMenuSerial", "void closeMenu()", '"clearFilter"', "mShownMenu"):
        if gone in ctrl:
            bad.append("PARTS: ssnewuiinventory.cpp keeps %s; its menu is the window's (showMenu), its search clears by the framework" % gone)
    opener = ctrl[ctrl.find("void openMenu(const Rml::Event* event)"):]
    opener = opener[:opener.find("\n    }\n")]
    if "SSNewUIMenus::rowsOf(" not in opener or "showMenu(" not in opener or "event == nullptr" not in opener:
        bad.append("PARTS: openMenu opens the window's menu (SSNewUIMenus::rowsOf -> showMenu), by the keys when no pointer opened it")
    if "owner" not in ctrl[ctrl.find("static SSNewUIMenus::Action rowOf("):ctrl.find("static std::vector<SSNewUIMenus::Action> itemMenu(")]:
        bad.append("CAPTURE: a row runs on the selection it was built for (its bridge, owner)")
    win = _read(ctx, "indra/newview/ssnewuiwindow.cpp")
    vis = win[win.find("int SSNewUIWindow::visibleRows("):]
    vis = vis[:vis.find("\n}\n")]
    if "ssparts::listRows(" not in vis:
        bad.append("PARTS: SSNewUIWindow::visibleRows measures through the shared list measure (ssparts::listRows)")
    fw = re.sub(r"//[^\n]*|/\*.*?\*/", "", _read(ctx, "indra/newview/ssnewuiwindow.cpp"), flags=re.S)
    at = fw.find("s->restored = true;")
    restore = fw[at:fw.find("setActive(s, nullptr);", at)] if at >= 0 else ""
    if not re.search(r"if \(k && k->restore && [^;{]*routes\(kind\b", restore):
        bad.append("LOGIN: the login restore opens routed kinds only (routes(kind)): no native Inventory at login while it is unrouted")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: inventory tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_inventory")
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
    bad = source_rules(ctx)
    for x in bad:
        result.fail(x)
    if not bad:
        result.summary = ("menu / icon tests pass; " if tested else "") + "tabs, search field and worn word present"
