// Production class definitions/methods are inserted verbatim by http_allocation.py.
// Dependency shims model locks, clocks, logging and response/handler boundaries.
#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <condition_variable>
#include <cctype>
#include <cstring>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <map>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <queue>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace
{
bool denyAllocation = false;
std::int64_t allocationsUntilFailure = -1;
std::uint64_t fixtureClock = 1000;
std::size_t liveAllocationBlocks = 0;
}
void* operator new(std::size_t bytes)
{
    if (denyAllocation || allocationsUntilFailure == 0) throw std::bad_alloc();
    if (allocationsUntilFailure > 0) --allocationsUntilFailure;
    if (void* allocation = std::malloc(bytes ? bytes : 1)) { ++liveAllocationBlocks; return allocation; }
    throw std::bad_alloc();
}
void operator delete(void* allocation) noexcept
{ if (allocation) { assert(liveAllocationBlocks); --liveAllocationBlocks; std::free(allocation); } }
void operator delete(void* allocation, std::size_t) noexcept { ::operator delete(allocation); }

using U32 = std::uint32_t;
using S32 = std::int32_t;
class LLSD {};
#define LL_PROFILE_ZONE_SCOPED_CATEGORY_NETWORK
#define llassert_always(value) assert(value)
#define llassert(value) assert(value)
struct QuietLog
{
    template <typename T> QuietLog& operator<<(const T&) { return *this; }
};
#define LL_INFOS(category) ((void)(category), QuietLog())
#define LL_INFOS_ONCE(category) ((void)(category), QuietLog())
#define LL_WARNS(category) ((void)(category), QuietLog())
#define LL_ERRS(category) ((void)(category), QuietLog())
constexpr int LL_ENDL = 0;
void ms_sleep(unsigned milliseconds) { fixtureClock += milliseconds * 1000; }

namespace boost
{
namespace posix_time { struct milliseconds { unsigned value; explicit milliseconds(unsigned v):value(v) {} }; }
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
struct HttpConditionVariable : std::condition_variable
{
    bool timed_wait(HttpScopedLock& lock, boost::posix_time::milliseconds delay)
    { return wait_for(lock, std::chrono::milliseconds(delay.value)) == std::cv_status::no_timeout; }
};
// Refcount is a library boundary here; queue and operation ownership methods
// below are the actual production implementations.
class RefCounted
{
    unsigned references;
protected:
    virtual ~RefCounted() = default;
public:
    explicit RefCounted(bool implicit) : references(implicit ? 1 : 0) {}
    void addRef() { ++references; }
    void release() { assert(references); if (!--references) delete this; }
};
}

// INSERT_STATUS

namespace LLCore
{
using HttpHandle = void*;
using HttpTime = unsigned long long; // actual U64-backed HttpTime, distinct from uint64_t on LP64
constexpr HttpHandle LLCORE_HTTP_HANDLE_INVALID = nullptr;
constexpr int HTTP_TRACE_OFF = 0;
HttpTime totalTime() { return fixtureClock; }
class HttpOperation;
class HttpHandler;
class HttpReplyQueue;
class HttpRequestQueue;
class HttpRequest
{
public:
    using policy_t = unsigned;
    static constexpr policy_t DEFAULT_POLICY_ID = 0;
    static constexpr policy_t GLOBAL_POLICY_ID = 0xffffffff;
    static constexpr policy_t INVALID_POLICY_ID = 0xfffffffe;
    enum EPolicyOption { PO_TRACE, PO_LAST };
    using policyCallback_t = void*;
    HttpStatus mLastReqStatus;
    std::shared_ptr<HttpReplyQueue> mReplyQueue;
    std::shared_ptr<HttpOperation> mPendingReply;
    HttpRequestQueue* mRequestQueue = nullptr;
    HttpRequest();
    ~HttpRequest();
    HttpStatus update(long usecs);
    static HttpStatus createService();
    static HttpStatus destroyService();
    static HttpStatus startThread();
    HttpHandle requestStopThread(std::shared_ptr<HttpHandler>);
};
class HttpResponse
{
    HttpStatus mStatus;
    std::string mUrl, mMethod, mContent;
    std::shared_ptr<void> mStats;
public:
    struct TransferStats
    {
        using ptr_t = std::shared_ptr<TransferStats>;
        double mTotalTime = 0, mSizeDownload = 0, mSpeedDownload = 0;
    };
    inline static unsigned live = 0;
    HttpResponse() { ++live; }
    ~HttpResponse() { --live; }
    void setStatus(const HttpStatus& status) { mStatus = status; }
    const HttpStatus& getStatus() const { return mStatus; }
    void setBody(void*) {}
    template <typename Header> void setHeaders(const std::shared_ptr<Header>&) {}
    void setRequestURL(const std::string& url) { mUrl = url; }
    void setRequestMethod(const std::string& method) { mMethod = method; }
    void setContentType(const std::string& content) { mContent = content; }
    void setRange(std::uint64_t, unsigned, unsigned) {}
    void setRetries(int, int) {}
    void setTransferStats(const TransferStats::ptr_t& stats) { mStats = stats; }
    void release() { delete this; }
};
class HTTPStats
{
public:
    inline static HTTPStats* allocated = nullptr;
    static HTTPStats& instance() { static HTTPStats stats; return stats; }
    static void createInstance() { allocated = new HTTPStats(); }
    static void deleteSingleton() { delete allocated; allocated = nullptr; }
    void recordHTTPRequest() {}
    inline static bool failUp = false;
    void recordDataUp(size_t) { if (failUp) throw std::bad_alloc(); }
    void recordDataDown(size_t) {}
};
}

