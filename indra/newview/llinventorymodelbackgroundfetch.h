/**
 * @file llinventorymodelbackgroundfetch.h
 * @brief LLInventoryModelBackgroundFetch class header file
 *
 * $LicenseInfo:firstyear=2002&license=viewerlgpl$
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

#ifndef LL_LLINVENTORYMODELBACKGROUNDFETCH_H
#define LL_LLINVENTORYMODELBACKGROUNDFETCH_H

#include "lladmission.h"
#include <algorithm>
#include <array>
#include <new>
#include <memory>
#include <iterator>
#include <deque>
#include <list>

#include "llsingleton.h"
#include "lltimer.h"
#include "lluuid.h"
#include "httpcommon.h"
#include "httprequest.h"
#include "httpoptions.h"
#include "httpheaders.h"
#include "httphandler.h"

//~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Class LLInventoryModelBackgroundFetch
//
// This class handles background fetches, which are fetches of
// inventory folder.  Fetches can be recursive or not.
//~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
class LLSD;
struct LLInventoryReadIntent;
class LLInventoryModelBackgroundFetch : public LLSingleton<LLInventoryModelBackgroundFetch>
{
    LLSINGLETON(LLInventoryModelBackgroundFetch);
    ~LLInventoryModelBackgroundFetch();
public:
    static constexpr size_t MAX_FETCH_QUEUED = 2048;
    static constexpr size_t MAX_FORCED_FETCHES = 2048;
    static constexpr size_t MAX_LEGACY_BATCH = 10;
    static constexpr size_t MAX_LEGACY_READS = 12;
    class ReadLease;
    std::shared_ptr<ReadLease> reserveLegacyRead(const LLSD& body, bool folder, const uuid_vec_t& recursive);
    bool postLegacyRead(const std::string& url, const LLSD& body,
        const uuid_vec_t& recursive, bool folder, const char* label);

    // Atomic admission of at most two known folder reconciliation intents.
    // Accepted means held at this bounded read source, not transmitted. Busy or
    // allocation refusal leaves both original intents/queued requests unchanged.
    // An in-flight older read never satisfies this intent: a separate forced
    // source node waits for its completion, then issues one fresh followup.
    // Repeated failures coalesce on that node; a failure after its dispatch can
    // own the next pending generation. This is eventual reconciliation, never
    // proof that an uncertain server mutation committed.
    LLAdmission requestFolderResync(const LLUUID& first, const LLUUID& second = LLUUID::null);

    // Start background breadth-first fetching of inventory contents.
    // This gets triggered when performing a filter-search.
    void start(const LLUUID& cat_id = LLUUID::null, bool recursive = true);
    void scheduleFolderFetch(const LLUUID& cat_id, bool forced = false);
    void scheduleItemFetch(const LLUUID& item_id, bool forced = false);
    // For unknown IDs the caller must retain its bounded source/cursor on
    // refusal: there is no existing model object in which to retain intent.
    // Known IDs may be Accepted into model intent while the queue is full.
    LLAdmission requestItemFetch(const LLUUID& item_id, bool forced = false);

    typedef boost::function<void()> nullary_func_t;
    // AIS3 only, Fetches folder and everything links inside the folder point to
    // Intended for outfits
    LLAdmission fetchFolderAndLinks(const LLUUID& cat_id, const nullary_func_t& callback);
    // AIS3 only
    LLAdmission fetchCOF(const nullary_func_t& callback);

    void deferDescendantReads(const LLUUID& id);
    void serviceReadAdmission(); // model idle hook; no transport/consumer callback

    bool folderFetchActive() const;
    bool isEverythingFetched() const; // completing the fetch once per session should be sufficient

    bool libraryFetchStarted() const;
    bool libraryFetchCompleted() const;
    bool libraryFetchInProgress() const;

    bool inventoryFetchStarted() const;
    bool inventoryFetchCompleted() const;
    bool inventoryFetchInProgress() const;

    void findLostItems();
    void incrFetchCount(S32 fetching);
    void incrFetchFolderCount(S32 fetching);

    bool isBulkFetchProcessingComplete() const;
    void setAllFoldersFetched();

    typedef boost::function<void()> folders_fetched_callback_t;
    boost::signals2::connection setFetchCompletionCallback(folders_fetched_callback_t cb);

    void addRequestAtFront(const LLUUID& id, bool recursive, bool is_category);
    void addRequestAtBack(const LLUUID& id, bool recursive, bool is_category);

protected:
    bool isFolderFetchProcessingComplete() const;

    typedef enum {
        FT_DEFAULT = 0,
        FT_FORCED, // request non-recursively even if already loaded
        FT_CONTENT_RECURSIVE, // request content recursively
        FT_FOLDER_AND_CONTENT, // request folder, then content recursively
        FT_RECURSIVE, // request everything recursively
    } EFetchType;
    struct FetchQueueInfo
    {
        FetchQueueInfo(const LLUUID& id, EFetchType recursive, bool is_category = true)
            : mUUID(id),
            mIsCategory(is_category),
            mFetchType(recursive),
            mQueuedAt(LLTimer::getTotalSeconds()),
            mForceRead(recursive == FT_FORCED)
        {}

        LLUUID mUUID;
        bool mIsCategory;
        EFetchType mFetchType;
        F64 mQueuedAt; // #350: lets forced item refetches wait briefly for siblings
        bool mForceRead;
        bool mSingleRead = false;
    };
    // std::deque with a modification counter, so answers derived from the queue
    // contents (fetchQueueContainsNoDescendentsOf) can be memoized. Every mutation goes
    // through this interface and bumps the counter; reads are const-only.
    class fetch_queue_t
    {
    public:
        typedef std::deque<FetchQueueInfo>::const_iterator const_iterator;
        template<typename... Args> bool emplace_front(Args&&... args)
        {
            mAllocationFailure = false;
            if (mQueue.size() >= MAX_FETCH_QUEUED) { mOverflow = true; return false; }
            try { mQueue.emplace_front(std::forward<Args>(args)...); }
            catch (const std::bad_alloc&) { mAllocationFailure = mOverflow = true; return false; }
            ++mVersion; mAllocationFailure = false; return true;
        }
        template<typename... Args> bool emplace_back(Args&&... args)
        {
            mAllocationFailure = false;
            if (mQueue.size() >= MAX_FETCH_QUEUED) { mOverflow = true; return false; }
            try { mQueue.emplace_back(std::forward<Args>(args)...); }
            catch (const std::bad_alloc&) { mAllocationFailure = mOverflow = true; return false; }
            ++mVersion; mAllocationFailure = false; return true;
        }
        bool contains(const LLUUID& id) const
        {
            return std::any_of(mQueue.begin(), mQueue.end(), [&](const FetchQueueInfo& info) { return info.mUUID == id; });
        }
        void promoteForced(const LLUUID& id)
        {
            for (auto it = mQueue.begin(); it != mQueue.end(); ++it)
            {
                if (it->mUUID != id) continue;
                it->mForceRead = true;
                if (it->mFetchType == FT_DEFAULT) it->mFetchType = FT_FORCED;
                // Metadata-only rotation: priority promotion cannot allocate.
                std::rotate(mQueue.begin(), it, std::next(it));
                ++mVersion;
                break;
            }
        }
        bool allocationFailed() const { return mAllocationFailure; }
        bool rotateFrontToBack()
        {
            if (mQueue.size() < 2) return true;
            // One transient metadata copy; no caller can retain an overflow
            // entry. Append OOM keeps the original and its position intact.
            try { mQueue.emplace_back(mQueue.front()); }
            catch (const std::bad_alloc&) { mAllocationFailure = true; return false; }
            mQueue.pop_front();
            ++mVersion;
            mAllocationFailure = false;
            return true;
        }
        bool takeOverflow() { const bool value = mOverflow; mOverflow = false; return value; }
        void pop_front() { ++mVersion; mQueue.pop_front(); }
        void clear() { ++mVersion; mQueue.clear(); }
        template<typename Pred> size_t remove_if(Pred pred)
        {
            const size_t before = mQueue.size();
            mQueue.erase(std::remove_if(mQueue.begin(), mQueue.end(), pred), mQueue.end());
            if (mQueue.size() != before)
            {
                ++mVersion;
            }
            return before - mQueue.size();
        }
        bool empty() const { return mQueue.empty(); }
        size_t size() const { return mQueue.size(); }
        const FetchQueueInfo& front() const { return mQueue.front(); }
        const FetchQueueInfo& back() const { return mQueue.back(); }
        const_iterator begin() const { return mQueue.begin(); }
        const_iterator end() const { return mQueue.end(); }
        U64 version() const { return mVersion; }
    private:
        std::deque<FetchQueueInfo> mQueue;
        U64 mVersion = 0;
        bool mOverflow = false;
        bool mAllocationFailure = false;
    };

    void onAISContentCalback(const LLUUID& request_id, const uuid_vec_t& content_ids, const LLUUID& response_id, EFetchType fetch_type);
    void onAISFolderCalback(const LLUUID& request_id, const LLUUID& response_id, EFetchType fetch_type);
    bool folderReadInFlight(const FetchQueueInfo& info) const;
    void bulkFetchViaAis();
    LLAdmission bulkFetchViaAis(const FetchQueueInfo& fetch_info);
    class PendingRead;
    U32 mReadOwnerEpoch = 0;
    LLInventoryReadIntent* readIntent(const LLUUID& id, bool category) const;
    bool queueRead(bool front, const LLUUID& id, EFetchType type, bool category = true, bool recovery = false);
    FetchQueueInfo modelReadInfo(const FetchQueueInfo& info) const;
    void consumeRead(const FetchQueueInfo& info, U32 generation);
    bool ensureReadDriver();
    void recoverModelReads();
    void abandonRead(const LLUUID& id, bool category, bool recursive = false, U32 generation = 0) noexcept;
    void readAdmissionWarning(LLAdmission::Code code) noexcept;
    F64 mReadLogAt = -5.0;
    LLUUID mReadWalkFolder;
    unsigned mReadRecoveryKinds = 0; // folder traversal / item dirty scan
    bool mOrphansReadNeeded = false, mOrphansQueued = false;
    U8 mOrphansAttempts = 0;
    unsigned mReadWalkRoot = 0;
    U64 mReadWalkGeneration = 0, mReadRecoveryEpoch = 0, mReadWalkEpoch = 0;
    bool mReadWalkStarted = false;
    bool mReadRecoveryNeeded = false, mReadDriverRegistered = false;
    bool mReadDriverPaused = false;
    LLAdmission::Code mLastReadRefusal = LLAdmission::Code::Busy;
    size_t mReadFolderHighWater = 0, mReadItemHighWater = 0, mReadForcedHighWater = 0;
    S32 mReadActiveHighWater = 0;
    unsigned mReadDriverAttempts = 0;
    // #350: replace >= SLInventoryCoalesceItemFetchMin queued item fetches that share a
    // parent folder with one AIS folder fetch (LL's LLInventoryFetchItemsObserver rule).
    void coalesceItemFetchesViaAis(U32 max_concurrent_fetches);
    void onAISCoalescedItemsCallback(const LLUUID& folder_id, U64 token, const LLUUID& response_id) noexcept;
    U64 mNextCoalescedToken = 0;
    LLUUID mSubsetFolder;
    size_t mSubsetCursor = 0;
    U64 mSubsetGeneration = 0;
    void logItemFetchStats();
    void bulkFetch();
    void retainPoppedRead(const FetchQueueInfo& info);
    void noteReadAllocationFailure() noexcept;
    F64 mNextReadAttemptAt = 0.0;
    unsigned mReadAssemblyAttempts = 0;
    bool mReadAssemblyPaused = false;

    void backgroundFetch();
    static void backgroundFetchCB(void*); // background fetch idle function

    bool fetchQueueContainsNoDescendentsOf(const LLUUID& cat_id) const;
    bool fetchQueueContainsNoDescendentsOfUncached(const LLUUID& cat_id) const;
    // Memo for fetchQueueContainsNoDescendentsOf(): inventory filters ask it once per
    // folder per pass during the initial fetch, and each answer walks both queues with
    // a parent-chain walk per entry. Valid while both queue versions and the inventory
    // structure generation are unchanged.
    struct NoDescendentsMemo
    {
        bool mValid = false;
        LLUUID mCatID;
        U64 mFolderQueueVersion = 0;
        U64 mItemQueueVersion = 0;
        U64 mModelGeneration = 0;
        bool mResult = false;
    };
    mutable NoDescendentsMemo mNoDescendentsMemo[2];

private:
    bool mRecursiveInventoryFetchStarted;
    bool mRecursiveLibraryFetchStarted;
    bool mRecursiveMarketplaceFetchStarted; // AIS3 specific
    bool mAllRecursiveFoldersFetched;
    typedef boost::signals2::signal<void()> folders_fetched_signal_t;
    folders_fetched_signal_t mFoldersFetchedSignal;

    bool mBackgroundFetchActive;
    bool mFolderFetchActive;
    S32 mFetchCount;
    S32 mLastFetchCount; // for debug
    S32 mFetchFolderCount;

    LLFrameTimer mFetchTimer;
    F32 mMinTimeBetweenFetches;
    fetch_queue_t mFetchFolderQueue;
    fetch_queue_t mFetchItemQueue;
    uuid_set_t mForceFetchSet;
    std::list<LLUUID> mExpectedFolderIds; // for debug, should this track time?
    std::shared_ptr<unsigned char> mReadLifetime;

    // #350 item fetch coalescing.
    // Items whose coalesced folder fetch failed: fetched one by one from then on (one
    // fallback, no loop). Cleared when the item queue drains.

    struct ItemFetchStats
    {
        U32 mSingle = 0;            // GET /item/<id>
        U32 mCoalescedRequests = 0; // GET /category/<id>/children?depth=0 issued instead
        U32 mCoalescedItems = 0;    // item fetches those replaced
        U32 mFallbacks = 0;         // items re-queued singly after a failed/moved coalesced fetch
        LLTimer mTimer;
    };
    ItemFetchStats mItemFetchStats;
};

#endif // LL_LLINVENTORYMODELBACKGROUNDFETCH_H

