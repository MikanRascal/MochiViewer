"""RmlUi draws a rounded corner as a curve, not a bevel (#703).

The owner saw the focused search field of the command surface (Ctrl+K) with cut-off, stepped corners:
its 1 px accent outline ran straight along the edges and broke into steps at each curve, though the
interface layer is multisampled (rmlui-msaa). RmlUi 6.3's GeometryBackgroundBorder::GetNumPoints gives a
corner 3 + R / 6 points: the kit's 6 dp control radius at UI scale 1 is four points, three 30-degree
chords, the middle one a 45-degree bevel 0.2 px inside the curve. A 1 px border traces that polygon, so
no anti-aliasing could round it. Every rounded box drawn by RmlUi (fields, selects, menu rows, popovers)
takes its points from the same function.

Compiles scripts/check/test_rmlui_arc_points.cpp against the function as the patch leaves it (chords
within 1/16 px of the circle; a 1 dp border's corner within 0.1 coverage of the true curve at UI scales
1 - 2), and against upstream's, which must fail (the test tells them apart).

Source rules:
  ARC     PatchRmlUiArcPoints.cmake replaces GetNumPoints, pinned by the source's digests before (after the
          border radius patch) and after, and RmlUi.cmake applies it after PatchRmlUiBorderRadius.cmake.
          Applied to a pristine 6.3 copy (the radius patch then this one, and both again as a reconfigure does) when this machine
          has one in a configured build tree.
"""
import glob
import hashlib
import os
import re
import shutil
import subprocess
import tempfile

NAME = "rmlui-arc-points"
STAGE = "source"
DESCRIPTION = "RmlUi's rounded corners are curves (enough arc points for a 1 px border): patch wired, pinned, applies; arc tests pass"
GUARDS = "#703: a focused field's 1 px accent outline looked cut off and stepped at its corners (a 4-point arc bevelled them)."

ARC = "indra/cmake/PatchRmlUiArcPoints.cmake"
RADII = "indra/cmake/PatchRmlUiBorderRadius.cmake"
RMLUI = "indra/cmake/RmlUi.cmake"
TEST = "scripts/check/test_rmlui_arc_points.cpp"
PRISTINE = "aa984f55603c900d98c37d8aba756ff9121e4bffd89dc1061fb95da84ef6453d"
ARC_BEFORE = "99cd961d9f58b14c915b32b7cc27c56ab3b7aeb5734f7bde9ecbadcd103b120c"  # after the radius patch
ARC_AFTER = "aaf92b496f77f56bc0ee1b9b8a90b7c73cb99baa132e0347da5a3e2fa107680a"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8") as f:
            return f.read()
    except OSError:
        return ""


def _bodies(text):
    """The patch's (needle, fixed) GetNumPoints texts."""
    needle = re.search(r"set\(_needle \[=\[(.*?)\]=\]\)", text, re.S)
    fixed = re.search(r"set\(_fixed \[=\[(.*?)\]=\]\)", text, re.S)
    return (needle.group(1) if needle else ""), (fixed.group(1) if fixed else "")


def source_rules(ctx):
    bad = []
    arc = _read(ctx, ARC)
    needle, fixed = _bodies(arc)
    if not arc or ARC_BEFORE not in arc or ARC_AFTER not in arc:
        bad.append("ARC: %s must replace GetNumPoints, pinned by digest before and after" % ARC)
    if "int GeometryBackgroundBorder::GetNumPoints(float R) const" not in needle or "Math::ACos(" not in fixed:
        bad.append("ARC: %s must replace upstream's GetNumPoints with a chord-tolerance count" % ARC)
    rmlui = _read(ctx, RMLUI)
    radius_at = rmlui.find('include("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/PatchRmlUiBorderRadius.cmake")')
    arc_at = rmlui.find('include("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/PatchRmlUiArcPoints.cmake")')
    if arc_at < 0 or radius_at < 0 or arc_at < radius_at:
        bad.append("ARC: %s must apply PatchRmlUiArcPoints.cmake after PatchRmlUiBorderRadius.cmake" % RMLUI)
    return bad


def arc_applies(ctx, result):
    """Both patches on a pristine RmlUi 6.3 copy, when this machine has one (a configured build tree)."""
    cmake = shutil.which("cmake")
    if not cmake:
        return []
    pristine = None
    for path in glob.glob(os.path.join(ctx.root, "..", "*", "build-*", "_deps", "rmlui-src", "Source", "Core", "GeometryBackgroundBorder.cpp")) + \
            glob.glob(os.path.join(ctx.root, "build-*", "_deps", "rmlui-src", "Source", "Core", "GeometryBackgroundBorder.cpp")):
        with open(path, "rb") as f:
            if hashlib.sha256(f.read()).hexdigest() == PRISTINE:
                pristine = path
                break
    if not pristine:
        result.warn("ARC: no pristine RmlUi 6.3 GeometryBackgroundBorder.cpp here: the patch's digests checked, not applied")
        return []
    with tempfile.TemporaryDirectory() as tmp:
        core = os.path.join(tmp, "Source", "Core")
        os.makedirs(core)
        shutil.copy(pristine, core)
        for script in (RADII, ARC, RADII, ARC):  # a configure, then a reconfigure: both patches again over their own output
            r = subprocess.run([cmake, "-DRMLUI_SOURCE_DIR=" + tmp, "-P", ctx.path(script)], capture_output=True, text=True)
            if r.returncode:
                return ["ARC: %s does not apply:\n%s" % (script, r.stdout + r.stderr)]
        with open(os.path.join(core, "GeometryBackgroundBorder.cpp"), "rb") as f:
            if hashlib.sha256(f.read()).hexdigest() != ARC_AFTER:
                return ["ARC: the patched GeometryBackgroundBorder.cpp is not the pinned result"]
    return []


def arc_tests(ctx, result):
    """The test against the patched function (passes) and upstream's (fails). None: not run."""
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: the arc tests not run")
        return None, []
    needle, fixed = _bodies(_read(ctx, ARC))
    if not needle or not fixed:
        return None, ["ARC: %s has no GetNumPoints texts to test" % ARC]
    outputs = {}
    with tempfile.TemporaryDirectory() as tmp:
        for name, body in (("patched", fixed), ("upstream", needle)):
            d = os.path.join(tmp, name)
            os.makedirs(d)
            with open(os.path.join(d, "rmlui_arc_rule.inc"), "w", encoding="utf-8") as f:
                f.write(body)
            exe = os.path.join(d, "test_rmlui_arc_points")
            c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", "-I" + d, ctx.path(TEST), "-o", exe],
                               capture_output=True, text=True)
            if c.returncode:
                return None, ["compile failed (%s):\n%s" % (name, c.stdout + c.stderr)]
            r = subprocess.run([exe], capture_output=True, text=True, timeout=60)
            outputs[name] = (r.returncode, r.stdout + r.stderr)
    bad = []
    if outputs["patched"][0]:
        bad.append("the patched GetNumPoints fails the arc tests:\n" + outputs["patched"][1])
    if not outputs["upstream"][0]:
        bad.append("upstream's GetNumPoints passes the arc tests: they no longer tell a bevelled corner from a curve")
    return outputs["patched"][1].strip(), bad


def run(ctx, result):
    if not os.path.exists(ctx.path(TEST)):
        result.fail("%s is missing" % TEST)
        return
    tested, bad = arc_tests(ctx, result)
    bad += source_rules(ctx) + arc_applies(ctx, result)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = (tested + "; " if tested else "") + "patch wired after the radius patch, pinned by digest"
