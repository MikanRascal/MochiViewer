#!/usr/bin/env python3
"""CPU PARITY REFERENCE for the sky-prefix LUT (#1713 A3-A5; clean_sky_prefix_lut.comp, clean_atmos_common.glsl
skyPrefixUv / skyPrefixApply, clean_medium.glsl cmSkyPrefix / cmPrefixAffine).

The old path evaluated, per pixel and per direction V from the view's eye O,
    sky(V) = rolloff(cmSkyPrefix(raw(V), O, V))
with raw the physical sky (the Hillaire sky-view / transmittance / multiple-scattering tables) and the prefix an
eight-slab march of the camera medium (clean_medium.glsl cmFiniteWithAir). The LUT path bakes the prefix's affine
map (A, B) at the table's texel centres (RGBA16F) and reads it bilinearly (u repeat, v clamp, 8-bit sub-texel
weights as GPU filtering does):
    sky_lut(V) = rolloff(raw(V) * A_lut(V) + B_lut(V)).
This file ports both to numpy (float64; the GPU tables -- transmittance 256 x 64, MS 32 x 32, sky view 192 x 108 --
are built by the same integrators as clean_physky_lut.comp and sampled as the shaders sample them) and reports the
error over a grid of directions x sun angles x four parameter presets (default, hazy, physical night, a Photo
Studio-style override). Only the analytic prefix is modelled: on screen the old path read the froxel grid, which
integrates the same medium (a coarser, trilinear version of it), plus local fog volumes this file does not model.
Directions are those a view shows (within ~84 degrees of its forward axis): the prefix's end distance jumps where
the view's forward factor reaches 0 (cmSkyPrefixEnds), a circle no on-screen pixel crosses.

    python3 scripts/check/test_sky_prefix_lut.py            # the unit tests (run by the sky-prefix-lut check)
    python3 scripts/check/test_sky_prefix_lut.py --report   # the full resolution sweep, both table designs
"""
import math
import sys
import unittest

import numpy as np

PI = 3.14159265
LUMA = np.array([0.2126, 0.7152, 0.0722])

# clean_atmos_common.glsl / llcleanrenderervk.h: the shipped table
LUT_W, LUT_H = 384, 192
# Acceptance (the unit tests): relative luminance error of the final sky colour, floor 1 % of the sky's peak, over
# the directions within VIEW_HALF_ANGLE of the view's forward axis (every desktop view; a VR eye's ~130-degree
# diagonal). 'edge_max' also reports out to ~84 degrees, where the prefix's end distance (grid / forward factor)
# grows fastest with the angle.
VIEW_HALF_ANGLE = 70.0
MAX_REL_ERR = 0.02
MEAN_REL_ERR = 0.002


# ----------------------------------------------------------------------------------------------------------------
# small vector helpers (arrays of shape (..., 3))
def dot(a, b):
    return np.sum(a * b, axis=-1)


def norm(a):
    return a / np.maximum(np.linalg.norm(a, axis=-1, keepdims=True), 1e-30)


def srgb_to_linear(c):
    c = np.clip(np.asarray(c, dtype=float), 0.0, 64.0)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def tap(tex, u, v, wrap_u=False, frac8=False):
    """Bilinear sample of tex (H, W, C) at normalized (u, v), texel centres, clamp to edge (u repeat when wrap_u).
    frac8: the sub-texel weights quantised to 1/256 (GPU texture filtering)."""
    h, w = tex.shape[:2]
    x = np.asarray(u, dtype=float) * w - 0.5
    y = np.asarray(v, dtype=float) * h - 0.5
    x0 = np.floor(x)
    y0 = np.floor(y)
    fx = x - x0
    fy = y - y0
    if frac8:
        fx = np.round(fx * 256.0) / 256.0
        fy = np.round(fy * 256.0) / 256.0
    x0 = x0.astype(np.int64)
    y0 = y0.astype(np.int64)
    x1 = x0 + 1
    y1 = y0 + 1
    if wrap_u:
        x0 %= w
        x1 %= w
    else:
        x0 = np.clip(x0, 0, w - 1)
        x1 = np.clip(x1, 0, w - 1)
    y0 = np.clip(y0, 0, h - 1)
    y1 = np.clip(y1, 0, h - 1)
    fx = fx[..., None]
    fy = fy[..., None]
    a = tex[y0, x0] * (1 - fx) + tex[y0, x1] * fx
    b = tex[y1, x0] * (1 - fx) + tex[y1, x1] * fx
    return a * (1 - fy) + b * fy


def ray_sphere(r0, rd, R):
    """clean_physky.glsl pkRaySphere, vectorised."""
    b = 2.0 * dot(rd, r0)
    c = dot(r0, r0) - R * R
    delta = b * b - 4.0 * c
    s = np.sqrt(np.maximum(delta, 0.0))
    sol0 = (-b - s) * 0.5
    sol1 = (-b + s) * 0.5
    out = np.maximum(0.0, np.minimum(sol0, sol1))
    out = np.where(sol0 < 0.0, np.maximum(0.0, sol1), out)
    out = np.where(sol1 < 0.0, np.maximum(0.0, sol0), out)
    out = np.where((sol0 < 0.0) & (sol1 < 0.0), -1.0, out)
    return np.where(delta < 0.0, -1.0, out)


