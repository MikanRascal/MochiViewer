/**
 * @file httprequest.cpp
 * @brief Implementation of the HTTPRequest class
 *
 * $LicenseInfo:firstyear=2012&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2012-2013, Linden Research, Inc.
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

#include "httprequest.h"

#include "_httprequestqueue.h"
#include "_httpreplyqueue.h"
#include "_httpservice.h"
#include "_httppolicy.h"
#include "_httpoperation.h"
#include "_httpoprequest.h"
#include "_httpopcancel.h"
#include "_httpopsetget.h"

#include "lltimer.h"
#include "httpstats.h"

namespace
{

bool has_inited(false);

}

namespace LLCore
{

// ====================================
// HttpRequest Implementation
// ====================================


HttpRequest::HttpRequest()
    : mReplyQueue(),
      mRequestQueue(NULL)
{
    mRequestQueue = HttpRequestQueue::instanceOf();
    mReplyQueue.reset( new HttpReplyQueue() );
    mRequestQueue->addRef();

    HTTPStats::instance().recordHTTPRequest();
}


HttpRequest::~HttpRequest()
{
    if (mRequestQueue)
    {
        mRequestQueue->release();
        mRequestQueue = NULL;
    }

    if (mReplyQueue)
    {
        // #485: in-flight ops keep the reply queue alive past us; make sure they
        // can't call into our owner any more.
        mReplyQueue->close();
    }
    mPendingReply.reset();
    mReplyQueue.reset();
}


void HttpRequest::setReplyNotifier(std::function<void()> notifier)
{
    if (mReplyQueue)
    {
        mReplyQueue->setNotifier(std::move(notifier));
    }
}


// ====================================
// Policy Methods
// ====================================


HttpStatus HttpRequest::setPolicyClassRole(policy_t policy, HttpPolicyRole role)
{
    auto* service = HttpService::instanceOf();
    if (!service || service->getState() != HttpService::INITIALIZED)
        return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_OPT_NOT_DYNAMIC);
    return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE,
        service->getPolicy().setClassRole(policy, role) ? HE_SUCCESS : HE_INVALID_ARG);
}

HttpRequest::policy_t HttpRequest::createPolicyClass()
{
    if (HttpService::RUNNING == HttpService::instanceOf()->getState())
    {
        return 0;
    }
    return HttpService::instanceOf()->createPolicyClass();
}


HttpStatus HttpRequest::setStaticPolicyOption(EPolicyOption opt, policy_t pclass,
                                              long value, long * ret_value)
{
    if (HttpService::RUNNING == HttpService::instanceOf()->getState())
    {
        return HttpStatus(HttpStatus::LLCORE, HE_OPT_NOT_DYNAMIC);
    }
    return HttpService::instanceOf()->setPolicyOption(opt, pclass, value, ret_value);
}


HttpStatus HttpRequest::setStaticPolicyOption(EPolicyOption opt, policy_t pclass,
                                              const std::string & value, std::string * ret_value)
{
    if (HttpService::RUNNING == HttpService::instanceOf()->getState())
    {
        return HttpStatus(HttpStatus::LLCORE, HE_OPT_NOT_DYNAMIC);
    }
    return HttpService::instanceOf()->setPolicyOption(opt, pclass, value, ret_value);
}

HttpStatus HttpRequest::setStaticPolicyOption(EPolicyOption opt, policy_t pclass, policyCallback_t value, policyCallback_t * ret_value)
{
    if (HttpService::RUNNING == HttpService::instanceOf()->getState())
    {
        return HttpStatus(HttpStatus::LLCORE, HE_OPT_NOT_DYNAMIC);
    }

    return HttpService::instanceOf()->setPolicyOption(opt, pclass, value, ret_value);
}

HttpHandle HttpRequest::setPolicyOption(EPolicyOption opt, policy_t pclass,
                                        long value, HttpHandler::ptr_t handler)
try
{
    auto status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);

    HttpOpSetGet::ptr_t op(new HttpOpSetGet());
    if (! (status = op->setupSet(opt, pclass, value)))
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }
    op->setReplyPath(mReplyQueue, handler);
    if (! (status = mRequestQueue->addOp(op)))          // transfers refcount
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }

    mLastReqStatus = status;
    return op->getHandle();
}
catch (const HttpBudgetExhausted&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL);
    return LLCORE_HTTP_HANDLE_INVALID;
}
catch (const std::bad_alloc&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
    return LLCORE_HTTP_HANDLE_INVALID;
}


HttpHandle HttpRequest::setPolicyOption(EPolicyOption opt, policy_t pclass,
                                        const std::string & value, HttpHandler::ptr_t handler)
try
{
    auto status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);

    HttpOpSetGet::ptr_t op (new HttpOpSetGet());
    if (! (status = op->setupSet(opt, pclass, value)))
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }
    op->setReplyPath(mReplyQueue, handler);
    if (! (status = mRequestQueue->addOp(op)))          // transfers refcount
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }

    mLastReqStatus = status;
    return op->getHandle();
}
catch (const HttpBudgetExhausted&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL);
    return LLCORE_HTTP_HANDLE_INVALID;
}
catch (const std::bad_alloc&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
    return LLCORE_HTTP_HANDLE_INVALID;
}


// ====================================
// Request Methods
// ====================================


HttpStatus HttpRequest::getStatus() const
{
    return mLastReqStatus;
}


HttpHandle HttpRequest::requestGet(policy_t policy_id,
                                   const std::string & url,
                                   const HttpOptions::ptr_t & options,
                                   const HttpHeaders::ptr_t & headers,
                                   HttpHandler::ptr_t user_handler)
try
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_NETWORK;
    auto status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);

    HttpOpRequest::ptr_t op(new HttpOpRequest());
    if (! (status = op->setupGet(policy_id, url, options, headers)))
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }
    op->setReplyPath(mReplyQueue, user_handler);
    if (! (status = mRequestQueue->addOp(op)))          // transfers refcount
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }

    mLastReqStatus = status;
    return op->getHandle();
}
catch (const HttpBudgetExhausted&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL);
    return LLCORE_HTTP_HANDLE_INVALID;
}
catch (const std::bad_alloc&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
    return LLCORE_HTTP_HANDLE_INVALID;
}


HttpHandle HttpRequest::requestGetByteRange(policy_t policy_id,
                                            const std::string & url,
                                            size_t offset,
                                            size_t len,
                                            const HttpOptions::ptr_t & options,
                                            const HttpHeaders::ptr_t & headers,
                                            HttpHandler::ptr_t user_handler)
try
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_NETWORK;
    auto status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);

    HttpOpRequest::ptr_t op(new HttpOpRequest());
    if (! (status = op->setupGetByteRange(policy_id, url, offset, len, options, headers)))
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }
    op->setReplyPath(mReplyQueue, user_handler);
    if (! (status = mRequestQueue->addOp(op)))          // transfers refcount
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }

    mLastReqStatus = status;
    return op->getHandle();
}
catch (const HttpBudgetExhausted&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL);
    return LLCORE_HTTP_HANDLE_INVALID;
}
catch (const std::bad_alloc&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
    return LLCORE_HTTP_HANDLE_INVALID;
}


HttpHandle HttpRequest::requestPost(policy_t policy_id,
                                    const std::string & url,
                                    BufferArray * body,
                                    const HttpOptions::ptr_t & options,
                                    const HttpHeaders::ptr_t & headers,
                                    HttpHandler::ptr_t user_handler)
try
{
    auto status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);

    HttpOpRequest::ptr_t op(new HttpOpRequest());
    if (! (status = op->setupPost(policy_id, url, body, options, headers)))
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }
    op->setReplyPath(mReplyQueue, user_handler);
    if (! (status = mRequestQueue->addOp(op)))          // transfers refcount
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }

    mLastReqStatus = status;
    return op->getHandle();
}
catch (const HttpBudgetExhausted&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL);
    return LLCORE_HTTP_HANDLE_INVALID;
}
catch (const std::bad_alloc&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
    return LLCORE_HTTP_HANDLE_INVALID;
}


HttpHandle HttpRequest::requestPut(policy_t policy_id,
                                   const std::string & url,
                                   BufferArray * body,
                                   const HttpOptions::ptr_t & options,
                                   const HttpHeaders::ptr_t & headers,
                                   HttpHandler::ptr_t user_handler)
try
{
    auto status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);

    HttpOpRequest::ptr_t op (new HttpOpRequest());
    if (! (status = op->setupPut(policy_id, url, body, options, headers)))
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }
    op->setReplyPath(mReplyQueue, user_handler);
    if (! (status = mRequestQueue->addOp(op)))          // transfers refcount
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }

    mLastReqStatus = status;
    return op->getHandle();
}
catch (const HttpBudgetExhausted&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL);
    return LLCORE_HTTP_HANDLE_INVALID;
}
catch (const std::bad_alloc&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
    return LLCORE_HTTP_HANDLE_INVALID;
}

HttpHandle HttpRequest::requestDelete(policy_t policy_id,
    const std::string & url,
    const HttpOptions::ptr_t & options,
    const HttpHeaders::ptr_t & headers,
    HttpHandler::ptr_t user_handler)
try
{
    auto status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);

    HttpOpRequest::ptr_t op(new HttpOpRequest());
    if (!(status = op->setupDelete(policy_id, url, options, headers)))
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }
    op->setReplyPath(mReplyQueue, user_handler);
    if (!(status = mRequestQueue->addOp(op)))           // transfers refcount
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }

    mLastReqStatus = status;
    return op->getHandle();
}
catch (const HttpBudgetExhausted&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL);
    return LLCORE_HTTP_HANDLE_INVALID;
}
catch (const std::bad_alloc&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
    return LLCORE_HTTP_HANDLE_INVALID;
}

HttpHandle HttpRequest::requestPatch(policy_t policy_id,
    const std::string & url,
    BufferArray * body,
    const HttpOptions::ptr_t & options,
    const HttpHeaders::ptr_t & headers,
    HttpHandler::ptr_t user_handler)
try
{
    auto status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);

    HttpOpRequest::ptr_t op (new HttpOpRequest());
    if (!(status = op->setupPatch(policy_id, url, body, options, headers)))
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }
    op->setReplyPath(mReplyQueue, user_handler);
    if (!(status = mRequestQueue->addOp(op)))           // transfers refcount
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }

    mLastReqStatus = status;
    return op->getHandle();
}
catch (const HttpBudgetExhausted&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL);
    return LLCORE_HTTP_HANDLE_INVALID;
}
catch (const std::bad_alloc&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
    return LLCORE_HTTP_HANDLE_INVALID;
}

HttpHandle HttpRequest::requestCopy(policy_t policy_id,
    const std::string & url,
    const HttpOptions::ptr_t & options,
    const HttpHeaders::ptr_t & headers,
    HttpHandler::ptr_t user_handler)
try
{
    auto status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);

    HttpOpRequest::ptr_t op(new HttpOpRequest());
    if (!(status = op->setupCopy(policy_id, url, options, headers)))
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }
    op->setReplyPath(mReplyQueue, user_handler);
    if (!(status = mRequestQueue->addOp(op)))           // transfers refcount
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }

    mLastReqStatus = status;
    return op->getHandle();

}
catch (const HttpBudgetExhausted&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL);
    return LLCORE_HTTP_HANDLE_INVALID;
}
catch (const std::bad_alloc&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
    return LLCORE_HTTP_HANDLE_INVALID;
}

HttpHandle HttpRequest::requestMove(policy_t policy_id,
    const std::string & url,
    const HttpOptions::ptr_t & options,
    const HttpHeaders::ptr_t & headers,
    HttpHandler::ptr_t user_handler)
try
{
    auto status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);

    HttpOpRequest::ptr_t op (new HttpOpRequest());
    if (!(status = op->setupMove(policy_id, url, options, headers)))
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }
    op->setReplyPath(mReplyQueue, user_handler);
    if (!(status = mRequestQueue->addOp(op)))           // transfers refcount
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }

    mLastReqStatus = status;
    return op->getHandle();
}
catch (const HttpBudgetExhausted&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL);
    return LLCORE_HTTP_HANDLE_INVALID;
}
catch (const std::bad_alloc&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
    return LLCORE_HTTP_HANDLE_INVALID;
}


HttpHandle HttpRequest::requestNoOp(HttpHandler::ptr_t user_handler)
try
{
    auto status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);

    HttpOperation::ptr_t op (new HttpOpNull());
    op->setReplyPath(mReplyQueue, user_handler);
    if (! (status = mRequestQueue->addOp(op)))          // transfers refcount
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }

    mLastReqStatus = status;
    return op->getHandle();
}
catch (const HttpBudgetExhausted&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL);
    return LLCORE_HTTP_HANDLE_INVALID;
}
catch (const std::bad_alloc&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
    return LLCORE_HTTP_HANDLE_INVALID;
}


HttpStatus HttpRequest::update(long usecs)
{
    const HttpTime limit(usecs > 0 ? HttpTime(totalTime()) + HttpTime(usecs) : HttpTime(0));
    // A producer may keep publishing while handlers run. Bound each drain and
    // retain the current operation if response assembly cannot allocate.
    for (unsigned count = 0; count != 256; ++count)
    {
        if (usecs > 0 && totalTime() > limit) break;
        if (!mPendingReply) mPendingReply = mReplyQueue->fetchOp();
        if (!mPendingReply) break;
        try
        {
            mPendingReply->visitNotifier(this);
            mPendingReply.reset();
        }
        catch (const std::bad_alloc&)
        {
            HttpService::noteAllocationFailure(HttpService::AllocationFailure::Delivery);
            // Handler side effects cannot be rolled back. Only assembly which
            // failed before the handler started can be retried on a later pump.
            if (mPendingReply->callbackStarted()) mPendingReply.reset();
            mReplyQueue->rearmNotifier(bool(mPendingReply));
            return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
        }
        catch (...)
        {
            if (mPendingReply->callbackStarted()) mPendingReply.reset();
            mReplyQueue->rearmNotifier(bool(mPendingReply));
            throw;
        }
    }
    // Adapter lanes clear their coalesced token before calling update. Budget
    // exhaustion or retained assembly must rearm even with no later producer.
    // fetchOp released its queue lock before every handler and this rearm.
    mReplyQueue->rearmNotifier(bool(mPendingReply));
    return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);
}


// ====================================
// Request Management Methods
// ====================================

HttpHandle HttpRequest::requestCancel(HttpHandle request, HttpHandler::ptr_t user_handler)
try
{
    auto status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);

    HttpOperation::ptr_t op(new HttpOpCancel(request));
    op->setReplyPath(mReplyQueue, user_handler);
    if (! (status = mRequestQueue->addOp(op)))          // transfers refcount
    {
        mLastReqStatus = status;
        return LLCORE_HTTP_HANDLE_INVALID;
    }

    mLastReqStatus = status;
    return op->getHandle();
}
catch (const HttpBudgetExhausted&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL);
    return LLCORE_HTTP_HANDLE_INVALID;
}
catch (const std::bad_alloc&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
    return LLCORE_HTTP_HANDLE_INVALID;
}


// ====================================
// Utility Methods
// ====================================

HttpStatus HttpRequest::createService()
{
    if (has_inited) return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE,
        HttpRequestQueue::instanceOf()->stopped() ? HE_SHUTTING_DOWN : HE_SUCCESS);
    bool statsCreated = false;
    try
    {
        HttpRequestQueue::init();
        HTTPStats::createInstance();
        statsCreated = true;
        const HttpStatus status = HttpService::init(HttpRequestQueue::instanceOf());
        if (status)
        {
            has_inited = true;
            return status;
        }
    }
    catch (const std::bad_alloc&)
    {
        // Startup accepted no work. Roll back every completed construction step.
    }
    HttpService::term();
    if (statsCreated) HTTPStats::deleteSingleton();
    HttpRequestQueue::term();
    return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
}


HttpStatus HttpRequest::destroyService()
{
    if (has_inited)
    {
        if (!HttpService::term())
            return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SHUTTING_DOWN);
        HttpRequestQueue::term();
        HTTPStats::deleteSingleton();
        has_inited = false;
    }
    return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);
}


HttpStatus HttpRequest::startThread()
{
    if (!has_inited || !HttpService::instanceOf())
        return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SHUTTING_DOWN);
    return HttpService::instanceOf()->startThread();
}

HttpHandle HttpRequest::requestStopThread(HttpHandler::ptr_t user_handler)
{
    auto status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);
    HttpHandle handle(LLCORE_HTTP_HANDLE_INVALID);

    HttpOperation::ptr_t op = HttpService::instanceOf()->takeStopOperation();
    if (!op)
    {
        mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL);
        return handle;
    }
    op->setReplyPath(mReplyQueue, user_handler);
    if (! (status = mRequestQueue->addOp(op)))          // transfers refcount
    {
        HttpService::instanceOf()->returnStopOperation(op);
        mLastReqStatus = status;
        return handle;
    }

    mLastReqStatus = status;
    handle = op->getHandle();

    return handle;
}


HttpHandle HttpRequest::requestSpin(int mode)
try
{
    auto status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);
    HttpHandle handle(LLCORE_HTTP_HANDLE_INVALID);

    HttpOperation::ptr_t op(new HttpOpSpin(mode));
    op->setReplyPath(mReplyQueue, HttpHandler::ptr_t());
    if (! (status = mRequestQueue->addOp(op)))          // transfers refcount
    {
        mLastReqStatus = status;
        return handle;
    }

    mLastReqStatus = status;
    handle = op->getHandle();

    return handle;
}
catch (const HttpBudgetExhausted&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL);
    return LLCORE_HTTP_HANDLE_INVALID;
}
catch (const std::bad_alloc&)
{
    mLastReqStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
    return LLCORE_HTTP_HANDLE_INVALID;
}


}   // end namespace LLCore

