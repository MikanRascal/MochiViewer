/**
 * @file llviewerassetstorage.cpp
 * @brief Subclass capable of loading asset data to/from an external source.
 *
 * $LicenseInfo:firstyear=2003&license=viewerlgpl$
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

#include "llviewerprecompiledheaders.h"
#include <limits>

#include "llviewerassetstorage.h"

#include "llfilesystem.h"
#include "message.h"

#include "llagent.h"
#include "llappcorehttp.h"
#include "llviewerregion.h"

#include "lltransfersourceasset.h"
#include "lltransfertargetvfile.h"
#include "llviewerassetstats.h"
#include "llcoros.h"
#include "llcoproceduremanager.h"
#include "lleventcoro.h"
#include "llsdutil.h"
#include "llworld.h"
#include "llsafeurldisplay.h"
#include <memory>
#include <new>
#include <algorithm>

///----------------------------------------------------------------------------
/// LLViewerAssetRequest
///----------------------------------------------------------------------------

 // There is also PoolSizeAssetStorage value in setting that should mirror this name
static const std::string VIEWER_ASSET_STORAGE_CORO_POOL = "AssetStorage";
static U64 sViewerAssetGeneration = 0;

/**
 * @brief Local class to encapsulate asset fetch requests with a timestamp.
 *
 * Derived from the common LLAssetRequest class, this is currently used
 * only for fetch/get operations and its only function is to wrap remote
 * asset fetch requests so that they can be timed.
 */
class LLViewerAssetRequest : public LLAssetRequest
{
public:
    LLViewerAssetRequest(const LLUUID &uuid, const LLAssetType::EType type, bool with_http)
        : LLAssetRequest(uuid, type),
          mMetricsStartTime(0),
          mWithHTTP(with_http)
    {
    }

    LLViewerAssetRequest & operator=(const LLViewerAssetRequest &); // Not defined
    // Default assignment operator valid

    // virtual
    ~LLViewerAssetRequest()
    {
        recordMetrics();
    }

protected:
    void recordMetrics()
    {
        if (mMetricsStartTime.value())
        {
            // Okay, it appears this request was used for useful things.  Record
            // the expected dequeue and duration of request processing.
            LLViewerAssetStatsFF::record_dequeue(mType, mWithHTTP, false);
            LLViewerAssetStatsFF::record_response(mType, mWithHTTP, false,
                                                  (LLViewerAssetStatsFF::get_timestamp()
                                                   - mMetricsStartTime),
                                                  mBytesFetched);
            mMetricsStartTime = (U32Seconds)0;
        }
    }

public:
    LLViewerAssetStats::duration_t      mMetricsStartTime;
    bool mWithHTTP;
};

///----------------------------------------------------------------------------
/// LLViewerAssetStorage
///----------------------------------------------------------------------------

S32 LLViewerAssetStorage::sAssetCoroCount = 0;

// Unused?
LLViewerAssetStorage::LLViewerAssetStorage(LLMessageSystem *msg, LLXferManager *xfer, const LLHost &upstream_host)
    : LLAssetStorage(msg, xfer, upstream_host),
      mCountRequests(0),
      mCountStarted(0),
      mCountCompleted(0),
      mCountSucceeded(0),
      mTotalBytesFetched(0)
{
    mRequestGeneration = ++sViewerAssetGeneration;
    if (!mRequestGeneration) mRequestGeneration = ++sViewerAssetGeneration;
    LLCoprocedureManager::instance().initializePool(VIEWER_ASSET_STORAGE_CORO_POOL);
}

LLViewerAssetStorage::LLViewerAssetStorage(LLMessageSystem *msg, LLXferManager *xfer)
    : LLAssetStorage(msg, xfer),
      mCountRequests(0),
      mCountStarted(0),
      mCountCompleted(0),
      mCountSucceeded(0),
      mTotalBytesFetched(0)
{
    mRequestGeneration = ++sViewerAssetGeneration;
    if (!mRequestGeneration) mRequestGeneration = ++sViewerAssetGeneration;
    LLCoprocedureManager::instance().initializePool(VIEWER_ASSET_STORAGE_CORO_POOL);
}

