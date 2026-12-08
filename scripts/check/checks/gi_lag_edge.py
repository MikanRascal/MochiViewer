"""Guard THE LATE GI AT THE SCREEN'S EDGES (#1561, GI_LAG_EDGE): under RenderVKGILatencyFrame the combine reads last
frame's GI (clean_deferred_light.comp deferGiFetchLag). A pixel a turn, a zoom out or a dolly back brought in at the
screen's edge lay OFF last frame's screen: no tap, no ring texel. It went straight to the radiance cache's world cell at
P (blocks stretched along grazing floors / steps, last resolved whenever the camera last looked there) or, with none,
to the probes' ambient with UNOCCLUDED probe specular -- the owner's smear at every leading edge of a turn, which
RenderVKGILatencyFrame 0 hid and RenderVKGILagRevealSearch 0 did not change (the march never ran off screen).

Checked here:
  SOURCE   deferGiFetchLag enters its texel search off last frame's screen for a STATIC receiver under
           RenderVKGILagRevealSearch (not stale, last-frame depth > 0), runs the 4 taps and the ring only ON last
           frame's screen (a clamped tap off screen is another point: the clamp-to-edge smear), and calls the reveal
           march once, in edge mode off screen; the march's minimum motion (the ring's 1.5 texels) applies on screen
           only; a mover keeps the old ladder off screen (no march, no cell).
  MODEL    a CPU model of deferGiLagRevealMarch (the same projection, tangents, finite-difference Jacobian, steps and
           3 % / normal validation) against a scene of planes seen by last frame's camera: a yaw turn onto a floor and
           onto a wall, a zoom out, a dolly back, and a slow turn under 1.5 GI texels per frame each find a texel of
           the same plane inside last frame's screen near its edge; a plane hidden at last frame's edge by an occluder
           finds none (the cache / probes, as before); the on-screen mode keeps its 1.5-texel minimum.
"""
import math
import re

NAME = "gi-lag-edge"
STAGE = "source"
DESCRIPTION = "late (one-frame-latency) GI: a surface entering at the screen's edge walks its plane back into last frame's screen"
GUARDS = ("#1561: smeared bands / ghosts at the screen's edges on every turn or zoom under RenderVKGILatencyFrame 1 "
          "(off-screen reprojections went straight to the cache's world cells or the unoccluded probes).")

SHADER = "indra/vkclean/shaders/clean_deferred_light.comp"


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


# ---- small vector helpers ----
def _add(a, b): return tuple(x + y for x, y in zip(a, b))
def _sub(a, b): return tuple(x - y for x, y in zip(a, b))
def _mul(a, s): return tuple(x * s for x in a)
def _dot(a, b): return sum(x * y for x, y in zip(a, b))
def _cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def _norm(a):
    n = math.sqrt(_dot(a, a))
    return _mul(a, 1.0 / n)


class _Cam:
    """A pinhole camera: clip = (x / tan(fx/2), y / tan(fy/2), -, w = view depth) -- uv = clip.xy / w * 0.5 + 0.5."""
    def __init__(self, pos, yaw_deg, pitch_deg, fovy_deg, aspect):
        y, p = math.radians(yaw_deg), math.radians(pitch_deg)
        self.c = pos
        self.f = (math.cos(p) * math.cos(y), math.cos(p) * math.sin(y), math.sin(p))
        self.r = _norm(_cross(self.f, (0.0, 0.0, 1.0)))
        self.u = _cross(self.r, self.f)
        self.ty = math.tan(math.radians(fovy_deg) * 0.5)
        self.tx = self.ty * aspect

    def clip(self, P):
        d = _sub(P, self.c)
        return (_dot(d, self.r) / self.tx, _dot(d, self.u) / self.ty, _dot(d, self.f))

    def uv(self, P):
        x, y, w = self.clip(P)
        return ((x / w * 0.5 + 0.5, y / w * 0.5 + 0.5), w) if w > 1e-4 else (None, w)

    def ray(self, uv):
        return _norm(_add(self.f, _add(_mul(self.r, (2.0 * uv[0] - 1.0) * self.tx), _mul(self.u, (2.0 * uv[1] - 1.0) * self.ty))))


