/**
 * @file lleventpoll.h
 * @brief LLEvDescription of the LLEventPoll class.
 *
 * $LicenseInfo:firstyear=2006&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010, Linden Research, Inc.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 * Linden Research, Inc., 945 Battery Street, San Francisco, CA  94111  USA
 * $/LicenseInfo$
 */

#ifndef LL_LLEVENTPOLL_H
#define LL_LLEVENTPOLL_H

#include <memory>
#include <string>

class LLHost;

namespace LLEventPolling
{
namespace Details
{
    class LLEventPollImpl;

    // Main-thread scheduling state. No allocation, endpoint, or clock ownership:
    // callers supply steady seconds and a uniform jitter sample in [0,1].
    class PollSchedule
    {
    public:
        static constexpr unsigned TotalTimeout = 60;
        static constexpr double WatchdogMargin = 5.;
        static constexpr double MinimumCycle = .05;
        // A poll the far end held at least this long before dropping it
        // ended idle, not in an outage.
        static constexpr double HeldQuiet = 5.;

        bool launch(double now) noexcept
        {
            if (mStopped || mRunning || mInFlight || now < mNext) return false;
            mRunning = true;
            return true;
        }
        void exited() noexcept { mRunning = false; }
        bool running() const noexcept { return mRunning; }
        bool stopped() const noexcept { return mStopped; }
        bool inFlight() const noexcept { return mInFlight; }
        double delay(double now) const noexcept { return now < mNext ? mNext - now : 0.; }
        void begin(double now) noexcept { mInFlight = true; mStarted = now; }
        void end() noexcept { mInFlight = false; mCancelPending = false; }
        bool held(double now) const noexcept { return now >= mStarted + HeldQuiet; }
        void quiet(double now) noexcept
        {
            mWindow = 1.;
            mOutage = false;
            // A held poll repolls immediately. A synchronous quiet/empty reply
            // must cross a real timer boundary, rather than spin on yield().
            mNext = now < mStarted + MinimumCycle ? mStarted + MinimumCycle : now;
        }
        bool error(double now, double jitter) noexcept
        {
            const bool first = !mOutage;
            mOutage = true;
            if (!(jitter >= 0.)) jitter = 0.;
            if (jitter > 1.) jitter = 1.;
            mNext = now + mWindow * (.5 + .5 * jitter);
            if (mWindow < 8.) mWindow *= 2.;
            return first;
        }
        bool watchdog(double now) noexcept
        {
            if (mStopped || !mInFlight || mCancelPending ||
                now < mStarted + TotalTimeout + WatchdogMargin) return false;
            mCancelPending = true;
            return true;
        }
        bool cancelPending() const noexcept { return mCancelPending; }
        void stop() noexcept { mStopped = true; }

    private:
        double mNext = 0.;
        double mStarted = 0.;
        double mWindow = 1.;
        bool mRunning = false;
        bool mInFlight = false;
        bool mStopped = false;
        bool mCancelPending = false;
        bool mOutage = false;
    };

    // Queue admission never means handler completion, including generation 0
    // (transport experiment inactive). An ambiguous handler failure is explicit
    // backpressure: neither acknowledge nor blindly apply that event again.
    struct CapabilityCompletion
    {
        bool done = false;
        bool failed = false;
        bool acknowledgeable() const noexcept { return done && !failed; }
    };
}
}


class LLEventPoll
    ///< implements the viewer side of server-to-viewer pushed events.
{
public:
    LLEventPoll(const std::string& pollURL, const LLHost& sender);
        ///< Start polling the URL.

    virtual ~LLEventPoll();

    // Main-thread capability completion lane, independent of rendering/asset replies.
    // Soft wall-time bound: an individual existing handler cannot be preempted.
    static void serviceMainThread(unsigned budgetUsec = 2000);

        ///< will stop polling, canceling any poll in progress.


private:
    std::shared_ptr<LLEventPolling::Details::LLEventPollImpl>  mImpl;
};


#endif // LL_LLEVENTPOLL_H
