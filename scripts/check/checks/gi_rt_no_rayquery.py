"""Regression guard (#1713 A7, #1678 REVISION rule 1): no ray query in a GI / RT-reflection module but the tracers.

rt-plan-3's fused GI + RT LIGHT walked its shadow rays inline and hung the owner's RTX 5090; the plan's rule since: every
ray of a shading kernel is a REQUEST the walk traces (agents/claude_rt_kernel_unification_plan.md, REVISION 2026-11-24).
hit-no-rayquery holds the shared hit stages to it. This check holds the WHOLE GI / RT-reflection family to it: every
module regen_world_spv.py builds with -DCLEAN_GI_TRACE, or for the RT reflection passes (11 with -DCLEAN_RT_LIST, 12,
14, 16), compiled as the manifest builds it (glslc -O) and disassembled:
  TRACERS   the walk / trace stages the plan allows -- they must hold OpRayQuery* (else their rays are lost);
  DEBT      the fused tracing + shading kernels the plan has NOT replaced yet, each named with what it traces. They may
            hold ray queries; one that reaches none must leave the list (the debt is paid). A new module is never
            added here to pass: queue its rays (REQ -> WALK) instead;
  every other module of the family: no OpRayQuery* instruction.
(#1713 A7) The fused GI LAYER kernel (kWorldDeferGiLayerSpv, 325k words: a camera ray + a GI ray + the full hit shading
inline) was such a kernel: its receivers now ride the GI's hit wavefront (TRACE's layer mode -> the shared stages ->
CHG-TAG's layer finish), and rt-plan-deleted keeps the module deleted.
The hang-beacon twins (*BcSpv) mirror their kernels and are not compiled here.
"""
import os
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

NAME = "gi-rt-no-rayquery"
STAGE = "source"
DESCRIPTION = "GI / RT-reflection modules: OpRayQuery* only in the plan's tracers (+ the named fused debt)"
GUARDS = ("A GI or RT-reflection shading kernel that traces inline again -- the rt-plan-3 NVIDIA hang's pattern (#1678 "
          "REVISION rule 1); the fused GI LAYER kernel coming back in another module (#1713 A7).")

TRACERS = (
    "kWorldDeferVisWalkSpv",       # the visibility queue's walk: every shared hit request
    "kWorldHitLayersSpv",          # the shared LAYERS: the blend layers along the consumer's ray
    "kWorldDeferRtSplitTraceSpv",  # RT TRACE: the reflection rays, RT FRONT's camera rays, the probe faces' rays
    "kWorldDeferGiSplitTraceSpv",  # the GI split's TRACE: the texels' fresh rays
    "kWorldDeferGiSplitTraceLayerSpv",  # (#1713 A7) its layer binary: the GI layer receivers' fresh rays
)
DEBT = {}
_RT_PASSES = ("-DCLEAN_DEFER_PASS=12", "-DCLEAN_DEFER_PASS=14", "-DCLEAN_DEFER_PASS=16")


def _family(entry):
    if entry[2].endswith("BcSpv") or len(entry) < 4:
        return False
    flags = entry[3]
    if "-DCLEAN_GI_TRACE" in flags:
        return True
    if "-DCLEAN_DEFER_PASS=11" in flags and "-DCLEAN_RT_LIST" in flags:
        return True
    return any(f in flags for f in _RT_PASSES)


def run(ctx, result):
    glslc = os.environ.get("GLSLC") or shutil.which("glslc")
    dis = shutil.which("spirv-dis")
    if not glslc or not dis:
        result.warn("no glslc / spirv-dis: the GI / RT modules not checked")
        result.summary = "skipped (tools)"
        return
    vk = ctx.path("indra/vkclean")
    sys.path.insert(0, vk)
    try:
        import regen_world_spv as regen
    finally:
        sys.path.pop(0)
    entries = [e for e in regen.SHADERS if _family(e)]
    names = {e[2] for e in entries}
    fails = ["%s: missing from the manifest (update this check)" % n for n in sorted((set(TRACERS) | set(DEBT)) - names)]
    tmp = tempfile.mkdtemp(prefix="gi-rt-no-rq-")

    def build(entry):
        path, stage, flags = regen.variant(entry)
        out = os.path.join(tmp, entry[2] + ".spv")
        r = subprocess.run([glslc, "--target-env=vulkan1.3", "-O", "-fshader-stage=" + stage, *flags, path, "-o", out],
                           capture_output=True, text=True, cwd=os.path.dirname(path))
        if r.returncode:
            return entry[2], None, r.stderr[-2000:]
        d = subprocess.run([dis, out], capture_output=True, text=True)
        return entry[2], d.stdout.count("OpRayQuery"), None

    try:
        with ThreadPoolExecutor(max_workers=max(1, os.cpu_count() or 1)) as ex:
            res = list(ex.map(build, entries))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    clean, traced, debt = 0, [], []
    for name, rq, err in res:
        if err is not None:
            fails.append("%s: glslc failed:\n%s" % (name, err))
            continue
        if name in TRACERS:
            if not rq:
                fails.append("%s: no ray query -- the tracer traces nothing (its rays are lost?)" % name)
            traced.append("%s rq=%d" % (name[6:-3], rq))
        elif name in DEBT:
            if not rq:
                fails.append("%s: no ray query any more -- the debt is paid: remove it from DEBT" % name)
            debt.append("%s rq=%d (%s)" % (name[6:-3], rq, DEBT[name]))
        elif rq:
            fails.append("%s: %d OpRayQuery* instructions in a GI / RT shading module -- queue the rays (REQ -> WALK), "
                         "rule 1 of agents/claude_rt_kernel_unification_plan.md REVISION" % (name, rq))
        else:
            clean += 1
    if fails:
        result.fail("\n".join(fails))
        return
    result.summary = "%d modules ray-free; tracers: %s; fused debt: %s" % (clean, ", ".join(sorted(traced)),
                                                                          ", ".join(sorted(debt)) if debt else "none")
