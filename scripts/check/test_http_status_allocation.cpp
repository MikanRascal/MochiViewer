// Actual HttpStatus declaration and numeric conversion are inserted unchanged.
// LLSD is an inert optional-payload boundary; no viewer or libcurl is linked.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <string>

static bool denyAllocation = false;
static unsigned rejectedAllocations = 0;
void* operator new(std::size_t bytes)
{
    if (denyAllocation) { ++rejectedAllocations; throw std::bad_alloc(); }
    if (void* allocation = std::malloc(bytes ? bytes : 1)) return allocation;
    throw std::bad_alloc();
}
void operator delete(void* allocation) noexcept { std::free(allocation); }
void operator delete(void* allocation, std::size_t) noexcept { std::free(allocation); }
using U32 = std::uint32_t;
struct LLSD { int value = 0; };
#define llassert(value) assert(value)

namespace LLCore
{
// INSERT_STATUS
}

int main()
{
    using namespace LLCore;
    denyAllocation = true;
    bool controlThrew = false;
    try { HttpStatus allocating; }
    catch (const std::bad_alloc&) { controlThrew = true; }
    assert(controlThrew && rejectedAllocations == 1);
    auto status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
    assert(!status && status.getType() == HttpStatus::LLCORE && status.getStatus() == HE_BAD_ALLOC);
    status.markMayHaveBeenSent();
    auto copy = status;
    auto assigned = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);
    assigned = status;
    assert(assigned == copy && assigned.mayHaveBeenSent());
    auto cloned = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);
    cloned.clone(assigned);
    assert(cloned == copy && cloned.mayHaveBeenSent());
    assert(status.toULong() == (U32(HttpStatus::LLCORE) << 16 | U32(HE_BAD_ALLOC)));
    assert(rejectedAllocations == 1); // emergency operations attempted no allocation
    auto success = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);
    assert(success && !success.mayHaveBeenSent());
    auto http = HttpStatus::fromCodeNoAlloc(503, HE_REPLY_ERROR);
    assert(http.isHttpStatus() && !http && http.getType() == 503);
    denyAllocation = false;

    HttpStatus regular(HttpStatus::LLCORE, HE_BAD_ALLOC);
    assert(regular == status && !regular.mayHaveBeenSent());
    status.setMessage("first");
    auto alias = status;
    alias.setMessage("shared metadata");
    assert(status.getMessage() == "shared metadata");
    status.setErrorData(LLSD{42});
    assert(alias.getErrorData().value == 42);
    auto independent = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);
    independent.clone(status);
    independent.setMessage("independent");
    assert(status.getMessage() == "shared metadata" && independent.getMessage() == "independent");
    assert(independent.getErrorData().value == 42 && independent.mayHaveBeenSent());
    std::puts("PASS production HttpStatus: emergency first use/copy/clone/codes with heap denied; ordinary payload semantics");
}
