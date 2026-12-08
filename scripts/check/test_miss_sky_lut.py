#!/usr/bin/env python3
"""CPU PARITY REFERENCE for the miss-sky table (#1713; clean_miss_sky_lut.comp, clean_miss_sky.glsl, clean_medium.glsl
cmBoundarySkyMarch).

The old path evaluated, per RT / GI / capture ray that left the scene (origin O, direction V),
    sky(O, V) = rolloff(cmBoundarySky(O, V))
with cmBoundarySky the physical air marched from O to the sky boundary in 32 quadratic slabs (cut at the water
plane). The table path bakes that march at the table's texel centres -- world azimuth x sqrt elevation x altitude
layers above the water (RGBA16F) -- and reads it with one trilinear tap (u repeat, v / w clamp, 8-bit sub-texel
weights as GPU filtering does), linear in altitude between two layers:
    sky_lut(O, V) = rolloff(tap(table, uv(V), w(O.z - water))).
This file ports the march to numpy (float64), on the physical-sky model of test_sky_prefix_lut.py (the
transmittance / multiple-scattering tables built by the same integrators as clean_physky_lut.comp and sampled as the
shaders sample them), and reports the error over altitudes (under the water, at it, the ground, 100 m, 500 m,
2000 m, 4000 m and values between the layers) x every direction (the whole sphere: rays go anywhere) x sun angles x
the four presets (default, hazy, physical night with the moon as a second light, a Photo Studio-style override).

    python3 scripts/check/test_miss_sky_lut.py            # the unit tests (run by the miss-sky-lut check)
    python3 scripts/check/test_miss_sky_lut.py --report [quick] [design=w,h,n,p_up,p_down,alt ...]   # the sweep
"""
import math
import os
import re
import sys
import unittest

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import test_sky_prefix_lut as sp  # noqa: E402  (the physical-sky model: Sky, tap, ray_sphere, presets)

PI = sp.PI
LUMA = sp.LUMA

# clean_miss_sky.glsl / llcleanrenderervk.h: the shipped table
LUT_W, LUT_H, LUT_N = 256, 192, 24
LUT_P_UP, LUT_P_DOWN, LUT_ALT, LUT_MIX = 0.5, 0.5, 2.5, 1.0
LUT_TOP = 4096.0
# Acceptance (the unit tests): relative luminance error of the final (rolled-off) sky colour, floor 1 % of the sky's
# peak over the sphere at that altitude.
# The max is loose on purpose: the per-ray march itself is not smooth in the direction -- each of its 32 slabs is lit
# or in the planet's shadow by its midpoint, so at twilight a ray grazing the terminator steps by up to ~7 % between
# directions 0.02 deg apart (a slab flipping), which no interpolated table (nor any smooth sky) reproduces pointwise.
# The 99.9th percentile is the parity figure (over a direction set crowded within 12 deg of the horizon); its worst,
# ~3-5 %, is a hit point a few metres above the water looking just below the horizon, where the sky between two
# layers is not linear in the height (the water-hit distance h / sin|e| saturates against the sky's extent).
MAX_REL_ERR = 0.2
P999_REL_ERR = 0.04
MEAN_REL_ERR = 0.002

ALTITUDES = (5.0, 20.0, 25.0, 37.0, 100.0, 333.0, 500.0, 1234.0, 2000.0, 3100.0, 4000.0)   # world z (water 20 m)


# ----------------------------------------------------------------------------------------------------------------
# clean_medium.glsl cmLightPlanet (air only: the extinction and source the boundary march uses)
def light_planet(sky, pos, V):
    scat, ext, s_mie, s_ray = sky.medium(pos)
    up = pos / np.linalg.norm(pos, axis=-1, keepdims=True)
    air_ext = ext * 0.001
    air_src = scat * 0.001 * sky.ambient
    lights = [(sky.light_dir, 1.0)]
    if sky.moon is not None:
        lights.append((sky.moon[0], sky.moon[1]))
    for ld, k in lights:
        ldv = np.tile(ld, (pos.shape[0], 1))
        irr = sky.light * k
        lit = np.where(sp.ray_sphere(pos + up * 0.01, ldv, sky.bottom) >= 0.0, 0.0, 1.0)[:, None]
        beam = sky.trans_tap(np.linalg.norm(pos, axis=-1), sp.dot(ldv, up)) * lit
        ms = sky.ms_tap(pos, ldv)
        mu = sp.dot(V, ldv)
        air_src = air_src + irr * (beam * (s_ray * sky.rayleigh_phase(mu)[:, None]
                                           + s_mie * sky.mie_phase(sky.mie_g, mu)[:, None]) + ms * scat) * 0.001
    return air_ext, air_src


