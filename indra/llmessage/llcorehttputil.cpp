/**
 * @file llcorehttputil.cpp
 * @date 2014-08-25
 * @brief Implementation of adapter and utility classes expanding the llcorehttp interfaces.
 *
 * $LicenseInfo:firstyear=2014&license=viewerlgpl$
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

#include "linden_common.h"

#include <sstream>
#include <algorithm>
#include <iterator>
#include "llcorehttputil.h"
#include "llsafeurldisplay.h"
#include "_httpservice.h"
#include "llhttpconstants.h"
#include "llsd.h"
#include "llsdjson.h"
#include "llsdserialize.h"
#include "boost/json.hpp" // Boost.Json
#include "llfilesystem.h"

#include "message.h" // for getting the port
#include "workqueue.h"  // #377
#include <atomic>
#include <memory>
#include <array>
#include <chrono>
#include <mutex>
#include "lltransportmainwake.h"
#include "llthread.h"


using namespace LLCore;

namespace LLCoreHttpUtil
{

const F32 HTTP_REQUEST_EXPIRY_SECS = 60.0f;

namespace
{
    const std::string   HTTP_LOGBODY_KEY("HTTPLogBodyOnError");

    BoolSettingQuery_t  mBoolSettingGet;
    BoolSettingUpdate_t mBoolSettingPut;

    inline bool getBoolSetting(const std::string &keyname)
    {
        if (!mBoolSettingGet || mBoolSettingGet.empty())
            return(false);
        return mBoolSettingGet(HTTP_LOGBODY_KEY);
    }

}

void setPropertyMethods(BoolSettingQuery_t queryfn, BoolSettingUpdate_t updatefn)
{
    mBoolSettingGet = queryfn;
    mBoolSettingPut = updatefn;

    if (mBoolSettingPut && !mBoolSettingPut.empty())
    {
        mBoolSettingPut(HTTP_LOGBODY_KEY, false, "Log the entire HTTP body in the case of an HTTP error.");
    }
}


void logMessageSuccess(std::string logAuth, std::string url, std::string /*message*/)
{
    LL_INFOS() << LLSafeLog::capabilityName(logAuth) << " Success (message omitted) for host " << LLSafeLog::host(url) << LL_ENDL;
}

void logMessageFail(std::string logAuth, std::string url, std::string /*message*/)
{
    LL_INFOS("CoreHTTP") << LLSafeLog::capabilityName(logAuth) << " Possible failure (message omitted) for host " << LLSafeLog::host(url) << LL_ENDL;
}

// BEGIN HTTP COMPLETION LANE -- compiled verbatim by the standalone CPU fixture.
class HttpCompletionLane;
class HttpCompletionWork : public std::enable_shared_from_this<HttpCompletionWork>
{
public:
    using Clock = std::chrono::steady_clock;
    virtual ~HttpCompletionWork() = default;
    virtual void service() = 0; // main only, outside both queue locks
    void post(bool signal = true) noexcept;
    void retire() noexcept;
    Clock::time_point mDue{}; // main only
    std::shared_ptr<LLTransportMainWake> mWake;
private:
    friend class HttpCompletionLane;
    std::weak_ptr<HttpCompletionLane> mLane;
    bool mActive = false; // lane mutex
    bool mQueued = false; // lane mutex
};

class HttpCompletionLane : public std::enable_shared_from_this<HttpCompletionLane>
{
public:
    // Admission reserves both a request token and a result token. A reply never
    // needs an allocation or a new slot. Retired queued tokens retain their slot
    // until consumed; a delayed parser likewise retains its admission slot.
    static constexpr size_t CAPACITY = 512;
    bool admit(const std::shared_ptr<HttpCompletionWork>& work)
    {
        std::lock_guard<std::mutex> lock(mMutex);
        for (auto& slot : mSlots)
        {
            if (slot.expired())
            {
                work->mLane = shared_from_this();
                work->mActive = true;
                slot = work;
                return true;
            }
        }
        return false;
    }

    void post(const std::shared_ptr<HttpCompletionWork>& work, bool signal) noexcept
    {
        bool published = false;
        {
            std::lock_guard<std::mutex> lock(mMutex);
            if (work->mActive && !work->mQueued)
            {
                // One token per admitted work: mCount < CAPACITY by construction.
                mQueue[(mHead + mCount) % CAPACITY] = work;
                ++mCount;
                work->mQueued = true;
                published = true;
            }
        }
        if (published && signal && work->mWake) work->mWake->signal();
    }

    void retire(HttpCompletionWork& work) noexcept
    {
        std::lock_guard<std::mutex> lock(mMutex);
        work.mActive = false;
    }

    void service(long usecs)
    {
        if (mServicing || usecs <= 0) return;
        mServicing = true;
        struct Reset { bool& flag; ~Reset() { flag = false; } } reset{mServicing};
        const auto deadline = HttpCompletionWork::Clock::now() + std::chrono::microseconds((std::min)(usecs, 2000L));
        // Time limits are soft within one handler; count limits are absolute.
        for (size_t done = 0; done != 64 && HttpCompletionWork::Clock::now() < deadline; ++done)
        {
            std::shared_ptr<HttpCompletionWork> work;
            bool active = false;
            {
                std::lock_guard<std::mutex> lock(mMutex);
                if (!mCount) break;
                work = std::move(mQueue[mHead]);
                mHead = (mHead + 1) % CAPACITY;
                --mCount;
                // Clear BEFORE servicing: a notifier during update must requeue.
                work->mQueued = false;
                active = work->mActive;
            }
            if (!active) continue;
            if (HttpCompletionWork::Clock::now() < work->mDue)
            {
                work->post(false);
                continue;
            }
            work->service();
        }
    }
private:
    std::mutex mMutex;
    std::array<std::weak_ptr<HttpCompletionWork>, CAPACITY> mSlots;
    std::array<std::shared_ptr<HttpCompletionWork>, CAPACITY> mQueue;
    size_t mHead = 0;
    size_t mCount = 0;
    bool mServicing = false; // main only
};

void HttpCompletionWork::post(bool signal) noexcept
{
    if (const auto lane = mLane.lock()) lane->post(shared_from_this(), signal);
}
void HttpCompletionWork::retire() noexcept
{
    if (const auto lane = mLane.lock()) lane->retire(*this);
}
// END HTTP COMPLETION LANE

namespace
{
    std::shared_ptr<HttpCompletionLane> sCompletionLane; // main-thread access only
    struct HttpRequestCompletion : HttpCompletionWork
    {
        std::weak_ptr<LLCore::HttpRequest> mRequest;
        size_t mUsers = 0; // main only
        // Response arrival order for this HttpRequest, including async parsing.
        std::array<std::weak_ptr<HttpCoroutineCompletion>, HttpCompletionLane::CAPACITY> mResults;
        size_t mResultHead = 0;
        size_t mResultCount = 0;
        void completed(const std::shared_ptr<HttpCoroutineCompletion>& result);
        void advance();
        bool isHead(const HttpCoroutineCompletion* result);
        void service() override
        {
            if (const auto request = mRequest.lock()) request->update(0L);
        }
    };
    std::array<std::weak_ptr<HttpRequestCompletion>, HttpCompletionLane::CAPACITY> sCompletionRequests;
}

// Each accepted operation owns one result slot until its coroutine unwinds.
// The General worker only writes parsed fields under mParseMutex, then publishes
// a token. All response references, handler calls and pump access stay on main.
struct HttpCoroutineCompletion : HttpCompletionWork
{
    std::weak_ptr<HttpCoroHandler> mHandler;
    std::weak_ptr<HttpRequestCompletion> mRegistration;
    boost::intrusive_ptr<LLCore::HttpResponse> mResponse;
    std::mutex mParseMutex;
    std::unique_ptr<LLSD> mParsed;
    bool mParseDone = false;
    bool mParseOK = false;
    bool mParseFailedAllocation = false;
    bool mParsing = false; // main only
    bool mDelivered = false; // main only
    bool mAbandoned = false; // main only
    unsigned mFailures = 0; // main only
    LLSD mAllocationError; // reserved before submission; never implies unsent
    LLCoros::Promise<LLSD> mPromise;
    LLCoros::Future<LLSD> mFuture = LLCoros::getFuture(mPromise);
    void service() override;
};

void HttpRequestCompletion::advance()
{
    const auto previous = mResultCount ? mResults[mResultHead].lock() : nullptr;
    size_t live = 0;
    // Remove canceled followers as well as the head. Otherwise repeated cancel
    // and reuse behind a slow parse could fill this FIFO with dead weak entries.
    const size_t count = mResultCount;
    for (size_t offset = 0; offset != count; ++offset)
    {
        auto& slot = mResults[(mResultHead + offset) % mResults.size()];
        const auto result = slot.lock();
        if (result && !result->mDelivered && !result->mAbandoned)
        {
            if (live != offset)
                mResults[(mResultHead + live) % mResults.size()] = std::move(slot);
            ++live;
        }
        else slot.reset();
    }
    for (size_t offset = live; offset != count; ++offset)
        mResults[(mResultHead + offset) % mResults.size()].reset();
    mResultCount = live;
    if (live)
    {
        const auto head = mResults[mResultHead].lock();
        if (head != previous) head->post(false);
    }
}

void HttpRequestCompletion::completed(const std::shared_ptr<HttpCoroutineCompletion>& result)
{
    advance();
    // Every result already reserved a lane slot, so this cannot overflow.
    mResults[(mResultHead + mResultCount) % mResults.size()] = result;
    ++mResultCount;
    if (mResultCount == 1) result->post(false);
}

bool HttpRequestCompletion::isHead(const HttpCoroutineCompletion* result)
{
    advance();
    return mResultCount && mResults[mResultHead].lock().get() == result;
}

class HttpCompletionLease
{
public:
    HttpCompletionLease(const LLCore::HttpRequest::ptr_t& request,
                        const HttpCoroHandler::ptr_t& handler, const std::string& url);
    ~HttpCompletionLease();
    explicit operator bool() const { return bool(mResult); }
    LLSD wait()
    {
        LLCoros::checkStop();
        LLSD result = mResult->mFuture.get();
        LLCoros::checkStop();
        return result;
    }
    HttpCompletionLease(const HttpCompletionLease&) = delete;
    HttpCompletionLease& operator=(const HttpCompletionLease&) = delete;
private:
    LLCore::HttpRequest::ptr_t mRequest;
    HttpCoroHandler::ptr_t mHandler;
    std::shared_ptr<HttpRequestCompletion> mRegistration;
    std::shared_ptr<HttpCoroutineCompletion> mResult;
    LLTempBoundListener mReplyListener;
    LLTempBoundListener mStopper;
};

