"""Regression guard for the stacked glowing alpha-blend layers (Moochie's fairy-light curtains).

~12.9k glowing tint-alpha strand faces stacked 20-40 M blended fragments a frame: pass 2 cost 430-600 ms
on a GTX 1080 Ti and 175 ms on an RTX 5090. Three rules keep that bounded:

1. GLOW TEXEL DISCARD (clean_draw.frag decodeSurface, RenderVKBlendGlowTexelDiscard): the transparent-texel
   discard used to skip EVERY glowing face (#26: a 100 % transparent prim with glow is a halo), so the empty
   card area of a glowing strand texture ran the full lit FS. A legacy face's glow coverage is the material
   alpha x the TEXEL alpha (main's glow_a; LL emissiveF.glsl: texture alpha x glow), a PBR face's its final
   alpha, an emissive-mask face's the rez fade: a texel with colour alpha and glow coverage both < 1/255 adds
   nothing and is discarded. #26's halo (opaque texture, face alpha 0) keeps running.
2. NO PER-LAYER RT HIT LIGHTING for glowing / faint layers (blendHitOn tests g_blend_cheap).
3. RenderVKBlendMaxLights: the blended layers' light-walk cap (both walks), tiered by the quality level.

The fixture models rule 1's truth table from the shader's own expressions, and pins the wiring the model
cannot see: main's glow_a rule the discard mirrors, the frame-info bits the host writes, the settings, the
feature-table tiers and the preferences slider.
"""
import re

NAME = "blend-glow-layers"
STAGE = "source"
DESCRIPTION = ("stacked glowing blend layers: invisible glowing texels discarded (not #26 halos), no per-layer "
               "RT hit lighting for glow / faint layers, the blended light cap wired")
GUARDS = ("every texel of a glowing alpha texture running the full lit FS again (Moochie: 2 FPS), a #26 halo "
          "(transparent prim, opaque glowing texture) discarded, or the blend light cap / hit-lighting gate "
          "silently disconnected")

NEWVIEW = "indra/newview/"
SHADERS = "indra/vkclean/shaders/"
DRAW_FRAG = SHADERS + "clean_draw.frag"
COMMON = SHADERS + "clean_draw_common.glsl"
RENDERER = NEWVIEW + "vkgfx/llcleanrenderervk.cpp"
SETTINGS = NEWVIEW + "app_settings/settings.xml"
FEATURES = (NEWVIEW + "featuretable.txt", NEWVIEW + "featuretable_linux.txt")
PREFS_XML = NEWVIEW + "skins/default/xui/en/floater_preferences_graphics_advanced.xml"


def _read(ctx, rel, result):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        result.fail("%s: missing" % rel)
        return ""


def _discarded(flags, factor_a, tint_a, texel_a, glow_on=True, glare=False):
    """Rule 1 as the shader states it (decodeSurface): True = the blend texel is discarded."""
    base_a = factor_a * tint_a * (texel_a if flags & 1 else 1.0)
    glowing = ((flags >> 8) & 0xFF) != 0
    hidden = False
    if glowing and glow_on:
        if flags & 64:
            hidden = True
        elif not flags & 128:
            hidden = factor_a * (texel_a if flags & 1 else 1.0) < 1.0 / 255.0
    return base_a < 1.0 / 255.0 and (not glowing or hidden) and not glare


def _visible(flags, factor_a, tint_a, texel_a):
    """What main() composites: colour coverage (base alpha) and glow coverage (glow_a)."""
    base_a = factor_a * tint_a * (texel_a if flags & 1 else 1.0)
    glowing = ((flags >> 8) & 0xFF) != 0
    if flags & 128 and not flags & 64:
        glow_a = 1.0
    elif not flags & 64 and glowing:
        glow_a = factor_a * (texel_a if flags & 1 else 1.0)
    else:
        glow_a = base_a
    return base_a >= 1.0 / 255.0 or (glowing and glow_a >= 1.0 / 255.0)


