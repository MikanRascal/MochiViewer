"""Guard THE LATE GI ON MOVING SURFACES (GI_LAG_MOVER, 2026-11-25): under RenderVKGILatencyFrame the combine reads last
frame's GI (clean_deferred_light.comp deferGiFetchLag). A pixel on a surface that MOVED on its own (a skinned / attached
avatar part, a rigid mover) must never take the radiance cache's WORLD cell at its current P: that cell was filled by
whatever passed through it (the avatar's other body parts, the background, its glowing attachments) -- the owner's boxy,
constantly changing pattern on a moving avatar, tinted by its emissive horns.

Checked here:
  SOURCE   deferGiLagPrev reports the mover (its motion vector off the camera-only point, or class 2 without one);
           deferGiFetchLag gates the cache cells and the reveal march on !mover and gives a mover its relaxed
           stand-in (GI_LAG_MOVER_TOL x the depth tolerance, facing within 60 degrees) from the taps / ring it
           already loaded; RenderVKGIDebug 7 shows that stand-in (code 4, yellow);
           the trace's cell priors (disocclusion prior, motion prior) skip a mover's texel (giRcvMover);
  BINDING  ensureTemporal re-points the motion target's other readers (writePdnMotion: the denoisers' binding 5, set 3
           binding 28) wherever it (re)creates or frees the target -- without it the lookup read the init placeholder
           (class 0) and no mover was ever detected (owner test of the first fix, 2026-11-25);
  MODEL    a CPU model of the decision ladder (taps -> ring -> mover stand-in / reveal march -> cache -> probes)
           with the shader's constants read from the source: a static disocclusion still takes the cache, a mover
           never does; a mover's self-disocclusion takes its own nearby texel; a mover over pure background takes
           the probes; a strict tap hit is unchanged for both.
"""
import re

NAME = "gi-lag-mover"
STAGE = "source"
DESCRIPTION = "late (one-frame-latency) GI on a moving surface: validated taps, a bounded on-surface stand-in, never a world cache cell"
GUARDS = ("Boxy, flickering cache-cell patches on moving avatars under RenderVKGILatencyFrame 1 (world cells filled by "
          "other body parts / the background / emissive attachments, read at the mover's current position).")

SHADER = "indra/vkclean/shaders/clean_deferred_light.comp"
RENDERER = "indra/newview/vkgfx/llcleanrenderervk.cpp"
PROJSTOCH = "indra/newview/vkgfx/llcleanprojstochvk.cpp"


