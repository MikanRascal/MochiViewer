// #1737 base characterization. Production definitions are inserted by the
// companion runner. Dependency shims below do not implement queue algorithms.
#include <algorithm>
#include <cassert>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <mutex>
#include <new>
#include <set>
#include <vector>

namespace
{
bool failNextAllocation = false;
}

void* operator new(std::size_t bytes)
{
    if (failNextAllocation)
    {
        failNextAllocation = false;
        throw std::bad_alloc();
    }
    if (void* allocation = std::malloc(bytes ? bytes : 1)) return allocation;
    throw std::bad_alloc();
}
void operator delete(void* allocation) noexcept { std::free(allocation); }
void operator delete(void* allocation, std::size_t) noexcept { std::free(allocation); }

namespace boost
{
class noncopyable
{
protected:
    noncopyable() = default;
    ~noncopyable() = default;
    noncopyable(const noncopyable&) = delete;
    noncopyable& operator=(const noncopyable&) = delete;
};
}

namespace LLCoreInt
{
using HttpMutex = std::mutex;
using HttpScopedLock = std::unique_lock<std::mutex>;
using HttpConditionVariable = std::condition_variable;
}

using namespace LLCoreInt;

// INSERT_REPLY_HEADER

#define LL_PROFILE_ZONE_SCOPED_CATEGORY_NETWORK
#define llassert_always(value) assert(value)

namespace LLCore
{
constexpr int HTTP_TRACE_OFF = 0;
struct QuietTrace
{
    template <typename T> QuietTrace& operator<<(const T&) { return *this; }
};
#define LL_INFOS(category) QuietTrace()
constexpr int LL_ENDL = 0;

class HttpService;
struct HttpRequest { enum { PO_TRACE }; };
struct Options
{
    void get(int, long* result) { *result = HTTP_TRACE_OFF; }
};
struct Policy
{
    Options options;
    unsigned shutdownCalls = 0;
    Options& getGlobalOptions() { return options; }
    int getReadyCount(int) { return 0; }
    void shutdown() { ++shutdownCalls; }
};
using HttpPolicy = Policy;

struct Ledger
{
    unsigned attempts[3] = {};
    unsigned cancellations[3] = {};
    unsigned destroyed = 0;
    int failId = -1;
    std::vector<std::shared_ptr<HttpOperation>> accepted;
    Ledger() { accepted.reserve(3); }
};

// Operations are fault doubles; the production queue and service control flow
// must decide their ownership. No live HttpOpRequest or write path is executed.
class HttpOperation : public std::enable_shared_from_this<HttpOperation>
{
public:
    using ptr_t = std::shared_ptr<HttpOperation>;
    int mTracing = HTTP_TRACE_OFF;
    bool mAnonymous = false;
    unsigned id;
    Ledger& ledger;
    HttpOperation(unsigned value, Ledger& state) : id(value), ledger(state) {}
    ~HttpOperation() { ++ledger.destroyed; }
    void* getHandle() { return this; }
    void stageFromRequest(HttpService*)
    {
        ++ledger.attempts[id];
        if (int(id) == ledger.failId) throw std::bad_alloc();
        ledger.accepted.push_back(shared_from_this());
    }
    void cancel()
    {
        ++ledger.cancellations[id];
        if (int(id) == ledger.failId) throw std::bad_alloc();
        ledger.accepted.push_back(shared_from_this());
    }
};

class HttpRequestQueue
{
public:
    using OpContainer = std::vector<HttpOperation::ptr_t>;
    OpContainer mQueue;
    LLCoreInt::HttpMutex mQueueMutex;
    LLCoreInt::HttpConditionVariable mQueueCV;
    bool mQueueStopped = false;
    void fetchAll(bool wait, OpContainer& ops);
    bool stopQueue();
    void wakeAll();
};

class HttpLibcurl;
class HttpService
{
public:
    enum ELoopSpeed { NORMAL, REQUEST_SLEEP };
    HttpRequestQueue* mRequestQueue;
    Policy* mPolicy;
    bool mExitRequested = false;
    HttpLibcurl* mTransport = nullptr;
    ELoopSpeed processRequestQueue(ELoopSpeed loop);
    HttpPolicy& getPolicy() { return *mPolicy; }
    void shutdown();
};

// libcurl is an inert fault boundary: it records attachment without opening a
// socket. The production addOp below performs every ordering/ownership choice.
using CURL = int;
using CURLM = int;
enum CURLMcode { CURLM_OK, CURLM_OUT_OF_MEMORY };
struct CurlBoundary
{
    unsigned attached = 0;
    bool failRegistrationAllocation = false;
    CURLMcode result = CURLM_OK;
} curlBoundary;

CURLMcode curl_multi_add_handle(CURLM*, CURL*)
{
    if (curlBoundary.result != CURLM_OK) return curlBoundary.result;
    ++curlBoundary.attached;
    if (curlBoundary.failRegistrationAllocation) failNextAllocation = true;
    return CURLM_OK;
}
void check_curl_multi_code(CURLMcode) {}

class HttpOpRequest : public HttpOperation
{
public:
    using ptr_t = std::shared_ptr<HttpOpRequest>;
    unsigned mReqPolicy = 0;
    bool mCurlActive = false;
    CURL easy = 0;
    CURL* mCurlHandle = nullptr;
    bool prepareSucceeds = true;
    HttpOpRequest(Ledger& state) : HttpOperation(0, state) {}
    bool prepareRequest(HttpService*)
    {
        mCurlHandle = prepareSucceeds ? &easy : nullptr;
        return prepareSucceeds;
    }
};

class HttpLibcurl
{
public:
    HttpService* mService;
    unsigned mPolicyCount = 1;
    CURLM multi = 0;
    CURLM* mMultiHandles[1] = {&multi};
    int mActiveHandles[1] = {};
    std::set<HttpOpRequest::ptr_t> mActiveOps;
    unsigned shutdownCalls = 0;
    explicit HttpLibcurl(HttpService* service) : mService(service) {}
    void addOp(const HttpOpRequest::ptr_t& op);
    void shutdown() { ++shutdownCalls; }
};

// INSERT_FETCH_BATCH
// INSERT_PROCESS_BATCH
// INSERT_STOP_QUEUE
// INSERT_WAKE_QUEUE
// INSERT_CURL_ADD
// INSERT_SHUTDOWN
}

