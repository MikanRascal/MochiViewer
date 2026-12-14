"""Where a Ctrl+K result opens while the new interface runs (#703, round 3: the maintainer's report that the
command surface opened the classic windows' paths).

Compiles scripts/check/test_newui_search_route.cpp with the host C++ compiler and runs it: windows with a
native panel open it, Snapshot is camera mode, every Settings floater, tab and setting opens the native
Settings at its own row, and a window not rebuilt stays classic.

Source rules:
  RUN    LLCommandIndex::run resolves windows, sections and settings through sssearch::resolve.
  PATH   the command surface shows a resolved result's native path (sssearch's), not the classic one.
  ROW    the native Settings takes the "row:" reveal.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-search-route"
STAGE = "source"
DESCRIPTION = "Ctrl+K results open the new interface's panels, camera mode and Settings rows; classic fallbacks tested"
GUARDS = "A Ctrl+K result opening the classic window, or a Settings result landing on Settings' first page."

TEST = "scripts/check/test_newui_search_route.cpp"
INDEX = "indra/newview/llcommandindex.cpp"
NEWUI = "indra/newview/ssnewui.cpp"
PREFS = "indra/newview/ssnewuiprefs.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return re.sub(r"//[^\n]*", "", f.read())
    except OSError:
        return ""


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: search route tests not run")
        out = ""
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_search_route")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            out = r.stdout.strip()
    bad = []
    if "sssearch::resolve(" not in _read(ctx, INDEX):
        bad.append("RUN: LLCommandIndex::run must resolve through sssearch::resolve")
    if "sssearch::resolve(" not in _read(ctx, NEWUI):
        bad.append("PATH: the command surface must show sssearch's native path")
    if '"row:"' not in _read(ctx, PREFS):
        bad.append("ROW: the native Settings must take the row: reveal")
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = (out + "; " if out else "") + "index run, surface path and Settings row wired"
