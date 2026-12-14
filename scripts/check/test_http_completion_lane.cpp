// The fixture compiles exact production blocks. Doubles cover library boundaries
// only: native wake, HttpRequest, parser and event listener. No viewer is linked.
#include <array>
#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <future>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <thread>
#include <utility>
#include <vector>
// Intrusive pointer boundary double (the production BufferArray refcount API).
namespace boost {
template<class T> class intrusive_ptr
{
    T* ptr = nullptr;
public:
    intrusive_ptr() = default;
    explicit intrusive_ptr(T* value, bool add = true) : ptr(value) { if (ptr && add) intrusive_ptr_add_ref(ptr); }
    intrusive_ptr(const intrusive_ptr& other) : intrusive_ptr(other.ptr) {}
    intrusive_ptr(intrusive_ptr&& other) noexcept : ptr(std::exchange(other.ptr, nullptr)) {}
    ~intrusive_ptr() { if (ptr) intrusive_ptr_release(ptr); }
    void reset(T* value = nullptr) { intrusive_ptr next(value); std::swap(ptr, next.ptr); }
    T* get() const { return ptr; }
    T* operator->() const { return ptr; }
    explicit operator bool() const { return ptr != nullptr; }
};
}
using namespace std::chrono_literals;

static std::atomic<int> failAlloc{0};
static std::atomic<int> allocationCalls{0};
[[gnu::noinline]] void* operator new(std::size_t size)
{
    ++allocationCalls;
    int failures = failAlloc.load();
    if (failures > 0 && failAlloc.compare_exchange_strong(failures, failures - 1)) throw std::bad_alloc();
    if (auto p = std::malloc(size)) return p;
    throw std::bad_alloc();
}
[[gnu::noinline]] void operator delete(void* p) noexcept { std::free(p); }
[[gnu::noinline]] void operator delete(void* p, std::size_t) noexcept { std::free(p); }

