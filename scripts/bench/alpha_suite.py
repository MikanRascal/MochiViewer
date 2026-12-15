#!/usr/bin/env python3
"""Deterministic synthetic rendering benchmark and visual edge-case suite for Mochi Viewer.

Builds static Format-v2 captures (fixed exposure, BenchFreezeStills=1) using
scripts/bench/sl_capture_core.py and cycles through shipping render profiles
(raster, high_rt, ultra) parsed directly from indra/newview/app_settings/graphic/*.xml:

  1. edge           (16-tile 4x4 SL UGC alpha/material matrix, front-lit):
                    feathered legacy matte hair, legacy specular-sheen hair (glareAvatarMask),
                    PBR rough hair with normal map, smooth PBR glass over hair, 16 stacked panes,
                    untextured opaque-always blend, hidden tint.a=0 legacy-spec body alpha-cut,
                    zero-alpha glowing cyan halo, clear legacy specular-glint glass, worn-rigid
                    over rigged hair, alpha-mask vs alpha-blend lace, FLAG_SELF hero avatar,
                    near-opaque 0.99 core + soft fringe seam, fullbright neon alpha in shadow,
                    single-sided vs double-sided cull parity, and glossy PBR mirror + glass.
  2. light_part     (Opaque + blended alpha lighting/shadow interaction, sealed-wall leak test,
                    12-light cluster strip, alpha-mask projector shadow, and ALL SL particle types:
                    lit alpha smoke, emissive additive glowing sparks, velocity streaks, mitered
                    ribbon trail, target-linear beam piercing opaque + glass, custom multiply blend
                    pair, and dense volumetric particle-fog emitter). Compares AVBOIT FullRes,
                    AVBOIT HalfRes, Sorted reference (MBOIT=0), and Full Front-Split.
  3. crowd          (Front-lit 50-avatar rigged crowd: 1 FLAG_SELF + 1 close focused other +
                    48 background rigged avatars with dense hair, hidden tint.a=0 body cuts,
                    glasses, and worn-rigid lace). Tests modes 0/1/2 + FlyCam zoom promotion.
  4. fill           (24 low-triangle stepped full-screen translucent layers over colorful checker
                    isolating pure pixel-fill / ROP cost for FullRes vs HalfRes AVBOIT).
  5. hair_head      (3 curved-skull avatar busts testing back-of-head backlight leak through opaque
                    skull onto front hair bangs, matched-albedo opaque vs blended hair patchwork seam,
                    and sharp 90-degree side-grazing light leak).
  6. shadow_contact (Close-up portrait bust under raking sun with opaque bangs and side locks
                    testing Raster screen-space contact shadow stippling at q1/q3).
  7. proj_fixture   (Two isolated dark booths with identical wide-FOV spotlights: left spotlight
                    mounted inside an 8-sided cylindrical lamp-can bezel protruding past
                    shadow_near plus a distant opaque shadow bar; right spotlight unhoused as
                    reference. Verifies Raster own-fixture shadow exclusion removes magnified
                    polygonal bezel cutouts while keeping real distant caster shadows intact).
  8. rig_crowd      (Standalone stress bay via --scenes rig_crowd: 48 animated 6-bone rigged
                    avatars, ~1.21M verts, 50% idle / 50% 30 Hz posed, 480 hidden tint.a=0
                    alpha-cut faces, and 12 local lights).
  9. rt_noise       (Standalone temporal noise bay via --scenes rt_noise, BenchFreezeStills=0,
                    still=32: closed dark multi-light indoor room with glossy/rough dark floor,
                    glass wall + lit hallway, rough metallic wall, shadowed GI alcove, curved
                    normal-mapped bust, and 18 partially occluded point/projector lights;
                    measures whole-frame PSNR dB and temporal variance across RT denoiser frames).
 10. avatar_on_light (Rigged avatar standing on a large 3x3 m floor point light + rigged avatar in
                    a spotlight beam; verifies Raster point-light cube shadows and spot parity).
 11. gfx_upgrade    (Isolated GTAO vs CORTAO AO bay + Glossy SSR roughness ramp 0.24 / 0.42 across
                    4 clean segments: gtao_ssr0, cortao_ssr0, cortao_ssr1, cortao_ssr2).
 12. water_optical  (Sloped sandy shoreline + shallow checkered seabed + pier pilings + backlit
                    waves at z=20 m; compares RenderVKWaterOpticalFX 0 vs 1).
 13. rain_fx        (Twilight courtyard with warm/cyan local lights, spotlight cone, wet floor,
                    and sheltered porch overhang; live precipitation comparing RenderVKWeatherRainFX
                    0, 1, and 2).

Scene group aliases:
  all  = single-launch 11-bay Z-stacked mega-capture (edge..proj_fixture + avatar_on_light +
         gfx_upgrade + water_optical + rain_fx), toggling settings live via --bench-path "set"
  gfx  = standalone 4-bay graphics upgrade subset (avatar_on_light,gfx_upgrade,water_optical,rain_fx)

Usage:
  python scripts/bench/alpha_suite.py make --out <OUT_DIR>
  python scripts/bench/alpha_suite.py run --viewer <EXE> --out <OUT_DIR> [--scenes all|gfx|edge,...] [--profiles raster,high_rt,ultra] [--extra-perf-loops 0]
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
    "RenderVKProjShadowMax", "RenderVKPointShadowMaps", "RenderVKPointShadowMapMax",
    "RenderVKWeatherRainFX", "RenderVKSSRQuality", "RenderVKWaterOpticalFX",
    "RenderVKShadowResolution", "SlipstreamRenderShadowFilterQuality",
    "RenderVKTranslucentShadows", "RenderDeferredSSAO", "RenderScreenSpaceReflections",
    "RenderVKSkinSSS", "RenderVKRTShadowMaskScale", "RenderVKGI",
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

CORE_PASS_KEYS = [
    "c_skin_pal", "c_preskin", "g_pre_rigged", "g_pre_static",
    "c_shadows", "c_projshadow", "c_cull", "c_vis_shade",
    "c_rig_copy@async", "c_blas_refit@async",
    "g_ao_depthmip@async", "g_gtao_half@async", "g_cortao_half@async",
    "g_ao_temporal@async", "g_ao_blur@async",
    "q_defer_light@async", "c_defer_shadow_cls@async", "c_defer_local@async",
    "c_defer_base@async", "c_defer_refl@async",
    "c_water_cull", "g_p2_water", "c_weather_occl", "g_weather_gbuf",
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


def make_open_cylinder_face(material=0, radius=0.11, length=0.58, slices=8, back_cap=True):
    """Coarse polygonal cylindrical lamp-can hood along local Z (open at -Z front bezel)."""
    pos, nrm, uvs, tan, idx = [], [], [], [], []
    hz = 0.5 * length
    for j in range(slices + 1):
        u = j / float(slices)
        th = u * math.tau
        ct, st = math.cos(th), math.sin(th)
        for iv, z in enumerate((-hz, hz)):
            pos.append([radius * ct, radius * st, z])
            nrm.append([ct, st, 0.0])
            uvs.append([u, float(iv)])
            tan.append([-st, ct, 0.0, 1.0])
    for j in range(slices):
        a = j * 2
        b = a + 1
        c = a + 2
        d = a + 3
        idx += [a, c, b, b, c, d]
    if back_cap:
        ctr = len(pos)
        pos.append([0.0, 0.0, hz])
        nrm.append([0.0, 0.0, 1.0])
        uvs.append([0.5, 0.5])
        tan.append([1.0, 0.0, 0.0, 1.0])
        ring0 = len(pos)
        for j in range(slices + 1):
            th = (j / float(slices)) * math.tau
            ct, st = math.cos(th), math.sin(th)
            pos.append([radius * ct, radius * st, hz])
            nrm.append([0.0, 0.0, 1.0])
            uvs.append([0.5 + 0.5 * ct, 0.5 + 0.5 * st])
            tan.append([1.0, 0.0, 0.0, 1.0])
        for j in range(slices):
            idx += [ctr, ring0 + j, ring0 + j + 1]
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
        {"name": "lace_mask", "base_color": [1.0, 0.85, 0.15, 1.0], "roughness": 0.65, "alpha_mode": "MASK",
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
        "lace_mask": [make_grid_quad(13, 1, 1, True, 0.46, 0.85)],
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
            # Left quad is RIGGED alpha-mask (mVisRigPipe[2..3]) with vivid gold albedo so any
            # VisBuf + Occl2 stream-0 gl_DrawID/gl_InstanceIndex mismatch immediately falls back to
            # wrong neutral static world materials and trips edge/rigged_mask_visbuf_occl2.
            _, si = add_arm_skin(f"{tname}_mask", [tx, ty + 0.26, tz])
            objects.append({"name": f"{tname}_mask", "mesh": "lace_mask",
                            "matrix": np.eye(4), "skin": si, "double_sided": True})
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
        "pfog_dome_corners": [
            [ox + 3.2, oy - 2.8, oz + 1.4], [ox + 3.2, oy - 4.4, oz + 1.4],
            [ox + 3.2, oy - 4.4, oz + 0.3], [ox + 3.2, oy - 2.8, oz + 0.3],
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


def make_rigged_cylinder_face(material=0, radius=0.14, height=1.50, stacks=24, slices=24,
                              z_center=0.0, bone_z_lo=-0.75, bone_z_hi=0.75, n_bones=6):
    """High-poly multi-bone rigged cylinder/limb mesh with smooth 2-to-4 bone LBS weights."""
    pos, nrm, uvs, tan, idx, jnts, wts = [], [], [], [], [], [], []
    for i in range(stacks + 1):
        v = i / float(stacks)
        z = z_center + (v - 0.5) * height
        # Smooth multi-bone weight distribution across bones 0..(n_bones-1)
        u_b = np.clip((z - bone_z_lo) / max(bone_z_hi - bone_z_lo, 1e-4), 0.0, 1.0) * (n_bones - 1)
        b0 = int(math.floor(u_b))
        b1 = min(n_bones - 1, b0 + 1)
        b2 = max(0, b0 - 1)
        b3 = min(n_bones - 1, b1 + 1)
        f = u_b - b0
        w0 = (1.0 - f) * 0.72
        w1 = f * 0.72
        w2 = 0.14
        w3 = 0.14
        ws = w0 + w1 + w2 + w3
        w_vec = [w0 / ws, w1 / ws, w2 / ws, w3 / ws]
        j_vec = [b0, b1, b2, b3]
        for j in range(slices + 1):
            u = j / float(slices)
            theta = u * math.tau
            ct, st = math.cos(theta), math.sin(theta)
            pos.append([ct * radius, st * radius, z])
            nrm.append([ct, st, 0.0])
            uvs.append([u, v])
            tan.append([-st, ct, 0.0, 1.0])
            jnts.append(j_vec)
            wts.append(w_vec)
    for i in range(stacks):
        for j in range(slices):
            a = i * (slices + 1) + j
            b = a + 1
            c = a + (slices + 1)
            d = c + 1
            idx += [a, b, d, a, d, c]
    return {
        "material": material, "positions": pos, "normals": nrm, "uvs": uvs,
        "tangents": tan, "indices": idx, "joints": jnts, "weights": wts,
    }


def make_animated_armature(name, base_mat, n_bones=6, n_samples=30, phase=0.0):
    """6-bone animated armature with 30 Hz breathing/sway motion so preskin + motion vectors run live."""
    base = np.asarray(base_mat, dtype=float)
    track = []
    for s in range(n_samples):
        ang = (s / float(n_samples)) * math.tau + phase
        mats = np.zeros((n_bones, 4, 4), dtype=float)
        cur = base.copy()
        for b in range(n_bones):
            sway = 0.06 * math.sin(ang + b * 0.45)
            twist = 0.04 * math.cos(ang * 2.0 + b * 0.30)
            cur = cur @ rot_y(sway * 0.25) @ rot_z(twist * 0.25)
            mats[b] = cur
        track.append(mats)
    return {"name": name, "joint_count": n_bones, "track": track}


def make_multi_bone_skin(name, armature_idx, n_bones=6):
    I = np.eye(4, dtype=float)
    return {
        "name": name, "armature": armature_idx,
        "joint_nums": list(range(n_bones)),
        "inv_bind": [I] * n_bones,
        "bind_shape": I,
    }


def build_shadow_contact_scene(origin=None):
    """Scene 6: Close-up portrait bust reproducing raster contact-shadow stippling under bangs, nose, collar, and fingers."""
    ox, oy, oz = ORIGIN if origin is None else np.asarray(origin, dtype=float)
    head_c = [ox + 0.35, oy, oz + 1.55]
    eye = [ox - 0.50, oy, oz + 1.52]
    target = [ox + 0.35, oy, oz + 1.44]
    fov = 0.62

    materials = [
        {"name": "studio_bg", "base_color": [0.14, 0.17, 0.19, 1.0], "roughness": 0.90, "alpha_mode": "OPAQUE"},
        {"name": "skin_smooth", "base_color": [0.88, 0.77, 0.72, 1.0], "roughness": 0.58, "alpha_mode": "OPAQUE"},
        {"name": "hair_bangs_opq", "base_color": [0.82, 0.81, 0.80, 1.0], "roughness": 0.62, "alpha_mode": "OPAQUE",
         "double_sided": True},
        {"name": "collar_band", "base_color": [0.76, 0.78, 0.80, 1.0], "roughness": 0.55, "alpha_mode": "OPAQUE"},
        {"name": "hoodie_white", "base_color": [0.90, 0.90, 0.92, 1.0], "roughness": 0.78, "alpha_mode": "OPAQUE"},
    ]
    meshes = {
        "wall": [make_cube_face(0)],
        "head": [make_sphere_face(1, radius=0.145, stacks=24, slices=32)],
        "neck": [make_sphere_face(1, radius=0.068, stacks=14, slices=20)],
        "chest": [make_sphere_face(1, radius=0.22, stacks=20, slices=28)],
        "nose": [make_sphere_face(1, radius=0.022, stacks=12, slices=16)],
        "bang_strand": [make_sphere_face(2, radius=0.022, stacks=10, slices=12)],
        "collar": [make_sphere_face(3, radius=0.082, stacks=12, slices=20)],
        "hoodie": [make_cube_face(4)],
        "finger": [make_sphere_face(1, radius=0.011, stacks=10, slices=12)],
    }

    objects = [
        {"name": "BgWall", "mesh": "wall", "matrix": box_matrix([ox + 1.2, oy - 3.0, oz], [ox + 1.4, oy + 3.0, oz + 3.2])},
        {"name": "Floor", "mesh": "wall", "matrix": box_matrix([ox - 2.0, oy - 3.0, oz - 0.1], [ox + 2.0, oy + 3.0, oz])},
        # Curved head, nose, neck, upper chest, white hoodie
        {"name": "Head", "mesh": "head", "matrix": translate(*head_c) @ scale(0.95, 0.88, 1.12)},
        {"name": "Nose", "mesh": "nose", "matrix": translate(head_c[0] - 0.135, head_c[1], head_c[2] - 0.015) @ scale(1.25, 0.75, 1.15)},
        {"name": "Neck", "mesh": "neck", "matrix": translate(head_c[0] + 0.01, head_c[1], head_c[2] - 0.17) @ scale(0.95, 0.95, 1.55)},
        {"name": "Chest", "mesh": "chest", "matrix": translate(head_c[0] + 0.03, head_c[1], head_c[2] - 0.34) @ scale(0.85, 1.25, 0.95)},
        {"name": "Collar", "mesh": "collar", "matrix": translate(head_c[0] + 0.005, head_c[1], head_c[2] - 0.185) @ scale(1.02, 1.02, 0.34)},
        {"name": "Hoodie", "mesh": "hoodie", "matrix": box_matrix([head_c[0] - 0.15, head_c[1] - 0.28, oz], [head_c[0] + 0.15, head_c[1] + 0.28, head_c[2] - 0.30])},
    ]
    # 11 overhanging bang strands floating ~2.2-3.5 cm in front of forehead/cheeks
    for k in range(11):
        u = (k / 10.0) - 0.5
        ang = u * 1.15
        bx = head_c[0] - 0.158 * math.cos(ang) - 0.018
        by = head_c[1] + 0.138 * math.sin(ang)
        bz = head_c[2] + 0.085 - 0.010 * (u * u)
        objects.append({
            "name": f"Bang_{k:02d}", "mesh": "bang_strand",
            "matrix": translate(bx, by, bz) @ rot_y(0.18) @ scale(0.55, 0.80, 3.60),
        })
    # Side locks casting vertical near-field shadow onto cheeks
    for side_i, sy in enumerate((-1.0, 1.0)):
        objects.append({
            "name": f"SideLock_{side_i}", "mesh": "bang_strand",
            "matrix": translate(head_c[0] - 0.115, head_c[1] + sy * 0.125, head_c[2] - 0.04) @ scale(0.65, 0.75, 7.5),
        })
    # 4 fingers hovering ~2.5 cm in front of the white hoodie
    for f_i in range(4):
        objects.append({
            "name": f"Finger_{f_i}", "mesh": "finger",
            "matrix": translate(head_c[0] - 0.185, head_c[1] + 0.07 - f_i * 0.022, head_c[2] - 0.34 - f_i * 0.012)
            @ rot_z(0.25) @ scale(1.1, 4.2, 0.85),
        })

    # Steep upper-front-left sun + close local point light matching close-up portrait lighting
    sun_portrait = {
        "direction": [-0.46, 0.24, 0.85],
        "color": [1.0, 0.98, 0.96],
        "ambient": [0.20, 0.21, 0.24],
        "sky_horizon": [0.35, 0.40, 0.48],
        "sky_zenith": [0.16, 0.24, 0.38],
    }
    lights = [
        {"name": "PortraitKey", "type": "point",
         "matrix": translate(head_c[0] - 0.95, head_c[1] + 0.45, head_c[2] + 0.85) @ scale(0.12, 0.12, 0.12),
         "color": [1.0, 0.97, 0.94], "intensity": 0.95, "radius": 4.5, "falloff": 0.4},
    ]
    rot_q = look_quat(eye, target)
    scene = {
        "name": "shadow_contact_portrait",
        "seconds": 1.0,
        "track_hz": 30.0,
        "textures": [],
        "materials": materials,
        "meshes": meshes,
        "objects": objects,
        "lights": lights,
        "sun": sun_portrait,
        "camera": {"keys": [{"t": 0.0, "pos": eye, "rot": rot_q, "fov": fov}]},
    }
    path = {
        "format": "slipstream-bench-path",
        "version": 1,
        "keys": [
            {"t": 0.00, "pos": eye, "rot": rot_q, "fov": fov, "segment": "q1_med",
             "set": {"SlipstreamRenderShadowFilterQuality": 1}},
            {"t": 0.35, "pos": eye, "rot": rot_q, "fov": fov, "segment": "q1_med", "still": 6},
            {"t": 0.40, "pos": eye, "rot": rot_q, "fov": fov, "segment": "q3_pcss",
             "set": {"SlipstreamRenderShadowFilterQuality": 3}},
            {"t": 0.75, "pos": eye, "rot": rot_q, "fov": fov, "segment": "q3_pcss", "still": 6},
        ],
    }
    # Cheek penumbra box directly below the overhanging bangs
    cheek_corners = [
        [head_c[0] - 0.145, head_c[1] + 0.095, head_c[2] + 0.015],
        [head_c[0] - 0.145, head_c[1] - 0.095, head_c[2] + 0.015],
        [head_c[0] - 0.145, head_c[1] - 0.095, head_c[2] - 0.075],
        [head_c[0] - 0.145, head_c[1] + 0.095, head_c[2] - 0.075],
    ]
    meta = {"eye": eye, "target": target, "fov": fov, "cheek_penumbra": cheek_corners}
    return scene, path, meta


def build_proj_fixture_scene(origin=None, enclosed=True):
    """Scene 7: Housed wide-FOV spotlight own-fixture shadow regression bay (Raster + RT).

    Two light-isolated booths side-by-side:
      - Left booth (+Y): wide-FOV spotlight inside an 8-sided cylindrical lamp-can hood whose
        front metal bezel protrudes 9 cm past shadow_near, plus a real distant opaque bar
        1.9 m away casting a shadow onto the lower-inner wall.
      - Right booth (-Y): identical bare reference spotlight with no housing and no bar.
    """
    ox, oy, oz = ORIGIN if origin is None else np.asarray(origin, dtype=float)
    eye = [ox - 6.0, oy, oz + 2.3]
    target = [ox + 3.8, oy, oz + 2.3]
    fov = 1.05

    materials = [
        {"name": "pf_wall", "base_color": [0.68, 0.68, 0.70, 1.0], "roughness": 0.88, "alpha_mode": "OPAQUE"},
        {"name": "pf_dark", "base_color": [0.16, 0.16, 0.18, 1.0], "roughness": 0.72, "alpha_mode": "OPAQUE"},
        {"name": "pf_metal", "base_color": [0.22, 0.22, 0.25, 1.0], "roughness": 0.35, "metallic": 0.85,
         "alpha_mode": "OPAQUE", "double_sided": True},
    ]
    meshes = {
        "cube_wall": [make_cube_face(0)],
        "cube_dark": [make_cube_face(1)],
        "lamp_can": [make_open_cylinder_face(2, radius=0.11, length=0.58, slices=8, back_cap=True)],
    }

    housed_pos = [ox + 0.0, oy + 2.6, oz + 2.3]
    housed_tgt = [ox + 3.8, oy + 2.6, oz + 2.3]
    bare_pos = [ox + 0.0, oy - 2.6, oz + 2.3]
    bare_tgt = [ox + 3.8, oy - 2.6, oz + 2.3]
    # Lamp can centered 1 cm behind light center so local -Z bezel protrudes to +0.28 m along +X
    can_pos = [ox - 0.01, oy + 2.6, oz + 2.3]

    objects = [
        {"name": "BackWall", "mesh": "cube_wall", "matrix": box_matrix([ox + 3.8, oy - 6.0, oz], [ox + 4.2, oy + 6.0, oz + 5.2])},
        {"name": "Floor", "mesh": "cube_dark", "matrix": box_matrix([ox - 8.5, oy - 6.0, oz - 0.2], [ox + 4.2, oy + 6.0, oz])},
        # Center light-isolation divider between left (+Y) and right (-Y) booths
        {"name": "BoothDivider", "mesh": "cube_dark", "matrix": box_matrix([ox - 0.6, oy - 0.05, oz], [ox + 3.8, oy + 0.05, oz + 5.2])},
        # Coarse 8-sided cylindrical lamp-can enclosing HousedSpot (max OBB edge 0.58 m <= 1.5 m)
        {"name": "LampHousing", "mesh": "lamp_can",
         "matrix": spot_matrix(can_pos, housed_tgt, sx=1.0, sy=1.0, sz=1.0), "double_sided": True},
        # Distant opaque shadow caster (1.9 m from HousedSpot): must still cast a crisp shadow on BackWall
        {"name": "RealShadowBar", "mesh": "cube_dark",
         "matrix": box_matrix([ox + 1.6, oy + 1.65, oz + 0.8], [ox + 1.9, oy + 2.05, oz + 2.6])},
    ]
    if enclosed:
        objects += [
            {"name": "Roof", "mesh": "cube_dark", "matrix": box_matrix([ox - 8.5, oy - 6.0, oz + 5.2], [ox + 4.2, oy + 6.0, oz + 5.6])},
            {"name": "SideL", "mesh": "cube_dark", "matrix": box_matrix([ox - 8.5, oy + 5.6, oz], [ox + 4.2, oy + 6.0, oz + 5.6])},
            {"name": "SideR", "mesh": "cube_dark", "matrix": box_matrix([ox - 8.5, oy - 6.0, oz], [ox + 4.2, oy - 5.6, oz + 5.6])},
            {"name": "FrontWall", "mesh": "cube_dark", "matrix": box_matrix([ox - 8.5, oy - 6.0, oz], [ox - 8.1, oy + 6.0, oz + 5.6])},
        ]

    lights = [
        {"name": "HousedSpot", "type": "spot",
         "matrix": spot_matrix(housed_pos, housed_tgt, sx=0.28, sy=0.28, sz=0.20),
         "color": [1.0, 0.96, 0.90], "intensity": 1.0, "radius": 16.0, "falloff": 0.25,
         "fov": 2.0, "focus": 0.0, "ambiance": 0.0},
        {"name": "BareSpot", "type": "spot",
         "matrix": spot_matrix(bare_pos, bare_tgt, sx=0.28, sy=0.28, sz=0.20),
         "color": [1.0, 0.96, 0.90], "intensity": 1.0, "radius": 16.0, "falloff": 0.25,
         "fov": 2.0, "focus": 0.0, "ambiance": 0.0},
    ]

    rot_q = look_quat(eye, target)
    scene = {
        "name": "alpha_proj_fixture",
        "seconds": 1.2,
        "track_hz": 30.0,
        "textures": [],
        "materials": materials,
        "meshes": meshes,
        "objects": objects,
        "lights": lights,
        "sun": SKY_ENV_DIM,
        "camera": {"keys": [{"t": 0.0, "pos": eye, "rot": rot_q, "fov": fov}]},
    }
    path = {
        "format": "slipstream-bench-path",
        "version": 1,
        "keys": [
            {"t": 0.00, "pos": eye, "rot": rot_q, "fov": fov, "segment": "fix_on",
             "set": {"RenderVKReSTIRFixtureSize": 1.5}},
            {"t": 0.40, "pos": eye, "rot": rot_q, "fov": fov, "segment": "fix_on", "still": 6},
            {"t": 0.45, "pos": eye, "rot": rot_q, "fov": fov, "segment": "fix_off",
             "set": {"RenderVKReSTIRFixtureSize": 0.0}},
            {"t": 0.85, "pos": eye, "rot": rot_q, "fov": fov, "segment": "fix_off", "still": 6},
        ],
    }
    # Wall ROI rectangles on BackWall (x = ox + 3.8):
    # - outer_cone: upper wall outside the protruding bezel cone (r_wall = 1.55 m < dz = 1.7..2.4 m)
    # - real_shadow: lower-inner wall behind RealShadowBar (y = 0.65..1.30, z = 1.2..2.4)
    # - center_beam: unoccluded beam core (y = 2.4..3.2, z = 2.0..2.7)
    meta = {
        "eye": eye, "target": target, "fov": fov,
        "housed_outer": [
            [ox + 3.8, oy + 3.2, oz + 4.7], [ox + 3.8, oy + 2.0, oz + 4.7],
            [ox + 3.8, oy + 2.0, oz + 4.0], [ox + 3.8, oy + 3.2, oz + 4.0],
        ],
        "bare_outer": [
            [ox + 3.8, oy - 2.0, oz + 4.7], [ox + 3.8, oy - 3.2, oz + 4.7],
            [ox + 3.8, oy - 3.2, oz + 4.0], [ox + 3.8, oy - 2.0, oz + 4.0],
        ],
        "housed_real_shadow": [
            [ox + 3.8, oy + 1.30, oz + 2.4], [ox + 3.8, oy + 0.65, oz + 2.4],
            [ox + 3.8, oy + 0.65, oz + 1.2], [ox + 3.8, oy + 1.30, oz + 1.2],
        ],
        "bare_shadow_ref": [
            [ox + 3.8, oy - 0.65, oz + 2.4], [ox + 3.8, oy - 1.30, oz + 2.4],
            [ox + 3.8, oy - 1.30, oz + 1.2], [ox + 3.8, oy - 0.65, oz + 1.2],
        ],
        "housed_center": [
            [ox + 3.8, oy + 3.2, oz + 2.7], [ox + 3.8, oy + 2.4, oz + 2.7],
            [ox + 3.8, oy + 2.4, oz + 2.0], [ox + 3.8, oy + 3.2, oz + 2.0],
        ],
    }
    return scene, path, meta


def build_avatar_on_light_scene(origin=None):
    """Scene 10: Rigged avatar standing on a large floor point light + rigged avatar in spotlight (Raster vs RT)."""
    ox, oy, oz = ORIGIN if origin is None else np.asarray(origin, dtype=float)
    eye = [ox - 6.2, oy, oz + 2.2]
    target = [ox + 3.8, oy, oz + 2.0]
    fov = 1.05

    materials = [
        {"name": "al_wall", "base_color": [0.72, 0.72, 0.74, 1.0], "roughness": 0.86, "alpha_mode": "OPAQUE"},
        {"name": "al_dark", "base_color": [0.16, 0.16, 0.18, 1.0], "roughness": 0.75, "alpha_mode": "OPAQUE"},
        {"name": "al_body", "base_color": [0.76, 0.62, 0.54, 1.0], "roughness": 0.68, "alpha_mode": "OPAQUE"},
        {"name": "al_prop", "base_color": [0.24, 0.42, 0.68, 1.0], "roughness": 0.45, "alpha_mode": "OPAQUE"},
    ]
    meshes = {
        "cube_wall": [make_cube_face(0)],
        "cube_dark": [make_cube_face(1)],
        "av_body": [make_grid_quad(2, 2, 4, True, 0.72, 1.70)],
        "av_prop": [make_grid_quad(3, 2, 2, False, 0.42, 0.55)],
    }

    objects = [
        {"name": "BackWall", "mesh": "cube_wall", "matrix": box_matrix([ox + 3.8, oy - 6.0, oz], [ox + 4.2, oy + 6.0, oz + 5.2])},
        {"name": "Floor", "mesh": "cube_dark", "matrix": box_matrix([ox - 8.5, oy - 6.0, oz - 0.2], [ox + 4.2, oy + 6.0, oz])},
        {"name": "BoothDivider", "mesh": "cube_dark", "matrix": box_matrix([ox - 1.5, oy - 0.05, oz], [ox + 3.8, oy + 0.05, oz + 5.2])},
        {"name": "Roof", "mesh": "cube_dark", "matrix": box_matrix([ox - 8.5, oy - 6.0, oz + 5.2], [ox + 4.2, oy + 6.0, oz + 5.6])},
        {"name": "SideL", "mesh": "cube_dark", "matrix": box_matrix([ox - 8.5, oy + 5.6, oz], [ox + 4.2, oy + 6.0, oz + 5.6])},
        {"name": "SideR", "mesh": "cube_dark", "matrix": box_matrix([ox - 8.5, oy - 6.0, oz], [ox + 4.2, oy - 5.6, oz + 5.6])},
        {"name": "FrontWall", "mesh": "cube_dark", "matrix": box_matrix([ox - 8.5, oy - 6.0, oz], [ox - 8.1, oy + 6.0, oz + 5.6])},
    ]

    armatures, skins = [], []
    rot_f = facing_cam_rot()

    # Left booth (+Y): rigged avatar standing right on top of a large 3x3 m floor point light prim
    armatures.append(make_armature("arm_point", translate(ox + 0.65, oy + 2.6, oz + 0.92) @ rot_f))
    skins.append(make_skin("skin_point", 0))
    objects.append({"name": "av_point_body", "mesh": "av_body", "skin": 0, "matrix": np.eye(4), "double_sided": True})
    objects.append({"name": "av_point_prop", "mesh": "av_prop", "matrix": translate(0.0, 0.15, 0.25),
                    "worn_armature": 0, "worn_bone": 0, "double_sided": True})

    # Right booth (-Y): rigged avatar standing directly inside a spotlight beam
    armatures.append(make_armature("arm_spot", translate(ox + 1.25, oy - 2.6, oz + 0.95) @ rot_f))
    skins.append(make_skin("skin_spot", 1))
    objects.append({"name": "av_spot_body", "mesh": "av_body", "skin": 1, "matrix": np.eye(4), "double_sided": True})
    objects.append({"name": "av_spot_prop", "mesh": "av_prop", "matrix": translate(0.0, 0.15, 0.25),
                    "worn_armature": 1, "worn_bone": 0, "double_sided": True})

    spot_pos = [ox - 0.8, oy - 2.6, oz + 1.6]
    spot_tgt = [ox + 3.8, oy - 2.6, oz + 1.6]
    lights = [
        {"name": "LargeFloorPoint", "type": "point",
         "matrix": translate(ox + 0.0, oy + 2.6, oz + 0.30) @ scale(3.0, 3.0, 0.25),
         "color": [1.0, 0.94, 0.84], "intensity": 1.0, "radius": 15.0, "falloff": 0.30},
        {"name": "AvatarSpot", "type": "spot",
         "matrix": spot_matrix(spot_pos, spot_tgt, sx=0.35, sy=0.35, sz=0.25),
         "color": [0.92, 0.96, 1.0], "intensity": 1.0, "radius": 16.0, "falloff": 0.25,
         "fov": 1.7, "focus": 0.0, "ambiance": 0.0},
    ]

    rot_q = look_quat(eye, target)
    scene = {
        "name": "alpha_avatar_on_light",
        "seconds": 1.2,
        "track_hz": 30.0,
        "textures": [],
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
            {"t": 0.00, "pos": eye, "rot": rot_q, "fov": fov, "segment": "point_on"},
            {"t": 0.05, "pos": eye, "rot": rot_q, "fov": fov, "segment": "point_on",
             "set": {"RenderVKPointShadowMaps": 1}},
            {"t": 0.45, "pos": eye, "rot": rot_q, "fov": fov, "segment": "point_on", "still": 6},
            {"t": 0.50, "pos": eye, "rot": rot_q, "fov": fov, "segment": "point_off",
             "set": {"RenderVKPointShadowMaps": 0}},
            {"t": 0.90, "pos": eye, "rot": rot_q, "fov": fov, "segment": "point_off", "still": 6},
        ],
    }
    meta = {
        "eye": eye, "target": target, "fov": fov,
        "point_shadow": [
            [ox + 3.8, oy + 3.1, oz + 3.6], [ox + 3.8, oy + 2.1, oz + 3.6],
            [ox + 3.8, oy + 2.1, oz + 2.4], [ox + 3.8, oy + 3.1, oz + 2.4],
        ],
        "point_lit_ref": [
            [ox + 3.8, oy + 5.1, oz + 3.6], [ox + 3.8, oy + 4.3, oz + 3.6],
            [ox + 3.8, oy + 4.3, oz + 2.4], [ox + 3.8, oy + 5.1, oz + 2.4],
        ],
        "spot_shadow": [
            [ox + 3.8, oy - 2.2, oz + 2.5], [ox + 3.8, oy - 3.0, oz + 2.5],
            [ox + 3.8, oy - 3.0, oz + 1.4], [ox + 3.8, oy - 2.2, oz + 1.4],
        ],
        "spot_lit_ref": [
            [ox + 3.8, oy - 4.1, oz + 2.5], [ox + 3.8, oy - 4.9, oz + 2.5],
            [ox + 3.8, oy - 4.9, oz + 1.4], [ox + 3.8, oy - 4.1, oz + 1.4],
        ],
    }
    return scene, path, meta


def build_gfx_upgrade_scene(origin=None):
    """Scene 11: CORTAO vs GTAO corner/thin-occluder bay + Glossy SSR roughness ramp (Raster + RT)."""
    ox, oy, oz = ORIGIN if origin is None else np.asarray(origin, dtype=float)
    eye = [ox - 5.5, oy, oz + 1.8]
    target = [ox + 2.5, oy, oz + 1.1]
    fov = 1.05

    materials = [
        {"name": "gu_wall",   "base_color": [0.76, 0.76, 0.78, 1.0], "roughness": 0.90, "alpha_mode": "OPAQUE"},
        {"name": "gu_floor1", "base_color": [0.22, 0.24, 0.28, 1.0], "roughness": 0.24, "metallic": 0.15, "alpha_mode": "OPAQUE"},
        {"name": "gu_floor2", "base_color": [0.28, 0.26, 0.24, 1.0], "roughness": 0.42, "metallic": 0.10, "alpha_mode": "OPAQUE"},
        {"name": "gu_pillar", "base_color": [0.85, 0.22, 0.18, 1.0], "roughness": 0.45, "emissive": [0.35, 0.08, 0.05], "alpha_mode": "OPAQUE"},
        {"name": "gu_thin",   "base_color": [0.32, 0.34, 0.38, 1.0], "roughness": 0.78, "alpha_mode": "OPAQUE"},
    ]
    meshes = {
        "cube_wall":   [make_cube_face(0)],
        "cube_floor1": [make_cube_face(1)],
        "cube_floor2": [make_cube_face(2)],
        "cube_pillar": [make_cube_face(3)],
        "cube_thin":   [make_cube_face(4)],
    }

    objects = [
        {"name": "GlossyFloorL", "mesh": "cube_floor1", "matrix": box_matrix([ox - 7.0, oy, oz - 0.2], [ox + 4.0, oy + 5.5, oz])},
        {"name": "GlossyFloorR", "mesh": "cube_floor2", "matrix": box_matrix([ox - 7.0, oy - 5.5, oz - 0.2], [ox + 4.0, oy, oz])},
        {"name": "BackWall", "mesh": "cube_wall", "matrix": box_matrix([ox + 3.6, oy - 5.5, oz], [ox + 4.0, oy + 5.5, oz + 4.8])},
        {"name": "SideWallL", "mesh": "cube_wall", "matrix": box_matrix([ox - 7.0, oy + 5.1, oz], [ox + 4.0, oy + 5.5, oz + 4.8])},
        {"name": "SideWallR", "mesh": "cube_wall", "matrix": box_matrix([ox - 7.0, oy - 5.5, oz], [ox + 4.0, oy - 5.1, oz + 4.8])},
        {"name": "RedPillarL", "mesh": "cube_pillar", "matrix": box_matrix([ox + 1.2, oy + 1.4, oz], [ox + 1.9, oy + 2.3, oz + 2.8])},
        {"name": "RedPillarR", "mesh": "cube_pillar", "matrix": box_matrix([ox + 1.2, oy - 2.3, oz], [ox + 1.9, oy - 1.4, oz + 2.8])},
        {"name": "ThinBar", "mesh": "cube_thin", "matrix": box_matrix([ox + 3.20, oy - 1.2, oz + 1.4], [ox + 3.26, oy + 1.2, oz + 1.65])},
        {"name": "CreaseBox", "mesh": "cube_wall", "matrix": box_matrix([ox + 2.4, oy - 0.6, oz], [ox + 3.6, oy + 0.6, oz + 1.0])},
    ]
    lights = [
        {"name": "SoftKey", "type": "point",
         "matrix": translate(ox - 2.5, oy + 0.5, oz + 3.8) @ scale(0.3, 0.3, 0.3),
         "color": [1.0, 0.96, 0.90], "intensity": 0.90, "radius": 18.0, "falloff": 0.35},
    ]

    rot_q = look_quat(eye, target)
    scene = {
        "name": "alpha_gfx_upgrade",
        "seconds": 3.0,
        "track_hz": 30.0,
        "textures": [],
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
            {"t": 0.00, "pos": eye, "rot": rot_q, "fov": fov, "segment": "gtao_ssr0"},
            {"t": 0.05, "pos": eye, "rot": rot_q, "fov": fov, "segment": "gtao_ssr0",
             "set": {"RenderVKAOMethod": 1, "RenderVKSSRQuality": 0}},
            {"t": 0.55, "pos": eye, "rot": rot_q, "fov": fov, "segment": "gtao_ssr0", "still": 6},
            {"t": 0.60, "pos": eye, "rot": rot_q, "fov": fov, "segment": "cortao_ssr0",
             "set": {"RenderVKAOMethod": 3, "RenderVKSSRQuality": 0}},
            {"t": 1.15, "pos": eye, "rot": rot_q, "fov": fov, "segment": "cortao_ssr0", "still": 6},
            {"t": 1.20, "pos": eye, "rot": rot_q, "fov": fov, "segment": "cortao_ssr1",
             "set": {"RenderVKAOMethod": 3, "RenderVKSSRQuality": 1}},
            {"t": 1.75, "pos": eye, "rot": rot_q, "fov": fov, "segment": "cortao_ssr1", "still": 6},
            {"t": 1.80, "pos": eye, "rot": rot_q, "fov": fov, "segment": "cortao_ssr2",
             "set": {"RenderVKAOMethod": 3, "RenderVKSSRQuality": 2}},
            {"t": 2.35, "pos": eye, "rot": rot_q, "fov": fov, "segment": "cortao_ssr2", "still": 6},
        ],
    }
    meta = {
        "eye": eye, "target": target, "fov": fov,
        "glossy_refl_l": [
            [ox + 0.6, oy + 2.2, oz + 0.01], [ox + 0.6, oy + 1.4, oz + 0.01],
            [ox - 0.8, oy + 1.4, oz + 0.01], [ox - 0.8, oy + 2.2, oz + 0.01],
        ],
        "glossy_refl_r": [
            [ox + 0.6, oy - 1.4, oz + 0.01], [ox + 0.6, oy - 2.2, oz + 0.01],
            [ox - 0.8, oy - 2.2, oz + 0.01], [ox - 0.8, oy - 1.4, oz + 0.01],
        ],
        "ao_crease": [
            [ox + 3.59, oy + 0.4, oz + 1.22], [ox + 3.59, oy - 0.4, oz + 1.22],
            [ox + 3.59, oy - 0.4, oz + 1.02], [ox + 3.59, oy + 0.4, oz + 1.02],
        ],
        "ao_open_ref": [
            [ox + 3.59, oy + 0.4, oz + 3.40], [ox + 3.59, oy - 0.4, oz + 3.40],
            [ox + 3.59, oy - 0.4, oz + 2.60], [ox + 3.59, oy + 0.4, oz + 2.60],
        ],
    }
    return scene, path, meta


def build_water_optical_scene(origin=None, mega_sun=False):
    """Scene 12: Backlit wavy shoreline + shallow checkered reef + pier pilings (Water Optical FX 0 vs 1)."""
    ox, oy, oz = (128.0, 128.0, 20.0) if origin is None else tuple(np.asarray(origin, dtype=float))
    # When embedded inside the mega-scene (SKY_ENV_FRONT sun at -X/-Y/+Z), face -X toward the sun so waves are backlit.
    sgn = -1.0 if mega_sun else 1.0
    eye = [ox - 8.5 * sgn, oy, oz + 2.1]
    target = [ox + 10.0 * sgn, oy, oz - 0.1]
    fov = 0.98

    textures = [
        tex_checker("reef_check", (235, 70, 50), (240, 236, 215), size=128, cells=8),
    ]
    materials = [
        {"name": "wo_sand",  "base_color": [0.78, 0.72, 0.58, 1.0], "roughness": 0.88, "alpha_mode": "OPAQUE"},
        {"name": "wo_reef",  "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.72, "alpha_mode": "OPAQUE",
         "textures": {"base": "reef_check"}},
        {"name": "wo_wood",  "base_color": [0.42, 0.30, 0.20, 1.0], "roughness": 0.78, "alpha_mode": "OPAQUE"},
        {"name": "wo_water", "base_color": [0.10, 0.32, 0.38, 0.75], "roughness": 0.12, "alpha_mode": "BLEND"},
    ]
    meshes = {
        "cube_sand":  [make_cube_face(0)],
        "cube_reef":  [make_cube_face(1)],
        "cube_wood":  [make_cube_face(2)],
        "water_quad": [make_grid_quad(3, 8, 8, False, 64.0, 64.0)],
    }

    def xspan(a, b):
        x0, x1 = ox + a * sgn, ox + b * sgn
        return (min(x0, x1), max(x0, x1))

    rx0, rx1 = xspan(-2.0, 14.0)
    dx0, dx1 = xspan(14.0, 54.0)
    px0, px1 = xspan(1.5, 2.1)
    objects = [
        # Shallow bright checkered reef floor under water (z = 19.0..19.55 m) for chromatic dispersion
        {"name": "ShallowReef", "mesh": "cube_reef",
         "matrix": box_matrix([rx0, oy - 10.0, oz - 1.1], [rx1, oy + 10.0, oz - 0.45])},
        # Deeper seabed further out (z = 16.5 m) so wave crests get deep fade + backlit SSS
        {"name": "DeepBed", "mesh": "cube_sand",
         "matrix": box_matrix([dx0, oy - 32.0, oz - 4.0], [dx1, oy + 32.0, oz - 3.2])},
        # Sloped dry-to-wet sandy shoreline bank on the near side
        {"name": "ShoreBank", "mesh": "cube_sand",
         "matrix": translate(ox - 5.2 * sgn, oy, oz + 0.05) @ rot_y(0.18 * sgn) @ scale(6.5, 16.0, 0.5)},
        # Pier pilings straddling waterline
        {"name": "PilingL", "mesh": "cube_wood",
         "matrix": box_matrix([px0, oy + 2.8, oz - 1.2], [px1, oy + 3.4, oz + 1.6])},
        {"name": "PilingR", "mesh": "cube_wood",
         "matrix": box_matrix([px0, oy - 3.4, oz - 1.2], [px1, oy - 2.8, oz + 1.6])},
        # Flat SL water surface at z = 20.0 m (also pairs with RenderVKSeaState procedural waves)
        {"name": "WaterPlane", "mesh": "water_quad", "water": True,
         "matrix": translate(ox + 18.0 * sgn, oy, oz) @ rot_x(math.pi * 0.5) @ rot_z(math.pi * 0.5)},
    ]

    # Low backlit sun ahead of camera so wave crests strongly forward-scatter light
    sun_backlit = {
        "direction": [0.92 * sgn, 0.06, 0.28],
        "color": [1.0, 0.90, 0.74],
        "ambient": [0.22, 0.28, 0.36],
        "sky_horizon": [0.85, 0.72, 0.56],
        "sky_zenith": [0.18, 0.36, 0.68],
    }
    water_env = {
        "height": oz,
        "wave_dir": [0.022, 0.015, -0.016, 0.024],
        "normal_scale": [1.2, 1.2, 1.0, 0.0],
        "fresnel": [0.35, 0.35, 0.12, 0.07],
        "spec_color": [0.95, 0.90, 0.80],
        "fog_color": [0.06, 0.34, 0.38],
        "fog_density": 0.14,
        "fog_ks": 1.0,
        "water_fog": [0.06, 0.34, 0.38, 0.14],
    }

    rot_q = look_quat(eye, target)
    scene = {
        "name": "alpha_water_optical",
        "seconds": 1.6,
        "track_hz": 30.0,
        "textures": textures,
        "materials": materials,
        "meshes": meshes,
        "objects": objects,
        "lights": [],
        "sun": sun_backlit,
        "water": water_env,
        "camera": {"keys": [{"t": 0.0, "pos": eye, "rot": rot_q, "fov": fov}]},
    }
    path = {
        "format": "slipstream-bench-path",
        "version": 1,
        "keys": [
            {"t": 0.00, "pos": eye, "rot": rot_q, "fov": fov, "segment": "water_opt_off"},
            {"t": 0.05, "pos": eye, "rot": rot_q, "fov": fov, "segment": "water_opt_off",
             "set": {"RenderVKWaterOpticalFX": 0, "RenderTransparentWater": 1}},
            {"t": 0.55, "pos": eye, "rot": rot_q, "fov": fov, "segment": "water_opt_off", "still": 6},
            {"t": 0.60, "pos": eye, "rot": rot_q, "fov": fov, "segment": "water_opt_on",
             "set": {"RenderVKWaterOpticalFX": 1, "RenderTransparentWater": 1}},
            {"t": 1.15, "pos": eye, "rot": rot_q, "fov": fov, "segment": "water_opt_on", "still": 6},
        ],
    }
    meta = {
        "eye": eye, "target": target, "fov": fov,
        "shallow_water_roi": [
            [ox + 5.5 * sgn, oy + 2.5, oz + 0.02], [ox + 5.5 * sgn, oy - 2.5, oz + 0.02],
            [ox + 1.0 * sgn, oy - 2.5, oz + 0.02], [ox + 1.0 * sgn, oy + 2.5, oz + 0.02],
        ],
        "backlit_wave_roi": [
            [ox + 22.0 * sgn, oy + 4.0, oz + 0.02], [ox + 22.0 * sgn, oy - 4.0, oz + 0.02],
            [ox + 12.0 * sgn, oy - 4.0, oz + 0.02], [ox + 12.0 * sgn, oy + 4.0, oz + 0.02],
        ],
    }
    return scene, path, meta


def build_rain_fx_scene(origin=None):
    """Scene 13: Twilight courtyard with warm/cyan lamps + spotlight + porch overhang (Rain FX 0/1/2)."""
    ox, oy, oz = ORIGIN if origin is None else np.asarray(origin, dtype=float)
    eye = [ox - 6.5, oy, oz + 1.7]
    target = [ox + 5.0, oy, oz + 1.6]
    fov = 1.02

    materials = [
        {"name": "rf_wall", "base_color": [0.16, 0.18, 0.22, 1.0], "roughness": 0.82, "alpha_mode": "OPAQUE"},
        {"name": "rf_floor", "base_color": [0.12, 0.13, 0.15, 1.0], "roughness": 0.35, "alpha_mode": "OPAQUE"},
        {"name": "rf_lamp", "base_color": [1.0, 0.85, 0.55, 1.0], "roughness": 0.3,
         "emissive": [2.2, 1.6, 0.8], "alpha_mode": "OPAQUE"},
        {"name": "rf_neon", "base_color": [0.25, 0.85, 1.0, 1.0], "roughness": 0.3,
         "emissive": [0.5, 1.8, 2.4], "alpha_mode": "OPAQUE"},
    ]
    meshes = {
        "cube_wall":  [make_cube_face(0)],
        "cube_floor": [make_cube_face(1)],
        "cube_lamp":  [make_cube_face(2)],
        "cube_neon":  [make_cube_face(3)],
    }

    objects = [
        {"name": "CourtyardFloor", "mesh": "cube_floor",
         "matrix": box_matrix([ox - 10.0, oy - 12.0, oz - 0.3], [ox + 12.0, oy + 12.0, oz])},
        {"name": "BackDarkWall", "mesh": "cube_wall",
         "matrix": box_matrix([ox + 8.5, oy - 10.0, oz], [ox + 9.2, oy + 10.0, oz + 6.5])},
        # Sheltered porch roof on the right side (-Y) so rain occlusion stays exercised
        {"name": "PorchRoof", "mesh": "cube_wall",
         "matrix": box_matrix([ox - 1.0, oy - 8.0, oz + 3.2], [ox + 8.5, oy - 1.5, oz + 3.55])},
        # Lamp post + neon sign pillars
        {"name": "WarmLampHead", "mesh": "cube_lamp", "no_shadow": True,
         "matrix": box_matrix([ox + 1.0, oy + 2.2, oz + 3.1], [ox + 1.6, oy + 2.8, oz + 3.6])},
        {"name": "CyanNeonBox", "mesh": "cube_neon", "no_shadow": True,
         "matrix": box_matrix([ox + 2.5, oy - 0.8, oz + 2.4], [ox + 3.0, oy + 0.4, oz + 3.0])},
    ]

    lights = [
        {"name": "WarmStreetLamp", "type": "point",
         "matrix": translate(ox + 1.3, oy + 2.5, oz + 3.0) @ scale(0.4, 0.4, 0.4),
         "color": [1.0, 0.78, 0.42], "intensity": 1.0, "radius": 18.0, "falloff": 0.30},
        {"name": "CyanCourtyardSpot", "type": "spot",
         "matrix": spot_matrix([ox + 2.6, oy - 0.2, oz + 2.9], [ox - 1.5, oy + 0.8, oz], sx=0.35, sy=0.35, sz=0.25),
         "color": [0.35, 0.88, 1.0], "intensity": 1.0, "radius": 18.0, "falloff": 0.25,
         "fov": 1.5, "focus": 0.0, "ambiance": 0.0},
    ]

    wx_base = {
        "BenchFreezeStills": 0,
        "WeatherMasterEnabled": 1,
        "WeatherEnabled": 1,
        "WeatherType": 0,
        "WeatherIntensity": 1.0,
        "WeatherRainFall": 1.0,
        "WeatherTransitionSeconds": 0.0,
        "WeatherWindSpeed": 5.0,
        "WeatherFromEnvironment": 0,
    }

    rot_q = look_quat(eye, target)
    scene = {
        "name": "alpha_rain_fx",
        "seconds": 3.0,
        "track_hz": 30.0,
        "textures": [],
        "materials": materials,
        "meshes": meshes,
        "objects": objects,
        "lights": lights,
        "sun": SKY_ENV_DIM,
        "camera": {"keys": [{"t": 0.0, "pos": eye, "rot": rot_q, "fov": fov}]},
    }
    path = {
        "format": "slipstream-bench-path",
        "version": 1,
        "keys": [
            {"t": 0.00, "pos": eye, "rot": rot_q, "fov": fov, "segment": "rain_fx0"},
            {"t": 0.05, "pos": eye, "rot": rot_q, "fov": fov, "segment": "rain_fx0",
             "set": dict(wx_base, RenderVKWeatherRainFX=0)},
            {"t": 0.80, "pos": eye, "rot": rot_q, "fov": fov, "segment": "rain_fx0", "still": 6},
            {"t": 0.85, "pos": eye, "rot": rot_q, "fov": fov, "segment": "rain_fx1",
             "set": dict(wx_base, RenderVKWeatherRainFX=1)},
            {"t": 1.60, "pos": eye, "rot": rot_q, "fov": fov, "segment": "rain_fx1", "still": 6},
            {"t": 1.65, "pos": eye, "rot": rot_q, "fov": fov, "segment": "rain_fx2",
             "set": dict(wx_base, RenderVKWeatherRainFX=2)},
            {"t": 2.40, "pos": eye, "rot": rot_q, "fov": fov, "segment": "rain_fx2", "still": 6},
        ],
    }
    meta = {
        "eye": eye, "target": target, "fov": fov,
        "lit_courtyard": [
            [ox + 4.0, oy + 4.5, oz + 3.4], [ox + 4.0, oy - 1.0, oz + 3.4],
            [ox + 4.0, oy - 1.0, oz + 0.3], [ox + 4.0, oy + 4.5, oz + 0.3],
        ],
    }
    return scene, path, meta


def build_rig_crowd_scene(origin=None):
    """Scene 7: High-complexity animated SL rigged-avatar crowd (48 multi-bone avatars, hidden alpha cuts, local lights)."""
    ox, oy, oz = ORIGIN if origin is None else np.asarray(origin, dtype=float)
    eye = [ox - 5.5, oy, oz + 2.1]
    target = [ox + 12.0, oy, oz + 1.3]
    fov = 0.92

    textures = [
        tex_feathered_hair("rc_hair_a", (220, 185, 130)),
        tex_feathered_hair("rc_hair_b", (110, 75, 55)),
        tex_hair_normal("rc_hair_nrm"),
        tex_checker("rc_floor", (145, 150, 158), (110, 115, 125)),
    ]
    materials = [
        {"name": "ground", "base_color": [0.9, 0.9, 0.9, 1.0], "roughness": 0.88, "alpha_mode": "OPAQUE",
         "textures": {"base": "rc_floor"}},
        {"name": "av_skin", "base_color": [0.85, 0.72, 0.65, 1.0], "roughness": 0.62, "alpha_mode": "OPAQUE"},
        {"name": "av_outfit", "base_color": [0.22, 0.30, 0.48, 1.0], "roughness": 0.55, "alpha_mode": "OPAQUE"},
        {"name": "av_hair_a", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.70, "alpha_mode": "BLEND",
         "double_sided": True, "textures": {"base": "rc_hair_a", "normal": "rc_hair_nrm"}},
        {"name": "av_hair_b", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.70, "alpha_mode": "BLEND",
         "double_sided": True, "textures": {"base": "rc_hair_b", "normal": "rc_hair_nrm"}},
        # Hidden mesh-body alpha-cut sub-faces (tint.a == 0, modeling Maitreya/Legacy/Reborn alpha HUDs)
        {"name": "av_hidden_cut", "base_color": [0.95, 0.25, 0.25, 0.0], "roughness": 0.60, "alpha_mode": "BLEND",
         "double_sided": True},
    ]
    # ~11,200 visible body verts + ~4,600 outfit verts + ~8,800 hidden alpha-cut verts (10 sub-faces) + ~700 hair verts
    # Total across 48 avatars: ~1.21M rigged vertices (~42% hidden alpha-cut faces), mirroring dense SL mesh-body crowds.
    meshes = {
        "ground": [make_cube_face(0)],
        "rig_body": [make_rigged_cylinder_face(1, radius=0.17, height=1.55, stacks=96, slices=116, z_center=0.0)],
        "rig_outfit": [make_rigged_cylinder_face(2, radius=0.20, height=0.95, stacks=64, slices=72, z_center=-0.05)],
        "rig_hair_a": [make_hair_stack_mesh(3, layers=6, nx=8, ny=10, sx=0.58, sy=0.82, spacing=0.025, rigged=True)],
        "rig_hair_b": [make_hair_stack_mesh(4, layers=6, nx=8, ny=10, sx=0.58, sy=0.82, spacing=0.025, rigged=True)],
        "rig_hidden_cut": [make_rigged_cylinder_face(5, radius=0.172, height=0.14, stacks=24, slices=36, z_center=0.0)],
    }
    objects = [
        {"name": "Ground", "mesh": "ground", "matrix": box_matrix([ox - 12, oy - 24, oz - 0.2], [ox + 36, oy + 24, oz])},
    ]
    armatures, skins = [], []
    rot_f = facing_cam_rot()
    idx = 0
    for row_i, dist_x in enumerate([1.5, 5.0, 9.0, 13.5, 18.5, 24.0]):
        n_col = 8
        span = 5.5 + row_i * 1.8
        for col_i in range(n_col):
            t = (col_i / float(n_col - 1)) - 0.5
            ay = oy + t * span * 2.0 + (0.35 if (row_i & 1) else -0.35)
            ax = ox + dist_x + ((col_i % 3) - 1) * 0.35
            az = oz + 0.85
            ai = len(armatures)
            # Half the crowd holds an idle pose (standing/chatting) and half animates at 30 Hz, matching real SL crowds.
            if (idx & 1) == 0:
                armatures.append(make_animated_armature(f"rc_arm_{idx:02d}", translate(ax, ay, az) @ rot_f,
                                                        n_bones=6, n_samples=1, phase=idx * 0.37))
            else:
                armatures.append(make_animated_armature(f"rc_arm_{idx:02d}", translate(ax, ay, az) @ rot_f,
                                                        n_bones=6, n_samples=30, phase=idx * 0.37))
            si = len(skins)
            skins.append(make_multi_bone_skin(f"rc_skin_{idx:02d}", ai, n_bones=6))
            common = {"skin": si, "matrix": np.eye(4), "double_sided": True}
            if idx == 0:
                common["self_avatar"] = True
            objects.append({"name": f"av_{idx:02d}_body", "mesh": "rig_body", **common})
            objects.append({"name": f"av_{idx:02d}_outfit", "mesh": "rig_outfit", **common})
            objects.append({"name": f"av_{idx:02d}_hair", "mesh": "rig_hair_a" if (idx & 1) == 0 else "rig_hair_b", **common})
            # 10 hidden alpha-cut mesh-body sub-faces per avatar (480 rigged hidden draws total)
            for c_i in range(10):
                objects.append({"name": f"av_{idx:02d}_cut_{c_i}", "mesh": "rig_hidden_cut", **common})
            idx += 1

    lights = []
    for li in range(12):
        lx = ox + 1.0 + (li % 4) * 6.5
        ly = oy + ((li // 4) - 1) * 7.5
        hue = [
            [1.0, 0.85, 0.72], [0.75, 0.90, 1.0], [1.0, 0.78, 0.92], [0.85, 1.0, 0.80]
        ][li % 4]
        lights.append({
            "name": f"CrowdLamp_{li:02d}", "type": "point",
            "matrix": translate(lx, ly, oz + 4.2) @ scale(0.25, 0.25, 0.25),
            "color": hue, "intensity": 0.90, "radius": 14.0, "falloff": 0.5,
        })

    rot_q = look_quat(eye, target)
    scene = {
        "name": "rig_crowd_stress",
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
            {"t": 0.00, "pos": eye, "rot": rot_q, "fov": fov, "segment": "fullres",
             "set": {"RenderVKMBOITHalfRes": 0, "RenderVKCrowdAvatarAlpha": 0}},
            {"t": 0.55, "pos": eye, "rot": rot_q, "fov": fov, "segment": "fullres", "still": 6},
            {"t": 0.60, "pos": eye, "rot": rot_q, "fov": fov, "segment": "halfres",
             "set": {"RenderVKMBOITHalfRes": 1, "RenderVKCrowdAvatarAlpha": 0}},
            {"t": 1.15, "pos": eye, "rot": rot_q, "fov": fov, "segment": "halfres", "still": 6},
        ],
    }
    return scene, path, {"eye": eye, "target": target, "fov": fov}


def build_rt_noise_scene(origin=None):
    """Scene 8: Standalone temporal RT noise lab (18 competing lights, glossy dark floor, glass wall, rough metal, GI alcove).

    Run via --scenes rt_noise (forces BenchFreezeStills=0, still=32) to measure live temporal
    PSNR (dB) and per-pixel temporal variance of ReSTIR DI, RT reflections, and GI denoising.
    """
    ox, oy, oz = ORIGIN if origin is None else np.asarray(origin, dtype=float)
    eye = [ox - 4.8, oy - 0.3, oz + 1.65]
    target = [ox + 3.2, oy + 0.1, oz + 1.15]
    fov = 0.96

    textures = [
        tex_checker("rn_floor_tex", (42, 44, 52), (24, 26, 32), size=128, cells=8),
        tex_hair_normal("rn_bump_nrm", size=128),
        tex_gobo_bars("rn_gobo", size=128),
        tex_feathered_hair("rn_hair", (195, 165, 130), size=128),
        tex_soft_pane("rn_glass", (185, 215, 240), size=64),
    ]
    materials = [
        # 0: dark glossy PBR floor (left half, low roughness -> specular virtual-motion & firefly stress)
        {"name": "floor_glossy", "base_color": [0.22, 0.23, 0.27, 1.0], "roughness": 0.14, "metallic": 0.12,
         "alpha_mode": "OPAQUE", "textures": {"base": "rn_floor_tex", "normal": "rn_bump_nrm"}},
        # 1: dark mid-rough PBR floor (right half -> rough RT reflection + ReSTIR specular noise)
        {"name": "floor_rough", "base_color": [0.20, 0.21, 0.25, 1.0], "roughness": 0.36, "metallic": 0.08,
         "alpha_mode": "OPAQUE", "textures": {"base": "rn_floor_tex", "normal": "rn_bump_nrm"}},
        # 2: dark matte architectural shell / ceiling / alcove walls (dark-surface GI variance stress)
        {"name": "shell_dark", "base_color": [0.10, 0.10, 0.12, 1.0], "roughness": 0.86, "alpha_mode": "OPAQUE"},
        # 3: rough metallic right wall (rough reflection lobe & specular denoiser stress)
        {"name": "wall_metal", "base_color": [0.58, 0.56, 0.62, 1.0], "roughness": 0.38, "metallic": 0.78,
         "alpha_mode": "OPAQUE", "textures": {"normal": "rn_bump_nrm"}},
        # 4: front-layer glass wall overlooking lit side corridor
        {"name": "glass_wall", "base_color": [0.72, 0.84, 0.95, 0.34], "roughness": 0.06, "metallic": 0.05,
         "alpha_mode": "BLEND", "double_sided": True, "textures": {"base": "rn_glass"}},
        # 5: glossy dark pillar / mullions
        {"name": "pillar_gloss", "base_color": [0.16, 0.17, 0.21, 1.0], "roughness": 0.22, "metallic": 0.55,
         "alpha_mode": "OPAQUE"},
        # 6: normal-mapped curved skin bust (local-light bump terminator + specular curve stress)
        {"name": "bust_skin", "base_color": [0.78, 0.64, 0.56, 1.0], "roughness": 0.42, "alpha_mode": "OPAQUE",
         "textures": {"normal": "rn_bump_nrm"}},
        # 7: feathered hair cards over bust
        {"name": "bust_hair", "base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.65, "alpha_mode": "BLEND",
         "double_sided": True, "textures": {"base": "rn_hair", "normal": "rn_bump_nrm"}},
        # 8: back-corridor emissive accent strip (visible through glass wall)
        {"name": "emissive_strip", "base_color": [0.25, 0.65, 1.0, 1.0], "emissive": [1.6, 2.8, 4.5],
         "roughness": 0.3, "alpha_mode": "OPAQUE"},
    ]
    meshes = {
        "cube0": [make_cube_face(0)],
        "cube1": [make_cube_face(1)],
        "cube2": [make_cube_face(2)],
        "cube3": [make_cube_face(3)],
        "cube4": [make_cube_face(4)],
        "cube5": [make_cube_face(5)],
        "bust_head": [make_sphere_face(6, radius=0.42, stacks=24, slices=32)],
        "bust_torso": [make_sphere_face(6, radius=0.52, stacks=20, slices=28)],
        "bust_hair": [make_hair_stack_mesh(7, layers=6, nx=6, ny=8, sx=0.72, sy=0.88, spacing=0.03, rigged=False)],
        "cube8": [make_cube_face(8)],
    }
    objects = [
        # Split glossy / mid-rough dark floor
        {"name": "FloorGlossy", "mesh": "cube0", "matrix": box_matrix([ox - 7.0, oy - 6.0, oz - 0.25], [ox + 7.5, oy + 0.0, oz])},
        {"name": "FloorRough",  "mesh": "cube1", "matrix": box_matrix([ox - 7.0, oy + 0.0, oz - 0.25], [ox + 7.5, oy + 6.0, oz])},
        # Closed dark ceiling + rear + front + outer hallway walls
        {"name": "Ceiling",     "mesh": "cube2", "matrix": box_matrix([ox - 7.0, oy - 6.0, oz + 5.2], [ox + 7.5, oy + 6.0, oz + 5.6])},
        {"name": "BackWall",    "mesh": "cube2", "matrix": box_matrix([ox + 7.2, oy - 6.0, oz - 0.2], [ox + 7.6, oy + 6.0, oz + 5.4])},
        {"name": "FrontWall",   "mesh": "cube2", "matrix": box_matrix([ox - 7.4, oy - 6.0, oz - 0.2], [ox - 7.0, oy + 6.0, oz + 5.4])},
        {"name": "LeftOuter",   "mesh": "cube2", "matrix": box_matrix([ox - 7.0, oy + 5.6, oz - 0.2], [ox + 7.5, oy + 6.0, oz + 5.4])},
        # Right rough metallic wall
        {"name": "RightMetal",  "mesh": "cube3", "matrix": box_matrix([ox - 7.0, oy - 6.0, oz - 0.2], [ox + 7.5, oy - 5.6, oz + 5.4])},
        # Left glass wall dividing main lounge from lit side corridor (y = +3.2)
        {"name": "GlassWallA",  "mesh": "cube4", "matrix": box_matrix([ox - 3.0, oy + 3.16, oz + 0.05], [ox + 1.8, oy + 3.24, oz + 4.4])},
        {"name": "GlassWallB",  "mesh": "cube4", "matrix": box_matrix([ox + 2.1, oy + 3.16, oz + 0.05], [ox + 6.4, oy + 3.24, oz + 4.4])},
        {"name": "GlassMull0",  "mesh": "cube5", "matrix": box_matrix([ox + 1.8, oy + 3.08, oz], [ox + 2.1, oy + 3.32, oz + 5.2])},
        {"name": "GlassHeader", "mesh": "cube5", "matrix": box_matrix([ox - 3.2, oy + 3.08, oz + 4.4], [ox + 6.6, oy + 3.32, oz + 5.2])},
        # Emissive accent strip in corridor behind glass
        {"name": "CorridorLED", "mesh": "cube8", "matrix": box_matrix([ox - 1.5, oy + 5.45, oz + 1.8], [ox + 5.5, oy + 5.58, oz + 2.05])},
        # Structural pillars & ceiling baffles (partial light occlusion -> ReSTIR visibility noise)
        {"name": "PillarA",     "mesh": "cube5", "matrix": box_matrix([ox + 0.6, oy - 2.6, oz], [ox + 1.15, oy - 2.05, oz + 5.2])},
        {"name": "PillarB",     "mesh": "cube5", "matrix": box_matrix([ox + 3.4, oy - 1.4, oz], [ox + 4.0, oy - 0.8, oz + 5.2])},
        {"name": "AlcoveWall",  "mesh": "cube2", "matrix": box_matrix([ox + 3.8, oy + 0.6, oz], [ox + 4.15, oy + 3.1, oz + 4.2])},
        {"name": "BeamA",       "mesh": "cube5", "matrix": box_matrix([ox + 0.5, oy - 5.6, oz + 4.35], [ox + 1.0, oy + 3.1, oz + 5.2])},
        {"name": "BeamB",       "mesh": "cube5", "matrix": box_matrix([ox + 3.6, oy - 5.6, oz + 4.35], [ox + 4.1, oy + 3.1, oz + 5.2])},
        # Central normal-mapped bust + feathered hair
        {"name": "BustTorso",   "mesh": "bust_torso", "matrix": translate(ox + 1.6, oy - 0.1, oz + 0.85) @ scale(0.95, 1.05, 1.35)},
        {"name": "BustHead",    "mesh": "bust_head",  "matrix": translate(ox + 1.6, oy - 0.1, oz + 1.85)},
        {"name": "BustHair",    "mesh": "bust_hair",  "matrix": translate(ox + 1.6, oy - 0.1, oz + 1.85) @ facing_cam_rot()},
    ]

    # 18 competing local lights (14 point lights + 4 gobo projectors) at varying occlusion & color
    lights = []
    pt_specs = [
        (-2.2, -3.5, 3.8, [1.00, 0.72, 0.48], 1.15, 11.0),
        (-1.0,  1.6, 3.6, [0.55, 0.82, 1.00], 1.05, 11.0),
        ( 0.2, -0.4, 3.9, [1.00, 0.92, 0.82], 1.25, 12.0),
        ( 1.9, -3.9, 2.8, [1.00, 0.42, 0.75], 1.20, 10.0),
        ( 2.4,  1.8, 3.4, [0.45, 0.95, 0.85], 1.10, 10.5),
        ( 4.6, -3.2, 3.6, [0.95, 0.80, 0.55], 1.15, 11.0),
        ( 5.4, -0.2, 2.6, [0.65, 0.72, 1.00], 0.95, 10.0),
        ( 6.0,  2.2, 3.4, [1.00, 0.55, 0.35], 0.90,  9.5),
        # Corridor lights behind left glass wall
        (-0.5,  4.4, 3.2, [0.35, 0.75, 1.00], 1.35,  9.0),
        ( 2.8,  4.5, 3.0, [1.00, 0.45, 0.85], 1.30,  9.0),
        ( 5.2,  4.4, 3.2, [0.55, 1.00, 0.75], 1.10,  9.0),
        # Low accent / floor bounce lights
        ( 0.8, -4.6, 1.1, [1.00, 0.62, 0.30], 0.85,  8.5),
        ( 3.2, -4.6, 1.2, [0.45, 0.70, 1.00], 0.85,  8.5),
        ( 2.5, -1.9, 1.8, [0.95, 0.85, 0.70], 0.75,  8.0),
    ]
    for i, (lx, ly, lz, col, inten, rad) in enumerate(pt_specs):
        lights.append({
            "name": f"RnPt_{i:02d}", "type": "point",
            "matrix": translate(ox + lx, oy + ly, oz + lz) @ scale(0.2, 0.2, 0.2),
            "color": col, "intensity": inten, "radius": rad, "falloff": 0.5,
        })
    proj_specs = [
        (-1.2, -1.5, 4.1, [ 1.6, -0.1, 1.2], [1.00, 0.88, 0.74], 1.35, 12.0, 0.75),
        ( 2.8,  0.9, 4.1, [ 0.8, -2.2, 0.3], [0.60, 0.82, 1.00], 1.25, 12.0, 0.72),
        ( 4.8, -2.5, 4.1, [ 1.6, -0.2, 1.4], [1.00, 0.58, 0.80], 1.15, 12.0, 0.70),
        ( 0.4,  2.4, 4.0, [ 4.5, -1.5, 0.4], [0.78, 0.96, 0.82], 1.10, 12.0, 0.74),
    ]
    for i, (px, py, pz, tgt, col, inten, rad, pfov) in enumerate(proj_specs):
        p_pos = [ox + px, oy + py, oz + pz]
        p_tgt = [ox + tgt[0], oy + tgt[1], oz + tgt[2]]
        lights.append({
            "name": f"RnProj_{i:02d}", "type": "spot",
            "matrix": spot_matrix(p_pos, p_tgt),
            "color": col, "intensity": inten, "radius": rad, "falloff": 0.5,
            "fov": pfov, "focus": 0.0, "ambiance": 0.0, "gobo": "rn_gobo",
        })

    rot_q = look_quat(eye, target)
    scene = {
        "name": "rt_noise_indoor",
        "seconds": 2.0,
        "track_hz": 30.0,
        "textures": textures,
        "materials": materials,
        "meshes": meshes,
        "objects": objects,
        "lights": lights,
        "sun": SKY_ENV_DIM,
        "camera": {"keys": [{"t": 0.0, "pos": eye, "rot": rot_q, "fov": fov}]},
    }
    path = {
        "format": "slipstream-bench-path",
        "version": 1,
        "keys": [
            {"t": 0.00, "pos": eye, "rot": rot_q, "fov": fov, "segment": "settle"},
            {"t": 0.60, "pos": eye, "rot": rot_q, "fov": fov, "segment": "indoor_noise", "still": 32},
            {"t": 1.20, "pos": eye, "rot": rot_q, "fov": fov, "segment": "indoor_noise"},
        ],
    }
    return scene, path, {"eye": eye, "target": target, "fov": fov}


def build_mega_scene():
    """Single-launch skybox mega-capture stacking all 11 isolated bays vertically in one viewer run.

    Bays 1-7 run first at unmodified profile defaults (Z = 200..4100 m), followed by live-toggled
    upgrade bays (avatar_on_light, gfx_upgrade, water_optical at Z = 20 m, and rain_fx last at
    Z = 6050 m) so one launch per profile validates every rendering subsystem with zero cross-bay
    state leakage. Keep rig_crowd standalone (--scenes rig_crowd) so animated armatures do not
    inflate skinning/prepass timings in static bays.
    """
    bays = [
        ("edge",            lambda: build_edge_scene([128.0, 128.0, 200.0])),
        ("light_part",      lambda: build_light_part_scene([128.0, 128.0, 850.0], enclosed=True)),
        ("hair_head",       lambda: build_hair_head_scene([128.0, 128.0, 1500.0], enclosed=True)),
        ("crowd",           lambda: build_crowd_scene([128.0, 128.0, 2150.0])),
        ("fill",            lambda: build_fill_scene([128.0, 128.0, 2800.0])),
        ("shadow_contact",  lambda: build_shadow_contact_scene([128.0, 128.0, 3450.0])),
        ("proj_fixture",    lambda: build_proj_fixture_scene([128.0, 128.0, 4100.0], enclosed=True)),
        ("avatar_on_light", lambda: build_avatar_on_light_scene([128.0, 128.0, 4750.0])),
        ("gfx_upgrade",     lambda: build_gfx_upgrade_scene([128.0, 128.0, 5400.0])),
        ("water_optical",   lambda: build_water_optical_scene([128.0, 128.0, 20.0], mega_sun=True)),
        ("rain_fx",         lambda: build_rain_fx_scene([128.0, 128.0, 6050.0])),
    ]
    textures, tex_seen = [], set()
    materials, meshes, objects, skins, armatures, lights, particles = [], {}, [], [], [], [], []
    all_keys = []
    mega_meta = {"bays": {}}
    mega_water = None
    t_cursor = 0.0
    for bname, fn in bays:
        sc, pth, meta = fn()
        if sc.get("water") and mega_water is None:
            mega_water = sc["water"]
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
                          "RenderVKAlphaMBOIT": 3, "RenderVKBlendSplitFront": 2,
                          "RenderVKReSTIRFixtureSize": 1.5,
                          "WeatherEnabled": 0, "BenchFreezeStills": 1}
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
        "water": mega_water,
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
    "shadow_contact": build_shadow_contact_scene,
    "proj_fixture": build_proj_fixture_scene,
    "avatar_on_light": build_avatar_on_light_scene,
    "gfx_upgrade": build_gfx_upgrade_scene,
    "water_optical": build_water_optical_scene,
    "rain_fx": build_rain_fx_scene,
    "rig_crowd": build_rig_crowd_scene,
    "rt_noise": build_rt_noise_scene,
}

SCENE_GROUPS = {
    "gfx": ["avatar_on_light", "gfx_upgrade", "water_optical", "rain_fx"],
}


def expand_scenes(raw_list):
    out = []
    for s in raw_list:
        for item in SCENE_GROUPS.get(s, [s]):
            if item not in out:
                out.append(item)
    return out


def stipple_score(rgb_crop):
    """High-frequency salt-and-pepper stipple energy: mean |luma - 3x3_neighbor_mean|."""
    if rgb_crop.shape[0] < 4 or rgb_crop.shape[1] < 4:
        return 0.0
    luma = (0.299 * rgb_crop[:, :, 0] + 0.587 * rgb_crop[:, :, 1] + 0.114 * rgb_crop[:, :, 2]).astype(np.float32)
    nbr = (
        luma[:-2, :-2] + luma[:-2, 1:-1] + luma[:-2, 2:]
        + luma[1:-1, :-2] + luma[1:-1, 2:]
        + luma[2:, :-2] + luma[2:, 1:-1] + luma[2:, 2:]
    ) * (1.0 / 8.0)
    hf = np.abs(luma[1:-1, 1:-1] - nbr)
    return round(float(np.mean(hf)), 3), round(float(np.percentile(hf, 95)), 3)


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
        cp = {k: round(passes[k]["avg"], 3) for k in CORE_PASS_KEYS if k in passes and passes[k].get("n")}
        out[name] = {
            "frame_p50": round(seg.get("frame_ms", {}).get("p50", 0.0), 3),
            "gpu_avg": round(seg.get("gpu_ms", {}).get("avg", 0.0), 3),
            "gpu_p95": round(seg.get("gpu_ms", {}).get("p95", 0.0), 3),
            "alpha_sum_ms": round(sum(ap.values()), 3),
            "alpha_passes": ap,
            "core_passes": cp,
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
            extra_flags = ["--set", "BenchFreezeStills", "0"] if sc in ("rt_noise", "rain_fx") else []
            rc = launch_viewer(viewer, [
                "--bench", cap_dir, "--bench-path", path_file, "--bench-loops", "1", "--bench-report", still_rep,
            ] + prof_flags + extra_flags, home_dir)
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
                        r_rmask = project_rect(bay_meta["eye"], bay_meta["target"], bay_meta["fov"],
                                               bay_meta["tiles"]["11_mask_vs_blend_lace"]["corners"], w, h)
                        if r_rmask:
                            x0, y0, x1, y1 = r_rmask
                            xm = (x0 + x1) // 2
                            crop = im0[y0:y1, x0:max(x0 + 1, xm)].astype(np.float32)
                            # Left half is rigged gold alpha-mask (1.0, 0.85, 0.15) over neutral checker.
                            gold_excess = float(np.mean(0.5 * (crop[:, :, 0] + crop[:, :, 1]) - crop[:, :, 2]))
                            bchk["rigged_mask_gold_excess"] = round(gold_excess, 2)
                            record_assert(f"{prof}/edge/rigged_mask_visbuf_occl2", gold_excess >= 20.0,
                                          f"gold_minus_blue={gold_excess:.2f}")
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
                        if "pfog_dome_corners" in bay_meta:
                            r_pf = project_rect(bay_meta["eye"], bay_meta["target"], bay_meta["fov"], bay_meta["pfog_dome_corners"], w, h)
                            if r_pf:
                                x0, y0, x1, y1 = r_pf
                                crop = ia[y0:y1, x0:x1].astype(np.float32)
                                mr, mg, mb = float(np.mean(crop[:, :, 0])), float(np.mean(crop[:, :, 1])), float(np.mean(crop[:, :, 2]))
                                ml = (mr + mg + mb) / 3.0
                                bchk["pfog_dome_rgb"] = [round(mr, 1), round(mg, 1), round(mb, 1)]
                                record_assert(f"{prof}/light_part/pfog_dome_luminous",
                                              ml >= 100.0 and (mg - mr) >= -8.0,
                                              f"rgb=({mr:.1f},{mg:.1f},{mb:.1f}) luma={ml:.1f}")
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
                    elif bay_name == "shadow_contact" and "q1_med" in bsegs:
                        im_q1 = read_png_rgb(bsegs["q1_med"])
                        h, w, _ = im_q1.shape
                        r_chk = project_rect(bay_meta["eye"], bay_meta["target"], bay_meta["fov"],
                                             bay_meta["cheek_penumbra"], w, h)
                        if r_chk:
                            x0, y0, x1, y1 = r_chk
                            m1, p95_1 = stipple_score(im_q1[y0:y1, x0:x1])
                            bchk["q1_cheek_stipple"] = {"mean": m1, "p95": p95_1}
                            record_assert(f"{prof}/shadow_contact/q1_no_stipple", p95_1 < 6.0,
                                          f"cheek_hf mean={m1}, p95={p95_1}")
                            if "q3_pcss" in bsegs:
                                im_q3 = read_png_rgb(bsegs["q3_pcss"])
                                m3, p95_3 = stipple_score(im_q3[y0:y1, x0:x1])
                                bchk["q3_cheek_stipple"] = {"mean": m3, "p95": p95_3}
                                record_assert(f"{prof}/shadow_contact/q3_no_stipple", p95_3 < 8.0,
                                              f"cheek_hf mean={m3}, p95={p95_3}")
                    elif bay_name == "proj_fixture" and "fix_on" in bsegs:
                        im_on = read_png_rgb(bsegs["fix_on"])
                        h, w, _ = im_on.shape

                        def roi_luma(img, key):
                            r = project_rect(bay_meta["eye"], bay_meta["target"], bay_meta["fov"], bay_meta[key], w, h)
                            if not r:
                                return None
                            x0, y0, x1, y1 = r
                            return round(float(np.mean(img[y0:y1, x0:x1])), 2)

                        h_out = roi_luma(im_on, "housed_outer")
                        b_out = roi_luma(im_on, "bare_outer")
                        h_sh = roi_luma(im_on, "housed_real_shadow")
                        b_sh = roi_luma(im_on, "bare_shadow_ref")
                        h_ctr = roi_luma(im_on, "housed_center")
                        bchk["fix_on"] = {
                            "housed_outer": h_out, "bare_outer": b_out,
                            "housed_real_shadow": h_sh, "bare_shadow_ref": b_sh,
                            "housed_center": h_ctr,
                        }
                        if h_sh is not None and b_sh is not None:
                            drop = round(b_sh - h_sh, 2)
                            record_assert(f"{prof}/proj_fixture/real_caster_shadow_intact", drop >= 20.0,
                                          f"bare_ref={b_sh} housed_shadow={h_sh} drop={drop}")
                        if prof == "raster":
                            if h_out is not None and b_out is not None:
                                gap = round(b_out - h_out, 2)
                                record_assert(f"{prof}/proj_fixture/no_fixture_cutout",
                                              h_out >= 35.0 and abs(gap) < 12.0,
                                              f"housed_outer={h_out} bare_outer={b_out} delta={gap}")
                            if "fix_off" in bsegs:
                                im_off = read_png_rgb(bsegs["fix_off"])
                                h_out_off = roi_luma(im_off, "housed_outer")
                                bchk["fix_off_housed_outer"] = h_out_off
                                if h_out is not None and h_out_off is not None:
                                    repro = round(h_out - h_out_off, 2)
                                    record_assert(f"{prof}/proj_fixture/bug_repro_verified", repro >= 25.0,
                                                  f"fix_on={h_out} fix_off={h_out_off} delta={repro}")
                        elif h_ctr is not None:
                            record_assert(f"{prof}/proj_fixture/housed_center_lit", h_ctr >= 35.0,
                                          f"housed_center={h_ctr}")
                    elif bay_name == "rt_noise":
                        for nrec in jr.get("noise", []):
                            if nrec.get("segment") == "indoor_noise":
                                psnr = round(float(nrec.get("psnr_db", 0.0)), 2)
                                tvar = round(float(nrec.get("temporal_variance", 0.0)), 6)
                                mvar = round(float(nrec.get("max_pixel_variance", 0.0)), 5)
                                bchk["indoor_noise"] = {
                                    "psnr_db": psnr, "temporal_variance": tvar, "max_pixel_variance": mvar,
                                    "frames": int(nrec.get("frames", 0)),
                                }
                                record_assert(f"{prof}/rt_noise/psnr_finite", psnr > 15.0,
                                              f"psnr={psnr} dB, tvar={tvar}, max_var={mvar}")
                    elif bay_name == "avatar_on_light" and "point_on" in bsegs:
                        im_on = read_png_rgb(bsegs["point_on"])
                        h, w, _ = im_on.shape

                        def al_luma(img, key):
                            r = project_rect(bay_meta["eye"], bay_meta["target"], bay_meta["fov"], bay_meta[key], w, h)
                            if not r:
                                return None
                            x0, y0, x1, y1 = r
                            return round(float(np.mean(img[y0:y1, x0:x1])), 2)

                        p_sh = al_luma(im_on, "point_shadow")
                        p_ref = al_luma(im_on, "point_lit_ref")
                        s_sh = al_luma(im_on, "spot_shadow")
                        s_ref = al_luma(im_on, "spot_lit_ref")
                        bchk["point_on"] = {
                            "point_shadow": p_sh, "point_lit_ref": p_ref,
                            "spot_shadow": s_sh, "spot_lit_ref": s_ref,
                        }
                        if p_sh is not None and p_ref is not None:
                            p_drop = round(p_ref - p_sh, 2)
                            record_assert(f"{prof}/avatar_on_light/point_avatar_shadow_present", p_drop >= 15.0,
                                          f"lit_ref={p_ref} shadow={p_sh} drop={p_drop}")
                        if s_sh is not None and s_ref is not None:
                            s_drop = round(s_ref - s_sh, 2)
                            record_assert(f"{prof}/avatar_on_light/spot_avatar_shadow_present", s_drop >= 15.0,
                                          f"lit_ref={s_ref} shadow={s_sh} drop={s_drop}")
                        if prof == "raster" and "point_off" in bsegs:
                            im_off = read_png_rgb(bsegs["point_off"])
                            p_sh_off = al_luma(im_off, "point_shadow")
                            bchk["point_off_shadow"] = p_sh_off
                            if p_sh is not None and p_sh_off is not None:
                                gain = round(p_sh_off - p_sh, 2)
                                record_assert(f"{prof}/avatar_on_light/raster_point_cube_active", gain >= 15.0,
                                              f"point_off={p_sh_off} point_on={p_sh} delta={gain}")
                    elif bay_name == "gfx_upgrade" and all(k in bsegs for k in ("gtao_ssr0", "cortao_ssr0", "cortao_ssr1", "cortao_ssr2")):
                        im_g0 = read_png_rgb(bsegs["gtao_ssr0"])
                        im_c0 = read_png_rgb(bsegs["cortao_ssr0"])
                        im_c1 = read_png_rgb(bsegs["cortao_ssr1"])
                        im_c2 = read_png_rgb(bsegs["cortao_ssr2"])
                        h, w, _ = im_g0.shape
                        d_ao = diff_arrays(im_g0, im_c0)
                        d_s1 = diff_arrays(im_c0, im_c1)
                        d_s2 = diff_arrays(im_c1, im_c2)
                        bchk["gtao_vs_cortao_pure"] = d_ao
                        bchk["ssr0_vs_ssr1_pure"] = d_s1
                        bchk["ssr1_vs_ssr2_pure"] = d_s2
                        mean_c = float(np.mean(im_c0))
                        bchk["cortao_mean_luma"] = round(mean_c, 2)
                        record_assert(f"{prof}/gfx_upgrade/cortao_valid_output", 40.0 <= mean_c <= 220.0,
                                      f"cortao_luma={mean_c:.1f}, gtao_vs_cortao_mean={d_ao['mean']}")
                        r_cr = project_rect(bay_meta["eye"], bay_meta["target"], bay_meta["fov"], bay_meta["ao_crease"], w, h)
                        r_op = project_rect(bay_meta["eye"], bay_meta["target"], bay_meta["fov"], bay_meta["ao_open_ref"], w, h)
                        if r_cr and r_op:
                            l_cr = float(np.mean(im_c0[r_cr[1]:r_cr[3], r_cr[0]:r_cr[2]]))
                            l_op = float(np.mean(im_c0[r_op[1]:r_op[3], r_op[0]:r_op[2]]))
                            bchk["cortao_crease_luma"] = round(l_cr, 2)
                            bchk["cortao_open_luma"] = round(l_op, 2)
                            record_assert(f"{prof}/gfx_upgrade/cortao_crease_occluded", (l_op - l_cr) >= 8.0,
                                          f"open={l_op:.1f} crease={l_cr:.1f} drop={l_op - l_cr:.1f}")
                        if prof == "raster":
                            r_gl = project_rect(bay_meta["eye"], bay_meta["target"], bay_meta["fov"],
                                                bay_meta["glossy_refl_l"], w, h)
                            if r_gl:
                                x0, y0, x1, y1 = r_gl
                                r0 = float(np.mean(im_c0[y0:y1, x0:x1, 0].astype(np.float32) - im_c0[y0:y1, x0:x1, 2].astype(np.float32)))
                                r1 = float(np.mean(im_c1[y0:y1, x0:x1, 0].astype(np.float32) - im_c1[y0:y1, x0:x1, 2].astype(np.float32)))
                                bchk["glossy_ssr0_red_minus_blue"] = round(r0, 2)
                                bchk["glossy_ssr1_red_minus_blue"] = round(r1, 2)
                                record_assert(f"{prof}/gfx_upgrade/glossy_ssr1_reflects_pillar", (r1 - r0) >= 3.0,
                                              f"ssr0={r0:.2f} ssr1={r1:.2f} gain={r1 - r0:+.2f}")
                            r_gr = project_rect(bay_meta["eye"], bay_meta["target"], bay_meta["fov"],
                                                bay_meta["glossy_refl_r"], w, h)
                            if r_gr:
                                x0, y0, x1, y1 = r_gr
                                rr1 = float(np.mean(im_c1[y0:y1, x0:x1, 0].astype(np.float32) - im_c1[y0:y1, x0:x1, 2].astype(np.float32)))
                                rr2 = float(np.mean(im_c2[y0:y1, x0:x1, 0].astype(np.float32) - im_c2[y0:y1, x0:x1, 2].astype(np.float32)))
                                bchk["rough_ssr1_red_minus_blue"] = round(rr1, 2)
                                bchk["rough_ssr2_red_minus_blue"] = round(rr2, 2)
                                record_assert(f"{prof}/gfx_upgrade/glossy_ssr2_reflects_rough_floor", (rr2 - rr1) >= 2.0,
                                              f"ssr1={rr1:.2f} ssr2={rr2:.2f} gain={rr2 - rr1:+.2f}")
                    elif bay_name == "water_optical" and all(k in bsegs for k in ("water_opt_off", "water_opt_on")):
                        iw0 = read_png_rgb(bsegs["water_opt_off"])
                        iw1 = read_png_rgb(bsegs["water_opt_on"])
                        h, w, _ = iw0.shape
                        dw = diff_arrays(iw0, iw1)
                        bchk["water_opt_off_vs_on"] = dw
                        mean_w = float(np.mean(iw1))
                        bchk["water_mean_luma"] = round(mean_w, 2)
                        record_assert(f"{prof}/water_optical/water_rendered", 25.0 <= mean_w <= 235.0,
                                      f"mean_luma={mean_w:.1f}, off_vs_on_mean={dw['mean']} max={dw['max']}")
                        record_assert(f"{prof}/water_optical/water_optical_active", dw["max"] >= 4,
                                      f"off_vs_on mean={dw['mean']} p99={dw['p99']} max={dw['max']}")
                    elif bay_name == "rain_fx" and all(k in bsegs for k in ("rain_fx0", "rain_fx1", "rain_fx2")):
                        ir0 = read_png_rgb(bsegs["rain_fx0"])
                        ir1 = read_png_rgb(bsegs["rain_fx1"])
                        ir2 = read_png_rgb(bsegs["rain_fx2"])
                        d01 = diff_arrays(ir0, ir1)
                        d12 = diff_arrays(ir1, ir2)
                        bchk["rain_fx0_vs_1"] = d01
                        bchk["rain_fx1_vs_2"] = d12
                        mean_r = float(np.mean(ir2))
                        bchk["rain_fx2_mean_luma"] = round(mean_r, 2)
                        record_assert(f"{prof}/rain_fx/rain_fx_valid_output", 12.0 <= mean_r <= 235.0,
                                      f"mean_luma={mean_r:.1f}, d01={d01['mean']} d12={d12['mean']}")
                        record_assert(f"{prof}/rain_fx/rain_fx_modes_active", d01["max"] >= 3 or d12["max"] >= 3,
                                      f"fx0->fx1 max={d01['max']}, fx1->fx2 max={d12['max']}")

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
        cmd_make(args.out, expand_scenes([s for s in args.scenes.split(",") if s]))
    elif args.cmd == "run":
        cmd_run(args.viewer, args.out, expand_scenes([s for s in args.scenes.split(",") if s]),
                [p for p in args.profiles.split(",") if p], args.loops)
    elif args.cmd == "compare":
        cmd_compare(args.dir_a, args.dir_b)


if __name__ == "__main__":
    main()
