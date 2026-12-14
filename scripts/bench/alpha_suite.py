#!/usr/bin/env python3
"""Deterministic synthetic rendering benchmark and visual edge-case suite for Mochi Viewer.

Builds 4 static Format-v2 captures (zero animation drift, fixed exposure, BenchFreezeStills=1)
using scripts/bench/sl_capture_core.py and cycles through shipping render profiles
(raster, high_rt, ultra) parsed directly from indra/newview/app_settings/graphic/*.xml:

  1. edge       (16-tile 4x4 SL UGC alpha/material matrix, front-lit):
                feathered legacy matte hair, legacy specular-sheen hair (glareAvatarMask),
                PBR rough hair with normal map, smooth PBR glass over hair, 16 stacked panes,
                untextured opaque-always blend, hidden tint.a=0 legacy-spec body alpha-cut,
                zero-alpha glowing cyan halo, clear legacy specular-glint glass, worn-rigid
                over rigged hair, alpha-mask vs alpha-blend lace, FLAG_SELF hero avatar,
                near-opaque 0.99 core + soft fringe seam, fullbright neon alpha in shadow,
                single-sided vs double-sided cull parity, and glossy PBR mirror + glass.
  2. light_part (Opaque + blended alpha lighting/shadow interaction, sealed-wall leak test,
                12-light cluster strip, alpha-mask projector shadow, and ALL SL particle types:
                lit alpha smoke, emissive additive glowing sparks, velocity streaks, mitered
                ribbon trail, target-linear beam piercing opaque + glass, custom multiply blend
                pair, and dense volumetric particle-fog emitter). Compares AVBOIT FullRes,
                AVBOIT HalfRes, Sorted reference (MBOIT=0), and Full Front-Split.
  3. crowd      (Front-lit 50-avatar rigged crowd: 1 FLAG_SELF + 1 close focused other +
                48 background rigged avatars with dense hair, hidden tint.a=0 body cuts,
                glasses, and worn-rigid lace). Tests modes 0/1/2 + FlyCam zoom promotion.
  4. fill       (24 low-triangle stepped full-screen translucent layers over colorful checker
                isolating pure pixel-fill / ROP cost for FullRes vs HalfRes AVBOIT).
  5. hair_head  (3 curved-skull avatar busts testing back-of-head backlight leak through opaque
                skull onto front hair bangs, matched-albedo opaque vs blended hair patchwork seam,
                and sharp 90-degree side-grazing light leak).

Usage:
  python scripts/bench/alpha_suite.py make --out <OUT_DIR>
  python scripts/bench/alpha_suite.py run --viewer <EXE> --out <OUT_DIR> [--scenes edge,light_part,hair_head,crowd,fill] [--profiles raster,high_rt,ultra] [--extra-perf-loops 0]
  python scripts/bench/alpha_suite.py compare <OUT_DIR_A> <OUT_DIR_B>

OUT_DIR must lie outside the git checkout.
"""

import argparse
import json
import math
import os
import platform
import struct
import subprocess
import sys
import xml.etree.ElementTree as ET
import zlib

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
GRAPHIC_DIR = os.path.join(REPO_ROOT, "indra", "newview", "app_settings", "graphic")
sys.path.insert(0, HERE)
import sl_capture_core as core  # noqa: E402

PROFILE_XMLS = {
    "raster": ("2%20-%20Mid%20Fast%20Raster.xml", {"RenderVKRayTracing": "0"}),
    "high_rt": ("3%20-%20High%20RT%20Daily.xml", {"RenderVKRayTracing": "1"}),
    "ultra": ("4%20-%20Ultra%20Photo.xml", {"RenderVKRayTracing": "1"}),
}

PROFILE_KEYS = (
    "RenderShadowDetail", "RenderVKSunShadows", "RenderVKProjectorShadows",
    "RenderVKShadowResolution", "RenderVKRTShadowMaskScale", "RenderVKGI",
    "RenderVKGITraceEvery", "RenderVKRTReflections", "RenderVKAOMethod",
    "RenderVKGTAOQuality", "RenderVKDenoiseAtrous", "RenderVKDlssRayReconstruction",
    "RenderVKUpscaler", "RenderVKBlendSplitFront", "RenderVKBlendSplitVolumeQuality",
    "RenderVKMBOITHalfRes", "RenderVKBlendMaxLights", "RenderVKVolumetricFog",
    "RenderVKVolumetricFogQuality", "RenderVKVolumetricClouds", "RenderVKVolCloudQuality",
    "RenderVKParticleFog", "RenderVKParticleFogQuality", "RenderVKGodRays",
    "RenderReflectionProbeDetail", "RenderReflectionProbeCount", "RenderMirrors",
    "RenderVKProjStochasticAdaptive", "RenderVKProjStochasticSamples",
    "RenderVKProjStochasticAdaptiveSamples",
)

# SL LLPartData flags & LLPartSysData patterns (indra/llmessage/llpartdata.h)
PART_INTERP_COLOR = 0x01
PART_INTERP_SCALE = 0x02
PART_FOLLOW_VEL = 0x20
PART_TARGET_POS = 0x40
PART_TARGET_LINEAR = 0x80
PART_EMISSIVE = 0x100
PART_RIBBON = 0x400
PART_DATA_GLOW = 0x10000
PART_DATA_BLEND = 0x20000

PAT_DROP = 0x01
PAT_EXPLODE = 0x02
PAT_ANGLE = 0x04
PAT_ANGLE_CONE = 0x08

# LLCleanParticleStore blend pairs: src * 8 + dst
BLEND_ALPHA = 6 * 8 + 7       # SOURCE_ALPHA, ONE_MINUS_SOURCE_ALPHA
BLEND_ADDITIVE = 6 * 8 + 0    # SOURCE_ALPHA, ONE
BLEND_MULTIPLY = 2 * 8 + 1    # DEST_COLOR, ZERO

ORIGIN = np.array([128.0, 128.0, 30.0], dtype=float)
# Front-lit sun (shining from -X/-Y/+Z toward +X scenes facing -X)
SKY_ENV_FRONT = {
    "direction": [-0.52, -0.32, 0.79],
    "color": [1.0, 0.96, 0.90],
    "ambient": [0.24, 0.27, 0.33],
    "sky_horizon": [0.58, 0.68, 0.82],
    "sky_zenith": [0.22, 0.38, 0.70],
}
# Low-ambient twilight sky for lighting & particle interaction bay
SKY_ENV_DIM = {
    "direction": [-0.45, 0.25, 0.32],
    "color": [0.22, 0.24, 0.30],
    "ambient": [0.05, 0.06, 0.08],
    "sky_horizon": [0.10, 0.13, 0.20],
    "sky_zenith": [0.04, 0.06, 0.12],
}

BASE_SETTINGS = {
    "RenderDynamicExposureEnabled": "0",
    "BenchFreezeStills": "1",
}

ALPHA_PASS_KEYS = [
    "g_bs_pick", "g_bs_front", "g_bs_volume", "g_bs_light",
    "g_av_alpha_depth", "g_p2_mb_moments", "g_p2_mb_moments_post",
    "g_p2_mb_cutoff", "g_p2_mb_cutoff_post",
    "g_p2_mb_shade", "g_p2_mb_shade_post",
    "g_p2_pre_static_av", "g_p2_post_static_av",
]


def load_profile_settings(profile):
    if profile not in PROFILE_XMLS:
        raise ValueError(f"Unknown profile {profile!r}; expected one of {list(PROFILE_XMLS)}")
    fname, overrides = PROFILE_XMLS[profile]
    xml_path = os.path.join(GRAPHIC_DIR, fname)
    out = {}
    if os.path.exists(xml_path):
        root = ET.parse(xml_path).getroot()
        m = root.find("map")
        children = list(m) if m is not None else []
        for i in range(0, len(children) - 1, 2):
            if children[i].tag != "key":
                continue
            k = children[i].text
            if k not in PROFILE_KEYS:
                continue
            v = children[i + 1]
            if v.tag == "map":
                vc = list(v)
                for j in range(0, len(vc) - 1, 2):
                    if vc[j].text == "Value":
                        val = vc[j + 1].text or ""
                        if val in ("true", "false"):
                            val = "1" if val == "true" else "0"
                        out[k] = val
            else:
                val = v.text or ""
                if val in ("true", "false"):
                    val = "1" if val == "true" else "0"
                out[k] = val
    out.update(overrides)
    out.update(BASE_SETTINGS)
    return out


def translate(x, y, z):
    m = np.eye(4, dtype=float)
    m[:3, 3] = (x, y, z)
    return m


def scale(sx, sy, sz):
    return np.diag([float(sx), float(sy), float(sz), 1.0])


def rot_x(a):
    m = np.eye(4, dtype=float)
    c, s = math.cos(a), math.sin(a)
    m[1:3, 1:3] = [[c, -s], [s, c]]
    return m


def rot_y(a):
    m = np.eye(4, dtype=float)
    c, s = math.cos(a), math.sin(a)
    m[0, 0], m[0, 2], m[2, 0], m[2, 2] = c, s, -s, c
    return m


def rot_z(a):
    m = np.eye(4, dtype=float)
    c, s = math.cos(a), math.sin(a)
    m[0:2, 0:2] = [[c, -s], [s, c]]
    return m


def box_matrix(lo, hi):
    lo = np.asarray(lo, dtype=float)
    hi = np.asarray(hi, dtype=float)
    c = (lo + hi) * 0.5
    e = hi - lo
    return translate(*c) @ scale(*e)


def look_quat(eye, target):
    look = np.asarray(target, dtype=float) - np.asarray(eye, dtype=float)
    yaw = math.atan2(look[1], look[0])
    pitch = -math.atan2(look[2], math.hypot(look[0], look[1]))
    cy, sy = math.cos(yaw * 0.5), math.sin(yaw * 0.5)
    cp, sp = math.cos(pitch * 0.5), math.sin(pitch * 0.5)
    return [-sy * sp, cy * sp, sy * cp, cy * cp]


def spot_matrix(pos, target, sx=0.35, sy=0.35, sz=0.20):
    """SL projector prim matrix: projector shines along local -Z toward target."""
    pos = np.asarray(pos, dtype=float)
    f = np.asarray(target, dtype=float) - pos
    f /= np.linalg.norm(f)
    z_axis = -f
    ref = np.array([0.0, 0.0, 1.0]) if abs(z_axis[2]) < 0.95 else np.array([1.0, 0.0, 0.0])
    x_axis = np.cross(ref, z_axis)
    x_axis /= np.linalg.norm(x_axis)
    y_axis = np.cross(z_axis, x_axis)
    m = np.eye(4, dtype=float)
    m[:3, 0] = x_axis * sx
    m[:3, 1] = y_axis * sy
    m[:3, 2] = z_axis * sz
    m[:3, 3] = pos
    return m


def project_rect(eye, target, fov, world_pts, width, height):
    eye = np.asarray(eye, dtype=float)
    f = np.asarray(target, dtype=float) - eye
    f /= np.linalg.norm(f)
    left = np.cross([0.0, 0.0, 1.0], f)
    left /= np.linalg.norm(left)
    up = np.cross(f, left)
    t = math.tan(fov * 0.5)
    aspect = width / float(height)
    xs, ys = [], []
    for p in world_pts:
        d = np.asarray(p, dtype=float) - eye
        z = float(d @ f)
        if z <= 0.05:
            continue
        x = -float(d @ left) / (z * t * aspect)
        y = float(d @ up) / (z * t)
        xs.append((x + 1.0) * 0.5 * width)
        ys.append((1.0 - y) * 0.5 * height)
    if not xs:
        return None
    x0 = max(0, min(width - 1, int(math.floor(min(xs)))))
    x1 = max(x0 + 1, min(width, int(math.ceil(max(xs)))))
    y0 = max(0, min(height - 1, int(math.floor(min(ys)))))
    y1 = max(y0 + 1, min(height, int(math.ceil(max(ys)))))
    return (x0, y0, x1, y1)