struct LLTransportMainWake
{
    std::atomic<int> signals{0};
    void signal() noexcept { ++signals; }
};
// Each double LLSD has one owner. The parser moves its unique_ptr to the lane;
// the fixture specifically never shares an LLSD across the publish boundary.
struct LLSD
{
    std::map<std::string, LLSD> values;
    std::string text;
    static LLSD emptyMap() { return {}; }
    LLSD& operator[](const std::string& key) { return values[key]; }
    const LLSD& operator[](const std::string& key) const
    {
        static LLSD empty;
        const auto found = values.find(key);
        return found == values.end() ? empty : found->second;
    }
    std::string asString() const { return text; }
    LLSD& operator=(const std::string& value) { text = value; return *this; }
    LLSD& operator=(const char* value) { text = value; return *this; }
    bool operator==(const std::string& value) const { return text == value; }
};
namespace LLCore
{
struct HttpStatus
{
    enum { LLCORE = 0, HE_BAD_ALLOC = 10, HE_HANDLE_NOT_FOUND = 9 };
    int code;
    HttpStatus(int, int status) : code(status) {}
    bool operator==(const HttpStatus& rhs) const { return code == rhs.code; }
};
constexpr int HE_HANDLE_NOT_FOUND = HttpStatus::HE_HANDLE_NOT_FOUND;
constexpr int HE_BAD_ALLOC = HttpStatus::HE_BAD_ALLOC;
struct BufferArray
{
    using ptr_t = std::shared_ptr<BufferArray>;
    std::atomic<int> refs{1};
    static std::atomic<int> live;
    std::string bytes;
    explicit BufferArray(size_t count) : bytes(count, 'x') { ++live; }
    ~BufferArray() { --live; }
    size_t size() const { return bytes.size(); }
};
std::atomic<int> BufferArray::live{0};
void intrusive_ptr_add_ref(BufferArray* body) { ++body->refs; }
void intrusive_ptr_release(BufferArray* body) { if (--body->refs == 0) delete body; }
struct BufferArrayStream
{
    BufferArray* body;
    explicit BufferArrayStream(BufferArray* value) : body(value) {}
};
struct HttpResponse
{
    std::atomic<int> refs{1};
    boost::intrusive_ptr<BufferArray> body;
    explicit HttpResponse(size_t size) : body(new BufferArray(size), false) {}
    BufferArray* getBody() const { return body.get(); }
    HttpStatus getStatus() const { return {200, 200}; }
};
void intrusive_ptr_add_ref(HttpResponse* response) { ++response->refs; }
void intrusive_ptr_release(HttpResponse* response) { if (--response->refs == 0) delete response; }
using HttpHandle = int;
struct HttpOptions { using ptr_t = std::shared_ptr<HttpOptions>; };
struct HttpHeaders { using ptr_t = std::shared_ptr<HttpHeaders>; };
struct HttpRequest
{
    using ptr_t = std::shared_ptr<HttpRequest>;
    std::mutex mutex;
    std::function<void()> notifier;
    std::vector<int> replies;
    std::vector<int> applied;
    std::function<void()> duringUpdate;
    int updates = 0;
    int submits = 0;
    int submit() { ++submits; return -1; }
    template<class... Args> int requestGet(Args&&...) { return submit(); }
    template<class... Args> int requestPost(Args&&...) { return submit(); }
    template<class... Args> int requestPut(Args&&...) { return submit(); }
    template<class... Args> int requestDelete(Args&&...) { return submit(); }
    template<class... Args> int requestCopy(Args&&...) { return submit(); }
    template<class... Args> int requestMove(Args&&...) { return submit(); }
    int canceledHandle = -1;
    bool cancelAllocationFailure = false;
    template<class Handler> void requestCancel(int handle, const Handler&)
    {
        if (cancelAllocationFailure) throw std::bad_alloc();
        canceledHandle = handle;
    }
    void setReplyNotifier(std::function<void()> value)
    {
        std::lock_guard<std::mutex> lock(mutex);
        notifier = std::move(value);
    }
    void reply(int value)
    {
        std::lock_guard<std::mutex> lock(mutex);
        replies.push_back(value);
        if (notifier) notifier(); // same lock boundary as production
    }
    void update(long)
    {
        std::vector<int> local;
        {
            std::lock_guard<std::mutex> lock(mutex);
            local.swap(replies);
        }
        ++updates;
        if (duringUpdate) { auto callback = std::move(duringUpdate); callback(); }
        applied.insert(applied.end(), local.begin(), local.end());
    }
};
}
template<class... Args> int requestPostWithLLSD(const LLCore::HttpRequest::ptr_t& request, Args&&...) { return request->submit(); }
template<class... Args> int requestPutWithLLSD(const LLCore::HttpRequest::ptr_t& request, Args&&...) { return request->submit(); }
template<class... Args> int requestPatchWithLLSD(const LLCore::HttpRequest::ptr_t& request, Args&&...) { return request->submit(); }
struct LLSDParser { static constexpr int PARSE_FAILURE = -1; };
struct LLSDSerialize
{
    static int fromXML(LLSD& out, LLCore::BufferArrayStream& input, bool)
    {
        assert(input.body->size() >= 16384);
        out["parsed-by-worker"] = std::to_string(input.body->size());
        return 1;
    }
};
namespace LL
{
struct WorkQueue
{
    using ptr_t = std::shared_ptr<WorkQueue>;
    static ptr_t general;
    bool open = true;
    std::function<void()> job;
    static ptr_t getInstance(const std::string& name)
    {
        assert(name == "General"); // a mainloop lookup is a test failure
        return general;
    }
    bool tryPost(const std::function<void()>& value)
    {
        if (!open) return false;
        assert(!job);
        job = value;
        return true;
    }
    void runWorker(bool allocationFailure = false)
    {
        auto work = std::move(job);
        assert(work);
        std::thread worker([work = std::move(work), allocationFailure]
        {
            if (allocationFailure) failAlloc = 1;
            work();
        });
        worker.join();
    }
};
WorkQueue::ptr_t WorkQueue::general;
}
static constexpr size_t ASYNC_LLSD_PARSE_MIN_BYTES = 16384;
static std::atomic<uint64_t> sAsyncLLSDParses{0}, sAsyncLLSDBytes{0};
struct LLCoros
{
    template<class T> using Promise = std::promise<T>;
    template<class T> using Future = std::future<T>;
    template<class T> static Future<T> getFuture(Promise<T>& promise) { return promise.get_future(); }
    static void checkStop() {}
};
struct LLEventPump { static inline const std::string ANONYMOUS = "anonymous"; };
struct LLTempBoundListener
{
    std::shared_ptr<bool> active;
    ~LLTempBoundListener() { disconnect(); }
    void disconnect() { if (active) *active = false; active.reset(); }
    LLTempBoundListener& operator=(std::shared_ptr<bool> next)
    {
        disconnect(); active = std::move(next); return *this;
    }
};
struct FixturePump
{
    int posts = 0;
    bool throwBeforePost = false;
    bool throwAfterPost = false;
    std::vector<int>* order = nullptr;
    int marker = 0;
    std::function<bool(const LLSD&)> callback;
    std::weak_ptr<bool> listener;
    template<class Callback> std::shared_ptr<bool> listen(const std::string&, Callback value)
    {
        auto active = std::make_shared<bool>(true);
        listener = active;
        callback = std::move(value);
        return active;
    }
    void post(const LLSD& value)
    {
        if (throwBeforePost) throw std::bad_alloc();
        if (auto active = listener.lock(); active && *active) callback(value);
        ++posts;
        if (order) order->push_back(marker);
        if (throwAfterPost) throw std::bad_alloc();
    }
};
struct LLEventPumps
{
    FixturePump app;
    static LLEventPumps& instance() { static LLEventPumps value; return value; }
    FixturePump& obtain(const std::string& name) { assert(name == "LLApp"); return app; }
};
struct HttpCoroutineCompletion;
struct HttpCoroHandler
{
    using ptr_t = std::shared_ptr<HttpCoroHandler>;
    std::weak_ptr<HttpCoroutineCompletion> mCompletion;
    using Pump = FixturePump;
    Pump* mReplyPump = nullptr;
    bool failProcess = false;
    bool failFinish = false;
    int finishes = 0;
    Pump& getReplyPump() { return *mReplyPump; }
    void onCompleted(LLCore::HttpHandle, LLCore::HttpResponse*);
    void postResult(const LLSD&);
    virtual bool completeAsync(LLCore::HttpResponse*, const LLCore::HttpStatus&) { return false; }
    void processCompleted(LLCore::HttpResponse* response)
    {
        if (failProcess) throw std::bad_alloc();
        if (completeAsync(response, response->getStatus())) return;
        postResult(LLSD{});
    }
    void finishParsed(LLCore::HttpResponse*, const LLSD* parsed, bool ok)
    {
        if (failFinish) throw std::bad_alloc();
        assert(ok && parsed->values.at("parsed-by-worker") == "65536");
        ++finishes;
        postResult(*parsed);
    }
    static void writeStatusCodes(LLCore::HttpStatus, const std::string&, LLSD&) {}
};
struct HttpCoroLLSDHandler : HttpCoroHandler
{
    bool completeAsync(LLCore::HttpResponse*, const LLCore::HttpStatus&);
};
static constexpr int LLCORE_HTTP_HANDLE_INVALID = -1;
struct HttpCoroutineAdapter
{
    int mPolicyId = 0;
    std::shared_ptr<char> mLifetime = std::make_shared<char>();
    LLSD mCompletionBusy;
    void checkDefaultHeaders(LLCore::HttpHeaders::ptr_t&) {}
    static LLSD buildImmediateErrorResult(const LLCore::HttpRequest::ptr_t&, const std::string&) { return {}; }
    LLSD postAndSuspend_(LLCore::HttpRequest::ptr_t&, const std::string&, const LLSD&,
                         LLCore::HttpOptions::ptr_t&, LLCore::HttpHeaders::ptr_t&, HttpCoroHandler::ptr_t&);
    LLSD postAndSuspend_(LLCore::HttpRequest::ptr_t&, const std::string&, LLCore::BufferArray::ptr_t&,
                         LLCore::HttpOptions::ptr_t&, LLCore::HttpHeaders::ptr_t&, HttpCoroHandler::ptr_t&);
    LLSD putAndSuspend_(LLCore::HttpRequest::ptr_t&, const std::string&, const LLSD&,
                        LLCore::HttpOptions::ptr_t&, LLCore::HttpHeaders::ptr_t&, HttpCoroHandler::ptr_t&);
    LLSD putAndSuspend_(LLCore::HttpRequest::ptr_t&, const std::string&, const LLCore::BufferArray::ptr_t&,
                        LLCore::HttpOptions::ptr_t&, LLCore::HttpHeaders::ptr_t&, HttpCoroHandler::ptr_t&);
    LLSD getAndSuspend_(LLCore::HttpRequest::ptr_t&, const std::string&,
                        LLCore::HttpOptions::ptr_t&, LLCore::HttpHeaders::ptr_t&, HttpCoroHandler::ptr_t&);
    LLSD deleteAndSuspend_(LLCore::HttpRequest::ptr_t&, const std::string&,
                        LLCore::HttpOptions::ptr_t&, LLCore::HttpHeaders::ptr_t&, HttpCoroHandler::ptr_t&);
    LLSD patchAndSuspend_(LLCore::HttpRequest::ptr_t&, const std::string&, const LLSD&,
                        LLCore::HttpOptions::ptr_t&, LLCore::HttpHeaders::ptr_t&, HttpCoroHandler::ptr_t&);
    LLSD copyAndSuspend_(LLCore::HttpRequest::ptr_t&, const std::string&,
                        LLCore::HttpOptions::ptr_t&, LLCore::HttpHeaders::ptr_t&, HttpCoroHandler::ptr_t&);
    LLSD moveAndSuspend_(LLCore::HttpRequest::ptr_t&, const std::string&,
                        LLCore::HttpOptions::ptr_t&, LLCore::HttpHeaders::ptr_t&, HttpCoroHandler::ptr_t&);
    std::weak_ptr<LLCore::HttpRequest> mWeakRequest;
    std::weak_ptr<HttpCoroHandler> mWeakHandler;
    int mYieldingHandle = LLCORE_HTTP_HANDLE_INVALID;
    void cancelSuspendedOperation();
    void saveState(int, LLCore::HttpRequest::ptr_t&, HttpCoroHandler::ptr_t&);
    void cleanState();
    static inline const std::string HTTP_RESULTS_MESSAGE = "message";
    static inline const std::string HTTP_RESULTS = "http_result";
};
// Production LLSD supports both nested maps and string values. The extracted
// lease uses only these operations; adapt its fixture representation below.
struct FixtureMessage
{
    std::string text;
    FixtureMessage& operator=(const char* value) { text = value; return *this; }
};
struct FakeMessaging
{
    std::shared_ptr<LLTransportMainWake> wake = std::make_shared<LLTransportMainWake>();
    bool initializeTransportMainWakeOnMain() { return true; }
    std::shared_ptr<LLTransportMainWake> transportMainWakeOnMain() { return wake; }
};
static FakeMessaging messaging;
static FakeMessaging* gMessageSystem = &messaging;
static std::function<void()> onAdmissionPause;
namespace llcoro { void suspendUntilTimeout(float) { if (onAdmissionPause) onAdmissionPause(); } }
#define LL_WARNS(channel) std::cerr
#define LL_INFOS() std::cerr
#define LL_ENDL '\n'
// PRODUCTION IMPLEMENTATION INSERTED HERE

