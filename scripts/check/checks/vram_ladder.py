"""Regression guard for the VRAM pressure ladder (indra/newview/vkgfx/llvrambudgetvk.{h,cpp}).

Compiles and runs the ladder's standalone fixtures with the host C++ compiler:
  - llvrambudgetvk_lines_test.cpp     the VRAM LINES ordering invariant and the per-tier table;
  - llvrambudgetvk_avatarrt_test.cpp  #1424 avatar RT bands: order, caps, settle waits;
  - llvrambudgetvk_pressure_test.cpp  an EXTERNAL budget (2026-11-25, RTX 5090: another
    application taking ~7.7 GB once a minute): short dips engage nothing, a long dip descends
    only as deep as needed, the ladder is back at 0 within tens of seconds of the budget
    returning, a usage low while targets are re-created restores nothing, real allocation
    failures still step down at once; BACKGROUND PAUSE (Input::paused): step-down only, one reduction in
    flight when nothing lands, no exhaustion / hard step, no restore while paused, recovery after resume.
Also a source guard: the renderer feeds the ladder the peer share alone (peerCap), so the rung
decisions window the driver's budget instead of the slow-rising smoothed one.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "vram-ladder"
STAGE = "source"
DESCRIPTION = "VRAM ladder fixtures: lines, avatar RT bands, external budget dips (llvrambudgetvk)"
GUARDS = ("The ladder ratcheting to 32-45 of 47 rungs under a budget another application took and returned "
          "once a minute, and never climbing back while ~20 GB was free (2026-11-25).")

TESTS = (
    "indra/newview/tests/llvrambudgetvk_lines_test.cpp",
    "indra/newview/tests/llvrambudgetvk_avatarrt_test.cpp",
    "indra/newview/tests/llvrambudgetvk_pressure_test.cpp",
)
LADDER = "indra/newview/vkgfx/llvrambudgetvk.cpp"
REN = "indra/newview/vkgfx/llcleanrenderervk.cpp"


def run(ctx, result):
    ren = open(ctx.path(REN), encoding="utf-8").read()
    if "in.peerCap = mShare.peerLimit()" not in ren:
        result.fail("budgetTick no longer passes the peer share alone (in.peerCap = mShare.peerLimit()): "
                    "the rung decisions would judge the smoothed OS budget again")
    if "takeExternalNote()" not in ren:
        result.fail("budgetTick no longer logs the external budget drop (takeExternalNote)")
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: VRAM ladder fixtures not run")
        result.summary = "source guard only (no compiler)"
        return
    inc = ctx.path("indra/newview/vkgfx")
    vkinc = ctx.path("indra/newview/vkgfx/third_party/vulkan/include")
    with tempfile.TemporaryDirectory() as tmp:
        for i, test in enumerate(TESTS):
            exe = os.path.join(tmp, "ladder_test_%d" % i)
            # (the vendored Vulkan headers first: a CI box's system headers can be older)
            c = subprocess.run([cxx, "-std=c++20", "-O1", "-Wall", "-Werror", "-I" + vkinc, "-I" + inc, ctx.path(test),
                                ctx.path(LADDER), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                # (llvrambudgetvk.h includes vk_device.h, which needs the Vulkan headers: a
                #  machine without them cannot run the fixtures -- not a failure of the ladder)
                if "vulkan" in c.stderr.lower() and ("no such file" in c.stderr.lower()
                                                     or "not found" in c.stderr.lower()):
                    result.warn("Vulkan headers not found: VRAM ladder fixtures not run")
                    result.summary = "source guard only (no Vulkan headers)"
                    return
                result.fail("%s: compile failed:\n%s%s" % (test, c.stdout, c.stderr))
                continue
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail("%s failed:\n%s%s" % (test, r.stdout, r.stderr))
    result.summary = "lines, avatar RT bands and external budget dips pass"