def make_cube_face(material=0):
    pos, nrm, uvs, tan, idx = [], [], [], [], []
    for axis in range(3):
        for sign in (-1, 1):
            n = [0, 0, 0]
            n[axis] = sign
            u = [0, 0, 0]
            u[(axis + 1) % 3] = 1
            v = list(np.cross(n, u))
            c = np.array(n, dtype=float) * 0.5
            pts = [c + (a * np.array(u) + b * np.array(v)) * 0.5 for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
            b0 = len(pos)
            pos += [list(map(float, p)) for p in pts]
            nrm += [n] * 4
            tan += [u + [1]] * 4
            uvs += [[0, 0], [1, 0], [1, 1], [0, 1]]
            idx += [b0, b0 + 1, b0 + 2, b0, b0 + 2, b0 + 3]
    return {"material": material, "positions": pos, "normals": nrm, "uvs": uvs, "tangents": tan, "indices": idx}


def make_sphere_face(material=0, radius=0.25, stacks=12, slices=18):
    """Curved UV sphere for realistic avatar head/shoulder light-leak and grazing tests."""
    pos, nrm, uvs, tan, idx = [], [], [], [], []
    for i in range(stacks + 1):
        v = i / float(stacks)
        phi = v * math.pi
        sp, cp = math.sin(phi), math.cos(phi)
        for j in range(slices + 1):
            u = j / float(slices)
            theta = u * math.tau
            st, ct = math.sin(theta), math.cos(theta)
            nx, ny, nz = sp * ct, sp * st, cp
            pos.append([nx * radius, ny * radius, nz * radius])
            nrm.append([nx, ny, nz])
            uvs.append([u, v])
            tan.append([-st, ct, 0.0, 1.0])
    for i in range(stacks):
        for j in range(slices):
            a = i * (slices + 1) + j
            b = a + 1
            c = a + (slices + 1)
            d = c + 1
            idx += [a, c, b, b, c, d]
    return {"material": material, "positions": pos, "normals": nrm, "uvs": uvs, "tangents": tan, "indices": idx}


def make_grid_quad(material=0, nx=1, ny=1, rigged=False, sx=1.0, sy=1.0, z_off=0.0):
    pos, nrm, uvs, tan, idx = [], [], [], [], []
    for iy in range(ny + 1):
        v = iy / float(ny)
        y = (v - 0.5) * sy
        for ix in range(nx + 1):
            u = ix / float(nx)
            x = (u - 0.5) * sx
            pos.append([x, y, z_off])
            nrm.append([0.0, 0.0, 1.0])
            uvs.append([u, v])
            tan.append([1.0, 0.0, 0.0, 1.0])
    for iy in range(ny):
        for ix in range(nx):
            a = iy * (nx + 1) + ix
            b = a + 1
            c = a + (nx + 1)
            d = c + 1
            idx += [a, b, d, a, d, c]
    face = {"material": material, "positions": pos, "normals": nrm, "uvs": uvs, "tangents": tan, "indices": idx}
    if rigged:
        nv = len(pos)
        face["joints"] = [[0, 0, 0, 0]] * nv
        face["weights"] = [[1.0, 0.0, 0.0, 0.0]] * nv
    return face


def make_hair_stack_mesh(material, layers=6, nx=4, ny=6, sx=0.85, sy=1.05, spacing=0.04, rigged=True):
    pos, nrm, uvs, tan, idx = [], [], [], [], []
    for li in range(layers):
        z = (li - (layers - 1) * 0.5) * spacing
        tilt = (li - layers * 0.5) * 0.04
        b0 = len(pos)
        for iy in range(ny + 1):
            v = iy / float(ny)
            y = (v - 0.5) * sy
            for ix in range(nx + 1):
                u = ix / float(nx)
                x = (u - 0.5) * sx + math.sin(v * math.pi + li) * 0.03
                pos.append([x, y, z + tilt * (u - 0.5)])
                nrm.append([0.0, 0.0, 1.0])
                uvs.append([u, v])
                tan.append([1.0, 0.0, 0.0, 1.0])
        for iy in range(ny):
            for ix in range(nx):
                a = b0 + iy * (nx + 1) + ix
                b = a + 1
                c = a + (nx + 1)
                d = c + 1
                idx += [a, b, d, a, d, c]
    face = {"material": material, "positions": pos, "normals": nrm, "uvs": uvs, "tangents": tan, "indices": idx}
    if rigged:
        nv = len(pos)
        face["joints"] = [[0, 0, 0, 0]] * nv
        face["weights"] = [[1.0, 0.0, 0.0, 0.0]] * nv
    return face


def tex_feathered_hair(name, rgb=(210, 175, 130), size=128):
    arr = np.zeros((size, size, 4), dtype=np.uint8)
    ys = np.linspace(0.0, 1.0, size)[:, None]
    xs = np.linspace(0.0, 1.0, size)[None, :]
    strands = 0.55 + 0.45 * np.sin(xs * math.pi * 22.0 + np.sin(ys * 6.0) * 1.4)
    edge_x = np.clip(np.minimum(xs, 1.0 - xs) * 5.0, 0.0, 1.0)
    tip_y = np.clip((1.0 - ys) * 1.8, 0.0, 1.0)
    root_y = np.clip(ys * 6.0, 0.0, 1.0)
    alpha = np.clip(strands * edge_x * tip_y * root_y, 0.0, 1.0)
    shade = 0.78 + 0.22 * strands
    arr[:, :, 0] = np.clip(rgb[0] * shade, 0, 255).astype(np.uint8)
    arr[:, :, 1] = np.clip(rgb[1] * shade, 0, 255).astype(np.uint8)
    arr[:, :, 2] = np.clip(rgb[2] * shade, 0, 255).astype(np.uint8)
    arr[:, :, 3] = np.clip(alpha * 255.0, 0, 255).astype(np.uint8)
    return {"name": name, "width": size, "height": size, "channels": 4, "pixels": arr.tobytes()}


def tex_hair_normal(name, size=128):
    arr = np.zeros((size, size, 3), dtype=np.uint8)
    xs = np.linspace(0.0, 1.0, size)[None, :]
    ys = np.linspace(0.0, 1.0, size)[:, None]
    dx = 0.45 * np.cos(xs * math.pi * 22.0 + np.sin(ys * 6.0) * 1.4)
    dy = np.zeros_like(dx)
    dz = np.sqrt(np.clip(1.0 - dx * dx - dy * dy, 0.01, 1.0))
    arr[:, :, 0] = np.clip((dx * 0.5 + 0.5) * 255.0, 0, 255).astype(np.uint8)
    arr[:, :, 1] = np.clip((dy * 0.5 + 0.5) * 255.0, 0, 255).astype(np.uint8)
    arr[:, :, 2] = np.clip((dz * 0.5 + 0.5) * 255.0, 0, 255).astype(np.uint8)
    return {"name": name, "width": size, "height": size, "channels": 3, "pixels": arr.tobytes()}


def tex_lace_grid(name, rgb=(235, 230, 240), size=128):
    arr = np.zeros((size, size, 4), dtype=np.uint8)
    ys = np.linspace(0.0, 8.0, size)[:, None]
    xs = np.linspace(0.0, 8.0, size)[None, :]
    d = np.hypot((xs % 1.0) - 0.5, (ys % 1.0) - 0.5)
    alpha = np.clip((d - 0.22) * 5.0, 0.0, 1.0)
    arr[:, :, 0] = rgb[0]
    arr[:, :, 1] = rgb[1]
    arr[:, :, 2] = rgb[2]
    arr[:, :, 3] = np.clip(alpha * 255.0, 0, 255).astype(np.uint8)
    return {"name": name, "width": size, "height": size, "channels": 4, "pixels": arr.tobytes()}


def tex_near_opaque_fringe(name, rgb=(70, 200, 145), size=128):
    """Solid 1.0 alpha core (taken by Pass 1a >= 0.99) surrounded by smooth 0..0.98 fringe."""
    arr = np.zeros((size, size, 4), dtype=np.uint8)
    ys = np.linspace(-1.0, 1.0, size)[:, None]
    xs = np.linspace(-1.0, 1.0, size)[None, :]
    r = np.hypot(xs, ys)
    alpha = np.where(r <= 0.48, 1.0, np.clip((0.92 - r) / 0.44, 0.0, 1.0))
    arr[:, :, 0] = rgb[0]
    arr[:, :, 1] = rgb[1]
    arr[:, :, 2] = rgb[2]
    arr[:, :, 3] = np.clip(alpha * 255.0, 0, 255).astype(np.uint8)
    return {"name": name, "width": size, "height": size, "channels": 4, "pixels": arr.tobytes()}


def tex_checker(name, c0=(200, 200, 205), c1=(90, 95, 105), size=64, cells=8):
    arr = np.zeros((size, size, 3), dtype=np.uint8)
    ys = (np.arange(size)[:, None] * cells) // size
    xs = (np.arange(size)[None, :] * cells) // size
    mask = ((xs + ys) & 1) == 0
    arr[mask] = c0
    arr[~mask] = c1
    return {"name": name, "width": size, "height": size, "channels": 3, "pixels": arr.tobytes()}


def tex_color_checker(name, size=128, cells=8):
    """Distinct rainbow-tinted checkerboard for fill-rate overdraw backdrop."""
    arr = np.zeros((size, size, 3), dtype=np.uint8)
    ys = np.linspace(0.0, 1.0, size)[:, None]
    xs = np.linspace(0.0, 1.0, size)[None, :]
    cy = (np.arange(size)[:, None] * cells) // size
    cx = (np.arange(size)[None, :] * cells) // size
    chk = np.where(((cx + cy) & 1) == 0, 1.0, 0.45)
    arr[:, :, 0] = np.clip((0.25 + 0.70 * xs) * chk * 255.0, 0, 255).astype(np.uint8)
    arr[:, :, 1] = np.clip((0.25 + 0.70 * (1.0 - ys)) * chk * 255.0, 0, 255).astype(np.uint8)
    arr[:, :, 2] = np.clip((0.25 + 0.70 * (1.0 - xs) * ys) * chk * 255.0, 0, 255).astype(np.uint8)
    return {"name": name, "width": size, "height": size, "channels": 3, "pixels": arr.tobytes()}


def tex_glow_ring(name, rgb=(60, 235, 255), size=128):
    arr = np.zeros((size, size, 4), dtype=np.uint8)
    ys = np.linspace(-1.0, 1.0, size)[:, None]
    xs = np.linspace(-1.0, 1.0, size)[None, :]
    r = np.hypot(xs, ys)
    ring = np.exp(-((r - 0.55) / 0.14) ** 2)
    arr[:, :, 0] = rgb[0]
    arr[:, :, 1] = rgb[1]
    arr[:, :, 2] = rgb[2]
    arr[:, :, 3] = np.clip(ring * 255.0, 0, 255).astype(np.uint8)
    return {"name": name, "width": size, "height": size, "channels": 4, "pixels": arr.tobytes()}


def tex_soft_puff(name, rgb=(245, 245, 250), size=64):
    """Soft radial Gaussian puff texture for smoke, volumetric fog, and sparks."""
    arr = np.zeros((size, size, 4), dtype=np.uint8)
    ys = np.linspace(-1.0, 1.0, size)[:, None]
    xs = np.linspace(-1.0, 1.0, size)[None, :]
    r2 = xs * xs + ys * ys
    alpha = np.clip(np.exp(-3.2 * r2) * (1.0 - np.clip((r2 - 0.65) / 0.35, 0.0, 1.0)), 0.0, 1.0)
    arr[:, :, 0] = rgb[0]
    arr[:, :, 1] = rgb[1]
    arr[:, :, 2] = rgb[2]
    arr[:, :, 3] = np.clip(alpha * 255.0, 0, 255).astype(np.uint8)
    return {"name": name, "width": size, "height": size, "channels": 4, "pixels": arr.tobytes()}


def tex_gobo_bars(name, size=128):
    """Crisp projector gobo texture with colored quadrant window bars."""
    arr = np.zeros((size, size, 3), dtype=np.uint8)
    ys = np.linspace(-1.0, 1.0, size)[:, None]
    xs = np.linspace(-1.0, 1.0, size)[None, :]
    r = np.hypot(xs, ys)
    bars = (np.abs(xs) > 0.10) & (np.abs(ys) > 0.10) & (r < 0.88)
    arr[bars & (xs < 0) & (ys < 0)] = (80, 220, 255)
    arr[bars & (xs >= 0) & (ys < 0)] = (255, 160, 70)
    arr[bars & (xs < 0) & (ys >= 0)] = (240, 90, 220)
    arr[bars & (xs >= 0) & (ys >= 0)] = (120, 255, 140)
    return {"name": name, "width": size, "height": size, "channels": 3, "pixels": arr.tobytes()}


def tex_soft_pane(name, rgb=(180, 210, 245), size=64):
    arr = np.zeros((size, size, 4), dtype=np.uint8)
    ys = np.linspace(0.0, 1.0, size)[:, None]
    xs = np.linspace(0.0, 1.0, size)[None, :]
    edge = np.clip(np.minimum(np.minimum(xs, 1.0 - xs), np.minimum(ys, 1.0 - ys)) * 8.0, 0.25, 1.0)
    arr[:, :, 0] = rgb[0]
    arr[:, :, 1] = rgb[1]
    arr[:, :, 2] = rgb[2]
    arr[:, :, 3] = np.clip(edge * 220.0, 0, 255).astype(np.uint8)
    return {"name": name, "width": size, "height": size, "channels": 4, "pixels": arr.tobytes()}


def make_armature(name, world_mat):
    return {"name": name, "joint_count": 1, "track": [np.asarray(world_mat, dtype=float).reshape(1, 4, 4)]}


def make_skin(name, armature_idx):
    I = np.eye(4, dtype=float)
    return {"name": name, "armature": armature_idx, "joint_nums": [0], "inv_bind": [I], "bind_shape": I}


def facing_cam_rot():
    """Rotate a +Z normal quad so its front normal faces -X (toward camera looking +X)."""
    return rot_z(-math.pi * 0.5) @ rot_x(math.pi * 0.5)


def build_edge_scene(origin=None):
    """Scene 1: 16 static SL UGC alpha/material edge-case tiles (4x4 grid, front-lit)."""
    ox, oy, oz = ORIGIN if origin is None else np.asarray(origin, dtype=float)
    eye = [ox - 7.8, oy, oz + 2.55]
    target = [ox + 2.0, oy, oz + 2.55]
    fov = 0.96

    textures = [
        tex_feathered_hair("hair_blonde", (225, 190, 130)),
        tex_feathered_hair("hair_violet", (185, 145, 230)),
        tex_feathered_hair("hair_silver", (220, 225, 235)),
        tex_hair_normal("hair_nrm"),
        tex_lace_grid("lace", (235, 225, 240)),
        tex_near_opaque_fringe("fringe_core", (70, 210, 150)),
        tex_checker("checker", (195, 195, 200), (85, 90, 100)),
        tex_glow_ring("glow_ring", (60, 235, 255)),
        tex_soft_pane("soft_pane", (215, 225, 245)),
    ]

    materials = [
        {"name": "room_wall", "base_color": [0.34, 0.36, 0.40, 1.0], "roughness": 0.85, "alpha_mode": "OPAQUE"},
        {"name": "tile_back", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.80, "alpha_mode": "OPAQUE",
         "textures": {"base": "checker"}},
        {"name": "hair_leg_matte", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.85, "alpha_mode": "BLEND",
         "legacy": True, "gltf": False, "double_sided": True, "textures": {"base": "hair_blonde"}},
        {"name": "hair_leg_spec", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.55, "alpha_mode": "BLEND",
         "legacy": True, "gltf": False, "spec_color_gloss": [1.0, 0.95, 0.85, 0.60], "double_sided": True,
         "textures": {"base": "hair_violet"}},
        {"name": "hair_pbr_rough", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.72, "metallic": 0.0,
         "alpha_mode": "BLEND", "double_sided": True, "textures": {"base": "hair_silver", "normal": "hair_nrm"}},
        {"name": "pbr_glass", "base_color": [0.75, 0.92, 1.0, 0.30], "roughness": 0.06, "metallic": 0.0,
         "alpha_mode": "BLEND", "double_sided": True},
        {"name": "pane_tint_a", "base_color": [0.95, 0.35, 0.30, 0.20], "roughness": 0.40, "alpha_mode": "BLEND",
         "double_sided": True, "textures": {"base": "soft_pane"}},
        {"name": "pane_tint_b", "base_color": [0.25, 0.72, 0.95, 0.20], "roughness": 0.40, "alpha_mode": "BLEND",
         "double_sided": True, "textures": {"base": "soft_pane"}},
        {"name": "opaque_always", "base_color": [0.92, 0.62, 0.22, 1.0], "roughness": 0.50, "alpha_mode": "BLEND",
         "double_sided": True},
        {"name": "hidden_body_cut", "base_color": [1.0, 0.12, 0.12, 0.0], "roughness": 0.50, "alpha_mode": "BLEND",
         "legacy": True, "gltf": False, "spec_color_gloss": [1.0, 1.0, 1.0, 0.70], "double_sided": True,
         "textures": {"base": "hair_blonde"}},
        {"name": "glow_zero_a", "base_color": [0.25, 0.95, 1.0, 0.0], "roughness": 0.50, "alpha_mode": "BLEND",
         "legacy": True, "gltf": False, "glow": 0.85, "double_sided": True, "textures": {"base": "glow_ring"}},
        {"name": "clear_glint", "base_color": [0.95, 0.98, 1.0, 0.08], "roughness": 0.06, "alpha_mode": "BLEND",
         "legacy": True, "gltf": False, "spec_color_gloss": [1.0, 1.0, 1.0, 0.92], "env_intensity": 0.75,
         "double_sided": True},
        {"name": "worn_ribbon", "base_color": [0.98, 0.45, 0.75, 0.55], "roughness": 0.45, "alpha_mode": "BLEND",
         "double_sided": True, "textures": {"base": "lace"}},
        {"name": "lace_mask", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.65, "alpha_mode": "MASK",
         "alpha_cutoff": 0.50, "double_sided": True, "textures": {"base": "lace"}},
        {"name": "lace_blend", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.65, "alpha_mode": "BLEND",
         "double_sided": True, "textures": {"base": "lace"}},
        {"name": "near_opq_fringe", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.55, "alpha_mode": "BLEND",
         "double_sided": True, "textures": {"base": "fringe_core"}},
        {"name": "fullbright_neon", "base_color": [1.0, 0.30, 0.82, 0.95], "roughness": 0.50, "alpha_mode": "BLEND",
         "fullbright": True, "glow": 0.45, "double_sided": True, "textures": {"base": "glow_ring"}},
        {"name": "single_sided_a", "base_color": [0.95, 0.25, 0.25, 0.65], "roughness": 0.40, "alpha_mode": "BLEND"},
        {"name": "double_sided_a", "base_color": [0.25, 0.85, 0.45, 0.65], "roughness": 0.40, "alpha_mode": "BLEND",
         "double_sided": True},
        {"name": "chrome_mirror", "base_color": [0.92, 0.94, 0.98, 1.0], "metallic": 1.0, "roughness": 0.04,
         "alpha_mode": "OPAQUE"},
    ]

    meshes = {
        "cube_wall": [make_cube_face(0)],
        "tile_bg": [make_grid_quad(1, 1, 1, False, 1.28, 1.02)],
        "hair_leg_matte": [make_hair_stack_mesh(2, layers=6, nx=4, ny=6, sx=0.95, sy=0.88, spacing=0.035, rigged=True)],
        "hair_leg_spec": [make_hair_stack_mesh(3, layers=6, nx=4, ny=6, sx=0.95, sy=0.88, spacing=0.035, rigged=True)],
        "hair_pbr_rough": [make_hair_stack_mesh(4, layers=6, nx=4, ny=6, sx=0.95, sy=0.88, spacing=0.035, rigged=True)],
        "glass_quad": [make_grid_quad(5, 2, 2, False, 1.0, 0.88)],
        "pane_a": [make_grid_quad(6, 1, 1, False, 1.0, 0.88)],
        "pane_b": [make_grid_quad(7, 1, 1, False, 1.0, 0.88)],
        "opaque_always": [make_grid_quad(8, 1, 1, False, 0.90, 0.82)],
        "hidden_cut_rig": [make_hair_stack_mesh(9, layers=4, nx=4, ny=4, sx=0.95, sy=0.85, spacing=0.03, rigged=True)],
        "glow_zero_a": [make_grid_quad(10, 1, 1, False, 0.90, 0.85)],
        "clear_glint": [make_grid_quad(11, 2, 2, False, 0.95, 0.85)],
        "worn_ribbon": [make_grid_quad(12, 2, 2, False, 0.95, 0.85)],
        "lace_mask": [make_grid_quad(13, 1, 1, False, 0.46, 0.85)],
        "lace_blend": [make_grid_quad(14, 1, 1, False, 0.46, 0.85)],
        "near_opq_fringe": [make_grid_quad(15, 2, 2, False, 0.95, 0.85)],
        "fullbright_neon": [make_grid_quad(16, 1, 1, False, 0.90, 0.85)],
        "single_sided_a": [make_grid_quad(17, 1, 1, False, 0.45, 0.82)],
        "double_sided_a": [make_grid_quad(18, 1, 1, False, 0.45, 0.82)],
        "chrome_mirror": [make_grid_quad(19, 1, 1, False, 1.05, 0.88)],
    }

    objects = [
        {"name": "Floor", "mesh": "cube_wall", "matrix": box_matrix([ox - 12, oy - 9, oz - 0.2], [ox + 6, oy + 9, oz])},
        {"name": "BackWall", "mesh": "cube_wall", "matrix": box_matrix([ox + 2.6, oy - 9, oz], [ox + 2.9, oy + 9, oz + 5.8])},
    ]
    armatures, skins = [], []

    def add_arm_skin(tag, pos):
        ai = len(armatures)
        armatures.append(make_armature(f"arm_{tag}", translate(*pos) @ facing_cam_rot()))
        si = len(skins)
        skins.append(make_skin(f"skin_{tag}", ai))
        return ai, si

    cols = [-2.55, -0.85, 0.85, 2.55]
    rows = [4.45, 3.18, 1.91, 0.64]
    rot_f = facing_cam_rot()
    rot_back = rot_f @ rot_y(math.pi)  # turned away from camera (backface test)
    tile_names = [
        "01_hair_legacy_matte", "02_hair_legacy_spec", "03_hair_pbr_rough", "04_glass_over_hair",
        "05_stacked_16_panes", "06_opaque_always_blend", "07_hidden_body_alphacut", "08_glow_zero_alpha",
        "09_clear_glint_glass", "10_worn_rigid_over_hair", "11_mask_vs_blend_lace", "12_own_avatar_hero",
        "13_near_opaque_fringe", "14_fullbright_alpha", "15_single_vs_double_back", "16_chrome_mirror_glass",
    ]
    tile_meta = {}
    for idx, tname in enumerate(tile_names):
        r, c = divmod(idx, 4)
        ty = oy - cols[c]
        tz = oz + rows[r]
        tx = ox + 1.8
        objects.append({"name": f"bg_{tname}", "mesh": "tile_bg", "matrix": translate(tx + 0.65, ty, tz) @ rot_f})
        tile_meta[tname] = {
            "center": [tx, ty, tz],
            "corners": [[tx, ty + 0.50, tz + 0.42], [tx, ty - 0.50, tz + 0.42],
                        [tx, ty - 0.50, tz - 0.42], [tx, ty + 0.50, tz - 0.42]],
        }
        if idx == 0:
            _, si = add_arm_skin(tname, [tx, ty, tz])
            objects.append({"name": tname, "mesh": "hair_leg_matte", "matrix": np.eye(4), "skin": si, "double_sided": True})
        elif idx == 1:
            _, si = add_arm_skin(tname, [tx, ty, tz])
            objects.append({"name": tname, "mesh": "hair_leg_spec", "matrix": np.eye(4), "skin": si, "double_sided": True})
        elif idx == 2:
            _, si = add_arm_skin(tname, [tx, ty, tz])
            objects.append({"name": tname, "mesh": "hair_pbr_rough", "matrix": np.eye(4), "skin": si, "double_sided": True})
        elif idx == 3:
            _, si = add_arm_skin(tname, [tx + 0.15, ty, tz])
            objects.append({"name": f"{tname}_hair", "mesh": "hair_pbr_rough", "matrix": np.eye(4), "skin": si, "double_sided": True})
            objects.append({"name": f"{tname}_glass", "mesh": "glass_quad",
                            "matrix": translate(tx - 0.25, ty, tz) @ rot_f, "double_sided": True})
        elif idx == 4:
            for k in range(16):
                xoff = tx - 0.42 + k * 0.06
                objects.append({"name": f"{tname}_{k}", "mesh": "pane_a" if (k & 1) == 0 else "pane_b",
                                "matrix": translate(xoff, ty, tz) @ rot_f, "double_sided": True})
        elif idx == 5:
            objects.append({"name": tname, "mesh": "opaque_always",
                            "matrix": translate(tx, ty, tz) @ rot_f, "double_sided": True})
        elif idx == 6:
            _, si = add_arm_skin(tname, [tx, ty, tz])
            objects.append({"name": tname, "mesh": "hidden_cut_rig", "matrix": np.eye(4), "skin": si, "double_sided": True})
        elif idx == 7:
            objects.append({"name": tname, "mesh": "glow_zero_a",
                            "matrix": translate(tx, ty, tz) @ rot_f, "double_sided": True})
        elif idx == 8:
            objects.append({"name": tname, "mesh": "clear_glint",
                            "matrix": translate(tx, ty, tz) @ rot_f, "double_sided": True})
        elif idx == 9:
            ai, si = add_arm_skin(tname, [tx + 0.10, ty, tz])
            objects.append({"name": f"{tname}_hair", "mesh": "hair_leg_matte", "matrix": np.eye(4), "skin": si, "double_sided": True})
            objects.append({"name": f"{tname}_worn", "mesh": "worn_ribbon",
                            "matrix": translate(0.0, 0.0, 0.22), "worn_armature": ai, "worn_bone": 0, "double_sided": True})
        elif idx == 10:
            objects.append({"name": f"{tname}_mask", "mesh": "lace_mask",
                            "matrix": translate(tx, ty + 0.26, tz) @ rot_f, "double_sided": True})
            objects.append({"name": f"{tname}_blend", "mesh": "lace_blend",
                            "matrix": translate(tx, ty - 0.26, tz) @ rot_f, "double_sided": True})
        elif idx == 11:
            ai, si = add_arm_skin(tname, [tx + 0.05, ty, tz])
            objects.append({"name": f"{tname}_hair", "mesh": "hair_leg_spec", "matrix": np.eye(4),
                            "skin": si, "double_sided": True, "self_avatar": True})
            objects.append({"name": f"{tname}_worn", "mesh": "worn_ribbon",
                            "matrix": translate(0.0, 0.0, 0.18), "worn_armature": ai, "worn_bone": 0,
                            "double_sided": True, "self_avatar": True})
        elif idx == 12:
            objects.append({"name": tname, "mesh": "near_opq_fringe",
                            "matrix": translate(tx, ty, tz) @ rot_f, "double_sided": True})
        elif idx == 13:
            objects.append({"name": tname, "mesh": "fullbright_neon",
                            "matrix": translate(tx, ty, tz) @ rot_f, "double_sided": True})
        elif idx == 14:
            # Left quad single-sided turned away (must cull); right quad double-sided turned away (must render green)
            objects.append({"name": f"{tname}_single_back", "mesh": "single_sided_a",
                            "matrix": translate(tx, ty + 0.26, tz) @ rot_back})
            objects.append({"name": f"{tname}_double_back", "mesh": "double_sided_a",
                            "matrix": translate(tx, ty - 0.26, tz) @ rot_back, "double_sided": True})
        elif idx == 15:
            objects.append({"name": f"{tname}_mirror", "mesh": "chrome_mirror",
                            "matrix": translate(tx + 0.25, ty, tz) @ rot_f})
            objects.append({"name": f"{tname}_glass", "mesh": "glass_quad",
                            "matrix": translate(tx - 0.20, ty, tz) @ rot_f, "double_sided": True})

    lights = [
        {"name": "WarmKey", "type": "point", "matrix": translate(ox - 2.5, oy + 2.8, oz + 4.8) @ scale(0.2, 0.2, 0.2),
         "color": [1.0, 0.90, 0.76], "intensity": 0.9, "radius": 22.0, "falloff": 0.5},
        # Dedicated glint highlight positioned on reflection vector for Tile 9 (clear_glint_glass)
        {"name": "GlintLamp", "type": "point", "matrix": translate(ox - 1.2, oy + 2.55, oz + 2.0) @ scale(0.15, 0.15, 0.15),
         "color": [1.0, 0.98, 0.95], "intensity": 1.0, "radius": 10.0, "falloff": 0.4},
        {"name": "CoolSpot", "type": "spot",
         "matrix": spot_matrix([ox - 2.8, oy - 2.2, oz + 3.8], [ox + 1.8, oy - 0.8, oz + 2.4]),
         "color": [0.65, 0.84, 1.0], "intensity": 0.90, "radius": 22.0, "falloff": 0.5,
         "fov": 1.1, "focus": 0.0, "ambiance": 0.15},
    ]

    rot_q = look_quat(eye, target)
    scene = {
        "name": "alpha_edge_matrix",
        "seconds": 1.0,
        "track_hz": 30.0,
        "textures": textures,
        "materials": materials,
        "meshes": meshes,
        "objects": objects,
        "skins": skins,
        "armatures": armatures,
        "lights": lights,
        "sun": SKY_ENV_FRONT,
        "camera": {"keys": [{"t": 0.0, "pos": eye, "rot": rot_q, "fov": fov}]},
    }
    path = {
        "format": "slipstream-bench-path",
        "version": 1,
        "keys": [
            {"t": 0.00, "pos": eye, "rot": rot_q, "fov": fov, "segment": "mode0",
             "set": {"RenderVKCrowdAvatarAlpha": 0, "RenderVKMBOITHalfRes": 0}},
            {"t": 0.35, "pos": eye, "rot": rot_q, "fov": fov, "segment": "mode0", "still": 6},
            {"t": 0.40, "pos": eye, "rot": rot_q, "fov": fov, "segment": "mode1",
             "set": {"RenderVKCrowdAvatarAlpha": 1, "RenderVKMBOITHalfRes": 0}},
            {"t": 0.75, "pos": eye, "rot": rot_q, "fov": fov, "segment": "mode1", "still": 6},
            {"t": 0.80, "pos": eye, "rot": rot_q, "fov": fov, "segment": "mode2",
             "set": {"RenderVKCrowdAvatarAlpha": 2, "RenderVKMBOITHalfRes": 0}},
            {"t": 1.15, "pos": eye, "rot": rot_q, "fov": fov, "segment": "mode2", "still": 6},
            {"t": 1.20, "pos": eye, "rot": rot_q, "fov": fov, "segment": "halfres",
             "set": {"RenderVKCrowdAvatarAlpha": 0, "RenderVKMBOITHalfRes": 1}},
            {"t": 1.55, "pos": eye, "rot": rot_q, "fov": fov, "segment": "halfres", "still": 6},
        ],
    }
    return scene, path, {"eye": eye, "target": target, "fov": fov, "tiles": tile_meta}


def build_light_part_scene(origin=None, enclosed=False):
    """Scene 2: Opaque + blended alpha light/shadow interaction, sealed leak trap, 12-light cluster, and ALL SL particle types."""
    ox, oy, oz = ORIGIN if origin is None else np.asarray(origin, dtype=float)
    eye = [ox - 8.5, oy, oz + 2.4]
    target = [ox + 2.5, oy, oz + 2.0]
    fov = 0.98

    textures = [
        tex_checker("lp_checker", (185, 185, 190), (75, 80, 90)),
        tex_gobo_bars("gobo_quad"),
        tex_lace_grid("lp_lace", (235, 235, 240)),
        tex_soft_puff("puff_white", (245, 245, 250)),
        tex_soft_puff("puff_gold", (255, 210, 110)),
        tex_soft_puff("puff_cyan", (90, 235, 255)),
        tex_soft_puff("puff_dark", (60, 45, 75)),
        tex_soft_pane("frosted", (220, 230, 245)),
    ]

    materials = [
        {"name": "matte_wall", "base_color": [0.42, 0.43, 0.46, 1.0], "roughness": 0.88, "alpha_mode": "OPAQUE"},
        {"name": "gloss_floor", "base_color": [0.35, 0.37, 0.42, 1.0], "roughness": 0.14, "metallic": 0.1,
         "alpha_mode": "OPAQUE"},
        {"name": "pillar", "base_color": [0.52, 0.50, 0.48, 1.0], "roughness": 0.70, "alpha_mode": "OPAQUE"},
        {"name": "frosted_glass", "base_color": [0.85, 0.90, 0.98, 0.42], "roughness": 0.35, "alpha_mode": "BLEND",
         "double_sided": True, "textures": {"base": "frosted"}},
        {"name": "clear_pbr_glass", "base_color": [0.78, 0.92, 1.0, 0.25], "roughness": 0.05, "alpha_mode": "BLEND",
         "double_sided": True},
        {"name": "emissive_bar", "base_color": [1.0, 0.25, 0.78, 1.0], "emissive": [1.0, 0.25, 0.78],
         "emissive_strength": 6.0, "roughness": 0.4, "alpha_mode": "OPAQUE"},
        {"name": "mask_gobo_caster", "base_color": [0.85, 0.85, 0.85, 1.0], "roughness": 0.6, "alpha_mode": "MASK",
         "alpha_cutoff": 0.5, "double_sided": True, "textures": {"base": "lp_lace"}},
        {"name": "dark_box_wall", "base_color": [0.22, 0.22, 0.24, 1.0], "roughness": 0.90, "alpha_mode": "OPAQUE"},
        {"name": "check_wall", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.75, "alpha_mode": "OPAQUE",
         "textures": {"base": "lp_checker"}},
    ]

    meshes = {
        "cube_matte": [make_cube_face(0)],
        "cube_floor": [make_cube_face(1)],
        "cube_pillar": [make_cube_face(2)],
        "frosted_pane": [make_grid_quad(3, 2, 2, False, 1.8, 2.2)],
        "clear_pane": [make_grid_quad(4, 2, 2, False, 1.6, 2.0)],
        "emissive_bar": [make_cube_face(5)],
        "mask_caster": [make_grid_quad(6, 1, 1, False, 1.6, 1.6)],
        "cube_dark": [make_cube_face(7)],
        "check_quad": [make_grid_quad(8, 1, 1, False, 3.8, 3.2)],
    }

    rot_f = facing_cam_rot()
    objects = [
        {"name": "Floor", "mesh": "cube_floor", "matrix": box_matrix([ox - 12, oy - 12, oz - 0.2], [ox + 10, oy + 12, oz])},
        {"name": "BackWall", "mesh": "cube_matte", "matrix": box_matrix([ox + 5.0, oy - 12, oz], [ox + 5.4, oy + 12, oz + 6.0])},
        {"name": "LeftBackCheck", "mesh": "check_quad", "matrix": translate(ox + 4.9, oy + 2.8, oz + 2.1) @ rot_f},
        # ---- LEFT BAY (+Y): Opaque pillar casting shadow across opaque wall + 4 staggered alpha panes ----
        {"name": "ShadowPillar", "mesh": "cube_pillar",
         "matrix": box_matrix([ox + 0.5, oy + 2.55, oz], [ox + 1.1, oy + 3.15, oz + 3.2])},
        # Alpha-mask lace panel in front of projector casting patterned alpha-tested shadows onto frosted panes
        {"name": "MaskShadowCaster", "mesh": "mask_caster",
         "matrix": translate(ox - 0.6, oy + 4.4, oz + 2.1) @ rot_f, "double_sided": True},
        {"name": "AlphaLitPane0", "mesh": "frosted_pane",
         "matrix": translate(ox + 1.8, oy + 3.0, oz + 1.8) @ rot_f, "double_sided": True},
        {"name": "AlphaLitPane1", "mesh": "clear_pane",
         "matrix": translate(ox + 2.5, oy + 3.4, oz + 1.8) @ rot_f, "double_sided": True},
        {"name": "AlphaLitPane2", "mesh": "frosted_pane",
         "matrix": translate(ox + 3.2, oy + 2.6, oz + 1.8) @ rot_f, "double_sided": True},
        {"name": "EmissiveStrip", "mesh": "emissive_bar",
         "matrix": box_matrix([ox + 4.6, oy + 0.8, oz + 3.6], [ox + 4.9, oy + 4.6, oz + 3.85])},
        # ---- CENTER BAY: Sealed opaque box (open only toward camera -X) vs bright red outside lamp on +Y/+X ----
        {"name": "SealedFloor", "mesh": "cube_dark", "matrix": box_matrix([ox + 1.2, oy - 0.9, oz], [ox + 3.2, oy + 0.7, oz + 0.2])},
        {"name": "SealedRoof", "mesh": "cube_dark", "matrix": box_matrix([ox + 1.2, oy - 0.9, oz + 2.4], [ox + 3.2, oy + 0.7, oz + 2.65])},
        {"name": "SealedBack", "mesh": "cube_dark", "matrix": box_matrix([ox + 2.95, oy - 0.9, oz], [ox + 3.2, oy + 0.7, oz + 2.65])},
        {"name": "SealedSideL", "mesh": "cube_dark", "matrix": box_matrix([ox + 1.2, oy + 0.45, oz], [ox + 3.2, oy + 0.7, oz + 2.65])},
        {"name": "SealedSideR", "mesh": "cube_dark", "matrix": box_matrix([ox + 1.2, oy - 0.9, oz], [ox + 3.2, oy - 0.65, oz + 2.65])},
        # Free-standing glass inside the sealed alcove: must NOT pick up the red light behind SealedBack!
        {"name": "SealedGlass", "mesh": "clear_pane",
         "matrix": translate(ox + 2.0, oy - 0.1, oz + 1.3) @ rot_f @ scale(0.65, 0.75, 1.0), "double_sided": True},
        # ---- RIGHT BAY (-Y): Opaque pillar + glass pane pierced by particle beam + 6 particle types ----
        {"name": "PartPillar", "mesh": "cube_pillar",
         "matrix": box_matrix([ox + 1.6, oy - 2.9, oz], [ox + 2.0, oy - 2.4, oz + 2.6])},
        {"name": "PartGlass", "mesh": "clear_pane",
         "matrix": translate(ox + 2.6, oy - 3.6, oz + 1.8) @ rot_f, "double_sided": True},
    ]
    if enclosed:
        # Closed indoor studio shell so bright outdoor sun in mega-capture stays out of the dark lighting/particle bay
        objects += [
            {"name": "StudioRoof", "mesh": "cube_matte", "matrix": box_matrix([ox - 12, oy - 12, oz + 5.8], [ox + 10, oy + 12, oz + 6.2])},
            {"name": "StudioSideL", "mesh": "cube_matte", "matrix": box_matrix([ox - 12, oy + 9.5, oz], [ox + 10, oy + 10.0, oz + 6.0])},
            {"name": "StudioSideR", "mesh": "cube_matte", "matrix": box_matrix([ox - 12, oy - 10.0, oz], [ox + 10, oy - 9.5, oz + 6.0])},
            {"name": "StudioFront", "mesh": "cube_matte", "matrix": box_matrix([ox - 12.0, oy - 12, oz], [ox - 11.5, oy + 12, oz + 6.0])},
        ]

    lights = [
        # Left bay warm point light + colorful gobo projector hitting pillar + alpha panes + back wall
        {"name": "LeftPoint", "type": "point",
         "matrix": translate(ox - 1.2, oy + 1.8, oz + 3.2) @ scale(0.2, 0.2, 0.2),
         "color": [1.0, 0.82, 0.55], "intensity": 1.0, "radius": 14.0, "falloff": 0.6},
        {"name": "LeftGoboSpot", "type": "spot",
         "matrix": spot_matrix([ox - 2.2, oy + 4.8, oz + 3.4], [ox + 3.2, oy + 3.0, oz + 1.7]),
         "color": [0.95, 0.95, 1.0], "intensity": 1.0, "radius": 18.0, "falloff": 0.4,
         "fov": 1.05, "focus": 0.0, "ambiance": 0.1, "gobo": "gobo_quad"},
        # Sealed box leak test: bright red point + projector strictly BEHIND SealedBack (+X > ox+3.2)
        {"name": "LeakTestRedLamp", "type": "point",
         "matrix": translate(ox + 4.1, oy - 0.1, oz + 1.3) @ scale(0.2, 0.2, 0.2),
         "color": [1.0, 0.08, 0.08], "intensity": 1.0, "radius": 12.0, "falloff": 0.4},
        {"name": "LeakTestRedSpot", "type": "spot",
         "matrix": spot_matrix([ox + 4.3, oy - 0.1, oz + 1.3], [ox + 2.0, oy - 0.1, oz + 1.3]),
         "color": [1.0, 0.05, 0.10], "intensity": 1.0, "radius": 12.0, "falloff": 0.3,
         "fov": 1.0, "focus": 0.0, "ambiance": 0.2},
        # Right bay particle illuminator (orange + cyan lights illuminating lit smoke & particle fog)
        {"name": "RightPartLight", "type": "point",
         "matrix": translate(ox + 0.2, oy - 3.2, oz + 3.2) @ scale(0.2, 0.2, 0.2),
         "color": [0.45, 0.85, 1.0], "intensity": 0.95, "radius": 14.0, "falloff": 0.5},
    ]
    # 12-light dense cluster strip along the top back wall (stresses RenderVKBlendMaxLights)
    for li in range(12):
        ly = oy + 4.5 - li * 0.82
        hue = (li / 12.0) * math.tau
        col = [0.5 + 0.5 * math.cos(hue), 0.5 + 0.5 * math.cos(hue - 2.094), 0.5 + 0.5 * math.cos(hue + 2.094)]
        lights.append({
            "name": f"ClusterLight_{li:02d}", "type": "point",
            "matrix": translate(ox + 4.3, ly, oz + 4.5) @ scale(0.15, 0.15, 0.15),
            "color": col, "intensity": 0.65, "radius": 4.5, "falloff": 0.8,
        })

    # ALL SL Particle Types in Right Bay (-Y)
    particles = [
        # 1. Lit alpha-blend smoke puffs (non-emissive -> lit by RightPartLight + sun)
        {"source_id": 101, "texture": "puff_white", "pos": [ox + 2.2, oy - 1.8, oz + 0.8],
         "pattern": PAT_EXPLODE, "flags": PART_INTERP_COLOR | PART_INTERP_SCALE,
         "blend_pair": BLEND_ALPHA, "burst_count": 4, "burst_rate": 0.06, "part_age": 1.8,
         "speed_min": 0.2, "speed_max": 0.6, "burst_radius": 0.25, "accel": [0.0, 0.0, 0.45],
         "start_scale": [0.45, 0.45], "end_scale": [1.10, 1.10],
         "start_color": [0.92, 0.92, 0.95, 0.65], "end_color": [0.85, 0.88, 0.92, 0.05],
         "glow": [0.0, 0.0], "has_fog": False},
        # 2. Emissive additive glowing sparks (ANGLE_CONE, BLEND_ADDITIVE, glow)
        {"source_id": 102, "texture": "puff_gold", "pos": [ox + 1.8, oy - 3.2, oz + 2.7],
         "pattern": PAT_ANGLE_CONE, "flags": PART_EMISSIVE | PART_INTERP_COLOR | PART_INTERP_SCALE | PART_DATA_GLOW | PART_DATA_BLEND,
         "blend_pair": BLEND_ADDITIVE, "burst_count": 6, "burst_rate": 0.05, "part_age": 1.2,
         "speed_min": 0.6, "speed_max": 1.5, "burst_radius": 0.10, "inner_angle": 0.0, "outer_angle": 0.6,
         "accel": [0.0, 0.0, -0.8], "start_scale": [0.22, 0.22], "end_scale": [0.06, 0.06],
         "start_color": [1.0, 0.85, 0.35, 0.95], "end_color": [1.0, 0.35, 0.10, 0.0],
         "glow": [0.75, 0.15], "has_fog": False},
        # 3. Velocity-aligned streaks (FOLLOW_VELOCITY + EMISSIVE)
        {"source_id": 103, "texture": "puff_cyan", "pos": [ox + 2.4, oy - 4.7, oz + 0.9],
         "pattern": PAT_ANGLE, "flags": PART_FOLLOW_VEL | PART_EMISSIVE | PART_INTERP_COLOR | PART_DATA_BLEND,
         "blend_pair": BLEND_ADDITIVE, "burst_count": 4, "burst_rate": 0.05, "part_age": 1.0,
         "speed_min": 1.2, "speed_max": 2.2, "inner_angle": 0.1, "outer_angle": 0.45,
         "accel": [0.0, 0.0, 0.2], "start_scale": [0.10, 0.55], "end_scale": [0.05, 0.25],
         "start_color": [0.25, 0.95, 1.0, 0.90], "end_color": [0.15, 0.45, 1.0, 0.0],
         "glow": [0.45, 0.0], "has_fog": False},
        # 4. Ribbon trail (LL_PART_RIBBON_MASK)
        {"source_id": 104, "texture": "puff_cyan", "pos": [ox + 2.0, oy - 4.2, oz + 2.8],
         "prev_pos": [ox + 2.0, oy - 3.9, oz + 2.7], "prev_pos3": [ox + 2.0, oy - 3.5, oz + 2.6],
         "pattern": PAT_DROP, "flags": PART_RIBBON | PART_EMISSIVE | PART_INTERP_COLOR,
         "blend_pair": BLEND_ALPHA, "burst_count": 2, "burst_rate": 0.04, "part_age": 1.5,
         "speed_min": 0.1, "speed_max": 0.3, "accel": [0.0, -0.4, -0.15],
         "start_scale": [0.28, 0.28], "end_scale": [0.08, 0.08],
         "start_color": [0.95, 0.35, 1.0, 0.85], "end_color": [0.30, 0.85, 1.0, 0.0],
         "glow": [0.30, 0.0], "has_fog": False},
        # 5. Target-linear beam piercing behind PartPillar and through PartGlass!
        {"source_id": 105, "texture": "puff_gold", "pos": [ox + 1.2, oy - 2.2, oz + 1.6],
         "target": [ox + 3.6, oy - 4.4, oz + 1.6],
         "pattern": PAT_DROP, "flags": PART_TARGET_POS | PART_TARGET_LINEAR | PART_EMISSIVE | PART_INTERP_COLOR | PART_DATA_BLEND,
         "blend_pair": BLEND_ADDITIVE, "burst_count": 5, "burst_rate": 0.04, "part_age": 1.0,
         "speed_min": 0.0, "speed_max": 0.0,
         "start_scale": [0.24, 0.24], "end_scale": [0.24, 0.24],
         "start_color": [1.0, 0.92, 0.45, 0.90], "end_color": [1.0, 0.30, 0.70, 0.80],
         "glow": [0.55, 0.35], "has_fog": False},
        # 6. Custom non-standard SL blend pair (multiply / soft tinted mist)
        {"source_id": 106, "texture": "puff_dark", "pos": [ox + 3.4, oy - 2.0, oz + 2.5],
         "pattern": PAT_EXPLODE, "flags": PART_INTERP_COLOR | PART_DATA_BLEND,
         "blend_pair": BLEND_MULTIPLY, "burst_count": 3, "burst_rate": 0.08, "part_age": 1.6,
         "speed_min": 0.15, "speed_max": 0.4, "burst_radius": 0.2,
         "start_scale": [0.55, 0.55], "end_scale": [0.90, 0.90],
         "start_color": [0.68, 0.58, 0.78, 0.45], "end_color": [0.90, 0.90, 0.95, 0.10],
         "glow": [0.0, 0.0], "has_fog": False},
        # 7. Dense volumetric particle-fog emitter (has_fog=1 -> triggers LLCleanPartFogVK!)
        {"source_id": 107, "texture": "puff_white", "pos": [ox + 3.2, oy - 3.6, oz + 0.5],
         "pattern": PAT_EXPLODE, "flags": PART_INTERP_COLOR | PART_INTERP_SCALE,
         "blend_pair": BLEND_ALPHA, "burst_count": 10, "burst_rate": 0.05, "part_age": 4.0,
         "speed_min": 0.05, "speed_max": 0.35, "burst_radius": 0.9, "accel": [0.0, 0.0, 0.08],
         "start_scale": [1.8, 1.8], "end_scale": [3.2, 3.2],
         "start_color": [0.78, 0.86, 0.96, 0.18], "end_color": [0.72, 0.80, 0.92, 0.04],
         "glow": [0.0, 0.0], "has_fog": True},
    ]

    rot_q = look_quat(eye, target)
    scene = {
        "name": "alpha_lighting_particles",
        "seconds": 2.0,
        "track_hz": 30.0,
        "textures": textures,
        "materials": materials,
        "meshes": meshes,
        "objects": objects,
        "lights": lights,
        "particles": particles,
        "sun": SKY_ENV_DIM,
        "camera": {"keys": [{"t": 0.0, "pos": eye, "rot": rot_q, "fov": fov}]},
    }
    path = {
        "format": "slipstream-bench-path",
        "version": 1,
        "keys": [
            {"t": 0.00, "pos": eye, "rot": rot_q, "fov": fov, "segment": "avboit_full",
             "set": {"RenderVKAlphaMBOIT": 3, "RenderVKMBOITHalfRes": 0, "RenderVKBlendSplitFront": 2}},
            {"t": 0.55, "pos": eye, "rot": rot_q, "fov": fov, "segment": "avboit_full", "still": 6},
            {"t": 0.60, "pos": eye, "rot": rot_q, "fov": fov, "segment": "avboit_half",
             "set": {"RenderVKAlphaMBOIT": 3, "RenderVKMBOITHalfRes": 1, "RenderVKBlendSplitFront": 2}},
            {"t": 0.95, "pos": eye, "rot": rot_q, "fov": fov, "segment": "avboit_half", "still": 6},
            {"t": 1.00, "pos": eye, "rot": rot_q, "fov": fov, "segment": "front_full",
             "set": {"RenderVKAlphaMBOIT": 3, "RenderVKMBOITHalfRes": 0, "RenderVKBlendSplitFront": 1}},
            {"t": 1.35, "pos": eye, "rot": rot_q, "fov": fov, "segment": "front_full", "still": 6},
            {"t": 1.40, "pos": eye, "rot": rot_q, "fov": fov, "segment": "sorted_ref",
             "set": {"RenderVKAlphaMBOIT": 0}},
            {"t": 1.85, "pos": eye, "rot": rot_q, "fov": fov, "segment": "sorted_ref", "still": 6},
        ],
    }
    meta = {
        "eye": eye, "target": target, "fov": fov,
        "sealed_glass_corners": [
            [ox + 2.0, oy - 0.1 + 0.40, oz + 1.3 + 0.55],
            [ox + 2.0, oy - 0.1 - 0.40, oz + 1.3 + 0.55],
            [ox + 2.0, oy - 0.1 - 0.40, oz + 1.3 - 0.55],
            [ox + 2.0, oy - 0.1 + 0.40, oz + 1.3 - 0.55],
        ],
        "right_part_corners": [
            [ox + 2.0, oy - 1.5, oz + 3.2], [ox + 2.0, oy - 4.8, oz + 3.2],
            [ox + 2.0, oy - 4.8, oz + 0.5], [ox + 2.0, oy - 1.5, oz + 0.5],
        ],
    }
    return scene, path, meta


def build_crowd_scene(origin=None):
    """Scene 3: Front-lit 50-avatar rigged crowd + FlyCam focus-cone promotion benchmark."""
    ox, oy, oz = ORIGIN if origin is None else np.asarray(origin, dtype=float)
    eye = [ox - 4.2, oy, oz + 1.6]
    wide_target = [ox + 12.0, oy, oz + 1.4]
    wide_fov = 1.05

    textures = [
        tex_feathered_hair("hair_a", (225, 175, 120)),
        tex_feathered_hair("hair_b", (135, 98, 80)),
        tex_feathered_hair("hair_c", (205, 135, 185)),
        tex_lace_grid("lace_c", (235, 232, 242)),
    ]
    materials = [
        {"name": "ground", "base_color": [0.42, 0.44, 0.47, 1.0], "roughness": 0.88, "alpha_mode": "OPAQUE"},
        {"name": "body_opq", "base_color": [0.80, 0.67, 0.58, 1.0], "roughness": 0.70, "alpha_mode": "OPAQUE"},
        {"name": "hair_a_spec", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.62, "alpha_mode": "BLEND",
         "legacy": True, "gltf": False, "spec_color_gloss": [1.0, 0.95, 0.9, 0.5], "double_sided": True,
         "textures": {"base": "hair_a"}},
        {"name": "hair_b_pbr", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.72, "alpha_mode": "BLEND",
         "double_sided": True, "textures": {"base": "hair_b"}},
        {"name": "hair_c_matte", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.85, "alpha_mode": "BLEND",
         "legacy": True, "gltf": False, "double_sided": True, "textures": {"base": "hair_c"}},
        {"name": "hidden_cut", "base_color": [1.0, 1.0, 1.0, 0.0], "roughness": 0.6, "alpha_mode": "BLEND",
         "legacy": True, "gltf": False, "spec_color_gloss": [1.0, 1.0, 1.0, 0.6], "double_sided": True,
         "textures": {"base": "hair_a"}},
        {"name": "glasses", "base_color": [0.75, 0.90, 1.0, 0.28], "roughness": 0.06, "alpha_mode": "BLEND",
         "double_sided": True},
        {"name": "worn_lace", "base_color": [0.95, 0.54, 0.80, 0.65], "roughness": 0.55, "alpha_mode": "BLEND",
         "double_sided": True, "textures": {"base": "lace_c"}},
    ]

    meshes = {
        "ground": [make_cube_face(0)],
        "body": [make_grid_quad(1, 2, 4, True, 0.48, 1.55)],
        "hair_a": [make_hair_stack_mesh(2, layers=8, nx=6, ny=10, sx=0.72, sy=0.95, spacing=0.03, rigged=True)],
        "hair_b": [make_hair_stack_mesh(3, layers=8, nx=6, ny=10, sx=0.72, sy=0.95, spacing=0.03, rigged=True)],
        "hair_c": [make_hair_stack_mesh(4, layers=8, nx=6, ny=10, sx=0.72, sy=0.95, spacing=0.03, rigged=True)],
        "hidden_cut": [make_hair_stack_mesh(5, layers=6, nx=6, ny=8, sx=0.52, sy=1.40, spacing=0.02, rigged=True)],
        "glasses": [make_grid_quad(6, 2, 2, True, 0.32, 0.14)],
        "worn_lace": [make_grid_quad(7, 4, 6, False, 0.58, 0.65)],
    }

    objects = [
        {"name": "Ground", "mesh": "ground", "matrix": box_matrix([ox - 12, oy - 30, oz - 0.2], [ox + 45, oy + 30, oz])},
    ]
    armatures, skins = [], []
    rot_f = facing_cam_rot()

    def add_avatar(tag, x, y, z, hair_mesh, is_self=False):
        ai = len(armatures)
        armatures.append(make_armature(f"arm_{tag}", translate(x, y, z) @ rot_f))
        si = len(skins)
        skins.append(make_skin(f"skin_{tag}", ai))
        common = {"skin": si, "matrix": np.eye(4), "double_sided": True}
        if is_self:
            common["self_avatar"] = True
        objects.append({"name": f"{tag}_body", "mesh": "body", **common})
        objects.append({"name": f"{tag}_hair", "mesh": hair_mesh, **common})
        objects.append({"name": f"{tag}_cut", "mesh": "hidden_cut", **common})
        objects.append({"name": f"{tag}_glass", "mesh": "glasses", **common})
        worn = {"name": f"{tag}_worn", "mesh": "worn_lace",
                "matrix": translate(0.0, -0.15, 0.16), "worn_armature": ai, "worn_bone": 0, "double_sided": True}
        if is_self:
            worn["self_avatar"] = True
        objects.append(worn)

    self_pos = [ox - 1.1, oy + 1.05, oz + 0.78]
    add_avatar("self", *self_pos, "hair_a", is_self=True)
    near_pos = [ox - 0.7, oy - 1.05, oz + 0.78]
    add_avatar("near", *near_pos, "hair_b", is_self=False)
    hair_cycle = ["hair_a", "hair_b", "hair_c"]
    zoom_target_pos = None
    idx = 0
    for row_i, dist_x in enumerate([8.5, 14.5, 20.5, 27.5]):
        n_col = 12
        span = 11.0 + row_i * 4.0
        for col_i in range(n_col):
            t = (col_i / float(n_col - 1)) - 0.5
            ay = oy + t * span * 2.0 + (0.45 if (row_i & 1) else -0.45)
            # Keep a clean sightline corridor directly behind the two foreground hero crops
            if row_i == 0 and (abs(ay - (oy + 3.8)) < 1.3 or abs(ay - (oy - 3.8)) < 1.3):
                ay += 1.6 if ay >= oy else -1.6
            ax = ox + dist_x + ((col_i % 3) - 1) * 0.65
            az = oz + 0.78
            add_avatar(f"crowd_{idx:02d}", ax, ay, az, hair_cycle[idx % 3], is_self=False)
            if row_i == 1 and col_i == 6:
                zoom_target_pos = [ax, ay, az + 0.2]
            idx += 1

    lights = [
        {"name": "FrontFill", "type": "point", "matrix": translate(ox - 3.5, oy + 1.5, oz + 3.5) @ scale(0.25, 0.25, 0.25),
         "color": [1.0, 0.94, 0.86], "intensity": 0.85, "radius": 18.0, "falloff": 0.5},
        {"name": "PlazaLamp", "type": "point", "matrix": translate(ox + 10.0, oy, oz + 6.5) @ scale(0.3, 0.3, 0.3),
         "color": [0.90, 0.95, 1.0], "intensity": 0.90, "radius": 35.0, "falloff": 0.5},
    ]

    wide_q = look_quat(eye, wide_target)
    zoom_q = look_quat(eye, zoom_target_pos)
    zoom_fov = 0.28

    scene = {
        "name": "alpha_crowd_stress",
        "seconds": 1.0,
        "track_hz": 30.0,
        "textures": textures,
        "materials": materials,
        "meshes": meshes,
        "objects": objects,
        "skins": skins,
        "armatures": armatures,
        "lights": lights,
        "sun": SKY_ENV_FRONT,
        "camera": {"keys": [{"t": 0.0, "pos": eye, "rot": wide_q, "fov": wide_fov}]},
    }
    path = {
        "format": "slipstream-bench-path",
        "version": 1,
        "keys": [
            {"t": 0.00, "pos": eye, "rot": wide_q, "fov": wide_fov, "segment": "wide_m0", "set": {"RenderVKCrowdAvatarAlpha": 0}},
            {"t": 0.35, "pos": eye, "rot": wide_q, "fov": wide_fov, "segment": "wide_m0", "still": 6},
            {"t": 0.40, "pos": eye, "rot": wide_q, "fov": wide_fov, "segment": "wide_m1", "set": {"RenderVKCrowdAvatarAlpha": 1}},
            {"t": 0.75, "pos": eye, "rot": wide_q, "fov": wide_fov, "segment": "wide_m1", "still": 6},
            {"t": 0.80, "pos": eye, "rot": wide_q, "fov": wide_fov, "segment": "wide_m2", "set": {"RenderVKCrowdAvatarAlpha": 2}},
            {"t": 1.15, "pos": eye, "rot": wide_q, "fov": wide_fov, "segment": "wide_m2", "still": 6},
            {"t": 1.20, "pos": eye, "rot": zoom_q, "fov": zoom_fov, "segment": "zoom_m0", "set": {"RenderVKCrowdAvatarAlpha": 0}},
            {"t": 1.55, "pos": eye, "rot": zoom_q, "fov": zoom_fov, "segment": "zoom_m0", "still": 6},
            {"t": 1.60, "pos": eye, "rot": zoom_q, "fov": zoom_fov, "segment": "zoom_m1", "set": {"RenderVKCrowdAvatarAlpha": 1}},
            {"t": 1.95, "pos": eye, "rot": zoom_q, "fov": zoom_fov, "segment": "zoom_m1", "still": 6},
        ],
    }
    meta = {
        "eye": eye, "wide_target": wide_target, "wide_fov": wide_fov,
        "zoom_target": zoom_target_pos, "zoom_fov": zoom_fov,
        "self_corners": [[self_pos[0], self_pos[1] + 0.35, self_pos[2] + 0.65],
                         [self_pos[0], self_pos[1] - 0.35, self_pos[2] + 0.65],
                         [self_pos[0], self_pos[1] - 0.35, self_pos[2] - 0.65],
                         [self_pos[0], self_pos[1] + 0.35, self_pos[2] - 0.65]],
        "near_corners": [[near_pos[0], near_pos[1] + 0.35, near_pos[2] + 0.65],
                         [near_pos[0], near_pos[1] - 0.35, near_pos[2] + 0.65],
                         [near_pos[0], near_pos[1] - 0.35, near_pos[2] - 0.65],
                         [near_pos[0], near_pos[1] + 0.35, near_pos[2] - 0.65]],
    }
    return scene, path, meta


def build_fill_scene(origin=None):
    """Scene 4: 24 low-triangle stepped translucent layers over color checker (pure pixel-fill stress)."""
    ox, oy, oz = ORIGIN if origin is None else np.asarray(origin, dtype=float)
    eye = [ox - 2.6, oy, oz + 2.0]
    target = [ox + 5.0, oy, oz + 2.0]
    fov = 0.95

    textures = [
        tex_color_checker("color_chk"),
        tex_soft_pane("fill_a", (240, 120, 95)),
        tex_soft_pane("fill_b", (85, 195, 245)),
    ]
    materials = [
        {"name": "back", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.80, "alpha_mode": "OPAQUE",
         "textures": {"base": "color_chk"}},
        {"name": "layer_a", "base_color": [1.0, 0.72, 0.55, 0.11], "roughness": 0.45, "alpha_mode": "BLEND",
         "double_sided": True, "textures": {"base": "fill_a"}},
        {"name": "layer_b", "base_color": [0.55, 0.85, 1.0, 0.11], "roughness": 0.45, "alpha_mode": "BLEND",
         "double_sided": True, "textures": {"base": "fill_b"}},
    ]
    rot_f = facing_cam_rot()
    meshes = {
        "back": [make_grid_quad(0, 1, 1, False, 18.0, 11.0)],
        "quad_a": [make_grid_quad(1, 1, 1, False, 12.0, 8.0)],
        "quad_b": [make_grid_quad(2, 1, 1, False, 12.0, 8.0)],
    }
    objects = [
        {"name": "BackCheck", "mesh": "back", "matrix": translate(ox + 8.5, oy, oz + 2.0) @ rot_f},
    ]
    # Stepped sizes leave a thin visible color-checker frame + distinct depth stair-step on edges
    for k in range(24):
        x = ox - 1.2 + k * 0.34
        sc = 0.62 + (k / 23.0) * 0.46
        objects.append({"name": f"layer_{k:02d}", "mesh": "quad_a" if (k & 1) == 0 else "quad_b",
                        "matrix": translate(x, oy, oz + 2.0) @ rot_f @ scale(sc, sc, 1.0), "double_sided": True})
    lights = [
        {"name": "FillLamp", "type": "point", "matrix": translate(ox - 2.0, oy + 2.0, oz + 4.5) @ scale(0.2, 0.2, 0.2),
         "color": [1.0, 0.94, 0.85], "intensity": 0.95, "radius": 28.0, "falloff": 0.5},
    ]
    rot_q = look_quat(eye, target)
    scene = {
        "name": "alpha_overdraw_fill",
        "seconds": 1.0,
        "track_hz": 30.0,
        "textures": textures,
        "materials": materials,
        "meshes": meshes,
        "objects": objects,
        "lights": lights,
        "sun": SKY_ENV_FRONT,
        "camera": {"keys": [{"t": 0.0, "pos": eye, "rot": rot_q, "fov": fov}]},
    }
    path = {
        "format": "slipstream-bench-path",
        "version": 1,
        "keys": [
            {"t": 0.00, "pos": eye, "rot": rot_q, "fov": fov, "segment": "fullres", "set": {"RenderVKMBOITHalfRes": 0}},
            {"t": 0.35, "pos": eye, "rot": rot_q, "fov": fov, "segment": "fullres", "still": 6},
            {"t": 0.40, "pos": eye, "rot": rot_q, "fov": fov, "segment": "halfres", "set": {"RenderVKMBOITHalfRes": 1}},
            {"t": 0.75, "pos": eye, "rot": rot_q, "fov": fov, "segment": "halfres", "still": 6},
        ],
    }
    return scene, path, {"eye": eye, "target": target, "fov": fov}


def build_hair_head_scene(origin=None, enclosed=False):
    """Scene 5: 3 curved avatar-head busts testing back-of-head light leak, opaque-vs-blended hair seam, and side grazing leak."""
    ox, oy, oz = ORIGIN if origin is None else np.asarray(origin, dtype=float)
    eye = [ox - 3.6, oy, oz + 1.75]
    target = [ox + 0.6, oy, oz + 1.65]
    fov = 0.85

    textures = [
        tex_feathered_hair("hh_blonde", (222, 188, 132)),
        tex_feathered_hair("hh_silver", (215, 220, 232)),
        tex_near_opaque_fringe("hh_fringe", (222, 188, 132)),
        tex_hair_normal("hh_nrm"),
    ]
    materials = [
        # Near-black matte studio walls suppress indirect GI wall bounce so Bust 1 / Bust 3 isolate direct skull light leaks
        {"name": "room_dark", "base_color": [0.025, 0.025, 0.028, 1.0], "roughness": 0.98, "alpha_mode": "OPAQUE"},
        {"name": "skin", "base_color": [0.80, 0.66, 0.58, 1.0], "roughness": 0.65, "alpha_mode": "OPAQUE"},
        # Matched-albedo hair pair: OPAQUE cap vs BLEND feathered bangs (same texture & roughness!)
        {"name": "hair_opaque", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.72, "alpha_mode": "OPAQUE",
         "double_sided": True, "textures": {"base": "hh_blonde", "normal": "hh_nrm"}},
        {"name": "hair_blend", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.72, "alpha_mode": "BLEND",
         "double_sided": True, "textures": {"base": "hh_blonde", "normal": "hh_nrm"}},
        {"name": "hair_fringe", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.72, "alpha_mode": "BLEND",
         "double_sided": True, "textures": {"base": "hh_fringe", "normal": "hh_nrm"}},
        {"name": "hair_silver_blend", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.68, "alpha_mode": "BLEND",
         "double_sided": True, "textures": {"base": "hh_silver", "normal": "hh_nrm"}},
        {"name": "hair_silver_opq", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.68, "alpha_mode": "OPAQUE",
         "double_sided": True, "textures": {"base": "hh_silver", "normal": "hh_nrm"}},
    ]
    meshes = {
        "wall": [make_cube_face(0)],
        "head": [make_sphere_face(1, radius=0.25, stacks=14, slices=20)],
        "torso": [make_cube_face(1)],
        "hair_opq_cap": [make_grid_quad(2, 4, 6, False, 0.42, 0.68)],
        "hair_blend_bangs": [make_hair_stack_mesh(3, layers=6, nx=4, ny=6, sx=0.42, sy=0.68, spacing=0.018, rigged=True)],
        "hair_fringe_strip": [make_grid_quad(4, 2, 4, False, 0.48, 0.30)],
        "hair_silver_curtain": [make_hair_stack_mesh(5, layers=6, nx=4, ny=6, sx=0.52, sy=0.75, spacing=0.022, rigged=True)],
        "hair_silver_cap": [make_sphere_face(6, radius=0.265, stacks=12, slices=18)],
    }

    rot_f = facing_cam_rot()
    objects = [
        {"name": "Floor", "mesh": "wall", "matrix": box_matrix([ox - 8, oy - 6, oz - 0.2], [ox + 6, oy + 6, oz])},
        {"name": "BackWall", "mesh": "wall", "matrix": box_matrix([ox + 3.2, oy - 6, oz], [ox + 3.5, oy + 6, oz + 4.5])},
        # Non-overlapping opaque baffles strictly inside the studio bounds
        {"name": "BaffleL", "mesh": "wall", "matrix": box_matrix([ox - 0.6, oy + 0.72, oz + 0.01], [ox + 3.18, oy + 0.88, oz + 4.25])},
        {"name": "BaffleR", "mesh": "wall", "matrix": box_matrix([ox - 0.6, oy - 0.88, oz + 0.01], [ox + 3.18, oy - 0.72, oz + 4.25])},
    ]
    if enclosed:
        objects += [
            {"name": "HeadStudioRoof", "mesh": "wall", "matrix": box_matrix([ox - 8, oy - 6, oz + 4.3], [ox + 6, oy + 6, oz + 4.7])},
            {"name": "HeadStudioSideL", "mesh": "wall", "matrix": box_matrix([ox - 8, oy + 5.6, oz], [ox + 6, oy + 6.0, oz + 4.5])},
            {"name": "HeadStudioSideR", "mesh": "wall", "matrix": box_matrix([ox - 8, oy - 6.0, oz], [ox + 6, oy - 5.6, oz + 4.5])},
            {"name": "HeadStudioFront", "mesh": "wall", "matrix": box_matrix([ox - 8.0, oy - 6, oz], [ox - 7.6, oy + 6, oz + 4.5])},
        ]
    armatures, skins = [], []

    def add_rig_hair(tag, pos, rot_m, mesh_name):
        ai = len(armatures)
        armatures.append(make_armature(f"arm_{tag}", translate(*pos) @ rot_m))
        si = len(skins)
        skins.append(make_skin(f"skin_{tag}", ai))
        objects.append({"name": tag, "mesh": mesh_name, "matrix": np.eye(4), "skin": si, "double_sided": True})

    # ---- BUST 1 (Left, +Y): Back-of-head strong magenta backlight behind opaque skull + front feathered hair ----
    b1 = [ox + 0.5, oy + 1.55, oz + 1.75]
    objects.append({"name": "Bust1_Head", "mesh": "head", "matrix": translate(*b1)})
    objects.append({"name": "Bust1_Torso", "mesh": "torso",
                    "matrix": box_matrix([b1[0] - 0.16, b1[1] - 0.30, oz], [b1[0] + 0.16, b1[1] + 0.30, b1[2] - 0.22])})
    objects.append({"name": "Bust1_BackCap", "mesh": "hair_silver_cap",
                    "matrix": translate(b1[0] + 0.05, b1[1], b1[2] + 0.03)})
    add_rig_hair("Bust1_FrontBangs", [b1[0] - 0.27, b1[1], b1[2] - 0.02], rot_f, "hair_silver_curtain")

    # ---- BUST 2 (Center, Y=0): Matched-albedo Opaque Hair (left) vs Blended Hair (right) + Near-Opaque Fringe (top) ----
    b2 = [ox + 0.5, oy, oz + 1.75]
    objects.append({"name": "Bust2_Head", "mesh": "head", "matrix": translate(*b2)})
    objects.append({"name": "Bust2_Torso", "mesh": "torso",
                    "matrix": box_matrix([b2[0] - 0.16, b2[1] - 0.30, oz], [b2[0] + 0.16, b2[1] + 0.30, b2[2] - 0.22])})
    objects.append({"name": "Bust2_OpqHalf", "mesh": "hair_opq_cap",
                    "matrix": translate(b2[0] - 0.28, b2[1] + 0.20, b2[2] - 0.02) @ rot_f, "double_sided": True})
    add_rig_hair("Bust2_BlendHalf", [b2[0] - 0.28, b2[1] - 0.20, b2[2] - 0.02], rot_f, "hair_blend_bangs")
    objects.append({"name": "Bust2_FringeCrown", "mesh": "hair_fringe_strip",
                    "matrix": translate(b2[0] - 0.31, b2[1], b2[2] + 0.36) @ rot_f, "double_sided": True})

    # ---- BUST 3 (Right, -Y): Sharp 90-degree side-grazing cyan lamp from -Y across opaque skull + side curtains ----
    b3 = [ox + 0.5, oy - 1.55, oz + 1.75]
    objects.append({"name": "Bust3_Head", "mesh": "head", "matrix": translate(*b3)})
    objects.append({"name": "Bust3_Torso", "mesh": "torso",
                    "matrix": box_matrix([b3[0] - 0.16, b3[1] - 0.30, oz], [b3[0] + 0.16, b3[1] + 0.30, b3[2] - 0.22])})
    # Lit side curtain (-Y) and shadowed far-side curtain (+Y, occluded by opaque skull!)
    add_rig_hair("Bust3_LitSideHair", [b3[0] - 0.05, b3[1] - 0.32, b3[2] - 0.04], rot_f @ rot_y(0.35), "hair_silver_curtain")
    add_rig_hair("Bust3_ShadowSideHair", [b3[0] - 0.05, b3[1] + 0.32, b3[2] - 0.04], rot_f @ rot_y(-0.35), "hair_silver_curtain")

    lights = [
        # Bust 1: strong magenta backlight strictly behind head (+X)
        {"name": "BackHeadLamp", "type": "point",
         "matrix": translate(b1[0] + 0.95, b1[1], b1[2] + 0.05) @ scale(0.16, 0.16, 0.16),
         "color": [1.0, 0.10, 0.75], "intensity": 1.0, "radius": 5.0, "falloff": 0.4},
        {"name": "BackHeadSpot", "type": "spot",
         "matrix": spot_matrix([b1[0] + 1.25, b1[1], b1[2] + 0.10], b1),
         "color": [1.0, 0.10, 0.80], "intensity": 1.0, "radius": 6.0, "falloff": 0.3,
         "fov": 0.85, "focus": 0.0, "ambiance": 0.0},
        # Bust 2: clean neutral front key spotlight illuminating both opaque & blended hair halves equally
        {"name": "SeamFrontKey", "type": "spot",
         "matrix": spot_matrix([b2[0] - 2.0, b2[1], b2[2] + 0.9], b2),
         "color": [1.0, 0.95, 0.88], "intensity": 0.95, "radius": 8.0, "falloff": 0.4,
         "fov": 0.95, "focus": 0.0, "ambiance": 0.05},
        # Bust 3: sharp side-grazing cyan projector from -Y aimed straight through skull toward +Y
        {"name": "SideGrazeSpot", "type": "spot",
         "matrix": spot_matrix([b3[0], b3[1] - 1.5, b3[2] + 0.05], b3),
         "color": [0.10, 0.95, 1.0], "intensity": 1.0, "radius": 6.0, "falloff": 0.3,
         "fov": 0.85, "focus": 0.0, "ambiance": 0.0},
    ]

    rot_q = look_quat(eye, target)
    scene = {
        "name": "alpha_hair_head_leaks",
        "seconds": 1.0,
        "track_hz": 30.0,
        "textures": textures,
        "materials": materials,
        "meshes": meshes,
        "objects": objects,
        "skins": skins,
        "armatures": armatures,
        "lights": lights,
        "sun": SKY_ENV_DIM,
        "camera": {"keys": [{"t": 0.0, "pos": eye, "rot": rot_q, "fov": fov}]},
    }
    path = {
        "format": "slipstream-bench-path",
        "version": 1,
        "keys": [
            {"t": 0.00, "pos": eye, "rot": rot_q, "fov": fov, "segment": "avboit_full",
             "set": {"RenderVKAlphaMBOIT": 3, "RenderVKMBOITHalfRes": 0, "RenderVKBlendSplitFront": 2}},
            {"t": 0.35, "pos": eye, "rot": rot_q, "fov": fov, "segment": "avboit_full", "still": 6},
            {"t": 0.40, "pos": eye, "rot": rot_q, "fov": fov, "segment": "avboit_half",
             "set": {"RenderVKAlphaMBOIT": 3, "RenderVKMBOITHalfRes": 1, "RenderVKBlendSplitFront": 2}},
            {"t": 0.75, "pos": eye, "rot": rot_q, "fov": fov, "segment": "avboit_half", "still": 6},
            {"t": 0.80, "pos": eye, "rot": rot_q, "fov": fov, "segment": "front_full",
             "set": {"RenderVKAlphaMBOIT": 3, "RenderVKMBOITHalfRes": 0, "RenderVKBlendSplitFront": 1}},
            {"t": 1.15, "pos": eye, "rot": rot_q, "fov": fov, "segment": "front_full", "still": 6},
            {"t": 1.20, "pos": eye, "rot": rot_q, "fov": fov, "segment": "sorted_ref",
             "set": {"RenderVKAlphaMBOIT": 0}},
            {"t": 1.55, "pos": eye, "rot": rot_q, "fov": fov, "segment": "sorted_ref", "still": 6},
        ],
    }
    meta = {
        "eye": eye, "target": target, "fov": fov,
        "b1_front_bangs": [[b1[0] - 0.28, b1[1] + 0.14, b1[2] + 0.16], [b1[0] - 0.28, b1[1] - 0.14, b1[2] + 0.16],
                           [b1[0] - 0.28, b1[1] - 0.14, b1[2] - 0.16], [b1[0] - 0.28, b1[1] + 0.14, b1[2] - 0.16]],
        "b2_opq_half": [[b2[0] - 0.28, b2[1] + 0.34, b2[2] + 0.22], [b2[0] - 0.28, b2[1] + 0.05, b2[2] + 0.22],
                        [b2[0] - 0.28, b2[1] + 0.05, b2[2] - 0.22], [b2[0] - 0.28, b2[1] + 0.34, b2[2] - 0.22]],
        "b2_blend_half": [[b2[0] - 0.28, b2[1] - 0.05, b2[2] + 0.22], [b2[0] - 0.28, b2[1] - 0.34, b2[2] + 0.22],
                          [b2[0] - 0.28, b2[1] - 0.34, b2[2] - 0.22], [b2[0] - 0.28, b2[1] - 0.05, b2[2] - 0.22]],
        "b3_shadow_side": [[b3[0] - 0.05, b3[1] + 0.44, b3[2] + 0.20], [b3[0] - 0.05, b3[1] + 0.22, b3[2] + 0.20],
                           [b3[0] - 0.05, b3[1] + 0.22, b3[2] - 0.20], [b3[0] - 0.05, b3[1] + 0.44, b3[2] - 0.20]],
    }
    return scene, path, meta


def build_mega_scene():
    """Single-launch skybox mega-capture stacking all 5 isolated bays 650 m apart vertically (Z = 50..2650 m)."""
    bays = [
        ("edge",       lambda: build_edge_scene([128.0, 128.0, 50.0])),
        ("light_part", lambda: build_light_part_scene([128.0, 128.0, 700.0], enclosed=True)),
        ("hair_head",  lambda: build_hair_head_scene([128.0, 128.0, 1350.0], enclosed=True)),
        ("crowd",      lambda: build_crowd_scene([128.0, 128.0, 2000.0])),
        ("fill",       lambda: build_fill_scene([128.0, 128.0, 2650.0])),
    ]
    textures, tex_seen = [], set()
    materials, meshes, objects, skins, armatures, lights, particles = [], {}, [], [], [], [], []
    all_keys = []
    mega_meta = {"bays": {}}
    t_cursor = 0.0
    for bname, fn in bays:
        sc, pth, meta = fn()
        mega_meta["bays"][bname] = meta
        mat_off = len(materials)
        arm_off = len(armatures)
        skin_off = len(skins)
        # Merge textures (prefix if collision; names are already unique across bays)
        tex_remap = {}
        for t in sc.get("textures", []):
            orig = t["name"]
            nm = f"{bname}_{orig}" if orig in tex_seen else orig
            tex_seen.add(nm)
            tex_remap[orig] = nm
            nt = dict(t)
            nt["name"] = nm
            textures.append(nt)
        for m in sc.get("materials", []):
            nm = dict(m)
            nm["name"] = f"{bname}_{m['name']}"
            if "textures" in m:
                nm["textures"] = {k: tex_remap.get(v, v) for k, v in m["textures"].items()}
            materials.append(nm)
        for mk, faces in sc.get("meshes", {}).items():
            nfaces = []
            for f in faces:
                nf = dict(f)
                nf["material"] = int(f.get("material", 0)) + mat_off
                nfaces.append(nf)
            meshes[f"{bname}_{mk}"] = nfaces
        for a in sc.get("armatures", []):
            na = dict(a)
            na["name"] = f"{bname}_{a['name']}"
            armatures.append(na)
        for sk in sc.get("skins", []):
            nsk = dict(sk)
            nsk["name"] = f"{bname}_{sk['name']}"
            nsk["armature"] = int(sk["armature"]) + arm_off
            skins.append(nsk)
        for o in sc.get("objects", []):
            no = dict(o)
            no["name"] = f"{bname}_{o['name']}"
            no["mesh"] = f"{bname}_{o['mesh']}"
            if no.get("skin") is not None:
                no["skin"] = int(no["skin"]) + skin_off
            if no.get("worn_armature") is not None:
                no["worn_armature"] = int(no["worn_armature"]) + arm_off
            objects.append(no)
        for L in sc.get("lights", []):
            nL = dict(L)
            nL["name"] = f"{bname}_{L['name']}"
            if nL.get("gobo"):
                nL["gobo"] = tex_remap.get(nL["gobo"], nL["gobo"])
            lights.append(nL)
        for pr in sc.get("particles", []):
            np_rec = dict(pr)
            if np_rec.get("texture"):
                np_rec["texture"] = tex_remap.get(np_rec["texture"], np_rec["texture"])
            np_rec["source_id"] = len(particles) + 1
            particles.append(np_rec)
        # Append camera path keys with a 0.30 s teleport settle buffer between bays
        bay_keys = pth["keys"]
        if bay_keys:
            k0 = bay_keys[0]
            # Insert bay-entry settle key (resets mode overrides to defaults before starting bay)
            base_reset = {"RenderVKCrowdAvatarAlpha": 0, "RenderVKMBOITHalfRes": 0,
                          "RenderVKAlphaMBOIT": 3, "RenderVKBlendSplitFront": 2}
            if "set" in k0:
                base_reset.update(k0["set"])
            all_keys.append({
                "t": round(t_cursor, 3), "pos": k0["pos"], "rot": k0["rot"], "fov": k0["fov"],
                "segment": f"{bname}_settle", "set": base_reset,
            })
            t_cursor += 0.30
            t0 = bay_keys[0]["t"]
            for k in bay_keys:
                nk = dict(k)
                nk["t"] = round(t_cursor + (k["t"] - t0), 3)
                nk["segment"] = f"{bname}__{k['segment']}"
                all_keys.append(nk)
            t_cursor = all_keys[-1]["t"] + 0.15

    scene = {
        "name": "alpha_mega_skybox_suite",
        "seconds": max(2.0, round(t_cursor + 0.5, 2)),
        "track_hz": 30.0,
        "textures": textures,
        "materials": materials,
        "meshes": meshes,
        "objects": objects,
        "skins": skins,
        "armatures": armatures,
        "lights": lights,
        "particles": particles,
        "sun": SKY_ENV_FRONT,
        "camera": {"keys": [{"t": 0.0, "pos": all_keys[0]["pos"], "rot": all_keys[0]["rot"], "fov": all_keys[0]["fov"]}]},
    }
    path = {"format": "slipstream-bench-path", "version": 1, "keys": all_keys}
    return scene, path, mega_meta


BUILDERS = {
    "all": build_mega_scene,
    "edge": build_edge_scene,
    "light_part": build_light_part_scene,
    "hair_head": build_hair_head_scene,
    "crowd": build_crowd_scene,
    "fill": build_fill_scene,
}


def read_png_rgb(path):
    with open(path, "rb") as f:
        data = f.read()
    pos, idat, w, h, channels = 8, [], 0, 0, 3
    while pos + 8 <= len(data):
        (length,) = struct.unpack(">I", data[pos:pos + 4])
        kind = data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if kind == b"IHDR":
            w, h, _, ctype, _, _, _ = struct.unpack(">IIBBBBB", body)
            channels = {0: 1, 2: 3, 6: 4}[ctype]
        elif kind == b"IDAT":
            idat.append(body)
        elif kind == b"IEND":
            break
    raw = zlib.decompress(b"".join(idat))
    stride = w * channels
    out = np.zeros((h, w, 3), dtype=np.uint8)
    prev = bytearray(stride)
    p = 0
    for y in range(h):
        ft = raw[p]
        line = bytearray(raw[p + 1:p + 1 + stride])
        p += 1 + stride
        if ft == 1:
            for x in range(channels, stride):
                line[x] = (line[x] + line[x - channels]) & 255
        elif ft == 2:
            for x in range(stride):
                line[x] = (line[x] + prev[x]) & 255
        elif ft == 3:
            for x in range(stride):
                a = line[x - channels] if x >= channels else 0
                line[x] = (line[x] + ((a + prev[x]) >> 1)) & 255
        elif ft == 4:
            for x in range(stride):
                a = line[x - channels] if x >= channels else 0
                b = prev[x]
                c = prev[x - channels] if x >= channels else 0
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[x] = (line[x] + pr) & 255
        row = np.frombuffer(line, dtype=np.uint8).reshape(w, channels)
        if channels == 1:
            out[y, :, 0] = out[y, :, 1] = out[y, :, 2] = row[:, 0]
        else:
            out[y] = row[:, :3]
        prev = line
    return out


def diff_arrays(a, b):
    if a.shape != b.shape:
        return {"err": f"shape mismatch {a.shape} vs {b.shape}"}
    d = np.abs(a.astype(np.int32) - b.astype(np.int32))
    mx_c = d.max(axis=2)
    mse = float(np.mean(d * d))
    psnr = 99.0 if mse == 0.0 else 10.0 * math.log10(255.0 * 255.0 / mse)
    return {
        "mean": round(float(np.mean(mx_c)), 3),
        "p99": int(np.percentile(mx_c, 99)),
        "max": int(np.max(mx_c)),
        "gt5_pct": round(100.0 * float(np.mean(mx_c > 5)), 3),
        "psnr": round(psnr, 2),
    }


def launch_viewer(viewer, args, home_dir):
    env = os.environ.copy()
    env["SLIPSTREAM_HOME"] = home_dir
    if platform.system() == "Windows":
        ps = (
            "$a = ConvertFrom-Json $env:MOCHI_ARGS_JSON; "
            "$p = Start-Process -FilePath $a[0] -ArgumentList $a[1..($a.Length-1)] -Wait -PassThru; "
            "exit $p.ExitCode"
        )
        env["MOCHI_ARGS_JSON"] = json.dumps([viewer] + args)
        r = subprocess.run(["pwsh", "-NoProfile", "-Command", ps], env=env)
        return r.returncode
    r = subprocess.run([viewer] + args, env=env)
    return r.returncode


def extract_perf(report_path):
    with open(report_path, "r", encoding="utf-8") as f:
        r = json.load(f)
    ov = r.get("overall", {})
    passes = ov.get("passes", {})
    alpha_passes = {k: round(passes[k]["avg"], 3) for k in ALPHA_PASS_KEYS if k in passes and passes[k].get("n")}
    return {
        "ok": r.get("ok"),
        "unfocused_frames": ov.get("unfocused_frames", 0),
        "frame_p50": round(ov.get("frame_ms", {}).get("p50", 0.0), 3),
        "frame_p95": round(ov.get("frame_ms", {}).get("p95", 0.0), 3),
        "gpu_avg": round(ov.get("gpu_ms", {}).get("avg", 0.0), 3),
        "gpu_p95": round(ov.get("gpu_ms", {}).get("p95", 0.0), 3),
        "vram_peak_mb": r.get("vram", {}).get("usage_mb_peak", 0),
        "alpha_sum_ms": round(sum(alpha_passes.values()), 3),
        "alpha_passes": alpha_passes,
    }


def extract_segment_perf(jr):
    out = {}
    for seg in jr.get("segments", []):
        name = seg.get("name", "")
        if not name:
            continue
        passes = seg.get("passes", {})
        ap = {k: round(passes[k]["avg"], 3) for k in ALPHA_PASS_KEYS if k in passes and passes[k].get("n")}
        out[name] = {
            "frame_p50": round(seg.get("frame_ms", {}).get("p50", 0.0), 3),
            "gpu_avg": round(seg.get("gpu_ms", {}).get("avg", 0.0), 3),
            "gpu_p95": round(seg.get("gpu_ms", {}).get("p95", 0.0), 3),
            "alpha_sum_ms": round(sum(ap.values()), 3),
            "alpha_passes": ap,
        }
    return out


def cmd_make(out_dir, scenes):
    os.makedirs(out_dir, exist_ok=True)
    for sc in scenes:
        scene, path, meta = BUILDERS[sc]()
        cap_dir = os.path.join(out_dir, f"cap_{sc}")
        core.write_capture(scene, cap_dir, overwrite=True, log=lambda m: None)
        with open(os.path.join(out_dir, f"path_{sc}.json"), "w", encoding="utf-8") as f:
            json.dump(path, f, indent=2)
        with open(os.path.join(out_dir, f"meta_{sc}.json"), "w", encoding="utf-8") as f:
            json.dump(meta, f, indent=2)
        print(f"wrote synthetic capture: {cap_dir}")


def cmd_run(viewer, out_dir, scenes, profiles, loops):
    cmd_make(out_dir, scenes)
    home_dir = os.path.join(out_dir, "home")
    os.makedirs(home_dir, exist_ok=True)

    summary = {"viewer": viewer, "profiles": {}, "assertions": []}

    def record_assert(label, passed, detail):
        summary["assertions"].append({"label": label, "pass": bool(passed), "detail": detail})
        tag = "PASS" if passed else "FAIL"
        print(f"  [{tag}] {label}: {detail}")

    for prof in profiles:
        pset = load_profile_settings(prof)
        prof_flags = []
        for k, v in sorted(pset.items()):
            prof_flags += ["--set", k, str(v)]
        prof_out = {}
        for sc in scenes:
            cap_dir = os.path.join(out_dir, f"cap_{sc}")
            path_file = os.path.join(out_dir, f"path_{sc}.json")
            meta_file = os.path.join(out_dir, f"meta_{sc}.json")
            with open(meta_file, "r", encoding="utf-8") as f:
                meta = json.load(f)

            still_rep = os.path.join(out_dir, f"still_{prof}_{sc}.json")
            rc = launch_viewer(viewer, [
                "--bench", cap_dir, "--bench-path", path_file, "--bench-loops", "1", "--bench-report", still_rep,
            ] + prof_flags, home_dir)
            sc_out = {"still_rc": rc, "checks": {}, "perf": {}}
            record_assert(f"{prof}/{sc}/still_exit", rc == 0 and os.path.exists(still_rep), f"rc={rc}")
            if rc == 0 and os.path.exists(still_rep):
                with open(still_rep, "r", encoding="utf-8") as f:
                    jr = json.load(f)
                segs = {x.get("segment"): x.get("mean_image") for x in jr.get("noise", []) if x.get("mean_image")}
                sc_out["stills"] = segs
                sc_out["segment_perf"] = extract_segment_perf(jr)
                sc_out["unfocused_frames"] = jr.get("overall", {}).get("unfocused_frames", 0)
                sc_out["vram_peak_mb"] = jr.get("vram", {}).get("usage_mb_peak", 0)
                record_assert(f"{prof}/{sc}/focused", sc_out["unfocused_frames"] == 0,
                              f"unfoc={sc_out['unfocused_frames']} vram={sc_out['vram_peak_mb']}MB")

                # Support both single-bay runs and mega-capture ("all") prefixed segments (f"{bay}__{seg}")
                bay_list = list(meta["bays"].items()) if sc == "all" else [(sc, meta)]
                for bay_name, bay_meta in bay_list:
                    pref = f"{bay_name}__" if sc == "all" else ""
                    bsegs = {k[len(pref):]: v for k, v in segs.items() if k.startswith(pref)} if pref else segs
                    bchk = sc_out["checks"].setdefault(bay_name, {}) if sc == "all" else sc_out["checks"]
                    if bay_name == "edge" and all(k in bsegs for k in ("mode0", "mode1", "mode2")):
                        im0, im1, im2 = read_png_rgb(bsegs["mode0"]), read_png_rgb(bsegs["mode1"]), read_png_rgb(bsegs["mode2"])
                        h, w, _ = im0.shape
                        r_hero = project_rect(bay_meta["eye"], bay_meta["target"], bay_meta["fov"],
                                              bay_meta["tiles"]["12_own_avatar_hero"]["corners"], w, h)
                        if r_hero:
                            x0, y0, x1, y1 = r_hero
                            d01 = diff_arrays(im0[y0:y1, x0:x1], im1[y0:y1, x0:x1])
                            d02 = diff_arrays(im0[y0:y1, x0:x1], im2[y0:y1, x0:x1])
                            bchk["hero_m0_vs_m1"] = d01
                            bchk["hero_m0_vs_m2"] = d02
                            record_assert(f"{prof}/edge/self_hero_protected", d01["mean"] < 2.5 and d02["mean"] < 2.5,
                                          f"m0->m1={d01['mean']}, m0->m2={d02['mean']}")
                        r_glow = project_rect(bay_meta["eye"], bay_meta["target"], bay_meta["fov"],
                                              bay_meta["tiles"]["08_glow_zero_alpha"]["corners"], w, h)
                        if r_glow:
                            x0, y0, x1, y1 = r_glow
                            mx_b = int(np.max(im0[y0:y1, x0:x1, 2]))
                            bchk["glow_tile_max_cyan"] = mx_b
                            record_assert(f"{prof}/edge/zero_alpha_glow_visible", mx_b >= 150, f"max_cyan={mx_b}")
                        r_cut = project_rect(bay_meta["eye"], bay_meta["target"], bay_meta["fov"],
                                             bay_meta["tiles"]["07_hidden_body_alphacut"]["corners"], w, h)
                        if r_cut:
                            x0, y0, x1, y1 = r_cut
                            crop = im0[y0:y1, x0:x1].astype(np.float32)
                            # Hidden cut material is bright red (1.0, 0.12, 0.12); sky ambient gives negative R-B, only positive R-B means leak
                            red_excess = float(np.mean(crop[:, :, 0] - crop[:, :, 2]))
                            bchk["hidden_cut_red_excess"] = round(red_excess, 2)
                            record_assert(f"{prof}/edge/hidden_alphacut_invisible", red_excess < 12.0,
                                          f"red_minus_blue={red_excess:.2f}")
                    elif bay_name == "light_part" and all(k in bsegs for k in ("avboit_full", "sorted_ref")):
                        ia, isr = read_png_rgb(bsegs["avboit_full"]), read_png_rgb(bsegs["sorted_ref"])
                        h, w, _ = ia.shape
                        bchk["avboit_vs_sorted"] = diff_arrays(ia, isr)
                        r_seal = project_rect(bay_meta["eye"], bay_meta["target"], bay_meta["fov"], bay_meta["sealed_glass_corners"], w, h)
                        if r_seal:
                            x0, y0, x1, y1 = r_seal
                            crop = ia[y0:y1, x0:x1].astype(np.float32)
                            red_leak = float(np.mean(crop[:, :, 0] - crop[:, :, 1]))
                            mean_l = float(np.mean(crop))
                            bchk["sealed_glass_luma"] = round(mean_l, 2)
                            bchk["sealed_glass_red_leak"] = round(red_leak, 2)
                            record_assert(f"{prof}/light_part/sealed_glass_no_red_leak", red_leak < 10.0,
                                          f"mean_luma={mean_l:.1f}, red_minus_green={red_leak:.2f}")
                        r_part = project_rect(bay_meta["eye"], bay_meta["target"], bay_meta["fov"], bay_meta["right_part_corners"], w, h)
                        if r_part:
                            x0, y0, x1, y1 = r_part
                            mx_p = int(np.max(ia[y0:y1, x0:x1]))
                            bchk["particles_max_luma"] = mx_p
                            record_assert(f"{prof}/light_part/particles_rendered", mx_p >= 120, f"max_rgb={mx_p}")
                    elif bay_name == "hair_head" and all(k in bsegs for k in ("avboit_full", "sorted_ref")):
                        ia, isr = read_png_rgb(bsegs["avboit_full"]), read_png_rgb(bsegs["sorted_ref"])
                        h, w, _ = ia.shape
                        bchk["avboit_vs_sorted"] = diff_arrays(ia, isr)
                        r_b1 = project_rect(bay_meta["eye"], bay_meta["target"], bay_meta["fov"], bay_meta["b1_front_bangs"], w, h)
                        if r_b1:
                            x0, y0, x1, y1 = r_b1
                            crop = ia[y0:y1, x0:x1].astype(np.float32)
                            mag_leak = float(np.mean(0.5 * (crop[:, :, 0] + crop[:, :, 2]) - crop[:, :, 1]))
                            bchk["b1_rear_magenta_leak"] = round(mag_leak, 2)
                            record_assert(f"{prof}/hair_head/no_rear_head_leak", mag_leak < 18.0,
                                          f"magenta_minus_green={mag_leak:.2f}")
                        r_o = project_rect(bay_meta["eye"], bay_meta["target"], bay_meta["fov"], bay_meta["b2_opq_half"], w, h)
                        r_b = project_rect(bay_meta["eye"], bay_meta["target"], bay_meta["fov"], bay_meta["b2_blend_half"], w, h)
                        if r_o and r_b:
                            lo = float(np.mean(ia[r_o[1]:r_o[3], r_o[0]:r_o[2]]))
                            lb = float(np.mean(ia[r_b[1]:r_b[3], r_b[0]:r_b[2]]))
                            bchk["b2_opaque_luma"] = round(lo, 2)
                            bchk["b2_blend_luma"] = round(lb, 2)
                            bchk["b2_seam_luma_delta"] = round(lb - lo, 2)
                        r_b3 = project_rect(bay_meta["eye"], bay_meta["target"], bay_meta["fov"], bay_meta["b3_shadow_side"], w, h)
                        if r_b3:
                            x0, y0, x1, y1 = r_b3
                            crop = ia[y0:y1, x0:x1].astype(np.float32)
                            cyan_leak = float(np.mean(0.5 * (crop[:, :, 1] + crop[:, :, 2]) - crop[:, :, 0]))
                            bchk["b3_side_cyan_leak"] = round(cyan_leak, 2)
                            record_assert(f"{prof}/hair_head/no_side_grazing_leak", cyan_leak < 22.0,
                                          f"cyan_minus_red={cyan_leak:.2f}")
                    elif bay_name == "crowd" and all(k in bsegs for k in ("wide_m0", "wide_m1", "wide_m2", "zoom_m0", "zoom_m1")):
                        w0, w1, w2 = read_png_rgb(bsegs["wide_m0"]), read_png_rgb(bsegs["wide_m1"]), read_png_rgb(bsegs["wide_m2"])
                        z0, z1 = read_png_rgb(bsegs["zoom_m0"]), read_png_rgb(bsegs["zoom_m1"])
                        h, w, _ = w0.shape
                        rs = project_rect(bay_meta["eye"], bay_meta["wide_target"], bay_meta["wide_fov"], bay_meta["self_corners"], w, h)
                        rn = project_rect(bay_meta["eye"], bay_meta["wide_target"], bay_meta["wide_fov"], bay_meta["near_corners"], w, h)
                        if rs:
                            x0, y0, x1, y1 = rs
                            ds1 = diff_arrays(w0[y0:y1, x0:x1], w1[y0:y1, x0:x1])
                            ds2 = diff_arrays(w0[y0:y1, x0:x1], w2[y0:y1, x0:x1])
                            bchk["self_wide_m0_vs_m1"] = ds1
                            bchk["self_wide_m0_vs_m2"] = ds2
                            record_assert(f"{prof}/crowd/self_protected", ds1["mean"] < 3.0 and ds2["mean"] < 3.5,
                                          f"m0->m1={ds1['mean']}, m0->m2={ds2['mean']}")
                        if rn:
                            x0, y0, x1, y1 = rn
                            dn1 = diff_arrays(w0[y0:y1, x0:x1], w1[y0:y1, x0:x1])
                            bchk["near_wide_m0_vs_m1"] = dn1
                            record_assert(f"{prof}/crowd/near_other_protected_m1", dn1["mean"] < 3.5,
                                          f"m0->m1={dn1['mean']}")
                        dz = diff_arrays(z0, z1)
                        bchk["zoom_focus_promo_m0_vs_m1"] = dz
                        record_assert(f"{prof}/crowd/zoom_focus_promotion", dz["mean"] < 2.5,
                                      f"zoom m0->m1 mean={dz['mean']}, psnr={dz['psnr']}")

            if loops > 0 and sc in ("crowd", "fill", "light_part"):
                if sc == "crowd":
                    modes = [("m0", "RenderVKCrowdAvatarAlpha", "0"),
                             ("m1", "RenderVKCrowdAvatarAlpha", "1"),
                             ("m2", "RenderVKCrowdAvatarAlpha", "2")]
                elif sc == "fill":
                    modes = [("full", "RenderVKMBOITHalfRes", "0"),
                             ("half", "RenderVKMBOITHalfRes", "1")]
                else:
                    modes = [("avboit", "RenderVKAlphaMBOIT", "3")]
                for mtag, skey, sval in modes:
                    prep = os.path.join(out_dir, f"perf_{prof}_{sc}_{mtag}.json")
                    prc = launch_viewer(viewer, [
                        "--bench", cap_dir, "--bench-loops", str(loops), "--bench-report", prep,
                    ] + prof_flags + ["--set", skey, sval], home_dir)
                    if prc == 0 and os.path.exists(prep):
                        pm = extract_perf(prep)
                        sc_out["perf"][mtag] = pm
                        record_assert(f"{prof}/{sc}/{mtag}_perf_valid",
                                      pm["ok"] and pm["unfocused_frames"] == 0,
                                      f"unfoc={pm['unfocused_frames']} gpu={pm['gpu_avg']}ms alpha={pm['alpha_sum_ms']}ms")
                    else:
                        sc_out["perf"][mtag] = {"rc": prc}
                        record_assert(f"{prof}/{sc}/{mtag}_perf_valid", False, f"rc={prc}")

            prof_out[sc] = sc_out
        summary["profiles"][prof] = prof_out

    n_pass = sum(1 for a in summary["assertions"] if a["pass"])
    n_tot = len(summary["assertions"])
    print(f"\n=== SYNTHETIC SUITE SUMMARY: {n_pass}/{n_tot} assertions passed ===")
    with open(os.path.join(out_dir, "summary.json"), "w", encoding="utf-8") as f:
        json.dump(summary, f, indent=2)


def cmd_compare(dir_a, dir_b):
    with open(os.path.join(dir_a, "summary.json"), "r", encoding="utf-8") as f:
        sa = json.load(f)
    with open(os.path.join(dir_b, "summary.json"), "r", encoding="utf-8") as f:
        sb = json.load(f)
    for prof in sorted(set(sa.get("profiles", {})) & set(sb.get("profiles", {}))):
        pa_map, pb_map = sa["profiles"][prof], sb["profiles"][prof]
        for sc in sorted(set(pa_map) & set(pb_map)):
            print(f"\n=== COMPARE {prof} / {sc} ===")
            st_a = pa_map[sc].get("stills", {})
            st_b = pb_map[sc].get("stills", {})
            for seg in sorted(set(st_a) & set(st_b)):
                if os.path.exists(st_a[seg]) and os.path.exists(st_b[seg]):
                    print(f"  still {seg}: {diff_arrays(read_png_rgb(st_a[seg]), read_png_rgb(st_b[seg]))}")
            pa = pa_map[sc].get("perf", {})
            pb = pb_map[sc].get("perf", {})
            for m in sorted(set(pa) & set(pb)):
                a, b = pa[m], pb[m]
                if "gpu_avg" in a and "gpu_avg" in b:
                    print(f"  perf {m}: gpu_avg {a['gpu_avg']} -> {b['gpu_avg']} ({b['gpu_avg']-a['gpu_avg']:+.3f} ms) | "
                          f"alpha {a['alpha_sum_ms']} -> {b['alpha_sum_ms']} ({b['alpha_sum_ms']-a['alpha_sum_ms']:+.3f} ms)")


def main():
    ap = argparse.ArgumentParser(description="Deterministic synthetic alpha/lighting/particle benchmark suite.")
    sub = ap.add_subparsers(dest="cmd", required=True)
    p_mk = sub.add_parser("make")
    p_mk.add_argument("--out", required=True)
    p_mk.add_argument("--scenes", default="all")
    p_rn = sub.add_parser("run")
    p_rn.add_argument("--viewer", required=True)
    p_rn.add_argument("--out", required=True)
    p_rn.add_argument("--scenes", default="all")
    p_rn.add_argument("--profiles", default="raster,high_rt,ultra")
    p_rn.add_argument("--extra-perf-loops", dest="loops", type=int, default=0)
    p_cp = sub.add_parser("compare")
    p_cp.add_argument("dir_a")
    p_cp.add_argument("dir_b")
    args = ap.parse_args()
    if args.cmd == "make":
        cmd_make(args.out, [s for s in args.scenes.split(",") if s])
    elif args.cmd == "run":
        cmd_run(args.viewer, args.out, [s for s in args.scenes.split(",") if s],
                [p for p in args.profiles.split(",") if p], args.loops)
    elif args.cmd == "compare":
        cmd_compare(args.dir_a, args.dir_b)


if __name__ == "__main__":
    main()
