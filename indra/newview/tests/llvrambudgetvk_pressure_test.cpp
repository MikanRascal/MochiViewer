/**
 * @file llvrambudgetvk_pressure_test.cpp
 * @brief The VRAM ladder under an EXTERNAL budget (2026-11-25, RTX 5090 log): another application
 *        took and returned ~7.7 GB about once a minute (VK_EXT_memory_budget 20 <-> 12.6 GB). The
 *        ladder ratcheted to 32-45 of 47 rungs and never climbed back while ~20 GB was free most
 *        of the time; a DLSS mode switch (a usage drop while the targets were re-created) was the
 *        only thing that brought it back. A synthetic trace drives the ladder state machine with a
 *        simple usage model (each rung frees its bytes after a delay, a restore re-adds them) and
 *        the real LLVramShareVK smoothing in the loop.
 *
 * Asserts: a short budget dip engages nothing; a long dip descends only as deep as the shortfall
 * needs (no render scale / sun / projector shadows for a few hundred MB); the ladder is back at 0
 * within tens of seconds of the budget returning, every cycle; a usage drop while targets are
 * re-created releases nothing; a real allocation failure still steps down on the same check;
 * the external budget drop is reported once per episode. BACKGROUND PAUSE (7): step-down only,
 * one reduction in flight when nothing lands, no restore while paused, the normal recovery after.
 *
 * Standalone (no viewer libraries; the ladder is pure CPU code):
 *   g++ -std=c++20 -O1 -I indra/newview/vkgfx indra/newview/tests/llvrambudgetvk_pressure_test.cpp \
 *       indra/newview/vkgfx/llvrambudgetvk.cpp -o /tmp/vram_pressure_test && /tmp/vram_pressure_test
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 * $/LicenseInfo$
 */

#include "llvrambudgetvk.h"

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>

// (the status text helpers llvrambudgetvk.cpp links against; unused here)
const char* vkMemCatName(uint32_t) { return "?"; }
const char* vkDrvBucketName(uint32_t) { return "?"; }

namespace
{
int g_fail = 0;
void check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++g_fail;
}

using B = LLVramBudgetVK;
constexpr uint64_t MB = 1ull << 20;
constexpr uint64_t GBf(double g) { return (uint64_t)(g * 1024.0) * MB; }

int firstOf(uint8_t step, int sub = -1)
{
    for (uint32_t i = 0; i < B::rungCount(); ++i)
        if (B::rung(i).step == step && (sub < 0 || B::rung(i).sub == (uint8_t)sub)) return (int)i;
    return -1;
}

// What each rung frees in this model (0 = the rung would change nothing: skipped). Roughly the
// 5090 session: textures and probes small, geometry / draw distance a few hundred MB, the shadow
// rungs more, render scale most of all (85% freed ~4.7 GB of targets + upscaler there).
uint64_t rungBytes(uint32_t r)
{
    const B::Rung& g = B::rung(r);
    switch (g.step)
    {
    case B::STEP_TEX_OFFSCREEN: return 80 * MB;
    case B::STEP_PROBES: return 40 * MB;
    case B::STEP_TEX_FAR: return 60 * MB;
    case B::STEP_GEOM_LOD: return 150 * MB;
    case B::STEP_FAR_SHADOWS: return 120 * MB;
    case B::STEP_FAR_DRAW: return 200 * MB;
    case B::STEP_RT:
        return g.sub == B::RT_BLAS_CAP ? 150 * MB : g.sub == B::RT_SHORT_RANGE ? 100 * MB
             : g.sub == B::RT_PROBE_TRACE_OFF ? 60 * MB : 0;
    case B::STEP_TEX_NEAR: return g.sub <= 8 ? 80 * MB : 50 * MB;
    case B::STEP_PROJ_SHADOWS: return 250 * MB;
    case B::STEP_SUN_SHADOWS: return 400 * MB;
    case B::STEP_RENDER_SCALE: return g.sub == 85 ? 2500 * MB : g.sub == 70 ? 1200 * MB : 900 * MB;
    default: return 0;   // avatar RT bands, rigged, mirrors: nothing to free in this scene
    }
}
// Seconds until an engaged rung's bytes are gone (geometry through the GC + a repack).
double freeDelay(uint32_t r)
{
    const uint8_t s = B::rung(r).step;
    if (s == B::STEP_GEOM_LOD || s == B::STEP_FAR_DRAW) return 8.0;
    if (s == B::STEP_TEX_OFFSCREEN || s == B::STEP_TEX_FAR || s == B::STEP_TEX_NEAR) return 2.0;
    return 1.0;
}

