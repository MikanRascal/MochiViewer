"""Split transparency's lighting volume: jittered cells, accumulated on every frame over valid history (2026-11-25).

The owner saw noise on alpha-blend surfaces lit by the volume -- mostly IN SHADOW (a hair strand on another avatar, more
surfaces with RenderVKBlendSplitFront 0) -- and a boxy pattern on windows. Stage A (clean_bs_volume.frag) evaluated every
cell at its centre and blended its lighting with the reprojected previous build at a fixed 0.25 on ray-traced frames
only: the per-frame terms (one jittered sun disc ray set, one stochastic local-light pick, the raw radiance-cache cells)
kept 0.38 of their deviation (all of it on plain frames), the centre point drew the cell lattice wherever the light is
discontinuous (a pane between a lit outside and a dark inside, the cache's 0.25 m cells), and the plain trilinear
history read averaged the opaque cull's zero cells in. The front layer (stage C) read the raw cache cells too.

Guards:
  * the rule (clean_bs_temporal.h) through its CPU fixture (scripts/check/test_bs_temporal.cpp): quieter in shadow,
    unbiased, cells converge to their footprint's average (no lattice), uniform jitter, exact valid-cell history,
    running-mean start, bounded lag;
  * the volume's wiring: the header included, the lighting at the jittered point, the tail and the reprojection at the
    centre, the cells stored premultiplied by their confidence (cell 3's alpha; culled 0) and every reader dividing
    by it (bsVolumeRead, the history read), one sun ray (CLEAN_RT_RECEIVER_RAYS) and rtReceiverRays honouring it;
  * the host applies the weight on every frame of the main slot (not ray-traced frames only); the default floor 0.1;
  * stage C's front layer takes pass 14's resolved GI (deferXluGiIn through giForwardRefl's hook) before the raw cells.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "bs-temporal"
STAGE = "source"
DESCRIPTION = "split volume: jittered cells accumulated every frame over valid history; front layer's resolved GI"
GUARDS = ("Noisy alpha-blend layers in shadow and a cell lattice (boxes) on windows lit by the split's volume "
          "(owner report 2026-11-25).")

SH = "indra/vkclean/shaders/"


def _wiring(ctx):
    def read(rel):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()

    bad = []
    vol = read(SH + "clean_bs_volume.frag")
    dc = read(SH + "clean_draw_common.glsl")
    sl = read(SH + "clean_surface_light.glsl")
    dl = read(SH + "clean_deferred_light.comp")
    cpp = read("indra/newview/vkgfx/llcleanrenderervk.cpp")
    xml = read("indra/newview/app_settings/settings.xml")
    if '#include "clean_bs_temporal.h"' not in vol:
        bad.append("clean_bs_volume.frag does not include clean_bs_temporal.h")
    i_def = vol.find("#define CLEAN_RT_RECEIVER_RAYS 1u")
    i_inc = vol.find('#include "clean_draw_common.glsl"')
    if i_def < 0 or i_inc < 0 or i_def > i_inc:
        bad.append("the volume must take ONE sun ray per cell and frame (#define CLEAN_RT_RECEIVER_RAYS 1u before "
                   "clean_draw_common.glsl)")
    rr = dc[dc.find("uint rtReceiverRays()"):]
    rr = rr[:rr.find("\n}") + 2]
    if "#if defined(CLEAN_RT_RECEIVER_RAYS)" not in rr or "return CLEAN_RT_RECEIVER_RAYS;" not in rr:
        bad.append("rtReceiverRays does not honour CLEAN_RT_RECEIVER_RAYS first")
    hr = vol[vol.find("bool bsHistRead("):]
    hr = hr[:hr.find("\n}") + 2]
    if not hr or "bsHistLenOf(s.a, aMin)" not in hr or "BS_HIST_MIN_LEN" not in hr or "const float iw = 1.0 / s.a;" not in hr:
        bad.append("bsHistRead must divide the filtered history by its filtered confidence (premultiplied cells) and "
                   "reject a read under BS_HIST_MIN_LEN")
    com = read(SH + "clean_bs_common.glsl")
    rd = com[com.find("void bsVolumeRead("):]
    rd = rd[:rd.find("\n}") + 2]
    if not rd or "1.0 / s.a" not in rd:
        bad.append("clean_bs_common.glsl bsVolumeRead must divide the premultiplied cells by the filtered confidence")
    for rel in ("clean_draw.frag", "clean_bs_debug.frag"):
        t = read(SH + rel)
        if "bsVolumeRead(" not in t or re.search(r"textureLod\(uBs(ShR|ShG|ShB|Sun),", t):
            bad.append(rel + ": the volume's lighting cells must be read through bsVolumeRead (they are premultiplied)")
    main = vol[vol.find("void main()"):]
    for needle, why in (
            ("bsJitterAxis(nh.x, frame, BS_JIT_X)", "the lighting point is not jittered inside the cell"),
            ("const vec3 P = accum ? bsViewPoint(uvj, vzj) : Pc;", "the lighting is not evaluated at the jittered point"),
            ("const vec3 rel = Pc - bs.cam.xyz;", "the history is not reprojected from the cell centre"),
            ("bsHistRead(vec3(puv, clamp(pw, 0.0, 1.0)), aMin, hR, hG, hB, hS, nPrev)",
             "the history is not the confidence-weighted read"),
            ("bsTemporalAlpha(nPrev, aMin)", "the blend weight is not the running-mean rule"),
            ("const float conf = bsConfidence(bsHistLenNext(nPrev, aW), aW);", "cell 3's alpha is not the confidence"),
            ("vec4(clamp(sun.rgb, vec3(0.0), lim.rgb) * conf, conf)", "the cells are not stored premultiplied"),
            ("bsTail(vec3(float(i)), Pc)", "the tail is not evaluated at the centre (it is fresh every frame)"),
            ("imageStore(uBsOutSun, cell, vec4(0.0));", "culled cells must store history length 0")):
        if needle not in main:
            bad.append("clean_bs_volume.frag: " + why)
    if re.search(r"bsPrm\.knobs\[2\] = traced \?", cpp):
        bad.append("the host still applies the volume's temporal weight on ray-traced frames only")
    if "bsPrm.knobs[2] = mBlendSplit->slot() == 0u ? llclamp((F32)s_bs_tw, 0.02f, 1.f) : 1.f;" not in cpp:
        bad.append("the host's knobs[2] is not the setting on every main-slot frame (1 offscreen)")
    if '"RenderVKBlendSplitTemporal", 0.1f' not in cpp:
        bad.append("RenderVKBlendSplitTemporal's cached default is not 0.1")
    m = re.search(r"<key>RenderVKBlendSplitTemporal</key>.*?<real>([0-9.]+)</real>", xml, re.S)
    if not m or abs(float(m.group(1)) - 0.1) > 1e-6:
        bad.append("settings.xml: RenderVKBlendSplitTemporal's default is not 0.1")
    if "#ifdef CLEAN_GI_FORWARD_RESOLVED" not in sl or "if (!CLEAN_GI_FORWARD_RESOLVED(P, E, wf))" not in sl:
        bad.append("giForwardRefl has no resolved-read hook (CLEAN_GI_FORWARD_RESOLVED)")
    if "#define CLEAN_GI_FORWARD_RESOLVED(P, E, wf) deferXluGiIn(P, E, wf)" not in dl \
            or "bool deferXluGiIn(vec3 P, out vec3 E, out float wf)\n{" not in dl:
        bad.append("stage C (DEFER_XLU) does not read pass 14's resolved front-layer GI (deferXluGiIn)")
    else:
        fn = dl[dl.find("bool deferXluGiIn(vec3 P, out vec3 E, out float wf)\n{"):]
        fn = fn[:fn.find("\n}") + 2]
        if "5 * hsz.y" not in fn or "abs(vz - z) > 0.02 * vz + 0.05" not in fn:
            bad.append("deferXluGiIn must read rows [5 h, 6 h) on the layer's own depth")
    return bad


def run(ctx, result):
    bad = _wiring(ctx)
    if bad:
        result.fail("\n".join(bad))
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the accumulation fixture not run (source wiring checked)")
        result.summary = "wiring only (no compiler)"
        return
    src = ctx.path("scripts/check/test_bs_temporal.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_bs_temporal")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-I" + ctx.path(SH.rstrip("/")), src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    lines = [l for l in r.stdout.splitlines() if l.startswith(("SHADOW", "LATTICE"))]
    result.summary = "; ".join(lines) + " + wiring"
