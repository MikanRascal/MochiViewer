/**
 * @file llchunkedpurge.cpp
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

#include "llviewerprecompiledheaders.h"
#include "llchunkedpurge.h"

#include "llaisapi.h"
#include "llappviewer.h"
#include "llcallbacklist.h"
#include "llfoldertype.h"
#include "llinventorymodel.h"
#include "llinventorymodelbackgroundfetch.h"
#include "llnotificationsutil.h"
#include "lltimer.h"
#include "llviewerinventory.h"

#include <algorithm>
#include <limits>
#include <string_view>
#include <new>
#include <utility>
#include <vector>

///----------------------------------------------------------------------------
/// How it works
///
/// Each step snapshots the folder tree under the root from the local model,
/// then sends ONE request:
///  - the final request (the user's original PurgeDescendents(root), or
///    RemoveCategory(root) in REMOVE_FOLDER mode) once the whole remainder has
///    at most `threshold` subfolders and was not already refused at that size;
///  - otherwise RemoveCategory(F) for the first folder F (depth-first) under the
///    root whose subtree has at most `threshold` folders. An unchanged refused
///    subtree exceeds the reduced threshold. Bigger subtrees are descended into.
/// The next step runs from the idle pump once the reply arrived; by then
/// AISUpdate has applied the server's reply to the model, so the next snapshot
/// reflects exactly what the server removed. On a "too many subcategories"
/// refusal the threshold halves (min 1) and the refused folder is split into
/// its pieces by the next plan; no request is ever sent twice.
///----------------------------------------------------------------------------

namespace
{
    constexpr S32 CHUNK_INITIAL_THRESHOLD = 500;   // folders per request to start with
    constexpr F32 CHUNK_PROGRESS_INTERVAL = 10.f;  // seconds between progress tips
    constexpr F32 CHUNK_FETCH_TIMEOUT = 120.f;     // wait for a background fetch of the root
    constexpr F32 CHUNK_COPY_RECHECK = 1.f;        // re-plan interval while blocked by copies
    constexpr F32 CHUNK_COPY_WAIT_LOG = 30.f;      // log interval while blocked by copies
    constexpr F32 CHUNK_REPLY_WATCHDOG = 600.f;    // AIS's own HTTP timeout is much shorter

    constexpr size_t CHUNK_JOB_LIMIT = 32;
    constexpr size_t CHUNK_CALLBACK_LIMIT = 32;
    constexpr size_t CHUNK_TOKEN_LIMIT = CHUNK_JOB_LIMIT * CHUNK_CALLBACK_LIMIT;
    constexpr size_t CHUNK_NAME_BYTES = 1024;
    constexpr size_t CHUNK_JOB_BYTES = 128 * 1024;
    constexpr size_t CHUNK_SNAPSHOT_NODES = 65536;
    constexpr size_t CHUNK_SNAPSHOT_BYTES = 8 * 1024 * 1024;

    enum EPhase
    {
        PHASE_PLAN,
        PHASE_SUBMITTING,
        PHASE_WAIT_ADMISSION,
        PHASE_ADMISSION_PAUSED,
        PHASE_WAIT_REPLY,
        PHASE_WAIT_COPIES,
        PHASE_WAIT_FETCH
    };

    enum ERequest
    {
        REQ_REMOVE_SUBTREE,     // RemoveCategory(folder under the root)
        REQ_FINAL_PURGE_ROOT,   // PurgeDescendents(root)    (PURGE_CHILDREN mode)
        REQ_FINAL_REMOVE_ROOT   // RemoveCategory(root)      (REMOVE_FOLDER mode)
    };

    struct Job
    {
        U64 mJobID = 0;
        size_t mReservations = 0;
        bool mReady = false;
        bool mTerminal = false;
        LLUUID mRoot;
        LLChunkedPurge::EMode mMode = LLChunkedPurge::PURGE_CHILDREN;
        LLUUID mRootParent;     // the root must stay where the user confirmed it
        std::string mRootName;
        std::vector<LLPointer<LLInventoryCallback> > mDoneCBs;
    };

    struct State
    {
        std::vector<Job> mJobs;          // bounded preflight slots; active job at front
        size_t mLiveTokens = 0;
        U64 mNextJobID = 0;
        bool mCompleting = false;
        bool mServicing = false;
        bool mShutdownRequested = false;
        bool mIdleRegistered = false;
        bool mJobStarted = false;

        EPhase mPhase = PHASE_PLAN;
        S32 mThreshold = CHUNK_INITIAL_THRESHOLD;
        // One root boundary plus the monotone global threshold replaces
        // per-folder history. Successful subtrees must disappear from model.
        S32 mRootRefusedFolders = 0;
        bool mFetchTried = false;

        // The request in flight.
        U64 mToken = 0;
        LLUUID mTarget;
        S32 mTargetFolders = 0;
        ERequest mRequest = REQ_REMOVE_SUBTREE;
        bool mReplied = false;
        bool mReplyOK = false;
        U32 mAdmissionAllocationAttempts = 0;
        S32 mReplyStatus = 0;
        bool mReplyTooMany = false;

        // Current job's stats.
        S32 mStartFolders = 0;
        S32 mStartItems = 0;
        U32 mRequestsOK = 0;
        U32 mRefusals = 0;
        LLTimer mJobTimer;
        LLTimer mProgressTimer;
        LLTimer mPhaseTimer;
        LLTimer mCopyLogTimer;
    };

    // Never destroyed: holds callers' callbacks (shutdown() releases them).
    State& state()
    {
        alignas(State) static unsigned char storage[sizeof(State)];
        static State* sState = new (storage) State;
        return *sState;
    }

    struct Node
    {
        LLUUID mID;
        S32 mFolders = 1;           // folders in this subtree, including this one
        bool mProtected = false;    // this folder is a protected (system) type
        bool mHasProtected = false; // this folder or one below it is
    };

    struct SnapshotScratch
    {
        std::vector<Node> mNodes;
        std::vector<S32> mParents;
        std::vector<std::pair<LLUUID, S32>> mStack;
    };
    static_assert(CHUNK_SNAPSHOT_NODES * (sizeof(Node) + sizeof(S32)
                    + sizeof(std::pair<LLUUID, S32>)) <= CHUNK_SNAPSHOT_BYTES,
                  "purge scratch types exceed the retained byte budget");

    SnapshotScratch& snapshot_scratch()
    {
        static SnapshotScratch scratch;
        return scratch;
    }

    std::vector<Node>& snapshot_nodes() { return snapshot_scratch().mNodes; }

    // Allocated before the original mutation. Charge actual retained capacity,
    // not logical size; a workspace is shared serially, never copied per job.
    bool prepare_snapshot()
    {
        auto& w = snapshot_scratch();
        w.mNodes.reserve(CHUNK_SNAPSHOT_NODES);
        w.mParents.reserve(CHUNK_SNAPSHOT_NODES);
        w.mStack.reserve(CHUNK_SNAPSHOT_NODES);
        const bool fits = w.mNodes.capacity() <= CHUNK_SNAPSHOT_NODES
            && w.mParents.capacity() <= CHUNK_SNAPSHOT_NODES
            && w.mStack.capacity() <= CHUNK_SNAPSHOT_NODES
            && w.mNodes.capacity() * sizeof(Node)
                + w.mParents.capacity() * sizeof(S32)
                + w.mStack.capacity() * sizeof(std::pair<LLUUID, S32>) <= CHUNK_SNAPSHOT_BYTES;
        if (!fits)
        {
            SnapshotScratch empty;
            w.mNodes.swap(empty.mNodes);
            w.mParents.swap(empty.mParents);
            w.mStack.swap(empty.mStack);
        }
        return fits;
    }

    // Pre-order with bounded scratch and no growth after preflight. Empty output
    // is a local planning refusal, never permission to send a smaller guess.
    void snapshot_tree(const LLUUID& root, std::vector<Node>& nodes, S32& items_total)
    {
        auto& w = snapshot_scratch();
        nodes.clear();
        items_total = 0;
        w.mParents.clear();
        w.mStack.clear();
        if (nodes.capacity() < CHUNK_SNAPSHOT_NODES
            || w.mParents.capacity() < CHUNK_SNAPSHOT_NODES
            || w.mStack.capacity() < CHUNK_SNAPSHOT_NODES) return;
        w.mStack.emplace_back(root, -1);
        while (!w.mStack.empty())
        {
            const auto entry = w.mStack.back();
            w.mStack.pop_back();
            if (nodes.size() == CHUNK_SNAPSHOT_NODES) { nodes.clear(); return; }
            const S32 index = static_cast<S32>(nodes.size());
            Node n;
            n.mID = entry.first;
            const auto* cat = gInventory.getCategory(entry.first);
            n.mProtected = cat && LLFolderType::lookupIsProtectedType(cat->getPreferredType());
            n.mHasProtected = n.mProtected;
            nodes.push_back(n);
            w.mParents.push_back(entry.second);
            LLInventoryModel::cat_array_t* cats = nullptr;
            LLInventoryModel::item_array_t* items = nullptr;
            gInventory.getDirectDescendentsOf(entry.first, cats, items);
            if (items)
            {
                if (items->size() > static_cast<size_t>(std::numeric_limits<S32>::max() - items_total))
                { nodes.clear(); return; }
                items_total += static_cast<S32>(items->size());
            }
            if (cats)
            {
                for (auto it = cats->rbegin(); it != cats->rend(); ++it)
                {
                    if (it->notNull())
                    {
                        if (w.mStack.size() >= CHUNK_SNAPSHOT_NODES - nodes.size())
                        { nodes.clear(); return; }
                        w.mStack.emplace_back((*it)->getUUID(), index);
                    }
                }
            }
        }
        for (S32 i = static_cast<S32>(nodes.size()) - 1; i > 0; --i)
        {
            Node& parent = nodes[w.mParents[i]];
            parent.mFolders += nodes[i].mFolders;
            parent.mHasProtected = parent.mHasProtected || nodes[i].mHasProtected;
        }
    }

    struct Plan
    {
        enum EKind { NONE, TARGET, FINAL, DONE, LIMIT } mKind = NONE;
        LLUUID mTarget;
        S32 mTargetFolders = 0;
        S32 mFoldersLeft = 0;       // folders under the root (root excluded)
        S32 mItemsLeft = 0;
        bool mBlockedByCopies = false;
        bool mProtectedRemains = false;
    };

    // Success must remove its subtree from the model before planning continues.
    // Each splittable refusal lowers the monotone threshold strictly below the
    // refused size. Only the original root boundary needs separate storage;
    // unit refusals stop the job before another plan can replay that leaf.
    bool may_target(const LLUUID& id, S32 folders)
    {
        const State& s = state();
        if (s.mJobs.empty() || folders > s.mThreshold) return false;
        return id != s.mJobs.front().mRoot || folders < s.mRootRefusedFolders;
    }

    Plan make_plan(const Job& job)
    {
        State& s = state();
        Plan p;
        auto& nodes = snapshot_nodes();
        snapshot_tree(job.mRoot, nodes, p.mItemsLeft);
        if (nodes.empty()) { p.mKind = Plan::LIMIT; return p; }
        p.mFoldersLeft = nodes[0].mFolders - 1;
        for (size_t i = 1; i < nodes.size(); ++i)
        {
            if (nodes[i].mProtected)
            {
                p.mProtectedRemains = true;
                break;
            }
        }

        // Nothing under the root can be a copy source unless the root itself
        // reports one: skip the per-folder checks (each walks the pending
        // sources) in the common case, where they would cost seconds per plan.
        const bool copies_under_root = LLInventoryCopyPacer::hasPendingCopyFrom(job.mRoot);

        if (job.mMode == LLChunkedPurge::PURGE_CHILDREN && p.mFoldersLeft == 0 && p.mItemsLeft == 0)
        {
            p.mKind = Plan::DONE;
            return p;
        }

        // The original request on the whole remainder, once it is small enough
        // and smaller than when the server refused it.
        // (The root is compared by its subfolders: it is never removed on its own
        // in PURGE_CHILDREN mode, and in REMOVE_FOLDER mode it is the last one.)
        if (p.mFoldersLeft <= s.mThreshold && may_target(job.mRoot, nodes[0].mFolders) && !p.mProtectedRemains)
        {
            if (!copies_under_root)
            {
                p.mKind = Plan::FINAL;
                p.mTarget = job.mRoot;
                p.mTargetFolders = nodes[0].mFolders;
                return p;
            }
            p.mBlockedByCopies = true;
        }

        // Otherwise the LARGEST subtree under the root that fits the working size, so each request
        // removes as much as the server allows (picking the first fit in pre-order deleted wide
        // trees one small leaf folder at a time). A fitting subtree is taken whole: its pieces are
        // never considered on their own, since they are smaller.
        size_t best = 0;
        size_t i = 1;
        while (i < nodes.size())
        {
            const Node& n = nodes[i];
            if (n.mProtected)
            {
                i += n.mFolders;    // never touch a system folder or anything in it
                continue;
            }
            if (!n.mHasProtected && may_target(n.mID, n.mFolders))
            {
                if (!copies_under_root || !LLInventoryCopyPacer::hasPendingCopyFrom(n.mID))
                {
                    if (!best || n.mFolders > nodes[best].mFolders)
                    {
                        best = i;
                    }
                    i += n.mFolders;    // its pieces are smaller than it
                    continue;
                }
                p.mBlockedByCopies = true;
            }
            ++i;    // too big, refused, blocked or holds a system folder: try its pieces
        }
        if (best)
        {
            p.mKind = Plan::TARGET;
            p.mTarget = nodes[best].mID;
            p.mTargetFolders = nodes[best].mFolders;
        }
        return p;
    }

    void idle_pump(void*);

    void register_idle()
    {
        State& s = state();
        if (!s.mIdleRegistered)
        {
            gIdleCallbacks.addFunction(idle_pump, nullptr);
            s.mIdleRegistered = true;
        }
    }

    void unregister_idle()
    {
        State& s = state();
        if (s.mIdleRegistered)
        {
            gIdleCallbacks.deleteFunction(idle_pump, nullptr);
            s.mIdleRegistered = false;
        }
    }

    void reset_job_state()
    {
        State& s = state();
        s.mJobStarted = false;
        s.mPhase = PHASE_PLAN;
        s.mAdmissionAllocationAttempts = 0;
        s.mRootRefusedFolders = 0;
        s.mFetchTried = false;
        s.mTarget.setNull();
        s.mReplied = false;
        s.mRequestsOK = 0;
        s.mRefusals = 0;
        // mThreshold is kept: the server's limit does not change between jobs.
        // mToken keeps counting so a late reply never matches a new request.
    }

    void count_remaining(const LLUUID& root, S32& folders, S32& items)
    {
        folders = 0;
        items = 0;
        if (gInventory.getCategory(root))
        {
            auto& nodes = snapshot_nodes();
            snapshot_tree(root, nodes, items);
            folders = nodes.empty() ? -1 : nodes[0].mFolders - 1;
        }
    }

    auto find_job(U64 id)
    {
        auto& jobs = state().mJobs;
        return std::find_if(jobs.begin(), jobs.end(),
                            [id](const Job& job) { return job.mJobID == id; });
    }

    void release_reservation(U64 id, bool pending, bool counted) noexcept
    {
        if (!counted) return;
        auto& s = state();
        --s.mLiveTokens;
        auto it = find_job(id);
        if (it == s.mJobs.end()) return; // shutdown invalidated the slot
        if (pending) --it->mReservations;
        if (!s.mCompleting && !it->mReservations && it->mDoneCBs.empty()
            && (!it->mReady || it->mTerminal))
        {
            // An active job may have a null completion callback; it still owns
            // its mutation until terminal. mReady remains set while it runs.
            s.mJobs.erase(it);
            if (s.mJobs.empty()) unregister_idle();
        }
    }

    void fire_done(Job& job)
    {
        // Capacity remains charged through callback invocation. Remove each
        // callback before calling it: throws/reentrancy cannot apply it twice.
        while (!job.mDoneCBs.empty())
        {
            auto cb = std::move(job.mDoneCBs.front());
            job.mDoneCBs.erase(job.mDoneCBs.begin());
            if (cb.notNull())
            {
                try { cb->fire(LLUUID::null); }
                catch (...) // terminal callback already consumed, never replay
                {
                    try { LL_WARNS("ChunkedPurge") << "Purge completion callback failed" << LL_ENDL; }
                    catch (...) {}
                }
            }
        }
    }

    void retire_terminal_jobs()
    {
        auto& s = state();
        s.mJobs.erase(std::remove_if(s.mJobs.begin(), s.mJobs.end(), [](const Job& job)
            { return job.mTerminal && !job.mReservations && job.mDoneCBs.empty(); }), s.mJobs.end());
        if (s.mJobs.empty()) unregister_idle();
    }

    void finish_job(std::string_view)
    {
        State& s = state();
        Job& job = s.mJobs.front();
        s.mCompleting = true;
        job.mTerminal = true;
        job.mReady = false;
        fire_done(job);
        // Presentation is best effort; allocation cannot lose a terminal cb.
        try
        {
            LL_INFOS("ChunkedPurge") << "Chunked delete: finished; queued_jobs=" << s.mJobs.size()
                                     << " completed_requests=" << s.mRequestsOK << LL_ENDL;
            LLSD args;
            args["FOLDER"] = job.mRootName;
            args["REQUESTS"] = (S32)s.mRequestsOK;
            LLNotificationsUtil::add("SLChunkedPurgeDone", args);
        }
        catch (...) {}
        reset_job_state();
        s.mCompleting = false;
        retire_terminal_jobs();
    }

    // A terminal failure is visible and settles callbacks, never retries an
    // uncertain mutation. Preflight-only slots stay reserved until released.
    void stop_all(std::string_view reason)
    {
        State& s = state();
        s.mCompleting = true;
        bool first = true;
        for (auto& job : s.mJobs)
        {
            // A preflight for an unrelated original request is not a queued
            // fallback and must not be cancelled by this job's terminal result.
            if (!job.mReady) continue;
            job.mTerminal = true;
            job.mReady = false;
            fire_done(job);
            try
            {
                S32 folders = 0, items = 0;
                count_remaining(job.mRoot, folders, items);
                LL_WARNS("ChunkedPurge") << "Chunked delete: stopped; queued_jobs=" << s.mJobs.size()
                                         << " completed_requests=" << s.mRequestsOK << LL_ENDL;
                LLSD args;
                args["FOLDER"] = job.mRootName;
                args["REASON"] = first ? std::string(reason) : std::string("an earlier delete in parts stopped");
                args["FOLDERS"] = folders;
                args["ITEMS"] = items;
                LLNotificationsUtil::add("SLChunkedPurgeStopped", args);
            }
            catch (...) {}
            first = false;
        }
        reset_job_state();
        s.mCompleting = false;
        retire_terminal_jobs();
    }

    void begin_job(Job& job)
    {
        State& s = state();
        reset_job_state();
        s.mJobStarted = true;
        count_remaining(job.mRoot, s.mStartFolders, s.mStartItems);
        if (s.mStartFolders < 0)
        {
            s.mPhase = PHASE_ADMISSION_PAUSED;
            inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::TooLarge));
            return;
        }
        // The user's own request on the root was just refused at this size: the
        // final request may only go out once the tree is smaller than that.
        const S32 root_folders = s.mStartFolders + 1;
        s.mRootRefusedFolders = root_folders;
        if (root_folders <= s.mThreshold)
        {
            s.mThreshold = llmax(1, root_folders / 2);
        }
        s.mJobTimer.reset();
        s.mProgressTimer.reset();
        LL_INFOS("ChunkedPurge") << "Chunked delete: started; queued_jobs=" << s.mJobs.size()
                                 << " completed_requests=" << s.mRequestsOK << LL_ENDL;
        LLSD args;
        args["FOLDER"] = job.mRootName;
        args["FOLDERS"] = s.mStartFolders;
        args["ITEMS"] = s.mStartItems;
        LLNotificationsUtil::add("SLChunkedPurgeStarted", args);
    }

    void on_reply(U64 token, bool ok, S32 status, const std::string& error)
    {
        State& s = state();
        if (s.mJobs.empty() || token != s.mToken
            || (s.mPhase != PHASE_WAIT_REPLY && s.mPhase != PHASE_SUBMITTING) || s.mReplied)
        {
            LL_INFOS("ChunkedPurge") << "Ignoring a reply for a request no longer awaited (token " << token
                                     << ", " << (ok ? "success" : "failure") << ")" << LL_ENDL;
            return;
        }
        // Only record it: the next request goes out from the idle pump, not
        // from inside the AIS coroutine.
        s.mReplied = true;
        s.mReplyOK = ok;
        s.mReplyStatus = status;
        s.mReplyTooMany = !ok && AISAPI::isTooManySubcategories(status, error);
    }

    // The confinement re-check, against the model as it is right now. Returns
    // an empty string when target may be sent the given request.
    std::string recheck_target(const Job& job, const LLUUID& target, ERequest request)
    {
        const LLViewerInventoryCategory* cat = gInventory.getCategory(target);
        if (!cat)
        {
            return "it no longer exists";
        }
        if (LLFolderType::lookupIsProtectedType(cat->getPreferredType()))
        {
            if (target != job.mRoot || request == REQ_FINAL_REMOVE_ROOT)
            {
                return "it is a system folder";
            }
        }
        if (target == job.mRoot)
        {
            if (request == REQ_REMOVE_SUBTREE)
            {
                return "it is the confirmed folder itself";
            }
            if (request == REQ_FINAL_REMOVE_ROOT && job.mMode != LLChunkedPurge::REMOVE_FOLDER)
            {
                return "removing the confirmed folder itself was not requested";
            }
            if (cat->getParentUUID() != job.mRootParent)
            {
                return "it was moved";
            }
        }
        else
        {
            if (request != REQ_REMOVE_SUBTREE)
            {
                return "internal error: final request on a non-root folder";
            }
            if (!gInventory.isObjectDescendentOf(target, job.mRoot))
            {
                return "it is no longer inside the folder being emptied";
            }
        }
        if (LLInventoryCopyPacer::hasPendingCopyFrom(target))
        {
            return "item copies from it are still in progress";
        }
        return std::string();
    }

    void send_request(Job& job, const LLUUID& target, S32 folders, ERequest request)
    {
        State& s = state();
        const std::string why_not = recheck_target(job, target, request);
        if (!why_not.empty())
        {
            // No per-folder skip cache: a changed confinement/copy/protection
            // precondition ends this operation visibly before any submission.
            stop_all("the source inventory changed before admission: " + why_not);
            return;
        }
        if (!AISAPI::isAvailable())
        {
            stop_all("the inventory service is not available");
            return;
        }

        if (s.mToken == std::numeric_limits<U64>::max())
        {
            s.mPhase = PHASE_ADMISSION_PAUSED;
            inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::Closed));
            return;
        }
        const U64 token = ++s.mToken;
        s.mTarget = target;
        s.mTargetFolders = folders;
        s.mRequest = request;
        s.mReplied = false;
        s.mReplyOK = false;
        s.mReplyStatus = 0;
        s.mReplyTooMany = false;
        // A possible synchronous accepted completion can be recorded during
        // submission, but no response watchdog runs before actual admission.
        s.mPhase = PHASE_SUBMITTING;
        auto admission = LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
        try
        {
            AISAPI::completion_t on_ok = [token](const LLUUID&) { on_reply(token, true, 0, std::string()); };
            AISAPI::failure_t on_fail = [token](S32 status, const std::string& error) { on_reply(token, false, status, error); };
            admission = request == REQ_FINAL_PURGE_ROOT
                ? AISAPI::PurgeDescendents(target, on_ok, on_fail)
                : AISAPI::RemoveCategory(target, on_ok, on_fail);
        }
        catch (const std::bad_alloc&) {}
        if (admission.accepted() || s.mReplied)
        {
            // A synchronous reply proves that invocation began even if a
            // broken downstream boundary subsequently reports local refusal.
            s.mPhase = PHASE_WAIT_REPLY;
            s.mAdmissionAllocationAttempts = 0;
            s.mPhaseTimer.reset();
            return;
        }
        // Keep the original job/target/callbacks. Planning revalidates the model
        // and user-confirmed root before trying another *local* admission.
        s.mPhase = PHASE_WAIT_ADMISSION;
        s.mPhaseTimer.reset();
        if (admission.code() == LLAdmission::Code::Busy) return;
        if (admission.code() == LLAdmission::Code::AllocationDeferred
            && ++s.mAdmissionAllocationAttempts < 3) return;
        s.mPhase = PHASE_ADMISSION_PAUSED;
        inventory_operation_admitted(admission);
    }

    void handle_reply(Job& job)
    {
        State& s = state();
        if (s.mReplyOK)
        {
            ++s.mRequestsOK;
            if (s.mRequest != REQ_REMOVE_SUBTREE)
            {
                finish_job("final request succeeded");
                return;
            }
            if (gInventory.getCategory(s.mTarget))
            {
                // The model must follow the server's reply; if it did not, our
                // picture of what is left is wrong, so do not guess further.
                stop_all("the viewer's inventory did not reflect the server's reply (relog to resync)");
                return;
            }
            s.mPhase = PHASE_PLAN;
            return;
        }

        if (s.mReplyTooMany)
        {
            ++s.mRefusals;
            const S32 old_threshold = s.mThreshold;
            s.mThreshold = llmax(1, llmin(s.mThreshold, s.mTargetFolders) / 2);
            if (s.mTarget == job.mRoot) s.mRootRefusedFolders = s.mTargetFolders;
            if (s.mTargetFolders <= 1)
            {
                // At threshold1 there is no smaller mutation to derive. Keeping
                // only the global threshold must never replay this same leaf.
                stop_all("the server refused a piece that cannot be split further");
                return;
            }
            s.mPhase = PHASE_PLAN;
            try
            {
                LL_INFOS("ChunkedPurge") << "Chunked delete refusal; status=" << s.mReplyStatus
                                         << " folders=" << s.mTargetFolders << " threshold=" << old_threshold
                                         << "->" << s.mThreshold << LL_ENDL;
            }
            catch (...) {}
            return;
        }

        stop_all("inventory request failed; deletion was not retried");
    }

    void plan_and_send(Job& job)
    {
        State& s = state();
        const LLViewerInventoryCategory* root = gInventory.getCategory(job.mRoot);
        if (!root)
        {
            if (job.mMode == LLChunkedPurge::REMOVE_FOLDER)
            {
                finish_job("the folder is gone");
            }
            else
            {
                stop_all("'" + job.mRootName + "' no longer exists");
            }
            return;
        }
        if (root->getParentUUID() != job.mRootParent)
        {
            stop_all("'" + job.mRootName + "' was moved");
            return;
        }

        const Plan plan = make_plan(job);

        if (s.mProgressTimer.getElapsedTimeF32() > CHUNK_PROGRESS_INTERVAL)
        {
            s.mProgressTimer.reset();
            LLSD args;
            args["FOLDER"] = job.mRootName;
            args["COUNT"] = plan.mFoldersLeft;
            args["ITEMS"] = plan.mItemsLeft;
            LLNotificationsUtil::add("SLChunkedPurgeProgress", args);
        }

        switch (plan.mKind)
        {
        case Plan::DONE:
            finish_job("nothing left");
            return;
        case Plan::FINAL:
            send_request(job, plan.mTarget, plan.mTargetFolders,
                         job.mMode == LLChunkedPurge::PURGE_CHILDREN ? REQ_FINAL_PURGE_ROOT : REQ_FINAL_REMOVE_ROOT);
            return;
        case Plan::TARGET:
            send_request(job, plan.mTarget, plan.mTargetFolders, REQ_REMOVE_SUBTREE);
            return;
        case Plan::LIMIT:
            s.mPhase = PHASE_ADMISSION_PAUSED;
            inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::TooLarge));
            return;
        case Plan::NONE:
            break;
        }

        if (plan.mBlockedByCopies)
        {
            if (s.mPhase != PHASE_WAIT_COPIES || s.mCopyLogTimer.getElapsedTimeF32() > CHUNK_COPY_WAIT_LOG)
            {
                LL_INFOS("ChunkedPurge") << "Chunked delete: waiting for copies; queued_jobs=" << s.mJobs.size()
                                 << " completed_requests=" << s.mRequestsOK << LL_ENDL;
                s.mCopyLogTimer.reset();
            }
            s.mPhase = PHASE_WAIT_COPIES;
            s.mPhaseTimer.reset();
            return;
        }
        if (!s.mFetchTried && !plan.mProtectedRemains)
        {
            // The server sees more subfolders than the model: load the tree
            // (read-only) and plan again.
            s.mFetchTried = true;
            LL_INFOS("ChunkedPurge") << "Chunked delete: fetching remainder; queued_jobs=" << s.mJobs.size()
                                 << " completed_requests=" << s.mRequestsOK << LL_ENDL;
            LLInventoryModelBackgroundFetch::instance().start(job.mRoot, true);
            s.mPhase = PHASE_WAIT_FETCH;
            s.mPhaseTimer.reset();
            return;
        }
        stop_all(plan.mProtectedRemains
                     ? std::string("it contains a system folder, which cannot be deleted")
                     : std::string("the server refuses even the smallest piece the viewer can see"));
    }

    void service_jobs()
    {
        State& s = state();
        if (s.mJobs.empty())
        {
            unregister_idle();
            return;
        }
        if (gDisconnected || LLApp::isExiting())
        {
            LLChunkedPurge::shutdown();
            return;
        }

        if (!s.mJobStarted)
        {
            // An original request may still be in flight for an earlier
            // preflight slot. It must not stall another activated fallback.
            const auto ready = std::find_if(s.mJobs.begin(), s.mJobs.end(),
                [](const Job& candidate) { return candidate.mReady; });
            if (ready == s.mJobs.end()) return;
            std::rotate(s.mJobs.begin(), ready, ready + 1);
        }
        Job& job = s.mJobs.front();
        if (job.mTerminal)
        {
            s.mCompleting = true;
            job.mReady = false;
            fire_done(job);
            s.mCompleting = false;
            retire_terminal_jobs();
            return;
        }
        if (!s.mJobStarted)
        {
            begin_job(job);
        }

        switch (s.mPhase)
        {
        case PHASE_SUBMITTING:
        case PHASE_ADMISSION_PAUSED:
            return;
        case PHASE_WAIT_ADMISSION:
            if (s.mPhaseTimer.getElapsedTimeF32() < 0.25f) return;
            break;
        case PHASE_WAIT_REPLY:
            if (s.mReplied)
            {
                handle_reply(job);  // the next request goes out next frame
            }
            else if (s.mPhaseTimer.getElapsedTimeF32() > CHUNK_REPLY_WATCHDOG)
            {
                stop_all("no reply from the server");
            }
            return;
        case PHASE_WAIT_FETCH:
            if (LLInventoryModelBackgroundFetch::instance().folderFetchActive()
                && s.mPhaseTimer.getElapsedTimeF32() < CHUNK_FETCH_TIMEOUT)
            {
                return;
            }
            break;
        case PHASE_WAIT_COPIES:
            if (s.mPhaseTimer.getElapsedTimeF32() < CHUNK_COPY_RECHECK)
            {
                return;
            }
            break;
        case PHASE_PLAN:
            break;
        }
        plan_and_send(job);
    }
    void idle_pump(void*)
    {
        auto& s = state();
        if (s.mServicing || s.mCompleting) return;
        s.mServicing = true;
        try { service_jobs(); }
        catch (const std::bad_alloc&)
        {
            // Planning/presentation is rederivable. An accepted request is
            // retained unchanged until its reply, never resubmitted on OOM.
            if (s.mPhase != PHASE_WAIT_REPLY && s.mPhase != PHASE_SUBMITTING)
            {
                s.mPhase = ++s.mAdmissionAllocationAttempts < 3
                    ? PHASE_WAIT_ADMISSION : PHASE_ADMISSION_PAUSED;
                s.mPhaseTimer.reset();
            }
            try { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }
            catch (...) {}
        }
        catch (...)
        {
            // An unexpected boundary failure cannot authorize another write.
            // Keep live reply ownership; otherwise hold the source for review.
            if (s.mPhase != PHASE_WAIT_REPLY && s.mPhase != PHASE_SUBMITTING)
                s.mPhase = PHASE_ADMISSION_PAUSED;
            try { LL_WARNS("ChunkedPurge") << "Purge controller paused after boundary failure" << LL_ENDL; }
            catch (...) {}
        }
        s.mServicing = false;
        if (s.mShutdownRequested) LLChunkedPurge::shutdown();
    }

}

LLChunkedPurge::Reservation::~Reservation()
{
    release_reservation(mJob, mPending, mCounted);
}

LLAdmission LLChunkedPurge::reserve(const LLUUID& root_id, EMode mode, reservation_t& out) noexcept
{
    try
    {
        auto& s = state();
        if (gDisconnected || LLApp::isExiting() || s.mShutdownRequested)
            return LLAdmission::refused(LLAdmission::Code::Closed);
        if (s.mCompleting || s.mLiveTokens >= CHUNK_TOKEN_LIMIT)
            return LLAdmission::refused(LLAdmission::Code::Busy);
        const auto* root = gInventory.getCategory(root_id);
        if (!root) return LLAdmission::refused(LLAdmission::Code::Unavailable);
        if (root->getName().size() > CHUNK_NAME_BYTES)
            return LLAdmission::refused(LLAdmission::Code::TooLarge);
        if ((mode != PURGE_CHILDREN && mode != REMOVE_FOLDER)
            || (mode == REMOVE_FOLDER && LLFolderType::lookupIsProtectedType(root->getPreferredType())))
            return LLAdmission::refused(LLAdmission::Code::Unsupported);
        if (LLInventoryCopyPacer::hasPendingCopyFrom(root_id))
            return LLAdmission::refused(LLAdmission::Code::Busy);
        auto it = std::find_if(s.mJobs.begin(), s.mJobs.end(),
            [&](const Job& job) { return job.mRoot == root_id; });
        if (it != s.mJobs.end())
        {
            if (it->mMode != mode || it->mRootParent != root->getParentUUID()
                || it->mTerminal || it->mReservations + it->mDoneCBs.size() >= CHUNK_CALLBACK_LIMIT)
                return LLAdmission::refused(LLAdmission::Code::Busy);
        }
        else
        {
            if (s.mJobs.size() >= CHUNK_JOB_LIMIT)
                return LLAdmission::refused(LLAdmission::Code::Busy);
            for (const auto& job : s.mJobs)
                if (gInventory.isObjectDescendentOf(root_id, job.mRoot)
                    || gInventory.isObjectDescendentOf(job.mRoot, root_id))
                    return LLAdmission::refused(LLAdmission::Code::Busy);
            if (!prepare_snapshot()) return LLAdmission::refused(LLAdmission::Code::TooLarge);
            S32 items = 0;
            auto& nodes = snapshot_nodes();
            snapshot_tree(root_id, nodes, items);
            if (nodes.empty()) return LLAdmission::refused(LLAdmission::Code::TooLarge);
            s.mJobs.reserve(CHUNK_JOB_LIMIT);
            if (s.mJobs.capacity() > CHUNK_JOB_LIMIT
                || s.mNextJobID == std::numeric_limits<U64>::max())
                return LLAdmission::refused(LLAdmission::Code::TooLarge);
            Job job;
            job.mJobID = ++s.mNextJobID;
            job.mRoot = root_id;
            job.mMode = mode;
            job.mRootParent = root->getParentUUID();
            job.mRootName = root->getName();
            job.mDoneCBs.reserve(CHUNK_CALLBACK_LIMIT);
            if (job.mRootName.capacity() > CHUNK_NAME_BYTES
                || job.mDoneCBs.capacity() > CHUNK_CALLBACK_LIMIT)
                return LLAdmission::refused(LLAdmission::Code::TooLarge);
            const size_t retained = s.mJobs.capacity() * sizeof(Job)
                + CHUNK_TOKEN_LIMIT * sizeof(Reservation)
                + (s.mJobs.size() + 1) * (CHUNK_NAME_BYTES + 1
                    + CHUNK_CALLBACK_LIMIT * sizeof(LLPointer<LLInventoryCallback>));
            if (retained > CHUNK_JOB_BYTES)
                return LLAdmission::refused(LLAdmission::Code::TooLarge);
            s.mJobs.push_back(std::move(job));
            it = s.mJobs.end() - 1;
        }
        reservation_t token = new Reservation(it->mJobID);
        ++s.mLiveTokens;
        ++it->mReservations;
        token->mCounted = true;
        register_idle(); // also allocated before the original can be admitted
        out = std::move(token);
        return LLAdmission::admitted();
    }
    catch (const std::bad_alloc&)
    {
        auto& s = state();
        s.mJobs.erase(std::remove_if(s.mJobs.begin(), s.mJobs.end(), [](const Job& job)
            { return !job.mReady && !job.mReservations && job.mDoneCBs.empty(); }), s.mJobs.end());
        return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
    }
    catch (...) { return LLAdmission::refused(LLAdmission::Code::Unavailable); }
}

LLAdmission LLChunkedPurge::start(const reservation_t& token, LLPointer<LLInventoryCallback> done_cb) noexcept
{
    if (token.isNull() || !token->mCounted) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (!token->mPending) return LLAdmission::admitted(); // no duplicate aggregation
    auto& s = state();
    auto it = find_job(token->mJob);
    if (it == s.mJobs.end()) return LLAdmission::refused(LLAdmission::Code::Closed);
    // Each reservation already owns one callback slot, even for a null cb.
    // No allocations, scheduler registrations, copies of names, or writes here.
    it->mDoneCBs.push_back(std::move(done_cb));
    --it->mReservations;
    token.get()->mPending = false;
    it->mReady = true;
    return LLAdmission::admitted();
}

// Compatibility for the existing producer until its owner wires preflight.
// A late capacity refusal is explicit terminal failure, not a queued fallback.
void LLChunkedPurge::start(const LLUUID& root_id, EMode mode, LLPointer<LLInventoryCallback> done_cb)
{
    reservation_t token;
    const auto admitted = reserve(root_id, mode, token);
    if (admitted.accepted())
    {
        const auto activated = start(token, std::move(done_cb));
        (void)activated;
        return;
    }
    try { inventory_operation_admitted(admitted); } catch (...) {}
    if (done_cb.notNull())
    {
        try { done_cb->fire(LLUUID::null); } catch (...) {}
    }
}

// static
bool LLChunkedPurge::resumeAdmission(const LLUUID& root_id)
{
    State& s = state();
    if (s.mJobs.empty() || s.mJobs.front().mRoot != root_id
        || s.mPhase != PHASE_ADMISSION_PAUSED) return false;
    s.mAdmissionAllocationAttempts = 0;
    s.mPhase = PHASE_PLAN;
    return true;
}

// static
bool LLChunkedPurge::overlapsActiveJob(const LLUUID& id)
{
    const State& s = state();
    for (const Job& job : s.mJobs)
    {
        if (id == job.mRoot
            || gInventory.isObjectDescendentOf(id, job.mRoot)
            || gInventory.isObjectDescendentOf(job.mRoot, id))
        {
            return true;
        }
    }
    return false;
}

// static
void LLChunkedPurge::shutdown()
{
    State& s = state();
    s.mShutdownRequested = true;
    if (s.mCompleting) return; // callback stack still holds a stable Job&
    s.mCompleting = true;
    for (auto& job : s.mJobs)
    {
        job.mTerminal = true;
        fire_done(job);
    }
    s.mJobs.clear();
    reset_job_state();
    unregister_idle();
    s.mCompleting = false;
    s.mShutdownRequested = false;
    // mLiveTokens/mNextJobID survive: late originals cannot free new credits,
    // activate a reused job, or bypass the global token byte/count bound.
}
