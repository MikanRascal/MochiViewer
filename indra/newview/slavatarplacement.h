/**
 * @file slavatarplacement.h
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

#ifndef SL_AVATAR_PLACEMENT_H
#define SL_AVATAR_PLACEMENT_H

#include "stdtypes.h"

class LLViewerObject;

// Another avatar's seat (its parent) comes in a full ObjectUpdate. Until it does, the avatar
// is an orphan: hidden, left out of LLWorld::getAvatars (no position for the radar, camera,
// position sync) and not selectable. A seat that is only in the object cache and that the
// cache cull never loads, a seat removed under a seated avatar, or a lost full update leave
// it so (or at the seat-relative position) until it next sits or stands, which is when the
// sim sends a full update again. Once a second this watchdog compares every other avatar with
// the sim's coarse location of it and, when one stays hidden or off, loads its seat from the
// cache or asks the sim for full updates (RequestMultipleObjects), at most three times per
// episode. Log lines (tag "Avatar") carry local IDs and region grid coordinates, never names
// or avatar IDs.
class SLAvatarPlacement
{
public:
    static void tick();

    // Hooks (other avatars only; the callers skip our own).
    static void noteOrphaned(LLViewerObject* avatar, U32 parent_local_id);   // orphanize
    static void noteSeatArrived(LLViewerObject* avatar);                     // findOrphans
    static void noteOrphanSettled(LLViewerObject* avatar, bool parented);    // unorphanize
    static void noteSeatRemoved(LLViewerObject* avatar);                     // seat's markDead
    static void noteFullUpdate(LLViewerObject* avatar);                      // full ObjectUpdate
};

#endif // SL_AVATAR_PLACEMENT_H
