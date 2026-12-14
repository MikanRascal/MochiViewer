"""Debug environment hooks and diagnostic kernels exist only in developer builds (SL_DEV_BUILD).

A production viewer must not read the testing / debugging environment variables below, and must not
embed the diagnostic SPIR-V (regen_world_spv.py DEV_SHADERS). Developer builds are `make TESTCTL=1`
(SLIPSTREAM_TESTCTL=ON), which CMake maps to SL_DEV_BUILD=1 on exactly the sources that need it.
Kept on purpose (documented or user-facing): SLIPSTREAM_NO_AFFINITY (shipped wrapper.sh),
SLIPSTREAM_VK_ALLOW_CPU, SL_VK_PIPELINE_WORKER (the Windows compile-latency bench), SLIPSTREAM_FULL_EXIT,
SLIPSTREAM_FATAL_WATCHDOG_SECS.
"""
import os
import re

NAME = "dev-only-hooks"
STAGE = "source"
DESCRIPTION = "debug environment hooks (VK_VALIDATION, VK_SYNTH*, NV_RT_DIAG, ...) and the media example plugin stay out of production"
GUARDS = ("test hooks shipped to users (a fatal-handler hang switch, validation / synthetic-load switches, "
          "replay and layout debug env vars) and the debug-only media_plugin_example")

HOOKS = ("VK_VALIDATION", "VK_SYNTHTEST", "VK_SYNTH_REGION", "VK_SYNTH_LOD3ONLY", "VK_SYNTH_FAR", "VK_BUILDDIAG",
         "VK_NO_IMAGE_VA", "NV_RT_DIAG", "SLIPSTREAM_FATAL_HANDLER_TEST", "SL_REPLAY_SAVE_AFTER",
         "SLIPSTREAM_VK_SIMULATE_UNSUPPORTED", "SLIPSTREAM_VK_FORCE_API12", "SL_LAYOUT_STACK_STATS",
         "LL_DEBUG_BLOAT", "LL_SETTINGS_PROFILE")
HOOK_RE = re.compile(r'"(?:%s)"' % "|".join(HOOKS))
ROOTS = ("indra/llcommon", "indra/llui", "indra/llwindow", "indra/llxml", "indra/newview")


def _in_dev_region(text, pos):
    stack = []
    for line in text[:pos].splitlines():
        s = line.strip()
        if s.startswith(("#if", "#ifdef", "#ifndef")):
            stack.append(s)
        elif s.startswith("#else") and stack:
            stack[-1] = "#else of " + stack[-1]
        elif s.startswith("#endif") and stack:
            stack.pop()
    return any(x.startswith("#if SL_DEV_BUILD") or x == "#else of #if !SL_DEV_BUILD" for x in stack)


def run(ctx, result):
    cm = open(ctx.path("indra/newview/CMakeLists.txt")).read()
    props = re.findall(r"set_property\(SOURCE ([^)]*?)\s+APPEND PROPERTY COMPILE_DEFINITIONS SL_DEV_BUILD=1\)", cm, re.S)
    defined = set()
    for p in props:
        defined.update(t for t in re.split(r"\s+", p.replace("TARGET_DIRECTORY", " ")) if t.endswith(".cpp"))
    defined.update(re.findall(r'"\w+\|([\w.]+\.cpp)"', cm))   # the library sources (TARGET_DIRECTORY loop)
    hits = 0
    for root in ROOTS:
        for d, dirs, files in os.walk(ctx.path(root)):
            dirs[:] = [x for x in dirs if x not in ("third_party", "tests", "__pycache__")]
            for f in files:
                if not f.endswith((".cpp", ".h")):
                    continue
                path = os.path.join(d, f)
                rel = os.path.relpath(path, ctx.root)
                if rel.endswith("slenv.h") or rel.endswith("tools/slpipe_bench.cpp"):
                    continue
                text = open(path, errors="replace").read()
                for m in HOOK_RE.finditer(text):
                    hits += 1
                    line = text.count("\n", 0, m.start()) + 1
                    if f.endswith(".h"):
                        result.fail("%s:%d: %s read in a header" % (rel, line, m.group(0)))
                        continue
                    if re.search(r"(SL_DEV_GETENV|devEnvSet)\($", text[max(0, m.start() - 20):m.start()]):
                        pass
                    elif not _in_dev_region(text, m.start()):
                        result.fail("%s:%d: %s read outside #if SL_DEV_BUILD (use SL_DEV_GETENV or gate it)"
                                    % (rel, line, m.group(0)))
                    if os.path.basename(rel) not in defined and not re.search(r"(SL_DEV_GETENV|devEnvSet)\($", text[max(0, m.start() - 20):m.start()]) \
                            and not any(rel.endswith(x) for x in defined):
                        result.fail("%s: reads %s under SL_DEV_BUILD but CMake does not define it for this file" % (rel, m.group(0)))
    # media_plugin_example is gone for good.
    if os.path.isdir(ctx.path("indra/media_plugins/example")):
        result.fail("indra/media_plugins/example is back (the example plugin is removed)")
    for rel in ("indra/media_plugins/CMakeLists.txt", "indra/newview/CMakeLists.txt", "indra/newview/viewer_manifest.py"):
        if "media_plugin_example" in open(ctx.path(rel)).read():
            result.fail("%s still names media_plugin_example" % rel)
    result.summary = "%d dev-only env hook reads, all gated" % hits
