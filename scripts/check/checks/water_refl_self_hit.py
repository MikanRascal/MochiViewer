"""Regression guard for #1493: dark camouflage cells over the water with RT reflections on.

The RT forward pass (clean_deferred_light.comp CLEAN_DEFER_PASS 14) finds the water layer on the FLAT LL
water plane in the TLAS, moves the point onto the displaced sea (seaRayHit) and traces one reflection ray
from there. That ray's walk (rtrReflWalk) took every class but blend, the water class included. From a
trough -- the displaced point under the flat plane -- the upward reflection (rtWaterReflectDir: R.z >= 0)
met the flat plane from below a few cm away; the hit shaded as water seen from under the surface (the
water fog colour) and the water FS spliced it in place of the sky: dark blotches over every trough, the
sky only on the crests -- the sign of the Gerstner sum, at the half-resolution block grid.

(#1678 rt-plan-4) The front layer now runs on the shared hit wavefront: RT FRONT's REQ (clean_hit_wave.glsl rfwLayerGen)
moves the water hit onto the waves (rfwSeaRayHit) and flags a water receiver (RFW_WATER); RT TRACE's round 2 drops the
water class for that flag before the reflection walk (rtrReflWalkEx, kind RTR_WALK_REFL).
This check evaluates, from the production source:
  * the reflection walk's class mask for a WATER receiver of pass 14 (rtrReflWalk's rmask expression with
    the water branch's g_rtr_mask_drop, RT_MASK_* values from clean_rt_common.glsl): the water class must
    be out of it -- else a trough's reflection ray can hit the plane that stands in for its own surface;
  * the same mask for a blend / PBR receiver of pass 14: the water class must stay in (glass over the sea
    reflects the sea);
  * seaRayHit's surface: the waves VS's geometry LOD fade (seaSurface's camDist = the camera's horizontal
    distance to the undisplaced point), so the traced point -- the reflection origin and the depth the
    water FS matches -- is the drawn one, not a full-amplitude trough under a geometrically flat far sea.
The pre-#1493 source fails the first and the last.
"""
import re

NAME = "water-refl-self-hit"
STAGE = "source"
DESCRIPTION = "RT forward reflections: a water receiver's reflection ray never hits the flat water plane"
GUARDS = ("#1493: blotchy dark (hexagonal / camouflage) cells all over the water with RT reflections on "
          "(RenderVKRTReflectionsForward), the sky reflection only between them -- trough reflections "
          "hitting the flat TLAS water plane from below.")

LIGHT = "indra/vkclean/shaders/clean_deferred_light.comp"
COMMON = "indra/vkclean/shaders/clean_rt_common.glsl"
WAVES_VS = "indra/vkclean/shaders/clean_water_waves.vert"
WAVE = "indra/vkclean/shaders/clean_hit_wave.glsl"


def _block(src, start):
    """The text of the brace block whose '{' is the first one at or after start."""
    i = src.find("{", start)
    if i < 0:
        return None
    depth = 0
    for j in range(i, len(src)):
        depth += {"{": 1, "}": -1}.get(src[j], 0)
        if depth == 0:
            return src[i:j + 1]
    return None


def _strip_comments(src):
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    return re.sub(r"//[^\n]*", "", src)


def _literals(e):
    """GLSL uint literals (0x20u, 3u) -> Python ints."""
    e = re.sub(r"\b0x([0-9A-Fa-f]+)u?\b", lambda m: str(int(m.group(1), 16)), e)
    return re.sub(r"\b(\d+)u\b", r"\1", e)


def _masks(common):
    vals = {}
    for name, expr in re.findall(r"#define\s+(RT_MASK_\w+)\s+([^\n]+)", _strip_comments(common)):
        vals[name] = expr.strip()
    out = {}

    def ev(name, depth=0):
        if name in out:
            return out[name]
        if depth > 16 or name not in vals:
            raise KeyError(name)
        e = re.sub(r"\bRT_MASK_\w+\b", lambda m: "(%d)" % ev(m.group(0), depth + 1), _literals(vals[name]))
        out[name] = eval(e, {"__builtins__": {}}) & 0xFF
        return out[name]

    for n in vals:
        ev(n)
    return out


