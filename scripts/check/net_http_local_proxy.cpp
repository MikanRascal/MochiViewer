/** Explicit native-only smoke fixture. Only the supplied loopback proxy is used.
 * Link real configured libraries; no core definitions, curl mocks or viewer.
 */
#include "linden_common.h"
#include "llapr.h"
#include "llerrorcontrol.h"
#include "llthread.h"
#include "llnetworkmetrics.h"
#include "httprequest.h"
#include "httpresponse.h"
#include "httpoptions.h"
#include "bufferarray.h"
#include "_httpservice.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace
{
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}
struct Completion final : LLCore::HttpHandler
{
    unsigned calls = 0, retries = 0;
    LLCore::HttpHandle expected = LLCORE_HTTP_HANDLE_INVALID;
    LLCore::HttpStatus status = LLCore::HttpStatus::fromCodeNoAlloc(LLCore::HttpStatus::LLCORE, LLCore::HE_SUCCESS);
    std::string body;
    void onCompleted(LLCore::HttpHandle handle, LLCore::HttpResponse* response) override
    {
        require(handle == expected && response, "callback identity mismatch");
        ++calls;
        status = response->getStatus();
        response->getRetries(&retries, nullptr);
        if (auto* data = response->getBody())
        {
            require(data->size() <= 16, "unexpected reply body size");
            body.resize(data->size());
            data->read(0, body.data(), body.size());
        }
    }
};
struct NativeService
{
    std::mutex mutex;
    std::condition_variable condition;
    std::atomic<unsigned> notifications{0};
    std::unique_ptr<LLCore::HttpRequest> request;
    bool created = false;
    NativeService()
    {
        ll_init_apr();
        LLThread::registerThreadID();
        (void)on_main_thread();
        LLError::setDefaultLevel(LLError::LEVEL_ERROR);
        LLCore::LLHttp::initialize();
        require(bool(LLCore::HttpRequest::createService()), "createService failed");
        created = true;
        request = std::make_unique<LLCore::HttpRequest>();
        request->setReplyNotifier([this] { ++notifications; condition.notify_one(); });
    }
    ~NativeService()
    {
        if (created)
        {
            request->setReplyNotifier({});
            request->requestStopThread({});
            LLCore::HttpRequest::destroyService();
        }
        request.reset();
        LLCore::LLHttp::cleanup();
        ll_cleanup_apr();
    }
    void pump()
    {
        require(bool(request->update(0)), "reply update failed");
    }
    template<class Predicate> void until(Predicate done, std::chrono::milliseconds budget)
    {
        const auto deadline = Clock::now() + budget;
        while (!done())
        {
            pump();
            if (done()) break;
            require(Clock::now() < deadline, "bounded callback wait expired");
            std::unique_lock<std::mutex> lock(mutex);
            condition.wait_for(lock, 10ms);
        }
    }
    void dwell(std::chrono::milliseconds duration)
    {
        const auto deadline = Clock::now() + duration;
        while (Clock::now() < deadline)
        {
            pump();
            std::unique_lock<std::mutex> lock(mutex);
            condition.wait_for(lock, 10ms);
        }
    }
};
}
int main(int argc, char** argv)
{
    try
    {
        require(argc == 2, "supply loopback proxy port only");
        const std::string portText(argv[1]);
        require(!portText.empty() && portText.size() <= 5 && portText.find_first_not_of("0123456789") == std::string::npos,
                "invalid loopback port");
        const auto port = std::stoul(portText);
        require(port > 0 && port <= 65535, "invalid loopback port range");
        const std::string endpoint = "http://127.0.0.1:" + portText;
        NativeService native;
        using Request = LLCore::HttpRequest;
        const auto policy = Request::DEFAULT_POLICY_ID;
        require(bool(Request::setStaticPolicyOption(Request::PO_LLPROXY, Request::GLOBAL_POLICY_ID, 0L, nullptr)), "disable viewer proxy failed");
        require(bool(Request::setStaticPolicyOption(Request::PO_HTTP_PROXY, Request::GLOBAL_POLICY_ID, endpoint, nullptr)), "loopback proxy configuration failed");
        require(bool(Request::startThread()), "startThread failed");
        native.dwell(100ms); // service is idle before ingress must wake it
        auto options = std::make_shared<LLCore::HttpOptions>();
        options->setTimeout(1); options->setTransferTimeout(1); options->setConnectTimeout(1);
        options->setRetries(3); options->setUseRetryAfter(false);
        options->setMinBackoff(100000); options->setMaxBackoff(100000);
        options->setFollowRedirects(false); options->setMaxBodyBytes(16);
        auto get = std::make_shared<Completion>();
        get->expected = native.request->requestGet(policy, endpoint + "/get", options, {}, get);
        require(get->expected != LLCORE_HTTP_HANDLE_INVALID, "GET ingress refused");
        // Below the core's one-second health poll: a missing ingress wake
        // cannot pass just because the periodic health deadline rescues it.
        native.until([&] { return get->calls != 0; }, 500ms);
        require(get->calls == 1 && bool(get->status) && get->body == "ok", "GET result mismatch");
        require(native.notifications.load() > 0, "reply notifier did not wake consumer");
        auto* body = new LLCore::BufferArray();
        require(body->append("test", 4) == 4, "POST body preparation failed");
        struct BodyRef { LLCore::BufferArray* value; ~BodyRef() { value->release(); } } ownedBody{body};
        auto success = std::make_shared<Completion>();
        success->expected = native.request->requestPost(policy, endpoint + "/post-ok", body, options, {}, success);
        require(success->expected != LLCORE_HTTP_HANDLE_INVALID, "successful POST ingress refused");
        native.until([&] { return success->calls != 0; }, 1500ms);
        require(success->calls == 1 && bool(success->status) && success->retries == 0, "successful POST result mismatch");
        auto ambiguous = std::make_shared<Completion>();
        ambiguous->expected = native.request->requestPost(policy, endpoint + "/post-timeout", body, options, {}, ambiguous);
        require(ambiguous->expected != LLCORE_HTTP_HANDLE_INVALID, "timeout POST ingress refused");
        native.until([&] { return ambiguous->calls != 0; }, 6s);
        require(ambiguous->calls == 1 && !ambiguous->status && ambiguous->status.getType() == LLCore::HttpStatus::EXT_CURL_EASY &&
                ambiguous->status.getStatus() == CURLE_OPERATION_TIMEDOUT, "POST did not report native timeout");
        require(ambiguous->status.mayHaveBeenSent() && ambiguous->retries == 0,
                "ambiguous POST was retried or lost uncertainty");
        // Continue driving the actual service after the terminal timeout. The
        // runner verifies the server count after this window and process exit.
        native.dwell(2200ms);
        require(ambiguous->calls == 1 && success->calls == 1 && get->calls == 1, "duplicate terminal callback");
        auto pendingOptions = std::make_shared<LLCore::HttpOptions>();
        pendingOptions->setTimeout(10); pendingOptions->setTransferTimeout(10); pendingOptions->setRetries(0);
        pendingOptions->setFollowRedirects(false); pendingOptions->setMaxBodyBytes(16);
        const auto pollsBefore = LLNetworkMetrics::registry().servicePollCalls.load();
        auto pending = std::make_shared<Completion>();
        pending->expected = native.request->requestGet(policy, endpoint + "/pending", pendingOptions, {}, pending);
        require(pending->expected != LLCORE_HTTP_HANDLE_INVALID, "pending GET ingress refused");
        bool observed = false;
        for (unsigned attempt = 0; attempt != 3 && !observed; ++attempt)
        {
            auto seen = std::make_shared<Completion>();
            seen->expected = native.request->requestGet(policy, endpoint + "/pending-seen", options, {}, seen);
            require(seen->expected != LLCORE_HTTP_HANDLE_INVALID, "control GET ingress refused");
            native.until([&] { return seen->calls != 0; }, 1200ms);
            require(seen->calls == 1 && bool(seen->status), "control GET failed");
            observed = seen->body == "1";
            if (!observed) native.dwell(50ms);
        }
        require(observed && pending->calls == 0, "no native in-flight request at shutdown");
        native.dwell(50ms);
        require(LLNetworkMetrics::registry().servicePollCalls.load() > pollsBefore, "native poll path not exercised");
        const auto calls = LLNetworkMetrics::registry().servicePollCalls.load();
        const auto returns = LLNetworkMetrics::registry().servicePollReturns.load();
        require(calls == returns + 1, "worker is not inside native poll before stop");
        auto stop = std::make_shared<Completion>();
        const auto stopStart = Clock::now();
        stop->expected = native.request->requestStopThread(stop);
        require(stop->expected != LLCORE_HTTP_HANDLE_INVALID, "shutdown ingress refused");
        native.until([&] { return stop->calls != 0 && pending->calls != 0; }, 500ms);
        require(stop->calls == 1 && bool(stop->status), "shutdown callback mismatch");
        require(pending->calls == 1 && pending->status.getType() == LLCore::HttpStatus::LLCORE &&
                pending->status.getStatus() == LLCore::HE_OP_CANCELED, "pending GET cancellation mismatch");
        require(bool(Request::destroyService()), "bounded native worker join failed");
        native.created = false;
        require(Clock::now() - stopStart < 500ms, "shutdown poll wake exceeded bound");
        std::cout << "PASS real native core: GET callback, POST success once, timeout POST uncertain/no replay, active-poll shutdown wake; retries configured=3 observed=0\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL bounded native loopback HTTP fixture: " << error.what() << "\n";
        return 1;
    }
}