def unit_to_sub(u, res):
    return (u + 0.5 / res) * (res / (res + 1.0))


def sub_to_unit(u, res):
    return (u - 0.5 / res) * (res / (res - 1.0))


# ----------------------------------------------------------------------------------------------------------------
# the frame's parameters (llcleanphysskyvk.cpp physSkyFill; llcleanvolfogvk.cpp the medium view)
class Sky:
    def __init__(self, name, sun_elev, sun_az=30.0, cam_z=50.0, water=20.0, blue_density=(0.2447, 0.4487, 0.7599),
                 blue_horizon=(0.4954, 0.4954, 0.6399), haze_horizon=0.19, light_srgb=(0.74, 0.78, 0.90),
                 ambient_srgb=(0.35, 0.35, 0.35), amb_k=1.0, sigma0=2.4e-4, scale_h=32.0, start=16.0,
                 max_opacity=0.7, moon=None, night=False, grid_far=256.0):
        self.name = name
        self.bottom, self.top = 6360.0, 6460.0
        self.rayleigh = np.array([5.802e-3, 13.558e-3, 33.1e-3]) * np.clip(
            np.array(blue_density) / np.array([0.2447, 0.4487, 0.7599]), 0.0, 6.0)
        self.mie_scat = np.full(3, 3.996e-3)
        self.mie_ext = np.full(3, 4.440e-3)
        self.mie_g = 0.8
        self.light = srgb_to_linear(light_srgb) * 8.0
        self.view_km = round(min(max(cam_z * 0.001, 0.0), 60.0) * 100.0) * 0.01
        e, a = math.radians(sun_elev), math.radians(sun_az)
        self.light_dir = np.array([math.cos(e) * math.cos(a), math.cos(e) * math.sin(a), math.sin(e)])
        self.ambient = srgb_to_linear(ambient_srgb) * 0.3 * amb_k
        self.ray_exp, self.mie_exp = -1.0 / 8.0, -1.0 / 1.2
        self.albedo, self.highlight, self.alt_offset = 0.3, 1.5, 0.0
        self.ray_tint = np.clip(np.array(blue_horizon) / np.array([0.4954, 0.4954, 0.6399]), 0.0, 2.0)
        self.mie_tint = min(max(math.sqrt(max(haze_horizon, 0.0) / 0.19), 0.0), 2.0)
        # the camera medium (ssr.haze / haze_mode / medium[0])
        self.water = water
        self.sigma0, self.scale_h, self.start = sigma0, scale_h, start
        self.tau_cap = -math.log(max(1.0 - max_opacity, 1e-6))   # LLHaze::opacityOpticalDepth
        self.base = water
        self.grid_far = grid_far
        self.eye = np.array([0.0, 0.0, cam_z])
        # physical night: the moon as a second light (physky[4].w = 2), the twilight floor
        self.moon = None
        if moon is not None:
            me, ma, gain = moon
            me, ma = math.radians(me), math.radians(ma)
            self.moon = (np.array([math.cos(me) * math.cos(ma), math.cos(me) * math.sin(ma), math.sin(me)]), gain)
        self.night = night
        self.build_tables()

    # ---- clean_physky.glsl ----
    def medium(self, p):
        h = np.linalg.norm(p, axis=-1) - self.bottom
        d_mie = np.exp(self.mie_exp * h)[..., None]
        d_ray = np.exp(self.ray_exp * h)[..., None]
        d_ozo = np.clip(np.where(h < 25.0, h / 15.0 - 2.0 / 3.0, -h / 15.0 + 8.0 / 3.0), 0.0, 1.0)[..., None]
        ozone = np.array([0.650e-3, 1.881e-3, 0.085e-3])
        scat_mie = np.minimum(d_mie * self.mie_scat * max(self.mie_tint, 0.0), d_mie * self.mie_ext)
        scat_ray = d_ray * self.rayleigh * np.clip(self.ray_tint, 0.0, 1.0)
        ext = d_mie * self.mie_ext + d_ray * self.rayleigh + d_ozo * ozone
        return scat_mie + scat_ray, ext, scat_mie, scat_ray

    def trans_uv(self, vh, vzc):
        B, T = self.bottom, self.top
        H = math.sqrt(T * T - B * B)
        rho = np.sqrt(np.maximum(0.0, vh * vh - B * B))
        disc = vh * vh * (vzc * vzc - 1.0) + T * T
        d = np.maximum(0.0, -vh * vzc + np.sqrt(np.maximum(disc, 0.0)))
        d_min = T - vh
        d_max = rho + H
        return (d - d_min) / np.maximum(d_max - d_min, 1e-6), rho / max(H, 1e-6)

    def trans_tap(self, vh, vzc):
        u, v = self.trans_uv(vh, vzc)
        return tap(self.trans, u, v)

    def ms_tap(self, pos, ld):
        h = np.linalg.norm(pos, axis=-1)
        u = np.clip(dot(ld, pos / h[..., None]) * 0.5 + 0.5, 0.0, 1.0)
        v = np.clip((h - self.bottom) / (self.top - self.bottom), 0.0, 1.0)
        return tap(self.ms, unit_to_sub(u, 32.0), unit_to_sub(v, 32.0))

    @staticmethod
    def rayleigh_phase(c):
        return 3.0 / (16.0 * PI) * (1.0 + c * c)

    @staticmethod
    def mie_phase(g, c):
        k = 3.0 / (8.0 * PI) * (1.0 - g * g) / (2.0 + g * g)
        return k * (1.0 + c * c) / np.maximum(1.0 + g * g - 2.0 * g * c, 1e-4) ** 1.5

    def integrate(self, pos, d, sun, ground, count, variable, mie_ray, use_ms, light, trans_pass=False):
        """clean_physky_lut.comp pkIntegrate, vectorised over the leading axis."""
        n = d.shape[0]
        L = np.zeros((n, 3))
        od = np.zeros((n, 3))
        msas1 = np.zeros((n, 3))
        t_bot = ray_sphere(pos, d, self.bottom)
        t_top = ray_sphere(pos, d, self.top)
        t_max = np.where(t_bot < 0.0, np.where(t_top < 0.0, 0.0, t_top), np.where(t_top > 0.0, np.minimum(t_top, t_bot), 0.0))
        valid = ~((t_bot < 0.0) & (t_top < 0.0))
        cnt = np.full(n, float(count))
        if variable:
            cnt = 8.0 + (32.0 - 8.0) * np.clip(t_max * 0.01, 0.0, 1.0)
        cnt_floor = np.floor(cnt)
        t_max_floor = t_max * cnt_floor / cnt
        cos_t = dot(sun, d)
        mie_p = self.mie_phase(self.mie_g, cos_t)[:, None]
        ray_p = self.rayleigh_phase(cos_t)[:, None]
        thr = np.ones((n, 3))
        t = np.zeros(n)
        seg = 0.3
        for s in range(int(np.max(np.ceil(cnt))) if n else 0):
            act = (s < cnt) & valid
            if variable:
                t0 = (s / cnt_floor) ** 2 * t_max_floor
                t1r = ((s + 1.0) / cnt_floor) ** 2
                t1 = np.where(t1r > 1.0, t_max, t_max_floor * t1r)
                tt = t0 + (t1 - t0) * seg
                dt = t1 - t0
            else:
                new_t = t_max * (s + seg) / cnt
                dt = new_t - t
                tt = new_t
            t = np.where(act, tt, t)
            P = pos + tt[:, None] * d
            scat, ext, s_mie, s_ray = self.medium(P)
            sod = ext * dt[:, None]
            st = np.exp(-sod)
            ph = np.linalg.norm(P, axis=-1)
            up = P / ph[:, None]
            szc = dot(sun, up)
            trs = np.ones((n, 3)) if trans_pass else self.trans_tap(ph, szc)
            phase = (s_mie * mie_p + s_ray * ray_p) if mie_ray else scat / (4.0 * PI)
            t_earth = ray_sphere(P + 0.01 * up, sun, self.bottom)
            shadow = np.where(t_earth >= 0.0, 0.0, 1.0)[:, None]
            ms = np.zeros((n, 3))
            if use_ms:
                mu = np.clip(szc * 0.5 + 0.5, 0.0, 1.0)
                mv = np.clip((ph - self.bottom) / (self.top - self.bottom), 0.0, 1.0)
                ms = tap(self.ms, unit_to_sub(mu, 32.0), unit_to_sub(mv, 32.0))
            S = light * (shadow * trs * phase + ms * scat)
            e7 = np.maximum(ext, 1e-7)
            m = act[:, None]
            od += np.where(m, sod, 0.0)
            msas1 += np.where(m, thr * (scat - scat * st) / e7, 0.0)
            L += np.where(m, thr * (S - S * st) / e7, 0.0)
            thr = np.where(m, thr * st, thr)
        if ground:
            hit = valid & (t_max == t_bot) & (t_bot > 0.0)
            P = pos + t_bot[:, None] * d
            ph = np.linalg.norm(P, axis=-1)
            up = P / ph[:, None]
            szc = dot(sun, up)
            trs = self.trans_tap(ph, szc)
            ndl = np.clip(dot(up, sun), 0.0, 1.0)[:, None]
            L += np.where(hit[:, None], light * trs * thr * ndl * self.albedo / PI, 0.0)
        return L, od, msas1

    def build_tables(self):
        # transmittance 256 x 64
        W, H = 256, 64
        x, y = np.meshgrid((np.arange(W) + 0.5) / W, (np.arange(H) + 0.5) / H)
        u, v = x.ravel(), y.ravel()
        B, T = self.bottom, self.top
        Hh = math.sqrt(T * T - B * B)
        rho = Hh * v
        vh = np.sqrt(rho * rho + B * B)
        d_min = T - vh
        d_max = rho + Hh
        dd = d_min + u * (d_max - d_min)
        mu = np.where(dd == 0.0, 1.0, (Hh * Hh - rho * rho - dd * dd) / (2.0 * vh * np.maximum(dd, 1e-30)))
        mu = np.clip(mu, -1.0, 1.0)
        pos = np.stack([np.zeros_like(vh), np.zeros_like(vh), vh], -1)
        d = np.stack([np.zeros_like(mu), np.sqrt(np.maximum(1.0 - mu * mu, 0.0)), mu], -1)
        _, od, _ = self.integrate(pos, d, d, False, 40, False, False, False, np.ones(3), trans_pass=True)
        self.trans = np.exp(-od).reshape(H, W, 3)
        # multiple scattering 32 x 32 (64 sphere directions)
        R = 32
        x, y = np.meshgrid((np.arange(R) + 0.5) / R, (np.arange(R) + 0.5) / R)
        u, v = sub_to_unit(x.ravel(), R), sub_to_unit(y.ravel(), R)
        szc = u * 2.0 - 1.0
        sun = np.stack([np.zeros_like(szc), np.sqrt(np.clip(1.0 - szc * szc, 0.0, 1.0)), szc], -1)
        h = self.bottom + np.clip(v + 0.01, 0.0, 1.0) * (self.top - self.bottom - 0.01)
        pos = np.stack([np.zeros_like(h), np.zeros_like(h), h], -1)
        fms = np.zeros((R * R, 3))
        l2 = np.zeros((R * R, 3))
        self.ms = np.zeros((R, R, 3))   # (the MS pass reads no MS)
        for z in range(64):
            i, j = 0.5 + z // 8, 0.5 + z % 8
            th = 2.0 * PI * (i / 8.0)
            ph = math.acos(1.0 - 2.0 * (j / 8.0))
            dz = np.tile(np.array([math.cos(th) * math.sin(ph), math.sin(th) * math.sin(ph), math.cos(ph)]), (R * R, 1))
            L, _, m1 = self.integrate(pos, dz, sun, True, 20, False, False, False, np.ones(3))
            fms += m1 * (4.0 * PI) / 64.0
            l2 += L * (4.0 * PI) / 64.0
        iso = 1.0 / (4.0 * PI)
        self.ms = (l2 * iso / np.maximum(1.0 - fms * iso, 1e-3)).reshape(R, R, 3)
        # sky view 192 x 108, a half per light
        self.view = [self.sky_view(self.light_dir)]
        if self.moon is not None:
            self.view.append(self.sky_view(self.moon[0]))

    def view_height(self):
        return self.bottom + max(self.view_km, 0.001)

    def sky_view(self, ldir):
        W, H = 192, 108
        x, y = np.meshgrid((np.arange(W) + 0.5) / W, (np.arange(H) + 0.5) / H)
        u, v = sub_to_unit(x.ravel(), W), sub_to_unit(y.ravel(), H)
        vh = self.view_height()
        vhor = math.sqrt(max(vh * vh - self.bottom ** 2, 0.0))
        beta = math.acos(min(max(vhor / vh, -1.0), 1.0))
        zh = PI - beta
        c1 = 1.0 - 2.0 * v
        vzc = np.where(v < 0.5, np.cos(zh * (1.0 - c1 * c1)), np.cos(zh + beta * (v * 2.0 - 1.0) ** 2))
        lvc = -((u * u) * 2.0 - 1.0)
        szc = min(max(ldir[2], -1.0), 1.0)
        sun = norm(np.array([math.sqrt(max(1.0 - szc * szc, 0.0)), 0.0, szc]))
        vzs = np.sqrt(np.maximum(1.0 - vzc * vzc, 0.0))
        d = np.stack([vzs * lvc, vzs * np.sqrt(np.maximum(1.0 - lvc * lvc, 0.0)), vzc], -1)
        pos = np.tile(np.array([0.0, 0.0, vh]), (d.shape[0], 1))
        L, _, _ = self.integrate(pos, d, np.tile(sun, (d.shape[0], 1)), False, 30, True, True, True, self.light)
        return L.reshape(H, W, 3)

    def sky_view_uv(self, ground, vzc, lvc, vh):
        vhor = math.sqrt(max(vh * vh - self.bottom ** 2, 0.0))
        beta = math.acos(min(max(vhor / vh, -1.0), 1.0))
        zh = PI - beta
        ang = np.arccos(np.clip(vzc, -1.0, 1.0))
        up = 1.0 - np.sqrt(np.maximum(1.0 - ang / zh, 0.0))
        dn = np.sqrt(np.maximum((ang - zh) / max(beta, 1e-6), 0.0)) * 0.5 + 0.5
        vv = np.where(ground, dn, up * 0.5)
        uu = np.sqrt(np.clip(-lvc * 0.5 + 0.5, 0.0, 1.0))
        return unit_to_sub(uu, 192.0), unit_to_sub(vv, 108.0)

    def view_half(self, d, fwd, side, ground, vh, ldir, half):
        lop_x = dot(ldir[None, :], fwd)
        lop_y = dot(ldir[None, :], side)
        ll = np.sqrt(lop_x * lop_x + lop_y * lop_y)
        lvc = np.where(ll > 1e-4, lop_x / np.maximum(ll, 1e-30), 1.0)
        u, v = self.sky_view_uv(ground, d[:, 2], lvc, vh)
        v = np.clip(v * 108.0, 0.5, 107.5) / 108.0
        return tap(self.view[half], u, v)

    def twilight_floor(self, d):
        if not self.night:
            return np.zeros_like(d)
        s = self.light_dir
        e = math.degrees(math.asin(min(max(s[2], -1.0), 1.0)))
        if e > 0.5 or e < -12.0:
            return np.zeros_like(d)

        def smooth(a, b, x):
            t = np.clip((x - a) / (b - a), 0.0, 1.0)
            return t * t * (3.0 - 2.0 * t)

        amp = 0.12 * 2.0 ** (0.7 * min(e, 0.0)) * smooth(0.5, -1.5, e) * smooth(-12.0, -9.0, e) * smooth(-0.05, 0.0, d[:, 2])
        amp = np.where(d[:, 2] < -0.05, 0.0, amp)
        sl = math.hypot(s[0], s[1])
        dl = np.hypot(d[:, 0], d[:, 1])
        az = np.where((sl > 1e-4) & (dl > 1e-4),
                      0.5 + 0.5 * (d[:, 0] * s[0] + d[:, 1] * s[1]) / np.maximum(sl * dl, 1e-30), 0.5)
        h = np.maximum(d[:, 2], 0.0)
        toward = az * az * np.exp(-h / (0.10 + 0.012 * -e))
        band = 0.15 * np.exp(-h / 0.35)
        L = np.maximum(self.light, 0.0)
        lum = float(np.dot(L, LUMA))
        hue = L / max(lum, 1e-6)
        return (amp * lum)[:, None] * (toward[:, None] * (0.7 * np.array([1.6, 0.85, 0.45]) + 0.3 * hue)
                                       + band[:, None] * (0.7 * np.array([0.74, 0.98, 1.96]) + 0.3 * hue))

    def raw(self, d):
        """clean_atmos_common.glsl physkySkyRaw (space at altitude off)."""
        vh = self.view_height()
        pos = np.array([0.0, 0.0, vh])
        side = np.cross(np.array([0.0, 0.0, 1.0]), d)
        sl = np.linalg.norm(side, axis=-1, keepdims=True)
        side = np.where(sl > 1e-4, side / np.maximum(sl, 1e-30), np.array([0.0, 1.0, 0.0]))
        fwd = np.cross(side, np.array([0.0, 0.0, 1.0]))
        ground = ray_sphere(np.tile(pos, (d.shape[0], 1)), d, self.bottom) >= 0.0
        L = self.view_half(d, fwd, side, ground, vh, self.light_dir, 0)
        L = np.maximum(L, self.twilight_floor(d))
        if self.moon is not None:
            L = L + self.moon[1] * self.view_half(d, fwd, side, ground, vh, self.moon[0], 1)
        T = self.trans_tap(np.full(d.shape[0], vh), np.maximum(d[:, 2], 0.0))
        return L + self.ambient * self.ray_tint * (1.0 - T)

    def rolloff(self, L):
        W = self.highlight
        return L / (1.0 + dot(L, LUMA)[:, None] / W) if W > 0.0 else L

    # ---- clean_medium.glsl: the camera medium's finite prefix (the analytic branch) ----
    @staticmethod
    def exp_integral(x):
        small = np.abs(x) < 1e-3
        xs = np.where(small, 1.0, x)
        return np.where(small, 1.0 - x * 0.5 + x * x / 6.0 - x * x * x / 24.0, (1.0 - np.exp(-xs)) / xs)

    @staticmethod
    def cm_phase(c, g):
        return (1.0 - g * g) / (4.0 * PI * np.maximum(1.0 + g * g - 2.0 * g * c, 1e-4) ** 1.5)

    def cm_light(self, P, V):
        pos = np.stack([np.zeros(P.shape[0]), np.zeros(P.shape[0]),
                        self.bottom + np.maximum(P[:, 2] - self.alt_offset, 0.0) * 0.001], -1)
        scat, ext, s_mie, s_ray = self.medium(pos)
        up = pos / np.linalg.norm(pos, axis=-1, keepdims=True)
        air_ext = ext * 0.001
        air_src = scat * 0.001 * self.ambient
        height_src = np.tile(0.9 * self.ambient, (P.shape[0], 1))
        lights = [(self.light_dir, 1.0)]
        if self.moon is not None:
            lights.append((self.moon[0], self.moon[1]))
        for ld, k in lights:
            ldv = np.tile(ld, (P.shape[0], 1))
            irr = self.light * k
            lit = np.where(ray_sphere(pos + up * 0.01, ldv, self.bottom) >= 0.0, 0.0, 1.0)[:, None]
            beam = self.trans_tap(np.linalg.norm(pos, axis=-1), dot(ldv, up)) * lit
            ms = self.ms_tap(pos, ldv)
            mu = dot(V, ldv)
            air_src = air_src + irr * (beam * (s_ray * self.rayleigh_phase(mu)[:, None]
                                               + s_mie * self.mie_phase(self.mie_g, mu)[:, None]) + ms * scat) * 0.001
            height_src = height_src + 0.9 * irr * (beam * self.cm_phase(mu, 0.6)[:, None] + ms)
        return air_ext, air_src, height_src

    def layer_column(self, low, dz, dist, base, H):
        dzs = np.where(dz == 0.0, 1.0, dz)
        below = np.clip(base - low, 0.0, dz)
        above = dz - below
        flat = dist * np.exp(-np.maximum(low - base, 0.0) / H)
        return np.where(dz == 0.0, flat,
                        dist * (below / dzs + np.exp(-np.maximum(low - base, 0.0) / H) * (above / dzs) * self.exp_integral(above / H)))

    def height_tau(self, O, V, begin, end):
        begin = np.maximum(begin, self.start)
        H = max(self.scale_h, 0.5)
        vz = V[:, 2]
        vzs = np.where(vz == 0.0, 1.0, vz)
        crossing = (self.water - O[2]) / vzs
        begin = np.where(vz > 0.0, np.maximum(begin, crossing), begin)
        end = np.where(vz < 0.0, np.minimum(end, crossing), end)
        ok = end > begin
        if O[2] < self.water:
            ok &= vz != 0.0
        za = O[2] + vz * begin
        zb = O[2] + vz * end
        col = self.layer_column(np.minimum(za, zb), np.abs(vz) * (end - begin), end - begin, self.base, H)
        return np.where(ok & (self.sigma0 > 0.0), self.sigma0 * col, 0.0)

    @staticmethod
    def slab(L, T, ext, src, dist):
        opt = np.maximum(ext, 0.0) * dist[:, None]
        tr = np.exp(-opt)
        integ = Sky.exp_integral(opt) * dist[:, None]
        return L + T * src * integ, T * tr

    def finite_with_air(self, O, V, end):
        """cmFiniteWithAir(O, V, 0, end, 0): (combined L, T, heightTau), (air L, T)."""
        n = V.shape[0]
        cL, cT, aL, aT = np.zeros((n, 3)), np.ones((n, 3)), np.zeros((n, 3)), np.ones((n, 3))
        used = np.zeros(n)
        vz = V[:, 2]
        vzs = np.where(vz == 0.0, 1.0, vz)
        cross = (self.water - O[2]) / vzs
        for i in range(8):
            a = end * (i / 8.0)
            b = end * ((i + 1) / 8.0)
            a = np.where(vz > 0.0, np.maximum(a, cross), a)
            b = np.where(vz < 0.0, np.minimum(b, cross), b)
            live = b > a
            mid = O + V * ((a + b) * 0.5)[:, None]
            ext, src, hsrc = self.cm_light(mid, V)
            # cmStep (no local medium: weather off): the same water clip, then the slab
            beg, en = a.copy(), b.copy()
            beg = np.where(vz > 0.0, np.maximum(beg, cross), beg)
            en = np.where(vz < 0.0, np.minimum(en, cross), en)
            step = live & ~((vz == 0.0) & (O[2] < self.water))
            ds = np.maximum(en - beg, 0.0)
            step &= ds > 0.0
            raw = self.height_tau(O, V, beg, en)
            height = np.minimum(raw, np.maximum(self.tau_cap - used, 0.0))
            sigma = height / np.where(ds > 0.0, ds, 1.0)
            nL, nT = self.slab(cL, cT, ext + sigma[:, None], src + sigma[:, None] * hsrc, ds)
            nAL, nAT = self.slab(aL, aT, ext, src, ds)
            m = step[:, None]
            cL, cT = np.where(m, nL, cL), np.where(m, nT, cT)
            aL, aT = np.where(m, nAL, aL), np.where(m, nAT, aT)
            used = np.where(step, used + height, used)
        return cL, cT, used, aL, aT

    def prefix_affine(self, V, fwd):
        """cmSkyPrefixEnds (the analytic branch, misc.w 0) + cmPrefixAffine: (A, B, identity)."""
        factor = dot(V, fwd[None, :])
        end = np.where(factor > 1e-5, self.grid_far / np.where(factor > 1e-5, factor, 1.0), self.grid_far)
        cL, cT, h, aL, aT = self.finite_with_air(self.eye, V, end)
        ident = h == 0.0
        opaque = np.any(aT < 1e-3, axis=-1)
        r = (cT - aT) / np.maximum(aT, 1e-30)
        A = np.where(opaque[:, None], cT, 1.0 + r)
        B = np.where(opaque[:, None], cL, (cL - aL) - r * aL)
        A = np.where(ident[:, None], 1.0, A)
        B = np.where(ident[:, None], 0.0, B)
        return A, B, (cL, cT, aL, aT, ident, opaque)

    def sky_old(self, V, fwd):
        """The per-pixel path: rolloff(cmSkyPrefix(raw, O, V)) with cmSkyPrefix's own algebra."""
        raw = self.raw(V)
        _, _, (cL, cT, aL, aT, ident, opaque) = self.prefix_affine(V, fwd)
        pre = raw + (cL - aL) + (cT - aT) * ((raw - aL) / np.maximum(aT, 1e-30))
        pre = np.where(opaque[:, None], cL + cT * raw, pre)
        pre = np.where(ident[:, None], raw, pre)
        return self.rolloff(pre), raw