def boundary_sky(sky, oz, V):
    """clean_medium.glsl cmBoundarySkyMarch(O, V) for an origin at world height oz (xy does not enter)."""
    n = V.shape[0]
    planet = np.tile(np.array([0.0, 0.0, sky.bottom + max(oz - sky.alt_offset, 0.0) * 0.001]), (n, 1))
    dist = sp.ray_sphere(planet, V, sky.top)
    ground = sp.ray_sphere(planet, V, sky.bottom)
    dist = np.where(ground >= 0.0, np.minimum(dist, ground), dist)
    dist = np.maximum(dist * 1000.0, 0.0)
    L, T = np.zeros((n, 3)), np.ones((n, 3))
    vz = V[:, 2]
    vzs = np.where(vz == 0.0, 1.0, vz)
    cross = (sky.water - oz) / vzs
    for i in range(32):
        a = dist * (i / 32.0) ** 2
        b = dist * ((i + 1) / 32.0) ** 2
        q = planet + V * ((a + b) * 0.0005)[:, None]
        ext, src = light_planet(sky, q, V)
        begin = np.where(vz > 0.0, np.maximum(a, cross), a)
        end = np.where(vz < 0.0, np.minimum(b, cross), b)
        if oz < sky.water:
            end = np.where(vz == 0.0, begin, end)
        L, T = sp.Sky.slab(L, T, ext, src, np.maximum(end - begin, 0.0))
    return L


# ----------------------------------------------------------------------------------------------------------------
# the table (clean_miss_sky.glsl)
class Design:
    """The table's shape: w x h directions, n altitude layers; the elevation mapping's exponents above / below the
    horizon (v = 0.5 +- 0.5 (|e| / (pi / 2))^p) and the layers' spacing exponent (h_k = top (k / (n - 1))^alt)."""
    def __init__(self, w=None, h=None, n=None, p_up=None, p_down=None, alt=None, top=LUT_TOP, mix=None):
        self.mix = LUT_MIX if mix is None else mix
        self.w = LUT_W if w is None else w
        self.h = LUT_H if h is None else h
        self.n = LUT_N if n is None else n
        self.p_up = LUT_P_UP if p_up is None else p_up
        self.p_down = LUT_P_DOWN if p_down is None else p_down
        self.alt = LUT_ALT if alt is None else alt
        self.top = top

    def __str__(self):
        return f"{self.w}x{self.h}x{self.n} up^{self.p_up:g} down^{self.p_down:g}m{self.mix:g} alt^{self.alt:g}"

    def layer_height(self, k):
        s = np.asarray(k, dtype=float) / float(self.n - 1)
        return self.top * s ** self.alt

    # g(x), x = |e| / (pi / 2) in [0, 1] -> [0, 1]: a power x^p, or (p < 0) logarithmic from x = 10^p (the
    # horizon side of a downward texel: a downward ray's water-hit distance h / sin|e| is the variable).
    # g(x), x = |e| / (pi / 2) in [0, 1] -> [0, 1]: a power x^p, or (p < 0) logarithmic from x = 10^p (the
    # horizon side of a downward texel: a downward ray's water-hit distance h / sin|e| is the variable) blended
    # with sqrt(x) by mix (1 = the logarithm alone).
    @staticmethod
    def g(x, p, mix=1.0):
        if p > 0.0:
            return x ** p
        lo = 10.0 ** p
        lg = np.clip(np.log(np.maximum(x, lo) / lo) / math.log(1.0 / lo), 0.0, 1.0)
        return mix * lg + (1.0 - mix) * np.sqrt(x)

    @staticmethod
    def g_inv(y, p, mix=1.0):
        if p > 0.0:
            return y ** (1.0 / p)
        lo = 10.0 ** p
        if mix >= 1.0:
            return lo * (1.0 / lo) ** y
        a, b = np.zeros_like(y), np.ones_like(y)   # (monotone: bisection, as the bake does)
        for _ in range(48):
            m = 0.5 * (a + b)
            hi = Design.g(m, p, mix) > y
            b = np.where(hi, m, b)
            a = np.where(hi, a, m)
        return 0.5 * (a + b)

    def uv(self, d):
        e = np.arcsin(np.clip(d[:, 2], -1.0, 1.0))
        az = np.where(np.abs(d[:, 0]) + np.abs(d[:, 1]) > 0.0, np.arctan2(d[:, 1], d[:, 0]), 0.0)
        x = np.abs(e) * (2.0 / PI)
        g = np.where(e >= 0.0, self.g(x, self.p_up), self.g(x, self.p_down, self.mix))
        return az * (0.5 / PI) + 0.5, 0.5 + 0.5 * np.sign(e) * g

    def dir(self, u, v):
        s = v * 2.0 - 1.0
        x = np.where(s >= 0.0, self.g_inv(np.abs(s), self.p_up), self.g_inv(np.abs(s), self.p_down, self.mix))
        e = np.sign(s) * x * (0.5 * PI)
        az = (u - 0.5) * (2.0 * PI)
        return np.stack([np.cos(e) * np.cos(az), np.cos(e) * np.sin(az), np.sin(e)], -1)

    def texel_dirs(self):
        x, y = np.meshgrid((np.arange(self.w) + 0.5) / self.w, (np.arange(self.h) + 0.5) / self.h)
        return self.dir(x.ravel(), y.ravel())


