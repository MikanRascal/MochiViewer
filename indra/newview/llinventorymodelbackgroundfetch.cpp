/**
 * @file llinventorymodelbackgroundfetch.cpp
 * @brief Implementation of background fetching of inventory.
 *
 * $LicenseInfo:firstyear=2002&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2014, Linden Research, Inc.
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

#include "llviewerprecompiledheaders.h"
#include "llinventorymodelbackgroundfetch.h"
#include "llapp.h"

#include "llaisapi.h"
#include "llagent.h"
#include "llappviewer.h"
#include "llappearancemgr.h"
#include "llcallbacklist.h"
#include "llinventorymodel.h"
#include "llinventorypanel.h"
#include "llnotificationsutil.h"
#include "llstartup.h"
#include "llviewercontrol.h"
#include "llviewerinventory.h"
#include "llviewermessage.h"
#include "llviewerregion.h"
#include "llviewerwindow.h"
#include "llhttpconstants.h"
#include "bufferarray.h"
#include "bufferstream.h"
#include "llcorehttputil.h"

#include <boost/unordered/unordered_flat_map.hpp>
#include <exception>

// History (may be apocryphal)
//
// Around V2, an HTTP inventory download mechanism was added
// along with inventory LINK items referencing other inventory
// items.  As part of this, at login, the entire inventory
// structure is downloaded 'in the background' using the
// backgroundFetch()/bulkFetch() methods.  The UDP path can
// still be used and is found in the 'DEPRECATED OLD CODE'
// section.
//
// The old UDP path implemented a throttle that adapted
// itself during running.  The mechanism survived info HTTP
// somewhat but was pinned to poll the HTTP plumbing at
// 0.5S intervals.  The reasons for this particular value
// have been lost.  It's possible to switch between UDP
// and HTTP while this is happening but there may be
// surprises in what happens in that case.
//
// Conversion to llcorehttp reduced the number of connections
// used but batches more data and queues more requests (but
// doesn't due pipelining due to libcurl restrictions).  The
// poll interval above was re-examined and reduced to get
// inventory into the viewer more quickly.
//
// Possible future work:
//
// * Don't download the entire heirarchy in one go (which
//   might have been how V1 worked).  Implications for
//   links (which may not have a valid target) and search
//   which would then be missing data.
//
// * Review the download rate throttling.  Slow then fast?
//   Detect bandwidth usage and speed up when it drops?
//
// * An error on a fetch could be due to one item in the batch.
//   If the batch were broken up, perhaps more of the inventory
//   would download.  (Handwave here, not certain this is an
//   issue in practice.)
//
// * Conversion to AISv3.
//


namespace
{

///----------------------------------------------------------------------------
/// Class <anonymous>::BGItemHttpHandler
///----------------------------------------------------------------------------

//
// Http request handler class for single inventory item requests.
//
// We'll use a handler-per-request pattern here rather than
// a shared handler.  Mainly convenient as this was converted
// from a Responder class model.
//
// Derives from and is identical to the normal FetchItemHttpHandler
// except that:  1) it uses the background request object which is
// updated more slowly than the foreground and 2) keeps a count of
// active requests on the LLInventoryModelBackgroundFetch object
// to indicate outstanding operations are in-flight.
//
class BGItemHttpHandler : public LLInventoryModel::FetchItemHttpHandler
{
    LOG_CLASS(BGItemHttpHandler);

public:
    BGItemHttpHandler(const LLSD& request_sd,
        std::shared_ptr<LLInventoryModelBackgroundFetch::ReadLease> lease)
        : LLInventoryModel::FetchItemHttpHandler(request_sd), mReadLease(std::move(lease)) {}
    void onCompleted(LLCore::HttpHandle handle, LLCore::HttpResponse* response) override;
private:
    std::shared_ptr<LLInventoryModelBackgroundFetch::ReadLease> mReadLease;

protected:
    BGItemHttpHandler(const BGItemHttpHandler&);               // Not defined
    void operator=(const BGItemHttpHandler&);                  // Not defined
};


///----------------------------------------------------------------------------
/// Class <anonymous>::BGFolderHttpHandler
///----------------------------------------------------------------------------

// Http request handler class for folders.
//
// Handler for FetchInventoryDescendents2 and FetchLibDescendents2
// caps requests for folders.
//
class BGFolderHttpHandler : public LLCore::HttpHandler
{
    LOG_CLASS(BGFolderHttpHandler);

public:
    BGFolderHttpHandler(const LLSD& request_sd, const uuid_vec_t& recursive_cats,
        std::shared_ptr<LLInventoryModelBackgroundFetch::ReadLease> lease)
        : LLCore::HttpHandler(), mReadLease(std::move(lease)), mRequestSD(request_sd),
          mRecursiveCatUUIDs(recursive_cats) {}

protected:
    BGFolderHttpHandler(const BGFolderHttpHandler&);           // Not defined
    void operator=(const BGFolderHttpHandler&);                // Not defined

public:
    virtual void onCompleted(LLCore::HttpHandle handle, LLCore::HttpResponse* response);

    bool getIsRecursive(const LLUUID& cat_id) const;

private:
    void processData(LLSD& body, LLCore::HttpResponse* response);
    void processFailure(LLCore::HttpStatus status, LLCore::HttpResponse* response);
    void processFailure(const char* const reason, LLCore::HttpResponse* response);

private:
    std::shared_ptr<LLInventoryModelBackgroundFetch::ReadLease> mReadLease;
    LLSD mRequestSD;
    const uuid_vec_t mRecursiveCatUUIDs; // hack for storing away which cat fetches are recursive
};


const char* const LOG_INV("Inventory");

} // end of namespace anonymous


///----------------------------------------------------------------------------
/// Class LLInventoryModelBackgroundFetch
///----------------------------------------------------------------------------

class LLInventoryModelBackgroundFetch::PendingRead
{
    struct Gate
    {
        struct Slot
        {
            std::list<LLUUID>::iterator expected;
            LLUUID id;
            bool category = false;
            LLViewerInventoryCategory::EFetchType oldState = LLViewerInventoryCategory::FETCH_NONE;
            LLViewerInventoryCategory::EFetchType requestState = LLViewerInventoryCategory::FETCH_NONE;
            U32 generation = 0;
        };
        Gate(LLInventoryModelBackgroundFetch& value, bool isFolder)
            : owner(value), folder(isFolder), lifetime(value.mReadLifetime)
        {
            ++owner.mFetchCount;
            owner.mReadActiveHighWater = (std::max)(owner.mReadActiveHighWater, owner.mFetchCount);
            if (folder) ++owner.mFetchFolderCount;
        }
        ~Gate() { release(true); }
        void release(bool rollback, bool failed = false) noexcept
        {
            if (completed || lifetime.expired()) return;
            completed = true;
            for (size_t i = 0; i < size; ++i)
            {
                owner.mExpectedFolderIds.erase(slots[i].expected);
                if ((rollback || failed) && accepted) owner.abandonRead(slots[i].id, slots[i].category,
                    slots[i].requestState == LLViewerInventoryCategory::FETCH_RECURSIVE, slots[i].generation);
                if (!rollback && !failed)
                {
                    if (auto* intent = owner.readIntent(slots[i].id, slots[i].category)) intent->allocationAttempts = 0;
                }
                // IDs, never retained pointers into the mutable model. An old
                // abandoned callback must not reset a newer request's marker.
                if (slots[i].category && !LLApp::isExiting()
                    && std::find(owner.mExpectedFolderIds.begin(), owner.mExpectedFolderIds.end(), slots[i].id)
                       == owner.mExpectedFolderIds.end())
                {
                    if (auto* cat = gInventory.getCategory(slots[i].id))
                        cat->setFetching(rollback && !accepted ? slots[i].oldState : LLViewerInventoryCategory::FETCH_NONE);
                }
            }
            --owner.mFetchCount;
            if (folder) --owner.mFetchFolderCount;
            if (rollback && accepted && completion)
            {
                try { completion(LLUUID::null); } // existing read failure-wakeup semantics
                catch (...) {}
            }
        }
        LLInventoryModelBackgroundFetch& owner;
        bool folder;
        std::weak_ptr<unsigned char> lifetime;
        bool completed = false;
        bool accepted = false;
        AISAPI::completion_t completion;
        size_t size = 0;
        Slot slots[40];
    };
public:
    PendingRead(LLInventoryModelBackgroundFetch& owner, bool folder) : mOwner(owner)
    {
        if (owner.mFetchCount >= 128) return;
        if (!owner.mReadLifetime) owner.mReadLifetime = std::make_shared<unsigned char>(0);
        mGate = std::make_shared<Gate>(owner, folder);
    }
    bool ready() const { return bool(mGate); }
    template<class Fn> auto once(Fn&& fn)
    {
        if (mGate) mGate->completion = std::forward<Fn>(fn);
        return [gate = mGate](const LLUUID& response)
        {
            if (!gate || gate->completed || gate->lifetime.expired()) return;
            // Callback delivery itself proves acceptance, including an inline
            // completion at a producer boundary. Refused admission calls none.
            gate->accepted = true;
            gate->release(false, response.isNull());
            if (gate->completion) gate->completion(response);
        };
    }
    void complete(bool failed = false) noexcept { if (mGate) mGate->release(false, failed); }
    void retainSource()
    {
        if (!mGate || mGate->completed) return;
        for (size_t i = 0; i < mGate->size; ++i)
        {
            const auto& slot = mGate->slots[i];
            mOwner.abandonRead(slot.id, slot.category,
                slot.requestState == LLViewerInventoryCategory::FETCH_RECURSIVE, slot.generation);
        }
    }

    bool add(const LLUUID& id, LLViewerInventoryCategory* cat, LLViewerInventoryCategory::EFetchType state)
    {
        if (!mGate || mGate->size == 40 || mOwner.mExpectedFolderIds.size() >= MAX_FETCH_QUEUED) return false;
        auto it = mOwner.mExpectedFolderIds.insert(mOwner.mExpectedFolderIds.end(), id);
        auto& slot = mGate->slots[mGate->size++];
        slot.expected = it;
        slot.id = id;
        slot.requestState = state;
        slot.category = cat != nullptr || (mGate->folder && id.isNull());
        if (const auto* intent = mOwner.readIntent(id, slot.category)) slot.generation = intent->generation;
        if (cat)
        {
            slot.oldState = cat->getFetching();
            cat->setFetching(state);
        }
        return true;
    }
    void commit() noexcept { mCommitted = true; mGate->accepted = true; }
    ~PendingRead()
    {
        if (!mCommitted && mGate) mGate->release(true);
        // After acceptance the last callback owner performs rollback if it was
        // abandoned. There is no lost count/flag on pool teardown or exception.
    }
private:
    LLInventoryModelBackgroundFetch& mOwner;
    bool mCommitted = false;
    std::shared_ptr<Gate> mGate;
};

class LLInventoryModelBackgroundFetch::ReadLease
{
public:
    ReadLease(LLInventoryModelBackgroundFetch& owner, const LLSD& body, bool folder, const uuid_vec_t& recursive)
        : mPending(owner, folder)
    {
        const auto& rows = body[folder ? "folders" : "items"];
        if (!mPending.ready() || rows.size() > MAX_LEGACY_BATCH) return;
        for (auto it = rows.beginArray(); it != rows.endArray(); ++it)
        {
            const LLUUID id = (*it)[folder ? "folder_id" : "item_id"].asUUID();
            auto* category = folder ? gInventory.getCategory(id) : nullptr;
            const auto state = std::find(recursive.begin(), recursive.end(), id) != recursive.end()
                ? LLViewerInventoryCategory::FETCH_RECURSIVE : LLViewerInventoryCategory::FETCH_NORMAL;
            if (!mPending.add(id, category, state)) return;
        }
        mReady = true;
    }
    bool ready() const noexcept { return mReady; }
    void commit() noexcept { mPending.commit(); }
    void complete(bool failed = false) noexcept { mPending.complete(failed); }
    void retainSource() { mPending.retainSource(); }
private:
    PendingRead mPending;
    bool mReady = false;
};

std::shared_ptr<LLInventoryModelBackgroundFetch::ReadLease>
LLInventoryModelBackgroundFetch::reserveLegacyRead(const LLSD& body, bool folder, const uuid_vec_t& recursive)
{
    if (mFetchCount >= S32(MAX_LEGACY_READS)) return {};
    auto lease = std::make_shared<ReadLease>(*this, body, folder, recursive);
    return lease->ready() ? lease : nullptr;
}

namespace
{
struct LegacyReadCompletion
{
    LLInventoryModelBackgroundFetch::ReadLease& lease;
    int exceptions = std::uncaught_exceptions();
    ~LegacyReadCompletion() { if (std::uncaught_exceptions() == exceptions) lease.complete(); }
};

void BGItemHttpHandler::onCompleted(LLCore::HttpHandle handle, LLCore::HttpResponse* response)
{
    LegacyReadCompletion done{*mReadLease};
    if (!response->getStatus()) { mReadLease->retainSource(); mReadLease->complete(true); }
    LLInventoryModel::FetchItemHttpHandler::onCompleted(handle, response);
}
}

LLInventoryReadIntent* LLInventoryModelBackgroundFetch::readIntent(const LLUUID& id, bool category) const
{
    LLInventoryReadIntent* intent = nullptr;
    if (category)
    {
        auto* value = gInventory.getCategory(id);
        if (!value) return nullptr;
        if (value->mReadAdmission.owner != mReadOwnerEpoch) value->mReadAdmission = LLInventoryCategoryReadIntent();
        intent = &value->mReadAdmission;
    }
    else
    {
        auto* value = gInventory.getItem(id);
        if (!value) return nullptr;
        intent = &value->mReadAdmission;
        if (intent->owner != mReadOwnerEpoch) *intent = LLInventoryReadIntent();
    }
    intent->owner = mReadOwnerEpoch;
    return intent;
}

void LLInventoryModelBackgroundFetch::deferDescendantReads(const LLUUID& id)
{
    auto* intent = readIntent(id, true);
    if (!intent || intent->children) return;
    intent->children = true;
    mReadRecoveryKinds |= 1;
    mReadRecoveryNeeded = mBackgroundFetchActive = mFolderFetchActive = true;
    ++mReadRecoveryEpoch;
    ensureReadDriver();
}

void LLInventoryModelBackgroundFetch::readAdmissionWarning(LLAdmission::Code code) noexcept
{
    try
    {
        const F64 now = LLTimer::getTotalSeconds();
        if (now - mReadLogAt < 5.0) return;
        mReadLogAt = now;
        LL_WARNS("Inventory") << "Read admission status=" << unsigned(code)
            << " folders=" << mFetchFolderQueue.size() << " items=" << mFetchItemQueue.size()
            << " forced=" << mForceFetchSet.size() << " active=" << mFetchCount
            << " high_water=" << mReadFolderHighWater << '/' << mReadItemHighWater
            << '/' << mReadForcedHighWater << '/' << mReadActiveHighWater
            << "; retained in model or rederivable source" << LL_ENDL;
    }
    catch (...) {}
}

bool LLInventoryModelBackgroundFetch::ensureReadDriver()
{
    if (mReadDriverRegistered) return true;
    if (mReadDriverPaused || gDisconnected || LLApp::isExiting()) return false;
    try
    {
        gIdleCallbacks.addFunction(&LLInventoryModelBackgroundFetch::backgroundFetchCB, nullptr);
        mReadDriverRegistered = true;
        mReadDriverAttempts = 0;
        return true;
    }
    catch (const std::bad_alloc&)
    {
        if (++mReadDriverAttempts >= 3) mReadDriverPaused = true;
        readAdmissionWarning(LLAdmission::Code::AllocationDeferred);
        return false;
    }
}

void LLInventoryModelBackgroundFetch::noteReadAllocationFailure() noexcept
{
    mNextReadAttemptAt = LLTimer::getTotalSeconds() + 0.25;
    if (++mReadAssemblyAttempts >= 3) mReadAssemblyPaused = true;
    readAdmissionWarning(LLAdmission::Code::AllocationDeferred);
}

void LLInventoryModelBackgroundFetch::serviceReadAdmission()
{
    // Existing model idle owns the retry hook if registering this driver's
    // callback failed. The usual fast path does no model walk or allocation.
    if (!mReadDriverRegistered && (mBackgroundFetchActive || mReadRecoveryNeeded)) ensureReadDriver();
}

bool LLInventoryModelBackgroundFetch::queueRead(bool front, const LLUUID& id, EFetchType type,
    bool category, bool recovery)
{
    mLastReadRefusal = LLAdmission::Code::Busy;
    auto* intent = readIntent(id, category);
    if (category && id.isNull())
    {
        mOrphansReadNeeded = true;
        if (mOrphansQueued) return true;
    }
    if (intent && !recovery)
    {
        const bool was_needed = intent->needed;
        if (!was_needed || intent->dispatching) intent->kind = static_cast<U8>(type);
        else intent->kind = (std::max)(intent->kind, static_cast<U8>(type));
        intent->needed = true;
        intent->forced = intent->forced || type == FT_FORCED;
        ++intent->generation;
    }
    if (!recovery) { mReadDriverPaused = false; mReadDriverAttempts = 0; }
    if (intent && intent->queued) return true; // O(1), no legacy queue scan
    if (intent && intent->paused) return false;
    FetchQueueInfo info(id, intent ? static_cast<EFetchType>(intent->kind) : type, category);
    if (intent) { info.mForceRead = intent->forced; info.mSingleRead = intent->single; }
    auto& queue = category ? mFetchFolderQueue : mFetchItemQueue;
    bool inserted = false;
    bool allocation = false;
    bool queued = false;
    try
    {
        if (info.mForceRead && !mForceFetchSet.count(id))
        {
            if (mForceFetchSet.size() < MAX_FORCED_FETCHES) inserted = mForceFetchSet.emplace(id).second;
        }
        if (!info.mForceRead || mForceFetchSet.count(id))
            queued = front ? queue.emplace_front(info) : queue.emplace_back(info);
        allocation = !queued && queue.allocationFailed();
    }
    catch (const std::bad_alloc&) { allocation = true; }
    if (!queued)
    {
        if (allocation) mLastReadRefusal = LLAdmission::Code::AllocationDeferred;
        if (inserted) mForceFetchSet.erase(id);
        if (intent)
        {
            intent->queued = false;
            if (allocation && ++intent->allocationAttempts >= 3) intent->paused = true;
            mReadRecoveryNeeded = true;
            mReadRecoveryKinds |= category ? 1U : 2U;
            ++mReadRecoveryEpoch;
        }
        if (category && id.isNull())
        {
            if (allocation && mOrphansAttempts < 3) ++mOrphansAttempts;
            mReadRecoveryNeeded = true;
            ++mReadRecoveryEpoch;
        }
        readAdmissionWarning(allocation ? LLAdmission::Code::AllocationDeferred : LLAdmission::Code::Busy);
    }
    else if (intent) intent->queued = true;
    if (queued && category && id.isNull()) mOrphansQueued = true;
    mReadFolderHighWater = (std::max)(mReadFolderHighWater, mFetchFolderQueue.size());
    mReadItemHighWater = (std::max)(mReadItemHighWater, mFetchItemQueue.size());
    mReadForcedHighWater = (std::max)(mReadForcedHighWater, mForceFetchSet.size());
    mBackgroundFetchActive = true;
    if (category) mFolderFetchActive = true;
    ensureReadDriver();
    return queued;
}

LLInventoryModelBackgroundFetch::FetchQueueInfo LLInventoryModelBackgroundFetch::modelReadInfo(const FetchQueueInfo& original) const
{
    auto info = original;
    if (const auto* intent = readIntent(info.mUUID, info.mIsCategory); intent && intent->needed)
    {
        info.mFetchType = static_cast<EFetchType>(intent->kind);
        info.mForceRead = info.mForceRead || intent->forced;
        info.mSingleRead = intent->single;
    }
    return info;
}

void LLInventoryModelBackgroundFetch::consumeRead(const FetchQueueInfo& info, U32 generation)
{
    auto* intent = readIntent(info.mUUID, info.mIsCategory);
    if (!intent)
    {
        if (info.mIsCategory && info.mUUID.isNull()) mOrphansReadNeeded = mOrphansQueued = false;
        return;
    }
    intent->dispatching = false;
    intent->queued = false;
    if (intent->generation == generation)
    {
        const auto attempts = intent->allocationAttempts;
        const U32 serial = intent->generation;
        const bool children = intent->children;
        *intent = LLInventoryReadIntent();
        intent->owner = mReadOwnerEpoch;
        intent->allocationAttempts = attempts;
        intent->generation = serial;
        intent->children = children;
    }
    else { mReadRecoveryNeeded = true; mReadRecoveryKinds |= info.mIsCategory ? 1U : 2U; ++mReadRecoveryEpoch; }
}

void LLInventoryModelBackgroundFetch::abandonRead(const LLUUID& id, bool category, bool recursive, U32 generation) noexcept
{
    auto* intent = readIntent(id, category);
    if (!intent)
    {
        if (category && id.isNull())
        { mOrphansReadNeeded = true; mOrphansQueued = false; ++mOrphansAttempts; mReadRecoveryNeeded = true; }
        return;
    }
    // An older read's abandonment cannot clear the queued bit of a newer
    // force generation, or recovery would enqueue a duplicate followup.
    if (intent->needed && intent->generation != generation) return;
    intent->needed = intent->forced = true;
    intent->queued = false;
    intent->kind = static_cast<U8>(recursive ? FT_RECURSIVE : FT_FORCED);
    ++intent->generation;
    if (++intent->allocationAttempts >= 3) intent->paused = true;
    mReadRecoveryNeeded = mBackgroundFetchActive = true;
    mReadRecoveryKinds |= category ? 1U : 2U;
    ++mReadRecoveryEpoch;
    readAdmissionWarning(LLAdmission::Code::AllocationDeferred);
}

void LLInventoryModelBackgroundFetch::recoverModelReads()
{
    if (!mReadRecoveryNeeded || gDisconnected || LLApp::isExiting()) return;
    if (mOrphansReadNeeded && !mOrphansQueued && mOrphansAttempts < 3)
        if (!queueRead(false, LLUUID::null, FT_RECURSIVE, true, true)) return;
    if (!mReadWalkStarted)
    {
        mReadWalkStarted = true;
        mReadWalkGeneration = gInventory.getStructureGeneration();
        mReadWalkEpoch = mReadRecoveryEpoch;
        mReadWalkRoot = 0;
        mReadWalkFolder.setNull();
    }
    const F64 deadline = LLTimer::getTotalSeconds() + 0.002;
    for (unsigned steps = 0; steps < 256 && LLTimer::getTotalSeconds() < deadline; ++steps)
    {
        if (mReadWalkFolder.isNull())
        {
            if (mReadWalkRoot == 2)
            {
                mReadWalkStarted = false;
                if (mReadWalkGeneration == gInventory.getStructureGeneration() && mReadWalkEpoch == mReadRecoveryEpoch)
                { mReadRecoveryNeeded = false; mReadRecoveryKinds = 0; }
                return;
            }
            mReadWalkFolder = mReadWalkRoot++ == 0 ? gInventory.getRootFolderID() : gInventory.getLibraryRootFolderID();
            if (auto* root = gInventory.getCategory(mReadWalkFolder))
                root->mReadAdmission.walkCategories = root->mReadAdmission.walkItems = 0;
            if (mReadWalkFolder.isNull()) continue;
        }
        auto* folder = gInventory.getCategory(mReadWalkFolder);
        if (!folder) { mReadWalkFolder.setNull(); continue; }
        auto* base = readIntent(mReadWalkFolder, true);
        if (!base) { mReadWalkFolder.setNull(); continue; }
        auto& intent = folder->mReadAdmission;
        if (base->needed && !base->queued && !base->paused)
            if (!queueRead(false, folder->getUUID(), static_cast<EFetchType>(base->kind), true, true)) return;
        LLInventoryModel::cat_array_t* categories = nullptr;
        LLInventoryModel::item_array_t* items = nullptr;
        gInventory.getDirectDescendentsOf(mReadWalkFolder, categories, items);
        if ((mReadRecoveryKinds & 2U) && items && intent.walkItems < items->size())
        {
            auto* item = (*items)[intent.walkItems++].get();
            if (!item) continue;
            auto* item_intent = readIntent(item->getUUID(), false);
            if (item_intent && item_intent->needed && !item_intent->queued && !item_intent->paused
                && !queueRead(false, item->getUUID(), static_cast<EFetchType>(item_intent->kind), false, true))
            { --intent.walkItems; return; }
            continue;
        }
        if (categories && intent.walkCategories < categories->size())
        {
            auto* child = (*categories)[intent.walkCategories++].get();
            if (!child) continue;
            auto* wanted = readIntent(child->getUUID(), true);
            if (!wanted) continue;
            if (intent.children)
            {
                if (child->getVersion() == LLViewerInventoryCategory::VERSION_UNKNOWN)
                {
                    if (!wanted->needed)
                    { wanted->needed = true; wanted->kind = static_cast<U8>(FT_RECURSIVE); ++wanted->generation; }
                }
                else if (!wanted->children)
                {
                    wanted->children = true;
                }
            }
            mReadWalkFolder = child->getUUID();
            child->mReadAdmission.walkCategories = child->mReadAdmission.walkItems = 0;
            continue;
        }
        intent.children = false;
        const LLUUID root = mReadWalkRoot == 1 ? gInventory.getRootFolderID() : gInventory.getLibraryRootFolderID();
        mReadWalkFolder = folder->getUUID() == root ? LLUUID::null : folder->getParentUUID();
    }
}

LLInventoryModelBackgroundFetch::LLInventoryModelBackgroundFetch():
    mRecursiveInventoryFetchStarted(false),
    mRecursiveLibraryFetchStarted(false),
    mRecursiveMarketplaceFetchStarted(false),
    mAllRecursiveFoldersFetched(false),
    mBackgroundFetchActive(false),
    mFolderFetchActive(false),
    mFetchCount(0),
    mLastFetchCount(0),
    mFetchFolderCount(0),
    mMinTimeBetweenFetches(0.3f)
{
    static U32 nextOwner = 0;
    mReadOwnerEpoch = ++nextOwner;
    if (!mReadOwnerEpoch) mReadOwnerEpoch = ++nextOwner;
}

LLInventoryModelBackgroundFetch::~LLInventoryModelBackgroundFetch()
{
    mReadLifetime.reset();
    gIdleCallbacks.deleteFunction(&LLInventoryModelBackgroundFetch::backgroundFetchCB, nullptr);
    mReadDriverRegistered = false;
}

bool LLInventoryModelBackgroundFetch::isBulkFetchProcessingComplete() const
{
    return !mReadRecoveryNeeded && mFetchFolderQueue.empty() && mFetchItemQueue.empty() && mFetchCount <= 0;
}

bool LLInventoryModelBackgroundFetch::isFolderFetchProcessingComplete() const
{
    return !mReadRecoveryNeeded && mFetchFolderQueue.empty() && mFetchFolderCount <= 0;
}

bool LLInventoryModelBackgroundFetch::libraryFetchStarted() const
{
    return mRecursiveLibraryFetchStarted;
}

bool LLInventoryModelBackgroundFetch::libraryFetchCompleted() const
{
    return libraryFetchStarted() && fetchQueueContainsNoDescendentsOf(gInventory.getLibraryRootFolderID());
}

bool LLInventoryModelBackgroundFetch::libraryFetchInProgress() const
{
    return libraryFetchStarted() && !libraryFetchCompleted();
}

bool LLInventoryModelBackgroundFetch::inventoryFetchStarted() const
{
    return mRecursiveInventoryFetchStarted;
}

bool LLInventoryModelBackgroundFetch::inventoryFetchCompleted() const
{
    return inventoryFetchStarted() && fetchQueueContainsNoDescendentsOf(gInventory.getRootFolderID());
}

bool LLInventoryModelBackgroundFetch::inventoryFetchInProgress() const
{
    return inventoryFetchStarted() && !inventoryFetchCompleted();
}

bool LLInventoryModelBackgroundFetch::isEverythingFetched() const
{
    return mAllRecursiveFoldersFetched;
}

bool LLInventoryModelBackgroundFetch::folderFetchActive() const
{
    return mFolderFetchActive;
}

void LLInventoryModelBackgroundFetch::addRequestAtFront(const LLUUID& id, bool recursive, bool is_category)
{
    EFetchType recursion_type = recursive ? FT_RECURSIVE : FT_DEFAULT;
    if (is_category)
    {
        queueRead(true, id, recursion_type, is_category);
    }
    else
    {
        queueRead(true, id, recursion_type, is_category);
    }
}

void LLInventoryModelBackgroundFetch::addRequestAtBack(const LLUUID& id, bool recursive, bool is_category)
{
    EFetchType recursion_type = recursive ? FT_RECURSIVE : FT_DEFAULT;
    if (is_category)
    {
        queueRead(false, id, recursion_type, is_category);
    }
    else
    {
        queueRead(false, id, recursion_type, is_category);
    }
}

void LLInventoryModelBackgroundFetch::start(const LLUUID& id, bool recursive)
{
    mReadAssemblyPaused = mReadDriverPaused = false;
    mReadAssemblyAttempts = mReadDriverAttempts = 0;
    if (auto* intent = readIntent(id, true)) { intent->paused = false; intent->allocationAttempts = 0; }

    LLViewerInventoryCategory* cat(gInventory.getCategory(id));

    if (cat || (id.isNull() && ! isEverythingFetched()))
    {
        // it's a folder, do a bulk fetch
        LL_DEBUGS(LOG_INV) << "Starting inventory read recursive=" << recursive << LL_ENDL;

        mBackgroundFetchActive = true;
        mFolderFetchActive = true;
        EFetchType recursion_type = recursive ? FT_RECURSIVE : FT_DEFAULT;
        if (id.isNull())
        {
            if (!mRecursiveInventoryFetchStarted)
            {
                mRecursiveInventoryFetchStarted |= recursive;
                if (recursive && AISAPI::isAvailable())
                {
                    // Not only root folder can be massive, but
                    // most system folders will be requested independently
                    // so request root folder and content separately
                    queueRead(true, gInventory.getRootFolderID(), FT_FOLDER_AND_CONTENT);
                }
                else
                {
                    queueRead(false, gInventory.getRootFolderID(), recursion_type);
                }
                ensureReadDriver();
            }
            if (!mRecursiveLibraryFetchStarted)
            {
                mRecursiveLibraryFetchStarted |= recursive;
                queueRead(false, gInventory.getLibraryRootFolderID(), recursion_type);
                ensureReadDriver();
            }
        }
        else if (recursive && cat && cat->getPreferredType() == LLFolderType::FT_MARKETPLACE_LISTINGS)
        {
            if (mFetchFolderQueue.empty() || mFetchFolderQueue.back().mUUID != id)
            {
                if (recursive && AISAPI::isAvailable())
                {
                    // Request marketplace folder and content separately
                    queueRead(true, id, FT_FOLDER_AND_CONTENT);
                }
                else
                {
                    queueRead(true, id, recursion_type);
                }
                ensureReadDriver();
                mRecursiveMarketplaceFetchStarted = true;
            }
        }
        else
        {
            if (AISAPI::isAvailable())
            {
                if (mFetchFolderQueue.empty() || mFetchFolderQueue.back().mUUID != id)
                {
                    // On AIS make sure root goes to the top and follow up recursive
                    // fetches, not individual requests
                    queueRead(false, id, recursion_type);
                    ensureReadDriver();
                }
            }
            else if (mFetchFolderQueue.empty() || mFetchFolderQueue.front().mUUID != id)
            {
                // Specific folder requests go to front of queue.
                queueRead(true, id, recursion_type);
                ensureReadDriver();
            }

            if (id == gInventory.getLibraryRootFolderID())
            {
                mRecursiveLibraryFetchStarted |= recursive;
            }
            if (id == gInventory.getRootFolderID())
            {
                mRecursiveInventoryFetchStarted |= recursive;
            }
        }
    }
    else if (LLViewerInventoryItem* itemp = gInventory.getItem(id))
    {
        if (!itemp->mIsComplete)
        {
            scheduleItemFetch(id);
        }
    }
}

bool LLInventoryModelBackgroundFetch::folderReadInFlight(const FetchQueueInfo& info) const
{
    // A model timeout may expire while an accepted command is still waiting
    // for local transport capacity. Its older response must settle first.
    if (mExpectedFolderIds.size() > MAX_FETCH_QUEUED) return true;
    if (std::find(mExpectedFolderIds.begin(), mExpectedFolderIds.end(), info.mUUID)
        != mExpectedFolderIds.end()) return true;
    auto* cat = gInventory.getCategory(info.mUUID);
    if (!cat) return false;
    const auto fetching = cat->getFetching();
    return fetching == LLViewerInventoryCategory::FETCH_NORMAL
        || fetching == LLViewerInventoryCategory::FETCH_RECURSIVE;
}

LLAdmission LLInventoryModelBackgroundFetch::requestFolderResync(const LLUUID& first, const LLUUID& second)
{
    if (gDisconnected || LLApp::isExiting()) return LLAdmission::refused(LLAdmission::Code::Closed);
    if (mFetchFolderQueue.size() > MAX_FETCH_QUEUED || mForceFetchSet.size() > MAX_FORCED_FETCHES
        || mExpectedFolderIds.size() > MAX_FETCH_QUEUED)
        return LLAdmission::refused(LLAdmission::Code::Busy);
    LLUUID ids[2] = {first, second};
    if (ids[0].isNull()) std::swap(ids[0], ids[1]);
    if (ids[0].isNull()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (ids[0] == ids[1]) ids[1].setNull();
    bool inserted[2] = {false, false};
    bool queued[2] = {false, false};
    size_t slots = 0, markers = 0;
    for (const auto& id : ids)
    {
        if (id.isNull()) continue;
        if (!gInventory.getCategory(id)) return LLAdmission::refused(LLAdmission::Code::Unavailable);
        slots += !mFetchFolderQueue.contains(id);
        markers += mForceFetchSet.find(id) == mForceFetchSet.end();
    }
    if (slots > MAX_FETCH_QUEUED - mFetchFolderQueue.size()
        || markers > MAX_FORCED_FETCHES - mForceFetchSet.size())
        return LLAdmission::refused(LLAdmission::Code::Busy);
    auto rollback = [&]()
    {
        mFetchFolderQueue.remove_if([&](const FetchQueueInfo& info)
        { return (queued[0] && info.mUUID == ids[0]) || (queued[1] && info.mUUID == ids[1]); });
        for (unsigned i = 0; i < 2; ++i) if (inserted[i]) mForceFetchSet.erase(ids[i]);
    };
    try
    {
        gIdleCallbacks.addFunction(&LLInventoryModelBackgroundFetch::backgroundFetchCB, nullptr);
        mReadDriverRegistered = true;
        for (unsigned i = 0; i < 2; ++i)
        {
            if (ids[i].isNull()) continue;
            inserted[i] = mForceFetchSet.emplace(ids[i]).second;
            if (!mFetchFolderQueue.contains(ids[i]))
            {
                if (!mFetchFolderQueue.emplace_front(ids[i], FT_FORCED))
                {
                    const auto code = mFetchFolderQueue.allocationFailed()
                        ? LLAdmission::Code::AllocationDeferred : LLAdmission::Code::Busy;
                    rollback();
                    return LLAdmission::refused(code);
                }
                queued[i] = true;
            }
        }
    }
    catch (const std::bad_alloc&)
    {
        rollback();
        return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
    }
    // Promotion cannot allocate; no existing normal request is changed until
    // the complete pair and idle delivery have been admitted successfully.
    for (const auto& id : ids) if (!id.isNull())
    {
        mFetchFolderQueue.promoteForced(id);
        if (auto* intent = readIntent(id, true))
        {
            intent->needed = intent->queued = intent->forced = true;
            intent->kind = (std::max)(intent->kind, static_cast<U8>(FT_FORCED));
            intent->paused = false;
            intent->allocationAttempts = 0;
            ++intent->generation;
        }
    }
    mReadAssemblyPaused = mReadDriverPaused = false;
    mReadAssemblyAttempts = mReadDriverAttempts = 0;
    mReadFolderHighWater = (std::max)(mReadFolderHighWater, mFetchFolderQueue.size());
    mReadForcedHighWater = (std::max)(mReadForcedHighWater, mForceFetchSet.size());
    mBackgroundFetchActive = mFolderFetchActive = true;
    return LLAdmission::admitted();
}

void LLInventoryModelBackgroundFetch::scheduleFolderFetch(const LLUUID& cat_id, bool forced)
{
    mReadAssemblyPaused = mReadDriverPaused = false;
    mReadAssemblyAttempts = mReadDriverAttempts = 0;
    if (auto* intent = readIntent(cat_id, true)) { intent->paused = false; intent->allocationAttempts = 0; }

    // Preserve the normal hot-path O(1) front check. Force uses bounded explicit
    // source state even when an older normal read is already queued/in flight.
    if (forced || mFetchFolderQueue.empty() || mFetchFolderQueue.front().mUUID != cat_id)
    {
        queueRead(true, cat_id, forced ? FT_FORCED : FT_DEFAULT);
        mBackgroundFetchActive = mFolderFetchActive = true;
        ensureReadDriver();
    }
}

void LLInventoryModelBackgroundFetch::scheduleItemFetch(const LLUUID& item_id, bool forced)
{
    const auto admission = requestItemFetch(item_id, forced);
    if (!admission.accepted()) readAdmissionWarning(admission.code());
}

LLAdmission LLInventoryModelBackgroundFetch::requestItemFetch(const LLUUID& item_id, bool forced)
{
    if (gDisconnected || LLApp::isExiting()) return LLAdmission::refused(LLAdmission::Code::Closed);
    if (item_id.isNull()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    mReadAssemblyPaused = mReadDriverPaused = false;
    mReadAssemblyAttempts = mReadDriverAttempts = 0;
    if (auto* intent = readIntent(item_id, false)) { intent->paused = false; intent->allocationAttempts = 0; }

    if (forced || mFetchItemQueue.empty() || mFetchItemQueue.front().mUUID != item_id)
    {
        const bool queued = queueRead(true, item_id, forced ? FT_FORCED : FT_DEFAULT, false);
        if (!queued && !readIntent(item_id, false)) return LLAdmission::refused(mLastReadRefusal);
        mBackgroundFetchActive = true;
        ensureReadDriver();
    }
    return LLAdmission::admitted();
}

LLAdmission LLInventoryModelBackgroundFetch::fetchFolderAndLinks(const LLUUID& cat_id, const nullary_func_t& callback) try
{
    if (gDisconnected || LLApp::isExiting()) return LLAdmission::refused(LLAdmission::Code::Closed);
    auto* cat = gInventory.getCategory(cat_id);
    if (!cat) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (cat->getFetching() != LLViewerInventoryCategory::FETCH_NONE
        || std::find(mExpectedFolderIds.begin(), mExpectedFolderIds.end(), cat_id) != mExpectedFolderIds.end())
        return LLAdmission::refused(LLAdmission::Code::Busy);
    PendingRead pending(*this, true);
    if (!pending.ready() || !pending.add(cat_id, cat, LLViewerInventoryCategory::FETCH_RECURSIVE))
        return LLAdmission::refused(LLAdmission::Code::Busy);
    mBackgroundFetchActive = mFolderFetchActive = true;
    if (!ensureReadDriver()) return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
    const auto admission = AISAPI::FetchCategoryLinks(cat_id,
        pending.once([callback, cat_id](const LLUUID& id)
        {
            LLInventoryModelBackgroundFetch::instance().onAISFolderCalback(cat_id, id, FT_DEFAULT);
            if (callback) callback();
        }));
    if (admission.accepted()) pending.commit();
    return admission;
}
catch (const std::bad_alloc&)
{
    return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
}

LLAdmission LLInventoryModelBackgroundFetch::fetchCOF(const nullary_func_t& callback) try
{
    if (gDisconnected || LLApp::isExiting()) return LLAdmission::refused(LLAdmission::Code::Closed);
    const LLUUID cat_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_CURRENT_OUTFIT);
    auto* cat = gInventory.getCategory(cat_id);
    if (!cat) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (std::find(mExpectedFolderIds.begin(), mExpectedFolderIds.end(), cat_id) != mExpectedFolderIds.end())
        return LLAdmission::refused(LLAdmission::Code::Busy);
    PendingRead pending(*this, true);
    if (!pending.ready() || !pending.add(cat_id, cat, LLViewerInventoryCategory::FETCH_RECURSIVE))
        return LLAdmission::refused(LLAdmission::Code::Busy);
    mBackgroundFetchActive = mFolderFetchActive = true;
    if (!ensureReadDriver()) return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
    const auto admission = AISAPI::FetchCOF(pending.once([callback, cat_id](const LLUUID& id)
    {
        auto& fetch = LLInventoryModelBackgroundFetch::instance();
        fetch.onAISFolderCalback(cat_id, id, FT_DEFAULT);
        if (callback) callback();
        if (id.notNull())
        {
            const LLUUID base = LLAppearanceMgr::instance().getBaseOutfitUUID();
            if (base.notNull())
            {
                auto* category = gInventory.getCategory(base);
                if (category && category->getVersion() == LLViewerInventoryCategory::VERSION_UNKNOWN)
                {
                    const auto admitted = fetch.fetchFolderAndLinks(base, no_op);
                    if (!admitted.accepted())
                        LL_WARNS("Inventory") << "Base outfit read not admitted; retained in incomplete model state" << LL_ENDL;
                }
            }
        }
    }));
    if (admission.accepted()) pending.commit();
    return admission;
}
catch (const std::bad_alloc&)
{
    return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
}

void LLInventoryModelBackgroundFetch::findLostItems()
{
    mOrphansAttempts = 0;
    mBackgroundFetchActive = true;
    mFolderFetchActive = true;
    queueRead(false, LLUUID::null, FT_RECURSIVE);
    ensureReadDriver();
}

void LLInventoryModelBackgroundFetch::setAllFoldersFetched()
{
    if (mRecursiveInventoryFetchStarted &&
        mRecursiveLibraryFetchStarted)
    {
        mAllRecursiveFoldersFetched = true;
        //LL_INFOS(LOG_INV) << "All folders fetched, validating" << LL_ENDL;
        //gInventory.validate();
    }

    mFolderFetchActive = false;
    if (isBulkFetchProcessingComplete())
    {
        mBackgroundFetchActive = false;
    }

    // For now only informs about initial fetch being done
    mFoldersFetchedSignal();

    LL_INFOS(LOG_INV) << "Inventory background fetch completed" << LL_ENDL;
}

boost::signals2::connection LLInventoryModelBackgroundFetch::setFetchCompletionCallback(folders_fetched_callback_t cb)
{
    return mFoldersFetchedSignal.connect(cb);
}

void LLInventoryModelBackgroundFetch::backgroundFetchCB(void*)
{
    LLInventoryModelBackgroundFetch::instance().backgroundFetch();
}

void LLInventoryModelBackgroundFetch::backgroundFetch()
{
    if (mReadAssemblyPaused || LLTimer::getTotalSeconds() < mNextReadAttemptAt) return;
    try
    {
        recoverModelReads();
        if (mBackgroundFetchActive)
        {
            if (AISAPI::isAvailable()) bulkFetchViaAis();
            else if (gAgent.getRegion() && gAgent.getRegion()->capabilitiesReceived()) bulkFetch();
        }
    }
    catch (const std::bad_alloc&) { noteReadAllocationFailure(); }
}

void LLInventoryModelBackgroundFetch::incrFetchCount(S32 fetching)
{
    mFetchCount += fetching;
    if (mFetchCount < 0)
    {
        LL_WARNS_ONCE(LOG_INV) << "Inventory fetch count fell below zero (0)." << LL_ENDL;
        mFetchCount = 0;
    }
}
void LLInventoryModelBackgroundFetch::incrFetchFolderCount(S32 fetching)
{
    incrFetchCount(fetching);
    mFetchFolderCount += fetching;
    if (mFetchFolderCount < 0)
    {
        LL_WARNS_ONCE(LOG_INV) << "Inventory folder fetch count fell below zero (0)." << LL_ENDL;
        mFetchFolderCount = 0;
    }
}

void LLInventoryModelBackgroundFetch::onAISContentCalback(
    const LLUUID&, const uuid_vec_t& content_ids, const LLUUID& response_id, EFetchType)
{
    // Tracking is already released. Publish source intent before any optional
    // diagnostics/callback allocation, never fabricate a version on failure.
    for (const auto& id : content_ids)
    {
        if (auto* cat = gInventory.getCategory(id)) cat->setFetching(LLViewerInventoryCategory::FETCH_NONE);
        if (response_id.isNull()) queueRead(false, id, FT_RECURSIVE);
        else deferDescendantReads(id);
    }
    if (!mFetchFolderQueue.empty() || mReadRecoveryNeeded)
    { mBackgroundFetchActive = mFolderFetchActive = true; ensureReadDriver(); }
}

void LLInventoryModelBackgroundFetch::onAISFolderCalback(
    const LLUUID& id, const LLUUID& response, EFetchType type)
{
    if (id.isNull()) return;
    auto state = LLViewerInventoryCategory::FETCH_NONE;
    if (response.isNull())
    {
        if (type == FT_RECURSIVE) queueRead(false, id, FT_FOLDER_AND_CONTENT);
        else if (type == FT_FOLDER_AND_CONTENT)
        {
            queueRead(false, id, FT_CONTENT_RECURSIVE);
            state = LLViewerInventoryCategory::FETCH_FAILED;
        }
    }
    else if (type == FT_RECURSIVE) deferDescendantReads(id);
    else if (type == FT_FOLDER_AND_CONTENT) queueRead(true, id, FT_CONTENT_RECURSIVE);
    if (auto* cat = gInventory.getCategory(id)) cat->setFetching(state);
    if (!mFetchFolderQueue.empty() || mReadRecoveryNeeded)
    { mBackgroundFetchActive = mFolderFetchActive = true; ensureReadDriver(); }
}

static LLTrace::BlockTimerStatHandle FTM_BULK_FETCH("Bulk Fetch");

void LLInventoryModelBackgroundFetch::bulkFetchViaAis()
{
    LL_RECORD_BLOCK_TIME(FTM_BULK_FETCH);
    //Background fetch is called from gIdleCallbacks in a loop until background fetch is stopped.
    if (gDisconnected)
    {
        return;
    }

    static LLCachedControl<U32> ais_pool(gSavedSettings, "PoolSizeAIS", 20);
    // Don't have too many requests at once, AIS throttles
    // Reserve one request for actions outside of fetch (like renames)
    const U32 max_concurrent_fetches = llclamp(ais_pool - 1, 1, 50);

    if ((U32)mFetchCount >= max_concurrent_fetches)
    {
        return;
    }

    // Don't loop for too long (in case of large, fully loaded inventory)
    F64 curent_time = LLTimer::getTotalSeconds();
    const F64 max_time = LLStartUp::getStartupState() > STATE_WEARABLES_WAIT
        ? 0.006f // 6 ms
        : 1.f;
    const F64 end_time = curent_time + max_time;
    S32 last_fetch_count = mFetchCount;

    size_t folder_visits_left = (std::min)(mFetchFolderQueue.size(), MAX_FETCH_QUEUED);
    while (!mFetchFolderQueue.empty() && folder_visits_left > 0
           && (U32)mFetchCount < max_concurrent_fetches && curent_time < end_time)
    {
        --folder_visits_left;
        const FetchQueueInfo fetch_info = modelReadInfo(mFetchFolderQueue.front());
        const auto* intent = readIntent(fetch_info.mUUID, true);
        const U32 generation = intent ? intent->generation : 0;
        if (folderReadInFlight(fetch_info))
        {
            if (!mFetchFolderQueue.rotateFrontToBack()) break;
        }
        else
        {
            if (auto* current = readIntent(fetch_info.mUUID, true)) current->dispatching = true;
            const auto admission = bulkFetchViaAis(fetch_info);
            if (auto* current = readIntent(fetch_info.mUUID, true)) current->dispatching = false;
            if (!admission.accepted())
            {
                if (admission.code() == LLAdmission::Code::AllocationDeferred) noteReadAllocationFailure();
                if (admission.code() != LLAdmission::Code::Busy || !mFetchFolderQueue.rotateFrontToBack()) break;
                curent_time = LLTimer::getTotalSeconds();
                continue;
            }
            mReadAssemblyAttempts = 0;
            consumeRead(fetch_info, generation);
            mFetchFolderQueue.pop_front();
        }
        curent_time = LLTimer::getTotalSeconds();
    }

    // #350: many queued item fetches in one folder (e.g. the forced refetch of every
    // item a folder copy creates) -> one folder fetch instead of one GET per item.
    static LLCachedControl<bool> coalesce_items(gSavedSettings, "SLInventoryCoalesceItemFetches", true);
    if (coalesce_items && !mFetchItemQueue.empty() && (U32)mFetchCount < max_concurrent_fetches && curent_time < end_time)
    {
        coalesceItemFetchesViaAis(max_concurrent_fetches);
        curent_time = LLTimer::getTotalSeconds();
    }

    // #350: forced item refetches (they only fill in fields the UDP create/update
    // messages lack) wait up to SLInventoryCoalesceHoldSeconds in the queue, so that
    // the replies of a folder copy, which arrive one by one, can be coalesced above.
    // Fetches anything is waiting on (FT_DEFAULT) are never held.
    static LLCachedControl<F32> hold_seconds(gSavedSettings, "SLInventoryCoalesceHoldSeconds", 0.5f);
    const F64 hold = coalesce_items ? (F64)llclamp((F32)hold_seconds, 0.f, 5.f) : 0.0;
    size_t item_visits_left = (std::min)(mFetchItemQueue.size(), MAX_FETCH_QUEUED);
    while (!mFetchItemQueue.empty() && item_visits_left--
        && (U32)mFetchCount < max_concurrent_fetches && curent_time < end_time)
    {
        const FetchQueueInfo fetch_info = modelReadInfo(mFetchItemQueue.front());
        const auto* current_intent = readIntent(fetch_info.mUUID, false);
        if ((current_intent && current_intent->coalescedToken) || folderReadInFlight(fetch_info))
        {
            if (!mFetchItemQueue.rotateFrontToBack()) break;
            curent_time = LLTimer::getTotalSeconds();
            continue;
        }
        if (hold > 0.0 && fetch_info.mForceRead && !fetch_info.mIsCategory
            && curent_time - fetch_info.mQueuedAt < hold && !fetch_info.mSingleRead)
        {
            if (!mFetchItemQueue.rotateFrontToBack()) break;
            curent_time = LLTimer::getTotalSeconds();
            continue;
        }
        const auto* intent = readIntent(fetch_info.mUUID, false);
        const U32 generation = intent ? intent->generation : 0;
        const auto admission = bulkFetchViaAis(fetch_info);
        if (!admission.accepted())
        { if (admission.code() == LLAdmission::Code::AllocationDeferred) noteReadAllocationFailure(); break; }
        mReadAssemblyAttempts = 0;
        consumeRead(fetch_info, generation);
        mFetchItemQueue.pop_front();
        curent_time = LLTimer::getTotalSeconds();
    }

    if (mFetchItemQueue.empty() && mFetchCount <= 0)
    {
        logItemFetchStats();
    }

    if (last_fetch_count != mFetchCount // if anything was added
        || mLastFetchCount != mFetchCount) // if anything was substracted
    {
        LL_DEBUGS(LOG_INV , "AIS3") << "Total active fetches: " << mLastFetchCount << "->" << last_fetch_count << "->" << mFetchCount
            << ", scheduled folder fetches: " << (S32)mFetchFolderQueue.size()
            << ", scheduled item fetches: " << (S32)mFetchItemQueue.size()
            << LL_ENDL;
        mLastFetchCount = mFetchCount;

    }

    if (isFolderFetchProcessingComplete() && mFolderFetchActive)
    {
        if (!mRecursiveInventoryFetchStarted || mRecursiveMarketplaceFetchStarted)
        {
            setAllFoldersFetched();
        }
        else
        {
            // Intent is for marketplace request to happen after
            // main inventory is done, unless requested by floater
            mRecursiveMarketplaceFetchStarted = true;
            const LLUUID& marketplacelistings_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_MARKETPLACE_LISTINGS);
            if (marketplacelistings_id.notNull())
            {
                queueRead(true, marketplacelistings_id, FT_FOLDER_AND_CONTENT);
            }
            else
            {
                setAllFoldersFetched();
            }
        }

    }

    if (isBulkFetchProcessingComplete())
    {
        mBackgroundFetchActive = false;
    }
}

LLAdmission LLInventoryModelBackgroundFetch::bulkFetchViaAis(const FetchQueueInfo& fetch_info) try
{
    if (fetch_info.mIsCategory)
    {
        const LLUUID id = fetch_info.mUUID;
        auto* cat = id.isNull() ? nullptr : gInventory.getCategory(id);
        if (!id.isNull() && !cat) { mForceFetchSet.erase(id); return LLAdmission::admitted(); }
        // A queued force upgrade is retained until the earlier normal/forced
        // read settles. It must not be popped as a cached or in-flight no-op.
        if (cat && cat->getFetching() != LLViewerInventoryCategory::FETCH_NONE
            && !(fetch_info.mFetchType == FT_CONTENT_RECURSIVE
                 && cat->getFetching() == LLViewerInventoryCategory::FETCH_FAILED))
            return LLAdmission::refused(LLAdmission::Code::Busy);
        const bool forced = fetch_info.mForceRead || fetch_info.mFetchType == FT_FORCED;
        if (id.isNull())
        {
            if (std::find(mExpectedFolderIds.begin(), mExpectedFolderIds.end(), id) != mExpectedFolderIds.end())
                return LLAdmission::refused(LLAdmission::Code::Busy);
            PendingRead pending(*this, true);
            if (!pending.ready() || !pending.add(id, nullptr, LLViewerInventoryCategory::FETCH_NONE))
                return LLAdmission::refused(LLAdmission::Code::Busy);
            const auto admission = AISAPI::FetchOrphans(pending.once([](const LLUUID& response)
            { LLInventoryModelBackgroundFetch::instance().onAISFolderCalback(LLUUID::null, response, FT_DEFAULT); }));
            if (admission.accepted()) pending.commit();
            return admission;
        }
        const auto item_type = ALEXANDRIA_LINDEN_ID == cat->getOwnerID() ? AISAPI::LIBRARY : AISAPI::INVENTORY;
        if (forced || (cat->getVersion() == LLViewerInventoryCategory::VERSION_UNKNOWN
                       && fetch_info.mFetchType != FT_CONTENT_RECURSIVE))
        {
            const auto type = fetch_info.mFetchType;
            const bool recursive = type == FT_RECURSIVE;
            const auto state = recursive ? LLViewerInventoryCategory::FETCH_RECURSIVE : LLViewerInventoryCategory::FETCH_NORMAL;
            PendingRead pending(*this, true);
            if (!pending.ready() || !pending.add(id, cat, state))
                return LLAdmission::refused(LLAdmission::Code::Busy);
            const auto admission = AISAPI::FetchCategoryChildren(id, item_type, recursive,
                pending.once([id, type](const LLUUID& response)
                { LLInventoryModelBackgroundFetch::instance().onAISFolderCalback(id, response, type); }), 0);
            if (admission.accepted() && forced) mForceFetchSet.erase(id);
            if (admission.accepted()) pending.commit();
            return admission;
        }
        LLInventoryModel::cat_array_t* categories = nullptr;
        LLInventoryModel::item_array_t* items = nullptr;
        gInventory.getDirectDescendentsOf(id, categories, items);
        if (!categories) return LLAdmission::admitted();
        if (fetch_info.mFetchType == FT_CONTENT_RECURSIVE)
        {
            PendingRead pending(*this, true);
            if (!pending.ready()) return LLAdmission::refused(LLAdmission::Code::Busy);
            uuid_vec_t children;
            static LLCachedControl<S32> batch_size(gSavedSettings, "BatchSizeAIS3", 20);
            const size_t limit = static_cast<size_t>(llclamp(batch_size(), 1, 40));
            bool more = false;
            const auto model_generation = gInventory.getStructureGeneration();
            if (mSubsetFolder != id || mSubsetGeneration != model_generation)
            { mSubsetFolder = id; mSubsetGeneration = model_generation; mSubsetCursor = 0; }
            size_t cursor = (std::min)(mSubsetCursor, categories->size());
            const F64 deadline = LLTimer::getTotalSeconds() + .002;
            unsigned visits = 0;
            for (; cursor < categories->size() && visits < 256 && LLTimer::getTotalSeconds() < deadline; ++cursor, ++visits)
            {
                const auto& child = (*categories)[cursor];
                if (child->getPreferredType() == LLFolderType::FT_MARKETPLACE_LISTINGS
                    || child->getVersion() != LLViewerInventoryCategory::VERSION_UNKNOWN) continue;
                if (folderReadInFlight(FetchQueueInfo(child->getUUID(), FT_DEFAULT)))
                {
                    more = true;
                    continue;
                }
                if (children.size() == limit) { more = true; break; }
                if (!pending.add(child->getUUID(), child.get(), LLViewerInventoryCategory::FETCH_RECURSIVE))
                    return LLAdmission::refused(LLAdmission::Code::Busy);
                children.push_back(child->getUUID());
            }
            more = more || cursor < categories->size();
            if (children.empty())
            {
                mSubsetCursor = cursor == categories->size() ? 0 : cursor;
                if (more) return LLAdmission::refused(LLAdmission::Code::Busy);
                deferDescendantReads(id);
                return LLAdmission::admitted();
            }
            const auto type = fetch_info.mFetchType;
            const auto admission = AISAPI::FetchCategorySubset(id, children, item_type, true,
                pending.once([id, children, type](const LLUUID& response)
                { LLInventoryModelBackgroundFetch::instance().onAISContentCalback(id, children, response, type); }), 0);
            if (!admission.accepted()) return admission;
            mSubsetCursor = cursor == categories->size() ? 0 : cursor;
            pending.commit();
            // The parent request is source traversal state, not another payload
            // queue. Overflow is rederived by the bounded model sweep.
            queueRead(false, id, FT_CONTENT_RECURSIVE);
            return admission;
        }
        if (fetch_info.mFetchType == FT_RECURSIVE || fetch_info.mFetchType == FT_FOLDER_AND_CONTENT)
        {
            deferDescendantReads(id);
        }
        return LLAdmission::admitted();
    }
    const LLUUID id = fetch_info.mUUID;
    auto* item = gInventory.getItem(id);
    const bool forced = fetch_info.mForceRead || fetch_info.mFetchType == FT_FORCED;
    if (item && item->isFinished() && !forced) return LLAdmission::admitted();
    const auto type = !item || item->getPermissions().getOwner() == gAgent.getID() ? AISAPI::INVENTORY : AISAPI::LIBRARY;
    PendingRead pending(*this, false);
    if (!pending.ready() || !pending.add(id, nullptr, LLViewerInventoryCategory::FETCH_NONE))
        return LLAdmission::refused(LLAdmission::Code::Busy);
    const auto admission = AISAPI::FetchItem(id, type, pending.once([](const LLUUID&) {}));
    if (admission.accepted())
    {
        pending.commit();
        ++mItemFetchStats.mSingle;
        if (forced) mForceFetchSet.erase(id);
    }
    return admission;
}
catch (const std::bad_alloc&)
{
    return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
}

///----------------------------------------------------------------------------
/// #350: AIS item fetch coalescing (read-only server traffic)
///
/// AIS3 has no multi-item fetch: <cap>/item/<id> is one item per request. LL's own
/// batching rule for items lives in LLInventoryFetchItemsObserver::startFetch()
/// (llinventoryobserver.cpp): group the wanted items by parent folder and, when more
/// than MAX_INDIVIDUAL_ITEM_REQUESTS (7) are wanted from one folder, fetch the folder
/// instead (scheduleFolderFetch -> AISAPI::FetchCategoryChildren). Paths that call
/// scheduleItemFetch() directly bypass that rule, notably the forced refetch of every
/// item created by a CopyInventoryItem / BulkUpdateInventory reply
/// (LLInventoryModel::processUpdateCreateInventoryItem, processBulkUpdateInventory):
/// copying a 1000-item folder queued 1000 single-item requests.
///
/// This applies the same rule where the item queue is drained: N >= SLInventoryCoalesceItemFetchMin
/// queued items with the same parent become one <cap>/category/<parent>/children?depth=0
/// request (AISAPI::FetchCategoryChildren, the request every background folder fetch
/// uses). The response carries every child item in full and goes through the same
/// AISUpdate parse as any folder fetch.
///
/// Guards: the folder must be known with a known version, not already being fetched,
/// not the COF (LL fetches it with its own FetchCOF request), and small relative to the
/// number of items wanted (descendents <= wanted * SLInventoryCoalesceMaxFolderRatio and
/// <= SLInventoryCoalesceMaxFolderSize), so a few items in a huge folder stay single
/// requests (groups made only of forced refetches skip the ratio: see below). A failed
/// folder fetch, or an item that left the folder meanwhile, falls back to the old
/// single-item request once (reads only; no writes are ever involved).
///
/// Copy replies arrive one by one while the drain runs ~19 requests wide, so the queue
/// rarely holds 8 siblings on its own: forced refetches are held for up to
/// SLInventoryCoalesceHoldSeconds (0.5 s) before going out singly. Non-forced fetches
/// (something is waiting on them) are never held.
/// SLInventoryCoalesceItemFetches = false restores the old path exactly (no hold either).
///----------------------------------------------------------------------------
void LLInventoryModelBackgroundFetch::coalesceItemFetchesViaAis(U32 max_concurrent_fetches) try
{
    static LLCachedControl<U32> min_items_setting(gSavedSettings, "SLInventoryCoalesceItemFetchMin", 8);
    static LLCachedControl<U32> max_ratio_setting(gSavedSettings, "SLInventoryCoalesceMaxFolderRatio", 8);
    static LLCachedControl<U32> max_folder_setting(gSavedSettings, "SLInventoryCoalesceMaxFolderSize", 5000);
    const U32 min_items = llmax((U32)min_items_setting, 2U);
    if (mFetchItemQueue.size() < min_items) return;
    struct ParentCount { U32 count = 0; bool forced = true; };
    boost::unordered_flat_map<LLUUID, ParentCount> per_parent;
    for (const auto& queued : mFetchItemQueue)
    {
        const auto info = modelReadInfo(queued);
        const auto* intent = readIntent(info.mUUID, false);
        const auto* item = gInventory.getItem(info.mUUID);
        if (info.mIsCategory || info.mSingleRead || (intent && intent->coalescedToken)
            || !item || folderReadInFlight(info) || (item->isFinished() && !info.mForceRead)) continue;
        auto& parent = per_parent[item->getParentUUID()];
        ++parent.count;
        parent.forced = parent.forced && info.mForceRead;
    }
    const LLUUID cof = gInventory.findCategoryUUIDForType(LLFolderType::FT_CURRENT_OUTFIT);
    uuid_vec_t folders;
    for (const auto& entry : per_parent)
    {
        const auto* cat = gInventory.getCategory(entry.first);
        if (entry.second.count < min_items || entry.first.isNull() || entry.first == cof || !cat
            || cat->getVersion() == LLViewerInventoryCategory::VERSION_UNKNOWN
            || folderReadInFlight(FetchQueueInfo(entry.first, FT_DEFAULT))) continue;
        const S32 size = llmax(cat->getDescendentCount(), cat->getViewerDescendentCount());
        if (size < 0 || U32(size) > U32(max_folder_setting)
            || (!entry.second.forced && U32(size) > entry.second.count * llmax(U32(max_ratio_setting), 1U))) continue;
        folders.push_back(entry.first);
    }
    std::sort(folders.begin(), folders.end());
    for (const auto& folder : folders)
    {
        if (U32(mFetchCount) >= max_concurrent_fetches) break;
        auto* category = gInventory.getCategory(folder);
        if (!category) continue;
        PendingRead pending(*this, true);
        if (!pending.ready() || !pending.add(folder, category, LLViewerInventoryCategory::FETCH_NORMAL)) break;
        const U64 token = ++mNextCoalescedToken;
        U32 count = 0;
        for (const auto& queued : mFetchItemQueue)
        {
            const auto info = modelReadInfo(queued);
            auto* item = gInventory.getItem(info.mUUID);
            if (info.mIsCategory || info.mSingleRead || !item || item->getParentUUID() != folder
                || item->mReadAdmission.coalescedToken || folderReadInFlight(info)
                || (item->isFinished() && !info.mForceRead)) continue;
            auto& intent = item->mReadAdmission;
            intent.coalescedToken = token;
            intent.coveredGeneration = intent.generation;
            ++count;
        }
        struct CohortRollback
        {
            LLInventoryModelBackgroundFetch& owner;
            U64 token;
            bool accepted = false;
            ~CohortRollback()
            {
                if (accepted) return;
                for (const auto& queued : owner.mFetchItemQueue)
                {
                    auto* intent = owner.readIntent(queued.mUUID, false);
                    if (intent && intent->coalescedToken == token)
                    { intent->coalescedToken = 0; intent->coveredGeneration = 0; }
                }
            }
        } cohort{*this, token};
        const auto result = AISAPI::FetchCategoryChildren(folder,
            category->getOwnerID() == ALEXANDRIA_LINDEN_ID ? AISAPI::LIBRARY : AISAPI::INVENTORY,
            false, pending.once([folder, token](const LLUUID& response)
            { LLInventoryModelBackgroundFetch::instance().onAISCoalescedItemsCallback(folder, token, response); }), 0);
        if (!result.accepted()) break; // queue, force markers and original intents unchanged
        pending.commit();
        cohort.accepted = true;
        ++mItemFetchStats.mCoalescedRequests;
        mItemFetchStats.mCoalescedItems += count;
    }
}
catch (const std::bad_alloc&)
{
    noteReadAllocationFailure();
}

void LLInventoryModelBackgroundFetch::onAISCoalescedItemsCallback(const LLUUID& folder,
    U64 token, const LLUUID& response) noexcept
{
    // Gate releases actual in-flight ownership/counts before entering here.
    // Only intents that predate this accepted folder read can be satisfied.
    // A new failure/force intent while it was in flight keeps its later generation.
    U32 fallbacks = 0;
    mFetchItemQueue.remove_if([&](const FetchQueueInfo& info)
    {
        auto* item = gInventory.getItem(info.mUUID);
        if (!item) return false;
        auto& intent = item->mReadAdmission;
        if (intent.coalescedToken != token) return false;
        intent.coalescedToken = 0;
        const auto covered = intent.coveredGeneration;
        intent.coveredGeneration = 0;
        if (response.notNull() && item->getParentUUID() == folder && intent.generation == covered)
        {
            mForceFetchSet.erase(info.mUUID);
            consumeRead(info, intent.generation);
            return true;
        }
        // Original source node already exists. No requeue allocation/history.
        intent.single = true;
        ++fallbacks;
        return false;
    });
    mItemFetchStats.mFallbacks += fallbacks;
    if (!mFetchItemQueue.empty())
    {
        mBackgroundFetchActive = true;
        ensureReadDriver();
    }
}

void LLInventoryModelBackgroundFetch::logItemFetchStats()
{
    ItemFetchStats& st = mItemFetchStats;
    if (st.mCoalescedRequests || st.mFallbacks || st.mSingle >= 50)
    {
        LL_INFOS("InventoryPerf") << "AIS item fetch queue drained: " << st.mSingle << " single item requests, "
                                  << st.mCoalescedItems << " item requests coalesced into " << st.mCoalescedRequests
                                  << " folder fetches, " << st.mFallbacks << " fallbacks, over "
                                  << st.mTimer.getElapsedTimeF32() << " s" << LL_ENDL;
    }
    st.mSingle = 0;
    st.mCoalescedRequests = 0;
    st.mCoalescedItems = 0;
    st.mFallbacks = 0;
    st.mTimer.reset();
}

void LLInventoryModelBackgroundFetch::retainPoppedRead(const FetchQueueInfo& info)
{
    if (auto* intent = readIntent(info.mUUID, info.mIsCategory))
    {
        intent->needed = true;
        intent->queued = false;
        intent->forced = intent->forced || info.mForceRead;
        intent->kind = static_cast<U8>(info.mFetchType);
        mReadRecoveryKinds |= info.mIsCategory ? 1U : 2U;
    }
    else if (info.mIsCategory && info.mUUID.isNull()) mOrphansQueued = false;
    mReadRecoveryNeeded = true;
    ++mReadRecoveryEpoch;
}

bool LLInventoryModelBackgroundFetch::postLegacyRead(const std::string& url, const LLSD& body,
    const uuid_vec_t& recursive, bool folder, const char* label)
{
    const auto& rows = body[folder ? "folders" : "items"];
    if (!rows.size()) return true;
    if (rows.size() > MAX_LEGACY_BATCH)
    { readAdmissionWarning(LLAdmission::Code::TooLarge); return false; }
    struct Source { FetchQueueInfo info{LLUUID::null, FT_DEFAULT}; U32 generation = 0; };
    std::array<Source, MAX_LEGACY_BATCH> sources{};
    size_t count = 0;
    for (auto it = rows.beginArray(); it != rows.endArray(); ++it)
    {
        const LLUUID id = (*it)[folder ? "folder_id" : "item_id"].asUUID();
        const auto type = std::find(recursive.begin(), recursive.end(), id) != recursive.end() ? FT_RECURSIVE : FT_DEFAULT;
        FetchQueueInfo info(id, type, folder);
        info.mForceRead = true; // local refusal must remain a real read, even if cached meanwhile
        retainPoppedRead(info);
        auto* intent = readIntent(id, folder);
        if (intent && intent->paused) return false;
        sources[count++] = {info, intent ? intent->generation : 0};
    }
    if (url.empty())
    { readAdmissionWarning(LLAdmission::Code::Unavailable); mNextReadAttemptAt = LLTimer::getTotalSeconds() + 1.; return false; }
    auto lease = reserveLegacyRead(body, folder, recursive);
    if (!lease)
    { readAdmissionWarning(LLAdmission::Code::Busy); mNextReadAttemptAt = LLTimer::getTotalSeconds() + .25; return false; }
    LLCore::HttpHandler::ptr_t handler;
    if (folder) handler = std::make_shared<BGFolderHttpHandler>(body, recursive, lease);
    else handler = std::make_shared<BGItemHttpHandler>(body, lease);
    const auto handle = gInventory.requestPost(false, url, body, handler, label);
    if (handle == LLCORE_HTTP_HANDLE_INVALID)
    { readAdmissionWarning(LLAdmission::Code::Busy); mNextReadAttemptAt = LLTimer::getTotalSeconds() + .25; return false; }
    lease->commit();
    for (size_t i = 0; i < count; ++i)
    {
        const auto* intent = readIntent(sources[i].info.mUUID, folder);
        if (!intent || intent->generation == sources[i].generation) mForceFetchSet.erase(sources[i].info.mUUID);
        consumeRead(sources[i].info, sources[i].generation);
    }
    mReadAssemblyAttempts = 0;
    return true;
}

// Bundle up a bunch of requests to send all at once.
void LLInventoryModelBackgroundFetch::bulkFetch()
{
    LL_RECORD_BLOCK_TIME(FTM_BULK_FETCH);
    //Background fetch is called from gIdleCallbacks in a loop until background fetch is stopped.
    //If there are items in mFetchQueue, we want to check the time since the last bulkFetch was
    //sent.  If it exceeds our retry time, go ahead and fire off another batch.
    LLViewerRegion* region(gAgent.getRegion());
    if (! region || gDisconnected || LLApp::isExiting())
    {
        return;
    }

    // *TODO:  These values could be tweaked at runtime to effect
    // a fast/slow fetch throttle.  Once login is complete and the scene
    // is mostly loaded, we could turn up the throttle and fill missing
    // inventory more quickly.
    static const U32 max_batch_size(MAX_LEGACY_BATCH);
    static const S32 max_concurrent_fetches(MAX_LEGACY_READS);        // Outstanding requests, not connections

    if (mFetchCount)
    {
        // Process completed background HTTP requests
        gInventory.handleResponses(false);
        // Just processed a bunch of items.
        // Note: do we really need notifyObservers() here?
        // OnIdle it will be called anyway due to Add flag for processed item.
        // It seems like in some cases we are updating on fail (no flag),
        // but is there anything to update?
        gInventory.notifyObservers();
    }

    if (mFetchCount >= max_concurrent_fetches)
    {
        return;
    }

    U32 item_count(0);
    U32 folder_count(0);

    const U32 sort_order(gSavedSettings.getU32(LLInventoryPanel::DEFAULT_SORT_ORDER) & 0x1);

    // *TODO:  Think I'd like to get a shared pointer to this and share it
    // among all the folder requests.
    uuid_vec_t recursive_cats;
    uuid_vec_t all_cats; // duplicate avoidance

    LLSD folder_request_body;
    LLSD folder_request_body_lib;
    LLSD item_request_body;
    LLSD item_request_body_lib;

    size_t folder_visits = (std::min)(mFetchFolderQueue.size(), MAX_FETCH_QUEUED);
    while (!mFetchFolderQueue.empty() && folder_visits--
            && (item_count + folder_count) < max_batch_size)
    {
        const auto fetch_info = modelReadInfo(mFetchFolderQueue.front());
        const U32 previous_folder_count = folder_count;
        if (folderReadInFlight(fetch_info))
        { if (!mFetchFolderQueue.rotateFrontToBack()) break; continue; }
        if (fetch_info.mIsCategory)
        {
            const LLUUID& cat_id(fetch_info.mUUID);
            if (cat_id.isNull()) //DEV-17797 Lost and found
            {
                LLSD folder_sd;
                folder_sd["folder_id"]      = LLUUID::null.asString();
                folder_sd["owner_id"]       = gAgent.getID();
                folder_sd["sort_order"]     = LLSD::Integer(sort_order);
                folder_sd["fetch_folders"]  = LLSD::Boolean(false);
                folder_sd["fetch_items"]    = LLSD::Boolean(true);
                folder_request_body["folders"].append(folder_sd);
                folder_count++;
            }
            else
            {
                const LLViewerInventoryCategory* cat(gInventory.getCategory(cat_id));
                if (cat)
                {
                    if (LLViewerInventoryCategory::VERSION_UNKNOWN == cat->getVersion() || fetch_info.mForceRead)
                    {
                        if (std::find(all_cats.begin(), all_cats.end(), cat_id) == all_cats.end())
                        {
                            LLSD folder_sd;
                            folder_sd["folder_id"] = cat->getUUID();
                            folder_sd["owner_id"] = cat->getOwnerID();
                            folder_sd["sort_order"] = LLSD::Integer(sort_order);
                            folder_sd["fetch_folders"] = LLSD::Boolean(true); //(LLSD::Boolean)sFullFetchStarted;
                            folder_sd["fetch_items"] = LLSD::Boolean(true);

                            if (ALEXANDRIA_LINDEN_ID == cat->getOwnerID())
                            {
                                folder_request_body_lib["folders"].append(folder_sd);
                            }
                            else
                            {
                                folder_request_body["folders"].append(folder_sd);
                            }
                            folder_count++;
                        }
                    }
                    else
                    {
                        // May already have this folder, but append child folders to list.
                        if (fetch_info.mFetchType >= FT_CONTENT_RECURSIVE)
                        {
                            LLInventoryModel::cat_array_t* categories(NULL);
                            LLInventoryModel::item_array_t* items(NULL);
                            gInventory.getDirectDescendentsOf(cat_id, categories, items);
                            deferDescendantReads(cat_id);
                        }
                    }
                }
            }
            if (fetch_info.mFetchType >= FT_CONTENT_RECURSIVE)
            {
                recursive_cats.emplace_back(cat_id);
            }
            all_cats.emplace_back(cat_id);
        }

        if (folder_count != previous_folder_count) retainPoppedRead(fetch_info);
        else
        {
            const auto* intent = readIntent(fetch_info.mUUID, true);
            consumeRead(fetch_info, intent ? intent->generation : 0);
        }
        mFetchFolderQueue.pop_front();
    }


    size_t item_visits = (std::min)(mFetchItemQueue.size(), MAX_FETCH_QUEUED);
    while (!mFetchItemQueue.empty() && item_visits--
        && (item_count + folder_count) < max_batch_size)
    {
        const auto fetch_info = modelReadInfo(mFetchItemQueue.front());
        if (folderReadInFlight(fetch_info))
        { if (!mFetchItemQueue.rotateFrontToBack()) break; continue; }

        LLViewerInventoryItem* itemp(gInventory.getItem(fetch_info.mUUID));

        if (itemp)
        {
            LLSD item_sd;
            item_sd["owner_id"] = itemp->getPermissions().getOwner();
            item_sd["item_id"] = itemp->getUUID();
            if (itemp->getPermissions().getOwner() == gAgent.getID())
            {
                item_request_body.append(item_sd);
            }
            else
            {
                item_request_body_lib.append(item_sd);
            }
            //itemp->fetchFromServer();
            item_count++;
        }

        retainPoppedRead(fetch_info);
        mFetchItemQueue.pop_front();
    }

    // Issue HTTP POST requests to fetch folders and items

    if (item_count + folder_count > 0)
    {
        if (folder_count)
        {
            if (folder_request_body["folders"].size())
            {
                const std::string url(region->getCapability("FetchInventoryDescendents2"));

                postLegacyRead(url, folder_request_body, recursive_cats, true, "Inventory Folder");
            }

            if (folder_request_body_lib["folders"].size())
            {
                const std::string url(region->getCapability("FetchLibDescendents2"));

                postLegacyRead(url, folder_request_body_lib, recursive_cats, true, "Library Folder");
            }
        } // if (folder_count)

        if (item_count)
        {
            if (item_request_body.size())
            {
                const std::string url(region->getCapability("FetchInventory2"));

                LLSD body;
                body["items"] = item_request_body;
                postLegacyRead(url, body, {}, false, "Inventory Item");
            }

            if (item_request_body_lib.size())
            {
                const std::string url(region->getCapability("FetchLib2"));

                LLSD body;
                body["items"] = item_request_body_lib;
                postLegacyRead(url, body, {}, false, "Library Item");
            }
        } // if (item_count)

        mFetchTimer.reset();
    }
    else if (isBulkFetchProcessingComplete())
    {
        setAllFoldersFetched();
    }
}

bool LLInventoryModelBackgroundFetch::fetchQueueContainsNoDescendentsOf(const LLUUID& cat_id) const
{
    // Two slots: agent root and library root are the only callers' arguments.
    NoDescendentsMemo& memo = mNoDescendentsMemo[(cat_id == gInventory.getLibraryRootFolderID()) ? 1 : 0];
    const U64 generation = gInventory.getStructureGeneration();
    if (memo.mValid
        && memo.mCatID == cat_id
        && memo.mFolderQueueVersion == mFetchFolderQueue.version()
        && memo.mItemQueueVersion == mFetchItemQueue.version()
        && memo.mModelGeneration == generation)
    {
        if (LLInventoryModel::verifyCaches())
        {
            const bool slow = fetchQueueContainsNoDescendentsOfUncached(cat_id);
            if (slow != memo.mResult)
            {
                LL_WARNS("InventoryCacheVerify") << "fetchQueueContainsNoDescendentsOf(" << cat_id
                    << ") mismatch: memo " << memo.mResult << " actual " << slow << LL_ENDL;
                return slow;
            }
        }
        return memo.mResult;
    }
    memo.mResult = fetchQueueContainsNoDescendentsOfUncached(cat_id);
    memo.mValid = true;
    memo.mCatID = cat_id;
    memo.mFolderQueueVersion = mFetchFolderQueue.version();
    memo.mItemQueueVersion = mFetchItemQueue.version();
    memo.mModelGeneration = generation;
    return memo.mResult;
}

bool LLInventoryModelBackgroundFetch::fetchQueueContainsNoDescendentsOfUncached(const LLUUID& cat_id) const
{
    for (fetch_queue_t::const_iterator it = mFetchFolderQueue.begin();
         it != mFetchFolderQueue.end();
         ++it)
    {
        const LLUUID& fetch_id = (*it).mUUID;
        if (gInventory.isObjectDescendentOf(fetch_id, cat_id))
            return false;
    }
    for (fetch_queue_t::const_iterator it = mFetchItemQueue.begin();
        it != mFetchItemQueue.end();
        ++it)
    {
        const LLUUID& fetch_id = (*it).mUUID;
        if (gInventory.isObjectDescendentOf(fetch_id, cat_id))
            return false;
    }
    return true;
}


namespace
{

///----------------------------------------------------------------------------
/// Class <anonymous>::BGFolderHttpHandler
///----------------------------------------------------------------------------

void BGFolderHttpHandler::onCompleted(LLCore::HttpHandle handle, LLCore::HttpResponse* response)
{
    LegacyReadCompletion done{*mReadLease};

    do      // Single-pass do-while used for common exit handling
    {
        LLCore::HttpStatus status(response->getStatus());
        // status = LLCore::HttpStatus(404);                // Dev tool to force error handling
        if (! status)
        {
            processFailure(status, response);
            break;          // Goto common exit
        }

        // Response body should be present.
        LLCore::BufferArray* body(response->getBody());
        // body = NULL;                                 // Dev tool to force error handling
        if (! body || ! body->size())
        {
            LL_WARNS(LOG_INV) << "Missing data in inventory folder query." << LL_ENDL;
            processFailure("HTTP response missing expected body", response);
            break;          // Goto common exit
        }

        // Could test 'Content-Type' header but probably unreliable.

        // Convert response to LLSD
        // body->write(0, "Garbage Response", 16);      // Dev tool to force error handling
        LLSD body_llsd;
        if (! LLCoreHttpUtil::responseToLLSD(response, true, body_llsd))
        {
            // INFOS-level logging will occur on the parsed failure
            processFailure("HTTP response contained malformed LLSD", response);
            break;          // goto common exit
        }

        // Expect top-level structure to be a map
        // body_llsd = LLSD::emptyArray();              // Dev tool to force error handling
        if (! body_llsd.isMap())
        {
            processFailure("LLSD response not a map", response);
            break;          // goto common exit
        }

        // Check for 200-with-error failures
        //
        // See comments in llinventorymodel.cpp about this mode of error.
        //
        // body_llsd["error"] = LLSD::emptyMap();       // Dev tool to force error handling
        // body_llsd["error"]["identifier"] = "Development";
        // body_llsd["error"]["message"] = "You left development code in the viewer";
        if (body_llsd.has("error"))
        {
            processFailure("Inventory application error (200-with-error)", response);
            break;          // goto common exit
        }

        // Okay, process data if possible
        processData(body_llsd, response);
    }
    while (false);
}


void BGFolderHttpHandler::processData(LLSD& content, LLCore::HttpResponse* response)
{
    LLInventoryModelBackgroundFetch* fetcher(LLInventoryModelBackgroundFetch::getInstance());

    // API V2 and earlier should probably be testing for "error" map
    // in response as an application-level error.

    // Instead, we assume success and attempt to extract information.
    if (content.has("folders"))
    {
        LLSD folders(content["folders"]);

        for (LLSD::array_const_iterator folder_it = folders.beginArray();
            folder_it != folders.endArray();
            ++folder_it)
        {
            LLSD folder_sd(*folder_it);

            //LLUUID agent_id = folder_sd["agent_id"];

            //if (agent_id != gAgent.getID())    //This should never happen.
            //{
            //  LL_WARNS(LOG_INV) << "Got a UpdateInventoryItem for the wrong agent."
            //          << LL_ENDL;
            //  break;
            //}

            LLUUID parent_id(folder_sd["folder_id"].asUUID());
            LLUUID owner_id(folder_sd["owner_id"].asUUID());
            S32    version(folder_sd["version"].asInteger());
            S32    descendents(folder_sd["descendents"].asInteger());
            LLPointer<LLViewerInventoryCategory> tcategory = new LLViewerInventoryCategory(owner_id);

            if (parent_id.isNull())
            {
                LLSD items(folder_sd["items"]);
                LLPointer<LLViewerInventoryItem> titem = new LLViewerInventoryItem;

                for (LLSD::array_const_iterator item_it = items.beginArray();
                    item_it != items.endArray();
                    ++item_it)
                {
                    const LLUUID lost_uuid(gInventory.findCategoryUUIDForType(LLFolderType::FT_LOST_AND_FOUND));

                    if (lost_uuid.notNull())
                    {
                        LLSD item(*item_it);

                        titem->unpackMessage(item);

                        LLInventoryModel::update_list_t update;
                        LLInventoryModel::LLCategoryUpdate new_folder(lost_uuid, 1);
                        update.emplace_back(new_folder);
                        gInventory.accountForUpdate(update);

                        titem->setParent(lost_uuid);
                        titem->updateParentOnServer(false);
                        gInventory.updateItem(titem);
                    }
                }
            }

            LLViewerInventoryCategory* pcat(gInventory.getCategory(parent_id));
            if (! pcat)
            {
                continue;
            }

            LLSD categories(folder_sd["categories"]);
            for (LLSD::array_const_iterator category_it = categories.beginArray();
                category_it != categories.endArray();
                ++category_it)
            {
                LLSD category(*category_it);
                tcategory->fromLLSD(category);

                const bool recursive(getIsRecursive(tcategory->getUUID()));
                if (recursive)
                {
                    fetcher->addRequestAtBack(tcategory->getUUID(), recursive, true);
                }
                else if (! gInventory.isCategoryComplete(tcategory->getUUID()))
                {
                    gInventory.updateCategory(tcategory);
                }
            }

            LLSD items(folder_sd["items"]);
            LLPointer<LLViewerInventoryItem> titem = new LLViewerInventoryItem;
            for (LLSD::array_const_iterator item_it = items.beginArray();
                 item_it != items.endArray();
                 ++item_it)
            {
                LLSD item(*item_it);
                titem->unpackMessage(item);

                gInventory.updateItem(titem);
            }

            // Set version and descendentcount according to message.
            LLViewerInventoryCategory* cat(gInventory.getCategory(parent_id));
            if (cat)
            {
                cat->setVersion(version);
                cat->setDescendentCount(descendents);
                cat->determineFolderType();
            }
        }
    }

    if (content.has("bad_folders"))
    {
        LLSD bad_folders(content["bad_folders"]);
        for (LLSD::array_const_iterator folder_it = bad_folders.beginArray();
             folder_it != bad_folders.endArray();
             ++folder_it)
        {
            // *TODO: Stop copying data [ed:  this isn't copying data]
            LLSD folder_sd(*folder_it);

            // These folders failed on the dataserver.  We probably don't want to retry them.
            LL_WARNS(LOG_INV) << "Inventory response reported a failed folder" << LL_ENDL;
        }
    }

    if (fetcher->isBulkFetchProcessingComplete())
    {
        fetcher->setAllFoldersFetched();
    }
}


void BGFolderHttpHandler::processFailure(LLCore::HttpStatus status, LLCore::HttpResponse* response)
{
    mReadLease->retainSource();
    mReadLease->complete(true);

    LL_WARNS(LOG_INV) << "Inventory folder fetch failed status_type=" << status.getType()
        << " status_code=" << status.getStatus() << LL_ENDL;
    (void)response;

    // Could use a 404 test here to try to detect revoked caps...

    if (status == LLCore::HttpStatus(HTTP_FORBIDDEN))
    {
        // Too large, split into two if possible
        if (gDisconnected || LLApp::isExiting())
        {
            return;
        }

        const std::string url(gAgent.getRegionCapability("FetchInventoryDescendents2"));
        if (url.empty())
        {
            LL_WARNS(LOG_INV) << "Failed to get AIS2 cap" << LL_ENDL;
            return;
        }

        auto size = mRequestSD["folders"].size();

        if (size > 1)
        {
            // Can split, assume that this isn't the library
            LLSD folders;
            uuid_vec_t recursive_cats;
            LLSD::array_iterator iter = mRequestSD["folders"].beginArray();
            LLSD::array_iterator end = mRequestSD["folders"].endArray();
            while (iter != end)
            {
                folders.append(*iter);
                LLUUID folder_id = iter->get("folder_id").asUUID();
                if (std::find(mRecursiveCatUUIDs.begin(), mRecursiveCatUUIDs.end(), folder_id) != mRecursiveCatUUIDs.end())
                {
                    recursive_cats.emplace_back(folder_id);
                }
                if (folders.size() == (size / 2))
                {
                    LLSD request_body;
                    request_body["folders"] = folders;
                    LLInventoryModelBackgroundFetch::instance().postLegacyRead(url, request_body, recursive_cats, true, "Inventory Folder");
                    recursive_cats.clear();
                    folders.clear();
                }
                iter++;
            }

            LLSD request_body;
            request_body["folders"] = folders;
            LLInventoryModelBackgroundFetch::instance().postLegacyRead(url, request_body, recursive_cats, true, "Inventory Folder");
            return;
        }
        else
        {
            // Can't split
            LLNotificationsUtil::add("InventoryLimitReachedAIS");
        }
    }

    // Failed reads remain in existing model intent, paced and capped by the
    // recovery driver. A response never manufactures an inventory version.

}


void BGFolderHttpHandler::processFailure(const char* const, LLCore::HttpResponse*)
{
    mReadLease->retainSource();
    mReadLease->complete(true);
    LL_WARNS(LOG_INV) << "Inventory folder fetch returned an invalid response; bounded recovery scheduled" << LL_ENDL;
}



bool BGFolderHttpHandler::getIsRecursive(const LLUUID& cat_id) const
{
    return std::find(mRecursiveCatUUIDs.begin(), mRecursiveCatUUIDs.end(), cat_id) != mRecursiveCatUUIDs.end();
}

///----------------------------------------------------------------------------
/// Class <anonymous>::BGItemHttpHandler
///----------------------------------------------------------------------------

// Nothing to implement here.  All ctor/dtor changes.

} // end namespace anonymous