//=========================================================================
// *TODO:  Currently converts only from XML content.  A mode
// to convert using fromBinary() might be useful as well.  Mesh
// headers could use it.
bool responseToLLSD(HttpResponse * response, bool log, LLSD & out_llsd)
{
    // Convert response to LLSD
    BufferArray * body(response->getBody());
    if (!body || !body->size())
    {
        return false;
    }

    LLCore::BufferArrayStream bas(body);
    LLSD body_llsd;
    S32 parse_status(LLSDSerialize::fromXML(body_llsd, bas, log));
    if (LLSDParser::PARSE_FAILURE == parse_status){
        return false;
    }
    out_llsd = body_llsd;
    return true;
}


HttpHandle requestPostWithLLSD(HttpRequest * request,
    HttpRequest::policy_t policy_id,
    const std::string & url,
    const LLSD & body,
    const HttpOptions::ptr_t &options,
    const HttpHeaders::ptr_t &headers,
    const HttpHandler::ptr_t &handler)
try
{
    // Retain the temporary body through every formatter/facade failure. Stream
    // short writes must never submit a truncated inventory mutation.
    const auto release = [](BufferArray* value) { value->release(); };
    std::unique_ptr<BufferArray, decltype(release)> ba(new BufferArray(), release);
    if (!ba->enableNetworkCharge())
        return request->rejectRequest(HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL));
    BufferArrayStream stream(ba.get());
    stream.exceptions(std::ios::badbit | std::ios::failbit);
    if (LLSDSerialize::toXML(body, stream) <= 0 || !stream.good())
        return request->rejectRequest(HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_INVALID_ARG));
    return request->requestPost(policy_id, url, ba.get(), options, headers, handler);
}
catch (const LLCore::HttpBudgetExhausted&)
{
    return request->rejectRequest(HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL));
}
catch (const std::bad_alloc&)
{
    return request->rejectRequest(HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC));
}
catch (const std::ios_base::failure&)
{
    return request->rejectRequest(HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC));
}


HttpHandle requestPutWithLLSD(HttpRequest * request,
    HttpRequest::policy_t policy_id,
    const std::string & url,
    const LLSD & body,
    const HttpOptions::ptr_t &options,
    const HttpHeaders::ptr_t &headers,
    const HttpHandler::ptr_t &handler)
try
{
    // Retain the temporary body through every formatter/facade failure. Stream
    // short writes must never submit a truncated inventory mutation.
    const auto release = [](BufferArray* value) { value->release(); };
    std::unique_ptr<BufferArray, decltype(release)> ba(new BufferArray(), release);
    if (!ba->enableNetworkCharge())
        return request->rejectRequest(HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL));
    BufferArrayStream stream(ba.get());
    stream.exceptions(std::ios::badbit | std::ios::failbit);
    if (LLSDSerialize::toXML(body, stream) <= 0 || !stream.good())
        return request->rejectRequest(HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_INVALID_ARG));
    return request->requestPut(policy_id, url, ba.get(), options, headers, handler);
}
catch (const LLCore::HttpBudgetExhausted&)
{
    return request->rejectRequest(HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL));
}
catch (const std::bad_alloc&)
{
    return request->rejectRequest(HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC));
}
catch (const std::ios_base::failure&)
{
    return request->rejectRequest(HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC));
}

HttpHandle requestPatchWithLLSD(HttpRequest * request,
    HttpRequest::policy_t policy_id,
    const std::string & url,
    const LLSD & body,
    const HttpOptions::ptr_t &options,
    const HttpHeaders::ptr_t &headers,
    const HttpHandler::ptr_t &handler)
try
{
    // Retain the temporary body through every formatter/facade failure. Stream
    // short writes must never submit a truncated inventory mutation.
    const auto release = [](BufferArray* value) { value->release(); };
    std::unique_ptr<BufferArray, decltype(release)> ba(new BufferArray(), release);
    if (!ba->enableNetworkCharge())
        return request->rejectRequest(HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL));
    BufferArrayStream stream(ba.get());
    stream.exceptions(std::ios::badbit | std::ios::failbit);
    if (LLSDSerialize::toXML(body, stream) <= 0 || !stream.good())
        return request->rejectRequest(HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_INVALID_ARG));
    return request->requestPatch(policy_id, url, ba.get(), options, headers, handler);
}
catch (const LLCore::HttpBudgetExhausted&)
{
    return request->rejectRequest(HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL));
}
catch (const std::bad_alloc&)
{
    return request->rejectRequest(HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC));
}
catch (const std::ios_base::failure&)
{
    return request->rejectRequest(HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC));
}


std::string responseToString(LLCore::HttpResponse * response)
{
    static const std::string empty("[Empty]");

    if (!response)
    {
        return empty;
    }

    BufferArray * body(response->getBody());
    if (!body || !body->size())
    {
        return empty;
    }

    // Attempt to parse as LLSD regardless of content-type
    LLSD body_llsd;
    if (responseToLLSD(response, false, body_llsd))
    {
        std::ostringstream tmp;

        LLSDSerialize::toPrettyNotation(body_llsd, tmp);
        std::size_t temp_len(tmp.tellp());

        if (temp_len)
        {
            return tmp.str().substr(0, std::min(temp_len, std::size_t(1024)));
        }
    }
    else
    {
        // *TODO:  More elaborate forms based on Content-Type as needed.
        char content[1024];

        size_t len(body->read(0, content, sizeof(content)));
        if (len)
        {
            return std::string(content, 0, len);
        }
    }

    // Default
    return empty;
}

//========================================================================

HttpCoroHandler::HttpCoroHandler(LLEventStream &reply) :
    mReplyPump(&reply)
{
}

void HttpCoroHandler::onCompleted(LLCore::HttpHandle, LLCore::HttpResponse* response)
{
    if (response->getStatus() == LLCore::HttpStatus(LLCore::HttpStatus::LLCORE, LLCore::HE_HANDLE_NOT_FOUND)) return;
    if (const auto completion = mCompletion.lock())
    {
        // Cancel and original completion may both arrive. Preserve the first
        // terminal response; do not enqueue a second delivery or overwrite it.
        if (!completion->mResponse && !completion->mDelivered)
        {
            completion->mResponse.reset(response);
            if (const auto registration = completion->mRegistration.lock())
                registration->completed(completion);
        }
    }
}

void HttpCoroHandler::processCompleted(LLCore::HttpResponse* response)
{
    LLSD result;

    LLCore::HttpStatus status = response->getStatus();

    if (status == LLCore::HttpStatus(LLCore::HttpStatus::LLCORE, LLCore::HE_HANDLE_NOT_FOUND))
    {   // A response came in for a canceled request and we have not processed the
        // cancel yet.  Patience!
        return;
    }

    if (!status)
    {
        bool parseSuccess(false);
        result = LLSD::emptyMap();
        LLCore::HttpStatus::type_enum_t errType = status.getType();

        LL_INFOS()
            << "Possible failure [" << status.toTerseString() << "] cannot "<< response->getRequestMethod()
            << " host '" << LLSafeLog::host(response->getRequestURL())
            << "' because " << status.toTerseString()
            << LL_ENDL;
        if ((errType >= 400) && (errType < 500))
        {
            LLSD body = this->parseBody(response, parseSuccess);
            if (!body.isUndefined())
            {
                if (!body.isMap())
                {
                    result[HttpCoroutineAdapter::HTTP_RESULTS_CONTENT] = body;
                }
                else
                {
                    result = body;
                }
            }
        }
    }
    else
    {
        // #377: a big LLSD body is parsed off the main thread; the result reaches the
        // reply pump from there (see HttpCoroLLSDHandler::completeAsync)
        if (completeAsync(response, status))
        {
            return;
        }
        result = this->handleSuccess(response, status);
    }

    buildStatusEntry(response, status, result);

    if (!status)
    {
        addErrorBody(response->getBody(), result);
    }

    postResult(result);
}

void HttpCoroHandler::postResult(const LLSD& result)
{
    // A preinstalled listener records commitment after promise.set_value(). If
    // signal dispatch fails before that point the retained response is retried;
    // if an exception occurs after it, service observes mDelivered and stops.
    if (mReplyPump) mReplyPump->post(result);
}

void HttpCoroHandler::finishParsed(LLCore::HttpResponse* response, const LLSD* parsed, bool ok)
{
    LLSD result;
    auto status = response->getStatus();
    if (!ok)
    {
        const auto headers = response->getHeaders();
        const auto contentType = headers ? headers->find(HTTP_IN_HEADER_CONTENT_TYPE) : nullptr;
        if (contentType && *contentType == HTTP_CONTENT_LLSD_XML)
        {
            const auto body = response->getBody();
            LL_WARNS("CoreHTTP") << "Failed to deserialize HTTP completion from host "
                << LLSafeLog::host(response->getRequestURL()) << " [status:" << status.toTerseString() << "] body: "
                << (body ? body->size() : 0) << " bytes" << LL_ENDL;
            status = LLCore::HttpStatus(499, "Failed to deserialize LLSD.");
        }
        result = LLSD::emptyMap();
    }
    else if (!parsed->isMap())
    {
        result = LLSD::emptyMap();
        result[HttpCoroutineAdapter::HTTP_RESULTS_CONTENT] = *parsed;
    }
    else result = *parsed;
    buildStatusEntry(response, status, result);
    if (!status) addErrorBody(response->getBody(), result);
    postResult(result);
}

// static
void HttpCoroHandler::addErrorBody(LLCore::BufferArray *body, LLSD &result)
{
    LLSD &httpStatus = result[HttpCoroutineAdapter::HTTP_RESULTS];

    LLSD::String bodyData;
    if (body && body->size())
    {
        bodyData.resize(body->size());
        bodyData.resize(body->read(0, bodyData.data(), bodyData.size()));
    }
    httpStatus["error_body"] = LLSD(bodyData);
    if (getBoolSetting(HTTP_LOGBODY_KEY))
    {
        // Preserve the error body for callers, but never log its untrusted contents.
        LL_WARNS("CoreHTTP") << "Returned error body: " << bodyData.size() << " bytes (content omitted)" << LL_ENDL;
    }
}