def build_table(sky, design):
    dirs = design.texel_dirs()
    layers = [sp.f16(boundary_sky(sky, sky.water + float(design.layer_height(k)), dirs)).reshape(design.h, design.w, 3)
              for k in range(design.n)]
    return np.stack(layers, 0)   # (n, h, w, 3)


def lookup(table, design, oz, water, d):
    """cmMissSky: the layer pair by altitude (linear in height) and one trilinear tap."""
    n = design.n
    hh = min(max(oz - water, 0.0), design.top)
    k = min(math.floor((hh / design.top) ** (1.0 / design.alt) * (n - 1)), n - 2)
    h0, h1 = float(design.layer_height(k)), float(design.layer_height(k + 1))
    f = min(max((hh - h0) / (h1 - h0), 0.0), 1.0)
    f = round(f * 256.0) / 256.0   # (8-bit sub-texel weight)
    u, v = design.uv(d)
    a = sp.tap(table[k], u, v, True, True)
    b = sp.tap(table[k + 1], u, v, True, True)
    return a * (1.0 - f) + b * f


def sphere_dirs(step_az=0.71, sparse=1):
    """The whole sphere: dense in elevation near the horizon (the water cut and the ground's limb), off the texel
    centres."""
    el = np.concatenate([np.linspace(-12.0, 12.0, 241) + 0.037, np.linspace(12.5, 89.5, 78) + 0.013,
                         np.linspace(-89.5, -12.5, 78) - 0.011])[::sparse]
    az = np.arange(0.0, 360.0, step_az) + 0.123
    E, Az = np.meshgrid(np.radians(el), np.radians(az))
    return np.stack([np.cos(E) * np.cos(Az), np.cos(E) * np.sin(Az), np.sin(E)], -1).reshape(-1, 3)


def evaluate(sky, table, design, altitudes=ALTITUDES, dirs=None):
    """Per altitude: the relative luminance error of the rolled-off sky (floor 1 % of the peak at that altitude)."""
    d = sphere_dirs() if dirs is None else dirs
    out = {}
    for oz in altitudes:
        old = sky.rolloff(boundary_sky(sky, oz, d))
        new = sky.rolloff(lookup(table, design, oz, sky.water, d))
        y_old = sp.dot(old, LUMA)
        y_new = sp.dot(new, LUMA)
        floor = 0.01 * max(float(np.max(y_old)), 1e-6)
        rel = np.abs(y_new - y_old) / np.maximum(y_old, floor)
        crel = np.max(np.abs(new - old) / np.maximum(old, floor), axis=-1)
        up = d[:, 2] >= 0.0
        hz = np.abs(d[:, 2]) < math.sin(math.radians(2.0))
        out[oz] = {"max": float(rel.max()), "mean": float(rel.mean()), "p999": float(np.quantile(rel, 0.999)), "max_rgb": float(crel.max()),
                   "up_max": float(rel[up].max()), "down_max": float(rel[~up].max()),
                   "hz_max": float(rel[hz].max()), "n": int(rel.size)}
    return out


