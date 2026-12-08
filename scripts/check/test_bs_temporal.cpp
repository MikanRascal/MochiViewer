// Fixture for THE SPLIT VOLUME'S ACCUMULATION RULE (indra/vkclean/shaders/clean_bs_temporal.h, included as-is;
// scripts/check/checks/bs_temporal.py). Each case simulates cells of the translucency lighting volume (clean_bs_volume.frag)
// under the OLD rule (the cell centre every frame; a fixed 0.25 blend on ray-traced frames only, a plain trilinear
// history read) and the NEW one (a jittered point inside the cell; a running mean then the floor; the history over
// valid cells only):
//   SHADOW   a cell in a penumbra / behind a stochastic light pick (its per-frame value two-valued, p = 0.5, plus a
//            noisy radiance-cache term): the new rule's frame-to-frame RMS <= 0.6 x the old ray-traced one's, its mean
//            within 3 % of the truth -- and the old plain frames (no history at all) shown for reference;
//   LATTICE  a shadow edge across a row of cells at sub-cell positions: the converged cells hold their footprint's
//            lit fraction (the box average the trilinear read reconstructs smoothly) within 0.06, where the centre
//            point held 0 / 1 (the cell lattice drawn on a pane: up to 0.5 off);
//   JITTER   the per-cell sequence covers each axis uniformly (mean 0.5 +- 0.03 over 64 frames, every 1/8 bin hit);
//   EDGE     what each frame shows: a half-lit cell (a shadow plane through it, 17 orientations) flickers frame to frame
//            at <= 0.75 x a white-noise jitter's RMS (the steps have no near-integer small combination);
//   DISOCC   a history read where some of the 8 cells were culled (confidence 0): the old read darkened by the culled
//            share, the confidence-weighted one (premultiplied cells / the filtered confidence) returns the valid cells'
//            value exactly, with a partial history length; under BS_HIST_MIN_LEN it is rejected;
//   FRESH    the first frames are an exact running mean; the length caps at 1 / aMin;
//   CHANGE   a light switched off reaches 10 % of its old level within 25 frames at the default floor 0.1.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>
typedef uint32_t uint;
static float max(float a, float b) { return a > b ? a : b; }
static float min(float a, float b) { return a < b ? a : b; }
#include "clean_bs_temporal.h"

static int g_fail = 0;
static void check(bool ok, const char* what)
{
    if (!ok) { std::printf("FAIL: %s\n", what); g_fail = 1; }
}

// PCG3D as clean_bs_common.glsl bsCellHash
static void cellHash(int x, int y, int z, uint out[3])
{
    uint v[3] = {uint(x) * 1664525u + 1013904223u, uint(y) * 1664525u + 1013904223u, uint(z) * 1664525u + 1013904223u};
    v[0] += v[1] * v[2]; v[1] += v[2] * v[0]; v[2] += v[0] * v[1];
    for (int i = 0; i < 3; ++i) v[i] ^= v[i] >> 16u;
    v[0] += v[1] * v[2]; v[1] += v[2] * v[0]; v[2] += v[0] * v[1];
    for (int i = 0; i < 3; ++i) out[i] = v[i];
}

struct Stats { double mean, rms; };
static Stats stats(const std::vector<double>& v, size_t from)
{
    double m = 0.0;
    for (size_t i = from; i < v.size(); ++i) m += v[i];
    m /= double(v.size() - from);
    double s = 0.0;
    for (size_t i = from; i < v.size(); ++i) s += (v[i] - m) * (v[i] - m);
    return {m, std::sqrt(s / double(v.size() - from))};
}

