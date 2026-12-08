"""Regression guard for camera mode's AF point (indra/newview/sscamerafocusmark.h, #703, decision 9).

Compiles scripts/check/test_camera_af_point.cpp with the host C++ compiler and runs it: the AF point has one
neutral look at rest, focused or not, still or moving; it is heavier with "AF-L" only while focus is locked;
while a focus is held it sits where the focused point is in the frame (at the edge, dimmed, when that point is
outside it); B focuses at the pointer on the picture, else at the AF point.

Source rules:
  LOOK   sscameraview.cpp draws the AF point through sscamaf::look, and no #af rule uses the accent (rules 5.5,
         10.5: a mark on the world uses the finder's own tokens; a state that is on is never an accent border).
  TRACK  sscameramodel.cpp moves the AF point through sscamaf::tracks / sscamaf::project, and camera mode asks
         for it every frame (SSCameraModel::trackAfPoint).
  AFON   sscameramode.cpp's B (camera_af_on) picks its place through sscamaf::afOnTarget.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "camera-af-point"
STAGE = "source"
DESCRIPTION = "camera mode's AF point: neutral look, AF-L heavier, follows the held focus, B at the pointer (tests)"
GUARDS = "The AF point turning accent when focused, showing a place the depth of field is not on, or B not moving it."

HEADER = "indra/newview/sscamerafocusmark.h"
TEST = "scripts/check/test_camera_af_point.cpp"
VIEW = "indra/newview/sscameraview.cpp"
MODEL = "indra/newview/sscameramodel.cpp"
MODE = "indra/newview/sscameramode.cpp"


def _code(ctx, rel):
    """The file without comments ("" when it is missing)."""
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return re.sub(r"//[^\n]*|/\*.*?\*/", "", f.read(), flags=re.S)
    except OSError:
        return ""


def source_rules(ctx):
    bad = []
    view = _code(ctx, VIEW)
    if '#include "sscamerafocusmark.h"' not in view or "sscamaf::look(" not in view:
        bad.append("LOOK: %s must include sscamerafocusmark.h and draw the AF point through sscamaf::look" % VIEW)
    for m in re.finditer(r"(#af[^{\n]*)\{([^}]*)\}", view):
        if "$accent" in m.group(2):
            bad.append("LOOK: '%s' uses the accent; the AF point keeps the finder's tokens (rules 5.5, 10.5)" % m.group(1).strip())
    model = _code(ctx, MODEL)
    if "sscamaf::tracks(" not in model or "sscamaf::project(" not in model:
        bad.append("TRACK: %s must move the AF point through sscamaf::tracks and sscamaf::project" % MODEL)
    mode = _code(ctx, MODE)
    if "trackAfPoint(" not in mode:
        bad.append("TRACK: %s must call SSCameraModel::trackAfPoint every frame" % MODE)
    m = re.search(r'matches\("camera_af_on".*?\n    \}', mode, re.S)
    if not m or "sscamaf::afOnTarget(" not in m.group(0):
        bad.append("AFON: %s's camera_af_on must choose its place through sscamaf::afOnTarget" % MODE)
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: AF point tests not run")
        result.summary = "not run"
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_camera_af_point")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                            ctx.path(TEST), "-o", exe], capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "tests pass, the view, model and B use the tested rules"
