"""The native panels' frame (#703, task 16, decision 3, board 6): header, where-it-lives menu.

Compiles scripts/check/test_newui_panel_frame.cpp with the host C++ compiler and runs it: the menu's
rows per panel and their order, the classic link last and set apart, what each choice does, where the
menu opens.

Source rules:
  HEADER  <whead/> is the title, the more button (#wwhere) and close (#wclose); no minimise button
          (#wmin), no keep-open button.
  MENU    ssnewuiwindow.cpp opens the menu through sswhere::rows / menuAt and SSNewUIMenus::showActions
          on a press of #wwhere; the press stays on the panel (returns true).
  KIT     the frame keeps the board's panel radius ($radiusPanel) and a solid border; the header
          buttons are 22 dp with the control radius.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-panel-frame"
STAGE = "source"
DESCRIPTION = "panel frame: where-it-lives rows, classic last, menu placement tested; header buttons and wiring"
GUARDS = "A panel header with a minimise button or without the more menu; the classic link anywhere but last."

HEADER = "indra/newview/ssnewuiwindowwhere.h"
TEST = "scripts/check/test_newui_panel_frame.cpp"
FRAMEWORK = "indra/newview/ssnewuiwindow.cpp"
KIT = "indra/newview/ssnewuikitstyle.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def source_rules(ctx):
    bad = []
    kit = _read(ctx, KIT)
    m = re.search(r'\{ "<whead/>", (.*?)\},\s*\{ "<wgrip/>"', kit, flags=re.S)
    head = m.group(1) if m else ""
    for need in ('id=\\"wwhere\\"', 'id=\\"wclose\\"', '<ic name=\\"more\\"/>', '<ic name=\\"x\\"/>', "{{title}}"):
        if need not in head:
            bad.append("HEADER: <whead/> lacks %s" % need)
    for gone in ("wmin", "wkeep", 'name=\\"min\\"'):
        if gone in head:
            bad.append("HEADER: <whead/> still has %s (a header ends with where it lives and close)" % gone)
    # stage 3: <whead>tools</whead> is <whead/> with the window's tools in its row: cut from <whead/>'s own text (one
    # header, never two that drift), the slot hidden while the header holds dock tabs or is folded
    if '"<whead>"' not in kit or 'kFrameTemplates[0].second' not in kit or 'wslot' not in kit:
        bad.append("HEADER: <whead>tools</whead> is built from <whead/> (kFrameTemplates[0]) with a .wslot for the tools")
    if not re.search(r'body\.window\.wtabbed \.wslot, body\.window\.min \.wslot \{ display: none; \}', kit):
        bad.append("HEADER: the header's tools (.wslot) hide while it holds dock tabs or is folded")
    fw = _read(ctx, FRAMEWORK)
    for need in ("sswhere::rows(", "sswhere::menuAt(", "showActions(", 'within(hover, "wwhere", stop)'):
        if need not in fw:
            bad.append("MENU: %s lacks %s" % (FRAMEWORK, need))
    for need in ("gClassicBypass", "LLFloaterSidePanelContainer::canShowPanel(", "LLFloaterReg::canShowInstance("):
        if need not in fw:
            bad.append("CLASSIC: %s lacks %s (the classic row bypasses the open-request handler, after the permission checks)" % (FRAMEWORK, need))
    handler = fw[fw.find("setOpenRequestHandler("):]
    if "gClassicBypass" not in handler[:handler.find("active()")]:
        bad.append("CLASSIC: the open-request handler must check gClassicBypass first")
    if ".window.min .whead" not in kit:
        bad.append("KIT: a folded panel's header needs symmetric padding (.window.min .whead)")
    if 'within(hover, "wmin"' in fw:
        bad.append("MENU: %s still handles a minimise button" % FRAMEWORK)
    if "body.window {" not in kit or "$radiusPanel" not in kit[kit.find("body.window {"):kit.find("body.window {") + 400]:
        bad.append("KIT: body.window keeps $radiusPanel")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: panel frame tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_panel_frame")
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
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("rows / placement tests pass; " if tested else "") + "header, menu and kit wired"
