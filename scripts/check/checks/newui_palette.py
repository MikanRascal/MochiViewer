"""The command surface (Ctrl+K), board 4 (#703, decision 1, rules 1.7, 5.5, 7.4).

Compiles scripts/check/test_newui_palette.cpp with the host C++ compiler and runs it: the browse path
of each result, the matched letters, the ranking with landmarks, which results pin, the arrow keys.

Source rules:
  INDEX    llcommandindex.cpp ranks through slcmd::rank, indexes the inventory's landmarks once per
           rebuild (no per-keystroke inventory walk), keeps at most kMaxLandmarkRows landmark rows, and
           runs a landmark as a teleport (gAgent.teleportViaLandmark: RLVa checks inside).
  SURFACE  the document shows the kind (muted), the path, the matched parts, the Pin button, the
           footer keys of board 4; ssnewui.cpp pins on Shift+Enter (toggleCommandPin) and changes a
           boolean setting on left / right.
  INVENTORY "Search my inventory for ..." opens the classic Inventory (the owner's ruling: classic by default)
           with its own search applied (LLPanelMainInventory::onFilterEdit, as typing in its search field),
           asking RLVa as the classic floater does; the native Inventory only while it is routed (final A-M6).
  KIT      the kind is $muted and a match is semibold in the text colour, never accent.
  ADDMODE  (in-game round 2) a pin bar's "+ Add" opens the surface in that bar's pin mode: runRow asks
           slcmd::choose (pin through toggleCommandPin, already pinned through pinnedAs: nothing), the field's
           prompt is slcmd::addPrompt (data-attr-placeholder), Ctrl+K stays the ordinary surface.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-palette"
STAGE = "source"
DESCRIPTION = "command surface: browse path, matched letters, ranking with landmarks, pin and arrow rules tested; document, keys and index wired"
GUARDS = "A search result that does not say where to browse to it; landmarks that cost a walk of the inventory per keystroke; accent used for matches."

HEADER = "indra/newview/llcommandsurface.h"
TEST = "scripts/check/test_newui_palette.cpp"
INDEX = "indra/newview/llcommandindex.cpp"
NEWUI = "indra/newview/ssnewui.cpp"
DOCS = "indra/newview/ssnewuidocs.h"
KIT = "indra/newview/ssnewuikitstyle.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def source_rules(ctx):
    bad = []
    index = _read(ctx, INDEX)
    for needle in ("slcmd::rank(", "slcmd::landmarkPath(", "slcmd::mergeByScore(", "kMaxLandmarkRows", "gAgent.teleportViaLandmark(",
                   "mLandmarks"):
        if needle not in index:
            bad.append("INDEX: %s lacks %s" % (INDEX, needle))
    # The new interface's Settings: native pages / sections / settings from its catalog, opened in the
    # native window at the setting; the classic preferences XUI only for its choices (owner report
    # 2026-11-28: Ctrl+K led to the old floater paths). Routed panels list their native views.
    for needle in ("addNativeSettings()", '"setting:native/"', '"section:native/"', '"choice:native/"', "ssprefs::placementKey(",
                   "ssprefs::settingsPath(", "task.choicesOnly", 'reveal((nativeSetting ? "setting:" : "page:")', "routedFloater(name)",
                   '"section:people/"', "SSNewUIWindows::instance().active()", '" (Settings)"'):
        if needle not in index:
            bad.append("INDEX: native Settings / panels in the command surface lack %s" % needle)
    run_body = index[index.find("bool LLCommandIndex::run("):index.find("void LLCommandIndex::tickHighlights()")]
    if run_body.find("nativeSetting || nativePage") < 0 or run_body.find("nativeSetting || nativePage") > run_body.find("LLFloaterReg::showInstance(e.target"):
        bad.append("INDEX: a native Settings result must open the native window before the classic floater path")
    q = index[index.find("void LLCommandIndex::query("):index.find("LLCommandIndex::Entry LLCommandIndex::settingsSearch")]
    if "gInventory" in q or "collectDescendents" in q:
        bad.append("INDEX: query() must not walk the inventory (once per rebuild, not per keystroke)")
    docs = _read(ctx, DOCS)
    pal = docs[docs.find("kPaletteRml"):docs.find("kToolsRml")]
    for needle in ('data-for="p : r.parts"', "data-class-hit=\"p.hit\"", 'class="pinb"', "r.canPin", "Shift Enter", "change a setting",
                   "pin to the top bar", "&#8592;", 'class="kind"', 'class="path"', 'class="toggle"'):
        if needle not in pal:
            bad.append("SURFACE: the palette document lacks %s" % needle)
    newui = _read(ctx, NEWUI)
    for needle in ("slcmd::browsePath(", "slcmd::highlight(", "slcmd::arrowSets(", "toggleCommandPin(", "MASK_SHIFT", "KEY_LEFT", "KEY_RIGHT",
                   "Search my inventory for"):
        if needle not in newui:
            bad.append("SURFACE: %s lacks %s" % (NEWUI, needle))
    inv = newui[newui.find('inventory.id     = "search:inventory"'):]
    inv = inv[:inv.find("add(inventory);")]
    for needle in ("onFilterEdit(", 'canShowInstance("inventory"', 'canShowPanel("inventory"', 'routes("inventory")'):
        if needle not in inv:
            bad.append("INVENTORY: the inventory search must open the classic Inventory with its search (%s, final A-M6)" % needle)
    rr = newui.split("void runRow(size_t i)\n{")[1].split("\n}\n")[0] if "void runRow(size_t i)\n{" in newui else ""
    if "slcmd::choose(" not in rr or "toggleCommandPin(" not in rr or "pinnedAs(" not in rr:
        bad.append("ADDMODE: runRow chooses through slcmd::choose: in a bar's pin mode it pins (toggleCommandPin), never runs; pinned already (pinnedAs): nothing")
    if "slcmd::addPrompt(" not in newui or 'data-attr-placeholder="prompt"' not in pal:
        bad.append("ADDMODE: the field's prompt says which bar + Add adds to (slcmd::addPrompt, data-attr-placeholder)")
    kit = _read(ctx, KIT)
    if not re.search(r"\.opt \.kind \{[^}]*color: \$muted", kit):
        bad.append("KIT: the kind of a result must be $muted")
    if not re.search(r"\.opt \.hit \{[^}]*font-weight: \$weightStrong", kit):
        bad.append("KIT: a matched part must be semibold")
    m = re.search(r"\.opt \.hit \{([^}]*)\}", kit)
    if m and "$accent" in m.group(1):
        bad.append("KIT: a matched part must not be accent (accent text is a link)")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the command surface's rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_palette")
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
        result.summary = ("rule tests pass; " if tested else "") + "index, document, keys and kit wired"
