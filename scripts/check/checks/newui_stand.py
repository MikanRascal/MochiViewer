"""The new interface's Stand up / Stop flying pill (#703, decision 5, board 1).

Compiles scripts/check/test_newui_stand.cpp with the host C++ compiler and runs it: when the pill
shows and what it says (the classic panel's button, in world, never in mouselook), greyed under
RLVa, 8 dp above the edge of the bar below it, the pointer on it keeping an open bar out, its glide.

Source rules:
  CLASSIC  ssnewuitools.cpp shows it from the classic LLPanelStandStopFlying's buttons and runs
           their actions (standShown / stopFlyingShown / standUp / stopFlying), greys it with
           RlvActions::canStand, and decides through ssnewuistand.h.
  DOC      the tools document has the pill (#standwrap, #stand bound to standText / standOff /
           standTip / stand()) with the board's figure (NewUI_StandUp_Icon, a shipped vector).
  KIT      .standpill: 28 dp high, $radiusPill, the raised surface, a solid border ($borderStrong,
           never see-through: a world-coloured rim), sizes in dp (they follow the UI scale).
  STRINGS  NewUIStandUp, NewUIStopFlying and NewUIStandRefused are in strings.xml.
  PRESSES  ssnewui.cpp keeps the right and middle buttons, the wheel and the tooltip on the pill
           (SSNewUITools::overStand): in the world they would open the pie menu, voice or zoom.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-stand"
STAGE = "source"
DESCRIPTION = "Stand up / Stop flying pill: show / grey / place rules tested; classic action, document, kit and press routing wired"
GUARDS = "Someone sitting with no way to stand in the new interface; a pill that leaks presses to the world or breaks under UI scale."

HEADER = "indra/newview/ssnewuistand.h"
TEST = "scripts/check/test_newui_stand.cpp"
TOOLS = "indra/newview/ssnewuitools.cpp"
NEWUI = "indra/newview/ssnewui.cpp"
DOCS = "indra/newview/ssnewuidocs.h"
KIT = "indra/newview/ssnewuikitstyle.cpp"
STRINGS = "indra/newview/skins/default/xui/en/strings.xml"
TEXTURES = "indra/newview/skins/default/textures/textures.xml"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def source_rules(ctx):
    bad = []
    tools = _read(ctx, TOOLS)
    for call in ("LLPanelStandStopFlying::standShown()", "LLPanelStandStopFlying::stopFlyingShown()",
                 "LLPanelStandStopFlying::standUp()", "LLPanelStandStopFlying::stopFlying()",
                 "RlvActions::canStand()", "ssstand::pillFor(", "ssstand::refused(", "ssstand::pillBottomDp(",
                 "ssstand::keepsOut(", "ssstand::glides("):
        if call not in tools:
            bad.append("CLASSIC: %s must use %s" % (TOOLS, call))
    for name in ("standText", "standOff", "standTip"):
        if 'm.Bind("%s"' % name not in tools:
            bad.append("CLASSIC: %s does not bind %s" % (TOOLS, name))
    if 'BindEventCallback("stand"' not in tools:
        bad.append("CLASSIC: %s does not bind the pill's stand() click" % TOOLS)

    docs = _read(ctx, DOCS)
    tools_doc = docs[docs.find("kToolsRml"):]
    for needle in ('id="standwrap"', 'id="stand" class="standpill"', 'data-event-click="stand()"',
                   'data-class-off="standOff"', 'data-attr-title="standTip"', "llimage(NewUI_StandUp_Icon solid)"):
        if needle not in tools_doc:
            bad.append("DOC: the tools document lacks %s" % needle)
    textures = _read(ctx, TEXTURES)
    m = re.search(r'<texture name="NewUI_StandUp_Icon"[^>]*vector_file="([^"]+)"', textures)
    if not m:
        bad.append("DOC: textures.xml has no vector NewUI_StandUp_Icon")
    elif not os.path.isfile(ctx.path("indra/newview/skins/default/textures/" + m.group(1))):
        bad.append("DOC: NewUI_StandUp_Icon's vector %s is not shipped" % m.group(1))

    kit = _read(ctx, KIT)
    rule = re.search(r"\n\.standpill \{([^}]*)\}", kit)
    if not rule:
        bad.append("KIT: no .standpill rule")
    else:
        body = rule.group(1)
        for needle in ("height: 28dp", "border-radius: $radiusPill", "background-color: $raised", "border: 1dp $borderStrong"):
            if needle not in body:
                bad.append("KIT: .standpill lacks '%s'" % needle)
    for sel, body in re.findall(r"\n(\.standpill[^{]*)\{([^}]*)\}", kit):
        if re.search(r"\d(?:px)\b", body):
            bad.append("KIT: '%s' has a pixel size (dp follows the UI scale)" % sel.strip())
        if "opacity" in body and ".standicon" not in sel:
            bad.append("KIT: '%s' fades the pill's surface (it must stay opaque enough to read)" % sel.strip())
    for theme in ("#3b4558", "#c3c7ce"):  # the dark one on the logo's ink (decision 18)
        if '{ "borderStrong", "%s" }' % theme not in kit:
            bad.append("KIT: borderStrong must be the solid %s in its theme" % theme)

    strings = _read(ctx, STRINGS)
    for name in ("NewUIStandUp", "NewUIStopFlying", "NewUIStandRefused"):
        if '<string name="%s">' % name not in strings:
            bad.append("STRINGS: strings.xml has no %s" % name)

    newui = _read(ctx, NEWUI)
    for needle in ("bool handleMiddleMouseDown(", "bool handleMiddleMouseUp(", "!SSNewUITools::instance().overStand()",
                   "return true; // no world tooltip through the pill"):
        if needle not in newui:
            bad.append("PRESSES: %s lacks %s" % (NEWUI, needle))
    right = newui[newui.find("bool handleRightMouseDown("):]
    if "overStand(x, y, mask)" not in right[:400]:
        bad.append("PRESSES: a right press on the pill must not reach the world")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the pill's rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_stand")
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
        result.summary = ("rule tests pass; " if tested else "") + "classic action, document, kit, strings and press routing wired"
