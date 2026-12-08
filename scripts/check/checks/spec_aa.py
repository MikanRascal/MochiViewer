"""Regression guard for specular aliasing on glossy normal-mapped surfaces (the wood-door moire, 2026-11-24).

A glossy dark-wood door with a wavy normal map turned into large swirling blotches at a distance, at native
DLAA as well as upscaled. Two causes:
  * no specular anti-aliasing: the GGX / Blinn-Phong lobe kept its material width while the normal turned over
    between neighbouring pixels, so the highlight was point-sampled below the normal's frequency;
  * the material mip bias: normal maps took taaLodBias (RenderVKTAAMipBias -0.5, DLSS's -1 at every scale), a
    mip sharper than the pixel, feeding the lobe frequencies the temporal resolve cannot average.
The fix: the lit surfaces' lobe is widened by the screen-space variance of the final shading normal
(indra/vkclean/shaders/clean_spec_aa.h, shared by the shader and the fixture) once, where the G-buffer is
written, so every consumer reads it; the data maps (normal, bump taps, ORM / specular) sample with dataLodBias
(the render scale's log2 only).

  * the fixture (scripts/check/test_spec_aa.cpp, host C++ compiler): identity at zero variance, never sharper,
    the kappa clamp (inf / NaN safe), monotone, 8-bit G2.x storage, legacy gloss floor, the door case, and the
    water glint's former inline kernel equal to the shared one;
  * source wiring: surfaceSpecAA runs after weatherSurface and before gbufferPack in the G-buffer write, after
    the reflect test and before the pack in the split transparency's front layer, after weatherSurface in the
    forward shade(); every normal-map / bump / ORM sample of the lit FS, the normal pre-pass and the receiver
    normal uses dataLodBias.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "spec-aa"
STAGE = "source"
DESCRIPTION = "Specular AA at the G-buffer roughness write + no sharpening mip bias on normal / ORM maps (clean_spec_aa.h)"
GUARDS = ("Specular moire / swirling blotches on glossy normal-mapped surfaces at a distance: no lobe widening for "
          "the normal's sub-pixel variance, or normal maps sampled with the TAA / DLSS sharpening bias.")

SH = "indra/vkclean/shaders/"


def _body(src, sig):
    """The text of the function whose definition starts with `sig`, up to its closing brace at column 0."""
    i = src.find(sig)
    if i < 0:
        return ""
    j = src.find("\n}\n", i)
    return src[i:j] if j > 0 else ""


def _order(text, names):
    """True when every name occurs in text, each after the previous one."""
    pos = -1
    for n in names:
        k = text.find(n, pos + 1)
        if k < 0:
            return False
        pos = k
    return True


def _wiring(ctx):
    missing = []

    def read(rel):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()

    draw = read(SH + "clean_draw.frag")
    if '#include "clean_spec_aa.h"' not in draw:
        missing.append("clean_draw.frag does not include clean_spec_aa.h")
    aa = _body(draw, "void surfaceSpecAA(inout SurfaceLit s)")
    if not aa:
        missing.append("clean_draw.frag has no surfaceSpecAA")
    else:
        if not re.search(r"dFdx\(s\.N\).*dFdy\(s\.N\)", aa):
            missing.append("surfaceSpecAA does not take the final shading normal's screen derivatives")
        if "specAARough(s.rough" not in aa or "specAAGloss(s.gloss" not in aa:
            missing.append("surfaceSpecAA does not widen both the PBR roughness and the legacy gloss")
    # the G-buffer write (main under CLEAN_GBUFFER)
    g = draw[draw.find("#ifdef CLEAN_GBUFFER\n// ---- G-BUFFER variant"):]
    gmain = _body(g, "void main()")
    if not _order(gmain, ["decodeSurface(", "weatherSurface(", "surfaceSpecAA(s);", "gbufferPack("]):
        missing.append("the G-buffer main does not run decodeSurface -> weatherSurface -> surfaceSpecAA -> gbufferPack")
    front = _body(draw, "void bsFrontMain(Material m)")
    if not _order(front, ["bsFrontReflects(", "weatherSurface(", "surfaceSpecAA(s);", "gbufferPack("]):
        missing.append("bsFrontMain does not run surfaceSpecAA after its reflect test / weatherSurface and before its pack")
    pick = _body(draw, "void bsPickMain(Material m)")
    if "surfaceSpecAA" in pick:
        missing.append("bsPickMain widens the surface: its reflect test must see what bsFrontMain's sees")
    shade = _body(draw, "vec4 shade(Material m)")
    if not _order(shade, ["weatherSurface(", "surfaceSpecAA(s);"]):
        missing.append("the forward shade() does not run surfaceSpecAA after weatherSurface")
    if aa and "s.glossW = legacyGlossWeight(s);" not in aa:
        missing.append("surfaceSpecAA does not keep the legacy gloss weight (s.glossW) before widening the gloss")
    bs = _body(draw, "vec4 bsShade(Material m, SurfaceLit s, float alpha)")
    if not _order(bs, ["surfaceSpecAA(s);", "bsVolumeLight("]):
        missing.append("bsShade does not widen the deep layers' lobe before the volume light")
    # the legacy gloss WEIGHT stays the material's (G2.y) while the lobe (G2.x) widens
    gb = read(SH + "clean_gbuffer.glsl")
    if "y = legacyGlossWeight(s);" not in gb or "s.glossW = g2.y;" not in gb:
        missing.append("clean_gbuffer.glsl does not carry the legacy gloss weight in G2.y")
    sl = read(SH + "clean_surface_light.glsl")
    if "fresnel *= legacyGlossWeight(s);" not in sl:
        missing.append("lightSurface's legacy glossy env is not weighted by legacyGlossWeight (the un-widened gloss)")
    # data-map mip bias
    fi = read(SH + "clean_frame_info.glsl")
    if "float dataLodBias(uint flags)" not in fi:
        missing.append("clean_frame_info.glsl has no dataLodBias")
    sites = {
        SH + "clean_draw.frag": draw,
        SH + "clean_prepass_normal.frag": read(SH + "clean_prepass_normal.frag"),
        SH + "clean_receiver_normal.glsl": read(SH + "clean_receiver_normal.glsl"),
    }
    for rel, src in sites.items():
        for line in src.splitlines():
            if re.search(r"(normal_handle|mr_handle)\.x\)\]", line) and "texture(" in line and "taaLodBias" in line:
                missing.append("%s samples a normal / ORM map with taaLodBias: %s" % (rel, line.strip()))
            if "legacyBumpTN(" in line and "taaLodBias" in line:
                missing.append("%s runs the bump preset taps with taaLodBias: %s" % (rel, line.strip()))
    water = read(SH + "clean_water.frag")
    if "specAAKernel(" not in water or '#include "clean_spec_aa.h"' not in water:
        missing.append("clean_water.frag's glint does not use the shared kernel (clean_spec_aa.h)")
    return missing


def run(ctx, result):
    hdr = ctx.path(SH + "clean_spec_aa.h")
    if not os.path.isfile(hdr):
        result.fail(SH + "clean_spec_aa.h is missing: no specular anti-aliasing")
        return
    missing = _wiring(ctx)
    if missing:
        result.fail("\n".join(missing))
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the spec-aa fixture not run (source wiring checked)")
        result.summary = "wiring only (no compiler)"
        return
    src = ctx.path("scripts/check/test_spec_aa.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_spec_aa")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-Werror", "-I" + os.path.dirname(hdr), src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "lobe widening identity / clamp / monotone / G2 / legacy floor / door + G-buffer and bias wiring"