void HttpCoroHandler::buildStatusEntry(LLCore::HttpResponse *response, LLCore::HttpStatus status, LLSD &result)
{
    buildStatusEntry(status, response->getRequestURL(), response->getHeaders(), result);
}

// static
void HttpCoroHandler::buildStatusEntry(LLCore::HttpStatus status, const std::string &url,
                                       const LLCore::HttpHeaders::ptr_t &hdrs, LLSD &result)
{
    LLSD httpresults = LLSD::emptyMap();

    writeStatusCodes(status, url, httpresults);

    LLSD httpHeaders = LLSD::emptyMap();

    if (hdrs)
    {
        for (LLCore::HttpHeaders::iterator it = hdrs->begin(); it != hdrs->end(); ++it)
        {
            if (!(*it).second.empty())
            {
                httpHeaders[(*it).first] = (*it).second;
            }
            else
            {
                httpHeaders[(*it).first] = static_cast<LLSD::Boolean>(true);
            }
        }
    }

    httpresults[HttpCoroutineAdapter::HTTP_RESULTS_HEADERS] = httpHeaders;
    result[HttpCoroutineAdapter::HTTP_RESULTS] = httpresults;
}

void HttpCoroHandler::writeStatusCodes(LLCore::HttpStatus status, const std::string &url, LLSD &result)
{
    result[HttpCoroutineAdapter::HTTP_RESULTS_SUCCESS] = static_cast<LLSD::Boolean>(status);
    result[HttpCoroutineAdapter::HTTP_RESULTS_TYPE] = static_cast<LLSD::Integer>(status.getType());
    result[HttpCoroutineAdapter::HTTP_RESULTS_STATUS] = static_cast<LLSD::Integer>(status.getStatus());
    result[HttpCoroutineAdapter::HTTP_RESULTS_MAY_HAVE_BEEN_SENT] = status.mayHaveBeenSent();
    result[HttpCoroutineAdapter::HTTP_RESULTS_NOT_SUBMITTED] = false;
    result[HttpCoroutineAdapter::HTTP_RESULTS_MESSAGE] = static_cast<LLSD::String>(status.getMessage());
    result[HttpCoroutineAdapter::HTTP_RESULTS_URL] = static_cast<LLSD::String>(url);

}

//=========================================================================
/// The HttpCoroLLSDHandler is a specialization of the LLCore::HttpHandler for
/// interacting with coroutines. When the request is completed the response
/// will be posted onto the supplied Event Pump.
///
/// If the LLSD retrieved from through the HTTP connection is not in the form
/// of a LLSD::map it will be returned as in an llsd["content"] element.
///
/// The LLSD posted back to the coroutine will have the following additions:
/// llsd["http_result"] -+- ["message"] - An error message returned from the HTTP status
///                      +- ["status"]  - The status code associated with the HTTP call
///                      +- ["success"] - Success of failure of the HTTP call and LLSD parsing.
///                      +- ["type"]    - The LLCore::HttpStatus type associted with the HTTP call
///                      +- ["url"]     - The URL used to make the call.
///                      +- ["headers"] - A map of name name value pairs with the HTTP headers.
///
class HttpCoroLLSDHandler : public HttpCoroHandler
{
public:
    HttpCoroLLSDHandler(LLEventStream &reply);

protected:
    virtual LLSD handleSuccess(LLCore::HttpResponse * response, LLCore::HttpStatus &status);
    virtual LLSD parseBody(LLCore::HttpResponse *response, bool &success);
    bool completeAsync(LLCore::HttpResponse * response, const LLCore::HttpStatus &status) override;
};

//-------------------------------------------------------------------------
HttpCoroLLSDHandler::HttpCoroLLSDHandler(LLEventStream &reply):
    HttpCoroHandler(reply)
{
}

namespace
{
    std::atomic<U64> sAsyncLLSDParses{ 0 };
    std::atomic<U64> sAsyncLLSDBytes{ 0 };
}

U64 getAsyncLLSDParseCount() { return sAsyncLLSDParses; }
U64 getAsyncLLSDParseBytes() { return sAsyncLLSDBytes; }

// Parse large bodies on General. The pre-admitted completion reservation carries
// the result back to paced or frame service directly; no mainloop WorkQueue hop.
// Only the parser owns the LLSD until publication under mParseMutex. The stack
// delivery guard is main-only and is disarmed before its reply pump dies.
bool HttpCoroLLSDHandler::completeAsync(LLCore::HttpResponse * response, const LLCore::HttpStatus &)
{
    LLCore::BufferArray * body = response->getBody();
    const size_t size = body ? body->size() : 0;
    if (size < ASYNC_LLSD_PARSE_MIN_BYTES)
    {
        return false;
    }
    const auto completion = mCompletion.lock();
    const auto general = LL::WorkQueue::getInstance("General");
    if (!completion) return false;
    if (!general) throw std::bad_alloc();

    // Hold the body independently of the response. Retiring a coroutine while
    // General parses must release both paths exactly once, with no pump access.
    boost::intrusive_ptr<LLCore::BufferArray> heldBody(body);
    completion->mParsing = true;
    bool posted = false;
    try
    {
        posted = general->tryPost([heldBody, delivery = completion]()
        {
            // Holding this reservation also bounds canceled in-flight parsers.
            std::unique_ptr<LLSD> parsed;
            bool ok = false;
            bool allocationFailed = false;
            try
            {
                parsed = std::make_unique<LLSD>();
                LLCore::BufferArrayStream bas(heldBody.get());
                ok = LLSDParser::PARSE_FAILURE != LLSDSerialize::fromXML(*parsed, bas, false);
            }
            catch (const std::bad_alloc&)
            {
                parsed.reset();
                allocationFailed = true;
            }
            {
                std::lock_guard<std::mutex> lock(delivery->mParseMutex);
                delivery->mParsed = std::move(parsed);
                delivery->mParseOK = ok;
                delivery->mParseFailedAllocation = allocationFailed;
                delivery->mParseDone = true;
            }
            // No mainloop WorkQueue, no event pump, and no LLSD sharing: main
            // takes ownership only after observing mParseDone under the mutex.
            delivery->post();
        });
    }
    catch (const std::bad_alloc&)
    {
        completion->mParsing = false;
        throw;
    }
    if (!posted)
    {
        completion->mParsing = false;
        // A full/closed General queue is backpressure, not permission to do a
        // large synchronous parse or to retransmit the HTTP request.
        throw std::bad_alloc();
    }
    ++sAsyncLLSDParses;
    sAsyncLLSDBytes += size;
    return true;
}


LLSD HttpCoroLLSDHandler::handleSuccess(LLCore::HttpResponse * response, LLCore::HttpStatus &status)
{
    LLSD result;

//    const bool emit_parse_errors = false;
    bool success(false);

    result = parseBody(response, success);

#if 0
    bool parsed = !((response->getBodySize() == 0) ||
        !LLCoreHttpUtil::responseToLLSD(response, emit_parse_errors, result));

    if (!parsed)
    {
        // Only emit a warning if we failed to parse when 'content-type' == 'application/llsd+xml'
        LLCore::HttpHeaders::ptr_t headers(response->getHeaders());
        const std::string *contentType = (headers) ? headers->find(HTTP_IN_HEADER_CONTENT_TYPE) : NULL;

        if (contentType && (HTTP_CONTENT_LLSD_XML == *contentType))
        {
            const auto body = response->getBody();
            LL_WARNS("CoreHTTP") << "Failed to deserialize from host " << LLSafeLog::host(response->getRequestURL()) << " [status:" << response->getStatus().toTerseString() << "] "
                << " body: " << (body ? body->size() : 0) << " bytes" << LL_ENDL;

            // Replace the status with a new one indicating the failure.
            status = LLCore::HttpStatus(499, "Failed to deserialize LLSD.");
        }
    }
#endif

    if (!success)
    {
#if 1
        // Only emit a warning if we failed to parse when 'content-type' == 'application/llsd+xml'
        LLCore::HttpHeaders::ptr_t headers(response->getHeaders());
        const std::string *contentType = (headers) ? headers->find(HTTP_IN_HEADER_CONTENT_TYPE) : NULL;

        if (contentType && (HTTP_CONTENT_LLSD_XML == *contentType))
        {
            const auto body = response->getBody();
            LL_WARNS("CoreHTTP") << "Failed to deserialize from host " << LLSafeLog::host(response->getRequestURL()) << " [status:" << response->getStatus().toTerseString() << "] "
                << " body: " << (body ? body->size() : 0) << " bytes" << LL_ENDL;

            // Replace the status with a new one indicating the failure.
            status = LLCore::HttpStatus(499, "Failed to deserialize LLSD.");
        }
#endif
        // If we've gotten to this point and the result LLSD is still undefined
        // either there was an issue deserializing the body or the response was
        // blank.  Create an empty map to hold the result either way.
        result = LLSD::emptyMap();
    }
    else if (!result.isMap())
    {   // The results are not themselves a map.  Move them down so that
        // this method can return a map to the caller.
        // *TODO: Should it always do this?
        LLSD newResult = LLSD::emptyMap();
        newResult[HttpCoroutineAdapter::HTTP_RESULTS_CONTENT] = result;
        result = newResult;
    }

    return result;
}

LLSD HttpCoroLLSDHandler::parseBody(LLCore::HttpResponse *response, bool &success)
{
    success = true;
    if (response->getBodySize() == 0)
        return LLSD();

    LLSD result;

    if (!LLCoreHttpUtil::responseToLLSD(response, true, result))
    {
        success = false;
        return LLSD();
    }

    return result;
}


//========================================================================
/// The HttpCoroRawHandler is a specialization of the LLCore::HttpHandler for
/// interacting with coroutines.
///
/// In addition to the normal "http_results" the returned LLSD will contain
/// an entry keyed with "raw" containing the unprocessed results of the HTTP
/// call.
///
class HttpCoroRawHandler : public HttpCoroHandler
{
public:
    HttpCoroRawHandler(LLEventStream &reply);

    virtual LLSD handleSuccess(LLCore::HttpResponse * response, LLCore::HttpStatus &status);
    virtual LLSD parseBody(LLCore::HttpResponse *response, bool &success);
};

