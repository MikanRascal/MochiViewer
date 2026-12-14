"""RmlUi's rounded box never overlaps its own curves after rounding radii to pixels (#703).

The maintainer saw a line through the L$ chip at 4K: RmlUi 6.3's ComputeBorderMetrics rounds each
scaled radius to a whole pixel, so a pill whose half height is a half pixel (UI scale 1.25 / 1.75 /
2.25) gets radii summing past its height; the background's fan folds over itself and a translucent
chip colour is drawn twice in a sliver, a line through its text.

Source rules:
  RADII    PatchRmlUiBorderRadius.cmake (included by RmlUi.cmake) rounds such a side's radii down,
           pinned by the source's digests before and after. Applied to a pristine 6.3 copy (twice:
           idempotent) when this machine has one in a configured build tree.
"""
import glob
import hashlib
import os
import shutil
import subprocess
import tempfile

NAME = "rmlui-border-radius"
STAGE = "source"
DESCRIPTION = "RmlUi's rounded boxes round overlapping radii down (no line through odd-height pills): patch wired, pinned and applies"
GUARDS = "A line through the L$ chip (or any pill) at UI scales 1.25, 1.75, 2.25 coming back."

RADII = "indra/cmake/PatchRmlUiBorderRadius.cmake"
RADII_BEFORE = "aa984f55603c900d98c37d8aba756ff9121e4bffd89dc1061fb95da84ef6453d"
RADII_AFTER = "99cd961d9f58b14c915b32b7cc27c56ab3b7aeb5734f7bde9ecbadcd103b120c"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8") as f:
            return f.read()
    except OSError:
        return ""


def source_rules(ctx):
    bad = []
    radii = _read(ctx, RADII)
    if not radii or RADII_BEFORE not in radii or RADII_AFTER not in radii or "Math::RoundDown(" not in radii:
        bad.append("RADII: %s must round a side's overlapping radii down, pinned by digest" % RADII)
    if 'include("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/PatchRmlUiBorderRadius.cmake")' not in _read(ctx, "indra/cmake/RmlUi.cmake"):
        bad.append("RADII: indra/cmake/RmlUi.cmake must apply PatchRmlUiBorderRadius.cmake")
    return bad


def radii_applies(ctx, result):
    """The patch on a pristine RmlUi 6.3 copy, when this machine has one (a configured build tree)."""
    cmake = shutil.which("cmake")
    if not cmake:
        return []
    pristine = None
    for path in glob.glob(os.path.join(ctx.root, "..", "*", "build-*", "_deps", "rmlui-src", "Source", "Core", "GeometryBackgroundBorder.cpp")) + \
            glob.glob(os.path.join(ctx.root, "build-*", "_deps", "rmlui-src", "Source", "Core", "GeometryBackgroundBorder.cpp")):
        with open(path, "rb") as f:
            if hashlib.sha256(f.read()).hexdigest() == RADII_BEFORE:
                pristine = path
                break
    if not pristine:
        result.warn("RADII: no pristine RmlUi 6.3 GeometryBackgroundBorder.cpp here: the patch's digests checked, not applied")
        return []
    with tempfile.TemporaryDirectory() as tmp:
        core = os.path.join(tmp, "Source", "Core")
        os.makedirs(core)
        shutil.copy(pristine, core)
        for _ in range(2):  # applied, then idempotent
            r = subprocess.run([cmake, "-DRMLUI_SOURCE_DIR=" + tmp, "-P", ctx.path(RADII)], capture_output=True, text=True)
            if r.returncode:
                return ["RADII: %s does not apply:\n%s" % (RADII, r.stdout + r.stderr)]
    return []


def run(ctx, result):
    bad = source_rules(ctx) + radii_applies(ctx, result)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "overlapping radii rounded down: patch wired and pinned by digest"