def presets():
    """(name, Sky factory by sun elevation, the sun elevations): the sky-prefix reference's four presets."""
    return sp.presets()


class MissSkyLutParity(unittest.TestCase):
    def test_mapping(self):
        """The layers span the water to MISS_SKY_TOP; the direction mapping round-trips; the horizon on a texel edge."""
        g = Design()
        self.assertEqual(float(g.layer_height(0)), 0.0)
        self.assertAlmostEqual(float(g.layer_height(g.n - 1)), g.top)
        d = g.texel_dirs()
        u, v = g.uv(d)
        x, y = np.meshgrid((np.arange(g.w) + 0.5) / g.w, (np.arange(g.h) + 0.5) / g.h)
        self.assertLess(float(np.max(np.abs(u - x.ravel()))), 1e-9)
        self.assertLess(float(np.max(np.abs(v - y.ravel()))), 1e-9)
        self.assertEqual(g.h % 2, 0)

    def test_layer_exact(self):
        """At a layer's altitude and a texel centre the read returns the baked march (f16)."""
        sky = sp.Sky("default", 15.0)
        g = Design(64, 32, 8)
        table = build_table(sky, g)
        d = g.texel_dirs()[::5]
        for k in (0, 3, g.n - 1):
            oz = sky.water + float(g.layer_height(k))
            ref = boundary_sky(sky, oz, d)
            got = lookup(table, g, oz, sky.water, d)
            self.assertLess(float(np.max(np.abs(got - ref) / np.maximum(np.abs(ref), 1e-6))), 2e-3)

    def test_under_water(self):
        """Under the water the march sees nothing downward: the clamp to layer 0 reads the same."""
        sky = sp.Sky("default", 30.0)
        d = sphere_dirs(step_az=7.1, sparse=4)
        below = boundary_sky(sky, sky.water - 3.0, d)
        self.assertEqual(float(np.max(np.abs(below[d[:, 2] < 0.0]))), 0.0)
        self.assertEqual(float(np.max(np.abs(boundary_sky(sky, sky.water, d)[d[:, 2] < 0.0]))), 0.0)

    def test_parity_shipped_table(self):
        """The shipped table within tolerance: a low and a high sun, every altitude."""
        d = sphere_dirs(step_az=1.37, sparse=2)
        g = Design()
        for sky in (sp.Sky("default", 3.0), sp.Sky("hazy", 75.0, haze_horizon=0.5)):
            table = build_table(sky, g)
            for oz, r in evaluate(sky, table, g, dirs=d).items():
                if oz < sky.water:
                    continue   # (under the water: reported, see report())
                self.assertLess(r["max"], MAX_REL_ERR, f"{sky.name} z={oz}: {r}")
                self.assertLess(r["p999"], P999_REL_ERR, f"{sky.name} z={oz}: {r}")
                self.assertLess(r["mean"], MEAN_REL_ERR, f"{sky.name} z={oz}: {r}")


def _miss_sky_deadband_constants():
    """Read the shipped sub-texel deadband constants from llcleanmissskyvk.cpp (single source of truth)."""
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    path = os.path.join(root, "indra", "newview", "vkgfx", "llcleanmissskyvk.cpp")
    with open(path, encoding="utf-8") as f:
        src = f.read()
    names = ("kMissSkyDirMinFrac", "kMissSkyDirLocalFrac", "kMissSkyDirMaxRad",
             "kMissSkyScalarRelEps", "kMissSkyCoeffAbsEps", "kMissSkyColorAbsEps", "kMissSkyMoonAbsEps")
    out = {}
    for name in names:
        m = re.search(r"constexpr\s+float\s+" + name + r"\s*=\s*([0-9.eE+-]+)f?\s*;", src)
        if not m:
            raise AssertionError(f"{name} missing from llcleanmissskyvk.cpp")
        out[name] = float(m.group(1))
    return out, src


