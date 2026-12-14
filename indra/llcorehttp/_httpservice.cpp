/**
 * @file _httpservice.cpp
 * @brief Internal definitions of the Http service thread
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

#include "_httpservice.h"

#include <boost/bind.hpp>
#include <boost/function.hpp>

#include "_httpoperation.h"
#include "_httpoprequest.h"
#include "_httpopsetget.h"
#include "_httprequestqueue.h"
#include "_httppolicy.h"
#include "_httplibcurl.h"
#include "_thread.h"
#include "_httpinternal.h"
#include "_httpwait.h"

#include "lltimer.h"
#include "llthread.h"
#include "llexception.h"
#include "llmemory.h"
#include "httpstats.h"
#include "llnetworkmetrics.h"
#include <atomic>

namespace
{

static const char * const LOG_CORE("CoreHttp");
std::atomic<unsigned long long> sAllocationFailures[unsigned(LLCore::HttpService::AllocationFailure::Count)]{};

void flushAllocationFailures()
{
    static const char* reasons[] = {"retry later", "derived fetch dropped", "write not sent",
        "write outcome uncertain", "terminal delivery retained"};
    for (unsigned index = 0; index != unsigned(LLCore::HttpService::AllocationFailure::Count); ++index)
    {
        const auto count = sAllocationFailures[index].exchange(0, std::memory_order_relaxed);
        if (!count) continue;
        try
        {
            LL_WARNS("CoreHttp") << "HTTP allocation recovery: " << reasons[index]
                                 << ", count=" << count << LL_ENDL;
        }
        catch (const std::bad_alloc&)
        {
            sAllocationFailures[index].fetch_add(count, std::memory_order_relaxed);
        }
    }
}

} // end anonymous namespace


namespace LLCore
{

void HttpService::noteAllocationFailure(AllocationFailure reason) noexcept
{
    // Emergency logging is a fixed counter only. Formatting, stack walks,
    // memory diagnostics and user warning dialogs are forbidden here.
    sAllocationFailures[unsigned(reason)].fetch_add(1, std::memory_order_relaxed);
}

const HttpService::OptionDescriptor HttpService::sOptionDesc[] =
{ //    isLong     isDynamic  isGlobal    isClass
    {   true,       true,       true,       true,       false   },      // PO_CONNECTION_LIMIT
    {   true,       true,       false,      true,       false   },      // PO_PER_HOST_CONNECTION_LIMIT
    {   false,      false,      true,       false,      false   },      // PO_CA_PATH
    {   false,      false,      true,       false,      false   },      // PO_CA_FILE
    {   false,      true,       true,       false,      false   },      // PO_HTTP_PROXY
    {   true,       true,       true,       false,      false   },      // PO_LLPROXY
    {   true,       true,       true,       false,      false   },      // PO_TRACE
    {   true,       true,       false,      true,       false   },      // PO_THROTTLE_RATE
    {   true,       true,       false,      true,       false   },      // PO_RAW_CONTENT
    {   true,       true,       false,      true,       false   },      // PO_BUSY_BACKOFF_MAX_MS (#485)
    {   false,      false,      true,       false,      true    }       // PO_SSL_VERIFY_CALLBACK
};
HttpService * HttpService::sInstance(NULL);
volatile HttpService::EState HttpService::sState(NOT_INITIALIZED);

HttpService::HttpService()
    : mRequestQueue(NULL),
      mExitRequested(0U),
      mThread(NULL),
      mPolicy(NULL),
      mTransport(NULL),
      mLastPolicy(0)
{}


HttpService::~HttpService()
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_NETWORK;
    mExitRequested = 1U;
    // term() is the only published-service deleter and has joined the worker.
    // Failed startup candidates have no thread. Never cancel/free a live owner.
    llassert_always(!mThread || !mThread->joinable());
    delete mTransport;
    mTransport = nullptr;
    if (mRequestQueue)
    {
        mRequestQueue->release();
        mRequestQueue = nullptr;
    }

    delete mPolicy;
    mPolicy = NULL;

    if (mThread)
    {
        mThread->release();
        mThread = NULL;
    }
}


HttpStatus HttpService::init(HttpRequestQueue * queue)
{
    if (sInstance || NOT_INITIALIZED != sState)
        return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SHUTTING_DOWN);
    for (unsigned attempt = 0; attempt != 3; ++attempt)
    {
        try
        {
            auto dispose = [](HttpService* service) { delete service; };
            std::unique_ptr<HttpService, decltype(dispose)> candidate(new HttpService(), dispose);
            queue->addRef();
            candidate->mRequestQueue = queue;
            candidate->mPolicy = new HttpPolicy(candidate.get());
            candidate->mTransport = new HttpLibcurl(candidate.get());
            candidate->mReservedStop = std::make_shared<HttpOpStop>();
            candidate->mReservedStop->getHandle();
            sInstance = candidate.release();
            sState = INITIALIZED;
            return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);
        }
        catch (const std::bad_alloc&)
        {
            // No singleton was published and the candidate returned its queue
            // reference. A failed default policy never becomes usable.
        }
    }
    return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
}

bool HttpService::term()
{
    if (sInstance)
    {
        sInstance->mExitRequested = 1U;
        sInstance->mRequestQueue->stopQueue();
        if (sInstance->mThread && sInstance->mThread->joinable() && !sInstance->mThread->timedJoin(1000))
        {
            // A bounded single quarantine: keep service, queue, transport and
            // gate together. No new service may start until a later successful join.
            return false;
        }
        delete sInstance;
        sInstance = nullptr;
    }
    sState = NOT_INITIALIZED;
    return true;
}


HttpRequest::policy_t HttpService::createPolicyClass()
{
    mLastPolicy = mPolicy->createPolicyClass();
    return mLastPolicy;
}


bool HttpService::isStopped()
{
    // What is really wanted here is something like:
    //
    //     HttpService * service = instanceOf();
    //     return STOPPED == sState && (! service || ! service->mThread || ! service->mThread->joinable());
    //
    // But boost::thread is not giving me a consistent story on joinability
    // of a thread after it returns.  Debug and non-debug builds are showing
    // different behavior on Linux/Etch so we do a weaker test that may
    // not be globally correct (i.e. thread *is* stopping, may not have
    // stopped but will very soon):

    return STOPPED == sState;
}


/// Threading:  callable by consumer thread *once*.
HttpStatus HttpService::startThread()
{
    if (mExitRequested || mRequestQueue->stopped())
        return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SHUTTING_DOWN);
    llassert_always(!mThread || STOPPED == sState);
    llassert_always(INITIALIZED == sState || STOPPED == sState);
    if (mThread)
    {
        mThread->release();
        mThread = nullptr;
    }
    for (unsigned attempt = 0; attempt != 3; ++attempt)
    {
        try
        {
            mPolicy->start();
            mTransport->start(mLastPolicy + 1);
            mExitRequested = 0U;
            // HttpThread begins running in its constructor, so publish RUNNING
            // before launch and restore INITIALIZED if launch fails.
            sState = RUNNING;
            mThread = new LLCoreInt::HttpThread(boost::bind(&HttpService::threadRun, this, _1));
            return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);
        }
        catch (const std::bad_alloc&)
        {
            sState = INITIALIZED;
            mTransport->shutdown();
        }
    }
    return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
}

/// Threading:  callable by worker thread.
void HttpService::stopRequested()
{
    mExitRequested = 1U;
    mRequestQueue->wakeAll();
}

std::shared_ptr<HttpOperation> HttpService::takeStopOperation()
{
    LLCoreInt::HttpScopedLock lock(mStopMutex);
    std::shared_ptr<HttpOperation> op;
    op.swap(mReservedStop);
    return op;
}

void HttpService::returnStopOperation(const std::shared_ptr<HttpOperation>& op)
{
    // Only used after refusal: release provisional terminal ownership before
    // another source can claim the emergency operation. No callback runs here.
    op->clearUnacceptedReplyPath();
    LLCoreInt::HttpScopedLock lock(mStopMutex);
    llassert_always(!mReservedStop);
    mReservedStop = op;
}


/// Try to find the given request handle on any of the request
/// queues and cancel the operation.
///
/// @return         True if the request was canceled.
///
/// Threading:  callable by worker thread.
bool HttpService::cancel(HttpHandle handle)
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_NETWORK;
    bool canceled(false);

    // Urgent cancellation may overtake an unstarted request or the one retained
    // across a handoff failure. Keep its owner while terminal publication runs.
    auto ingress = mIngressOp && mIngressOp->getHandle() == handle ? mIngressOp :
        mRequestQueue->removeOp(handle);
    if (ingress)
    {
        if (ingress->replyState() != HttpOperation::ReplyState::None) return false;
        ingress->cancel();
        return true;
    }

    // Check the policy component's queues first
    canceled = mPolicy->cancel(handle);

    if (! canceled)
    {
        // If that didn't work, check transport's.
        canceled = mTransport->cancel(handle);
    }

    return canceled;
}


/// Threading:  callable by worker thread.
void HttpService::shutdown()
{
    mRequestQueue->stopQueue();
    // Leave untouched ingress on its queue and use the same persistent current
    // slot for cancellation. Accepted operations always get a terminal result.
    auto finish = [](HttpOperation::ptr_t& op)
    {
        if (!op) return;
        if (op->replyState() == HttpOperation::ReplyState::None)
        {
            const auto canceled = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_OP_CANCELED);
            const auto request = std::dynamic_pointer_cast<HttpOpRequest>(op);
            auto& status = request ? request->mStatus : op->mStatus;
            const bool uncertain = status.mayHaveBeenSent();
            status = canceled;
            if (uncertain) status.markMayHaveBeenSent();
            op->publishReply();
        }
        else if (op->replyState() == HttpOperation::ReplyState::Pending)
            op->retryPendingReply();
        op.reset();
    };
    finish(mShutdownOp);
    finish(mControlOp);
    while (mIngressOp || (mIngressOp = mRequestQueue->fetchOp(false))) finish(mIngressOp);
    mTransport->shutdown();
    mPolicy->shutdown();
    flushAllocationFailures();
}


// Working thread loop-forever method.  Gives time to
// each of the request queue, policy layer and transport
// layer pieces and then either sleeps for a small time
// or waits for a request to come in.  Repeats until
// requested to stop.
void HttpService::threadRun(LLCoreInt::HttpThread * thread)
{
    LL_PROFILER_SET_THREAD_NAME("HttpService");

    boost::this_thread::disable_interruption di;

    LLThread::registerThreadID();

    LLNetworkMetrics::SummaryClock metricsClock;
    uint64_t ignoredElapsed = 0;
    metricsClock.due(LLNetworkMetrics::nowUsec(), ignoredElapsed);
    HttpTime recoveryAt = 0;
    unsigned pollFailures = 0;
    while (!mExitRequested)
    {
        LL_PROFILE_ZONE_SCOPED_CATEGORY_NETWORK;
        const auto generation = mRequestQueue->wakeGeneration();
        try
        {
            LLNetworkMetrics::serviceWake(); // service turns, separate from native poll returns
            const bool recovering = totalTime() < recoveryAt;
            // A new reserved stop bypasses retained data/control recovery debt.
            if (!recovering || (!mShutdownOp && mRequestQueue->hasWork(false,false,true)))
                processControlQueue();
            if (mExitRequested || mRequestQueue->stopped()) break;
            const bool transportReady = mTransport->resumePending();
            if (!recovering && transportReady) processRequestQueue(NORMAL); // never CV-block here
            if (mExitRequested) break;
            if (!recovering && !mIngressOp && !mTransport->hasPending()) mPolicy->processReadyQueue();
            // Active I/O continues even when a terminal notification is retained.
            mTransport->processTransport();
            for (unsigned classId = 0; classId <= mLastPolicy; ++classId)
                LLNetworkMetrics::inflight(classId,mTransport->getActiveCountInClass(classId));
            const uint64_t metricsNow = LLNetworkMetrics::nowUsec();
            uint64_t elapsedUsec = 0;
            if (metricsClock.due(metricsNow,elapsedUsec)) HTTPStats::dumpNetworkMetrics(elapsedUsec);
            flushAllocationFailures();

            const HttpTime now = totalTime();
            if (!recovering && (mIngressOp || mControlOp || mShutdownOp)) recoveryAt = now + HttpTime(10000);
            HttpTime delay = metricsNow >= metricsClock.previous ?
                HttpTime(60000000 - (std::min)(metricsNow-metricsClock.previous,uint64_t(60000000))) : HttpTime(60000000);
            const bool recoveryDue = now >= recoveryAt;
            const bool dataEligible = recoveryDue && !mIngressOp && !mTransport->hasPending();
            if (dataEligible) delay = (std::min)(delay,mPolicy->nextStartDelay());
            delay = (std::min)(delay,mTransport->pendingDelay());
            if (!recoveryDue) delay = (std::min)(delay,HttpTime(httpDelayUntil(now,recoveryAt)));
            if (mRequestQueue->hasWork(dataEligible,recoveryDue && !mControlOp,!mShutdownOp)) delay = 0;
            const long curlMs = mTransport->nativeTimeout();
            if (curlMs >= 0) delay = (std::min)(delay,HttpTime((std::min)(curlMs,1000L))*1000);
            if (mExitRequested || mRequestQueue->stopped()) break;
            int readyDescriptors = 0;
            const auto code = mTransport->wait(httpPollMilliseconds(delay),readyDescriptors);
            const auto wakeFailures = mRequestQueue->takeWakeFailures();
            LLNetworkMetrics::serviceWakeFailures(wakeFailures);
            if (code != CURLM_OK)
            {
                // Preserve accepted roots. Three failed native progress turns
                // stop admission and finish with original cancel/uncertainty rules.
                if (++pollFailures == 3)
                {
                    mRequestQueue->stopQueue();
                    LL_WARNS(LOG_CORE) << "HTTP native progress stopped; code=" << int(code) << LL_ENDL;
                    break;
                }
                mRequestQueue->waitForWake(10,generation);
            }
            else pollFailures = 0;
        }
        catch (const LLContinueError&)
        {
            LOG_UNHANDLED_EXCEPTION("");
            recoveryAt = totalTime() + HttpTime(10000);
            mRequestQueue->waitForWake(10,generation);
        }
        catch (const std::bad_alloc&)
        {
            noteAllocationFailure();
            recoveryAt = totalTime() + HttpTime(10000);
            mRequestQueue->waitForWake(10,generation);
        }
        catch (...)
        {
            CRASH_ON_UNHANDLED_EXCEPTION("");
        }
    }
    // Terminal storage may still be under allocation pressure. Keep the owner
    // alive; term() has a bounded join and refuses teardown until this finishes.
    for (;;)
    {
        try { shutdown(); break; }
        catch (const std::bad_alloc&) { noteAllocationFailure(AllocationFailure::Delivery); }
        mRequestQueue->waitForWake(10,mRequestQueue->wakeGeneration());
    }
    sState = STOPPED;
}


bool HttpService::processControlQueue()
{
    bool work = false;
    for (unsigned count = 0; count != 16; ++count)
    {
        if (!mShutdownOp) mShutdownOp = mRequestQueue->fetchControlOp(true);
        if (!mShutdownOp && !mControlOp) mControlOp = mRequestQueue->fetchControlOp();
        auto& op = mShutdownOp ? mShutdownOp : mControlOp;
        if (!op) return work;
        // Cancellation may need transport's sole terminal handoff slot. Hold
        // ordinary controls until it is free; the reserved stop still bypasses.
        if (!mShutdownOp && mTransport->hasPending()) return true;
        work = true;
        try
        {
            if (op->replyState() == HttpOperation::ReplyState::Pending) op->retryPendingReply();
            else if (op->replyState() == HttpOperation::ReplyState::None) op->stageFromRequest(this);
            if (op->replyState() == HttpOperation::ReplyState::Committed && !op->retryReplyWake()) return true;
            op.reset();
            if (mExitRequested) return true;
        }
        catch (const std::bad_alloc&)
        {
            noteAllocationFailure();
            if (op->replyState() == HttpOperation::ReplyState::None && ++op->mAllocationRetries == 3)
            {
                op->mStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
                op->publishReply();
            }
            return true;
        }
    }
    return work;
}

HttpService::ELoopSpeed HttpService::processRequestQueue(ELoopSpeed loop)
{
    for (unsigned count = 0; count != 64 && !mExitRequested; ++count)
    {
        if (!mIngressOp)
            mIngressOp = mRequestQueue->fetchOp(count == 0 && REQUEST_SLEEP == loop);
        if (!mIngressOp) return REQUEST_SLEEP;
        try
        {
            if (mIngressOp->replyState() == HttpOperation::ReplyState::Pending)
                mIngressOp->retryPendingReply();
            else if (mIngressOp->replyState() == HttpOperation::ReplyState::None)
            {
                long tracing = HTTP_TRACE_OFF;
                mPolicy->getGlobalOptions().get(HttpRequest::PO_TRACE, &tracing);
                mIngressOp->mTracing = mIngressOp->mAnonymous ? HTTP_TRACE_OFF :
                    (std::max)(mIngressOp->mTracing, int(tracing));
                mIngressOp->stageFromRequest(this);
            }
            if (mIngressOp->replyState() == HttpOperation::ReplyState::Committed &&
                !mIngressOp->retryReplyWake()) return NORMAL;
            mIngressOp.reset();
            mIngressFailures = 0;
        }
        catch (const std::bad_alloc&)
        {
            noteAllocationFailure();
            if (mIngressOp->replyState() == HttpOperation::ReplyState::None && ++mIngressFailures == 3)
            {
                const auto failure = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
                if (const auto request = std::dynamic_pointer_cast<HttpOpRequest>(mIngressOp))
                {
                    request->mStatus = failure;
                    noteAllocationFailure(request->mReqMethod == HttpOpRequest::HOR_GET ?
                        AllocationFailure::FetchDropped : AllocationFailure::WriteNotSent);
                }
                else mIngressOp->mStatus = failure;
                mIngressOp->publishReply();
            }
            // Current is a member and the suffix remains on the request queue.
            // Never sleep indefinitely with a retained terminal/wake operation.
            return NORMAL;
        }
    }
    return NORMAL;
}

HttpStatus HttpService::getPolicyOption(HttpRequest::EPolicyOption opt, HttpRequest::policy_t pclass,
                                        long * ret_value)
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_NETWORK;
    if (opt < HttpRequest::PO_CONNECTION_LIMIT                                          // option must be in range
        || opt >= HttpRequest::PO_LAST                                                  // ditto
        || (! sOptionDesc[opt].mIsLong)                                                 // datatype is long
        || (pclass != HttpRequest::GLOBAL_POLICY_ID && pclass > mLastPolicy)            // pclass in valid range
        || (pclass == HttpRequest::GLOBAL_POLICY_ID && ! sOptionDesc[opt].mIsGlobal)    // global setting permitted
        || (pclass != HttpRequest::GLOBAL_POLICY_ID && ! sOptionDesc[opt].mIsClass))    // class setting permitted
                                                                                        // can always get, no dynamic check
    {
        return HttpStatus(HttpStatus::LLCORE, LLCore::HE_INVALID_ARG);
    }

    HttpStatus status;
    if (pclass == HttpRequest::GLOBAL_POLICY_ID)
    {
        HttpPolicyGlobal & opts(mPolicy->getGlobalOptions());

        status = opts.get(opt, ret_value);
    }
    else
    {
        HttpPolicyClass & opts(mPolicy->getClassOptions(pclass));

        status = opts.get(opt, ret_value);
    }

    return status;
}


HttpStatus HttpService::getPolicyOption(HttpRequest::EPolicyOption opt, HttpRequest::policy_t pclass,
                                        std::string * ret_value)
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_NETWORK;
    HttpStatus status(HttpStatus::LLCORE, LLCore::HE_INVALID_ARG);

    if (opt < HttpRequest::PO_CONNECTION_LIMIT                                          // option must be in range
        || opt >= HttpRequest::PO_LAST                                                  // ditto
        || (sOptionDesc[opt].mIsLong)                                                   // datatype is string
        || (pclass != HttpRequest::GLOBAL_POLICY_ID && pclass > mLastPolicy)            // pclass in valid range
        || (pclass == HttpRequest::GLOBAL_POLICY_ID && ! sOptionDesc[opt].mIsGlobal)    // global setting permitted
        || (pclass != HttpRequest::GLOBAL_POLICY_ID && ! sOptionDesc[opt].mIsClass))    // class setting permitted
                                                                                        // can always get, no dynamic check
    {
        return status;
    }

    // Only global has string values
    if (pclass == HttpRequest::GLOBAL_POLICY_ID)
    {
        HttpPolicyGlobal & opts(mPolicy->getGlobalOptions());

        status = opts.get(opt, ret_value);
    }

    return status;
}

HttpStatus HttpService::getPolicyOption(HttpRequest::EPolicyOption opt, HttpRequest::policy_t pclass,
    HttpRequest::policyCallback_t * ret_value)
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_NETWORK;
    HttpStatus status(HttpStatus::LLCORE, LLCore::HE_INVALID_ARG);

    if (opt < HttpRequest::PO_CONNECTION_LIMIT                                          // option must be in range
        || opt >= HttpRequest::PO_LAST                                                  // ditto
        || (sOptionDesc[opt].mIsLong)                                                   // datatype is string
        || (pclass != HttpRequest::GLOBAL_POLICY_ID && pclass > mLastPolicy)            // pclass in valid range
        || (pclass == HttpRequest::GLOBAL_POLICY_ID && !sOptionDesc[opt].mIsGlobal) // global setting permitted
        || (pclass != HttpRequest::GLOBAL_POLICY_ID && !sOptionDesc[opt].mIsClass)) // class setting permitted
        // can always get, no dynamic check
    {
        return status;
    }

    // Only global has callback values
    if (pclass == HttpRequest::GLOBAL_POLICY_ID)
    {
        HttpPolicyGlobal & opts(mPolicy->getGlobalOptions());

        status = opts.get(opt, ret_value);
    }

    return status;
}



HttpStatus HttpService::setPolicyOption(HttpRequest::EPolicyOption opt, HttpRequest::policy_t pclass,
                                        long value, long * ret_value)
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_NETWORK;
    HttpStatus status(HttpStatus::LLCORE, LLCore::HE_INVALID_ARG);

    if (opt < HttpRequest::PO_CONNECTION_LIMIT                                          // option must be in range
        || opt >= HttpRequest::PO_LAST                                                  // ditto
        || (! sOptionDesc[opt].mIsLong)                                                 // datatype is long
        || (pclass != HttpRequest::GLOBAL_POLICY_ID && pclass > mLastPolicy)            // pclass in valid range
        || (pclass == HttpRequest::GLOBAL_POLICY_ID && ! sOptionDesc[opt].mIsGlobal)    // global setting permitted
        || (pclass != HttpRequest::GLOBAL_POLICY_ID && ! sOptionDesc[opt].mIsClass)     // class setting permitted
        || (RUNNING == sState && ! sOptionDesc[opt].mIsDynamic))                        // dynamic setting permitted
    {
        return status;
    }

    if (pclass == HttpRequest::GLOBAL_POLICY_ID)
    {
        HttpPolicyGlobal & opts(mPolicy->getGlobalOptions());

        status = opts.set(opt, value);
        if (status && ret_value)
        {
            status = opts.get(opt, ret_value);
        }
    }
    else
    {
        HttpPolicyClass & opts(mPolicy->getClassOptions(pclass));

        status = opts.set(opt, value);
        if (status)
        {
            mTransport->policyUpdated(pclass);
            if (ret_value)
            {
                status = opts.get(opt, ret_value);
            }
        }
    }

    return status;
}


HttpStatus HttpService::setPolicyOption(HttpRequest::EPolicyOption opt, HttpRequest::policy_t pclass,
                                        const std::string & value, std::string * ret_value)
{
    if (value.size() > HttpOpSetGet::MAX_OPTION_STRING_BYTES)
        return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_INVALID_ARG);

    LL_PROFILE_ZONE_SCOPED_CATEGORY_NETWORK;
    HttpStatus status(HttpStatus::LLCORE, LLCore::HE_INVALID_ARG);

    if (opt < HttpRequest::PO_CONNECTION_LIMIT                                          // option must be in range
        || opt >= HttpRequest::PO_LAST                                                  // ditto
        || (sOptionDesc[opt].mIsLong)                                                   // datatype is string
        || (pclass != HttpRequest::GLOBAL_POLICY_ID && pclass > mLastPolicy)            // pclass in valid range
        || (pclass == HttpRequest::GLOBAL_POLICY_ID && ! sOptionDesc[opt].mIsGlobal)    // global setting permitted
        || (pclass != HttpRequest::GLOBAL_POLICY_ID && ! sOptionDesc[opt].mIsClass)     // class setting permitted
        || (RUNNING == sState && ! sOptionDesc[opt].mIsDynamic))                        // dynamic setting permitted
    {
        return status;
    }

    // String values are always global (at this time).
    if (pclass == HttpRequest::GLOBAL_POLICY_ID)
    {
        HttpPolicyGlobal & opts(mPolicy->getGlobalOptions());

        status = opts.set(opt, value);
        if (status && ret_value)
        {
            status = opts.get(opt, ret_value);
        }
    }

    return status;
}

HttpStatus HttpService::setPolicyOption(HttpRequest::EPolicyOption opt, HttpRequest::policy_t pclass,
    HttpRequest::policyCallback_t value, HttpRequest::policyCallback_t * ret_value)
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_NETWORK;
    HttpStatus status(HttpStatus::LLCORE, LLCore::HE_INVALID_ARG);

    if (opt < HttpRequest::PO_CONNECTION_LIMIT                                          // option must be in range
        || opt >= HttpRequest::PO_LAST                                                  // ditto
        || (sOptionDesc[opt].mIsLong)                                                   // datatype is string
        || (pclass != HttpRequest::GLOBAL_POLICY_ID && pclass > mLastPolicy)            // pclass in valid range
        || (pclass == HttpRequest::GLOBAL_POLICY_ID && !sOptionDesc[opt].mIsGlobal) // global setting permitted
        || (pclass != HttpRequest::GLOBAL_POLICY_ID && !sOptionDesc[opt].mIsClass)      // class setting permitted
        || (RUNNING == sState && !sOptionDesc[opt].mIsDynamic))                     // dynamic setting permitted
    {
        return status;
    }

    // Callbacks values are always global (at this time).
    if (pclass == HttpRequest::GLOBAL_POLICY_ID)
    {
        HttpPolicyGlobal & opts(mPolicy->getGlobalOptions());

        status = opts.set(opt, value);
        if (status && ret_value)
        {
            status = opts.get(opt, ret_value);
        }
    }

    return status;
}


}  // end namespace LLCore
