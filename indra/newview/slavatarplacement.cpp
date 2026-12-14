/**
 * @file slavatarplacement.cpp
 * @brief Watchdog for other avatars the viewer hides or misplaces after a missed update.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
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
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "slavatarplacement.h"

#include "llagent.h"
#include "llcharacter.h"
#include "llframetimer.h"
#include "llregionhandle.h"
#include "llviewerobject.h"
#include "llviewerobjectlist.h"
#include "llviewerregion.h"
#include "llvoavatar.h"
#include "llvoavatarself.h"
#include "llworld.h"

#include <cmath>
#include <unordered_map>

namespace
{
constexpr F64 TICK_PERIOD        = 1.0;
// How long a problem may last before the first request: a seat normally follows its sitter
// within a second or two; the coarse location is whole metres and refreshed about once a
// second, so a moving avatar is briefly "off" by its own motion.
constexpr F64 ORPHAN_GRACE       = 3.0;
constexpr F64 OFF_GRACE          = 5.0;
constexpr F32 OFF_BASE_M         = 12.f;
constexpr F32 OFF_PER_SPEED_S    = 3.f;    // plus 3 s of its own (or its seat's) motion
constexpr U32 MAX_ATTEMPTS       = 3;
constexpr F64 RETRY_DELAY_S[MAX_ATTEMPTS] = { 10.0, 30.0, 30.0 };   // after attempt 1, 2, 3
constexpr F64 SUMMARY_PERIOD     = 60.0;
constexpr U32 EVENT_LINES_PER_MINUTE = 30;
// An avatar the sim places this close to us has an object unless an update went missing.
constexpr F32 GHOST_RANGE_M      = 20.f;
constexpr F64 GHOST_GRACE        = 10.0;

enum EProblem
{
    PROBLEM_NONE = 0,
    PROBLEM_ORPHANED,       // seated on an object we do not have: hidden, no position
    PROBLEM_SEAT_REMOVED,   // its seat died under it: seat-relative position, drawn wrong
    PROBLEM_OFF_COARSE,     // its object is far from where the sim's coarse location puts it
};

const char* problemText(EProblem problem)
{
    switch (problem)
    {
    case PROBLEM_ORPHANED:     return "hidden, waiting for a seat we do not have";
    case PROBLEM_SEAT_REMOVED: return "unseated locally (its seat was removed), at the seat-relative position";
    case PROBLEM_OFF_COARSE:   return "away from its coarse location";
    default:                   return "placed";
    }
}

struct AvatarState
{
    U32      seenTick = 0;
    F64      lastFull = -1.0;         // last full ObjectUpdate (since we started watching)
    U32      orphanParent = 0;        // seat local ID it waits for
    F64      orphanSince = -1.0;
    F64      seatRemovedAt = -1.0;
    EProblem problem = PROBLEM_NONE;
    F64      problemSince = -1.0;
    U32      attempts = 0;
    F64      nextAttempt = 0.0;
    F64      lastRequest = -1.0;
    bool     awaiting = false;
    bool     gaveUp = false;
    F32      offMeters = 0.f;
};

struct GhostState
{
    U32  seenTick = 0;
    F64  since = 0.0;
    bool logged = false;
};

struct Counters
{
    U32 hidden = 0;          // orphaned (waiting for a seat)
    U32 placed = 0;          // the awaited seat arrived
    U32 settledStanding = 0; // a later full update: standing
    U32 settledSeated = 0;   // a later full update: seated on an object we have
    U32 seatsRemoved = 0;
    U32 requests = 0;
    U32 answered = 0;
    U32 seatsLoaded = 0;
    U32 fixed = 0;
    U32 gaveUp = 0;
    U32 ghosts = 0;
    U32 linesSuppressed = 0;

    bool any() const
    {
        return hidden || placed || settledStanding || settledSeated || seatsRemoved || requests || answered
               || seatsLoaded || fixed || gaveUp || ghosts || linesSuppressed;
    }
};

std::unordered_map<LLUUID, AvatarState> sStates;
std::unordered_map<LLUUID, GhostState>  sGhosts;
Counters sCounters;
U32  sTickNo = 0;
F64  sNextTick = 0.0;
F64  sNextSummary = 0.0;
F64  sLineWindowStart = 0.0;
U32  sLinesInWindow = 0;
bool sFirstOrphanLogged = false;

F64 nowSeconds()
{
    return LLFrameTimer::getElapsedSeconds();
}

// Per-event lines: at most EVENT_LINES_PER_MINUTE a minute, the rest counted in the summary.
bool eventLine()
{
    const F64 now = nowSeconds();
    if (now - sLineWindowStart >= 60.0)
    {
        sLineWindowStart = now;
        sLinesInWindow = 0;
    }
    if (sLinesInWindow >= EVENT_LINES_PER_MINUTE)
    {
        ++sCounters.linesSuppressed;
        return false;
    }
    ++sLinesInWindow;
    return true;
}

// Region grid coordinates, as LLWorld::addRegion logs them.
std::string gridOf(const LLViewerRegion* region)
{
    if (!region)
    {
        return "(none)";
    }
    U32 x = 0, y = 0;
    from_region_handle(region->getHandle(), &x, &y);
    return llformat("(%u:%u)", x / 256, y / 256);
}

std::string who(const LLViewerObject* avatar)
{
    return llformat("avatar local %u region ", avatar->getLocalID()) + gridOf(avatar->getRegion());
}

std::string lastFullText(const AvatarState& st, F64 now)
{
    if (st.lastFull < 0.0)
    {
        return "no full update since we started watching it";
    }
    return llformat("last full update %.1f s ago", now - st.lastFull);
}

bool isOtherAvatar(LLViewerObject* object)
{
    if (!object || object->isDead() || !object->isAvatar() || object->getID() == gAgentID)
    {
        return false;
    }
    LLVOAvatar* avatar = (LLVOAvatar*)object;
    return !avatar->mIsDummy && !avatar->isControlAvatar() && !avatar->isUIAvatar();
}

F64 graceFor(EProblem problem)
{
    switch (problem)
    {
    case PROBLEM_ORPHANED:     return ORPHAN_GRACE;
    case PROBLEM_SEAT_REMOVED: return 0.0;
    default:                   return OFF_GRACE;
    }
}

void sendRequest(LLVOAvatar* avatar, AvatarState& st, F64 now)
{
    LLViewerRegion* region = avatar->getRegion();
    if (!region)
    {
        return;
    }
    region->addCacheMissFull(avatar->getLocalID());   // sent with the next RequestMultipleObjects
    std::string seat_text;
    if (st.problem == PROBLEM_ORPHANED && st.orphanParent)
    {
        const S32 loaded = region->loadCachedObjectNow(st.orphanParent);
        if (loaded > 0)
        {
            ++sCounters.seatsLoaded;
            seat_text = llformat("; its seat (local %u) is in the object cache but was never loaded: loading it now",
                                 st.orphanParent);
        }
        else if (loaded == 0)
        {
            seat_text = llformat("; its seat (local %u) is in the object cache and already being created",
                                 st.orphanParent);
        }
        else
        {
            region->addCacheMissFull(st.orphanParent);
            seat_text = llformat("; its seat (local %u) is not in the object cache: requested it too", st.orphanParent);
        }
    }
    ++st.attempts;
    st.awaiting = true;
    st.lastRequest = now;
    st.nextAttempt = now + RETRY_DELAY_S[llmin(st.attempts, MAX_ATTEMPTS) - 1];
    ++sCounters.requests;
    if (eventLine())
    {
        std::string detail;
        if (st.problem == PROBLEM_OFF_COARSE)
        {
            detail = llformat(" (%.0f m)", st.offMeters);
        }
        LL_INFOS("Avatar") << "placement watchdog: " << who(avatar) << " " << problemText(st.problem) << detail
                           << " for " << llformat("%.1f", now - st.problemSince) << " s; " << lastFullText(st, now)
                           << "; requested a full update (attempt " << st.attempts << "/" << MAX_ATTEMPTS << ")"
                           << seat_text << LL_ENDL;
    }
}

EProblem evaluate(LLVOAvatar* avatar, AvatarState& st, const std::unordered_map<LLUUID, LLVector3d>& coarse, F64 now)
{
    if (avatar->isOrphaned())
    {
        if (st.orphanSince < 0.0)
        {
            st.orphanSince = now;
        }
        return PROBLEM_ORPHANED;
    }
    st.orphanSince = -1.0;
    if (st.seatRemovedAt >= 0.0)
    {
        if (st.lastFull > st.seatRemovedAt)
        {
            st.seatRemovedAt = -1.0;   // the sim has told us where it is since
        }
        else
        {
            return PROBLEM_SEAT_REMOVED;
        }
    }
    auto it = coarse.find(avatar->getID());
    if (it == coarse.end())
    {
        return PROBLEM_NONE;
    }
    const LLVector3d pos = avatar->getPositionGlobal();
    const F64 dx = pos.mdV[VX] - it->second.mdV[VX];
    const F64 dy = pos.mdV[VY] - it->second.mdV[VY];
    st.offMeters = (F32)std::sqrt(dx * dx + dy * dy);
    F32 speed = avatar->getVelocity().length();
    if (LLViewerObject* seat = (LLViewerObject*)avatar->getParent())
    {
        speed = llmax(speed, seat->getVelocity().length());
    }
    return st.offMeters > OFF_BASE_M + speed * OFF_PER_SPEED_S ? PROBLEM_OFF_COARSE : PROBLEM_NONE;
}

void collectCoarse(std::unordered_map<LLUUID, LLVector3d>& coarse)
{
    for (LLViewerRegion* region : LLWorld::getInstance()->getRegionList())
    {
        // Coarse X/Y are one byte: nothing to compare with past 256 m (variable-size regions).
        if (!region || region->getWidth() > 256.f || region->mMapAvatarIDs.size() != region->mMapAvatars.size())
        {
            continue;
        }
        const LLVector3d& origin = region->getOriginGlobal();
        for (size_t i = 0; i < region->mMapAvatars.size(); ++i)
        {
            const LLUUID& id = region->mMapAvatarIDs[i];
            if (id.isNull() || id == gAgentID)
            {
                continue;
            }
            const U32 packed = region->mMapAvatars[i];
            LLVector3d pos = origin;
            pos.mdV[VX] += (F64)((packed >> 16) & 0xFFU);
            pos.mdV[VY] += (F64)((packed >> 8) & 0xFFU);
            // Z is in 4 m steps; 255 means "too high to say" (-1: unknown).
            const U32 z_byte = packed & 0xFFU;
            pos.mdV[VZ] = z_byte == 0xFFU ? -1.0 : pos.mdV[VZ] + (F64)z_byte * 4.0;
            coarse[id] = pos;
        }
    }
}

void checkGhosts(const std::unordered_map<LLUUID, LLVector3d>& coarse, F64 now)
{
    const LLVector3d agent_pos = gAgent.getPositionGlobal();
    for (const auto& entry : coarse)
    {
        const F64 dx = entry.second.mdV[VX] - agent_pos.mdV[VX];
        const F64 dy = entry.second.mdV[VY] - agent_pos.mdV[VY];
        const F64 dist = std::sqrt(dx * dx + dy * dy);
        // Height too when the coarse Z is known (a skybox overhead is not near us).
        const bool z_known = entry.second.mdV[VZ] >= 0.0;
        if (dist > GHOST_RANGE_M
            || (z_known && std::fabs(entry.second.mdV[VZ] - agent_pos.mdV[VZ]) > GHOST_RANGE_M + 4.0))
        {
            continue;
        }
        LLViewerObject* object = gObjectList.findObject(entry.first);
        if (object && !object->isDead() && object->isAvatar())
        {
            continue;
        }
        GhostState& ghost = sGhosts[entry.first];
        if (ghost.seenTick == 0)
        {
            ghost.since = now;
        }
        ghost.seenTick = sTickNo;
        if (!ghost.logged && now - ghost.since >= GHOST_GRACE)
        {
            ghost.logged = true;
            ++sCounters.ghosts;
            if (eventLine())
            {
                LL_INFOS("Avatar") << "placement watchdog: an avatar the sim places " << llformat("%.0f", dist)
                                   << " m from us has had no avatar object for " << llformat("%.0f", now - ghost.since)
                                   << " s (its full update never arrived; without its local ID there is nothing to "
                                      "request)" << LL_ENDL;
            }
        }
    }
    for (auto it = sGhosts.begin(); it != sGhosts.end();)
    {
        if (it->second.seenTick != sTickNo)
        {
            it = sGhosts.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void logSummary(F64 now)
{
    if (now < sNextSummary)
    {
        return;
    }
    sNextSummary = now + SUMMARY_PERIOD;
    if (!sCounters.any())
    {
        return;
    }
    U32 hidden_now = 0, off_now = 0;
    F64 oldest = 0.0;
    for (const auto& entry : sStates)
    {
        if (entry.second.problem == PROBLEM_ORPHANED)
        {
            ++hidden_now;
            oldest = llmax(oldest, now - entry.second.problemSince);
        }
        else if (entry.second.problem != PROBLEM_NONE)
        {
            ++off_now;
        }
    }
    LL_INFOS("Avatar") << "avatar placement (last minute): " << sCounters.hidden << " hidden waiting for a seat, "
                       << sCounters.placed << " placed when it arrived, " << sCounters.settledStanding << " stood up and "
                       << sCounters.settledSeated << " sat elsewhere before it did, " << sCounters.seatsRemoved
                       << " seats removed under a seated avatar | watchdog: " << sCounters.requests << " full-update requests, "
                       << sCounters.answered << " answered, " << sCounters.seatsLoaded << " seats loaded from the cache, "
                       << sCounters.fixed << " fixed, " << sCounters.gaveUp << " gave up, " << sCounters.ghosts
                       << " avatars near us with no object | now: " << hidden_now << " hidden (oldest "
                       << llformat("%.0f", oldest) << " s), " << off_now << " misplaced"
                       << (sCounters.linesSuppressed ? llformat(" | %u lines suppressed", sCounters.linesSuppressed) : std::string())
                       << LL_ENDL;
    sCounters = Counters();
}
} // namespace

// static
void SLAvatarPlacement::tick()
{
    const F64 now = nowSeconds();
    if (now < sNextTick)
    {
        return;
    }
    sNextTick = now + TICK_PERIOD;
    // Not while teleporting: the old regions' avatars and seats are being torn down.
    if (!isAgentAvatarValid() || !gAgent.getRegion() || gAgent.getTeleportState() != LLAgent::TELEPORT_NONE)
    {
        return;
    }
    ++sTickNo;

    std::unordered_map<LLUUID, LLVector3d> coarse;
    collectCoarse(coarse);

    for (LLCharacter* character : LLCharacter::sInstances)
    {
        LLVOAvatar* avatar = (LLVOAvatar*)character;
        if (!isOtherAvatar(avatar) || !avatar->getRegion())
        {
            continue;
        }
        AvatarState& st = sStates[avatar->getID()];
        st.seenTick = sTickNo;
        const EProblem problem = evaluate(avatar, st, coarse, now);
        if (problem == PROBLEM_NONE)
        {
            if (st.problem != PROBLEM_NONE && st.attempts > 0)
            {
                ++sCounters.fixed;
                if (eventLine())
                {
                    LL_INFOS("Avatar") << "placement watchdog: " << who(avatar) << " placed again after "
                                       << llformat("%.1f", now - st.problemSince) << " s ("
                                       << problemText(st.problem) << " before; " << st.attempts << " request(s))"
                                       << LL_ENDL;
                }
            }
            st.problem = PROBLEM_NONE;
            st.problemSince = -1.0;
            st.attempts = 0;
            st.awaiting = false;
            st.gaveUp = false;
            continue;
        }
        if (st.problem == PROBLEM_NONE)
        {
            if (problem == PROBLEM_SEAT_REMOVED)
            {
                ++sCounters.seatsRemoved;
            }
            st.problemSince = problem == PROBLEM_ORPHANED       ? st.orphanSince
                              : problem == PROBLEM_SEAT_REMOVED ? st.seatRemovedAt
                                                                : now;
            st.attempts = 0;
            st.gaveUp = false;
            st.nextAttempt = st.problemSince + graceFor(problem);
        }
        st.problem = problem;
        if (st.gaveUp || now < st.nextAttempt)
        {
            continue;
        }
        if (st.attempts >= MAX_ATTEMPTS)
        {
            st.gaveUp = true;
            ++sCounters.gaveUp;
            if (eventLine())
            {
                LL_INFOS("Avatar") << "placement watchdog: " << who(avatar) << " still " << problemText(problem)
                                   << " after " << MAX_ATTEMPTS << " requests over "
                                   << llformat("%.0f", now - st.problemSince) << " s; " << lastFullText(st, now)
                                   << "; no more requests until it changes" << LL_ENDL;
            }
            continue;
        }
        sendRequest(avatar, st, now);
    }

    for (auto it = sStates.begin(); it != sStates.end();)
    {
        if (it->second.seenTick != sTickNo)
        {
            it = sStates.erase(it);
        }
        else
        {
            ++it;
        }
    }

    checkGhosts(coarse, now);
    logSummary(now);
}

// static
void SLAvatarPlacement::noteOrphaned(LLViewerObject* avatar, U32 parent_local_id)
{
    if (!isOtherAvatar(avatar))
    {
        return;
    }
    AvatarState& st = sStates[avatar->getID()];
    st.orphanParent = parent_local_id;
    if (st.orphanSince < 0.0)
    {
        st.orphanSince = nowSeconds();
        ++sCounters.hidden;
        if (!sFirstOrphanLogged)
        {
            sFirstOrphanLogged = true;
            LL_INFOS("Avatar") << "an avatar is seated on an object not received yet: hidden until it arrives (else "
                                  "drawn near the region origin) -- " << who(avatar) << ", seat local "
                               << parent_local_id << "; further ones in the once-a-minute avatar placement line"
                               << LL_ENDL;
        }
    }
}

// static
void SLAvatarPlacement::noteSeatArrived(LLViewerObject* avatar)
{
    if (!isOtherAvatar(avatar))
    {
        return;
    }
    ++sCounters.placed;
    auto it = sStates.find(avatar->getID());
    if (it != sStates.end())
    {
        it->second.orphanSince = -1.0;
    }
}

// static
void SLAvatarPlacement::noteOrphanSettled(LLViewerObject* avatar, bool parented)
{
    if (!isOtherAvatar(avatar))
    {
        return;
    }
    ++(parented ? sCounters.settledSeated : sCounters.settledStanding);
    const F64 now = nowSeconds();
    auto it = sStates.find(avatar->getID());
    F64 waited = -1.0;
    U32 seat = 0;
    if (it != sStates.end())
    {
        if (it->second.orphanSince >= 0.0)
        {
            waited = now - it->second.orphanSince;
        }
        seat = it->second.orphanParent;
        it->second.orphanSince = -1.0;
    }
    if (eventLine())
    {
        LL_INFOS("Avatar") << "placement: " << who(avatar) << " stopped waiting for its seat (local " << seat << ")"
                           << (waited >= 0.0 ? llformat(" after %.1f s", waited) : std::string())
                           << ": the sim now has it " << (parented ? "seated on an object we have" : "standing")
                           << "; shown again (it used to stay hidden until that seat arrived)" << LL_ENDL;
    }
}

// static
void SLAvatarPlacement::noteSeatRemoved(LLViewerObject* avatar)
{
    if (!isOtherAvatar(avatar))
    {
        return;
    }
    // Only noted here: a region teardown kills the seat and then the avatar, so the tick
    // (which skips dead avatars) counts and logs it.
    sStates[avatar->getID()].seatRemovedAt = nowSeconds();
}

// static
void SLAvatarPlacement::noteFullUpdate(LLViewerObject* avatar)
{
    if (!isOtherAvatar(avatar))
    {
        return;
    }
    const F64 now = nowSeconds();
    AvatarState& st = sStates[avatar->getID()];
    st.lastFull = now;
    if (st.awaiting)
    {
        st.awaiting = false;
        ++sCounters.answered;
        if (eventLine())
        {
            LL_INFOS("Avatar") << "placement watchdog: full update for " << who(avatar) << " arrived "
                               << llformat("%.1f", now - st.lastRequest) << " s after the request (parent "
                               << (avatar->getParent() ? "known" : (avatar->isOrphaned() ? "still missing" : "none"))
                               << ")" << LL_ENDL;
        }
    }
}