//-------------------------------------------------------------------------
HttpCoroRawHandler::HttpCoroRawHandler(LLEventStream &reply):
    HttpCoroHandler(reply)
{
}

LLSD HttpCoroRawHandler::handleSuccess(LLCore::HttpResponse * response, LLCore::HttpStatus &status)
{
    LLSD result = LLSD::emptyMap();

    BufferArray * body(response->getBody());
    if (!body || !body->size())
    {
        return result;
    }

    size_t size = body->size();

    // One bulk read; the byte-at-a-time istream_iterator copy was the MAINT-5221 TODO.
    LLSD::Binary data(size);
    data.resize(body->read(0, data.data(), size));

    result[HttpCoroutineAdapter::HTTP_RESULTS_RAW] = std::move(data);

    return result;
}

LLSD HttpCoroRawHandler::parseBody(LLCore::HttpResponse *response, bool &success)
{
    success = true;
    return LLSD();
}

//========================================================================
/// The HttpCoroJSONHandler is a specialization of the LLCore::HttpHandler for
/// interacting with coroutines.
///
/// In addition to the normal "http_results" the returned LLSD will contain
/// JSON entries will be converted into an LLSD map.  All results are considered
/// strings
///
class HttpCoroJSONHandler : public HttpCoroHandler
{
public:
    HttpCoroJSONHandler(LLEventStream &reply);

    virtual LLSD handleSuccess(LLCore::HttpResponse * response, LLCore::HttpStatus &status);
    virtual LLSD parseBody(LLCore::HttpResponse *response, bool &success);
};

//-------------------------------------------------------------------------
HttpCoroJSONHandler::HttpCoroJSONHandler(LLEventStream &reply) :
    HttpCoroHandler(reply)
{
}

LLSD HttpCoroJSONHandler::handleSuccess(LLCore::HttpResponse * response, LLCore::HttpStatus &status)
{
    LLSD result = LLSD::emptyMap();

    BufferArray * body(response->getBody());
    if (!body || !body->size())
    {
        return result;
    }

    LLCore::BufferArrayStream bas(body);

    boost::system::error_code ec;
    boost::json::value jsonRoot = boost::json::parse(bas, ec);
    if(ec.failed())
    {   // deserialization failed.  Record the reason and pass back an empty map for markup.
        status = LLCore::HttpStatus(499, std::string(ec.what()));
        return result;
    }

    // Convert the JSON structure to LLSD
    result = LlsdFromJson(jsonRoot);

    return result;
}

LLSD HttpCoroJSONHandler::parseBody(LLCore::HttpResponse *response, bool &success)
{
    success = true;
    BufferArray * body(response->getBody());
    if (!body || !body->size())
    {
        return LLSD();
    }

    LLCore::BufferArrayStream bas(body);

    boost::system::error_code ec;
    boost::json::value jsonRoot = boost::json::parse(bas, ec);
    if (ec.failed())
    {
        success = false;
        return LLSD();
    }

    // Convert the JSON structure to LLSD
    return LlsdFromJson(jsonRoot);
}

void HttpCoroutineCompletion::service()
{
    const auto handler = mHandler.lock();
    if (!handler || !handler->mReplyPump || mDelivered || !mResponse) return;
    const auto registration = mRegistration.lock();
    if (!registration || !registration->isHead(this)) return;
    try
    {
        if (mParsing)
        {
            bool done = false;
            bool allocationFailed = false;
            {
                std::lock_guard<std::mutex> lock(mParseMutex);
                done = mParseDone;
                allocationFailed = mParseFailedAllocation;
            }
            if (!done) return; // General owns parsed state until publication.
            if (allocationFailed)
            {
                mParsing = false;
                mParseDone = false;
                mParseFailedAllocation = false;
                throw std::bad_alloc();
            }
            // General will never touch these fields again after mParseDone.
            handler->finishParsed(mResponse.get(), mParsed.get(), mParseOK);
        }
        else handler->processCompleted(mResponse.get());
    }
    catch (const std::bad_alloc&)
    {
        if (mDelivered)
        {
            registration->advance();
            return; // an application listener already received it
        }
        if (++mFailures < 3)
        {
            mDue = Clock::now() + std::chrono::milliseconds(20);
            post(false); // retained response/result, never replay the request
            return;
        }
        // The future state and LLSD result were reserved before submission.
        // LLSD copy only retains its implementation; it does not allocate. Bypass
        // signal machinery that may itself be failing before invoking a listener.
        mPromise.set_value(mAllocationError);
        mDelivered = true;
        try
        {
            LL_WARNS("CoreHTTP") << "HTTP response delivery allocation failed after bounded retries; request was not replayed" << LL_ENDL;
        }
        catch (const std::bad_alloc&)
        {
            // Logging cannot revoke an already committed explicit failure.
        }
    }
    if (mDelivered)
    {
        registration->advance();
        mResponse.reset();
        mParsed.reset();
    }
}

HttpCompletionLease::HttpCompletionLease(const LLCore::HttpRequest::ptr_t& request,
                                       const HttpCoroHandler::ptr_t& handler,
                                       const std::string& url)
    : mRequest(request), mHandler(handler)
{
    for (unsigned attempt = 0; attempt != 3; ++attempt)
    {
        std::shared_ptr<HttpCoroutineCompletion> result;
        std::shared_ptr<HttpRequestCompletion> registration;
        bool fresh = false;
        try
        {
            LLCoros::checkStop();
            if (!sCompletionLane) sCompletionLane = std::make_shared<HttpCompletionLane>();
            std::shared_ptr<LLTransportMainWake> wake;
            if (gMessageSystem && gMessageSystem->initializeTransportMainWakeOnMain())
                wake = gMessageSystem->transportMainWakeOnMain();
            result = std::make_shared<HttpCoroutineCompletion>();
            result->mHandler = handler;
            result->mWake = wake;
            LLSD codes = LLSD::emptyMap();
            HttpCoroHandler::writeStatusCodes(LLCore::HttpStatus(LLCore::HttpStatus::LLCORE, LLCore::HE_BAD_ALLOC), url, codes);
            codes[HttpCoroutineAdapter::HTTP_RESULTS_MESSAGE] =
                "Response delivery allocation failed; submitted request may have completed and was not retried";
            result->mAllocationError[HttpCoroutineAdapter::HTTP_RESULTS] = codes;
            const std::weak_ptr<HttpCoroutineCompletion> delivery = result;
            // Prepare the future and both listeners BEFORE request submission.
            // No suspension/setup allocation is needed after a write is accepted.
            mReplyListener = handler->getReplyPump().listen(LLEventPump::ANONYMOUS,
                [delivery](const LLSD& value)
                {
                    if (const auto state = delivery.lock(); state && !state->mDelivered)
                    {
                        state->mPromise.set_value(value);
                        state->mDelivered = true;
                    }
                    return true;
                });
            mStopper = LLEventPumps::instance().obtain("LLApp").listen(LLEventPump::ANONYMOUS,
                [delivery](const LLSD& status)
                {
                    if (status["status"].asString() != "running")
                    {
                        if (const auto state = delivery.lock(); state && !state->mDelivered)
                        {
                            // checkStop() in wait() converts this wake into the
                            // normal shutdown exception; no exception allocation
                            // is required by this notification callback.
                            state->mPromise.set_value(state->mAllocationError);
                            state->mDelivered = true;
                        }
                    }
                    return false;
                });
            if (!sCompletionLane->admit(result)) throw std::bad_alloc();

            for (const auto& slot : sCompletionRequests)
            {
                const auto candidate = slot.lock();
                if (candidate && candidate->mUsers && candidate->mRequest.lock() == request)
                {
                    registration = candidate;
                    break;
                }
            }
            if (!registration)
            {
                registration = std::make_shared<HttpRequestCompletion>();
                fresh = true;
                registration->mRequest = request;
                registration->mWake = wake;
                if (!sCompletionLane->admit(registration)) throw std::bad_alloc();
                const std::weak_ptr<HttpRequestCompletion> weak = registration;
                // Invoked under HttpReplyQueue's mutex. No allocation, main post,
                // request method, handler, viewer global or coroutine runs here.
                request->setReplyNotifier([weak]() noexcept
                {
                    if (const auto ready = weak.lock()) ready->post();
                });
                for (auto& slot : sCompletionRequests)
                {
                    if (slot.expired()) { slot = registration; break; }
                }
                // Also cover replies published before notifier installation.
                registration->post(false);
            }
            ++registration->mUsers;
            result->mRegistration = registration;
            mRegistration = std::move(registration);
            mResult = std::move(result);
            handler->mCompletion = mResult;
            return;
        }
        catch (const std::bad_alloc&)
        {
            mReplyListener.disconnect();
            mStopper.disconnect();
            if (fresh && registration)
            {
                request->setReplyNotifier({}); // synchronize before retiring
                registration->retire();
            }
            if (result) result->retire();
        }
        if (attempt != 2) llcoro::suspendUntilTimeout(0.02f);
    }
    try
    {
        LL_WARNS("CoreHTTP") << "HTTP completion admission unavailable; request not submitted" << LL_ENDL;
    }
    catch (const std::bad_alloc&)
    {
        // The adapter's pre-reserved busy result still returns backpressure.
    }
}

HttpCompletionLease::~HttpCompletionLease()
{
    // The stack reply pump outlives this guard. Neither canceled responses nor
    // delayed parses may touch it after the guard unwinds.
    mReplyListener.disconnect();
    mStopper.disconnect();
    mHandler->mReplyPump = nullptr;
    mHandler->mCompletion.reset();
    if (mResult)
    {
        // A parser may still hold the reservation after this guard dies. Move
        // main-owned promise/future storage out so its LLSD value is destroyed
        // here on main, rather than by a last shared_ptr release on General.
        auto future = std::move(mResult->mFuture);
        auto promise = std::move(mResult->mPromise);
        mResult->mAllocationError = LLSD();
        mResult->mAbandoned = true;
        mResult->retire();
        mResult->mResponse.reset(); // response metadata has main-thread ownership
    }
    if (mRegistration) mRegistration->advance();
    if (mRegistration && --mRegistration->mUsers == 0)
    {
        // Do not hold the lane mutex while taking HttpReplyQueue's mutex.
        mRequest->setReplyNotifier({});
        mRegistration->retire();
    }
}