struct Sim
{
    B lad;
    LLVramShareVK share;
    double now = 1000.0;
    uint64_t full = 0;                            // usage with nothing held back
    std::function<uint64_t(double)> osAt;         // the driver's budget over time
    std::function<int64_t(double)> usageDelta;    // a transient on top of the model (0 = none)
    uint32_t fails = 0;
    uint64_t failBytes = 0;
    bool freed[B::kMaxRungs] = {};
    double changedAt[B::kMaxRungs] = {};
    uint32_t engagedPrev = 0;
    uint32_t maxEngaged = 0;
    uint64_t usage = 0;
    uint64_t os = 0;
    uint64_t (*bytesOf)(uint32_t) = rungBytes;   // what each rung frees in this scene
    uint32_t extNotes = 0;                        // takeExternalNote() episodes
    bool paused = false;                          // BACKGROUND PAUSE: Input::paused
    bool landsPaused = false;                     // ... and a reduction still lands (frees) meanwhile
    uint32_t hardDue = 0;                         // checks with hardStepDue() true

    uint64_t modelUsage() const
    {
        uint64_t u = full;
        for (uint32_t i = 0; i < B::rungCount(); ++i)
            if (freed[i]) u -= bytesOf(i);
        const int64_t d = usageDelta ? usageDelta(now) : 0;
        return (uint64_t)((int64_t)u + d);
    }
    // One check (the renderer runs one every 0.25-0.5 s).
    int tick()
    {
        // frees land after their delay; a restore re-adds within 0.5 s
        for (uint32_t i = 0; i < B::rungCount(); ++i)
        {
            const bool held = i < lad.engaged() && bytesOf(i) > 0;
            // (paused: no frame records the reduction / the re-add, unless landsPaused)
            const bool frames = !paused || landsPaused;
            if (frames && held && !freed[i] && now - changedAt[i] >= freeDelay(i)) freed[i] = true;
            if (frames && !held && freed[i] && now - changedAt[i] >= 0.5) freed[i] = false;
        }
        usage = modelUsage();
        os = osAt(now);
        LLVramShareVK::Input si;
        si.now = now;
        si.osBudget = os;
        si.usage = usage;
        si.pressured = lad.engaged() > 0u || lad.mode() != 0u;
        si.peersOn = false;   // (no peer files: this process alone on the GPU)
        const uint64_t share_cap = share.update(si);
        B::Input in;
        in.now = now;
        in.osBudget = os;
        in.shareCap = share_cap;
        in.usage = usage;
        in.allocFailures = fails;
        in.failBytes = failBytes;
        in.paused = paused;
        auto bytes = bytesOf;
        const int moved = lad.update(in, [bytes](uint32_t r) { return bytes(r) > 0; });
        if (lad.takeExternalNote()) ++extNotes;
        if (lad.hardStepDue(now)) ++hardDue;
        for (uint32_t i = std::min(engagedPrev, lad.engaged()); i < std::max(engagedPrev, lad.engaged()); ++i)
            changedAt[i] = now;
        engagedPrev = lad.engaged();
        maxEngaged = std::max(maxEngaged, lad.engaged());
        return moved;
    }
    // Run until t_end at the renderer's check cadence.
    void runUntil(double t_end, const std::function<void()>& each = {})
    {
        while (now < t_end)
        {
            tick();
            if (each) each();
            now += 0.25;
        }
    }
};

// The owner's trace: 20 GB, and every 60 s a 20 s dip to 12.6 GB (the game holding ~7.7 GB).
// Also a 1.5 s spike to `spike` in the middle of each high period (a load in the other app).
uint64_t ownerTrace(double t, double t0, int cycles, double spike)
{
    const double rel = t - t0;
    if (rel < 0.0 || rel >= 60.0 * cycles) return GBf(20.0);
    const double ph = rel - 60.0 * (double)(int)(rel / 60.0);
    if (ph >= 40.0) return GBf(12.6);
    if (ph >= 20.0 && ph < 21.5) return GBf(spike);
    return GBf(20.0);
}
bool g_trace = false;   // LADDER_TRACE=1: one line per second of scenario 3
} // namespace

