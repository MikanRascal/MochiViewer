"""Regression guard: in the transparent avatar layer (#1209 / #1328) the world adds nothing.

An avatar-only recording (LLCleanRendererVK::mSnapMatte) keeps the layer's avatars in the main
view and carries their coverage in the HDR scene's alpha; the world only holds them out
(recordSnapHoldout). The main-view LISTS are emptied of the world on the GPU: the legacy cull's
kCullAvatarsOnly (clean_cull.comp) and the cluster selection's CLV_AVATARS_ONLY. Every main-view
draw that does NOT come from those lists must test the one gate, snapAvatarLayerNow() -- a draw
that forgets it can paint world colour and alpha over the transparent background (the sea wave
grid was not gated before this check).

Checks:
  - the cull and the cluster selection still filter the main view under the avatar-only flags,
    and the renderer still sets those flags from mSnapMatte;
  - the gate exists and every listed world draw site tests it;
  - no world draw site in recordWorld tests mSnapMatte directly (the gate is the one test);
  - MBOIT stays off in the layer (its moments are built from the world lists of the warm-up's kind).
"""
import re

NAME = "snapshot-avatar-layer-gate"
STAGE = "source"
DESCRIPTION = "transparent avatar layer: every world draw outside the culled lists tests snapAvatarLayerNow()"
GUARDS = ("World surfaces (water, precipitation, snow, god rays, translucent layers) drawn into the "
          "transparent avatar layer over its cut-out background.")

CPP = "indra/newview/vkgfx/llcleanrenderervk.cpp"
HDR = "indra/newview/vkgfx/llcleanrenderervk.h"
CULL = "indra/vkclean/shaders/clean_cull.comp"
CLSEL = "indra/vkclean/shaders/clean_cluster_select.comp"

# (what, a regex that must match one line of llcleanrenderervk.cpp: the site and its gate)
SITES = (
    ("the sea wave grid (pass 2b water)", r"if \(seaVerts && mWaterWavePipe && !snapAvatarLayerNow\(\)\)"),
    ("the precipitation (pass 2b)", r"mWeather->precipNow\(\) && !snapAvatarLayerNow\(\)\)"),
    ("the snow surface mesh (G-buffer)", r"if \(mWeatherMeshNow && mWeather && !snapAvatarLayerNow\(\)\)"),
    ("the snow surface mesh (pre-pass)", r"meshPreReady\(snowVar\) && !snapAvatarLayerNow\(\)\)"),
    ("the god rays", r"!mOrthoView && !snapAvatarLayerNow\(\)\)"),
    ("MBOIT (frameOk)", r"const bool frameOk = !mOffscreen && !mLiveCapNow && !snapAvatarLayerNow\(\)"),
)


def run(ctx, result):
    with open(ctx.path(CPP), encoding="utf-8", errors="replace") as f:
        cpp = f.read()
    with open(ctx.path(HDR), encoding="utf-8", errors="replace") as f:
        hdr = f.read()
    with open(ctx.path(CULL), encoding="utf-8", errors="replace") as f:
        cull = f.read()
    with open(ctx.path(CLSEL), encoding="utf-8", errors="replace") as f:
        clsel = f.read()

    if not re.search(r"bool snapAvatarLayerNow\(\) const \{ return mSnapMatte; \}", hdr):
        result.fail("%s: the avatar-layer gate snapAvatarLayerNow() (returning mSnapMatte) is missing" % HDR)

    # The lists: the GPU filters.
    if "if (mSnapMatte) push.flags |= kCullAvatarsOnly;" not in cpp:
        result.fail("%s: the main-view cull no longer sets kCullAvatarsOnly in an avatar-only recording" % CPP)
    if "if (mSnapMatte) v.flags |= CLV_AVATARS_ONLY;" not in cpp:
        result.fail("%s: the cluster main view no longer sets CLV_AVATARS_ONLY in an avatar-only recording" % CPP)
    if not re.search(r"pc\.u_hud_pass == 0u && \(pc\.u_flags & 262144u\) != 0u\)\s*\{[^}]*if \(!avatar_part\) return 0xFFu;", cull):
        result.fail("%s: the main view's avatar-only filter (u_flags bit 18 -> world instances dropped) is gone" % CULL)
    if not re.search(r"\(v\.flags & CLV_AVATARS_ONLY\) != 0u\s*&& \(\(inst\.flags & CLI_RIGGED\) == 0u", clsel):
        result.fail("%s: the cluster selection's CLV_AVATARS_ONLY hide of every static is gone" % CLSEL)

    # The sites outside the lists.
    for what, pattern in SITES:
        if not re.search(pattern, cpp):
            result.fail("%s: %s does not test snapAvatarLayerNow()" % (CPP, what))

    # recordWorld's world draws use the gate, never the member (the post chain's own mSnapMatte
    # tests -- bloom, lens, sharpening, the alpha tonemap -- are not world draws and stay).
    start = cpp.find("void LLCleanRendererVK::recordWorld(")
    end = cpp.find("gpuSubMark(cmd, \"g_pass2\");", start)
    if start < 0 or end < 0:
        result.fail("%s: recordWorld / its g_pass2 mark not found" % CPP)
        return
    body = cpp[start:end]
    world_words = ("mWeather", "mGodRays", "seaVerts", "mWaterWavePipe", "mAlphaMB", "frameOk")
    for n, line in enumerate(body.splitlines()):
        code = line.split("//", 1)[0]
        if "mSnapMatte" in code and re.search(r"\bmSnapMatte\b", code) and any(w in code for w in world_words):
            result.fail("%s: recordWorld tests mSnapMatte directly at a world draw (use snapAvatarLayerNow()): %s"
                        % (CPP, line.strip()))