bool LLViewerAssetStorage::isCurrentRequestOwner(const LLViewerAssetStorage* owner, U64 generation) noexcept
{
    return owner && gAssetStorage == owner && owner->mRequestGeneration == generation;
}

LLViewerAssetStorage::~LLViewerAssetStorage()
{
    mRequestGeneration = 0;
    // Every queued/waiting/HTTP continuation is identity-fenced. Keep the
    // bounded shared read pool usable for a replacement storage instance;
    // closing its singleton descriptor here made later fetch recovery fail.
}

namespace
{
constexpr size_t LEGACY_UPLOAD_COUNT = 128;
constexpr size_t LEGACY_UPLOAD_BYTES = 32 * 1024 * 1024;
constexpr size_t LEGACY_REQUEST_CHARGE = 16384;
}

LLAdmission LLViewerAssetStorage::tryStoreAssetData(const LLTransactionID& tid, LLAssetType::EType asset_type,
    const LLStoreAssetCallback& callback, void* user_data, bool temp_file, bool is_priority,
    bool store_local, bool user_waiting, F64Seconds timeout, size_t retainedBytes)
{
    bool transferred = false;
    LLAssetRequest* pending = nullptr;
    LLAssetID asset_id;
    try
    {
        if (mShutDown || LLApp::isExiting()) return LLAdmission::refused(LLAdmission::Code::Closed);
        if (!mUpstreamHost.isOk()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
        if (retainedBytes > LEGACY_UPLOAD_BYTES - LEGACY_REQUEST_CHARGE)
            return LLAdmission::refused(LLAdmission::Code::TooLarge);
        const size_t charge = retainedBytes + LEGACY_REQUEST_CHARGE;
        size_t used = 0;
        for (auto req : mPendingUploads)
        {
            const size_t bytes = (std::max)(req->mRetainedBytes, LEGACY_REQUEST_CHARGE);
            if (bytes > LEGACY_UPLOAD_BYTES - used) return LLAdmission::refused(LLAdmission::Code::Busy);
            used += bytes;
        }
        if (mPendingUploads.size() >= LEGACY_UPLOAD_COUNT || charge > LEGACY_UPLOAD_BYTES - used)
            return LLAdmission::refused(LLAdmission::Code::Busy);
        asset_id = tid.makeAssetID(gAgent.getSecureSessionID());
        if (!LLFileSystem::getExists(asset_id, asset_type)) return LLAdmission::refused(LLAdmission::Code::Unavailable);
        LLFileSystem file(asset_id, asset_type, LLFileSystem::READ);
        const S32 size = file.getSize();
        // Retain Claude's validation-before-allocation fix for GCC16.
        if (size < 1) return LLAdmission::refused(LLAdmission::Code::Unavailable);
        U8 buffer[MTUBYTES]{};
        S32 inlineSize = 0;
        if (size < MTUBYTES - 100)
        {
            if (!file.read(buffer, size) || file.getLastBytesRead() != size)
                return LLAdmission::refused(LLAdmission::Code::Unavailable);
            inlineSize = size;
        }
        auto req = std::make_unique<LLAssetRequest>(asset_id, asset_type);
        req->mUpCallback = callback;
        req->mUserData = user_data;
        req->mIsPriority = is_priority;
        req->mIsUserWaiting = user_waiting;
        req->mDataSentInFirstPacket = inlineSize != 0;
        req->mRetainedBytes = charge;
        req->setTimeout(timeout);
        // Message construction may allocate; nothing may be sent until source
        // ownership has committed to the bounded pending list.
        mMessageSys->newMessageFast(_PREHASH_AssetUploadRequest);
        mMessageSys->nextBlockFast(_PREHASH_AssetBlock);
        mMessageSys->addUUIDFast(_PREHASH_TransactionID, tid);
        mMessageSys->addS8Fast(_PREHASH_Type, (S8)asset_type);
        mMessageSys->addBOOLFast(_PREHASH_Tempfile, temp_file);
        mMessageSys->addBOOLFast(_PREHASH_StoreLocal, store_local);
        mMessageSys->addBinaryDataFast(_PREHASH_AssetData, buffer, inlineSize);
        if (is_priority) mPendingUploads.push_front(req.get());
        else mPendingUploads.push_back(req.get());
        pending = req.release();
        transferred = true;
        if (mMessageSys->sendReliable(mUpstreamHost) > 0) return LLAdmission::admitted(asset_id);
        // Zero may follow transport-owner entry. It is uncertainty, not a
        // retryable source refusal, and must not wait for a nonexistent answer.
    }
    catch (const std::bad_alloc&)
    {
        if (!transferred) return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
    }
    catch (...)
    {
        if (!transferred) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    }
    // A send may already have entered the protocol. Retire this callback once
    // with an explicit uncertain result; never return retryLater after entry.
    const auto found = std::find(mPendingUploads.begin(), mPendingUploads.end(), pending);
    if (found != mPendingUploads.end())
    {
        std::unique_ptr<LLAssetRequest> owned(*found);
        mPendingUploads.erase(found);
        if (owned->mUpCallback)
        {
            try { owned->mUpCallback(asset_id, owned->mUserData, LL_ERR_ASSET_REQUEST_UNCERTAIN, LLExtStat::NONE); }
            catch (...) { /* callback may already have consumed userdata; no replay */ }
        }
    }
    return LLAdmission::admitted(asset_id);
}

LLAdmission LLViewerAssetStorage::tryStoreAssetData(const std::string& filename, const LLTransactionID& tid,
    LLAssetType::EType asset_type, const LLStoreAssetCallback& callback, void* user_data,
    bool temp_file, bool is_priority, bool user_waiting, F64Seconds timeout, size_t retainedBytes) try
{
    if (mShutDown || LLApp::isExiting()) return LLAdmission::refused(LLAdmission::Code::Closed);
    if (filename.empty() || !mUpstreamHost.isOk()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (mPendingUploads.size() >= LEGACY_UPLOAD_COUNT) return LLAdmission::refused(LLAdmission::Code::Busy);
    if (filename.capacity() > LEGACY_UPLOAD_BYTES - LEGACY_REQUEST_CHARGE ||
        retainedBytes > LEGACY_UPLOAD_BYTES - LEGACY_REQUEST_CHARGE - filename.capacity())
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    // Original file is preserved through refusal/uncertain send. Only a success
    // answer authorizes deletion of a source marked temporary.
    const auto closeInput = [](LLFILE* file) { fclose(file); };
    std::unique_ptr<LLFILE, decltype(closeInput)> input(LLFile::fopen(filename, "rb"), closeInput);
    if (!input) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (fseek(input.get(), 0, SEEK_END) != 0) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    const auto size = ftell(input.get());
    if (size <= 0 || size > (std::numeric_limits<S32>::max)() || fseek(input.get(), 0, SEEK_SET) != 0) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    const LLAssetID asset_id = tid.makeAssetID(gAgent.getSecureSessionID());
    LLUUID staging;
    staging.generate();
    LLFileSystem output(staging, asset_type, LLFileSystem::WRITE);
    U8 buffer[65536];
    size_t copied = 0, count = 0;
    while ((count = fread(buffer, 1, sizeof(buffer), input.get())) != 0)
    {
        if (!output.write(buffer, static_cast<S32>(count))) return LLAdmission::refused(LLAdmission::Code::Unavailable);
        copied += count;
    }
    if (ferror(input.get()) || copied != static_cast<size_t>(size) || !output.rename(asset_id, asset_type))
        return LLAdmission::refused(LLAdmission::Code::Unavailable);
    const LLStoreAssetCallback complete = [filename, temp_file, callback, user_data]
        (const LLUUID& id, void*, S32 status, LLExtStat ext)
    {
        if (status == LL_ERR_NOERR && temp_file) LLFile::remove(filename);
        if (callback) callback(id, user_data, status, ext);
    };
    return tryStoreAssetData(tid, asset_type, complete, nullptr, temp_file, is_priority, false,
        user_waiting, timeout, retainedBytes + filename.capacity());
}
catch (const std::bad_alloc&)
{
    return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
}

// ABI-compatible legacy entry points use the same native admission transaction.
void LLViewerAssetStorage::storeAssetData(const LLTransactionID& tid, LLAssetType::EType type,
    LLStoreAssetCallback callback, void* user_data, bool temp, bool priority, bool local,
    bool waiting, F64Seconds timeout)
{
    const auto admission = tryStoreAssetData(tid, type, callback, user_data, temp, priority, local, waiting, timeout);
    if (!admission.accepted() && callback)
        callback(tid.makeAssetID(gAgent.getSecureSessionID()), user_data, LL_ERR_ASSET_REQUEST_FAILED, LLExtStat::NONE);
}

void LLViewerAssetStorage::storeAssetData(const std::string& filename, const LLTransactionID& tid,
    LLAssetType::EType type, LLStoreAssetCallback callback, void* user_data, bool temp,
    bool priority, bool waiting, F64Seconds timeout)
{
    const auto admission = tryStoreAssetData(filename, tid, type, callback, user_data, temp, priority, waiting, timeout);
    if (!admission.accepted() && callback)
        callback(tid.makeAssetID(gAgent.getSecureSessionID()), user_data, LL_ERR_ASSET_REQUEST_FAILED, LLExtStat::NONE);
}

/**
 * @brief Allocate and queue an asset fetch request for the viewer
 *
 * This is a nearly-verbatim copy of the base class's implementation
 * with the following changes:
 *  -  Use a locally-derived request class
 *  -  Start timing for metrics when request is queued
 *
 * This is an unfortunate implementation choice but it's forced by
 * current conditions.  A refactoring that might clean up the layers
 * of responsibility or introduce factories or more virtualization
 * of methods would enable a more attractive solution.
 *
 * If LLAssetStorage::_queueDataRequest changes, this must change
 * as well.
 */

// virtual
void LLViewerAssetStorage::_queueDataRequest(
    const LLUUID& uuid,
    LLAssetType::EType atype,
    LLGetAssetCallback callback,
    void *user_data,
    bool duplicate,
    bool is_priority)
{
    mCountRequests++;
    queueRequestHttp(uuid, atype, callback, user_data, duplicate, is_priority);
}

void LLViewerAssetStorage::queueRequestHttp(
    const LLUUID& uuid, LLAssetType::EType atype, LLGetAssetCallback callback,
    void* user_data, bool duplicate, bool is_priority)
{
    LLAdmission admission = LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
    bool registered = false;
    try
    {
        auto req = std::make_unique<LLViewerAssetRequest>(uuid, atype, true);
        req->mDownCallback = callback;
        req->mUserData = user_data;
        req->mIsPriority = is_priority;
        admission = addPendingDownload(req.get());
        if (admission.accepted())
        {
            auto pending = req.release();
            registered = true;
            if (duplicate) return; // bounded observer, no duplicate GET
            // Reads already waiting go first: a new one never overtakes them.
            bool wait = !mDeferredReads.empty();
            if (!wait)
            {
                if (enqueueRead(uuid, atype, pending, admission)) return;
                wait = admission.code() == LLAdmission::Code::Busy; // anything else fails below
            }
            if (wait && mDeferredReads.size() < kMaxDeferredReads)
            {
                mDeferredReads.push_back(DeferredRead{uuid, atype});
                if (!mDeferredLogged)
                {
                    mDeferredLogged = true;
                    LL_INFOS("ViewerAsset") << "Asset reads past the pool's queue now wait their turn (up to "
                                            << kMaxDeferredReads << ")" << LL_ENDL;
                }
                return;
            }
            if (wait) admission = LLAdmission::refused(LLAdmission::Code::Busy);
        }
        else if (admission.code() == LLAdmission::Code::Busy && mDeferredReads.size() < kMaxDeferredReads)
        {
            // The pending index is full: the whole request waits, unregistered, and is asked again.
            DeferredRead read{uuid, atype, true, callback, user_data, is_priority};
            mDeferredReads.push_back(read);
            return;
        }
    }
    catch (const std::bad_alloc&) {}
    try { LL_WARNS("ViewerAsset") << "Asset read not admitted, local code=" << static_cast<int>(admission.code()) << LL_ENDL; }
    catch (const std::bad_alloc&) {}
    // Unlike writes, this legacy READ API already uses failure to release
    // loading markers/userdata. The model may issue the request again later.
    if (registered)
        removeAndCallbackPendingDownloads(uuid, atype, uuid, atype, LL_ERR_ASSET_REQUEST_FAILED, LLExtStat::NONE, 0);
    else if (callback)
        callback(uuid, atype, user_data, LL_ERR_ASSET_REQUEST_FAILED, LLExtStat::NONE);
}

bool LLViewerAssetStorage::enqueueRead(const LLUUID& uuid, LLAssetType::EType atype, LLViewerAssetRequest* pending,
    LLAdmission& admission)
{
    const U64 generation = mRequestGeneration;
    const auto construct = [&]() -> LLCoprocedureManager::CoProcedure_t
    {
        // No callback or userdata capture: their only owner is the
        // bounded source request/index, with the existing READ failure
        // cleanup when admission is refused.
        return [this, generation, uuid, atype, pending](auto&, const LLUUID&)
        {
            if (!isCurrentRequestOwner(this, generation)) return;
            const auto entry = mPendingDownloadIndex.find(PendingKey{uuid, atype});
            if (entry == mPendingDownloadIndex.end()) return;
            // A pool may start immediately or after a timeout. Never
            // dereference a request after enqueue returns, or start a
            // read whose bounded source request has already retired.
            for (auto it : entry->second)
            {
                if (*it != pending) continue;
                pending->mMetricsStartTime = LLViewerAssetStatsFF::get_timestamp();
                LLViewerAssetStatsFF::record_enqueue(atype, true, false);
                assetRequestCoro(uuid, atype);
                return;
            }
        };
    };
    admission = LLCoprocedureManager::instance().enqueueCoprocedure(
        VIEWER_ASSET_STORAGE_CORO_POOL, "AssetRead",
        LLCoprocedureManager::WorkClass::Read, sizeof(LLViewerAssetRequest), construct);
    return admission.accepted();
}

void LLViewerAssetStorage::drainDeferredReads()
{
    while (!mDeferredReads.empty())
    {
        const DeferredRead read = mDeferredReads.front();
        if (read.unregistered)
        {
            // Asked again from the top: it may now be a duplicate of a registered read.
            mDeferredReads.pop_front();
            const auto entry = mPendingDownloadIndex.find(PendingKey{read.uuid, read.atype});
            const bool duplicate = entry != mPendingDownloadIndex.end() && !entry->second.empty();
            const size_t before = mDeferredReads.size();
            queueRequestHttp(read.uuid, read.atype, read.callback, read.user_data, duplicate, read.is_priority);
            if (mDeferredReads.size() > before)
            {
                // Still full: put it back at the front and wait for the next pass.
                mDeferredReads.push_front(mDeferredReads.back());
                mDeferredReads.pop_back();
                return;
            }
            continue;
        }
        const auto entry = mPendingDownloadIndex.find(PendingKey{read.uuid, read.atype});
        if (entry == mPendingDownloadIndex.end() || entry->second.empty())
        {
            mDeferredReads.pop_front(); // timed out or cancelled while it waited
            continue;
        }
        LLAdmission admission = LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
        bool started = false;
        try { started = enqueueRead(read.uuid, read.atype, static_cast<LLViewerAssetRequest*>(*entry->second.front()), admission); } // (every download here is one)
        catch (const std::bad_alloc&) {}
        if (!started && admission.code() == LLAdmission::Code::Busy) return; // the pool is still full
        mDeferredReads.pop_front();
        if (!started)
        {
            try { LL_WARNS("ViewerAsset") << "Deferred asset read not admitted, local code=" << static_cast<int>(admission.code()) << LL_ENDL; }
            catch (const std::bad_alloc&) {}
            removeAndCallbackPendingDownloads(read.uuid, read.atype, read.uuid, read.atype, LL_ERR_ASSET_REQUEST_FAILED, LLExtStat::NONE, 0);
        }
    }
}

void LLViewerAssetStorage::checkForTimeouts()
{
    LLAssetStorage::checkForTimeouts();
    drainDeferredReads();
}


struct LLScopedIncrement
{
    LLScopedIncrement(S32& counter):
        mCounter(counter)
    {
        ++mCounter;
    }
    ~LLScopedIncrement()
    {
        --mCounter;
    }
    S32& mCounter;
};

void LLViewerAssetStorage::assetRequestCoro(
    const LLUUID uuid,
    LLAssetType::EType atype)
{
    const U64 generation = mRequestGeneration;
    LLScopedIncrement coro_count_boost(sAssetCoroCount); // static counter since corotine can outlive LLViewerAssetStorage

    S32 result_code = LL_ERR_NOERR;
    LLExtStat ext_status = LLExtStat::NONE;

    if (!isCurrentRequestOwner(this, generation))
    {
        LL_WARNS_ONCE("ViewerAsset") << "Asset request fails: asset storage no longer exists" << LL_ENDL;
        return;
    }

    mCountStarted++;

    if (!gAgent.getRegion())
    {
        LL_WARNS_ONCE("ViewerAsset") << "Asset request fails: no region set" << LL_ENDL;
        result_code = LL_ERR_ASSET_REQUEST_FAILED;
        ext_status = LLExtStat::NONE;
        removeAndCallbackPendingDownloads(uuid, atype, uuid, atype, result_code, ext_status, 0);
        return;
    }
    // Bounded, owner-fenced readiness wait. A raw callback/event wait could
    // strand every pool worker when its region/storage disappeared at logout.
    for (unsigned attempt = 0; attempt < 240 && gAgent.getRegion() &&
         !gAgent.getRegion()->capabilitiesReceived(); ++attempt)
    {
        llcoro::suspendUntilTimeout(.25f);
        if (LLApp::isExiting() || !isCurrentRequestOwner(this, generation)) return;
    }
    if (!gAgent.getRegion() || !gAgent.getRegion()->capabilitiesReceived())
    {
        removeAndCallbackPendingDownloads(uuid, atype, uuid, atype, LL_ERR_ASSET_REQUEST_FAILED, LLExtStat::NONE, 0);
        return;
    }
    mViewerAssetUrl = gAgent.getRegion()->getViewerAssetUrl();
    if (mViewerAssetUrl.empty())
    {
        LL_WARNS_ONCE("ViewerAsset") << "asset request fails: caps received but no viewer asset cap found" << LL_ENDL;
        result_code = LL_ERR_ASSET_REQUEST_FAILED;
        ext_status = LLExtStat::NONE;
        removeAndCallbackPendingDownloads(uuid, atype, uuid, atype, result_code, ext_status, 0);
        return;
    }
    std::string url = getAssetURL(mViewerAssetUrl, uuid,atype);
    LL_DEBUGS("ViewerAsset") << "Asset read host=" << LLSafeLog::host(url) << LL_ENDL;

    LLCore::HttpRequest::policy_t httpPolicy(LLAppCoreHttp::AP_TEXTURE);
    LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t
        httpAdapter(new LLCoreHttpUtil::HttpCoroutineAdapter("assetRequestCoro", httpPolicy));
    LLCore::HttpRequest::ptr_t httpRequest(new LLCore::HttpRequest);
    LLCore::HttpOptions::ptr_t httpOpts = LLCore::HttpOptions::ptr_t(new LLCore::HttpOptions);

    LLSD result = httpAdapter->getRawAndSuspend(httpRequest, url, httpOpts);

    if (LLApp::isExiting() || !isCurrentRequestOwner(this, generation))
    {
        // Bail out if result arrives after shutdown has been started.
        return;
    }

    mCountCompleted++;

    S32 bytes_fetched = 0;
    LLSD httpResults = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS];
    LLCore::HttpStatus status = LLCoreHttpUtil::HttpCoroutineAdapter::getStatusFromLLSD(httpResults);
    if (!status)
    {
        LL_DEBUGS("ViewerAsset") << "request failed, status " << status.toTerseString() << LL_ENDL;
        result_code = LL_ERR_ASSET_REQUEST_FAILED;
        ext_status = LLExtStat::NONE;
    }
    else if (!result.has(LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS_RAW))
    {
        LL_DEBUGS("ViewerAsset") << "request failed, no data returned!" << LL_ENDL;
        result_code = LL_ERR_ASSET_REQUEST_FAILED;
        ext_status = LLExtStat::NONE;
    }
    else if (!result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS_RAW].isBinary())
    {
        LL_DEBUGS("ViewerAsset") << "request failed, invalid data format!" << LL_ENDL;
        result_code = LL_ERR_ASSET_REQUEST_FAILED;
        ext_status = LLExtStat::NONE;
    }
    else
    {
        LL_DEBUGS("ViewerAsset") << "Asset read succeeded host=" << LLSafeLog::host(url) << LL_ENDL;

        const LLSD::Binary &raw = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS_RAW].asBinary();

        S32 size = static_cast<S32>(raw.size());
        if (size > 0)
        {
            mTotalBytesFetched += size;

            // This create-then-rename flow is modeled on
            // LLTransferTargetVFile, which is what was used in the UDP
            // case.
            LLUUID temp_id;
            temp_id.generate();
            LLFileSystem vf(temp_id, atype, LLFileSystem::WRITE);
            bytes_fetched = size;
            if (!vf.write(raw.data(),size))
            {
                // TODO asset-http: handle error
                LL_WARNS("ViewerAsset") << "Failure in vf.write()" << LL_ENDL;
                result_code = LL_ERR_ASSET_REQUEST_FAILED;
                ext_status = LLExtStat::CACHE_CORRUPT;
            }
            else if (!vf.rename(uuid, atype))
            {
                LL_WARNS("ViewerAsset") << "rename failed" << LL_ENDL;
                result_code = LL_ERR_ASSET_REQUEST_FAILED;
                ext_status = LLExtStat::CACHE_CORRUPT;
            }
            else
            {
                mCountSucceeded++;
            }
        }
        else
        {
            // TODO asset-http: handle invalid size case
            LL_WARNS("ViewerAsset") << "bad size" << LL_ENDL;
            result_code = LL_ERR_ASSET_REQUEST_FAILED;
            ext_status = LLExtStat::NONE;
        }
    }

    // Clean up pending downloads and trigger callbacks
    removeAndCallbackPendingDownloads(uuid, atype, uuid, atype, result_code, ext_status, bytes_fetched);
}

std::string LLViewerAssetStorage::getAssetURL(const std::string& cap_url, const LLUUID& uuid, LLAssetType::EType atype)
{
    std::string type_name = LLAssetType::lookup(atype);
    std::string url = cap_url + "/?" + type_name + "_id=" + uuid.asString();
    return url;
}

void LLViewerAssetStorage::logAssetStorageInfo()
{
    LLMemory::logMemoryInfo(true);
    LL_INFOS("AssetStorage") << "Active coros " << sAssetCoroCount << LL_ENDL;
    LL_INFOS("AssetStorage") << "mPendingDownloads size " << mPendingDownloads.size() << LL_ENDL;
    LL_INFOS("AssetStorage") << "mCountStarted " << mCountStarted << LL_ENDL;
    LL_INFOS("AssetStorage") << "mCountCompleted " << mCountCompleted << LL_ENDL;
    LL_INFOS("AssetStorage") << "mCountSucceeded " << mCountSucceeded << LL_ENDL;
    LL_INFOS("AssetStorage") << "mTotalBytesFetched " << mTotalBytesFetched << LL_ENDL;
}
