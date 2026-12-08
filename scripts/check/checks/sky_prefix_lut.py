"""THE SKY-PREFIX LUT (#1713 A3-A5): no sky consumer evaluates the camera medium's sky prefix per pixel any more.

skyColor() under the physical sky is the Hillaire sky-view table plus the camera medium's finite air prefix
(clean_medium.glsl cmSkyPrefix for a view's eye, cmCachedSkyPrefix for the planar mirror's). Inlined at every
skyColor() of the sky, water, capture water, both particle FS and the medium apply, that prefix -- an eight-slab
march outside the froxel grid -- was ~110-155k SPIR-V words of each module (2026-11-25). It is now a per-frame
table by direction (clean_sky_prefix_lut.comp) that physkySky reads with two taps (skyPrefixApply).

This check pins:
  * the regen manifest: the six default modules are built without CLEAN_SKY_PREFIX_INLINE, their retired A/B twins
    (k*InlineSpv) and RenderVKSkyPrefixInline are gone, and the bake is built;
  * the default modules' preprocessed source calls neither cmSkyPrefix nor cmCachedSkyPrefix and reads the table
    (skyPrefixApply);
  * the renderer builds those modules only through vkSkyPrefixSpv (llcleanskyprefixvk.h): no other C++ file names
    their SPIR-V symbols, and no file names the retired inline twins;
  * the CPU parity reference (scripts/check/test_sky_prefix_lut.py): the shipped 384 x 192 RGBA16F table against
    the per-pixel evaluation, within its tolerance.
The modules' word ceilings are startup-spirv's (lowered with this change).
"""
import importlib.util
import io
import os
import re
import shutil
import subprocess
import sys
import unittest
from concurrent.futures import ThreadPoolExecutor

NAME = "sky-prefix-lut"
STAGE = "source"
DESCRIPTION = ("the sky / water / particle / medium-apply modules read the sky-prefix table (no per-pixel "
               "cmSkyPrefix / cmCachedSkyPrefix, inline twins removed); the renderer selects them through "
               "vkSkyPrefixSpv; CPU parity")
GUARDS = ("#1713: the camera medium's eight-slab sky prefix inlined again at every skyColor() of six modules "
          "(~110-155k SPIR-V words each, the sky pass 3.8 ms at 4K on a 7900 XTX), a retired per-pixel inline twin "
          "returning to regen_world_spv.py, or the table drifting from the per-pixel sky.")

_MODULES = ("kWorldSkyFragSpv", "kWorldSkyMirrorFragSpv", "kWorldWaterFragSpv", "kWorldWaterCapFragSpv",
            "kWorldPartFragSpv", "kWorldPartFragLitSpv", "kWorldMediumApplySpv")
_BAKE = "kWorldSkyPrefixLutSpv"
_FLAG = "-DCLEAN_SKY_PREFIX_INLINE"
_CALL = re.compile(r"\b(cmSkyPrefix|cmCachedSkyPrefix)\s*\(")
_DEF = re.compile(r"\bvec3\s+(cmSkyPrefix|cmCachedSkyPrefix)\s*\(")


def _twin(sym):
    return sym[:-3] + "InlineSpv"


def run(ctx, result):
    vk = ctx.path("indra/vkclean")
    sys.path.insert(0, vk)
    try:
        import regen_world_spv as regen
    finally:
        sys.path.pop(0)
    idx = {e[2]: e for e in regen.SHADERS}
    built = set(idx) | {e[2] for e in getattr(regen, "DEV_SHADERS", [])}
    bad = []
    for sym in _MODULES:
        if sym not in idx:
            bad.append(sym + ": missing from regen_world_spv.py"); continue
        if _FLAG in (idx[sym][3] if len(idx[sym]) > 3 else []):
            bad.append(sym + ": the default build carries " + _FLAG)
        t = _twin(sym)
        if t in built:
            bad.append(t + ": the retired per-pixel A/B twin is back in regen_world_spv.py")
    if _BAKE not in idx:
        bad.append(_BAKE + ": the bake is missing from regen_world_spv.py")

    with open(ctx.path("indra/newview/app_settings/settings.xml"), encoding="utf-8", errors="replace") as f:
        if "RenderVKSkyPrefixInline" in f.read():
            bad.append("settings.xml: RenderVKSkyPrefixInline is back (the temporary A/B setting was removed)")

    # The renderer: only llcleanskyprefixvk.cpp names the six modules' symbols, and no file names the retired twins.
    vkgfx = ctx.path("indra/newview/vkgfx")
    mod_re = re.compile(r"\b(" + "|".join(_MODULES) + r")\b")
    twin_re = re.compile(r"\b(" + "|".join(_twin(s) for s in _MODULES) + r")\b")
    for fn in sorted(os.listdir(vkgfx)):
        if not fn.endswith((".cpp", ".h")):
            continue
        with open(os.path.join(vkgfx, fn), encoding="utf-8", errors="replace") as f:
            for n, line in enumerate(f, 1):
                m = twin_re.search(line)
                if m:
                    bad.append("%s:%d names retired inline twin %s" % (fn, n, m.group(1)))
                if not fn.startswith("llcleanskyprefixvk."):
                    m = mod_re.search(line)
                    if m:
                        bad.append("%s:%d names %s: build the module through vkSkyPrefixSpv (llcleanskyprefixvk.h)" % (fn, n, m.group(1)))

    # The preprocessed sources (cheap: glslc -E).
    glslc = os.environ.get("GLSLC") or shutil.which("glslc")
    if glslc:
        def pre(sym):
            path, stage, flags = regen.variant(idx[sym])
            r = subprocess.run([glslc, "-E", "--target-env=vulkan1.3", "-fshader-stage=" + stage,
                                *[f for f in flags if f.startswith(("-D", "-I"))], path],
                               capture_output=True, text=True)
            return sym, r.returncode, r.stdout, r.stderr[:1500]

        want = [s for s in _MODULES if s in idx]
        with ThreadPoolExecutor(max_workers=max(1, min(12, os.cpu_count() or 1))) as ex:
            for sym, rc, text, err in ex.map(pre, want):
                if rc:
                    bad.append("%s: glslc -E failed:\n%s" % (sym, err)); continue
                calls = len(_CALL.findall(text)) - len(_DEF.findall(text))
                if calls > 0:
                    bad.append("%s: %d per-pixel cmSkyPrefix / cmCachedSkyPrefix call(s): read the sky-prefix table" % (sym, calls))
                if "skyPrefixApply(" not in text:
                    bad.append(sym + ": does not read the sky-prefix table (skyPrefixApply)")
    else:
        result.warn("no glslc: the preprocessed sources not checked")

    # The CPU parity reference.
    spec = importlib.util.spec_from_file_location("sky_prefix_lut_parity", ctx.path("scripts/check/test_sky_prefix_lut.py"))
    mod = importlib.util.module_from_spec(spec)
    try:
        spec.loader.exec_module(mod)
    except ImportError as e:   # (numpy)
        result.warn("the parity reference did not load (%s): not run" % e)
        mod = None
    tests = 0
    if mod is not None:
        out = io.StringIO()
        checked = unittest.TextTestRunner(stream=out).run(unittest.defaultTestLoader.loadTestsFromModule(mod))
        tests = checked.testsRun
        if not checked.wasSuccessful():
            bad.append("the CPU parity reference failed:\n" + out.getvalue())
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "%d modules on the table, 0 inline twins, %d parity tests" % (len(_MODULES), tests)