def _dir_eps_rad(z_a, z_b, cfg):
    half_pi = 0.5 * PI
    half_h = 0.5 * float(LUT_H)
    min_texel = half_pi / (half_h * half_h)
    min_eps = cfg["kMissSkyDirMinFrac"] * min_texel
    abs_el = math.asin(min(max(min(abs(z_a), abs(z_b)), 0.0), 1.0))
    local_texel = (2.0 * half_pi / half_h) * math.sqrt(abs_el / half_pi)
    return min(max(cfg["kMissSkyDirLocalFrac"] * local_texel, min_eps), cfg["kMissSkyDirMaxRad"])


def _key_matches(a, b, cfg):
    """Python mirror of vkMissSkyKeyMatches in llcleanmissskyvk.cpp."""
    if any(not math.isfinite(x) for x in a[:38]) or any(not math.isfinite(x) for x in b[:38]):
        return False
    for idx in (19, 36, 37, 27, 3, 7, 11, 15, 23, 24, 25, 26):
        if a[idx] != b[idx]:
            return False

    def dir_near(i0):
        eps = _dir_eps_rad(a[i0 + 2], b[i0 + 2], cfg)
        chord = 2.0 * math.sin(0.5 * eps)
        d2 = sum((a[i0 + c] - b[i0 + c]) ** 2 for c in range(3))
        return d2 <= chord * chord

    if not dir_near(16):
        return False
    if a[19] > 1.5 and not dir_near(32):
        return False

    def scalar_near(x, y, abs_eps):
        return abs(x - y) <= abs_eps + cfg["kMissSkyScalarRelEps"] * max(abs(x), abs(y))

    for i in range(3):
        if not scalar_near(a[i], b[i], cfg["kMissSkyCoeffAbsEps"]):
            return False
        if not scalar_near(a[4 + i], b[4 + i], cfg["kMissSkyCoeffAbsEps"]):
            return False
        if not scalar_near(a[8 + i], b[8 + i], cfg["kMissSkyCoeffAbsEps"]):
            return False
        if not scalar_near(a[12 + i], b[12 + i], cfg["kMissSkyColorAbsEps"]):
            return False
        if not scalar_near(a[20 + i], b[20 + i], cfg["kMissSkyColorAbsEps"]):
            return False
        if not scalar_near(a[28 + i], b[28 + i], cfg["kMissSkyColorAbsEps"]):
            return False
    if not scalar_near(a[31], b[31], cfg["kMissSkyColorAbsEps"]):
        return False
    if a[19] > 1.5 and not scalar_near(a[35], b[35], cfg["kMissSkyMoonAbsEps"]):
        return False
    return True


def _sample_key(sun_el_deg=30.0, sun_az_deg=45.0, mode=1.0):
    k = [0.0] * 40
    k[0:3] = [5.802e-3, 13.558e-3, 33.1e-3]
    k[3] = 6360.0
    k[4:7] = [3.996e-3, 3.996e-3, 3.996e-3]
    k[7] = 6460.0
    k[8:11] = [4.440e-3, 4.440e-3, 4.440e-3]
    k[11] = 0.8
    k[12:15] = [6.4, 6.0, 5.6]
    k[15] = 0.0
    el, az = math.radians(sun_el_deg), math.radians(sun_az_deg)
    k[16:19] = [math.cos(el) * math.cos(az), math.cos(el) * math.sin(az), math.sin(el)]
    k[19] = mode
    k[20:23] = [0.22, 0.25, 0.30]
    k[23], k[24], k[25], k[26], k[27] = -1.0 / 8.0, -1.0 / 1.2, 0.3, 1.5, 0.0
    k[28:32] = [1.0, 1.0, 1.0, 1.0]
    if mode > 1.5:
        mel, maz = math.radians(20.0), math.radians(210.0)
        k[32:35] = [math.cos(mel) * math.cos(maz), math.cos(mel) * math.sin(maz), math.sin(mel)]
        k[35] = 0.25
    k[36] = 1.0
    k[37] = 20.0
    return k


