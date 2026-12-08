/**
 * @file slbackgroundpause.h
 * @brief "Pause rendering while not focused" (BackgroundPauseRendering; workaround for #1516,
 *        owner design 2026-11-25): the decision, its frame phases, the paused-loop cadence and the
 *        pause-excluded clock the asset liveness and texture age stamps run on.
 *
 * WHAT PAUSES. While another window has focus (or the window is hidden / minimised) and the setting
 * is on, the renderer frame -- record, submit, present -- is skipped; the window keeps its last
 * presented image. The main loop keeps running at kPausedLoopSecs: the network, UI logic, chat / IM,
 * teleports (display_update_teleport), inventory and in-flight fetches. Not while quitting, during
 * an OpenXR session, while a snapshot is taken (or its self-timer runs), with popped-out floaters
 * (their windows render from the main frame), with time-based media playing (a video on a prim or
 * in a browser floater), or while the Video Studio recorder / ride, the region map capture or a
 * bench replay runs. A lost device is left to its recovery path. Not while the world settles: during
 * login, for kSettleSecs after it, and until every shader batch has landed (compiles are polled from
 * rendered frames, so a paused login would never finish building its pipelines).
 *
 * PHASES (State::update, once per frame from displayVulkanUI):
 *   Running  -> Entering: the pause is wanted. This frame still renders, so the last image shows
 *               "Paused (not focused)" on the Performance page.
 *   Entering -> Paused:   frames are skipped; the housekeeping tick runs every kHousekeepingSecs.
 *   Paused   -> Running:  the first frame with focus back (resumed() is true for it): one temporal
 *               history reset, the ladder's normal recovery against the real budget.
 *
 * THE CLOCK (liveSeconds). "Unused for a grace period" must not count paused time: the world is not
 * drawn, so nothing is stamped in use, and a pause longer than the grace (RenderVKAssetReleaseGraceSec)
 * would evict the whole scene and reload it on resume. liveSeconds() stands still while paused and
 * resumes where it stopped; LLCleanAssetLife::nowSeconds and LLViewerTexture::sCurrentTime run on it.
 *
 * Header-only and free of viewer types: scripts/check/test_background_pause.cpp compiles it.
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
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>

namespace SLBackgroundPause
{
    // The paused main loop's period: network, UI logic, chat, teleports keep this pace.
    constexpr double kPausedLoopSecs = 0.1;
    // The housekeeping tick while paused: fence poll + retire drain, the ladder (step-down only),
    // the material store's release-only sweep.
    constexpr double kHousekeepingSecs = 0.2;
    // Frames keep rendering this long after login, so the world settles before a pause.
    constexpr double kSettleSecs = 30.0;

    // Everything that decides the pause, gathered once per frame (displayVulkanUI).
    struct Inputs
    {
        bool enabled = false;      // BackgroundPauseRendering
        bool background = false;   // window hidden / minimised, or the app has no focus
        bool exiting = false;      // LLApp::isExiting()
        bool vrSession = false;    // an OpenXR session runs (the headset needs frames)
        bool snapshot = false;     // a snapshot is being taken, or its self-timer runs
        bool popouts = false;      // popped-out floaters (their windows render from the main frame)
        bool media = false;        // time-based media playing (video on a prim / in a browser floater)
        bool capture = false;      // Video Studio recorder or ride, region map capture, bench replay
        bool deviceLost = false;   // a lost device: its recovery path owns the frame
        bool loggingIn = false;    // before the world is up (STATE_STARTED)
        bool settling = false;     // within kSettleSecs of login
        bool compiling = false;    // a shader batch (world, lighting, ray-query, specialized) is still building
    };
    // Login, its settle window or a pending compile: the world is still being built.
    inline bool settlingWorld(bool logged_in, double since_login, bool compiling, bool& logging_in, bool& settling)
    {
        logging_in = !logged_in;
        settling = logged_in && since_login < kSettleSecs;
        return logging_in || settling || compiling;
    }
    inline bool wanted(const Inputs& in)
    {
        return in.enabled && in.background && !in.exiting && !in.vrSession && !in.snapshot && !in.popouts
            && !in.media && !in.capture && !in.deviceLost && !in.loggingIn && !in.settling && !in.compiling;
    }
    // The first exception that keeps the viewer rendering (for the log line; "" = none applies).
    inline const char* heldBy(const Inputs& in)
    {
        if (!in.enabled || !in.background) return "";
        if (in.exiting) return "quitting";
        if (in.vrSession) return "VR session";
        if (in.snapshot) return "snapshot";
        if (in.popouts) return "popped-out floaters";
        if (in.media) return "media playing";
        if (in.capture) return "recording / capture";
        if (in.deviceLost) return "graphics recovery";
        if (in.loggingIn) return "logging in";
        if (in.settling) return "world settling after login";
        if (in.compiling) return "shaders compiling";
        return "";
    }

    enum class Phase : uint8_t { Running = 0, Entering = 1, Paused = 2 };

    class State
    {
    public:
        // Once per frame (main thread): this frame's phase for the pause `want`ed now.
        Phase update(bool want, double now)
        {
            mResumed = false;
            const Phase cur = phase();
            if (!want)
            {
                if (cur == Phase::Paused)
                {
                    mLastPause = now - mSince.load(std::memory_order_relaxed);
                    mPausedTotal.store(mPausedTotal.load(std::memory_order_relaxed) + mLastPause, std::memory_order_relaxed);
                    mResumed = true;
                    mResumePending = true;
                    ++mResumes;
                }
                mPhase.store((uint8_t)Phase::Running, std::memory_order_relaxed);
                return Phase::Running;
            }
            if (cur == Phase::Running)
            {
                mPhase.store((uint8_t)Phase::Entering, std::memory_order_relaxed);
                return Phase::Entering;
            }
            if (cur == Phase::Entering)
            {
                // (mSince before the phase: a reader on another thread that sees Paused reads it)
                mSince.store(now, std::memory_order_relaxed);
                mPhase.store((uint8_t)Phase::Paused, std::memory_order_release);
                mNextHousekeeping = now;
            }
            return Phase::Paused;
        }
        Phase phase() const { return (Phase)mPhase.load(std::memory_order_acquire); }
        bool  paused() const { return phase() == Phase::Paused; }
        // The Performance page's "Paused (not focused)": also on the last rendered frame.
        bool  showPaused() const { return phase() != Phase::Running; }
        // True on the one frame that left a pause.
        bool  resumed() const { return mResumed; }
        // The resume's one-time work (temporal reset, ladder recovery) is due: true once per pause,
        // for the first world frame built after it -- also when that frame comes later than the
        // resume (the window was still minimised when an exception ended the pause).
        bool  takeResume()
        {
            const bool due = mResumePending && phase() == Phase::Running;
            if (due) mResumePending = false;
            return due;
        }
        double lastPauseSecs() const { return mLastPause; }
        uint32_t resumes() const { return mResumes; }
        // At most every kHousekeepingSecs while paused.
        bool housekeepingDue(double now)
        {
            if (!paused() || now + 1.0e-3 < mNextHousekeeping) return false;   // (1 ms: loop jitter)
            // On a fixed schedule (not "now + period", which drifts a period late on a loop of the
            // same rate); a stall restarts it.
            mNextHousekeeping += kHousekeepingSecs;
            if (mNextHousekeeping <= now) mNextHousekeeping = now + kHousekeepingSecs;
            return true;
        }
        // Seconds spent paused this session, the running pause included up to `now`.
        double pausedSeconds(double now) const
        {
            const double total = mPausedTotal.load(std::memory_order_relaxed);
            return paused() ? total + (now - mSince.load(std::memory_order_relaxed)) : total;
        }
        // `now` without the paused seconds: stands still while paused, continues where it stopped.
        double liveSeconds(double now) const { return now - pausedSeconds(now); }

    private:
        std::atomic<uint8_t> mPhase{(uint8_t)Phase::Running};
        std::atomic<double>  mSince{0.0};
        std::atomic<double>  mPausedTotal{0.0};
        double   mNextHousekeeping = 0.0;
        double   mLastPause = 0.0;
        uint32_t mResumes = 0;
        bool     mResumed = false;
        bool     mResumePending = false;
    };

    // THE PAUSED RETIRE DRAIN (LLCleanRendererVK::backgroundPauseTick). Freed Vulkan objects wait on
    // retire lists until a frame's fence says nothing can name them; with no frames nothing retires,
    // and "freed" memory never goes back to the driver. While paused, the housekeeping tick polls
    // (never waits) every frame-in-flight fence and the graphics / compute timelines; once all have
    // passed, the lists EARLIER frames filled are freed -- every slot's but the current one, the rule
    // vramRelief applies after a device wait (the current slot's list and the not-yet-assigned
    // retires stay for the first frame back) -- with idle encoder pools and empty texture pool
    // blocks. The lists do not refill while paused, so it runs once per pause; resume re-arms it.
    class RetireDrain
    {
    public:
        bool due(bool frames_done, bool timelines_reached)
        {
            if (mDone || !frames_done || !timelines_reached) return false;
            mDone = true;
            return true;
        }
        void rearm() { mDone = false; }
        bool done() const { return mDone; }
        static bool drains(uint32_t slot, uint32_t current_slot) { return slot != current_slot; }
    private:
        bool mDone = false;
    };

    inline State& state()
    {
        static State s;
        return s;
    }
    inline double steadyNow()
    {
        return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    // The pause-excluded steady clock (seconds).
    inline double liveSeconds() { return state().liveSeconds(steadyNow()); }
    // Every paused second so far (to take off another monotonic clock, e.g. gFrameTimeSeconds).
    inline double pausedSeconds() { return state().pausedSeconds(steadyNow()); }
}