// INSERT_REPLY_SOURCE

namespace
{
using namespace LLCore;

void auditReplyPrecommit()
{
    Ledger ledger;
    auto operation = std::make_shared<HttpOperation>(0, ledger);
    HttpReplyQueue replies;
    bool threw = false;
    failNextAllocation = true;
    try { replies.addOp(operation); }
    catch (const std::bad_alloc&) { threw = true; }
    assert(!failNextAllocation && threw);
    assert(!replies.fetchOp());
    assert(operation.use_count() == 1);
    replies.addOp(operation);
    assert(replies.fetchOp() == operation);
    assert(!replies.fetchOp());
    std::puts("CONTROL: failed reply vector growth is precommit; retained caller can publish once");
}

void auditReplyPostcommit()
{
    Ledger ledger;
    auto operation = std::make_shared<HttpOperation>(0, ledger);
    HttpReplyQueue replies;
    unsigned wakes = 0;
    replies.setNotifier([&]() { ++wakes; throw std::bad_alloc(); });
    bool threw = false;
    try { replies.addOp(operation); }
    catch (const std::bad_alloc&) { threw = true; }
    assert(threw && wakes == 1);
    assert(replies.fetchOp() == operation);
    assert(!replies.fetchOp());
    // Separate queue: a caller blindly repeating addOp after its exception
    // publishes the same terminal operation twice. This is synthetic only.
    HttpReplyQueue duplicate;
    duplicate.setNotifier([]() { throw std::bad_alloc(); });
    try { duplicate.addOp(operation); }
    catch (const std::bad_alloc&) {}
    duplicate.setNotifier({});
    duplicate.addOp(operation);
    assert(duplicate.fetchOp() == operation);
    assert(duplicate.fetchOp() == operation);
    assert(!duplicate.fetchOp());
    std::puts("BASELINE DEFECT: notifier throws after reply commit; blind publication retry duplicates completion");
}

void auditIngress(int failedId, bool exiting)
{
    Ledger ledger;
    ledger.failId = failedId;
    HttpRequestQueue requests;
    Policy policy;
    HttpService service{&requests, &policy, exiting};
    for (unsigned index = 0; index != 3; ++index)
        requests.mQueue.push_back(std::make_shared<HttpOperation>(index, ledger));
    bool threw = false;
    try { service.processRequestQueue(HttpService::NORMAL); }
    catch (const std::bad_alloc&) { threw = true; }
    assert(requests.mQueue.empty());
    if (exiting)
    {
        assert(!threw && ledger.accepted.empty() && ledger.destroyed == 3);
        for (auto count : ledger.attempts) assert(count == 0);
        std::puts("BASELINE DEFECT: exit flag destroys all three ingress operations without staging or cancellation");
    }
    else if (failedId >= 0)
    {
        assert(threw);
        assert(ledger.accepted.size() == unsigned(failedId));
        assert(ledger.destroyed == 3 - unsigned(failedId));
        for (unsigned index = 0; index != 3; ++index)
            assert(ledger.attempts[index] == unsigned(index <= unsigned(failedId)));
        std::printf("BASELINE DEFECT: ingress stage %d unwinds current plus suffix; %u operations destroyed\n",
                    failedId, ledger.destroyed);
    }
    else
    {
        assert(!threw && ledger.accepted.size() == 3 && ledger.destroyed == 0);
        for (auto count : ledger.attempts) assert(count == 1);
        std::puts("CONTROL: all three ingress operations transfer on the fault-free path");
    }
}

void auditPartialCurlAdd()
{
    Ledger ledger;
    HttpRequestQueue requests;
    Policy policy;
    HttpService service{&requests, &policy};
    HttpLibcurl transport(&service);
    auto operation = std::make_shared<HttpOpRequest>(ledger);
    curlBoundary = {};
    curlBoundary.failRegistrationAllocation = true;
    bool threw = false;
    try { transport.addOp(operation); }
    catch (const std::bad_alloc&) { threw = true; }
    assert(threw && !failNextAllocation);
    assert(curlBoundary.attached == 1 && operation->mCurlActive);
    assert(transport.mActiveOps.empty() && transport.mActiveHandles[0] == 0);
    std::puts("BASELINE DEFECT: curl attachment commits before active-set allocation; attached op is absent from active ownership/count");
    // Only synthetic state exists. There is no real curl handle to detach.
    curlBoundary = {};
}

void auditShutdown(int failedId)
{
    Ledger ledger;
    ledger.failId = failedId;
    HttpRequestQueue requests;
    Policy policy;
    HttpService service{&requests, &policy};
    HttpLibcurl transport(&service);
    service.mTransport = &transport;
    for (unsigned index = 0; index != 3; ++index)
        requests.mQueue.push_back(std::make_shared<HttpOperation>(index, ledger));
    bool threw = false;
    try { service.shutdown(); }
    catch (const std::bad_alloc&) { threw = true; }
    assert(threw && requests.mQueueStopped && requests.mQueue.empty());
    assert(ledger.accepted.size() == unsigned(failedId));
    assert(ledger.destroyed == 3 - unsigned(failedId));
    for (unsigned index = 0; index != 3; ++index)
        assert(ledger.cancellations[index] == unsigned(index <= unsigned(failedId)));
    assert(transport.shutdownCalls == 0 && policy.shutdownCalls == 0);
    std::printf("BASELINE DEFECT: shutdown cancel %d unwinds %u operations and skips transport/policy shutdown\n",
                failedId, ledger.destroyed);
}
}

int main()
{
    auditReplyPrecommit();
    auditReplyPostcommit();
    auditIngress(-1, false);
    for (int failedId = 0; failedId != 3; ++failedId) auditIngress(failedId, false);
    auditIngress(-1, true);
    auditPartialCurlAdd();
    for (int failedId = 0; failedId != 3; ++failedId) auditShutdown(failedId);
    std::puts("Audit characterization passed; allocation recovery is NOT implemented or proven.");
}
