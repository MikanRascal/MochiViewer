"""Split transparency's volume noise: no screen-column structure (#1678).

The owner saw faint window glass (a non-front layer, lit by the volume) crawl in VERTICAL BARS that alternated
direction column by column. Two lattice-structured noise sources in stage A (clean_bs_volume.frag) did that:
  * the per-cell light pick's sequence (bsSeq) took its offset from the LOW 16 bits of x*p1 ^ y*p2 ^ z*p3 -- low bits
    of an odd-multiplier product are barely mixed, so down a column the offsets formed a ramp whose sign followed the
    column's parity; every cell then advanced by the same golden-ratio step and the choice crawled down one column and
    up the next;
  * the traced sun / projector discs took their IGN noise at the cell's lattice pixel (~24 px apart): IGN on a regular
    lattice is a stripe pattern, moved by the frame phase.
Guards: bsSeq's offset comes from a full-avalanche hash (bsCellHash, PCG3D), measured here to have no per-column drift
(and the old hash is measured to fail the same test, so the test can see the bug); the volume gives projNoisePx a
hashed per-cell position (CLEAN_NOISE_XY), defined before clean_draw_common.glsl is included.
"""
import re

NAME = "bs-volume-noise"
STAGE = "source"
DESCRIPTION = "split volume: per-cell sequences from a full-avalanche hash, no lattice-pixel IGN (no crawling column bars)"
GUARDS = "Faint glass crawling in vertical bars that alternate direction per column (#1678, owner report)."

M = 0xFFFFFFFF
SH = "indra/vkclean/shaders/"


def pcg3d(x, y, z):
    v = [(c * 1664525 + 1013904223) & M for c in (x & M, y & M, z & M)]
    v[0] = (v[0] + v[1] * v[2]) & M; v[1] = (v[1] + v[2] * v[0]) & M; v[2] = (v[2] + v[0] * v[1]) & M
    v = [c ^ (c >> 16) for c in v]
    v[0] = (v[0] + v[1] * v[2]) & M; v[1] = (v[1] + v[2] * v[0]) & M; v[2] = (v[2] + v[0] * v[1]) & M
    return v


def off_new(x, y, z):
    return (pcg3d(x, y, z)[0] >> 8) / 16777216.0


def off_old(x, y, z):
    h = ((x * 73856093) & M) ^ ((y * 19349663) & M) ^ ((z * 83492791) & M)
    return (h & 0xFFFF) / 65536.0


def column_drift(off, W=160, H=90, z=7):
    """Per column: the mean wrapped step of the offset down the column (the crawl's speed and sign under a common
    phase advance). Returns the RMS over columns: white offsets give ~0.29 / sqrt(H - 1) ~ 0.03; the old hash gave
    ~0.25 (every column a coherent ramp, the sign following the column)."""
    ms = []
    for x in range(W):
        s = 0.0
        for y in range(H - 1):
            d = off(x, y + 1, z) - off(x, y, z)
            d -= round(d)
            s += d
        ms.append(s / (H - 1))
    return (sum(m * m for m in ms) / len(ms)) ** 0.5


def run(ctx, result):
    def read(rel):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()

    bad = []
    vol = read(SH + "clean_bs_volume.frag")
    com = read(SH + "clean_bs_common.glsl")
    dc = read(SH + "clean_draw_common.glsl")
    # the shader hash is the one tested here
    if "uvec3 bsCellHash(ivec3 c)" not in com or "uvec3(c) * 1664525u + 1013904223u" not in com:
        bad.append("clean_bs_common.glsl: bsCellHash is not the PCG3D this check models")
    seq = vol[vol.find("float bsSeq("):]
    seq = seq[:seq.find("\n}") + 2]
    if "bsCellHash(c)" not in seq or "& 0xFFFFu" in seq:
        bad.append("bsSeq's per-cell offset is not from bsCellHash (a weak hash crawls in column bars)")
    i_def = vol.find("#define CLEAN_NOISE_XY")
    i_inc = vol.find('#include "clean_draw_common.glsl"')
    if i_def < 0 or i_inc < 0 or i_def > i_inc or "g_bs_noise = vec2(" not in vol:
        bad.append("the volume must give projNoisePx a hashed per-cell position (CLEAN_NOISE_XY before the include)")
    if "vec2 px = CLEAN_NOISE_XY;" not in dc:
        bad.append("projNoisePx no longer takes CLEAN_NOISE_XY")
    # the measurement: the new hash has no per-column drift; the old one did (the test sees the bug)
    w_new = column_drift(off_new)
    w_old = column_drift(off_old)
    if w_new > 0.06:
        bad.append("bsCellHash offsets drift down columns (RMS per-column mean step %.3f; white noise ~0.03)" % w_new)
    if w_old < 0.15:
        bad.append("the old hash no longer shows its column drift here (%.3f): the measurement is blind" % w_old)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("per-column drift RMS: new %.3f vs the old hash %.3f; hashed disc noise" % (w_new, w_old))
