"""Regression guard (#1678 REVISION rule 1): no ray query in a shading kernel of the shared hit wavefront.

rt-plan-3 merged the GI and RT-reflection hit shading into one LIGHT that walked its shadow rays inline: on the owner's
RTX 5090 (NVIDIA 615.78) that program hung the GPU for BOTH consumers (rounds 2-7: NV checkpoints TOP g_gi_hitlight /
BOTTOM g_gi_hitmat, and TOP g_defer_rtrefl_light / BOTTOM g_defer_rtrefl_mat), while its instrumented twin and AMD
survived. The known-good GI on that card had always shaded through the visibility queue (no ray query in its
HIT-LIGHT). Round 8 restores that boundary for every consumer: REQ queues the rays, DeferVisWalk traces them, LAYERS
gathers the blend layers, MISS / LIGHT resolve.

The check compiles the shared hit stages exactly as regen_world_spv.py builds them (glslc -O with their flags) and
disassembles them: MISS, MAT, REQ and LIGHT must hold no OpRayQuery* instruction, the walk must hold them (it is the
one tracer), and the shared LIGHT stays below RT LIGHT's 207k words (REVISION rule 2: the largest shading kernel).
(#1678 rt-plan-4) Steps 6 / 8 moved the front blend / water layer and the ray-traced probe faces onto the same stages:
their ray-free modules join the shading list (RT FRONT's resolve, the probe scatter), RT TRACE (which now walks the
front layer's and the probe faces' rays through its one walk call site) joins the tracers, and no shading module may
exceed HitMat's 160,047 words (the largest shading kernel before the steps).
"""
import os
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

NAME = "hit-no-rayquery"
STAGE = "source"
DESCRIPTION = "shared hit wavefront: no OpRayQuery* in MISS / MAT / REQ / LIGHT / RT FRONT / probe scatter; the walks trace; shading <= 160,047 words"
GUARDS = ("The rt-plan-3 GPU hang on NVIDIA (#1678 rounds 2-7): the merged GI + RT LIGHT with its shadow walks inline. "
          "A shading kernel that queries the TLAS again, or a LIGHT that grows past the RT LIGHT budget.")

_SHADING = ("kWorldHitMissSpv", "kWorldHitMatSpv", "kWorldHitReqSpv", "kWorldHitLightSpv", "kWorldDeferRtFrontSpv",
            "kWorldProbeScatterSpv", "kWorldHitMatReqSpv", "kWorldHitMatReqGiSpv", "kWorldHitLightGiSpv")   # (occ-wave B4 + GI-only)
_TRACERS = ("kWorldDeferVisWalkSpv", "kWorldHitLayersSpv", "kWorldDeferRtSplitTraceSpv")
_SHADING_MAX_WORDS = 160047   # (rule 2: HitMat before rt-plan-4 -- the largest shading kernel)
_LIGHT_MAX_WORDS = 207000


def run(ctx, result):
    glslc = os.environ.get("GLSLC") or shutil.which("glslc")
    dis = shutil.which("spirv-dis")
    if not glslc or not dis:
        result.warn("no glslc / spirv-dis: the shared hit stages not checked")
        result.summary = "skipped (tools)"
        return
    vk = ctx.path("indra/vkclean")
    sys.path.insert(0, vk)
    try:
        import regen_world_spv as regen
    finally:
        sys.path.pop(0)
    want = set(_SHADING + _TRACERS)
    entries = {e[2]: e for e in regen.SHADERS if e[2] in want}
    fails = ["%s: missing from the manifest" % n for n in sorted(want - set(entries))]
    tmp = tempfile.mkdtemp(prefix="hit-no-rq-")

    def build(name):
        path, stage, flags = regen.variant(entries[name])
        out = os.path.join(tmp, name + ".spv")
        r = subprocess.run([glslc, "--target-env=vulkan1.3", "-O", "-fshader-stage=" + stage, *flags, path, "-o", out],
                           capture_output=True, text=True, cwd=os.path.dirname(path))
        if r.returncode:
            return name, None, r.stderr[-2000:]
        words = os.path.getsize(out) // 4
        d = subprocess.run([dis, out], capture_output=True, text=True)
        return name, (words, d.stdout.count("OpRayQuery")), None

    try:
        with ThreadPoolExecutor(max_workers=max(1, os.cpu_count() or 1)) as ex:
            res = list(ex.map(build, [n for n in entries]))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    rows = []
    for name, wq, err in res:
        if err is not None:
            fails.append("%s: glslc failed:\n%s" % (name, err))
            continue
        words, rq = wq
        rows.append("%s %dw rq=%d" % (name[6:-3], words, rq))
        if name in _SHADING and rq:
            fails.append("%s: %d OpRayQuery* instructions -- a shading kernel traces (rule 1: queue the ray)" % (name, rq))
        if name in _TRACERS and not rq:
            fails.append("%s: no ray query -- the tracing stage traces nothing (the queue's rays are lost?)" % name)
        if name in _SHADING and words > _SHADING_MAX_WORDS:
            fails.append("%s: %d words > %d (rule 2: no shading kernel past the largest one before rt-plan-4)"
                         % (name, words, _SHADING_MAX_WORDS))
        if name == "kWorldHitLightSpv" and words >= _LIGHT_MAX_WORDS:
            fails.append("kWorldHitLightSpv: %d words >= %d (rule 2: the shared LIGHT stays below RT LIGHT)"
                         % (words, _LIGHT_MAX_WORDS))
    if fails:
        result.fail("\n".join(fails))
        return
    result.summary = ", ".join(sorted(rows))