int main()
{
    const float aMin = 0.1f;   // (the default RenderVKBlendSplitTemporal)
    // ---- SHADOW ----
    {
        std::mt19937 rng(7);
        std::uniform_real_distribution<float> U(0.f, 1.f);
        const double truth = 0.5 * 1.0 + 0.2;   // (two-valued sun / pick share + the cache term's mean)
        auto sample = [&]() { return double((U(rng) < 0.5f ? 1.f : 0.f) + 0.2f * (0.5f + U(rng))); };
        std::vector<double> oldRt, oldPlain, cur;
        double hOld = 0.0, hNew = 0.0;
        float nPrev = 0.f;
        for (int f = 0; f < 600; ++f)
        {
            const double x = sample();
            hOld = f == 0 ? x : hOld + (x - hOld) * 0.25;
            oldRt.push_back(hOld);
            oldPlain.push_back(sample());
            const float a = bsTemporalAlpha(nPrev, aMin);
            hNew = hNew + (x - hNew) * a;
            nPrev = bsHistLenNext(nPrev, aMin);
            cur.push_back(hNew);
        }
        const Stats so = stats(oldRt, 50), sp = stats(oldPlain, 50), sn = stats(cur, 50);
        std::printf("SHADOW: frame-to-frame RMS / mean -- old plain %.3f, old traced (0.25) %.3f, new (floor %.2f) %.3f;"
                    " new mean %.3f (truth %.3f)\n", sp.rms / truth, so.rms / truth, aMin, sn.rms / truth, sn.mean, truth);
        check(sn.rms <= 0.6 * so.rms, "SHADOW: the new rule is not quieter than the old traced blend by >= 40 %");
        check(std::fabs(sn.mean - truth) <= 0.03 * truth, "SHADOW: the accumulated mean is biased");
    }
    // ---- LATTICE + JITTER ----
    {
        const int cells = 24;
        double worstNew = 0.0, worstOld = 0.0;
        for (int c = 0; c < cells; ++c)
        {
            const double edge = 0.13 + 0.031 * c;   // (the edge's position inside cell c: lit to its left)
            uint h[3];
            cellHash(c, 5, 9, h);
            double acc = 0.0;
            float nPrev = 0.f;
            for (uint f = 0; f < 300u; ++f)
            {
                const float j = bsJitterAxis(h[0], f, BS_JIT_X);
                const double x = j < edge ? 1.0 : 0.0;
                const float a = bsTemporalAlpha(nPrev, aMin);
                acc += (x - acc) * a;
                nPrev = bsHistLenNext(nPrev, aMin);
            }
            // (the floor keeps ~10 frames: average the last 64 states as the eye does over a second)
            double avg = 0.0;
            for (uint f = 300u; f < 364u; ++f)
            {
                const float j = bsJitterAxis(h[0], f, BS_JIT_X);
                acc += ((j < edge ? 1.0 : 0.0) - acc) * aMin;
                avg += acc;
            }
            avg /= 64.0;
            worstNew = std::fmax(worstNew, std::fabs(avg - edge));
            worstOld = std::fmax(worstOld, std::fabs((0.5 < edge ? 1.0 : 0.0) - edge));
        }
        std::printf("LATTICE: worst |cell - its lit fraction| -- old centre point %.3f, new jittered %.3f\n", worstOld, worstNew);
        check(worstNew <= 0.06, "LATTICE: a jittered cell does not converge to its footprint's average");
        check(worstOld >= 0.3, "LATTICE: the old centre point no longer shows the lattice here (blind measurement)");
        bool ok = true;
        for (int c = 0; c < 64 && ok; ++c)
        {
            uint h[3];
            cellHash(c * 7, c * 3, c, h);
            const uint steps[3] = {BS_JIT_X, BS_JIT_Y, BS_JIT_Z};
            for (int ax = 0; ax < 3; ++ax)
            {
                double m = 0.0;
                int bins[8] = {};
                for (uint f = 0; f < 64u; ++f)
                {
                    const float j = bsJitterAxis(h[ax], f + 1000u * uint(c), steps[ax]);
                    if (!(j >= 0.f && j < 1.f)) ok = false;
                    m += j;
                    ++bins[int(j * 8.f) & 7];
                }
                m /= 64.0;
                if (std::fabs(m - 0.5) > 0.03) ok = false;
                for (int b = 0; b < 8; ++b) if (bins[b] == 0) ok = false;
            }
        }
        std::printf("JITTER: 64 cells x 3 axes x 64 frames -- %s\n", ok ? "uniform (mean 0.5 +- 0.03, every 1/8 bin)" : "NOT uniform");
        check(ok, "JITTER: the per-cell sequence does not cover the cell uniformly");
    }
    // ---- EDGE FLICKER ----
    // What the owner sees each frame (not the average): a static shadow PLANE through a cell (normals across all three
    // axes and diagonals, half the cell lit), the accumulated cell's frame-to-frame RMS once converged -- the jitter
    // turns the static step into a time-varying sample. Bounded below a white-noise jitter's (sqrt(p(1-p) a/(2-a))).
    {
        const int NO = 17;
        const double ns[NO][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 1, 0}, {1, 0, 1}, {0, 1, 1}, {1, 1, 1},
                                  {1, -1, 0}, {1, 0, -1}, {0, 1, -1}, {1, 1, -1}, {1, -1, 1}, {-1, 1, 1},
                                  {2, 1, 0}, {1, 2, 0}, {0, 1, 2}, {2, 0, 1}};
        double worst = 0.0;
        for (int o = 0; o < NO; ++o)
        {
            const double l = std::sqrt(ns[o][0] * ns[o][0] + ns[o][1] * ns[o][1] + ns[o][2] * ns[o][2]);
            for (int c = 0; c < 16; ++c)
            {
                uint h[3];
                cellHash(c, o, 3, h);
                double acc = 0.0;
                float nPrev = 0.f;
                std::vector<double> v;
                for (uint f = 0; f < 400u; ++f)
                {
                    const double x = bsJitterAxis(h[0], f, BS_JIT_X) - 0.5, y = bsJitterAxis(h[1], f, BS_JIT_Y) - 0.5,
                                 z = bsJitterAxis(h[2], f, BS_JIT_Z) - 0.5;
                    const double s = (x * ns[o][0] + y * ns[o][1] + z * ns[o][2]) / l;
                    acc += ((s < 0.0 ? 1.0 : 0.0) - acc) * bsTemporalAlpha(nPrev, aMin);
                    nPrev = bsHistLenNext(nPrev, aMin);
                    v.push_back(acc);
                }
                worst = std::fmax(worst, stats(v, 100).rms);
            }
        }
        const double white = std::sqrt(0.25 * aMin / (2.0 - aMin));
        std::printf("EDGE: a half-lit cell's frame-to-frame RMS, worst over 17 plane orientations x 16 cells %.3f "
                    "(white-noise jitter %.3f; the old centre point: 0, but 0.5 off its average)\n", worst, white);
        check(worst <= 0.75 * white, "EDGE: the jittered cell flickers within 25 % of a white-noise jitter (a near-rational "
                                     "combination of the Weyl steps)");
    }
    // ---- DISOCC ----
    // The cells are stored premultiplied by their confidence (n / N; culled 0): the plain trilinear read / the filtered
    // confidence. Valid cells hold 1.0 at mixed confidences (a fresh one 0.1, converged ones 1), the far slice culled.
    {
        const float fx = 0.3f, fy = 0.6f, fz = 0.45f;
        double oldV = 0.0, num = 0.0, den = 0.0;
        for (int i = 0; i < 8; ++i)
        {
            const bool culled = (i & 4) != 0;   // (the far slice's 4 cells behind a wall)
            const double v = culled ? 0.0 : 1.0;
            const float c = culled ? 0.f : bsConfidence(i == 1 ? 1.f : 50.f, aMin);
            const float wi = bsTriW(fx, fy, fz, i);
            oldV += wi * v;          // (the old plain read of unpremultiplied cells)
            num += wi * c * v;       // (the filtered premultiplied value)
            den += wi * c;           // (the filtered confidence)
        }
        const double newV = num / den;
        const float nEff = bsHistLenOf(float(den), aMin);
        std::printf("DISOCC: valid cells 1.0, the far slice culled -- old read %.3f, new %.3f (history length %.2f)\n",
                    oldV, newV, nEff);
        check(std::fabs(newV - 1.0) < 1e-6, "DISOCC: the confidence-weighted read is not exact");
        check(oldV < 0.7, "DISOCC: the old read no longer darkens here (blind measurement)");
        check(nEff >= BS_HIST_MIN_LEN && nEff < 10.f, "DISOCC: a half-culled read's history length is not partial");
        double sum = 0.0;
        for (int i = 0; i < 8; ++i) sum += bsTriW(fx, fy, fz, i);
        check(std::fabs(sum - 1.0) < 1e-6, "DISOCC: the trilinear weights do not sum to 1");
        check(bsHistLenOf(bsTriW(0.95f, 0.95f, 0.95f, 0) * bsConfidence(1.f, aMin), aMin) < BS_HIST_MIN_LEN,
              "DISOCC: a lone far fresh corner is not rejected");
        check(bsConfidence(1.f, 1.f) == 1.f && bsHistLenOf(bsConfidence(7.f, aMin), aMin) > 6.99f,
              "DISOCC: the confidence does not round-trip the history length");
    }
    // ---- FRESH ----
    {
        float nPrev = 0.f;
        double acc = 0.0, sum = 0.0;
        bool ok = true;
        for (int f = 0; f < 10; ++f)
        {
            const double x = double(f * f % 7);
            sum += x;
            acc += (x - acc) * bsTemporalAlpha(nPrev, aMin);
            nPrev = bsHistLenOf(bsConfidence(bsHistLenNext(nPrev, aMin), aMin), aMin);   // (stored as the confidence)
            if (std::fabs(acc - sum / double(f + 1)) > 1e-4) ok = false;
        }
        for (int f = 0; f < 50; ++f) nPrev = bsHistLenNext(nPrev, aMin);
        std::printf("FRESH: running mean over the first 10 frames %s; length capped at %.1f\n", ok ? "exact" : "WRONG", nPrev);
        check(ok, "FRESH: the first frames are not a running mean");
        check(std::fabs(nPrev - 10.f) < 1e-4, "FRESH: the history length does not cap at 1 / aMin");
        check(bsTemporalAlpha(0.f, aMin) == 1.f, "FRESH: no history must take this frame alone");
    }
    // ---- CHANGE ----
    {
        float nPrev = 0.f;
        double acc = 0.0;
        for (int f = 0; f < 100; ++f) { acc += (1.0 - acc) * bsTemporalAlpha(nPrev, aMin); nPrev = bsHistLenNext(nPrev, aMin); }
        int frames = 0;
        while (acc > 0.1 && frames < 1000) { acc += (0.0 - acc) * bsTemporalAlpha(nPrev, aMin); nPrev = bsHistLenNext(nPrev, aMin); ++frames; }
        std::printf("CHANGE: a light switched off reaches 10 %% in %d frames (floor %.2f)\n", frames, aMin);
        check(frames <= 25, "CHANGE: the volume lags a lighting change by more than 25 frames");
    }
    return g_fail;
}
