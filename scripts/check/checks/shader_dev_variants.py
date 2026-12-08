"""Diagnostic shader variants are developer-build only; the glow target has one format.

The shader-clock twins (RenderVKShaderClockLighting) and the lighting register probes
(RenderVKLightRegProbe) live in regen_world_spv.py's DEV_SHADERS, are generated only with
--dev-shaders (CMake: SLIPSTREAM_TESTCTL=ON) into vk_world_dev_shaders_spv.h, and are named only
by C++ behind SL_DEV_BUILD. The glow target is always B10G11R11_UFLOAT: no *G11* module, no
RenderVKGlowTargetCompact setting.
"""
import os
import re
import sys

NAME = "shader-dev-variants"
STAGE = "source"
DESCRIPTION = "Clock / LightProbe variants are dev-build only; one compact glow format (no G11 twins)"
GUARDS = ("~3.5M SPIR-V words of diagnostic kernels shipped to every user (clock twins ~2.0M, probes ~1.5M "
          "before the compact glow target became the only one); the RGBA16F / G11 duplicate lighting modules")

DEV_RE = re.compile(r"Clock(Spv)?\b|LightProbe")
SYM_RE = re.compile(r"\bkWorld\w*(?:ClockSpv|LightProbe\w*Spv|GbufProbe\w*Spv|DnNoise(?:Comb)?Spv|SplitVisLvcSpv|DebugGpuHangSpv|RtDebugFragSpv)\b")
G11_RE = re.compile(r"\bkWorld\w*G11\w*Spv\b|mDeferG11|RenderVKGlowTargetCompact")


def _src_files(ctx):
    for base in ("indra/newview", "indra/vkclean", "scripts"):
        for root, dirs, files in os.walk(ctx.path(base)):
            dirs[:] = [d for d in dirs if d not in ("third_party", "__pycache__", "tests")]
            for f in files:
                if f.endswith((".cpp", ".h", ".py", ".xml", ".txt")):
                    yield os.path.join(root, f)


def run(ctx, result):
    vk = ctx.path("indra/vkclean")
    sys.path.insert(0, vk)
    try:
        import regen_world_spv as regen
    finally:
        sys.path.pop(0)

    prod = {e[2] for e in regen.SHADERS}
    dev = {e[2] for e in regen.DEV_SHADERS}
    for n in sorted(prod):
        if SYM_RE.fullmatch(n):
            result.fail("%s is in SHADERS: a diagnostic (Clock / LightProbe / GbufProbe / noise / LVC stats / GPU hang / RT debug view) variant must be in DEV_SHADERS (production would embed it)" % n)
        if "G11" in n:
            result.fail("%s: the glow target is always compact, there is no G11 twin" % n)
    for n in sorted(dev):
        if not SYM_RE.fullmatch(n):
            result.fail("%s is in DEV_SHADERS but is not a diagnostic variant (SYM_RE)" % n)
    clocks = sum(1 for n in dev if n.endswith("ClockSpv"))
    probes = sum(1 for n in dev if n.startswith("kWorldLightProbe"))
    for need in ("GbufProbe", "kWorldDnNoiseSpv", "kWorldDnNoiseCombSpv", "kWorldDeferShadowSplitVisLvcSpv", "kWorldDebugGpuHangSpv",
                 "kWorldRtDebugFragSpv"):
        if not any(need in n for n in dev):
            result.fail("DEV_SHADERS lost %s" % need)
    if not clocks or not probes:
        result.fail("DEV_SHADERS lost its Clock (%d) or LightProbe (%d) variants" % (clocks, probes))
    if prod & dev:
        result.fail("DEV_SHADERS repeats SHADERS entries: %s" % ", ".join(sorted(prod & dev)))

    # The generator emits the dev header only for --dev-shaders (and removes a stale one otherwise).
    gen = open(os.path.join(vk, "regen_world_spv.py")).read()
    if "dev = DEV_SHADERS if a.dev_shaders else []" not in gen or "os.remove(dev_path)" not in gen:
        result.fail("regen_world_spv.py: the dev header must be generated only with --dev-shaders (and removed otherwise)")

    # CMake: --dev-shaders and SL_DEV_BUILD ride SLIPSTREAM_TESTCTL, which a release build refuses.
    cm = open(ctx.path("indra/newview/CMakeLists.txt")).read()
    m = re.search(r"if\(SLIPSTREAM_TESTCTL\)\s*\n\s*set\(_vk_world_dev_args --dev-shaders\)", cm)
    if not m:
        result.fail("indra/newview/CMakeLists.txt: --dev-shaders must be passed only when SLIPSTREAM_TESTCTL is ON")
    defsrc = re.search(r"set_property\(SOURCE ([^)]*?) APPEND PROPERTY COMPILE_DEFINITIONS SL_DEV_BUILD=1\)", cm)
    defined = set(defsrc.group(1).split()) if defsrc else set()

    # Every C++ file that names a dev symbol includes the dev header only under SL_DEV_BUILD and gets
    # the define from CMake; no other file may name one.
    users = []
    for path in _src_files(ctx):
        rel = os.path.relpath(path, ctx.root)
        if rel.startswith(("indra/vkclean/", "scripts/check/")) or not rel.endswith((".cpp", ".h")):
            continue
        text = open(path, errors="replace").read()
        if SYM_RE.search(text) or "vk_world_dev_shaders_spv.h" in text:
            users.append(rel)
            if rel.endswith(".cpp"):
                src = rel[len("indra/newview/"):]
                if src not in defined:
                    result.fail("%s names a diagnostic variant but CMake does not define SL_DEV_BUILD for it" % rel)
                for mm in SYM_RE.finditer(text):
                    # the symbol must sit inside an `#if SL_DEV_BUILD` (not `#if !...`) region
                    stack = []
                    for line in text[:mm.start()].splitlines():
                        s = line.strip()
                        if s.startswith(("#if", "#ifdef", "#ifndef")):
                            stack.append(s)
                        elif s.startswith("#else"):
                            if stack:
                                stack[-1] = "#else of " + stack[-1]
                        elif s.startswith("#endif") and stack:
                            stack.pop()
                    depth_ok = any(x.startswith("#if SL_DEV_BUILD") or x == "#else of #if !SL_DEV_BUILD" for x in stack)
                    if not depth_ok:
                        result.fail("%s names %s outside #if SL_DEV_BUILD" % (rel, mm.group(0)))
                        break
            else:
                result.fail("%s (header) names a diagnostic variant; only .cpp files behind SL_DEV_BUILD may" % rel)

    # One compact glow format: no G11 module name or RenderVKGlowTargetCompact anywhere in the sources.
    for path in _src_files(ctx):
        rel = os.path.relpath(path, ctx.root)
        if rel.startswith(("scripts/check/checks/shader_dev_variants.py", "scripts/check/checks/rt_plan_deleted.py")):
            continue
        for i, line in enumerate(open(path, errors="replace"), 1):
            if G11_RE.search(line):
                result.fail("%s:%d: %s (the glow target is always B10G11R11; no G11 variants or setting)"
                            % (rel, i, G11_RE.search(line).group(0)))
                break
    result.summary = "%d dev variants (%d clock, %d probe), %d production; %d C++ files gated" % (
        len(dev), clocks, probes, len(prod), len(users))
