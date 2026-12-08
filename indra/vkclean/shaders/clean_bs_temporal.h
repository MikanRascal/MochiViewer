// vkclean -- SPLIT TRANSPARENCY: THE LIGHTING VOLUME'S ACCUMULATION RULE (clean_bs_volume.frag TEMPORAL; RenderVKBlendSplit).
// Shared by the shader and the CPU fixture scripts/check/test_bs_temporal.cpp (scripts/check/checks/bs_temporal.py), so
// the rule the check runs is the rule the GPU runs. Plain scalar code: GLSL and C++ alike.
//
// WHAT IT REPLACES (the owner's noisy hair / boxy windows, 2026-11-25): every cell was evaluated at its CENTRE, and its
// lighting blended with the reprojected previous build at a FIXED weight (0.25: ~7 frames) on ray-traced frames only:
//   * the centre point sampled discontinuous signals -- a shadow edge, a pane between a lit outside and a dark inside,
//     the radiance cache's 0.25 m cells found or not -- once per cell, the same way every frame: the trilinear read
//     drew the ~24 px cell lattice on large flat layers (windows: boxes);
//   * the per-frame terms (the jittered sun disc rays, the one stochastic local-light pick, the raw radiance-cache
//     cells) kept 0.38 of their per-frame deviation at a 0.25 weight, and ALL of it on plain frames (no history):
//     in shadow, where those terms are all the light there is, a strand or a pane flickered cell by cell;
//   * the history was a plain trilinear read: the opaque cull's zero cells (behind a wall, inside an avatar) were
//     averaged in -- dark trails as the camera or an avatar moved.
// THE RULE:
//   * each frame evaluates the cell at a JITTERED point inside it (bsJitterAxis: the cell's hash + a Weyl step per axis,
//     every axis in [0, 1)): the accumulated cell converges to the cell's AVERAGE light, which the trilinear
//     read reconstructs smoothly (no lattice), and every stochastic term converges with it;
//   * this frame's weight is a running mean while the history is short, then the floor aMin
//     (RenderVKBlendSplitTemporal): bsTemporalAlpha on the history length n (frames, capped at N = 1 / aMin:
//     bsHistLenNext);
//   * THE CONFIDENCE c = n / N (bsConfidence; 0 = a culled / never-written cell) is stored in cell 3's alpha and every
//     lighting value is stored PREMULTIPLIED by it. Every reader's ordinary trilinear read then divides by the
//     filtered alpha (clean_bs_common.glsl bsVolumeRead): the confidence-weighted mean of the cells around it -- the
//     culled cells' zeros drop out (no dark trails, no darkening next to a wall), and a fresh cell weighs less than
//     a converged one -- at the cost of the plain read (4 filtered loads; a valid-mask read cost 0.3-0.6 ms more at
//     4K, 7900 XTX). The history's length is the filtered confidence x N (bsHistLenOf); under BS_HIST_MIN_LEN
//     (a disocclusion) it is rejected: this frame alone.
#ifndef CLEAN_BS_TEMPORAL_H
#define CLEAN_BS_TEMPORAL_H

// The least (confidence-weighted) history length a read must carry, in frames (below it: no history).
const float BS_HIST_MIN_LEN = 0.25;

// This frame's weight in the blend with the history of length nPrev (frames; 0 = none).
float bsTemporalAlpha(float nPrev, float aMin)
{
    return max(aMin, 1.0 / (max(nPrev, 0.0) + 1.0));
}

// The history length stored with this frame's blended value: one more frame, capped where the weight reaches its floor.
float bsHistLenNext(float nPrev, float aMin)
{
    return min(max(nPrev, 0.0) + 1.0, 1.0 / max(aMin, 0.001));
}

// The confidence stored with a cell of history length n (cell 3's alpha; the lighting is premultiplied by it): n / N.
float bsConfidence(float n, float aMin)
{
    return min(max(n, 0.0) * max(aMin, 0.001), 1.0);
}
// The history length a filtered confidence stands for.
float bsHistLenOf(float c, float aMin)
{
    return max(c, 0.0) / max(aMin, 0.001);
}

// The trilinear weight of corner i (bit 0 x, bit 1 y, bit 2 z) at fraction (fx, fy, fz).
float bsTriW(float fx, float fy, float fz, int i)
{
    const float wx = (i & 1) != 0 ? fx : 1.0 - fx;
    const float wy = (i & 2) != 0 ? fy : 1.0 - fy;
    const float wz = (i & 4) != 0 ? fz : 1.0 - fz;
    return wx * wy * wz;
}

// One axis of the per-frame jitter inside a cell: the cell's own hash word h plus frame x the axis' Weyl step, in
// integers (2^32 x alpha) so it never quantises. In [0, 1). The steps -- frac(1 / plastic number) 0.8191725,
// frac(sqrt 7) 0.6457513, frac(e) 0.7182818 -- are irrational and rationally independent, chosen (the fixture's EDGE
// case, 17 plane orientations) so that no small integer combination of them lies near an integer: a shadow plane
// through a cell, seen along such a combination, would see a near-periodic lit / dark sequence and the accumulated
// cell would flicker. The first pick (plastic 1, golden, silver: golden + silver = 1.03) flickered 0.12 RMS on a
// half-lit cell along y + z; these 0.08 at worst. (Roberts' R3 second step, 1 / plastic^2 = 0.671 ~ 2 / 3, was lumpy
// on its own axis: the JITTER case.)
float bsJitterAxis(uint h, uint frame, uint step)
{
    return float((h + frame * step) >> 8u) * (1.0 / 16777216.0);
}
const uint BS_JIT_X = 3518319154u;
const uint BS_JIT_Y = 2773480762u;
const uint BS_JIT_Z = 3084996963u;

#endif   // CLEAN_BS_TEMPORAL_H