def _fixture(result):
    TEX, PBR, EMASK, GLOW = 1, 64, 128, 0x40 << 8
    cases = [
        # (name, flags, factor a, tint a, texel a, expect discarded)
        ("glowing strand, empty card texel", TEX | GLOW, 1.0, 0.6, 0.0, True),
        ("glowing strand, light dot", TEX | GLOW, 1.0, 0.6, 1.0, False),
        ("#26 halo: tint 0, opaque glowing texture", TEX | GLOW, 1.0, 0.0, 1.0, False),
        ("untextured glowing transparent prim (#26)", GLOW, 1.0, 0.0, 1.0, False),
        ("emissive-mask glowing face, transparent texel", TEX | GLOW | EMASK, 1.0, 1.0, 0.0, False),
        ("PBR glowing face, transparent texel", TEX | GLOW | PBR, 1.0, 1.0, 0.0, True),
        ("plain transparent texel", TEX, 1.0, 1.0, 0.0, True),
        ("plain visible texel", TEX, 1.0, 0.5, 0.5, False),
    ]
    for name, flags, fa, ta, xa, want in cases:
        got = _discarded(flags, fa, ta, xa)
        if got != want:
            result.fail("glow texel rule: %s -> %s, expected %s" % (name, "discarded" if got else "shaded",
                                                                    "discarded" if want else "shaded"))
        if got and _visible(flags, fa, ta, xa):
            result.fail("glow texel rule: %s is discarded but main() would composite it" % name)
        if _discarded(flags, fa, ta, xa, glow_on=False) and ((flags >> 8) & 0xFF):
            result.fail("glow texel rule: %s discarded with RenderVKBlendGlowTexelDiscard off" % name)