def _eval_mask(expr, masks, drop):
    e = _literals(re.sub(r"\bg_rtr_mask_drop\b", "(%d)" % drop, expr))
    e = re.sub(r"\bRT_MASK_\w+\b", lambda m: "(%d)" % masks[m.group(0)], e)
    if re.search(r"[A-Za-z_]", e):
        raise ValueError(expr)
    return eval(e, {"__builtins__": {}}) & 0xFF


def run(ctx, result):
    def read(rel):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()

    light = _strip_comments(read(LIGHT))
    wave = _strip_comments(read(WAVE))
    try:
        masks = _masks(read(COMMON))
        water = masks["RT_MASK_WATER"]
    except (KeyError, SyntaxError) as e:
        result.fail("clean_rt_common.glsl: RT_MASK_* not evaluable (%s): the check covers nothing" % e)
        return

    # the reflection walk's class mask (rtrReflWalkEx: the RTR_WALK_REFL branch of its rmask)
    m = re.search(r"RtHit\s+rtrReflWalkEx\s*\(", light)
    walk = _block(light, m.end()) if m else None
    rm = re.search(r"const\s+uint\s+rmask\s*=\s*refl\s*\?\s*\(([^;]+)\)\s*:\s*mask\s*;", walk or "")
    if not rm:
        result.fail("rtrReflWalkEx / its reflection rmask not found (moved or renamed?): the check covers nothing")
        return
    rmask = rm.group(1)

    # RT TRACE round 2 (the front layer's reflection): the water receiver's mask drop
    t = re.search(r"else\s+if\s*\(\s*front\s*\)", light)
    front = _block(light, t.end()) if t else None
    dm = re.search(r"g_rtr_mask_drop\s*=\s*\(\s*rflags\s*&\s*RFW_WATER\s*\)\s*!=\s*0u\s*\?\s*([^:]+):\s*([^;]+);",
                   front or "")
    if not dm:
        result.fail("RT TRACE's front reflection mode / its water mask drop not found: the check covers nothing")
        return
    failures = []
    water_mask = _eval_mask(rmask, masks, _eval_mask(dm.group(1), masks, 0))
    other_mask = _eval_mask(rmask, masks, _eval_mask(dm.group(2), masks, 0))
    if water_mask & water:
        failures.append("RT FRONT: a WATER receiver's reflection walk takes the water class (mask 0x%02x): a trough's "
                        "upward ray hits the flat TLAS water plane from below -- the #1493 dark cells" % water_mask)
    if not other_mask & water:
        failures.append("RT FRONT: blend / PBR receivers lost the water class (mask 0x%02x): glass over the sea no "
                        "longer reflects it" % other_mask)
    # the generator flags exactly the water receivers
    g = re.search(r"if\s*\(\s*ls\.model\s*==\s*RT_SURF_WATER\s*\)", wave)
    gb = _block(wave, g.end()) if g else ""
    if "flags |= RFW_WATER;" not in (gb or ""):
        failures.append("RT FRONT's REQ (rfwLayerGen): RFW_WATER is not set in the water branch alone")

    # rfwSeaRayHit's surface = the waves VS's (the geometry LOD fade by the horizontal camera distance)
    vs = _strip_comments(read(WAVES_VS))
    if not re.search(r"seaSurface\(\s*xy\s*,\s*length\(\s*xy\s*-\s*cam\s*\)", vs) \
            or not re.search(r"const\s+vec2\s+cam\s*=\s*ssr\.cam_origin\.xy\s*;", vs):
        failures.append("clean_water_waves.vert: the geometry LOD fade is no longer seaSurface(xy, length(xy - "
                        "ssr.cam_origin.xy), ...): re-check rfwSeaRayHit's parity and update this check")
    sr = re.search(r"vec3\s+rfwSeaRayHit\s*\(", wave)
    sea_hit = _block(wave, sr.end()) if sr else ""
    if not re.search(r"seaSurface\(\s*x0\s*,\s*length\(\s*x0\s*-\s*ssr\.cam_origin\.xy\s*\)", sea_hit or ""):
        failures.append("RT FRONT rfwSeaRayHit: the march's surface is not the drawn one (seaSurface(x0, length(x0 - "
                        "ssr.cam_origin.xy), 0.0)): far-field troughs the raster drew flat")

    if failures:
        for f in failures:
            result.fail(f)
        return
    result.summary = "water receiver walk mask 0x%02x (no water), blend/PBR 0x%02x; rfwSeaRayHit = drawn surface" % (
        water_mask, other_mask)