# ----------------------------------------------------------------------------------------------------------------
# the table's mapping (clean_atmos_common.glsl skyPrefixUv / skyPrefixDir)
def prefix_uv(d):
    e = np.arcsin(np.clip(d[:, 2], -1.0, 1.0))
    az = np.where(np.abs(d[:, 0]) + np.abs(d[:, 1]) > 0.0, np.arctan2(d[:, 1], d[:, 0]), 0.0)
    return az * (0.5 / PI) + 0.5, 0.5 + 0.5 * np.sign(e) * np.sqrt(np.abs(e) * (2.0 / PI))


def prefix_dir(u, v):
    s = v * 2.0 - 1.0
    e = np.sign(s) * s * s * (0.5 * PI)
    az = (u - 0.5) * (2.0 * PI)
    return np.stack([np.cos(e) * np.cos(az), np.cos(e) * np.sin(az), np.sin(e)], -1)


def texel_dirs(w, h):
    x, y = np.meshgrid((np.arange(w) + 0.5) / w, (np.arange(h) + 0.5) / h)
    return prefix_dir(x.ravel(), y.ravel())


def f16(a):
    return a.astype(np.float16).astype(np.float64)


def test_dirs(fwd):
    """Directions a view along fwd shows: dense in elevation near the horizon, off texel centres."""
    el = np.concatenate([np.linspace(-12.0, 12.0, 241) + 0.037, np.linspace(12.5, 89.5, 78) + 0.013,
                         np.linspace(-89.5, -12.5, 40) - 0.011])
    az = np.arange(0.0, 360.0, 0.71) + 0.123
    E, Az = np.meshgrid(np.radians(el), np.radians(az))
    d = np.stack([np.cos(E) * np.cos(Az), np.cos(E) * np.sin(Az), np.sin(E)], -1).reshape(-1, 3)
    keep = dot(d, fwd[None, :]) > 0.1
    return d[keep]