void HttpCoroutineAdapter::serviceMainThread(long usecs)
{
    if (!assert_main_thread()) return;
    if (sCompletionLane) sCompletionLane->service(usecs);
}

LLSD HttpCoroutineAdapter::buildCompletionBusyResult(const std::string& url)
{
    LLSD codes = LLSD::emptyMap();
    HttpCoroHandler::writeStatusCodes(LLCore::HttpStatus(503, "HTTP completion admission busy; request not submitted"), url, codes);
    codes[HTTP_RESULTS_NOT_SUBMITTED] = true;
    LLSD result = LLSD::emptyMap();
    result[HTTP_RESULTS] = codes;
    return result;
}

//========================================================================
//========================================================================
const std::string HttpCoroutineAdapter::HTTP_RESULTS("http_result");
const std::string HttpCoroutineAdapter::HTTP_RESULTS_SUCCESS("success");
const std::string HttpCoroutineAdapter::HTTP_RESULTS_TYPE("type");
const std::string HttpCoroutineAdapter::HTTP_RESULTS_STATUS("status");
const std::string HttpCoroutineAdapter::HTTP_RESULTS_MAY_HAVE_BEEN_SENT("may_have_been_sent");
const std::string HttpCoroutineAdapter::HTTP_RESULTS_NOT_SUBMITTED("not_submitted");
const std::string HttpCoroutineAdapter::HTTP_RESULTS_MESSAGE("message");
const std::string HttpCoroutineAdapter::HTTP_RESULTS_URL("url");
const std::string HttpCoroutineAdapter::HTTP_RESULTS_HEADERS("headers");
const std::string HttpCoroutineAdapter::HTTP_RESULTS_CONTENT("content");
const std::string HttpCoroutineAdapter::HTTP_RESULTS_RAW("raw");

HttpCoroutineAdapter::HttpCoroutineAdapter(const std::string &name,
    LLCore::HttpRequest::policy_t policyId) :
    mAdapterName(name),
    mPolicyId(policyId),
    mYieldingHandle(LLCORE_HTTP_HANDLE_INVALID),
    mWeakRequest(),
    mWeakHandler(),
    mLifetime(std::make_shared<char>()),
    mCompletionBusy(buildCompletionBusyResult(std::string()))
{
}

HttpCoroutineAdapter::~HttpCoroutineAdapter()
{
    cancelSuspendedOperation();
    mLifetime.reset();
}

LLSD HttpCoroutineAdapter::postAndSuspend(LLCore::HttpRequest::ptr_t request,
    const std::string & url, const LLSD & body,
    LLCore::HttpOptions::ptr_t options, LLCore::HttpHeaders::ptr_t headers)
{
    LLEventStream  replyPump(mAdapterName, true);
    HttpCoroHandler::ptr_t httpHandler(new HttpCoroLLSDHandler(replyPump));

    return postAndSuspend_(request, url, body, options, headers, httpHandler);
}

LLSD HttpCoroutineAdapter::postAndSuspend_(LLCore::HttpRequest::ptr_t &request,
    const std::string & url, const LLSD & body,
    LLCore::HttpOptions::ptr_t &options, LLCore::HttpHeaders::ptr_t &headers,
    HttpCoroHandler::ptr_t &handler)
{
    const std::weak_ptr<char> lifetime = mLifetime;
    const LLSD busy = mCompletionBusy;
    HttpCompletionLease completion(request, handler, url);
    if (!completion || lifetime.expired()) return busy;

    checkDefaultHeaders(headers);

    // The HTTPCoroHandler does not self delete, so retrieval of a the contained
    // pointer from the smart pointer is safe in this case.
    LLCore::HttpHandle hhandle = requestPostWithLLSD(request,
        mPolicyId, url, body, options, headers,
        handler);

    if (hhandle == LLCORE_HTTP_HANDLE_INVALID)
    {
        return HttpCoroutineAdapter::buildImmediateErrorResult(request, url);
    }

    saveState(hhandle, request, handler);
    LLSD results = completion.wait();
    if (!lifetime.expired()) cleanState();

    return results;
}

LLSD HttpCoroutineAdapter::postAndSuspend(LLCore::HttpRequest::ptr_t request,
    const std::string & url, LLCore::BufferArray::ptr_t rawbody,
    LLCore::HttpOptions::ptr_t options, LLCore::HttpHeaders::ptr_t headers)
{
    LLEventStream  replyPump(mAdapterName, true);
    HttpCoroHandler::ptr_t httpHandler(new HttpCoroLLSDHandler(replyPump));

    return postAndSuspend_(request, url, rawbody, options, headers, httpHandler);
}

LLSD HttpCoroutineAdapter::postRawAndSuspend(LLCore::HttpRequest::ptr_t request,
    const std::string & url, LLCore::BufferArray::ptr_t rawbody,
    LLCore::HttpOptions::ptr_t options, LLCore::HttpHeaders::ptr_t headers)
{
    LLEventStream  replyPump(mAdapterName, true);
    HttpCoroHandler::ptr_t httpHandler(new HttpCoroRawHandler(replyPump));

    return postAndSuspend_(request, url, rawbody, options, headers, httpHandler);
}

// *TODO: This functionality could be moved into the LLCore::Http library itself
// by having the CURL layer read the file directly.
LLSD HttpCoroutineAdapter::postFileAndSuspend(LLCore::HttpRequest::ptr_t request,
    const std::string & url, std::string fileName,
    LLCore::HttpOptions::ptr_t options, LLCore::HttpHeaders::ptr_t headers)
{
    LLCore::BufferArray::ptr_t fileData(new LLCore::BufferArray);

    // scoping for our streams so that they go away when we no longer need them.
    {
        LLCore::BufferArrayStream outs(fileData.get());
        llifstream ins(fileName.c_str(), std::iostream::binary | std::iostream::out);

        if (ins.is_open())
        {

            ins.seekg(0, std::ios::beg);
            ins >> std::noskipws;

            std::copy(std::istream_iterator<U8>(ins), std::istream_iterator<U8>(),
                    std::ostream_iterator<U8>(outs));

            ins.close();
        }
    }

    return postAndSuspend(request, url, fileData, options, headers);
}

// *TODO: This functionality could be moved into the LLCore::Http library itself
// by having the CURL layer read the file directly.
LLSD HttpCoroutineAdapter::postFileAndSuspend(LLCore::HttpRequest::ptr_t request,
    const std::string & url, LLUUID assetId, LLAssetType::EType assetType,
    LLCore::HttpOptions::ptr_t options, LLCore::HttpHeaders::ptr_t headers)
{
    LLCore::BufferArray::ptr_t fileData(new LLCore::BufferArray);

    // scoping for our streams so that they go away when we no longer need them.
    {
        LLCore::BufferArrayStream outs(fileData.get());
        LLFileSystem vfile(assetId, assetType, LLFileSystem::READ);

        S32 fileSize = vfile.getSize();
        U8* fileBuffer;
        fileBuffer = new U8[fileSize];
        vfile.read(fileBuffer, fileSize);

        outs.write((char*)fileBuffer, fileSize);
        delete[] fileBuffer;
    }

    return postAndSuspend(request, url, fileData, options, headers);
}

LLSD HttpCoroutineAdapter::postJsonAndSuspend(LLCore::HttpRequest::ptr_t request,
    const std::string & url, const LLSD & body,
    LLCore::HttpOptions::ptr_t options, LLCore::HttpHeaders::ptr_t headers)
{
    LLEventStream  replyPump(mAdapterName, true);
    HttpCoroHandler::ptr_t httpHandler(new HttpCoroJSONHandler(replyPump));

    LLCore::BufferArray::ptr_t rawbody(new LLCore::BufferArray);

    {
        LLCore::BufferArrayStream outs(rawbody.get());
        auto root = LlsdToJson(body);
        std::string value = boost::json::serialize(root);

        LL_WARNS("Http::post") << "JSON serialized: " << value.size() << " bytes (content omitted)" << LL_ENDL;

        outs << value;
    }

    return postAndSuspend_(request, url, rawbody, options, headers, httpHandler);
}


LLSD HttpCoroutineAdapter::postAndSuspend_(LLCore::HttpRequest::ptr_t &request,
    const std::string & url, LLCore::BufferArray::ptr_t &rawbody,
    LLCore::HttpOptions::ptr_t &options, LLCore::HttpHeaders::ptr_t &headers,
    HttpCoroHandler::ptr_t &handler)
{
    const std::weak_ptr<char> lifetime = mLifetime;
    const LLSD busy = mCompletionBusy;
    HttpCompletionLease completion(request, handler, url);
    if (!completion || lifetime.expired()) return busy;

    checkDefaultHeaders(headers);

    // The HTTPCoroHandler does not self delete, so retrieval of a the contained
    // pointer from the smart pointer is safe in this case.
    LLCore::HttpHandle hhandle = request->requestPost(mPolicyId, url, rawbody.get(),
        options, headers, handler);

    if (hhandle == LLCORE_HTTP_HANDLE_INVALID)
    {
        return HttpCoroutineAdapter::buildImmediateErrorResult(request, url);
    }

    saveState(hhandle, request, handler);
    LLSD results = completion.wait();
    if (!lifetime.expired()) cleanState();

    return results;
}

LLSD HttpCoroutineAdapter::putAndSuspend(LLCore::HttpRequest::ptr_t request,
    const std::string & url, const LLSD & body,
    LLCore::HttpOptions::ptr_t options, LLCore::HttpHeaders::ptr_t headers)
{
    LLEventStream  replyPump(mAdapterName + "Reply", true);
    HttpCoroHandler::ptr_t httpHandler(new HttpCoroLLSDHandler(replyPump));

    return putAndSuspend_(request, url, body, options, headers, httpHandler);
}

LLSD HttpCoroutineAdapter::putJsonAndSuspend(LLCore::HttpRequest::ptr_t request,
    const std::string & url, const LLSD & body,
    LLCore::HttpOptions::ptr_t options, LLCore::HttpHeaders::ptr_t headers)
{
    LLEventStream  replyPump(mAdapterName, true);
    HttpCoroHandler::ptr_t httpHandler(new HttpCoroJSONHandler(replyPump));

    LLCore::BufferArray::ptr_t rawbody(new LLCore::BufferArray);

    {
        LLCore::BufferArrayStream outs(rawbody.get());
        auto root = LlsdToJson(body);
        std::string value = boost::json::serialize(root);

        LL_WARNS("Http::put") << "JSON serialized: " << value.size() << " bytes (content omitted)" << LL_ENDL;
        outs << value;
    }

    return putAndSuspend_(request, url, rawbody, options, headers, httpHandler);
}