// INSERT_HANDLER
// INSERT_REPLY_HEADER
// INSERT_REQUEST_QUEUE_HEADER
// INSERT_OP_HEADER
// INSERT_CANCEL_HEADER

namespace LLCore
{
#ifndef HTTP_ALLOCATION_SERVICE_FIXTURE
class HttpService
{
public:
    enum class AllocationFailure { Retrying, FetchDropped, WriteNotSent, WriteUncertain, Delivery, Count };
    static void noteAllocationFailure(AllocationFailure = AllocationFailure::Retrying) noexcept {}
    HttpRequestQueue& getRequestQueue() { return *HttpRequestQueue::instanceOf(); }
    void stopRequested() {}
    bool cancel(HttpHandle handle)
    {
        auto op = HttpOperation::fromHandle<HttpOperation>(handle);
        if (!op || op->replyState() == HttpOperation::ReplyState::Committed) return false;
        op->cancel();
        return true;
    }
};
#endif
}
// INSERT_SERVICE_CLASS
namespace LLCore
{
// INSERT_STATUS_NUMERIC
// INSERT_REQUEST_CTOR
// INSERT_REQUEST_DTOR
// INSERT_REQUEST_UPDATE
}

// INSERT_OP_SOURCE
// INSERT_REPLY_SOURCE
// INSERT_REQUEST_QUEUE_SOURCE
// INSERT_CANCEL_SOURCE

// INSERT_SERVICE_EXTRA

#ifndef HTTP_ALLOCATION_SERVICE_FIXTURE
namespace
{
using namespace LLCore;
struct Completion : HttpHandler
{
    unsigned calls = 0;
    bool throws = false;
    short lastStatus = -1;
    void onCompleted(HttpHandle, HttpResponse* response) override
    {
        ++calls;
        lastStatus = response->getStatus().getStatus();
        if (throws) throw std::bad_alloc();
    }
};

auto operation(HttpRequest& request, const std::shared_ptr<Completion>& completion)
{
    auto op = std::make_shared<HttpOpNull>();
    op->setReplyPath(request.mReplyQueue, completion);
    return op;
}

void statusWithoutHeap()
{
    denyAllocation = true;
    auto status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
    assert(!status && status.getType() == HttpStatus::LLCORE && status.getStatus() == HE_BAD_ALLOC);
    status.markMayHaveBeenSent();
    auto copy = status;
    auto success = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);
    success = copy;
    assert(success == status && success.mayHaveBeenSent());
    success.clone(status);
    assert(success.mayHaveBeenSent());
    assert(success.toULong() == (U32(HttpStatus::LLCORE) << 16 | U32(HE_BAD_ALLOC)));
    denyAllocation = false;
    auto ordinary = HttpStatus(HttpStatus::LLCORE, HE_BAD_ALLOC);
    assert(status == ordinary);
    status.setMessage("uncertain");
    auto alias = status;
    alias.setMessage("shared");
    assert(status.getMessage() == "shared");
    std::puts("PASS actual numeric status: first-use heap disabled, copy/clone, codes, optional shared payload");
}