def _hit(cam, uv, planes):
    """The nearest plane hit along the pixel's ray: (view depth, plane index) or (0, -1). planes: (point, normal, bound)
    -- bound(P) limits a finite plane (an occluder panel)."""
    d = cam.ray(uv)
    best, bi = None, -1
    for i, (p0, n, bound) in enumerate(planes):
        dn = _dot(d, n)
        if abs(dn) < 1e-9:
            continue
        t = _dot(_sub(p0, cam.c), n) / dn
        if t <= 1e-4:
            continue
        P = _add(cam.c, _mul(d, t))
        if bound is not None and not bound(P):
            continue
        if best is None or t < best:
            best, bi = t, i
    if best is None:
        return 0.0, -1
    return _dot(_mul(d, best), cam.f), bi


def _march(P, N, prev, cur, dims, planes, edge, min_ld_on, min_ld_edge):
    """deferGiLagRevealMarch, step for step. Returns the texel (qx, qy) or None."""
    puv, pw = prev.uv(P)
    if puv is None:
        return None
    D = dims
    c1uv, c1w = cur.uv(P)
    if c1uv is None:
        return None
    d = (c1uv[0] - puv[0], c1uv[1] - puv[1])
    Ld = math.hypot(d[0] * D[0], d[1] * D[1])
    if not (Ld > (min_ld_edge if edge else min_ld_on)):
        return None
    Tx = _norm(_cross(N, (0.0, 0.0, 1.0)) if abs(N[2]) < 0.9 else _cross(N, (1.0, 0.0, 0.0)))
    Ty = _cross(N, Tx)
    h = max(0.01 * pw, 0.005)
    ux, _ = prev.uv(_add(P, _mul(Tx, h)))
    uy, _ = prev.uv(_add(P, _mul(Ty, h)))
    if ux is None or uy is None:
        return None
    jx = ((ux[0] - puv[0]) / h, (ux[1] - puv[1]) / h)
    jy = ((uy[0] - puv[0]) / h, (uy[1] - puv[1]) / h)
    det = jx[0] * jy[1] - jx[1] * jy[0]
    if not abs(det) > 1e-12:
        return None
    T = _add(_mul(Tx, (jy[1] * d[0] - jy[0] * d[1]) / det), _mul(Ty, (jx[0] * d[1] - jx[1] * d[0]) / det))
    tmax = min(1.5 + 2.0 / Ld, 64.0 / Ld)
    for k in range(1, 17):
        t = ((k + 1) >> 1) * (tmax / 8.0) if (k & 1) else -(k >> 1) * (tmax / 8.0)
        Q = _add(P, _mul(T, t))
        uq, cw = prev.uv(Q)
        if uq is None or not (0.0 <= uq[0] <= 1.0 and 0.0 <= uq[1] <= 1.0):
            continue
        q = (min(max(int(math.floor(uq[0] * D[0])), 0), D[0] - 1), min(max(int(math.floor(uq[1] * D[1])), 0), D[1] - 1))
        az, pi = _hit(prev, ((q[0] + 0.5) / D[0], (q[1] + 0.5) / D[1]), planes)
        if not az > 0.0 or abs(az - cw) >= max(cw * 0.03, 0.05):
            continue
        if abs(_dot(N, planes[pi][1])) < 0.9:   # (the GEOM normal test, nrm on)
            continue
        return q
    return None