struct CountingWork : HttpCompletionWork
{
    int count = 0;
    std::function<void()> callback;
    void service() override { ++count; if (callback) callback(); }
};

int main()
{
    // Hard bound and zero-allocation coalescing under a saturated lane.
    auto lane = std::make_shared<HttpCompletionLane>();
    std::vector<std::shared_ptr<CountingWork>> work;
    auto wake = std::make_shared<LLTransportMainWake>();
    for (size_t index = 0; index < lane->CAPACITY; ++index)
    {
        auto item = std::make_shared<CountingWork>();
        item->mWake = wake;
        assert(lane->admit(item));
        work.push_back(item);
    }
    auto overflow = std::make_shared<CountingWork>();
    assert(!lane->admit(overflow));
    const auto allocations = allocationCalls.load();
    for (auto& item : work) for (int repeat = 0; repeat != 100; ++repeat) item->post();
    assert(allocationCalls == allocations);
    assert(wake->signals == int(lane->CAPACITY));
    lane->service(100000);
    int drained = 0;
    for (auto& item : work) drained += item->count;
    assert(drained == 64); // count cap even with a long time budget
    for (int step = 0; step != 8; ++step) lane->service(100000);
    for (auto& item : work) assert(item->count == 1);
    work.clear();
    assert(lane->admit(overflow));

    // A producer publishes while service runs: no pending-clear at exit.
    std::atomic<bool> servicing{false}, published{false};
    overflow->callback = [&]
    {
        if (overflow->count == 1)
        {
            servicing = true;
            while (!published) std::this_thread::yield();
        }
    };
    std::thread producer([&]
    {
        while (!servicing) std::this_thread::yield();
        overflow->post();
        published = true;
    });
    overflow->post();
    lane->service(100000);
    producer.join();
    assert(overflow->count == 2);
    overflow->retire();
    overflow->post();
    lane->service(100000);
    assert(overflow->count == 2);

    // Service is non-reentrant and its elapsed-time bound stops after one slow
    // callback, even though more ready work exists.
    auto budgetLane = std::make_shared<HttpCompletionLane>();
    auto slow = std::make_shared<CountingWork>();
    auto waiting = std::make_shared<CountingWork>();
    assert(budgetLane->admit(slow) && budgetLane->admit(waiting));
    slow->callback = [&]
    {
        budgetLane->service(100000);
        assert(waiting->count == 0);
        std::this_thread::sleep_for(3ms);
    };
    slow->post(); waiting->post();
    budgetLane->service(100000);
    assert(slow->count == 1 && waiting->count == 0);
    budgetLane->service(100000);
    assert(waiting->count == 1);

    // Real lease/notifier registration: dedup, request FIFO and no callbacks
    // under the reply queue lock. A reply after snapshot re-arms the token.
    auto request = std::make_shared<LLCore::HttpRequest>();
    auto handler = std::make_shared<HttpCoroHandler>();
    auto second = std::make_shared<HttpCoroHandler>();
    HttpCoroHandler::Pump pump;
    handler->mReplyPump = &pump;
    second->mReplyPump = &pump;
    {
        HttpCompletionLease first(request, handler, "fixture");
        HttpCompletionLease shared(request, second, "fixture");
        assert(first && shared);
        sCompletionLane->service(100000);
        request->duringUpdate = [&] { request->reply(3); };
        request->reply(1);
        request->reply(2);
        sCompletionLane->service(100000);
        assert((request->applied == std::vector<int>{1, 2, 3}));
        assert(pump.posts == 0);
    }
    assert(!handler->mReplyPump && !second->mReplyPump);
    assert(!request->notifier);

    // Exercise the actual production General.tryPost lambda. A 64KiB parse
    // publishes and delivers through paced lane service; no mainloop exists.
    LL::WorkQueue::general = std::make_shared<LL::WorkQueue>();
    auto parseHandler = std::make_shared<HttpCoroLLSDHandler>();
    parseHandler->mReplyPump = &pump;
    {
        HttpCompletionLease lease(request, parseHandler, "fixture");
        auto delivery = parseHandler->mCompletion.lock();
        boost::intrusive_ptr<LLCore::HttpResponse> response(new LLCore::HttpResponse(65536), false);
        parseHandler->onCompleted(1, response.get());
        assert(parseHandler->completeAsync(response.get(), response->getStatus()));
        LL::WorkQueue::general->runWorker();
        assert(pump.posts == 0);
        sCompletionLane->service(100000);
        assert(pump.posts == 1 && parseHandler->finishes == 1);
        assert(!delivery->mResponse && !delivery->mParsed);
    }
    assert(LLCore::BufferArray::live == 0);

    // Later replies on the same request cannot overtake its earlier parse.
    // General publication is one producer and HTTP replies are another.
    {
        std::vector<int> order;
        HttpCoroHandler::Pump earlier, later;
        earlier.order = &order; earlier.marker = 1;
        later.order = &order; later.marker = 2;
        auto firstHandler = std::make_shared<HttpCoroLLSDHandler>();
        auto nextHandler = std::make_shared<HttpCoroHandler>();
        firstHandler->mReplyPump = &earlier;
        nextHandler->mReplyPump = &later;
        HttpCompletionLease firstLease(request, firstHandler, "fixture");
        HttpCompletionLease nextLease(request, nextHandler, "fixture");
        boost::intrusive_ptr<LLCore::HttpResponse> large(new LLCore::HttpResponse(65536), false);
        boost::intrusive_ptr<LLCore::HttpResponse> small(new LLCore::HttpResponse(1), false);
        firstHandler->onCompleted(1, large.get());
        nextHandler->onCompleted(2, small.get());
        sCompletionLane->service(100000);
        assert(order.empty());
        assert(LL::WorkQueue::general->job);
        LL::WorkQueue::general->runWorker();
        sCompletionLane->service(100000);
        assert((order == std::vector<int>{1, 2}));
    }
    assert(LLCore::BufferArray::live == 0);

    // Repeated cancellation behind a slow parser must compact dead followers.
    // More than one FIFO's capacity may churn while the first reply is pending.
    {
        HttpCoroHandler::Pump headPump;
        auto head = std::make_shared<HttpCoroLLSDHandler>();
        head->mReplyPump = &headPump;
        HttpCompletionLease headLease(request, head, "fixture");
        boost::intrusive_ptr<LLCore::HttpResponse> large(new LLCore::HttpResponse(65536), false);
        head->onCompleted(1, large.get());
        sCompletionLane->service(100000);
        for (int repeat = 0; repeat != 600; ++repeat)
        {
            HttpCoroHandler::Pump followerPump;
            auto follower = std::make_shared<HttpCoroHandler>();
            follower->mReplyPump = &followerPump;
            HttpCompletionLease lease(request, follower, "fixture");
            assert(lease);
            boost::intrusive_ptr<LLCore::HttpResponse> small(new LLCore::HttpResponse(1), false);
            follower->onCompleted(2, small.get());
        }
        assert(head->mCompletion.lock()->mRegistration.lock()->mResultCount == 1);
        LL::WorkQueue::general->runWorker();
        sCompletionLane->service(100000);
        assert(headPump.posts == 1);
    }
    assert(LLCore::BufferArray::live == 0);

    // Parse allocation failure retains the body and schedules a local retry.
    // The exact production parse lambda publishes failure, not an exception.
    {
        HttpCoroHandler::Pump localPump;
        auto local = std::make_shared<HttpCoroLLSDHandler>();
        local->mReplyPump = &localPump;
        HttpCompletionLease lease(request, local, "fixture");
        auto delivery = local->mCompletion.lock();
        boost::intrusive_ptr<LLCore::HttpResponse> response(new LLCore::HttpResponse(65536), false);
        local->onCompleted(1, response.get());
        sCompletionLane->service(100000); // starts General parsing
        LL::WorkQueue::general->runWorker(true);
        sCompletionLane->service(100000); // records failure; bounded retry-later
        assert(delivery->mFailures == 1 && localPump.posts == 0);
        assert(delivery->mResponse);
        delivery->mDue = {};
        sCompletionLane->service(100000); // retry parse, never HTTP submission
        LL::WorkQueue::general->runWorker();
        sCompletionLane->service(100000);
        assert(localPump.posts == 1 && delivery->mDelivered);
    }
    assert(LLCore::BufferArray::live == 0);

    // Persistent assembly failure reports the pre-reserved explicit failure.
    // Neither allocation nor request replay is required for terminal delivery.
    {
        HttpCoroHandler::Pump localPump;
        auto local = std::make_shared<HttpCoroHandler>();
        local->mReplyPump = &localPump;
        local->failProcess = true;
        HttpCompletionLease lease(request, local, "fixture");
        auto delivery = local->mCompletion.lock();
        boost::intrusive_ptr<LLCore::HttpResponse> response(new LLCore::HttpResponse(1), false);
        local->onCompleted(1, response.get());
        for (int attempt = 0; attempt != 3; ++attempt)
        {
            delivery->mDue = {};
            sCompletionLane->service(100000);
        }
        assert(delivery->mFailures == 3 && delivery->mDelivered && localPump.posts == 0);
        const auto terminal = lease.wait();
        assert(terminal.values.count(HttpCoroutineAdapter::HTTP_RESULTS));
    }

    // Cancellation between post and parse result publication never posts to a
    // dead stack pump, and the body lives exactly until the worker finishes.
    parseHandler = std::make_shared<HttpCoroLLSDHandler>();
    parseHandler->mReplyPump = &pump;
    {
        HttpCompletionLease lease(request, parseHandler, "fixture");
        boost::intrusive_ptr<LLCore::HttpResponse> response(new LLCore::HttpResponse(65536), false);
        parseHandler->onCompleted(1, response.get());
        assert(parseHandler->completeAsync(response.get(), response->getStatus()));
    }
    assert(LLCore::BufferArray::live == 1);
    LL::WorkQueue::general->runWorker();
    sCompletionLane->service(100000);
    assert(pump.posts == 1 && LLCore::BufferArray::live == 0);

    // A throwing listener has received the completion: never retry its post.
    handler = std::make_shared<HttpCoroHandler>();
    handler->mReplyPump = &pump;
    pump.throwAfterPost = true;
    {
        HttpCompletionLease lease(request, handler, "fixture");
        boost::intrusive_ptr<LLCore::HttpResponse> response(new LLCore::HttpResponse(1), false);
        handler->onCompleted(1, response.get());
        sCompletionLane->service(100000);
        sCompletionLane->service(100000);
        assert(pump.posts == 2);
    }
    pump.throwAfterPost = false;

    // Dispatch failure before the preinstalled listener commits is retryable;
    // after that listener commits, delivery is irrevocable and cannot duplicate.
    {
        HttpCoroHandler::Pump localPump;
        localPump.throwBeforePost = true;
        auto local = std::make_shared<HttpCoroHandler>();
        local->mReplyPump = &localPump;
        HttpCompletionLease lease(request, local, "fixture");
        auto delivery = local->mCompletion.lock();
        boost::intrusive_ptr<LLCore::HttpResponse> response(new LLCore::HttpResponse(1), false);
        local->onCompleted(1, response.get());
        sCompletionLane->service(100000);
        assert(!delivery->mDelivered && delivery->mFailures == 1);
        localPump.throwBeforePost = false;
        delivery->mDue = {};
        sCompletionLane->service(100000);
        assert(delivery->mDelivered && localPump.posts == 1);
        lease.wait();
    }

    // Compile and run production cancellation: cleanState must not erase the
    // handle before it is submitted. A failed cancel preserves the original
    // request's completion ownership and never resubmits a network operation.
    {
        HttpCoroutineAdapter adapter;
        auto cancelHandler = std::make_shared<HttpCoroHandler>();
        adapter.saveState(77, request, cancelHandler);
        adapter.cancelSuspendedOperation();
        assert(request->canceledHandle == 77);
        assert(adapter.mYieldingHandle == LLCORE_HTTP_HANDLE_INVALID);
        request->cancelAllocationFailure = true;
        adapter.saveState(88, request, cancelHandler);
        adapter.cancelSuspendedOperation();
        assert(request->canceledHandle == 77);
        request->cancelAllocationFailure = false;
    }

    // Admission allocations fail in a bounded retry loop before HTTP submits.
    handler = std::make_shared<HttpCoroHandler>();
    handler->mReplyPump = &pump;
    failAlloc = 3;
    {
        HttpCompletionLease lease(request, handler, "fixture");
        assert(!lease);
    }
    failAlloc = 0;
    assert(!request->notifier);
    assert(LLCore::BufferArray::live == 0);
    // Compile and execute all nine unmodified production submission bodies.
    // Destroy the adapter in the allocation retry pause. Neither the busy
    // return nor the submission path may read the destroyed owner afterward.
    LLCore::HttpOptions::ptr_t options;
    LLCore::HttpHeaders::ptr_t headers;
    LLCore::BufferArray::ptr_t rawBody;
    LLSD body;
    for (int verb = 0; verb != 9; ++verb)
    {
        for (int scenario = 0; scenario != 3; ++scenario)
        {
            auto target = std::make_shared<LLCore::HttpRequest>();
            auto deliveryHandler = std::make_shared<HttpCoroHandler>();
            HttpCoroHandler::Pump localPump;
            deliveryHandler->mReplyPump = &localPump;
            auto owner = std::make_unique<HttpCoroutineAdapter>();
            owner->mCompletionBusy = "busy";
            auto* adapter = owner.get();
            bool yielded = false;
            onAdmissionPause = [&]
            {
                yielded = true;
                if (scenario != 2) owner.reset();
            };
            failAlloc = scenario == 1 ? 3 : 1;
            LLSD result;
            switch (verb)
            {
                case 0: result = adapter->postAndSuspend_(target, "fixture", body, options, headers, deliveryHandler); break;
                case 1: result = adapter->postAndSuspend_(target, "fixture", rawBody, options, headers, deliveryHandler); break;
                case 2: result = adapter->putAndSuspend_(target, "fixture", body, options, headers, deliveryHandler); break;
                case 3: result = adapter->putAndSuspend_(target, "fixture", rawBody, options, headers, deliveryHandler); break;
                case 4: result = adapter->getAndSuspend_(target, "fixture", options, headers, deliveryHandler); break;
                case 5: result = adapter->deleteAndSuspend_(target, "fixture", options, headers, deliveryHandler); break;
                case 6: result = adapter->patchAndSuspend_(target, "fixture", body, options, headers, deliveryHandler); break;
                case 7: result = adapter->copyAndSuspend_(target, "fixture", options, headers, deliveryHandler); break;
                case 8: result = adapter->moveAndSuspend_(target, "fixture", options, headers, deliveryHandler); break;
            }
            failAlloc = 0;
            onAdmissionPause = {};
            assert(yielded);
            if (scenario != 2)
            {
                assert(!owner && target->submits == 0);
                assert(result == "busy");
            }
            else assert(owner && target->submits == 1);
            assert(!target->notifier);
            // Consume retired registration tokens before the next case.
            sCompletionLane->service(100000);
        }
    }
    std::cout << "All nine production submission paths: 27 admission lifetime cases passed\n";
    std::cout << "HTTP completion lane fixtures passed\n";
}