LLSD HttpCoroutineAdapter::putAndSuspend_(LLCore::HttpRequest::ptr_t &request,
    const std::string & url, const LLSD & body,
    LLCore::HttpOptions::ptr_t &options, LLCore::HttpHeaders::ptr_t &headers,
    HttpCoroHandler::ptr_t &handler)
{
    const std::weak_ptr<char> lifetime = mLifetime;
    const LLSD busy = mCompletionBusy;
    HttpCompletionLease completion(request, handler, url);
    if (!completion || lifetime.expired()) return busy;

    checkDefaultHeaders(headers);

    // The HTTPCoroHandler does not self delete, so retrieval of a the contained
    // pointer from the smart pointer is safe in this case.
    LLCore::HttpHandle hhandle = requestPutWithLLSD(request,
        mPolicyId, url, body, options, headers,
        handler);

    if (hhandle == LLCORE_HTTP_HANDLE_INVALID)
    {
        return HttpCoroutineAdapter::buildImmediateErrorResult(request, url);
    }

    saveState(hhandle, request, handler);
    LLSD results = completion.wait();
    if (!lifetime.expired()) cleanState();

    return results;
}

LLSD HttpCoroutineAdapter::putAndSuspend_(LLCore::HttpRequest::ptr_t &request,
    const std::string & url, const LLCore::BufferArray::ptr_t & rawbody,
    LLCore::HttpOptions::ptr_t &options, LLCore::HttpHeaders::ptr_t &headers,
    HttpCoroHandler::ptr_t &handler)
{
    const std::weak_ptr<char> lifetime = mLifetime;
    const LLSD busy = mCompletionBusy;
    HttpCompletionLease completion(request, handler, url);
    if (!completion || lifetime.expired()) return busy;

    checkDefaultHeaders(headers);

    // The HTTPCoroHandler does not self delete, so retrieval of a the contained
    // pointer from the smart pointer is safe in this case.
    LLCore::HttpHandle hhandle = request->requestPut(mPolicyId,
        url, rawbody.get(), options, headers, handler);

    if (hhandle == LLCORE_HTTP_HANDLE_INVALID)
    {
        return HttpCoroutineAdapter::buildImmediateErrorResult(request, url);
    }

    saveState(hhandle, request, handler);
    LLSD results = completion.wait();
    if (!lifetime.expired()) cleanState();

    return results;
}


LLSD HttpCoroutineAdapter::getAndSuspend(LLCore::HttpRequest::ptr_t request,
    const std::string & url,
    LLCore::HttpOptions::ptr_t options, LLCore::HttpHeaders::ptr_t headers)
{
    LLEventStream  replyPump(mAdapterName + "Reply", true);
    HttpCoroHandler::ptr_t httpHandler(new HttpCoroLLSDHandler(replyPump));

    return getAndSuspend_(request, url, options, headers, httpHandler);
}

LLSD HttpCoroutineAdapter::getRawAndSuspend(LLCore::HttpRequest::ptr_t request,
    const std::string & url,
    LLCore::HttpOptions::ptr_t options, LLCore::HttpHeaders::ptr_t headers)
{
    LLEventStream  replyPump(mAdapterName + "Reply", true);
    HttpCoroHandler::ptr_t httpHandler(new HttpCoroRawHandler(replyPump));

    return getAndSuspend_(request, url, options, headers, httpHandler);
}

LLSD HttpCoroutineAdapter::getJsonAndSuspend(LLCore::HttpRequest::ptr_t request,
    const std::string & url, LLCore::HttpOptions::ptr_t options, LLCore::HttpHeaders::ptr_t headers)
{
    LLEventStream  replyPump(mAdapterName + "Reply", true);
    HttpCoroHandler::ptr_t httpHandler(new HttpCoroJSONHandler(replyPump));

    return getAndSuspend_(request, url, options, headers, httpHandler);
}


LLSD HttpCoroutineAdapter::getAndSuspend_(LLCore::HttpRequest::ptr_t &request,
    const std::string & url,
    LLCore::HttpOptions::ptr_t &options, LLCore::HttpHeaders::ptr_t &headers,
    HttpCoroHandler::ptr_t &handler)
{
    const std::weak_ptr<char> lifetime = mLifetime;
    const LLSD busy = mCompletionBusy;
    HttpCompletionLease completion(request, handler, url);
    if (!completion || lifetime.expired()) return busy;
    checkDefaultHeaders(headers);

    // The HTTPCoroHandler does not self delete, so retrieval of a the contained
    // pointer from the smart pointer is safe in this case.
    LLCore::HttpHandle hhandle = request->requestGet(mPolicyId,
        url, options, headers, handler);

    if (hhandle == LLCORE_HTTP_HANDLE_INVALID)
    {
        return HttpCoroutineAdapter::buildImmediateErrorResult(request, url);
    }

    saveState(hhandle, request, handler);
    LLSD results = completion.wait();
    if (!lifetime.expired()) cleanState();

    return results;
}


LLSD HttpCoroutineAdapter::deleteAndSuspend(LLCore::HttpRequest::ptr_t request,
    const std::string & url,
    LLCore::HttpOptions::ptr_t options, LLCore::HttpHeaders::ptr_t headers)
{
    LLEventStream  replyPump(mAdapterName + "Reply", true);
    HttpCoroHandler::ptr_t httpHandler(new HttpCoroLLSDHandler(replyPump));

    return deleteAndSuspend_(request, url, options, headers, httpHandler);
}

LLSD HttpCoroutineAdapter::deleteJsonAndSuspend(LLCore::HttpRequest::ptr_t request,
    const std::string & url,
    LLCore::HttpOptions::ptr_t options, LLCore::HttpHeaders::ptr_t headers)
{
    LLEventStream  replyPump(mAdapterName + "Reply", true);
    HttpCoroHandler::ptr_t httpHandler(new HttpCoroJSONHandler(replyPump));

    return deleteAndSuspend_(request, url, options, headers, httpHandler);
}


LLSD HttpCoroutineAdapter::deleteAndSuspend_(LLCore::HttpRequest::ptr_t &request,
    const std::string & url, LLCore::HttpOptions::ptr_t &options,
    LLCore::HttpHeaders::ptr_t &headers, HttpCoroHandler::ptr_t &handler)
{
    const std::weak_ptr<char> lifetime = mLifetime;
    const LLSD busy = mCompletionBusy;
    HttpCompletionLease completion(request, handler, url);
    if (!completion || lifetime.expired()) return busy;

    checkDefaultHeaders(headers);
    // The HTTPCoroHandler does not self delete, so retrieval of a the contained
    // pointer from the smart pointer is safe in this case.
    LLCore::HttpHandle hhandle = request->requestDelete(mPolicyId,
        url, options, headers, handler);

    if (hhandle == LLCORE_HTTP_HANDLE_INVALID)
    {
        return HttpCoroutineAdapter::buildImmediateErrorResult(request, url);
    }

    saveState(hhandle, request, handler);
    LLSD results = completion.wait();
    if (!lifetime.expired()) cleanState();

    return results;
}

LLSD HttpCoroutineAdapter::patchAndSuspend(LLCore::HttpRequest::ptr_t request,
    const std::string & url, const LLSD & body,
    LLCore::HttpOptions::ptr_t options, LLCore::HttpHeaders::ptr_t headers)
{
    LLEventStream  replyPump(mAdapterName + "Reply", true);
    HttpCoroHandler::ptr_t httpHandler(new HttpCoroLLSDHandler(replyPump));

    return patchAndSuspend_(request, url, body, options, headers, httpHandler);
}


LLSD HttpCoroutineAdapter::patchAndSuspend_(LLCore::HttpRequest::ptr_t &request,
    const std::string & url, const LLSD & body,
    LLCore::HttpOptions::ptr_t &options, LLCore::HttpHeaders::ptr_t &headers,
    HttpCoroHandler::ptr_t &handler)
{
    const std::weak_ptr<char> lifetime = mLifetime;
    const LLSD busy = mCompletionBusy;
    HttpCompletionLease completion(request, handler, url);
    if (!completion || lifetime.expired()) return busy;

    checkDefaultHeaders(headers);

    // The HTTPCoroHandler does not self delete, so retrieval of a the contained
    // pointer from the smart pointer is safe in this case.
    LLCore::HttpHandle hhandle = requestPatchWithLLSD(request,
        mPolicyId, url, body, options, headers,
        handler);

    if (hhandle == LLCORE_HTTP_HANDLE_INVALID)
    {
        return HttpCoroutineAdapter::buildImmediateErrorResult(request, url);
    }

    saveState(hhandle, request, handler);
    LLSD results = completion.wait();
    if (!lifetime.expired()) cleanState();

    return results;
}

LLSD HttpCoroutineAdapter::copyAndSuspend(LLCore::HttpRequest::ptr_t request,
    const std::string & url, const std::string dest,
    LLCore::HttpOptions::ptr_t options, LLCore::HttpHeaders::ptr_t headers)
{
    LLEventStream  replyPump(mAdapterName + "Reply", true);
    HttpCoroHandler::ptr_t httpHandler(new HttpCoroLLSDHandler(replyPump));

    if (!headers)
        headers.reset(new LLCore::HttpHeaders);
    headers->append(HTTP_OUT_HEADER_DESTINATION, dest);

    return copyAndSuspend_(request, url, options, headers, httpHandler);
}


LLSD HttpCoroutineAdapter::copyAndSuspend_(LLCore::HttpRequest::ptr_t &request,
    const std::string & url,
    LLCore::HttpOptions::ptr_t &options, LLCore::HttpHeaders::ptr_t &headers,
    HttpCoroHandler::ptr_t &handler)
{
    const std::weak_ptr<char> lifetime = mLifetime;
    const LLSD busy = mCompletionBusy;
    HttpCompletionLease completion(request, handler, url);
    if (!completion || lifetime.expired()) return busy;

    checkDefaultHeaders(headers);

    // The HTTPCoroHandler does not self delete, so retrieval of a the contained
    // pointer from the smart pointer is safe in this case.
    //
    LLCore::HttpHandle hhandle = request->requestCopy(mPolicyId, url,
        options, headers, handler);

    if (hhandle == LLCORE_HTTP_HANDLE_INVALID)
    {
        return HttpCoroutineAdapter::buildImmediateErrorResult(request, url);
    }

    saveState(hhandle, request, handler);
    LLSD results = completion.wait();
    if (!lifetime.expired()) cleanState();

    return results;
}