FORWARDS = [np.array([1.0, 0.0, 0.0]), np.array([0.0, -1.0, 0.0]), norm(np.array([-1.0, 0.0, 0.8])),
            norm(np.array([0.0, 1.0, -0.4]))]


def presets():
    """(name, Sky factory by sun elevation, the sun elevations)."""
    return [
        ("default", lambda e: Sky("default", e), [-4.0, 3.0, 15.0, 45.0, 80.0]),
        ("hazy", lambda e: Sky("hazy", e, haze_horizon=0.5, sigma0=5e-3, scale_h=60.0, start=4.0, max_opacity=0.85),
         [2.0, 20.0, 60.0]),
        ("night", lambda e: Sky("night", e, light_srgb=(0.55, 0.5, 0.45), ambient_srgb=(0.12, 0.12, 0.16), amb_k=0.1,
                                sigma0=1e-3, scale_h=40.0, moon=(35.0, 120.0, 0.02), night=True), [-3.0, -9.0]),
        ("studio", lambda e: Sky("studio", e, sigma0=2e-3, scale_h=20.0, start=0.0, max_opacity=0.95, cam_z=24.0),
         [1.0, 8.0]),
    ]


def evaluate(sky, w, h, design="affine"):
    """Errors of the LUT path against the per-pixel path over the FORWARDS' directions.
    design: 'affine' (the shipped table: raw * A + B) or 'final' (one lat-long table of the final colour)."""
    stats = []
    for fwd in FORWARDS:
        tdirs = texel_dirs(w, h)
        d = test_dirs(fwd)
        old, raw = sky.sky_old(d, fwd)
        u, v = prefix_uv(d)
        if design == "affine":
            A, B, _ = sky.prefix_affine(tdirs, fwd)
            At = f16(A).reshape(h, w, 3)
            Bt = f16(B).reshape(h, w, 3)
            new = sky.rolloff(raw * tap(At, u, v, True, True) + tap(Bt, u, v, True, True))
        else:
            fin, _ = sky.sky_old(tdirs, fwd)
            new = tap(f16(fin).reshape(h, w, 3), u, v, True, True)
        y_old = dot(old, LUMA)
        y_new = dot(new, LUMA)
        floor = 0.01 * max(float(np.max(y_old)), 1e-6)
        rel = np.abs(y_new - y_old) / np.maximum(y_old, floor)
        crel = np.max(np.abs(new - old) / np.maximum(old, floor), axis=-1)
        horizon = np.abs(d[:, 2]) < math.sin(math.radians(2.0))
        # what a prefixed reader shows: the sky above the horizon water's join (clean_atmos_common.glsl
        # horizonWaterAmount: with the eye above the water -- every preset, and the only case a prefixed reader
        # takes -- the sky pass, the fade target and the particles' fade show the open sea below d.z = -0.001)
        view = (dot(d, fwd[None, :]) > math.cos(math.radians(VIEW_HALF_ANGLE))) & (d[:, 2] > -0.001)
        below = dot(d, fwd[None, :]) > math.cos(math.radians(VIEW_HALF_ANGLE))
        stats.append((rel, crel, horizon, view, below & (d[:, 2] <= -0.001)))
    rel = np.concatenate([s[0] for s in stats])
    crel = np.concatenate([s[1] for s in stats])
    hz = np.concatenate([s[2] for s in stats])
    vw = np.concatenate([s[3] for s in stats])
    bw = np.concatenate([s[4] for s in stats])
    return {"max": float(rel[vw].max()), "mean": float(rel[vw].mean()), "max_rgb": float(crel[vw].max()),
            "hz_max": float(rel[vw & hz].max()), "hz_mean": float(rel[vw & hz].mean()),
            "below_max": float(rel[bw].max()) if bw.any() else 0.0, "edge_max": float(rel.max()), "n": int(vw.sum())}