void commitWithoutHeap()
{
    HttpRequest request;
    auto completion = std::make_shared<Completion>();
    auto op = operation(request, completion);
    assert(op->reserveReplySlot());
    unsigned wakes = 0;
    request.mReplyQueue->setNotifier([&]() { ++wakes; throw std::bad_alloc(); });
    denyAllocation = true;
    op->publishReply();
    assert(op->replyState() == HttpOperation::ReplyState::Committed && wakes == 1);
    op->publishReply();
    op->retryPendingReply();
    assert(wakes == 1 && !op->retryReplyWake() && wakes == 2);
    assert(request.mReplyQueue->fetchOp() == op);
    assert(!request.mReplyQueue->fetchOp());
    denyAllocation = false;
    request.mReplyQueue->setNotifier([&]() { ++wakes; });
    denyAllocation = true;
    assert(op->retryReplyWake() && wakes == 3);
    denyAllocation = false;
    std::puts("PASS actual reply commit: no heap, idempotent, notifier failure retained, wake-only recovery");
}

void consumerAssemblyRetention()
{
    HttpRequest request;
    auto completion = std::make_shared<Completion>();
    auto first = operation(request, completion);
    auto second = operation(request, completion);
    assert(first->reserveReplySlot() && second->reserveReplySlot());
    first->publishReply();
    second->publishReply();
    denyAllocation = true;
    assert(!request.update(0));
    assert(request.mPendingReply == first && completion->calls == 0);
    denyAllocation = false;
    assert(request.update(0));
    assert(!request.mPendingReply && completion->calls == 2 && HttpResponse::live == 0);
    completion->throws = true;
    auto third = operation(request, completion);
    auto fourth = operation(request, completion);
    assert(third->reserveReplySlot() && fourth->reserveReplySlot());
    third->publishReply();
    fourth->publishReply();
    assert(!request.update(0));
    assert(third->callbackStarted() && completion->calls == 3 && HttpResponse::live == 0);
    completion->throws = false;
    assert(request.update(0));
    assert(completion->calls == 4 && HttpResponse::live == 0);
    std::puts("PASS actual consumer drain: assembly retry retains current+suffix, partially run handler never replays");
}

void capacityAndClose()
{
    auto queue = std::make_shared<HttpReplyQueue>();
    std::vector<std::shared_ptr<HttpOpNull>> accepted;
    accepted.reserve(HttpReplyQueue::CAPACITY);
    for (unsigned index = 0; index != HttpReplyQueue::CAPACITY; ++index)
    {
        auto op = std::make_shared<HttpOpNull>();
        op->setReplyPath(queue, {});
        assert(op->reserveReplySlot());
        accepted.push_back(op);
    }
    auto rejected = std::make_shared<HttpOpNull>();
    rejected->setReplyPath(queue, {});
    assert(!rejected->reserveReplySlot());
    denyAllocation = true;
    for (auto& op : accepted) op->publishReply();
    HttpReplyQueue::OpContainer replies;
    bool threw = false;
    try { queue->fetchAll(replies); }
    catch (const std::bad_alloc&) { threw = true; }
    assert(threw && replies.empty());
    for (auto& op : accepted) assert(queue->fetchOp() == op);
    assert(!queue->fetchOp());
    accepted.clear();
    assert(rejected->reserveReplySlot());
    rejected->publishReply();
    queue->close();
    assert(!queue->fetchOp());
    denyAllocation = false;
    rejected.reset();
    queue.reset();
    std::puts("PASS actual bounded reply ownership: data+control reservations, rejection, precommit batch failure, heap-disabled close");
}

void perClassLifetimeCapacity()
{
    HttpRequest request;
    auto completion = std::make_shared<Completion>();
    for (size_t index = 0; index < HttpOperation::DATA_CLASS_CAPACITY; ++index)
        assert(request.mRequestQueue->addOp(operation(request, completion)));
    auto refused = operation(request, completion);
    assert(!request.mRequestQueue->addOp(refused));
    auto independent = operation(request, completion);
    independent->mReqPolicy = 1;
    assert(request.mRequestQueue->addOp(independent));
    independent.reset();
    auto invalid = operation(request, completion);
    invalid->mReqPolicy = HttpOperation::POLICY_CLASS_CAPACITY;
    assert(!request.mRequestQueue->addOp(invalid));
    invalid.reset();
    HttpRequestQueue::OpContainer batch;
    request.mRequestQueue->fetchAll(false, batch);
    assert(batch.size() == HttpOperation::DATA_CLASS_CAPACITY + 1);
    assert(!request.mRequestQueue->addOp(refused));
    for (auto& op : batch) op->publishReply();
    batch.clear();
    HttpReplyQueue::OpContainer replies;
    request.mReplyQueue->fetchAll(replies);
    assert(!request.mRequestQueue->addOp(refused));
    replies.erase(replies.begin()); // Consumer-held terminal owners keep class credit.
    assert(request.mRequestQueue->addOp(refused));
    assert(!request.mRequestQueue->addOp(refused)); // Duplicate enqueue cannot leak a class credit.
    assert(LLNetworkMetrics::registry().classes[0].admissionRefused.load() >= 4);
    batch.clear();
    request.mRequestQueue->fetchAll(false, batch);
    batch.clear();
    refused.reset();
    replies.clear();
    std::puts("PASS per-class lifetime bound: independent policy admission, reply/consumer retention, exact release, invalid class and no duplicate owner");
}

