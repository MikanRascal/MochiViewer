"""THE VIEW KINDS AS COMPILE-TIME CONSTANTS (#1713): the deferred lighting modules dispatched only for the main view
compile probeCapture() / mirrorPass() as constants (clean_draw_common.glsl), which removes the probe-capture sky path
and the mirror branches from them (the uber kernel -31 %, the reflect passes -60 %).

regen_world_spv.py tags them: MAIN_VIEW_ONLY (-DCLEAN_MAIN_VIEW_ONLY: both false) for the kernels only
recordDeferredLighting binds (the split, the light grid, the VR GI BASE twin), NO_PROBE_CAPTURE
(-DCLEAN_NO_PROBE_CAPTURE: the capture test false, the mirror test live) for the uber kernel family, which the planar
mirror binds too (recordMirror -> recordUberOnSet, its view's sun_color.w = 2). Probe faces draw their own capture
modules (ProbeDefer, the capture FS: CLEAN_CAPTURE).

Pinned here: the tagged lists cover those modules and name only built ones; no capture module is tagged; the probe
face paths (the pushes with sun_color.w = 1) bind no main-view lighting pipeline; the planar mirror binds the uber
kernel alone (recordUberOnSet -> deferPipe()), never a split / grid / VR GI pipeline; the constants in the shader.
(#1713: the split is the only main-view lighting; the uber kernel lights the mirror, the split transparency's front
layer, snapshots, the lit debug twin and the login frames before the split's kernels are installed.)
"""
import os
import re
import sys

NAME = "main-view-modules"
STAGE = "source"
DESCRIPTION = "main-view-only lighting modules fold probeCapture() / mirrorPass(); no capture or mirror binds them"
GUARDS = ("#1713: a lighting module compiled with the view tests as constants bound by a probe face (sun_color.w = 1) "
          "or the planar mirror (sun_color.w = 2) would light that view as the main camera -- the capture sky, the "
          "mirror's clusters / forward axis / clip wrong -- and a main-view module losing its tag regrows ~100k words.")

_CPP = "indra/newview/vkgfx/llcleanrenderervk.cpp"
_GI = "indra/newview/vkgfx/llcleangivk.cpp"

# The modules recordDeferredLighting alone binds (DSP_* / DFP_* / mLightGridPipe / mSkinSssPipe / mGiVrBasePipe).
MUST_MAIN = ("kWorldDeferShadowSpv", "kWorldDeferReflectHalfSpv", "kWorldDeferReflectSharpSpv", "kWorldLightGridSpv",
             "kWorldDeferBaseSpv", "kWorldDeferLocalSpv", "kWorldDeferTileClassifySpv", "kWorldDeferShadowClassifySpv",
             "kWorldDeferSkinSssSpv", "kWorldDeferSkinSssVSpv", "kWorldDeferBaseGiVrSpv")
# deferAuxBasePipe() / deferAuxLocalPipe()'s modules: the main view (XLU / debug / startup) and the planar mirror.
MUST_AUX = ("kWorldDeferAuxBaseSpv", "kWorldDeferAuxLocalSpv", "kWorldDeferBasicSpv")
# Pipelines only the main view's lighting may bind.
MAIN_PIPES = ("deferSplitPipe(", "deferFeatPipe(", "mDeferSplitPipe[", "mDeferFeatPipe[", "mLightGridPipe",
              "mGiVrBasePipe", "mSkinSssPipe[", "recordDeferredLighting(")


def _read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
        return f.read()


def _func(text, head):
    i = text.find(head)
    if i < 0:
        return ""
    j = text.find("\n}\n", i)
    return text[i:j] if j > 0 else text[i:]


def _enclosing(text, marker):
    """The LLCleanRendererVK member function bodies holding `marker` (one per occurrence)."""
    out = []
    heads = [m.start() for m in re.finditer(r"(?m)^[A-Za-z][^\n;]*LLCleanRendererVK::~?\w+\(", text)]
    for m in re.finditer(re.escape(marker), text):
        h = max((x for x in heads if x < m.start()), default=-1)
        if h < 0:
            continue
        j = text.find("\n}\n", h)
        out.append((text[h:text.find("(", h)], text[h:j if j > 0 else len(text)]))
    return out