class SkyPrefixLutParity(unittest.TestCase):
    def test_affine_identity(self):
        """cmPrefixAffine reproduces cmSkyPrefix's own algebra (up to float64 rounding) at every direction."""
        sky = Sky("default", 15.0, sigma0=5e-3, scale_h=60.0, start=4.0, max_opacity=0.85)
        fwd = FORWARDS[0]
        d = test_dirs(fwd)[::7]
        old, raw = sky.sky_old(d, fwd)
        A, B, _ = sky.prefix_affine(d, fwd)
        new = sky.rolloff(raw * A + B)
        self.assertLess(float(np.max(np.abs(new - old) / np.maximum(np.abs(old), 1e-9))), 1e-9)

    def test_prefix_active(self):
        """The presets exercise the prefix (A != 1 / B != 0 somewhere), so the error figures mean something."""
        sky = Sky("hazy", 20.0, sigma0=5e-3, scale_h=60.0, start=4.0, max_opacity=0.85)
        A, B, _ = sky.prefix_affine(texel_dirs(64, 32), FORWARDS[0])
        self.assertGreater(float(np.max(np.abs(A - 1.0))), 0.05)
        self.assertGreater(float(np.max(B)), 1e-3)

    def test_mapping_round_trip(self):
        d = texel_dirs(LUT_W, LUT_H)
        u, v = prefix_uv(d)
        x, y = np.meshgrid((np.arange(LUT_W) + 0.5) / LUT_W, (np.arange(LUT_H) + 0.5) / LUT_H)
        self.assertLess(float(np.max(np.abs(u - x.ravel()))), 1e-9)
        self.assertLess(float(np.max(np.abs(v - y.ravel()))), 1e-9)
        # the horizon on a texel edge (even height): no texel centre straddles it
        self.assertEqual(LUT_H % 2, 0)

    def test_parity_shipped_table(self):
        """The shipped table (384 x 192 RGBA16F) within tolerance for two representative configurations."""
        for sky in (Sky("default", 3.0), Sky("hazy", 20.0, haze_horizon=0.5, sigma0=5e-3, scale_h=60.0, start=4.0,
                                                max_opacity=0.85)):
            r = evaluate(sky, LUT_W, LUT_H)
            self.assertLess(r["max"], MAX_REL_ERR, f"{sky.name}: {r}")
            self.assertLess(r["mean"], MEAN_REL_ERR, f"{sky.name}: {r}")


