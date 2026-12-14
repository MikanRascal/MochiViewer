"""Regression guard: 100% transparent alpha-blend faces stay out of the ray-traced scene.

A blend face whose face alpha (tint.a) is at most 1/255 is invisible: the raster never shows it, and every RT alpha test
multiplies by tint.a (clean_rt_common.glsl rtCandidateAlphaCol), so no ray can ever be blocked by one. Kept in the TLAS
it only costs: each shadow ray crossing it pays a non-opaque candidate (alpha test, texture fetch) to learn it is a
hole. In-world (2026-11-30, the stochastic shadow VIS kernel's top candidate instances) they were exactly such faces:
static blend + fullbright (flags 0x1002) and an invisible worn prim (0x3202). Fullbright faces had been exempted from
the cull (the shadow map's rule, which does not hold for rays).

  * pass A (clean_rt_instances.comp): the cull keys on blend + not terrain / water + tint.a <= 1/255 only -- no
    fullbright (4096) exemption. The one consumer that needs such a face is the emissive light build (fullbright +
    glow emits whatever the alpha: clean_deferred_light.comp emMatEmission): a transparent emitter keeps its geometry
    row but its TLAS record takes mask 0, so no ray meets it.
  * rigged faces: LLCleanRTVK's rigged plan leaves them out (rigRowHidden, no fullbright exemption either; its row
    signature sees the bit, so an alpha change re-plans), and clean_rt_common.glsl rtFaceHidden is its GPU twin.
"""
import re

NAME = "rt-transparent-cull"
STAGE = "source"
DESCRIPTION = "100% transparent alpha-blend faces (fullbright and rigged too) stay out of the ray-traced scene"
GUARDS = ("Invisible blend faces -- fullbright, worn or rigged -- back in the TLAS: every shadow ray crossing one pays a "
          "non-opaque candidate for a face that can never block it (the shadow VIS kernel's walk cost); or a fully "
          "transparent glowing face losing its emitted light.")

HIDDEN_RULE = r"\(f & \(32u \| 2048u\)\) == 0u && instances\[id\]\.tint\.a <= \(1\.0 / 255\.0\)"


def _body(src, sig):
    i = src.find(sig)
    if i < 0:
        return ""
    b = src[i:]
    return b[:b.find("\n}\n")]


def _problems(ctx):
    bad = []

    def read(rel):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()

    inst = read("indra/vkclean/shaders/clean_rt_instances.comp")
    hidden = _body(inst, "bool rtTransparentFace(uint id, uint f)")
    if not hidden:
        bad.append("clean_rt_instances.comp has no rtTransparentFace (the 100%-transparent blend face rule)")
    else:
        if not re.search(r"\(f & 2u\) != 0u && " + HIDDEN_RULE, hidden):
            bad.append("rtTransparentFace is not 'blend, not terrain / water, tint.a <= 1/255' (an exemption crept back?)")
        if "4096u" in hidden:
            bad.append("rtTransparentFace exempts fullbright (4096) faces: a ray can never be blocked by one")
    emit = _body(inst, "bool rtTransparentEmitter(uint id, uint f)")
    if not emit or "4096u" not in emit or "(materials[mid].flags >> 8u) & 0xFFu" not in emit:
        bad.append("rtTransparentEmitter (fullbright + glow: the emissive build's legacy emitter) is missing or changed")
    pa = _body(inst, "void passA(uint id)")
    if not re.search(r"const bool clear = \(pc\.dbg_on & 2u\) != 0u && rtTransparentFace\(id, f\);\s*\n"
                     r"\s*if \(clear && !rtTransparentEmitter\(id, f\)\) \{ writeInactive\(id\); return; \}", pa):
        bad.append("passA does not drop transparent faces (except emitters) before anything else")
    if re.search(r"\(f & \(32u \| 2048u \| 4096u\)\) == 0u\s*&& instances\[id\]\.tint\.a", pa):
        bad.append("passA still exempts fullbright (4096) transparent faces from the cull")
    masks = re.findall(r"t\.custom_mask = \(id & 0xFFFFFFu\) \| \(([^\n]*?) << 24\);", pa)
    if len(masks) != 2 or any(m != "(clear ? 0u : mcls)" for m in masks):
        bad.append("passA's TLAS records (cluster + slot BLAS) do not take mask 0 for a kept transparent emitter: %r"
                   % masks)

    rt = read("indra/newview/vkgfx/llcleanrtvk.cpp")
    rig = _body(rt, "inline bool rigRowHidden(const uint8_t* in)")
    if not re.search(r"if \(!\(flags & 2u\) \|\| \(flags & \(32u \| 2048u\)\)\) return false;", rig) \
            or "4096" in rig or not re.search(r"return !\(a > 1\.f / 255\.f\);", rig):
        bad.append("rigRowHidden is not 'blend, not terrain / water, alpha <= 1/255' (no fullbright exemption)")
    if not re.search(r"if \(rigRowHidden\(in\)\) continue;", rt):
        bad.append("the rigged plan no longer skips 100%-transparent rows (rigRowHidden)")
    if "h = (h ^ (rigRowHidden(in) ? 0x5A5Au : 0u))" not in rt:
        bad.append("refreshRigSet's rowSig does not hash rigRowHidden: an alpha change would not re-plan")

    common = read("indra/vkclean/shaders/clean_rt_common.glsl")
    twin = _body(common, "bool rtFaceHidden(uint id)")
    if "if ((f & 2u) == 0u || (f & (32u | 2048u)) != 0u) return false;" not in twin or "4096" in twin:
        bad.append("clean_rt_common.glsl rtFaceHidden (the rigged rule's GPU twin) changed")
    return bad


def run(ctx, result):
    bad = _problems(ctx)
    if bad:
        result.fail("\n".join(bad))
        return
    result.summary = "pass A culls transparent blend faces incl. fullbright (emitters: mask 0); rigged plan skips them"
