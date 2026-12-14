/**
 * @file llchunkedpurge.h
 * @brief Deletes a folder tree in parts when the server refuses to delete it
 *        in one request ("Too many subcategories in request").
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors.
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

#ifndef LL_LLCHUNKEDPURGE_H
#define LL_LLCHUNKEDPURGE_H

#include "lluuid.h"
#include "llpointer.h"
#include "llrefcount.h"
#include "lladmission.h"

class LLInventoryCallback;

// Empty Trash / Purge on a folder with tens of thousands of subfolders is
// refused by AIS with 403 "Too many subcategories in request" and nothing is
// deleted. LLChunkedPurge then deletes the same tree in smaller pieces,
// automatically (the user already confirmed the delete).
//
// Inventory-safety invariants (do not relax):
//  - only descendants of the confirmed root are ever targeted, re-checked right
//    before each request (isObjectDescendentOf + root not moved); never a
//    protected (system) folder, never anything with a pending #538 copy from it;
//  - the root itself is removed only in REMOVE_FOLDER mode, i.e. when the
//    refused request the user confirmed was the removal of that very folder;
//  - one request at a time, the next one only after the previous reply;
//  - a refused request is never resent: the refused subtree is split into
//    smaller (different) requests; any other failure stops everything;
//  - the local model changes only through the server's replies (AISUpdate).
class LLChunkedPurge
{
public:
    enum EMode
    {
        PURGE_CHILDREN, // the refused request was PurgeDescendents(root): root stays
        REMOVE_FOLDER   // the refused request was RemoveCategory(root): root goes too
    };

    // Main-thread-only credit for a possible fallback. Copying this intrusive
    // token allocates nothing; its last owner releases an unused reservation.
    class Reservation final : public LLRefCount
    {
        friend class LLChunkedPurge;
        explicit Reservation(U64 job) : mJob(job) {}
        Reservation(const Reservation&) = delete;
        Reservation& operator=(const Reservation&) = delete;
        ~Reservation() override;
        U64 mJob;
        bool mPending = true;
        bool mCounted = false;
    };
    using reservation_t = LLPointer<Reservation>;

    // MUST precede original mutation admission and callback-factory capture.
    // Refusal changes neither out nor the caller's callback/model/cursor.
    // Holds a job and callback credit, including while the original is live.
    static LLAdmission reserve(const LLUUID& root_id, EMode mode, reservation_t& out) noexcept;

    // Only after the original's definite too-many-subcategories refusal.
    // Consumes the preflight credit without allocating. Duplicate activation
    // of a token is a no-op; admission is not completion of a deletion.
    static LLAdmission start(const reservation_t& reservation,
                             LLPointer<LLInventoryCallback> done_cb) noexcept;

    // Called when the user-confirmed request on root_id was refused for having
    // too many subcategories. done_cb (may be null) fires once with a null id
    // when the job ends, successfully or not (as the AIS callback would have).
    static void start(const LLUUID& root_id, EMode mode, LLPointer<LLInventoryCallback> done_cb);

    // True if id is the root of a queued/running job, inside one, or contains one.
    // Deleting it now would race the job, so callers refuse with a notice.
    static bool overlapsActiveJob(const LLUUID& id);

    // Explicit source action resumes a locally refused, never-sent request.
    // It cannot replay a request which reached the server or timed out.
    static bool resumeAdmission(const LLUUID& root_id);

    // Disconnect/teardown: settles callbacks once, invalidates pending jobs;
    // late token owners remain charged until their final release.
    static void shutdown();
};

#endif // LL_LLCHUNKEDPURGE_H
