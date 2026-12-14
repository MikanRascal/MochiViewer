"""Camera mode's Lighting section (#703, decision 9.4, boards 11 / 11b).

Compiles scripts/check/test_camera_light.cpp with the host C++ compiler and runs it: the rows of the classic
Personal Lighting window with its ranges in the board's order, the glow and colour mappings, nan-safety, value
text, "changed", and what leaving camera mode does to the sky (lighting kept, scenarios through a model).

Source rules:
  RAIL     Lighting is the third section (after Sky and time); its rows and the haze pair come from
           sscamlight::entries; Reset is the window's (clear the local environment, select it again).
  ENV      reads and writes go through LLEnvironment's local environment as the classic floater does
           (clone on first edit, update() after every write); no second environment system, no file I/O.
  RLVA     every row and the Reset are greyed with a reason while @setenv forbids changing the environment.
  LEAVE    leaving keeps the person's lighting (the controller's ruling, final review D-I2) and releases only
           Photo Studio's own hold (sscamlight::skyOnLeave); a sky changed by something else or under @setenv
           is left alone (sscamlight::Watch); a day cycle never reads as a held sky; the listener goes.
  RESET    Reset releases Photo Studio's hold and says "Lighting reset" with an Undo.
  INPUT    the colour popover's one text field is the hex field (#RRGGBB / #RGB, committed on Enter or leaving,
           an error line for anything else, Esc puts the colour back; sscamlight::HexField); presses inside it
           stay on it, a swatch opens it and a second click closes it; the heading's Reset does not fold the section.
  POINTER  every popover takes the pointer (the document's body is pointer-events: none and RmlUi inherits it, so
           a popover without its own `auto` lets presses through: the colour popover closed on any click); the tip
           never takes it; no tip shows over an open popover (sscamin::tipShows).
  STRINGS  every row has its tooltip strings; sizes are dp.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "camera-light"
STAGE = "source"
DESCRIPTION = "camera mode's Lighting rows: ranges, mappings, nan-safety, the personal environment on leaving (tests)"
GUARDS = "Lighting rows that disagree with the classic Personal Lighting window, nan in a value, leaving that installs the wrong personal environment or a frozen sky."

HEADER = "indra/newview/sscameralight.h"
TEST = "scripts/check/test_camera_light.cpp"


RAIL = "indra/newview/sscamerarail.cpp"
CTL = "indra/newview/sscameralightctl.cpp"
VIEW = "indra/newview/sscameraview.cpp"
RESTORE = "indra/newview/sscamerarestore.cpp"
STUDIO = "indra/newview/slphotostudio.cpp"
STUDIO_H = "indra/newview/slphotostudio.h"
PRESETS = "indra/newview/sscamerapresets.cpp"
STRINGS = "indra/newview/skins/default/xui/en/strings.xml"
CMAKE = "indra/newview/CMakeLists.txt"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _rml(view):
    m = re.search(r'kCameraRml = R"rml\((.*?)\)rml"', view, flags=re.S)
    return m.group(1) if m else ""


def source_rules(ctx):
    bad = []
    rail, ctl, view, restore = _read(ctx, RAIL), _read(ctx, CTL), _read(ctx, VIEW), _read(ctx, RESTORE)
    strings, cmake, header = _read(ctx, STRINGS), _read(ctx, CMAKE), _read(ctx, HEADER)
    rml = _rml(view)
    # RAIL
    order = [rail.find('Section sky{ "Sky and time"'), rail.find('Section light{ "Lighting"'), rail.find('Section haze{ "Haze"')]
    if min(order) < 0 or not (order[0] < order[1] < order[2]):
        bad.append("RAIL: Lighting is the third section, right after Sky and time (decision 9.4)")
    if "sscamlight::entries()" not in rail or "sscamlight::Section::Haze" not in rail:
        bad.append("RAIL: Lighting's rows and the haze pair come from sscamlight::entries (the tested table)")
    if not re.search(r"clearEnvironment\(LLEnvironment::ENV_LOCAL\);\s*env\.setSelectedEnvironment\(LLEnvironment::ENV_LOCAL\)", ctl):
        bad.append("RAIL: Reset is the classic window's: clearEnvironment(ENV_LOCAL), then setSelectedEnvironment(ENV_LOCAL)")
    if "light.reset" not in rail:
        bad.append("RAIL: Lighting's heading carries the section's Reset")
    if "sscamlight::railOpen(" not in rail or "sscamlight::railMask(" not in rail:
        bad.append("RAIL: the saved open sections go through sscamlight::railBit (existing sections keep their bits)")
    # ENV
    for need in ("buildClone()", "->update()", "setEnvironment(LLEnvironment::ENV_LOCAL", "getEnvironmentFixed(LLEnvironment::ENV_PARCEL, true)"):
        if need not in ctl:
            bad.append("ENV: the personal environment is made as the classic window makes it (missing %s)" % need)
    if re.search(r"LLFile|saveToFile|LLSDSerialize|ofstream|fopen", ctl):
        bad.append("ENV: no file I/O in the lighting path")
    if "setEnvironmentChanged(" not in ctl or "sConnection.disconnect()" not in ctl:
        bad.append("ENV: the rows follow a personal environment replaced elsewhere (listen on the signal, disconnect on leaving)")
    # RLVA
    if "RlvActions::canChangeEnvironment()" not in ctl:
        bad.append("RLVA: @setenv is honoured through RlvActions::canChangeEnvironment (as the classic window's menu item)")
    if "r.enabled = []() { return SSCameraLight::canChange(); }" not in rail or "CameraModeLightRestricted" not in rail:
        bad.append("RLVA: every Lighting row is greyed with its reason while the environment cannot be changed")
    if "sectionResetEnabled" not in rail or "lightResetWhy" not in view:
        bad.append("RLVA: the heading's Reset is greyed with its reason as well")
    if 'name="CameraModeLightRestricted"' not in strings:
        bad.append("STRINGS: CameraModeLightRestricted is missing")
    # LEAVE (final review D-I1 / D-I2 / D-M6)
    studio = _read(ctx, STUDIO)
    presets = _read(ctx, PRESETS)
    if "SSCameraLight::leave(true)" in restore or "SSCameraLight::leave(false)" in restore or "revertBeforeSky" in header:
        bad.append("LEAVE: the lighting is kept on leaving (no revert to what was personal before the first edit)")
    if "sscamlight::skyOnLeave(" not in restore:
        bad.append("LEAVE: what leaving does to the sky comes from sscamlight::skyOnLeave (tested)")
    if "skyWasFrozen" in restore:
        bad.append("LEAVE: 'held at entry' is Photo Studio's own hold (holdsSky), not any personal environment")
    if "holdsSky()" not in restore or "bool holdsSky()" not in _read(ctx, STUDIO_H):
        bad.append("LEAVE: Photo Studio says whether the held sky is its own (holdsSky)")
    m = re.search(r"bool SLPhotoStudio::isSkyFrozen\(\) const\s*\{(.*?)\n\}", studio, flags=re.S)
    if not m or "getEnvironmentDay(LLEnvironment::ENV_LOCAL)" not in m.group(1):
        bad.append("LEAVE: a personal day cycle is not a held sky (isSkyFrozen asks for a local day)")
    if "sscamlight::Watch" not in restore or "setEnvironmentChanged(" not in restore:
        bad.append("LEAVE: camera mode notices a personal environment changed by something else (sscamlight::Watch)")
    if "SSCameraLight::canChange()" not in restore:
        bad.append("LEAVE: under @setenv leaving overwrites nothing")
    for rel, text, what in ((RAIL, rail, "the rail's Sky and time rows"), (PRESETS, presets, "a camera preset's sky"),
                            (CTL, ctl, "Lighting's own writes")):
        if "SSCameraRestore::OwnSky" not in text:
            bad.append("LEAVE: %s change the sky as camera mode's own (SSCameraRestore::OwnSky)" % what)
    lv = re.search(r"\nvoid leave\(\)\s*\{(.*?)\n\}", ctl, flags=re.S)
    if not lv or "forget();" not in lv.group(1) or "return" in lv.group(1):
        bad.append("LEAVE: leaving always forgets Lighting's state and its environment listener (even when only read)")
    if "SSCameraLight::leave()" not in restore:
        bad.append("LEAVE: camera mode's restore lets Lighting go")
    # RESET (final review D-I2 / D-M5)
    rs = re.search(r"\nvoid reset\(\)\s*\{(.*?)\n\}", ctl, flags=re.S)
    body = rs.group(1) if rs else ""
    if "releaseDayHold()" not in body or "releaseDayHold()" not in studio:
        bad.append("RESET: Reset releases Photo Studio's hold (its toggle unticks, its restore point goes)")
    if "CameraModeLightReset" not in body or "SSCameraModel::toast(" not in body:
        bad.append("RESET: Reset says \"Lighting reset\" with an Undo (camera mode's note)")
    if "undoReset" not in ctl or 'name="CameraModeLightReset"' not in strings or 'name="CameraModeUndo"' not in strings:
        bad.append("RESET: the note's Undo puts the lighting back (undoReset, strings)")
    if "toastact" not in rml or "toastAction" not in view:
        bad.append("RESET: camera mode's note can carry an action (Undo)")
    if '"sunbeacon", "moonbeacon"' not in restore:
        bad.append("LEAVE: the beacons the rows switch on are put back with the other guarded settings")
    # INPUT
    m = re.search(r'<div id="colourpop".*?\n</div>', rml, flags=re.S)
    block = m.group(0) if m else ""
    if not block:
        bad.append("INPUT: the colour popover (#colourpop) is not in camera mode's document")
    # One text field, the hex field (the owner, 2026-11-29): it takes the keyboard only when clicked, commits on
    # Enter or leaving through sscamlight::hexCommit, and Esc puts the colour back.
    inputs = re.findall(r"<input[^>]*>", block)
    if len(inputs) != 1 or 'id="colourhex"' not in inputs[0] or 'type="text"' not in inputs[0]:
        bad.append("INPUT: the colour popover's one text field is the hex field (#colourhex)")
    elif 'data-event-blur="hexcommit()"' not in inputs[0] or "sscamlight::hexCommit(" not in view \
            or "sscamlight::hexFollow(" not in view or "sscamlight::hexCancel(" not in view:
        bad.append("INPUT: the hex field commits on Enter / leaving (hexCommit), follows the colour (hexFollow), Esc cancels (hexCancel)")
    if 'name="CameraModeColourHex"' not in strings or 'name="CameraModeColourHexError"' not in strings:
        bad.append("INPUT: the hex field's label and error line are strings")
    if 'within(hover, "colourpop")' not in view:
        bad.append("INPUT: a press inside the colour popover must not close it before its slider")
    if 'railsecreset' not in rml or "ev.StopPropagation()" not in view:
        bad.append("INPUT: the heading's Reset must not fold the section (StopPropagation)")
    if "railcolour(r.id)" not in rml:
        bad.append("INPUT: a colour row's swatch opens the popover")
    # POINTER
    def rules(sheet):
        return re.findall(r"([^{}]+)\{([^}]*)\}", re.sub(r"/\*.*?\*/", "", sheet, flags=re.S))

    css = rml.split("</style>", 1)[0].split("<style>", 1)[-1]

    def decls(sel_re):
        """The declarations of the camera rules whose selector list names exactly `sel_re`."""
        return " ".join(body for sels, body in rules(css) if any(re.fullmatch(sel_re, x.strip()) for x in sels.split(",")))

    if not re.search(r"pointer-events:\s*none", decls(r"body")):
        bad.append("POINTER: camera mode's body lets the world have the pointer (pointer-events: none)")
    if not re.search(r"pointer-events:\s*auto", decls(r"\.popover")):
        bad.append("POINTER: every popover takes the pointer (.popover { pointer-events: auto }): the body's none is inherited")
    if not re.search(r"pointer-events:\s*none", decls(r"\.camera-help-layer")):
        bad.append("POINTER: the tip layer never takes the pointer (.camera-help-layer { pointer-events: none })")
    kit = _read(ctx, "indra/newview/ssnewuikitstyle.cpp")
    for sheet in (css, kit):
        for sels, body in rules(sheet):
            if re.search(r"#tipwrap|#tippill|\.tipcard", sels) and re.search(r"pointer-events:\s*auto", body):
                bad.append("POINTER: the tip never takes the pointer (%s)" % sels.strip().splitlines()[-1])
    if "sscamin::tipShows(" not in view:
        bad.append("POINTER: no tip shows over an open popover (the tip goes through sscamin::tipShows)")
    # STRINGS and dp
    for line in header.splitlines():
        m = re.search(r'"(Light\w+)"\s*\},?$', line)
        if m:
            for part in ("Title", "What"):
                if 'name="CameraModeTipRail%s%s"' % (m.group(1), part) not in strings:
                    bad.append("STRINGS: CameraModeTipRail%s%s is missing" % (m.group(1), part))
    for sel in ("#rail .swatch", "#colourpop", "#rail .rsec .lreset"):
        for rule in re.findall(re.escape(sel) + r"[^{]*\{([^}]*)\}", view):
            if re.search(r"\d(px|pt)\b", rule):
                bad.append("STRINGS: %s is sized in dp" % sel)
    for f in ("sscameralight.h", "sscameralightctl.h", "sscameralightctl.cpp"):
        if f not in cmake:
            bad.append("CMAKE: %s is not in the viewer's sources" % f)
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: camera lighting tests not run")
        result.summary = "not run"
        return
    with tempfile.TemporaryDirectory() as tmp:
        for flags, tag in (([], "plain"), (["-ffast-math"], "fast-math")):
            exe = os.path.join(tmp, "test_camera_light_" + tag)
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview")]
                               + flags + [ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail("%s: %s%s" % (tag, r.stdout, r.stderr))
                return
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "tests pass (plain and fast-math); Lighting follows decision 9.4"
