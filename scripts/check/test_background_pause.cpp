// Background pause ("Pause rendering while not focused", BackgroundPauseRendering; slbackgroundpause.h)
// standalone fixture: the decision and its exceptions, the frame phases and the housekeeping cadence,
// the pause-excluded clock under the asset liveness grace (llcleanassetlife.h) and the texture age
// clock, and the paused retire drain. No viewer libraries.
#include "slbackgroundpause.h"
#include "llcleanassetlife.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
int g_fail = 0;
void check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++g_fail;
}
using SLBackgroundPause::Phase;
constexpr uint32_t kSlots = 3;   // frames in flight / retire lists (kTexDescSets)
} // namespace

int main()
{
    // ---- 1. the decision: on + background, and no exception ----
    {
        SLBackgroundPause::Inputs in;
        in.enabled = true;
        in.background = true;
        check(SLBackgroundPause::wanted(in), "on + background: pause");
        SLBackgroundPause::Inputs off = in;
        off.enabled = false;
        check(!SLBackgroundPause::wanted(off), "setting off (the default): never");
        SLBackgroundPause::Inputs fg = in;
        fg.background = false;
        check(!SLBackgroundPause::wanted(fg), "focused and visible: never");
        bool SLBackgroundPause::Inputs::*exceptions[] = {
            &SLBackgroundPause::Inputs::exiting, &SLBackgroundPause::Inputs::vrSession, &SLBackgroundPause::Inputs::snapshot,
            &SLBackgroundPause::Inputs::popouts, &SLBackgroundPause::Inputs::media, &SLBackgroundPause::Inputs::capture,
            &SLBackgroundPause::Inputs::deviceLost, &SLBackgroundPause::Inputs::loggingIn,
            &SLBackgroundPause::Inputs::settling, &SLBackgroundPause::Inputs::compiling};
        bool all = true, named = true;
        for (auto e : exceptions)
        {
            SLBackgroundPause::Inputs x = in;
            x.*e = true;
            all = all && !SLBackgroundPause::wanted(x);
            named = named && *SLBackgroundPause::heldBy(x);
        }
        check(all, "quitting / VR / snapshot / popouts / media / capture / lost device: no pause");
        {
            bool li = false, se = false;
            check(SLBackgroundPause::settlingWorld(false, 0.0, false, li, se) && li && !se, "login: renders");
            check(SLBackgroundPause::settlingWorld(true, 29.0, false, li, se) && !li && se, "settle window: renders");
            check(!SLBackgroundPause::settlingWorld(true, 31.0, false, li, se) && !li && !se, "settled: may pause");
            check(SLBackgroundPause::settlingWorld(true, 600.0, true, li, se) && !li && !se, "shaders compiling: renders");
        }
        check(named && !*SLBackgroundPause::heldBy(in), "each exception is named in the log; none when pausing");
    }

    // ---- 2. phases: the last frame renders, then frames stop; housekeeping at its cadence ----
    {
        SLBackgroundPause::State st;
        double t = 100.0;
        check(st.update(false, t) == Phase::Running && !st.showPaused(), "running");
        check(st.update(true, t += 0.016) == Phase::Entering && st.showPaused() && !st.paused(),
              "focus lost: one more frame renders (it shows Paused)");
        check(st.update(true, t += 0.016) == Phase::Paused && st.paused(), "then the renderer frame is skipped");
        uint32_t due = 0;
        for (int i = 0; i < 100; ++i)   // 10 s of the paused loop (kPausedLoopSecs)
        {
            t += SLBackgroundPause::kPausedLoopSecs;
            st.update(true, t);
            if (st.housekeepingDue(t)) ++due;
        }
        std::printf("     housekeeping ticks in 10 s paused: %u\n", due);
        check(due >= 45 && due <= 51, "housekeeping every kHousekeepingSecs (5 Hz), not every loop");
        check(!st.takeResume(), "no resume work while paused");
        check(st.update(false, t += 0.1) == Phase::Running && st.resumed(), "focus back: running, resumed this frame");
        check(st.takeResume() && !st.takeResume(), "the resume work (temporal reset, ladder recovery) runs once");
        check(st.update(false, t += 0.016) == Phase::Running && !st.resumed(), "... and only on that frame");
        // a pause wanted for one frame only never pauses (and never resumes)
        st.update(true, t += 0.016);
        check(st.update(false, t += 0.016) == Phase::Running && !st.resumed() && !st.takeResume(),
              "Entering then focus back: no pause, no resume work");
        check(!st.housekeepingDue(t), "no housekeeping while running");
    }

    // ---- 3. the clock: stands still while paused, continues where it stopped ----
    {
        SLBackgroundPause::State st;
        double t = 50.0;
        st.update(true, t);
        const double live0 = st.liveSeconds(t);
        st.update(true, t += 0.01);   // paused from here
        const double live1 = st.liveSeconds(t);
        t += 600.0;
        st.update(true, t);
        check(std::fabs(st.liveSeconds(t) - live1) < 1.0e-9, "paused 10 minutes: the live clock did not move");
        st.update(false, t += 1.0);   // resumed
        const double after = st.liveSeconds(t);
        t += 5.0;
        check(std::fabs(st.liveSeconds(t) - after - 5.0) < 1.0e-9, "after resume it runs at wall speed again");
        check(after - live0 < 0.02 && st.pausedSeconds(t) > 600.9 && st.pausedSeconds(t) < 601.1,
              "the paused 601 s are excluded, nothing else");
    }

    // ---- 4. LIVENESS-CLOCK FREEZE: the frame stamps stand still while paused (no rendered frame
    //         advances gFrameCount); the grace's wall time must too. An asset whose last user left
    //         10 s before a 10-minute pause still has 20 s of its 30 s grace on resume; on the raw
    //         wall clock the pause would count and it would be released on the first frame back,
    //         with everything else released within the grace before the pause (the reload storm) ----
    {
        SLBackgroundPause::State st;
        LLCleanAssetLife::Clock live, raw;
        double wall = 1000.0;
        U32 frame = 0;
        const F32 grace = 30.f;
        for (int i = 0; i < 120 * 60; ++i)   // 2 minutes at 60 fps
        {
            ++frame;
            wall += 1.0 / 60.0;
            st.update(false, wall);
            LLCleanAssetLife::frameTickAt(live, frame, st.liveSeconds(wall));
            LLCleanAssetLife::frameTickAt(raw, frame, wall);
        }
        const U32 stamp = frame;   // the scene, last seen in the frame before the pause
        st.update(true, wall);     // Entering (that frame renders)
        ++frame;
        LLCleanAssetLife::frameTickAt(live, frame, st.liveSeconds(wall));
        LLCleanAssetLife::frameTickAt(raw, frame, wall);
        // paused 10 minutes: no frame, no frame stamp, no frameTick (the renderer's prestep)
        for (int i = 0; i < 6000; ++i)
        {
            wall += SLBackgroundPause::kPausedLoopSecs;
            st.update(true, wall);
        }
        st.update(false, wall += 0.1);   // the first frame back
        ++frame;
        const U32 keep_live = LLCleanAssetLife::framesSpanningAt(live, grace, frame, st.liveSeconds(wall));
        const U32 keep_raw = LLCleanAssetLife::framesSpanningAt(raw, grace, frame, wall);
        const U32 age = frame - (stamp - 10 * 60);   // released 10 rendered seconds before the pause
        std::printf("     resume after 600 s: age %u frames; grace %u frames (pause-excluded) vs %u (wall clock)\n",
                    age, keep_live, keep_raw);
        check(age < keep_live, "pause-excluded grace: kept for the rest of its grace (no reload storm)");
        check(age >= keep_raw, "(the wall clock would have released it on resume: the trap this guards)");
        check(frame - stamp < keep_live, "the scene in use at the pause is kept");
        check(keep_live >= 1700 && keep_live <= 1900, "the grace still spans ~30 s of rendered frames (60 fps)");
        // an asset whose last user left 40 rendered seconds before the pause is released as usual
        const U32 old_stamp = stamp - 40 * 60;
        check(frame - old_stamp >= keep_live, "something unused for 40 s before the pause is still released");
        // the texture age clock (LLViewerTexture::sCurrentTime = gFrameTimeSeconds - pausedSeconds)
        const double frame_time_before = 120.0, frame_time_after = 120.0 + 600.2;   // seconds since start
        const double demand_age = (frame_time_after - st.pausedSeconds(wall)) - frame_time_before;
        std::printf("     texture demand age across the pause: %.2f s (wall: %.1f s)\n", demand_age,
                    frame_time_after - frame_time_before);
        check(demand_age >= 0.0 && demand_age < 1.0, "texture demand / on-screen ages do not count the pause");
    }

    // ---- 5. HOUSEKEEPING DRAIN: the retire lists earlier frames filled go back to the driver while
    //         paused, once every frame the GPU was given has finished -- polled, never waited ----
    {
        struct Model
        {
            uint64_t list[kSlots] = {};   // bytes on each slot's retire list
            uint64_t pending = 0;         // retired since the last recorded frame
            uint32_t slot = 0;            // the current slot (mFrameSlot % kSlots)
            uint64_t returned = 0;
            bool fence[kSlots] = {true, true, true};
            bool timelines = true;
            // A recorded frame: its slot's list is freed (fence waited), the pending ones move in.
            void frame(uint64_t retired_now)
            {
                slot = (slot + 1) % kSlots;
                returned += list[slot];
                list[slot] = pending;
                pending = retired_now;
                fence[slot] = false;   // in flight
            }
            uint64_t held() const
            {
                uint64_t b = pending;
                for (uint64_t x : list) b += x;
                return b;
            }
            bool framesDone() const { return fence[0] && fence[1] && fence[2]; }
        } m;
        SLBackgroundPause::RetireDrain drain;
        for (int i = 0; i < 30; ++i)
        {
            m.frame(64ull << 20);   // 64 MB retired every frame (texture churn)
            m.fence[(m.slot + 2) % kSlots] = true;   // the GPU two frames behind
        }
        const uint64_t before = m.held();
        auto tick = [&]()
        {
            if (!drain.due(m.framesDone(), m.framesDone() && m.timelines)) return false;
            for (uint32_t s = 0; s < kSlots; ++s)
                if (SLBackgroundPause::RetireDrain::drains(s, m.slot))
                {
                    m.returned += m.list[s];
                    m.list[s] = 0;
                }
            return true;
        };
        // paused: the last frames are still on the GPU
        const bool early = tick();
        check(!early && m.held() == before, "frames still in flight: nothing freed, no wait");
        for (bool& f : m.fence) f = true;
        m.timelines = false;
        check(!tick(), "async compute not done yet: nothing freed");
        m.timelines = true;
        const uint64_t ret0 = m.returned;
        check(tick(), "every frame done: the drain runs");
        const uint64_t freed = m.returned - ret0;
        std::printf("     paused drain: freed %llu MB of %llu MB retired (the current slot and pending stay)\n",
                    (unsigned long long)(freed >> 20), (unsigned long long)(before >> 20));
        check(freed == (128ull << 20) && m.list[m.slot] != 0 && m.pending != 0,
              "earlier frames' lists freed; the current slot's list and the pending retires wait for the next frame");
        check(!tick() && !tick(), "once per pause (nothing refills while paused)");
        // resume: frames free the rest as usual; the next pause drains again
        drain.rearm();
        for (uint32_t i = 0; i <= kSlots; ++i) m.frame(0);
        check(m.held() == 0, "after resume the first frames free the rest");
        m.frame(32ull << 20);
        m.frame(0);
        for (bool& f : m.fence) f = true;
        check(tick() && m.held() <= (32ull << 20), "the next pause drains again (re-armed)");
    }

    std::printf("%s (%d failed)\n", g_fail ? "FAILED" : "PASSED", g_fail);
    return g_fail ? 1 : 0;
}
