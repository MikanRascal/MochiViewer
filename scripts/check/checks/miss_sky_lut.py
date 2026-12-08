"""THE MISS-SKY TABLE (#1713): no RT / GI / capture module marches the miss sky (cmBoundarySky) per ray any more.

A ray that leaves the scene -- an RT reflection's or a GI bounce's miss, a probe capture's boundary sky -- saw
clean_medium.glsl cmBoundarySky: 32 slabs of the physical air marched from the ray's origin to the sky boundary,
~4-6k SPIR-V words per inlined call and per ray at run time (249k words over 18 modules, 2026-11-25). It depends
only on the origin's altitude and the ray's direction, so clean_miss_sky_lut.comp bakes it into a direction x
altitude table that every consumer reads with one tap (clean_miss_sky.glsl cmMissSky).

This check pins:
  * no module reaches cmBoundarySky from main() except the bake (kWorldMissSkyLutSpv), which must (so the pin sees
    what it pins) -- every regen variant's preprocessed source;
  * the retired A/B twins (k*MissInlineSpv), -DCLEAN_MISS_SKY_INLINE, kMissSkyTwins, RenderVKMissSkyInline, and the
    module swap hook stay gone, while the consumers' optimised SPIR-V reads set 0 binding 74 and initMissSky() runs;
  * the table's shape agrees between the shader, the renderer and the CPU reference;
  * the CPU parity reference (scripts/check/test_miss_sky_lut.py): the shipped table against the per-ray march.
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

NAME = "miss-sky-lut"
STAGE = "source"
DESCRIPTION = ("the RT / GI / capture modules read the miss-sky table (no per-ray cmBoundarySky outside the bake; "
               "inline twins and RenderVKMissSkyInline removed); CPU parity")
GUARDS = ("#1713: the 32-slab miss-sky march inlined again into an RT / GI / capture module (~4-6k SPIR-V words per "
          "call, per ray at run time), a retired *MissInlineSpv A/B twin returning to regen_world_spv.py, "
          "or the table drifting from the per-ray march.")

_BAKE = "kWorldMissSkyLutSpv"
_FLAG = "-DCLEAN_MISS_SKY_INLINE"


def _flags(e):
    return list(e[3]) if len(e) > 3 else []


_KEYWORDS = {"if", "for", "while", "switch", "return", "layout", "else", "do"}
_FUNC_DEF = re.compile(r"\b([A-Za-z_]\w*)\s*\(([^;{}()]|\([^()]*\))*\)\s*\{")
_CALL = re.compile(r"\b([A-Za-z_]\w*)\s*\(")


def _reachable(text):
    """The functions reachable from main() in preprocessed GLSL (overloads merged by name)."""
    bodies = {}
    pos, n = 0, len(text)
    while True:
        m = _FUNC_DEF.search(text, pos)
        if not m:
            break
        j, depth = m.end() - 1, 0
        while j < n:
            if text[j] == "{":
                depth += 1
            elif text[j] == "}":
                depth -= 1
                if depth == 0:
                    break
            j += 1
        if m.group(1) not in _KEYWORDS:
            bodies.setdefault(m.group(1), []).append(text[m.end() - 1:j])
        pos = j + 1
    calls = {f: set(_CALL.findall(" ".join(b))) for f, b in bodies.items()}
    seen, todo = set(), ["main"]
    while todo:
        f = todo.pop()
        if f in seen or f not in calls:
            continue
        seen.add(f)
        todo.extend(calls[f])
    return seen


def _reads_binding(words, dset, binding):
    """The module declares (keeps, after -O) a resource at (dset, binding): OpDecorate DescriptorSet / Binding."""
    sets, binds, i = {}, {}, 5
    while i < len(words):
        wc, op = words[i] >> 16, words[i] & 0xffff
        if wc == 0:
            break
        if op == 71 and wc >= 4:   # OpDecorate target decoration literal
            if words[i + 2] == 34:
                sets[words[i + 1]] = words[i + 3]
            elif words[i + 2] == 33:
                binds[words[i + 1]] = words[i + 3]
        i += wc
    return any(binds.get(t) == binding for t, s_ in sets.items() if s_ == dset)


def _define(text, name):
    m = re.search(r"#define\s+" + name + r"\s+(-?[0-9.]+)", text)
    return float(m.group(1)) if m else None


def run(ctx, result):
    vk = ctx.path("indra/vkclean")
    sys.path.insert(0, vk)
    try:
        import regen_world_spv as regen
    finally:
        sys.path.pop(0)
    bad = []
    entries = list(regen.SHADERS) + list(getattr(regen, "DEV_SHADERS", []))
    idx = {e[2]: e for e in entries}
    dev_syms = {e[2] for e in getattr(regen, "DEV_SHADERS", [])}
    if _BAKE not in idx:
        bad.append(_BAKE + ": the bake is missing from regen_world_spv.py")
    for e in entries:
        sym = e[2]
        if sym.endswith("MissInlineSpv"):
            bad.append(sym + ": the retired per-ray A/B twin is back in regen_world_spv.py")
        if _FLAG in _flags(e):
            bad.append(sym + ": carries retired flag " + _FLAG)
    regen_src = open(ctx.path("indra/vkclean/regen_world_spv.py"), encoding="utf-8").read()
    for retired in ("MISS_SKY_CONSUMERS", "kMissSkyTwins", "VkMissSkyTwin"):
        if retired in regen_src:
            bad.append("regen_world_spv.py still defines retired symbol " + retired)
    with open(ctx.path("indra/newview/app_settings/settings.xml"), encoding="utf-8", errors="replace") as f:
        if "RenderVKMissSkyInline" in f.read():
            bad.append("settings.xml: RenderVKMissSkyInline is back (the temporary A/B setting was removed)")

    # Who marches and who reads, from every variant: the preprocessed source's call graph from main()
    # (cmBoundarySky reachable = a per-ray march; conservative -- a constant-folded branch still counts), then
    # the optimised SPIR-V of the cmMissSky candidates (a consumer = its module keeps the table, set 0 binding 74).
    found = set()
    glslc = os.environ.get("GLSLC") or shutil.which("glslc")
    if glslc:
        def pre(e):
            path, stage, flags = regen.variant(e)
            r = subprocess.run([glslc, "-E", "--target-env=vulkan1.3", "-fshader-stage=" + stage,
                                *[f for f in flags if f.startswith(("-D", "-I"))], path],
                               capture_output=True, text=True)
            if r.returncode:
                return e, None, r.stderr[:1500]
            return e, _reachable(r.stdout), None

        candidates = []
        with ThreadPoolExecutor(max_workers=max(1, min(16, os.cpu_count() or 1))) as ex:
            for e, reach, err in ex.map(pre, entries):
                sym = e[2]
                if err is not None:
                    bad.append("%s: glslc -E failed:\n%s" % (sym, err)); continue
                if sym == _BAKE:
                    if "cmBoundarySky" not in reach:
                        bad.append(sym + ": does not march cmBoundarySky (the bake must)")
                    continue
                if "cmBoundarySky" in reach:
                    bad.append(sym + ": marches cmBoundarySky per ray: read the miss-sky table (cmMissSky)")
                if "cmMissSky" in reach and sym not in dev_syms:
                    candidates.append(e)
        sys.path.insert(0, vk)
        try:
            import spvbuild
        finally:
            sys.path.pop(0)
        cache = os.path.join(os.path.expanduser("~"), ".cache", "slipstream-spv-check")
        words = spvbuild.compile_many([regen.variant(e) for e in candidates], cache)
        spvbuild.prune_cache(cache)   # (one entry per live candidate: no growth across shader edits)
        found = {e[2] for e, w in zip(candidates, words) if _reads_binding(w, 0, 74)}
        if not found:
            bad.append("no module reads the miss-sky table (set 0 binding 74)")
    else:
        result.warn("no glslc: the sources not checked")

    # The renderer: no retired twin / swap references remain, and initMissSky() runs at init.
    vkgfx = ctx.path("indra/newview/vkgfx")
    retired_re = re.compile(r"\b(kWorld\w+MissInlineSpv|kMissSkyTwins|VkMissSkyTwin|vkMissSkySwap|vkMissSkyInstallSwap|vkMissSkyInline|vkMissSkyForceInline|vkPipelineSetModuleSwap)\b")
    for fn in sorted(os.listdir(vkgfx)):
        if not fn.endswith((".cpp", ".h")):
            continue
        with open(os.path.join(vkgfx, fn), encoding="utf-8", errors="replace") as f:
            text = f.read()
        m = retired_re.search(text)
        if m:
            bad.append("%s names retired miss-sky inline symbol %s" % (fn, m.group(1)))
    if "initMissSky();" not in open(os.path.join(vkgfx, "llcleanrenderervk.cpp"), encoding="utf-8").read():
        bad.append("the renderer's init does not set the miss-sky table up (initMissSky)")

    # The table's shape: shader = renderer = CPU reference.
    with open(ctx.path("indra/vkclean/shaders/clean_miss_sky.glsl"), encoding="utf-8") as f:
        glsl = f.read()
    with open(os.path.join(vkgfx, "llcleanrenderervk.h"), encoding="utf-8") as f:
        hdr = f.read()
    m = re.search(r"kMissSkyW = (\d+), kMissSkyH = (\d+), kMissSkyLayers = (\d+)", hdr)
    shader = tuple(_define(glsl, n) for n in ("MISS_SKY_W", "MISS_SKY_H", "MISS_SKY_LAYERS"))
    if not m or tuple(float(x) for x in m.groups()) != shader:
        bad.append("the table's size differs: clean_miss_sky.glsl %s, llcleanrenderervk.h %s" % (shader, m and m.groups()))

    spec = importlib.util.spec_from_file_location("miss_sky_lut_parity", ctx.path("scripts/check/test_miss_sky_lut.py"))
    mod = importlib.util.module_from_spec(spec)
    sys.path.insert(0, ctx.path("scripts/check"))
    try:
        spec.loader.exec_module(mod)
    except ImportError as e:   # (numpy)
        result.warn("the parity reference did not load (%s): not run" % e)
        mod = None
    finally:
        sys.path.pop(0)
    tests = 0
    if mod is not None:
        ref = (mod.LUT_W, mod.LUT_H, mod.LUT_N, mod.LUT_TOP, mod.LUT_P_UP, mod.LUT_P_DOWN, mod.LUT_ALT)
        got = shader + tuple(_define(glsl, n) for n in ("MISS_SKY_TOP", "MISS_SKY_P_UP", "MISS_SKY_P_DOWN", "MISS_SKY_ALT"))
        if tuple(float(x) for x in ref) != got:
            bad.append("the CPU reference's table %s differs from clean_miss_sky.glsl's %s" % (ref, got))
        out = io.StringIO()
        checked = unittest.TextTestRunner(stream=out).run(unittest.defaultTestLoader.loadTestsFromModule(mod))
        tests = checked.testsRun
        if not checked.wasSuccessful():
            bad.append("the CPU parity reference failed:\n" + out.getvalue())
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "%d modules on the table, 0 inline twins, %d parity tests" % (len(found), tests)