def _edge_pixels(cur, prev, planes, plane, side):
    """Pixels of this frame on `plane` that lay off last frame's screen: the outermost (this frame's very edge, the
    furthest off last frame's screen) and the innermost the scan finds, scanning this frame's rows / columns inward
    from the edge `side` ('right', 'left', 'top', 'bottom'), where `plane` is what this frame sees. [] when none."""
    p0, n, _ = plane
    first = last = None
    for i in range(400):
        s = (i + 0.5) / 400.0
        for j in (0.25, 0.5, 0.75) if side in ("right", "left") else (0.25, 0.5, 0.75):
            uv = {"right": (1.0 - s * 0.5, j), "left": (s * 0.5, j), "top": (j, 1.0 - s * 0.5), "bottom": (j, s * 0.5)}[side]
            d = cur.ray(uv)
            dn = _dot(d, n)
            if abs(dn) < 1e-9:
                continue
            t = _dot(_sub(p0, cur.c), n) / dn
            if t <= 1e-4:
                continue
            P = _add(cur.c, _mul(d, t))
            if planes[_hit(cur, uv, planes)[1]] is not plane:   # (another plane in front of it this frame)
                continue
            puv, pw = prev.uv(P)
            if puv is None or not pw > 1e-4:
                continue
            if 0.0 <= puv[0] <= 1.0 and 0.0 <= puv[1] <= 1.0:
                continue
            first = P if first is None else first
            last = P
    return [] if first is None else [first, last]


def _model(min_ld_on, min_ld_edge, fails):
    dims = (480, 270)
    asp = 16.0 / 9.0
    floor = ((0.0, 0.0, 0.0), (0.0, 0.0, 1.0), None)
    wall = ((20.0, 0.0, 0.0), (-1.0, 0.0, 0.0), None)
    eye = (0.0, 0.0, 1.7)
    cases = []
    # a yaw turn of 3 degrees / frame to the right (yaw 3 -> 0: the right edge brings in new floor), then to the left
    cases.append(("yaw turn onto the floor", _Cam(eye, 3.0, -25.0, 60.0, asp), _Cam(eye, 0.0, -25.0, 60.0, asp),
                  [floor], floor, "right", True))
    cases.append(("yaw turn onto a wall", _Cam(eye, -3.0, 0.0, 60.0, asp), _Cam(eye, 0.0, 0.0, 60.0, asp),
                  [wall, floor], wall, "left", True))
    cases.append(("zoom out (field of view widens)", _Cam(eye, 0.0, -20.0, 55.0, asp), _Cam(eye, 0.0, -20.0, 60.0, asp),
                  [wall, floor], floor, "bottom", True))
    cases.append(("dolly back", _Cam((0.0, 0.0, 1.7), 0.0, -20.0, 60.0, asp), _Cam((-0.2, 0.0, 1.7), 0.0, -20.0, 60.0, asp),
                  [wall, floor], floor, "bottom", True))
    cases.append(("slow turn (< 1.5 GI texels / frame)", _Cam(eye, 0.15, -25.0, 60.0, asp), _Cam(eye, 0.0, -25.0, 60.0, asp),
                  [floor], floor, "right", True))
    # an occluder panel 1.5 m from the eye over last frame's right fifth (ending at its edge) hides the floor there: the
    # walk must not take it
    prev = _Cam(eye, 3.0, -25.0, 60.0, asp)
    pc = _add(eye, _mul(prev.f, 1.5))

    def _right_fifth(P, cam=prev):
        uv, w = cam.uv(P)
        return uv is not None and 0.8 < uv[0] <= 1.0   # (it ends at last frame's edge)

    panel = (pc, _mul(prev.f, -1.0), _right_fifth)
    cases.append(("the plane hidden at last frame's edge", prev, _Cam(eye, 0.0, -25.0, 60.0, asp),
                  [panel, floor], floor, "right", False))
    n_ok = 0
    for name, prev, cur, planes, plane, side, want in cases:
        pixels = _edge_pixels(cur, prev, planes, plane, side)
        if not pixels:
            fails.append("model: %s -- no off-screen pixel in the scene setup" % name)
            continue
        good = True
        for where, P in zip(("outermost", "innermost"), pixels):
            q = _march(P, plane[1], prev, cur, dims, planes, True, min_ld_on, min_ld_edge)
            if want and q is None:
                fails.append("model: %s, %s pixel -- the edge walk found no texel of the plane" % (name, where))
                good = False
            elif not want and q is not None:
                fails.append("model: %s, %s pixel -- the edge walk took texel %s, off the plane" % (name, where, q))
                good = False
            elif want:
                # the texel lies on the same plane, near last frame's edge on the side the pixel entered from
                gap = {"left": q[0], "right": dims[0] - 1 - q[0], "bottom": q[1], "top": dims[1] - 1 - q[1]}[side]
                if gap > 40:
                    fails.append("model: %s, %s pixel -- texel %s is %d texels inside the edge (want the edge's "
                                 "neighbourhood)" % (name, where, q, gap))
                    good = False
        n_ok += 1 if good else 0
    # the ON-screen mode keeps its 1.5-texel minimum (the ring covers smaller steps there)
    prev, cur = _Cam(eye, 0.15, -25.0, 60.0, asp), _Cam(eye, 0.0, -25.0, 60.0, asp)
    pixels = _edge_pixels(cur, prev, [floor], floor, "right")
    if pixels and _march(pixels[-1], floor[1], prev, cur, dims, [floor], False, min_ld_on, min_ld_edge) is not None:
        fails.append("model: the on-screen march ran under its 1.5-texel minimum")
    return n_ok


