// Production queue/options with inert request payloads; no HTTP transport or viewer.
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <new>
#include <vector>

static bool failAlloc = false;
void* operator new(std::size_t bytes)
{
    if (failAlloc) throw std::bad_alloc();
    if (void* p = std::malloc(bytes)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

// Bypass unrelated platform/refcount dependencies; the actual HttpOptions class,
// its entire implementation and the production ready queue compile unchanged.
#define _LLCORE_HTTP_COMMON_H_
#define LLCOREINT__REFCOUNTED_H_
namespace boost { struct noncopyable {}; }
namespace LLCore
{
using HttpTime = std::uint64_t;
using HttpHandle = void*;
}
#include "httpoptions.cpp"

#define _LLCORE_HTTP_OPREQUEST_H_
namespace LLCore
{
struct HttpOpRequest
{
    using ptr_t = std::shared_ptr<HttpOpRequest>;
    HttpOptions::Priority mReqPriority = HttpOptions::Priority::Normal;
    unsigned id;
    HttpHandle getHandle() { return this; }
};
}
#include "_httpreadyqueue.h"

using namespace LLCore;
using Priority = HttpOptions::Priority;
static HttpOpRequest::ptr_t request(unsigned id, Priority priority = Priority::Normal)
{
    auto op = std::make_shared<HttpOpRequest>();
    op->id = id;
    op->mReqPriority = priority;
    return op;
}
static unsigned take(HttpReadyQueue& q)
{
    assert(!q.empty());
    unsigned id = q.top()->id;
    q.pop();
    return id;
}

int main()
{
    HttpOptions options;
    assert(options.getPriority() == Priority::Normal);
    assert(options.getRetries() == HTTP_RETRY_COUNT_DEFAULT);
    assert(options.getTimeout() == HTTP_REQUEST_TIMEOUT_DEFAULT);
    options.setPriority(Priority::Critical);
    assert(options.getPriority() == Priority::Critical);

    {
        HttpReadyQueue q;
        assert(q.empty());
        assert(q.push(request(1)) && q.push(request(2)));
        for (unsigned i = 3; i <= 8; ++i) assert(q.push(request(i, Priority::Critical)));
        for (unsigned id : {3, 4, 5, 6, 1, 7, 8, 2}) assert(take(q) == id);
        assert(q.empty());
        // No numeric range can opt a request in to critical priority.
        assert(q.push(request(20, static_cast<Priority>(999))));
        assert(q.push(request(21, Priority::Critical)));
        assert(take(q) == 21 && take(q) == 20);
    }
    {
        HttpReadyQueue q;
        auto normal = request(1);
        assert(q.push(normal));
        std::vector<HttpOpRequest::ptr_t> critical;
        for (unsigned i = 2; i <= 8; ++i)
        {
            critical.push_back(request(i, Priority::Critical));
            assert(q.push(critical.back()));
        }
        assert(take(q) == 2 && take(q) == 3);
        auto removed = q.remove(critical[2]->getHandle());
        assert(removed == critical[2]);
        assert(!q.remove(critical[2]->getHandle()));
        assert(take(q) == 5 && take(q) == 6);
        // Cancellation does not grant four more critical starts.
        assert(take(q) == 1 && take(q) == 7 && take(q) == 8);
        assert(!q.remove(normal->getHandle()));
    }
    {
        HttpReadyQueue q;
        std::vector<HttpOpRequest::ptr_t> ops;
        for (unsigned i = 0; i < HttpReadyQueue::CAPACITY + 3; ++i) ops.push_back(request(i));
        // Fill, wrap, then erase wrapped head/middle/tail; order survives.
        for (unsigned i = 0; i < HttpReadyQueue::CAPACITY; ++i) assert(q.push(ops[i]));
        assert(!q.push(ops.back()));
        for (unsigned i = 0; i < HttpReadyQueue::CAPACITY - 2; ++i) assert(take(q) == i);
        for (unsigned i = 0; i < 100; ++i) assert(q.push(ops[i]));
        assert(q.remove(ops[HttpReadyQueue::CAPACITY - 2]->getHandle()));
        assert(q.remove(ops[50]->getHandle()));
        assert(q.remove(ops[99]->getHandle()));
        assert(take(q) == HttpReadyQueue::CAPACITY - 1);
        for (unsigned i = 0; i < 99; ++i) if (i != 50) assert(take(q) == i);
        assert(q.empty());
        // Both rings share the exact cap, and admission/erase/pop allocate
        // nothing even when the process allocator refuses every allocation.
        for (unsigned i = 0; i < HttpReadyQueue::CAPACITY; ++i)
            ops[i]->mReqPriority = i % 2 ? Priority::Critical : Priority::Normal;
        failAlloc = true;
        for (unsigned i = 0; i < HttpReadyQueue::CAPACITY; ++i) assert(q.push(ops[i]));
        assert(!q.push(ops.back()));
        assert(q.size() == HttpReadyQueue::CAPACITY);
        assert(q.remove(ops[200]->getHandle()) == ops[200]);
        assert(q.push(ops.back()));
        while (!q.empty()) q.pop();
        failAlloc = false;
    }
    {
        HttpReadyQueue q;
        auto normal = request(1);
        auto critical = request(2, Priority::Critical);
        assert(q.push(normal) && q.push(critical));
        unsigned run = 0, normalCount = 0, criticalCount = 0;
        for (unsigned i = 0; i < 10000; ++i)
        {
            if (take(q) == 2)
            {
                ++criticalCount;
                assert(++run <= HttpReadyQueue::CRITICAL_BURST);
                assert(q.push(critical));
            }
            else
            {
                ++normalCount;
                run = 0;
                assert(q.push(normal));
            }
        }
        assert(normalCount == 2000 && criticalCount == 8000);
    }
    {
        std::weak_ptr<HttpOpRequest> weak;
        {
            HttpReadyQueue q;
            auto op = request(1);
            weak = op;
            assert(q.push(op));
            op.reset();
            assert(!weak.expired());
        }
        assert(weak.expired());
    }
}
