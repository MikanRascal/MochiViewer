// Production worker run() and complete RefCounted implementation are inserted.
// Affinity and callback are controlled boundaries; no native thread is launched.
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <new>

static bool denyAllocation = false;
static unsigned attemptedAllocations = 0, destroyedWorkers = 0, affinityCalls = 0;
void* operator new(std::size_t bytes)
{
    ++attemptedAllocations;
    if (denyAllocation) throw std::bad_alloc();
    if (void* allocation = std::malloc(bytes ? bytes : 1)) return allocation;
    throw std::bad_alloc();
}
void operator delete(void* allocation) noexcept { std::free(allocation); }
void operator delete(void* allocation, std::size_t) noexcept { std::free(allocation); }
using S32 = std::int32_t;
using LLAtomicS32 = std::atomic<S32>;
#define llassert_always(value) assert(value)
namespace LLThreadAffinity
{
void applyWorker() { ++affinityCalls; } // actual function only calls pthread_setaffinity_np when active
}
namespace LLCoreInt
{
// INSERT_REFERENCE
// INSERT_DESTRUCTOR

class HttpThread : public RefCounted
{
public:
    std::function<void(HttpThread*)> mThreadFunc;
    explicit HttpThread(std::function<void(HttpThread*)> function)
        : RefCounted(true), mThreadFunc(std::move(function)) {}
    ~HttpThread() override { ++destroyedWorkers; }
// INSERT_ENTRY
};
}

int main()
{
    using LLCoreInt::HttpThread;
    unsigned bodyCalls = 0;
    auto* normal = new HttpThread([&](HttpThread* thread)
    {
        ++bodyCalls;
        assert(thread->getRefCount() == 2);
    });
    const auto allocationsBefore = attemptedAllocations;
    denyAllocation = true;
    normal->run();
    assert(bodyCalls == 1 && affinityCalls == 1 && normal->getRefCount() == 1);
    assert(attemptedAllocations == allocationsBefore); // no attempted allocation, including first entry
    normal->release();
    assert(destroyedWorkers == 1);
    denyAllocation = false;

    auto* releasedOwner = new HttpThread([&](HttpThread* thread)
    {
        ++bodyCalls;
        thread->release(); // creator goes away while callback still runs
        assert(thread->getRefCount() == 1);
    });
    denyAllocation = true;
    releasedOwner->run();
    assert(bodyCalls == 2 && destroyedWorkers == 2);
    denyAllocation = false;

    auto* throwing = new HttpThread([&](HttpThread*)
    {
        ++bodyCalls;
        throw std::bad_alloc(); // fixture caller checks unwind, never replays body
    });
    denyAllocation = true;
    bool threw = false;
    try { throwing->run(); }
    catch (const std::bad_alloc&) { threw = true; }
    assert(threw && bodyCalls == 3 && throwing->getRefCount() == 1);
    throwing->release();
    assert(destroyedWorkers == 3 && affinityCalls == 3);
    denyAllocation = false;
    std::puts("PASS production HTTP worker entry/refcount: no allocation, return/unwind cleanup, late creator destruction, no replay");
}