def run(ctx, result):
    _fixture(result)

    # Beta 4 removes the unaccepted per-prim self-depth experiment, not the
    # independent avatar depth or glow-subset ordering rules.
    for path in (RENDERER, NEWVIEW + "vkgfx/llcleanrenderervk.h", DRAW_FRAG,
                 SHADERS + "clean_draw.vert", SHADERS + "clean_draw_rigged.vert",
                 SHADERS + "clean_prepass_blend.frag", SHADERS + "clean_draw_view.glsl",
                 SHADERS + "clean_blend_depth_rule.glsl", SETTINGS):
        text = _read(ctx, path, result)
        if re.search(r"RenderVKObjectAlphaDepth|mObjDepth|v_primkey|OBJD_(?:DEPTH|KEY)_PUSH|objectDepth", text):
            result.fail("%s: removed object self-depth experiment returned" % path)
    renderer = _read(ctx, RENDERER, result)

    frag = _read(ctx, DRAW_FRAG, result)
    need = [
        (r"glowHidden\s*=\s*m\.base_color_factor\.a\s*\*\s*\(\(m\.flags\s*&\s*1u\)\s*!=\s*0u\s*\?\s*texel\.a\s*:\s*1\.0\)"
         r"\s*<\s*\(1\.0\s*/\s*255\.0\)", "legacy glow coverage = material alpha x texel alpha (no tint)"),
        (r"if\s*\(\(m\.flags\s*&\s*64u\)\s*!=\s*0u\)\s*glowHidden\s*=\s*true", "PBR glow coverage = final alpha"),
        (r"else\s+if\s*\(\(m\.flags\s*&\s*128u\)\s*==\s*0u\)", "emissive-mask faces never hidden"),
        (r"glowing\s*&&\s*\(ssr\.blend_policy\.z\s*&\s*0x40000000u\)", "the A/B bit (blend_policy.z bit 30)"),
        (r"base\.a\s*<\s*\(1\.0\s*/\s*255\.0\)\s*&&\s*\(!glowing\s*\|\|\s*glowHidden\)", "the discard"),
        # main()'s glow coverage, which rule 1 mirrors
        (r"glow_a\s*=\s*m\.base_color_factor\.a;\s*\n\s*if\s*\(\(m\.flags\s*&\s*1u\)\s*!=\s*0u\s*&&\s*V_NOT_TERRAIN\)\s*\n"
         r"\s*glow_a\s*\*=\s*baseTexelA\(m\);", "main's legacy glow_a = factor alpha x texel alpha"),
        (r"g_blend_cheap\s*=\s*\(v_flags\s*&\s*2u\)\s*!=\s*0u\s*&&\s*\(materialGlow\(m\)\s*>\s*0\.0\s*\|\|\s*alpha\s*<\s*"
         r"BLEND_CHEAP_ALPHA\)", "glow / faint layers flagged"),
        (r"g_light_cap\s*=\s*min\(g_light_cap,\s*BLEND_CHEAP_LIGHTS\)", "glow / faint layers' light cap"),
        (r"\(ssr\.blend_policy\.z\s*>>\s*16u\)\s*&\s*0xFFu", "the user light cap (blend_policy.z bits 16-23)"),
    ]
    for pat, what in need:
        if not re.search(pat, frag):
            result.fail("%s: %s changed or gone" % (DRAW_FRAG, what))

    common = _read(ctx, COMMON, result)
    if not re.search(r"bool blendHitOn\(\)\s*\{[^}]*!g_blend_cheap", common):
        result.fail("%s: blendHitOn() no longer skips glow / faint layers (g_blend_cheap)" % COMMON)
    if len(re.findall(r"lit\s*<\s*g_light_cap", common)) < 2:
        result.fail("%s: both light walks (froxel, cluster) must stop at g_light_cap" % COMMON)

    rend = _read(ctx, RENDERER, result)
    for pat, what in [
        (r'"RenderVKBlendGlowTexelDiscard"', "reads RenderVKBlendGlowTexelDiscard"),
        (r"if\s*\(s_glowTexel\)\s*si\.blend_policy\[2\]\s*\|=\s*0x40000000u", "sets blend_policy.z bit 30"),
        (r'"RenderVKBlendMaxLights"', "reads RenderVKBlendMaxLights"),
        (r"si\.blend_policy\[2\]\s*=\s*\(cap\s*==\s*0u\s*\|\|\s*cap\s*>=\s*255u\)\s*\?\s*0u\s*:\s*\(cap\s*<<\s*16\)",
         "packs the light cap into blend_policy.z bits 16-23"),
    ]:
        if not re.search(pat, rend):
            result.fail("%s: %s -- changed or gone" % (RENDERER, what))

    settings = _read(ctx, SETTINGS, result)
    for name, persist in (("RenderVKBlendGlowTexelDiscard", "0"), ("RenderVKBlendMaxLights", "1")):
        m = re.search(r"<key>%s</key>\s*<map>(.*?)</map>" % name, settings, re.S)
        if not m:
            result.fail("%s: %s missing" % (SETTINGS, name))
        elif not re.search(r"<key>Persist</key>\s*<integer>%s</integer>" % persist, m.group(1)):
            result.fail("%s: %s must have Persist %s" % (SETTINGS, name, persist))

    for ft in FEATURES:
        text = _read(ctx, ft, result)
        vals = re.findall(r"^RenderVKBlendMaxLights\s+1\s+(\d+)", text, re.M)
        if len(vals) != 8:
            result.fail("%s: RenderVKBlendMaxLights in %d lists (all + the 7 quality levels expected)" % (ft, len(vals)))
        elif int(vals[0]) < 255:
            result.fail("%s: the 'all' list caps RenderVKBlendMaxLights (the table takes the MIN: 256 = every light)" % ft)

    if 'control_name="RenderVKBlendMaxLights"' not in _read(ctx, PREFS_XML, result):
        result.fail("%s: the 'Lights per transparent layer' slider is gone" % PREFS_XML)

    # 4. (#1678) WBOIT -- and with it the glow subset routed through it and its additive glow -- is gone: glowing blend
    #    layers are the split transparency's (D: the layer's own glow over the volume lighting). It must not return.
    for path in (RENDERER, SETTINGS, DRAW_FRAG, SHADERS + "clean_draw.vert"):
        text = _read(ctx, path, result)
        if re.search(r"RenderVKAlphaOITGlow|OITSUB_|mOitSub|oit_sub", text):
            result.fail("%s: the WBOIT glow subset / additive glow is back (#1678: WBOIT is gone)" % path)