void pipelineLifetimeCapacity()
{
    HttpRequest request;
    auto completion = std::make_shared<Completion>();
    for (size_t index = 0; index < HttpOperation::DATA_CAPACITY; ++index)
    {
        auto op = operation(request, completion);
        op->mReqPolicy = static_cast<unsigned>(index % HttpOperation::POLICY_CLASS_CAPACITY);
        assert(request.mRequestQueue->addOp(op));
    }
    auto refused = operation(request, completion);
    assert(!request.mRequestQueue->addOp(refused));
    HttpRequestQueue::OpContainer batch;
    request.mRequestQueue->fetchAll(false, batch);
    assert(batch.size() == HttpOperation::DATA_CAPACITY);
    // Draining ingress, keeping a swapped batch or moving to a terminal reply
    // must never reopen admission. Re-enqueueing one owner is also forbidden.
    assert(!request.mRequestQueue->addOp(refused));
    assert(!request.mRequestQueue->addOp(batch.front()));
    for (auto& op : batch) op->publishReply();
    batch.clear();
    assert(!request.mRequestQueue->addOp(refused));
    HttpReplyQueue::OpContainer replies;
    request.mReplyQueue->fetchAll(replies);
    assert(replies.size() == HttpOperation::DATA_CAPACITY);
    assert(!request.mRequestQueue->addOp(refused));
    // Full data and one saturated reply owner still leave independent bounded
    // cancellation and shutdown capacity, including their terminal receipts.
    for (size_t index = 0; index < HttpOperation::CONTROL_CAPACITY; ++index)
    {
        auto control = std::make_shared<HttpOpCancel>(LLCORE_HTTP_HANDLE_INVALID);
        control->setReplyPath(request.mReplyQueue, completion);
        assert(request.mRequestQueue->addOp(control));
    }
    auto control = std::make_shared<HttpOpCancel>(LLCORE_HTTP_HANDLE_INVALID);
    control->setReplyPath(request.mReplyQueue, completion);
    assert(!request.mRequestQueue->addOp(control));
    auto stop = std::make_shared<HttpOpStop>();
    stop->setReplyPath(request.mReplyQueue, completion);
    assert(request.mRequestQueue->addOp(stop));
    auto secondStop = std::make_shared<HttpOpStop>();
    assert(!request.mRequestQueue->addOp(secondStop));
    request.mRequestQueue->fetchAll(false, batch);
    assert(batch.size() == HttpOperation::CONTROL_CAPACITY + 1);
    for (auto& op : batch) op->publishReply();
    batch.clear();
    stop.reset();
    assert(!request.mRequestQueue->addOp(refused));
    // The consumer's last owner returns exactly one credit. A refusal never
    // dispatches a completion, and the same original may be admitted later.
    replies.erase(replies.begin());
    assert(request.mRequestQueue->addOp(refused));
    assert(completion->calls == 0);
    assert(request.mRequestQueue->fetchOp(false) == refused);
    refused->publishReply();
    request.mReplyQueue->close();
    replies.clear();
    refused.reset();
    assert(request.mRequestQueue->addOp(secondStop));
    assert(request.mRequestQueue->fetchOp(false) == secondStop);
    std::puts("PASS actual pipeline: ingress/swapped/terminal/consumer lifetime cap, duplicate refusal, control+stop reserve and recovery");
}

void admissionTransactions()
{
    HttpRequest request;
    auto completion = std::make_shared<Completion>();
    auto op = operation(request, completion);
    denyAllocation = true;
    auto failure = request.mRequestQueue->addOp(op);
    assert(!failure && !request.mRequestQueue->fetchOp(false));
    denyAllocation = false;
    assert(request.mRequestQueue->addOp(op));
    denyAllocation = true;
    assert(op->getHandle() != LLCORE_HTTP_HANDLE_INVALID);
    assert(request.mRequestQueue->fetchOp(false) == op);
    op->cancel();
    assert(request.mReplyQueue->fetchOp() == op);
    denyAllocation = false;
    std::puts("PASS actual admission: failed handle/allocation never accepted; accepted handle and cancellation require no heap");
}

