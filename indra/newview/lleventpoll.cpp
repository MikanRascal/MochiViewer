/**
 * @file lleventpoll.cpp
 * @brief Implementation of the LLEventPoll class.
 *
 * $LicenseInfo:firstyear=2006&license=viewerlgpl$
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
#include "lleventpoll.h"
#include "llnetworkmetrics.h"
#include "llappviewer.h"
#include "llsdserialize.h"
#include "message.h"
#include "lltransportmainwake.h"
#include "llcorehttputil.h"
#include "httpresponse.h"
#include "bufferstream.h"
#include "workqueue.h"
#include "llrand.h"
#include <new>
#include <array>
#include <algorithm>
#include <chrono>

namespace LLEventPolling
{
namespace Details
{
    // Retain stopped clients until both their POST and cancellation replies
    // have drained. Destroying HttpRequest earlier can strand a reply queue.
    static std::array<std::shared_ptr<LLEventPollImpl>, 1024> sPolls;
    static size_t sPollCursor = 0;
    static std::unique_ptr<LL::WorkQueue> sCapabilityWork;

    static LL::WorkQueue* capabilityWork() noexcept
    {
        if (!sCapabilityWork)
        {
            try { sCapabilityWork = std::make_unique<LL::WorkQueue>("sim-capabilities", 1024, false); }
            catch (const std::bad_alloc&) { return nullptr; }
        }
        return sCapabilityWork.get();
    }

    static bool messagingAvailable() noexcept
    {
        return gMessageSystem && !gDisconnected && !gDoDisconnect
            && !messagingTeardownPendingOnMain();
    }

    static double steadySeconds() noexcept
    {
        return LLNetworkMetrics::nowUsec() * .000001;
    }

    // Observe numeric status fields; constructing HttpStatus temporaries for
    // comparison would allocate. This helper never feeds request policy.
    static LLNetworkMetrics::PollEnd classifyPollEnd(const LLCore::HttpStatus& status, const LLSD& result)
    {
        const auto type = status.getType();
        if (type == LLCore::HttpStatus::EXT_CURL_EASY && status.getStatus() == CURLE_OPERATION_TIMEDOUT)
            return LLNetworkMetrics::PollEnd::Timeout;
        if (type == HTTP_BAD_GATEWAY)
            return LLNetworkMetrics::PollEnd::Http502;
        if (type == HTTP_GATEWAY_TIME_OUT)
            return LLNetworkMetrics::PollEnd::Http504;
        if (type == HTTP_OK && status && result["events"].isArray())
            return result["events"].size() ? LLNetworkMetrics::PollEnd::Events200 : LLNetworkMetrics::PollEnd::Empty200;
        return LLNetworkMetrics::PollEnd::Other;
    }

    enum class CapabilityDispatch { Handled, Retry, AllocationRetry, Failed };
    struct PendingCapability;
    static std::shared_ptr<PendingCapability> sBlockedCapability;

    // One POST and one cancellation token per client, one retained response,
    // one unacknowledged batch and at most one queued event. Worker notification
    // retains only the native wake.
    class LLEventPollImpl: public std::enable_shared_from_this<LLEventPollImpl>
    {
    public:
        explicit LLEventPollImpl(const LLHost& sender);
        ~LLEventPollImpl();
        void start(const std::string& url);
        void stop();
        void serviceReply();
        void completed(const void* token, LLCore::HttpHandle handle, LLCore::HttpResponse* response);
        void cancelCompleted(const void* token, LLCore::HttpHandle handle) noexcept;
        static CapabilityDispatch handleMessage(const std::string& sender_ip, const LLSD& content);
        bool stopped() const noexcept { return mSchedule.stopped(); }
        bool retired() const noexcept
        {
            return stopped() && !mSchedule.inFlight() &&
                !mCancelToken && !mResponse;
        }

    private:
        void finish(LLNetworkMetrics::PollCancel reason);
        void cancelRequest();
        void recover(int type, int code);
        void backpressure(const char* reason);
        void recordEnd(const LLCore::HttpStatus& status, const LLSD& result);
        void consumeResponse();
        void advanceDelivery();
        void post();
        void releaseResponse() noexcept;

        PollSchedule mSchedule;
        LLNetworkMetrics::Poll mMetrics;
        LLCore::HttpRequest::ptr_t mHttpRequest;
        LLCore::HttpRequest::policy_t mHttpPolicy;
        LLCore::HttpOptions::ptr_t mOptions;
        LLCore::HttpHeaders::ptr_t mHeaders;
        LLCore::HttpHandle mHandle = LLCORE_HTTP_HANDLE_INVALID;
        LLCore::HttpHandle mCancelHandle = LLCORE_HTTP_HANDLE_INVALID;
        const void* mPostToken = nullptr;
        const void* mCancelToken = nullptr;
        LLCore::HttpResponse* mResponse = nullptr;
        std::string mUrl;
        std::string mSenderIp;
        uint64_t mLoginGeneration = 0;
        uint64_t mEndedUsec = 0;
        bool mEndRecorded = true;
        bool mResponseDeferred = false;
        bool mWatchdogCancel = false;
        bool mDeliveryBlocked = false;
        bool mBlockedLogged = false;
        unsigned mAllocationAttempts = 0;
        LLSD mAcknowledge;
        LLSD mBatch;
        size_t mNextEvent = 0;
        std::shared_ptr<PendingCapability> mPending;
    };

    struct PendingCapability: CapabilityCompletion
    {
        std::weak_ptr<LLEventPollImpl> poll;
        std::string sender;
        LLSD message;
        uint64_t loginGeneration = 0;
        unsigned allocationAttempts = 0;
        double retryAt = 0.;
    };

    // Reservation refusal retains the head. Admission is never completion,
    // including generation zero when the transport experiment is inactive.
    static bool dispatchCapability(const std::shared_ptr<PendingCapability>& item)
    {
        if (item->done || item->failed) return true;
        const auto poll = item->poll.lock();
        if (!poll || poll->stopped() || !messagingAvailable() ||
            item->loginGeneration != gMessageSystem->transportLoginGenerationOnMain())
        { item->failed = true; return true; }
        if (steadySeconds() < item->retryAt) return false;
        try
        {
            const auto result = LLEventPollImpl::handleMessage(item->sender, item->message);
            if (result == CapabilityDispatch::AllocationRetry)
            {
                // Preparation has no handler effects and is safe to retry.
                // After the bounded budget, shed the local event reference,
                // keep the server unacked, and surface explicit backpressure.
                if (++item->allocationAttempts < 3)
                {
                    item->retryAt = steadySeconds() + .5 * item->allocationAttempts;
                    return false;
                }
                item->failed = true;
                item->message = LLSD();
                return true;
            }
            if (result == CapabilityDispatch::Retry) return false;
            if (result == CapabilityDispatch::Failed || !messagingAvailable() ||
                item->loginGeneration != gMessageSystem->transportLoginGenerationOnMain())
            { item->failed = true; return true; }
            item->done = true;
        }
        catch (...)
        {
            item->failed = true; // effects may be partial: no blind replay or ack
        }
        return true;
    }

    class PollReply final: public LLCore::HttpHandler
    {
    public:
        explicit PollReply(std::weak_ptr<LLEventPollImpl> poll): mPoll(std::move(poll)) {}
        void onCompleted(LLCore::HttpHandle handle, LLCore::HttpResponse* response) override
        {
            // HttpRequest::update delivers on main. Store only; never run a
            // message handler (or parser) inside the reply callback.
            if (const auto poll = mPoll.lock()) poll->completed(this, handle, response);
        }
    private:
        std::weak_ptr<LLEventPollImpl> mPoll;
    };

    class PollCancelReply final: public LLCore::HttpHandler
    {
    public:
        explicit PollCancelReply(std::weak_ptr<LLEventPollImpl> poll): mPoll(std::move(poll)) {}
        void onCompleted(LLCore::HttpHandle handle, LLCore::HttpResponse*) override
        {
            if (const auto poll = mPoll.lock()) poll->cancelCompleted(this, handle);
        }
    private:
        std::weak_ptr<LLEventPollImpl> mPoll;
    };

    LLEventPollImpl::LLEventPollImpl(const LLHost& sender):
        mHttpRequest(new LLCore::HttpRequest),
        mHttpPolicy(LLAppViewer::instance()->getAppCoreHttp().getPolicy(LLAppCoreHttp::AP_LONG_POLL)),
        mSenderIp(sender.getIPandPort())
    {
    }

    LLEventPollImpl::~LLEventPollImpl()
    {
        releaseResponse();
    }

    CapabilityDispatch LLEventPollImpl::handleMessage(const std::string& sender_ip, const LLSD& content)
    {
        LL_PROFILE_ZONE_SCOPED_CATEGORY_APP;
        std::string msg_name;
        LLSD message;
        LLPointer<LLSimpleResponse> response;
        try
        {
            msg_name = content["message"].asString();
            message["sender"] = sender_ip;
            message["body"] = content["body"];
            response = LLSimpleResponse::create();
        }
        catch (const std::bad_alloc&)
        {
            return CapabilityDispatch::AllocationRetry;
        }

        // From this boundary on, allocation failure can follow partial effects.
        // dispatchCapability marks that outcome failed; it must never replay.
        LLMessageSystem::dispatch(msg_name, message, response);
        if (response->mCode == 503 && response->mMessage == "Transport peer admission full") return CapabilityDispatch::Retry;
        if (response->mCode == 503 && response->mMessage == "Messaging unavailable") return CapabilityDispatch::Failed;
        return CapabilityDispatch::Handled;
    }

    void LLEventPollImpl::start(const std::string& url)
    {
        if (url.empty()) { mSchedule.stop(); return; }
        mUrl = url;
        mLoginGeneration = gMessageSystem ? gMessageSystem->transportLoginGenerationOnMain() : 0;
        if (gMessageSystem && gMessageSystem->initializeTransportMainWakeOnMain())
        {
            const auto wake = gMessageSystem->transportMainWakeOnMain();
            if (wake)
            {
                try { mHttpRequest->setReplyNotifier([wake]() noexcept { wake->signal(); }); }
                catch (const std::bad_alloc&) {} // existing frame service remains available
            }
        }
        for (auto& entry : sPolls)
        {
            if (!entry)
            {
                entry = shared_from_this();
                serviceReply();
                return;
            }
        }
        // Fixed admission bound; never start a request we cannot service.
        mDeliveryBlocked = true;
        backpressure("service registry full");
    }

    void LLEventPollImpl::releaseResponse() noexcept
    {
        if (mResponse) { mResponse->release(); mResponse = nullptr; }
        mResponseDeferred = false;
    }

    void LLEventPollImpl::finish(LLNetworkMetrics::PollCancel reason)
    {
        if (stopped()) return;
        LLNetworkMetrics::pollCancel(reason);
        mSchedule.stop(); // invalidate endpoint before requesting cancellation
        try { cancelRequest(); }
        catch (const std::bad_alloc&) {} // total timeout still retires the POST
    }

    void LLEventPollImpl::cancelRequest()
    {
        if (mHandle == LLCORE_HTTP_HANDLE_INVALID || mCancelToken) return;
        auto reply = std::make_shared<PollCancelReply>(weak_from_this());
        mCancelToken = reply.get();
        try { mCancelHandle = mHttpRequest->requestCancel(mHandle, reply); }
        catch (const std::bad_alloc&)
        {
            // The legacy API can throw while creating a handle after enqueue.
            // Keep this logical token until its correlated completion; never
            // issue another cancel or POST on an uncertain admission.
            backpressure("cancellation admission uncertain");
            return;
        }
        if (mCancelHandle == LLCORE_HTTP_HANDLE_INVALID) mCancelToken = nullptr;
    }

    void LLEventPollImpl::cancelCompleted(const void* token, LLCore::HttpHandle handle) noexcept
    {
        // A cancellation acknowledgement never frees the live POST slot.
        if (token != mCancelToken ||
            (mCancelHandle != LLCORE_HTTP_HANDLE_INVALID && handle != mCancelHandle)) return;
        mCancelHandle = LLCORE_HTTP_HANDLE_INVALID;
        mCancelToken = nullptr;
    }

    void LLEventPollImpl::stop()
    {
        finish(messagingAvailable() ? LLNetworkMetrics::PollCancel::Explicit : LLNetworkMetrics::PollCancel::Shutdown);
    }

    void LLEventPollImpl::recordEnd(const LLCore::HttpStatus& status, const LLSD& result)
    {
        if (mEndRecorded) return;
        LLNetworkMetrics::pollEnd(mMetrics, classifyPollEnd(status, result), mEndedUsec);
        mEndRecorded = true;
    }

    void LLEventPollImpl::completed(const void* token, LLCore::HttpHandle handle, LLCore::HttpResponse* response)
    {
        if (token != mPostToken || !mSchedule.inFlight() ||
            (mHandle != LLCORE_HTTP_HANDLE_INVALID && handle != mHandle)) return;
        mWatchdogCancel = mSchedule.cancelPending();
        mPostToken = nullptr;
        mBlockedLogged = false;
        mHandle = LLCORE_HTTP_HANDLE_INVALID;
        mSchedule.end();
        mSchedule.exited();
        mEndedUsec = LLNetworkMetrics::nowUsec();
        mEndRecorded = false;
        mResponseDeferred = false;
        response->addRef();
        mResponse = response;
    }

    void LLEventPollImpl::recover(int type, int code)
    {
        if (mSchedule.error(steadySeconds(), ll_frand()))
        {
            try
            {
                LL_WARNS("LLEventPollImpl") << "Event poll outage; bounded recovery, status type="
                    << type << " code=" << code << LL_ENDL;
            }
            catch (const std::bad_alloc&) {} // logging cannot turn pressure into a crash
        }
    }

    void LLEventPollImpl::backpressure(const char* reason)
    {
        if (mBlockedLogged) return;
        mBlockedLogged = true;
        try
        {
            LL_WARNS("LLEventPollImpl") << "Event poll backpressure: " << reason
                << "; batch remains unacknowledged" << LL_ENDL;
        }
        catch (const std::bad_alloc&) {}
    }

    void LLEventPollImpl::consumeResponse()
    {
        const auto status = mResponse->getStatus();
        const bool canceled = status.getType() == LLCore::HttpStatus::LLCORE && status.getStatus() == LLCore::HE_OP_CANCELED;
        const bool notFound = status.getType() == HTTP_NOT_FOUND;
        if (notFound || (canceled && !mWatchdogCancel))
        {
            recordEnd(status, LLSD());
            finish(notFound ?
                LLNetworkMetrics::PollCancel::Http404 : LLNetworkMetrics::PollCancel::Explicit);
            releaseResponse();
            return;
        }
        const auto kind = classifyPollEnd(status, LLSD());
        if (kind == LLNetworkMetrics::PollEnd::Timeout || kind == LLNetworkMetrics::PollEnd::Http502 ||
            kind == LLNetworkMetrics::PollEnd::Http504)
        {
            recordEnd(status, LLSD());
            releaseResponse();
            mSchedule.quiet(steadySeconds());
            return;
        }
        // Agni drops an idle held poll without a quiet reply: the keep-alive
        // dies under it (the core then refuses to resend the POST and reports
        // CURLE_ABORTED_BY_CALLBACK) or the region answers 500. After a real
        // hold that is an idle end, and re-polling is safe: the POST carries
        // the same acknowledgement, so the region replays any unacked batch.
        // A fast failure is still an outage and keeps the backoff.
        const bool dropped = (status.getType() == LLCore::HttpStatus::EXT_CURL_EASY &&
                              status.getStatus() == CURLE_ABORTED_BY_CALLBACK) ||
                             status.getType() == HTTP_INTERNAL_SERVER_ERROR;
        if (dropped && !mWatchdogCancel && mSchedule.held(steadySeconds()))
        {
            recordEnd(status, LLSD());
            releaseResponse();
            mSchedule.quiet(steadySeconds());
            return;
        }
        if (!status)
        {
            recordEnd(status, LLSD());
            releaseResponse();
            // The watchdog already owns this recovery delay. Counting its
            // cancellation completion again would stack two backoff windows.
            if (!mWatchdogCancel) recover(int(status.getType()), status.getStatus());
            return;
        }
        // Bound retained batch size and parser nesting. An oversized response
        // is explicit backpressure and stays unacked, never silently dropped.
        constexpr size_t MaxResponseBytes = 8 * 1024 * 1024;
        if (mResponse->getBodySize() > MaxResponseBytes)
        {
            recordEnd(status, LLSD());
            mDeliveryBlocked = true;
            releaseResponse();
            return;
        }
        LLSD result;
        auto* body = mResponse->getBody();
        bool parsed = false;
        if (body)
        {
            LLCore::BufferArrayStream stream(body);
            LLPointer<LLSDXMLParser> parser = new LLSDXMLParser(false);
            parsed = parser->parse(stream, result, MaxResponseBytes, 64) != LLSDParser::PARSE_FAILURE;
        }
        recordEnd(status, result);
        if (!parsed || !result.isMap() || !result["events"].isArray() ||
            !result.has("id") || result["id"].isUndefined())
        {
            releaseResponse();
            recover(499, 0);
            return;
        }
        if (result["events"].size() > 4096)
        {
            mDeliveryBlocked = true;
            releaseResponse();
            return;
        }
        mSchedule.quiet(steadySeconds());
        // A repeated acknowledged batch must not apply a second time. While a
        // batch is pending we never issue a POST, so its accepted prefix cannot
        // be replayed by watchdog recovery or queue backpressure either.
        if (result["id"] != mAcknowledge)
        {
            mBatch = result;
            mNextEvent = 0;
        }
        releaseResponse();
        mAllocationAttempts = 0;
    }

    void LLEventPollImpl::advanceDelivery()
    {
        if (mBatch.isUndefined() || mDeliveryBlocked) return;
        if (mPending)
        {
            if (mPending->failed)
            {
                mDeliveryBlocked = true;
                mPending.reset();
                mBatch = LLSD(); // server owns the unacked batch; never replay locally
                return;
            }
            if (!mPending->acknowledgeable()) return;
            mPending.reset();
            ++mNextEvent;
        }
        const LLSD& events = mBatch["events"];
        if (mNextEvent == static_cast<size_t>(events.size()))
        {
            mAcknowledge = mBatch["id"];
            mBatch = LLSD();
            return;
        }
        const LLSD& event = events[static_cast<LLSD::Integer>(mNextEvent)];
        if (!event.has("message"))
        {
            // Malformed event cannot be acknowledged as successfully applied.
            mDeliveryBlocked = true;
            return;
        }
        auto item = std::make_shared<PendingCapability>();
        item->poll = weak_from_this();
        item->sender = mSenderIp;
        item->message = event;
        item->loginGeneration = mLoginGeneration;
        if (auto* queue = capabilityWork())
        {
            if (queue->tryPost([item]()
                {
                    if (!dispatchCapability(item)) sBlockedCapability = item;
                }))
            {
                mPending = item;
                mBlockedLogged = false;
                if (const auto wake = gMessageSystem->transportMainWakeOnMain()) wake->signal();
                return;
            }
        }
        // A refused admission retains the batch/cursor and applies nothing.
        backpressure("main capability lane full");
        mSchedule.error(steadySeconds(), ll_frand());
    }

    void LLEventPollImpl::post()
    {
        // Retire cancellation commands before reusing a request slot, even
        // when its original POST completion happened to arrive first.
        if (mCancelToken) return;
        const double now = steadySeconds();
        if (!mSchedule.launch(now)) return;
        try
        {
            if (!mOptions)
            {
                LLCore::HttpOptions::ptr_t options(new LLCore::HttpOptions);
                options->setRetries(0);
                options->setUseRetryAfter(false);
                options->setFollowRedirects(false);
                // Conservative protocol-compatible provisional total, NOT a
                // measured simulator hold. Connect/total remain independent.
                options->setTimeout(10);
                options->setTransferTimeout(PollSchedule::TotalTimeout);
                mOptions = options;
            }
            if (!mHeaders)
            {
                LLCore::HttpHeaders::ptr_t headers(new LLCore::HttpHeaders);
                headers->append(HTTP_OUT_HEADER_CONTENT_TYPE, HTTP_CONTENT_LLSD_XML);
                headers->append(HTTP_OUT_HEADER_ACCEPT, HTTP_CONTENT_LLSD_XML);
                mHeaders = headers;
            }
            LLSD request;
            request["ack"] = mAcknowledge;
            request["done"] = false;
            LLCore::BufferArray::ptr_t body(new LLCore::BufferArray);
            LLCore::BufferArrayStream stream(body.get());
            LLSDSerialize::toXML(request, stream);
            if (!stream.good()) throw std::bad_alloc();
            auto reply = std::make_shared<PollReply>(weak_from_this());
            mPostToken = reply.get();
            LLNetworkMetrics::pollStart(mMetrics, LLNetworkMetrics::nowUsec());
            mSchedule.begin(now);
            try
            {
                mHandle = mHttpRequest->requestPost(mHttpPolicy, mUrl, body.get(), mOptions, mHeaders, reply);
            }
            catch (const std::bad_alloc&)
            {
                // Submission may have committed before handle creation threw.
                // A completion carrying this reply token resolves acceptance;
                // until then the single-flight slot remains backpressured.
                backpressure("POST admission uncertain");
                return;
            }
            if (mHandle == LLCORE_HTTP_HANDLE_INVALID)
            {
                mPostToken = nullptr; // explicit failure is known not admitted
                mSchedule.end();
                mSchedule.exited();
                mEndedUsec = LLNetworkMetrics::nowUsec();
                mEndRecorded = false;
                recordEnd(mHttpRequest->getStatus(), LLSD());
                recover(int(mHttpRequest->getStatus().getType()), mHttpRequest->getStatus().getStatus());
            }
        }
        catch (const std::bad_alloc&)
        {
            // Only local preparation reaches this catch. Submission uncertainty
            // is retained above and must never be mistaken for an unsent POST.
            mSchedule.end();
            mSchedule.exited();
            recover(LLCore::HttpStatus::LLCORE, LLCore::HE_BAD_ALLOC);
        }
    }

    void LLEventPollImpl::serviceReply()
    {
        // Even a stopped poll must retire an already queued original reply.
        mHttpRequest->update(1L);
        if (stopped())
        {
            if (mResponse) recordEnd(mResponse->getStatus(), LLSD());
            releaseResponse();
            return;
        }
        if (!messagingAvailable() || mLoginGeneration != gMessageSystem->transportLoginGenerationOnMain())
        {
            if (mResponse) recordEnd(mResponse->getStatus(), LLSD());
            releaseResponse();
            finish(LLNetworkMetrics::PollCancel::Shutdown);
            return;
        }
        const double now = steadySeconds();
        if (mSchedule.watchdog(now))
        {
            try { cancelRequest(); }
            catch (const std::bad_alloc&) {} // keep original handle occupied
            recover(LLCore::HttpStatus::LLCORE, LLCore::HE_OP_CANCELED);
        }
        // A fresh response can prove a watchdog outage quiet, so classify it
        // before honoring the recovery deadline. Only a previously failed
        // allocation defers response preparation itself until that deadline.
        if (mSchedule.delay(now) > 0. && (!mResponse || mResponseDeferred)) return;
        try
        {
            if (mResponse) consumeResponse();
            if (stopped()) return;
            advanceDelivery();
            if (mDeliveryBlocked)
            {
                backpressure("handler or response refused");
                return;
            }
            if (!mResponse && mBatch.isUndefined()) post();
        }
        catch (const std::bad_alloc&)
        {
            // Parsing and lane admission precede handler effects. Retain the
            // batch/cursor. Only an entirely undispatched raw reply is safe to
            // discard locally and rederive from the server's unacked queue.
            mResponseDeferred = mResponse != nullptr;
            if (++mAllocationAttempts >= 3 && mResponse)
            {
                recordEnd(mResponse->getStatus(), LLSD());
                releaseResponse();
                mAllocationAttempts = 0;
            }
            recover(LLCore::HttpStatus::LLCORE, LLCore::HE_BAD_ALLOC);
        }
    }
}
}

void LLEventPoll::serviceMainThread(unsigned budgetUsec)
{
    using namespace LLEventPolling::Details;
    static bool servicing = false;
    if (servicing || !budgetUsec) return;
    struct ServiceScope
    {
        bool& active;
        explicit ServiceScope(bool& value) : active(value) { active = true; }
        ~ServiceScope() { active = false; }
    } scope(servicing);
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::microseconds(std::min(budgetUsec, 2000u));
    if (sBlockedCapability)
    {
        if (dispatchCapability(sBlockedCapability)) sBlockedCapability.reset();
    }
    // Drain older events before collecting newer HTTP replies. Each poll retains
    // response order; shared lane admission is FIFO across polls.
    if (sCapabilityWork)
    {
        for (unsigned n = 0; n != 256 && sCapabilityWork->size()
             && messagingAvailable() && !sBlockedCapability && Clock::now() < deadline; ++n)
            sCapabilityWork->runOne();
    }
    // A blocked event must not prevent HTTP completion/cancel retirement for
    // any region. Queue dispatch remains FIFO behind the blocked head.
    unsigned pumped = 0;
    for (size_t scanned = 0; scanned != sPolls.size() && pumped != 8
         && Clock::now() < deadline; ++scanned)
    {
        auto& entry = sPolls[sPollCursor];
        const auto poll = entry;
        sPollCursor = (sPollCursor + 1) % sPolls.size();
        if (poll)
        {
            ++pumped;
            poll->serviceReply();
            if (poll->retired()) entry.reset();
        }
    }
    if (sCapabilityWork)
    {
        for (unsigned n = 0; n != 256 && sCapabilityWork->size()
             && messagingAvailable() && !sBlockedCapability && Clock::now() < deadline; ++n)
            sCapabilityWork->runOne();
    }
}

LLEventPoll::LLEventPoll(const std::string& poll_url, const LLHost& sender):
    mImpl()
{
    mImpl = std::make_shared<LLEventPolling::Details::LLEventPollImpl>(sender);
    mImpl->start(poll_url);
}

LLEventPoll::~LLEventPoll()
{
    mImpl->stop();

}