LLSD HttpCoroutineAdapter::moveAndSuspend(LLCore::HttpRequest::ptr_t request,
    const std::string & url, const std::string dest,
    LLCore::HttpOptions::ptr_t options, LLCore::HttpHeaders::ptr_t headers)
{
    LLEventStream  replyPump(mAdapterName + "Reply", true);
    HttpCoroHandler::ptr_t httpHandler(new HttpCoroLLSDHandler(replyPump));

    if (!headers)
        headers.reset(new LLCore::HttpHeaders);
    headers->append(HTTP_OUT_HEADER_DESTINATION, dest);

    return moveAndSuspend_(request, url, options, headers, httpHandler);
}


LLSD HttpCoroutineAdapter::moveAndSuspend_(LLCore::HttpRequest::ptr_t &request,
    const std::string & url,
    LLCore::HttpOptions::ptr_t &options, LLCore::HttpHeaders::ptr_t &headers,
    HttpCoroHandler::ptr_t &handler)
{
    const std::weak_ptr<char> lifetime = mLifetime;
    const LLSD busy = mCompletionBusy;
    HttpCompletionLease completion(request, handler, url);
    if (!completion || lifetime.expired()) return busy;

    checkDefaultHeaders(headers);

    // The HTTPCoroHandler does not self delete, so retrieval of a the contained
    // pointer from the smart pointer is safe in this case.
    //
    LLCore::HttpHandle hhandle = request->requestMove(mPolicyId, url,
        options, headers, handler);

    if (hhandle == LLCORE_HTTP_HANDLE_INVALID)
    {
        return HttpCoroutineAdapter::buildImmediateErrorResult(request, url);
    }

    saveState(hhandle, request, handler);
    LLSD results = completion.wait();
    if (!lifetime.expired()) cleanState();

    return results;
}


void HttpCoroutineAdapter::checkDefaultHeaders(LLCore::HttpHeaders::ptr_t &headers)
{
    if (!headers)
        headers.reset(new LLCore::HttpHeaders);
    if (!headers->find(HTTP_OUT_HEADER_ACCEPT))
    {
        headers->append(HTTP_OUT_HEADER_ACCEPT, HTTP_CONTENT_LLSD_XML);
    }
    if (!headers->find(HTTP_OUT_HEADER_CONTENT_TYPE))
    {
        headers->append(HTTP_OUT_HEADER_CONTENT_TYPE, HTTP_CONTENT_LLSD_XML);
    }

    if (!headers->find("X-SecondLife-UDP-Listen-Port") && gMessageSystem)
    {
        headers->append("X-SecondLife-UDP-Listen-Port", llformat("%d", gMessageSystem->mPort));
    }
}


void HttpCoroutineAdapter::cancelSuspendedOperation()
{
    LLCore::HttpRequest::ptr_t request = mWeakRequest.lock();
    HttpCoroHandler::ptr_t handler = mWeakHandler.lock();
    if ((request) && (handler) && (mYieldingHandle != LLCORE_HTTP_HANDLE_INVALID))
    {
        const auto handle = mYieldingHandle;
        cleanState();
        try
        {
            request->requestCancel(handle, handler);
            LL_INFOS() << "Canceling yielding request!" << LL_ENDL;
        }
        catch (const std::bad_alloc&)
        {
            // The original request still owns a terminal completion. Do not
            // destroy that ownership or replay a write to recover cancellation.
            try
            {
                LL_WARNS("CoreHTTP") << "HTTP cancellation allocation failed; original completion remains pending" << LL_ENDL;
            }
            catch (const std::bad_alloc&) {}

        }
    }
}

void HttpCoroutineAdapter::saveState(LLCore::HttpHandle yieldingHandle,
    LLCore::HttpRequest::ptr_t &request, HttpCoroHandler::ptr_t &handler)
{
    mWeakRequest = request;
    mWeakHandler = handler;
    mYieldingHandle = yieldingHandle;
}

void HttpCoroutineAdapter::cleanState()
{
    mWeakRequest.reset();
    mWeakHandler.reset();
    mYieldingHandle = LLCORE_HTTP_HANDLE_INVALID;
}

/*static*/
LLSD HttpCoroutineAdapter::buildImmediateErrorResult(const LLCore::HttpRequest::ptr_t &request,
    const std::string &url)
{
    LLCore::HttpStatus status = request->getStatus();
    LL_WARNS("CoreHTTP") << "Error posting to host " << LLSafeLog::host(url) << " Status=" << status.getStatus() <<
        " type=" << status.getType() << LL_ENDL;

    // Mimic the status results returned from an http error that we had
    // to wait on
    LLSD httpresults = LLSD::emptyMap();

    HttpCoroHandler::writeStatusCodes(status, url, httpresults);
    // Every caller reaches this helper only after an invalid admission handle.
    // Keep that positive proof separate from a false/absent uncertainty marker.
    httpresults[HTTP_RESULTS_NOT_SUBMITTED] = true;

    LLSD errorres = LLSD::emptyMap();
    errorres["http_result"] = httpresults;

    return errorres;
}

/*static*/
LLCore::HttpStatus HttpCoroutineAdapter::getStatusFromLLSD(const LLSD &httpResults)
{
    LLCore::HttpStatus::type_enum_t type = static_cast<LLCore::HttpStatus::type_enum_t>(httpResults[HttpCoroutineAdapter::HTTP_RESULTS_TYPE].asInteger());
    short code = static_cast<short>(httpResults[HttpCoroutineAdapter::HTTP_RESULTS_STATUS].asInteger());

    auto status = LLCore::HttpStatus::fromCodeNoAlloc(type, code);
    // False/missing means unknown: it must never authorize a write retry.
    if (httpResults[HTTP_RESULTS_MAY_HAVE_BEEN_SENT].asBoolean())
        status.markMayHaveBeenSent();
    return status;
}

// BEGIN GENERIC HTTP SOURCE -- compiled verbatim by the CPU/fault fixture.
struct HttpCoroutineAdapter::GenericCallback : HttpCompletionWork
{
    static constexpr size_t COUNT_LIMIT = 64, BYTE_LIMIT = 8 * 1024 * 1024, OVERHEAD = 8192;
    struct Slot { bool reserved = false; std::shared_ptr<GenericCallback> owner; };
    struct Registry
    {
        std::mutex mutex;
        std::array<Slot, COUNT_LIMIT> slots;
        size_t bytes = 0;
        bool closed = false;
    };
    static Registry& registry() { static Registry value; return value; }
    static void release(size_t slot, size_t bytes) noexcept
    {
        std::shared_ptr<GenericCallback> owner;
        auto& state = registry();
        {
            std::lock_guard<std::mutex> lock(state.mutex);
            owner = std::move(state.slots[slot].owner);
            state.slots[slot].reserved = false;
            state.bytes -= bytes;
        } // destruct callback captures/adapter outside the registry lock
    }
    enum class Phase { Running, DrainNative, Ready, Retired };
    unsigned method;
    LLCore::HttpRequest::policy_t policy;
    std::string url;
    LLSD body, result, emergency;
    completionCallback_t success, failure;
    LLCore::HttpRequest::ptr_t request;
    HttpCoroutineAdapter::ptr_t adapter;
    LLCore::HttpOptions::ptr_t options;
    LLCore::HttpHandler::wptr_t nativeHandler;
    LLTempBoundListener shutdownListener;
    size_t slot = 0, charge = 0;
    Phase phase = Phase::Running;
    bool entered = false, callbackStarted = false, stopping = false;
    unsigned preparationFailures = 0;

    GenericCallback(unsigned verb, LLCore::HttpRequest::policy_t id, const std::string& target,
                    const LLSD& payload, const completionCallback_t& good, const completionCallback_t& bad)
        : method(verb), policy(id), url(target), body(payload), success(good), failure(bad) {}

    bool prepare()
    {
        LLSD codes = LLSD::emptyMap();
        auto status = LLCore::HttpStatus::fromCodeNoAlloc(LLCore::HttpStatus::LLCORE, LLCore::HE_BAD_ALLOC);
        if (method != 0) status.markMayHaveBeenSent();
        HttpCoroHandler::writeStatusCodes(status, std::string(), codes);
        codes[HTTP_RESULTS_NOT_SUBMITTED] = false; // source launch is not native no-send proof
        codes[HTTP_RESULTS_MESSAGE] = "Generic HTTP source error; outcome unknown and request not replayed";
        emergency[HTTP_RESULTS] = codes;
        request = std::make_shared<LLCore::HttpRequest>();
        adapter = std::make_shared<HttpCoroutineAdapter>("genericCallback", policy);
        options = std::make_shared<LLCore::HttpOptions>();
        options->setWantHeaders(true);
        const auto self = std::static_pointer_cast<GenericCallback>(shared_from_this());
        const std::weak_ptr<GenericCallback> weak = self;
        shutdownListener = LLEventPumps::instance().obtain("LLApp").listen(LLEventPump::ANONYMOUS,
            [weak](const LLSD& value)
            {
                if (value["status"].asStringRef() != "running")
                {
                    auto& state = registry();
                    { std::lock_guard<std::mutex> lock(state.mutex); state.closed = true; }
                    if (const auto context = weak.lock()) { context->stopping = true; context->post(); }
                }
                return false;
            });
        if (gMessageSystem && gMessageSystem->initializeTransportMainWakeOnMain())
            mWake = gMessageSystem->transportMainWakeOnMain();
        if (!sCompletionLane) sCompletionLane = std::make_shared<HttpCompletionLane>();
        return sCompletionLane->admit(self);
    }

    void finish() noexcept
    {
        if (phase == Phase::Retired) return;
        phase = Phase::Retired;
        shutdownListener.disconnect();
        retire();
        release(slot, charge);
    }

