"""The status area's popovers (#703, decision 15, board 15 option A).

Compiles scripts/check/test_newui_status_pop.cpp with the host C++ compiler, with and without
-ffast-math (the Windows build is /fp:fast: no "nan" in a reading), and runs it.

Source rules:
  UPSCALERS  ssnewuistatuspop.h's Upscaling list is the classic one (floater_preferences_graphics_advanced.xml
             UpscaleMode), value for value and label for label.
  LINKS      every popover link's Settings row exists in the native Settings' catalogue.
  CLASSIC    the controller acts through the classic code: the nearby media panel's row actions, the
             presets manager, the camera floater's switch, the gesture sets, the complexity controls.
  REBUILD    the preset / upscaler callbacks ignore a rebuilt select's first-option change (selectsRebuilt),
             set on a list rebuild and on a document reload; and any change while the Graphics popover is not
             open (a closed popover's select is no one's choice); the upscaler list is rebuilt only when it changed.
  NO PULLDOWN the new status area no longer opens the classic pull-downs (LLStatusBar::showPulldown).
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-status-pop"
STAGE = "source"
DESCRIPTION = "status popovers: open / leave timing, volume rows, media rows, presets; classic actions and lists"
GUARDS = "A popover that grabs the keyboard on hover, leaves under a dragged slider, a renamed volume row, a drifted upscaler list."

HEADER = "indra/newview/ssnewuistatuspop.h"
TEST = "scripts/check/test_newui_status_pop.cpp"
CPP = "indra/newview/ssnewuistatuspopover.cpp"
STATUS = "indra/newview/ssnewuistatus.cpp"
XML = "indra/newview/skins/default/xui/en/floater_preferences_graphics_advanced.xml"
CATALOG = "indra/newview/ssnewuiprefscatalog.h"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def source_rules(ctx):
    bad = []
    header = _read(ctx, HEADER)
    xml = _read(ctx, XML)
    combo = re.search(r'<combo_box[^>]*name="UpscaleMode".*?</combo_box>', xml, flags=re.S)
    if not combo:
        bad.append("UPSCALERS: no UpscaleMode combo in %s" % XML)
    else:
        classic = []
        for item in re.findall(r"<combo_box\.item\b(.*?)/>", combo.group(0), flags=re.S):
            attrs = dict(re.findall(r'(\w+)="([^"]*)"', item))
            classic.append((int(attrs.get("value", "-1")), attrs.get("label", "")))
        table = re.search(r"kUpscalers\[\] = \{(.*?)\};", header, flags=re.S)
        ours = [(int(v), l) for v, l in re.findall(r'\{\s*(\d+),\s*"([^"]*)"\s*\}', table.group(1))] if table else []
        if classic != ours:
            bad.append("UPSCALERS: kUpscalers differs from the classic list: %s" % classic)
    catalog = _read(ctx, CATALOG)
    for floater, control in re.findall(r'\{ "[^"]+", "([a-z_]+)", "([A-Za-z_]+)", "[A-Za-z]*", (?:false|true) \}', header):
        if floater == "gesture_sets":
            continue
        if not re.search(r'"%s", "[^"]*", "[^"]*", "[^"]*", "[^"]*", "[^"]*", "[^"]*", "%s"' % (re.escape(control), re.escape(floater)),
                         catalog):
            bad.append("LINKS: %s / %s is no row of the native Settings (%s)" % (floater, control, CATALOG))
    docs = _read(ctx, "indra/newview/ssnewuistatusdocs.h")
    widths = dict((k, float(w)) for k, w in re.findall(r"case Kind::(\w+):(?:\s*case Kind::\w+:)*\s*return (\d+)\.f;", header))
    for kind, name in (("Volume", "volume"), ("Media", "media"), ("Graphics", "graphics"), ("Camera", "camera"), ("Gestures", "gestures")):
        m = re.search(r"#pop\.k-%s[^{]*\{ width: (\d+)dp; \}" % name, docs)
        want = widths.get(kind, widths.get("Camera") if kind == "Gestures" else None)  # (Camera and Gestures share one case)
        if not m or want is None or float(m.group(1)) != want:
            bad.append("PLACE: #pop.k-%s's width must be sspop::widthOf(Kind::%s) (the popover is centred by it)" % (name, kind))
    cpp = _read(ctx, CPP)
    for call, what in (("->playRow(", "the media row's play (LLPanelNearByMedia)"), ("->pauseRow(", "the media row's pause"),
                       ("->stopRow(", "the media row's stop"), ("->setRowVolume(", "the media row's volume"),
                       ("->enableAll(", "Play all"), ("->disableAll(", "Stop all"),
                       ("loadPreset(PRESETS_GRAPHIC", "a graphics preset"), ("LLFloaterCamera::switchToPreset(", "a camera preset"),
                       ("applySet(", "a gesture set"), ("LLAvatarComplexityControls::setMaxComplexity(", "the complexity limit"),
                       ("LLFloaterPreference::changeQuality(", "Quality and speed")):
        if call not in cpp:
            bad.append("CLASSIC: %s must go through %s" % (what, call))
    # REBUILD: a select whose options the model rebuilds fires a change for its first option ("Off (native)",
    # the first preset). Those are not choices: the upscaler and preset callbacks ignore them
    # (selectsRebuilt), and the periodic refresh rebuilds the upscaler list only when it changed.
    # (It turned upscaling off whenever the Graphics popover stayed open.)
    if cpp.count("s->settingSelect || s->selectsRebuilt > 0") < 2:
        bad.append("REBUILD: the preset and upscaler callbacks must ignore changes while selectsRebuilt")
    if "if (upscalers != s->upscalers)" not in cpp:
        bad.append("REBUILD: refreshGraphics must rebuild the upscaler list only when it changed")
    # CLOSED / RELOAD (2026-11-29): a hidden popover's select is never a choice, and a reload's fresh document builds
    # its selects again (DirtyAllVariables) -- both wrote "Off (native)" with nobody choosing.
    if cpp.count("|| s->pops.open != sspop::Kind::Graphics)") < 2:
        bad.append("REBUILD: the preset and upscaler callbacks must ignore changes while the Graphics popover is not open")
    reload = re.search(r"bool SSNewUIStatusPopover::reload\(.*?\n\}", cpp, flags=re.S)
    if not reload or "s->selectsRebuilt = 2;" not in reload.group(0):
        bad.append("REBUILD: reload must set selectsRebuilt (the fresh document's selects fire first-option changes)")
    if "showPulldown(" in _read(ctx, STATUS):
        bad.append("NO PULLDOWN: ssnewuistatus.cpp still opens the classic pull-downs")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the popover tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for tag, flags in (("plain", []), ("fast", ["-ffast-math"])):
                exe = os.path.join(tmp, "test_" + tag)
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", *flags, "-I" + ctx.path("indra/newview"),
                                    ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail("%s build: %s%s" % (tag, r.stdout, r.stderr))
                    return
            tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("popover tests pass (also -ffast-math); " if tested else "") + "upscalers, links and classic actions hold"