def report():
    sizes = [(128, 64), (192, 108), (256, 128), (384, 192), (512, 256)]
    print(f"relative luminance error of the shown sky (d.z > -0.001) within {VIEW_HALF_ANGLE:.0f} deg of the view "
          "axis; below_max: under the horizon water there; edge_max: every tested direction (to ~84 deg)")
    print("design  res        preset   sun   max      mean     max_rgb  hz_max   hz_mean  below    edge_max")
    worst = {}
    designs = [a for a in sys.argv if a in ("affine", "final")] or ["affine", "final"]
    for design in designs:
        for w, h in sizes:
            for name, make, suns in presets():
                for e in suns:
                    r = evaluate(make(e), w, h, design)
                    key = (design, w, h)
                    agg = worst.setdefault(key, {"max": 0.0, "mean": [], "hz_max": 0.0, "max_rgb": 0.0, "edge": 0.0,
                                                 "below": 0.0})
                    for k, rk in (("max", "max"), ("hz_max", "hz_max"), ("max_rgb", "max_rgb"), ("edge", "edge_max"),
                                  ("below", "below_max")):
                        agg[k] = max(agg[k], r[rk])
                    agg["mean"].append(r["mean"])
                    print(f"{design:7s} {w:3d}x{h:<4d}  {name:8s} {e:5.1f} {r['max']:.2e} {r['mean']:.2e} "
                          f"{r['max_rgb']:.2e} {r['hz_max']:.2e} {r['hz_mean']:.2e} {r['below_max']:.2e} "
                          f"{r['edge_max']:.2e}", flush=True)
    print("\nsummary (worst over presets x sun angles; mean = mean of the configurations' means)")
    for (design, w, h), a in worst.items():
        print(f"{design:7s} {w:3d}x{h:<4d}  max {a['max']:.2e}  mean {np.mean(a['mean']):.2e}  "
              f"max_rgb {a['max_rgb']:.2e}  horizon max {a['hz_max']:.2e}  below {a['below']:.2e}  edge max {a['edge']:.2e}")


if __name__ == "__main__":
    if "--report" in sys.argv:
        report()
    else:
        unittest.main()