    void service() override
    {
        if (phase == Phase::Running || phase == Phase::Retired) return;
        try
        {
            if (phase == Phase::DrainNative)
            {
                // An unwind retired the coroutine's original result listener.
                // Keep source/body/callbacks until its native handler is released
                // by the real terminal update, or explicit application shutdown.
                if (!nativeHandler.expired() && !stopping)
                {
                    request->update(0);
                    if (!nativeHandler.expired())
                    { mDue = Clock::now() + std::chrono::milliseconds(20); post(false); return; }
                }
                result = emergency;
                phase = Phase::Ready;
                try { LL_WARNS("CoreHTTP") << "Generic HTTP source failed; terminal/shutdown outcome unknown; no replay" << LL_ENDL; }
                catch (...) {}

            }
            const LLSD& codes = static_cast<const LLSD&>(result)[HTTP_RESULTS];
            const bool ok = bool(getStatusFromLLSD(codes));
            const auto& callback = ok ? success : failure;
            callbackStarted = true; // commit immediately before USER callback entry
            if (callback) callback(ok ? result : codes);
        }
        catch (...)
        {
            if (!callbackStarted)
            {
                if (phase == Phase::DrainNative && !nativeHandler.expired() && !stopping)
                { mDue = Clock::now() + std::chrono::milliseconds(20); post(false); return; }
                if (++preparationFailures < 3)
                { mDue = Clock::now() + std::chrono::milliseconds(20); post(false); return; }
                callbackStarted = true;
                try { if (failure) failure(static_cast<const LLSD&>(emergency)[HTTP_RESULTS]); }
                catch (...) {} // already entered: never dispatch a second callback
            }
            try { LL_WARNS("CoreHTTP") << "Generic HTTP source callback/preparation failed; no replay" << LL_ENDL; }
            catch (...) {}
        }
        finish();
    }
};

LLAdmission HttpCoroutineAdapter::tryGenericCallback(unsigned method, const std::string& url,
    LLCore::HttpRequest::policy_t policyId, const LLSD& body,
    const completionCallback_t& success, const completionCallback_t& failure, size_t callbackBytes)
{
    using Context = GenericCallback;
    if (!on_main_thread() || LLCoros::wasDeleted()) return LLAdmission::refused(LLAdmission::Code::Closed);
    if (!LLCoros::instanceExists()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (!LLCore::HttpService::instanceOf() || LLCore::HttpService::getState() != LLCore::HttpService::RUNNING)
        return LLAdmission::refused(LLAdmission::Code::Unavailable);
    size_t payload = 0;
    if (method > 2 || url.empty()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (!body.retainedBytes(Context::BYTE_LIMIT, payload) || payload > Context::BYTE_LIMIT - Context::OVERHEAD ||
        url.capacity() >= Context::BYTE_LIMIT - Context::OVERHEAD - payload ||
        callbackBytes > Context::BYTE_LIMIT - Context::OVERHEAD - payload - url.capacity() - 1)
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    const size_t charge = Context::OVERHEAD + payload + url.capacity() + 1 + callbackBytes;
    size_t slot = Context::COUNT_LIMIT;
    auto& state = Context::registry();
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        if (state.closed) return LLAdmission::refused(LLAdmission::Code::Closed);
        if (charge > Context::BYTE_LIMIT - state.bytes) return LLAdmission::refused(LLAdmission::Code::Busy);
        for (size_t index = 0; index != state.slots.size(); ++index)
            if (!state.slots[index].reserved) { slot = index; break; }
        if (slot == Context::COUNT_LIMIT) return LLAdmission::refused(LLAdmission::Code::Busy);
        state.slots[slot].reserved = true;
        state.bytes += charge;
    }
    std::shared_ptr<Context> context;
    try
    {
        // Count and declared retained bytes are reserved BEFORE capture copies,
        // request/adapter setup, callable conversion, stack or registry allocation.
        context = std::make_shared<Context>(method, policyId, url, body, success, failure);
        context->slot = slot; context->charge = charge;
        { std::lock_guard<std::mutex> lock(state.mutex); state.slots[slot].owner = context; }
        if (!context->prepare())
        { context->finish(); return LLAdmission::refused(LLAdmission::Code::Busy); }
        const auto launch = LLCoros::instance().tryLaunch("genericHttpCallback", [context] { genericCallbackCoro(context); });
        if (launch.status == LLCoros::LaunchStatus::Started || context->entered) return LLAdmission::admitted();
        context->finish();
        return LLAdmission::refused(launch.status == LLCoros::LaunchStatus::NotStartedAllocation ?
            LLAdmission::Code::AllocationDeferred : LLAdmission::Code::Unavailable);
    }
    catch (const std::bad_alloc&)
    {
        if (context && context->entered) return LLAdmission::admitted();
        if (context) context->finish(); else Context::release(slot, charge);
        return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
    }
    catch (...)
    {
        if (context && context->entered) return LLAdmission::admitted();
        if (context) context->finish(); else Context::release(slot, charge);
        return LLAdmission::refused(LLAdmission::Code::Unavailable);
    }
}

void HttpCoroutineAdapter::genericCallbackCoro(const std::shared_ptr<GenericCallback>& context) noexcept
{
    context->entered = true;
    try
    {
        switch (context->method)
        {
        case 0: context->result = context->adapter->getAndSuspend(context->request, context->url, context->options); break;
        case 1: context->result = context->adapter->postAndSuspend(context->request, context->url, context->body, context->options); break;
        case 2: context->result = context->adapter->deleteAndSuspend(context->request, context->url, context->options); break;
        }
        context->phase = GenericCallback::Phase::Ready;
    }
    catch (...)
    {
        // saveState is scalar/refcount-only immediately after native submission.
        // If a submitted coroutine unwinds, its core operation still owns this
        // handler. Observe its release; never restart the HTTP body to recover.
        context->nativeHandler = context->adapter->mWeakHandler;
        context->phase = GenericCallback::Phase::DrainNative;
    }
    context->post();
}

LLAdmission HttpCoroutineAdapter::tryCallbackHttpGet(const std::string& url, LLCore::HttpRequest::policy_t policyId,
    const completionCallback_t& success, const completionCallback_t& failure, size_t callbackBytes)
{ return tryGenericCallback(0, url, policyId, LLSD(), success, failure, callbackBytes); }
LLAdmission HttpCoroutineAdapter::tryCallbackHttpPost(const std::string& url, LLCore::HttpRequest::policy_t policyId, const LLSD& body,
    const completionCallback_t& success, const completionCallback_t& failure, size_t callbackBytes)
{ return tryGenericCallback(1, url, policyId, body, success, failure, callbackBytes); }
LLAdmission HttpCoroutineAdapter::tryCallbackHttpDel(const std::string& url, LLCore::HttpRequest::policy_t policyId,
    const completionCallback_t& success, const completionCallback_t& failure, size_t callbackBytes)
{ return tryGenericCallback(2, url, policyId, LLSD(), success, failure, callbackBytes); }

namespace
{
void genericLocalRefusal(const LLAdmission& admission, const HttpCoroutineAdapter::completionCallback_t& failure) noexcept
{
    if (admission.accepted()) return;
    LLSD codes;
    try
    {
        HttpCoroHandler::writeStatusCodes(LLCore::HttpStatus::fromCodeNoAlloc(LLCore::HttpStatus::LLCORE,
            admission.code() == LLAdmission::Code::AllocationDeferred ? LLCore::HE_BAD_ALLOC : LLCore::HE_QUEUE_FULL), std::string(), codes);
        codes[HttpCoroutineAdapter::HTTP_RESULTS_NOT_SUBMITTED] = true;
        codes[HttpCoroutineAdapter::HTTP_RESULTS_MESSAGE] = "Local generic HTTP admission refused; coroutine never started";
    }
    catch (...) { codes = LLSD(); }
    try { LL_WARNS("CoreHTTP") << "Local generic HTTP admission refused; code=" << int(admission.code()) << LL_ENDL; }
    catch (...) {}
    // Deliberately outside every source/lane lock. Entry is one-shot even when
    // the user's callback throws or allocates; no destructor invokes it again.
    try { if (failure) failure(codes); } catch (...) {}
}
void genericLogSuccess(const LLSD&) { LL_INFOS("CoreHTTP") << "Generic HTTP completed" << LL_ENDL; }
void genericLogFailure(const LLSD&) { LL_WARNS("CoreHTTP") << "Generic HTTP failed or was locally refused" << LL_ENDL; }
}
void HttpCoroutineAdapter::reportCallbackHttpRefusal(const LLAdmission& admission,
    const completionCallback_t& failure) noexcept
{ genericLocalRefusal(admission, failure); }
void HttpCoroutineAdapter::callbackHttpGet(const std::string& url, LLCore::HttpRequest::policy_t policyId,
    const completionCallback_t& success, const completionCallback_t& failure, size_t callbackBytes)
{ genericLocalRefusal(tryCallbackHttpGet(url, policyId, success, failure, callbackBytes), failure); }
void HttpCoroutineAdapter::callbackHttpPost(const std::string& url, LLCore::HttpRequest::policy_t policyId, const LLSD& body,
    const completionCallback_t& success, const completionCallback_t& failure, size_t callbackBytes)
{ genericLocalRefusal(tryCallbackHttpPost(url, policyId, body, success, failure, callbackBytes), failure); }
void HttpCoroutineAdapter::callbackHttpDel(const std::string& url, LLCore::HttpRequest::policy_t policyId,
    const completionCallback_t& success, const completionCallback_t& failure, size_t callbackBytes)
{ genericLocalRefusal(tryCallbackHttpDel(url, policyId, success, failure, callbackBytes), failure); }

void HttpCoroutineAdapter::messageHttpGet(const std::string& url, const std::string& success, const std::string& failure)
{
    // The old message text was already omitted for privacy. Stateless logging
    // callbacks retain neither the capability URL nor arbitrary message graphs.
    callbackHttpGet(url, success.empty() ? completionCallback_t() : completionCallback_t(&genericLogSuccess),
                    failure.empty() ? completionCallback_t() : completionCallback_t(&genericLogFailure), 0);
}
void HttpCoroutineAdapter::messageHttpPost(const std::string& url, const LLSD& body, const std::string& success, const std::string& failure)
{
    callbackHttpPost(url, body, success.empty() ? completionCallback_t() : completionCallback_t(&genericLogSuccess),
                    failure.empty() ? completionCallback_t() : completionCallback_t(&genericLogFailure), 0);
}
// END GENERIC HTTP SOURCE




} // end namespace LLCoreHttpUtil