class MissSkyDeadband(unittest.TestCase):
    def test_deadband_strictly_sub_texel(self):
        """Angular deadband stays strictly below the 256 x 192 table's elevation and azimuth texels everywhere."""
        cfg, src = _miss_sky_deadband_constants()
        self.assertIn("vkMissSkyKeyMatches(key, mMissSkyKey)", src)
        self.assertNotIn("std::memcmp(key, mMissSkyKey", src)
        az_texel = 2.0 * PI / float(LUT_W)
        min_el_texel = (0.5 * PI) / ((0.5 * LUT_H) ** 2)
        self.assertLess(_dir_eps_rad(0.0, 0.0, cfg), min_el_texel)
        self.assertLess(cfg["kMissSkyDirMaxRad"], 0.1 * az_texel)
        for deg in (0.0, 0.5, 3.0, 15.0, 45.0, 80.0):
            z = math.sin(math.radians(deg))
            eps = _dir_eps_rad(z, z, cfg)
            local_el = (PI / (0.5 * LUT_H)) * math.sqrt(math.radians(deg) / (0.5 * PI)) if deg > 0.0 else min_el_texel
            self.assertLess(eps, local_el, f"deadband >= elevation texel at {deg} deg")
            self.assertLess(eps, az_texel, f"deadband >= azimuth texel at {deg} deg")

    def test_day_cycle_drift_skips_then_rebuilds(self):
        """Tiny 1-frame SL day-cycle drift skips rebuild; crossing the sub-texel threshold immediately rebuilds."""
        cfg, _ = _miss_sky_deadband_constants()
        # SL 4-hour day cycle: 0.025 deg/s -> ~0.00039 deg/frame at 64 FPS.
        for base_el in (0.5, 3.0, 30.0):
            base = _sample_key(sun_el_deg=base_el)
            # Single-frame drift (~0.0004 deg + 0.005% color drift) must NOT rebuild.
            tiny = _sample_key(sun_el_deg=base_el + 0.0004)
            tiny[12] *= 1.00005
            tiny[20] *= 0.99995
            self.assertTrue(_key_matches(base, tiny, cfg), f"unexpected rebuild on 1-frame drift at el={base_el}")

            # Crossing the sub-texel threshold must IMMEDIATELY rebuild.
            eps_deg = math.degrees(_dir_eps_rad(base[18], base[18], cfg))
            crossed = _sample_key(sun_el_deg=base_el + eps_deg * 1.15)
            self.assertFalse(_key_matches(base, crossed, cfg), f"missed rebuild past deadband at el={base_el}")

            # Over 200 frames of steady 64 FPS day-cycle sun motion, >= 90% of bakes are skipped.
            baked = base
            rebuilds = 0
            for f in range(1, 201):
                cur = _sample_key(sun_el_deg=base_el + f * (0.025 / 64.0))
                if not _key_matches(cur, baked, cfg):
                    rebuilds += 1
                    baked = cur
            self.assertLess(rebuilds, 20, f"too many rebuilds ({rebuilds}/200) at el={base_el}")

    def test_discrete_and_eep_changes_rebuild_immediately(self):
        """Discrete / structural parameters and EEP preset jumps rebuild on the exact frame they change."""
        cfg, _ = _miss_sky_deadband_constants()
        base = _sample_key(sun_el_deg=25.0, mode=1.0)
        # Mode switch (sun-only -> sun+moon), water height, altitude offset, medium on/off
        for idx, val in ((19, 2.0), (36, 0.0), (37, 20.01), (27, 10.0), (11, 0.79)):
            mod = list(base)
            mod[idx] = val
            self.assertFalse(_key_matches(base, mod, cfg), f"discrete change at key[{idx}] did not rebuild")
        # Moon direction / moon intensity in physical-night mode
        night_base = _sample_key(sun_el_deg=-5.0, mode=2.0)
        night_moon_lit = list(night_base)
        night_moon_lit[35] *= 1.01
        self.assertFalse(_key_matches(night_base, night_moon_lit, cfg))
        # EEP preset color / density / haze shift (1% change > 0.2% deadband)
        for idx in (0, 12, 20, 28, 31):
            mod = list(base)
            mod[idx] *= 1.01
            self.assertFalse(_key_matches(base, mod, cfg), f"EEP shift at key[{idx}] did not rebuild")
        # Non-finite value forces rebuild
        bad = list(base)
        bad[12] = float("nan")
        self.assertFalse(_key_matches(base, bad, cfg))

    def test_deadband_edge_sky_step_imperceptible(self):
        """At the deadband edge, the sky radiance change across the sphere stays < 1% (invisible in RT/GI)."""
        cfg, _ = _miss_sky_deadband_constants()
        d = sphere_dirs(step_az=6.0, sparse=5)
        for el in (0.5, 3.0, 15.0, 45.0):
            z = math.sin(math.radians(el))
            step_deg = math.degrees(_dir_eps_rad(z, z, cfg))
            s0 = sp.Sky("default", el)
            s1 = sp.Sky("default", el + step_deg)
            y0 = sp.dot(s0.rolloff(boundary_sky(s0, 25.0, d)), LUMA)
            y1 = sp.dot(s1.rolloff(boundary_sky(s1, 25.0, d)), LUMA)
            floor = 0.01 * max(float(np.max(y0)), 1e-6)
            rel = np.abs(y1 - y0) / np.maximum(y0, floor)
            self.assertLess(float(rel.max()), 0.01, f"deadband edge step too large at el={el}: max={rel.max():.4f}")