def run(ctx, result):
    bad = []
    vk = ctx.path("indra/vkclean")
    sys.path.insert(0, vk)
    try:
        import regen_world_spv as regen
    finally:
        sys.path.pop(0)
    main = getattr(regen, "MAIN_VIEW_ONLY", frozenset())
    uber = getattr(regen, "NO_PROBE_CAPTURE", frozenset())
    entries = {e[2]: e for e in regen.SHADERS + getattr(regen, "DEV_SHADERS", [])}
    for n in MUST_MAIN:
        if n not in main:
            bad.append(n + " is not in regen_world_spv.py MAIN_VIEW_ONLY (only the main view's lighting binds it)")
    for n in MUST_AUX:
        if n not in uber:
            bad.append(n + " is not in regen_world_spv.py NO_PROBE_CAPTURE (the auxiliary deferred lighting family)")
        if n in main:
            bad.append(n + " is MAIN_VIEW_ONLY, but the planar mirror binds it (deferAux*Pipe(): mirrorPass() must stay live)")
    for n in sorted(main & uber):
        bad.append(n + " is in both MAIN_VIEW_ONLY and NO_PROBE_CAPTURE")
    for n in sorted(main | uber):
        e = entries.get(n)
        if e is None:
            bad.append(n + ": tagged in regen_world_spv.py but not built (a stale name)")
            continue
        flags = regen.variant(e)[2]
        want = "-DCLEAN_MAIN_VIEW_ONLY" if n in main else "-DCLEAN_NO_PROBE_CAPTURE"
        if want not in flags:
            bad.append(n + ": its variant does not carry " + want)
        if "-DCLEAN_CAPTURE" in flags or e[0] in ("clean_probe_defer.comp",):
            bad.append(n + ": a probe-capture module tagged main-view")
    # A dev twin (clock / register probe) measures the module it shadows: the same define.
    for n in sorted(main | uber):
        twin = n[:-len("Spv")] + "ClockSpv"
        if not n.endswith("ClockSpv") and twin in entries and twin not in (main if n in main else uber):
            bad.append(twin + ": the clock twin of " + n + " lacks its view define")
    # The shader constants.
    dc = _read(ctx, "indra/vkclean/shaders/clean_draw_common.glsl")
    if not re.search(r"#elif defined\(CLEAN_MAIN_VIEW_ONLY\)\nbool probeCapture\(\) \{ return false; \}\n"
                     r"bool mirrorPass\(\) \{ return false; \}\n#elif defined\(CLEAN_NO_PROBE_CAPTURE\)\n"
                     r"bool probeCapture\(\) \{ return false; \}\n", dc):
        bad.append("clean_draw_common.glsl: CLEAN_MAIN_VIEW_ONLY / CLEAN_NO_PROBE_CAPTURE do not fold the view tests")
    if '#if defined(CLEAN_CAPTURE) && (defined(CLEAN_MAIN_VIEW_ONLY) || defined(CLEAN_NO_PROBE_CAPTURE))\n#error' not in dc:
        bad.append("clean_draw_common.glsl: no #error for a capture module with a main-view define")
    # The C++ dispatches: probe faces (sun_color.w = 1) bind no main-view lighting pipeline or the uber kernel.
    cpp = _read(ctx, _CPP)
    faces = _enclosing(cpp, "sun_color[3] = 1.f")
    if not faces:
        bad.append(_CPP + ": no probe-face push (sun_color[3] = 1.f) found (update this check)")
    for name, body in faces:
        for k in MAIN_PIPES + ("deferAuxBasePipe(", "deferAuxLocalPipe(", "recordAuxDeferOnSet(", "mDeferAuxBasePipe", "mDeferAuxLocalPipe"):
            if k in body:
                bad.append("%s (a probe-face push, sun_color.w = 1) binds %s: a main-view-only lighting module" % (name, k))
    # The planar mirror (sun_color.w = 2): the unified 2-pass auxiliary deferred split alone, through recordAuxDeferOnSet.
    mirrors = _enclosing(cpp, "sun_color[3] = 2.f")
    if not mirrors:
        bad.append(_CPP + ": no mirror push (sun_color[3] = 2.f) found (update this check)")
    for name, body in mirrors:
        for k in MAIN_PIPES:
            if k in body:
                bad.append("%s (the mirror push, sun_color.w = 2) binds %s: a MAIN_VIEW_ONLY module" % (name, k))
    uos = _func(cpp, "void LLCleanRendererVK::recordAuxDeferOnSet(")
    if "const VkPipeline auxBase = deferAuxBasePipe();" not in uos \
            or "const VkPipeline auxLocal = deferAuxLocalPipe();" not in uos \
            or any(k in uos for k in MAIN_PIPES):
        bad.append("recordAuxDeferOnSet: binds something other than deferAuxBasePipe() / deferAuxLocalPipe() (the mirror's path; NO_PROBE_CAPTURE only)")
    # recordAuxDeferOnSet's callers: the mirror (its view) and the split transparency's front layer (the main view).
    calls = re.findall(r"recordAuxDeferOnSet\(cmd, [^,]+, (\w+),", cpp)
    if sorted(set(calls)) != ["deferViewIdx", "mpIdx"]:
        bad.append("recordAuxDeferOnSet callers' views are %s (expected the main view deferViewIdx and the mirror's mpIdx)"
                   % sorted(set(calls)))
    # The VR GI BASE twin: the split's BASE bind (recordDeferCombine) only.
    gi = _read(ctx, _GI)
    if len(re.findall(r"mGiVrBasePipe\b", cpp)) != 1 or "mGiVrBasePipe" not in _func(cpp, "void LLCleanRendererVK::recordDeferCombine("):
        bad.append("mGiVrBasePipe is bound outside recordDeferCombine (it is MAIN_VIEW_ONLY)")
    if "kWorldDeferBaseGiVrSpv" not in gi:
        bad.append(_GI + ": the VR GI BASE twin is no longer built from kWorldDeferBaseGiVrSpv (update this check)")
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "%d main-view-only modules, %d main view + mirror (uber) modules; probe faces / mirror audited" % (
            len(main), len(uber))
