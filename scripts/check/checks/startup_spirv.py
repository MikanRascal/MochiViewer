"""THE LOGIN COMPILE SET's SPIR-V sizes (#1678: AMD RDNA1/2 on Windows runs out of memory compiling the renderer's
uber shaders at login -- the driver takes 6-12 GB per ~0.7-1M-word module; the compile governor admits one heavy at a
time, so the login's PEAK is the largest module it compiles).

The table below is every shader module over ~150k SPIR-V words that a default login compiles (the world batch, the
#1411 upgrade group, the login spec set) or that the first in-world frames compile under default settings (WBOIT
mode 2, the split transparency), with a ceiling a little over its size today. This check compiles them as
regen_world_spv.py does and fails when one grows past its ceiling, or when a deleted module (the forward-lit uber FS
family, #1678: the planar mirror is a deferred chain, the probes draw the capture FS) is built again. MODULE_LIMIT is the target: anything still above it is a known next target (the report's
inventory), never a new one -- a module joining the login set adds a row here and must stay under it.
"""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

NAME = "startup-spirv"
STAGE = "source"
DESCRIPTION = "no login / first-frame shader module grows past its ceiling; the forward-lit uber FS never at login"
GUARDS = ("#1678: AMD's compiler OOMs on the 0.7-1M-word forward-lit uber shaders at login; a module growing (a "
          "second inlined lightSurface call site added +250k words to the deferred uber kernel on 2026-11-22) or the "
          "forward-lit family returning to the login set raises the peak again.")

MODULE_LIMIT = 300000
# symbol: (ceiling words, when, why it is that big / what would shrink it)
LOGIN_SET = {
    "kWorldWaterFragSpv":         (318000, "login gate + spec set", "forward lighting + water optics in one FS (#1713: the sky prefix and the miss sky are tables; next the camera medium's far field): split reflection / refraction into compute"),
    "kWorldPartFragSpv":          (305000, "upgrade group + spec set", "per-pixel particle forward lighting (#1713: the sky prefix is a table): light per particle (PartFragLit) only"),
    "kWorldSkyFragSpv":           (200000, "login gate", "clouds + the camera medium (cmAt: clouds, horizon water, volumetric clouds) in one FS (#1713: the sky prefix is a table): the medium's far field as a table next"),
    "kWorldWaterCapFragSpv":      (214000, "upgrade group + spec set", "the water FS for probe captures (#1713: the sky prefix and the miss sky are tables): share the capture's deferred path"),
    "kWorldDeferAuxBaseSpv":      (145000, "upgrade group + spec set", "the unified 2-pass auxiliary deferred BASE (8x8, zero shared memory; planar mirror, split transparency front layer, debug/fallback): replaces the retired deferred uber kernel"),
    "kWorldDeferAuxLocalSpv":     (45000,  "upgrade group + spec set", "the unified 2-pass auxiliary deferred LOCAL (16x16 local + projector pass; skipped when 0 lights): replaces the retired deferred uber kernel"),
    "kWorldPartFragLitSpv":       (210000, "login gate", "the particles' lit FS (#1713: the sky prefix is a table): the camera medium per particle"),
    "kWorldFragCapSpv":           (225000, "upgrade group + spec set", "the probe capture FS (#1713: the miss sky is a table): the deferred probe capture path"),
    "kWorldMediumApplySpv":       (100000, "first frame (physical sky medium)", "the medium apply (#1713: the sky prefix is a table): specialise by medium kind"),
    "kWorldDeferBaseSpv":      (170000, "upgrade group + spec set", "the feature split's BASE (#1713: main view only, the view tests constants; + the split's signal debug views)"),
    "kWorldBsVolumeSpv":          (178000, "first frame (split transparency)", "the split's volume: forward light walk per cell"),
    "kWorldFragBsFrontSpv":       (142000, "first frame (split transparency)", "the split's front surface: the material decode"),
}
# Never in the login set (lazy: the first frame that needs them -- a planar mirror; #1678: every alpha frame is the
# split's, VR / snapshots / orthographic views included).
NEVER_AT_LOGIN = ("kWorldFragBlendSpv", "kWorldFragBlendRtSpv", "kWorldBsLightSpv",
                  "kWorldBsLightRtSpv", "kWorldFragMbShadeSpv", "kWorldFragMbShadeCheapSpv", "kWorldOitResolveLitFragSpv",
                  "kWorldOitResolveLitRtFragSpv", "kWorldFragOitAccumSpv", "kWorldFragOitAccumRtSpv")