void byteAdmissionTransactions()
{
    HttpRequest request;
    auto completion = std::make_shared<Completion>();
    auto original = operation(request, completion);
    const auto owners = completion.use_count();
    HttpByteCredit occupied;
    assert(occupied.grow(HttpByteCredit::DATA_BYTES - HttpByteCredit::used()));
    auto status = request.mRequestQueue->addOp(original);
    assert(!status && status.getStatus() == HE_QUEUE_FULL);
    assert(completion.use_count() == owners && completion->calls == 0);
    assert(!request.mRequestQueue->fetchOp(false));
    auto control = std::make_shared<HttpOpCancel>(LLCORE_HTTP_HANDLE_INVALID);
    control->setReplyPath(request.mReplyQueue, {});
    auto stop = std::make_shared<HttpOpStop>();
    stop->setReplyPath(request.mReplyQueue, {});
    assert(request.mRequestQueue->addOp(control) && request.mRequestQueue->addOp(stop));
    assert(request.mRequestQueue->fetchControlOp(true) == stop);
    assert(request.mRequestQueue->fetchControlOp() == control);
    control->cancel(); stop->cancel();
    occupied.resize(0);
    assert(request.mRequestQueue->addOp(original));
    assert(request.mRequestQueue->fetchOp(false) == original);
    original->cancel();
    assert(request.update(0) && completion->calls == 1);
    original.reset(); control.reset(); stop.reset();
    assert(HttpByteCredit::used() == 0);
    assert(HttpByteCredit::used(HttpByteCredit::Lane::Control) == 0);
    assert(HttpByteCredit::used(HttpByteCredit::Lane::Shutdown) == 0);
    std::puts("PASS actual byte admission: original callback retained on Busy, full data admits control+stop, same source recovers once");
}

void boundedDrainRearmsWithoutProducer()
{
    struct OrderedCompletion : HttpHandler
    {
        std::vector<HttpHandle> seen;
        void onCompleted(HttpHandle handle, HttpResponse*) override { seen.push_back(handle); }
    };
    HttpRequest request;
    HttpService service;
    auto handler = std::make_shared<OrderedCompletion>();
    handler->seen.reserve(512);
    std::vector<HttpOperation::ptr_t> retained;
    std::vector<HttpHandle> expected;
    retained.reserve(512);
    expected.reserve(512);
    unsigned wakes = 0;
    request.mReplyQueue->setNotifier([&]() noexcept { ++wakes; });
    for (unsigned index = 0; index != 300; ++index)
    {
        auto original = std::make_shared<HttpOpNull>();
        original->setReplyPath(request.mReplyQueue, handler);
        assert(original->reserveReplySlot());
        expected.push_back(original->getHandle());
        retained.push_back(original);
        if (index % 16 == 0)
        {
            auto cancellation = std::make_shared<HttpOpCancel>(original->getHandle());
            cancellation->setReplyPath(request.mReplyQueue, handler);
            assert(cancellation->reserveReplySlot());
            expected.push_back(cancellation->getHandle());
            retained.push_back(cancellation);
            cancellation->stageFromRequest(&service); // actual original + cancel receipt publication
        }
        else original->publishReply();
    }
    const auto producedWakes = wakes;
    denyAllocation = true;
    assert(!request.update(0)); // first response assembly fails after pop
    assert(request.mPendingReply && handler->seen.empty() && wakes == producedWakes + 1);
    denyAllocation = false;
    assert(request.update(0));
    assert(handler->seen.size() == 256 && wakes == producedWakes + 2);
    assert(request.update(0));
    assert(handler->seen == expected && wakes == producedWakes + 2);
    assert(!request.mPendingReply && !request.mReplyQueue->fetchOp());
    std::puts("PASS >256 mixed original/cancel replies: OOM pending and cutoff rearm without future producer, FIFO and single dispatch");
}
}

int main()
{
    statusWithoutHeap();
    LLCore::HttpRequestQueue::init();
    commitWithoutHeap();
    consumerAssemblyRetention();
    capacityAndClose();
    admissionTransactions();
    pipelineLifetimeCapacity();
    perClassLifetimeCapacity();
    byteAdmissionTransactions();
    boundedDrainRearmsWithoutProducer();
    LLCore::HttpRequestQueue::term();
    assert(LLCore::HttpResponse::live == 0);
}
#endif
// INSERT_SERVICE_TESTS