def designs_from_argv():
    out = []
    for a in sys.argv:
        if a.startswith("design="):
            f = a[7:].split(",")
            out.append(Design(int(f[0]), int(f[1]), int(f[2]), float(f[3]), float(f[4]), float(f[5]),
                              mix=float(f[6]) if len(f) > 6 else 1.0))
    return out or [Design()]


def report():
    """--report [design=w,h,n,p_up,p_down,alt ...] [quick]: the sweep (default: the shipped design)."""
    designs = designs_from_argv()
    quick = "quick" in sys.argv
    print("relative luminance error of the rolled-off miss sky over the whole sphere (floor 1 % of the peak); "
          "up / down: above / below the horizontal; hz: within 2 deg of it")
    print("design                              preset   sun     z      max      mean     max_rgb  up_max   down_max hz_max   p99.9")
    d = sphere_dirs(step_az=1.37, sparse=2) if quick else sphere_dirs()
    summary = {}
    for g in designs:
        for name, make, suns in presets():
            for e in suns:
                sky = make(e)
                table = build_table(sky, g)
                for oz, r in evaluate(sky, table, g, dirs=d).items():
                    agg = summary.setdefault(str(g), {"max": 0.0, "means": [], "up": 0.0, "down": 0.0, "hz": 0.0,
                                                      "worst": None, "uw": 0.0, "p999": 0.0,
                                                      "mb": g.w * g.h * g.n * 8 / 1048576.0})
                    if oz < sky.water:
                        agg["uw"] = max(agg["uw"], r["max"])
                    else:
                        if r["max"] > agg["max"]:
                            agg["worst"] = (name, e, oz)
                        agg["max"] = max(agg["max"], r["max"])
                        agg["up"] = max(agg["up"], r["up_max"])
                        agg["down"] = max(agg["down"], r["down_max"])
                        agg["hz"] = max(agg["hz"], r["hz_max"])
                        agg["means"].append(r["mean"])
                        agg["p999"] = max(agg["p999"], r["p999"])
                    print(f"{str(g):35s} {name:8s} {e:5.1f} {oz:7.1f} {r['max']:.2e} {r['mean']:.2e} "
                          f"{r['max_rgb']:.2e} {r['up_max']:.2e} {r['down_max']:.2e} {r['hz_max']:.2e} {r['p999']:.2e}", flush=True)
    print("\nsummary (worst over presets x sun angles x altitudes at or above the water; mean = mean of the "
          "configurations' means; under water: the origin below the water, clamped to it)")
    for name, a in summary.items():
        print(f"{name:35s} max {a['max']:.2e} (at {a['worst']})  mean {np.mean(a['means']):.2e}  up {a['up']:.2e}  "
              f"down {a['down']:.2e}  horizon {a['hz']:.2e}  worst p99.9 {a['p999']:.2e}  under water {a['uw']:.2e}  "
              f"{a['mb']:.1f} MB")


if __name__ == "__main__":
    if "--report" in sys.argv:
        report()
    else:
        unittest.main()