# Gone for good (#1678): WBOIT's modules, MBOIT's lit shade tiers, the forward-lit blend FS family and the forward lit
# uber FS itself (plain / ray-query / both wire twins: the planar mirror's deferred chain replaced its last user) -- a
# regen entry for any of them fails.
DELETED = ("kWorldBsLightSpv", "kWorldBsLightRtSpv", "kWorldFragMbShadeSpv", "kWorldFragMbShadeCheapSpv",
           "kWorldFragMbShadeRtSpv", "kWorldOitResolveLitFragSpv", "kWorldOitResolveLitRtFragSpv", "kWorldOitResolveFragSpv",
           "kWorldFragOitAccumSpv", "kWorldFragOitAccumRtSpv", "kWorldFragOitGbufSpv", "kWorldOitTilesSpv",
           "kWorldOitTileVertSpv", "kWorldFragBlendSpv", "kWorldFragBlendRtSpv", "kWorldFragBlendWireSpv",
           "kWorldFragBlendRtWireSpv", "kWorldFragSpv", "kWorldFragRtSpv", "kWorldFragWireSpv", "kWorldFragRtWireSpv",
           # (#1713) the plain split's COMBINE and its clock twin: the feature split's BASE + LOCAL is the split's
           # lighting step, BASE draws its signal debug views
           "kWorldDeferCombineSpv", "kWorldDeferCombineClockSpv",
           # (#1713) the split is the main view's only lighting: the uber frames' RT pre-trace (pass 12) and the VR GI
           # uber twin (VR GI lights split: BASE's stereo twin kWorldDeferBaseGiVrSpv) are gone
           "kWorldDeferRtPreTraceSpv", "kWorldDeferredLightGiVrSpv",
           # deferred uber kernel retired: replaced by unified 2-pass kWorldDeferAuxBaseSpv + kWorldDeferAuxLocalSpv
           "kWorldDeferredLightSpv", "kWorldDeferredLightClockSpv")


def run(ctx, result):
    bad = []
    for n in NEVER_AT_LOGIN:
        if n in LOGIN_SET:
            bad.append(n + " is listed in the login set (it must compile lazily, never at login)")
    for n, (ceil, _w, _why) in LOGIN_SET.items():
        if ceil > MODULE_LIMIT and n not in ("kWorldWaterFragSpv", "kWorldPartFragSpv",
                                             "kWorldSkyFragSpv", "kWorldWaterCapFragSpv",
                                             "kWorldPartFragLitSpv"):
            bad.append(n + ": a new login module over %d words" % MODULE_LIMIT)
    vk = ctx.path("indra/vkclean")
    sys.path.insert(0, vk)
    try:
        import regen_world_spv as regen
    finally:
        sys.path.pop(0)
    idx = {e[2]: e for e in regen.SHADERS}
    built = set(idx) | {e[2] for e in getattr(regen, "DEV_SHADERS", [])}   # (the developer-only variants too)
    for n in DELETED:
        if n in built:
            bad.append(n + " is built again (deleted -- WBOIT / MBOIT's lit shade / the old stage C / the forward-lit blend FS"
                           " (#1678); the plain split's COMBINE (#1713))")
    missing = [n for n in LOGIN_SET if n not in idx]
    for n in missing:
        bad.append("regen_world_spv.py builds no " + n + " (update this table)")
    glslc = os.environ.get("GLSLC") or shutil.which("glslc")
    if not glslc:
        for b in bad: result.fail(b)
        if not bad:
            result.warn("no glslc: the sizes not measured (the table checked)")
            result.summary = "table only"
        return

    def compile_one(n):
        path, stage, flags = regen.variant(idx[n])
        with tempfile.TemporaryDirectory() as td:
            out = os.path.join(td, "o.spv")
            r = subprocess.run([glslc, "--target-env=vulkan1.3", "-O", "-fshader-stage=" + stage, *flags, path, "-o", out],
                               capture_output=True, text=True)
            if r.returncode:
                return n, None, r.stderr[:2000]
            return n, os.path.getsize(out) // 4, None

    with ThreadPoolExecutor(max_workers=max(1, os.cpu_count() or 1)) as ex:
        res = list(ex.map(compile_one, [n for n in LOGIN_SET if n in idx]))
    over = []
    peak = (0, "")
    for n, words, err in res:
        if words is None:
            bad.append("%s does not compile:\n%s" % (n, err)); continue
        ceil = LOGIN_SET[n][0]
        if words > ceil:
            bad.append("%s is %d SPIR-V words, over its ceiling %d (%s): the login compile peak grows" % (n, words, ceil, LOGIN_SET[n][2]))
        if words > MODULE_LIMIT:
            over.append("%s %dk" % (n, words // 1000))
        peak = max(peak, (words, n))
    for b in bad: result.fail(b)
    if not bad:
        result.summary = "login peak %s %dk words; %d known modules over %dk: %s" % (
            peak[1], peak[0] // 1000, len(over), MODULE_LIMIT // 1000, ", ".join(over))
