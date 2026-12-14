"""The new interface's card column: script dialogs (#703 task 12, board 2, decision 4, rules 8.8, 9.7, 9.8).

Compiles scripts/check/test_newui_column.cpp (indra/newview/ssnewuicolumn.h) with the host C++ compiler
and runs it: the column 8 dp under the top bar (the status area's row included; at the window's top when
the bar is at the bottom edge), a new item below the lowest in arrival order with a 6 dp gap, a closed
one's gap kept, a moved one out of the stack, a full column cascaded on screen, a resize keeping every
item on screen and the column on the right edge.

Source rules:
  HOOK     llscriptfloater.cpp opens a script dialog undocked, movable and closable through
           gSLScriptFloaterPlaceHook while it is set; classic docking when it is null.
  PLACE    ssnewui.cpp sets the hook from placeScriptDialog (through sscol::place), clears it in stop(),
           follows a window resize (sscol::onResize); ssrmluihost.cpp clears it when the RmlUi host fails.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-column"
STAGE = "source"
DESCRIPTION = "Card column placement (script dialogs): stacking, arrival order, moved dialogs, resize tested; hook wired"
GUARDS = "A script dialog docked to the hidden chiclet bar, under the top bar, off screen, or pushed down under the pointer."

HEADER = "indra/newview/ssnewuicolumn.h"
TEST = "scripts/check/test_newui_column.cpp"
FLOATER = "indra/newview/llscriptfloater.cpp"
FLOATER_H = "indra/newview/llscriptfloater.h"
NEWUI = "indra/newview/ssnewui.cpp"
HOST = "indra/newview/ssrmluihost.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def source_rules(ctx):
    bad = []
    fl = _read(ctx, FLOATER)
    for needle in ("gSLScriptFloaterPlaceHook(floater)", "setCanDock(false)", "setCanDrag(true)", "setCanClose(true)",
                   "dockToChiclet(true)"):
        if needle not in fl:
            bad.append("HOOK: %s lacks %s" % (FLOATER, needle))
    if "extern bool (*gSLScriptFloaterPlaceHook)(LLFloater* floater);" not in _read(ctx, FLOATER_H):
        bad.append("HOOK: %s does not declare gSLScriptFloaterPlaceHook" % FLOATER_H)
    nu = _read(ctx, NEWUI)
    for needle in ("sscol::place(", "sscol::onResize(", "sscol::columnTop(", "gSLScriptFloaterPlaceHook = &placeScriptDialog;",
                   "gSLScriptFloaterPlaceHook = nullptr;", "followResize(s);"):
        if needle not in nu:
            bad.append("PLACE: %s lacks %s" % (NEWUI, needle))
    if "gSLScriptFloaterPlaceHook = nullptr" not in _read(ctx, HOST):
        bad.append("PLACE: %s must clear the hook when the RmlUi host fails" % HOST)
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the column's tests not run")
    else:
        for extra in ([], ["-ffast-math"]):  # the Windows build is /fp:fast
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_column")
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview")]
                                   + extra + [ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed:\n" + c.stdout + c.stderr)
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail(r.stdout + r.stderr)
                    return
        tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("tests pass; " if tested else "") + "script dialog hook, placement and resize wired"