def run(ctx, result):
    with open(ctx.path(SHADER), encoding="utf-8", errors="replace") as f:
        src = _strip(f.read())
    fails = []
    march = _body(src, "ivec2 deferGiLagRevealMarch(") or ""
    if not re.search(r"ivec2 deferGiLagRevealMarch\([^)]*\bbool edge\)", march):
        fails.append("deferGiLagRevealMarch must take an edge flag (the off-screen mode)")
    m = re.search(r"if \(!\(Ld > \(edge \? ([0-9.]+) : ([0-9.]+)\)\) \|\| isinf\(Ld\)\) return ivec2\(-1\);", march)
    min_ld_edge, min_ld_on = (float(m.group(1)), float(m.group(2))) if m else (None, None)
    if m is None or min_ld_on < 1.0 or min_ld_edge > 0.5:
        fails.append("deferGiLagRevealMarch: the minimum motion (the ring's 1.5 texels) must apply on screen only")
    fetch = _body(src, "vec3 deferGiFetchLag(") or ""
    if not re.search(r"const bool onLast = all\(greaterThanEqual\(puv, vec2\(0\.0\)\)\) && all\(lessThanEqual\(puv, vec2\(1\.0\)\)\);",
                     fetch):
        fails.append("deferGiFetchLag: onLast (puv on last frame's screen) missing")
    if not re.search(r"if \(!stale && pz > 1e-4 && \(onLast \|\| \(lagReveal && !mover\)\)\)", fetch):
        fails.append("deferGiFetchLag: the texel search must run off last frame's screen for a static receiver under "
                     "RenderVKGILagRevealSearch (not stale, last-frame depth > 0)")
    if not re.search(r"if \(onLast\)\s*\{\s*const vec2 f = puv \* vec2\(dims\) - 0\.5;", fetch):
        fails.append("deferGiFetchLag: the 4 taps + ring must run only on last frame's screen (a clamped off-screen tap "
                     "is another point: the clamp-to-edge smear)")
    calls = re.findall(r"deferGiLagRevealMarch\(([^;]*)\);", fetch)
    if len(calls) != 1 or not calls[0].rstrip().endswith("!onLast"):
        fails.append("deferGiFetchLag: one reveal-march call (one inlined copy), in edge mode off last frame's screen")
    if not re.search(r"lagReveal && !mover\) bq = deferGiLagRevealMarch", fetch):
        fails.append("deferGiFetchLag: the march stays gated on RenderVKGILagRevealSearch and !mover")
    n = 0
    if min_ld_on is not None:
        n = _model(min_ld_on, min_ld_edge, fails)
    for f in fails:
        result.fail(f)
    if not fails:
        result.summary = "off-screen walk wired (static, reveal on, one call), model %d cases" % (n + 1)
