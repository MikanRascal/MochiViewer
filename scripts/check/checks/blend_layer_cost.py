"""Sorted transparency uses a layer-count-independent shadow budget; diagnostic is opt-in."""
import re
import xml.etree.ElementTree as ET
NAME = "blend-layer-cost"
STAGE = "source"
DESCRIPTION = "shared sorted blend visibility, no-ray pipeline selection; the cost bisect stays deleted"
GUARDS = "Ray queries repeated for thousands of sorted layers; OIT mean lit inside the canopy; cost probe changing OIT routing."

def run(ctx, result):
    def read(p):
        with open(ctx.path(p), encoding="utf-8") as f: return f.read()
    cpp = read("indra/newview/vkgfx/llcleanrenderervk.cpp")
    draw = read("indra/vkclean/shaders/clean_draw.frag")
    common = read("indra/vkclean/shaders/clean_draw_common.glsl")
    surface = read("indra/vkclean/shaders/clean_surface_light.glsl")
    bad = []
    root = ET.fromstring(read("indra/newview/app_settings/settings.xml")).find("map")
    children = list(root)
    settings = {children[i].text: children[i+1] for i in range(0, len(children), 2)}
    if "RenderVKBlendCostBisect" in settings or "blendCostSkip" in common + draw + surface or "blendCostBisectMask" in cpp:
        bad.append("RenderVKBlendCostBisect is back (#1678: deleted -- the split draws alpha, the sorted slots are placeholders)")
    if not re.search(r"const int variant = \(blendFrontLightOn\(\) && \(i == LIT_ALPHA \|\| i == LIT_RIG_ALPHA\)\) \? 0 : v", cpp):
        bad.append("shared main sorted slots must use the no-ray module; captures/opaque slots retain their variant")
    if "(blendFrontLightOn() ? 0x40000000u : 0u)" not in cpp:
        bad.append("the shared-visibility policy bit must be published")
    if "return !blendSharedVisibility() && (linfo.fwd.w & BLEND_HIT_ON)" not in common:
        bad.append("shared layers must not fall back to per-layer hit shadow/occlusion rays")
    policy = common[common.index("bool blendSharedVisibility()"):common.index("// ---- PBR")]
    if "glow" in re.sub(r"//[^\n]*", "", policy).lower() or "g_blend_cheap" in policy or "0x40000000u" not in policy:
        bad.append("shared policy must not depend on glow or hit-light activation")
    if "if (blendSharedFront(P, sharedVis)) return vec3(1.0);" not in common or "local *= sharedVis.g; glare *= sharedVis.g;" not in surface:
        bad.append("front local visibility ratio must be applied once, not per-light and again to the sum")
    if "vis = v.rgb * v.rgb * (v.a * v.a);" not in common:
        bad.append("shared split sun must decode both tint and scalar visibility (avoid light leaks)")
    for b in bad: result.fail(b)
    if not bad: result.summary = "no-ray sorted slots, independent policy, diagnostic gating/routing, single local ratio, sun tint+visibility pass (#1678: the WBOIT resolve and its contract are gone)"