int main()
{
    g_trace = std::getenv("LADDER_TRACE") != nullptr;
    const int proj = firstOf(B::STEP_PROJ_SHADOWS);
    const int sun = firstOf(B::STEP_SUN_SHADOWS);
    const int rs85 = firstOf(B::STEP_RENDER_SCALE, 85);
    const int rtrefl = firstOf(B::STEP_RT, B::RT_PROBE_TRACE_OFF);
    check(proj > 0 && sun > proj && rs85 > sun && rtrefl > 0 && rtrefl < proj,
          "table: RT reflections, projector, sun shadows, render scale are the last rungs, in that order");

    // ---- 1. short dips: 2 s to 9 GB once a minute, usage 8.6 GB (inside a 9 GB budget's
    //         reserve, not 97% of it) -- nothing is held back ----
    {
        Sim s;
        s.full = GBf(8.6);
        const double t0 = s.now;
        s.osAt = [t0](double t)
        {
            const double ph = (t - t0) - 60.0 * (double)(int)((t - t0) / 60.0);
            return ph >= 30.0 && ph < 32.0 ? GBf(9.0) : GBf(20.0);
        };
        bool instant = false;   // mode(): what yields invisibly (texture uploads) reacts at once
        s.runUntil(t0 + 300.0, [&]() { instant = instant || (s.lad.mode() == 2u && s.lad.stepMode() == 0u); });
        std::printf("     short dips: deepest %u/%u\n", s.maxEngaged, B::rungCount());
        check(s.maxEngaged == 0u, "short dips (2 s): no rung engaged");
        check(instant, "... while mode() (texture uploads pause, RT stops growing) reacts at once");
    }

    // ---- 2. the brief's figures: 7-8.6 GB used against 20 / 12.6 GB -- no pressure at all ----
    {
        Sim s;
        s.full = GBf(8.6);
        const double t0 = s.now;
        s.osAt = [t0](double t) { return ownerTrace(t, t0, 10, 9.0); };
        s.runUntil(t0 + 600.0);
        std::printf("     8.6 GB vs 20 / 12.6 GB: deepest %u/%u\n", s.maxEngaged, B::rungCount());
        check(s.maxEngaged == 0u, "8.6 GB under a 12.6 GB dip: nothing engaged (spikes ignored too)");
    }

    // ---- 3. the 5090 trace: full quality 11.5 GB (the process usage the ladder sees), dips to
    //         12.6 GB for 20 s every minute -- the dip needs ~0.7 GB, then recovery ----
    {
        Sim s;
        s.full = GBf(11.5);
        const double t0 = s.now;
        const int cycles = 10;
        // (the spike stays above usage: under it -- usage over 97% of the driver's budget --
        //  is an imminent failure, answered at once by design)
        s.osAt = [t0, cycles](double t) { return ownerTrace(t, t0, cycles, 11.9); };
        uint32_t worst_after = 0;        // the most rungs still held 35 s after a dip ended
        bool heavy = false;              // a projector / sun shadow / render scale rung engaged
        uint32_t deepest_dip = 0;
        bool ext_ok = true;      // while rungs are held for a dip, the drop is reported as external
        double calm_max = 0.0;
        s.runUntil(t0 + 60.0 * cycles + 120.0, [&]()
        {
            const double rel = s.now - t0;
            const double ph = rel - 60.0 * (double)(int)(rel / 60.0);
            if (rel < 60.0 * cycles && ph >= 40.0) deepest_dip = std::max(deepest_dip, s.lad.engaged());
            if (rel < 60.0 * cycles && ph >= 50.0 && s.lad.engaged()
                && !(s.lad.externalDrop() && s.lad.externalFrom() == GBf(20.0) && s.lad.externalTo() == GBf(12.6)))
                ext_ok = false;
            calm_max = std::max(calm_max, s.lad.calmNeed());
            // 35 s after a dip ended (dips end at ph = 0 of the next cycle)
            if (rel >= 60.0 && ph >= 35.0 && ph < 35.25) worst_after = std::max(worst_after, s.lad.engaged());
            if ((int)s.lad.engaged() > proj) heavy = true;
            if (g_trace && ph - (double)(int)ph < 0.2)
                std::printf("     t %6.1f ph %4.1f os %5llu usage %5llu engaged %2u mode %u calm %.0f\n", rel, ph,
                            (unsigned long long)(s.os / MB), (unsigned long long)(s.usage / MB), s.lad.engaged(),
                            s.lad.mode(), s.lad.calmNeed());
        });
        std::printf("     5090 trace: deepest %u/%u (in a dip %u), held 35 s after a dip <= %u, at the end %u\n",
                    s.maxEngaged, B::rungCount(), deepest_dip, worst_after, s.lad.engaged());
        check(!heavy, "a 0.7 GB shortfall never takes projector / sun shadows or render scale");
        check(worst_after == 0u, "every cycle: back at 0 within 35 s of the budget returning");
        check(s.lad.engaged() == 0u, "after the last dip: nothing held");
        check(s.maxEngaged > 0u, "(the dips do need rungs: the model is under pressure)");
        std::printf("     external-drop notes %u (dips %d), calm period at most %.0f s\n", s.extNotes, cycles, calm_max);
        check(s.extNotes == (uint32_t)cycles, "one external-drop note per dip episode");
        check(ext_ok && !s.lad.externalDrop(), "external drop 20.0 -> 12.6 GB reported while held, cleared at 0");
        check(calm_max <= 10.0, "external dips never double the calm period");
    }

    // ---- 3c. DLAA (13.8 GB at full quality, the owner after 06:09) under the same dips: usage
    //          over the dipped budget is an IMMINENT failure -- answered at once (3 rungs per
    //          0.25 s, no settle wait: by design), so it goes deeper; it must still come back ----
    {
        Sim s;
        s.full = GBf(13.8);
        const double t0 = s.now;
        const int cycles = 10;
        s.osAt = [t0, cycles](double t) { return ownerTrace(t, t0, cycles, 20.0); };
        uint32_t worst_after = 0, deepest_dip = 0;
        double react = -1.0;              // first rung after the first dip began (s)
        uint32_t idle_paused = 0;         // checks at a 20 GB budget with mode() on and nothing held
        uint32_t high_checks = 0;
        s.runUntil(t0 + 60.0 * cycles + 120.0, [&]()
        {
            const double rel = s.now - t0;
            const double ph = rel - 60.0 * (double)(int)(rel / 60.0);
            if (rel < 60.0 * cycles && ph >= 40.0) deepest_dip = std::max(deepest_dip, s.lad.engaged());
            if (react < 0.0 && rel >= 40.0 && s.lad.engaged()) react = rel - 40.0;
            if (rel >= 60.0 && ph >= 35.0 && ph < 35.25) worst_after = std::max(worst_after, s.lad.engaged());
            if (s.os == GBf(20.0) && rel >= 60.0)
            {
                ++high_checks;
                if (s.lad.mode() != 0u && s.lad.engaged() == 0u) ++idle_paused;
            }
            if (g_trace && ph - (double)(int)ph < 0.2)
                std::printf("     c t %6.1f ph %4.1f os %5llu usage %5llu engaged %2u mode %u/%u\n", rel, ph,
                            (unsigned long long)(s.os / MB), (unsigned long long)(s.usage / MB), s.lad.engaged(),
                            s.lad.mode(), s.lad.stepMode());
        });
        std::printf("     DLAA 13.8 GB vs 12.6 GB dips (imminent): reacts after %.2f s, deepest in a dip %u/%u, "
                    "held 35 s after a dip <= %u, at the end %u; mode() on with nothing held at 20 GB: %u of %u checks\n",
                    react, deepest_dip, B::rungCount(), worst_after, s.lad.engaged(), idle_paused, high_checks);
        check(react >= 0.0 && react <= 0.25, "usage over the dipped budget: a rung on the first check (imminent)");
        check(worst_after == 0u, "imminent dips: back at 0 within 35 s of the budget returning");
        check(idle_paused == 0u, "nothing held at a 20 GB budget: mode() is calm (texture uploads not paused)");

        // resting at 13.8 GB on a budget that came back (the smoothed one still low): one failed
        // request that does not fit answers with ONE rung (#563 pacing on the driver's budget,
        // usage under it), not a burst
        Sim r;
        r.full = GBf(13.8);
        const double t1 = r.now;
        r.osAt = [t1](double t) { return t - t1 >= 30.0 && t - t1 < 50.0 ? GBf(12.6) : GBf(20.0); };
        r.runUntil(t1 + 110.0);
        const uint32_t before = r.lad.engaged();
        r.fails = 1;
        r.failBytes = GBf(3.0);   // does not fit the smoothed capacity (#563 fit test)
        const int mv = r.tick();
        std::printf("     resting at 13.8 GB after a dip (held %u): a 3 GB failure moved %d\n", before, mv);
        check(before == 0u && mv == 1, "a failure while resting above the smoothed budget: one rung, not a burst");
    }

    // ---- 3d. a 1.5 s spike BELOW usage (9 GB vs 11.5 GB): imminent, answered at once; the
    //          rungs it took come back within tens of seconds ----
    {
        Sim s;
        s.full = GBf(11.5);
        const double t0 = s.now;
        s.osAt = [t0](double t) { return t - t0 >= 20.0 && t - t0 < 21.5 ? GBf(9.0) : GBf(20.0); };
        uint32_t deepest = 0;
        double back = -1.0;
        s.runUntil(t0 + 120.0, [&]()
        {
            deepest = std::max(deepest, s.lad.engaged());
            if (back < 0.0 && s.now - t0 > 21.5 && deepest && s.lad.engaged() == 0u) back = s.now - t0 - 21.5;
        });
        std::printf("     1.5 s spike to 9 GB under 11.5 GB: deepest %u/%u, back at 0 %.1f s after it\n", deepest,
                    B::rungCount(), back);
        check(deepest > 0u, "a spike under usage is answered (imminent)");
        check(back >= 0.0 && back <= 40.0, "... and the rungs are back within 40 s");
    }

    // ---- 3b. only the expensive visible rungs can free anything (a scene of few textures):
    //          usage 15.2 GB in a steady 16 GB budget (inside the reserve, 95%: not imminent).
    //          Each waits for the last one to land; render scale stops at 85% ----
    {
        Sim s;
        s.bytesOf = [](uint32_t r) { return B::heavyRung(r) ? rungBytes(r) : 0; };
        s.full = GBf(15.2);
        s.osAt = [](double) { return GBf(16.0); };
        bool burst = false;
        uint32_t prev = 0;
        s.runUntil(s.now + 60.0, [&]()
        {
            if (s.lad.engaged() > prev)
            {
                uint32_t applied = 0;   // heavy rungs taken on this check
                for (uint32_t i = prev; i < s.lad.engaged(); ++i)
                    if (B::heavyRung(i)) ++applied;
                if (applied > 1u) burst = true;
            }
            prev = s.lad.engaged();
        });
        std::printf("     heavy-only scene: deepest %u/%u, usage %llu MB\n", s.maxEngaged, B::rungCount(),
                    (unsigned long long)(s.usage / MB));
        check(!burst, "never two expensive visible rungs in one check (not imminent)");
        check((int)s.maxEngaged <= rs85 + 1, "render scale stops at 85% (its 2.5 GB landed first)");
        check(s.lad.engaged() > (uint32_t)sun, "... and the ladder did step down to fit");
    }

    // ---- 4. a usage drop while targets are re-created (DLSS mode switch, 06:09): rungs held
    //         under a sustained dip, usage falls 5 GB for 4 s -- nothing is restored ----
    {
        Sim s;
        s.full = GBf(11.5);
        const double t0 = s.now;
        s.osAt = [t0](double t) { return t - t0 < 30.0 ? GBf(20.0) : GBf(12.6); };
        s.runUntil(t0 + 150.0);   // descended, settled under the dip
        const uint32_t held = s.lad.engaged();
        const double t1 = s.now + 5.0;
        s.usageDelta = [t1](double t) { return t >= t1 && t < t1 + 4.0 ? -(int64_t)GBf(5.0) : 0; };
        uint32_t least = held;
        s.runUntil(t1 + 20.0, [&]() { least = std::min(least, s.lad.engaged()); });
        std::printf("     re-create dip under a 12.6 GB budget: held %u, least during it %u\n", held, least);
        check(held > 0u && least == held, "a 4 s usage drop under a dipped budget restores nothing");
    }

    // ---- 5. the same at a 20 GB budget, a 15 s low (as at 06:09), then usage comes back 2.3 GB
    //         higher (DLAA): whatever was restored, usage stays under the soft line ----
    {
        Sim s;
        s.full = GBf(11.5);
        const double t0 = s.now;
        s.osAt = [t0](double t) { return t - t0 >= 30.0 && t - t0 < 90.0 ? GBf(12.6) : GBf(20.0); };
        s.runUntil(t0 + 92.0);
        const double t1 = s.now;
        s.usageDelta = [t1](double t) { return t < t1 ? 0 : t < t1 + 15.0 ? -(int64_t)GBf(5.0) : (int64_t)GBf(2.3); };
        bool over = false;
        s.runUntil(t1 + 120.0, [&]()
        {
            if (s.now > t1 + 16.0 && s.usage > B::linesFor(GBf(20.0)).soft) over = true;
        });
        std::printf("     re-create low at 20 GB: usage after %llu MB, held %u\n",
                    (unsigned long long)(s.usage / MB), s.lad.engaged());
        check(!over, "after the re-create low, usage stays under the 20 GB soft line");
        check(s.lad.engaged() == 0u, "and the ladder is back at 0");
    }

    // ---- 6. a real allocation failure steps down on the same check -- also while a budget
    //         dip is too young to count ----
    {
        Sim s;
        s.full = GBf(8.0);
        s.osAt = [](double) { return GBf(20.0); };
        s.runUntil(s.now + 5.0);
        s.fails = 1;
        s.failBytes = GBf(13.0);   // does not fit: usage + 13 GB + 3% > 20 GB
        const int moved = s.tick();
        check(moved > 0 && s.lad.engaged() > 0u, "a failed request that does not fit: a rung on the same check");

        Sim d;
        d.full = GBf(10.5);
        const double t0 = d.now;
        d.osAt = [t0](double t) { return t - t0 < 10.0 ? GBf(20.0) : GBf(12.0); };
        d.runUntil(t0 + 10.5);   // the dip is 0.5 s old
        d.fails = 1;
        d.failBytes = GBf(2.0);    // 10.5 + 2 + 3% > 12 GB
        const int m2 = d.tick();
        check(m2 > 0, "a failure 0.5 s into a dip: a rung on the same check");
        // usage over 97% of the driver's budget (imminent) also acts at once
        Sim e;
        e.full = GBf(11.8);
        const double t2 = e.now;
        e.osAt = [t2](double t) { return t - t2 < 10.0 ? GBf(20.0) : GBf(12.0); };
        e.runUntil(t2 + 10.0);
        const int m3 = e.tick();
        check(m3 > 0, "usage over 97% of a fresh dip's budget: a rung on the same check");
    }

    // ---- 7. BACKGROUND PAUSE (BackgroundPauseRendering): another game takes VRAM while the viewer
    //         is paused. Step-down only; no restore while paused; the normal recovery after resume ----
    {
        // 7a. nothing lands while paused (no frames record a reduction): at most ONE rung is taken,
        //     never a burst, no exhaustion, no hard step -- even with usage over 97% of the budget
        //     the game left; the budget returns while still paused: nothing is restored; resume
        //     (fastRecover, frames again): back at 0 at the normal pace
        Sim s;
        s.full = GBf(11.5);
        const double t0 = s.now;
        s.osAt = [t0](double t) { return t - t0 < 30.0 ? GBf(20.0) : t - t0 < 150.0 ? GBf(11.6) : GBf(20.0); };
        s.runUntil(t0 + 20.0);                      // in focus, calm
        check(s.lad.engaged() == 0u, "7a: calm before the pause");
        s.paused = true;
        // (reductions = engaged rungs that change something in this scene; the ladder also engages,
        //  without applying, rungs that would change nothing on its way to the next useful one)
        auto reductions = [&s]()
        {
            uint32_t n = 0;
            for (uint32_t i = 0; i < s.lad.engaged(); ++i)
                if (s.bytesOf(i) > 0) ++n;
            return n;
        };
        uint32_t most = 0, burst = 0, prev = 0, prev_engaged = 0;
        bool exhausted = false, restored = false;
        s.runUntil(t0 + 240.0, [&]()
        {
            const uint32_t r = reductions();
            most = std::max(most, r);
            if (r > prev + 1u) ++burst;
            if (s.lad.engaged() < prev_engaged) restored = true;
            prev = r;
            prev_engaged = s.lad.engaged();
            exhausted = exhausted || s.lad.exhausted();
        });
        std::printf("     paused, nothing lands: most %u reduction(s) (%u/%u rungs engaged), %u bursts, hard step due %u checks\n",
                    most, s.lad.engaged(), B::rungCount(), burst, s.hardDue);
        check(most >= 1u, "7a: the paused ladder does step down (one reduction)");
        check(most <= 1u, "7a: rungs that cannot land do not pile up (one reduction in flight)");
        check(burst == 0u && !exhausted && s.hardDue == 0u, "7a: no burst, no exhaustion, no hard step while paused (usage over 97%)");
        check(!restored && reductions() == most, "7a: the budget came back while paused: nothing restored");
        // resume: focus back, frames record again
        s.paused = false;
        s.lad.fastRecover(s.now);
        const double t1 = s.now;
        double back = -1.0;
        s.runUntil(t1 + 90.0, [&]() { if (back < 0.0 && s.lad.engaged() == 0u) back = s.now - t1; });
        std::printf("     resumed: back at 0 after %.1f s\n", back);
        check(back >= 0.0 && back <= 40.0, "7a: after resume the ladder recovers (normal pace, real budget)");
    }
    {
        // 7b. reductions land while paused (the model frees on its timer): the ladder steps down as
        //     far as the shortfall needs, one landed rung at a time; never restores while paused;
        //     recovers after resume -- and stays held while the game still holds the room
        Sim s;
        s.full = GBf(11.5);
        s.paused = true;
        s.landsPaused = true;
        const double t0 = s.now;
        s.osAt = [t0](double t) { return t - t0 < 10.0 ? GBf(20.0) : GBf(12.0); };   // the game keeps its room
        uint32_t prev = 0;
        bool restored = false;
        s.runUntil(t0 + 200.0, [&]()
        {
            if (s.lad.engaged() < prev) restored = true;
            prev = s.lad.engaged();
        });
        const uint32_t held = s.lad.engaged();
        std::printf("     paused, reductions land: held %u/%u, usage %llu MB under a 12 GB budget\n", held,
                    B::rungCount(), (unsigned long long)(s.usage / MB));
        check(held > 1u, "7b: landed reductions let the paused ladder go on stepping down");
        check(!restored, "7b: never a restore while paused");
        check(s.usage <= B::linesFor(GBf(12.0)).soft, "7b: it stepped down until usage fit under the soft line");
        // resume with the game still holding its room: no forced restore, nothing comes back over the line
        s.paused = false;
        s.landsPaused = false;
        s.lad.fastRecover(s.now);
        bool over = false;
        s.runUntil(s.now + 60.0, [&]() { if (s.usage > B::linesFor(GBf(12.0)).budget) over = true; });
        std::printf("     resumed, game still running: held %u (was %u)\n", s.lad.engaged(), held);
        check(!over, "7b: resume with the room still taken: restores stay under the budget");
        // the game exits: back at 0
        const double t2 = s.now;
        s.osAt = [](double) { return GBf(20.0); };
        double back = -1.0;
        s.runUntil(t2 + 90.0, [&]() { if (back < 0.0 && s.lad.engaged() == 0u) back = s.now - t2; });
        std::printf("     the game quit: back at 0 after %.1f s\n", back);
        check(back >= 0.0 && back <= 60.0, "7b: the room returns: the ladder recovers to 0");
    }

    std::printf("%s (%d failed)\n", g_fail ? "FAILED" : "PASSED", g_fail);
    return g_fail ? 1 : 0;
}