def _strip(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def _body(src, sig):
    i = src.find(sig)
    if i < 0:
        return None
    j = src.find("{", i)
    depth = 0
    for k in range(j, len(src)):
        depth += {"{": 1, "}": -1}.get(src[k], 0)
        if depth == 0:
            return src[i:k + 1]
    return None


# ---- the CPU model (the shader's ladder; constants from the source) ----
def _choose(taps, ring, mover, tol_k, cut, cache_has_cell, march_hit):
    """taps / ring: lists of (depth_err_in_tol_units or None, cos_to_normal). Returns the source taken:
    'taps', 'ring', 'mover', 'march', 'cache', 'probes'."""
    strict = [t for t in taps if t[0] is not None and t[0] < 1.0 and t[1] >= cut]
    if strict:
        return "taps"
    best_m = None
    for e, c in taps:
        if mover and e is not None and e < tol_k and c >= cut:
            sc = e + 2.0 * (1.0 - c)
            best_m = sc if best_m is None or sc < best_m else best_m
    ring_hit = False
    for e, c in ring:
        if e is None or e >= (tol_k if mover else 1.0):
            continue
        if mover and c >= cut:
            sc = e + 2.0 * (1.0 - c)
            best_m = sc if best_m is None or sc < best_m else best_m
        if e >= 1.0 or c < 0.9:
            continue
        ring_hit = True
    if ring_hit:
        return "ring"
    if not mover and march_hit:
        return "march"
    if best_m is not None:
        return "mover"
    if not mover and cache_has_cell:
        return "cache"
    return "probes"


def _model(tol_k, cut, fails):
    bg = (40.0, 1.0)      # the background, far behind
    on = (0.2, 0.98)      # this surface, strict
    near = (2.5, 0.8)     # the own body a little off (a swung limb's neighbour, a silhouette texel)
    side = (0.5, 0.2)     # a face at 80 degrees (another surface)
    cases = (
        ("strict tap, static", [on, bg, bg, bg], [], False, True, False, "taps"),
        ("strict tap, mover", [on, bg, bg, bg], [], True, True, False, "taps"),
        ("static disocclusion keeps the cache", [bg] * 4, [bg] * 12, False, True, False, "cache"),
        ("static disocclusion, the march first", [bg] * 4, [bg] * 12, False, True, True, "march"),
        ("mover self-disocclusion: its own texel", [bg, bg, near, bg], [bg] * 12, True, True, False, "mover"),
        ("mover: the ring's near texel", [bg] * 4, [bg] * 11 + [near], True, True, False, "mover"),
        ("mover over background: probes, never the cell", [bg] * 4, [bg] * 12, True, True, True, "probes"),
        ("mover: another face is not a stand-in", [side] * 4, [side] * 12, True, True, False, "probes"),
        # a STANDING avatar (class 2, no measured motion) is not a mover: 4776fe455e's revealed back keeps the cache
        ("standing avatar's reveal keeps the cache", [bg] * 4, [bg] * 12, False, True, False, "cache"),
    )
    for name, taps, ring, mover, cell, march, want in cases:
        got = _choose(taps, ring, mover, tol_k, cut, cell, march)
        if got != want:
            fails.append("model: %s -> %s (want %s)" % (name, got, want))


def run(ctx, result):
    with open(ctx.path(SHADER), encoding="utf-8", errors="replace") as f:
        raw = f.read()
    src = _strip(raw)
    fails = []
    m = re.search(r"#define\s+GI_LAG_MOVER_TOL\s+([0-9.]+)", src)
    tol_k = float(m.group(1)) if m else None
    if tol_k is None or not (1.0 < tol_k <= 6.0):
        fails.append("GI_LAG_MOVER_TOL missing or out of (1, 6]: the mover stand-in's depth bound")
    prev = _body(src, "void deferGiLagPrev(") or ""
    if "out bool mover" not in prev or "mover = !(c.w > 1e-4) || dot(dpx, dpx) > 0.25" not in prev \
            or not re.search(r"cls == 2u && \(!\(mo\.z > 0\.0\)[^\n]*\{ mover = true; return; \}", prev):
        fails.append("deferGiLagPrev must flag a mover by MEASURED motion (over half a pixel off the camera-only point, "
                     "either class; a class-2 receiver with an unusable motion vector too) -- not every skinned pixel: "
                     "a standing avatar keeps the static ladder (ring, reveal march, cache)")
    fetch = _body(src, "vec3 deferGiFetchLag(") or ""
    if "deferGiLagPrev(P, puv, pz, mover)" not in fetch:
        fails.append("deferGiFetchLag must take the mover flag from deferGiLagPrev")
    if not re.search(r"\(gi\.cfg\.x & GI_F_CACHE\) != 0u && giCacheSlots\(\) != 0u && !mover\)", fetch):
        fails.append("deferGiFetchLag: the radiance cache cells must be gated on !mover (no world cell at a mover's P)")
    if not re.search(r"lagReveal && !mover\) bq = deferGiLagRevealMarch", fetch):
        fails.append("deferGiFetchLag: the reveal march (a static plane's walk) must be gated on !mover")
    if fetch.count("e[k] < GI_LAG_MOVER_TOL && cn >= 0.5") != 1 or "eq >= (mover ? GI_LAG_MOVER_TOL : 1.0)" not in fetch \
            or "mover && c >= 0.5 && sc < bestM" not in fetch:
        fails.append("deferGiFetchLag: the mover's relaxed stand-in (taps + ring, GI_LAG_MOVER_TOL, cos >= 0.5) missing")
    if "g_gi_lag_src = 4u" not in fetch:
        fails.append("deferGiFetchLag: the mover stand-in's debug code 4 missing")
    if "g_gi_lag_src == 4u" not in src:
        fails.append("RenderVKGIDebug 7: no colour for the mover stand-in (code 4)")
    # (the trace's side, separate commit: an A/B the owner can revert alone) the cell priors skip a MOVING receiver
    rcv = _body(src, "bool giRcvMover(") or ""
    if "receiverMotionClass" not in rcv or "#ifdef GI_REUSE_MV_BOUND" not in rcv or "return dot(dpx, dpx) > 0.25" not in rcv \
            or "if (cls == 2u) return true" in rcv:
        fails.append("giRcvMover must flag MEASURED motion from the motion target (a standing avatar is not a mover)")
    fin = _body(src, "void giReuseFinish(") or ""
    if not re.search(r"Msum <= 1\.0\s*&& visRej == 0u && !giRcvMover\(P\)\)", fin):
        fails.append("giReuseFinish: the disocclusion prior must skip a moving receiver's texel (giRcvMover)")
    if "!cellChg && !giRcvMover(P))" not in fin:
        fails.append("giReuseFinish: the motion prior must skip a moving receiver's texel (giRcvMover)")
    # MOTION-BINDINGS: the motion target's other readers re-point with it (ad6ed9c534 lost this call: set 3 binding 28
    # kept the init placeholder, every mover read as static, the boxy flicker came back)
    with open(ctx.path(RENDERER), encoding="utf-8", errors="replace") as f:
        rsrc = _strip(f.read())
    ens = _body(rsrc, "void LLCleanRendererVK::ensureTemporal(") or ""
    if ens.count("writeMotionDescriptor();") < 2 or ens.count("writePdnMotion();") != ens.count("writeMotionDescriptor();"):
        fails.append("ensureTemporal: every motion-target (re)creation / free must call writePdnMotion() (the denoisers' "
                     "binding 5 + set 3 binding 28, uReuseMotion) beside writeMotionDescriptor()")
    with open(ctx.path(PROJSTOCH), encoding="utf-8", errors="replace") as f:
        psrc = _strip(f.read())
    if "writeGiMotion();" not in (_body(psrc, "void LLCleanRendererVK::writePdnMotion(") or ""):
        fails.append("writePdnMotion must call writeGiMotion (set 3 binding 28 + the GI denoiser's motion)")
    if tol_k is not None:
        _model(tol_k, 0.5, fails)
    for f in fails:
        result.fail(f)
    if not fails:
        result.summary = "mover flag, no world cell / march for movers, bounded stand-in, priors gated, model %d cases" % 9
