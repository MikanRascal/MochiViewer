/**
 * @file _httplibcurl.cpp
 * @brief Internal definitions of the Http libcurl thread
 *
 * $LicenseInfo:firstyear=2012&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2012-2014, Linden Research, Inc.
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

#include "_httplibcurl.h"

#include <atomic>
#include "llnetworkmetrics.h"

#include "httpheaders.h"
#include "bufferarray.h"
#include "_httpoprequest.h"
#include "_httppolicy.h"

#include "llhttpconstants.h"
#include "lltimer.h"
#include "httpassettrial.h"
#include "_httprequestqueue.h"
#include "_httpwait.h"

namespace
{

// Error testing and reporting for libcurl status codes
void check_curl_multi_code(CURLMcode code, int curl_setopt_option);

// This is a template because different 'option' values require different
// types for 'ARG'. Just pass them through unchanged (by value).
template <typename ARG>
void check_curl_multi_setopt(CURLM* handle, CURLMoption option, ARG argument)
{
    CURLMcode code = curl_multi_setopt(handle, option, argument);
    check_curl_multi_code(code, option);
}

static const char * const LOG_CORE("CoreHttp");

void assignPreservingSendEvidence(LLCore::HttpStatus& target, const LLCore::HttpStatus& status) noexcept
{
    const bool uncertain = target.mayHaveBeenSent();
    target = status;
    if (uncertain) target.markMayHaveBeenSent();
}

} // end anonymous namespace


namespace LLCore
{


HttpLibcurl::HttpLibcurl(HttpService * service)
    : mService(service),
      mHandleCache(),
      mPolicyCount(0),
      mMultiHandle(nullptr)
{}


HttpLibcurl::~HttpLibcurl()
{
    shutdown();

    mService = NULL;
}


void HttpLibcurl::shutdown()
{
    if (mPendingOp)
    {
        const auto pending = mPendingOp;
        if (mPending == Pending::Prepare)
            cancelRequest(pending);
        else if (pending->replyState() != HttpOperation::ReplyState::Committed)
            finishPending();
        // A committed queue entry owns the terminal result even if its owner
        // is shutting down and no longer accepts wake notifications.
        mPendingOp.reset();
        mPending = Pending::None;
    }
    while (!mActiveOps.empty())
    {
        const auto op = *mActiveOps.begin();
        cancelRequest(op);
        mPendingOp.reset();
        mPending = Pending::None;
    }
    if (mMultiHandle)
    {
        // This waits only for a short in-flight producer wake, never for poll.
        // The worker owns cleanup, so its own poll cannot overlap this point.
        mService->getRequestQueue().detachWake();
        curl_multi_cleanup(mMultiHandle);
        mMultiHandle = nullptr;
    }
    mActiveHandles.fill(0);
    mPolicyCount = 0;
    mPerformError = CURLM_OK;
}

void HttpLibcurl::start(int policy_count)
{
    llassert_always(policy_count > 0 && policy_count <= HTTP_POLICY_CLASS_LIMIT);
    llassert_always(!mMultiHandle);
    mMultiHandle = curl_multi_init();
    if (!mMultiHandle) throw std::bad_alloc();
    mPolicyCount = policy_count;
    mActiveHandles.fill(0);
    try
    {
        policyUpdated(0);
        if (!mService->getRequestQueue().attachWake(mMultiHandle, [](void* context) noexcept
            { return curl_multi_wakeup(static_cast<CURLM*>(context)) == CURLM_OK; }))
            throw std::bad_alloc();
    }
    catch (...)
    {
        mService->getRequestQueue().detachWake();
        curl_multi_cleanup(mMultiHandle); mMultiHandle = nullptr; mPolicyCount = 0;
        throw;
    }
}

// Give libcurl some cycles, invoke it's callbacks, process
// completed requests finalizing or issuing retries as needed.
//
// If active list goes empty *and* we didn't queue any
// requests for retry, we return a request for a hard
// sleep otherwise ask for a normal polling interval.
HttpService::ELoopSpeed HttpLibcurl::processTransport()
{
    const bool handoffReady = resumePending();
    if (!mMultiHandle) return HttpService::REQUEST_SLEEP;
    int running = 0;
    mPerformError = curl_multi_perform(mMultiHandle, &running);
    // Keep active native I/O moving during retained prepare/wake debt. Do not
    // consume another completion into the one occupied handoff slot.
    if (!handoffReady || mPerformError != CURLM_OK)
    { sampleConnections(); return HttpService::NORMAL; }
    int remaining = 0;
    while (auto* message = curl_multi_info_read(mMultiHandle, &remaining))
    {
        if (message->msg == CURLMSG_DONE)
        {
            completeRequest(mMultiHandle, message->easy_handle, message->data.result);
            if (mPendingOp) break;
        }
    }
    sampleConnections();
    return mActiveOps.empty() && !mPendingOp ? HttpService::REQUEST_SLEEP : HttpService::NORMAL;
}

void HttpLibcurl::sampleConnections() noexcept
{
    using namespace LLNetworkMetrics;
    mConnectionSamples.begin();
#if LIBCURL_VERSION_NUM >= 0x080200
    const auto* runtime = curl_version_info(CURLVERSION_NOW);
#endif
    for (const auto& op : mActiveOps)
    {
        if (!op->mCurlActive || !op->mCurlHandle) continue;
        auto* metrics = classMetrics(op->mReqPolicy);
        if (!metrics) continue;
        long version = 0;
        curl_off_t connection = -1;
        const bool protocolKnown = curl_easy_getinfo(op->mCurlHandle, CURLINFO_HTTP_VERSION, &version) == CURLE_OK && version != 0;
        bool idKnown = false;
#if LIBCURL_VERSION_NUM >= 0x080200
        if (runtime && runtime->version_num >= 0x080200)
            idKnown = curl_easy_getinfo(op->mCurlHandle, CURLINFO_CONN_ID, &connection) == CURLE_OK && connection >= 0;
#endif
        if (!protocolKnown) metrics->sampleProtocolUnknown.fetch_add(1, Relaxed);
        if (!idKnown) metrics->sampleConnectionIdUnknown.fetch_add(1, Relaxed);
        mConnectionSamples.observe(op->mReqPolicy, true, protocolKnown, version == CURL_HTTP_VERSION_2_0,
                                   idKnown, static_cast<int64_t>(connection));
    }
    mConnectionSamples.finish();
    registry().sampledLastConnectionIds.store(mConnectionSamples.connections, Relaxed);
    registry().sampleConnectionCapacityUnknown.fetch_add(mConnectionSamples.capacityUnknown, Relaxed);
    for (unsigned id = 0; id < mPolicyCount; ++id)
    {
        auto& metrics = registry().classes[id];
        metrics.sampledH2VersionHandles.store(mConnectionSamples.h2[id], Relaxed);
        metrics.sampledH2VersionPeakLifetime.store(mConnectionSamples.peak[id], Relaxed);
    }
}

HttpTime HttpLibcurl::pendingDelay() const
{
    if (!mPendingOp) return HTTP_NO_DEADLINE;
    return httpDelayUntil(totalTime(),mPending == Pending::Prepare ? mRetryPrepareAt : mRetryPendingAt);
}

long HttpLibcurl::nativeTimeout() const
{
    long milliseconds = -1;
    if (mMultiHandle) curl_multi_timeout(mMultiHandle,&milliseconds);
    return milliseconds;
}

CURLMcode HttpLibcurl::wait(unsigned milliseconds, int& readyDescriptors)
{
    readyDescriptors = 0;
    if (mPerformError != CURLM_OK) return mPerformError;
    if (!mMultiHandle) return CURLM_BAD_HANDLE;
    LLNetworkMetrics::servicePollBegin();
    const auto code = curl_multi_poll(mMultiHandle,nullptr,0,static_cast<int>(milliseconds),&readyDescriptors);
    LLNetworkMetrics::servicePollEnd(code != CURLM_OK,readyDescriptors == 0);
    return code;
}

bool HttpLibcurl::connectionObservation(HttpHandle handle, ConnectionObservation& result) const
{
    result = {};
    const auto op = HttpOpRequest::fromHandle<HttpOpRequest>(handle);
    if (!op || !op->mCurlActive || !op->mCurlHandle || mActiveOps.find(op) == mActiveOps.end()) return false;
    curl_easy_getinfo(op->mCurlHandle,CURLINFO_HTTP_VERSION,&result.protocol);
#if LIBCURL_VERSION_NUM >= 0x080200
    curl_easy_getinfo(op->mCurlHandle,CURLINFO_CONN_ID,&result.connection);
#endif
    return true;
}

// Caller has provided us with a ref count on op.
void HttpLibcurl::addOp(const HttpOpRequest::ptr_t &op)
{
    llassert_always(!mPendingOp);
    // Policy has popped its queue. Acquire persistent ownership before any
    // preparation, set insertion, status construction or curl registration.
    mPendingOp = op;
    mPending = Pending::Prepare;
    mRetryPrepareAt = 0;
    try
    {
        preparePending();
        // A terminal reply may be committed while its notifier still needs a
        // later attempt. Stop this policy drain before it pops another op.
        if (mPendingOp) throw std::bad_alloc();
    }
    catch (const std::bad_alloc&)
    {
        // Never turn a committed terminal/wake retry back into preparation or
        // replace its original status. Only an uncommitted prepare failed.
        if (mPending == Pending::Prepare) preparationFailed();
        // Stop this policy drain; its popped op is owned by mPendingOp.
        throw;
    }
}


void HttpLibcurl::preparePending()
{
    const auto op = mPendingOp;
    llassert_always(op && op->mReqPolicy < mPolicyCount);
    llassert_always(mMultiHandle);
    // Allocate active ownership BEFORE the handle becomes attached. The
    // persistent pending slot also covers failure of this set insertion.
    mActiveOps.insert(op);
    op->mCallbackAllocationFailed = false;
    const HttpStatus status = op->prepareRequest(mService);
    if (!status)
    {
        if (status.getType() == HttpStatus::LLCORE && status.getStatus() == HE_BAD_ALLOC)
            throw std::bad_alloc();
        assignPreservingSendEvidence(op->mStatus, status);
        retireCurl(op);
        mPending = Pending::Terminal;
        finishPending();
        return;
    }
    const CURLMcode code = curl_multi_add_handle(mMultiHandle, op->mCurlHandle);
    if (code != CURLM_OK)
    {
        if (code == CURLM_OUT_OF_MEMORY) throw std::bad_alloc();
        assignPreservingSendEvidence(op->mStatus, HttpStatus::fromCodeNoAlloc(HttpStatus::EXT_CURL_MULTI, code));
        retireCurl(op);
        mPending = Pending::Terminal;
        finishPending();
        return;
    }
    // These commits cannot allocate. No throwing work follows attachment.
    op->mCurlActive = true;
    ++mActiveHandles[op->mReqPolicy];
    mPendingOp.reset();
    mPending = Pending::None;
}


void HttpLibcurl::retireCurl(const opReqPtr_t& op)
{
    CURL* handle = op->mCurlHandle;
    op->mCurlHandle = nullptr;
    if (handle && mMultiHandle)
        curl_multi_remove_handle(mMultiHandle, handle);
    if (op->mCurlActive)
    {
        op->mCurlActive = false;
        --mActiveHandles[op->mReqPolicy];
    }
    mActiveOps.erase(op);
    if (handle) mHandleCache.freeHandle(handle);
}


void HttpLibcurl::preparationFailed()
{
    // A prepare failure is before curl perform. Clean partial easy/header state
    // before any possible preparation retry; prepareRequest resets pointers.
    retireCurl(mPendingOp);
    ++mPendingOp->mAllocationRetries;
    HttpService::noteAllocationFailure();
    if (mPendingOp->mReqMethod == HttpOpRequest::HOR_GET && mPendingOp->mAllocationRetries < 3)
    {
        mRetryPrepareAt = totalTime() + HttpTime(10000 * mPendingOp->mAllocationRetries);
        return;
    }
    // Writes get an explicit local unsent failure, never a silent drop/reissue.
    assignPreservingSendEvidence(mPendingOp->mStatus, HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC));
    HttpService::noteAllocationFailure(mPendingOp->mReqMethod == HttpOpRequest::HOR_GET ?
        HttpService::AllocationFailure::FetchDropped : HttpService::AllocationFailure::WriteNotSent);
    mPending = Pending::Terminal;
}


void HttpLibcurl::finishPending()
{
    const auto op = mPendingOp;
    if (mPending == Pending::Terminal)
    {
        // Header/scratch ownership is independent of response publication.
        curl_slist_free_all(op->mCurlHeaders);
        op->mCurlHeaders = nullptr;
        delete[] op->mCurlTemp;
        op->mCurlTemp = nullptr;
        op->mCurlTempLen = 0;
        LLNetworkMetrics::finalRetry(op->mReqMethod, op->mStatus.getType(), op->mStatus.getStatus(),
            op->mPolicyRetries);
        op->publishReply();
        mPending = Pending::Wake;
    }
    if (mPending == Pending::Wake && op->retryReplyWake())
    {
        mPendingOp.reset();
        mPending = Pending::None;
    }
}


bool HttpLibcurl::resumePending()
{
    if (!mPendingOp) return true;
    if (mPending != Pending::Prepare && totalTime() < mRetryPendingAt) return false;
    try
    {
        if (mPending == Pending::Prepare)
        {
            if (totalTime() < mRetryPrepareAt) return false;
            try { preparePending(); }
            catch (const std::bad_alloc&) { preparationFailed(); }
        }
        if (mPending == Pending::Terminal || mPending == Pending::Wake) finishPending();
    }
    catch (const std::bad_alloc&)
    {
        // The terminal operation and final status remain owned. Never restart
        // preparation or policy retry after terminal publication has begun.
    }
    if (mPendingOp && mPending != Pending::Prepare) mRetryPendingAt = totalTime() + HttpTime(10000);
    return !mPendingOp;
}


bool HttpLibcurl::retryDerivedAllocation(const opReqPtr_t& op)
{
    if (op->mReqMethod != HttpOpRequest::HOR_GET || ++op->mAllocationRetries >= 3 ||
        op->mPolicyRetries >= op->mPolicyRetryLimit) return false;
    // Only a re-derivable read may be sent again. Keep this logical operation
    // and its terminal reservation; no policy queue or new request is created.
    LLNetworkMetrics::retry(op->mReqPolicy, op->mReqMethod, op->mStatus.getType(), op->mStatus.getStatus());
    countRetry(op->mReqPolicy);
    ++op->mPolicyRetries;
    mRetryPrepareAt = totalTime() + HttpTime(10000 * op->mAllocationRetries);
    assignPreservingSendEvidence(op->mStatus, HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS));
    mPending = Pending::Prepare;
    HttpService::noteAllocationFailure();
    return true;
}


// Implements the transport part of any cancel operation.
// See if the handle is an active operation and if so,
// use the more complicated transport-based cancellation
// method to kill the request.
bool HttpLibcurl::cancel(HttpHandle handle)
{
    const auto op = HttpOpRequest::fromHandle<HttpOpRequest>(handle);
    if (mActiveOps.find(op) == mActiveOps.end()) return false;
    cancelRequest(op);
    return true;
}

namespace
{
    void count_transfer_bytes(int policy_class, CURL * handle);    // #529, defined below
}

// *NOTE:  cancelRequest logic parallels completeRequest logic.
// Keep them synchronized as necessary.  Caller is expected to
// remove the op from the active list and release the op *after*
// calling this method.  It must be called first to deliver the
// op to the reply queue with refcount intact.
void HttpLibcurl::cancelRequest(const HttpOpRequest::ptr_t &op)
{
    llassert_always(!mPendingOp || mPendingOp == op);
    mPendingOp = op;
    mPending = Pending::Terminal;
    const bool mayHaveSent = op->mCurlActive || op->mStatus.mayHaveBeenSent();
    count_transfer_bytes(op->mReqPolicy, op->mCurlHandle);
    retireCurl(op);
    assignPreservingSendEvidence(op->mStatus, HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_OP_CANCELED));
    if (mayHaveSent) op->mStatus.markMayHaveBeenSent();
    finishPending();
}


// *NOTE:  cancelRequest logic parallels completeRequest logic.
// Keep them synchronized as necessary.
namespace
{
    std::atomic<U64> sClassRequests[HTTP_POLICY_CLASS_LIMIT];
    std::atomic<U64> sClassConnects[HTTP_POLICY_CLASS_LIMIT];
    // #529 data usage: per-class transfer totals (lifetime, relaxed atomics).
    std::atomic<U64> sClassFailed[HTTP_POLICY_CLASS_LIMIT];
    std::atomic<U64> sClassRetries[HTTP_POLICY_CLASS_LIMIT];
    std::atomic<U64> sClassBytesIn[HTTP_POLICY_CLASS_LIMIT];    // body + headers received
    std::atomic<U64> sClassBytesOut[HTTP_POLICY_CLASS_LIMIT];   // request headers + body sent
    // #485 keep-alive health: sockets libcurl opened / closed per class (lifetime)
    std::atomic<U64> sClassSocketsOpened[HTTP_POLICY_CLASS_LIMIT];
    std::atomic<U64> sClassSocketsClosed[HTTP_POLICY_CLASS_LIMIT];

    // Bytes moved by the transfer that just ended (or is being cancelled) on 'handle'.
    // Must run before the handle is removed from the multi handle and recycled.
    void count_transfer_bytes(int policy_class, CURL * handle)
    {
        if (policy_class < 0 || policy_class >= HTTP_POLICY_CLASS_LIMIT || !handle)
        {
            return;
        }
        curl_off_t body_in(0), body_out(0);
        long header_in(0), header_out(0);
        U64 bytes_in(0), bytes_out(0);
        if (CURLE_OK == curl_easy_getinfo(handle, CURLINFO_SIZE_DOWNLOAD_T, &body_in) && body_in > 0)
            bytes_in += U64(body_in);
        if (CURLE_OK == curl_easy_getinfo(handle, CURLINFO_HEADER_SIZE, &header_in) && header_in > 0)
            bytes_in += U64(header_in);
        if (CURLE_OK == curl_easy_getinfo(handle, CURLINFO_SIZE_UPLOAD_T, &body_out) && body_out > 0)
            bytes_out += U64(body_out);
        if (CURLE_OK == curl_easy_getinfo(handle, CURLINFO_REQUEST_SIZE, &header_out) && header_out > 0)
            bytes_out += U64(header_out);
        sClassBytesIn[policy_class].fetch_add(bytes_in, std::memory_order_relaxed);
        sClassBytesOut[policy_class].fetch_add(bytes_out, std::memory_order_relaxed);
    }
}

// static
void HttpLibcurl::countRetry(int policy_class)
{
    if (policy_class >= 0 && policy_class < HTTP_POLICY_CLASS_LIMIT)
    {
        sClassRetries[policy_class].fetch_add(1, std::memory_order_relaxed);
    }
}

// static
void HttpLibcurl::countSocket(int policy_class, bool open)
{
    if (policy_class >= 0 && policy_class < HTTP_POLICY_CLASS_LIMIT)
    {
        (open ? sClassSocketsOpened : sClassSocketsClosed)[policy_class].fetch_add(1, std::memory_order_relaxed);
    }
}

void HttpRequest::getSocketStats(policy_t policy_id, U64& opened, U64& closed)
{
    opened = closed = 0;
    if (policy_id < HTTP_POLICY_CLASS_LIMIT)
    {
        // closed first: a socket is never closed before it is opened, so open - closed >= 0
        closed = sClassSocketsClosed[policy_id].load(std::memory_order_relaxed);
        opened = sClassSocketsOpened[policy_id].load(std::memory_order_relaxed);
    }
}

void HttpRequest::getTransferStats(policy_t policy_id, TransferStats& stats)
{
    stats = TransferStats();
    if (policy_id < HTTP_POLICY_CLASS_LIMIT)
    {
        stats.mRequests = sClassRequests[policy_id].load(std::memory_order_relaxed);
        stats.mFailed = sClassFailed[policy_id].load(std::memory_order_relaxed);
        stats.mRetries = sClassRetries[policy_id].load(std::memory_order_relaxed);
        stats.mBytesIn = sClassBytesIn[policy_id].load(std::memory_order_relaxed);
        stats.mBytesOut = sClassBytesOut[policy_id].load(std::memory_order_relaxed);
    }
}

void HttpRequest::getConnectionStats(policy_t policy_id, U64& requests, U64& new_connections)
{
    requests = new_connections = 0;
    if (policy_id < HTTP_POLICY_CLASS_LIMIT)
    {
        requests = sClassRequests[policy_id].load(std::memory_order_relaxed);
        new_connections = sClassConnects[policy_id].load(std::memory_order_relaxed);
    }
}

bool HttpLibcurl::completeRequest(CURLM * multi_handle, CURL * handle, CURLcode status)
{
    HttpHandle ophandle = nullptr;
    if (curl_easy_getinfo(handle, CURLINFO_PRIVATE, &ophandle) != CURLE_OK) return false;
    const auto op = HttpOpRequest::fromHandle<HttpOpRequest>(ophandle);
    if (!op || handle != op->mCurlHandle || !op->mCurlActive ||
        mActiveOps.find(op) == mActiveOps.end()) return false;
    llassert_always(!mPendingOp && multi_handle == mMultiHandle);
    mPendingOp = op;
    mPending = Pending::Terminal;
    // Capture scalar retry evidence while curl still owns the completed result.
    op->recordRequestResult(handle, status);
    // Preserve ownership before copying any curl result or constructing replies.
    if (op->mCallbackAllocationFailed)
    {
        assignPreservingSendEvidence(op->mStatus,
            HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC));
        op->mStatus.markMayHaveBeenSent();
    }
    if (op->mReqPolicy < HTTP_POLICY_CLASS_LIMIT)
    {
        long connections = 0;
        const auto connectsCode = curl_easy_getinfo(handle, CURLINFO_NUM_CONNECTS, &connections);
        auto* metrics = LLNetworkMetrics::classMetrics(op->mReqPolicy);
        if (connectsCode == CURLE_OK && connections > 0)
            sClassConnects[op->mReqPolicy].fetch_add(U64(connections), std::memory_order_relaxed);
        if (metrics)
        {
            using namespace LLNetworkMetrics;
            if (connectsCode != CURLE_OK || connections < 0) metrics->nativeConnectInfoUnknown.fetch_add(1, Relaxed);
            if (status != CURLE_OK) metrics->nativeTransferErrors.fetch_add(1, Relaxed);
            long version = 0;
            const auto code = curl_easy_getinfo(handle, CURLINFO_HTTP_VERSION, &version);
            if (code != CURLE_OK || version == 0) metrics->nativeProtocolUnknown.fetch_add(1, Relaxed);
            else if (version == CURL_HTTP_VERSION_2_0)
            {
                metrics->nativeH2VersionFinals.fetch_add(1, Relaxed);
                if (status == CURLE_OK) metrics->nativeH2SuccessfulFinalHops.fetch_add(1, Relaxed);
            }
            else if ((version == CURL_HTTP_VERSION_1_0 || version == CURL_HTTP_VERSION_1_1) && status == CURLE_OK)
                metrics->nativeH1SuccessfulFinalHops.fetch_add(1, Relaxed);
        }
        sClassRequests[op->mReqPolicy].fetch_add(1, std::memory_order_relaxed);
        count_transfer_bytes(op->mReqPolicy, handle);
    }
    try
    {
        if (op->mStatus.getType() == HttpStatus::LLCORE && op->mStatus.getStatus() == HE_BAD_ALLOC)
        {
            if (op->mReqPolicy < HTTP_POLICY_CLASS_LIMIT)
                sClassFailed[op->mReqPolicy].fetch_add(1, std::memory_order_relaxed);
            op->mStatus.markMayHaveBeenSent();
            retireCurl(op);
            if (retryDerivedAllocation(op)) return false;
            HttpService::noteAllocationFailure(op->mReqMethod == HttpOpRequest::HOR_GET ?
                HttpService::AllocationFailure::FetchDropped : HttpService::AllocationFailure::WriteUncertain);
            finishPending();
            return false;
        }
        if (op->mStatus)
            assignPreservingSendEvidence(op->mStatus, HttpStatus::fromCodeNoAlloc(HttpStatus::EXT_CURL_EASY, status));
        if (op->mStatus)
        {
            long responseCode = 0;
            if (curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &responseCode) == CURLE_OK &&
                responseCode >= 100 && responseCode <= 999)
            {
                assignPreservingSendEvidence(op->mStatus, HttpStatus::fromCodeNoAlloc(responseCode,
                    responseCode >= 200 && responseCode <= 299 ? HE_SUCCESS : HE_REPLY_ERROR));
                char* contentType = nullptr;
                if (curl_easy_getinfo(handle, CURLINFO_CONTENT_TYPE, &contentType) == CURLE_OK && contentType)
                {
                    size_t length = 0;
                    while (length < HttpOpRequest::MAX_CONTENT_TYPE_BYTES && contentType[length]) ++length;
                    if (length == HttpOpRequest::MAX_CONTENT_TYPE_BYTES)
                    {
                        op->mCallbackCapacityFailed = true;
                        op->mStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_RESPONSE_LIMIT);
                        op->mStatus.markMayHaveBeenSent();
                    }
                    else
                    {
                        std::string replacement(contentType, length);
                        op->mReplyConType.swap(replacement);
                    }
                }
            }
            else
                assignPreservingSendEvidence(op->mStatus, HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_INVALID_HTTP_STATUS));
        }
        if (!op->mStatus && op->mReqPolicy < HTTP_POLICY_CLASS_LIMIT)
            sClassFailed[op->mReqPolicy].fetch_add(1, std::memory_order_relaxed);
        retireCurl(op);
        const bool retryQueued = mService->getPolicy().stageAfterCompletion(op);
        if (retryQueued)
        {
            mPendingOp.reset(); // policy now owns a committed retry
            mPending = Pending::None;
        }
        else
        {
            mPending = Pending::Wake;
            finishPending();
        }
        return retryQueued;
    }
    catch (const std::bad_alloc&)
    {
        retireCurl(op);
        // An uncertain write only publishes a terminal result. A re-derivable
        // GET may prepare again within its independent three-attempt budget.
        if (op->replyState() == HttpOperation::ReplyState::None)
        {
            assignPreservingSendEvidence(op->mStatus, HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC));
            op->mStatus.markMayHaveBeenSent();
            if (retryDerivedAllocation(op)) return false;
            HttpService::noteAllocationFailure(op->mReqMethod == HttpOpRequest::HOR_GET ?
                HttpService::AllocationFailure::FetchDropped : HttpService::AllocationFailure::WriteUncertain);
        }
        mPending = op->replyState() == HttpOperation::ReplyState::Committed ? Pending::Wake : Pending::Terminal;
        return false;
    }
}

int HttpLibcurl::getActiveCount() const
{
    return static_cast<int>(mActiveOps.size());
}


int HttpLibcurl::getActiveCountInClass(unsigned int policy_class) const
{
    llassert_always(policy_class < mPolicyCount);

    return mActiveHandles[policy_class];
}

void HttpLibcurl::policyUpdated(unsigned int policy_class)
{
    if (policy_class >= mPolicyCount || !mMultiHandle) return;
    long capacity = 0;
    for (unsigned id = 0; id < mPolicyCount; ++id)
    {
        const auto limit = mService->getPolicy().getClassOptions(id).mConnectionLimit;
        if (auto* metrics = LLNetworkMetrics::classMetrics(id))
            metrics->policyInFlightLimit.store(limit, LLNetworkMetrics::Relaxed);
        // Preserve room for other classes during a dynamic limit reduction:
        // existing in-flight work keeps its old capacity until it retires.
        capacity += (std::max)(limit,static_cast<long>(mActiveHandles[id]));
    }
    check_curl_multi_setopt(mMultiHandle,CURLMOPT_PIPELINING,
                           long(AssetTrial::enabled() ? CURLPIPE_MULTIPLEX : CURLPIPE_NOTHING));
    // This is shared with CAPS/long polls/AIS: NEVER an asset-only 2/4 cap.
    check_curl_multi_setopt(mMultiHandle,CURLMOPT_MAX_HOST_CONNECTIONS,0L);
    check_curl_multi_setopt(mMultiHandle,CURLMOPT_MAX_TOTAL_CONNECTIONS,capacity);
    check_curl_multi_setopt(mMultiHandle,CURLMOPT_MAXCONNECTS,capacity);
}

// ---------------------------------------
// HttpLibcurl::HandleCache
// ---------------------------------------

HttpLibcurl::HandleCache::HandleCache()
    : mHandleTemplate(NULL)
{
    mCache.reserve(50);
}


HttpLibcurl::HandleCache::~HandleCache()
{
    if (mHandleTemplate)
    {
        curl_easy_cleanup(mHandleTemplate);
        mHandleTemplate = NULL;
    }

    for (handle_cache_t::iterator it(mCache.begin()); mCache.end() != it; ++it)
    {
        curl_easy_cleanup(*it);
    }
    mCache.clear();
}


CURL * HttpLibcurl::HandleCache::getHandle()
{
    CURL * ret(NULL);

    if (! mCache.empty())
    {
        // Fastest path to handle
        ret = mCache.back();
        mCache.pop_back();
    }
    else if (mHandleTemplate)
    {
        // Still fast path
        ret = curl_easy_duphandle(mHandleTemplate);
    }
    else
    {
        // When all else fails
        ret = curl_easy_init();
    }

    return ret;
}


void HttpLibcurl::HandleCache::freeHandle(CURL * handle)
{
    if (! handle)
    {
        return;
    }

    curl_easy_reset(handle);
    if (! mHandleTemplate)
    {
        // Save the first freed handle as a template.
        mHandleTemplate = handle;
    }
    else
    {
        // Otherwise add it to the cache
        if (mCache.size() == mCache.capacity())
            curl_easy_cleanup(handle);
        else
            mCache.push_back(handle);
    }
}


// ---------------------------------------
// Free functions
// ---------------------------------------


struct curl_slist * append_headers_to_slist(const HttpHeaders::ptr_t &headers, struct curl_slist * slist)
{
    const HttpHeaders::const_iterator end(headers->end());
    for (HttpHeaders::const_iterator it(headers->begin()); end != it; ++it)
    {
        static const char sep[] = ": ";
        std::string header;
        header.reserve((*it).first.size() + (*it).second.size() + sizeof(sep));
        header.append((*it).first);
        header.append(sep);
        header.append((*it).second);

        slist = curl_slist_append(slist, header.c_str());
    }
    return slist;
}


}  // end namespace LLCore


namespace
{

void check_curl_multi_code(CURLMcode code, int curl_setopt_option)
{
    if (CURLM_OK != code)
    {
        LL_WARNS(LOG_CORE) << "libcurl multi error detected:  " << curl_multi_strerror(code)
                           << ", curl_multi_setopt option:  " << curl_setopt_option
                           << LL_ENDL;
    }
}


}  // end anonymous namespace
