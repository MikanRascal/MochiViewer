"""RT kernel unification (rt-plan-1, agents/claude_rt_kernel_unification_plan.md): what the plan DELETED stays deleted.

Owner decisions 2026-11-22: merged-only is the only RT shadow path, the RT reflection shade split the only RT reflection
path; A/B settings whose new path is the default lose their old path and their switch; RenderVKGIMoverSamples is gone.
Correct only while:
  SETTINGS   no deleted setting is back in settings.xml, read by a C++ string literal ("Name") or set by the test
             control scripts (scripts/testctl). The historical bench matrices (scripts/bench) are records, not read.
  MODULES    no deleted SPIR-V module is built by regen_world_spv.py or named by the viewer source.
"""
import os
import re

NAME = "rt-plan-deleted"
STAGE = "source"
DESCRIPTION = "rt-plan-1 / 2: the deleted A/B settings and RT / GI modules stay deleted"
GUARDS = ("A deleted switch coming back re-opens a second RT path the owner retired (2026-11-22) and its old kernels' "
          "compile peaks; a deleted module name in the source means a pipeline nobody can build.")

SETTINGS = (
    "RenderVKProjStochastic", "RenderVKRTShadowMerge", "RenderVKMoverProbePixel",
    # (RenderVKVisQueueMB is back with #1678 round 8: the shared hit wavefront's ray-request regions' cap)
    "RenderVKVisQueueGISunOpaque", "RenderVKVisQueueGIMinShare",
    "RenderVKGISplitKernels",
    "RenderVKShadowMergedOnly",          # decision 1: merged-only is the only RT shadow path
    "RenderVKRTReflectionsShadeSplit",   # decision 1: the shade split is the only RT reflection path
    "RenderVKRTReflectionsRayList",      # 1a: the list trace was the default (the in-tile trace is gone)
    "RenderVKVisQueue",                  # 3: one vis-queue mode (the default: GI M2, RT on its split)
    "RenderVKGIMoverSamples",            # decision 3
    "RenderVKGIMoverBudget",             # decision 3
    "RenderVKFlexiAttachFollow",         # decision 2: the follow was the default
    # rt-plan-2 step 2: the RT shadow mask (merged RT shadows only) -- its denoiser, cache, diagnostics, mover routing
    "RenderVKRTMaskSkipIdleProjHistory", "RenderVKRTMaskPingPong", "RenderVKRTMaskDiag", "RenderVKRTShadowReactive",
    "RenderVKRTShadowAtrous", "RenderVKRTShadowProjDenoise", "RenderVKRTShadowTemporalAlways", "RenderVKRTShadowSunDiag",
    "RenderVKRTShadowMoverDarkSnap", "RenderVKRTShadowMoverSpatial", "RenderVKRTShadowMoverYoungFix",
    "RenderVKRTShadowCache", "RenderVKRTShadowCacheTile", "RenderVKRTShadowCacheRefreshFrames",
    "RenderVKRTShadowCacheSunRefreshFrames", "RenderVKRTShadowCacheSunJump", "RenderVKRTShadowCacheEps",
    "RenderVKRTShadowCacheMinHistory", "RenderVKRTShadowCacheCarry", "RenderVKRTShadowCacheMaxShadow",
    "RenderVKRTShadowCacheFloorMargin", "RenderVKRTShadowCacheMoveTexels", "RenderVKRTShadowCachePlainAbove",
    "RenderVKRTShadowCacheFullAbove", "RenderVKRTShadowCacheSpinners", "RenderVKRTShadowCacheTightBoxes",
    "RenderVKRTShadowCacheBoxPad", "RenderVKRTShadowCacheChangeFrames", "RenderVKRTShadowCachePad",
    "RenderVKRTShadowCacheLog", "RenderVKShadowMoverMask", "SlipstreamVRPointShadows",
    # rt-plan-2 step 1a: the half-resolution reflections / the GI shade split were the defaults
    "RenderVKDeferReflectHalfRes", "RenderVKGIShadeSplit",
    # rt-plan-2: the GI cache specular (owner-validated) is the only behaviour
    "RenderVKGICacheSpec",
    # fused pass-15 shadow fallbacks retired (split shadow core is the only path)
    "RenderVKShadowGenericCore", "RenderVKShadowSplitKernels",
    # rt-plan-2 step 1b: per-particle lighting was the default (Persist 1)
    "RenderVKParticleLighting",
)
MODULES = (
    "kWorldDeferRtSplitMatSpv", "kWorldDeferRtSplitLightSpv", "kWorldDeferRtSplitLightBcSpv",
    "kWorldDeferGiSplitMissSpv", "kWorldDeferGiSplitHitMatSpv", "kWorldDeferGiSplitHitLightSpv",
    "kWorldDeferGiSplitHitLightBcSpv", "kWorldDeferGiSplitHitReqVq2Spv",
    "kWorldDeferGiSplitHitLightVq2Spv", "kWorldVisWalkSpv", "kWorldVisWalkBcSpv",
    "kWorldDeferRtMirrorSpv",
    "kWorldDeferGiTraceSpv", "kWorldDeferGiTraceBcSpv",
    "kWorldDeferRtTraceSpv",             # the in-tile trace (RayList 0)
    "kWorldDeferRtTraceListSpv",         # the fused list trace (ShadeSplit 0 + the split's tail)
    "kWorldDeferRtTraceListBcSpv",
    "kWorldDeferRtSplitMatVq2Spv",       # VisQueue bit 2
    "kWorldDeferRtSplitReqVq2Spv",
    "kWorldDeferRtSplitLayersVq2Spv",
    "kWorldDeferRtSplitLayersVq2BcSpv",
    "kWorldDeferRtSplitLightVq2Spv",
    "kWorldDeferGiSplitHitMatVqSpv",     # VisQueue bit 64
    "kWorldDeferGiSplitHitLightVqSpv",
    "kWorldDeferGiMoverSpv",             # RenderVKGIMoverSamples
    # rt-plan-2 step 2: the RT shadow mask and its VR point-light readers
    "kWorldRtShadowMaskSpv", "kWorldRtShadowMaskVrSpv", "kWorldRtMaskTemporalSpv", "kWorldRtMaskSpatialSpv",
    "kWorldRtMaskCacheSpv", "kWorldRtMaskReactFragSpv",
    "kWorldDeferCombineVrSpv", "kWorldDeferCombineVrG11Spv", "kWorldDeferLocalVrSpv", "kWorldDeferLocalVrG11Spv",
    # rt-plan-2 step 1a
    "kWorldDeferReflectSpv", "kWorldDeferReflectClockSpv", "kWorldDeferGiSplitShadeSpv",
    # rt-plan-2 step 1b
    "kWorldPartFragRtSpv",
    # rt-plan-4 step 6 (the front layer on the shared hit wavefront) and step 8 (the probe faces on it)
    "kWorldDeferRtFwdSpv", "kWorldDeferRtFwdBcSpv", "kWorldDeferRtFwdSelSpv", "kWorldDeferRtFwdSelBcSpv",
    "kWorldProbeRtSpv",
    # #1713 A7: the fused GI LAYER kernel (its receivers ride the GI's hit wavefront)
    "kWorldDeferGiLayerSpv",
    # VR GI world-cache tier moved onto the shared split GI wavefront (GIX_VR_CACHE)
    "kWorldDeferGiTraceVrSpv",
    # fused pass-15 shadow fallbacks retired (split shadow core is the only path)
    "kWorldDeferProjStochSpv", "kWorldDeferShadowMergeSpv",
    "kWorldDeferProjStochCoreSpv", "kWorldDeferShadowMergeCoreSpv",
)
SRC_DIRS = ("indra/newview", "indra/vkclean", "indra/llrender", "scripts/testctl")
EXTS = (".cpp", ".h", ".inc", ".py", ".xml", ".json", ".comp", ".glsl", ".frag", ".vert")


def run(ctx, result):
    bad = []
    lit = {s: re.compile(r'"%s"' % re.escape(s)) for s in SETTINGS}
    key = {s: "<key>%s</key>" % s for s in SETTINGS}
    word = {m: re.compile(r"\b%s\b" % re.escape(m)) for m in MODULES}
    for d in SRC_DIRS:
        root = ctx.path(d)
        for dp, _dn, fn in os.walk(root):
            for f in fn:
                if not f.endswith(EXTS):
                    continue
                p = os.path.join(dp, f)
                with open(p, encoding="utf-8", errors="replace") as fh:
                    t = fh.read()
                rel = os.path.relpath(p, ctx.path("."))
                for s in SETTINGS:
                    if key[s] in t or lit[s].search(t):
                        bad.append("%s: the deleted setting %s is back" % (rel, s))
                for m in MODULES:
                    if word[m].search(t):
                        bad.append("%s: the deleted module %s is named" % (rel, m))
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "%d settings, %d modules stay deleted" % (len(SETTINGS), len(MODULES))
